// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (review98; the owner, asked three times: "in combat, tapping the trigger does the web shot, and holding it does the
// normal swinging web / web to pull enemies / yank"): a pull of a trigger in a fight from the controller to what comes of it, through the
// REAL code in the frame's REAL order: people_play.inl, then fight_long_asks / engage_asks (cut out of tasm2vr.cpp), claims_trigger, motion.cpp
// with configure_motion's own settings, then the game's step (the room's map is made in it, as arm_targets does), people_hold.cpp and
// enemy_hurt.cpp on the stand-in game. Build and run: python -I tools/test_fight_trigger.py
#define main people_hold_main
#include "people_hold_game_test.cpp"
#undef main
#include "core/mat.h"
#include "vr/powers_mix.h"
#include "vr/body_state.h"
#include "vr/characters.h"
#include "vr/claims.h"
#include "vr/engage.h"
#include "vr/motion.h"
#include "vr/overlay.h"
#include "vr/people_blood.h"
#include "vr/settings.h"
#include "vr/web_hold.h"
#include "vr/web_sound.h"
#include "vr/web_strand.h"
#include "vr/web_taps.h"
#include "vr/ability.h"
#include "vr/no_webs.h"
#include "vr/spidey_sense.h"

namespace tvr {
using quest::Pose;
using quest::Quat;
namespace glx {
struct Camera {
    bool valid = false;
    Mat4 projection, view;
    bool transposed = false;
    float forward = -1;
    long frame = -1;
};
void set_bites(const bites::Drawn*, int, float) {}
int take_bitten_draws() { return 0; }
int bite_programs() { return 4; }
}  // namespace glx
Settings g_settings;
int g_up_axis = 2;
float g_up_sign = 1, g_proj_y = 1, g_anchor_yaw = 0;
bool g_up_known = true, g_projy_known = true, g_first_person = true, g_opts_shown = false, g_at_game_cam = false, g_physics_on = true;
Vec3 g_anchor_pos;
long g_frames = 0;
static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 cross(const Vec3& a, const Vec3& b) { return people_motion::cross(a, b); }
static Vec3 normalize(const Vec3& a) { const float l = quest::length(a); return l > 1e-6f ? a * (1 / l) : Vec3{0, 0, 0}; }
#include "glue_cut.h"
static chars::Character s_who;
namespace chars { const Character* now() { return &s_who; } }
bool player_health(float& h, std::uint32_t& o) { return h = 100, o = 1, true; }
bool engine_camera_play_held() { return false; }
static bool s_fight = true, s_may_leave = true, s_engage = false;
bool player_fighting() { return s_fight; }
bool hud_engage_prompt() { return s_engage; }
struct CombatLeave { bool may = false; };
CombatLeave combat_leave_state() { return CombatLeave{s_may_leave}; }
int near_enemies(float (*pts)[3], int most) {  // game_events.cpp's: his live enemies' places, a metre up
    int n = 0;
    for (auto& [id, o] : g.by) {
        if (o == g.player || u8(o + 0x5d) == 0 || u8(o + 0x280) != 0 || n >= most) continue;
        for (std::uint32_t k = 0; k < 3; k++) pts[n][k] = f32(o + 0x20 + 4 * k);
        pts[n++][2] += 100;
    }
    return n;
}
bool player_position(float out[3]) {
    for (std::uint32_t k = 0; k < 3; k++) out[k] = f32(g.player + 0x20 + 4 * k);
    return true;
}
// web_probe_step's rays: asked before the step, answered in it (a wall all round, 30 m off, 40 m high)
static struct { bool on = false, there = false; float from[3], way[3], up[3], feet, sc, heard[3]; long id = 0; } s_probe[2];
static bool s_wall = true;
void web_probe_ask(int h, bool on, const float from[3], const float way[3], const float up[3], float feet, float sc) {
    auto& q = s_probe[h];
    q.on = on, q.feet = feet, q.sc = sc;
    if (on) for (int i = 0; i < 3; i++) q.from[i] = from[i], q.way[i] = way[i], q.up[i] = up[i];
}
bool web_probe_heard(int h, float way[3], bool& there, long& id) {
    std::copy(s_probe[h].heard, s_probe[h].heard + 3, way);
    return there = s_probe[h].there, id = s_probe[h].id, id != 0;
}
static void probe_step() {
    for (auto& q : s_probe) {
        if (!q.on) continue;
        q.on = false, q.id++;
        std::copy(q.way, q.way + 3, q.heard);
        const float flat = std::hypot(q.way[0], q.way[1]), far = 30.0f / std::max(1e-3f, flat), rise = (q.from[2] / q.sc) + q.way[2] * far;
        q.there = s_wall && rise < 40 && web_hold::holds(far, rise - q.feet / q.sc);
    }
}
int g_body_state = 0;
bool behind_hip(const quest::FrameInfo&, int) { return false; }
struct { float palm_off = -1; } g_climb[2];
bool g_phone_held = false, g_phone_linger = false;
int g_phone_hand = 0;
static bool climb_held(int) { return false; }
struct { struct { bool on = false; bool live() const { return on; } } rope; } g_phys[2];
struct { bool on = false, near_it = false; } g_take[2];
struct { bool hand_busy(int) const { return false; } } g_mask;
bool g_hand_full[2] = {false, false}, g_pistol_in[2] = {false, false}, g_mix_has[2] = {false, false}, g_glider_has = false;
claims::Claims g_claims;
float g_people_near[2] = {1e9f, 1e9f};
bool g_glider_rides = false, g_webless = false;  // (item 101)
bool g_grapple = false;  // (item 104)
bool bombs_by_trigger() { return false; }
bool g_people_bite[2] = {false, false};
enum Feel { kFeelCombat, kFeelSwing, kFeelTouch };
struct Floor { float amp = 0; Feel kind = kFeelTouch; } g_floor[2][6];
void clip(int, double, float, float, float, Feel = kFeelCombat) {}
bool game_sound(const char*) { return true; }
bool port_sound(JNIEnv*, const char*, float) { return true; }
bool port_sound_at(JNIEnv*, const char*, float, const float*, float = 0) { return true; }
struct { bool none = false; void hint(const char*, const char*, double, bool = true) {} void no_webs(bool on) { none = on; } } g_menu;
bool g_glider_here = false;
struct SpideyHow { SenseButtons buttons; };  // (spidey_sense.cpp's: what ability_frame reads of it)
bool speed_on() { return false; }
unsigned g_claims_here = claims::kPlay;
static bool s_none_told = false;  // (game_events.cpp's set_no_webs: what the game is told)
struct NoWebsTold { long became[no_webs::kBecame] = {}; long wrong = 0, shot = 0; };
void set_no_webs(bool on) { s_none_told = on; }
void set_webs_unseen(bool) {}  // (item 104)
bool g_cape_fist[2] = {false, false};
long g_lent_shot = 0;
NoWebsTold take_no_webs() { return {}; }
bool g_frame_hands_valid = true;
HandInput g_frame_hand[2];
void glove_frame(const Pose& p, bool, Vec3& wrist, Vec3& fingers, Vec3& back) { wrist = p.position, fingers = Vec3{0, 0, -1}, back = Vec3{0, 1, 0}; }
Vec3 web_shooter(const Vec3& wrist, const Vec3& fingers, const Vec3& back) { return wrist + fingers * 0.015f - back * 0.028f; }
Motion g_motion;
WorldFromRoom room_before_step(const quest::FrameInfo& fi, const glx::Camera& cam);
static int s_dazed = 0;       // (item 99) an id: he lies dazed near him, known after the game's step (fight_play.inl, tests/fight_play_test.cpp)
static bool s_wrap = false;
bool fight_wrap_offered(int) { return s_wrap; }
#include TVR_PEOPLE_INL  // (vr/people_play.inl)
#include "trigger_cut.h"  // configure_motion, world_of, engage_asks, fight_long_asks, claims_trigger
void grapple_who(const chars::Character*, double) {}  // (vr/grapple_play.inl)
#include "vr/ability_play_inl.h"   // (item 103: who has no webs)
#include "vr/no_webs_play_inl.h"
}  // namespace tvr

