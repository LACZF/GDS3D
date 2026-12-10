//  GDS3D, a program for viewing GDSII files in 3D.
//  Created by Jasper Velner and Michiel Soer, IC-Design Group, University of Twente: http://icd.el.utwente.nl
//
//  Copyright (C) 2013 IC-Design Group, University of Twente.
//
//  This program is free software; you can redistribute it and/or
//  modify it under the terms of the GNU Lesser General Public
//  License as published by the Free Software Foundation; either
//  version 2.1 of the License, or (at your option) any later version.
//  
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
//  Lesser General Public License for more details.
//  
//  You should have received a copy of the GNU Lesser General Public
//  License along with this program; if not, write to the Free Software
//  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA

//  OpenGL 1.x fixed function compatibility layer for the HarmonyOS
//  (OpenHarmony) port of GDS3D.
//
//  HarmonyOS only provides OpenGL ES 3 through EGL. This header, included
//  from gdsoglviewer/renderer.h when __OHOS__ is defined, provides the
//  subset of the desktop OpenGL 1.x API that the GDS3D engine uses:
//
//  * The GL 1.x enums that OpenGL ES 3 headers do not define
//    (GL_LIGHTING, GL_FOG, GL_MODELVIEW, GL_QUADS, ...)
//  * The ARB/EXT extension typedefs and names used by renderer.cpp.
//    VBOs, FBOs, multisample renderbuffers and framebuffer blits are
//    core in OpenGL ES 3, so the extension macros are simply defined
//    and the renderer.cpp function pointers are loaded with the core
//    functions (see Renderer::loadGLExtensions()).
//  * Fixed function pipeline emulation (matrix stack, immediate mode,
//    single light with color material, exponential fog, flat/smooth
//    shading, polygon mode) implemented on top of OpenGL ES 3 with
//    shaders and vertex buffer objects (see gl1compat.cpp).
//
//  Functions that collide with OpenGL ES 3 core entry points
//  (glEnable, glDisable, glDrawElements, glReadPixels) are remapped
//  with preprocessor defines. Define GL1COMPAT_NO_REMAP before
//  including this header to keep the original names (used by
//  gl1compat.cpp).

#ifndef GL1COMPAT_H
#define GL1COMPAT_H

#include <GLES3/gl3.h>

// GL type aliases used by the ARB/EXT extension code in renderer.cpp
typedef khronos_ssize_t GLsizeiptrARB;
// OpenGL ES only has float precision interfaces; keep the desktop GL
// double precision signatures for the fixed function entry points
typedef double GLdouble;

// ---------------------------------------------------------------------------
// GL 1.x enums missing from the OpenGL ES 3 headers (desktop GL values)
// ---------------------------------------------------------------------------

#ifndef GL_QUADS
#define GL_QUADS                       0x0007
#endif
#ifndef GL_POLYGON
#define GL_POLYGON                     0x0009
#endif
#ifndef GL_POINT
#define GL_POINT                       0x1B00
#endif
#ifndef GL_MODELVIEW
#define GL_MODELVIEW                   0x1700
#endif
#ifndef GL_PROJECTION
#define GL_PROJECTION                  0x1701
#endif
#ifndef GL_LINE_SMOOTH
#define GL_LINE_SMOOTH                 0x0B20
#endif
#ifndef GL_LIGHTING
#define GL_LIGHTING                    0x0B50
#endif
#ifndef GL_COLOR_MATERIAL
#define GL_COLOR_MATERIAL              0x0B57
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE                 0x809D
#endif
#ifndef GL_FOG
#define GL_FOG                         0x0B60
#endif
#ifndef GL_FOG_DENSITY
#define GL_FOG_DENSITY                 0x0B62
#endif
#ifndef GL_FOG_START
#define GL_FOG_START                   0x0B63
#endif
#ifndef GL_FOG_END
#define GL_FOG_END                     0x0B64
#endif
#ifndef GL_FOG_MODE
#define GL_FOG_MODE                    0x0B65
#endif
#ifndef GL_FOG_COLOR
#define GL_FOG_COLOR                   0x0B66
#endif
#ifndef GL_EXP
#define GL_EXP                         0x0800
#endif
#ifndef GL_EXP2
#define GL_EXP2                        0x0801
#endif
#ifndef GL_AMBIENT
#define GL_AMBIENT                     0x1200
#endif
#ifndef GL_DIFFUSE
#define GL_DIFFUSE                     0x1201
#endif
#ifndef GL_POSITION
#define GL_POSITION                    0x1203
#endif
#ifndef GL_LIGHT0
#define GL_LIGHT0                      0x4000
#endif
#ifndef GL_FLAT
#define GL_FLAT                        0x1D00
#endif
#ifndef GL_SMOOTH
#define GL_SMOOTH                      0x1D01
#endif
#ifndef GL_LINE
#define GL_LINE                        0x1B01
#endif
#ifndef GL_FILL
#define GL_FILL                        0x1B02
#endif
#ifndef GL_COMPILE
#define GL_COMPILE                     0x1300
#endif
#ifndef GL_EXTENSIONS
#define GL_EXTENSIONS                  0x1F03
#endif
#ifndef GL_VERTEX_ARRAY
#define GL_VERTEX_ARRAY                0x8074
#endif
#ifndef GL_NORMAL_ARRAY
#define GL_NORMAL_ARRAY                0x8075
#endif

