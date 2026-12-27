// 1.0.1 (item 66) The hands' angle on the controllers (overlay.h hand_lean): 0 is 1.0.0's to the bit; up turns the fingers
// up about the palm's middle, the same for both hands, and everything laid on the hand turns with it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../src/native/vr/overlay.h"
using namespace tvr;
using quest::Pose;
using quest::Vec3;
static int g_all = 0, g_bad = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
struct Hand { Vec3 wrist, fingers, back, tip; };
static Hand at(const Pose& g, bool left) { Hand h; glove_frame(g, left, h.wrist, h.fingers, h.back); h.tip = index_tip(g, left, 0.0f); return h; }
static float deg(const Vec3& a, const Vec3& b) { return std::acos(std::clamp(a.x * b.x + a.y * b.y + a.z * b.z, -1.0f, 1.0f)) * 57.29578f; }

int main() {
    Pose g;  // the grip's own axes: -Z the thumb's end of the handle, -Y the straight fingers when square
    for (bool left : {false, true}) {
        hand_lean(left, 0);
        const Hand was = at(g, left);
        CHECK(deg(was.fingers, {0, -1, 0}) < 0.01f, "0 is square, as 1.0.0");
        for (float a : {-20.0f, 6.0f, 12.0f, 30.0f}) {
            hand_lean(left, a);
            const Hand h = at(g, left);
            CHECK(std::fabs(deg(h.fingers, was.fingers) - std::fabs(a)) < 0.05f, "%.0f: turned %.2f", a, deg(h.fingers, was.fingers));
            CHECK((h.fingers.z < 0) == (a > 0), "%.0f: more is up (toward the thumb)", a);
            CHECK(deg(h.back, was.back) < 0.01f, "the palm faces the same way");
            CHECK(std::fabs(quest::length(h.wrist) - quest::length(was.wrist)) < 1e-5f, "about the palm's middle: the wrist as far off");
            CHECK(std::fabs(quest::length(h.tip) - quest::length(was.tip)) < 1e-5f, "the fingertip turns with it");
            CHECK(std::fabs(quest::length(h.tip - h.wrist) - quest::length(was.tip - was.wrist)) < 1e-5f, "the hand itself is as it was");
        }
        hand_lean(left, 0);
        const Hand again = at(g, left);
        CHECK(std::memcmp(&again, &was, sizeof was) == 0, "back at 0: 1.0.0's to the bit");
    }
    {   // both hands mirror each other, and one's angle is not the other's
        hand_lean(true, 12), hand_lean(false, 12);
        const Hand l = at(g, true), r = at(g, false);
        CHECK(std::fabs(l.fingers.y - r.fingers.y) < 1e-6f && std::fabs(l.fingers.z - r.fingers.z) < 1e-6f && std::fabs(l.wrist.x + r.wrist.x) < 1e-6f, "mirrored");
        hand_lean(true, 0);
        CHECK(deg(at(g, false).fingers, r.fingers) < 0.05f && deg(at(g, true).fingers, {0, -1, 0}) < 0.05f, "each its own");
    }
    {   // a controller held level (its ray ahead, the handle's end up and ahead by 50 degrees): his fingers point less down
        const float up = 50 * 0.01745329f;
        g.orientation = {std::sin(up / 2), 0, 0, std::cos(up / 2)};
        hand_lean(false, 0);
        const float before = std::asin(at(g, false).fingers.y) * 57.29578f;
        hand_lean(false, 12);
        const float now = std::asin(at(g, false).fingers.y) * 57.29578f;
        CHECK(std::fabs(now - before - 12) < 0.1f, "level controller: %.1f degrees, was %.1f", now, before);
        std::printf("a controller held level: his fingers point %.0f degrees down, %.0f before\n", -now, -before);
    }
    g.orientation = {0, 0, 0, 1};
    hand_lean(false, NAN);
    CHECK(std::isfinite(at(g, false).wrist.x), "nan is 0");
    hand_lean(false, 1e9f);
    CHECK(deg(at(g, false).fingers, {0, -1, 0}) < kHandLeanMost + 0.1f, "held to its most");
    // eased: the hand that takes the phone goes to 0 in a fifth of a second, no jump, any frame rate, and back
    for (float fps : {36.0f, 72.0f, 120.0f}) {
        float a = 12, most = 0; int n = 0;
        for (; a > 0 && n < 1000; n++) { const float b = hand_lean_toward(a, 0, 1 / fps); most = std::max(most, a - b), a = b; }
        CHECK(a == 0 && n / fps > 0.15f && n / fps < 0.26f && most <= 60 / fps + 1e-4f, "%.0f fps: %d frames, %.2f a frame", fps, n, most);
    }
    CHECK(hand_lean_toward(NAN, 12, NAN) == 0 && hand_lean_toward(5, NAN, 10) < 5, "odd numbers");
    std::printf("hand_angle_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
