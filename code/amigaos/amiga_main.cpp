/*
 * AmigaOS 3.x system code, based on the MorphOS port.
 *
 * Copyright (C) 2005,2010 Mark Olsen
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include <exec/exec.h>
#include <exec/execbase.h>
#include <intuition/intuition.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/dos.h>
/* dos.library's Write() macro would clash with CGPGroup::Write in
   genericparser2.h; this file does not use it. */
#undef Write

#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <stdarg.h>
#include <setjmp.h>
#include <sys/time.h>
#include <ctype.h>

#include "qcommon/q_shared.h"
#include "qcommon/qcommon.h"
#include "sys/sys_local.h"

#include "amiga_glimp.h"
#ifdef AMIGA_VULKAN
#include "vk/amiga_udptrace.h"
#endif

#undef vsnprintf

#define BINNAME "jasp"

/* amiga_build.c, compiled afresh for every link: "0.1.N (date time)" */
extern "C" const char amiga_buildstring[];

/* Picked up by libnix's swapstack.o, which the Makefile links in. The
   game recurses deeply (BSP traversal, NPC AI, ICARUS, Ghoul2). */
extern "C" unsigned long __stack;
unsigned long __stack = 2 * 1024 * 1024;

extern struct ExecBase *SysBase;

static int consoleinput;
static int consoleoutput;
static int consoleoutputinteractive;

static BPTR olddir;

/* assets2.pk3 and assets3.pk3 come with the 1.01 patch and are optional. */
static const char *pakfiles[] =
{
	"base/assets0.pk3",
	"base/assets1.pk3",
	0
};

/* Set in main(). Quitting jumps back there instead of calling exit() from
   deep inside the engine: libnix's swapstack copies everything between
   main's entry and the current stack pointer back onto the small Shell
   stack on exit, and from inside a command (quit from the menu) that can be
   more than a default Shell stack holds; overrunning it would explain the
   whole machine locking up on exit. */
static jmp_buf quitjmp;
static int quitjmpset;

/* Shutdown progress, with developer 1 only: written to stdout at once, so a
   log redirected to a file shows how far quitting got if the machine locks
   up (as it did before ClearPointer was removed from GLimp_Shutdown). */
void Amiga_Trace(const char *msg)
{
	char line[256];

	if (!com_developer || !com_developer->integer)
		return;

	/* with com_validateZone 1: catch memory overwrites at the first trace
	   after them (the zone checks every block's guard words) */
	Z_Validate();

	snprintf(line, sizeof(line), "trace: %s\n", msg);
	Sys_Print(line);
	fflush(stdout);
}

/* -synclog on the command line: every console line is also appended to
   PROGDIR:jasync.log, opening and closing the file each time. Slow, but
   a redirected stdout can lose its last lines in a reset (the filesystem
   had not written them to disk yet), and those are the ones that matter. */
static int synclog;

/* amiga_watchdog.cpp: reports where the main task is stuck (-synclog) */
extern volatile unsigned long amiga_printcount;
void Amiga_StartWatchdog(const char *logfile);
void Amiga_StopWatchdog(void);
static const char synclogname[] = "PROGDIR:jasync.log";

static void SyncLog(const char *msg)
{
	FILE *f = fopen(synclogname, "a");

	if (f)
	{
		fputs(msg, f);
		fclose(f);
	}
}

static void ErrorMessage(char *string);

/* Set by Sys_Error: shown by Sys_Quit once the display is closed, as a
   requester or console output could otherwise lock up (see Sys_Print). */
static char quiterror[4096];

