// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59 D): two small rules of what he is told in play. Pure: tests/world_told_test.cpp
// (tools/test_world_told.py).
//  - someone_falls: "Falling! Look at them ..." only while the game offers them. Its gift of the web to a moving point (the quests'
//    0x40, pad_asks.h) stays set for good once a quest gave it: 550 of the 550 lines of the owner's logs that say "someone falls"
//    were no fall, their buttons none (546) or the Survey sign (0x4, 4 of them: the hint came up there, logs 23, 30, 31). A real
//    fall shows HUD button 3 (0x571930), the one a trigger's A presses then. That button is also the one of everything he lifts,
//    pulls, throws or disarms, so it must be up for the point the game found (fall_point): 0x571c04 gives the player that
//    point's own entity as the button's object (0x281bd8: +0x30c the bit 8, its id at +0x4cc), a script (0x31c83c) the thing's.
//  - FightLines (item 8, "a white strand in fights"): every thing that can draw a thin white line while he fights, counted frame by
//    frame and told in one log line as the fight ends, so that a video's strand has a name.
#pragma once

#include <cstdint>
#include <cstdio>

#include "vr/minimap.h"

namespace tvr {

// 1.0.1 (item 53, session 91): the end of a prompt that has a hint: true each frame once it was gone for kPromptOver s.
inline constexpr double kPromptOver = 0.6;
struct PromptHint {
    double at = -10;
    bool over(bool up, double now) {
        if (up) at = now;
        return !up && now - at > kPromptOver;
    }
};
// True once, the first time `it` is so.
struct OnceSo {
    bool was = false;
    bool now(bool it) { return it && !was ? (was = true) : false; }
};

// 1.0.1 (item 53): no hint in a fight. On the big screen (`flat`) by the last blows and his state now: `fighting` (web_taps.h
// FightLatch) stands still outside 3D play, so one begun in 3D and taken there would hold every hint back for good (rev_rows).
inline bool hints_quiet(bool play_3d, bool flat, bool combat, bool fighting, bool blow) {
    return (play_3d && (combat || fighting)) || (flat && (combat || blow));
}

// `gift` pad_asks.h PadAsks::falling, `buttons` game_events.h hud_a_buttons().
inline constexpr std::uint32_t kFallButton = 1u << 3;
inline bool someone_falls(bool gift, std::uint32_t buttons) { return gift && (buttons & kFallButton) != 0; }

// Whether that button is up for the web point the game found near him (the player's +0x3e4, its object in the map [[0x134f9f4]],
// whose entity is +0x44: 0x280054): 1 it is, 0 for something else, -1 unreadable. `rd(address, u32&)` a guest read that may fail.
template <class Read>
int fall_point(Read&& rd, std::uint32_t bias) {
    std::uint32_t player = 0, state = 0, object = 0, dock = 0, list = 0, map = 0, root = 0, point = 0, entity = 0;
    if (!rd(minimap::kPlayerGlobal + bias, player) || player == 0 || !rd(player + 0x30c, state) || !rd(player + 0x4cc, object) ||
        !rd(player + 0x3e4, dock)) {
        return -1;
    }
    if ((state & 8u) == 0 || static_cast<std::int32_t>(dock) == minimap::kNoId) return 0;
    if (!rd(0x134f9f4 + bias, list) || list == 0 || !rd(list, map) || map == 0 || !rd(map + minimap::kMapRoot, root)) return -1;
    const int found = minimap::map_find(rd, map + minimap::kMapHeader, root, static_cast<std::int32_t>(dock), point);
    if (found <= 0) return found;
    return !rd(point + 0x44, entity) ? -1 : entity == object ? 1 : 0;
}

struct FightLines {
    enum Kind : int {
        kOwnWeb = 0,   // his own web (a trigger's or a grip's: swing_physics.h), from either wrist
        kGameWeb,      // a line of the game's own (a web strike, a yank, a finisher), drawn from his wrist
        kHudRay,       // the HUD pointer's ray
        kOtherRay,     // the phone's or the VR options' pointer's ray
        kGameShot,     // the game's own camera on him: its web model is not hidden there
        kKinds
    };
    long frames = 0;
    long lines[kKinds] = {};
    long ray_kept = 0;  // frames in which the HUD pointer's ray was left out (hud_ray.h)

    void frame(const bool (&drawn)[kKinds], bool kept) {
        frames++;
        for (int i = 0; i < kKinds; i++) lines[i] += drawn[i] ? 1 : 0;
        ray_kept += kept ? 1 : 0;
    }
    bool any() const {
        long n = ray_kept;
        for (long l : lines) n += l;
        return n > 0;
    }
    void text(char* out, std::size_t size) const {
        std::snprintf(out, size, "his own webs in %ld of %ld frames, a line of the game's from his wrist %ld, the HUD pointer's ray %ld "
                                 "(left out %ld), the phone's or the options' ray %ld, the game's own shot of him %ld",
                      lines[kOwnWeb], frames, lines[kGameWeb], lines[kHudRay], ray_kept, lines[kOtherRay], lines[kGameShot]);
    }
};

}  // namespace tvr