using namespace tvr;

// The headset's frame round the stand-in game, in the order tasm2vr.cpp has it
struct Port {
    quest::FrameInfo fi;
    Vec3 hand[2] = {{-0.25f, 1.3f, -0.35f}, {0.25f, 1.3f, -0.35f}};
    float yaw[2] = {0, 0}, pitch[2] = {0, 0};
    // counted, by hand
    int blows[2] = {}, shots[2] = {}, xs = 0, bs = 0;
    bool x_was = false, b_was = false;
    quest::FrameInfo fi_play;
    int taps[2] = {}, longs[2] = {}, now_longs[2] = {}, engaged = 0, foes = -9, lines = 0;
    double falls = 1e9;  // s a swing's web lives (one that finds nothing falls)
    double rope_at = 0, at = 0, tap_at = -1, long_at = -1, took_at = -1, line_at = -1;  // s after `mark()`
    MotionEvents ev;
    PadOut out;
    Port() {
        g_people = PeopleGlue{}, g_motion = Motion{}, g_settings = Settings{}, g_settings.world_scale = 100;
        s_dazed = 0, s_wrap = false;
        s_who = chars::Character{}, s_fight = s_may_leave = s_wall = true, s_engage = false, g_body_state = 0;
        fi.views_valid = true, fi.head = Pose{Vec3{0, 1.62f, 0}, Quat{0, 0, 0, 1}};
        for (int h = 0; h < 2; h++) fi.hand_valid[h] = true, g_hand_full[h] = false, s_probe[h] = {}, g_phys[h].rope.on = false;
        g_anchor_pos = Vec3{0, 1.62f, 0}, g_anchor_yaw = 0, g_arm_space = ArmSpace{};
        g_probe_seen[0] = g_probe_seen[1] = web_hold::Seen{}, g_probe_id[0] = g_probe_id[1] = 0;
        g_webless = false, g_ab = AbilityPlay{}, g_nwp = NoWebsPlay{};
    }
    void mark() { at = g_test_time, tap_at = long_at = took_at = line_at = -1; }
    static Vec3 me() { return Vec3{f32(g.player + 0x20), f32(g.player + 0x24), f32(g.player + 0x28)}; }
    static Quat look(float y, float p) { return quest::yaw_quat(y) * Quat{std::sin(p / 2), 0, 0, std::cos(p / 2)}; }
    void aim(int h, std::uint32_t o, float side = 0, float up = 0) {  // rad beside him (to the left) and over him
        const Vec3 p = at_of(o) + Vec3{0, 0, 1.2f} - me() * 0.01f, w = Vec3{p.x, p.z, -p.y} - hand[h];
        yaw[h] = std::atan2(-w.x, -w.z) + side, pitch[h] = std::atan2(w.y, std::sqrt(w.x * w.x + w.z * w.z)) + up;
    }
    void frame() {
        const double now = g_test_time;
        const float dt = 1 / 72.0f;
        g_frames++;  // (the frame's first line)
        for (int h = 0; h < 2; h++) {
            fi.hand_grip[h] = fi.hand_aim[h] = Pose{hand[h], look(yaw[h], pitch[h])};
            g_frame_hand[h].valid = true, g_frame_hand[h].grip = fi.hand_grip[h];
        }
        ability_who(now);
        glx::Camera cam;
        configure_motion();
        people_frame(nullptr, fi, cam, true, false, now, dt);
        MotionInput in;
        in.fi = &fi, in.now = now, in.dt = dt, in.play = true, in.fighting = s_fight, in.combat = s_fight;
        in.asks.tutorial = kTutNone;
        engage_asks(in, fi TRIGGER_CAM);
        fight_long_asks(in, fi TRIGGER_CAM, now);
        foes = in.foe_n;
        for (int h = 0; h < 2; h++) in.climb_hand[h] = g_hand_full[h];
        g_claims.begin();
        for (int h = 0; h < 2; h++) {
            claims::GripFacts f;  // (claims_grip's, of this frame: only who is within the hand's reach matters here)
            f.play = true, f.fight = s_fight, f.person_far = g_people_near[h], f.person = f.person_far <= claims::PickUp::kOn;
            g_claims.today(h, claims::trigger_wants(claims_trigger(in, h))), g_claims.today(h, claims::grip_wants(f));
        }
        const quest::FrameInfo* fg = &fi;
        ability_frame(in, fi_play, fg, SpideyHow{}, false, false, now);
        no_webs_frame(in, fi, now);
        out = PadOut{};
        ev = g_motion.update(in, out);
        xs += out.value[15] != 0 && !x_was, bs += out.value[16] != 0 && !b_was, x_was = out.value[15] != 0, b_was = out.value[16] != 0;
        for (int h = 0; h < 2; h++) blows[h] += ev.strike[h], shots[h] += ev.web_shot[h];
        people_heard(ev, false);
        for (int h = 0; h < 2; h++) {
            if (ev.web_tap[h]) taps[h]++, tap_at = tap_at < 0 ? now - at : tap_at;
            if (ev.web_long[h] != 0) longs[h]++, now_longs[h] += ev.web_long[h] == 1, long_at = now - at;
            if (ev.web_shot[h]) g_phys[h].rope.on = true, rope_at = now;
            if (now - rope_at > falls) g_phys[h].rope.on = false;
            if (ev.web_let_go[h]) g_phys[h].rope.on = false;
            engaged += ev.engaged[h] != 0;
        }
        // ---- the game's step: its hooks, then its draw (arm_targets makes the room's map there)
        probe_step();
        eh::step(), ph::step();
        for (auto& [id, o] : std::map<int, std::uint32_t>(g.by)) {
            if (o != g.player && u8(o + 0x147) != 0 && u32(o + 0x178) != 0 && u32(u32(o + 0x178) + 0xd4) != 0) pose(o);
        }
        ArmSpace& a = g_arm_space;
        a = ArmSpace{};
        a.m.r[0] = 1, a.m.f[1] = 1, a.m.u[2] = 1, a.scale = 100, a.frame = g_frames, a.valid = a.player_ok = true;
        a.eye[0] = me().x, a.eye[1] = me().y, a.eye[2] = me().z + 162, a.anchor_pos = g_anchor_pos, a.anchor_yaw = g_anchor_yaw;
        a.centre = relative_to_anchor(fi.head).position;
        a.player[0] = me().x, a.player[1] = me().y, a.player[2] = me().z;
        people_told(nullptr, now, dt);
        OverlayFrame ov;
        people_draw(ov, fi, cam, true, now);
        for (int h = 0; h < 2; h++) {
            lines += ov.web[h].on;
            if (ov.web[h].on && line_at < 0) line_at = now - at;
            if (ph::held_id(h) != 0 && took_at < 0) took_at = now - at;
        }
        s_wrap = s_dazed != 0;
        g_test_time += 1 / 72.0;
    }
    void run(double s, int moves = -1, Vec3 v = {0, 0, 0}, float tips = 0) {  // hand `moves` goes with v m/s and tips up `tips` rad/s
        for (int n = static_cast<int>(s * 72 + 0.5); n > 0; n--) {
            if (moves >= 0) hand[moves] = hand[moves] + v * (1 / 72.0f), pitch[moves] += tips / 72.0f;
            frame();
        }
    }
    float& trig(int h) { return h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger; }
};
constexpr float kDeg = 0.01745329f;
static const char* kHand[2] = {"left", "right"};

