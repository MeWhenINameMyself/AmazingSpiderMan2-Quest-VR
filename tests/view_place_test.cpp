// 1.0.1 (item 76, vr/view_place.h): where the view sits, by the player's own choice. tools/test_view_place.py builds and runs it.
#include <cstdio>
#include <cmath>

#include "vr/view_place.h"

using namespace tvr;
static int bad = 0;
static void check(bool ok, const char* what) {
    if (!ok) bad++;
    std::printf("%s%s\n", ok ? "ok    " : "FAIL: ", what);
}
static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main() {
    // all at 0: to the bit what 1.0.0 did (eyes 7 cm up and 10 cm ahead; the crouch held in -1.2 .. 0.4 m)
    bool same = eyes_ahead(0) == 0.10f && kEyesUp == 0.07f;
    for (int i = -3000; i <= 3000; i++) {
        const float y = static_cast<float>(i) * 0.001f;
        same = same && neck_height(y, 0) == std::min(std::max(y, -1.2f), 0.4f);
    }
    check(same, "with everything at 0 the eyes are where they were");
    bool none = true;
    for (int i = 0; i < 200; i++) none = none && !camera_place(0, 0, static_cast<float>(i) * 0.1f).any();
    check(none, "... and third person's camera is the game's, however near it is");

    check(near(neck_height(0, 10), 0.10f) && near(neck_height(-0.5f, 10), -0.4f) && near(neck_height(0, -20), -0.2f), "the height goes on top of his crouch");
    check(neck_height(0.4f, 40) <= 0.6f && neck_height(-1.2f, -40) >= -1.2f && neck_height(9, 900) <= 0.6f && neck_height(-9, -900) >= -1.2f, "... never past what his body can do");
    check(near(neck_height(0.9f, 10), 0.5f), "... a jump of the headset still held at 40 cm, the choice on top of it");
    check(near(eyes_ahead(5), 0.15f) && near(eyes_ahead(-6), 0.04f) && near(eyes_ahead(-50), 0.04f) && near(eyes_ahead(50), 0.22f), "farther ahead: never behind his face, never an arm's length before it");

    CameraPlace p = camera_place(100, 50, 5);
    check(near(p.back, 1) && near(p.up, 0.5f) && p.any(), "100 cm farther back is one metre, 50 cm higher half of one");
    p = camera_place(-200, 0, 5);
    check(near(p.back, -2), "nearer: 2 m of 5");
    p = camera_place(-200, 0, 2);
    check(near(p.back, -0.8f), "... never nearer to him than 1.2 m");
    p = camera_place(-200, 0, 0.9f);
    check(near(p.back, 0), "... the game's camera nearer than that already: left alone");
    p = camera_place(-200, 0, NAN);
    check(std::isfinite(p.back), "a distance not known: still a number");

    CameraRoom r;
    check(r.step(-1, 1, 0.014f) == 1, "nothing in the way: the whole way");
    check(near(r.step(1.3f, 2, 0.014f), 0.5f), "a wall 1.3 m behind the game's camera, 2 m asked: 1 m, 30 cm before the wall, at once");
    const float a = r.step(-1, 2, 0.014f);
    check(a > 0.5f && a < 0.52f, "the wall gone: back out slowly");
    int n = 0;
    while (r.part < 1 && n < 1000) r.step(-1, 2, 0.014f), n++;
    check(n > 20 && n < 60, "... all of it within half a second");
    check(r.step(0.1f, 2, 0.014f) == 0, "a wall right behind the camera: the game's own place");
    check(r.step(NAN, 2, 0.014f) == 0, "a number that is none changes nothing");
    check(r.step(3, 0, 0.0f) == 1 || r.part >= 0, "no way asked: no division by nothing");
    std::printf(bad ? "%d FAILED\n" : "PASS\n", bad);
    return bad ? 1 : 0;
}
