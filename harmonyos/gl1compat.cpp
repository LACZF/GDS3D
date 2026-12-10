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

//  Implementation of the OpenGL 1.x fixed function compatibility layer
//  for HarmonyOS. See gl1compat.h for the design.
//
//  The layer emulates the fixed function subset used by the GDS3D
//  engine on top of OpenGL ES 3:
//
//  * Matrix stacks and transformations are tracked on the CPU. The
//    combined modelview-projection matrix is uploaded per draw call.
//  * Immediate mode (glBegin/glEnd) collects vertices into a client
//    array which is streamed through a scratch VBO at glEnd.
//  * Fixed function lighting (one light, color material), fog and
//    flat/smooth shading are implemented in a single GLSL ES 3.00
//    shader pair. Flat shading uses the "flat" interpolation
//    qualifier (provoking vertex), which matches the desktop GL
//    behaviour the engine relies on: Renderer::emitTriangles() only
//    stores a normal on the last vertex of each triangle.
//  * GL_QUADS are converted to triangles at flush time.
//  * glPolygonMode(GL_FRONT_AND_BACK, GL_LINE) (wireframe) converts
//    triangle indices to line indices on the fly.
//  * Display lists are stubs: they are only used by renderer.cpp when
//    VBOs are unavailable, and VBOs are core (hence always available)
//    on OpenGL ES 3. Renderer::init() forces enableVBO on HarmonyOS.

#define GL1COMPAT_NO_REMAP
#include "gl1compat.h"
#include "font8x8_basic.h"

#include <hilog/log.h>
#include <stdlib.h>
#include <string.h>

#define GL1C_LOG_DOMAIN 0x003D
#define GL1C_LOG_TAG "GDS3D"
#define GL1C_LOGE(...) OH_LOG_Print(LOG_APP, LOG_ERROR, GL1C_LOG_DOMAIN, GL1C_LOG_TAG, __VA_ARGS__)

#define GL1C_STACK_DEPTH 32
#define GL1C_MAX_IMMEDIATE_VERTS 65536

// Immediate mode vertex: position, normal, color (fixed function
// semantics: the current color/normal at the time of glVertex*)
struct gl1c_imvert_t {
    GLfloat pos[3];
    GLfloat normal[3];
    GLfloat color[4];
};

struct gl1c_state_t {
    // Matrix state (column-major, OpenGL layout)
    GLfloat projection[16];
    GLfloat modelview[16];
    GLfloat projStack[GL1C_STACK_DEPTH][16];
    GLint projDepth;
    GLfloat mvStack[GL1C_STACK_DEPTH][16];
    GLint mvDepth;
    GLenum matrixMode;

    // Current vertex state
    GLfloat color[4];
    GLfloat normal[3];

    // Rasterization state
    GLenum shadeModel;
    GLenum polygonMode;

    // Lighting state (fixed function defaults)
    GLboolean lighting;
    GLboolean colorMaterial;
    GLboolean light0;
    GLfloat globalAmbient[4];
    GLfloat materialAmbient[4];
    GLfloat materialDiffuse[4];
    GLfloat lightAmbient[4];
    GLfloat lightDiffuse[4];
    GLfloat lightPosition[4];   // eye space

    // Fog state (fixed function defaults)
    GLboolean fog;
    GLint fogMode;
    GLfloat fogDensity;
    GLfloat fogStart;
    GLfloat fogEnd;
    GLfloat fogColor[4];

    // Immediate mode
    GLboolean inBegin;
    GLenum beginMode;
    gl1c_imvert_t verts[GL1C_MAX_IMMEDIATE_VERTS];
    GLsizei vertCount;
};

static gl1c_state_t gl1c = {
    {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1},     // projection = identity
    {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1},     // modelview = identity
    {{0}}, 0, {{0}}, 0,
    GL_MODELVIEW,
    {1.0f, 1.0f, 1.0f, 1.0f},                  // color
    {0.0f, 0.0f, 1.0f},                        // normal
    GL_SMOOTH,
    GL_FILL,
    GL_FALSE, GL_FALSE, GL_FALSE,
    {0.2f, 0.2f, 0.2f, 1.0f},                  // global ambient
    {0.2f, 0.2f, 0.2f, 1.0f},                  // material ambient
    {0.8f, 0.8f, 0.8f, 1.0f},                  // material diffuse
    {0.0f, 0.0f, 0.0f, 1.0f},                  // light0 ambient
    {1.0f, 1.0f, 1.0f, 1.0f},                  // light0 diffuse
    {0.0f, 0.0f, 1.0f, 0.0f},                  // light0 position
    GL_FALSE,
    GL_EXP,
    1.0f, 0.0f, 1.0f,
    {0.0f, 0.0f, 0.0f, 0.0f},                  // fog color
    GL_FALSE,
    0,
    {{0}},
    0
};

// OpenGL ES 3 objects
static struct {
    GLboolean inited;

    GLuint prog;
    GLint locMVP;
    GLint locModelView;
    GLint locNormalMatrix;
    GLint locFlatShading;
    GLint locLighting;
    GLint locColorMaterial;
    GLint locLight0Enabled;
    GLint locMaterialAmbient;
    GLint locMaterialDiffuse;
    GLint locGlobalAmbient;
    GLint locLightAmbient;
    GLint locLightDiffuse;
    GLint locLightPosition;
    GLint locFogEnabled;
    GLint locFogColor;
    GLint locFogDensity;
    GLint locFogMode;
    GLint locFogStart;
    GLint locFogEnd;

    GLuint engineVAO;   // vertex array state of the engine (glVertexPointer etc.)
    GLuint scratchVAO;  // immediate mode vertex array state
    GLuint scratchVBO;
    GLuint scratchIBO;  // element buffer inside scratchVAO
    GLuint lineIBO;     // element buffer for converted (wireframe) draws

    GLushort *lineIdx;  // scratch index buffer for index conversion
    GLsizei lineIdxCap;
} gl1c_gl;

