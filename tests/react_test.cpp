// 1.0.1 (item 91): vr/react.h: who runs from what, who does not, and that it is the same people each time
#include <cstdio>

#include "vr/fright.h"
#include "vr/react.h"
using namespace tvr::react;
int g_n = 0, g_bad = 0;
#define CHECK(c, ...) (g_n++, (c) ? 0 : (g_bad++, std::printf("FAIL "), std::printf(__VA_ARGS__), std::printf("\n")))
float part(const Cause& c, float far, bool faces = true) {
    int n = 0;
    for (int id = 1; id <= 4000; id++) n += does(id, c, far, faces) == kRuns ? 1 : 0;
    return static_cast<float>(n) / 4000.0f;
}
int main() {
    const Cause hero = cause(0, false, false, false, 2), venom = cause(3, false, false, false, 2), goblin = cause(2, false, false, false, 2), glider = cause(2, true, false, false, 2),
                uneasy = cause(1, false, false, false, 2), eaten = cause(3, false, true, true, 2), little = cause(3, false, false, false, 1), off = cause(3, true, true, true, 0),
                thrown = cause(0, false, true, false, 2);
    CHECK(!hero.any() && part(hero, 1) == 0, "nobody runs from Spider-Man");
    CHECK(!off.any() && part(off, 1) == 0, "Off: nobody runs");
    CHECK(part(venom, 3) > 0.80f && part(venom, 3) < 0.97f, "Venom before them: most run, some do not: %.2f", part(venom, 3));
    CHECK(part(venom, 18) > 0.25f && part(venom, 18) < 0.60f, "Venom down the street: some: %.2f", part(venom, 18));
    CHECK(part(venom, 24) == 0, "out of his reach: nobody");
    CHECK(part(goblin, 3) > 0.60f && part(goblin, 3) < part(venom, 3), "the Goblin on foot: the majority, fewer than Venom: %.2f", part(goblin, 3));
    CHECK(part(glider, 5) > 0.75f && part(glider, 15) > 0.45f, "the glider over their heads: %.2f, at 15 m %.2f", part(glider, 5), part(glider, 15));
    CHECK(part(uneasy, 2) > 0.10f && part(uneasy, 2) < 0.40f, "an uneasy sight: a few: %.2f", part(uneasy, 2));
    CHECK(part(eaten, 4) > 0.93f && part(eaten, 4) < 0.965f, "somebody eaten: all but the fearless: %.3f", part(eaten, 4));
    CHECK(part(thrown, 3) > 0.45f, "anybody who throws people about: %.2f", part(thrown, 3));
    CHECK(part(little, 3) > 0.25f && part(little, 3) < 0.65f && part(little, 3) < part(venom, 3), "A little: fewer: %.2f", part(little, 3));
    CHECK(part(venom, 12, false) == 0 && part(venom, 4, false) > 0.7f && part(eaten, 12, false) > 0.7f, "a back turned sees nothing, but hears what is near, and a scream");
    // the same person does the same; whoever runs at 15 m runs at 5 m too
    int less = 0, brave = 0;
    for (int id = 1; id <= 4000; id++) {
        less += does(id, venom, 15, true) == kRuns && does(id, venom, 5, true) != kRuns ? 1 : 0;
        brave += does(id, eaten, 2, true) != kRuns ? 1 : 0;
    }
    CHECK(less == 0, "nearer is never less: %d", less);
    CHECK(brave > 120 && brave < 280, "a few stand their ground: %d of 4000", brave);
    float w0 = 9, w1 = 0, s0 = 99, s1 = 0;
    for (int id = 1; id <= 4000; id++) w0 = std::min(w0, waits(id, 3)), w1 = std::max(w1, waits(id, 23)), s0 = std::min(s0, stays(id)), s1 = std::max(s1, stays(id));
    CHECK(w0 >= 0.05f && w1 <= kMostWait && w1 - w0 > 0.5f, "not all at once: %.2f to %.2f s", w0, w1);
    CHECK(s0 >= 4 && s1 <= 9 && s1 - s0 > 4, "calm again after 4 to 9 s: %.1f to %.1f", s0, s1);
    // the mark waits, then counts, and a second look does not start the waiting again
    tvr::fright::Table t;
    CHECK(t.add(0x100, 7, 6, 0.5f) && t.of(0x100) == nullptr && t.on == 1, "he takes a moment");
    for (int i = 0; i < 10; i++) t.step(1 / 30.0f);
    CHECK(!t.add(0x100, 7, 6, 0.5f), "seen again while he takes it: once");
    for (int i = 0; i < 7; i++) t.step(1 / 30.0f);
    CHECK(t.of(0x100) != nullptr && t.of(0x100)->left > 5.9f, "then he runs, and his time begins there");
    CHECK(!t.add(0x100, 7, 6, 0) && t.add(0x200, 8, 6, 0.8f) && !t.add(0x200, 8, 7, 0) && t.of(0x200) != nullptr, "a shot beside one who still waits: at once");
    std::printf("react_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