void NORETURN Sys_Quit( void )
{
	Amiga_StopWatchdog();
	Amiga_Trace("Sys_Quit");
	CL_Shutdown();
	/* A second error during shutdown comes here through Sys_Error with
	   CL_Shutdown still on the stack, which then returns at once ("recursive
	   shutdown") and leaves the MiniGL screen open after the program has gone
	   (seen in the RTCW port). Does nothing if the context is already closed. */
	GLimp_Shutdown();
	Amiga_FlushConsole();

	if (quiterror[0])
		ErrorMessage(quiterror);

	Amiga_Trace("IN_Shutdown");
	IN_Shutdown();
	Amiga_Trace("IN_Shutdown done");

	if (consoleinput && consoleoutputinteractive)
		SetMode(Input(), 0);

	if (olddir)
	{
		UnLock(CurrentDir(olddir));
		olddir = 0;
	}

	if (quitjmpset)
		longjmp(quitjmp, 1);

	exit(0);
}

/* shared/sys/sys_local.h; nothing to do here, main() and Sys_Quit do it. */
void Sys_PlatformInit( int argc, char *argv[] )
{
}

void Sys_PlatformExit( void )
{
}

static void ErrorMessage(char *string)
{
	char msg[4096];

	snprintf(msg, sizeof(msg), "%s", string);

	if (consoleoutput)
		fprintf(stderr, "%s\n", msg);
	else
	{
		struct EasyStruct es;

		if (msg[0] && msg[strlen(msg)-1] == '\n')
			msg[strlen(msg)-1] = 0;

		es.es_StructSize = sizeof(es);
		es.es_Flags = 0;
		es.es_Title = (UBYTE *)"Jedi Academy";
		es.es_TextFormat = (UBYTE *)"%s";
		es.es_GadgetFormat = (UBYTE *)"Quit";

		EasyRequest(0, &es, 0, (ULONG)msg);
	}
}

void NORETURN QDECL Sys_Error(const char *fmt, ...)
{
	va_list va;
	char msg[4096];

	strcpy(msg, "Sys_Error: ");

	va_start(va, fmt);
	vsnprintf(msg+strlen(msg), sizeof(msg)-strlen(msg), fmt, va);
	va_end(va);

	Q_strncpyz(quiterror, msg, sizeof(quiterror));

	Sys_Quit();
}

/*
 * Console output while a MiniGL context is open.
 *
 * MiniGL keeps the display locked while a context is open, even between
 * frames. Writing to a Shell window meanwhile makes console.device wait
 * for that lock, which this task holds, so the machine locks up. When
 * stdout is a console, the output is therefore held back while a context
 * is open and written when it closes (GLimp_Shutdown calls
 * Amiga_FlushConsole). Output redirected to a file does not touch the
 * display and is written straight away, so a log survives a lock-up.
 */
int amiga_holdconsole;

static char heldoutput[262144];
static int heldlength;

void Amiga_FlushConsole(void)
{
	if (heldlength)
	{
		fwrite(heldoutput, 1, heldlength, stdout);
		fflush(stdout);
		heldlength = 0;
	}
}

void Sys_Print(const char *msg)
{
	int len;

	amiga_printcount++;

	/* As OpenJK's Sys_Print: prefixes meant for the in-game console only. */
	if (!Q_strncmp(msg, "[skipnotify]", 12))
		msg += 12;
	if (msg[0] == '*')
		msg += 1;

	if (synclog)
		SyncLog(msg);
#ifdef AMIGA_VULKAN
	if (UdpTrace_Active())
		UdpTrace_Send(msg);
#endif

	if (!consoleoutput)
		return;

	if (!(amiga_holdconsole && consoleoutputinteractive))
	{
		fputs(msg, stdout);
		return;
	}

	/* Keep what fits; a flood between two frames loses its tail. */
	len = strlen(msg);
	if (len > (int)sizeof(heldoutput) - heldlength)
		len = sizeof(heldoutput) - heldlength;

	memcpy(heldoutput + heldlength, msg, len);
	heldlength += len;
}

/* The game trims sound and texture memory on machines with little RAM
   (under 64 MB on Windows). A PiStorm has plenty; sys_lowmem 1 forces it. */
qboolean Sys_LowPhysicalMemory()
{
	static cvar_t *sys_lowmem;

	if (!sys_lowmem)
		sys_lowmem = Cvar_Get("sys_lowmem", "0", 0);

	return sys_lowmem->integer ? qtrue : qfalse;
}

