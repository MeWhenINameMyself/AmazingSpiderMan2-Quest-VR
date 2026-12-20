// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (vis67, vr/dark_cover.h): an eye's picture `tex` (w x h, the headset's image this frame) weighted
// `a` over the calm place under it: its colour and its coverage both times `a` (premultiplied: rgb *= a, alpha = a), so the
// eyes' layer laid over the headset's cube layer by its alpha cross-fades to it (a black picture: the calm place alone at
// a = 0). One triangle over the whole picture, blended by a constant (no texture read, no feedback). Its program not built:
// the coverage alone is set to `a` (a clear of the alpha only: a black picture still shows the calm place; a drawn one adds
// its light over it while it fades), and the caller is told so. GL state the frame's later passes set themselves (the
// framebuffer, viewport, blend, colour mask, program) is left as the snapshot's fade pass leaves it; the blend colour is
// put back. On a real GLES 3 driver: tests/dark_cover_gl_test.cpp (tools/test_dark_cover.py).
#pragma once

#include <GLES3/gl32.h>

#include <algorithm>

namespace tvr {

struct DarkCoverGl {
    GLuint fbo = 0, prog = 0, vao = 0;
    bool failed = false;  // the program would not build: the coverage-only way (told once by the caller)
    bool tried = false;

    static GLuint shader(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    void build() {
        tried = true;
        static const char* kVs = R"(#version 300 es
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
        static const char* kFs = R"(#version 300 es
precision mediump float;
out vec4 o_color;
void main() { o_color = vec4(1.0); }
)";
        const GLuint v = shader(GL_VERTEX_SHADER, kVs), f = shader(GL_FRAGMENT_SHADER, kFs);
        GLint linked = 0;
        if (v != 0 && f != 0) {
            prog = glCreateProgram();
            glAttachShader(prog, v);
            glAttachShader(prog, f);
            glLinkProgram(prog);
            glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        }
        if (v != 0) glDeleteShader(v);
        if (f != 0) glDeleteShader(f);
        if (!linked) {
            if (prog != 0) glDeleteProgram(prog);
            prog = 0;
            failed = true;
            return;
        }
        glGenVertexArrays(1, &vao);
    }

    // True: the picture weighted (rgb and alpha); false: nothing could be done (no texture, no framebuffer).
    bool pass(GLuint tex, int w, int h, float a) {
        if (tex == 0 || w <= 0 || h <= 0) return false;
        a = std::clamp(a, 0.0f, 1.0f);
        if (!tried) build();
        if (fbo == 0) glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
            return false;
        }
        glViewport(0, 0, w, h);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        if (failed) {
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
            glClearColor(0.0f, 0.0f, 0.0f, a);
            glClear(GL_COLOR_BUFFER_BIT);
        } else {
            GLfloat before[4] = {0, 0, 0, 0};
            glGetFloatv(GL_BLEND_COLOR, before);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glEnable(GL_BLEND);
            glBlendEquation(GL_FUNC_ADD);
            glBlendColor(a, a, a, a);
            // rgb = dst * a; alpha = 1 * a (the program writes 1)
            glBlendFuncSeparate(GL_ZERO, GL_CONSTANT_COLOR, GL_CONSTANT_ALPHA, GL_ZERO);
            glUseProgram(prog);
            glBindVertexArray(vao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glBindVertexArray(0);
            glDisable(GL_BLEND);
            glBlendColor(before[0], before[1], before[2], before[3]);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);  // (not kept: the headset's)
        return true;
    }
};

}  // namespace tvr