static void the_map() {
    std::printf("-- his enemies are known before the motion looks at a trigger\n");
    fresh();
    enemy(100, 40, 700);
    Port p;
    p.run(0.2);
    CHECK(p.foes == 1, "in a fight with one enemy the motion is told of %d (-1: not known: then a hold past him is never a long web)", p.foes);
    s_fight = false, s_engage = true;
    p.run(0.2);
    p.yaw[1] = 60 * kDeg, p.pitch[1] = 0, p.run(0.1);
    p.trig(1) = 1, p.run(0.1);
    CHECK(p.engaged == 0 && g_engage_known == 1, "the engage sign up, the hand 60 degrees beside the only enemy: no fight begun by it (%d enemies placed, %d begun)", g_engage_known, p.engaged);
}

static void taps() {
    std::printf("-- a tap: the web shot, in its own frame, and nothing else\n");
    int bad = 0, late = 0, all = 0;
    for (int h = 0; h < 2; h++) {
        for (int ms = 30; ms <= 290; ms += 20) {
            for (const float side : {0.0f, 15.0f, -25.0f, 50.0f, -120.0f}) {
                for (const bool flick : {false, true}) {  // (he flicks his hand back as he shoots)
                    fresh();
                    const std::uint32_t e = enemy(100, 40, 700);
                    Port p;
                    p.aim(h, e, side * kDeg), p.run(0.8);
                    p.mark(), p.trig(h) = 1;
                    p.run(ms * 0.001, flick ? h : -1, {0, 0.5f, 2.6f}, 2.0f);
                    p.trig(h) = 0, p.run(0.5);
                    all++;
                    const bool ok = p.taps[h] == 1 && p.taps[1 - h] == 0 && ph::holding() == 0 && p.took_at < 0 && at_of(e).y > 6.9f && !g_motion.web_out(h);
                    bad += !ok;
                    late += p.now_longs[h] == 0 && p.tap_at > 0.001;
                    if (!ok && bad < 6) std::printf("   %s, %d ms, %.0f degrees beside him, flick %d: %d taps, %d long webs, held %d\n", kHand[h], ms, static_cast<double>(side), flick, p.taps[h], p.longs[h], ph::holding());
                }
            }
        }
    }
    CHECK(bad == 0 && late == 0, "%d taps of 30 to 290 ms, at him and beside him, the hand still or flicked back: %d were not one web shot alone, %d late", all, bad, late);
}

