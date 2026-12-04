/* UDP trace to a listening PC (amiga_udptrace.c). */
#ifndef AMIGA_UDPTRACE_H
#define AMIGA_UDPTRACE_H

#ifdef __cplusplus
extern "C" {
#endif

int UdpTrace_Open( const char *spec );
void UdpTrace_Send( const char *what );
int UdpTrace_Active( void );
void UdpTrace_Close( void );

#ifdef __cplusplus
}
#endif

#endif
