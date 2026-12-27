// SPDX-License-Identifier: GPL-3.0-or-later
// vr/grapple_play.inl as it is (item 104), in the people's stand-in game and room: the gun in the hand whose trigger goes down, the cable from
// its muzzle to where the web's own code has the line's end, carried with the world as he flies; let go, a menu, the other hand's hold; both
// views; its sounds and their places. tools/test_grapple_glue.py.
#include <array>

#include "people_glue_test_inl.h"  // (tests/people_glue_test.cpp, its main another name)
#include "vr/pistol.h"
#include "vr/pistol_model.h"
#include "vr/play_log.h"
#include "vr/props.h"
#include "vr/grapple_parts.h"
#include "vr/grapple_pull.h"
#include "vr/swing_drive.h"

namespace tvr {
Pose g_drawn_pose[2];
float g_drawn_fov[2][4];
claims::BodyNow g_claims_body;
bool g_pistol_near[2] = {false, false}, g_pistol_in[2] = {false, false};
struct { float yaw = 0; } g_chest;
bool g_chest_valid = false, g_physics_on = true;
struct ArmJoints { float shoulder[3] = {}, elbow[3] = {}, wrist[3] = {}; };
bool player_arm_joints(int h, ArmJoints& a) {
    player_position(a.wrist);
    a.wrist[0] += h == 0 ? -30.0f : 30.0f, a.wrist[2] += 150;
    return true;
}
int player_joint_matrices(const char* const*, int, float (*)[16], bool*, unsigned*) { return 0; }
static bool s_fist = false;
bool g_cape_fist[2] = {false, false};
struct { bool fist(int) const { return s_fist; } } g_motion;
struct { WebRope rope; } g_look_line[2];
bool g_grapple = false, g_grapple_in[2] = {false, false};
long g_lent_shot = 0;
static DriveState s_drv;
DriveState swing_drive_state() { return s_drv; }
float g_glide_feel[2] = {0, 0};

static int s_line = 0;  // (the game's own line of his right hand: 0 none, 1 flies, 2 holds)
bool engine_camera_web_line(int h, WebLine& l) { return l.state = s_line, h == 1 && s_line != 0; }
namespace glx {
static MaskLight s_light;
const MaskLight& light_tapped() { return s_light; }
namespace skin { int body_limbs(float (*)[3], float (*)[3], float*, int) { return 0; } }
}  // namespace glx
static int s_meshes = 0;
int PropsView::add(PropMesh) { return s_meshes++; }
void PropsView::reset() {}
bool PropsView::draw_eye(unsigned, int, int, const Pose&, const float*, const PropDraw*, int n, const PropLight&, const MaskDepth&) { return n > 0; }
void PropsView::draw_motion(int, int, const Pose&, const Pose*, const float*, const PropDraw*, int, const MaskDepth&) {}
#include "props_cut.h"
#include "vr/props_play.inl"
#include "vr/pistol_play.inl"
#include TVR_GRAPPLE_INL  // (vr/grapple_play.inl)
}  // namespace tvr