static void swings() {
    std::printf("-- held past his enemies, a building there: the long web of a swing\n");
    for (int h = 0; h < 2; h++) {
        for (const bool clear : {true, false}) {
            fresh();
            const std::uint32_t e = enemy(100, 40, 700);
            Port p;
            p.aim(h, e, 0, (clear ? 50 : 34) * kDeg), p.run(0.8);
            p.mark(), p.trig(h) = 1, p.run(1.0);
            std::printf("   the %s hand %s: web shot after %.3f s, long web after %.3f s\n", kHand[h], clear ? "50 degrees over them (clear)" : "34 degrees over them", p.tap_at, p.long_at);
            CHECK(p.longs[h] == 1 && g_motion.web_out(h), "the long web comes and stays (%d)", p.longs[h]);
            CHECK(clear ? p.long_at < 0.001 && p.taps[h] == 0 : p.taps[h] == 1 && p.tap_at < 0.001 && p.long_at > 0.29 && p.long_at < 0.33, "in the frame of the pull / 0.30 s after it: %.3f", p.long_at);
            CHECK(ph::holding() == 0, "nobody on it");
            p.trig(h) = 0, p.run(0.2);
            CHECK(!g_motion.web_out(h) && p.taps[h] == (clear ? 0 : 1), "let go: gone, no shot after it");
        }
        // (nothing there to hold: a tap stays a tap, a hold makes no web into the sky)
        fresh();
        const std::uint32_t e = enemy(100, 40, 700);
        Port p;
        s_wall = false;
        p.aim(h, e, 0, 50 * kDeg), p.run(0.8);
        p.trig(h) = 1, p.run(1.0);
        CHECK(p.longs[h] == 0 && p.taps[h] == 1, "no building on its line: a web shot, no long web");
    }
}

