// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 5) the loading card: vr/card_follow.h. The owner's 13 s (his look 25 degrees right, 10 up: the base's card never
// moved) brings it before him within two seconds and leaves it still there; small looks, a button near its edge looked at with
// the pointer on it, and a press never move it; never past 29 degrees up or 20 down; across straight behind the short way.
// Run by tools/test_card_follow.py.
#include <cstdio>

#include "vr/card_follow.h"

using tvr::CardFollow;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, float v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%g)\n", what, static_cast<double>(v));
}
constexpr float kDeg = 0.0174533f, kDt = 1.0f / 72.0f;
double g_now = 10;
int run(CardFollow& c, double seconds, float yaw, float pitch, bool pointed = false, bool pressed = false) {
    int began = 0;
    for (int f = 0; f < static_cast<int>(seconds * 72); f++, g_now += 1.0 / 72) {
        began += c.step(yaw * kDeg, pitch * kDeg, pointed, pressed, g_now, kDt) ? 1 : 0;
    }
    return began;
}
}  // namespace

int main() {
    CardFollow c;
    const int began = run(c, 2.0, -25, 10);
    check(began == 1 && std::fabs(c.yaw / kDeg + 25) < 2 && std::fabs(c.pitch / kDeg - 10) < 2, "before him in 2 s", c.yaw / kDeg);
    const float yaw = c.yaw, pitch = c.pitch;
    run(c, 11.0, -25, 10);
    check(c.yaw == yaw && c.pitch == pitch, "then still", c.yaw / kDeg);
    run(c, 5.0, -33, 6);
    check(c.yaw == yaw && c.pitch == pitch, "a small look leaves it", c.yaw / kDeg);
    run(c, 5.0, -43, 10, true);
    check(c.yaw == yaw, "a button near its edge, the pointer on it", c.yaw / kDeg);
    c.reset();
    run(c, 5.0, 60, 0, true, true);
    check(c.yaw == 0, "pressed: never moved", c.yaw / kDeg);
    run(c, 1.0, 60, 0);
    check(c.yaw == 0, "nor just after", c.yaw / kDeg);
    for (int f = 0; f < 72; f++, g_now += 1.0 / 72) c.step((f / 18) % 2 ? 40 * kDeg : 0, 0, false, false, g_now, kDt);
    check(c.yaw == 0, "a quick look aside and back", c.yaw / kDeg);
    c.reset();
    run(c, 4.0, 0, 80);
    check(c.pitch <= CardFollow::kUp + 1e-4f && c.pitch > 0.45f, "never past its height up", c.pitch / kDeg);
    run(c, 4.0, 0, -80);
    check(c.pitch >= CardFollow::kDown - 1e-4f && c.pitch < -0.3f, "nor down", c.pitch / kDeg);
    c.reset();
    c.yaw = 170 * kDeg;
    float most = 0;
    for (int f = 0; f < 216; f++, g_now += 1.0 / 72) {
        c.step(-160 * kDeg, 0, false, false, g_now, kDt);
        most = std::max(most, std::fabs(CardFollow::wrap(c.yaw - 170 * kDeg)));
    }
    check(most < 32 * kDeg && std::fabs(CardFollow::wrap(c.yaw + 160 * kDeg)) < 2 * kDeg, "the short way round", most / kDeg);
    check(!c.step(std::nanf(""), 0, false, false, g_now, kDt) && std::isfinite(c.yaw), "no look known");
    std::printf("card_follow_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
