// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 83): the fight's arrows and circles in the character's colours (vr/combat_colours.h). Run: tools/test_fight_colours.py
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "vr/combat_colours.h"
using namespace tvr;
using namespace tvr::fight_colours;

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what, const char* who = "") {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s %s\n", what, who);
}
static void rgb(unsigned c, float o[3]) { o[0] = ((c >> 16) & 255) / 255.0f, o[1] = ((c >> 8) & 255) / 255.0f, o[2] = (c & 255) / 255.0f; }
static float dist(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
static float smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3 - 2 * x); }
// overlay.cpp kMarkFs, a dot `d` from the line's middle, over a scene of grey `bg`
static void dot(unsigned rim, unsigned line, float d, float bg, float o[3]) {
    float r[3], l[3];
    rgb(rim, r), rgb(line, l);
    const float core = smooth(0.075f, 0.035f, d), glow = smooth(0.30f, 0.0f, d) * 0.55f, a = std::max(core, glow);
    for (int i = 0; i < 3; i++) o[i] = (r[i] + (l[i] - r[i]) * core * 0.85f) * a + bg * (1 - a);
}
// how far the mark stands out of a scene: its line or its rim, whichever is seen better
static float seen(unsigned rim, unsigned line, float bg) {
    const float b[3] = {bg, bg, bg};
    float m[3], r[3];
    dot(rim, line, 0.0f, bg, m), dot(rim, line, 0.09f, bg, r);
    return std::max(dist(m, b), dist(r, b));
}
// the least a mark stands out over scenes from black to white
static float weakest(unsigned rim, unsigned line) {
    float least = 9;
    for (int i = 0; i <= 20; i++) least = std::min(least, seen(rim, line, i / 20.0f));
    return least;
}
// Never harder to see than Spider-Man's own cyan arrows at their weakest (a white sky): the bar is what he has played with.
static void one(const char* who, const Colours& c, bool told_apart = true) {
    static const float bar = weakest(kClassic.arrow, kClassic.arrow_line) - 0.005f;
    const float x = weakest(c.arrow, c.arrow_line), y = weakest(c.circle, c.circle_line);
    std::printf("%-10s arrow %.2f circle %.2f (bar %.2f)\n", who, x, y, bar);
    check(x >= bar, "the arrow is seen on every scene:", who);
    check(y >= bar, "the circle is seen on every scene:", who);
    if (!told_apart) return;
    float a[3], b[3], al[3], bl[3];
    rgb(c.arrow, a), rgb(c.circle, b), rgb(c.arrow_line, al), rgb(c.circle_line, bl);
    check(dist(a, b) + dist(al, bl) > 0.45f, "arrow and circle told apart:", who);
}

int main() {
    check(kClassic == Colours{0x3fd6ff, 0xffffff, 0xe3262e, 0xffffff}, "Spider-Man's are 1.0.1's own");
    for (const Named& n : kNamed) one(n.key, n.c), check(named(n.key) == &n.c, "found by its key:", n.key);
    check(named("venom")->arrow_line == 0x08080a && named("nobody") == nullptr && named("ven") == nullptr && named("venomous") == nullptr &&
              named(nullptr) == nullptr, "an unknown key is none");
    char who[16];
    for (int i = 0; i < kPickCount; i++) {
        std::snprintf(who, sizeof who, "pick %d", i);
        one(who, choose(false, nullptr, false, 0, i, i), false);
    }
    // who decides
    const Colours* venom = named("venom");
    check(choose(true, venom, true, kSymbioteWeb, 3, 4) == *venom, "the character's, before his suit's and the choice");
    check(choose(true, nullptr, true, kSymbioteWeb, 3, 4) == *named("symbiote"), "the Symbiote suit's");
    check(choose(true, nullptr, true, 0xffffff, 3, 4) == kClassic && choose(true, nullptr, false, kSymbioteWeb, 3, 4) == kClassic,
          "any other suit, or not known yet: Spider-Man's");
    check(choose(false, venom, true, kSymbioteWeb, 1, 6) == kClassic, "off: his choice, whoever he plays; the first choice is the classic");
    const Colours own = choose(false, venom, false, 0, 7, 9);
    check(own.arrow == 0xff2a8c && own.circle_line == 0x08080a, "pink arrows, black circles chosen");
    check(choose(false, nullptr, false, 0, -4, 99) == kClassic, "a choice out of the list: the classic");
    // the marks: the danger lines never change; Spider-Man's vertices to the bit as without it
    CombatMark m[6], w[6];
    for (int k = 0; k < 6; k++) {
        m[k].kind = k, m[k].at = {0.1f * k, 1.4f, -2.0f}, m[k].way = {1, 0, 0};
        m[k].rgb = k == kMarkCircle ? kMarkRed : k == kMarkCue ? kMarkSense : kMarkCyan;
        w[k] = m[k];
    }
    const quest::Pose eye{};
    const float fov[4] = {-0.8f, 0.8f, 0.8f, -0.8f};
    marks::MarkVertex a[marks::kMarkVertices], b[marks::kMarkVertices];
    std::memset(a, 0, sizeof a), std::memset(b, 0, sizeof b);
    const int na = marks::build(m, 6, eye, fov, a);
    paint(w, 6, kClassic);
    const int nb = marks::build(w, 6, eye, fov, b);
    check(na > 0 && na == nb && std::memcmp(a, b, sizeof a) == 0, "Spider-Man's marks to the bit as before");
    paint(w, 6, *venom);
    check(w[kMarkCue].rgb == kMarkSense && w[kMarkCue].line == 0xffffff, "the danger lines keep their colour");
    check(w[kMarkArrow].line == 0x08080a && w[kMarkStraight].line == 0x08080a && w[kMarkSlam].line == 0x08080a &&
              w[kMarkCircle].rgb == 0xff3b30, "Venom's arrows black, his circle black in red");
    marks::build(w, 6, eye, fov, b);
    bool line = false;
    for (int i = 0; i < nb; i++) line = line || (b[i].kind == static_cast<float>(kMarkArrow) && std::fabs(b[i].line[0] - 8 / 255.0f) < 1e-6f);
    check(line, "the line's colour reaches the picture");
    std::printf("fight_colours_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
