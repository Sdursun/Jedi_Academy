/* A trace that survives a frozen machine: each line goes out at once as a
   UDP datagram (bsdsocket.library) to a PC that listens, so the last line
   received is the last step started, even when the machine has to be
   switched off (a file trace is lost then: the filesystem had not written
   it yet). Enabled by VKGL_Open when JAVKTRACE holds an address,
   "SetEnv JAVKTRACE 10.20.10.80" or "10.20.10.80:9999" (default port 9999).
   Only the task that opened it sends: a bsdsocket base belongs to its task. */

#include <exec/types.h>
#include <proto/exec.h>
#include <proto/socket.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <string.h>
#include <stdio.h>

#include "amiga_udptrace.h"

struct Library *SocketBase;

static int sock = -1;
static struct sockaddr_in target;
static struct Task *owner;
static unsigned long seq;

static unsigned long ParseAddress( const char *s, int *port )
{
	unsigned long a = 0, part = 0;
	int dots = 0;

	for ( ; *s && *s != ':'; s++ ) {
		if ( *s == '.' ) {
			a = ( a << 8 ) | ( part & 255 );
			part = 0;
			dots++;
		} else if ( *s >= '0' && *s <= '9' ) {
			part = part * 10 + ( *s - '0' );
		} else {
			return 0;
		}
	}
	if ( dots != 3 ) {
		return 0;
	}
	a = ( a << 8 ) | ( part & 255 );
	*port = 9999;
	if ( *s == ':' ) {
		*port = 0;
		for ( s++; *s >= '0' && *s <= '9'; s++ ) {
			*port = *port * 10 + ( *s - '0' );
		}
	}
	return a;
}

int UdpTrace_Open( const char *spec )
{
	unsigned long a;
	int port;

	if ( sock >= 0 ) {
		return 1;
	}
	a = ParseAddress( spec, &port );
	if ( !a ) {
		return 0;
	}
	SocketBase = OpenLibrary( (CONST_STRPTR)"bsdsocket.library", 4 );
	if ( !SocketBase ) {
		return 0;
	}
	sock = socket( AF_INET, SOCK_DGRAM, 0 );
	if ( sock < 0 ) {
		CloseLibrary( SocketBase );
		SocketBase = NULL;
		return 0;
	}
	memset( &target, 0, sizeof( target ) );
	target.sin_len = sizeof( target );
	target.sin_family = AF_INET;
	target.sin_port = port;
	target.sin_addr.s_addr = a;
	owner = FindTask( NULL );
	UdpTrace_Send( "udptrace: open" );
	return 1;
}

void UdpTrace_Send( const char *what )
{
	char line[300];
	int n;

	if ( sock < 0 || FindTask( NULL ) != owner ) {
		return;
	}
	n = snprintf( line, sizeof( line ), "%lu %s", ++seq, what );
	if ( n < 0 ) {
		return;
	}
	if ( n >= (int)sizeof( line ) ) {
		n = sizeof( line ) - 1;
	}
	sendto( sock, line, n, 0, (struct sockaddr *)&target, sizeof( target ) );
}

int UdpTrace_Active( void )
{
	return sock >= 0;
}

void UdpTrace_Close( void )
{
	if ( sock >= 0 && FindTask( NULL ) == owner ) {
		UdpTrace_Send( "udptrace: close" );
		CloseSocket( sock );
		sock = -1;
		CloseLibrary( SocketBase );
		SocketBase = NULL;
	}
}