struct Bat : Port {
    float trig[2] = {0, 0}, from_w[3] = {}, end_w[3] = {};
    Vec3 flies{0, 0, 0};  // m/s through the world
    double shot = -1;
    Vec3 aim{0, 0.5f, -0.866f};
    Bat() {
        g_gr = GrapplePlay{}, g_props.n = 0, g_grapple_in[0] = g_grapple_in[1] = false, s_line = 0, g_physics_on = true;
        for (int h = 0; h < 2; h++) g_phys[h].rope = WebRope{}, g_phys[h].by_grip = false, g_take[h].on = false, g_look_line[h].rope = WebRope{};
        const float a = 0.5235988f;
        for (int h = 0; h < 2; h++) fi.hand_grip[h].orientation = fi.hand_aim[h].orientation = Quat{std::sin(a / 2), 0, 0, std::cos(a / 2)};
        s_who.webs = false, s_who.line = "grapple", s_heard.clear(), g_said.clear();
        f32(g.player + 0x20) = 5000, f32(g.player + 0x24) = 7000, f32(g.player + 0x28) = 3000;
    }
    WorldFromRoom w() { return g_first_person ? overlay_world() : pistol_world(fi, cam); }
    void step(int n = 1) {
        for (int i = 0; i < n; i++) {
            g_frames++;
            for (unsigned k = 0; k < 3; k++) f32(g.player + 0x20 + 4 * k) = f32(g.player + 0x20 + 4 * k) + (k == 0 ? flies.x : k == 1 ? flies.y : flies.z) * 100 / 72.0f;
            fi.controls.left_trigger = trig[0], fi.controls.right_trigger = trig[1];
            for (int h = 0; h < 2; h++) fi.hand_grip[h].position = fi.hand_aim[h].position = hand[h], g_frame_hand[h].valid = fi.hand_valid[h], g_frame_hand[h].grip = fi.hand_grip[h];
            cam = camera(me() + Vec3{0, -400, 220}, 0, -0.1f, -1, 1);
            ArmSpace& a = g_arm_space;
            a = ArmSpace{};
            a.m.r[0] = 1, a.m.f[1] = 1, a.m.u[2] = 1, a.scale = 100, a.frame = g_frames, a.valid = a.player_ok = g_first_person;
            a.eye[0] = me().x, a.eye[1] = me().y, a.eye[2] = me().z + 162, a.anchor_pos = g_anchor_pos, a.anchor_yaw = g_anchor_yaw;
            a.centre = relative_to_anchor(fi.head).position;
            a.player[0] = me().x, a.player[1] = me().y, a.player[2] = me().z;
            g_claims.begin();
            for (int h = 0; h < 2; h++) {
                claims::TriggerFacts t;
                t.play = !menus, t.fight = s_fight, t.body = t.gestures = t.physics = t.webless = t.valid = true, t.line = g_grapple;
                g_claims.today(h, claims::trigger_wants(t));
            }
            grapple_who(&s_who, g_test_time);
            // his right hand's web as phys_webs_frame carries it
            const WorldFromRoom at = w();
            WebRope& r = g_phys[1].rope;
            ov = OverlayFrame{};
            if (g_first_person && at.valid) {
                if (r.live()) r.place(room_of(at, from_w), room_of(at, end_w) - room_of(at, from_w));
                if (trig[1] > 0.55f && r.state == RopeState::kNone && shot < 0 && !menus) {
                    r.shoot(hand[1], aim, 0, g_test_time), r.decided = r.holds = r.surface = true, r.target = 30, shot = g_test_time;
                } else if (r.live() && (trig[1] < 0.3f || menus)) {
                    r.let_go(g_test_time, &hand[1]);
                }
                r.step(hand[1], g_test_time);
                if (r.state != RopeState::kNone) world_of(at, r.origin, from_w), world_of(at, r.end(), end_w), ov.web[1] = r.strand(hand[1], g_test_time);
            }
            if (!g_first_person && s_line != 0) ov.web[1].on = true, ov.web[1].from = hand[1], ov.web[1].to = room_of(at, end_w), ov.web[1].out = 1;
            if (g_grapple) grapple_frame(nullptr, ov, fi, cam, at, !menus, g_test_time, 1 / 72.0f);
            props_begin();
            grapple_draw(at, !menus, g_test_time);
            DepthSpace depth;
            const unsigned eyes[2] = {1, 2};
            props_end(props_draw_frame(at, depth, eyes));
            g_test_time += 1 / 72.0;
        }
    }
    int given(int mesh) const {
        int n = 0;
        for (int i = 0; i < g_props.n; i++) n += g_props.list[i].mesh == g_gr.mesh[mesh] ? 1 : 0;
        return n;
    }
    Vec3 eye() const { return grapple::eye_of(g_gr.part[1], g_gr.n[1]); }
};

