// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 57) for the tests: an OpenGL ES 3 context on ANGLE's software driver (mask_gl_test.cpp, mask_tap_test.cpp).
#pragma once

inline bool start_gl() {
    const auto more = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay dpy = EGL_NO_DISPLAY;
    if (more != nullptr) {
        const EGLint a[] = {0x3203, 0x3450, 0x3209, 0x3487, EGL_NONE};  // ANGLE: Vulkan, SwiftShader
        dpy = more(0x3202, nullptr, a);
    }
    if (dpy == EGL_NO_DISPLAY) dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major = 0, minor = 0, n = 0;
    if (!eglInitialize(dpy, &major, &minor)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_NONE};
    EGLConfig cfg;
    if (eglChooseConfig(dpy, want, &cfg, 1, &n) != EGL_TRUE || n < 1) return false;
    const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE}, attr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    const EGLSurface s = eglCreatePbufferSurface(dpy, cfg, pb);
    const EGLContext c = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, attr);
    return c != EGL_NO_CONTEXT && eglMakeCurrent(dpy, s, s, c) == EGL_TRUE;
}