// ---------------------------------------------------------------------------
// Matrix helpers (column-major)
// ---------------------------------------------------------------------------

static GLfloat *gl1c_currentMatrix(void)
{
    return gl1c.matrixMode == GL_PROJECTION ? gl1c.projection : gl1c.modelview;
}

static void gl1c_mat4Identity(GLfloat *m)
{
    memset(m, 0, 16 * sizeof(GLfloat));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

// out = a * b (column-major)
static void gl1c_mat4Mul(GLfloat *out, const GLfloat *a, const GLfloat *b)
{
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
            out[c*4+r] = a[r] * b[c*4] + a[4+r] * b[c*4+1] + a[8+r] * b[c*4+2] + a[12+r] * b[c*4+3];
}

// Inverse transpose of the upper left 3x3 of a column-major 4x4 matrix
static void gl1c_normalMatrix(GLfloat *out, const GLfloat *m)
{
    GLfloat a = m[0], b = m[4], c = m[8];
    GLfloat d = m[1], e = m[5], f = m[9];
    GLfloat g = m[2], h = m[6], i = m[10];

    // Adjugate of the 3x3 part
    GLfloat A =  e*i - f*h, B =  f*g - d*i, C =  d*h - e*g;
    GLfloat D =  c*h - b*i, E =  a*i - c*g, F =  c*d - a*h;
    GLfloat G =  b*f - c*e, H =  b*g - a*f, I =  a*e - b*d;

    GLfloat det = a*A + b*B + c*C;
    if (det == 0.0f || det != det) // singular or NaN
    {
        // Fall back to the identity (3x3, column-major)
        out[0] = 1.0f; out[3] = 0.0f; out[6] = 0.0f;
        out[1] = 0.0f; out[4] = 1.0f; out[7] = 0.0f;
        out[2] = 0.0f; out[5] = 0.0f; out[8] = 1.0f;
        return;
    }
    GLfloat inv = 1.0f / det;

    // (M^-1)^T = adjugate / det, stored column-major
    out[0] = A*inv; out[3] = B*inv; out[6] = C*inv;
    out[1] = D*inv; out[4] = E*inv; out[7] = F*inv;
    out[2] = G*inv; out[5] = H*inv; out[8] = I*inv;
}

// out = m * v (column-major 4x4 times vec4)
static void gl1c_mat4Xform4(GLfloat *out, const GLfloat *m, const GLfloat *v)
{
    for (int r = 0; r < 4; r++)
        out[r] = m[r]*v[0] + m[4+r]*v[1] + m[8+r]*v[2] + m[12+r]*v[3];
}

// ---------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------

static const char *gl1c_vertexSource =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec3 aPosition;\n"
    "in vec3 aNormal;\n"
    "in vec4 aColor;\n"
    "uniform mat4 uMVP;\n"
    "uniform mat4 uModelView;\n"
    "uniform mat3 uNormalMatrix;\n"
    "uniform bool uFlatShading;\n"
    "uniform bool uLighting;\n"
    "uniform bool uColorMaterial;\n"
    "uniform bool uLight0Enabled;\n"
    "uniform vec4 uMaterialAmbient;\n"
    "uniform vec4 uMaterialDiffuse;\n"
    "uniform vec4 uGlobalAmbient;\n"
    "uniform vec4 uLightAmbient;\n"
    "uniform vec4 uLightDiffuse;\n"
    "uniform vec4 uLightPosition;\n"
    "out vec4 vColorSmooth;\n"
    "flat out vec4 vColorFlat;\n"
    "out float vEyeDist;\n"
    "void main()\n"
    "{\n"
    "    gl_Position = uMVP * vec4(aPosition, 1.0);\n"
    "    vec4 eye = uModelView * vec4(aPosition, 1.0);\n"
    "    vEyeDist = length(eye.xyz);\n"
    "    vec4 color;\n"
    "    if (uLighting)\n"
    "    {\n"
    "        vec3 N = normalize(uNormalMatrix * aNormal);\n"
    "        vec4 matAmb = uColorMaterial ? aColor : uMaterialAmbient;\n"
    "        vec4 matDiff = uColorMaterial ? aColor : uMaterialDiffuse;\n"
    "        color = vec4(uGlobalAmbient.rgb * matAmb.rgb, matDiff.a);\n"
    "        if (uLight0Enabled)\n"
    "        {\n"
    "            color.rgb += uLightAmbient.rgb * matAmb.rgb;\n"
    "            vec3 L;\n"
    "            if (uLightPosition.w == 0.0)\n"
    "                L = normalize(uLightPosition.xyz);\n"
    "            else\n"
    "                L = normalize(uLightPosition.xyz / uLightPosition.w - eye.xyz);\n"
    "            color.rgb += uLightDiffuse.rgb * matDiff.rgb * max(dot(N, L), 0.0);\n"
    "        }\n"
    "    }\n"
    "    else\n"
    "    {\n"
    "        color = aColor;\n"
    "    }\n"
    "    vColorSmooth = color;\n"
    "    vColorFlat = color;\n"
    "}\n";

static const char *gl1c_fragmentSource =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec4 vColorSmooth;\n"
    "flat in vec4 vColorFlat;\n"
    "in float vEyeDist;\n"
    "uniform bool uFlatShading;\n"
    "uniform bool uFogEnabled;\n"
    "uniform vec4 uFogColor;\n"
    "uniform float uFogDensity;\n"
    "uniform int uFogMode;\n"
    "uniform float uFogStart;\n"
    "uniform float uFogEnd;\n"
    "out vec4 fragColor;\n"
    "void main()\n"
    "{\n"
    "    vec4 color = uFlatShading ? vColorFlat : vColorSmooth;\n"
    "    if (uFogEnabled)\n"
    "    {\n"
    "        float f;\n"
    "        if (uFogMode == 2049) // GL_EXP2\n"
    "            f = exp(-uFogDensity * uFogDensity * vEyeDist * vEyeDist);\n"
    "        else if (uFogMode == 2048) // GL_EXP\n"
    "            f = exp(-uFogDensity * vEyeDist);\n"
    "        else // GL_LINEAR\n"
    "            f = clamp((uFogEnd - vEyeDist) / (uFogEnd - uFogStart), 0.0, 1.0);\n"
    "        f = clamp(f, 0.0, 1.0);\n"
    "        color.rgb = mix(uFogColor.rgb, color.rgb, f);\n"
    "    }\n"
    "    fragColor = color;\n"
    "}\n";

static GLuint gl1c_compileShader(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    if (!shader)
        return 0;
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE)
    {
        char log[512];
        GLsizei len = 0;
        glGetShaderInfoLog(shader, sizeof(log), &len, log);
        GL1C_LOGE("gl1compat: shader compile failed: %{public}s", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static void gl1c_init(void)
{
    gl1c_gl.inited = GL_TRUE;

    GLuint vs = gl1c_compileShader(GL_VERTEX_SHADER, gl1c_vertexSource);
    GLuint fs = gl1c_compileShader(GL_FRAGMENT_SHADER, gl1c_fragmentSource);
    if (!vs || !fs)
    {
        GL1C_LOGE("gl1compat: could not compile the fixed function emulation shaders");
        return;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, 0, "aPosition");
    glBindAttribLocation(prog, 1, "aNormal");
    glBindAttribLocation(prog, 2, "aColor");
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE)
    {
        char log[512];
        GLsizei len = 0;
        glGetProgramInfoLog(prog, sizeof(log), &len, log);
        GL1C_LOGE("gl1compat: program link failed: %{public}s", log);
        return;
    }
    gl1c_gl.prog = prog;

    gl1c_gl.locMVP = glGetUniformLocation(prog, "uMVP");
    gl1c_gl.locModelView = glGetUniformLocation(prog, "uModelView");
    gl1c_gl.locNormalMatrix = glGetUniformLocation(prog, "uNormalMatrix");
    gl1c_gl.locFlatShading = glGetUniformLocation(prog, "uFlatShading");
    gl1c_gl.locLighting = glGetUniformLocation(prog, "uLighting");
    gl1c_gl.locColorMaterial = glGetUniformLocation(prog, "uColorMaterial");
    gl1c_gl.locLight0Enabled = glGetUniformLocation(prog, "uLight0Enabled");
    gl1c_gl.locMaterialAmbient = glGetUniformLocation(prog, "uMaterialAmbient");
    gl1c_gl.locMaterialDiffuse = glGetUniformLocation(prog, "uMaterialDiffuse");
    gl1c_gl.locGlobalAmbient = glGetUniformLocation(prog, "uGlobalAmbient");
    gl1c_gl.locLightAmbient = glGetUniformLocation(prog, "uLightAmbient");
    gl1c_gl.locLightDiffuse = glGetUniformLocation(prog, "uLightDiffuse");
    gl1c_gl.locLightPosition = glGetUniformLocation(prog, "uLightPosition");
    gl1c_gl.locFogEnabled = glGetUniformLocation(prog, "uFogEnabled");
    gl1c_gl.locFogColor = glGetUniformLocation(prog, "uFogColor");
    gl1c_gl.locFogDensity = glGetUniformLocation(prog, "uFogDensity");
    gl1c_gl.locFogMode = glGetUniformLocation(prog, "uFogMode");
    gl1c_gl.locFogStart = glGetUniformLocation(prog, "uFogStart");
    gl1c_gl.locFogEnd = glGetUniformLocation(prog, "uFogEnd");

    // Engine vertex array object (glVertexPointer/glNormalPointer state)
    glGenVertexArrays(1, &gl1c_gl.engineVAO);
    glBindVertexArray(gl1c_gl.engineVAO);

    // Scratch vertex array object for immediate mode
    glGenVertexArrays(1, &gl1c_gl.scratchVAO);
    glGenBuffers(1, &gl1c_gl.scratchVBO);
    glGenBuffers(1, &gl1c_gl.scratchIBO);
    glGenBuffers(1, &gl1c_gl.lineIBO);
    glBindVertexArray(gl1c_gl.scratchVAO);
    glBindBuffer(GL_ARRAY_BUFFER, gl1c_gl.scratchVBO);
    GLsizei stride = (GLsizei) sizeof(gl1c_imvert_t);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void *) 0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void *) (sizeof(GLfloat) * 3));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void *) (sizeof(GLfloat) * 6));
    glEnableVertexAttribArray(2);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl1c_gl.scratchIBO);

    // Back to the engine vertex array
    glBindVertexArray(gl1c_gl.engineVAO);
}

