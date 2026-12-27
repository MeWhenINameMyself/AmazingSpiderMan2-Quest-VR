// SPDX-License-Identifier: GPL-3.0-or-later
// vr/pistol_play.inl and vr/props_play.inl as they are (item 78), in the same room and stand-in game as the people's glue: reached for at
// the thigh, fired at an enemy, a passer-by, a wall; what it may not do; where it hangs and how it is drawn; its lines. tools/test_pistol_glue.py.
#include "people_glue_test_inl.h"  // (tests/people_glue_test.cpp, its main another name, behind_hip answering s_hip)
#include "vr/pistol.h"
#include "vr/pistol_model.h"
#include "vr/play_log.h"
#include "vr/props.h"

namespace tvr {
Pose g_drawn_pose[2];
float g_drawn_fov[2][4];
claims::BodyNow g_claims_body;
bool g_pistol_near[2] = {false, false}, g_pistol_in[2] = {false, false};
struct { float yaw = 0; } g_chest;
bool g_chest_valid = false;
struct ArmJoints { float shoulder[3] = {}, elbow[3] = {}, wrist[3] = {}; };
static bool s_legs = true;
static Vec3 s_hip_at[2], s_knee_at[2];  // world
bool player_arm_joints(int h, ArmJoints& a) {
    player_position(a.wrist);
    a.wrist[0] += h == 0 ? -30.0f : 30.0f, a.wrist[2] += 110;
    return true;
}
int player_joint_matrices(const char* const*, int n, float (*out)[16], bool* ok, unsigned*) {
    if (!s_legs) return 0;
    for (int i = 0; i < n; i++) {
        const Vec3 p = i < 2 ? s_hip_at[i] : s_knee_at[i - 2];
        out[i][12] = p.x, out[i][13] = p.y, out[i][14] = p.z, ok[i] = true;
    }
    return n;
}
namespace glx {
static MaskLight s_light;
const MaskLight& light_tapped() { return s_light; }
namespace skin {
int body_limbs(float a[][3], float b[][3], float r[], int) {
    if (!s_legs) return 0;
    for (int s = 0; s < 2; s++) {
        const Vec3 p = s_hip_at[s], q = s_knee_at[s];
        a[6 + s][0] = p.x, a[6 + s][1] = p.y, a[6 + s][2] = p.z, b[6 + s][0] = q.x, b[6 + s][1] = q.y, b[6 + s][2] = q.z, r[6 + s] = 8;
    }
    return 11;
}
}  // namespace skin
}  // namespace glx
static int s_meshes = 0;
int PropsView::add(PropMesh) { return s_meshes++; }
void PropsView::reset() {}
bool PropsView::draw_eye(unsigned, int, int, const Pose&, const float*, const PropDraw*, int n, const PropLight&, const MaskDepth&) { return groups = 2, n > 0; }
void PropsView::draw_motion(int, int, const Pose&, const Pose*, const float*, const PropDraw*, int, const MaskDepth&) {}
#include "props_cut.h"
#include "vr/props_play.inl"
#include TVR_PISTOL_INL  // (vr/pistol_play.inl)
}  // namespace tvr

