/*
 * AmigaOS 3.x display code on top of minigl.library (PiStorm3D and any
 * other minigl.library implementation).
 *
 * Based on the MorphOS port by Mark Olsen.
 *
 * This is the window side of OpenJK's split (shared/sdl/sdl_window.cpp
 * there): the engine hands WIN_Init, WIN_Present, WIN_Shutdown... to the
 * renderer in its import table. The video mode cvars and the mode list
 * live here; what the renderer does with the context (extensions, the
 * two-texture test) is in amiga_rdext.cpp.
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
 */

#include <exec/exec.h>
#include <intuition/intuition.h>

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/minigl.h>

/* dos.library's Write() macro would clash with CGPGroup::Write in
   genericparser2.h (see amiga_main.cpp). */
#undef Write

/* Not client.h: it brings the ui's Window typedef, which clashes with
   Intuition's struct Window in C++. */
#include "qcommon/q_shared.h"
#include "qcommon/qcommon.h"
#include "rd-common/tr_types.h"
#include "sys/sys_local.h"

#include "amiga_glimp.h"

struct Window *amiga_inputwindow;
int mousevisible;

int amiga_speeds;
unsigned int amiga_drawMicros, amiga_drawCalls, amiga_drawIndexes;

unsigned int amiga_soundMicros;

static BYTE gamepri;    /* the task's priority when the context was made */

/* Window cvars (the renderer has none of these in OpenJK). */
static cvar_t *r_fullscreen;
static cvar_t *r_mode;
static cvar_t *r_customwidth;
static cvar_t *r_customheight;
static cvar_t *r_swapInterval;
static cvar_t *r_colorbits;
static cvar_t *r_depthbits;

static cvar_t *r_amigaspeeds;
static cvar_t *r_mglbuffers;

static int glctx;
static int miniglopen;

/* Blank 16x1 sprite for hiding the pointer. Sprite data must be in chip
   RAM: two control words, one line of image data, two terminator words. */
static UWORD *blankpointer;

typedef struct vidmode_s
{
	const char *description;
	int         width, height;
} vidmode_t;

static const vidmode_t r_vidModes[] = {
	{ "Mode  0: 320x240",		320,	240 },
	{ "Mode  1: 400x300",		400,	300 },
	{ "Mode  2: 512x384",		512,	384 },
	{ "Mode  3: 640x480",		640,	480 },
	{ "Mode  4: 800x600",		800,	600 },
	{ "Mode  5: 960x720",		960,	720 },
	{ "Mode  6: 1024x768",		1024,	768 },
	{ "Mode  7: 1152x864",		1152,	864 },
	{ "Mode  8: 1280x1024",		1280,	1024 },
	{ "Mode  9: 1600x1200",		1600,	1200 },
	{ "Mode 10: 2048x1536",		2048,	1536 },
	{ "Mode 11: 856x480 (wide)", 856,	 480 },
	{ "Mode 12: 2400x600(surround)",2400,600 },
	/* AmigaOS port: HD modes for Raspberry Pi based RTG over HDMI. The
	   menu's list gets the same two (ui_shared.cpp). */
	{ "Mode 13: 1280x720 (720p)",	1280,	720 },
	{ "Mode 14: 1920x1080 (1080p)",	1920,	1080 }
};
static const int s_numVidModes = sizeof(r_vidModes) / sizeof(r_vidModes[0]);

static qboolean R_GetModeInfo(int *width, int *height, int mode)
{
	if (mode < -1 || mode >= s_numVidModes)
		return qfalse;

	if (mode == -1)
	{
		*width = r_customwidth->integer;
		*height = r_customheight->integer;
		return qtrue;
	}

	*width = r_vidModes[mode].width;
	*height = r_vidModes[mode].height;

	return qtrue;
}

static void R_ModeList_f(void)
{
	int i;

	Com_Printf("\n");
	Com_Printf("Mode -1: Use r_customWidth and r_customHeight variables\n");
	for (i = 0; i < s_numVidModes; i++)
		Com_Printf("%s\n", r_vidModes[i].description);
	Com_Printf("\n");
}

static void GLimp_HidePointer(void)
{
	if (amiga_inputwindow && blankpointer)
		SetPointer(amiga_inputwindow, blankpointer, 1, 16, 0, 0);

	mousevisible = 0;
}

