// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 89f): vr/phone_moves.h: the holding hand's stick given back to his legs by a click, and the glide's record.
#include "../src/native/vr/phone_moves.h"
#include <cstdlib>

static int g_failed = 0, g_checks = 0;
#define CHECK(c, what) do { g_checks++; if (!(c)) { g_failed++; std::printf("  FAILED: %s (line %d)\n", what, __LINE__); } } while (0)
using namespace tvr;

static void sticks() {
    PhoneStick s;
    double t = 10;
    const auto run = [&](float x, float y, bool click, bool other, bool may, double secs) {
        int made = 0;
        for (double e = t + secs; t < e; t += 1 / 72.0) made += s.step(x, y, click, other, may, t) ? 1 : 0;
        return made;
    };
    s.begin(0);
    CHECK(!s.pages() && !s.legs(), "a stick held as the phone comes out does nothing yet");
    run(0, 0.9f, false, false, true, 0.3);
    CHECK(!s.pages(), "still pushed: still nothing");
    run(0, 0, false, false, true, 0.05);
    CHECK(s.pages(), "let go to the middle: it turns pages");
    CHECK(run(0, 0, true, false, true, 0.15) + run(0, 0, false, false, true, 0.05) == 1 && s.legs(), "a short click: his legs' at once");
    run(0, 0.9f, false, false, true, 0.3);
    CHECK(s.legs() && !s.pages(), "he walks, no page turns");
    CHECK(run(0, 0.9f, true, false, true, 0.1) + run(0, 0.9f, false, false, true, 0.05) == 1 && !s.legs() && !s.pages(), "clicked as he walks: nothing until the middle");
    run(0, 0, false, false, true, 0.05);
    CHECK(s.pages(), "then pages again");
    CHECK(run(0, 0, true, false, true, 0.8) + run(0, 0, false, false, true, 0.05) == 0 && s.pages(), "a long click is none");
    CHECK(run(0, 0, true, false, true, 0.05) + run(0, 0, true, true, true, 0.05) + run(0, 0, false, true, true, 0.05) + run(0, 0, false, false, true, 0.05) == 0 && s.pages(), "both sticks: the recentre alone");
    CHECK(run(0, 0, false, true, true, 0.05) + run(0, 0, true, false, true, 0.1) + run(0, 0, false, false, true, 0.05) == 0, "right after the other's click: none");
    t += 1;
    CHECK(run(0, 0, true, false, false, 0.05) + run(0, 0, false, false, true, 0.05) == 0, "begun while it may not: none");
    s.moves = true;
    s.begin(1);
    CHECK(!s.moves && s.hand == 1, "in the other hand, or taken out again: pages");
    run(0, 0, true, false, true, 0.1);  // (held as it comes out)
    CHECK(run(0, 0, false, false, true, 0.05) == 0, "a stick held down as it comes out is no click");
}

static void records() {
    GlideRecord g;
    double t = 5;
    float x = 0;
    for (int i = 0; i < 72 * 4; i++, t += 1 / 72.0, x += 20 / 72.0f) g.step(true, x, 0, t);
    const float m = g.end();
    CHECK(m > 77 && m < 81, "4 s at 20 m/s are 80 m (the last tenth of a second may be missing)");
    CHECK(std::strcmp(GlideRecord::medal(m), "silver") == 0 && *GlideRecord::medal(24.9f) == 0 && std::strcmp(GlideRecord::medal(25), "bronze") == 0 &&
          std::strcmp(GlideRecord::medal(150), "gold") == 0, "25, 75, 150 m");
    CHECK(g.end() == 0, "no glide: nothing");
    for (int i = 0; i < 72 * 3; i++, t += 1 / 72.0) g.step(true, (i % 2) * 0.02f, 0, t);
    CHECK(g.end() < 1, "a place that trembles adds up to nothing");
    g.step(true, 0, 0, t), g.step(true, 5000, 0, t + 0.2), g.step(true, 5001, 0, t + 0.35);
    CHECK(g.end() < 1.5f, "put somewhere else: not flown");
    t += 10;
    g.step(true, 0, 0, t), g.step(true, 100, 0, t + 5), g.step(true, 102, 0, t + 5.15);
    CHECK(g.end() < 2.5f, "a gap in time: not flown");
    g.step(true, 0, 0, t), g.step(true, NAN, 0, t + 0.1), g.step(true, 3, 0, t + 0.2);
    CHECK(std::isfinite(g.end()), "a place that is no number is left out");

    const char* path = "vr_records_test.txt";
    std::remove(path);
    Records r;
    r.load(path);
    CHECK(r.get("glide") == 0, "none yet");
    CHECK(r.keep("glide", 80.25f) && r.keep("trial_1", 61.5f), "kept");
    Records q;
    q.load(path);
    CHECK(q.get("glide") == 80.25f && q.get("trial_1") == 61.5f, "there next time");
    if (FILE* f = std::fopen(path, "w")) std::fputs("glide\nglide nan\nglide 1e30\nrubbish\n\n glide 12\n", f), std::fclose(f);
    q.load(path);
    CHECK(q.get("glide") == 12 && q.best.size() == 1, "a damaged file: what can be read of it");
    std::remove(path);
    q.file.clear();
    CHECK(!q.keep("glide", 13) && q.get("glide") == 13, "no folder: this session's only");
}

int main() {
    sticks();
    records();
    std::printf("phone_moves_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
