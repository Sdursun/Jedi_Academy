/*
 * mp3bench: time of the game's MP3 decoder (code/mp3code) on one file, and
 * a checksum of what it puts out, to compare builds of the decoder.
 *
 *   mp3bench <file.mp3> [times] [outprefix]
 *
 * Decodes the file <times> times (default 10) as the game does: music at
 * 22050 Hz stereo, then sound effects at 22050 Hz mono. Prints the seconds
 * of sound, the decoding time and an FNV-1a checksum of the samples.
 *
 * Build (from code/amigaos, the decoder's flags as in the Makefile):
 *   m68k-amigaos-gcc <GAME_CFLAGS> -I../mp3code -o mp3bench tests/mp3bench.c ../mp3code/*.c -lm
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <proto/exec.h>
#include <proto/dos.h>

#include "../../mp3code/mp3struct.h"

char *C_MP3Stream_DecodeInit( LP_MP3STREAM pSFX_MP3Stream, void *pvSourceData, int iSourceBytesRemaining,
	int iGameAudioSampleRate, int iGameAudioSampleBits, int bStereoDesired );
unsigned int C_MP3Stream_Decode( LP_MP3STREAM pSFX_MP3Stream, int bFastForwarding );

unsigned long __stack = 256 * 1024;	/* libnix: the decoder's locals are large */
static double now( void )
{
	struct DateStamp ds;
	DateStamp( &ds );
	return ds.ds_Days * 86400.0 + ds.ds_Minute * 60.0 + ds.ds_Tick / 50.0;
}

static MP3STREAM stream;
static const char *outPrefix;	/* argv[3]: decoded samples to <prefix>.1 (stereo) and .0 (mono) */

/* MP3BENCH_LOG=<file>: each step appended to it, closed each time (to find a crash;
   libnix getenv did not find it in a test) */
static void step( const char *s, int v )
{
	static char *path;
	static int checked;
	FILE *f;
	if ( !checked ) {
		checked = 1;
		path = getenv( "MP3BENCH_LOG" );
	}
	if ( path && ( f = fopen( path, "a" ) ) ) {
		fprintf( f, "%s %d\n", s, v );
		fclose( f );
	}
}

static int run( byte *data, int len, int stereo, int times, unsigned int *sum, double *secs )
{
	int i, total = 0;
	unsigned int h = 2166136261u;
	double t0 = now();
	FILE *out = NULL;
	if ( outPrefix ) {
		char name[256];
		snprintf( name, sizeof( name ), "%s.%d", outPrefix, stereo );
		out = fopen( name, "wb" );
	}

	for ( i = 0; i < times; i++ ) {
		char *err;
		unsigned int n;
		int frames = 0;
		step( "init", stereo );
		err = C_MP3Stream_DecodeInit( &stream, data, len, 22050, 16, stereo );
		step( "init done", err != NULL );
		if ( err ) {
			printf( "init: %s\n", err );
			return -1;
		}
		while ( ( n = C_MP3Stream_Decode( &stream, 0 ) ) != 0 ) {
			unsigned int k;
			if ( frames++ < 3 || !( frames & 255 ) ) {
				step( "frame", frames );
			}
			if ( i == 0 ) {
				for ( k = 0; k < n; k++ ) {
					h = ( h ^ stream.bDecodeBuffer[k] ) * 16777619u;
				}
				total += n;
				if ( out ) {
					fwrite( stream.bDecodeBuffer, 1, n, out );
				}
			}
		}
	}
	if ( out ) {
		fclose( out );
	}
	*secs = now() - t0;
	*sum = h;
	return total;
}

int main( int argc, char **argv )
{
	FILE *f;
	byte *data;
	int len, times = argc > 2 ? atoi( argv[2] ) : 10, s;

	if ( argc < 2 ) {
		printf( "mp3bench <file.mp3> [times] [outprefix]\n" );
		return 20;
	}
	outPrefix = argc > 3 ? argv[3] : NULL;
	step( "start", 0 );
	f = fopen( argv[1], "rb" );
	if ( !f ) {
		printf( "cannot open %s\n", argv[1] );
		return 20;
	}
	fseek( f, 0, SEEK_END );
	len = ftell( f );
	fseek( f, 0, SEEK_SET );
	data = (byte *)malloc( len );
	fread( data, 1, len, f );
	fclose( f );

	for ( s = 1; s >= 0; s-- ) {
		unsigned int sum;
		double secs;
		int bytes = run( data, len, s, times, &sum, &secs );
		double sound = bytes / ( 22050.0 * 2 * ( s ? 2 : 1 ) );
		if ( bytes < 0 ) {
			return 20;
		}
		printf( "%s: %.2f s of sound, %d times in %.3f s: %.1f %% of real time, checksum %08x\n",
			s ? "stereo" : "mono  ", sound, times, secs, 100.0 * secs / ( sound * times ), sum );
	}
	return 0;
}