// Upload the tracked fixed function state to the shader and make the
// emulation program active. Called before every draw.
static void gl1c_applyState(void)
{
    if (!gl1c_gl.inited)
        gl1c_init();
    if (!gl1c_gl.prog)
        return;

    glUseProgram(gl1c_gl.prog);

    GLfloat mvp[16];
    gl1c_mat4Mul(mvp, gl1c.projection, gl1c.modelview);
    glUniformMatrix4fv(gl1c_gl.locMVP, 1, GL_FALSE, mvp);
    glUniformMatrix4fv(gl1c_gl.locModelView, 1, GL_FALSE, gl1c.modelview);

    GLfloat nm[9];
    gl1c_normalMatrix(nm, gl1c.modelview);
    glUniformMatrix3fv(gl1c_gl.locNormalMatrix, 1, GL_FALSE, nm);

    // The current color is the constant vertex attribute used whenever
    // the color attribute array is disabled (i.e. for non-immediate draws)
    glVertexAttrib4f(2, gl1c.color[0], gl1c.color[1], gl1c.color[2], gl1c.color[3]);

    glUniform1i(gl1c_gl.locFlatShading, gl1c.shadeModel == GL_FLAT);
    glUniform1i(gl1c_gl.locLighting, gl1c.lighting != GL_FALSE);
    glUniform1i(gl1c_gl.locColorMaterial, gl1c.colorMaterial != GL_FALSE);
    glUniform1i(gl1c_gl.locLight0Enabled, gl1c.light0 != GL_FALSE);
    glUniform4fv(gl1c_gl.locMaterialAmbient, 1, gl1c.materialAmbient);
    glUniform4fv(gl1c_gl.locMaterialDiffuse, 1, gl1c.materialDiffuse);
    glUniform4fv(gl1c_gl.locGlobalAmbient, 1, gl1c.globalAmbient);
    glUniform4fv(gl1c_gl.locLightAmbient, 1, gl1c.lightAmbient);
    glUniform4fv(gl1c_gl.locLightDiffuse, 1, gl1c.lightDiffuse);
    glUniform4fv(gl1c_gl.locLightPosition, 1, gl1c.lightPosition);
    glUniform1i(gl1c_gl.locFogEnabled, gl1c.fog != GL_FALSE);
    glUniform4fv(gl1c_gl.locFogColor, 1, gl1c.fogColor);
    glUniform1f(gl1c_gl.locFogDensity, gl1c.fogDensity);
    glUniform1i(gl1c_gl.locFogMode, gl1c.fogMode);
    glUniform1f(gl1c_gl.locFogStart, gl1c.fogStart);
    glUniform1f(gl1c_gl.locFogEnd, gl1c.fogEnd);
}