// Held at an enemy and pulled: he comes. `begins`: s after the pull of the trigger; `side`: how far beside him the hand points; `tips`: rad/s
// the wrist turns up as the arm comes back.
static bool yank(int h, double begins, float side, float up, float tips, float mps, bool say, int more = 0) {
    fresh();
    const std::uint32_t e = enemy(100, 40, 700);
    for (int i = 0; i < more; i++) enemy(100, 40.0f + 420.0f * static_cast<float>(i % 2 ? i : -i - 1), 760);
    Port p;
    p.aim(h, e, side * kDeg, up * kDeg), p.run(0.8);
    p.mark(), p.trig(h) = 1, p.run(begins);
    const double takes = 0.35 / mps;
    p.run(takes, h, {0, 0.15f * mps, 0.98f * mps}, tips);
    p.run(std::max(0.0, 0.45 - begins - takes));
    const bool took = ph::held_id(h) == g.id(e);
    p.run(0.5);
    const bool ok = took && at_of(e).y < 5.5f && p.taps[h] == 1 && p.longs[h] == 0;
    if (say || !ok) {
        std::printf("   the %s hand, %.0f / %.0f degrees off him, pulled back from %.3f s on at %.1f m/s%s: web shot at %.3f s, he is on the web at %.3f s, now %.1f m off%s\n", kHand[h], static_cast<double>(side),
                    static_cast<double>(up), begins, static_cast<double>(mps), tips > 0 ? ", the wrist tipping up" : "", p.tap_at, p.took_at, static_cast<double>(at_of(e).y), ok ? "" : p.longs[h] ? ": A LONG WEB INSTEAD" : ": NOT PULLED");
    }
    p.trig(h) = 0, p.run(0.3);
    return ok && ph::held_id(h) == 0;
}
static void yanks() {
    std::printf("-- held at an enemy and pulled back: he comes\n");
    int bad = 0;
    for (int h = 0; h < 2; h++) bad += !yank(h, 0.5, 0, 0, 0, 3.0f, true);
    CHECK(bad == 0, "held half a second, then pulled");
    bad = 0;
    for (int h = 0; h < 2; h++) for (const double b : {0.0, 0.05, 0.10, 0.15, 0.20, 0.25, 0.30}) for (const float tips : {0.0f, 6.0f}) bad += !yank(h, b, 0, 0, tips, 3.0f, h == 1);
    CHECK(bad == 0, "shot and pulled in one go, the trigger still held: %d of 28 did not bring him", bad);
    bad = 0;
    for (int h = 0; h < 2; h++) for (const float side : {8.0f, -12.0f, 18.0f, -25.0f, 32.0f}) for (const float up : {0.0f, 10.0f}) bad += !yank(h, 0.45, side, up, 0, 3.0f, h == 1);
    CHECK(bad == 0, "pointing beside him, as far as a web shot still finds him: %d of 20 did not bring him", bad);
    bad = 0;
    for (int h = 0; h < 2; h++) for (const double b : {0.1, 0.45}) bad += !yank(h, b, 6, 0, 3, 2.6f, false, 3);
    CHECK(bad == 0, "with three more beside him it is the one he points at: %d of 4 were not", bad);
    {  // held, not pulled: he sees it: the web stays on that enemy from his wrist; let go it is gone, the enemy the game's as before
        fresh();
        const std::uint32_t e = enemy(100, 40, 700);
        Port p;
        p.aim(1, e), p.run(0.8), p.mark(), p.trig(1) = 1, p.run(1.0);
        const int lines = p.lines;
        std::printf("   held, not pulled: his web is seen on him after %.3f s\n", p.line_at);
        CHECK(p.line_at > 0.28 && p.line_at < 0.40 && lines > 30, "held: his web is seen on him (%d frames from %.3f s on)", lines, p.line_at);
        CHECK(ph::holding() == 0 && u8(e + 0x147) == 1, "... and he goes on fighting until it is pulled");
        p.trig(1) = 0, p.run(0.6);
        const int gone = p.lines;
        p.run(0.4);
        CHECK(p.lines == gone && u8(e + 0x147) == 1 && at_of(e).y > 6.9f, "let go: no line left, he never moved");
    }
    for (const float up : {50.0f, 34.0f, 30.0f}) {  // a long web's yank is the swing's, not an enemy's who stands near its line (at once, and held; and one that fell)
        fresh();
        const std::uint32_t e = enemy(100, 40, 700);
        Port p;
        if (up == 30.0f) p.falls = 0.08;  // (low enough that a person's web would look there too: people_play.h kUpMost)
        p.aim(1, e, 0, up * kDeg), p.run(0.8), p.trig(1) = 1, p.run(0.4), p.run(0.12, 1, {0, 0.4f, 3.0f}), p.run(0.3);
        CHECK(ph::holding() == 0 && at_of(e).y > 6.9f && p.longs[1] == 1 && p.lines == 0, "%.0f degrees over him: a swing's web pulled brings no enemy (held %d, %.1f m, %d long webs)", static_cast<double>(up), ph::holding(), static_cast<double>(at_of(e).y), p.longs[1]);
    }
}

