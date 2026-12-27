// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 104): Batman's glide on his own cape. 1. claims.h CapeStart by itself: every way into it and out of it, and that no other hands
// begin it. 2. vr/glide_play.inl as it is, round and round with vr/glide_flight.h's flight over a street: what he does with his fists, where he
// flies, what the cape is told, what his hands feel, what the log says. Run by tools/test_cape_glide.py.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/log.h"
#include "gl/gl_layer.h"
#include "vr/claims.h"
#include "vr/glide_flight.h"
#include "vr/motion.h"
#include "vr/overlay.h"
#include "vr/phone_moves.h"
#include "vr/play_log.h"
#include "vr/player.h"
#include "vr/settings.h"
#include "vr/swing_drive.h"
#include "vr/wrist_web.h"

static int g_bad = 0, g_all = 0;
#define CHECK(ok, ...) do { g_all++; if (!(ok)) g_bad++, std::printf("FAIL  "), std::printf(__VA_ARGS__), std::printf("\n"); } while (0)
static std::vector<std::string> g_said;

namespace tvr {
using quest::Pose;
using quest::Quat;
using quest::Vec3;
#ifndef LOGI
#define LOGI(...) logf(kInfo, __VA_ARGS__)
#endif
void logf(int, const char* fmt, ...) {
    char s[900];
    va_list a;
    va_start(a, fmt), std::vsnprintf(s, sizeof s, fmt, a), va_end(a);
    g_said.push_back(s);
}
Settings g_settings;
claims::Claims g_claims;
unsigned g_claims_here = 0;
enum Feel { kFeelCombat, kFeelSwing, kFeelTouch, kFeelMenu, kFeelSound };
static int s_clips[2];
void clip(int h, double, float, float, float, Feel) { s_clips[h]++; }
bool g_first_person = true, g_chest_valid = false, g_physics_on = true, g_opts_shown = false, g_climb_has = false, g_flies = false, g_glider_here = false, g_webless = true;
bool g_hand_full[2], g_phone_held = false, g_phone_linger = false, g_grapple = true, g_cape_glides = false, g_cape_fist[2];
int g_phone_hand = 0, g_body_state = kMoveAir, g_up_axis = 2, g_up_sign = 1;
float g_body_vspeed = 0, g_body_hspeed = 0, g_glide_feel[2], g_glide_lean = 0;
unsigned g_silk_now = 0;
Vec3 g_glide_lean_axis{0, 0, -1};
struct { float yaw = 0; } g_chest;
struct { bool on = false; } g_take[2];
struct { struct { bool live() const { return on; } bool on = false; } rope; } g_phys[2];
struct { float palm_off = -1; } g_climb[2];
struct { int kind = 0; } g_flip;
Pose g_frame_rel[2];
DriveAsk g_drive;
static DriveState s_drv;
DriveState swing_drive_state() { return s_drv; }
static float s_at[3] = {0, 0, 30000};
bool player_position(float out[3]) { return std::copy(s_at, s_at + 3, out), true; }
WorldFromRoom room_before_step(const quest::FrameInfo&, const glx::Camera&) {  // (the room's -z is the world's +y, its y the world's z; 100 to the metre)
    WorldFromRoom w;
    const float l[9] = {100, 0, 0, 0, 0, -100, 0, 100, 0};
    return std::copy(l, l + 9, w.lin), w.scale = 100, w.valid = true, w;
}
GlideRecord g_glide_record;
static float s_told_m = -1;
void glide_told(float m, bool, double) { s_told_m = m; }
void flip_begin(int, double) {}
static std::vector<std::string> s_sounds, s_hints;
static bool s_hint_wrong = false;
bool port_sound(JNIEnv*, const char* name, float gain) { return s_sounds.push_back(name), gain > 0; }
struct Menu { void hint(const char* key, const char*, double); } g_menu;
float speed_wind(double) { return -1; }
jclass g_sound_cls = nullptr;
jmethodID g_sound_wind = nullptr;
namespace glx {
static wings::Look s_wings;
static cape::Look s_cape;
void set_web_wings(const wings::Look& l) { s_wings = l; }
void set_cape(const cape::Look& l) { s_cape = l; }
CapeStatus cape_status() { return {}; }
}  // namespace glx
#include TVR_GLIDE_INL  // (vr/glide_play.inl)
void Menu::hint(const char* key, const char*, double) { s_hints.push_back(key), s_hint_wrong |= g_gliding || g_claims_body.fight || !g_grapple || !g_settings.cape_glide; }
}  // namespace tvr
using namespace tvr;