// Ensure the scratch line index buffer can hold "count" indices
static GLushort *gl1c_lineIndices(GLsizei count)
{
    if (count > gl1c_gl.lineIdxCap)
    {
        GLsizei cap = gl1c_gl.lineIdxCap ? gl1c_gl.lineIdxCap : 4096;
        while (cap < count)
            cap *= 2;
        GLushort *grown = (GLushort *) realloc(gl1c_gl.lineIdx, cap * sizeof(GLushort));
        if (!grown)
            return NULL;
        gl1c_gl.lineIdx = grown;
        gl1c_gl.lineIdxCap = cap;
    }
    return gl1c_gl.lineIdx;
}

// ---------------------------------------------------------------------------
// Immediate mode
// ---------------------------------------------------------------------------

static void gl1c_flushImmediate(void)
{
    GLsizei n = gl1c.vertCount;
    if (n <= 0)
        return;

    gl1c_applyState();

    GLenum mode = gl1c.beginMode;
    GLsizei idxCount = 0;
    const GLushort *indices = NULL;
    GLboolean useIndices = GL_FALSE;

    switch (mode)
    {
    case GL_POINTS:
    case GL_LINE_STRIP:
    case GL_LINE_LOOP:
        // Drawn directly from the vertex array
        break;
    case GL_LINES:
        n -= n % 2;
        break;
    case GL_TRIANGLES:
        n -= n % 3;
        if (gl1c.polygonMode == GL_LINE)
        {
            GLsizei ntri = n / 3;
            GLushort *idx = gl1c_lineIndices(ntri * 6);
            if (idx)
            {
                for (GLsizei t = 0; t < ntri; t++)
                {
                    GLushort b = (GLushort) (t * 3);
                    GLsizei o = t * 6;
                    idx[o+0] = b;     idx[o+1] = (GLushort) (b+1);
                    idx[o+2] = (GLushort) (b+1); idx[o+3] = (GLushort) (b+2);
                    idx[o+4] = (GLushort) (b+2); idx[o+5] = b;
                }
                indices = idx;
                idxCount = ntri * 6;
                mode = GL_LINES;
                useIndices = GL_TRUE;
            }
        }
        break;
    case GL_QUADS:
    {
        GLsizei nq = n / 4;
        if (gl1c.polygonMode == GL_LINE)
        {
            GLushort *idx = gl1c_lineIndices(nq * 8);
            if (idx)
            {
                for (GLsizei q = 0; q < nq; q++)
                {
                    GLushort b = (GLushort) (q * 4);
                    GLsizei o = q * 8;
                    idx[o+0] = b;     idx[o+1] = (GLushort) (b+1);
                    idx[o+2] = (GLushort) (b+1); idx[o+3] = (GLushort) (b+2);
                    idx[o+4] = (GLushort) (b+2); idx[o+5] = (GLushort) (b+3);
                    idx[o+6] = (GLushort) (b+3); idx[o+7] = b;
                }
                indices = idx;
                idxCount = nq * 8;
                mode = GL_LINES;
                useIndices = GL_TRUE;
            }
        }
        else
        {
            GLushort *idx = gl1c_lineIndices(nq * 6);
            if (idx)
            {
                for (GLsizei q = 0; q < nq; q++)
                {
                    GLushort b = (GLushort) (q * 4);
                    GLsizei o = q * 6;
                    idx[o+0] = b;     idx[o+1] = (GLushort) (b+1);
                    idx[o+2] = (GLushort) (b+2);
                    idx[o+3] = b;     idx[o+4] = (GLushort) (b+2);
                    idx[o+5] = (GLushort) (b+3);
                }
                indices = idx;
                idxCount = nq * 6;
                mode = GL_TRIANGLES;
                useIndices = GL_TRUE;
            }
        }
        break;
    }
    case GL_POLYGON:
    case GL_TRIANGLE_FAN:
        mode = GL_TRIANGLE_FAN;
        if (gl1c.polygonMode == GL_LINE)
            mode = GL_LINE_LOOP;
        break;
    default:
        gl1c.vertCount = 0;
        return;
    }

    if (n <= 0 || (useIndices && idxCount <= 0))
    {
        gl1c.vertCount = 0;
        return;
    }

    // Stream the vertices through the scratch VBO
    glBindBuffer(GL_ARRAY_BUFFER, gl1c_gl.scratchVBO);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) n * (GLsizeiptr) sizeof(gl1c_imvert_t), gl1c.verts, GL_STREAM_DRAW);

    glBindVertexArray(gl1c_gl.scratchVAO);
    if (useIndices)
    {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl1c_gl.scratchIBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) idxCount * (GLsizeiptr) sizeof(GLushort), indices, GL_STREAM_DRAW);
        glDrawElements(mode, idxCount, GL_UNSIGNED_SHORT, NULL);
    }
    else
    {
        glDrawArrays(mode, 0, n);
    }

    // Restore the engine vertex array
    glBindVertexArray(gl1c_gl.engineVAO);
    gl1c.vertCount = 0;
}

