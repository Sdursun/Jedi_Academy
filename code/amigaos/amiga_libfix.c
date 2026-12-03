/*
 * Workarounds for bugs in the C library (libnix, bebbo's amiga-gcc).
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <stdarg.h>
#include <stdio.h>
#include <limits.h>
#include <math.h>

#define STB_SPRINTF_IMPLEMENTATION
#define STB_SPRINTF_STATIC
#define STB_SPRINTF_NOUNALIGNED
#include "thirdparty/stb_sprintf.h"

/*
 * String formatting. libnix gets two things wrong that the engine, which
 * formats everything through vsprintf/vsnprintf (Com_sprintf, va,
 * Com_Printf, cvar values), trips over:
 *
 * - vsprintf does not terminate the string when the output is empty: it
 *   writes the terminator with fputc() after setting the buffer's space to
 *   the number of characters written, which is 0, so the fputc() finds the
 *   buffer full and drops it. PS_SetBaseFolder("") left stale stack bytes
 *   in botlib's basefolder and ui/menus.txt was looked up as
 *   "         /ui/menus.txt".
 *
 * - %f of a value that rounds up to the next power of ten from below 1
 *   comes out wrong: 0.9999999 prints as "0.1000000", not "1.000000"
 *   (tests/mathtest.c). Cvar_SetValue formats floats with %f, so such a
 *   value would be stored as 0.1.
 *
 * Both are replaced with stb_sprintf. libnix's sprintf and snprintf call
 * these two, so they are covered as well; printf/fprintf to files still
 * use libnix's formatter, which the engine only hands plain strings.
 */
int vsprintf(char *s, const char *format, va_list args)
{
	return stbsp_vsprintf(s, format, args);
}

int vsnprintf(char *s, size_t size, const char *format, va_list args)
{
	if (size > INT_MAX)
		size = INT_MAX;

	return stbsp_vsnprintf(s, (int)size, format, args);
}

/*
 * rand() and srand() as in Microsoft's C library, which the game was written
 * against: it assumes rand() returns 0..0x7fff (Q_irand shifts by 15,
 * random() divides by 0x7fff), while libnix's goes up to 0x7fffffff.
 * shared/qcommon/q_platform.h sets RAND_MAX to match.
 */
static unsigned long randseed = 1;

void srand(unsigned int seed)
{
	randseed = seed;
}

int rand(void)
{
	randseed = randseed * 214013UL + 2531011UL;
	return (int)((randseed >> 16) & 0x7fff);
}

/*
 * rint rounds to the nearest integer, ties to even. The libnix of the newer
 * toolchain (gcc 6.5.0b 20260819, built with -m68881) returned -2 for
 * rint(-2.6) (found in the RTCW port). Written with floor rather than the
 * FPU's fint, which the 68040 has to emulate.
 */
double rint(double x)
{
	double r, diff;

	/* 2^52 and above are whole already; this also passes on inf and NaN */
	if (!(x > -4503599627370496.0 && x < 4503599627370496.0))
		return x;

	r = floor(x);
	diff = x - r;
	if (diff > 0.5 || (diff == 0.5 && fmod(r, 2.0) != 0.0))
		r += 1.0;

	return (r == 0.0 && x < 0.0) ? -0.0 : r;
}

/*
 * libnix's float math functions (sqrtf, atan2f, asinf, rintf, cosf, ...)
 * come from its 68000 multilib even with -m68040: -m68040/-m68060 select
 * no FPU multilib. They are soft-float fdlibm code that returns the
 * result in d0, while code built for the FPU reads it from fp0 and gets
 * whatever was left there. gcc also turns float-typed calls like
 * "float y = sqrt(x)" into sqrtf, so the engine hit this all over
 * (VectorNormalize, vectoangles, ...): in the first hardware test the 3D
 * view came out rotated by 90 degrees and the player fell to death.
 * tests/mathtest.c showed cosf(0) returning 0.
 *
 * These replacements go through the double functions, which call the
 * system's mathieeedoub*.library and return in fp0. This file is built
 * with -fno-builtin, or gcc would turn "(float)sqrt(x)" straight back
 * into a call to sqrtf, i.e. into infinite recursion.
 */
float sqrtf(float x)          { return (float)__builtin_sqrt((double)x); }
float tanf(float x)           { return (float)tan(x); }
float asinf(float x)          { return (float)asin(x); }
float acosf(float x)          { return (float)acos(x); }
float atanf(float x)          { return (float)atan(x); }
float atan2f(float y, float x){ return (float)atan2(y, x); }

