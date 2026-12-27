// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 51, the join): vr/cfx_glue.h on the PC: cin's contacts and prompt answers reach cfx's feedback
// once each: the pad's part this frame, the step's part the next frame, never twice (no double knock, no double tick).
#include <cstdio>

#include "vr/cfx_glue.h"

using namespace tvr;

namespace {

int g_fail = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}

CombatContact a_contact(int hand, int by, int enemy) {
    CombatContact c;
    c.on = true;
    c.hand = hand;
    c.by = by;
    c.enemy = enemy;
    c.speed = 3.0f;
    return c;
}

// what combat_feel_arm does at its end: it reads them, then clears them (each frame's own)
void feel_reads(CombatContact (&t)[2], CombatCue& q, int& knocks, int& ticks) {
    for (CombatContact& c : t) {
        if (c.on) knocks++;
        c = CombatContact{};
    }
    if (q.on) ticks++;
    q = CombatCue{};
}

}  // namespace

int main() {
    CombatContact cin_touch[2];
    CombatCue cin_cue;
    CombatContact cfx_touch[2];
    CombatCue cfx_cue;
    cfx_glue::Handed handed;
    int knocks = 0, ticks = 0;

    // frame 1: his right fist touches enemy 7 and meets its strike circle (the pad's part)
    cin_touch[1] = a_contact(1, kByTouch, 7);
    cin_cue = CombatCue{true, kCueCircle, true, 1, 7};
    cfx_glue::take(cin_touch, cin_cue, false, handed, cfx_touch, cfx_cue);
    check(cfx_touch[1].on && cfx_touch[1].enemy == 7 && cfx_touch[1].by == kByTouch, "the pad's touch is handed this frame");
    check(cfx_cue.on && cfx_cue.kind == kCueCircle && cfx_cue.ok, "the pad's circle answer is handed this frame");
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    check(knocks == 1 && ticks == 1, "felt once: one knock, one tick");

    // the same frame after the game's step: nothing new from cin; what was handed is not handed again
    cfx_glue::take(cin_touch, cin_cue, true, handed, cfx_touch, cfx_cue);
    check(!cfx_touch[0].on && !cfx_touch[1].on && !cfx_cue.on, "after the step: the pad's part is never handed twice");

    // frame 2: cin clears (combat51_inputs); no touch at the pad; after the step the game's blow lands on enemy 9 by the left
    // hand and an arrow is followed by it
    cin_touch[0] = cin_touch[1] = CombatContact{};
    cin_cue = CombatCue{};
    cfx_glue::take(cin_touch, cin_cue, false, handed, cfx_touch, cfx_cue);
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    check(knocks == 1 && ticks == 1, "frame 2's pad part: nothing (the old ones are not handed again)");
    cin_touch[0] = a_contact(0, kByGame, 9);
    cin_cue = CombatCue{true, kCueArrow, true, 0, 9};
    cfx_glue::take(cin_touch, cin_cue, true, handed, cfx_touch, cfx_cue);
    check(cfx_touch[0].on && cfx_touch[0].by == kByGame && cfx_cue.on && cfx_cue.kind == kCueArrow,
          "the step's part (the game's blow, the arrow) is handed after the step");

    // frame 3: cin clears again; the next combat_feel_arm reads the step's part of frame 2 (one frame later), once
    cin_touch[0] = cin_touch[1] = CombatContact{};
    cin_cue = CombatCue{};
    cfx_glue::take(cin_touch, cin_cue, false, handed, cfx_touch, cfx_cue);
    check(cfx_touch[0].on && cfx_cue.on, "frame 3's combat_feel_arm still sees frame 2's step part");
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    check(knocks == 2 && ticks == 2, "the step's part felt exactly once");
    cfx_glue::take(cin_touch, cin_cue, true, handed, cfx_touch, cfx_cue);
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    check(knocks == 2 && ticks == 2, "nothing more after frame 3's step");

    // frame 4: a circle met at the pad, then a warning missed after the step (a counter cue outranks the circle in cin):
    // both answers are told (the circle this frame, the missed warning the next), the circle not twice
    cin_cue = CombatCue{true, kCueCircle, true, 1, 4};
    cfx_glue::take(cin_touch, cin_cue, false, handed, cfx_touch, cfx_cue);
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    check(ticks == 3, "frame 4: the circle ticks this frame");
    cin_cue = CombatCue{true, kCueCounter, false, -1, 5};
    cfx_glue::take(cin_touch, cin_cue, true, handed, cfx_touch, cfx_cue);
    check(cfx_cue.on && cfx_cue.kind == kCueCounter && !cfx_cue.ok, "frame 4: the missed warning is handed after the step");
    cin_cue = CombatCue{};
    cfx_glue::take(cin_touch, cin_cue, false, handed, cfx_touch, cfx_cue);
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    check(ticks == 4, "frame 5: the missed warning is felt once");

    // a hand already handed at the pad keeps its one contact a frame (cin sets the game's contact only on a free hand)
    cin_touch[1] = a_contact(1, kByTouch, 2);
    cfx_glue::take(cin_touch, cin_cue, false, handed, cfx_touch, cfx_cue);
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    cfx_glue::take(cin_touch, cin_cue, true, handed, cfx_touch, cfx_cue);
    feel_reads(cfx_touch, cfx_cue, knocks, ticks);
    check(knocks == 3, "one knock for one touch, whatever the step does");

    std::printf("%s: %d failed\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