void glBegin(GLenum mode)
{
    gl1c.inBegin = GL_TRUE;
    gl1c.beginMode = mode;
    gl1c.vertCount = 0;
}

void glEnd(void)
{
    gl1c.inBegin = GL_FALSE;
    gl1c_flushImmediate();
}

static void gl1c_addVertex(GLfloat x, GLfloat y, GLfloat z)
{
    if (gl1c.vertCount >= GL1C_MAX_IMMEDIATE_VERTS)
        gl1c_flushImmediate();
    gl1c_imvert_t *v = &gl1c.verts[gl1c.vertCount++];
    v->pos[0] = x; v->pos[1] = y; v->pos[2] = z;
    v->normal[0] = gl1c.normal[0];
    v->normal[1] = gl1c.normal[1];
    v->normal[2] = gl1c.normal[2];
    v->color[0] = gl1c.color[0];
    v->color[1] = gl1c.color[1];
    v->color[2] = gl1c.color[2];
    v->color[3] = gl1c.color[3];
}

void glVertex2f(GLfloat x, GLfloat y) { gl1c_addVertex(x, y, 0.0f); }
void glVertex2i(GLint x, GLint y) { gl1c_addVertex((GLfloat) x, (GLfloat) y, 0.0f); }
void glVertex3f(GLfloat x, GLfloat y, GLfloat z) { gl1c_addVertex(x, y, z); }
void glVertex3i(GLint x, GLint y, GLint z) { gl1c_addVertex((GLfloat) x, (GLfloat) y, (GLfloat) z); }

void glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha)
{
    gl1c.color[0] = red;
    gl1c.color[1] = green;
    gl1c.color[2] = blue;
    gl1c.color[3] = alpha;
}

void glNormal3f(GLfloat nx, GLfloat ny, GLfloat nz)
{
    gl1c.normal[0] = nx;
    gl1c.normal[1] = ny;
    gl1c.normal[2] = nz;
}

// ---------------------------------------------------------------------------
// Matrix stacks
// ---------------------------------------------------------------------------

void glMatrixMode(GLenum mode)
{
    if (mode == GL_MODELVIEW || mode == GL_PROJECTION)
        gl1c.matrixMode = mode;
}

void glLoadIdentity(void)
{
    gl1c_mat4Identity(gl1c_currentMatrix());
}

void glLoadMatrixf(const GLfloat *m)
{
    if (m)
        memcpy(gl1c_currentMatrix(), m, 16 * sizeof(GLfloat));
}

void glPushMatrix(void)
{
    if (gl1c.matrixMode == GL_PROJECTION)
    {
        if (gl1c.projDepth < GL1C_STACK_DEPTH)
            memcpy(gl1c.projStack[gl1c.projDepth++], gl1c.projection, 16 * sizeof(GLfloat));
    }
    else
    {
        if (gl1c.mvDepth < GL1C_STACK_DEPTH)
            memcpy(gl1c.mvStack[gl1c.mvDepth++], gl1c.modelview, 16 * sizeof(GLfloat));
    }
}

void glPopMatrix(void)
{
    if (gl1c.matrixMode == GL_PROJECTION)
    {
        if (gl1c.projDepth > 0)
            memcpy(gl1c.projection, gl1c.projStack[--gl1c.projDepth], 16 * sizeof(GLfloat));
    }
    else
    {
        if (gl1c.mvDepth > 0)
            memcpy(gl1c.modelview, gl1c.mvStack[--gl1c.mvDepth], 16 * sizeof(GLfloat));
    }
}

void glOrtho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top,
             GLdouble nearVal, GLdouble farVal)
{
    GLfloat o[16];
    GLfloat rl = (GLfloat) (right - left);
    GLfloat tb = (GLfloat) (top - bottom);
    GLfloat fn = (GLfloat) (farVal - nearVal);

    memset(o, 0, sizeof(o));
    o[0]  = 2.0f / rl;
    o[5]  = 2.0f / tb;
    o[10] = -2.0f / fn;
    o[12] = (GLfloat) (-(right + left) / (right - left));
    o[13] = (GLfloat) (-(top + bottom) / (top - bottom));
    o[14] = (GLfloat) (-(farVal + nearVal) / (farVal - nearVal));
    o[15] = 1.0f;

    // M = M * O
    GLfloat *m = gl1c_currentMatrix();
    GLfloat tmp[16];
    gl1c_mat4Mul(tmp, m, o);
    memcpy(m, tmp, sizeof(tmp));
}

// ---------------------------------------------------------------------------
// Lighting, fog and rasterization state
// ---------------------------------------------------------------------------

void glShadeModel(GLenum mode)
{
    if (mode == GL_FLAT || mode == GL_SMOOTH)
        gl1c.shadeModel = mode;
}

void glLightfv(GLenum light, GLenum pname, const GLfloat *params)
{
    if (light != GL_LIGHT0 || !params)
        return;
    switch (pname)
    {
    case GL_AMBIENT:
        memcpy(gl1c.lightAmbient, params, 4 * sizeof(GLfloat));
        break;
    case GL_DIFFUSE:
        memcpy(gl1c.lightDiffuse, params, 4 * sizeof(GLfloat));
        break;
    case GL_POSITION:
        // The light position is transformed by the current modelview
        // matrix at the time of the call (fixed function semantics)
        gl1c_mat4Xform4(gl1c.lightPosition, gl1c.modelview, params);
        break;
    default:
        break;
    }
}

void glFogi(GLenum pname, GLint param)
{
    if (pname == GL_FOG_MODE)
        gl1c.fogMode = param;
}