struct Cop : Port {
    bool phone = true;  // (option phone_menus)
    Vec3 was[2];
    Cop() {
        g_pistol = PistolGlue{}, g_props.n = 0, g_claims_body = claims::BodyNow{};
        for (int h = 0; h < 2; h++) g_pistol_near[h] = g_pistol_in[h] = false, s_hip[h] = false, was[h] = hand[h];
        s_who.weapon = "pistol", s_legs = true;
        g_said.clear();
    }
    void step(int n = 1) {
        for (int i = 0; i < n; i++) {
            const bool first = g_first_person;
            g_frames++;
            const auto& c = fi.controls;
            const Vec3 neck = quest::neck_of(fi.head);
            for (int h = 0; h < 2; h++) {
                fi.hand_grip[h].position = fi.hand_aim[h].position = hand[h], g_frame_hand[h].valid = fi.hand_valid[h], g_frame_hand[h].grip = fi.hand_grip[h];
                claims::HandNow& k = g_claims_body.hand[h];
                k.valid = fi.hand_valid[h], k.free = !g_hand_full[h], k.at = claims::place_of(hand[h], neck, 0), k.speed = quest::length(hand[h] - was[h]) * 72;
                k.grip = h == 0 ? c.left_grip : c.right_grip, k.trigger = h == 0 ? c.left_trigger : c.right_trigger;
                was[h] = hand[h];
            }
            cam = camera(me() + Vec3{0, -400, 220}, 0, -0.1f, -1, 1);
            ArmSpace& a = g_arm_space;
            a = ArmSpace{};
            a.m.r[0] = 1, a.m.f[1] = 1, a.m.u[2] = 1, a.scale = 100, a.frame = g_frames, a.valid = a.player_ok = first;
            a.eye[0] = me().x, a.eye[1] = me().y, a.eye[2] = me().z + 162, a.anchor_pos = g_anchor_pos, a.anchor_yaw = g_anchor_yaw;
            a.centre = relative_to_anchor(fi.head).position;
            a.player[0] = me().x, a.player[1] = me().y, a.player[2] = me().z;
            for (int s = 0; s < 2; s++) s_hip_at[s] = me() + Vec3{s == 0 ? -9.0f : 9.0f, 0, 93}, s_knee_at[s] = s_hip_at[s] + Vec3{0, 4, -44};
            pistol_frame(nullptr, fi, cam, true, menus, g_test_time, 1 / 72.0f);
            g_claims.begin();
            for (int h = 0; h < 2; h++) {
                claims::GripFacts f;
                f.play = !menus && !g_hand_full[h], f.fight = s_fight, f.at_hip = s_hip[h], f.at_phone = s_hip[h] && phone, f.holster = g_pistol_near[h];
                g_claims.today(h, claims::grip_wants(f));
            }
            people_frame(nullptr, fi, cam, true, menus, g_test_time, 1 / 72.0f);
            eh::step(), ph::step(), g.quest_step();
            people_told(nullptr, g_test_time, 1 / 72.0f);
            props_begin();
            const WorldFromRoom w = first ? overlay_world() : pistol_world(fi, cam);
            pistol_draw(fi, cam, w, !menus, g_test_time);
            DepthSpace depth;
            const unsigned eyes[2] = {1, 2};
            props_end(props_draw_frame(w, depth, eyes));
            g_test_time += 1 / 72.0;
        }
    }
    void go(int h, Vec3 to, float speed = 0.7f) {
        for (int i = 0; i < 600 && quest::length(to - hand[h]) > 0.005f; i++) {
            const Vec3 d = to - hand[h];
            const float l = quest::length(d), s = std::min(l, speed / 72);
            hand[h] = hand[h] + d * (s / l), step();
        }
    }
    void grip(int h, float v) { (h == 0 ? fi.controls.left_grip : fi.controls.right_grip) = v; }
    void trigger(int h, float v) { (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) = v; }
    bool draw(int h) { return step(2), go(h, g_pistol.reach.position), grip(h, 1), step(2), g_pistol.p.held_by(h); }
    void up(int h) { go(h, Vec3{h == 0 ? -0.2f : 0.2f, 1.35f, -0.45f}, 2.0f); }
    void shoot(int h) { trigger(h, 1), step(4), trigger(h, 0), step(6); }
};
static bool told(const char* a, const char* b = "") {
    for (const std::string& s : g_said) if (s.find(a) != std::string::npos && s.find(b) != std::string::npos) return true;
    return false;
}
static const PropDraw* drawn(int mesh) {
    for (int i = 0; i < g_props.n; i++) if (g_props.list[i].mesh == g_pistol.mesh[mesh]) return &g_props.list[i];
    return nullptr;
}