/* No timer.device wait: the frame limiter (Com_Frame, com_maxfps) calls
   this in a loop until the frame's time has passed, so short waits are just
   that loop spinning, as in the Jedi Outcast port. Only waits long enough
   for dos.library's 20 ms ticks give the processor away. */
void Sys_Sleep(int msec)
{
	if (msec >= 40)
		Delay(msec / 20);
}

/* A line typed into the Shell window the game was started from, or 0.
   sys_event.cpp's Sys_GetEvent turns it into an SE_CONSOLE event. */
char *Sys_ConsoleInput(void)
{
	static char inbuf[256];
	static char line[256];
	static int inbufsize;

	/* Com_Frame calls IN_Frame once a frame, but the event loop also runs
	   where no frames do (level loads, the wait for a key after them), and
	   the input handler's ring buffer is small. Sys_GetEvent comes here
	   whenever its queue is empty and looks at the queue again afterwards,
	   as the Jedi Outcast port's Sys_GetEvent asked the input code itself. */
	IN_Frame();

	if (consoleinput && consoleoutputinteractive)
	{
		while(WaitForChar(Input(), 0) && Read(Input(), inbuf+inbufsize, 1) == 1)
		{
			if (inbuf[inbufsize] == 3)
			{
				Signal(FindTask(0), SIGBREAKF_CTRL_C);
				continue;
			}

			if (inbuf[inbufsize] == 8 && inbufsize != 0)
			{
				FPutC(Output(), 8);
				FPutC(Output(), ' ');
				FPutC(Output(), 8);
				Flush(Output());
				inbufsize--;
				continue;
			}

			if (inbuf[inbufsize] == '\r')
				inbuf[inbufsize] = '\n';
			else if (!isprint((unsigned char)inbuf[inbufsize]))
				continue;

			FPutC(Output(), inbuf[inbufsize]);
			Flush(Output());
			inbufsize++;
			if (inbuf[inbufsize-1] == '\n' || inbufsize == sizeof(inbuf)-11)
			{
				inbuf[inbufsize] = 0;
				strcpy(line, inbuf);
				inbufsize = 0;

				return line;
			}
		}
	}
	else if (consoleinput)
	{
		while(WaitForChar(Input(), 0))
		{
			if (FGets(Input(), inbuf, sizeof(inbuf)))
			{
				strcpy(line, inbuf);

				return line;
			}
		}
	}

	/* No network: single player talks to its server over the loopback
	   channel, which never involves the system. */

	return 0;
}

static const char *ProcessorName(void)
{
	UWORD attn = SysBase->AttnFlags;

	/* Bit 10 is set by the Apollo 68080. Emu68 reports itself as a 68040. */
	if (attn & (1 << 10))
		return "68080";
	if (attn & (1 << 7))
		return "68060";
	if (attn & AFF_68040)
		return "68040";
	if (attn & AFF_68030)
		return "68030";
	if (attn & AFF_68020)
		return "68020";

	return "68000";
}

/* See amiga_layout.c. Returns 0 and reports the first difference if the
   game side and the OS side disagree about a shared structure. */
static int CheckStructLayout(void)
{
	extern const int *amiga_layout_engine(const char ***n);
	extern const int *amiga_layout_os(const char ***n);
	const int *engine, *os;
	const char **names;
	char msg[256];
	int i;

	engine = amiga_layout_engine(&names);
	os = amiga_layout_os(&names);

	for (i = 0; names[i]; i++)
	{
		if (engine[i] != os[i])
		{
			snprintf(msg, sizeof(msg), "Internal error: %s is %d bytes in the game code but %d bytes in the system code.\n", names[i], engine[i], os[i]);
			ErrorMessage(msg);
			return 0;
		}
	}

	return 1;
}

/* Reports the stack actually in use, to tell whether libnix's swapstack
   gave us __stack bytes. MiniGL warns about a small stack at startup; it
   may be looking at the Shell's setting (pr_StackSize) instead. */
