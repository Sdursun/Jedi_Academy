/*
 * The OpenGL 1.x the renderer is written for, on top of vulkan.library:
 * the Vulkan build (jasp_vk) only. An experiment, brought over from the
 * Jedi Outcast port.
 *
 * The renderer calls qglFoo, which rd-vanilla/qgl.h turns into glFoo, which
 * this header turns into vk_glFoo: the fixed function emulation in
 * amiga_vkgl.c. Mesa's GL/gl.h (in this directory) gives the desktop
 * types, constants and, through these macros, the prototypes of the
 * vk_ functions. Only amiga_vkgl.c sees Vulkan's headers.
 *
 * amiga_vkgl.c is compiled on the operating system's side of the program
 * and the renderer is a module whose own globals get an rd_ prefix (see the
 * Makefile); the vk_ names are not the renderer's, so they stay as they are
 * and the two meet at link time.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#ifndef VK_GL_H
#define VK_GL_H

#define glActiveTextureARB          vk_glActiveTextureARB
#define glAlphaFunc                 vk_glAlphaFunc
#define glArrayElement              vk_glArrayElement
#define glBegin                     vk_glBegin
#define glBindTexture               vk_glBindTexture
#define glBlendFunc                 vk_glBlendFunc
#define glCallList                  vk_glCallList
#define glClear                     vk_glClear
#define glClearColor                vk_glClearColor
#define glClearDepth                vk_glClearDepth
#define glClearStencil              vk_glClearStencil
#define glClientActiveTextureARB    vk_glClientActiveTextureARB
#define glClipPlane                 vk_glClipPlane
#define glColor3f                   vk_glColor3f
#define glColor4f                   vk_glColor4f
#define glColor4ub                  vk_glColor4ub
#define glColor4ubv                 vk_glColor4ubv
#define glColorMask                 vk_glColorMask
#define glColorPointer              vk_glColorPointer
#define glCopyTexImage2D            vk_glCopyTexImage2D
#define glCopyTexSubImage2D         vk_glCopyTexSubImage2D
#define glCullFace                  vk_glCullFace
#define glDeleteLists               vk_glDeleteLists
#define glDeleteTextures            vk_glDeleteTextures
#define glDepthFunc                 vk_glDepthFunc
#define glDepthMask                 vk_glDepthMask
#define glDepthRange                vk_glDepthRange
#define glDisable                   vk_glDisable
#define glDisableClientState        vk_glDisableClientState
#define glDrawArrays                vk_glDrawArrays
#define glDrawBuffer                vk_glDrawBuffer
#define glDrawElements              vk_glDrawElements
#define glEnable                    vk_glEnable
#define glEnableClientState         vk_glEnableClientState
#define glEnd                       vk_glEnd
#define glEndList                   vk_glEndList
#define glFinish                    vk_glFinish
#define glFogf                      vk_glFogf
#define glFogfv                     vk_glFogfv
#define glFogi                      vk_glFogi
#define glFrustum                   vk_glFrustum
#define glGenLists                  vk_glGenLists
#define glGetDoublev                vk_glGetDoublev
#define glGetError                  vk_glGetError
#define glGetFloatv                 vk_glGetFloatv
#define glGetIntegerv               vk_glGetIntegerv
#define glGetString                 vk_glGetString
#define glIsEnabled                 vk_glIsEnabled
#define glLineWidth                 vk_glLineWidth
#define glLoadIdentity              vk_glLoadIdentity
#define glLoadMatrixf               vk_glLoadMatrixf
#define glMatrixMode                vk_glMatrixMode
#define glMultiTexCoord2fARB        vk_glMultiTexCoord2fARB
#define glNewList                   vk_glNewList
#define glNormal3fv                 vk_glNormal3fv
#define glNormalPointer             vk_glNormalPointer
#define glOrtho                     vk_glOrtho
#define glPointSize                 vk_glPointSize
#define glPolygonMode               vk_glPolygonMode
#define glPolygonOffset             vk_glPolygonOffset
#define glPopMatrix                 vk_glPopMatrix
#define glPushMatrix                vk_glPushMatrix
#define glReadPixels                vk_glReadPixels
#define glRotatef                   vk_glRotatef
#define glScissor                   vk_glScissor
#define glShadeModel                vk_glShadeModel
#define glStencilFunc               vk_glStencilFunc
#define glStencilMask               vk_glStencilMask
#define glStencilOp                 vk_glStencilOp
#define glTexCoord2f                vk_glTexCoord2f
#define glTexCoord2fv               vk_glTexCoord2fv
#define glTexCoordPointer           vk_glTexCoordPointer
#define glTexEnvf                   vk_glTexEnvf
#define glTexImage2D                vk_glTexImage2D
#define glTexParameterf             vk_glTexParameterf
#define glTexParameterfv            vk_glTexParameterfv
#define glTexParameteri             vk_glTexParameteri
#define glTexSubImage2D             vk_glTexSubImage2D
#define glTranslatef                vk_glTranslatef
#define glVertex2f                  vk_glVertex2f
#define glVertex3f                  vk_glVertex3f
#define glVertex3fv                 vk_glVertex3fv
#define glVertexPointer             vk_glVertexPointer
#define glViewport                  vk_glViewport

/* The renderer's own extension definitions (qgl.h) are used, not glext.h. */
#define GL_GLEXT_LEGACY
#include "GL/gl.h"

/* Not in Mesa's GL 1.x header. */
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT       0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT   0x84FF
#endif

/* Mesa's gl.h has GL_ARB_multitexture itself, so the renderer's glext.h
   leaves its section out, and with it the function pointer types qgl.h
   declares the qgl...ARB pointers with. */
typedef void ( *PFNGLACTIVETEXTUREARBPROC )( GLenum texture );
typedef void ( *PFNGLCLIENTACTIVETEXTUREARBPROC )( GLenum texture );
typedef void ( *PFNGLMULTITEXCOORD2FARBPROC )( GLenum target, GLfloat s, GLfloat t );

#ifdef __cplusplus
extern "C" {
#endif

void vk_glLockArraysEXT( GLint first, GLsizei count );
void vk_glUnlockArraysEXT( void );

/* Not GL: vertexes that stay in a buffer of the GPU (the world, models that
   never move), drawn by their indexes alone. The colour of a draw is the
   vertex colour (without its rgb with flag 1, without its alpha with flag 2)
   times rgba; with flag 4 texture unit 0 takes the second coordinates (the
   lightmap's), and tcmod, when given, changes unit 0's coordinates: s * [0]
   + [2], t * [1] + [3]. Everything else is the GL state, as for
   glDrawElements. */
#define VKGL_STATIC_NORGB       1
#define VKGL_STATIC_NOALPHA     2
#define VKGL_STATIC_TC1         4
void vk_glStaticReset( void );
int vk_glStaticAlloc( int count );      /* the first vertex, -1: full */
void vk_glStaticVertex( int index, const float *xyz, const unsigned char *rgba, const float *st0, const float *st1 );
void vk_glStaticDraw( int flags, const unsigned char *rgba, const float *tcmod, int count, const unsigned int *indexes );

#ifdef __cplusplus
}
#endif

#endif
