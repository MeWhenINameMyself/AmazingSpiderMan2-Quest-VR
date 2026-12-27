// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 101): which after-images of him are kept and shown (gl/after_images.h). Run by tools/test_after_images.py, with breakages.
#include <cstdio>

#include "gl/after_images.h"

using namespace tvr::after;
static int g_bad = 0, g_n = 0;
#define CHECK(c, what) (g_n++, (c) ? void() : (g_bad++, void(std::printf("FAIL  %s (line %d)\n", what, __LINE__))))

static float g_pal[kBones * 16];
static const float* at(float x) { for (int b = 0; b < kBones; b++) g_pal[b * 16 + 12] = x, g_pal[b * 16 + 13] = static_cast<float>(b); return g_pal; }

int main() {
    Shown s[kMost];
    static Images i;
    // he stands: things are kept, nothing is shown on him
    for (int f = 0; f < 72; f++) i.keep(f / 72.0, 96, at(0), 54, 1);
    CHECK(i.show(1, at(0), 1, 4, s) == 0, "none on him as he stands");
    // he runs, 20 m/s
    double t = 1;
    float x = 0;
    int most = 0;
    for (int f = 0; f < 72; f++) {
        t += 1 / 72.0, x += 2000 / 72.0f;
        const int n = i.show(t, at(x), 1, 2, s);
        most = std::max(most, n);
        for (int k = 0; k < n; k++) {
            CHECK(x - s[k].image->bones[12] >= kApart, "behind him, clear of him");
            CHECK(s[k].alpha > 0 && s[k].alpha < 1, "faint");
            CHECK(t - s[k].image->at <= kLife, "none older than its life");
            if (k > 0) CHECK(s[k].alpha < s[k - 1].alpha && s[k].image->at < s[k - 1].image->at, "the older the fainter");
        }
        i.keep(t, 96, at(x), 54, 1);
    }
    CHECK(most == 2, "two of them in Light");
    CHECK(i.show(t, at(x), 1, 99, s) == 4, "four at most, however many are asked for");
    CHECK(i.show(t, at(x), 1, 0, s) == 0, "none asked for, none shown");
    CHECK(i.kept() == kKept, "no more kept than there is room for");
    {  // how far apart in time two of them are
        const int n = i.show(t, at(x), 1, 4, s);
        for (int k = 1; k < n; k++) CHECK(s[k - 1].image->at - s[k].image->at >= kEvery - 1e-9, "never two of one moment");
    }
    {  // a new one as often as can be: more within their life than are shown
        static Images q;
        for (int f = 0; f < 6; f++) q.keep(f * 0.0701, 96, at(300.0f * static_cast<float>(f)), 54, 1);
        Shown many[kKept];
        CHECK(q.show(5 * 0.0701 + 0.005, at(1700), 1, 99, many) == kMost, "never more than four");
    }
    // the game's units: at a third of his size as near as 45 of HIS centimetres
    static Images small;
    small.keep(0, 1, at(0), 54, 0.35f);
    CHECK(small.show(0.08, at(10), 0.35f, 4, s) == 0 && small.show(0.08, at(17), 0.35f, 4, s) == 1, "his own centimetres");
    // he stops: gone within their life
    CHECK(i.show(t + kLife + 0.01, at(x), 1, 4, s) == 0, "gone when he has stopped");
    // put somewhere else, another man, a pause, another skeleton: nothing of before
    const auto fresh = [&](double when, int who, float to, int n) { static Images c; c = i; c.keep(when, who, at(to), n, 1); return c.kept() == 1; };
    CHECK(fresh(t + 0.08, 96, x + 5000, 54), "no trail across the city");
    CHECK(fresh(t + 0.08, 44, x + 100, 54), "none of another man");
    CHECK(fresh(t + 0.8, 96, x + 100, 54), "none from before a pause");
    CHECK(fresh(t - 5, 96, x + 100, 54), "none as the clock goes back");
    CHECK(fresh(t + 0.08, 96, x + 100, 50), "none of another skeleton");
    CHECK(!fresh(t + 0.08, 96, x + 100, 54), "but his own go on");
    i.keep(t + 0.08, 96, at(x), 65, 1), i.keep(t + 0.08, 96, at(x), 0, 1);
    CHECK(i.kept() == kKept, "a palette too long, or none: not taken");
    i.clear();
    CHECK(i.kept() == 0 && i.show(t, at(x + 500), 1, 4, s) == 0, "cleared");
    std::printf("after_images_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
