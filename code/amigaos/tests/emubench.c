/*
 * emubench: what single 68k instructions cost on the CPU this runs on
 * (written to see how Emu68's JIT treats FPU code; nanoseconds per
 * instruction, minus the loop).
 *
 *   emubench [seconds per test]
 *
 * Build (from code/amigaos):
 *   m68k-amigaos-gcc -O2 -m68040 -m68881 -noixemul -o emubench tests/emubench.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <proto/exec.h>
#include <proto/dos.h>

static double now( void )
{
	struct DateStamp ds;
	DateStamp( &ds );
	return ds.ds_Days * 86400.0 + ds.ds_Minute * 60.0 + ds.ds_Tick / 50.0;
}

static float	mem[16] = { 1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6.5f, 7.5f, 8.5f };
static unsigned char bytes[64];

#define R8( x ) x x x x x x x x

/* each body runs 8 times per loop pass; n passes */
#define BENCH( name, body, ... ) \
static void name( unsigned long n ) \
{ \
	float *m = mem; \
	unsigned char *b = bytes; \
	__asm__ __volatile__( \
		"fmove.s #0r1.0001,%%fp0\n\t" \
		"fmove.s #0r2.5,%%fp2\n\t" \
		"fmove.s #0r0.9999,%%fp1\n\t" \
		"moveq #100,%%d1\n\t" \
		"1:\n\t" \
		R8( body ) \
		"subq.l #1,%0\n\t" \
		"bne.w 1b\n\t" \
		: "+d" ( n ) : "a" ( m ), "a" ( b ) : "d0", "d1", "d2", "fp0", "fp1", "fp2", "cc", "memory" ); \
}

BENCH( b_empty, "" )
BENCH( b_add, "add.l %%d1,%%d0\n\t" )
BENCH( b_fmulx, "fmul.x %%fp1,%%fp0\n\t" )
BENCH( b_fsmulx, "fsmul.x %%fp1,%%fp0\n\t" )
BENCH( b_fsmuls_mem, "fsmul.s (%1),%%fp0\n\t" )
BENCH( b_fsadd, "fsadd.x %%fp1,%%fp0\n\t" )
BENCH( b_fmove_load, "fmove.s 4(%1),%%fp2\n\t" )
BENCH( b_fmove_store, "fmove.s %%fp1,8(%1)\n\t" )
BENCH( b_fmove_rr, "fmove.x %%fp1,%%fp2\n\t" )
BENCH( b_f2i, "fmove.l %%fp1,%%d0\n\t" )
BENCH( b_i2f, "fmove.l %%d1,%%fp2\n\t" )
BENCH( b_fpcr_rd, "fmove.l %%fpcr,%%d0\n\t" )
BENCH( b_fpcr_wr, "fmove.l %%fpcr,%%d0\n\tfmove.l %%d0,%%fpcr\n\t" )
BENCH( b_f2i_gcc, "fmove.l %%fpcr,%%d0\n\tmoveq #16,%%d2\n\tor.l %%d0,%%d2\n\tand.w #-33,%%d2\n\tfmove.l %%d2,%%fpcr\n\tfmove.l %%fp1,%%d2\n\tfmove.l %%d0,%%fpcr\n\t" )
BENCH( b_bcc, "cmp.l #50,%%d1\n\tble.s 2f\n\tmoveq #100,%%d1\n\t2:\n\t" )
BENCH( b_fbcc, "fcmp.x %%fp1,%%fp0\n\tfble 3f\n\tnop\n\t3:\n\t" )
BENCH( b_fabs, "fabs.x %%fp1,%%fp2\n\t" )
BENCH( b_fsqrt, "fsqrt.x %%fp1,%%fp2\n\t" )
BENCH( b_fdiv, "fsdiv.x %%fp1,%%fp2\n\t" )
BENCH( b_store_b, "move.b %%d1,(%2)\n\t" )
BENCH( b_store_l, "move.l %%d1,4(%2)\n\t" )
BENCH( b_ftst, "ftst.x %%fp1\n\t" )
BENCH( b_fmovesd, "fmove.s %%fp1,%%d0\n\t" )
BENCH( b_swap, "swap %%d0\n\t" )
BENCH( b_notb, "not.b %%d0\n\t" )
BENCH( b_lslv, "lsl.l %%d2,%%d0\n\t" )
BENCH( b_lsli, "lsl.l #8,%%d0\n\t" )
BENCH( b_subx, "subx.l %%d0,%%d0\n\t" )
BENCH( b_andi, "and.l #16711680,%%d0\n\t" )
BENCH( b_clrw, "clr.w %%d0\n\t" )
BENCH( b_stack, "move.l %%d1,-4(%%sp)\n\tor.l -4(%%sp),%%d0\n\t" )
BENCH( b_bcc_t, "cmp.l #150,%%d1\n\tble.s 4f\n\tmoveq #100,%%d1\n\t4:\n\t" )
BENCH( b_fmovesd2, "fmove.s %%fp1,%%d0\n\tfsmul.s %%d0,%%fp2\n\t" )
BENCH( b_cvtchain, "fsmul.x %%fp1,%%fp2\n\tfmove.l %%fp2,%%d0\n\tfmove.l %%d0,%%fp2\n\t" )