/*
 * sinf, cosf and floorf on the FPU. Through sin/cos/floor each call went to
 * mathieeedoubtrans.library (the 68040 has no fsin), and they are called a
 * lot: AngleVectors (6 per call: entities, bone matrices, particles, Pmove),
 * the scrolling texture coordinates (floorf): together ~2.5% of the frame
 * on the A1200 (pcsample, 0.1.133).
 *
 * The argument is reduced by multiples of pi/2 in double (fdlibm's two-part
 * pi/2), and sin/cos of the rest, |r| < pi/2, come from their Taylor series
 * to r^15 / r^16: off by less than 1e-11, far below a float's precision.
 * The quotient goes to an integer with a plain fmove.l, which rounds by the
 * FPCR (libnix leaves it at round toward zero; to nearest works as well: it
 * only makes |r| smaller). Arguments too large for that, and NaN, take the
 * library path as before.
 */
static inline long Amiga_FtoL(double d)
{
	long i;

	__asm__("fmove.l %1,%0" : "=d" (i) : "f" (d));
	return i;
}

static double Amiga_SinPoly(double r, double z)
{
	return r + r * z * (-1.0 / 6 + z * (1.0 / 120 + z * (-1.0 / 5040 + z * (1.0 / 362880
		+ z * (-1.0 / 39916800 + z * (1.0 / 6227020800.0 + z * (-1.0 / 1307674368000.0)))))));
}

static double Amiga_CosPoly(double z)
{
	return 1.0 + z * (-1.0 / 2 + z * (1.0 / 24 + z * (-1.0 / 720 + z * (1.0 / 40320
		+ z * (-1.0 / 3628800 + z * (1.0 / 479001600.0 + z * (-1.0 / 87178291200.0
		+ z * (1.0 / 20922789888000.0))))))));
}

#define AMIGA_PIO2_HI 1.57079632673412561417e+00
#define AMIGA_PIO2_LO 6.07710050650619224932e-11

/* sin and cos of d with one reduction (|d| < 1e9) */
static void Amiga_SinCos(double d, double *sn, double *cs)
{
	const long k = Amiga_FtoL(d * 0.63661977236758134);	// 2/pi
	const double r = (d - (double)k * AMIGA_PIO2_HI) - (double)k * AMIGA_PIO2_LO;
	const double z = r * r;
	const int q = k & 3;
	static const double sign[4] = { 1.0, 1.0, -1.0, -1.0 };
	double v[2];

	// quadrant q: sin = (s, c, -s, -c)[q], cos = (c, -s, -c, s)[q]; picked
	// through memory, not with branches (205 ns instead of 285 on the A1200)
	v[0] = Amiga_SinPoly(r, z);
	v[1] = Amiga_CosPoly(z);
	*sn = v[q & 1] * sign[q];
	*cs = v[(q & 1) ^ 1] * sign[(q + 1) & 3];
}

float sinf(float x)
{
	const double d = x;
	long k;
	double r, z;

	if (!(__builtin_fabs(d) < 1.0e9))
		return (float)sin(d);
	k = Amiga_FtoL(d * 0.63661977236758134);	// 2/pi
	r = (d - (double)k * AMIGA_PIO2_HI) - (double)k * AMIGA_PIO2_LO;
	z = r * r;
	switch (k & 3) {
	case 0:  return (float)Amiga_SinPoly(r, z);
	case 1:  return (float)Amiga_CosPoly(z);
	case 2:  return (float)-Amiga_SinPoly(r, z);
	default: return (float)-Amiga_CosPoly(z);
	}
}

float cosf(float x)
{
	const double d = x;
	long k;
	double r, z;

	if (!(__builtin_fabs(d) < 1.0e9))
		return (float)cos(d);
	k = Amiga_FtoL(d * 0.63661977236758134);
	r = (d - (double)k * AMIGA_PIO2_HI) - (double)k * AMIGA_PIO2_LO;
	z = r * r;
	switch (k & 3) {
	case 0:  return (float)Amiga_CosPoly(z);
	case 1:  return (float)-Amiga_SinPoly(r, z);
	case 2:  return (float)-Amiga_CosPoly(z);
	default: return (float)Amiga_SinPoly(r, z);
	}
}

/* For shared/qcommon/q_math.c's AngleVectors: sinf and cosf of one angle. */
void Amiga_SinCosf(float x, float *sn, float *cs)
{
	double s, c;

	if (!(__builtin_fabs((double)x) < 1.0e9)) {
		*sn = (float)sin(x);
		*cs = (float)cos(x);
		return;
	}
	Amiga_SinCos(x, &s, &c);
	*sn = (float)s;
	*cs = (float)c;
}

// From 2^23 on every float is an integer (and NaN/inf go back unchanged).
float floorf(float x)
{
	float f;

	if (!(__builtin_fabs(x) < 8388608.0f))
		return x;
	f = (float)Amiga_FtoL(x);	// toward zero or to nearest: off by at most one
	if (f > x)
		f -= 1.0f;
	return f == x ? x : f;		// keeps -0.0
}
float ceilf(float x)          { return (float)ceil(x); }
float rintf(float x)          { return (float)rint(x); }
float fabsf(float x)          { return x < 0 ? -x : x; }
float fmodf(float x, float y) { return (float)fmod(x, y); }
float powf(float x, float y)  { return (float)pow(x, y); }
float expf(float x)           { return (float)exp(x); }
float logf(float x)           { return (float)log(x); }
float log10f(float x)         { return (float)log10(x); }