// Item 99: while a dazed one can be wrapped the held trigger is his wrap (claims.h kHeldWrap over kHeldPerson): the shot goes out as ever, the
// one he points at stays the game's, whatever the hand does then; with nobody dazed the same movement brings him.
static void wraps() {
    std::printf("-- held while one lies dazed: the game's wrap, no web on another\n");
    for (int h = 0; h < 2; h++) {
        for (const bool dazed : {false, true}) {
            for (const double begins : {0.10, 0.50}) {
                fresh();
                const std::uint32_t e = enemy(100, 40, 700);
                Port p;
                s_dazed = dazed ? 99 : 0;
                p.aim(h, e), p.run(0.8), p.mark(), p.trig(h) = 1, p.run(begins);
                p.run(0.12, h, {0, 0.4f, 3.0f}), p.run(0.6);
                CHECK(p.taps[h] == 1 && p.longs[h] == 0, "one web shot (%d)", p.taps[h]);
                CHECK(dazed ? ph::holding() == 0 && p.lines == 0 && at_of(e).y > 6.9f : ph::held_id(h) == g.id(e), "the %s hand pulls after %.2f s, %s: held %d, %.1f m off", kHand[h], begins, dazed ? "one lies dazed: nobody comes" : "nobody dazed: he comes",
                      ph::holding(), static_cast<double>(at_of(e).y));
                p.trig(h) = 0, p.run(0.3);
            }
        }
    }
}

