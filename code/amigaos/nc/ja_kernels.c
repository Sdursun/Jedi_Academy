/*
 * Jedi Academy (AmigaOS port), nativecall build: the kernels (ja_kernels.h).
 * Compiled three times: for the Pi (ja.narm), for the PC under WinUAE
 * (ja.nx64) and for the 68k (the fallback, linked into the program).
 *
 * Data behind NC_PTR is big-endian (the 68k's): read and written through
 * NC_GETF / NC_GET32 / NC_PUTF, which cost nothing on the Pi and the 68k and
 * swap on the PC.
 */

#include "ja_kernels.h"

/* minimp3 (CC0), for the Pi and the PC only (the 68k keeps the game's own
   decoder): plain C, its NEON code gives wrong samples on big-endian
   aarch64 (OpenMoHAA). Its structures are its own: the PC's byte order for
   them (NC_LOCAL_STRUCTS, kernel.h). */
#if defined(__aarch64__) || defined(__x86_64__)
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
NC_LOCAL_STRUCTS_BEGIN
#include "minimp3.h"
NC_LOCAL_STRUCTS_END
typedef char ja_mp3_state_fits[sizeof( mp3dec_t ) <= JA_MP3_STATE ? 1 : -1];
#define JA_HAVE_MP3 1
#endif

/* rd-common/mdx_format.h */
#define G2_BITS_PER_BONEREF         5
#define G2_BONEWEIGHT_TOPBITS_SHIFT ( ( G2_BITS_PER_BONEREF * 4 ) - 8 )
#define G2_BONEWEIGHT_TOPBITS_AND   0x300
#define G2_BONEWEIGHT_RECIPROCAL    ( 1.0f / 1023.0f )

static float Weight( NC_U32 packed, const NC_U8 *weights, int k )
{
    int w = weights[k] | ( ( packed >> ( G2_BONEWEIGHT_TOPBITS_SHIFT + k * 2 ) ) & G2_BONEWEIGHT_TOPBITS_AND );

    return G2_BONEWEIGHT_RECIPROCAL * (float)w;
}

/* m: 12 floats, row r at m[r * 4] */
static void Matrix( const float *from, float *m )
{
    int i;

    for ( i = 0; i < 12; i++ ) {
        m[i] = NC_GETF( &from[i] );
    }
}

/* RB_SurfaceGhoul's loop (tr_ghoul2.cpp), the same arithmetic in the same
   order: normal through the first bone; position through 1, 2 (lerp) or
   3-4 weighted bones, the last weight being 1 - the others. */
static void SkinJob( const struct JASkinJob *job )
{
    const struct JAG2Vertex *v = NC_PTR( const struct JAG2Vertex, job->verts );
    const float *bones = NC_PTR( const float, job->bones );
    const NC_U32 numVerts = job->numVerts;
    float *outXyz = NC_PTR( float, job->out );
    float *outNormal = outXyz + numVerts * 4;
    NC_U32 j;

    for ( j = 0; j < numVerts; j++, v++, outXyz += 4, outNormal += 4 ) {
        const NC_U32 packed = v->packed;   /* (structures of the header: read as they are, see kernel.h) */
        const int numWeights = (int)( packed >> 30 ) + 1;
        NC_U8 weights[4];
        float n[3], c[3], b[12], x, y, z;
        int k;

        /* (no address of a field of the header's structures: the x64 build swaps them) */
        weights[0] = v->weights[0];
        weights[1] = v->weights[1];
        weights[2] = v->weights[2];

        n[0] = v->normal[0];
        n[1] = v->normal[1];
        n[2] = v->normal[2];
        c[0] = v->xyz[0];
        c[1] = v->xyz[1];
        c[2] = v->xyz[2];

        Matrix( bones + ( packed & 31 ) * 12, b );
        NC_PUTF( &outNormal[0], b[0] * n[0] + b[1] * n[1] + b[2] * n[2] );
        NC_PUTF( &outNormal[1], b[4] * n[0] + b[5] * n[1] + b[6] * n[2] );
        NC_PUTF( &outNormal[2], b[8] * n[0] + b[9] * n[1] + b[10] * n[2] );
        NC_PUTF( &outNormal[3], 0.0f );

        x = b[0] * c[0] + b[1] * c[1] + b[2] * c[2] + b[3];
        y = b[4] * c[0] + b[5] * c[1] + b[6] * c[2] + b[7];
        z = b[8] * c[0] + b[9] * c[1] + b[10] * c[2] + b[11];

        if ( numWeights > 1 ) {
            float w = Weight( packed, weights, 0 );

            if ( numWeights == 2 ) {
                float b2[12], x2, y2, z2;

                Matrix( bones + ( ( packed >> G2_BITS_PER_BONEREF ) & 31 ) * 12, b2 );
                x2 = b2[0] * c[0] + b2[1] * c[1] + b2[2] * c[2] + b2[3];
                y2 = b2[4] * c[0] + b2[5] * c[1] + b2[6] * c[2] + b2[7];
                z2 = b2[8] * c[0] + b2[9] * c[1] + b2[10] * c[2] + b2[11];
                x = w * ( x - x2 ) + x2;
                y = w * ( y - y2 ) + y2;
                z = w * ( z - z2 ) + z2;
            } else {
                float total = w;

                x *= w;
                y *= w;
                z *= w;
                for ( k = 1; k < numWeights; k++ ) {
                    if ( k < numWeights - 1 ) {
                        w = Weight( packed, weights, k );
                        total += w;
                    } else {
                        w = 1.0f - total;
                    }
                    Matrix( bones + ( ( packed >> ( G2_BITS_PER_BONEREF * k ) ) & 31 ) * 12, b );
                    x += w * ( b[0] * c[0] + b[1] * c[1] + b[2] * c[2] + b[3] );
                    y += w * ( b[4] * c[0] + b[5] * c[1] + b[6] * c[2] + b[7] );
                    z += w * ( b[8] * c[0] + b[9] * c[1] + b[10] * c[2] + b[11] );
                }
            }
        }
        NC_PUTF( &outXyz[0], x );
        NC_PUTF( &outXyz[1], y );
        NC_PUTF( &outXyz[2], z );
        NC_PUTF( &outXyz[3], 0.0f );
    }
}

