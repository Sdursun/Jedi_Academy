/*
 * Part of the AmigaOS 3.x port of Jedi Academy SP (OpenJK).
 *
 * What the amiga_*.cpp files share. Three sets of flags compile them: the
 * files that talk to AmigaOS (no -malign-int), the ones built like the
 * engine, and amiga_rdext.cpp inside the renderer module. So only plain
 * declarations here, nothing whose layout depends on the alignment.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#ifndef AMIGA_GLIMP_H
#define AMIGA_GLIMP_H

struct Window;

/* The window Intuition delivers input to while a GL context is open, or
   0. In fullscreen MiniGL opens a borderless backdrop window for this. */
extern struct Window *amiga_inputwindow;

/* Non-zero while the mouse pointer is shown (console open, windowed). */
extern int mousevisible;

void GLimp_Frame(void);
void GLimp_Shutdown(void);

/* The renderer's batch size (SHADER_MAX_VERTEXES in qcommon/qfiles.h), for
   MiniGL's vertex buffer. amiga_glimp.cpp cannot include the engine's
   headers for it next to Intuition's; amiga_rdext.cpp checks that the two
   agree. */
#define AMIGA_SHADER_MAX_VERTEXES 1000

/* amiga_main.cpp: prints a shutdown step with developer 1 (see there). */
void Amiga_Trace(const char *msg);
void Amiga_AtExit(void (*func)(void));

/* amiga_main.cpp: while non-zero, console output is held back and written
   by Amiga_FlushConsole() when the display is unlocked (see Sys_Print). */
extern int amiga_holdconsole;
void Amiga_FlushConsole(void);

/* amiga_shared.cpp: the cvars of OpenJK's Sys_Init. */
void Amiga_SysCvars(void);

/* r_amigaspeeds: per-frame split of the renderer back end into time in
   glDrawElements (counted while amiga_speeds is set), in mglSwitchDisplay
   and in the sound mixer (snd_dma.cpp), printed by WIN_Present. */
extern int amiga_speeds;
extern unsigned int amiga_drawMicros, amiga_drawCalls, amiga_drawIndexes;
extern unsigned int amiga_soundMicros;

/* amiga_time.cpp: Emu68's ARM counter or timer.device. */
unsigned int Amiga_Micros(void);
const char *Amiga_ClockName(void);

#endif