static void PrintStackInfo(void)
{
	struct Process *pr = (struct Process *)FindTask(0);
	char *lower = (char *)pr->pr_Task.tc_SPLower;
	char *upper = (char *)pr->pr_Task.tc_SPUpper;
	char here;

	Com_DPrintf("Stack: %ld bytes in use by this task (%ld bytes used so far), Shell stack setting %ld bytes, requested %lu\n",
		(long)(upper - lower), (long)(upper - &here), (long)pr->pr_StackSize, __stack);
}

/* Called after the common systems (cvars, files, etc) are initialized. */
void Sys_Init( void )
{
	PrintStackInfo();

	/* arch, username, com_maxfps and the other cvars of OpenJK's Sys_Init */
	Amiga_SysCvars();
	Cmd_AddCommand("in_restart", IN_Restart);

	/* "amiga_build" in the console shows which build is running */
	Cvar_Get("amiga_build", amiga_buildstring, CVAR_ROM);

	Cvar_Set("sys_cpustring", (char *)ProcessorName());
	Com_Printf("Clock: %s\n", Amiga_ClockName());

	IN_Init(NULL);
}

/* libnix: the decimal point atof, scanf and printf use (see main) */
extern "C" unsigned char *__decimalpoint;

extern "C" void (*__DTOR_LIST__[])(void);
extern "C" int amiga_exitlog;
extern "C" void Amiga_ExitMark(const char *text);
extern "C" int Amiga_SegCheck(int compare);

/* What the layer itself must undo on exit (timer.device, the trap handler):
   kept apart from atexit(), see the end of main(). */
static void (*amiga_atexit[8])(void);
static int amiga_numatexit;

void Amiga_AtExit(void (*func)(void))
{
	if (amiga_numatexit < 8)
		amiga_atexit[amiga_numatexit++] = func;
}

/* The same for C files (nc/amiga_nc.c, the nativecall build). */
extern "C" void Amiga_AtExitC(void (*func)(void))
{
	Amiga_AtExit(func);
}

/* Also on libnix's exit list (amiga_exitlog.c), for the exits that do not
   pass through the end of main(). */
extern "C" void Amiga_RunAtExit(void);

void Amiga_RunAtExit(void)
{
	while (amiga_numatexit > 0)
		amiga_atexit[--amiga_numatexit]();
}