typedef void ( *bench_t )( unsigned long );

static double run( bench_t f, double secs )
{
	unsigned long n = 1 << 16;
	for ( ;; ) {
		double t0 = now(), t;
		f( n );
		t = now() - t0;
		if ( t >= secs ) {
			return t * 1e9 / ( (double)n * 8 );
		}
		n *= ( t < secs / 8 ) ? 8 : 2;
	}
}

int main( int argc, char **argv )
{
	static const struct { const char *name; bench_t f; } tests[] = {
		{ "empty loop", b_empty },
		{ "add.l d,d", b_add },
		{ "fmul.x fp,fp", b_fmulx },
		{ "fsmul.x fp,fp", b_fsmulx },
		{ "fsmul.s (a),fp", b_fsmuls_mem },
		{ "fsadd.x fp,fp", b_fsadd },
		{ "fmove.s (a),fp", b_fmove_load },
		{ "fmove.s fp,(a)", b_fmove_store },
		{ "fmove.x fp,fp", b_fmove_rr },
		{ "fmove.l fp,d", b_f2i },
		{ "fmove.l d,fp", b_i2f },
		{ "fmove.s fp,d", b_fmovesd },
		{ "fmove.l fpcr,d", b_fpcr_rd },
		{ "fpcr read+write", b_fpcr_wr },
		{ "gcc (long)f", b_f2i_gcc },
		{ "cmp+bcc", b_bcc },
		{ "fcmp+fbcc", b_fbcc },
		{ "ftst", b_ftst },
		{ "fabs.x", b_fabs },
		{ "fsqrt.x", b_fsqrt },
		{ "fsdiv.x", b_fdiv },
		{ "move.b d,(a)", b_store_b },
		{ "move.l d,(a)", b_store_l },
		{ "swap", b_swap },
		{ "not.b", b_notb },
		{ "lsl.l d,d", b_lslv },
		{ "lsl.l #8,d", b_lsli },
		{ "subx.l", b_subx },
		{ "and.l #imm", b_andi },
		{ "clr.w", b_clrw },
		{ "st+or stack", b_stack },
		{ "cmp+bcc taken", b_bcc_t },
		{ "fmove.s fp,d+mul d", b_fmovesd2 },
		{ "fmul,f2i,i2f chain", b_cvtchain },
	};
	double secs = argc > 1 ? atoi( argv[1] ) : 1.0;
	double base;
	unsigned i;

	base = run( b_empty, secs );
	printf( "%-18s %7.3f ns per pass/8\n", "empty loop", base );
	for ( i = 1; i < sizeof( tests ) / sizeof( tests[0] ); i++ ) {
		double t = run( tests[i].f, secs );
		printf( "%-18s %7.3f ns  (%.3f - loop)\n", tests[i].name, t, t - base );
	}
	return 0;
}