static qboolean GLimp_CreateContext(glconfig_t *glConfig, qboolean fullscreen)
{
	int colorbits;
	int depthbits;

	colorbits = r_colorbits->integer;
	if (colorbits != 16 && colorbits != 24 && colorbits != 32)
		colorbits = 16;

	depthbits = r_depthbits->integer;
	if (depthbits != 16 && depthbits != 24)
		depthbits = 24;

	mglChooseWindowMode(fullscreen ? GL_FALSE : GL_TRUE);
	mglChoosePixelDepth(colorbits);
	mglChooseZBufferDepth(depthbits);
	/* PiStorm3D: the buffer count, not mglEnableSync, decides whether
	   mglSwitchDisplay waits for the display. */
	r_mglbuffers = Cvar_Get("r_mglbuffers", "2", CVAR_ARCHIVE | CVAR_LATCH);
	mglChooseNumberOfBuffers(r_mglbuffers->integer == 3 ? 3 : 2);
	/* The renderer submits batches of up to SHADER_MAX_VERTEXES vertices
	   through glDrawElements. */
	mglChooseVertexBufferSize(AMIGA_SHADER_MAX_VERTEXES * 2);

	Com_Printf("...creating %dx%d %s context, %d bit colour, %d bit Z\n",
		glConfig->vidWidth, glConfig->vidHeight, fullscreen ? "fullscreen" : "windowed",
		colorbits, depthbits);

	if (!mglCreateContext(0, 0, glConfig->vidWidth, glConfig->vidHeight))
		return qfalse;

	glConfig->colorBits = colorbits;
	glConfig->depthBits = depthbits;
	glConfig->stencilBits = 0;
	glConfig->isFullscreen = fullscreen;

	return qtrue;
}

/*
 * GLimp_Init of the older renderers. The renderer calls it once per video
 * start (InitOpenGL) with its zeroed glConfig, then asks the context for
 * its strings and limits itself and goes on to the extensions
 * (amiga_rdext.cpp).
 */
window_t WIN_Init(const windowDesc_t *desc, glconfig_t *glConfig)
{
	window_t window;
	qboolean fullscreen;

	Com_Printf("Initializing minigl.library display\n");

	Cmd_AddCommand("modelist", R_ModeList_f);

	r_fullscreen = Cvar_Get("r_fullscreen", "1", CVAR_ARCHIVE | CVAR_LATCH);
	/* 800x600 by default, as in the Vulkan build (the user, 2026-12-04): on
	   the A1200 it costs only 0.5-1 fps against 640x480, the 68k side sets the limit */
	r_mode = Cvar_Get("r_mode", "4", CVAR_ARCHIVE | CVAR_LATCH);
	r_customwidth = Cvar_Get("r_customwidth", "1600", CVAR_ARCHIVE | CVAR_LATCH);
	r_customheight = Cvar_Get("r_customheight", "1024", CVAR_ARCHIVE | CVAR_LATCH);
	r_swapInterval = Cvar_Get("r_swapInterval", "0", CVAR_ARCHIVE_ND);
	r_colorbits = Cvar_Get("r_colorbits", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);
	r_depthbits = Cvar_Get("r_depthbits", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);
	/* No stencil buffer and no gamma ramp in minigl.library; the cvars
	   exist because the menus and configs set them. */
	Cvar_Get("r_stencilbits", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);
	Cvar_Get("r_ignorehwgamma", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);

	r_amigaspeeds = Cvar_Get("r_amigaspeeds", "0", 0);

	if (!R_GetModeInfo(&glConfig->vidWidth, &glConfig->vidHeight, r_mode->integer))
	{
		/* r_mode -2 (desktop size) and bad values fall back to 640x480. */
		glConfig->vidWidth = 640;
		glConfig->vidHeight = 480;
	}

	if (!MiniGLOpen())
	{
		Sys_Error("Unable to open minigl.library (version %d or newer required)\n", MINIGL_VERSION);
	}
	miniglopen = 1;

	fullscreen = r_fullscreen->integer ? qtrue : qfalse;

	if (!GLimp_CreateContext(glConfig, fullscreen))
	{
		Com_Printf("...failed, trying the other display mode\n");

		fullscreen = fullscreen ? qfalse : qtrue;
		if (!GLimp_CreateContext(glConfig, fullscreen))
		{
			GLimp_Shutdown();
			Sys_Error("Unable to create a MiniGL context\n");
		}
	}
	glctx = 1;

	Cvar_Set("r_fullscreen", fullscreen ? "1" : "0");
	r_fullscreen->modified = qfalse;

	mglEnableSync(r_swapInterval->integer ? GL_TRUE : GL_FALSE);

	/* Ask MiniGL to lock the display only while a frame is drawn. It still
	   holds the lock between frames (ClearPointer locked up on quit), so
	   nothing that needs the display -- Shell output, Intuition calls -- may
	   run while the context is open; see Sys_Print and GLimp_Frame. */
	mglLockMode(MGL_LOCK_AUTOMATIC);
	amiga_holdconsole = 1;
	gamepri = FindTask(NULL)->tc_Node.ln_Pri;

	amiga_inputwindow = (struct Window *)mglGetInputWindowHandle();
	if (amiga_inputwindow)
	{
		/* Keep the right button for the game instead of the menu bar. */
		amiga_inputwindow->Flags |= WFLG_RMBTRAP;
	}

	blankpointer = (UWORD *)AllocVec(6 * sizeof(UWORD), MEMF_CHIP | MEMF_CLEAR);
	GLimp_HidePointer();

	/* minigl.library has no gamma ramp; the rest of glConfig is the
	   renderer's to fill in. */
	glConfig->deviceSupportsGamma = qfalse;
	glConfig->displayFrequency = 0;
	glConfig->stereoEnabled = qfalse;

	/* The input handler is installed by Sys_Init and stays for the whole
	   run (OpenJK's SDL code starts input here instead); it looks at
	   amiga_inputwindow. */

	/* window_t is only of use to a Direct3D renderer on Windows. */
	window.handle = NULL;
	window.api = desc->api;

	return window;
}