static double g_t = 100;
struct Bat {
    MotionInput in;
    quest::FrameInfo fi;
    glx::Camera cam;
    Vec3 hand[2] = {{-0.30f, -0.35f, -0.30f}, {0.30f, -0.35f, -0.30f}};  // from his neck: x right, y up, -z ahead
    float grip[2] = {0, 0}, trig[2] = {0, 0};
    glide::State fly;
    Vec3 v{0, 10, -6};  // his own speed as he falls, world, m/s
    float height = 300, worst_turn = 0, turn_was = 0;
    bool wall = false;
    explicit Bat(bool warm = true) {
        g_settings = Settings{}, g_settings.body_eye = 1.68f;
        g_first_person = g_grapple = true, g_climb_has = g_opts_shown = g_flies = g_glider_here = false, g_body_state = kMoveAir;
        for (int h = 0; h < 2; h++) g_hand_full[h] = g_take[h].on = g_phys[h].rope.on = g_cape_fist[h] = false, g_climb[h].palm_off = -1, s_clips[h] = 0;
        s_drv = DriveState{}, g_drive = DriveAsk{};
        in.play = true;
        fi.views_valid = true, fi.hand_valid[0] = fi.hand_valid[1] = true;
        if (warm) go(1.0f), g_said.clear();
        CHECK(!g_gliding && !g_cape_glides, "a new fall begins without a glide (after %d checks, %d %d)", g_all, g_gliding, g_cape_glides);
        s_clips[0] = s_clips[1] = 0;
    }
    void go(float s) {
        for (float t = 0; t < s; t += 1 / 72.0f) one();
    }
    void one() {
        const float dt = 1 / 72.0f;
        g_t += dt;
        const Vec3 neck = quest::neck_of(fi.head);
        for (int h = 0; h < 2; h++) {
            fi.hand_grip[h].position = fi.hand_aim[h].position = neck + hand[h];
            (h == 0 ? fi.controls.left_grip : fi.controls.right_grip) = grip[h], (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) = trig[h];
            g_glide_feel[h] = 0;
        }
        in.fi = &fi;
        const Vec3 now = s_drv.gliding ? fly.v : v;
        g_body_vspeed = now.z, g_body_hspeed = std::hypot(now.x, now.y);
        g_claims.begin(), g_claims_here = claims::kAir | (in.fighting ? claims::kFight : claims::kCalm);
        claims_body(in, fi, g_t, dt);
        glide_frame(in, fi, cam, g_t, dt);
        web_wings_frame(in, dt);
        cape_play(in, g_t);
        glide_wind(reinterpret_cast<JNIEnv*>(this), g_t, dt);  // (no sound class here: the wind itself is not asked for)
        // the drive, as swing_drive.cpp glide_step has it
        glide::In f;
        f.wing = g_drive.cape ? glide::kCape : glide::kArms, f.bank = g_drive.glide_bank, f.pitch = g_drive.glide_pitch, f.look = {g_drive.look[0], g_drive.look[1], g_drive.look[2]};
        f.height = height;
        if (g_drive.glide && !fly.on()) glide::begin(fly, v, f), turn_was = 0;
        if (!g_drive.glide && fly.on()) v = fly.v, fly.t = -1;
        if (fly.on()) glide::step(fly, f, dt), worst_turn = std::max(worst_turn, std::fabs(fly.turn - turn_was)), turn_was = fly.turn;
        s_drv.gliding = fly.on(), s_drv.speed = fly.on() ? quest::length(fly.v) : 0, s_drv.glide_turn = fly.on() ? fly.turn : 0, s_drv.wall = wall;
        const Vec3 go = fly.on() ? fly.v : v;
        s_at[0] += go.x * dt * 100, s_at[1] += go.y * dt * 100, s_at[2] += go.z * dt * 100, height += go.z * dt;
    }
    void to(Vec3 l, Vec3 r, float s) {  // both hands there, s seconds on the way
        const Vec3 a = hand[0], b = hand[1];
        const int n = std::max(1, static_cast<int>(s * 72));
        for (int i = 1; i <= n; i++) hand[0] = a + (l - a) * (static_cast<float>(i) / static_cast<float>(n)), hand[1] = b + (r - b) * (static_cast<float>(i) / static_cast<float>(n)), one();
    }
    void wide(float s = 0.35f, float up = -0.05f, float ahead = 0.05f) { to({-0.68f, up, -ahead}, {0.68f, up, -ahead}, s); }
    void fists(float g = 1) { grip[0] = grip[1] = g; }
    void glides() { fists(), wide(), go(0.6f); }
};
static bool said(const char* a, const char* b = "") {
    for (const std::string& s : g_said) if (s.find(a) != std::string::npos && s.find(b) != std::string::npos) return true;
    return false;
}

