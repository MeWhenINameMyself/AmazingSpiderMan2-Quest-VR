// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 51 c): a SHARED header of item 51's two sides. The input side (cin: the in-world arrows and strike
// circles on the enemies, combat_moves.h) says here how a prompt it drew was answered, once, on the frame it was: the feedback side
// (cfx: combat_feel.h, tasm2vr.cpp combat_feel_frame) plays the answer's cue (the game's own prompt flash on that enemy, a crisp
// double tick in the hand for a right answer, one dull tap for a wrong one). Pure data (tests/combat_feel_test.cpp).

namespace tvr {

enum CombatCueKind : int {
    kCueNone = 0,
    kCueArrow = 1,    // a directional arrow: the blow went the way it showed (ok) or another way (not ok)
    kCueCircle = 2,   // a strike circle: the fist met it (ok); a circle's miss is no cue (the blow simply landed elsewhere)
    kCueCounter = 3,  // a counter warning: answered in time (ok) or too late / the wrong way (not ok)
};

struct CombatCue {
    bool on = false;   // an answer this frame
    int kind = kCueNone;
    bool ok = false;
    int hand = -1;     // the hand that answered (0 his left, 1 his right; -1 both or none)
    int enemy = -1;    // the game's id of the enemy it was on (object +0x18), -1 unknown
};

}  // namespace tvr
