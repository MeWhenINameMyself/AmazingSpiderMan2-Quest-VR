// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 88): what the renderer counts for the log (vr/play_told.inl says it every 10 s, when there was any): the
// lines beside these counters are said a few times a run, these go on. Written by the thread that draws.
#include <atomic>

namespace tvr::glx {
struct GlTold {
    std::atomic<long> quads{0};      // interface pictures left out: their texture was gone (they would have been black)
    std::atomic<long> errors{0};     // the graphics chip refused something in an eye's drawing
    std::atomic<unsigned> error{0};  // ... which error, last
    std::atomic<long> night{0};      // the city by night given to a program (its rooms or its sun changed)
    std::atomic<long> webs{0};       // the game's own webs painted in his colour
};
inline GlTold g_gl_told;
}  // namespace tvr::glx
