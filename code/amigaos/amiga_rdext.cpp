/*
 * AmigaOS 3.x: what the renderer finds in a minigl.library context.
 *
 * Compiled into the renderer module (rd-vanilla, see the Makefile); it
 * stands in for GLimp_InitExtensions in tr_init.cpp, which asks the system
 * for extensions by name (ri.GL_ExtensionSupported, ri.GL_GetProcAddress).
 * MiniGL is an OpenGL 1.x subset whose multitexture and array locking are
 * part of its API rather than advertised extensions, and what its driver
 * does with two textures has to be measured.
 *
 * Not there, and switched off here: gamma ramp, stencil buffer, clip
 * planes, texture compression, anisotropic filtering, GL_CLAMP_TO_EDGE,
 * texture rectangles, vertex and fragment programs, register combiners
 * (so no dynamic glow), point parameters.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include "tr_local.h"

#include "amigaos/amiga_glimp.h"

#if SHADER_MAX_VERTEXES != AMIGA_SHADER_MAX_VERTEXES
#error amiga_glimp.h: AMIGA_SHADER_MAX_VERTEXES must be SHADER_MAX_VERTEXES
#endif

extern bool g_bDynamicGlowSupported;

/* The gl* names are macros for inline functions that go through
   minigl.library's dispatch table: real functions for the pointers. */
static void APIENTRY stub_glMultiTexCoord2fARB(GLenum unit, GLfloat s, GLfloat t)
{
	glMultiTexCoord2fARB(unit, s, t);
}

static void APIENTRY stub_glActiveTextureARB(GLenum unit)
{
	glActiveTextureARB(unit);
}

static void APIENTRY stub_glClientActiveTextureARB(GLenum unit)
{
	glClientActiveTextureARB(unit);
}

static void APIENTRY stub_glLockArraysEXT(GLint first, GLsizei count)
{
	glLockArrays(first, count);
}

static void APIENTRY stub_glUnlockArraysEXT(void)
{
	glUnlockArrays();
}

/*
 * What the driver does with two textures, measured rather than assumed.
 *
 * PiStorm3D 29.3 and 30.0 accept GL_ADD on the second texture unit but
 * multiply instead, and ignore the vertex colour whenever two textures are on
 * (the RTCW port's tests/gladdtest.c, A1200). QuarkTex in WinUAE gets both
 * right, and a later PiStorm3D may too. So draw three small quads into the back
 * buffer, read them back, and use what works:
 *
 *   texA + texB with GL_ADD      should be the sum of the two
 *   white * texB, colour 1/2     should be half of texB
 *   white * texB, colour 1       the reference for the one above
 *
 * The colours are far enough apart for a 16 bit display. Runs before the
 * renderer sets its own state (GL_SetDefaultState), and clears what it drew.
 */
#define PROBE_TEX 8
#define PROBE_QUAD 16

/* 0 when the vertex colour is lost with two textures; tr_shader.cpp then
   keeps such stages in two passes. */
int amiga_mtexVertexColor = 1;

static GLuint GLimp_ProbeTexture(GLuint id, int r, int g, int b)
{
	static GLubyte data[PROBE_TEX * PROBE_TEX * 4];
	int i;

	for (i = 0; i < PROBE_TEX * PROBE_TEX; i++)
	{
		data[i * 4 + 0] = (GLubyte)r;
		data[i * 4 + 1] = (GLubyte)g;
		data[i * 4 + 2] = (GLubyte)b;
		data[i * 4 + 3] = 255;
	}

	glBindTexture(GL_TEXTURE_2D, id);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, PROBE_TEX, PROBE_TEX, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
	return id;
}

