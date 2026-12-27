// SPDX-License-Identifier: GPL-3.0-or-later
// The motion the headset makes its frames from (vr/space_warp_math.cpp) against places followed by hand.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "vr/space_warp.h"
#include "vr/warp_jump.h"

using namespace tvr;
using quest::Pose;
using quest::Quat;
using quest::Vec3;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (!ok) {
        g_bad++;
        if (g_bad < 30) std::printf("FAIL: %s (%g)\n", what, v);
    }
}
std::mt19937 rng(7);
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
Quat random_turn(float most) {
    Vec3 k{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)};
    const float l = quest::length(k);
    k = k * (1.0f / (l > 1e-3f ? l : 1.0f));
    const float a = rnd(-most, most) * 0.5f;
    return Quat{k.x * std::sin(a), k.y * std::sin(a), k.z * std::sin(a), std::cos(a)};
}
// The rig: the room in the world (a rotation, a place), units a metre
struct Rig {
    Quat turn;
    Vec3 at;
    float scale;
    Vec3 to_room(Vec3 w) const { return quest::rotate(quest::conjugate(turn), w - at) * (1.0f / scale); }
    Vec3 to_world(Vec3 r) const { return quest::rotate(turn, r * scale) + at; }
};
WarpView view_of(const Rig& rig, const Pose& head, const float axis[3], long frame, bool flip) {
    WarpView v;
    v.valid = true;
    v.frame = frame;
    v.kind = 1;
    v.scale = rig.scale;
    v.base = head;
    v.near_m = 0.04f;
    v.far_m = 5000;
    v.flipped = flip;
    for (int i = 0; i < 3; i++) v.axis[i] = axis[i];
    // world to base: room, then the head's inverse, then the axes' signs and units
    const Vec3 unit[4] = {{0, 0, 0}, {1000, 0, 0}, {0, 1000, 0}, {0, 0, 1000}};
    Vec3 q[4];
    for (int i = 0; i < 4; i++) {
        q[i] = quest::rotate(quest::conjugate(head.orientation), rig.to_room(unit[i]) - head.position) * rig.scale;
        q[i] = Vec3{q[i].x * axis[0], q[i].y * axis[1], q[i].z * axis[2]};
    }
    v.world_to_base = Mat4::identity();
    for (int c = 0; c < 3; c++) {
        const Vec3 d = (q[c + 1] - q[0]) * 0.001f;
        v.world_to_base.at(0, c) = d.x;
        v.world_to_base.at(1, c) = d.y;
        v.world_to_base.at(2, c) = d.z;
    }
    v.world_to_base.at(0, 3) = q[0].x;
    v.world_to_base.at(1, 3) = q[0].y;
    v.world_to_base.at(2, 3) = q[0].z;
    for (int e = 0; e < 2; e++) {
        Mat4 p{};
        const float n = 4, f = 500000, fw = -axis[2];  // looks along -z of tracking: axis z sign times -1
        p.at(0, 0) = 0.9f;
        p.at(0, 2) = 0.1f * (e ? 1 : -1);
        p.at(1, 1) = 0.85f;
        p.at(1, 2) = -0.12f;
        p.at(2, 2) = fw * (f + n) / (f - n);
        p.at(2, 3) = -2 * f * n / (f - n);
        p.at(3, 2) = fw;
        Mat4 shift = Mat4::identity();
        shift.at(0, 3) = (e ? -3.2f : 3.2f) * axis[0];
        v.base_to_clip[e] = p * shift;
    }
    return v;
}
void project(const Mat4& m, const float p[3], double out[4]) {
    for (int r = 0; r < 4; r++) {
        out[r] = double(m.at(r, 0)) * p[0] + double(m.at(r, 1)) * p[1] + double(m.at(r, 2)) * p[2] + m.at(r, 3);
    }
}

// ---- 0.6.5 (session 26): his body in the motion (the owner: "his body warps and stretches now and then") ----------

const float kGl[3] = {1, 1, 1};     // view_of's axes: GL's view (x right, y up, looks along -z)
const float kGame[3] = {1, -1, -1};  // the game's (y flipped, looks along +z)

