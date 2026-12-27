// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (rev_move, item 59): the real text of phys_web_hands (tasm2vr.cpp), cut out by tools/test_move_glue.py and run with
// stand-ins for what it calls: one hand yanks its own web while the other controller is asleep or lost: the same zip.
// And phys_webs_frame's lines that give the swing its stick and his hands (GLUE_FRAME), with the real map of the room and the
// real flip (GLUE_MAP), on into the real swing_step: a snap turn, a recentre and a flip on a web are no pull of his arm.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <random>
#include <string>
#include <vector>

#include "vr/body_state.h"
#include "vr/motion.h"
#include "vr/overlay.h"
#include "vr/settings.h"
#include "vr/swing_drive.h"
#include "vr/swing_physics.h"
#include "vr/web_climb.h"
#include "vr/web_lift.h"
#include "vr/web_line_life.h"
#include "vr/web_sound.h"
#include "vr/web_strand.h"
#include "vr/web_swing.h"

namespace tvr {
using quest::Pose;
using quest::Quat;
using quest::Vec3;
static std::vector<float> g_notes;  // everything the function did, in order
static void note(std::initializer_list<double> l) {
    for (double v : l) g_notes.push_back(static_cast<float>(v));
}
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 normalize(const Vec3& a) {
    const float l = quest::length(a);
    return l > 1e-6f ? a * (1.0f / l) : Vec3{0, 0, 0};
}
#define TVR_LOG_LIMITED(...) ((void)0)
#define LOGI(...) ((void)0)
#include GLUE_STATE
enum Feel { kFeelCombat, kFeelSwing, kFeelTouch, kFeelMenu, kFeelSound };
Settings g_settings;
enum { kPhoneNone = 0, kPhoneUi = 1 };
int g_phone_state = kPhoneNone;  // 1.0.1 (item 89f; the phone away here: its stick is phone_moves_test's)
struct { bool pages() const { return true; } bool legs() const { return false; } } g_phone_stick;
int g_up_axis = 1;
float g_up_sign = 1;
bool g_up_known = true;
Move g_body_state = kMoveSwinging;
bool g_climb_has = false, g_phone_held = false, g_first_person = true;
bool g_hand_full[2] = {false, false};  // 1.0.1 (item 86)
int g_phone_hand = 0;
HandInput g_frame_hand[2];
bool g_frame_hands_valid = true;
struct {
    bool web_taken = false;
} g_teach;
struct {
    void hint(const char*, const char*, double) {}
} g_menu;
static DriveState g_state;
static bool g_held[2] = {false, false};
static WorldFromRoom g_w;
DriveState swing_drive_state() { return g_state; }
WorldFromRoom overlay_world() { return g_w; }
bool climb_held(int h) { return g_held[h]; }
void clip(int h, double, float a, float b, float c, Feel k = kFeelCombat) { note({1, double(h), a, b, c, double(k)}); }
bool game_sound(const char*) {
    note({2});
    return true;
}
bool look_zip(const quest::FrameInfo&, const WorldFromRoom&, float y, double, const bool*) {
    note({3, y});
    return false;
}
void phys_look_zip(const quest::FrameInfo&, const WorldFromRoom&, bool*, double, float) {}
int web_lift_now() { return 0; }
bool player_position(float at[3]) {
    at[0] = at[1] = at[2] = 0;
    return true;
}
static int g_boosts = 0;
static float g_boost_size = 0;
void swing_drive_launch(const float z[3]) { note({4, z[0], z[1], z[2]}); }
void swing_drive_boost(const float z[3], bool t) {
    note({5, z[0], z[1], z[2], double(t)});
    g_boosts++;
    g_boost_size = std::max(g_boost_size, std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]));
}
void swing_drive_zip(const float z[3]) { note({6, z[0], z[1], z[2]}); }
// ... what phys_webs_pulled calls besides
static DriveAsk g_asked;
void swing_drive_set(const DriveAsk& a) { g_asked = a; }
static bool g_anchored = false;
void set_swing_anchor(bool on, const float*) { g_anchored = on; }
bool player_fighting() { return false; }
bool in_combat(double) { return false; }
bool web_heard(const char* e) { return game_sound(e); }  // (1.0.3: the port's own playing; here: whether it was asked)
void web_sound_zip(double, bool, bool) {}
bool game_sounds_work() { return false; }
bool g_at_game_cam = false;
struct { bool out[2]; bool web_out(int h) const { return out[h]; } } g_motion;
#include GLUE_CODE
long g_frames = 0;
float g_yaw_sign = 1;
#include GLUE_MAP
void frame_lines(const quest::FrameInfo& fi, const MotionEvents& mev, const WorldFromRoom& w) {
    if (w.valid) {
#include GLUE_FRAME
    }
}
#include GLUE_GEST
void count_lean(const MotionEvents& mev, double now) {
#include GLUE_LEAN
}
}  // namespace tvr

