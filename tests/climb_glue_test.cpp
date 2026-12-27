// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (rev_move, item 59): the real text of climb_hands, climb_take and climb_ask (tasm2vr.cpp), cut out by
// tools/test_climb_glue.py and run with stand-ins for what they call: a hand that holds a wall keeps it through a blow or a
// spider-sense warning, the game's own fight and his feet on the ground as in 1.0.0, a snap turn told to climb.h as one.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "gl/skin_ik.h"
#include "vr/body_state.h"
#include "vr/speed.h"
#include "vr/climb.h"
#include "vr/climb_physics.h"
#include "vr/motion.h"
#include "vr/overlay.h"
#include "vr/settings.h"
#include "vr/swing_drive.h"
#include "vr/swing_physics.h"
#include "vr/web_climb.h"
#include "vr/web_lift.h"
#include "vr/web_sound.h"
#include "vr/web_strand.h"
#include "vr/web_swing.h"

namespace tvr {
using quest::Pose;
using quest::Quat;
using quest::Vec3;
static std::vector<std::string> g_said;
template <class... A>
static void say(const char* f, A... a) {
    char s[400];
    std::snprintf(s, sizeof s, f, a...);
    g_said.push_back(s);
}
#define TVR_LOG_LIMITED(most, level, ...) say(__VA_ARGS__)
#define LOGI(...) ((void)0)
Settings g_settings;
int g_up_axis = 2;
float g_up_sign = 1, g_yaw_sign = 1;
bool g_up_known = true;
long g_frames = 0;
#include GLUE_STATE
enum Feel { kFeelCombat, kFeelSwing, kFeelTouch, kFeelMenu, kFeelSound };
int g_body_state = 0;
bool g_phone_held = false, g_first_person = true, g_cine_3d = false, g_opts_shown = false;
struct { bool waits[2] = {false, false}; } g_mask;  // 1.0.1 (item 86): a hand at his chin; one a move to come has
bool g_hand_full[2] = {false, false};
int g_phone_hand = 0;
Vec3 g_anchor_pos;
float g_anchor_yaw = 0;
glx::skin::Targets g_last_targets;
struct {
    void hint(const char*, const char*, double) {}
} g_menu;
struct {
    float yaw = 0;
    float own_yaw() const { return yaw; }
} g_motion;
struct {
    Overlay::Solids s[2];
    const Overlay::Solids& solids_at(int h) const { return s[h]; }
    Vec3 push_of(int) const { return Vec3{0, 0, 0}; }
} g_overlay;
static double g_combat_until = -10;
static bool g_game_fight = false;
static int g_type = 26;
static ClimbAsk g_asked;
bool in_combat(double now) { return now < g_combat_until; }
bool player_fighting() { return g_game_fight; }
int player_move_type() { return g_type; }
bool engine_camera_play_held() { return false; }
bool behind_hip(const quest::FrameInfo&, int) { return false; }
void climb_drive_set(const ClimbAsk& a) { g_asked = a; }
void clip(int, double, float, float, float, Feel = kFeelCombat) {}
void glove_frame(const Pose& g, bool, Vec3& wrist, Vec3& fingers, Vec3& back) {  // (fingers up, the palm ahead)
    wrist = g.position, fingers = Vec3{0, 1, 0}, back = Vec3{0, 0, 1};
}
bool speed_on() { return false; }  // (item 101: vr/speed_play.inl; tests/speed_test.cpp has his runs)
#include GLUE_CODE
}  // namespace tvr

