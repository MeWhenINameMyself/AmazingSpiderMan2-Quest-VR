// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (rows91, item 59 D): the fingers and pointers on the phone's Map, through the real text of tasm2vr.cpp (phone_finger, the
// touch part of phone_screen_frame, its call to PhoneUi.input; cut out by tools/test_phone_map.py) and the real vr/phone.cpp: what
// the port sends PhoneUi each frame of each case, written down with where the finger truly was. tests/PhoneMapUiTest.java plays it
// to the real PhoneUi.java and looks at the map.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "vr/phone.h"
#include "vr/phone_map.h"
#include "xr/xr.h"

namespace tvr {
using quest::Pose;
using quest::Quat;
using quest::Vec3;
using jfloat = float;
using jint = int;
using jboolean = unsigned char;
using jclass = void*;
using jmethodID = void*;
using jobject = void*;
constexpr int kNavUp = 1, kNavDown = 2, kNavLeft = 4, kNavRight = 8, kNavActivate = 16, kNavBack = 32;
enum Feel { kFeelCombat, kFeelSwing, kFeelTouch, kFeelMenu, kFeelSound };
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 normalize(const Vec3& a) {
    const float l = quest::length(a);
    return l > 1e-6f ? a * (1.0f / l) : Vec3{0, 0, 0};
}
Quat quat_from_axes(const Vec3&, const Vec3&, const Vec3&) { return Quat{0, 0, 0, 1}; }
struct {
    float world_scale = 100;
} g_settings;
long g_frames = 100;
static int g_ticks[2];
void haptic(int h, float, float, Feel) { g_ticks[h]++; }
Vec3 index_tip(const Pose& grip, bool, float, float) { return grip.position; }  // (the case's own fingertip)
static std::FILE* g_out;
static double g_now;
static float g_true_x, g_true_y;  // where the finger (or the ray) truly is on the glass, picture px
struct JNIEnv {
    jint CallStaticIntMethod(jclass, jmethodID, jfloat u, jfloat v, jboolean hover, jboolean press, jint nav) {
        std::fprintf(g_out, "f %.0f %.6f %.6f %d %d %d %.3f %.3f\n", g_now * 1000, u, v, hover, press, nav, g_true_x, g_true_y);
        return 0;
    }
};
jclass g_phone_cls = nullptr;
jmethodID g_ph_input = nullptr;
#include GLUE_STATE
bool g_phone_broken = false;
struct { bool pages() const { return true; } bool legs() const { return false; } } g_phone_stick;
double g_phone_glass_at = -10;
void phone_stick_frame(JNIEnv*, const quest::Controls&, bool, double) {}  // (vr/phone_play.inl: tests/phone_moves_test.cpp)
bool g_phone_free_trig_game = false;
long g_phone_touches = 0;
#include GLUE_FINGER
void screen_frame(JNIEnv* env, const quest::FrameInfo& fi, const PhoneSpec& spec, const Pose& glass, double now,
                  quest::PointerLayers& layers) {
#include GLUE_SCREEN
#include GLUE_INPUT
    (void)r;
}
void take(int h, const quest::Controls& c) {  // (phone_frame, as the phone comes out)
#include GLUE_TAKE
}
}  // namespace tvr

using namespace tvr;