int main() {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    for (const bool first : {true, false}) {
        g_first_person = first;
        const char* const view = first ? "first person" : "third person";
        for (const bool left : {false, true}) {
            fresh();
            Cop p;
            g_settings.left_handed = left;
            const int h = left ? 0 : 1;
            p.step(5);
            CHECK(g_pistol.p.where == pistol::kHolstered && g_pistol.on_leg && drawn(0) != nullptr && drawn(left ? 4 : 3) != nullptr && drawn(left ? 3 : 4) == nullptr, "%s: it hangs on his thigh", view);
            const Vec3 at = g_pistol.home.position, down = quest::rotate(g_pistol.home.orientation, Vec3{0, 0, -1}), ahead = quest::rotate(g_pistol.home.orientation, Vec3{0, 1, 0});
            if (first) {  // (the room is the world: his right is +x, ahead -z)
                CHECK((left ? -at.x : at.x) > 0.13f && (left ? -at.x : at.x) < 0.32f && at.y > 0.55f && at.y < 0.95f && at.z < 0.05f && at.z > -0.25f, "on the outside of the thigh: %g %g %g", at.x, at.y, at.z);
                CHECK(down.y < -0.95f && ahead.z < -0.6f, "its barrel down, its grip to the back: %g %g", down.y, ahead.z);
                const claims::Place k = claims::place_of(at, quest::neck_of(p.fi.head), 0);
                CHECK(claims::HolsterGrip::in(k, left ? -1.0f : 1.0f), "it hangs where the hand is asked to reach: %g %g %g", k.side, k.up, k.ahead);
            }
            CHECK(!g_hand_full[0] && !g_hand_full[1], "nobody has it: no hand is taken");
            CHECK(p.draw(h) && g_hand_full[h] && !g_hand_full[1 - h] && told("drawn with the"), "%s: drawn (%s)", view, left ? "left" : "right");
            const PropDraw* d = drawn(0);
            CHECK(d != nullptr && drawn(left ? 4 : 3) != nullptr, "in the hand, its holster still on the leg");
            {  // he reaches down his own thigh, not to the figure he sees; let go there it is holstered at once, in either view
                const Vec3 r = g_pistol.reach.position - quest::neck_of(p.fi.head);
                CHECK(std::fabs(r.x) < 0.45f && r.y < -0.4f && r.y > -1.0f && std::fabs(r.z) < 0.4f, "%s: his hand finds it %g %g %g off his neck", view, r.x, r.y, r.z);
                g_said.clear(), p.grip(h, 0), p.step(1);
                CHECK(g_pistol.p.where == pistol::kHolstered && told("pistol: holstered"), "%s: let go at his thigh: holstered", view);
                p.step(20);
                CHECK(p.draw(h), "%s: and drawn again", view);
            }
            if (first && d != nullptr) CHECK(quest::length(Vec3{d->off[0], d->off[1], d->off[2]} - p.hand[h]) < 0.02f, "drawn where the hand is");
            p.up(h);
            p.grip(h, 0), p.step(1);
            CHECK(!g_hand_full[h] && g_pistol.p.where == pistol::kGoingHome, "let go: the hand is free at once");
            p.step(40);
            CHECK(g_pistol.p.where == pistol::kHolstered, "... and it is home");
        }
        {  // an enemy 8 m ahead: two to the body, the game's own damage; the trigger held fires once
            fresh();
            const std::uint32_t e = enemy(60, 0, 800);
            Cop p;
            s_fight = true;
            CHECK(p.draw(1), "drawn in a fight");
            p.up(1), p.aim(1, e), p.step(2);
            const float life = g.life(e);
            p.trigger(1, 1), p.step(30);
            CHECK(g_pistol.p.fired_n == 1 && g.life(e) < life, "%s: one pull, one shot, and it hurts him: %g -> %g", view, life, g.life(e));
            CHECK(told("pistol: shot 1", "an enemy") && told("hurt: shot"), "both lines are there");
            p.trigger(1, 0), p.step(3);
            for (int i = 0; i < 12 && g.life(e) > 0; i++) p.shoot(1);
            CHECK(!(g.life(e) > 0) && g_pistol.p.fired_n <= 8, "beaten after %ld shots", g_pistol.p.fired_n);
            CHECK(g_hand_full[1], "no web from the hand that holds it, all the while");
        }
        {  // empty: it clicks, and a second and a half later it is loaded again
            fresh();
            Cop p;
            CHECK(p.draw(1), "drawn");
            p.up(1);
            for (int i = 0; i < 40 && g_pistol.p.shots > 0; i++) p.shoot(1);
            CHECK(g_pistol.p.shots == 0, "%s: empty: %d left", view, g_pistol.p.shots);
            p.shoot(1);
            CHECK(g_pistol.clicks + s_heard["pistol_click"].placed > 0, "%s: it clicks", view);
            p.step(250);
            CHECK(g_pistol.p.shots == pistol::kShots, "%s: loaded again: %d", view, g_pistol.p.shots);
            g_test_time += 70;  // (the log tells 40 shots a minute)
        }
        {  // a wall between them; a passer-by
            fresh();
            const std::uint32_t e = enemy(60, 0, 800), c = passer(500, 900);
            Cop p;
            CHECK(p.draw(1), "drawn");
            p.up(1), p.aim(1, e), p.step(2);
            const float wall_was = s_wall_y, life = g.life(e);
            s_wall_y = 400;
            p.shoot(1);
            CHECK(g.life(e) == life && told("pistol: shot", "a wall"), "a wall stops it");
            s_wall_y = wall_was;
            p.aim(1, c), p.step(2);
            const auto calls = g.calls.size();
            p.shoot(1);
            CHECK(told("a passer-by (nothing is done to them)"), "a passer-by in the line: said, nothing done (%d calls)", static_cast<int>(g.calls.size() - calls));
        }
    }
    g_first_person = true;
    {  // every officer's thigh: it hangs outside the cloth, where the hand is asked to reach, on either leg; the straps with it
        const float thighs[6][8] = {{8.2f, 9.1f, 10.8f, 15.0f, 13.5f, 12.0f, 11.0f, 9.6f}, {9.7f, 11.2f, 12.3f, 15.1f, 13.0f, 13.5f, 13.5f, 12.4f}, {12.6f, 16.2f, 16.1f, 15.7f, 13.1f, 14.7f, 17.3f, 15.0f},
                                    {9.9f, 10.1f, 10.7f, 14.6f, 13.0f, 12.5f, 12.2f, 10.2f}, {11.0f, 13.4f, 13.8f, 16.4f, 13.6f, 14.8f, 12.0f, 12.2f}, {}};
        for (const auto& cm : thighs) for (const bool left : {false, true}) {
            fresh();
            Cop p;
            std::copy(cm, cm + 8, s_who.thigh);
            g_settings.left_handed = left;
            p.step(5);
            const float side = left ? -1.0f : 1.0f;
            const Vec3 bone = g_pistol.leg.position, shell = g_pistol.home.position + quest::rotate(g_pistol.home.orientation, Vec3{0, pistol_model::kLegY, pistol_model::kLegZ}), out = shell - bone;
            const float l = quest::length(out), a = std::atan2(-out.z, out.x * side);
            const pistol_model::Legging leg(cm);
            CHECK(std::fabs(a - pistol_model::kHolsterTurn) < 0.1f && l > leg.at(a) * g_pistol.size + 0.020f && l < leg.at(a) * g_pistol.size + 0.060f, "its shell is outside the cloth, not off it: %g m at %g (cloth %g)", l, a, leg.at(a));
            CHECK(claims::HolsterGrip::in(claims::place_of(g_pistol.home.position, quest::neck_of(p.fi.head), 0), side), "it hangs where the hand is asked to reach");
            CHECK(!g_pistol.straps.empty() && g_props.n == 5 && p.draw(left ? 0 : 1), "its straps are drawn, and it draws");
        }
    }
    {  // what may not draw it, and why it says so
        fresh();
        Cop p;
        p.step(5);
        s_hip[1] = true, p.go(1, g_pistol.home.position), p.grip(1, 1), p.step(3);
        CHECK(!g_pistol.p.held_by(1) && !g_hand_full[1] && told("a grip near it did not draw it", "the phone's place"), "behind the hip it is the phone's");
        p.grip(1, 0), p.step(80), p.phone = false, p.step(3), p.grip(1, 1), p.step(3);
        CHECK(!g_pistol.p.held_by(1), "... with the phone's option off too: that place is never the pistol's");
        p.phone = true;
        s_hip[1] = false, p.grip(1, 0), p.step(80), p.up(1), p.trigger(1, 1), p.go(1, g_pistol.home.position), p.grip(1, 1), p.step(3);
        CHECK(!g_pistol.p.held_by(1) && told("the trigger was pulled"), "a trigger down draws nothing");
        p.trigger(1, 0), p.grip(1, 0), p.step(80), p.go(1, g_pistol.home.position + Vec3{0, 0.35f, 0}), p.grip(1, 0), p.step(2);
        for (int i = 0; i < 12; i++) p.hand[1].y -= 0.04f, p.grip(1, i > 7 ? 1.0f : 0.0f), p.step();
        CHECK(!g_pistol.p.held_by(1), "a fist that swings past draws nothing");
        p.grip(1, 0), p.up(1);
        for (const Vec3& at : {Vec3{0.25f, 1.3f, -0.35f}, Vec3{0.1f, 1.0f, -0.3f}, Vec3{0.4f, 1.6f, -0.2f}}) p.go(1, at), p.grip(1, 1), p.step(3), p.grip(1, 0), p.step(3);
        CHECK(!g_pistol.p.held_by(1) && !g_hand_full[1], "a fist anywhere else stays a fist");
        p.menus = true, p.go(1, Vec3{0.25f, 0.73f, -0.1f}), p.grip(1, 1), p.step(3);
        CHECK(!g_pistol.p.held_by(1) && g_props.n == 0, "a menu: neither drawn nor seen");
        p.menus = false, p.grip(1, 0), p.step(5);
        CHECK(p.draw(1), "after it: as ever");
        p.menus = true, p.step(2);
        CHECK(!g_hand_full[1], "a menu takes it out of the hand");
    }
    {  // his legs not known; another character; the option Off; the 10 s line
        fresh();
        Cop p;
        s_legs = false, p.step(5);
        CHECK(!g_pistol.on_leg && drawn(0) != nullptr && p.draw(1), "no thigh known: beside him, and it still draws");
        p.step(800);
        CHECK(told("pistol, these 10 s", "HIS THIGH NOT KNOWN"), "the 10 s line says so");
        s_who.weapon.clear(), p.step(3);
        CHECK(!g_hand_full[1] && g_props.n == 0 && g_pistol.p.where == pistol::kNone, "another character: none");
        s_who.weapon = "pistol", g_settings.pistol = false, p.grip(1, 0), p.step(5);
        CHECK(g_props.n == 0 && g_pistol.p.where == pistol::kNone, "Off: none");
        g_said.clear(), p.step(1500);
        CHECK(!told("pistol"), "Off: not a line of it");
    }
    sounds_have_places({"pistol_shot", "pistol_draw", "pistol_click", "pistol_load"}, 2);
    sounds_have_places({"pistol_home"}, 2, 2);
    std::printf("pistol_glue_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
