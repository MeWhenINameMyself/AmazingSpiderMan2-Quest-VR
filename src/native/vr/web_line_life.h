// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 1.0.1 (item 35; the owner: "the web kind of gets stuck in certain moments. Like first it was in combat ... Now ... when I'm
// in dialogue with someone, and it didn't really go away even after I shot a web"; players: "webs rendering in random
// directions unprompted"). Pure logic (engine_camera.cpp uses it; tests/web_line_life_test.cpp drives it).
// In first person his webs are the port's strands; a web line of the game's (0x2c313c, its state at W+0x310) is drawn as a
// strand from his wrist while it flies (1) or holds (2) (tasm2vr.cpp web_strands; the game's own model is hidden). Until 1.0.1
// nothing bounded how long that lasted. What the game's update does (re/bin/libtasm2arm32.so 0x2c313c):
//  - state 1 (its "start" clip, played as it is shot by the pool 0x2eedfc) turns 2 only once that clip's controller W+0x168
//    says it is over (vtbl +0x24); then "idle" and "ev_mc_web_tension";
//  - state 2 stays only while the line is one of his swing lines (player +0x420 / +0x424; his class's +0x110 is "return 1"),
//    else it turns 3 ("end") at once, and 0 (back in the pool) when that clip is over.
// A line whose clip stops (the player's log "vr_log (1).txt" 865-1066 s: a strand from his left wrist on almost every frame
// for three minutes, no shot of his, no swing line of his, its model hidden by the game itself from 895 s) stays 1 for good,
// and its strand with it, from his wrist, after every shot of the other hand and every Physics web of his (those are drawn
// over it only while they last). The game shows the line by its object's flag W+0x14c bit 0 (the setter 0x28f3f4, vtbl
// +0x78: set as the pool shoots it, cleared as it is put away).
// Now a line of the game's is his web only while the game shows it, and only as long as the game's own clips last: flying
// at most kFlyMost seconds of play, held while it is his swing line (the game's swing, however long he swings) or for a
// moment if not, going at most kGoingMost. The play's seconds count only between updates kGapMost apart: a pause or a held
// play (no updates) never ages a line. A line shown again (the pool shot it anew) starts over.
#include <cstdint>

namespace web_line_life {

constexpr double kFlyMost = 1.5;        // s: the game's "start" clip (its swing sound came at most 0.68 s after the trigger)
constexpr double kHeldNotHisMost = 1.0;  // s: a line held that is not his swing line turns 3 on its next update
constexpr double kGoingMost = 1.5;       // s: its "end" clip
constexpr double kGapMost = 0.1;         // s: a longer gap between two updates is the game holding its play: not counted

enum class Why : int { kDrawn = 0, kHidden = 1, kFlyingTooLong = 2, kHeldNotHis = 3, kGoingTooLong = 4 };

inline const char* why_text(Why w) {
    switch (w) {
        case Why::kHidden: return "the game hides it";
        case Why::kFlyingTooLong: return "still flying past the game's shot";
        case Why::kHeldNotHis: return "held but no swing line of his";
        case Why::kGoingTooLong: return "still going past the game's end";
        default: return "drawn";
    }
}

// One line of the game's as the updates show it.
struct Life {
    std::uint32_t web = 0;
    int state = 0;
    double in_state = 0;   // seconds of play in this state
    double last = -1;      // the last update's time (-1: none)
    bool shown = false;

    Why step(std::uint32_t w, int st, bool his, bool shown_now, double now) {
        const bool fresh = w != web || st != state || (shown_now && !shown);  // (shown again: the pool shot it anew)
        if (fresh) {
            web = w;
            state = st;
            in_state = 0;
        } else if (last >= 0 && now > last) {
            const double gap = now - last;
            in_state += gap < kGapMost ? gap : kGapMost;
        }
        last = now;
        shown = shown_now;
        if (!shown_now) return Why::kHidden;
        if (st == 1 && in_state > kFlyMost) return Why::kFlyingTooLong;
        if (st == 2 && !his && in_state > kHeldNotHisMost) return Why::kHeldNotHis;
        if (st == 3 && in_state > kGoingMost) return Why::kGoingTooLong;
        return Why::kDrawn;
    }
};

// Each hand's lines (a hand may have two in one step: the last one going as the next is shot): a few kept by their address.
struct Lives {
    static constexpr int kMost = 4;
    Life life[kMost];

    Why step(std::uint32_t w, int st, bool his, bool shown_now, double now) {
        int at = -1, oldest = 0;
        for (int i = 0; i < kMost; i++) {
            if (life[i].web == w && life[i].last >= 0) at = i;
            if (life[i].last < life[oldest].last) oldest = i;
        }
        if (at < 0) {
            at = oldest;
            life[at] = Life{};
        }
        return life[at].step(w, st, his, shown_now, now);
    }
};

// 1.0.1 (item 35) a web of his own (Physics, tasm2vr.cpp g_phys) lives while that hand's trigger holds it (Motion::web_out)
// or the other hand's grip took it (by_grip): one live with neither is left on his wrist (it would go only once he left
// it 65 m behind, web_swing.h web_left_behind): it lets go.
// 1.0.2 (his 1.0.1 test: "when I zip with one hand, there's like a weird lone web that's just super like a straight web coming out of
// the other hand ... every now and then with like either hand"; his video 0:46.4 to 0:46.8). A zip lets his web go at once, and the
// game's own swing under it goes on for up to half a second more, from the hand the GAME chose: its line, dead straight as a
// held one is, was drawn as a strand from a hand that had shot nothing. With Physics swinging his webs are the port's alone (web_haptics
// has known it since 0.6.5): a line of the game's is drawn only where a web of the port's is out of that hand (it may stand in for it).
inline bool game_line_drawn(bool physics, bool his_web_out) { return !physics || his_web_out; }

inline bool his_web_orphaned(bool rope_live, bool by_grip, bool trigger_holds) { return rope_live && !by_grip && !trigger_holds; }

}  // namespace web_line_life
