/*
 * Where does leaving the program go wrong? ("-exitlog" on the command line)
 *
 * After main() libnix runs its exit list: the functions its parts registered
 * with ADD2EXIT (atexit functions, C++ destructors, stdio, malloc, the
 * libraries it opened, the stack swap), ordered by priority. A machine that
 * resets in there leaves no trace. This file puts markers on that list at a
 * range of priorities; each appends a line to PROGDIR:jaexit.log, opening
 * dos.library itself and closing the file again, so the last line names the
 * last stage that was reached.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <exec/exec.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <stabs.h>

int amiga_exitlog;

/* dos.library by hand: libnix's own DOSBase may already be closed, and its
   inline macros would use that one. */
static void Mark(const char *text)
{
	struct Library *dos;
	BPTR f;
	int len;

	if (!amiga_exitlog)
		return;

	dos = OpenLibrary((CONST_STRPTR)"dos.library", 37);
	if (!dos)
		return;

	for (len = 0; text[len]; len++)
		;

#define DOSCALL3(off, a, b, c) ({ \
	register LONG _d1 __asm("d1") = (LONG)(a); register LONG _d2 __asm("d2") = (LONG)(b); \
	register LONG _d3 __asm("d3") = (LONG)(c); register struct Library *_a6 __asm("a6") = dos; \
	register LONG _r __asm("d0"); \
	__asm volatile ("jsr %%a6@(" #off ")" : "=r"(_r) : "r"(_d1), "r"(_d2), "r"(_d3), "r"(_a6) : "a0", "a1", "d1", "cc", "memory"); \
	_r; })

	/* Open(name, MODE_READWRITE) -30, Seek(f, 0, OFFSET_END) -66,
	   Write(f, buf, len) -48, Close(f) -36 */
	f = (BPTR)DOSCALL3(-30, "PROGDIR:jaexit.log", MODE_READWRITE, 0);
	if (f)
	{
		DOSCALL3(-66, f, 0, OFFSET_END);
		DOSCALL3(-48, f, text, len);
		DOSCALL3(-36, f, 0, 0);
	}

	CloseLibrary(dos);
}

void Amiga_ExitMark(const char *text)
{
	Mark(text);
}

#define MARKER(name, pri, text) \
	void name(void) { Mark(text); } \
	ADD2EXIT(name, pri);

/* amiga_main.cpp: the layer's own exit work (timer.device, trap handler);
   atexit() does nothing in this program, see amiga_libfix.c. */
void Amiga_RunAtExit(void);
ADD2EXIT(Amiga_RunAtExit, 0);

MARKER(__amiga_exitmark_p120, 120, "exit list: priority 120\n")
MARKER(__amiga_exitmark_p60, 60, "exit list: priority 60\n")
MARKER(__amiga_exitmark_p30, 30, "exit list: priority 30\n")
MARKER(__amiga_exitmark_p15, 15, "exit list: priority 15\n")
MARKER(__amiga_exitmark_p8, 8, "exit list: priority 8\n")
MARKER(__amiga_exitmark_p4, 4, "exit list: priority 4\n")
MARKER(__amiga_exitmark_p1, 1, "exit list: priority 1\n")
MARKER(__amiga_exitmark_m1, -1, "exit list: priority -1\n")
MARKER(__amiga_exitmark_m4, -4, "exit list: priority -4\n")
MARKER(__amiga_exitmark_m8, -8, "exit list: priority -8\n")
MARKER(__amiga_exitmark_m15, -15, "exit list: priority -15\n")
MARKER(__amiga_exitmark_m30, -30, "exit list: priority -30\n")
MARKER(__amiga_exitmark_m60, -60, "exit list: priority -60\n")
MARKER(__amiga_exitmark_m120, -120, "exit list: priority -120\n")

/*
 * The program's own hunks. AmigaDOS keeps each one's allocation size in the
 * long before it and the BPTR to the next one in its first long; UnLoadSeg
 * walks that chain after the program has ended. Code that writes just before
 * or behind a hunk damages it, and the machine then resets after an exit
 * that looked clean. Amiga_SegCheck(0) notes the chain at startup,
 * Amiga_SegCheck(1) compares and returns the number of differences, with a
 * line in jaexit.log for each.
 */
#include <dos/dosextens.h>

#define MAXSEGS 16
static ULONG *segaddr[MAXSEGS];
static ULONG segsize[MAXSEGS], segnext[MAXSEGS];
static int numsegs;

static void Hex(char *out, ULONG v)
{
	int i;

	for (i = 0; i < 8; i++)
		out[i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
}

int Amiga_SegCheck(int compare)
{
	struct Process *pr = (struct Process *)FindTask(NULL);
	struct CommandLineInterface *cli = (struct CommandLineInterface *)BADDR(pr->pr_CLI);
	static char line[] = "hunk at xxxxxxxx: size xxxxxxxx (was xxxxxxxx) next xxxxxxxx (was xxxxxxxx)\n";
	ULONG *seg;
	int i, bad = 0;

	if (!cli)
		return 0;

	if (!compare)
	{
		numsegs = 0;
		for (seg = (ULONG *)BADDR(cli->cli_Module); seg && numsegs < MAXSEGS; seg = (ULONG *)BADDR(seg[0]))
		{
			segaddr[numsegs] = seg;
			segsize[numsegs] = seg[-1];
			segnext[numsegs] = seg[0];
			numsegs++;
		}
		return 0;
	}

	for (i = 0; i < numsegs; i++)
	{
		seg = segaddr[i];
		Hex(line + 8, (ULONG)seg);
		Hex(line + 23, seg[-1]);
		Hex(line + 37, segsize[i]);
		Hex(line + 52, seg[0]);
		Hex(line + 66, segnext[i]);
		if (seg[-1] != segsize[i] || seg[0] != segnext[i])
		{
			bad++;
			Mark("DAMAGED ");
		}
		Mark(line);
	}

	return bad;
}