static void GLimp_ProbeQuad(int x, GLuint tex0, GLuint tex1, GLint env, float colour)
{
	static const float s[4] = { 0, 1, 1, 0 };
	static const float t[4] = { 0, 0, 1, 1 };
	const float px[4] = { (float)x, (float)(x + PROBE_QUAD), (float)(x + PROBE_QUAD), (float)x };
	const float py[4] = { 0, 0, (float)PROBE_QUAD, (float)PROBE_QUAD };
	int i;

	glActiveTextureARB(GL_TEXTURE0_ARB);
	glEnable(GL_TEXTURE_2D);
	glBindTexture(GL_TEXTURE_2D, tex0);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

	glActiveTextureARB(GL_TEXTURE1_ARB);
	glEnable(GL_TEXTURE_2D);
	glBindTexture(GL_TEXTURE_2D, tex1);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, env);

	glColor4f(colour, colour, colour, 1.0f);
	glBegin(GL_QUADS);
	for (i = 0; i < 4; i++)
	{
		glMultiTexCoord2fARB(GL_TEXTURE0_ARB, s[i], t[i]);
		glMultiTexCoord2fARB(GL_TEXTURE1_ARB, s[i], t[i]);
		glVertex2f(px[i], py[i]);
	}
	glEnd();

	glDisable(GL_TEXTURE_2D);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
	glActiveTextureARB(GL_TEXTURE0_ARB);
	glDisable(GL_TEXTURE_2D);
}