namespace {
constexpr double kDt = 1.0 / 90.0;
JNIEnv g_env;
PhoneSpec g_spec;
Pose g_glass;
quest::FrameInfo g_fi;
quest::PointerLayers g_layers;

Vec3 on_glass(float px, float py, float off) {  // a picture px, `off` metres in front of the glass
    const float u = px / kPhoneScreenW, v = py / kPhoneScreenH;
    return g_glass.position + quest::rotate(g_glass.orientation, Vec3{(u - 0.5f) * g_spec.screen_w, (0.5f - v) * g_spec.screen_h, off});
}
void say(const char* what) { std::fprintf(g_out, "%s %.0f\n", what, g_now * 1000); }
void frame(bool sent = true) {  // (sent: the phone's hand is tracked: phone_live)
    g_layers = quest::PointerLayers{};
    if (sent) screen_frame(&g_env, g_fi, g_spec, g_glass, g_now, g_layers);
    g_frames++;
    g_now += kDt;
}
void away(int n) {  // the free hand off the glass, nothing pulled
    g_fi.controls.right_trigger = 0;
    for (int i = 0; i < n; i++) {
        g_true_x = g_true_y = -1;
        g_fi.hand_grip[1].position = on_glass(360, 760, 0.30f);
        g_fi.hand_aim[1] = Pose{on_glass(360, 760, 0.30f), Quat{0, 1, 0, 0}};  // (pointing away)
        frame();
    }
}
void finger(float px, float py, float off = -0.002f, bool sent = true) {
    g_true_x = px, g_true_y = py;
    g_fi.hand_grip[1].position = on_glass(px, py, off);
    frame(sent);
}
void ray(float px, float py, float trigger, bool sent = true) {
    g_true_x = px, g_true_y = py;
    g_fi.hand_grip[1].position = on_glass(360, 760, 0.35f);
    g_fi.hand_aim[1] = Pose{on_glass(px, py, 0.35f), g_glass.orientation};  // (straight at the glass)
    g_fi.controls.right_trigger = trigger;
    frame(sent);
}
void begin(const char* name) {
    g_fi = quest::FrameInfo{};
    g_fi.hand_valid[0] = g_fi.hand_valid[1] = true;
    g_fi.head.position = Vec3{0, 1.6f, 0};
    g_fi.controls.left_grip = 1;
    std::fprintf(g_out, "# %s\n", name);
    say("open");
    take(0, g_fi.controls);
    g_phone_state = kPhoneUi;
    say("wake");
    away(12);
}
void put_away() {
    say("close");
    for (int i = 0; i < 40; i++) g_frames++, g_now += kDt;
    say("open");
    take(0, g_fi.controls);
    g_phone_state = kPhoneUi;
    say("wake");
    away(12);
}
void tap(float px, float py) {  // a finger's tap with a tremble of 2 mm, 0.15 s long
    for (int i = 0; i < 6; i++) finger(px, py, 0.030f - 0.005f * i);
    for (int i = 0; i < 13; i++) finger(px + 18.0f * std::sin(i * 0.7f), py + 12.0f * std::cos(i * 0.9f) - 12.0f, -0.003f);
    away(10);
}
constexpr float kMeX = 190, kCrimeX = 530, kRowY = 1364;  // the buttons under the map (PhoneUi.drawMap)
constexpr float kSongY = 515, kNextY = 670;               // the Music app's song bar and its Next (PhoneUi.drawMusic)
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2 || (g_out = std::fopen(argv[1], "w")) == nullptr) return 2;
    g_spec = phone_spec(0.15f);
    g_glass = Pose{Vec3{0, 1.3f, -0.4f}, Quat{0, 0, 0, 1}};
    g_now = 1000;

    begin("land");  // a finger lands and rests, trembling: the map stays
    for (int i = 0; i < 90; i++) finger(300 + 15.0f * std::sin(i * 0.5f), 700 + 15.0f * std::cos(i * 0.4f));
    away(20);

    begin("drag");  // it lands, rests, then goes 300 px down and right, stops, leaves
    for (int i = 0; i < 20; i++) finger(200, 500);
    for (int i = 0; i <= 60; i++) finger(200 + 5.0f * i, 500 + 5.0f * i);
    for (int i = 0; i < 20; i++) finger(500, 800);
    away(60);

    begin("flick");  // ... and one that leaves as it goes
    for (int i = 0; i < 5; i++) finger(200, 500);
    for (int i = 0; i <= 30; i++) finger(200 + 10.0f * i, 500);
    away(120);

    begin("edge");  // a finger's drag off the glass's right edge, back on it lower down: a new touch
    for (int i = 0; i < 5; i++) finger(500, 600);
    for (int i = 0; i <= 40; i++) finger(500 + 10.0f * i, 600);
    for (int i = 0; i < 30; i++) finger(900, 600 + 10.0f * i);
    for (int i = 0; i <= 30; i++) finger(900 - 12.0f * i, 900);
    away(60);

    begin("ray");  // the pointer's drag, tremor of the hand and all
    for (int i = 0; i < 10; i++) ray(200, 500, 0);
    for (int i = 0; i <= 60; i++) ray(200 + 5.0f * i, 500 + 3.0f * i, 0.9f);
    for (int i = 0; i < 20; i++) ray(500, 680, 0.9f);
    ray(500, 680, 0);
    away(60);

    begin("ray_off");  // ... that leaves the glass, trigger held, and comes back far from where it left
    for (int i = 0; i < 10; i++) ray(500, 500, 0);
    for (int i = 0; i <= 30; i++) ray(500 + 10.0f * i, 500, 0.9f);
    for (int i = 0; i < 40; i++) ray(800, 500 + 17.0f * i, 0.9f);
    for (int i = 0; i <= 40; i++) ray(800 - 12.0f * i, 1180, 0.9f);
    for (int i = 0; i < 20; i++) ray(320, 1180, 0.9f);
    ray(320, 1180, 0);
    away(60);

    begin("ray_off_soon");  // ... and back in 4 frames, on the far side
    for (int i = 0; i < 10; i++) ray(300, 500, 0);
    for (int i = 0; i <= 30; i++) ray(300 + 6.0f * i, 500, 0.9f);
    for (int i = 0; i < 4; i++) ray(480, -200, 0.9f);
    for (int i = 0; i <= 30; i++) ray(620 - 12.0f * i, 900, 0.9f);
    for (int i = 0; i < 20; i++) ray(260, 900, 0.9f);  // (at rest: no flick)
    away(30);

    begin("ray_off_let_go");  // ... and let go as it is back: no flick of the way before it left
    for (int i = 0; i < 10; i++) ray(300, 500, 0);
    for (int i = 0; i <= 30; i++) ray(300 + 6.0f * i, 500, 0.9f);
    for (int i = 0; i < 4; i++) ray(480, -200, 0.9f);
    ray(620, 900, 0.9f), ray(620, 900, 0);
    away(60);

    begin("ray_lost");  // the pointing hand lost in mid-drag, its trigger as it was, found again elsewhere
    for (int i = 0; i < 10; i++) ray(200, 400, 0);
    for (int i = 0; i <= 30; i++) ray(200 + 5.0f * i, 400, 0.9f);
    g_fi.hand_valid[1] = false;
    for (int i = 0; i < 40; i++) ray(350 + 5.0f * i, 400 + 15.0f * i, 0.9f);
    g_fi.hand_valid[1] = true;
    for (int i = 0; i <= 30; i++) ray(550 - 5.0f * i, 1000, 0.9f);
    for (int i = 0; i < 20; i++) ray(400, 1000, 0.9f);
    ray(400, 1000, 0);
    away(60);

    begin("finger_lost");  // the finger's hand lost in mid-drag (its touch ends), found again on the glass elsewhere
    for (int i = 0; i < 5; i++) finger(200, 400);
    for (int i = 0; i <= 30; i++) finger(200 + 5.0f * i, 400);
    g_fi.hand_valid[1] = false;
    for (int i = 0; i < 40; i++) finger(350 + 5.0f * i, 400 + 15.0f * i);
    g_fi.hand_valid[1] = true;
    for (int i = 0; i <= 30; i++) finger(550 - 5.0f * i, 1000);
    away(60);

    begin("phone_lost");  // the PHONE's hand lost in mid-drag: no frame reaches PhoneUi meanwhile; the finger went on
    for (int i = 0; i < 5; i++) finger(200, 400);
    for (int i = 0; i <= 30; i++) finger(200 + 5.0f * i, 400);
    for (int i = 0; i < 40; i++) finger(350 + 5.0f * i, 400 + 15.0f * i, -0.002f, false);
    for (int i = 0; i <= 30; i++) finger(550 - 5.0f * i, 1000);
    for (int i = 0; i < 20; i++) finger(400, 1000);
    away(60);

    begin("slider");  // down on the slider at 1000 px, up it, off it sideways over the map: the zoom alone, all the way
    for (int i = 0; i < 5; i++) finger(kMapSlideX, 1000);
    for (int i = 0; i <= 60; i++) finger(kMapSlideX, 1000 - 5.0f * i);
    for (int i = 0; i <= 60; i++) finger(kMapSlideX - 6.0f * i, 700 - 3.0f * i);
    away(60);

    begin("over_slider");  // a drag of the map that passes over the slider: the map alone, the zoom as it was
    for (int i = 0; i < 5; i++) finger(300, 900);
    for (int i = 0; i <= 66; i++) finger(300 + 5.0f * i, 900 - 5.0f * i);
    for (int i = 0; i < 20; i++) finger(630, 570);
    away(60);

    begin("both");  // the finger drags, the holding hand's stick zooms in twice meanwhile
    for (int i = 0; i < 5; i++) finger(200, 500);
    for (int i = 0; i <= 80; i++) {
        g_fi.controls.left_y = (i > 20 && i < 24) || (i > 50 && i < 54) ? 1.0f : 0.0f;
        finger(200 + 3.0f * i, 500 + 3.0f * i);
    }
    away(60);

    begin("tap_crime");
    tap(kCrimeX, kRowY);
    begin("tap_me");
    for (int i = 0; i < 5; i++) finger(200, 500);
    for (int i = 0; i <= 60; i++) finger(200 + 5.0f * i, 500 + 5.0f * i);
    away(60);
    tap(kMeX, kRowY);
    begin("ray_crime");  // the pointer's own tap of it
    for (int i = 0; i < 10; i++) ray(kCrimeX, kRowY, 0);
    for (int i = 0; i < 10; i++) ray(kCrimeX + i, kRowY, 0.9f);
    ray(kCrimeX + 9, kRowY, 0);
    away(10);

    begin("away_crime");  // the phone put away with the finger still dragging, taken out again: the first tap picks the crime
    for (int i = 0; i < 5; i++) finger(200, 500);
    for (int i = 0; i <= 60; i++) finger(200 + 5.0f * i, 500 + 5.0f * i);
    put_away();
    tap(kCrimeX, kRowY);

    begin("away_slider");  // ... and with it on the slider: a tap on Me moves no zoom
    for (int i = 0; i < 5; i++) finger(kMapSlideX, 1000);
    for (int i = 0; i <= 20; i++) finger(kMapSlideX, 1000 - 5.0f * i);
    put_away();
    tap(kMeX, kRowY);

    begin("away_song");  // the same with the Music app's song bar: a tap after it is that tap, no jump in the song
    for (int i = 0; i < 5; i++) finger(200, kSongY);
    for (int i = 0; i <= 20; i++) finger(200 + 5.0f * i, kSongY);
    put_away();
    tap(500, kNextY);

    begin("back");  // B with the finger still on the map: Home, and nothing opens there as the finger leaves
    for (int i = 0; i < 5; i++) finger(200, 500);
    for (int i = 0; i <= 20; i++) finger(200 + 5.0f * i, 500 + 5.0f * i);
    g_fi.controls.y = true;
    for (int i = 0; i < 5; i++) finger(300, 600);
    g_fi.controls.y = false;
    for (int i = 0; i < 20; i++) finger(300 + 3.0f * i, 600);
    away(30);

    begin("him");  // he runs with the phone out (the map follows him), a finger rests on it a second and leaves
    for (int i = 0; i < 90; i++) finger(300, 700);
    away(30);

    std::fclose(g_out);
    std::printf("phone_drag_test: the port's touches of %ld frames written, ticks %d / %d\n", g_frames, g_ticks[0], g_ticks[1]);
    if (g_ticks[0] != 0) {
        std::printf("FAIL the holding hand touched its own phone (%d ticks)\n", g_ticks[0]);
        return 1;
    }
    return 0;
}