void glFogf(GLenum pname, GLfloat param)
{
    switch (pname)
    {
    case GL_FOG_DENSITY:
        gl1c.fogDensity = param;
        break;
    case GL_FOG_START:
        gl1c.fogStart = param;
        break;
    case GL_FOG_END:
        gl1c.fogEnd = param;
        break;
    default:
        break;
    }
}

void glFogfv(GLenum pname, const GLfloat *params)
{
    if (!params)
        return;
    switch (pname)
    {
    case GL_FOG_MODE:
        gl1c.fogMode = (GLint) params[0];
        break;
    case GL_FOG_DENSITY:
        gl1c.fogDensity = params[0];
        break;
    case GL_FOG_START:
        gl1c.fogStart = params[0];
        break;
    case GL_FOG_END:
        gl1c.fogEnd = params[0];
        break;
    case GL_FOG_COLOR:
        memcpy(gl1c.fogColor, params, 4 * sizeof(GLfloat));
        break;
    default:
        break;
    }
}

void glPolygonMode(GLenum face, GLenum mode)
{
    (void) face;
    if (mode == GL_POINT || mode == GL_LINE || mode == GL_FILL)
        gl1c.polygonMode = mode;
}

// ---------------------------------------------------------------------------
// Intercepted core entry points
// ---------------------------------------------------------------------------

void gl1c_glEnable(GLenum cap)
{
    switch (cap)
    {
    case GL_LIGHTING:
        gl1c.lighting = GL_TRUE;
        return;
    case GL_COLOR_MATERIAL:
        gl1c.colorMaterial = GL_TRUE;
        return;
    case GL_LIGHT0:
        gl1c.light0 = GL_TRUE;
        return;
    case GL_FOG:
        gl1c.fog = GL_TRUE;
        return;
    case GL_LINE_SMOOTH:
        // Line smoothing is not available in OpenGL ES, ignore
        return;
    case GL_MULTISAMPLE:
        // Multisampling is controlled by the EGL config, ignore
        return;
    default:
        glEnable(cap);
        return;
    }
}

void gl1c_glDisable(GLenum cap)
{
    switch (cap)
    {
    case GL_LIGHTING:
        gl1c.lighting = GL_FALSE;
        return;
    case GL_COLOR_MATERIAL:
        gl1c.colorMaterial = GL_FALSE;
        return;
    case GL_LIGHT0:
        gl1c.light0 = GL_FALSE;
        return;
    case GL_FOG:
        gl1c.fog = GL_FALSE;
        return;
    case GL_LINE_SMOOTH:
    case GL_MULTISAMPLE:
        return;
    default:
        glDisable(cap);
        return;
    }
}

void gl1c_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices)
{
    if (!gl1c_gl.inited)
        gl1c_init();
    if (!gl1c_gl.prog)
        return;

    // Wireframe rendering of indexed triangles requires an index
    // conversion, everything else passes straight through
    if (mode != GL_TRIANGLES || type != GL_UNSIGNED_SHORT || gl1c.polygonMode != GL_LINE)
    {
        gl1c_applyState();
        glDrawElements(mode, count, type, indices);
        return;
    }

    GLsizei ntri = count / 3;
    GLushort *idx = gl1c_lineIndices(ntri * 6);
    if (!idx)
    {
        gl1c_applyState();
        glDrawElements(mode, count, type, indices);
        return;
    }

    // Fetch the source indices, either from the bound element buffer or
    // from client memory
    GLint elemBuf = 0;
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elemBuf);
    const GLushort *src;
    if (elemBuf)
    {
        src = (const GLushort *) glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER,
              (GLsizeiptr) indices, (GLsizeiptr) count * (GLsizeiptr) sizeof(GLushort), GL_MAP_READ_BIT);
        if (!src)
        {
            gl1c_applyState();
            glDrawElements(mode, count, type, indices);
            return;
        }
    }
    else
    {
        src = (const GLushort *) indices;
    }

    for (GLsizei t = 0; t < ntri; t++)
    {
        GLushort b = src[t*3];
        GLushort b1 = src[t*3+1];
        GLushort b2 = src[t*3+2];
        GLsizei o = t * 6;
        idx[o+0] = b;  idx[o+1] = b1;
        idx[o+2] = b1; idx[o+3] = b2;
        idx[o+4] = b2; idx[o+5] = b;
    }

    if (elemBuf)
        glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER);

    gl1c_applyState();
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl1c_gl.lineIBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) ntri * 6 * (GLsizeiptr) sizeof(GLushort), idx, GL_STREAM_DRAW);
    glDrawElements(GL_LINES, ntri * 6, GL_UNSIGNED_SHORT, NULL);
    // Restore the element buffer binding of the engine vertex array
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint) elemBuf);
}

void gl1c_glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                       GLenum format, GLenum type, void *pixels)
{
    // OpenGL ES 3 is only required to support RGBA/UNSIGNED_BYTE
    // readback. Convert when the engine asks for RGB.
    if (format == GL_RGB && type == GL_UNSIGNED_BYTE && width > 0 && height > 0)
    {
        GLubyte *rgba = (GLubyte *) malloc((size_t) width * height * 4);
        if (rgba)
        {
            glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
            GLubyte *dst = (GLubyte *) pixels;
            if (dst)
            {
                size_t n = (size_t) width * height;
                for (size_t i = 0; i < n; i++)
                {
                    dst[i*3+0] = rgba[i*4+0];
                    dst[i*3+1] = rgba[i*4+1];
                    dst[i*3+2] = rgba[i*4+2];
                }
            }
            free(rgba);
            return;
        }
    }
    glReadPixels(x, y, width, height, format, type, pixels);
}

// ---------------------------------------------------------------------------
// Client vertex arrays (fixed function vertex pointer state)
// ---------------------------------------------------------------------------

static void gl1c_bindEngineVAO(void)
{
    GLint cur = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &cur);
    if ((GLuint) cur != gl1c_gl.engineVAO)
        glBindVertexArray(gl1c_gl.engineVAO);
}

