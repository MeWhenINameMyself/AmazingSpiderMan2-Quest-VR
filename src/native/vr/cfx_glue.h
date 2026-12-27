// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 51, the join of its two sides): hands the input side's (cin, combat_moves.h) contacts and prompt
// answers to the feedback side (cfx, combat_feel.h), each ONCE. cin fills them in two places each frame: after the pad (his fist
// touching a body, a strike circle met, a counter answered) and after the game's step (the game's own landed blow with no touch,
// an arrow followed or not, a warning missed). cfx reads them in combat_feel_arm, after the pad. So: the pad's part is handed
// before combat_feel_arm (felt this frame), the step's part right after the step (felt by the next frame's combat_feel_arm, one
// frame later). A contact or an answer already handed is never handed again (no double knock, no double tick); combat_feel_arm
// clears what it read each frame and everything when its gate shuts. Pure (tests/cfx_glue_test.cpp).
#include "vr/combat_contact.h"
#include "vr/combat_cue.h"

namespace tvr::cfx_glue {

struct Handed {
    bool touch[2] = {false, false};  // this frame's contact of each hand already handed
    CombatCue cue;                   // this frame's answer already handed (on = one was)
};

inline bool same_cue(const CombatCue& a, const CombatCue& b) {
    return a.on == b.on && a.kind == b.kind && a.ok == b.ok && a.hand == b.hand && a.enemy == b.enemy;
}

// after_step false: the pad's part (a new frame: nothing handed yet); true: the step's part of the same frame.
inline void take(const CombatContact (&cin_touch)[2], const CombatCue& cin_cue, bool after_step, Handed& handed,
                 CombatContact (&cfx_touch)[2], CombatCue& cfx_cue) {
    if (!after_step) handed = Handed{};
    for (int h = 0; h < 2; h++) {
        if (cin_touch[h].on && !handed.touch[h]) {
            cfx_touch[h] = cin_touch[h];
            handed.touch[h] = true;
        }
    }
    if (cin_cue.on && !(handed.cue.on && same_cue(cin_cue, handed.cue))) {
        cfx_cue = cin_cue;
        handed.cue = cin_cue;
    }
}

}  // namespace tvr::cfx_glue