/*
 * libnix's qsort compares its middle element with itself (when the scan
 * reaches it). The game's comparators assume, as MSVC's qsort guarantees,
 * that an element is never compared with itself: SV_QsortEntityNumbers
 * calls Com_Error("duplicated entity") on equal numbers, which ended the
 * first map right after it had loaded (build 0.1.8). Same algorithm as
 * libnix's, minus the self-comparison.
 */
static int QCompare(int (*compar)(const void *, const void *), const char *p, const char *q)
{
	return p == q ? 0 : compar(p, q);
}

void qsort(void *base, size_t nmemb, size_t size, int (*compar)(const void *, const void *))
{
	char *base2 = (char *)base;
	size_t i, a, b, c;

	while (nmemb > 1)
	{
		a = 0;
		b = nmemb - 1;
		c = (a + b) / 2;	/* middle element */
		for (;;)
		{
			while (QCompare(compar, &base2[size * c], &base2[size * a]) > 0)
				a++;
			while (QCompare(compar, &base2[size * c], &base2[size * b]) < 0)
				b--;
			if (a >= b)
				break;
			for (i = 0; i < size; i++)
			{
				char tmp = base2[size * a + i];
				base2[size * a + i] = base2[size * b + i];
				base2[size * b + i] = tmp;
			}
			if (c == a)	/* keep track of the middle element */
				c = b;
			else if (c == b)
				c = a;
			a++;
			b--;
		}
		b++;
		/* recurse into the smaller part, loop on the larger */
		if (b < nmemb - b)
		{
			qsort(base2, b, size, compar);
			base2 = &base2[size * b];
			nmemb = nmemb - b;
		}
		else
		{
			qsort(&base2[size * b], nmemb - b, size, compar);
			nmemb = b;
		}
	}
}

/*
 * gcc merges sin(x) and cos(x) of the same x into one cexp/cexpf call
 * (sincos via exp(i*x)), even with -fno-builtin-sin/-cos, and libnix's
 * cexp/cexpf return their result where gcc does not look for it. The game
 * module's AngleVectors did this (build 0.1.14): view axes came out about
 * 12 times too long, so the world was drawn magnified (blurred walls, a
 * white screen in the ship cockpit). Built here with -fno-builtin, so the
 * sin/cos calls below stay separate.
 */
double _Complex cexp(double _Complex z)
{
	double e = exp(__real__ z);
	double _Complex r;

	__real__ r = e * cos(__imag__ z);
	__imag__ r = e * sin(__imag__ z);
	return r;
}

float _Complex cexpf(float _Complex z)
{
	double e;
	float _Complex r;

	// gcc's sincos: no exp(0), one reduction (the sprites and RB_SurfaceEntity
	// rotate by an angle this way)
	if (__real__ z == 0.0f && __builtin_fabs((double)__imag__ z) < 1.0e9) {
		double sn, cs;

		Amiga_SinCos(__imag__ z, &sn, &cs);
		__real__ r = (float)cs;
		__imag__ r = (float)sn;
		return r;
	}
	e = exp((double)__real__ z);

	__real__ r = (float)(e * cos((double)__imag__ z));
	__imag__ r = (float)(e * sin((double)__imag__ z));
	return r;
}

/*
 * No locale.
 *
 * libstdc++ refers to __locale_mb_cur_max, which sits in libnix's setlocale.o;
 * that object's start-up code and every later setlocale() call (libstdc++
 * makes them when it sets up its own locale) take the decimal point from
 * locale.library. On a Turkish or German system it is a comma, and atof,
 * strtod and scanf then read ".5" as 0: menu colours lost their green, and
 * every "rgbGen const ( 0.75 0.75 0.75 )" in a shader became black (rocks
 * with a detail stage were drawn black). With these two here setlocale.o is
 * never linked and the decimal point stays a dot. tests/localetest.c shows
 * the effect.
 */
int __locale_mb_cur_max(void)
{
	return 1;
}

char *setlocale(int category, const char *locale)
{
	static char c[] = "C";

	(void)category;
	(void)locale;
	return c;
}

/*
 * No atexit().
 *
 * C++ registers the destructors of static objects inside functions with
 * atexit(), and libnix runs those from its exit list (priority 0), also on
 * _exit(). The game module and the renderer are linked in and have their
 * data put back to its first state at every load (amiga_modules.cpp): after
 * a loadgame such a destructor ran on an object that no longer existed and
 * the machine reset on the way out (found with -exitlog: the last line was
 * "exit list: priority 1"). Nothing here needs destructors at exit, the
 * global ones are skipped as well (main); libnix frees the memory and closes
 * the files. The layer's own exit work is on Amiga_AtExit's list instead.
 */
int atexit(void (*func)(void))
{
	(void)func;
	return 0;
}
