/*
 * Jedi Academy (AmigaOS port), nativecall build (NC=1): kernels that run on
 * the PiStorm's ARM cores (emu68-native-call SDK, Project/NativeARM), on the
 * PC's x64 cores under WinUAE, or as 68k code anywhere else.
 *
 * skin: the vertexes of every Ghoul2 surface of a draw list (characters,
 * weapons) through their bones, in one call for all of them. The 68k side
 * (rd-vanilla/tr_ghoul2.cpp, RB_AmigaSkinBatch) evaluates the bones each
 * surface uses and copies their matrices next to each other; a job is one
 * surface: its vertexes in the model (big-endian, as loaded), its matrices,
 * where its positions and normals go. RB_SurfaceGhoul then copies them into
 * tess.xyz / tess.normal (both vec4 arrays: memcpy).
 */

#ifndef JA_KERNELS_H
#define JA_KERNELS_H

#include <nativecall/kernel.h>

/* mdxmVertex_t (rd-common/mdx_format.h), 32 bytes */
struct JAG2Vertex
{
    float  normal[3];
    float  xyz[3];
    NC_U32 packed;      /* uiNmWeightsAndBoneIndexes */
    NC_U8  weights[4];  /* BoneWeightings */
};

/* one surface */
struct JASkinJob
{
    NC_U32 verts;       /* const struct JAG2Vertex * (the model) */
    NC_U32 numVerts;
    NC_U32 bones;       /* const float [numBoneRefs][12]: the surface's bone references, in order */
    NC_U32 out;         /* float [numVerts][4] positions, then float [numVerts][4] normals */
};

struct JASkinParams
{
    struct NCRange range;   /* jobs [from, to) */
    NC_U32 jobs;            /* const struct JASkinJob * */
};

/*
 * mp3: the music (client/snd_dma.cpp, the background track), frame after
 * frame from a whole file in memory, on a helper core while the game goes
 * on (amiga_nc.c, AmigaNC_Mp3Frame; client/cl_mp3.cpp, MP3Stream_Decode).
 * Output: 16-bit stereo at "rate" (a file at twice that rate is halved, a
 * mono one doubled), the in and out bytes of each frame, so that the 68k
 * can keep the stream's counters as the game's own decoder does.
 */
#define JA_MP3_FRAMES   32
#define JA_MP3_STATE    16384   /* bytes for minimp3's mp3dec_t */
#define JA_MP3_FRAMEOUT 4608    /* bytes of one frame's output at most */

struct JAMp3Params
{
    struct NCRange range;   /* [0, 1) */
    NC_U32 state;           /* JA_MP3_STATE bytes */
    NC_U32 in;              /* the file */
    NC_U32 inPos;           /* where to start */
    NC_U32 inEnd;           /* where the data ends */
    NC_U32 out;             /* JA_MP3_FRAMES * JA_MP3_FRAMEOUT bytes */
    NC_U32 rate;            /* the mix's rate */
    NC_U32 reset;           /* 1: the decoder starts afresh (a new file, a seek) */
    NC_U32 result;          /* struct JAMp3Result * */
};

struct JAMp3Result
{
    NC_S32 status;          /* 0 more to come, 1 the file ended, -1 a rate the game cannot take */
    NC_U32 frames;
    NC_U32 endPos;
    NC_U32 unused;
    NC_U32 inBytes[JA_MP3_FRAMES];
    NC_U32 outBytes[JA_MP3_FRAMES];
};

NC_CHECK_SIZE(struct JAMp3Params, 40)
NC_CHECK_SIZE(struct JAMp3Result, 16 + 8 * JA_MP3_FRAMES)

NC_CHECK_SIZE(struct JAG2Vertex, 32)
NC_CHECK_OFFSET(struct JAG2Vertex, packed, 24)
NC_CHECK_SIZE(struct JASkinJob, 16)
NC_CHECK_SIZE(struct JASkinParams, 12)

#define JA_KERNELS(K) \
    K(skin) \
    K(nop) \
    K(mp3)

NC_DECLARE(ja, JA_KERNELS)

#endif