/* Centre pixel of the quad at x; GL counts rows from the bottom. */
static void GLimp_ProbeRead(int x, GLubyte *rgba)
{
	glReadPixels(x + PROBE_QUAD / 2, glConfig.vidHeight - 1 - PROBE_QUAD / 2, 1, 1,
		GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

static int GLimp_Near(int value, int expected)
{
	return value > expected - 20 && value < expected + 20;
}

/* Returns whether GL_ADD works; sets amiga_mtexVertexColor. */
static qboolean GLimp_ProbeMultitexture(void)
{
	/* Deleted again before the renderer binds its own numbers (1024 up). */
	GLuint ids[3] = { 0, 0, 0 };
	GLuint texA, texB, texW;
	GLubyte add[4], half[4], full[4];
	qboolean addworks;

	glViewport(0, 0, glConfig.vidWidth, glConfig.vidHeight);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glOrtho(0.0, (GLdouble)glConfig.vidWidth, (GLdouble)glConfig.vidHeight, 0.0, -1.0, 1.0);
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDisable(GL_ALPHA_TEST);
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);

	glGenTextures(3, ids);
	texA = GLimp_ProbeTexture(ids[0], 100, 100, 100);
	texB = GLimp_ProbeTexture(ids[1], 120, 60, 30);
	texW = GLimp_ProbeTexture(ids[2], 255, 255, 255);

	GLimp_ProbeQuad(0, texA, texB, GL_ADD, 1.0f);
	GLimp_ProbeQuad(2 * PROBE_QUAD, texW, texB, GL_MODULATE, 0.5f);
	GLimp_ProbeQuad(4 * PROBE_QUAD, texW, texB, GL_MODULATE, 1.0f);
	glFinish();

	GLimp_ProbeRead(0, add);
	GLimp_ProbeRead(2 * PROBE_QUAD, half);
	GLimp_ProbeRead(4 * PROBE_QUAD, full);

	glDeleteTextures(3, ids);
	glClear(GL_COLOR_BUFFER_BIT);
	glColor4f(1, 1, 1, 1);

	addworks = (GLimp_Near(add[0], 220) && GLimp_Near(add[1], 160) && GLimp_Near(add[2], 130)) ? qtrue : qfalse;
	amiga_mtexVertexColor = GLimp_Near(full[0], 120) && GLimp_Near(half[0], 60) && GLimp_Near(half[1], 30);

	ri.Printf(PRINT_ALL, "...two-texture test: GL_ADD %d %d %d (220 160 130) %s, vertex colour %d %d %d (60 30 15) %s\n",
		add[0], add[1], add[2], addworks ? "works" : "BROKEN",
		half[0], half[1], half[2], amiga_mtexVertexColor ? "works" : "IGNORED");

	return addworks;
}

/* Called from GLimp_InitExtensions (tr_init.cpp) in its place. */
void Amiga_InitExtensions(void)
{
	GLint units;

	/* InitOpenGL has just asked the context for these. */
	if (!glConfig.vendor_string) glConfig.vendor_string = "";
	if (!glConfig.renderer_string) glConfig.renderer_string = "";
	if (!glConfig.version_string) glConfig.version_string = "";
	if (!glConfig.extensions_string) glConfig.extensions_string = "";
	if (glConfig.maxTextureSize <= 0)
		glConfig.maxTextureSize = 1024;

	qglMultiTexCoord2fARB = NULL;
	qglActiveTextureARB = NULL;
	qglClientActiveTextureARB = NULL;
	qglLockArraysEXT = NULL;
	qglUnlockArraysEXT = NULL;
	/* The register combiner and vertex/fragment program pointers stay NULL,
	   as tr_init.cpp defines them: nothing looks them up here. */
	qglStencilOpSeparate = NULL;

	/* minigl.library has no gamma ramp, stencil buffer, texture compression,
	   anisotropic filtering or GL_CLAMP_TO_EDGE. GL_ADD is decided below. */
	glConfig.deviceSupportsGamma = qfalse;
	glConfig.stencilBits = 0;
	glConfig.doStencilShadowsInOneDrawcall = qfalse;
	glConfig.textureEnvAddAvailable = qfalse;
	amiga_mtexVertexColor = 1;
	glConfig.textureCompression = TC_NONE;
	glConfig.textureFilterAnisotropicAvailable = qfalse;
	glConfig.maxTextureFilterAnisotropy = 0;
	glConfig.clampToEdgeAvailable = qfalse;
	glConfig.maxActiveTextures = 0;
	ri.Cvar_Set( "r_ext_texture_filter_anisotropic_avail", "0" );

	/* Dynamic glow needs texture rectangles and vertex/fragment programs or
	   register combiners. As where tr_init.cpp finds them missing. */
	g_bDynamicGlowSupported = false;
	ri.Cvar_Set( "r_DynamicGlow", "0" );

	if (!r_allowExtensions->integer)
	{
		ri.Printf(PRINT_ALL, "*** IGNORING OPENGL EXTENSIONS ***\n");
		return;
	}

	ri.Printf(PRINT_ALL, "Initializing minigl.library extensions\n");

	/* MiniGL's multitexture and array locking are part of its core API
	   rather than advertised extensions, so ask for the unit count
	   directly. */
	units = 0;
	glGetIntegerv(GL_MAX_TEXTURE_UNITS_ARB, &units);
	glConfig.maxActiveTextures = units;

	if (r_ext_multitexture->integer && units > 1)
	{
		qglMultiTexCoord2fARB = stub_glMultiTexCoord2fARB;
		qglActiveTextureARB = stub_glActiveTextureARB;
		qglClientActiveTextureARB = stub_glClientActiveTextureARB;
		ri.Printf(PRINT_ALL, "...using GL_ARB_multitexture (%d units)\n", units);

		/* GL_ADD (texture_env_add): not in GL_EXTENSIONS, though the SDK has
		   it since 29.1. r_ext_texture_env_add 1 tests what the driver does
		   (GLimp_ProbeMultitexture), 2 uses it untested, 0 not at all. The
		   test also tells whether the vertex colour survives two textures. */
		if (GLimp_ProbeMultitexture() && r_ext_texture_env_add->integer)
			glConfig.textureEnvAddAvailable = qtrue;
		if (r_ext_texture_env_add->integer == 2)
			glConfig.textureEnvAddAvailable = qtrue;
		ri.Printf(PRINT_ALL, "...%s GL_EXT_texture_env_add\n",
			glConfig.textureEnvAddAvailable ? "using" : "not using");
		if (!amiga_mtexVertexColor)
			ri.Printf(PRINT_ALL, "...two textures only where the vertex colour is not needed\n");
	}
	else
	{
		ri.Printf(PRINT_ALL, "...not using GL_ARB_multitexture\n");
	}

	if (r_ext_compiled_vertex_array->integer)
	{
		qglLockArraysEXT = stub_glLockArraysEXT;
		qglUnlockArraysEXT = stub_glUnlockArraysEXT;
		ri.Printf(PRINT_ALL, "...using GL_EXT_compiled_vertex_array\n");
	}
	else
	{
		ri.Printf(PRINT_ALL, "...not using GL_EXT_compiled_vertex_array\n");
	}
}
