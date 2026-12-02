/*
 * Jedi Academy (AmigaOS port), nativecall build (NC=1): the only file of the
 * game with the SDK's 68k API (nativecall/nativecall.h). See amiga_nc.h.
 *
 * Compiled on the OS side (no -malign-int); the structures it shares with
 * the kernels are all 32-bit fields (NC_CHECK_SIZE in ja_kernels.h).
 */

#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <exec/execbase.h>
#include <proto/exec.h>

#include <nativecall/nativecall.h>

#include "ja_kernels.h"
#include "amiga_nc.h"

/* amiga_main.cpp: the layer's own exit list (libnix's atexit does nothing in
   this port, amiga_libfix.c; ncsupport.c's own atexit would never run) */
extern void Amiga_AtExitC( void ( *fn )( void ) );

static struct NCKernels *kernels;
static int tried;
static struct JASkinParams *skinParams;

/* What AmigaNC_Alloc gave out, freed at exit (nc_alloc memory is not the
   process's: it would stay allocated). Each block has a cache line (64
   bytes) of nothing on both sides and starts on one: a helper core's dirty
   line must never also hold memory the GPU writes (see AmigaNC_Skin). */
#define NC_BLOCKS	16
#define NC_LINE		64
static struct { void *mem; unsigned int size; } blocks[NC_BLOCKS];

static void AmigaNC_Close( void )
{
	int i;

	if ( kernels ) {
		AmigaNC_Mp3Stop();
		for ( i = 0; i < NC_BLOCKS; i++ ) {
			if ( blocks[i].mem ) {
				nc_free( blocks[i].mem, blocks[i].size );
				blocks[i].mem = NULL;
			}
		}
		if ( skinParams ) {
			nc_free( skinParams, sizeof( *skinParams ) );
			skinParams = NULL;
		}
		nc_close( kernels );
		kernels = NULL;
	}
}

static struct NCKernels *AmigaNC_Get( void )
{
	if ( !tried ) {
		tried = 1;
		kernels = nc_open( &ja_kernels );
		if ( kernels ) {
			skinParams = (struct JASkinParams *)nc_alloc( sizeof( *skinParams ) );
			if ( !skinParams ) {
				nc_close( kernels );
				kernels = NULL;
				return NULL;
			}
			Amiga_AtExitC( AmigaNC_Close );
		}
	}
	return kernels;
}

int AmigaNC_Available( void )
{
	return AmigaNC_Get() != NULL;
}

int AmigaNC_IsNative( void )
{
	struct NCKernels *k = AmigaNC_Get();

	return k && nc_is_native( k );
}

unsigned int AmigaNC_Cores( void )
{
	struct NCKernels *k = AmigaNC_Get();

	return k ? nc_cores( k ) : 0;
}

const char *AmigaNC_Where( void )
{
	struct NCKernels *k = AmigaNC_Get();

	if ( !k ) {
		return "not available";
	}
	if ( !nc_is_native( k ) ) {
		return "68k code";
	}
	return "native";
}

void *AmigaNC_Alloc( unsigned int size )
{
	unsigned int total = ( ( size + NC_LINE - 1 ) & ~( NC_LINE - 1 ) ) + 3 * NC_LINE;
	unsigned char *mem;
	int i;

	if ( !AmigaNC_Get() ) {
		return NULL;
	}
	for ( i = 0; i < NC_BLOCKS && blocks[i].mem; i++ ) {
	}
	if ( i == NC_BLOCKS || !( mem = (unsigned char *)nc_alloc( total ) ) ) {
		return NULL;
	}
	blocks[i].mem = mem;
	blocks[i].size = total;
	return (void *)( ( (unsigned int)mem + 2 * NC_LINE - 1 ) & ~( NC_LINE - 1 ) );
}

int AmigaNC_AddrOk( const void *p, unsigned int size )
{
	return nc_addr_ok( p, size ) ? 1 : 0;
}

