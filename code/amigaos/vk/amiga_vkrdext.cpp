/*
 * AmigaOS 3.x, Vulkan build (jasp_vk): what the renderer finds in the GL
 * emulation of amiga_vkgl.c. The counterpart of amiga_rdext.cpp, which does
 * this for a minigl.library context.
 *
 * Compiled into the renderer module (rd-vanilla, see the Makefile); it
 * stands in for GLimp_InitExtensions in tr_init.cpp, which asks the system
 * for extensions by name (ri.GL_ExtensionSupported, ri.GL_GetProcAddress).
 * Nothing is looked up or measured here: what the emulation does is known.
 *
 * There: two texture units with GL_MODULATE, GL_REPLACE, GL_DECAL and
 * GL_ADD, the vertex colour and the alpha test with both (the fragment
 * shaders do them), array locking (the locked range is what a draw copies
 * to the GPU), GL_CLAMP_TO_EDGE, a clip plane; with r_vkgamma a gamma ramp
 * (the last pass) and with r_vkstencil a stencil buffer, both said by
 * WIN_Init (amiga_vkglimp.cpp) in glConfig.
 *
 * Not there, and switched off or kept away from here: fixed function fog
 * (r_drawfog 2), copies of the frame buffer into a texture (the refraction
 * effects), texture compression, the renderer's own anisotropy setting
 * (r_vkaniso sets the samplers instead), texture rectangles, vertex and
 * fragment programs, register combiners (so no dynamic glow; r_vkbloom is
 * this build's glow), two-sided stencil, wireframe, stencil read back.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include "tr_local.h"

extern bool g_bDynamicGlowSupported;

/* The vertex colour and GL_ADD work with two textures here (the shaders
   do them); tr_shader.cpp asks. */
int amiga_mtexVertexColor = 1;

/* The game module's cvar for the effects that need a copy of the frame
   buffer; see Amiga_VkFrame. */
static cvar_t *cg_renderToTextureFX;

/* Called from GLimp_InitExtensions (tr_init.cpp) in its place. */
void Amiga_InitExtensions( void )
{
	/* InitOpenGL has just asked the emulation for these. */
	if ( !glConfig.vendor_string ) glConfig.vendor_string = "";
	if ( !glConfig.renderer_string ) glConfig.renderer_string = "";
	if ( !glConfig.version_string ) glConfig.version_string = "";
	if ( !glConfig.extensions_string ) glConfig.extensions_string = "";
	if ( glConfig.maxTextureSize <= 0 )
		glConfig.maxTextureSize = 2048;

	qglMultiTexCoord2fARB = NULL;
	qglActiveTextureARB = NULL;
	qglClientActiveTextureARB = NULL;
	qglLockArraysEXT = NULL;
	qglUnlockArraysEXT = NULL;
	/* The register combiner and vertex/fragment program pointers stay NULL,
	   as tr_init.cpp defines them: nothing looks them up here. */
	qglStencilOpSeparate = NULL;

	/* glConfig.deviceSupportsGamma and stencilBits are WIN_Init's (r_vkgamma,
	   r_vkstencil and what the device has). One set of stencil operations
	   for both faces, as GL 1.x: shadow volumes take two passes. */
	glConfig.doStencilShadowsInOneDrawcall = qfalse;
	glConfig.textureEnvAddAvailable = qfalse;
	glConfig.textureCompression = TC_NONE;
	/* Anisotropic filtering is r_vkaniso's, set on the samplers; the
	   renderer's GL_TEXTURE_MAX_ANISOTROPY_EXT is not looked at. */
	glConfig.textureFilterAnisotropicAvailable = qfalse;
	glConfig.maxTextureFilterAnisotropy = 0;
	glConfig.clampToEdgeAvailable = qtrue;
	glConfig.maxActiveTextures = 0;
	ri.Cvar_Set( "r_ext_texture_filter_anisotropic_avail", "0" );

	/* Dynamic glow needs texture rectangles, copies of the frame buffer and
	   vertex/fragment programs or register combiners. As where tr_init.cpp
	   finds them missing. */
	g_bDynamicGlowSupported = false;
	ri.Cvar_Set( "r_DynamicGlow", "0" );

	/* Registered here so that it is there before the game module starts. */
	cg_renderToTextureFX = ri.Cvar_Get( "cg_renderToTextureFX", "0", CVAR_ARCHIVE );

	if ( !r_allowExtensions->integer )
	{
		ri.Printf( PRINT_ALL, "*** IGNORING OPENGL EXTENSIONS ***\n" );
		return;
	}

	ri.Printf( PRINT_ALL, "Initializing the GL emulation's extensions\n" );

	glConfig.maxActiveTextures = 2;
	if ( r_ext_multitexture->integer )
	{
		qglMultiTexCoord2fARB = vk_glMultiTexCoord2fARB;
		qglActiveTextureARB = vk_glActiveTextureARB;
		qglClientActiveTextureARB = vk_glClientActiveTextureARB;
		ri.Printf( PRINT_ALL, "...using GL_ARB_multitexture (2 units, shaders)\n" );

		/* GL_ADD is one line of the fragment shader here. */
		if ( r_ext_texture_env_add->integer )
		{
			glConfig.textureEnvAddAvailable = qtrue;
			ri.Printf( PRINT_ALL, "...using GL_EXT_texture_env_add\n" );
		}
		else
		{
			ri.Printf( PRINT_ALL, "...not using GL_EXT_texture_env_add\n" );
		}
	}
	else
	{
		ri.Printf( PRINT_ALL, "...not using GL_ARB_multitexture\n" );
	}

	/* The locked range is what a draw copies to the GPU. */
	if ( r_ext_compiled_vertex_array->integer )
	{
		qglLockArraysEXT = vk_glLockArraysEXT;
		qglUnlockArraysEXT = vk_glUnlockArraysEXT;
		ri.Printf( PRINT_ALL, "...using GL_EXT_compiled_vertex_array\n" );
	}
	else
	{
		ri.Printf( PRINT_ALL, "...not using GL_EXT_compiled_vertex_array\n" );
	}
}