void glEnableClientState(GLenum array)
{
    if (!gl1c_gl.inited)
        gl1c_init();
    gl1c_bindEngineVAO();
    if (array == GL_VERTEX_ARRAY)
        glEnableVertexAttribArray(0);
    else if (array == GL_NORMAL_ARRAY)
        glEnableVertexAttribArray(1);
}

void glDisableClientState(GLenum array)
{
    if (!gl1c_gl.inited)
        gl1c_init();
    gl1c_bindEngineVAO();
    if (array == GL_VERTEX_ARRAY)
        glDisableVertexAttribArray(0);
    else if (array == GL_NORMAL_ARRAY)
        glDisableVertexAttribArray(1);
}

void glVertexPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    if (!gl1c_gl.inited)
        gl1c_init();
    gl1c_bindEngineVAO();
    glVertexAttribPointer(0, size, type, GL_FALSE, stride, pointer);
}

void glNormalPointer(GLenum type, GLsizei stride, const void *pointer)
{
    if (!gl1c_gl.inited)
        gl1c_init();
    gl1c_bindEngineVAO();
    glVertexAttribPointer(1, 3, type, GL_FALSE, stride, pointer);
}

// ---------------------------------------------------------------------------
// Bitmap font text rendering (overlay windows)
// ---------------------------------------------------------------------------

// Glyph atlas: 16 x 8 grid of 8x8 glyphs (128 chars), one channel
#define GL1C_ATLAS_COLS      16
#define GL1C_ATLAS_W         (GL1C_FONT_W * GL1C_ATLAS_COLS)
#define GL1C_ATLAS_ROWS      (128 / GL1C_ATLAS_COLS)
#define GL1C_ATLAS_H         (GL1C_FONT_H * GL1C_ATLAS_ROWS)
#define GL1C_TEXT_MAX_CHARS  256

static struct {
    GLboolean inited;

    GLuint prog;
    GLint locMVP;
    GLint locColor;
    GLint locTex;

    GLuint tex;  // glyph atlas, GL_R8
    GLuint vao;
    GLuint vbo;
} gl1c_text = {
    GL_FALSE, 0, 0, 0, 0, 0, 0, 0
};

static const char *gl1c_textVertexSource =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec2 aPosition;\n"
    "in vec2 aUV;\n"
    "uniform mat4 uMVP;\n"
    "out vec2 vUV;\n"
    "void main()\n"
    "{\n"
    "    gl_Position = uMVP * vec4(aPosition, 0.0, 1.0);\n"
    "    vUV = aUV;\n"
    "}\n";

static const char *gl1c_textFragmentSource =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec2 vUV;\n"
    "uniform vec4 uColor;\n"
    "uniform sampler2D uTex;\n"
    "out vec4 fragColor;\n"
    "void main()\n"
    "{\n"
    "    fragColor = vec4(uColor.rgb, uColor.a * texture(uTex, vUV).r);\n"
    "}\n";

static void gl1c_initText(void)
{
    gl1c_text.inited = GL_TRUE;

    GLuint vs = gl1c_compileShader(GL_VERTEX_SHADER, gl1c_textVertexSource);
    GLuint fs = gl1c_compileShader(GL_FRAGMENT_SHADER, gl1c_textFragmentSource);
    if (!vs || !fs)
    {
        GL1C_LOGE("gl1compat: could not compile the text rendering shaders");
        return;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, 0, "aPosition");
    glBindAttribLocation(prog, 1, "aUV");
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE)
    {
        char log[512];
        GLsizei len = 0;
        glGetProgramInfoLog(prog, sizeof(log), &len, log);
        GL1C_LOGE("gl1compat: text program link failed: %{public}s", log);
        return;
    }
    gl1c_text.prog = prog;
    gl1c_text.locMVP = glGetUniformLocation(prog, "uMVP");
    gl1c_text.locColor = glGetUniformLocation(prog, "uColor");
    gl1c_text.locTex = glGetUniformLocation(prog, "uTex");

    // Save the bindings modified below
    GLint saveActiveTex = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &saveActiveTex);
    GLint saveTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saveTex);

    // Pack the font into a single channel atlas. Glyph c occupies the
    // cell ((c % cols) * 8, (c / cols) * 8); font8x8_basic rows go top
    // to bottom and bit 0 of a byte is the leftmost pixel.
    GLubyte pixels[GL1C_ATLAS_H * GL1C_ATLAS_W];
    for (int c = 0; c < 128; c++)
    {
        int cx = (c % GL1C_ATLAS_COLS) * GL1C_FONT_W;
        int cy = (c / GL1C_ATLAS_COLS) * GL1C_FONT_H;
        for (int r = 0; r < GL1C_FONT_H; r++)
            for (int col = 0; col < GL1C_FONT_W; col++)
                pixels[(cy + r) * GL1C_ATLAS_W + cx + col] =
                    (font8x8_basic[c][r] >> col) & 1 ? 255 : 0;
    }

    glGenTextures(1, &gl1c_text.tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gl1c_text.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, GL1C_ATLAS_W, GL1C_ATLAS_H, 0,
                 GL_RED, GL_UNSIGNED_BYTE, pixels);
    // The glyphs are sampled 1:1 (8 texels per 8 pixels), nearest
    // filtering keeps them crisp
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Vertex buffer for the glyph quads: 6 vertices (two triangles) per
    // character, each vertex is (x, y, u, v)
    glGenVertexArrays(1, &gl1c_text.vao);
    glGenBuffers(1, &gl1c_text.vbo);
    glBindVertexArray(gl1c_text.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gl1c_text.vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr) GL1C_TEXT_MAX_CHARS * 6 * 4 * (GLsizeiptr) sizeof(GLfloat),
                 NULL, GL_STREAM_DRAW);
    GLsizei stride = (GLsizei) (4 * sizeof(GLfloat));
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (const void *) 0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                          (const void *) (sizeof(GLfloat) * 2));
    glEnableVertexAttribArray(1);

    glUseProgram(gl1c_text.prog);
    glUniform1i(gl1c_text.locTex, 0);

    // Restore the bindings modified above
    glBindVertexArray(gl1c_gl.engineVAO);
    glActiveTexture((GLenum) saveActiveTex);
    glBindTexture(GL_TEXTURE_2D, (GLuint) saveTex);
}