/*
With the helper cores (nc_run_mp) the output may stay in their own caches
as dirty lines: the 68k reads it right (the hypervisor puts a barrier at the
end), but a whole-cache CPUSHA (CacheClearE(0, ~0, ...), which VulkanV3D
does around each GPU job) cleans only the 68k's core in Emu68 (set/way),
and such a line written back later would overwrite whatever else is in it.
jasp_vk_nc reset the A1200 twice with nc_run_mp (2026-11-28; the reason is
the NativeARM agent's reading of the code, not proven). So: the output is
cleaned by address after the call (that reaches every core), and the blocks
share no line with other memory (AmigaNC_Alloc). mp 0: only the 68k's core
(nc_run), no such lines at all.
*/
int AmigaNC_Skin( const amigaSkinJob_t *jobs, unsigned int count, int mode, void *out, unsigned int outSize )
{
	struct NCKernels *k = AmigaNC_Get();

	if ( !k || !count ) {
		return k != NULL;
	}
	skinParams->range.from = 0;
	skinParams->range.to = count;
	skinParams->jobs = (NC_U32)jobs;
	if ( mode == AMIGANC_68K || !nc_is_native( k ) ) {
		nc_run_68k( k, NCK_skin, skinParams, 0, count );
		return 1;
	}
	if ( mode == AMIGANC_ONECORE ) {
		nc_run( k, NCK_skin, skinParams, 0, count );
	} else {
		nc_run_mp( k, NCK_skin, skinParams, sizeof( *skinParams ), 0, count );
		if ( out && outSize ) {
			CacheClearE( out, outSize, CACRF_ClearD );
		}
	}
	return nc_status( k ) == NC_ST_OK;
}

int AmigaNC_Nop( void )
{
	struct NCKernels *k = AmigaNC_Get();

	if ( !k ) {
		return 0;
	}
	nc_call( k, NCK_nop, skinParams );
	return !nc_is_native( k ) || nc_status( k ) == NC_ST_OK;
}

/* ---- music ----------------------------------------------------------- */

/*
Two blocks of JA_MP3_FRAMES frames: the game takes frames from the current
one while the next is decoded by a helper core (nc_start_mp); when the
current one is used up the next one becomes current and the one after it
is started. A stream that moves somewhere else than where the last frame
left it (a seek, a rewind, another stream) starts the decoder again there.
*/
typedef struct {
	struct JAMp3Params	*p;
	struct JAMp3Result	*r;
	unsigned char		*out;
	struct NCJob		job;
	int					pending;	/* started, not waited for */
	int					valid;		/* r holds a finished block */
	unsigned int		next;		/* next frame to hand out */
} mp3block_t;

static mp3block_t		mp3b[2];
static void				*mp3State;
static int				mp3Cur, mp3Failed;
static const void		*mp3Key;
static const unsigned char *mp3Src;
static unsigned int		mp3Expect, mp3End, mp3NextPos, mp3Reset;
static int				mp3Ended;
static unsigned int		mp3StatFrames, mp3StatWaits, mp3StatSyncs;

static int Mp3Setup( void )
{
	int i;

	if ( mp3State ) {
		return 1;
	}
	if ( mp3Failed ) {
		return 0;
	}
	mp3State = AmigaNC_Alloc( JA_MP3_STATE );
	for ( i = 0; i < 2; i++ ) {
		mp3b[i].p = (struct JAMp3Params *)AmigaNC_Alloc( sizeof( struct JAMp3Params ) );
		mp3b[i].r = (struct JAMp3Result *)AmigaNC_Alloc( sizeof( struct JAMp3Result ) );
		mp3b[i].out = (unsigned char *)AmigaNC_Alloc( JA_MP3_FRAMES * JA_MP3_FRAMEOUT );
		if ( !mp3b[i].p || !mp3b[i].r || !mp3b[i].out ) {
			mp3State = NULL;
		}
	}
	if ( !mp3State ) {
		mp3Failed = 1;
		return 0;
	}
	return 1;
}

static void Mp3Wait( mp3block_t *b )
{
	if ( b->pending ) {
		nc_wait( kernels, &b->job );
		b->pending = 0;
		b->valid = nc_status( kernels ) == NC_ST_OK;
		b->next = 0;
	}
}

void AmigaNC_Mp3Stop( void )
{
	if ( mp3State ) {
		Mp3Wait( &mp3b[0] );
		Mp3Wait( &mp3b[1] );
		mp3b[0].valid = mp3b[1].valid = 0;
	}
	mp3Key = NULL;
	mp3Src = NULL;
}

