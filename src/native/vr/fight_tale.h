// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.2: A FIGHT TOLD IN THE LOG (the owner: "make sure logs properly report combos/moves/prompts allat stuff to be sure
// nothing is missed in combat"). His 1.0.1 log named a move by its number alone, told no web move, counter of the air or wrap as it
// began, and never the combo's number. Now every move the game begins has its name and the combo it stands at, the end of each combo is
// told, and each fight ends in one line. The log alone: nothing of a fight reads this back.
// Pure: tests/fight_tale_test.cpp, tools/test_fight_tale.py.
#include <algorithm>
#include <cstdio>
#include <string>

namespace tvr::tale {

// The game's fighting moves by their skill (its graphs' states; no_webs.h, combat_blow.h, combat_speed.h kClips).
constexpr const char* move_name(int s) {
    switch (s) {
        case 61: return "combo blow 1";
        case 62: return "combo blow 2";
        case 63: return "combo blow 3";
        case 64: return "combo blow 4";
        case 65: return "combo blow 5";
        case 66: return "combo blow 6";
        case 67: return "combo blow 7, the last";
        case 21: return "a web ball";
        case 27: return "the leap at a flier";
        case 28: return "a web move (28)";
        case 36: return "a web shot on the run";
        case 37: return "a counter in the air";
        case 60: return "a counter";
        case 77: return "a web combo's last blow";
        case 78: return "the wrap of a dazed one";
        default: break;
    }
    if (s >= 11 && s <= 13) return "the takedown";
    if (s >= 29 && s <= 35) return "a blow in the air";
    if (s >= 38 && s <= 42) return "the wrap after a combo";
    if (s >= 52 && s <= 55) return "a counter";
    if (s >= 56 && s <= 59) return "the counter of a far one";
    if (s >= 68 && s <= 70) return "a web combo";
    if (s >= 71 && s <= 73) return "a blow after a web combo";
    if (s >= 74 && s <= 76) return "a long web combo";
    return "a move of the game's";
}

struct Tale {
    static constexpr int kMoves = 24;
    bool on = false;
    double since = 0, moved = 0;
    int combo = 0, best = 0, kinds = 0;
    long ended = 0, moves = 0, met = 0, missed = 0;
    const char* name[kMoves] = {};
    long times[kMoves] = {};

    void begin(double now) {
        *this = Tale{};
        on = true;
        since = moved = now;
    }
    void move(int skill, double now) {
        if (!on) return;
        moves++;
        moved = now;
        const char* n = move_name(skill);
        for (int i = 0; i < kinds; i++) {
            if (name[i] == n || std::string(name[i]) == n) {
                times[i]++;
                return;
            }
        }
        if (kinds < kMoves) name[kinds] = n, times[kinds++] = 1;
    }
    // The combo's number as the game shows it now (under 0: not read, what was known stays). Returns the number a combo ended at, else 0.
    int count(int shown) {
        if (!on || shown < 0 || shown == combo) return 0;
        const int was = combo;
        combo = shown;
        best = std::max(best, shown);
        if (shown > was) return 0;
        ended++;
        return was;
    }
    std::string told(double now) const {
        char b[160];
        std::snprintf(b, sizeof b, "%.1f s; the best combo %d, %ld ended; signs answered %ld, not answered %ld; %ld moves", now - since, best, ended, met, missed, moves);
        std::string out = b;
        for (int i = 0; i < kinds; i++) {
            std::snprintf(b, sizeof b, "%s%s x%ld", i == 0 ? ": " : ", ", name[i], times[i]);
            out += b;
        }
        return out;
    }
};

}  // namespace tvr::tale
