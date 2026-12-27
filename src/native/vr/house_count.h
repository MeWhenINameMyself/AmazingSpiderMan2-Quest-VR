// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107, point 9): what houses hide, counted while he plays (vr/house_shadow.h has the rule): the game's side.
// The city culls its things in one place, 0x4c2198, once a picture (in two halves on two threads when it shares the work): there the
// game's list, its picture and its houses are at hand at once. The hook looks, writes nothing into the game and always lets it go on.
#pragma once

#include <cstddef>
#include <cstdint>

#include "core/host.h"

namespace tvr::houses {


bool list_hook(Cpu& cpu);  // r0: the list: its begin, its end, what stays, the picture's planes, the game's houses
// Each frame, before the game's step. `on`: the test recorder's option: off, the hook returns at once and nothing is kept.
// `apart` cm between his eyes in the game's world; `draws` with the eyes' matrices in the last frame's 3D picture (-1: none).
void frame(bool on, float apart, long draws, double now);
// The game's file of houses is asked for (the frame's side reads it, once); then given, or `d` null and why not.
bool wanted();
void given(const std::uint8_t* d, std::size_t n, const char* why);

}  // namespace tvr::houses
