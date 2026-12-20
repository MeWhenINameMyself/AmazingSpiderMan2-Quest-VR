// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.6: the watch over the eyes' pictures (the owner's 0.6.5: a black world in both eyes, every menu fine, nothing in the
// log). The port counts the drawn dots of each eye's picture (gl/gl_layer.h dots_begin). Black in either eye for about a
// second while the game draws its scene: the port's newer ways are taken off one after the other (`level`), each kept only
// if it is PROVEN to be what blacks the picture: black with them, drawn without, black with them again, drawn without for
// three counts in a row, black with them a third time. A dark moment of the game's own (a fade, a cut, a light that comes
// and goes) is dark or drawn whatever the level, and changes nothing. Pure: tests/scene_size_test.cpp.
#pragma once

#include <algorithm>

namespace tvr {

struct EyeGuard {
    // 0 as built; 1 each eye the whole of the scene's picture (0.6.4's way); 2 also without 0.6.5's changes to the game's
    // programs (the interface's in the scene, the hidden lenses) and without foveation
    static constexpr int kLevels = 2;
    enum class Event { kNone, kTrying, kFixed, kChance, kGaveUp };
    enum class State { kWatch, kTry, kProve };
    int level = 0;        // in force now
    int kept = 0;         // proven needed
    State state = State::kWatch;
    int trying = 0, black_run = 0;
    int proofs = 0, drawn_run = 0;  // black again without the older way (two are the proof); drawn counts in a row with it
    double quiet_until = 0, quiet_for = 20.0;

    // Counts are wanted often (four a second) while there is a doubt, else once a second.
    double count_every() const { return state != State::kWatch || black_run > 0 ? 0.25 : 1.0; }

    // A count of a frame drawn with `level` in force: `black` either eye's picture, `scene` the game drew its scene then.
    Event count(bool black, bool scene, double now) {
        if (!scene) {
            black_run = 0;
            proofs = drawn_run = 0;
            if (state != State::kWatch) level = kept, state = State::kWatch;
            return Event::kNone;
        }
        switch (state) {
            case State::kWatch:
                black_run = black ? black_run + 1 : 0;
                if (black_run < 4 || now < quiet_until || kept >= kLevels) return Event::kNone;
                trying = level = kept + 1;
                proofs = drawn_run = 0;
                state = State::kTry;
                return Event::kTrying;
            case State::kTry:
                if (!black) {
                    // drawn now: is it black again without it? (the second time: first drawn for three counts, 3/4 s)
                    if (++drawn_run < (proofs == 0 ? 1 : 3)) return Event::kNone;
                    drawn_run = 0;
                    level = kept;
                    state = State::kProve;
                    return Event::kNone;
                }
                drawn_run = 0;
                if (proofs > 0) {  // black with the older way too: the game's own dark
                    level = kept;
                    state = State::kWatch;
                    black_run = proofs = 0;
                    quiet_until = now + 5.0;
                    return Event::kChance;
                }
                if (trying < kLevels) {
                    level = ++trying;
                    return Event::kTrying;
                }
                level = kept;
                state = State::kWatch;
                black_run = 0;
                quiet_until = now + quiet_for;
                quiet_for = std::min(quiet_for * 2.0, 320.0);
                return Event::kGaveUp;
            case State::kProve:
                if (black && ++proofs < 2) {  // once: it may be chance; the older way once more
                    level = trying;
                    state = State::kTry;
                    return Event::kNone;
                }
                state = State::kWatch;
                black_run = proofs = 0;
                if (black) {
                    level = kept = trying;
                    return Event::kFixed;
                }
                quiet_until = now + 5.0;
                return Event::kChance;
        }
        return Event::kNone;
    }
};

}  // namespace tvr