/* the block after the current one, from mp3NextPos */
static void Mp3Start( mp3block_t *b, int async )
{
	struct JAMp3Params *p = b->p;

	p->range.from = 0;
	p->range.to = 1;
	p->state = (NC_U32)mp3State;
	p->in = (NC_U32)mp3Src;
	p->inPos = mp3NextPos;
	p->inEnd = mp3End;
	p->out = (NC_U32)b->out;
	p->reset = mp3Reset;
	p->result = (NC_U32)b->r;
	mp3Reset = 0;
	b->valid = 0;
	b->next = 0;
	if ( async ) {
		nc_start_mp( kernels, &b->job, NCK_mp3, p, sizeof( *p ), 0, 1 );
		b->pending = 1;
	} else {
		nc_call( kernels, NCK_mp3, p );
		b->pending = 0;
		b->valid = nc_status( kernels ) == NC_ST_OK;
	}
}

int AmigaNC_Mp3Frame( const void *key, const unsigned char *src, int readIndex, int bytesRemaining, int rate,
	void *out, int *inBytes )
{
	mp3block_t *b;
	unsigned int n;

	if ( bytesRemaining <= 0 ) {
		return 0;
	}
	if ( !AmigaNC_Get() || !nc_is_native( kernels ) || !Mp3Setup() ) {
		return -1;
	}
	if ( key != mp3Key || src != mp3Src || (unsigned int)readIndex != mp3Expect
		|| (unsigned int)( readIndex + bytesRemaining ) != mp3End ) {
		/* somewhere new: start again there */
		AmigaNC_Mp3Stop();
		if ( !nc_addr_ok( src, readIndex + bytesRemaining ) ) {
			return -1;
		}
		mp3Key = key;
		mp3Src = src;
		mp3Expect = readIndex;
		mp3End = readIndex + bytesRemaining;
		mp3NextPos = readIndex;
		mp3Reset = 1;
		mp3Ended = 0;
		mp3Cur = 0;
		Mp3Start( &mp3b[0], 0 );
		mp3StatSyncs++;
		if ( !mp3b[0].valid || mp3b[0].r->status < 0 ) {
			AmigaNC_Mp3Stop();
			return -1;		/* the game's decoder takes it from here */
		}
		mp3NextPos = mp3b[0].r->endPos;
		mp3Ended = mp3b[0].r->status != 0;
		if ( !mp3Ended ) {
			Mp3Start( &mp3b[1], 1 );
		}
	}

	b = &mp3b[mp3Cur];
	if ( !b->valid || b->next >= b->r->frames ) {
		/* this block is used up: the next one */
		mp3block_t *other = &mp3b[mp3Cur ^ 1];

		if ( mp3Ended && !other->pending ) {
			return 0;
		}
		if ( other->pending ) {
			if ( !nc_done( kernels, &other->job ) ) {
				mp3StatWaits++;
			}
			Mp3Wait( other );
		} else {
			Mp3Start( other, 0 );
			mp3StatSyncs++;
		}
		if ( !other->valid ) {
			AmigaNC_Mp3Stop();
			return -1;
		}
		mp3Cur ^= 1;
		b = other;
		mp3NextPos = b->r->endPos;
		mp3Ended = b->r->status != 0;
		if ( !mp3Ended ) {
			Mp3Start( &mp3b[mp3Cur ^ 1], 1 );
		}
		if ( !b->r->frames ) {
			return 0;
		}
	}

	n = b->r->outBytes[b->next];
	memcpy( out, b->out + b->next * JA_MP3_FRAMEOUT, n );
	*inBytes = (int)b->r->inBytes[b->next];
	b->next++;
	mp3Expect = readIndex + *inBytes;
	mp3StatFrames++;
	return (int)n;
}

void AmigaNC_Mp3Stats( unsigned int *frames, unsigned int *waits, unsigned int *syncs )
{
	*frames = mp3StatFrames;
	*waits = mp3StatWaits;
	*syncs = mp3StatSyncs;
	mp3StatFrames = mp3StatWaits = mp3StatSyncs = 0;
}

int AmigaNC_SkinStats( unsigned int *calls, unsigned int *totalUs, unsigned int *maxUs )
{
	struct NCKernels *k = AmigaNC_Get();
	struct NCKernelStats s;

	if ( !k || !nc_stats( k, NCK_skin, &s, TRUE ) ) {
		return 0;
	}
	*calls = s.calls;
	*totalUs = s.total_us;
	*maxUs = s.max_us;
	return 1;
}

unsigned int AmigaNC_NowUs( void )
{
	return nc_now_us();
}