void GLimp_Shutdown(void)
{
	Amiga_Trace("GLimp_Shutdown");
	if (glctx)
	{
		/* No ClearPointer() here: it locked up the machine on quit, as MiniGL
		   still holds the display lock Intuition needs for it (see
		   GLimp_Frame). The window goes away with the context anyway. */
		amiga_inputwindow = 0;

		/* A fatal error can arrive in the middle of a frame (it did while
		   the ui loaded its images), with MiniGL holding the display lock
		   it takes for drawing; deleting the context then reset the
		   machine. Finishing the frame releases the lock in
		   MGL_LOCK_AUTOMATIC mode; outside a frame it just flips a page. */
		Amiga_Trace("mglSwitchDisplay");
		mglSwitchDisplay();

		Amiga_Trace("mglDeleteContext");
		mglDeleteContext();
		Amiga_Trace("mglDeleteContext done");
		glctx = 0;
		amiga_holdconsole = 0;
		Amiga_FlushConsole();
	}

	if (blankpointer)
	{
		FreeVec(blankpointer);
		blankpointer = 0;
	}

	if (miniglopen)
	{
		Amiga_Trace("MiniGLClose");
		MiniGLClose();
		Amiga_Trace("MiniGLClose done");
		miniglopen = 0;
	}
}

/* The renderer's RE_Shutdown with destroyWindow set (quit, vid_restart);
   it clears its glConfig and glState itself. */
void WIN_Shutdown(void)
{
	Cmd_RemoveCommand("modelist");

	GLimp_Shutdown();
}

/*
 * The frame to the screen, then the display lock released and the task's
 * priority put back.
 *
 * Found in the RTCW port on the A1200 (PiStorm3D minigl.library 30.0,
 * 2026-11-23): the game's priority was sometimes raised to 20, at least
 * once inside mglSwitchDisplay, and after a few minutes of play it stayed
 * there. The game never waits, so everything below 20 stopped: the input
 * commodities (no keys or mouse in the game), AHI's HDMI driver, the
 * network. The world went on and the player stood frozen until a level
 * load. With the priority put back after each frame it did not happen
 * again. This port draws the same way; not seen here, not waited for.
 */
static void SwitchDisplay(void)
{
	struct Task *me = FindTask(NULL);

	mglSwitchDisplay();
	mglUnlockDisplay();
	if (me->tc_Node.ln_Pri != gamepri)
		SetTaskPri(me, gamepri);
}

/* GLimp_EndFrame of the older renderers. */
void WIN_Present(window_t *window)
{
	unsigned int start;

	if (!glctx)
		return;

	if (!amiga_speeds)
	{
		SwitchDisplay();
		amiga_speeds = r_amigaspeeds->integer;
		return;
	}

	start = Amiga_Micros();
	SwitchDisplay();
	start = Amiga_Micros() - start;

	/* draw: glDrawElements (the renderer counts it while amiga_speeds is
	   set), swap: mglSwitchDisplay, sound: S_Update's mixing */
	Com_Printf("amiga: draw %u.%u (%u calls, %u idx) swap %u.%u sound %u.%u\n",
		amiga_drawMicros / 1000, amiga_drawMicros / 100 % 10, amiga_drawCalls, amiga_drawIndexes,
		start / 1000, start / 100 % 10,
		amiga_soundMicros / 1000, amiga_soundMicros / 100 % 10);

	amiga_drawMicros = amiga_drawCalls = amiga_drawIndexes = amiga_soundMicros = 0;
	amiga_speeds = r_amigaspeeds->integer;
}

/* minigl.library has no gamma ramp (glConfig.deviceSupportsGamma is false,
   so the renderer does not ask; r_amigabright stands in for overbright). */
void WIN_SetGamma(glconfig_t *glConfig, byte red[256], byte green[256], byte blue[256])
{
}

/* The renderer's extension setup does not go through these two on AmigaOS
   (amiga_rdext.cpp): MiniGL's multitexture and array locking are part of
   its API, not extensions to look up by name. */
void *WIN_GL_GetProcAddress(const char *proc)
{
	return NULL;
}

qboolean WIN_GL_ExtensionSupported(const char *extension)
{
	return qfalse;
}

/* Called once per frame from the main loop: show the pointer while the
   console is open in a window, so the user can get out of it. */
void GLimp_Frame(void)
{
	/* The pointer used to be shown while the console is open in a window.
	   SetPointer/ClearPointer need the display lock, which MiniGL keeps
	   between frames even in MGL_LOCK_AUTOMATIC mode (ClearPointer in
	   GLimp_Shutdown locked up the machine), so the pointer stays hidden
	   for as long as the context is open. */
}
