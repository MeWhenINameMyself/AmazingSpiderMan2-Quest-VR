// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.2: a fight told in the log (vr/fight_tale.h): every move has its name, a combo's end is told once, nothing outside a fight counts.
#include <cstdio>
#include <cstring>
#include <string>

#include "vr/combat_blow.h"
#include "vr/combat_speed.h"
#include "vr/fight_tale.h"
#include "vr/no_webs.h"

using namespace tvr;
static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what, int n = 0) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s (%d)\n", what, n);
}

int main() {
    const std::string none = "a move of the game's";
    for (int s = 0; s < 100; s++) {
        check(tale::move_name(s) != nullptr && *tale::move_name(s) != 0, "a name", s);
        const bool known = blows::counter_skill(s) || blows::finisher_skill(s) || blows::web_skill(s) || combat_speed::by_attack_button(s) || no_webs::barred(s);
        check(!known || tale::move_name(s) != none, "every move the port knows has a name of its own", s);
        check(!blows::counter_skill(s) || std::strstr(tale::move_name(s), "counter") != nullptr, "a counter is called one", s);
        check(!blows::finisher_skill(s) || std::strcmp(tale::move_name(s), "the takedown") == 0, "the takedown", s);
    }
    tale::Tale t;
    t.move(61, 1);
    check(t.count(5) == 0 && t.moves == 0 && t.best == 0, "no fight: nothing counted");
    t.begin(10);
    t.move(61, 11), t.move(63, 11.5), t.move(61, 12), t.move(56, 13), t.move(57, 14);
    check(t.moves == 5 && t.kinds == 3 && t.moved == 14, "moves by their names", t.kinds);
    check(t.count(1) == 0 && t.count(2) == 0 && t.count(2) == 0 && t.count(-1) == 0 && t.combo == 2, "it rises; not read: kept");
    check(t.count(7) == 0 && t.count(0) == 7 && t.count(0) == 0 && t.ended == 1, "its end told once, at 7");
    check(t.count(4) == 0 && t.count(1) == 4 && t.combo == 1 && t.ended == 2 && t.best == 7, "a new one right after");
    t.met = 3, t.missed = 11;
    const std::string s = t.told(33.4);
    check(s == "23.4 s; the best combo 7, 2 ended; signs answered 3, not answered 11; 5 moves: combo blow 1 x2, combo blow 3 x1, the counter of a far one x2", s.c_str());
    for (int k = 0; k < 200; k++) t.move(k, 40);
    check(t.kinds <= tale::Tale::kMoves && t.moves == 205, "never past its room", t.kinds);
    t.begin(50);
    check(t.moves == 0 && t.best == 0 && t.on, "the next fight begins at nothing");
    std::printf("fight_tale_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