NC_KERNEL(skin)
{
    const struct JASkinParams *p = params;
    const struct JASkinJob *jobs = NC_PTR( const struct JASkinJob, p->jobs );
    NC_U32 i;

    for ( i = p->range.from; i < p->range.to; i++ ) {
        SkinJob( &jobs[i] );
    }
    return 0;
}

/* nothing: the cost of a call alone, and a test of the call itself */
NC_KERNEL(nop)
{
    (void)params;
    return 0;
}

/* JAMp3Params / JAMp3Result in ja_kernels.h. Natively only: the 68k keeps the
   game's own decoder (AmigaNC_Mp3Frame says so). */
NC_KERNEL(mp3)
{
#ifdef JA_HAVE_MP3
    const struct JAMp3Params *p = params;
    struct JAMp3Result *r = NC_PTR(struct JAMp3Result, p->result);
    mp3dec_t *dec = NC_PTR(mp3dec_t, p->state);
    const unsigned char *in = NC_PTR(const unsigned char, p->in);
    short *out = NC_PTR(short, p->out);
    const NC_U32 end = p->inEnd, rate = p->rate;
    NC_U32 pos = p->inPos, frames = 0, skipped = 0;
    NC_S32 status = 0;

    if (p->reset) {
        mp3dec_init(dec);
    }
    while (frames < JA_MP3_FRAMES) {
        mp3dec_frame_info_t info;
        short *o = out + frames * (JA_MP3_FRAMEOUT / 2);
        int samples, i, n;

        if (pos >= end) {
            status = 1;
            break;
        }
        samples = mp3dec_decode_frame(dec, in + pos, (int)(end - pos), o, &info);
        if (!info.frame_bytes) {
            status = 1;
            break;
        }
        pos += info.frame_bytes;
        if (!samples) {
            skipped += info.frame_bytes;     /* counted with the next frame */
            continue;
        }
        if ((NC_U32)info.hz == rate * 2) {
            if (info.channels == 2) {
                for (i = 0; i < samples / 2; i++) {
                    o[i * 2] = (short)((o[i * 4] + o[i * 4 + 2]) / 2);
                    o[i * 2 + 1] = (short)((o[i * 4 + 1] + o[i * 4 + 3]) / 2);
                }
            } else {
                for (i = 0; i < samples / 2; i++) {
                    o[i] = (short)((o[i * 2] + o[i * 2 + 1]) / 2);
                }
            }
            samples /= 2;
        } else if ((NC_U32)info.hz != rate) {
            status = -1;
            break;
        }
        if (info.channels == 1) {
            for (i = samples - 1; i >= 0; i--) {
                o[i * 2] = o[i * 2 + 1] = o[i];
            }
        }
        n = samples * 2;
#ifdef NC_X64
        for (i = 0; i < n; i++) {
            NC_PUT16(&o[i], (NC_U16)o[i]);
        }
#endif
        r->inBytes[frames] = info.frame_bytes + skipped;
        r->outBytes[frames] = (NC_U32)n * 2;
        skipped = 0;
        frames++;
    }
    r->status = status;
    r->frames = frames;
    r->endPos = pos;
    return 1;
#else
    (void)params;
    return 0;
#endif
}

NC_MODULE(ja, JA_KERNELS)