// ---------------------------------------------------------------------------
// ARB/EXT names mapped onto the OpenGL ES 3 core names / values
// ---------------------------------------------------------------------------

#define GL_ARB_vertex_buffer_object    1
#define GL_EXT_framebuffer_object      1
#define GL_EXT_framebuffer_multisample 1
#define GL_EXT_framebuffer_blit        1

#ifndef GL_ARRAY_BUFFER_ARB
#define GL_ARRAY_BUFFER_ARB            GL_ARRAY_BUFFER
#endif
#ifndef GL_ELEMENT_ARRAY_BUFFER_ARB
#define GL_ELEMENT_ARRAY_BUFFER_ARB    GL_ELEMENT_ARRAY_BUFFER
#endif
#ifndef GL_FRAMEBUFFER_EXT
#define GL_FRAMEBUFFER_EXT             GL_FRAMEBUFFER
#endif
#ifndef GL_RENDERBUFFER_EXT
#define GL_RENDERBUFFER_EXT            GL_RENDERBUFFER
#endif
#ifndef GL_COLOR_ATTACHMENT0_EXT
#define GL_COLOR_ATTACHMENT0_EXT       GL_COLOR_ATTACHMENT0
#endif
#ifndef GL_DEPTH_ATTACHMENT_EXT
#define GL_DEPTH_ATTACHMENT_EXT        GL_DEPTH_ATTACHMENT
#endif
#ifndef GL_READ_FRAMEBUFFER_EXT
#define GL_READ_FRAMEBUFFER_EXT        GL_READ_FRAMEBUFFER
#endif
#ifndef GL_DRAW_FRAMEBUFFER_EXT
#define GL_DRAW_FRAMEBUFFER_EXT        GL_DRAW_FRAMEBUFFER
#endif
#ifndef GL_MAX_RENDERBUFFER_SIZE_EXT
#define GL_MAX_RENDERBUFFER_SIZE_EXT   GL_MAX_RENDERBUFFER_SIZE
#endif
#ifndef GL_MAX_SAMPLES_EXT
#define GL_MAX_SAMPLES_EXT             GL_MAX_SAMPLES
#endif
#ifndef GL_STATIC_DRAW_ARB
#define GL_STATIC_DRAW_ARB             GL_STATIC_DRAW
#endif
#ifndef GL_DYNAMIC_DRAW_ARB
#define GL_DYNAMIC_DRAW_ARB            GL_DYNAMIC_DRAW
#endif

// Extension function pointer typedefs (used for the renderer.cpp globals).
// All these functions are core in OpenGL ES 3 with identical signatures.

typedef void (*PFNGLGENBUFFERSARBPROC) (GLsizei n, GLuint *buffers);
typedef void (*PFNGLBINDBUFFERARBPROC) (GLenum target, GLuint buffer);
typedef void (*PFNGLBUFFERDATAARBPROC) (GLenum target, GLsizeiptrARB size, const void *data, GLenum usage);
typedef void (*PFNGLDELETEBUFFERSARBPROC) (GLsizei n, const GLuint *buffers);

typedef void (*PFNGLGENFRAMEBUFFERSEXTPROC) (GLsizei n, GLuint *framebuffers);
typedef void (*PFNGLBINDFRAMEBUFFEREXTPROC) (GLenum target, GLuint framebuffer);
typedef void (*PFNGLGENRENDERBUFFERSEXTPROC) (GLsizei n, GLuint *renderbuffers);
typedef void (*PFNGLBINDRENDERBUFFEREXTPROC) (GLenum target, GLuint renderbuffer);
typedef void (*PFNGLRENDERBUFFERSTORAGEEXTPROC) (GLenum target, GLenum internalformat, GLsizei width, GLsizei height);
typedef void (*PFNGLFRAMEBUFFERRENDERBUFFEREXTPROC) (GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer);
typedef void (*PFNGLDELETERENDERBUFFERSEXTPROC) (GLsizei n, const GLuint *renderbuffers);
typedef void (*PFNGLDELETEFRAMEBUFFERSEXTPROC) (GLsizei n, const GLuint *framebuffers);
typedef GLenum (*PFNGLCHECKFRAMEBUFFERSTATUSEXTPROC) (GLenum target);
typedef void (*PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC) (GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height);
typedef void (*PFNGLBLITFRAMEBUFFEREXTPROC) (GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter);