/*
 * Called at the start of every frame (RE_BeginFrame): the settings that
 * would take the renderer down a path the GL emulation does not have are
 * put back, and said once each, instead of drawing something wrong.
 */
void Amiga_VkFrame( void )
{
	static int saidFog, saidFX, saidOverdraw, saidTris;

	/* r_drawfog 2 draws a map's global fog with fixed function fog (glFog),
	   which the emulation's shaders do not have; 1 draws it with the fog
	   texture pass, like every other fog. (What only the fixed function
	   path does is lost: the ranged fog of the sniper scope.) */
	if ( r_drawfog->integer == 2 )
	{
		ri.Cvar_Set( "r_drawfog", "1" );
		if ( !saidFog )
		{
			ri.Printf( PRINT_ALL, "r_drawfog 2 (fixed function fog) is not available in the Vulkan build: using r_drawfog 1\n" );
			saidFog = 1;
		}
	}

	/* The force push's and the cloak's refraction draw with a copy of the
	   frame buffer (glCopyTexImage2D), which there is none of here. The game
	   has plain versions of both for cg_renderToTextureFX 0. */
	if ( cg_renderToTextureFX && cg_renderToTextureFX->integer )
	{
		ri.Cvar_Set( "cg_renderToTextureFX", "0" );
		if ( !saidFX )
		{
			ri.Printf( PRINT_ALL, "cg_renderToTextureFX is not available in the Vulkan build: using 0\n" );
			saidFX = 1;
		}
	}

	/* Counts by reading the stencil buffer back, which the emulation
	   cannot: it would report no overdraw at all. */
	if ( r_measureOverdraw->integer )
	{
		ri.Cvar_Set( "r_measureOverdraw", "0" );
		r_measureOverdraw->modified = qfalse;
		if ( !saidOverdraw )
		{
			ri.Printf( PRINT_ALL, "r_measureOverdraw is not available in the Vulkan build\n" );
			saidOverdraw = 1;
		}
	}

	/* Needs glPolygonMode( GL_LINE ); filled, it would paint the view white. */
	if ( r_showtris->integer )
	{
		ri.Cvar_Set( "r_showtris", "0" );
		if ( !saidTris )
		{
			ri.Printf( PRINT_ALL, "r_showtris is not available in the Vulkan build\n" );
			saidTris = 1;
		}
	}
}
