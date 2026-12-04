/*
 * AmigaOS 3.x display code on top of vulkan.library (Vulkan 1.1: VulkanV3D
 * on the PiStorm's Pi 4 GPU, QuarkTex NG in WinUAE): the Vulkan build,
 * jasp_vk. An experiment, brought over from the Jedi Outcast port; the
 * MiniGL build is amiga_glimp.cpp, and this file follows it.
 *
 * This is the window side of OpenJK's split (shared/sdl/sdl_window.cpp
 * there): the engine hands WIN_Init, WIN_Present, WIN_Shutdown... to the
 * renderer in its import table. The video mode cvars, the mode list and
 * the cvars of the Vulkan build (r_vk...) live here; what the renderer is
 * told about the context is in amiga_vkrdext.cpp, compiled into the
 * renderer module.
 *
 * Full screen: a B G R A screen of the mode's size with a backdrop window
 * for input. Windowed: a window on the Workbench, which has to be a 32-bit
 * screen. The size drawn at is what the surface says: the server may make
 * it smaller than the screen and scale the picture up (V3DVK_UPSCALE).
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <exec/exec.h>
#include <intuition/intuition.h>
#include <graphics/modeid.h>

#include <proto/exec.h>
#include <proto/intuition.h>

/* dos.library's Write() macro would clash with CGPGroup::Write in
   genericparser2.h (see amiga_main.cpp). */
#undef Write

/* Not client.h: it brings the ui's Window typedef, which clashes with
   Intuition's struct Window in C++. */
#include "qcommon/q_shared.h"
#include "qcommon/qcommon.h"
#include "rd-common/tr_types.h"
#include "sys/sys_local.h"

#include "../amiga_glimp.h"
#include "amiga_vk.h"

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

static cvar_t *r_amigaspeeds;

/* 1: the frame goes to the screen through the game's gamma ramp (a last
   pass), which gives the renderer its overbright lighting as on a PC with a
   hardware gamma table. 0: no such pass; gamma is baked into the textures
   and the lighting brightened (r_amigabright), as in the MiniGL build. */
static cvar_t *r_vkgamma;

/* Beyond GL 1.x; -1 (the default): on in WinUAE (QuarkTex NG, the PC's GPU
   draws), off on the A1200 (the Pi's). All need a vid_restart. */
static cvar_t *r_vkmsaa;           /* 0, 2, 4 */
static cvar_t *r_vkaniso;          /* anisotropic filtering: 0, 2..16 */
static cvar_t *r_vkbloom;          /* bright parts glow */
static cvar_t *r_vkstencil;        /* a stencil buffer: shadow volumes (cg_shadows 2) */
static cvar_t *r_vkbloomThreshold; /* these two at once */
static cvar_t *r_vkbloomIntensity;

static int glctx;
static int libopen;

/* Blank 16x1 sprite for hiding the pointer. Sprite data must be in chip
   RAM: two control words, one line of image data, two terminator words. */
static UWORD *blankpointer;

typedef struct vidmode_s
{
	const char *description;
	int         width, height;
} vidmode_t;

/* The same list as amiga_glimp.cpp's. */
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

static qboolean GLimp_CreateContext(glconfig_t *glConfig, qboolean fullscreen, int width, int height)
{
	struct Window *inputWindow = NULL;
	int drawWidth = 0, drawHeight = 0;
	vkgl_options_t options;
	vkgl_info_t info;

	Com_Printf("...creating %dx%d %s Vulkan context\n", width, height,
		fullscreen ? "fullscreen" : "windowed");

	options.vsync = r_swapInterval->integer ? 1 : 0;
	options.gamma = r_vkgamma->integer ? 1 : 0;
	options.msaa = r_vkmsaa->integer;
	options.aniso = r_vkaniso->integer;
	options.bloom = r_vkbloom->integer;
	options.stencil = r_vkstencil->integer;
	if (!VKGL_CreateContext(width, height, fullscreen ? 1 : 0, &options, &inputWindow, &drawWidth, &drawHeight))
	{
		Com_Printf("...failed: %s\n", VKGL_ErrorText());
		return qfalse;
	}

	amiga_inputwindow = inputWindow;
	if (amiga_inputwindow)
	{
		/* Keep the right button for the game instead of the menu bar. */
		amiga_inputwindow->Flags |= WFLG_RMBTRAP;
	}

	/* the renderer draws at the surface's size */
	if (drawWidth != width || drawHeight != height)
	{
		Com_Printf("...drawing at %dx%d, the server scales it up to %dx%d\n",
			drawWidth, drawHeight, width, height);
	}
	glConfig->vidWidth = drawWidth;
	glConfig->vidHeight = drawHeight;

	VKGL_GetInfo(&info);
	Com_Printf("...%s: MSAA %d, anisotropic filtering %d, bloom %s, gamma pass %s, stencil %d bits\n",
		info.host ? "QuarkTex NG (WinUAE)" : "VulkanV3D", info.msaa, info.aniso, info.bloom ? "on" : "off",
		info.gamma ? "on" : "off", info.stencilBits);

	/* Shadow volumes in WinUAE, as in the Jedi Outcast build (the user's
	   choice, 2026-11-28): the stencil buffer is there and the PC's GPU draws
	   them. Only when the stencil choice was left to the device and the
	   shadows are the simple ones amiga.cfg sets. They cost the 68k side
	   (yavin1b in WinUAE: 39.9 ms a frame against 13.1 in 0.1.28). The MiniGL
	   build is not affected: amiga.cfg sets cg_shadows 1 at every start. */
	if (info.host && info.stencilBits && r_vkstencil->integer < 0)
	{
		cvar_t *shadows = Cvar_Get("cg_shadows", "1", 0);

		if (shadows->integer == 1)
			Cvar_Set("cg_shadows", "2");
	}

	glConfig->colorBits = 32;
	glConfig->depthBits = 24;
	glConfig->stencilBits = info.stencilBits;
	glConfig->isFullscreen = fullscreen;
	glConfig->deviceSupportsGamma = r_vkgamma->integer ? qtrue : qfalse;
	return qtrue;
}