int main() {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    {  // the trigger on its way: the gun; past the shot: the cable from its muzzle to the line's end, as he flies on
        Bat b;
        b.step(5);
        CHECK(b.given(grapple::kFrame) == 0 && !g_grapple_in[1], "no gun in a hand at rest");
        b.trig[1] = 0.3f, b.step(6);
        CHECK(b.given(grapple::kFrame) == 1 && b.given(grapple::kClaw) == 3 && g_grapple_in[1] && !g_grapple_in[0], "the gun is in the hand whose trigger goes down, and in no other");
        CHECK(!b.ov.web[1].on, "no cable before the shot");
        b.trig[1] = 1, b.flies = Vec3{12, 16, -6};
        float off = 0, start = 0, tip = 0;
        int flying = 0;
        for (int i = 0; i < 90; i++) {
            b.step();
            const WebRope& r = g_phys[1].rope;
            if (!b.ov.web[1].on) continue;
            flying += r.state == RopeState::kFlying ? 1 : 0;
            start = std::max(start, quest::length(b.ov.web[1].from - b.hand[1]));
            off = std::max(off, quest::length(b.ov.web[1].to - b.eye()));
            if (r.holding()) tip = std::max(tip, quest::length(room_of(b.w(), b.end_w) - b.eye()));
        }
        std::printf("the cable: %d frames on its way, its start at most %.3f m from the palm, its end %.4f m off the hook's eye, the hook %.2f m off where the line holds\n", flying, start, off, tip);
        CHECK(flying >= 3 && start > 0.10f && start < 0.24f, "the cable leaves the muzzle, not the wrist: %g", start);
        CHECK(off < 1e-3f && tip < 0.075f * 2.9f, "it ends at the hook, the hook where the line holds, however he moves: %g %g", off, tip);
        CHECK(b.ov.cable && b.ov.web[1].half < 0.003f && b.ov.web[1].splat == 0 && b.ov.web[1].bow == 0, "steel, no web");
        // let go: the hook runs home, the gun goes
        const std::array<float, 3> bit{b.end_w[0], b.end_w[1], b.end_w[2]};
        b.trig[1] = 0, b.flies = Vec3{50, -30, 10}, b.step(1);
        CHECK(g_gr.gun[1].line == grapple::kNoLine && g_gr.gun[1].back >= 0, "let go: the motor has the hook in the same frame");
        b.step(8);
        {  // (it comes from where it held in the world, however fast he goes)
            const Vec3 m = b.ov.web[1].from, to = normalize(b.eye() - m), was = normalize(room_of(b.w(), bit.data()) - m);
            CHECK(b.ov.web[1].on && quest::length(to - was) < 0.03f, "it runs home along the line to where it held: %g", quest::length(to - was));
        }
        CHECK(b.ov.web[1].on && b.given(grapple::kHook) == 1 && g_grapple_in[1], "let go: the hook is seen on its way home");
        b.step(72);
        CHECK(!b.ov.web[1].on && b.given(grapple::kFrame) == 0 && !g_grapple_in[1], "home, and the gun is gone");
        for (const char* n : {"grapple_out", "grapple_shot", "grapple_bite", "grapple_home"}) {
            CHECK(s_heard[n].placed == 1 && s_heard[n].loose == 0, "%s once, from its place: %ld %ld", n, s_heard[n].placed, s_heard[n].loose);
        }
        CHECK(s_heard["grapple_bite"].far > 20 && s_heard["grapple_shot"].far < 3, "the bite is heard from the wall, the shot from his hand");
    }
    for (const bool cape : {false, true}) {  // from the glide straight to the gun: the fist that held his cape takes it, any other fist does not
        Bat b;
        b.shot = 1;
        s_fist = true, g_cape_fist[1] = cape, b.trig[1] = 0.5f, b.step(20);
        CHECK(g_grapple_in[1] == cape && !g_grapple_in[0], "%s", cape ? "out of the glide the gun comes into that fist" : "a shut fist takes no gun");
        s_fist = g_cape_fist[1] = false;
    }
    {  // a mission lends him a web and the game shoots it: his hook flies out and home; not beside a cable of his own
        Bat b;
        b.shot = 1;  // (no web of the port's)
        b.trig[1] = 0.6f, b.step(3), g_lent_shot++;
        float far = 0, off = 0;
        long out = 0;
        for (int i = 0; i < 40; i++) {
            b.step();
            if (!b.ov.web[1].on) continue;
            const Vec3 line = b.ov.web[1].to - b.ov.web[1].from;
            far = std::max(far, quest::length(line)), out++;
            const Vec3 aim = quest::rotate(b.fi.hand_aim[1].orientation, Vec3{0, 0, -1});
            if (quest::length(line) > 3) off = std::max(off, quest::length(normalize(line) - aim));
        }
        CHECK(far > 9 && far < 16 && out > 10 && off < 0.12f, "a lent web: the hook out %g m along his hand's aim, %ld frames, %g off", static_cast<double>(far), out, static_cast<double>(off));
        CHECK(!b.ov.web[1].on && s_heard["grapple_shot"].placed == 1 && s_heard["grapple_home"].placed == 1 && s_heard["grapple_bite"].placed == 0, "home again, shot and home heard once, no bite");
        CHECK(g_gr.gun[0].shot_at < 0, "the other hand shot nothing");
        Bat o;
        o.trig[1] = 1, o.step(60), g_lent_shot++;
        const double shot = g_gr.gun[1].shot_at;
        o.step(40);
        CHECK(g_phys[1].rope.holding() && g_gr.gun[1].shot_at == shot && s_heard["grapple_shot"].placed == 1, "on a cable of his own no second hook flies");
        g_lent_shot = 0;
    }
    {  // a menu in the middle of a swing; a fight; another man
        Bat b;
        b.trig[1] = 1, b.step(60);
        CHECK(g_phys[1].rope.holding() && g_grapple_in[1], "he hangs on it");
        b.menus = true, b.step(1);
        CHECK(!b.ov.web[1].on && b.given(grapple::kFrame) == 0, "a menu: neither gun nor cable");
        Bat f;
        s_fight = true, f.shot = 1, f.trig[1] = 0.5f, f.step(20);
        CHECK(!g_grapple_in[1] && f.given(grapple::kFrame) == 0, "in a fight the trigger brings no gun");
        Bat o;
        s_who.line = "web", o.trig[1] = 1, o.step(40);
        CHECK(!g_grapple && !g_grapple_in[1] && o.ov.web[1].on && !o.ov.cable && o.given(grapple::kFrame) == 0, "who swings on webs keeps them");
    }
    {  // the other hand has hold of the cable (it climbs it): no gun in that hand, the cable goes on from there
        Bat b;
        b.trig[1] = 1, b.step(60);
        g_phys[0].rope = g_phys[1].rope, g_phys[0].by_grip = true, g_phys[1].rope = WebRope{}, b.shot = 1;
        b.ov.web[0].on = true;
        b.step(1);
        CHECK(!g_grapple_in[0], "no gun in a hand that holds the cable");
        b.step(20);
        CHECK(!g_grapple_in[1], "the gun he let go of is gone");
    }
    {  // both triggers: the motors, up to the hooks; over an edge both cables are let go, else he hangs on them
        for (const int end : {2, 3}) {
            Bat b;
            s_drv = DriveState{};
            b.trig[1] = 1, b.step(60);
            b.fi.controls.left_trigger = 0;
            CHECK(!grapple_haul(b.fi, true, g_test_time), "one trigger: a swing");
            b.trig[1] = 0, b.step(72), grapple_haul(b.fi, true, g_test_time), b.shot = -1, b.trig[0] = b.trig[1] = 1;
            int first = -1, n = 0;
            for (int i = 0; i < 120; i++) {
                b.step();
                g_glide_feel[0] = 0;
                if (grapple_haul(b.fi, true, g_test_time)) n++, first = first < 0 ? i : first, s_drv.haul = 1;
            }
            CHECK(first >= 8 && n > 60 && g_glide_feel[0] > 0.1f, "both triggers: they pull once a hook holds, felt all the while: %d %d", first, n);
            const long a = s_heard["grapple_motor"].placed, c = s_heard["grapple_motor#1"].placed;
            CHECK(s_heard["grapple_taut"].placed == 1 && a + c >= n / 28 - 1 && a + c <= n / 27 + 2, "the cables go taut once, then the motors are heard piece after piece: %ld and %ld in %d frames", a, c, n);
            s_drv.haul = end, g_phys[0].cut = g_phys[1].cut = false;
            CHECK(!grapple_haul(b.fi, true, g_test_time), "at the hooks it is over");
            CHECK(g_phys[1].rope.live() == (end == 3) && g_phys[1].cut == (end == 2), "over the edge the cables let go, without one he hangs");
            s_drv.haul = 0;
            for (n = 0; n < 40; n++) {
                b.step();
                if (end == 2) g_phys[1].rope.state = RopeState::kSwinging;  // (a hook that would hold again)
                CHECK(!grapple_haul(b.fi, true, g_test_time), "not again before a trigger is let go");
            }
            grapple_haul(b.fi, false, g_test_time);
            const long still = s_heard["grapple_motor"].placed + s_heard["grapple_motor#1"].placed;
            b.step(72);
            CHECK(still == s_heard["grapple_motor"].placed + s_heard["grapple_motor#1"].placed && still <= a + c + 1, "over: the motors are still");
        }
        Bat f;
        grapple_haul(f.fi, true, g_test_time), f.trig[0] = f.trig[1] = 1, f.step(60), s_fight = true;
        CHECK(g_phys[1].rope.holding(), "a hook holds as the fight begins");
        for (int i = 0; i < 40; i++) {
            f.step();
            CHECK(!grapple_haul(f.fi, true, g_test_time), "none in a fight");
        }
        s_fight = false, s_drv = DriveState{};
    }
    {  // third person: the game's own line, the hero's own hand
        Bat b;
        g_first_person = false, b.trig[1] = 1, s_line = 1;
        b.end_w[0] = 5000, b.end_w[1] = 9500, b.end_w[2] = 4500;
        b.step(10);
        CHECK(g_grapple_in[1] && b.ov.web[1].on && b.given(grapple::kFrame) == 1, "third person: his gun and his cable");
        const Vec3 wrist = room_of(b.w(), std::array<float, 3>{5030, 7000, 3150}.data());
        const float at = quest::length(b.ov.web[1].from - wrist);
        CHECK(at < 0.32f, "from the hero's own hand: %g m", at);
        s_line = 2, b.step(10);
        CHECK(quest::length(room_of(b.w(), b.end_w) - b.eye()) < 0.22f, "the hook where the game's line holds");
        s_line = 0, b.trig[1] = 0, b.step(72);
        CHECK(!g_grapple_in[1] && !b.ov.web[1].on, "over: gone");
        g_first_person = true;
    }
    std::printf("grapple_glue_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad ? 1 : 0;
}