// The hand itself (who has the power to pick people up: Venom), at an enemy at arm's length, goes on beside the web's hold: the grip alone takes him, and right after a tap too. With the
// trigger still down it does not (claims.h PickUp: the trigger is the web's), as before.
static void grabs() {
    std::printf("-- the grip closed on an enemy at arm's length\n");
    enum How { kAlone, kAfterTap, kTriggerDown };
    for (int h = 0; h < 2; h++) {
        for (const How how : {kAlone, kAfterTap, kTriggerDown}) {
            fresh();
            const std::uint32_t e = enemy(100, h ? 25.0f : -25.0f, 60);
            enemy(100, h ? 25.0f : -25.0f, 500);  // (another behind him, on the hand's line: the web's)
            Port p;
            s_who.powers = {"throw"}, g_settings.people_pick = true;
            p.run(0.4);
            const Vec3 him = at_of(e) - Port::me() * 0.01f;
            p.hand[h] = Vec3{him.x, 1.25f, -him.y + 0.12f};
            p.run(0.4);
            const float near = g_people_near[h];
            if (how != kAlone) p.trig(h) = 1, p.run(0.10);
            const float still = g_people_near[h];
            if (how == kAfterTap) p.trig(h) = 0, p.run(0.05);
            (h == 0 ? p.fi.controls.left_grip : p.fi.controls.right_grip) = 1, p.run(0.12);
            const bool has = ph::held_id(h) == g.id(e) && ph::view(h).how == ph::kHand;
            CHECK(near < 0.12f && still < 0.12f, "the %s hand is at him (%.2f m), with the trigger down too (%.2f m)", kHand[h], static_cast<double>(near), static_cast<double>(still));
            CHECK(has == (how != kTriggerDown), "the %s hand, %s: in the hand %d", kHand[h], how == kAlone ? "the grip alone" : how == kAfterTap ? "the grip after a tap" : "the grip, the trigger down", has);
        }
    }
}

