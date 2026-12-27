// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 2) the owner's white triangle: vr/white_triangle.h, when a frame's small draws are asked for and which of them
// goes along with him. A swing of 30 s past lamps and windows with a small thing held 250 units before the eyes: the first
// list, then that thing named once and nothing else; never asked without looking up, out of play, more often than every
// 1.5 s, more than 24 times a run or after its reports. Run by tools/test_white_triangle.py.
#include <cstdio>

#include "vr/white_triangle.h"

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%g)\n", what, v);
}
glx::SmallDraw thing(unsigned program, int count, float x, float y, float z, float ahead) {
    glx::SmallDraw d;
    d.program = program, d.count = count, d.tex[0] = program + 100;
    d.at[0] = x, d.at[1] = y, d.at[2] = z, d.ahead = ahead, d.size = 10;
    return d;
}
// The swing: `with_him`: the thing that travels is there. Returns the reports; `named`: how many draws of program 7 were told.
int swing(bool with_him, int& named, int& others, int& asked) {
    TriangleWatch w;
    named = others = 0;
    int reports = 0;
    glx::SmallDraws s;
    bool asked_now = false;
    for (int f = 0; f < 72 * 60; f++) {
        const double now = 100.0 + f / 72.0;
        const float x = 12.0f * static_cast<float>(f);  // (about 8.6 m a second)
        if (asked_now) {
            s = glx::SmallDraws{};
            s.frame = f;
            if (with_him) s.found.push_back(thing(7, 24, x + 100, 800, 250, 250));
            s.found.push_back(thing(20u + static_cast<unsigned>(f % 5), 6, 5000.0f + static_cast<float>(f % 5), 300, 10, 450));  // windows: each its place
            s.found.push_back(thing(9, 36, x + 3000, 900, 2000, 3600));  // a lamp model met again and again, far
        }
        bool first = false;
        const auto tell = w.judge(s, first);
        if (!tell.empty()) reports++;
        for (const auto& d : tell) {
            if (first) continue;
            if (d.program == 7) named++;
            else others++;
        }
        asked_now = w.ask(true, 30.0f, now);
    }
    asked = w.asked;
    return reports;
}
}  // namespace

int main() {
    int named = 0, others = 0, asked = 0;
    const int with_him = swing(true, named, others, asked);
    check(with_him == 2, "the first list, then the thing: two reports", with_him);
    check(named == 1, "the thing that goes along with him named once", named);
    check(others == 0, "a window or a lamp named as his", others);
    const int without = swing(false, named, others, asked);
    check(without == 1 && named == 0 && others == 0, "nothing goes along with him: the first list alone", without);
    check(asked == TriangleWatch::kAsks, "24 frames asked at most in a run", asked);
    {
        TriangleWatch w;
        int n = 0;
        for (int f = 0; f < 720; f++) n += w.ask(true, 10.0f, f / 72.0) ? 1 : 0;
        check(n == 0, "asked while he does not look up", n);
        for (int f = 0; f < 720; f++) n += w.ask(false, 60.0f, 10 + f / 72.0) ? 1 : 0;
        check(n == 0, "asked out of play", n);
        double last = -100;
        for (int f = 0; f < 720; f++) {
            const double now = 20 + f / 72.0;
            if (!w.ask(true, 60.0f, now)) continue;
            check(now - last >= TriangleWatch::kEvery - 1e-6, "asked more often than every 1.5 s", now - last);
            last = now, n++;
        }
        check(n >= 5 && n <= 8, "asked while he looks up for 10 s", n);
        check(!w.ask(true, std::nanf(""), 200), "asked at no pitch");
    }
    std::printf("white_triangle_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