using namespace tvr;
static int g_failed = 0, g_checks = 0;
static void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s\n", what);
}
// One pull straight back along hand `h`'s web (3.5 cm a frame at 4 m/s, a quarter second after the catch); `lost` the hand
// whose controller is not seen from frame `from` on (-1: none). The zip's size (m/s), 0 for none.
static float pull(int h, int lost, int from) {
    static double now = 10;
    now += 5;
    for (int k = 0; k < 2; k++) g_phys[k] = PhysWeb{}, g_take[k] = WebTake{}, g_yank[k] = Yank{}, g_yank_before[k] = YankBefore{};
    for (int k = 0; k < 2; k++) g_zip_fresh_at[k] = -10, g_zip_grow[k].stop();
    g_boosts = 0, g_boost_size = 0;
    g_physics_on = g_w.valid = true;
    g_w.scale = 100;
    for (int i = 0; i < 9; i++) g_w.lin[i] = i % 4 == 0 ? 100.0f : 0.0f;
    g_state.riding = true, g_state.height = 20, g_state.v[2] = -20;
    quest::FrameInfo fi;
    fi.views_valid = true, fi.head.position = Vec3{0, 1.6f, 0};
    Vec3 at[2] = {{-0.25f, 1.5f, -0.6f}, {0.25f, 1.5f, -0.6f}};
    PhysWeb& w = g_phys[h];
    w.rope.shoot(at[h], Vec3{0, 12, -20}, 0, now);
    w.rope.target = 23, w.rope.decided = w.rope.holds = w.rope.surface = w.placed = true;
    w.rope.state = RopeState::kSwinging, w.rope.held_at = now;
    const Vec3 e = w.rope.end();
    w.end_w[0] = 100 * e.x, w.end_w[1] = 100 * e.y, w.end_w[2] = 100 * e.z;
    (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) = 1;
    const float dt = 1.0f / 72.0f;
    for (int i = 0; i < 60; i++, now += dt) {
        if (i >= 20 && i < 28) at[h] = at[h] - normalize(w.rope.end() - at[h]) * (4.0f * dt);
        for (int k = 0; k < 2; k++) {
            g_frame_hand[k].valid = !(k == lost && i >= from);
            g_frame_hand[k].grip.position = g_frame_hand[k].valid ? at[k] : Vec3{0, 0, 0};
            fi.hand_valid[k] = g_frame_hand[k].valid, fi.hand_grip[k] = fi.hand_aim[k] = g_frame_hand[k].grip;
        }
        phys_web_hands(fi, MotionEvents{}, true, now, dt);
    }
    return g_boosts > 0 ? g_boost_size : 0.0f;
}
// The room in the world, as overlay_world has it (the recentre's own part left at none: only the whole map counts).
static WorldFromRoom room(float yaw) {
    WorldFromRoom w;
    const WorldMap m = world_map(yaw);
    for (int i = 0; i < 3; i++) w.lin[3 * i] = 100 * m.r[i], w.lin[3 * i + 1] = 100 * m.u[i], w.lin[3 * i + 2] = -100 * m.f[i];
    w.scale = 100, w.valid = true;
    return w;
}
static float turned_most() {
    float most = 0;
    for (const DriveHold& d : g_drive.hold) for (float v : d.turned) most = std::isfinite(v) ? std::max(most, std::fabs(v)) : 1e9f;
    return most;
}
// Two seconds on one web at `hz`, his arm still but for `reach` (m, back, over four frames from the turn's own frame on):
// at frame 20 a turn at once of `snap` (rad), or a flip (kind 1..6), or from there on a smooth turn of `smooth` (rad a frame).
// `view` false: that frame without a view of his own; `unseen`: the frame that hand is not seen in (-1: none), `bad` its place
// is no number in.
struct Ride {
    float snap = 0, smooth = 0, reach = 0, hz = 72;
    int flip = 0;
    int unseen = -1, bad = -1;
    bool view = true;
};
struct Rode {
    Vec3 v, p, first, last;  // his speed and place at the end; the hand less what turned carried it (m): at the catch, at the end
    float off = 0;           // the most the drive's hand was off the plain one (its own way through the map; game units)
};
static Rode ride(const Ride& r) {
    static double now = 1000;
    now += 10;
    g_drive = DriveAsk{};
    g_flip.kind = 0, g_flip.angle = 0;
    g_frames += 10;
    g_frame_hands_valid = true, g_phone_held = false;
    g_settings.left_handed = g_settings.swing_steer = false;
    quest::FrameInfo fi;
    fi.views_valid = true, fi.head.position = Vec3{0.1f, 1.6f, 0.2f};
    SwingState s;
    s.v = Vec3{0, 26, -6};
    Rode out;
    out.p = Vec3{0, 0, 30};
    float yaw = 0.4f;
    Vec3 hand = fi.head.position + Vec3{0.28f, -0.12f, -0.45f};
    const float dt = 1.0f / r.hz;
    const int n = static_cast<int>(2 * r.hz);
    for (int i = 0; i < n; i++, g_frames++, now += dt) {
        if (i == 20) yaw += r.snap, g_flip.kind = r.flip, g_flip.start = now, g_flip.speed = 0, g_flip.axis_room = Vec3{1, 0, 0};
        if (i == 20 && r.flip >= 3) g_flip.axis_room = r.flip >= 5 ? Vec3{0, 1, 0} : Vec3{0, 0, -1};
        if (i >= 20) yaw += r.smooth;
        if (i >= 20 && i < 24) hand.z += 0.25f * r.reach;
        flip_frame(now, true);
        for (int h = 0; h < 2; h++) {
            g_frame_hand[h].valid = h == 1 && i != r.unseen;
            g_frame_hand[h].grip.position = i == r.bad ? Vec3{NAN, NAN, NAN} : hand;
        }
        const WorldFromRoom w = r.view || i != 20 ? room(yaw) : WorldFromRoom{};
        frame_lines(fi, MotionEvents{}, w);
        const DriveHold& d = g_drive.hold[1];
        if (w.valid && g_frame_hand[1].valid) {
            const Vec3 e = hand - fi.head.position;
            for (int k = 0; k < 3; k++) {
                const float plain = w.lin[3 * k] * e.x + w.lin[3 * k + 1] * e.y + w.lin[3 * k + 2] * e.z + (k == 2 ? 165.0f : 0.0f);
                out.off = std::max(out.off, std::fabs(d.hand[k] - plain));
            }
        }
        SwingIn in;  // (as swing_drive.cpp ride has it)
        in.hold[1].on = true, in.hold[1].id = 1, in.hold[1].anchor = Vec3{14, 22, 40};
        in.hold[1].hand = Vec3{d.hand[0], d.hand[1], d.hand[2]} * 0.01f;
        in.hold[1].turned = Vec3{d.turned[0], d.turned[1], d.turned[2]} * 0.01f;
        out.last = in.hold[1].hand - in.hold[1].turned;
        if (i == 0) out.first = out.last;
        swing_step(s, out.p, in, swing_tuning(true, 1, 1), dt);
        out.p = out.p + s.move * dt;
    }
    out.v = s.v;
    return out;
}
static void turns() {
    char what[160];
    g_up_axis = 2, g_up_sign = 1;  // (the game's: up is z)
    for (const float ys : {1.0f, -1.0f}) {  // (a map as the room, and one mirrored)
        g_yaw_sign = ys;
        const Rode still = ride({});
        check(still.off == 0 && turned_most() == 0, "no turn: the hand as ever, nothing beside it");
        const auto same = [&](const Ride& r, const char* name) {
            const Rode o = ride(r);
            std::snprintf(what, sizeof what, "%s on a web: no pull (his speed off by %.3f m/s, his place by %.3f m, the hand %.4f m)", name,
                          quest::length(o.v - still.v), quest::length(o.p - still.p), quest::length(o.last - o.first));
            check(quest::length(o.v - still.v) < 0.01f && quest::length(o.p - still.p) < 0.01f &&
                  quest::length(o.last - o.first) < 1e-4f, what);
            check(o.off == 0, "... and his hand is told where it is");
        };
        for (const float deg : {15.0f, 30.0f, 45.0f, 90.0f, 180.0f, -15.0f, -30.0f, -45.0f, -90.0f}) {
            Ride r;
            r.snap = deg / 57.29578f;
            std::snprintf(what, sizeof what, "a %.0f degree snap turn", deg);
            same(r, std::string(what).c_str());
        }
        for (int kind = 1; kind <= 6; kind++) {
            Ride r;
            r.flip = kind;
            std::snprintf(what, sizeof what, "a flip (kind %d)", kind);
            same(r, std::string(what).c_str());
        }
        // his arm pulls in the very frames of the turn: that part stays his, along the room as it lies after it
        Ride pull;
        pull.reach = 0.3f, pull.snap = 90 / 57.29578f;
        const Rode o = ride(pull);
        const WorldFromRoom w = room(0.4f + pull.snap);
        const Vec3 way = Vec3{w.lin[2], w.lin[5], w.lin[8]} * (0.01f * 0.3f);
        check(quest::length(o.last - o.first - way) < 1e-4f, "an arm's pull in the frames of a snap turn stays his arm's");
        check(quest::length(o.p - still.p) > 0.05f, "... and moves him");
        // smooth turning, the fastest there is (2.4 rad/s x 2.5, a frame 1/30 s at most) and slower: as ever, to the bit
        for (const float hz : {30.0f, 72.0f, 120.0f}) {
            for (const float dir : {1.0f, -1.0f}) {
                Ride r;
                r.hz = hz, r.smooth = dir * 2.4f * 2.5f / hz;
                const Rode t = ride(r);
                std::snprintf(what, sizeof what, "the fastest smooth turn at %.0f Hz: as ever, nothing beside the hand", hz);
                check(t.off == 0 && turned_most() == 0, what);
            }
        }
        // no view of his own, or the hand not seen, in the frame of the turn: nothing is guessed
        Ride r;
        r.snap = 90 / 57.29578f, r.view = false;
        ride(r);
        check(turned_most() == 0, "a turn while the view was not his: nothing beside the hand");
        r.view = true;
        for (const int at : {20, 19}) {
            r.unseen = at;
            ride(r);
            check(turned_most() == 0, "a turn while the hand was not seen, or as it is seen again: nothing beside it");
            r.unseen = -1, r.bad = at;
            ride(r);
            check(turned_most() < 200, "a hand whose place is no number for a frame leaves nothing of it in the next ones");
            r.bad = -1;
        }
    }
}
// The stick as phys_webs_frame gives it to the swing, and the way the web hand points when it is left alone.
static void stick() {
    g_up_axis = 2, g_up_sign = 1, g_yaw_sign = 1;
    g_flip.kind = 0, g_flip.angle = 0;
    const WorldFromRoom w = room(0);  // (ahead is world +x, right is world -y)
    quest::FrameInfo fi;
    fi.hand_valid[0] = fi.hand_valid[1] = true;
    fi.controls.left_x = 0.0f, fi.controls.left_y = 1.0f, fi.controls.right_x = 1.0f, fi.controls.right_y = 0.0f;
    const auto steer = [&](bool left_handed, int phone, bool by_hand, float x, float y, const char* what) {
        g_settings.left_handed = left_handed, g_settings.swing_steer = by_hand;
        g_phone_held = phone >= 0, g_phone_hand = std::max(phone, 0);
        MotionEvents mev;
        mev.swing_hand = 1;
        frame_lines(fi, mev, w);
        const float* s = g_drive.steer;
        check(std::fabs(s[0] - x) < 1e-4f && std::fabs(s[1] - y) < 1e-4f && std::fabs(s[2]) < 1e-4f, what);
    };
    steer(false, -1, true, 1, 0, "right-handed: the left stick steers the swing");
    steer(true, -1, true, 0, -1, "left-handed: the right stick steers it");
    steer(false, 1, true, 1, 0, "right-handed, the phone in the right hand: the left stick as ever");
    steer(true, 0, true, 0, -1, "left-handed, the phone in the left hand: the right stick as ever");
    steer(false, 0, false, 0, 0, "right-handed, the phone in the left hand: its stick steers nothing");
    steer(true, 1, false, 0, 0, "left-handed, the phone in the right hand: its stick steers nothing");
    steer(false, 0, true, 0.5f, 0, "... then the web hand's own way steers, as with the stick left alone");
    fi.controls = quest::Controls{};
    steer(false, -1, true, 0.5f, 0, "the stick left alone: the way the web hand points");
    steer(false, -1, false, 0, 0, "... none with that option off");
    g_phone_held = false;
}
// The log's count of leans that were no dodge: one a lean, by its first frame's reason, none if it became a dodge after all.
static void leans() {
    static double now = 5000;
    const auto lean = [](std::initializer_list<int> frames) {  // (each frame's MotionEvents.lean_kept; 9 the dodge, 8 the 10 s line told)
        now += 2;
        for (const int f : frames) {
            if (f == 8) g_gest = GestureCount{};
            MotionEvents e;
            e.dodged = f == 9;
            e.lean_kept = f > 2 ? 0 : f;
            count_lean(e, now);
            now += 1.0 / 72;
        }
    };
    const auto is = [](long back, long blow, const char* what) {
        check(g_gest.leans_back == back && g_gest.leans_blow == blow, what);
        g_gest = GestureCount{};
    };
    lean({0, 2, 2, 2, 2, 0, 0});
    is(0, 1, "a lean with a blow: counted once");
    lean({1, 1, 2, 2});
    is(1, 0, "a lean counts by its first frame's reason");
    lean({2, 2, 0, 0, 2, 2});
    is(0, 1, "a lean with a frame or two between: one");
    lean({2, 2}), lean({2, 2}), lean({1});
    is(1, 2, "three leans: three");
    lean({2, 2, 2, 9, 0, 0});
    is(0, 0, "a lean that became a dodge after all: a dodge, no lean kept back");
    lean({1, 9});
    is(0, 0, "... the same as the body came back");
    lean({2, 2}), lean({9});
    is(0, 1, "a dodge long after a lean takes nothing back");
    lean({0, 9, 0});
    is(0, 0, "a dodge alone: none");
    lean({2, 2, 8, 9});
    is(0, 0, "a lean told in the last 10 s, its dodge in these: never less than none");
}
// 1.0.1 (rev104, item 99): the air attack with a web in each hand (his own, and one the other hand's grip took): both let go, told to
// the motion on its next frame, once; nothing bears him from that step on.
static void webs_off() {
    const double now = 5000;
    g_physics_on = true, g_body_state = kMoveSwinging;
    for (int h = 0; h < 2; h++) {
        g_take[h] = WebTake{}, g_phys[h] = PhysWeb{}, g_grip_now[h] = g_trig_now[h] = 1, g_motion.out[h] = true;
        PhysWeb& w = g_phys[h];
        g_frame_hand[h].valid = true, g_frame_hand[h].grip.position = Vec3{h ? 0.25f : -0.25f, 1.4f, -0.4f};
        w.rope.shoot(g_frame_hand[h].grip.position, Vec3{0, 12, -20}, 0, now - 2);
        w.rope.target = 23, w.rope.decided = w.rope.holds = w.rope.surface = w.placed = true;
        w.rope.state = RopeState::kSwinging, w.pulled_at = now - 1, w.swung = true;
        w.launch.begin(now - 0.1);
        const Vec3 e = w.rope.end();
        w.end_w[0] = 100 * e.x, w.end_w[1] = 100 * e.y, w.end_w[2] = 100 * e.z;
    }
    g_phys[0].by_grip = true;
    phys_webs_pulled(MotionEvents{}, true, now);
    check(g_asked.hold[0].on && g_asked.hold[1].on && g_anchored && !g_phys[0].cut && !g_phys[1].cut, "a web in each hand: both bear him");
    phys_webs_off(now + 0.01);
    phys_webs_pulled(MotionEvents{}, true, now + 0.014);
    check(!g_asked.hold[0].on && !g_asked.hold[1].on && !g_anchored, "the air attack: neither from this step on");
    check(g_phys[0].cut && g_phys[1].cut, "... the motion's next frame is told: R2 up, the triggers spent until pulled anew");
    check(!g_phys[0].rope.live() && !g_phys[1].rope.live() && !g_phys[0].by_grip && !g_phys[0].launch.on && !g_phys[1].launch.on, "... they fall from his hands");
    phys_webs_pulled(MotionEvents{}, true, now + 0.028);
    check(!g_phys[0].cut && !g_phys[1].cut, "... told once: the next web he shoots is his");
    phys_webs_off(now + 0.04);
    phys_webs_pulled(MotionEvents{}, true, now + 0.042);
    check(!g_phys[0].cut && !g_phys[1].cut, "no web in his hands: nothing to tell");
    for (int h = 0; h < 2; h++) g_phys[h] = PhysWeb{}, g_grip_now[h] = g_trig_now[h] = 0, g_motion.out[h] = false;
}
int main() {
    webs_off();
    turns();
    stick();
    leans();
    g_up_axis = 1;
    for (int h = 0; h < 2; h++) {
        const float both = pull(h, -1, 0);
        check(both > 4.0f, "a hard pull with both hands seen zips");
        check(pull(h, 1 - h, 0) == both, "the same pull with the other controller never seen: the same zip");
        check(pull(h, 1 - h, 23) == both, "... lost in the middle of the pull: the same zip");
        check(pull(h, h, 21) == 0, "the hand that pulls lost at its start: no zip");
    }
    std::printf("move_glue_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