// Item 103: one who has no webs, the same pulls: a blow in its own frame, never a web of any kind; held on with somebody in its reach: that hand has him.
static void webless() {
    std::printf("-- without webs\n");
    int bad = 0, late = 0, all = 0;
    for (int h = 0; h < 2; h++) {
        for (int ms = 30; ms <= 1230; ms += 100) {
            for (const float side : {0.0f, 25.0f, -120.0f}) {
                fresh();
                const std::uint32_t e = enemy(100, 40, 700);
                Port p;
                s_who.webs = false;
                p.aim(h, e, side * kDeg), p.run(0.8);
                p.mark(), p.trig(h) = 1, p.run(ms * 0.001), p.trig(h) = 0, p.run(0.5);
                all++;
                const bool ok = p.blows[h] == 1 && p.blows[1 - h] == 0 && p.xs == 1 && p.bs == 0 && p.taps[0] + p.taps[1] + p.longs[0] + p.longs[1] + p.shots[0] + p.shots[1] == 0 && p.lines == 0 && ph::holding() == 0 && !g_motion.web_out(h) && s_none_told && g_menu.none;
                bad += !ok;
                if (!ok && bad < 6) std::printf("   %s, %d ms, %.0f degrees beside him: %d blows, X %d, B %d, %d taps, %d long webs, %d shots, %d lines, held %d\n", kHand[h], ms, static_cast<double>(side), p.blows[h], p.xs, p.bs, p.taps[h], p.longs[h], p.shots[h], p.lines, ph::holding());
            }
        }
    }
    CHECK(bad == 0 && late == 0, "%d pulls of 30 ms to 1.2 s, at him and beside him: %d were not one blow alone", all, bad);
    for (int h = 0; h < 2; h++) {  // at arm's length, kept down: his hand has him; let go: thrown or let go of
        for (const bool grip : {false, true}) {
            fresh();
            const std::uint32_t e = enemy(100, h ? 25.0f : -25.0f, 60);
            Port p;
            s_who.webs = false;
            p.run(0.4);
            const Vec3 him = at_of(e) - Port::me() * 0.01f;
            p.hand[h] = Vec3{him.x, 1.25f, -him.y + 0.12f}, p.run(0.4);
            (grip ? (h == 0 ? p.fi.controls.left_grip : p.fi.controls.right_grip) : p.trig(h)) = 1;
            p.run(0.15);
            const bool soon = ph::held_id(h) == g.id(e);
            p.run(0.6);
            const bool has = ph::held_id(h) == g.id(e) && ph::view(h).how == ph::kHand;
            CHECK(has && soon == grip && p.taps[h] + p.longs[h] + p.shots[h] + p.lines == 0, "the %s hand at him, the %s kept down: in the hand %d (after 0.15 s %d)", kHand[h], grip ? "grip" : "trigger", has, soon);
            (grip ? (h == 0 ? p.fi.controls.left_grip : p.fi.controls.right_grip) : p.trig(h)) = 0;
            p.run(0.4);
            CHECK(ph::held_id(h) == 0, "... and let go of (%d)", ph::held_id(h));
        }
    }
    {  // a dazed one: no wrap; outside a fight: nothing; the option gives them back, live, in the middle of the fight
        fresh();
        const std::uint32_t e = enemy(100, 40, 300);
        Port p;
        s_who.webs = false, s_dazed = 100;
        p.aim(1, e), p.run(0.5), p.trig(1) = 1, p.run(1.0);
        CHECK(p.bs == 0 && p.blows[1] == 1, "one who lies dazed, the trigger held: no wrap (B %d), a blow (%d)", p.bs, p.blows[1]);
        p.trig(1) = 0, s_dazed = 0, p.run(0.3), g_settings.webs_for_all = true, p.run(0.1), p.trig(1) = 1, p.run(0.1), p.trig(1) = 0, p.run(0.2);
        CHECK(p.taps[1] == 1 && !s_none_told && !g_menu.none, "Webs for those without, On in the middle of the fight: the next tap is a web (%d)", p.taps[1]);
        g_settings.webs_for_all = false, s_fight = false, p.run(1.0);
        const int blows = p.blows[0] + p.blows[1], shots = p.shots[0] + p.shots[1];
        p.pitch[1] = 0.9f, p.trig(1) = 1, p.run(0.5), p.trig(1) = 0, p.run(0.3);
        CHECK(p.blows[0] + p.blows[1] == blows && p.shots[0] + p.shots[1] == shots && !g_motion.web_out(1), "out of a fight that trigger is nothing: no web, no blow (%d, %d)", p.blows[1] - blows, p.shots[1] - shots);
        // ... and nothing waits for a web on people: the frame has it off and says so, and his pull is no web that missed (rule 88)
        const long missed = g_people.play.near_misses;
        p.pitch[1] = 0, p.aim(1, e, 14 * kDeg), p.run(0.3), p.trig(1) = 1, p.run(0.1), p.trig(1) = 0, p.run(0.3);
        CHECK(!g_people.in.yank_on && g_people.play.near_misses == missed && g_people.set_was.find("runs: the web NO") != std::string::npos,
              "no web on people for him: on %d, webs told as missed %ld; %s", g_people.in.yank_on, g_people.play.near_misses - missed, g_people.set_was.c_str());
        s_who.webs = true, p.run(1.2);
        CHECK(g_people.in.yank_on && g_people.set_was.find("runs: the web yes") != std::string::npos, "one with webs has them at once: on %d; %s", g_people.in.yank_on, g_people.set_was.c_str());
    }
}

int main() {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    the_map();
    taps();
    swings();
    yanks();
    wraps();
    grabs();
    webless();
    std::printf("fight_trigger_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