/*
 * GLimp_Init of the older renderers. The renderer calls it once per video
 * start (InitOpenGL) with its zeroed glConfig, then asks the context for
 * its strings and limits itself (vk_glGetString, vk_glGetIntegerv) and goes
 * on to the extensions (amiga_vkrdext.cpp).
 */
window_t WIN_Init(const windowDesc_t *desc, glconfig_t *glConfig)
{
	window_t window;
	qboolean fullscreen;
	int width, height;

	Com_Printf("Initializing vulkan.library display\n");

	Cmd_AddCommand("modelist", R_ModeList_f);

	r_fullscreen = Cvar_Get("r_fullscreen", "1", CVAR_ARCHIVE | CVAR_LATCH);
	r_mode = Cvar_Get("r_mode", "4", CVAR_ARCHIVE | CVAR_LATCH);
	r_customwidth = Cvar_Get("r_customwidth", "1600", CVAR_ARCHIVE | CVAR_LATCH);
	r_customheight = Cvar_Get("r_customheight", "1024", CVAR_ARCHIVE | CVAR_LATCH);
	r_swapInterval = Cvar_Get("r_swapInterval", "0", CVAR_ARCHIVE_ND);
	/* The colour is the screen's 32 bits and the depth buffer what the GPU
	   has; the cvars exist because the menus and configs set them. The
	   stencil buffer is r_vkstencil's, the gamma ramp r_vkgamma's. */
	Cvar_Get("r_colorbits", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);
	Cvar_Get("r_depthbits", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);
	Cvar_Get("r_stencilbits", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);
	Cvar_Get("r_ignorehwgamma", "0", CVAR_ARCHIVE_ND | CVAR_LATCH);

	r_amigaspeeds = Cvar_Get("r_amigaspeeds", "0", 0);
	r_vkgamma = Cvar_Get("r_vkgamma", "1", CVAR_ARCHIVE | CVAR_LATCH);
	r_vkmsaa = Cvar_Get("r_vkmsaa", "-1", CVAR_ARCHIVE | CVAR_LATCH);
	r_vkaniso = Cvar_Get("r_vkaniso", "-1", CVAR_ARCHIVE | CVAR_LATCH);
	/* bloom: the device decides (on with QuarkTex NG in WinUAE, off on the
	   Pi), as in the Jedi Outcast build; the user's choice (2026-11-28). */
	r_vkbloom = Cvar_Get("r_vkbloom", "-1", CVAR_ARCHIVE | CVAR_LATCH);
	r_vkstencil = Cvar_Get("r_vkstencil", "-1", CVAR_ARCHIVE | CVAR_LATCH);
	r_vkbloomThreshold = Cvar_Get("r_vkbloomThreshold", "0.5", CVAR_ARCHIVE);
	r_vkbloomIntensity = Cvar_Get("r_vkbloomIntensity", "1.0", CVAR_ARCHIVE);

	if (!R_GetModeInfo(&width, &height, r_mode->integer))
	{
		/* r_mode -2 (desktop size) and bad values fall back to 640x480. */
		width = 640;
		height = 480;
	}
	glConfig->vidWidth = width;
	glConfig->vidHeight = height;

	if (!VKGL_Open())
	{
		Sys_Error("Unable to open vulkan.library (LIBS:, or loaded with Start-Vulkan)\n");
	}
	libopen = 1;

	fullscreen = r_fullscreen->integer ? qtrue : qfalse;

	if (!GLimp_CreateContext(glConfig, fullscreen, width, height))
	{
		Com_Printf("...trying the other display mode\n");

		fullscreen = fullscreen ? qfalse : qtrue;
		if (!GLimp_CreateContext(glConfig, fullscreen, width, height))
		{
			GLimp_Shutdown();
			Sys_Error("Unable to create a Vulkan context for %dx%d\n", width, height);
		}
	}
	glctx = 1;

	Cvar_Set("r_fullscreen", fullscreen ? "1" : "0");
	r_fullscreen->modified = qfalse;

	Com_Printf("...device: %s\n", VKGL_DeviceName());

	/* No display lock here, unlike MiniGL: console output can go out as it
	   comes. */
	amiga_holdconsole = 0;
	gamepri = FindTask(NULL)->tc_Node.ln_Pri;

	blankpointer = (UWORD *)AllocVec(6 * sizeof(UWORD), MEMF_CHIP | MEMF_CLEAR);
	GLimp_HidePointer();

	/* deviceSupportsGamma was set with the context (r_vkgamma: the last
	   pass applies the ramp WIN_SetGamma is given); the rest of glConfig
	   is the renderer's to fill in. */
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
		amiga_inputwindow = 0;
		Amiga_Trace("VKGL_DestroyContext");
		VKGL_DestroyContext();
		Amiga_Trace("VKGL_DestroyContext done");
		glctx = 0;
	}

	if (blankpointer)
	{
		FreeVec(blankpointer);
		blankpointer = 0;
	}

	if (libopen)
	{
		Amiga_Trace("VKGL_Close");
		VKGL_Close();
		libopen = 0;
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
 * The frame to the screen, then the task's priority put back.
 *
 * Found in the RTCW port on the A1200 (PiStorm3D minigl.library 30.0,
 * 2026-11-23): the game's priority was sometimes raised to 20 and after a
 * few minutes of play it stayed there. The game never waits, so everything
 * below 20 stopped: the input commodities (no keys or mouse in the game),
 * AHI's HDMI driver, the network. Jedi Outcast's Vulkan build froze the
 * same way in WinUAE (2026-11-24), without MiniGL. The main loop puts the
 * priority back as well and says so (amiga_main.cpp); this follows
 * amiga_glimp.cpp.
 */
static void SwapBuffers(void)
{
	struct Task *me = FindTask(NULL);

	VKGL_SwapBuffers();
	if (me->tc_Node.ln_Pri != gamepri)
		SetTaskPri(me, gamepri);
}

/* GLimp_EndFrame of the older renderers. */
void WIN_Present(window_t *window)
{
	unsigned int start, draws, vertexes, uploads, pipelines;

	if (!glctx)
		return;

	VKGL_SetBloom(r_vkbloomThreshold->value, r_vkbloomIntensity->value);
	if (!amiga_speeds)
	{
		SwapBuffers();
		amiga_speeds = r_amigaspeeds->integer;
		return;
	}

	start = Amiga_Micros();
	SwapBuffers();
	start = Amiga_Micros() - start;

	VKGL_Stats(&draws, &vertexes, &uploads, &pipelines);
	Com_Printf("amiga: swap %u.%u sound %u.%u draws %u vertexes %u uploads %u pipelines %u\n",
		start / 1000, start / 100 % 10, amiga_soundMicros / 1000, amiga_soundMicros / 100 % 10,
		draws, vertexes, uploads, pipelines & 0xffff);
	if (pipelines >> 16)
		Com_Printf("amiga: stencil draws %u\n", pipelines >> 16);
	{
		unsigned int pipelineBinds, setBinds, pushes, staticDraws, bufferSwitches;

		VKGL_BindStats(&pipelineBinds, &setBinds, &pushes, &staticDraws, &bufferSwitches);
		Com_Printf("amiga: binds pipeline %u texture %u push constants %u, static draws %u, buffer switches %u\n",
			pipelineBinds, setBinds, pushes, staticDraws, bufferSwitches);
	}

	amiga_drawMicros = amiga_drawCalls = amiga_drawIndexes = amiga_soundMicros = 0;
	amiga_speeds = r_amigaspeeds->integer;
}

/* The game's gamma ramp: with r_vkgamma the last pass of every frame puts
   the picture through it (glConfig.deviceSupportsGamma is then true and the
   renderer asks). */
void WIN_SetGamma(glconfig_t *glConfig, byte red[256], byte green[256], byte blue[256])
{
	VKGL_SetGamma(red, green, blue);
}

/* The renderer's extension setup does not go through these two on AmigaOS
   (amiga_vkrdext.cpp): what the emulation has is known, not looked up by
   name. */
void *WIN_GL_GetProcAddress(const char *proc)
{
	return NULL;
}

qboolean WIN_GL_ExtensionSupported(const char *extension)
{
	return qfalse;
}

/* Called once per frame from the main loop. */
void GLimp_Frame(void)
{
}
