/*
 * Jedi Academy (AmigaOS port), nativecall build (NC=1): the calls the game
 * makes, in plain C types so that the renderer (C++, -malign-int, rd_
 * prefix) needs none of the SDK's headers. amiga_nc.c is the only file that
 * includes them. Without nativecall.library (or without a Pi / WinUAE x64
 * backend) the kernels run as 68k code; the program works everywhere.
 */

#ifndef AMIGA_NC_H
#define AMIGA_NC_H

#ifdef __cplusplus
extern "C" {
#endif

/* = struct JASkinJob (nc/ja_kernels.h): four 32-bit fields */
typedef struct {
	unsigned int	verts;		/* const mdxmVertex_t * */
	unsigned int	numVerts;
	unsigned int	bones;		/* const float [refs][12] */
	unsigned int	out;		/* float [numVerts][4] positions, then normals */
} amigaSkinJob_t;

/* opens the library and the module at the first call; 0: nothing can be used
   (no memory) */
int AmigaNC_Available( void );
/* 1 natively (Pi or WinUAE x64), 0 as 68k code */
int AmigaNC_IsNative( void );
unsigned int AmigaNC_Cores( void );
const char *AmigaNC_Where( void );

/* memory the kernels can see (zeroed, on a cache line of its own, freed at
   exit), and whether other memory is */
void *AmigaNC_Alloc( unsigned int size );
int AmigaNC_AddrOk( const void *p, unsigned int size );

/* the skin kernel on jobs [0, count): AMIGANC_68K its 68k version,
   AMIGANC_ONECORE natively on the 68k's ARM core only, AMIGANC_ALLCORES on
   every core, then [out, out + outSize) cleaned from the caches by address
   (see amiga_nc.c). 1: done, 0: the native call failed (the output may be
   partly written) */
#define AMIGANC_68K			0
#define AMIGANC_ONECORE		1
#define AMIGANC_ALLCORES	2
int AmigaNC_Skin( const amigaSkinJob_t *jobs, unsigned int count, int mode, void *out, unsigned int outSize );

/* the nop kernel once, natively when possible: 1 ok */
int AmigaNC_Nop( void );

/* The next frame of music (client/cl_mp3.cpp, MP3Stream_Decode): the stream
   (key) of a whole file in memory at src, at readIndex with bytesRemaining
   left; its PCM (16-bit stereo at rate) into out, at most 4608 bytes. Returns
   the bytes written and the file's bytes it took (*inBytes), 0 at the end of
   the file, -1 when the game's own decoder has to do it (no native calls,
   memory the kernel cannot see, a sample rate it cannot take). Decodes on a
   helper core ahead of the game. */
int AmigaNC_Mp3Frame( const void *key, const unsigned char *src, int readIndex, int bytesRemaining, int rate,
	void *out, int *inBytes );
/* the file is about to go (or the stream to stop): no job may still read it */
void AmigaNC_Mp3Stop( void );
/* frames handed out, how many of the needed blocks were not ready (waited for
   or decoded on the spot), since the last call */
void AmigaNC_Mp3Stats( unsigned int *frames, unsigned int *waits, unsigned int *syncs );

/* the kernel's native time since the last call: 0 without a measurement */
int AmigaNC_SkinStats( unsigned int *calls, unsigned int *totalUs, unsigned int *maxUs );

/* a cheap clock in microseconds */
unsigned int AmigaNC_NowUs( void );

#ifdef __cplusplus
}
#endif

#endif