int main() {
    // ---- the way in
    {
        Bat p;
        p.fists(), p.wide(0.35f);
        p.go(0.10f);
        CHECK(g_cape_glides && g_gliding && g_drive.glide && g_drive.cape, "fists shut, then arms out wide: he glides on his cape");
        CHECK(glx::s_cape.held, "... and the cape is told that his fists hold it");
        CHECK(said("the glide begins") && said("cape glide: both fists have his cape"), "... the log says so, with its numbers");
        CHECK(s_clips[0] == 1 && s_clips[1] == 1, "... each hand feels the grab once (%d, %d)", s_clips[0], s_clips[1]);
        float most = 0;
        for (int i = 0; i < 30; i++) p.one(), most = std::max(most, g_glide_feel[0]);
        CHECK(most > 0.35f && most <= 0.6f, "... and the buzz as it fills with air (%.2f)", static_cast<double>(most));
        p.go(1.5f);
        CHECK(g_glide_feel[0] < 0.25f, "... then only its flutter (%.2f)", static_cast<double>(g_glide_feel[0]));
        CHECK(glx::s_wings.grown == 0, "no net of web between his arms and his sides");
    }
    {
        Bat p;
        p.wide(0.3f), p.go(0.5f);
        CHECK(!g_gliding, "arms wide with open hands: nothing");
        p.fists(), p.go(0.10f);
        CHECK(g_cape_glides, "... the fists shut then: he glides");
    }
    {
        Bat p;
        p.wide(0.3f), p.grip[0] = 1, p.go(0.5f);
        CHECK(!g_gliding, "one fist alone holds no cape");
    }
    {
        Bat p;
        p.fists(), p.go(1);
        CHECK(!g_gliding, "two fists before him: nothing");
        p.to({-0.35f, 0, -0.1f}, {0.35f, 0, -0.1f}, 0.3f), p.go(0.5f);
        CHECK(!g_gliding, "half way out: nothing");
        p.to({-0.68f, 0.55f, 0}, {0.68f, 0.55f, 0}, 0.3f), p.go(0.5f);
        CHECK(!g_gliding, "arms up high: nothing");
    }
    {
        Bat p;
        p.trig[1] = 1, p.fists(), p.wide(), p.go(0.5f);
        CHECK(!g_gliding, "a trigger down: the hand is the grapple's");
        CHECK(!g_cape_fist[0] && !g_cape_fist[1], "... and a fist that never held the cape shoots nothing");
    }
    for (int k = 0; k < 9; k++) {  // whatever else has him
        Bat p;
        const char* what[] = {"on his feet", "in a fight", "the game asks for something", "at a wall", "a thing in his hand", "a web in his hand", "climbing", "the option off", "somebody without a cape"};
        if (k == 0) g_body_state = kMoveStanding;
        if (k == 1) p.in.fighting = true;
        if (k == 2) p.in.asks.card = true;
        if (k == 3) g_climb[1].palm_off = 0.2f;
        if (k == 4) g_hand_full[0] = true;
        if (k == 5) g_phys[1].rope.on = true;
        if (k == 6) g_climb_has = true;
        if (k == 7) g_settings.cape_glide = false;
        if (k == 8) g_grapple = false;
        p.fists(), p.wide(), p.go(0.6f);
        CHECK(!g_gliding && !g_drive.glide && !glx::s_cape.held, "%s: no glide", what[k]);
    }
    {
        Bat p(false);  // a jump that only begins
        g_body_state = kMoveStanding, p.fists(), p.wide(), p.go(0.5f);
        g_body_state = kMoveAir, p.go(0.12f);
        CHECK(!g_gliding, "a jump that only begins is no fall");
        p.go(0.25f);
        CHECK(g_gliding, "... held on he glides a moment later");
    }
    {   // the other glide (option glide) is the one of those without a cape: never both, never for him
        Bat p;
        g_settings.glide = true;
        p.to({-0.27f, -0.5f, 0}, {0.27f, -0.5f, 0}, 0.3f), p.go(0.3f), p.wide(0.3f), p.go(0.5f);
        CHECK(!g_gliding && !said("the glide begins"), "open hands down, then wide: not his way, not for a frame");
        g_settings.cape_glide = false;
        p.to({-0.27f, -0.5f, 0}, {0.27f, -0.5f, 0}, 0.3f), p.go(0.3f), p.wide(0.3f), p.go(0.5f);
        CHECK(g_gliding && !g_cape_glides && !g_drive.cape && !glx::s_cape.held, "with Cape glide off and Glide with your arms on: the arms' glide as everybody has it");
    }
    // ---- the way it goes on, and out
    for (int k = 0; k < 9; k++) {
        Bat p;
        p.glides();
        CHECK(g_cape_glides, "he glides (%d)", k);
        g_said.clear();
        const char* why[] = {"his left fist opened", "his right fist opened", "his left trigger: the grapple", "his arms are in", "he landed", "a fight", "a wall", "the game has him", "a hand was lost from sight"};
        if (k == 0) p.grip[0] = 0;
        if (k == 1) p.grip[1] = 0;
        if (k == 2) p.trig[0] = 1;
        if (k == 3) p.to({-0.2f, -0.2f, -0.3f}, {0.2f, -0.2f, -0.3f}, 0.25f);
        if (k == 4) g_body_state = kMoveStanding;
        if (k == 5) p.in.combat = true;
        if (k == 6) p.wall = true;
        if (k == 7) g_opts_shown = true;
        if (k == 8) {
            p.fi.hand_valid[1] = false, p.go(0.4f);
            CHECK(g_gliding, "a hand out of sight for a moment: he glides on");
            p.go(0.3f);
        }
        p.one(), p.one();
        CHECK(!g_gliding && !g_drive.glide && !g_drive.cape && !glx::s_cape.held, "%s: he lets go of it", why[k]);
        CHECK(said("the glide on his cape ends after", why[k]), "... the log says: %s", why[k]);
        CHECK(s_told_m > 0, "... and the phone's record gets its metres");
        s_told_m = -1;
        if (k == 6) {
            p.wall = false, p.go(0.35f);
            CHECK(!g_gliding, "a wall folded it: a moment's rest");
            p.go(0.8f);
            CHECK(g_gliding, "... then, held on, it opens again");
        }
        if (k == 4) {
            p.go(0.5f);
            CHECK(!g_gliding, "standing with his arms out he does not");
            g_body_state = kMoveAir, p.go(0.4f);
            CHECK(g_gliding, "... and off the next edge, his arms still out, he does");
        }
    }
    {   // the grapple out of the glide, and back into it
        Bat p;
        p.glides();
        p.trig[1] = 0.25f, p.one();
        CHECK(g_gliding, "a finger that only rests on the trigger ends nothing");
        for (float f = 0.35f; f <= 1.0f; f += 0.2f) {
            p.trig[1] = f, p.one();
            CHECK(!g_gliding && g_cape_fist[1], "the pull in the shut fist is the grapple's all the way down (%.2f)", static_cast<double>(f));
        }
        CHECK(!g_cape_fist[0], "... the other fist is a fist again");
        g_phys[1].rope.on = true, g_body_state = kMoveSwinging, p.go(1);
        CHECK(!g_gliding && g_cape_fist[1], "he swings on it");
        g_phys[1].rope.on = false, g_body_state = kMoveAir, p.trig[1] = 0, p.one(), p.one();
        CHECK(!g_cape_fist[1], "let go: a fist like any other");
        p.go(0.35f);
        CHECK(g_cape_glides, "... and with both arms out he glides again a third of a second later");
    }
    // ---- the flight
    {
        Bat p;
        p.glides(), p.go(12);
        const float speed = quest::length(p.fly.v), sink = -p.fly.v.z;
        CHECK(std::fabs(speed - glide::kCape.trim) < 0.7f, "left alone he settles to his easy glide (%.1f m/s)", static_cast<double>(speed));
        CHECK(sink > 2.4f && sink < 4.2f, "... sinking slowly (%.1f m/s)", static_cast<double>(sink));
        const Vec3 way = p.fly.v;
        p.to({-0.62f, 0.18f, -0.05f}, {0.62f, -0.30f, -0.05f}, 0.25f), p.go(1.2f);
        CHECK(p.fly.v.x > 4 && std::fabs(way.x) < 1, "the right fist lower: he turns to the right (%.1f m/s across)", static_cast<double>(p.fly.v.x));
        CHECK(p.worst_turn < 0.12f, "... never with a jerk (%.3f rad/s from frame to frame)", static_cast<double>(p.worst_turn));
        p.wide(0.25f), p.go(1);
        const float h0 = p.height;
        p.wide(0.25f, -0.05f, 0.38f), p.go(2.2f);
        CHECK(quest::length(p.fly.v) > 28 && h0 - p.height > 25, "both fists forward: a dive (%.0f m/s, %.0f m down)", static_cast<double>(quest::length(p.fly.v)), static_cast<double>(h0 - p.height));
        const float low = p.height;
        p.wide(0.25f, 0.20f, -0.12f), p.go(2.0f);
        CHECK(p.height > low + 8, "raised and back: the dive's speed lifts him (%.0f m)", static_cast<double>(p.height - low));
        CHECK(g_gliding, "all of it in one glide");
    }
    {   // the flare over the street
        Bat p;
        p.glides(), p.height = 25;
        float at = 99;
        while (p.height > 0.3f && g_gliding) {
            if (p.height < 8) p.wide(0.05f, 0.22f, -0.05f);
            else p.one();
            at = -p.fly.v.z;
        }
        CHECK(at < 3.0f, "flared he comes down softly (%.1f m/s)", static_cast<double>(at));
    }
    {   // fists that tremble
        Bat p;
        p.glides(), p.to({-0.66f, 0.08f, -0.05f}, {0.66f, -0.16f, -0.05f}, 0.3f), p.go(2);  // (in a turn: past where hands are never quite level)
        const Vec3 a = p.hand[0], b = p.hand[1];
        float most = 0, was = p.fly.turn, asks = 0, asked = g_drive.glide_bank;
        for (int i = 0; i < 300; i++) {
            const float s = 0.03f * std::sin(static_cast<float>(i) * 1.7f);
            p.hand[0] = a + Vec3{0, s, 0}, p.hand[1] = b + Vec3{0, -s, s}, p.one();
            most = std::max(most, std::fabs(p.fly.turn - was)), was = p.fly.turn;
            asks = std::max(asks, std::fabs(g_drive.glide_bank - asked)), asked = g_drive.glide_bank;
        }
        CHECK(asks < 0.05f, "what the drive is asked stays calm with them (%.3f from frame to frame)", static_cast<double>(asks));
        CHECK(g_gliding && most < 0.012f, "fists that tremble do not shake his way (%.4f rad/s from frame to frame)", static_cast<double>(most));
    }
    {   // what is heard: it fills with a snap, once; it falls, once
        Bat p;
        s_sounds.clear();
        p.glides(), p.go(2);
        CHECK(s_sounds == std::vector<std::string>{"cape_open"}, "taken: one snap, no more as he flies (%zu)", s_sounds.size());
        p.grip[1] = 0, p.go(0.3f);
        CHECK(!g_gliding && s_sounds == std::vector<std::string>({"cape_open", "cape_fall"}), "let go: it falls, once (%zu)", s_sounds.size());
    }
    {   // his own eyes: ahead he does not see it, looking down past his shoulder he does; third person: always seen
        Bat p;
        p.one();
        CHECK(glx::s_cape.unseen, "looking ahead the cape is behind him");
        p.fi.head.orientation = Quat{-std::sin(0.45f), 0, 0, std::cos(0.45f)}, p.one();
        CHECK(!glx::s_cape.unseen, "looking down it may be seen");
        p.fi.head.orientation = Quat{}, g_first_person = false, p.one();
        CHECK(!glx::s_cape.unseen, "third person: it is seen");
        g_first_person = true;
    }
    {
        Bat p(false);
        p.go(3);
        CHECK(s_hints == std::vector<std::string>{"hint_cape_glide_104"} && !s_hint_wrong, "a long fall: he is told of his cape, once in all, never in a fight or a glide (%zu)", s_hints.size());
    }
    {   // the log's ten seconds, and the cloth's switch
        Bat p;
        g_settings.cape_cloth = false;
        p.glides();
        CHECK(g_cape_glides && !glx::s_cape.on, "Cape cloth off: he glides all the same, the cape as his model has it");
        CHECK(glx::s_cape.held, "... (told, for when it is switched on)");
    }
    {   // what is missing, for the log
        using C = claims::CapeStart;
        claims::BodyNow b;
        b.air = true;
        for (int h = 0; h < 2; h++) b.hand[h].valid = b.hand[h].free = true, b.hand[h].grip = 1, b.hand[h].at.side = h == 0 ? -0.6f : 0.6f;
        CHECK(C::no(b, 0.7f, 1) == 0, "nothing is missing");
        const auto one = [&](auto set, int what, const char* name) { claims::BodyNow c = b; set(c); CHECK(C::no(c, 0.7f, 1) == what, "missing: %s (%d)", name, C::no(c, 0.7f, 1)); };
        one([](auto& c) { c.fight = true; }, C::kNoFight, "a fight"), one([](auto& c) { c.sign = true; }, C::kNoSign, "a sign"), one([](auto& c) { c.wall = 0.3f; }, C::kNoWall, "a wall");
        one([](auto& c) { c.hand[0].grip = 0.4f; }, C::kNoFist, "a fist"), one([](auto& c) { c.hand[1].trigger = 0.5f; }, C::kNoTrigger, "a trigger"), one([](auto& c) { c.hand[1].at.up = 0.5f; }, C::kNoHigh, "the height");
        one([](auto& c) { c.hand[1].at.side = 0.3f; }, C::kNoWide, "the width"), one([](auto& c) { c.air = false; }, C::kNoFall, "the fall"), one([](auto& c) { c.hand[0].free = false; }, C::kNoHand, "a hand");
        one([](auto& c) { c.hand[0].speed = 5; }, C::kNoFast, "a thrown hand");
        CHECK(C::width(0.55f) < C::width(0.70f) && C::width(0.70f) < C::width(0.85f), "shorter arms need not be out so far");
    }
    std::printf("cape_glide_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