Quat turn_about(Vec3 k, float deg) {
    const float l = quest::length(k);
    k = k * (1.0f / (l > 1e-4f ? l : 1.0f));
    const float a = deg * 0.01745329f * 0.5f;
    return Quat{k.x * std::sin(a), k.y * std::sin(a), k.z * std::sin(a), std::cos(a)};
}
Vec3 unit_of(Vec3 v) { return v * (1.0f / std::max(1e-6f, quest::length(v))); }
float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross3(Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
void put3(const Vec3& v, float out[3]) { out[0] = v.x, out[1] = v.y, out[2] = v.z; }
// A world place in an eye of a view: NDC x, y, z (false: behind the eye)
bool ndc_of(const WarpView& v, int e, const float w[3], double out[3]) {
    double c[4];
    project(v.base_to_clip[e] * v.world_to_base, w, c);
    if (c[3] < 1e-6) return false;
    for (int i = 0; i < 3; i++) out[i] = c[i] / c[3];
    return true;
}
// What the motion image should hold for a place that was at w_then last frame and is at w_now (x, y as the eye's picture
// has them, z the headset's way round), and the sample the shader reads for it (NDC x, y, depth 0..1)
struct Truth {
    float x = 0, y = 0, d = 1;
    double motion[3] = {};
    bool ok = false;
};
Truth truth(const WarpView& then, const WarpView& now, int e, const float w_then[3], const float w_now[3], bool flip) {
    Truth t;
    double n[3], p[3];
    if (!ndc_of(now, e, w_now, n) || !ndc_of(then, e, w_then, p)) return t;
    t.x = float(n[0]);
    t.y = float(n[1]);
    t.d = float(n[2] * 0.5 + 0.5);
    t.motion[0] = n[0] - p[0];
    t.motion[1] = (n[1] - p[1]) * (flip ? -1.0 : 1.0);
    t.motion[2] = p[2] - n[2];
    t.ok = std::fabs(n[0]) < 1.5 && std::fabs(n[1]) < 1.5 && t.d > 0 && t.d < 1;
    return t;
}
double err_xy(const float a[3], const double b[3]) { return std::max(std::fabs(a[0] - b[0]), std::fabs(a[1] - b[1])); }
// the world's motion alone for a sample (no limbs): what 0.6.4 gave each pixel of his mesh outside its capsules
WarpSample world_only(const WarpMotion& m, int e, float x, float y, float d, bool flip) {
    WarpMotion w = m;
    w.limbs = 0;
    return warp_sample(w, e, x, y, d, flip);
}
float ease(float k) {  // the shader's weight at k times a limb's radius
    const float t = std::clamp((k - 1.0f) / (kWarpReach - 1.0f), 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

// 1. A SWING: the room flies 2.7 m and turns 3.8 deg in a frame (the owner's 0.6.4 log: 2.69 m and 3.8 deg in a frame at
// most), the head turns 3 deg in the room; his forearm, his hand (warp_limbs' 9 cm, wrist to the middle finger) or his
// head (15 cm, neck to the head's top, as when it is drawn) is carried by the eyes, moves 4 cm of its own and (half the
// cases) turns 10 deg about its first end. Places of his mesh around it, rigid with it, out to 1.4 times its radius:
// within the radius they get his motion (exactly; a turning limb: the motion of where its ends' movement puts the place:
// the turn of a place's offset from the axis is not in two ends, printed); between 1 and 1.5 times, eased to the world's;
// the world's
// motion alone (0.6.4's for his mesh outside its capsules) is far off. Places of the still world past 1.5 times get the
// world's motion exactly.
void test_swing() {
    double worst_in = 0, worst_turn = 0, worst_model = 0, worst_ease = 0, world_sum = 0, worst_world_still = 0;
    long world_n = 0, cases = 0;
    for (int it = 0; it < 400; it++) {
        const float* axis = it % 2 ? kGame : kGl;
        const bool flip = axis[1] < 0;
        const float scale = it % 3 ? 100.0f : 60.0f;
        Rig then{random_turn(3.0f), {rnd(-500, 500), rnd(-500, 500), rnd(-500, 500)}, scale};
        Rig now = then;
        now.turn = then.turn * turn_about({rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}, 3.8f);
        now.at = then.at + unit_of({rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}) * (2.7f * scale);
        const Pose head_then{{rnd(-.3f, .3f), rnd(1.2f, 1.8f), rnd(-.3f, .3f)}, random_turn(1.0f)};
        const Pose head_now{head_then.position + Vec3{0.01f, -0.005f, 0.01f},
                            head_then.orientation * turn_about({rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}, 3.0f)};
        WarpView a = view_of(then, head_then, axis, 30, flip), b = view_of(now, head_now, axis, 31, flip);
        // the limb in the head's frame (metres): its ends; its own move in the room; its turn about its first end
        const int shape = (it / 4) % 3;  // forearm (elbow, wrist), hand (wrist, middle finger), head (neck, its top)
        const Vec3 ea = shape == 0 ? Vec3{rnd(0.05f, 0.2f), -0.30f, -0.30f}
                        : shape == 1 ? Vec3{rnd(0.1f, 0.2f), -0.25f, -0.45f} : Vec3{rnd(-0.1f, 0.1f), -0.25f, -0.9f};
        const Vec3 eb = shape == 0 ? Vec3{0.18f, -0.28f, -0.58f}
                        : shape == 1 ? Vec3{0.17f, -0.32f, -0.58f} : Vec3{0.0f, 0.07f, -0.95f};
        const Vec3 own{0.03f, 0.02f, -0.01f};
        const float r_m = shape == 0 ? 0.065f : shape == 1 ? 0.09f : 0.15f;
        const Vec3 ax = unit_of(eb - ea), u = unit_of(cross3(ax, {0, 1, 0})), v = cross3(ax, u);
        const float spin_deg = it % 4 < 2 ? 0.0f : 10.0f;
        const Quat spin = turn_about(u, spin_deg);
        const auto room_then = [&](Vec3 l) { return head_then.position + quest::rotate(head_then.orientation, l); };
        const auto room_now = [&](Vec3 l) {
            return head_now.position + quest::rotate(head_now.orientation, ea + quest::rotate(spin, l - ea)) + own;
        };
        WarpBody bt, bn;
        bt.valid = bn.valid = true;
        bt.count = bn.count = 1;
        put3(then.to_world(room_then(ea)), bt.limb[0].a);
        put3(then.to_world(room_then(eb)), bt.limb[0].b);
        put3(now.to_world(room_now(ea)), bn.limb[0].a);
        put3(now.to_world(room_now(eb)), bn.limb[0].b);
        bt.limb[0].radius = bn.limb[0].radius = r_m * scale;
        const WarpMotion m = warp_motion(a, b, bt, bn);
        check(!m.cut && m.limbs == 1 && m.limbs_with_eyes == 0, "a swing: his limb is given with its own motion", it);
        if (m.cut) continue;
        const float fs[] = {0.0f, 0.5f, 0.9f, 1.0f, 1.1f, 1.25f, 1.4f};
        for (const float f : fs) {
            for (int si = 0; si <= 4; si++) {
                for (int j = 0; j < 8; j++) {
                    const float ang = j * 0.785398f;
                    const Vec3 radial = (u * std::cos(ang) + v * std::sin(ang)) * (f * r_m);
                    const Vec3 l = ea + (eb - ea) * (si * 0.25f) + radial;
                    // (the limb's model of where the place was: its ends' movement along it, the place's own turn about
                    // the axis left out)
                    const Vec3 l_model = ea + (eb - ea) * (si * 0.25f) + quest::rotate(spin, radial);
                    float wt[3], wn[3], wm[3];
                    put3(then.to_world(room_then(l)), wt);
                    put3(now.to_world(room_now(l)), wn);
                    put3(then.to_world(room_then(l_model)), wm);
                    for (int e = 0; e < 2; e++) {
                        const Truth t = truth(a, b, e, wt, wn, flip), tm = truth(a, b, e, wm, wn, flip);
                        if (!t.ok || !tm.ok) continue;
                        const WarpSample got = warp_sample(m, e, t.x, t.y, t.d, flip);
                        const WarpSample wo = world_only(m, e, t.x, t.y, t.d, flip);
                        const double err = err_xy(got.motion, t.motion), errw = err_xy(wo.motion, t.motion);
                        cases++;
                        if (f <= 1.0f) {
                            check(got.body > 0.999f, "his mesh within the radius moves as his body", f);
                            if (spin_deg == 0) worst_in = std::max(worst_in, err);
                            else worst_turn = std::max(worst_turn, err);
                            worst_model = std::max(worst_model, err_xy(got.motion, tm.motion));
                            world_sum += errw;
                            world_n++;
                        } else {
                            check(std::fabs(got.body - ease(f)) < 0.01f, "between 1 and 1.5 times: eased", f);
                            // (the world's NDC for his mesh can be thousands: float's rounding of it, relative)
                            double off = 0;
                            for (int k = 0; k < 2; k++) {
                                const double want = (1.0 - got.body) * wo.motion[k] + got.body * tm.motion[k];
                                off = std::max(off, std::fabs(got.motion[k] - want) / (1.0 + 1e-3 * std::fabs(wo.motion[k])));
                            }
                            worst_ease = std::max(worst_ease, off);
                        }
                    }
                }
            }
        }
        // the still world: places 0.4 to 50 m ahead, past 1.5 times the limb's radius: the world's motion, exactly
        for (int k = 0; k < 40; k++) {
            const float dd = std::exp(rnd(std::log(0.4f), std::log(50.0f)));
            const Vec3 room = head_now.position + quest::rotate(head_now.orientation,
                                                                Vec3{rnd(-.8f, .8f), rnd(-.8f, .8f), -1} * dd);
            // (its distance from the limb, in the head's frame, against the radius)
            const Vec3 l = quest::rotate(quest::conjugate(head_now.orientation), room - head_now.position);
            const Vec3 own_l = quest::rotate(quest::conjugate(head_now.orientation), own);
            const Vec3 la = ea + own_l, lb = ea + quest::rotate(spin, eb - ea) + own_l;
            const float tt = std::clamp(dot3(l - la, lb - la) / dot3(lb - la, lb - la), 0.0f, 1.0f);
            if (quest::length(l - (la + (lb - la) * tt)) < 1.6f * r_m) continue;
            float w[3];
            put3(now.to_world(room), w);
            for (int e = 0; e < 2; e++) {
                const Truth t = truth(a, b, e, w, w, flip);
                if (!t.ok) continue;
                const WarpSample got = warp_sample(m, e, t.x, t.y, t.d, flip);
                const WarpSample wo = world_only(m, e, t.x, t.y, t.d, flip);
                check(got.body == 0.0f, "the still world past 1.5 times: no part of his", dd);
                worst_world_still = std::max({worst_world_still, double(std::fabs(got.motion[0] - wo.motion[0])),
                                              double(std::fabs(got.motion[1] - wo.motion[1])),
                                              double(std::fabs(got.motion[2] - wo.motion[2]))});
            }
        }
    }
    std::printf("swing (2.7 m, 3.8 deg a frame): %ld places of his mesh; within the radius worst %.6f (NDC) off the truth "
                "(%.4f for a limb turning 10 deg in the frame: the turn of its places' offsets from the axis, up to 2.6 cm), %.6f off "
                "the limb's model; eased band %.6f off the blend; the world's motion would be off by %.3f on average; the "
                "still world %.6f off the world's\n", cases, worst_in, worst_turn, worst_model, worst_ease,
                world_n ? world_sum / world_n : 0.0, worst_world_still);
    check(worst_in < 1e-4, "his mesh within the radius: his motion exactly (carried by the eyes, its own move)", worst_in);
    check(worst_model < 1e-4, "his mesh within the radius: the limb's model exactly", worst_model);
    check(worst_turn < 0.1, "a turning limb: its places near the truth", worst_turn);
    check(worst_ease < 1e-4, "the eased band: his and the world's, blended by the weight", worst_ease);
    check(world_n > 0 && world_sum / world_n > 0.2, "the world's motion for his mesh would be far off (0.6.4's stretch)",
          world_n ? world_sum / world_n : 0.0);
    check(worst_world_still < 1e-6, "the still world gets the world's motion", worst_world_still);
}

// 2. HIS REAL MESH (bind pose): the vertex of all ten of his meshes (spiderman_mesh and the nine mc_special_suit_*)
// farthest out of each of SpaceWarp's parts as gl/skin_ik warp_limbs makes them (session 26 warp agent, py/mesh_cover3.py),
// and each mirrored to his right. Each moves as his body at 0.86 or more (its distance / radius as measured); the hands
// (the thumb's and the fingertips), the feet (heel, toes), the shoulders, the head (when drawn: the Bagman suit's bag).
// With 0.6.4's parts (body_limbs) most of them were not his body at all.
struct BindJoint {
    const char* name;
    float p[3];
};
const BindJoint kBind[] = {
    {"UpperArm", {21.4431f, 5.2876f, 139.6083f}}, {"ForeTwist", {36.1561f, 5.1392f, 124.9131f}},
    {"Hand", {52.2388f, 0.3594f, 108.7808f}},     {"Finger21", {61.6412f, -3.4713f, 97.5388f}},
    {"Thigh", {9.4087f, 3.6787f, 94.3109f}},      {"Calf", {23.9294f, 5.1008f, 54.6063f}},
    {"Foot", {39.3939f, 9.4776f, 12.4254f}},      {"Toe0Nub", {41.9683f, -12.1979f, 2.9646f}},
    {"Clavicle", {4.8738f, 8.3173f, 144.9343f}},  {"Pelvis", {-0.0106f, 3.6787f, 94.3109f}},
    {"Neck", {-0.0106f, 4.3754f, 152.7613f}},     {"HeadNub", {-0.0107f, 2.9176f, 184.2834f}},
};
struct WorstVertex {
    const char* what;
    float p[3];
    float k;  // its distance from the nearest part over that part's radius
};
const WorstVertex kWorst[] = {
    {"clavicle L (endofearth)", {22.15f, 7.52f, 151.81f}, 1.087f},
    {"foot L (endofearth)", {40.06f, 17.46f, 0.85f}, 1.050f},
    {"forearm L (endofearth)", {39.54f, -3.01f, 120.88f}, 1.064f},
    {"hand L (bigtime)", {56.94f, -11.09f, 98.94f}, 0.981f},
    {"shin L (endofearth)", {31.97f, 17.62f, 45.32f}, 1.105f},
    {"thigh L (endofearth)", {19.23f, -7.43f, 78.61f}, 1.027f},
    {"torso (endofearth)", {15.96f, -7.98f, 133.43f}, 1.114f},
    {"upper arm L (endofearth)", {25.00f, 12.98f, 145.72f}, 0.950f},
    {"head (bagman)", {-10.61f, -9.59f, 183.25f}, 1.095f},
};
Vec3 bind_at(const char* name, bool right) {
    for (const BindJoint& j : kBind) {
        if (std::strcmp(j.name, name) == 0) return Vec3{right && std::fabs(j.p[0]) > 0.1f ? -j.p[0] : j.p[0], j.p[1], j.p[2]};
    }
    return Vec3{0, 0, 0};
}
// warp_limbs' parts in the bind (the heel point: 4 cm under the ankle, in the bind's own frame), `old`: body_limbs' (0.6.4)
int bind_parts(WarpBody& body, bool old, bool head) {
    int n = 0;
    const auto add = [&](Vec3 a, Vec3 b, float r) {
        put3(a, body.limb[n].a);
        put3(b, body.limb[n].b);
        body.limb[n].radius = r;
        n++;
    };
    const char* ends[5][2] = {{"UpperArm", "ForeTwist"}, {"ForeTwist", "Hand"}, {"Hand", "Finger21"}, {"Thigh", "Calf"},
                              {"Calf", "Foot"}};
    const float r_new[5] = {9.0f, 6.5f, 9.0f, 12.0f, 11.0f}, r_old[5] = {5.5f, 4.5f, 4.5f, 8.0f, 6.0f};
    for (int p = 0; p < 5; p++) {
        for (int s = 0; s < 2; s++) add(bind_at(ends[p][0], s == 1), bind_at(ends[p][1], s == 1), old ? r_old[p] : r_new[p]);
    }
    add(bind_at("Pelvis", false), bind_at("Neck", false), old ? 15.0f : 18.0f);
    if (!old) {
        for (int s = 0; s < 2; s++) add(bind_at("Foot", s == 1) - Vec3{0, 0, 4.0f}, bind_at("Toe0Nub", s == 1), 10.5f);
        for (int s = 0; s < 2; s++) add(bind_at("Clavicle", s == 1), bind_at("UpperArm", s == 1), 11.0f);
    }
    if (head) add(bind_at("Neck", false), bind_at("HeadNub", false), old ? 11.0f : 15.0f);
    body.valid = true;
    body.count = n;
    return n;
}
void test_mesh() {
    // the bind's model space is the world (cm = the game's units at 100 a metre): the room (y up) turned so its up is the
    // model's +Z; the eyes 2.2 m before him (he faces -Y), level, looking at him
    const Rig rig{turn_about({1, 0, 0}, 90.0f), {0, 0, 0}, 100.0f};
    const Pose head{{0, 1.1f, 2.4f}, {0, 0, 0, 1}};
    WarpView a = view_of(rig, head, kGl, 40, false), b = view_of(rig, head, kGl, 41, false);
    double old_body = 0;
    int listed = 0;
    for (const bool with_head : {false, true}) {
        WarpBody now_parts, old_parts;
        const int n = bind_parts(now_parts, false, with_head);
        bind_parts(old_parts, true, with_head);
        check(n == (with_head ? 16 : 15), "warp_limbs' parts: 15, 16 with the head", n);
        const WarpMotion m = warp_motion(a, b, now_parts, now_parts);
        const WarpMotion mo = warp_motion(a, b, old_parts, old_parts);
        check(!m.cut && m.limbs == n && m.limbs_with_eyes == 0, "his parts given");
        for (const WorstVertex& v : kWorst) {
            const bool is_head = std::strncmp(v.what, "head", 4) == 0;
            if (is_head != with_head) continue;
            for (int s = 0; s < (is_head ? 1 : 2); s++) {
                const float w[3] = {s ? -v.p[0] : v.p[0], v.p[1], v.p[2]};
                const Truth t = truth(a, b, 0, w, w, false);
                check(t.ok, "the vertex is in view", listed);
                if (!t.ok) continue;
                const WarpSample got = warp_sample(m, 0, t.x, t.y, t.d, false);
                check(got.body >= 0.86f && std::fabs(got.body - ease(v.k)) < 0.02f, v.what, got.body);
                old_body += warp_sample(mo, 0, t.x, t.y, t.d, false).body;
                listed++;
            }
        }
    }
    std::printf("his mesh: %d farthest vertices, as his body by 0.6.4's parts on average %.2f (now all >= 0.86)\n", listed,
                listed ? old_body / listed : 0.0);
    check(listed == 17 && old_body / listed < 0.3, "0.6.4's parts left most of them to the world", old_body / listed);
}

// 3. STALE LIMBS: a limb that leapt more than 0.9 m against the eyes in a frame, or has no last frame (the parts' count
// changed, the last frame had no body, its end not finite), moves with the eyes: no motion of its own (a cut for that limb)
// where 0.6.4 gave the still world's (metres on a swing) or left his whole body out.
void test_stale() {
    Rig then{random_turn(2.0f), {100, -50, 30}, 100};
    Rig now = then;
    now.at = then.at + quest::rotate(then.turn, Vec3{250, 0, 0});  // 2.5 m in a frame, to the side
    const Pose head{{0, 1.6f, 0}, random_turn(0.5f)};
    WarpView a = view_of(then, head, kGl, 50, false), b = view_of(now, head, kGl, 51, false);
    const Vec3 ea{0.1f, -0.3f, -0.35f}, eb{0.15f, -0.3f, -0.6f}, leap{1.5f, 0.0f, 0.0f};
    const auto at = [&](const Rig& r, Vec3 l) { return r.to_world(head.position + quest::rotate(head.orientation, l)); };
    WarpBody bt, bn;
    bt.valid = bn.valid = true;
    bt.count = bn.count = 1;
    put3(at(then, ea + leap), bt.limb[0].a);
    put3(at(then, eb + leap), bt.limb[0].b);
    put3(at(now, ea), bn.limb[0].a);
    put3(at(now, eb), bn.limb[0].b);
    bt.limb[0].radius = bn.limb[0].radius = 6.5f;
    WarpMotion m = warp_motion(a, b, bt, bn);
    bool none = true;
    for (int k = 0; k < 3; k++) none = none && m.limb_da[0][k] == 0.0f && m.limb_db[0][k] == 0.0f;
    check(!m.cut && m.limbs == 1 && m.limbs_with_eyes == 1 && none, "a limb that leapt 1.5 m: given, with no motion of its own");
    double worst = 0, world = 1e9;
    for (int f = 0; f <= 4; f++) {
        const Vec3 l = ea + (eb - ea) * (f * 0.25f) + Vec3{0, 0.04f, 0};
        float w[3];
        put3(at(now, l), w);
        double n[3];
        if (!ndc_of(b, 0, w, n)) continue;
        const float d = float(n[2] * 0.5 + 0.5);
        const WarpSample got = warp_sample(m, 0, float(n[0]), float(n[1]), d, false);
        const WarpSample wo = world_only(m, 0, float(n[0]), float(n[1]), d, false);
        worst = std::max(worst, double(std::max(std::fabs(got.motion[0]), std::fabs(got.motion[1]))));
        world = std::min(world, double(std::max(std::fabs(wo.motion[0]), std::fabs(wo.motion[1]))));
    }
    std::printf("a leapt limb: its pixels' motion %.6f (moves with the eyes); the still world's would be %.3f at least\n",
                worst, world);
    check(worst < 1e-4, "a leapt limb's pixels move with the eyes", worst);
    check(world > 0.2, "(the world's motion for them would be large)", world);
    // no last frame for it: the parts' count changed, the last frame had none, its end not finite
    WarpBody three = bn;
    three.count = 3;
    for (int i = 1; i < 3; i++) three.limb[i] = bn.limb[0];
    m = warp_motion(a, b, bn, three);
    check(m.limbs == 3 && m.limbs_with_eyes == 3, "the parts' count changed: all given, moving with the eyes");
    WarpBody gone;
    m = warp_motion(a, b, gone, bn);
    check(m.limbs == 1 && m.limbs_with_eyes == 1, "no body last frame: given, moving with the eyes");
    WarpBody bad = bn;
    bad.limb[0].a[1] = NAN;
    m = warp_motion(a, b, bad, bn);
    check(m.limbs == 1 && m.limbs_with_eyes == 1, "last frame's end not finite: moving with the eyes");
    m = warp_motion(a, b, bn, bad);
    check(m.limbs == 0, "this frame's end not finite: left out");
    // a limb that moved 0.5 m against the eyes (a fast punch at 36 a second) keeps its own motion
    WarpBody punch = bn;
    put3(at(then, ea + Vec3{0, 0, 0.5f}), punch.limb[0].a);
    put3(at(then, eb + Vec3{0, 0, 0.5f}), punch.limb[0].b);
    m = warp_motion(a, b, punch, bn);
    check(m.limbs == 1 && m.limbs_with_eyes == 0 && std::fabs(m.limb_da[0][2]) > 40.0f, "a punch of 0.5 m keeps its motion");
}

// 4. THE EYES' COLUMNS (session 25): the scene drawn once sw dots wide, each eye handed its columns x0..x1 only and the
// depth copied of the same columns. warp_columns' base_to_clip: a place's column in the whole picture is the one it has
// in the eye's part, and the world's motion read from the copy of those columns is right. With the whole picture's
// base_to_clip (the columns left out) it is not.
struct ColumnScene {
    Mat4 full, inv_full;  // the whole picture's (now's base space to clip, and back)
    int x0 = 0, x1 = 0, sw = 0;
    float n[3] = {}, c = 0;  // the world: a sloping floor n.p = c in now's base space
};
bool column_hit(const ColumnScene& s, float u, float v, float hit[3], float& d) {
    const float col = float(s.x0) + u * float(s.x1 - s.x0);
    const float xf = 2.0f * col / float(s.sw) - 1.0f, yf = 2.0f * v - 1.0f;
    double p[2][3];
    for (int k = 0; k < 2; k++) {
        double h[4];
        const float q[3] = {xf, yf, k ? 1.0f : -1.0f};
        project(s.inv_full, q, h);
        for (int i = 0; i < 3; i++) p[k][i] = h[i] / h[3];
    }
    const double dn = s.n[0] * (p[1][0] - p[0][0]) + s.n[1] * (p[1][1] - p[0][1]) + s.n[2] * (p[1][2] - p[0][2]);
    const double t = (s.c - (s.n[0] * p[0][0] + s.n[1] * p[0][1] + s.n[2] * p[0][2])) / dn;
    if (!(std::fabs(dn) > 1e-9) || t <= 0 || t >= 1) return false;
    for (int i = 0; i < 3; i++) hit[i] = float(p[0][i] + (p[1][i] - p[0][i]) * t);
    double c4[4];
    project(s.full, hit, c4);
    d = float(c4[2] / c4[3] * 0.5 + 0.5);
    return true;
}
float column_depth(void* ctx, float u, float v) {
    float hit[3], d = 1;
    return column_hit(*static_cast<ColumnScene*>(ctx), u, v, hit, d) ? d : 1.0f;
}
void test_columns() {
    // warp_columns alone: a place's NDC in the part, back to the whole picture's dots, is its column there
    {
        Rig r{random_turn(1), {0, 0, 0}, 100};
        WarpView v = view_of(r, Pose{{0, 1.6f, 0}, {0, 0, 0, 1}}, kGame, 1, true);
        double worst = 0;
        for (int k = 0; k < 2000; k++) {
            const int sw = 2544, x0 = int(rnd(0, 400)), x1 = x0 + 2044;
            const Mat4 part = warp_columns(v.base_to_clip[k & 1], x0, x1, sw);
            const float q[3] = {rnd(-300, 300), rnd(-300, 300), rnd(100, 900)};
            double cf[4], cp[4];
            project(v.base_to_clip[k & 1], q, cf);
            project(part, q, cp);
            if (cf[3] < 1) continue;
            const double col_full = (cf[0] / cf[3] + 1) * 0.5 * sw, col_part = x0 + (cp[0] / cp[3] + 1) * 0.5 * (x1 - x0);
            worst = std::max({worst, std::fabs(col_full - col_part), std::fabs(cf[1] / cf[3] - cp[1] / cp[3]) * 1000,
                              std::fabs(cf[2] / cf[3] - cp[2] / cp[3]) * 1000, std::fabs(cf[3] - cp[3])});
        }
        check(worst < 0.01, "warp_columns: the same column in the part as in the whole picture (rows, depth, w kept)", worst);
        const Mat4 same = warp_columns(v.base_to_clip[0], 0, 2544, 2544);
        bool eq = true;
        for (int i = 0; i < 16; i++) eq = eq && std::fabs(same.m[i] - v.base_to_clip[0].m[i]) < 1e-6f;
        check(eq, "warp_columns: all the columns is the whole picture");
    }
    // the motion read from the columns' depth copy (warp_pixel, a 96 x 96 motion image an eye)
    double worst = 0, worst_wrong = 0, worst_place = 0;
    long n = 0;
    for (int it = 0; it < 6; it++) {
        Rig then{random_turn(2.0f), {rnd(-300, 300), rnd(-300, 300), rnd(-300, 300)}, 100};
        Rig now = then;
        now.turn = then.turn * turn_about({rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}, 2.0f);
        now.at = then.at + unit_of({rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}) * 100.0f;
        const Pose head{{0, 1.6f, 0}, turn_about({1, 0, 0}, -25.0f)};  // looking down a little
        const Pose head2{head.position + Vec3{0.01f, 0, 0}, head.orientation * turn_about({0, 1, 0}, 2.0f)};
        WarpView a = view_of(then, head, kGl, 60, false), b = view_of(now, head2, kGl, 61, false);
        WarpView ap = a, bp = b;  // the eyes' parts
        const int sw = 2544, cols[2][2] = {{180, 2224}, {320, 2364}};
        for (int e = 0; e < 2; e++) {
            ap.base_to_clip[e] = warp_columns(a.base_to_clip[e], cols[e][0], cols[e][1], sw);
            bp.base_to_clip[e] = warp_columns(b.base_to_clip[e], cols[e][0], cols[e][1], sw);
        }
        const WarpMotion m = warp_motion(ap, bp, {}, {}), wrong = warp_motion(a, b, {}, {});
        check(!m.cut && !wrong.cut, "the columns: no cut");
        Mat4 inv_wb;
        invert(b.world_to_base, inv_wb);
        for (int e = 0; e < 2; e++) {
            ColumnScene s;
            s.full = b.base_to_clip[e];
            invert(s.full, s.inv_full);
            s.x0 = cols[e][0], s.x1 = cols[e][1], s.sw = sw;
            const Vec3 nn = unit_of({0, 1, 0.3f});
            put3(nn, s.n);
            s.c = -160.0f;
            const int W = 96, H = 96;
            for (int j = 0; j < H; j++) {
                for (int i = 0; i < W; i++) {
                    const float fx = i + 0.5f, fy = j + 0.5f;
                    float hit[3], d;
                    if (!column_hit(s, fx / W, fy / H, hit, d)) continue;
                    // (only where the corners see the floor too: the corners of a pixel are no business here)
                    const WarpSample got = warp_pixel(m, e, fx, fy, float(W), float(H), false, column_depth, &s);
                    const WarpSample bad = warp_pixel(wrong, e, fx, fy, float(W), float(H), false, column_depth, &s);
                    double wh[4];
                    project(inv_wb, hit, wh);
                    const float w[3] = {float(wh[0]), float(wh[1]), float(wh[2])};
                    const Truth t = truth(ap, bp, e, w, w, false);
                    if (!t.ok) continue;
                    // the place's NDC in the eye's part is the pixel's own (the copy's columns are the part's)
                    worst_place = std::max({worst_place, double(std::fabs(t.x - (fx / W * 2 - 1))),
                                            double(std::fabs(t.y - (fy / H * 2 - 1)))});
                    worst = std::max(worst, err_xy(got.motion, t.motion));
                    worst_wrong = std::max(worst_wrong, err_xy(bad.motion, t.motion));
                    n++;
                }
            }
        }
    }
    std::printf("the eyes' columns: %ld pixels; a place's NDC in the part off the pixel's by %.6f; the motion %.6f off "
                "(with the whole picture's base_to_clip: %.4f)\n", n, worst_place, worst, worst_wrong);
    check(n > 2000, "the columns: the floor seen", double(n));
    check(worst_place < 1e-4, "the columns: the depth copy's texel and the part's NDC are the same place", worst_place);
    check(worst < 1e-3, "the columns: the world's motion read from the columns' depth is right", worst);
    check(worst_wrong > 0.01, "(the whole picture's base_to_clip with the columns' depth would be wrong)", worst_wrong);
}

// 5. HIS LIMBS' EDGES: the motion image (420 x 440 an eye) and the depth copy (half the picture) are coarser than the
// picture. A motion pixel whose middle sees the world past his hand but whose corner sees the hand takes the hand's motion
// and the nearest such corner's depth (0.6.4: the world's: a band round his silhouette torn by the swing).
struct BallScene {
    Mat4 clip, inv;    // now's base space to the eye's clip, and back
    float c[3] = {};   // his fist (now's base space), carried by the eyes
    float r = 0;
    float wall = 0;    // the world: a wall at base z = wall
};
bool ball_ray(const BallScene& s, float u, float v, float& d, bool& on_ball) {
    double p[2][3];
    for (int k = 0; k < 2; k++) {
        double h[4];
        const float q[3] = {2 * u - 1, 2 * v - 1, k ? 1.0f : -1.0f};
        project(s.inv, q, h);
        for (int i = 0; i < 3; i++) p[k][i] = h[i] / h[3];
    }
    double dir[3], oc[3];
    for (int i = 0; i < 3; i++) dir[i] = p[1][i] - p[0][i], oc[i] = p[0][i] - s.c[i];
    const double A = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
    const double B = 2 * (oc[0] * dir[0] + oc[1] * dir[1] + oc[2] * dir[2]);
    const double C = oc[0] * oc[0] + oc[1] * oc[1] + oc[2] * oc[2] - double(s.r) * s.r;
    const double disc = B * B - 4 * A * C;
    double t = -1;
    on_ball = false;
    if (disc >= 0) {
        t = (-B - std::sqrt(disc)) / (2 * A);
        on_ball = t > 0;
    }
    if (!on_ball) t = (s.wall - p[0][2]) / dir[2];
    if (!(t > 0 && t < 1)) return false;
    float hit[3];
    for (int i = 0; i < 3; i++) hit[i] = float(p[0][i] + dir[i] * t);
    double c4[4];
    project(s.clip, hit, c4);
    d = float(c4[2] / c4[3] * 0.5 + 0.5);
    return true;
}
float ball_depth(void* ctx, float u, float v) {
    float d = 1;
    bool on = false;
    return ball_ray(*static_cast<BallScene*>(ctx), u, v, d, on) ? d : 1.0f;
}
void test_edges() {
    Rig then{random_turn(2.0f), {50, 20, -40}, 100};
    Rig now = then;
    now.at = then.at + Vec3{0, 0, 200};  // 2 m in a frame, straight back
    const Pose head{{0, 1.6f, 0}, {0, 0, 0, 1}};
    WarpView a = view_of(then, head, kGl, 70, false), b = view_of(now, head, kGl, 71, false);
    // his fist 45 cm ahead, carried by the eyes: a part of 6 cm radius whose ends meet
    const Vec3 fist_l{0.05f, -0.05f, -0.45f};
    WarpBody body;
    body.valid = true;
    body.count = 1;
    put3(now.to_world(head.position + fist_l), body.limb[0].a);
    put3(now.to_world(head.position + fist_l), body.limb[0].b);
    body.limb[0].radius = 6.0f;
    WarpBody body_then = body;
    put3(then.to_world(head.position + fist_l), body_then.limb[0].a);
    put3(then.to_world(head.position + fist_l), body_then.limb[0].b);
    const WarpMotion m = warp_motion(a, b, body_then, body);
    check(!m.cut && m.limbs == 1 && m.limbs_with_eyes == 0, "the fist given");
    BallScene s;
    s.clip = b.base_to_clip[0];
    invert(s.clip, s.inv);
    put3(fist_l * 100.0f, s.c);  // (base space: the head's frame in units; view_of's GL axes keep the signs)
    s.r = 6.0f;
    s.wall = -800.0f;
    const int W = 96, H = 96;
    long edge = 0, inner = 0, world = 0;
    double worst_edge = 0, worst_inner = 0, worst_world = 0, worst_depth = 0;
    for (int j = 0; j < H; j++) {
        for (int i = 0; i < W; i++) {
            const float fx = i + 0.5f, fy = j + 0.5f;
            float dc = 1;
            bool on_c = false;
            if (!ball_ray(s, fx / W, fy / H, dc, on_c)) continue;
            bool corner_on = false;
            float nearest = 2;
            for (int k = 0; k < 4; k++) {
                float dk = 1;
                bool on = false;
                ball_ray(s, (fx + ((k & 1) ? 0.5f : -0.5f)) / W, (fy + ((k & 2) ? 0.5f : -0.5f)) / H, dk, on);
                if (on) corner_on = true, nearest = std::min(nearest, dk);
            }
            const WarpSample got = warp_pixel(m, 0, fx, fy, float(W), float(H), false, ball_depth, &s);
            const double mv = std::max(std::fabs(got.motion[0]), std::fabs(got.motion[1]));
            if (on_c) {
                inner++;
                worst_inner = std::max(worst_inner, mv);  // (carried by the eyes: no motion)
            } else if (corner_on) {
                edge++;
                worst_edge = std::max(worst_edge, mv + (got.body > 0.999f ? 0.0 : 1.0));
                worst_depth = std::max(worst_depth, double(std::fabs(got.depth - nearest)));
            } else {
                world++;
                const WarpSample wo = world_only(m, 0, fx / W * 2 - 1, fy / H * 2 - 1, dc, false);
                worst_world = std::max({worst_world, double(std::fabs(got.motion[0] - wo.motion[0])),
                                        double(std::fabs(got.motion[1] - wo.motion[1]))});
            }
        }
    }
    std::printf("his fist's edges: %ld pixels on it (motion %.6f), %ld at its edge (%.6f, depth %.6f off the nearest "
                "corner's), %ld of the world (%.6f off the world's)\n", inner, worst_inner, edge, worst_edge, worst_depth,
                world, worst_world);
    check(inner > 20 && edge > 8 && world > 1000, "the fist, its edge and the world are all seen", double(edge));
    check(worst_inner < 1e-4, "on his fist: its motion (carried by the eyes)", worst_inner);
    check(worst_edge < 1e-4, "at its edge: the fist's motion, all of it", worst_edge);
    check(worst_depth < 1e-6, "at its edge: the nearest corner's depth", worst_depth);
    check(worst_world < 1e-5, "past it: the world's motion", worst_world);
}

// 6. SPACEWARP BY ITSELF (Auto): on when the frames are heavy; once on, off only after 20 s and 5 s light in a row.
int old_auto_switches(const double* work, int n, double dt, double period) {  // 0.6.4's wanted(), for the comparison
    bool on = false;
    double since = -1, mean = 0;
    int switches = 0;
    for (int i = 0; i < n; i++) {
        const double now = i * dt;
        if (since < 0) {
            since = now;
            mean = work[i];
            continue;
        }
        mean += (std::min(work[i], 0.05) - mean) * 0.04;
        if (!on && now - since > 1.0 && mean > period * 0.92) on = true, since = now, switches++;
        else if (on && now - since > 5.0 && mean < period * 0.70) on = false, since = now + 4.0, switches++;
    }
    return switches;
}
void test_auto() {
    const double period = 1.0 / 72.0, dt = 1.0 / 36.0;
    WarpAuto a;
    a.step(0, 20.0, period);  // a load's hitch as the first sample
    check(a.mean <= 0.05 && !a.on, "Auto: the first sample is capped at 50 ms", a.mean);
    // heavy frames (25 ms) for a minute: on after about a second, once
    a.reset();
    int ons = 0, offs = 0;
    double t_on = -1;
    for (int i = 0; i < 36 * 60; i++) {
        const int c = a.step(i * dt, 0.025, period);
        if (c == 1 && t_on < 0) t_on = i * dt;
        ons += c == 1, offs += c == 2;
    }
    check(a.on && ons == 1 && offs == 0 && t_on > 1.0 && t_on < 2.0, "Auto: heavy frames: on after a second, once", t_on);
    // frames that hover about the line for two minutes: 2.5 s at 9 ms, 2.5 s at 14 ms
    std::vector<double> hover(36 * 120);
    for (size_t i = 0; i < hover.size(); i++) hover[i] = std::fmod(i * dt, 5.0) < 2.5 ? 0.009 : 0.014;
    a.reset();
    ons = offs = 0;
    for (size_t i = 0; i < hover.size(); i++) {
        const int c = a.step(i * dt, hover[i], period);
        ons += c == 1, offs += c == 2;
    }
    const int old_sw = old_auto_switches(hover.data(), int(hover.size()), dt, period);
    std::printf("Auto, frames hovering about the line for 2 minutes: switched %d times (0.6.4: %d)\n", ons + offs, old_sw);
    check(ons == 1 && offs == 0, "Auto: frames hovering about the line: on once, no coming and going", ons + offs);
    // light frames for good (8 ms) after 3 s of heavy ones: off, but only after 20 s on and 5 s light in a row
    a.reset();
    t_on = -1;
    double t_off = -1, t_again = -1;
    for (int i = 0; i < 36 * 60; i++) {
        const double now = i * dt;
        const double work = now < 3.0 ? 0.025 : now < 40.0 ? 0.008 : 0.025;
        const int c = a.step(now, work, period);
        if (c == 1 && t_on < 0) t_on = now;
        else if (c == 2 && t_off < 0) t_off = now;
        else if (c == 1 && t_off >= 0 && t_again < 0) t_again = now;
    }
    std::printf("Auto, heavy then light for good: on at %.1f s, off at %.1f s, on again at %.1f s\n", t_on, t_off, t_again);
    check(t_on > 0 && t_off >= t_on + WarpAuto::kAutoHoldOn && t_off >= 3.0 + WarpAuto::kAutoLowFor,
          "Auto: off only after 20 s on and 5 s light", t_off);
    check(t_off < t_on + WarpAuto::kAutoHoldOn + 1.0, "Auto: off once both hold", t_off);
    check(t_again >= 40.0 && t_again < 42.0, "Auto: heavy again: on again after a second", t_again);
    // and not on again within 5 s of an off
    a.reset();
    double off_at = -1, on2 = -1;
    for (int i = 0; i < 36 * 60; i++) {
        const double now = i * dt;
        const double work = now < 3.0 ? 0.025 : (off_at < 0 ? 0.008 : 0.025);
        const int c = a.step(now, work, period);
        if (c == 2 && off_at < 0) off_at = now;
        else if (c == 1 && off_at >= 0 && on2 < 0) on2 = now;
    }
    check(off_at > 0 && on2 >= off_at + 5.0 && on2 < off_at + 6.0, "Auto: not on again for 5 s after an off", on2 - off_at);
}
}  // namespace

Mat4 lens_of(const WarpView& v, int e) {  // base_to_clip is P T(-the eye's place): P alone
    Mat4 p = v.base_to_clip[e];
    // T's column: what is left of column 3 once P's own (0, 0, b, 0) is out; w's and z's rows tell b (w of a place: s z)
    p.at(0, 3) = p.at(1, 3) = p.at(3, 3) = 0;
    return p;
}
WarpView next_of(const WarpView& v) {
    WarpView n = v;
    n.frame++;
    return n;
}

// 0.6.6: another frustum than last frame's (gl/scene_size.h SpareView: 6 and 13 degrees to spare, twice a turn): a cut, no
// motion and no movement of the room given. One a rounding wider or narrower (the columns handed over a dot aside, the
// projection split from another matrix): no cut, and the motion is last frame's view through THIS frame's frustum: a still
// world seen by a still head has none.
void frustum_changes() {
    double worst_still = 0, worst = 0, without = 0;
    int cuts = 0;
    for (int it = 0; it < 600; it++) {
        // (the change: one of the spare's, or within a rounding)
        const bool big = it % 4 == 3;
        const float d = big ? 0.06f : 0.002f;
        const Rig room{random_turn(3.0f), {rnd(-500, 500), rnd(-500, 500), rnd(-500, 500)}, 100};
        const Pose head{{0, 1.6f, 0}, random_turn(1.0f)};
        const bool still = it % 2 == 0;
        const Pose head2 = still ? head : Pose{head.position, head.orientation * turn_about({0, 1, 0}, rnd(-6, 6))};
        const float* axis = it % 3 ? kGame : kGl;
        WarpView a = view_of(room, head, axis, 40, axis[1] < 0), b = view_of(room, head2, axis, 41, axis[1] < 0);
        WarpView a_now = a;  // last frame's view through this frame's frustum: the truth
        for (int e = 0; e < 2; e++) {
            Mat4 wide = Mat4::identity(), narrow = Mat4::identity();
            wide.at(0, 0) = rnd(0.8f, 1.0f), wide.at(1, 1) = rnd(0.8f, 1.0f), wide.at(0, 2) = rnd(-.05f, .05f);
            narrow = wide;
            narrow.at(0, 0) *= big ? 1 + d : 1 + rnd(-d, d);
            narrow.at(1, 1) *= big ? 1 + d : 1 + rnd(-d, d);
            // (view_of's projection is at the end of base_to_clip: the eye's place out of it leaves the lens)
            a.lens_valid = b.lens_valid = true;
            a.lens[e] = wide * lens_of(a, e);
            b.lens[e] = narrow * lens_of(b, e);
            a_now.base_to_clip[e] = narrow * a.base_to_clip[e];
            a.base_to_clip[e] = wide * a.base_to_clip[e];
            b.base_to_clip[e] = narrow * b.base_to_clip[e];
        }
        WarpView a_old = a;
        a_old.lens_valid = false;
        const WarpMotion m = warp_motion(a, b, {}, {}), old = warp_motion(a_old, b, {}, {});
        if (big) {
            check(m.cut && m.lens_cut && !m.delta_valid && m.limbs == 0, "another frustum: a cut, nothing given");
            const WarpSample s = warp_sample(m, it & 1, rnd(-.9f, .9f), rnd(-.9f, .9f), rnd(0.1f, 0.999f), axis[1] < 0);
            check(s.motion[0] == 0 && s.motion[1] == 0 && s.motion[2] == 0, "and its motion image is of nothing", s.motion[0]);
            check(!warp_motion(b, next_of(b), {}, {}).cut, "the frame after it, the same frustum: motion again");
            cuts++;
            continue;
        }
        check(!m.cut, "a rounding is no cut");
        for (int k = 0; k < 20; k++) {
            const Vec3 at = room.to_world(head2.position + quest::rotate(head2.orientation, Vec3{rnd(-.8f, .8f), rnd(-.8f, .8f), -1.0f} * rnd(0.4f, 60.0f)));
            const float p[3] = {at.x, at.y, at.z};
            const int e = k & 1;
            const Truth t = truth(a_now, b, e, p, p, axis[1] < 0);
            if (!t.ok) continue;
            const double err = err_xy(world_only(m, e, t.x, t.y, t.d, axis[1] < 0).motion, t.motion);
            (still ? worst_still : worst) = std::max(still ? worst_still : worst, err);
            if (still) {
                check(std::fabs(t.motion[0]) < 1e-3 && std::fabs(t.motion[1]) < 1e-3, "(the truth of a still world is none)", t.motion[0]);
                without = std::max(without, err_xy(world_only(old, e, t.x, t.y, t.d, axis[1] < 0).motion, t.motion));
            }
        }
    }
    check(cuts == 150, "(every fourth)", cuts);
    std::printf("the frustum changing: %d cuts; a rounding's: a still world's motion %.6f off none, a turn's %.6f off (without "
                "the lens: %.5f)\n", cuts, worst_still, worst, without);
    check(worst_still < 2e-3 && worst < 4e-3, "a frustum change is no movement of the world", worst_still);
    check(without > worst_still * 1.5, "(taken as movement without the lens)", without);
}

// ---- 1.0.1 (item 107, vr/warp_jump.h): a jump of the room through the city is no movement ---------------------------
// He plays at 36 pictures a second: his head 1.7 m up and up to 2 m off the room's middle, looking about at up to 600
// degrees a second; the room carried by his swing and turned about his head by the stick. What SpaceWarp::frame asks.
struct Play {
    WarpJump jump;
    WarpView then;
    long frame = 100;
    Vec3 at{0, 0, 0};    // his head in the city, metres
    float yaw = 0;       // the room's, degrees
    float look = 0;
    Vec3 head{1.4f, 1.7f, -1.4f};
    int cuts = 0;        // warp_motion's own
    int picture(Vec3 move, float turn_deg, float look_deg = 0) {
        at = at + move;
        yaw += turn_deg;
        look += look_deg;
        Rig r;
        r.turn = turn_about({0, 1, 0}, yaw);
        r.scale = 100;
        r.at = at * 100.0f - quest::rotate(r.turn, head * 100.0f);
        const WarpView now = view_of(r, Pose{head, turn_about({0.2f, 1, 0}, look)}, kGame, frame++, true);
        const WarpMotion m = warp_motion(then, now, {}, {});
        cuts += m.cut ? 1 : 0;
        const int why = jump.look(m, now);
        then = now;
        return why;
    }
};
void test_jumps() {
    const float dt = 1.0f / 36;
    int wrong = 0, turned = 0, pictures = 0;
    for (int run = 0; run < 40; run++) {  // swings, dives to 60 m/s, landings, walls, webs that pull at once (up to 25 m/s more)
        Play p;
        Vec3 v{0, 0, 0};
        for (int i = 0; i < 400; i++) {
            v = v + Vec3{rnd(-60, 60), rnd(-60, 60), rnd(-60, 60)} * dt;
            if (i % 50 == 20) v = v + unit_of({rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)}) * 25.0f;
            if (i % 90 == 70) v = Vec3{0, 0, 0};
            if (quest::length(v) > 60) v = unit_of(v) * 60.0f;
            const float late = i % 37 == 36 ? 2.0f : 1.0f;  // a picture that came a display or two too late
            const float stick = i % 200 < 120 ? rnd(-1, 1) * 344 * dt : 344 * dt * (i % 200 > 121 ? late : 1.0f);
            const int why = p.picture(v * (dt * late), stick, rnd(-1, 1) * 400 * dt);
            wrong += why == kCutStep ? 1 : 0;
            turned += why == kCutTurn ? 1 : 0;
            pictures++;
        }
    }
    std::printf("jumps: %d pictures of play: %d taken for a placing, %d for a snap turn\n", pictures, wrong, turned);
    check(wrong == 0 && turned == 0, "his play is no jump", wrong + turned);
    for (const float deg : {15.0f, 22.5f, 30.0f, 45.0f, 90.0f, -15.0f, -45.0f}) {
        for (const float speed : {0.0f, 8.0f, 45.0f}) {
            Play p;
            const Vec3 go = Vec3{0.6f, 0, -0.8f} * (speed * dt);
            for (int i = 0; i < 5; i++) check(p.picture(go, 0, 3) < 0, "before a snap turn: none");
            const int own = p.cuts;
            const int why = p.picture(go, deg, 3);
            check(why == kCutTurn || p.cuts > own, "a snap turn is marked", deg);
            check(why != kCutStep, "a turn about his head is no step", deg);
            for (int i = 0; i < 5; i++) check(p.picture(go, 0, 3) < 0, "after a snap turn: none");
        }
    }
    for (const float far : {1.3f, 2.0f, 3.5f}) {
        for (const float speed : {0.0f, 4.0f, 9.0f}) {
            Play p;
            const Vec3 go = Vec3{0, -0.5f, -0.8660254f} * (speed * dt);
            for (int i = 0; i < 5; i++) p.picture(go, 0);
            check(p.picture(go + Vec3{far, 0, 0}, 0) == kCutStep, "a placing is marked", far);
            for (int i = 0; i < 5; i++) check(p.picture(go, 0) < 0, "after a placing: none");
        }
    }
    {
        Play p;  // two in a row: the second goes through (a wrong call costs one made picture, never a run of them)
        for (int i = 0; i < 4; i++) p.picture({0, 0, 0}, 0);
        check(p.picture({1.5f, 0, 0}, 0) == kCutStep && p.picture({1.5f, 0, 0}, 0) < 0 && p.picture({1.5f, 0, 0}, 0) < 0,
              "one mark for a start, not a run of them");
        p.picture({0, 0, 0}, 0), p.picture({0, 0, 0}, 0);
        check(p.picture({0, 0, 0}, 20) == kCutTurn && p.picture({1.5f, 0, 0}, 0) < 0, "never two pictures in a row marked by this rule");
    }
    WarpView a, b;
    a.valid = b.valid = true;
    a.frame = 4, b.frame = 5;
    WarpMotion m;
    m.cut = true;
    check(warp_cut_why(a, b, m) == kCutFar, "why: over 4 m or 25 degrees");
    m.lens_cut = true;
    check(warp_cut_why(a, b, m) == kCutLens, "why: another frustum");
    b.anchor = 2;
    check(warp_cut_why(a, b, m) == kCutRecentre, "why: recentred");
    b.kind = 1;
    check(warp_cut_why(a, b, m) == kCutView, "why: another view");
    b.frame = 7;
    check(warp_cut_why(a, b, m) == kCutFirst, "why: the first after a pause");
}

// ---- 1.0.1 (item 107, option warp_edges): thin things and edges in the made pictures --------------------------------
// The sizes his headset has: a picture of 2016 dots across, its depth's copy every second dot (an edge's depth the mean of
// the four anti-aliasing looks), a motion image of 420. A post 6 m away before a wall 60 m away, his swing 0.8 m sideways
// in a picture: how many of the post's picture dots are carried on with the wall's movement. And a road under his feet,
// where nothing is an edge.
struct Look {
    const WarpView* v = nullptr;
    double x0 = 0, x1 = 0;  // the post's columns
    bool road = false;
    float depth_at(double metres) const {
        const Mat4& c = v->base_to_clip[0];
        const double z = metres * 100 * (c.at(3, 2) > 0 ? 1 : -1);
        return float((c.at(2, 2) * z + c.at(2, 3)) / (c.at(3, 2) * z) * 0.5 + 0.5);
    }
    static float of(void* ctx, float u, float v) {
        const Look& l = *static_cast<const Look*>(ctx);
        if (l.road) {  // (the eye 1.7 m over it, level; 45 degrees down at the picture's edge)
            const double down = std::fabs(std::floor(double(v) * 1056) + 0.5 - 528) / 528;
            return l.depth_at(std::min(1.7 / std::max(1e-4, down), 2000.0));
        }
        const double col = std::floor(double(u) * 1008) * 2;
        int on = 0;
        for (int s = 0; s < 4; s++) on += col + (s + 0.5) / 4 > l.x0 && col + (s + 0.5) / 4 < l.x1 ? 1 : 0;
        return (l.depth_at(6) * on + l.depth_at(60) * (4 - on)) / 4;
    }
};
void test_thin() {
    Rig r;
    r.turn = Quat{0, 0, 0, 1}, r.at = Vec3{0, 0, 0}, r.scale = 100;
    Rig moved = r;
    moved.at = Vec3{80, 0, 0};
    const Pose head{{0, 0, 0}, {0, 0, 0, 1}};
    const WarpView a = view_of(r, head, kGame, 1, false), b = view_of(moved, head, kGame, 2, false);
    const WarpMotion m = warp_motion(a, b, {}, {});
    Look l;
    l.v = &b;
    const float post = l.depth_at(6), wall = l.depth_at(60);
    for (const double wide : {3.0, 6.0, 12.0}) {
        long dots = 0, torn[2] = {}, drawn_along[2] = {}, wall_dots = 0;
        for (int k = 0; k < 400; k++) {
            l.x0 = 900 + rnd(0, 200), l.x1 = l.x0 + wide;
            for (int edges = 0; edges < 2; edges++) {
                for (int d = int(l.x0) - 8; d < int(l.x1) + 8; d++) {
                    const bool on = d + 0.5 > l.x0 && d + 0.5 < l.x1;
                    const int mx = int((d + 0.5) / 4.8);  // the motion image's dot this picture dot is carried by
                    const WarpSample s = warp_pixel(m, 0, mx + 0.5f, 220.5f, 420, 440, false, Look::of, &l, edges ? kWarpEdgeNearer : 0.0f);
                    const bool as_post = s.depth < 0.5f * (post + wall);
                    if (on) torn[edges] += as_post ? 0 : 1, dots += edges;
                    else drawn_along[edges] += as_post ? 1 : 0, wall_dots += edges;
                }
            }
        }
        std::printf("a post %.0f dots wide: %.1f %% of it torn off in the made pictures, with clean edges %.1f %% (of the wall within 8 "
                    "dots carried with it: %.1f %%, then %.1f %%)\n", wide, 100.0 * torn[0] / dots, 100.0 * torn[1] / dots,
                    100.0 * drawn_along[0] / wall_dots, 100.0 * drawn_along[1] / wall_dots);
        check(torn[0] > 0 && torn[1] * 3 < torn[0], "a thin thing stays whole with clean edges", double(torn[1]) / torn[0]);
    }
    l.road = true;
    int bent = 0, rows = 0;
    for (int y = 0; y < 440; y++) {
        const WarpSample one = warp_pixel(m, 0, 210.5f, y + 0.5f, 420, 440, false, Look::of, &l, 0);
        const WarpSample five = warp_pixel(m, 0, 210.5f, y + 0.5f, 420, 440, false, Look::of, &l, kWarpEdgeNearer);
        if (one.depth > l.depth_at(30)) continue;
        rows++;
        bent += std::memcmp(&one, &five, sizeof one) != 0 ? 1 : 0;
    }
    check(rows > 100 && bent == 0, "a road to 30 m is no edge: as before", bent);
}

int main() {
    frustum_changes();
    const float kAxes[2][3] = {{1, 1, -1 * -1.0f}, {1, -1, -1}};  // GL's view, and the game's (y flipped, looks along +z)
    double worst = 0, worst_still = 0, worst_limb = 0;
    int cases = 0;
    for (int it = 0; it < 4000; it++) {
        const float* axis = kAxes[it % 2];
        const float scale = it % 3 ? 100.0f : 60.0f;
        Rig then{random_turn(3.0f), {rnd(-500, 500), rnd(-500, 500), rnd(-500, 500)}, scale};
        Rig now = then;
        const bool still = it % 5 == 0;
        if (!still) {
            now.turn = then.turn * random_turn(0.12f);
            now.at = then.at + Vec3{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)} * (scale * 0.8f);
        }
        const Pose head_then{{rnd(-.3f, .3f), rnd(1.2f, 1.8f), rnd(-.3f, .3f)}, random_turn(1.0f)};
        const Pose head_now{head_then.position + Vec3{rnd(-.02f, .02f), rnd(-.02f, .02f), rnd(-.02f, .02f)},
                            head_then.orientation * random_turn(0.10f)};
        WarpView a = view_of(then, head_then, axis, 10, axis[1] < 0), b = view_of(now, head_now, axis, 11, axis[1] < 0);
        const Pose anchor{{rnd(-2, 2), rnd(-.5f, .5f), rnd(-2, 2)}, random_turn(3.0f)};
        a.anchor_pose = b.anchor_pose = anchor;
        WarpBody ba, bb;
        ba.valid = bb.valid = true;
        ba.count = bb.count = 1;
        // a limb in the room: moves by itself there
        const Vec3 hand_then = head_then.position + quest::rotate(head_then.orientation, Vec3{0.1f, -0.2f, -0.5f});
        const Vec3 hand_now = hand_then + Vec3{rnd(-.1f, .1f), rnd(-.1f, .1f), rnd(-.1f, .1f)};
        const Vec3 along{0.05f, -0.1f, 0.2f};
        const auto put = [](const Rig& r, Vec3 p, float out[3]) {
            const Vec3 w = r.to_world(p);
            out[0] = w.x, out[1] = w.y, out[2] = w.z;
        };
        put(then, hand_then, ba.limb[0].a);
        put(then, hand_then + along, ba.limb[0].b);
        put(now, hand_now, bb.limb[0].a);
        put(now, hand_now + along, bb.limb[0].b);
        ba.limb[0].radius = bb.limb[0].radius = 0.08f * scale;
        const WarpMotion m = warp_motion(a, b, ba, bb);
        check(!m.cut, "a plain step is no cut", it);
        if (m.cut) continue;
        for (int k = 0; k < 12; k++) {
            // a place ahead of the head, 0.5 to 300 m
            const float dist = std::exp(rnd(std::log(0.5f), std::log(300.0f)));
            const Vec3 ray = quest::rotate(head_now.orientation, Vec3{rnd(-.7f, .7f), rnd(-.7f, .7f), -1});
            const Vec3 w = now.to_world(head_now.position + ray * dist);
            const float p[3] = {w.x, w.y, w.z};
            for (int e = 0; e < 2; e++) {
                double c[4], t[4];
                project(b.base_to_clip[e] * b.world_to_base, p, c);
                project(a.base_to_clip[e] * a.world_to_base, p, t);  // last frame's whole view (W1)
                if (c[3] < 30 || t[3] < 30) continue;  // (behind the eye, or at it)
                float ndc[4];
                for (int i = 0; i < 4; i++) ndc[i] = float(c[i] / c[3]);
                double r[4] = {};
                for (int i = 0; i < 4; i++) {
                    for (int j = 0; j < 4; j++) r[i] += double(m.back[e].at(i, j)) * ndc[j];
                }
                if (r[3] < 1e-9) continue;
                const double err = std::max(std::fabs(r[0] / r[3] - t[0] / t[3]), std::fabs(r[1] / r[3] - t[1] / t[3]));
                // (near things only: the depth's own precision at 300 m is the headset's problem as well)
                worst = std::max(worst, dist < 60 ? err : 0.0);
                cases++;
            }
        }
        // the limb: its end now plus its shift is where it was, in last frame's base space
        check(m.limbs == 1, "his limb is kept", it);
        float want[3];
        {
            const float* e = ba.limb[0].a;
            for (int r = 0; r < 3; r++) {
                want[r] = a.world_to_base.at(r, 0) * e[0] + a.world_to_base.at(r, 1) * e[1] + a.world_to_base.at(r, 2) * e[2] +
                          a.world_to_base.at(r, 3);
            }
        }
        for (int i = 0; i < 3; i++) worst_limb = std::max(worst_limb, double(std::fabs(m.limb_a[0][i] + m.limb_da[0][i] - want[i])));
        // W2: the room's movement: a place of the headset's space now, where last frame's room had that place of the world
        check(m.delta_valid, "the room's movement is given", it);
        for (int k = 0; k < 4 && m.delta_valid; k++) {
            const Vec3 s{rnd(-2, 2), rnd(0, 2), rnd(-2, 2)};
            const Vec3 r = quest::rotate(quest::conjugate(anchor.orientation), s - anchor.position);
            const Vec3 r_then = then.to_room(now.to_world(r));
            const Vec3 want_s = quest::rotate(anchor.orientation, r_then) + anchor.position;
            const Vec3 got = quest::rotate(m.delta.orientation, s) + m.delta.position;
            worst_still = std::max(worst_still, double(quest::length(got - want_s)));
        }
    }
    std::printf("%d places: worst %.5f of the half picture, rig still %.5f, limb %.4f units\n", cases, worst, worst_still, worst_limb);
    check(worst < 0.004, "a still place's motion", worst);
    check(worst_still < 0.002, "the room's movement (metres)", worst_still);
    check(worst_limb < 0.3, "a limb's motion (units)", worst_limb);
    // cuts
    const float* ax = kAxes[1];
    Rig r{random_turn(1), {0, 0, 0}, 100};
    const Pose h{{0, 1.6f, 0}, {0, 0, 0, 1}};
    WarpView a = view_of(r, h, ax, 5, true);
    Rig far = r;
    far.at = Vec3{900, 0, 0};
    WarpView b = view_of(far, h, ax, 6, true);
    check(warp_motion(a, b, {}, {}).cut, "a jump of 9 m is a cut");
    b = view_of(r, h, ax, 6, true);
    check(!warp_motion(a, b, {}, {}).cut, "standing still is no cut");
    b.frame = 8;
    check(warp_motion(a, b, {}, {}).cut, "a frame missing is a cut");
    b.frame = 6;
    b.kind = 2;
    check(warp_motion(a, b, {}, {}).cut, "another view is a cut");
    b.kind = 1;
    b.anchor = 3;
    check(warp_motion(a, b, {}, {}).cut, "a recentre is a cut");
    // 0.6.5: his body in the motion, the eyes' columns, Auto
    test_swing();
    test_mesh();
    test_stale();
    test_columns();
    test_edges();
    test_auto();
    test_jumps();
    test_thin();
    std::printf(g_bad == 0 ? "ALL PASS\n" : "%d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