void gl1c_renderText(GLint x, GLint y, const char *text, const GLfloat color[4], float scale)
{
    if (!text || !text[0] || !color)
        return;
    if (!gl1c_text.inited)
        gl1c_initText();
    if (!gl1c_text.prog)
        return;

    // Scaled glyph metrics: the base metrics are GL1C_FONT_ADVANCE wide
    // and GL1C_FONT_ASCENT + GL1C_FONT_DESCENT tall, multiplied by the
    // per-call "scale" (1.0f = default size)
    GLfloat advance = (GLfloat) GL1C_FONT_ADVANCE * scale;
    GLfloat ascent = (GLfloat) GL1C_FONT_ASCENT * scale;
    GLfloat descent = (GLfloat) GL1C_FONT_DESCENT * scale;

    // Build the glyph quads in the current (y-up 2D ortho) coordinate
    // space: glyph i occupies x + i*advance .. x + (i+1)*advance
    // horizontally and y - descent .. y + ascent vertically. The whole
    // 8x8 atlas cell is stretched to the scaled glyph size.
    GLfloat verts[GL1C_TEXT_MAX_CHARS * 6 * 4];
    GLsizei n = 0;
    GLfloat pen = (GLfloat) x;
    for (const unsigned char *p = (const unsigned char *) text;
         *p != '\0' && n < GL1C_TEXT_MAX_CHARS; p++)
    {
        int c = *p;
        if (c > 127)
            c = '?';  // only basic latin is in the atlas

        GLfloat x0 = pen;
        GLfloat x1 = pen + advance;
        GLfloat y0 = (GLfloat) y - descent;
        GLfloat y1 = (GLfloat) y + ascent;
        // Texture rows are uploaded top first, so the glyph top edge
        // samples the smaller v coordinate
        GLfloat u0 = (GLfloat) ((c % GL1C_ATLAS_COLS) * GL1C_FONT_W) / (GLfloat) GL1C_ATLAS_W;
        GLfloat u1 = u0 + (GLfloat) GL1C_FONT_W / (GLfloat) GL1C_ATLAS_W;
        GLfloat v0 = (GLfloat) ((c / GL1C_ATLAS_COLS) * GL1C_FONT_H) / (GLfloat) GL1C_ATLAS_H;
        GLfloat v1 = v0 + (GLfloat) GL1C_FONT_H / (GLfloat) GL1C_ATLAS_H;

        GLfloat *q = &verts[n * 24];
        int o = 0;
        // (x0, y0) (x1, y0) (x1, y1)
        q[o++] = x0; q[o++] = y0; q[o++] = u0; q[o++] = v1;
        q[o++] = x1; q[o++] = y0; q[o++] = u1; q[o++] = v1;
        q[o++] = x1; q[o++] = y1; q[o++] = u1; q[o++] = v0;
        // (x0, y0) (x1, y1) (x0, y1)
        q[o++] = x0; q[o++] = y0; q[o++] = u0; q[o++] = v1;
        q[o++] = x1; q[o++] = y1; q[o++] = u1; q[o++] = v0;
        q[o++] = x0; q[o++] = y1; q[o++] = u0; q[o++] = v0;

        n++;
        pen += advance;
    }
    if (n <= 0)
        return;

    // Save the state modified below
    GLint saveProg = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &saveProg);
    GLint saveVAO = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &saveVAO);
    GLint saveActiveTex = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &saveActiveTex);
    GLint saveTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saveTex);
    GLint saveBlendSrc = GL_ONE, saveBlendDst = GL_ZERO;
    glGetIntegerv(GL_BLEND_SRC_RGB, &saveBlendSrc);
    glGetIntegerv(GL_BLEND_DST_RGB, &saveBlendDst);
    GLboolean saveBlend = glIsEnabled(GL_BLEND);
    GLboolean saveDepth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean saveCull = glIsEnabled(GL_CULL_FACE);

    glUseProgram(gl1c_text.prog);
    GLfloat mvp[16];
    gl1c_mat4Mul(mvp, gl1c.projection, gl1c.modelview);
    glUniformMatrix4fv(gl1c_text.locMVP, 1, GL_FALSE, mvp);
    glUniform4fv(gl1c_text.locColor, 1, color);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gl1c_text.tex);

    // The atlas holds binary coverage in .r; blend it with the text
    // color and never depth test the overlay glyphs
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glBindVertexArray(gl1c_text.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gl1c_text.vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr) n * 6 * 4 * (GLsizeiptr) sizeof(GLfloat),
                 verts, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, n * 6);

    // Restore the state modified above
    glBindVertexArray((GLuint) saveVAO);
    glUseProgram((GLuint) saveProg);
    glActiveTexture((GLenum) saveActiveTex);
    glBindTexture(GL_TEXTURE_2D, (GLuint) saveTex);
    glBlendFunc((GLenum) saveBlendSrc, (GLenum) saveBlendDst);
    if (saveBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (saveDepth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (saveCull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
}

// ---------------------------------------------------------------------------
// Display lists (stubs, see the comment at the top)
// ---------------------------------------------------------------------------

// Drop the cached OpenGL ES objects of a destroyed EGL context: the
// next use re-creates them on the new context (viewer restart)
void gl1c_reset(void)
{
    memset(&gl1c_gl, 0, sizeof(gl1c_gl));
    memset(&gl1c_text, 0, sizeof(gl1c_text));
}

GLuint glGenLists(GLsizei range)
{
    (void) range;
    return 1;
}

void glNewList(GLuint list, GLenum mode)
{
    (void) list;
    (void) mode;
}

void glEndList(void)
{
}

void glCallList(GLuint list)
{
    (void) list;
}

void glDeleteLists(GLuint list, GLsizei range)
{
    (void) list;
    (void) range;
}
