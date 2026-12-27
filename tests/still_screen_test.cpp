// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.3 (the owner: the menu screen "should just stay in one proper spot"): vr/still_screen.h. The run's one first place comes when
// the headset shows the game and the head is still (his log: a first pose at 2.0 s, shown from 6.4 s), at the latest after kMost,
// once and never again; an origin the headset moves leaves a standing screen on its spot of the room. Run by tools/test_still_screen.py.
#include <cstdio>

#include "vr/still_screen.h"

using namespace tvr;
using namespace quest;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, float v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%g)\n", what, static_cast<double>(v));
}
constexpr float kDeg = 0.0174533f;
Pose look(float yaw, float pitch, Vec3 at = {0.1f, 1.6f, 0.2f}) {
    const float h = pitch * kDeg * 0.5f;
    return Pose{at, yaw_quat(yaw * kDeg) * Quat{std::sin(h), 0, 0, std::cos(h)}};
}
float apart(Vec3 a, Vec3 b) { return length(a - b); }
}  // namespace

int main() {
    constexpr double dt = 1.0 / 72;
    {   // his log: head poses from 2.0 s, nothing shown until 6.4 s; then the head comes up and rests
        FirstPlace f;
        int placed = 0;
        double at = 0;
        float yaw_at = 0;
        for (double t = 2.0; t < 60; t += dt) {
            const float y = t < 6.4 ? 80.0f : t < 6.8 ? 80.0f - 60.0f * static_cast<float>((t - 6.4) / 0.4) : 20.0f;
            const bool later = t > 12;  // later he looks about, up and down: nothing ever places it again
            const Pose h = look(later ? 40.0f * std::sin(static_cast<float>(t)) : y, later ? 35.0f * std::cos(static_cast<float>(t)) : 0);
            if (f.step(t >= 6.4, true, h, t)) placed++, at = t, yaw_at = tracking_yaw(h.orientation) / kDeg;
        }
        check(placed == 1, "placed once in a run", static_cast<float>(placed));
        check(at > 7.0 && at < 7.25, "once the head rests", static_cast<float>(at));
        check(std::fabs(yaw_at - 20.0f) < 0.5f, "before where he looks then", yaw_at);
    }
    {   // a head that never rests: after kMost whatever he does; without a head's pose, not at all (the panel is shown then)
        FirstPlace f, g;
        double at = -1;
        for (double t = 0; t < 5; t += dt) {
            if (f.step(true, true, look(200.0f * static_cast<float>(t), 0), t)) at = t;
            check(!g.step(true, false, look(0, 0), t), "no pose, no place");
        }
        check(at > 1.15 && at < 1.25, "at the latest after kMost", static_cast<float>(at));
    }
    {   // long steps (a loading: one frame a second): the second frame of a resting head is enough
        FirstPlace f;
        check(!f.step(true, true, look(5, 0), 10.0), "not on its first frame");
        check(f.step(true, true, look(6, 1), 11.0), "the next long frame, a resting head");
    }
    // the origin moves: the same spot of the room, seen from the same head, before and after
    for (int i = 0; i < 24; i++) {
        const float turn = -170.0f + 15.0f * static_cast<float>(i);
        const Pose origin{{0.3f * static_cast<float>(i % 5) - 0.6f, 0.1f, 1.0f - 0.2f * static_cast<float>(i % 7)}, yaw_quat(turn * kDeg)};
        const Pose head_old = look(33, -24), screen_old{{0.4f, 1.5f, -2.1f}, yaw_quat(12 * kDeg)};
        const Pose head_new = carried(origin, head_old), screen_new = carried(origin, screen_old);
        const Vec3 seen_old = rotate(conjugate(head_old.orientation), screen_old.position - head_old.position);
        const Vec3 seen_new = rotate(conjugate(head_new.orientation), screen_new.position - head_new.position);
        check(apart(seen_old, seen_new) < 1e-4f, "the screen stays on its spot", apart(seen_old, seen_new));
        const Pose guess = origin_from_heads(head_old, head_new);  // (the headset gave no place: found from the head)
        const Pose by_guess = carried(guess, screen_old);
        check(apart(by_guess.position, screen_new.position) < 1e-3f, "from the head alone too", apart(by_guess.position, screen_new.position));
        check(std::fabs(wrap_angle(tracking_yaw(by_guess.orientation) - tracking_yaw(screen_new.orientation))) < 1e-3f, "turned the same");
    }
    std::printf("still_screen_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