using namespace tvr;
static int g_failed = 0, g_checks = 0;
static void check(bool ok, const std::string& what) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s\n", what.c_str());
}
static double g_now = 100;
static Vec3 g_at[2];        // his hands (the room)
static float g_grip[2];
constexpr float kDt = 1.0f / 72.0f, kWall = -0.60f;  // the wall ahead, facing him
// He begins with open hands at rest, right on a wall (`off` m off it), in the game's state `type`.
static void begin(int type, float off = 0.03f) {
    g_now += 20, g_frames += 100;
    g_type = type, g_body_state = move_of_type(type);
    g_combat_until = -10, g_game_fight = false;
    for (int h = 0; h < 2; h++) {
        g_climb[h] = ClimbHand{}, g_phys[h] = PhysWeb{}, g_take[h] = WebTake{};
        g_at[h] = Vec3{h == 0 ? -0.25f : 0.25f, 1.5f, kWall + off}, g_grip[h] = 0;
    }
    g_cl = ClimbLog{};
    g_said.clear();
}
// `frames` of play; the frames in them that hand 1 held, by the hand and as climb.h was asked, the same.
static int play(int frames) {
    int held = 0;
    for (int i = 0; i < frames; i++, g_now += kDt) {
        g_frames++;
        quest::FrameInfo fi;
        fi.views_valid = true, fi.head.position = Vec3{0, 1.6f, 0};
        for (int h = 0; h < 2; h++) {
            fi.hand_valid[h] = true, fi.hand_grip[h].position = g_at[h];
            Overlay::Solids& s = g_overlay.s[h];
            s.n = 1, s.p[0].at = Vec3{g_at[h].x, 1.5f, kWall}, s.p[0].n = Vec3{0, 0, 1}, s.p[0].nsup = 0;
            for (int k = 0; k < 9; k++) s.p[0].sup[s.p[0].nsup++] = Vec3{g_at[h].x + 0.05f * (k % 3 - 1), 1.5f + 0.05f * (k / 3), kWall};
            if (std::fabs(g_at[h].z - kWall) < 0.06f) g_climb_touch_at[h] = g_now;
        }
        fi.controls.left_grip = g_grip[0], fi.controls.right_grip = g_grip[1];
        g_arm_space.valid = g_arm_space.player_ok = true;
        g_arm_space.m = world_map(g_motion.yaw), g_arm_space.scale = 100, g_arm_space.frame = g_frames;
        climb_hands(fi, true, false, g_now, kDt);
        climb_ask(fi, MotionEvents{}, true, g_now);
        const bool on = climb_held(1);
        if (on != g_asked.hold[1].on) return -1;
        held += on ? 1 : 0;
    }
    return held;
}
static void hold(int h) {
    play(20);
    g_grip[h] = 1;
    play(10);
}
int main() {
    g_physics_on = g_settings.climbing = g_settings.hand_touch = true;
    g_settings.world_scale = 100;
    const struct {
        int type;
        const char* name;
    } off[] = {{26, "on the wall"}, {21, "hanging in the air by his hand"}, {19, "out of a swing"}, {30, "his back to the wall"}};
    for (const auto& c : off) {
        const std::string on = c.name;
        begin(c.type);
        hold(1);
        check(climb_held(1) && g_cl.taken[1] == 1, on + ": a grip at the wall holds");
        g_combat_until = g_now + 8;  // a blow or a warning
        const int n = static_cast<int>(8.5f / kDt);
        check(play(n / 2) == n / 2 && g_cl.lost[1] == 0, on + ": a blow or a warning: the hand keeps its hold");
        g_grip[0] = 1;  // hand over hand in it
        play(10);
        check(climb_held(0) && climb_held(1), on + ": ... and the other hand takes one");
        g_grip[1] = 0;
        play(5);
        check(!climb_held(1) && climb_held(0) && g_cl.let_go[1] == 1, on + ": ... each lets go as it opens");
        g_grip[1] = 1;
        check(play(n / 2) > n / 2 - 5 && g_cl.lost[0] + g_cl.lost[1] == 0, on + ": ... and takes hold again");
        check(g_said.size() == 1 && g_said[0].find("does not loosen") != std::string::npos, on + ": ... told once");
        // the game's own fight: the fist wins, as in 1.0.0
        g_said.clear();
        g_game_fight = true, g_combat_until = g_now + 8;
        play(1);
        check(!climb_held(0) && !climb_held(1) && g_cl.lost[0] == 1 && g_cl.lost[1] == 1, on + ": the game's fight: both let go");
        g_grip[0] = g_grip[1] = 0;
        play(5);
        g_grip[1] = 1;
        check(play(60) == 0 && g_cl.no_fight == 1, on + ": ... and a grip is a fist");
        check(g_said.empty(), on + ": ... and nothing is told of hands that keep it");
    }
    {   // 1.0.1 (item 86): a hand at his chin takes the mask with a wall only near it, the wall where it touches it; a full hand neither
        begin(26, 0.18f);
        hold(1);
        check(climb_held(1), "a grip near a wall holds");
        begin(26, 0.18f);
        g_mask.waits[1] = true;
        hold(1);
        check(!climb_held(1) && g_climb[1].palm_off > 0, "... not at his chin: the mask's");
        begin(26);
        hold(1);
        check(climb_held(1) && g_climb[1].palm_off == 0, "... on the wall itself: the wall's");
        g_mask.waits[1] = false;
        begin(26);
        g_hand_full[1] = true;
        hold(1);
        check(!climb_held(1), "a hand that has something holds no wall");
        g_hand_full[1] = false;
    }
    for (const int type : {13, 15, 24}) {  // on his feet, running, on a perch: as in 1.0.0
        begin(type);
        hold(1);
        check(climb_held(1), "on his feet: a grip at a wall holds");
        g_combat_until = g_now + 8;
        check(play(20) == 0 && g_cl.lost[1] == 1, "on his feet: a blow or a warning lets go of it");
        g_grip[1] = 0;
        play(5);
        g_grip[1] = 1;
        check(play(60) == 0 && g_cl.no_fight == 1, "on his feet: a grip after it is a fist");
        check(g_said.empty(), "on his feet: nothing told of hands that keep it");
        g_grip[1] = 0, g_combat_until = -10;
        play(5);
        g_grip[1] = 1;
        play(10);
        check(climb_held(1), "on his feet: once it is over a grip holds again");
    }
    {  // a fist thrown at the wall after a warning, off his feet: a fist (closed before it flies, 3 m/s, stopped at the wall)
        begin(26, 0.6f);
        g_combat_until = g_now + 8;
        play(20);
        g_grip[1] = 1;
        play(18);
        for (int i = 0; i < 13; i++) g_at[1].z -= 3 * kDt, play(1);
        check(play(60) == 0 && std::fabs(g_at[1].z - kWall) < 0.07f, "a fist thrown at the wall after a warning takes no hold");
    }
    {  // a state of the game's the port does not know (50, hurt): a moment keeps the hold, a longer one lets go, as in 1.0.0
        begin(26);
        hold(1);
        g_combat_until = g_now + 8, g_type = 50;
        check(play(15) == 15, "hurt for 0.2 s: the hand keeps its hold");
        g_type = 26;
        check(play(30) == 30, "... and after it");
        g_type = 50;
        play(30);
        check(!climb_held(1) && g_cl.dropped_state == 1, "hurt for 0.4 s: it lets go, as ever");
    }
    {  // climb_ask: a snap turn told for kClimbTurned, a smooth one never
        begin(26);
        hold(1);
        play(40);
        check(!g_asked.turned, "no turn: none told");
        for (int i = 0; i < 400; i++) {
            g_motion.yaw = quest::wrap_angle(g_motion.yaw + 2.4f * 2.5f / 30 * 0.999f), play(1);
            if (g_asked.turned) break;
        }
        check(!g_asked.turned, "the fastest smooth turn (round and round): none told");
        for (const float deg : {15.0f, 45.0f, -45.0f, 90.0f}) {
            g_motion.yaw = quest::wrap_angle(g_motion.yaw + deg / 57.29578f);
            play(1);
            const bool at_once = g_asked.turned;
            play(static_cast<int>(0.25f / kDt));
            const bool then = g_asked.turned;
            play(static_cast<int>(0.1f / kDt));
            check(at_once && then && !g_asked.turned && climb_held(1), "a snap turn: told at once and for 0.3 s, the hold kept");
        }
    }
    std::printf("climb_glue_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