#ifdef __cplusplus
extern "C" {
#endif

// ---------------------------------------------------------------------------
// GL 1.x fixed function API implemented by gl1compat.cpp
// ---------------------------------------------------------------------------

void glBegin(GLenum mode);
void glEnd(void);
void glVertex2f(GLfloat x, GLfloat y);
void glVertex2i(GLint x, GLint y);
void glVertex3f(GLfloat x, GLfloat y, GLfloat z);
void glVertex3i(GLint x, GLint y, GLint z);
void glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
void glNormal3f(GLfloat nx, GLfloat ny, GLfloat nz);

void glMatrixMode(GLenum mode);
void glLoadIdentity(void);
void glLoadMatrixf(const GLfloat *m);
void glPushMatrix(void);
void glPopMatrix(void);
void glOrtho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble nearVal, GLdouble farVal);

void glShadeModel(GLenum mode);
void glLightfv(GLenum light, GLenum pname, const GLfloat *params);
void glFogi(GLenum pname, GLint param);
void glFogf(GLenum pname, GLfloat param);
void glFogfv(GLenum pname, const GLfloat *params);
void glPolygonMode(GLenum face, GLenum mode);

void glEnableClientState(GLenum array);
void glDisableClientState(GLenum array);
void glVertexPointer(GLint size, GLenum type, GLsizei stride, const void *pointer);
void glNormalPointer(GLenum type, GLsizei stride, const void *pointer);

// Display lists are only used by renderer.cpp when VBOs are unavailable.
// OpenGL ES 3 always has VBOs, so Renderer::init() forces enableVBO on
// HarmonyOS and these are never executed; they are stubs for compilation.
GLuint glGenLists(GLsizei range);
void glNewList(GLuint list, GLenum mode);
void glEndList(void);
void glCallList(GLuint list);
void glDeleteLists(GLuint list, GLsizei range);

// Bitmap font text rendering for the overlay windows. Draws "text" with
// the embedded 8x8 public domain font (font8x8_basic.h), using the 2D
// projection/modelview tracked by this layer at call time. The glyphs
// are rendered GL1C_FONT_SCALE times their 8x8 atlas size, multiplied
// by the "scale" argument, so the overlay text stays readable on high
// resolution screens and the overlay windows can enlarge their text.
// The glyph is anchored like the desktop glRasterPos/glCallLists based
// render_text: it extends GL1C_FONT_ASCENT pixels above and
// GL1C_FONT_DESCENT pixels below (x, y) (both scaled), which is
// bottom-left based since the engine 2D ortho is y-up. All touched
// OpenGL ES state is saved and restored.
#define GL1C_FONT_W        8
#define GL1C_FONT_H        8
#define GL1C_FONT_SCALE    2
#define GL1C_FONT_ADVANCE  (GL1C_FONT_W * GL1C_FONT_SCALE)
#define GL1C_FONT_ASCENT   (6 * GL1C_FONT_SCALE)
#define GL1C_FONT_DESCENT  (2 * GL1C_FONT_SCALE)
void gl1c_renderText(GLint x, GLint y, const char *text, const GLfloat color[4], float scale);

// Drop the cached OpenGL ES objects (shaders, VAOs, atlas texture) of a
// destroyed EGL context. Must be called when the viewer is torn down, so
// the layer re-creates them on the context of the next start.
void gl1c_reset(void);

// Core OpenGL ES 3 entry points that need interception. The public GL
// names are remapped below unless GL1COMPAT_NO_REMAP is defined.
void gl1c_glEnable(GLenum cap);
void gl1c_glDisable(GLenum cap);
void gl1c_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices);
void gl1c_glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels);

#ifdef __cplusplus
}
#endif

#ifndef GL1COMPAT_NO_REMAP
#define glEnable       gl1c_glEnable
#define glDisable      gl1c_glDisable
#define glDrawElements gl1c_glDrawElements
#define glReadPixels   gl1c_glReadPixels
#endif

#endif // GL1COMPAT_H