int main(int argc, char **argv)
{
	int i, len;

	char *cmdline;

	BPTR l;

	extern struct WBStartup *_WBenchMsg;

	BPTR lock;

	Amiga_SegCheck(0);

	/* Line buffered, so a log redirected to a file survives a lock-up. */
	setvbuf(stdout, NULL, _IOLBF, BUFSIZ);

	/* libnix's atof, strtod, scanf and printf use the decimal point of the
	   system's locale as soon as setlocale() is part of the program (here
	   libstdc++ pulls it in), from before main() and whatever setlocale() is
	   called with. On a Turkish or German Workbench that is a comma: every
	   ".5" in a menu, shader or config file was read as 0 (menu text came
	   out pure red instead of orange). See tests/localetest.c. */
	{
		static unsigned char point[] = ".";

		__decimalpoint = point;
	}

	/* Sys_Quit comes back here, with the stack shallow again. */
	if (setjmp(quitjmp))
	{
		Amiga_Trace("back in main, leaving to the C library");
		/* No destructors of global objects. The game module and the renderer
		   are linked in, so their globals were constructed before main()
		   and would be destroyed only now, after the engine has shut the game
		   down and amiga_modules.cpp has put their data back to its first
		   state more than once: after a map had been loaded the machine reset
		   here. libnix frees the memory and closes the files anyway. Its
		   __exitcpp walks the list from the second entry to a 0 (the
		   OpenMoHAA port found the same). */
		__DTOR_LIST__[1] = 0;
		/* And no atexit() functions either: C++ registers the destructors of
		   static objects inside functions there, the modules have those too,
		   and after a second module load (a loadgame) the machine still reset
		   on the way out. The layer's own exit work is on Amiga_AtExit's list;
		   _exit() goes straight to libnix's clean-up (files, memory, the
		   stack swap). */
		Amiga_SegCheck(1);
		Amiga_ExitMark("main: before the layer's own exit functions\n");
		Amiga_RunAtExit();
		Amiga_ExitMark("main: calling _exit\n");
		_exit(0);
		return 0;
	}
	quitjmpset = 1;

	if (!_WBenchMsg)
	{
		consoleoutput = 1;
		if (IsInteractive(Output()))
			consoleoutputinteractive = 1;
	}

	/* The code needs at least a 68020 with an FPU. */
	if (!(SysBase->AttnFlags & AFF_68020) || !(SysBase->AttnFlags & (AFF_68881 | AFF_68882 | AFF_FPU40)))
	{
		ErrorMessage("Jedi Academy needs a 68040 or better with an FPU.\n");
		return 20;
	}

	if (!CheckStructLayout())
		return 20;

	l = Lock("PROGDIR:", ACCESS_READ);
	if (l)
		olddir = CurrentDir(l);

	for(i=0;pakfiles[i] != 0;i++)
	{
		lock = Lock(pakfiles[i], ACCESS_READ);
		if (lock)
			UnLock(lock);
		else
			break;
	}

	if (pakfiles[i] != 0)
	{
		char msg[256];

		snprintf(msg, sizeof(msg), "Incomplete installation: %s is missing.\nCopy the base/ directory of a Jedi Academy installation next to this program.\n", pakfiles[i]);
		ErrorMessage(msg);

		if (olddir)
			UnLock(CurrentDir(olddir));

		return 20;
	}

	signal(SIGINT, SIG_IGN);

	len = 1;
	for(i=1;i<argc;i++)
		len+= strlen(argv[i])+1;

	cmdline = (char *)malloc(len);
	if (cmdline == 0)
		Sys_Quit();

	cmdline[0] = 0;

	for(i=1;i<argc;i++)
	{
		if (!strcmp(argv[i], "-exitlog"))
		{
			/* amiga_exitlog.c: PROGDIR:jaexit.log names the last exit stage reached */
			amiga_exitlog = 1;
			remove("PROGDIR:jaexit.log");
			continue;
		}
		if (!strcmp(argv[i], "-synclog"))
		{
			synclog = 1;
			remove(synclogname);
			Amiga_StartWatchdog(synclogname);
			continue;
		}
		if (cmdline[0])
			strcat(cmdline, " ");
		strcat(cmdline, argv[i]);
	}

	/* First line of every log, so a report says which build it came from. */
	{
		char line[128];

		snprintf(line, sizeof(line), "Jedi Academy AmigaOS build %s\n", amiga_buildstring);
		Sys_Print(line);
	}

	Com_Init(cmdline);

	/*
	 * The game's priority, put back after every frame. In the RTCW port on
	 * the A1200 it was found raised to 20 (once inside MiniGL's
	 * mglSwitchDisplay) and after a few minutes of play it stayed there; the
	 * game never waits, so everything below 20 stopped: the input
	 * commodities (no keys, no mouse), AHI's driver, the network. The world
	 * went on, the player stood frozen until a level load. Jedi Outcast's Vulkan
	 * build froze the same way (2026-11-24), without MiniGL: so it is done
	 * here, for both builds, and said in the console when it happens.
	 */
	{
		struct Task *me = FindTask(NULL);
		BYTE gamepri = me->tc_Node.ln_Pri;
		int reported = 0;

		while((SetSignal(0, 0)&SIGBREAKF_CTRL_C) == 0)
		{
			Com_Frame();
			GLimp_Frame();

			if (me->tc_Node.ln_Pri != gamepri)
			{
				if (reported < 5)
				{
					Com_Printf("amiga: the game's task priority was %d, put back to %d\n",
						(int)me->tc_Node.ln_Pri, (int)gamepri);
					reported++;
				}
				SetTaskPri(me, gamepri);
			}
		}
	}

	Sys_Quit();

	return 0;
}
