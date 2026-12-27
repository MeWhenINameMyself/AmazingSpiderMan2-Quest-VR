// SPDX-License-Identifier: GPL-3.0-or-later
// gl/skin_ik.cpp (0.6.0, the whole body on the skeleton's table) on the PC, against the real table: the game's pose
// built from the table's own bind (and random animation), placed anywhere in the world; then the arms, the turn, the
// lean and crouch, the legs, the eases, the head, the limbs and the checks. Built by tools/test_ik.py (the .cpp is
// included: its solver lives in an unnamed namespace).
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
#include <string>

#include "gl/skin_ik.cpp"
#include "gl/head_cut.h"  // (1.0.0 body_parts: parts_shown, parts_drawn_hard)
#include "overlay_hand.inc"  // vr/overlay.cpp's hand, taken by tools/test_ik.py

namespace {
std::string g_last_log;
}

namespace tvr {
void logf(int, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_last_log = buf;
    std::printf("      log: %s\n", buf);
}
}  // namespace tvr

namespace {
using namespace tvr::glx::skin;

// the engine's nodes for check_palette: the test's world frames as 4x4 (column-major), or none
bool g_nodes_on = false;
float g_nodes[84][16];
unsigned g_nodes_model = 1;
}  // namespace

namespace tvr {
int player_joint_matrices(const char* const* names, int n, float (*out)[16], bool* ok, unsigned* model) {
    int read = 0;
    for (int i = 0; i < n; i++) {
        ok[i] = false;
        if (!g_nodes_on) continue;
        const int j = joint(names[i]);
        if (j < 0) continue;
        std::memcpy(out[i], g_nodes[j], 64);
        ok[i] = true;
        read++;
    }
    if (model != nullptr) *model = g_nodes_model;
    return read;
}
}  // namespace tvr

namespace {

int g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}

constexpr float kDt = 1.0f / 72.0f;
double g_now = 100.0;
long g_fr = 1000;

// ---- the game's pose: the table's bind with extra local turns, the whole model turned `yaw` about Z, scaled, moved
struct Pose {
    M3 extra[kJoints_n];
    float yaw = 0;
    float sc = 1;
    V at{1000, -2000, 50};
};
Fr g_w[kJoints_n];  // the game's world frames (rigid part; positions include the scale)
float g_tbones[kMaxPalette * 16];
float g_tout[kMaxPalette * 16];

void build(const Pose& p) {
    const Rig& r = g_rig;
    Fr a[kJoints_n];
    for (int j = 0; j < kJoints_n; j++) {
        Fr l = r.local[j];
        l.r = mul(l.r, p.extra[j]);
        a[j] = r.parent[j] >= 0 ? fmul(a[r.parent[j]], l) : Fr{mul(r.bind[j].r, p.extra[j]), r.bind[j].p};
    }
    const M3 place = axis_angle(V{0, 0, 1}, p.yaw);
    for (int j = 0; j < kJoints_n; j++) {
        g_w[j].r = mul(place, a[j].r);
        g_w[j].p = mul(place, a[j].p) * p.sc + p.at;
        // the node's matrix (with the scale)
        float* n = g_nodes[j];
        for (int c = 0; c < 3; c++) {
            const V v = col(g_w[j].r, c) * p.sc;
            n[c * 4] = v.x, n[c * 4 + 1] = v.y, n[c * 4 + 2] = v.z, n[c * 4 + 3] = 0;
        }
        n[12] = g_w[j].p.x, n[13] = g_w[j].p.y, n[14] = g_w[j].p.z, n[15] = 1;
    }
    // palette[s] = node * inverse_bind (as the engine would upload it)
    std::memset(g_tbones, 0, sizeof g_tbones);
    for (int s = 0; s < kSlots_n; s++) {
        const float* N = g_nodes[r.joint_of_slot[s]];
        const float* IB = kInverseBind[s];
        float* P = g_tbones + s * 16;
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i < 3; i++) {
                float v = 0;
                for (int k = 0; k < 3; k++) v += N[k * 4 + i] * IB[c * 3 + k];
                if (c == 3) v += N[12 + i];
                P[c * 4 + i] = v;
            }
            P[c * 4 + 3] = c == 3 ? 1.0f : 0.0f;
        }
    }
}

Targets base_targets(V view) {
    Targets t;
    t.on = true;
    put(g_w[g_rig.head].p, t.head);
    t.up[2] = 1;
    put(unit(view), t.forward);
    put(cross(unit(view), V{0, 0, 1}), t.right);
    t.scale = 100;
    t.hide_head = true;
    t.body_state = 0;
    t.lean_valid = true;
    return t;
}

// one frame: the targets, the draw; the posed frames read back from the new palette
Fr g_f[kJoints_n];
float g_fsc = 1;
bool frame(const Targets& t, int count = kSlots_n) {
    g_now += kDt;
    g_clock_override = g_now;
    begin_frame(++g_fr);
    set_targets(t);
    const bool r = pose(MeshKey{}, g_tbones, count, nullptr, nullptr, nullptr, g_tout);
#ifdef TVR_SKIN_MARKS
    // 0.6.11: his pose as it was before anything of him was hidden from the eyes (his neck closed, a part left out)
    game_frames(r ? (g_posed_n > 0 ? g_posed : g_tout) : g_tbones, g_f, g_fsc);
#else
    game_frames(r ? g_tout : g_tbones, g_f, g_fsc);
#endif
    return r;
}

bool all_finite(const float* m, int n) {
    for (int i = 0; i < n; i++) {
        if (!std::isfinite(m[i])) return false;
    }
    return true;
}

float rot_err(const M3& a, const M3& b) { return angle_of(mul(a, tr(b))); }

V hand_fingers_world(int side, const M3& r) { return mul(r, g_rig.side[side].f_l); }
V hand_back_world(int side, const M3& r) { return mul(r, g_rig.side[side].b_l); }

// a hand target: the game's hand moved by `d`, turned by `turn`, curled `c`
Hand hand_at(int side, V wrist, const M3& turn, float c) {
    Hand h;
    h.valid = true;
    put(wrist, h.wrist);
    put(mul(turn, hand_fingers_world(side, g_w[g_rig.side[side].hand].r)), h.fingers);
    put(mul(turn, hand_back_world(side, g_w[g_rig.side[side].hand].r)), h.back);
    for (float& x : h.curl) x = c;
    return h;
}

void fresh() {
    reset();
    g_fr += 100;  // a gap: everything from the game's again
}

// 1.0.0: his body's first frame after frames without it stands at once where the player has it; to see the eases from the
// game's pose, the game's pose is drawn first (body_follow off, nothing of the player's followed)
void from_the_game(Targets t) {
    t.body_follow = false;
    for (int i = 0; i < 2; i++) frame(t);
}

// Jumps in a run: a joint's step in a frame over twice the larger of the steps either side of it, plus 2 units (an
// eased motion never does that; a pose flipping round in a frame does). The head left out (hidden). `worst` and
// `where`: the largest step against its neighbours' seen.
int count_spikes(const float (*steps)[kJoints_n], int frames, int trial, float& worst, char* where) {
    int n = 0;
    for (int i = 1; i < frames; i++) {
        for (int j = 0; j < kJoints_n; j++) {
            if (g_rig.slot[j] < 0 || j == g_rig.head) continue;
            const float a = i > 1 ? steps[i - 1][j] : 0.0f;
            const float b = i + 1 < frames ? steps[i + 1][j] : 0.0f;
            const float nb = std::max(a, b), st = steps[i][j];
            const float ratio = st / (nb + 1.0f);
            if (ratio > worst) {
                worst = ratio;
                std::snprintf(where, 96, " at run %d frame %d, %s: %.2f against %.2f", trial, i, kJoints[j].name, st, nb);
            }
            if (st > 2.0f * nb + 2.0f) n++;
        }
    }
    return n;
}

// The bones' lengths: the legs his own; an arm his own or longer by the stretch (0.6.1: at most kStretchMost as a whole,
// the upper arm and the forearm in their parts of it), never shorter.
float lengths_err(const Fr* f, float sc) {
    float e = 0;
    for (const Side& s : g_rig.side) {
        const float u = len(f[s.ft].p - f[s.upper].p) / sc, w = len(f[s.hand].p - f[s.ft].p) / sc;
        const float k = (u + w) / (s.l_upper + s.l_fore);
        e = std::max({e, (1.0f - k) * 44.0f, (k - kStretchMost) * 44.0f});
        e = std::max(e, std::fabs(u - s.l_upper * (1 + (k - 1) * kUpperShare)));
        e = std::max(e, std::fabs(len(f[s.calf].p - f[s.thigh].p) - s.l_thigh * sc));
        e = std::max(e, std::fabs(len(f[s.foot].p - f[s.calf].p) - s.l_calf * sc));
    }
    return e;
}

}  // namespace

int main() {
    // ---- the table
    check(build_rig() && g_rig.ok, "the table holds together (parents first, every named joint there)");
    {
        float worst = 0;
        for (int s = 0; s < kSlots_n; s++) {
            const int j = g_rig.joint_of_slot[s];
            const Fr& b = g_rig.bind[j];
            const float* IB = kInverseBind[s];
            for (int c = 0; c < 4; c++) {
                for (int i = 0; i < 3; i++) {
                    float v = 0;
                    for (int k = 0; k < 3; k++) v += b.r.m[i][k] * IB[c * 3 + k];
                    if (c == 3) v += (i == 0 ? b.p.x : i == 1 ? b.p.y : b.p.z);
                    const float want = c == i ? 1.0f : 0.0f;
                    worst = std::max(worst, std::fabs(v - want) * (c == 3 ? 0.01f : 1.0f));
                }
            }
        }
        std::printf("      bind * inverse bind: worst %.2g (from the identity)\n", worst);
        check(worst < 1e-3f, "bind(joint) * inverse_bind(slot) is the identity for all 54 slots");
        const Side& L = g_rig.side[0];
        check(std::fabs(L.l_upper - 20.80f) < 0.02f && std::fabs(L.l_fore - 23.28f) < 0.02f &&
                  std::fabs(L.l_thigh - 42.30f) < 0.02f && std::fabs(L.l_calf - 45.14f) < 0.02f,
              "the bone lengths are the skeleton report's (20.80, 23.28, 42.30, 45.14)");
        bool signs = true;
        for (int k = 0; k < 2; k++) {
            for (int f = 1; f < 5; f++) signs = signs && g_rig.side[k].fsign[f] > 0;
        }
        check(signs, "the fingers curl about their own +Z (the report: fingers curl positive)");
        // the back of his hand: the hand joint's -Y; the first and middle fingers' hinges lie in the palm's plane
        bool palm = true;
        for (int k = 0; k < 2; k++) {
            const Side& s = g_rig.side[k];
            const M3 hb = g_rig.bind[s.hand].r;
            const V back = mul(hb, s.b_l);
            palm = palm && dot(back, -col(hb, 1)) > 0.99f;
            for (int f = 1; f <= 2; f++) palm = palm && std::fabs(dot(col(g_rig.bind[s.finger[f][0]].r, 2), back)) < 0.3f;
        }
        check(palm, "the back of his hand is his hand joint's -Y; the first two fingers' hinges lie in the palm's plane");
    }

    Pose p0;
    p0.yaw = 0.3f;
    build(p0);
    const V face0 = mul(axis_angle(V{0, 0, 1}, p0.yaw), V{0, -1, 0});

    // ---- his palette known; others not
    {
        fresh();
        Targets t = base_targets(face0);
        check(frame(t), "his palette is taken as his");
        Targets far = t;
        far.head[0] += 500;
        fresh();
        check(!frame(far), "a palette whose head slot is 5 m from his head node is not his");
        Pose big = p0;
        big.sc = 1.0f;
        build(big);
        // stretch his forearm: another character's proportions
        float saved[16];
        std::memcpy(saved, g_tbones + 21 * 16, 64);
        g_tbones[21 * 16 + 12] += 8.0f;
        fresh();
        check(!frame(base_targets(face0)), "a palette with other bone lengths is not his");
        std::memcpy(g_tbones + 21 * 16, saved, 64);
        Targets off = t;
        off.on = false;
        fresh();
        check(!frame(off), "nothing is posed with the targets off (third person)");
        check(!frame(t, 20), "a palette of 20 bones is not taken as his body");
    }

    // ---- at rest (standing, looking where he faces, no hands, no lean): the game's pose, the head hidden
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        for (int i = 0; i < 40; i++) frame(t);
        float ep = 0, er = 0;
        for (int j = 0; j < kJoints_n; j++) {
            if (g_rig.slot[j] < 0 || j == g_rig.head) continue;
            ep = std::max(ep, len(g_f[j].p - g_w[j].p));
            er = std::max(er, rot_err(g_f[j].r, g_w[j].r));
        }
        std::printf("      at rest: worst joint %.4f units, %.5f rad from the game's\n", ep, er);
        check(ep < 0.05f && er < 2e-3f, "at rest his body is the game's (to 0.05 units)");
        const float* hb = g_tout + g_rig.slot[g_rig.head] * 16;
        bool zero = true;
        for (int i = 0; i < 11; i++) zero = zero && (i % 4 == 3 || hb[i] == 0.0f);
        // 0.6.11 (neck_lid, on by default): his head's and his neck's slots both drawn into one point at his collar's
        // middle (kLid in his chest's frame), so his suit closes over the neck hole: no inside of him to see
        const Rig& rg = g_rig;
        const V lid = g_f[rg.spine2].p +
                      mul(mul(g_f[rg.spine2].r, tr(rg.bind[rg.spine2].r)), kLid - rg.bind[rg.spine2].p) * g_fsc;
        const float* nb = g_tout + rg.slot[rg.neck] * 16;
        bool nzero = true;
        for (int i = 0; i < 11; i++) nzero = nzero && (i % 4 == 3 || nb[i] == 0.0f);  // (the marks: [3] [7] [11])
        const float below = dot(g_w[rg.head].p - lid, V{0, 0, 1});
        std::printf("      neck closed: the lid %.2f units below his head joint, head slot %.3f and neck slot %.3f off it\n",
                    below, len(vec(hb + 12) - lid), len(vec(nb + 12) - lid));
        check(zero && nzero && status().head_hidden && len(vec(hb + 12) - lid) < 0.05f && len(vec(nb + 12) - lid) < 0.05f &&
                  below > 8.0f && below < 16.0f,
              "0.6.11 his head and neck slots are drawn into one point at his collar (his suit closed), status says so");
        {
            Targets open = t;
            open.neck_lid = false;  // the live fallback: 0.6.10's way
            fresh();
            build(p0);
            for (int i = 0; i < 40; i++) frame(open);
            const float* hb2 = g_tout + rg.slot[rg.head] * 16;
            const float* nb2 = g_tout + rg.slot[rg.neck] * 16;
            bool z2 = true, nz2 = true;
            for (int i = 0; i < 11; i++) z2 = z2 && (i % 4 == 3 || hb2[i] == 0.0f), nz2 = nz2 && (i % 4 == 3 || nb2[i] == 0.0f);
            check(z2 && !nz2 && len(vec(hb2 + 12) - g_w[rg.head].p) < 0.05f,
                  "neck_lid off: his head slot is pulled to the top of his neck as in 0.6.10, his neck drawn");
            fresh();
            build(p0);
            for (int i = 0; i < 40; i++) frame(t);
        }
        check(status().state == kFollowing, "status: following");
        // the read-only check against the nodes
        g_nodes_on = true;
        g_nodes_model++;
        g_check_next = 0;
        frame(t);
        check(g_last_log.find("54 of 54 slots match") != std::string::npos,
              "the palette checked against his nodes (node+0x10 * inverse bind): 54 of 54 match, logged");
        g_nodes_on = false;
    }

    // ---- the arms: a reachable target, its orientation, the twist bones, the lengths
    {
        fresh();
        Pose p = p0;
        build(p);
        for (int side = 0; side < 2; side++) {
            fresh();
            const Side& s = g_rig.side[side];
            const V sh = g_w[s.upper].p;
            const V left = cross(V{0, 0, 1}, face0);
            const V out = side == 0 ? left : -left;
            const V want = sh + face0 * 25.0f + out * 8.0f - V{0, 0, 22};
            const M3 turn = axis_angle(unit(face0), 0.6f);
            Targets t = base_targets(face0);
            t.hand[side] = hand_at(side, want, turn, 0);
            for (int i = 0; i < 40; i++) frame(t);
            const V f = unit(vec(t.hand[side].fingers)), b = unit(vec(t.hand[side].back));
            const float dw = len(g_f[s.hand].p - want);
            const float of = dot(hand_fingers_world(side, g_f[s.hand].r), f);
            const float ob = dot(hand_back_world(side, g_f[s.hand].r), b);
            std::printf("      %s arm: wrist %.3f units off, fingers %.5f, back %.5f\n", side == 0 ? "his left" : "his right",
                        dw, of, ob);
            check(dw < 0.2f, side == 0 ? "his left wrist reaches the player's" : "his right wrist reaches the player's");
            check(of > 0.999f && ob > 0.999f, "the hand is turned as the controller");
            check(lengths_err(g_f, 1) < 0.05f, "upper arm and forearm as long as the player's, in their parts");
            const V E = g_f[s.ft].p, W = g_f[s.hand].p;
            const V ft1 = g_f[s.ft1].p;
            const float off_line = len(perp(ft1 - E, unit(W - E)));
            const float along = dot(ft1 - E, unit(W - E)) / len(W - E);
            check(off_line < 0.2f && std::fabs(along - 0.5f) < 0.02f, "ForeTwist1 half way along the forearm, on it");
            const V mid = (sh + W) * 0.5f;
            check(dot(E - mid, V{0, 0, 1}) < 0, "the elbow is below the shoulder-wrist line");
            check(status().posed[side] && !status().posed[1 - side], "status: that arm (only) posed");
            // the twist bones share the hand's turn about the forearm: ForeTwist1's X still along the forearm
            check(dot(col(g_f[s.ft1].r, 0), unit(W - E)) > 0.999f && dot(col(g_f[s.ft].r, 0), unit(W - E)) > 0.999f,
                  "ForeTwist and ForeTwist1 lie along the forearm");
        }
        // too far: on the line, at full reach, finite
        fresh();
        Targets t = base_targets(face0);
        const Side& s = g_rig.side[1];
        const V want = g_w[s.upper].p + face0 * 200.0f;
        t.hand[1] = hand_at(1, want, M3{}, 0);
        for (int i = 0; i < 40; i++) frame(t);
        const V sh = g_f[s.upper].p, W = g_f[s.hand].p;
        const float on = dot(unit(W - sh), unit(want - sh));
        const float most_reach = kStretchMost * (s.l_upper + s.l_fore);
        check(all_finite(g_tout, kSlots_n * 16) && on > 0.995f && len(W - sh) > (kStraight - 0.002f) * most_reach &&
                  len(W - sh) < (kStraight + 0.002f) * most_reach,
              "a hand out of reach: the arm toward it at its longest, kStraight of its reach (the elbow not locked), no NaN");
        check(len(g_f[s.clav].p - g_w[s.clav].p) < (t.arms_always ? 8.01f : 0.01f) && rot_err(g_f[s.clav].r, g_w[s.clav].r) > 0.05f,
              "a far hand turns the clavicle toward it");
        // 1.0.3: arms always his: the hand itself is at the controller all the same, the arm as long as before; off: it stops short
        for (bool always : {true, false}) {
            for (float out : {50.0f, 85.0f, 100.0f, 200.0f}) {
                fresh();
                t = base_targets(face0);
                t.arms_always = always;
                const V to = g_w[s.upper].p + face0 * out;
                t.hand[1] = hand_at(1, to, M3{}, 0);
                for (int i = 0; i < 40; i++) frame(t);
                const float off = len(g_f[s.hand].p - to), arm = len(g_f[s.hand].p - g_f[s.upper].p);
                check(always ? off < 0.05f && arm < kStretchMost * (s.l_upper + s.l_fore) + 0.1f : (out < 65.0f) == (off < 0.05f),
                      always ? "1.0.3: a hand past the arm's reach: his hand is at the controller, the arm no longer than it was" : "1.0.3: arms_always off: a hand past the reach stops short, as before");
            }
            // a punch at 30 frames a second: the way to the hand swings on by more than the arm turns in a frame
            fresh();
            t = base_targets(face0);
            t.arms_always = always;
            float worst = 0;
            for (int i = 0; i < 60; i++) {
                const float a = i < 40 ? 0.0f : std::min(1.0f, (i - 40) / 3.0f);
                const V to = g_w[s.upper].p + (face0 * a - V{0, 0, 1} * (1.0f - a)) * 40.0f;
                t.hand[1] = hand_at(1, to, M3{}, 1);
                frame(t);
                if (i > 38) worst = std::max(worst, len(g_f[s.hand].p - to));
            }
            check(always ? worst < 0.05f : true, "1.0.3: a fast punch: his hand is at the controller in every frame of it");
        }
    }

    // ---- the ease: in and out without jumps (0.6.9's way, arms_always off; 0.6.10 below)
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        t.arms_always = false;
        const Side& s = g_rig.side[0];
        const V want = g_w[s.upper].p + face0 * 25.0f + cross(V{0, 0, 1}, face0) * 8.0f - V{0, 0, 22};
        const float dist = len(want - g_w[s.hand].p);
        float most = 0;
        V last = g_w[s.hand].p;
        for (int i = 0; i < 10; i++) frame(t);
        t.hand[0] = hand_at(0, want, M3{}, 0.5f);
        int i_reach = -1;
        for (int i = 0; i < 40; i++) {
            frame(t);
            const V now = g_f[s.hand].p;
            most = std::max(most, len(now - last));
            last = now;
            if (i_reach < 0 && len(now - want) < 0.3f) i_reach = i;
        }
        const float bound = dist * 1.5f * kDt / 0.15f * 1.25f + 0.5f;
        std::printf("      ease in: the most in a frame %.2f units (bound %.2f), reached after %d frames\n", most, bound,
                    i_reach + 1);
        check(most < bound, "the arm eases in with no jump");
        check(i_reach >= 0 && i_reach < 14, "and is there within 0.2 s");
        t.hand[0].valid = false;
        t.arms_always = false;  // (0.6.10: 0.6.9's way, the option arms_always off)
        most = 0;
        for (int i = 0; i < 30; i++) {
            frame(t);
            const V now = g_f[s.hand].p;
            most = std::max(most, len(now - last));
            last = now;
        }
        check(most < bound, "a lost hand eases out with no jump");
        check(len(g_f[s.hand].p - g_w[s.hand].p) < 0.05f && !status().posed[0], "and the arm is the game's again");
    }

    // ---- 0.6.10 (body64, arms_always; the owner: "the arms would be just, your VR arm movement"): his arms are the player's
    // in every frame his body is drawn: after a frame with no body of his, after a hand lost for long, in a fast move
    {
        const Side& s = g_rig.side[0];
        const auto run = [&](bool always, bool lose, int gap, float& first_off, float& late_off) {
            fresh();
            build(p0);
            Targets t = base_targets(face0);
            t.arms_always = always;
            const V want = g_w[s.upper].p + face0 * 25.0f + cross(V{0, 0, 1}, face0) * 8.0f - V{0, 0, 22};
            t.hand[0] = hand_at(0, want, M3{}, 0.5f);
            for (int i = 0; i < 30; i++) frame(t);
            if (lose) t.hand[0].valid = false;
            g_fr += gap;  // frames with no draw of his (his body culled, a loading, a menu)
            g_now += gap * kDt;
            frame(t);
            first_off = len(g_f[s.hand].p - want);
            for (int i = 0; i < 2 * 72; i++) frame(t);  // two seconds on
            late_off = len(g_f[s.hand].p - want);
        };
        float a0, a1, b0, b1, c0, c1, d0, d1;
        run(true, false, 10, a0, a1);
        run(true, true, 10, b0, b1);
        run(true, true, 0, c0, c1);
        const bool c_posed = status().posed[0];
        run(false, true, 0, d0, d1);
        std::printf("      arms_always: after a gap his wrist %.2f units off the hand at once; a hand lost over the gap held "
                    "%.2f off; lost two seconds %.2f off (0.6.9's way: %.1f, the game's arm)\n", a0, b0, c1, d1);
        check(a0 < 0.5f && a1 < 0.5f, "0.6.10: after frames with no body of his, his arm is on the hand at once (never eased "
                                      "in from the game's arm)");
        check(b0 < 0.5f && b1 < 0.5f, "0.6.10: a hand lost over such a gap stays held where it was, his arm on it");
        check(c0 < 0.5f && c1 < 0.5f && c_posed,
              "0.6.10: a hand lost for two seconds stays held against his head (0.6.9: the game's arm after 0.10 s)");
        check(d1 > 5.0f, "0.6.10: arms_always off keeps 0.6.9's way (a lost hand's arm the game's after 0.10 s)");
    }
    {
        // a fast move (a swing speeding up to 60 cm a frame, 43 m/s): the targets a step behind (the shadow's draw is
        // first), his palette's head slot more than 40 cm from the targets' head node; his palette still known as his
        const auto run = [&](bool always, int& known, int& frames) {
            fresh();
            Pose p = p0;
            build(p);
            Targets t = base_targets(face0);
            t.arms_always = always;
            frame(t);
            known = frames = 0;
            float speed = 0;
            for (int i = 0; i < 30; i++) {
                speed = std::min(60.0f, speed + 6.0f);
                Targets stale = base_targets(face0);  // made from the pose before this frame's
                stale.arms_always = always;
                p.at = p.at + V{speed, 0.3f * speed, 0};
                build(p);
                frames++;
                if (frame(stale)) known++;
            }
        };
        int k1, n1, k0, n0;
        run(true, k1, n1);
        run(false, k0, n0);
        std::printf("      a fast move: his palette known in %d of %d frames (0.6.9's way %d)\n", k1, n1, k0);
        check(k1 == n1, "0.6.10: in a fast move (60 cm a frame, the targets a step behind) his palette is known every frame");
        check(k0 < n0, "  (0.6.9's way lost it past 40 cm a frame: the game's pose and arms drawn)");
        // still never another's: a palette with other bones at the place his head would be
        fresh();
        Pose p = p0;
        build(p);
        Targets t = base_targets(face0);
        frame(t);
        for (int i = 1; i <= 3; i++) {
            p.at = p.at + V{30.0f, 0, 0};
            build(p);
            frame(base_targets(face0));
        }
        Targets stale = base_targets(face0);
        p.at = p.at + V{45.0f, 0, 0};
        build(p);
        float saved[16];
        std::memcpy(saved, g_tbones + 21 * 16, 64);
        g_tbones[21 * 16 + 12] += 8.0f;
        check(!frame(stale), "0.6.10: a palette with other bones' lengths where his head would be is still not his");
        std::memcpy(g_tbones + 21 * 16, saved, 64);
        Targets far = stale;
        far.head[0] += 500;
        g_fr += 10;
        g_now += 10 * kDt;
        check(!frame(far), "0.6.10: a palette 5 m off after a gap is still not his");
    }
    // ---- 1.0.1 (items 15, 16; log (12)): his palette known by his own mesh where neither the targets' head nor his speed
    // places it: a long fast fall (his body not found in 27-74 frames of a window, his collar not posed, the game's arms) and
    // his first draw of a frame in the sun's map with the targets a step behind (his shadow in the game's pose)
    {
        MeshKey his, other;
        his.pos_buffer = 7, his.elem_buffer = 8, his.count = 6000;
        other = his;
        other.pos_buffer = 9;
        const auto draw = [&](const Targets& tt, const MeshKey& k, bool eyes) {
            g_now += kDt;
            g_clock_override = g_now;
            begin_frame(++g_fr);
            set_targets(tt);
            set_draw_for_eyes(eyes);
            const bool r = pose(k, g_tbones, kSlots_n, nullptr, nullptr, nullptr, g_tout);
            set_draw_for_eyes(true);
            return r;
        };
        // a long fall: still, then 5 frames with no draw of his (no speed to go by), then 30 frames of 54 m/s (150 cm a
        // frame), the targets a step behind each frame (made from the pose before)
        const auto fall = [&](bool always, const MeshKey& k, int& known, int& frames) {
            fresh();
            Pose p = p0;
            build(p);
            Targets t = base_targets(face0);
            t.arms_always = always;
            for (int i = 0; i < 10; i++) draw(t, his, true);
            g_fr += 5;
            g_now += 5 * kDt;
            known = frames = 0;
            for (int i = 0; i < 30; i++) {
                Targets stale = base_targets(face0);
                stale.arms_always = always;
                p.at = p.at + V{0, 40.0f, -145.0f};
                build(p);
                frames++;
                if (draw(stale, k, true)) known++;
            }
        };
        int k_his, n_his, k_other, n_other, k_off, n_off;
        fall(true, his, k_his, n_his);
        const long by_mesh = status().mesh_known;
        float head_off_now[3];
        const bool head_closed = head_drawn(head_off_now);  // (the collar: gl_layer's lid waits for his head drawn closed)
        fall(true, other, k_other, n_other);
        fall(false, his, k_off, n_off);
        std::printf("      1.0.1 a long fall (150 cm a frame after a gap): his palette known in %d of %d frames by his mesh "
                    "(%ld by it alone); another mesh %d, arms_always off %d\n", k_his, n_his, by_mesh, k_other, k_off);
        check(k_his == n_his && by_mesh > 0, "1.0.1: in a long fast fall after a gap his palette is known every frame (his own "
                                             "mesh): his arms the player's (1.0.0 lost it: the game's arms)");
        check(head_closed, "1.0.1: ... and his head drawn closed at its end (item 16: his collar posed, not \"not posed yet\")");
        check(k_other == 0, "1.0.1: another mesh with his bones there is not known by a mesh of his");
        check(k_off < n_off, "1.0.1: arms_always off keeps 0.6.9's way");
        // the sun's map's draw first (a draw the eyes do not see), the targets a step behind, his head 120 cm off them and
        // off his speed: posed (his shadow his posed body, his head put back for it), and the eyes' draw after it the same
        fresh();
        Pose p = p0;
        build(p);
        Targets t = base_targets(face0);
        t.arms_always = true;
        for (int i = 0; i < 10; i++) {
            draw(t, his, false);
            set_draw_for_eyes(true);
            pose(his, g_tbones, kSlots_n, nullptr, nullptr, nullptr, g_tout);
        }
        Targets stale = base_targets(face0);
        stale.arms_always = true;
        p.at = p.at + V{120.0f, 0, 0};
        build(p);
        const bool shadow = draw(stale, his, false);
        const bool shadow_finite = all_finite(g_tout, kSlots_n * 16);
        const bool eyes = pose(his, g_tbones, kSlots_n, nullptr, nullptr, nullptr, g_tout);
        check(shadow && shadow_finite && eyes, "1.0.1: his first draw of a frame in the sun's map, the targets a step behind "
                                               "and his head 120 cm off them: posed (his shadow whole, his pose), the eyes' too");
        // never a palette of other bones' lengths, nor one far off, by his mesh
        float saved[16];
        std::memcpy(saved, g_tbones + 21 * 16, 64);
        g_tbones[21 * 16 + 12] += 8.0f;
        check(!draw(stale, his, false), "1.0.1: a palette with other bones' lengths in his mesh is still not his");
        std::memcpy(g_tbones + 21 * 16, saved, 64);
        Targets far = stale;
        far.head[0] += 500;
        check(!draw(far, his, false), "1.0.1: his mesh 5 m off the targets' head is still not his");
    }
    // ---- 1.0.1 (item 37, the owner: his arms and body "vanish" swinging fast or diving off a tall building with the hands
    // down): a dive at the logs' fastest, 70 m/s (log (31) l.9276: him not found in 74 frames of 283), on the game's uneven
    // steps (22 to 31 ms: 1.5 to 2.2 m a step), the targets a step behind: his palette known every frame (1.0.0: lost on an
    // uneven step, and past 3 frames for good); and a frame without him told by why (the 10 s line)
    {
        MeshKey his;
        his.pos_buffer = 7, his.elem_buffer = 8, his.count = 6000;
        const auto draw = [&](const Targets& tt, bool drawn) {
            g_now += kDt;
            g_clock_override = g_now;
            begin_frame(++g_fr);
            set_targets(tt);
            return drawn && pose(his, g_tbones, kSlots_n, nullptr, nullptr, nullptr, g_tout);
        };
        const auto dive = [&](bool always, int& known, int& frames, int& longest, float& most) {
            fresh();
            Pose p = p0;
            build(p);
            Targets t = base_targets(face0);
            t.arms_always = always;
            for (int i = 0; i < 10; i++) draw(t, true);
            known = frames = longest = 0;
            most = 0;
            int gap = 0;
            float speed = 0;  // units a second
            unsigned seed = 12345u;
            const V way = unit(V{0.3f, 0.2f, -1.0f});
            for (int i = 0; i < 120; i++) {
                speed = std::min(7000.0f, speed + 250.0f);
                seed = seed * 1103515245u + 12345u;
                const float step = 0.022f + 0.009f * static_cast<float>((seed >> 16) & 1023u) / 1023.0f;
                Targets stale = base_targets(face0);  // made from the pose before this step's
                stale.arms_always = always;
                p.at = p.at + way * (speed * step);
                most = std::max(most, speed * step);
                build(p);
                frames++;
                if (draw(stale, true)) {
                    known++;
                    gap = 0;
                } else {
                    longest = std::max(longest, ++gap);
                }
            }
        };
        int k1, n1, l1, k0, n0, l0;
        float most1, most0;
        dive(true, k1, n1, l1, most1);
        const bool finite_out = all_finite(g_tout, kSlots_n * 16);
        dive(false, k0, n0, l0, most0);
        std::printf("      1.0.1 a dive to 70 m/s on uneven steps (up to %.0f cm a step), the targets a step behind: his palette "
                    "known in %d of %d frames (the longest run without him %d); arms_always off %d of %d (longest %d)\n",
                    most1, k1, n1, l1, k0, n0, l0);
        check(k1 == n1 && finite_out, "1.0.1: diving at 70 m/s on the game's uneven steps, the targets a step behind: his "
                                      "palette known in every frame (he never vanishes)");
        check(k0 < n0, "  (arms_always off keeps 0.6.9's way: lost there)");
#ifndef FEEL79_BASE
        // why: a frame with no draw of his, one with a palette of his rig 6 m off the targets, one with other bones' lengths at his
        // head; a frame of his counts nothing
        fresh();
        Pose p = p0;
        build(p);
        Targets t = base_targets(face0);
        t.arms_always = true;
        for (int i = 0; i < 10; i++) draw(t, true);
        const Status s0 = status();
        draw(t, false);
        Pose q = p;
        q.at = q.at + V{600.0f, 0, 0};  // his palette 6 m off the targets and his head's last place
        build(q);
        draw(t, true);
        build(p);
        float saved[16];
        std::memcpy(saved, g_tbones + 21 * 16, 64);
        g_tbones[21 * 16 + 12] += 8.0f;
        draw(t, true);
        std::memcpy(g_tbones + 21 * 16, saved, 64);
        const bool back = draw(t, true);
        draw(t, true);
        const Status s1 = status();
        std::printf("      1.0.1 why he was not found: no draw of his %ld, his head slot off %ld (%.0f units), his bones' "
                    "lengths %ld, his scale %ld\n", s1.miss_none - s0.miss_none, s1.miss_head - s0.miss_head,
                    static_cast<double>(s1.miss_off), s1.miss_bones - s0.miss_bones, s1.miss_scale - s0.miss_scale);
        check(back && s1.miss_none - s0.miss_none == 1 && s1.miss_head - s0.miss_head == 1 &&
                  s1.miss_bones - s0.miss_bones == 1 && s1.miss_scale == s0.miss_scale &&
                  std::fabs(s1.miss_off - 600.0f) < 1.0f,
              "1.0.1: each frame of first person without him counted once by why (none drawn, head slot off and how far, "
              "bones' lengths), a frame of his not at all");
#endif
    }

    // ---- the whole body's turn
    {
        const V view = mul(axis_angle(V{0, 0, 1}, 1.4f), face0);  // 80 degrees to his left
        for (int state = 0; state < 5; state++) {
            fresh();
            build(p0);
            Targets t = base_targets(view);
            t.body_state = state;
            float most = 0;
            Fr prev[kJoints_n];
            from_the_game(t);
            frame(t);
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
            for (int i = 0; i < 60; i++) {
                frame(t);
                for (int j = 0; j < kJoints_n; j++) {
                    if (g_rig.slot[j] < 0 || j == g_rig.head) continue;
                    most = std::max(most, len(g_f[j].p - prev[j].p));
                    prev[j] = g_f[j];
                }
            }
            const V up{0, 0, 1};
            const V fp = facing(g_f[g_rig.pelvis], g_rig.face_pelvis, up);
            const V fc = facing(g_f[g_rig.spine2], g_rig.face_spine2, up);
            const float ap = angle_about(face0, fp, up) / kDeg, ac = angle_about(face0, fc, up) / kDeg;
            const float head = len(g_f[g_rig.neck].p - g_w[g_rig.neck].p);
            std::printf("      state %d: pelvis turned %.1f deg, chest %.1f deg, the neck %.2f units off, the most a joint"
                        " moved in a frame %.2f units\n", state, ap, ac, head, most);
            // the whole body turns (all, or 0.6 of it; 0.6.11: running too, past the spine's 50 degrees)
            const bool whole = state == 0 || state == 1 || state == 2 || state == 4;
            check(most < (whole ? 14.0f : 9.0f), "the turn eases with no jump (an 80 degree turn in about 0.15 s: no joint more than 14 units in a frame)");
            check(lengths_err(g_f, 1) < 0.05f, "limb lengths kept through the turn");
            if (state == 0) {
                check(std::fabs(ap - 80) < 2 && std::fabs(ac - 80) < 2, "standing: the whole body faces the view");
                check(len(perp(g_f[g_rig.head].p - g_w[g_rig.head].p, up)) < 0.5f, "standing: turned about his head");
                const Side& L = g_rig.side[0];
                const V turned = g_w[g_rig.head].p + mul(axis_angle(up, 80 * kDeg), g_w[L.foot].p - g_w[g_rig.head].p);
                check(len(g_f[L.foot].p - turned) < 0.5f, "standing: the feet turned with him, planted");
            } else if (state == 1) {
                // 0.6.11 (the owner: walking or running backwards his body came into the view): his chest is the
                // player's whatever way he runs; the spine takes 50 degrees as before, past that the whole of him turns
                // too and the twist lets go (50 at 50 degrees, none at 180): at 80 degrees 38.5 twist, 41.5 turn
                const float tw = 50.0f * (180.0f - 80.0f) / (180.0f - 50.0f);
                check(std::fabs(ap - (80.0f - tw)) < 2, "0.6.11 running 80 degrees off: the pelvis turned what the spine does not take");
                check(std::fabs(ac - 80) < 3, "0.6.11 running 80 degrees off: the chest faces the view");
                // his feet (steps_back): the game's stride along the way he runs, each foot at his own side of him as
                // wide as the game's (here a standing pose: no stride), on the ground
                float wide = 0, high = 0;
                for (int k = 0; k < 2; k++) {
                    const Side& S = g_rig.side[k];
                    const V hf = (g_f[g_rig.side[0].thigh].p + g_f[g_rig.side[1].thigh].p) * 0.5f;
                    const V hw = (g_w[g_rig.side[0].thigh].p + g_w[g_rig.side[1].thigh].p) * 0.5f;
                    const float own = dot(g_f[S.foot].p - hf, cross(fp, up)), game = dot(g_w[S.foot].p - hw, cross(face0, up));
                    wide = std::max(wide, std::fabs(own - game));
                    high = std::max(high, std::fabs(g_f[S.foot].p.z - g_w[S.foot].p.z));
                }
                std::printf("      running 80 off: his feet at his sides %.2f units off the game's width, %.2f in height\n", wide, high);
                check(wide < 3.0f && high < 2.0f, "0.6.11 running 80 degrees off: each foot at his own side as wide as the game's, on the ground");
            } else if (state == 3) {
                // upright on a wall (climbing it): his own long axis is the world's up, so the twist about it is the
                // running one's; the pelvis and legs the game's. 1.0.1 (item 55 b, ON PURPOSE: was 50 here): with
                // wall_natural (option wall_body_natural, the default) 20 degrees at most; off, 0.6.1's 50 as before
                check(std::fabs(ap) < 1 && std::fabs(ac - 20) < 3,
                      "1.0.1 on a wall: the pelvis the game's, the chest twisted 20 degrees at most about his own long axis");
                fresh();
                build(p0);
                Targets o = t;
                o.wall_natural = false;
                from_the_game(o);
                for (int i = 0; i < 61; i++) frame(o);
                const V fp2 = facing(g_f[g_rig.pelvis], g_rig.face_pelvis, up);
                const V fc2 = facing(g_f[g_rig.spine2], g_rig.face_spine2, up);
                const float ap2 = angle_about(face0, fp2, up) / kDeg, ac2 = angle_about(face0, fc2, up) / kDeg;
                std::printf("      state 3 with wall_body_natural off: pelvis turned %.1f deg, chest %.1f deg\n", ap2, ac2);
                check(std::fabs(ap2) < 1 && std::fabs(ac2 - 50) < 3,
                      "on a wall, wall_body_natural off: the pelvis the game's, the chest twisted 50 degrees at most (0.6.1's)");
            } else {
                // in the air or a swing: 0.6 of the turn (70 degrees at most) as the whole body, the spine the rest
                check(std::fabs(ap - 48) < 2 && std::fabs(ac - 80) < 2,
                      state == 2 ? "in the air: the whole body 0.6 of the turn (48 deg), the chest all of it"
                                 : "swinging: the whole body 0.6 of the turn (48 deg), the chest all of it");
            }
        }
    }

    // ---- crouch and lean, the feet planted; the legs blended off when he runs or leaves the ground
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        put(V{0, 0, -30}, t.lean);
        for (int i = 0; i < 60; i++) frame(t);
        const V up{0, 0, 1};
        (void)up;
        const float head = len(g_f[g_rig.head].p - (g_w[g_rig.head].p + V{0, 0, -30}));
        float feet = 0;
        for (const Side& s : g_rig.side) feet = std::max(feet, len(g_f[s.foot].p - g_w[s.foot].p));
        std::printf("      crouch 30: his head %.2f units from the target, feet %.3f from the game's\n", head, feet);
        check(head < 2.0f, "a crouch lowers him to the player's head");
        check(feet < 0.3f, "standing: the feet stay planted");
        check(lengths_err(g_f, 1) < 0.05f, "the legs keep their lengths in the crouch");
        bool fwd = true;
        for (const Side& s : g_rig.side) {
            const V mid = (g_f[s.thigh].p + g_f[s.foot].p) * 0.5f;
            fwd = fwd && dot(g_f[s.calf].p - mid, face0) > 2.0f;
        }
        check(fwd, "the knees bend forward");
        check(g_f[g_rig.pelvis].p.z < g_w[g_rig.pelvis].p.z - 25, "the pelvis lowered");
        // a lean forward as a player leans: the head 25 cm on and down on a 60 cm arc about the hips (5.5 cm). (Session
        // 16's first test asked for 25 on at the same height: his legs are straight in this pose (the table's bind),
        // so his hips cannot rise and no body reaches that; it is checked below as the unreachable case.)
        Targets lean = t;
        const V arc = face0 * 25.0f - V{0, 0, 60.0f - std::sqrt(60.0f * 60.0f - 25.0f * 25.0f)};
        put(arc, lean.lean);
        for (int i = 0; i < 60; i++) frame(lean);
        const float hl = len(g_f[g_rig.head].p - (g_w[g_rig.head].p + arc));
        std::printf("      lean 25 forward (5.5 down): his head %.2f units from the target (status %.2f)\n", hl,
                    status().head_off);
        check(hl < 1.0f && std::fabs(status().head_off - hl) < 0.01f, "a lean bends him to the player's head (status says how near)");
        {  // 0.6.8 the cut of his head at the eyes is centred where his collapsed head is drawn (gl/head_cut.h)
            float off[3] = {0, 0, 0};
            const bool drawn = head_drawn(off);
            const V got{off[0], off[1], off[2]}, want = g_f[g_rig.head].p - vec(lean.head);
            std::printf("      head_drawn: %.2f units on from the targets' head (drawn %.2f on; the lean %.2f)\n", len(got),
                        len(want), len(arc));
            check(drawn && len(got - want) < 0.01f && len(got - arc) < 1.0f,
                  "0.6.8 head_drawn: his collapsed head's place against the targets' head (the lean as his body took it)");
        }
        float feet2 = 0;
        for (const Side& s : g_rig.side) feet2 = std::max(feet2, len(g_f[s.foot].p - g_w[s.foot].p));
        check(feet2 < 0.3f && lengths_err(g_f, 1) < 0.05f, "the feet stay planted in the lean, the legs their lengths");
        bool lean_fwd = dot(g_f[g_rig.neck].p - g_f[g_rig.pelvis].p, face0) > 10.0f;
        check(lean_fwd, "the lean bends his spine forward");
        // the same 25 on with no drop: out of reach with straight legs; as near as the legs let him, the feet planted
        Targets level = t;
        put(face0 * 25.0f, level.lean);
        for (int i = 0; i < 60; i++) frame(level);
        const V miss = (g_w[g_rig.head].p + face0 * 25.0f) - g_f[g_rig.head].p;
        float feet3 = 0;
        for (const Side& s : g_rig.side) feet3 = std::max(feet3, len(g_f[s.foot].p - g_w[s.foot].p));
        std::printf("      lean 25 forward level (out of reach): his head %.2f units off (%.2f of it up), feet %.3f\n",
                    len(miss), dot(miss, V{0, 0, 1}), feet3);
        check(len(miss) < 4.0f && dot(miss, V{0, 0, 1}) > 0 && feet3 < 0.3f && all_finite(g_tout, kSlots_n * 16),
              "a lean out of reach: as near as the legs allow (short of it upward), the feet planted, finite");
        // the lean eased: a recentre zeroing a 30 cm crouch at once does not jump him
        {
            Targets c30 = t;
            put(V{0, 0, -30}, c30.lean);
            for (int i = 0; i < 60; i++) frame(c30);
            Targets zero = t;
            put(V{0, 0, 0}, zero.lean);
            float most = 0;
            Fr prev[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
            int settled = -1;
            for (int i = 0; i < 40; i++) {
                frame(zero);
                for (int j = 0; j < kJoints_n; j++) {
                    if (g_rig.slot[j] < 0 || j == g_rig.head) continue;
                    most = std::max(most, len(g_f[j].p - prev[j].p));
                    prev[j] = g_f[j];
                }
                if (settled < 0 && len(g_f[g_rig.head].p - g_w[g_rig.head].p) < 0.5f) settled = i;
            }
            std::printf("      a 30 cm crouch zeroed at once: the most a joint moved in a frame %.2f, back in %d frames\n",
                        most, settled + 1);
            // a critically damped spring at 25/s moves at most x0 * 25 / e a second: 30 * 25 / 2.718 / 72 = 3.8 a frame
            check(most < 4.5f && settled >= 0 && settled < 20, "a lean zeroed at once eases him back (no jump, about 0.2 s)");
        }
        // a lean moving as a player's neck does (up to 0.9 m/s): his head on it every frame, not trailing (the view is
        // put on his head joint + lean at once: a trailing head would show his neck behind the view)
        {
            Targets mv = t;
            float off = 0;
            for (int i = 0; i < 150; i++) {
                const float tt = i * kDt;
                const V l = face0 * (12.0f * std::sin(tt * 4.0f)) + V{0, 0, -8.0f + 8.0f * std::cos(tt * 5.0f)};
                put(l, mv.lean);
                frame(mv);
                if (i >= 40) off = std::max(off, len(g_f[g_rig.head].p - (g_w[g_rig.head].p + l)));
            }
            std::printf("      a lean moving at up to 0.9 m/s: his head at most %.2f units off it\n", off);
            check(off < 0.6f, "a moving lean: his head on it every frame (not trailing the view)");
        }
        // now in the air, still crouched: the legs the game's (carried by the pelvis, which is the game's again)
        for (int i = 0; i < 60; i++) frame(t);
        for (int to = 1; to <= 2; to++) {
            Targets a = t;
            a.body_state = to;
            float most = 0;
            V last = g_f[g_rig.side[0].foot].p;
            for (int i = 0; i < 40; i++) {
                frame(a);
                most = std::max(most, len(g_f[g_rig.side[0].foot].p - last));
                last = g_f[g_rig.side[0].foot].p;
            }
            float legs = 0;
            for (const Side& s : g_rig.side) {
                legs = std::max(legs, len((g_f[s.foot].p - g_f[s.thigh].p) - (g_w[s.foot].p - g_w[s.thigh].p)));
                legs = std::max(legs, rot_err(mul(tr(g_f[s.thigh].r), g_f[s.calf].r), mul(tr(g_w[s.thigh].r), g_w[s.calf].r)));
            }
            std::printf("      to state %d: the foot moved at most %.2f units a frame; the legs %.3f from the game's\n", to,
                        most, legs);
            // (1.0.0: 7.5, it was 6: his head stays at the eyes the whole way, so his feet make all of the 30 units' way)
            check(most < 7.5f, to == 1 ? "standing -> running: the legs blend off with no jump"
                                       : "standing -> in the air: the legs blend off with no jump");
            if (to == 1) {
                // 0.6.1: running, the feet are the game's and his legs bend with the crouch (the pelvis lowered)
                const float feet = std::max(len(g_f[g_rig.side[0].foot].p - g_w[g_rig.side[0].foot].p),
                                            len(g_f[g_rig.side[1].foot].p - g_w[g_rig.side[1].foot].p));
                const float down = dot(g_w[g_rig.pelvis].p - g_f[g_rig.pelvis].p, V{0, 0, 1});
                std::printf("      running crouched: the feet %.2f units from the game's, the pelvis %.1f units down\n", feet,
                            down);
                check(feet < 0.1f && down > 10.0f, "and then running: the feet the game's, the legs bent by the crouch");
            } else {
                // 0.6.1: in the air nothing holds his feet: the whole of him moved by the lean, his legs the game's
                const float off = len(g_f[g_rig.pelvis].p - (g_w[g_rig.pelvis].p + V{0, 0, -30}));
                std::printf("      in the air crouched: the pelvis %.2f units from the game's moved by the lean\n", off);
                check(legs < 0.05f && off < 0.5f, "and then in the air: the legs the game's, the whole of him moved by the lean");
            }
            for (int i = 0; i < 60; i++) frame(t);  // back to standing
        }
    }

    // ---- the fingers
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        const Side& s = g_rig.side[1];
        const V want = g_w[s.upper].p + face0 * 25.0f - V{0, 0, 20};
        // each finger's knuckle, joints and tip (the Nub carried with the end joint) at curl c, in his hand's frame:
        // x along the fingers, y out of the back, z = x * y (the hand's frame as the controller gives it)
        const auto finger_at = [&](float c, V out[5][4]) {
            t.hand[1] = hand_at(1, want, M3{}, c);
            for (int i = 0; i < 30; i++) frame(t);
            const M3 hr = g_f[s.hand].r;
            const V fx = hand_fingers_world(1, hr), by = hand_back_world(1, hr), sz = cross(fx, by);
            for (int f = 0; f < 5; f++) {
                for (int i = 0; i < 4; i++) {
                    // the Nub (the tip) follows the end joint in the table: game_frames places it from its parent
                    const V d = g_f[i < 3 ? s.finger[f][i] : s.finger[f][2] + 1].p - g_f[s.hand].p;
                    out[f][i] = V{dot(d, fx), dot(d, by), dot(d, sz)};
                }
            }
        };
        V open[5][4], fist[5][4], half[5][4], bent[5][4], wild[5][4];
        finger_at(0, open);
        finger_at(1, fist);
        finger_at(0.5f, half);
        finger_at(kCurlLeast, bent);
        finger_at(7.0f, wild);  // past a fist: drawn as a fist
        bool nub_ok = true;
        for (int f = 0; f < 5; f++) nub_ok = nub_ok && std::strstr(kJoints[s.finger[f][2] + 1].name, "Nub") != nullptr;
        check(nub_ok, "(the test's own check: each finger's Nub follows its end joint in the table)");
        bool flat = true, fist_ok = true, mono = true, back_ok = true;
        float seg = 0;
        for (int f = 1; f < 5; f++) {
            // open: straight and in the palm's plane (each bone square to the back of the hand)
            for (int i = 0; i < 3; i++) {
                const V d = unit(open[f][i + 1] - open[f][i]);
                flat = flat && std::fabs(d.y) < 0.02f && dot(d, unit(open[f][1] - open[f][0])) > 0.999f;
            }
            // a fist: the tip on the palm's side of the knuckle, back behind it toward the wrist, near the palm
            const V k = fist[f][0], tip = fist[f][3];
            const float total = len(open[f][3] - open[f][0]);
            fist_ok = fist_ok && tip.y < k.y - 0.5f && tip.y < -1.0f && tip.x < k.x - 1.0f && len(tip - k) < 0.5f * total;
            // on the way: the knuckle's bone turns toward the palm (its back component falls) all the way
            const float b0 = unit(open[f][1] - open[f][0]).y, b5 = unit(half[f][1] - half[f][0]).y,
                        b1 = unit(fist[f][1] - fist[f][0]).y;
            mono = mono && b0 > b5 + 0.2f && b5 > b1 + 0.2f;
            // bent back: the tip on the back's side of the straight finger
            back_ok = back_ok && bent[f][3].y > open[f][3].y + 0.5f;
            std::printf("      finger %d: open tip (%.2f %.2f %.2f), fist tip (%.2f %.2f %.2f), knuckle (%.2f %.2f %.2f)\n", f,
                        open[f][3].x, open[f][3].y, open[f][3].z, tip.x, tip.y, tip.z, k.x, k.y, k.z);
        }
        for (int f = 0; f < 5; f++) {
            for (int i = 0; i < 3; i++) {
                const int a = s.finger[f][i];
                const float want_len = i < 2 ? len(g_rig.bind[s.finger[f][i + 1]].p - g_rig.bind[a].p)
                                             : len(g_rig.local[a + 1].p);
                seg = std::max(seg, std::fabs(len(fist[f][i + 1] - fist[f][i]) - want_len));
                seg = std::max(seg, std::fabs(len(bent[f][i + 1] - bent[f][i]) - want_len));
            }
        }
        // the thumb: across the palm toward the little finger's knuckle, not toward the back of the hand
        const V tmove = fist[0][3] - open[0][3];
        const float across = dot(tmove, unit(open[4][0] - open[0][0]));
        std::printf("      thumb: tip moved %.2f across the palm toward the little finger, %.2f toward the back\n", across,
                    tmove.y);
        check(flat, "curl 0: the four fingers straight, in the palm's plane");
        bool thumb_level = true;
        for (int i = 0; i < 3; i++) thumb_level = thumb_level && std::fabs(unit(open[0][i + 1] - open[0][i]).y) < 0.02f;
        check(thumb_level, "curl 0: the thumb straight and level with the palm (a hand laid on a wall lies on it)");
        check(fist_ok, "a fist: every finger's tip curled back past its knuckle to the palm's side");
        check(mono, "every finger turns toward the palm all the way from open to a fist");
        check(across > 3.0f && fist[0][3].y < -1.5f, "the thumb curls across the palm (its tip stays on the palm's side)");
        check(back_ok, "below 0 (kCurlLeast) the fingers bend back");
        bool same = true;
        for (int f = 0; f < 5; f++) {
            for (int i = 0; i < 4; i++) same = same && len(wild[f][i] - fist[f][i]) < 0.01f;
        }
        check(same, "a curl past 1 is drawn as a fist");
        check(seg < 0.02f, "the finger bones keep their lengths");
        bool signs = g_rig.side[0].fsign[0] == g_rig.side[1].fsign[0];
        check(signs, "the thumbs curl the same way about their own Z, left and right (mirror images)");
    }

    // ---- vr/overlay.cpp's hand (the touch's: build/tests/overlay_hand.inc, its tables and finger_points word for word,
    // made by tools/test_ik.py) is the hand skin_ik poses: each finger's joints and tip at several curls, in the glove's
    // frame (+X the back, +Y back x fingers, -Z the fingers, the wrist joint at 0.095 m; 1 m = 100 units at size 1).
    // His left is drawn by the touch as the right mirrored (hand_in_grip): its +Y there is fingers x back.
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        float worst[2] = {0, 0};
        const float curls[] = {kCurlLeast, -0.1f, 0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
        for (int side = 0; side < 2; side++) {
            const Side& s = g_rig.side[side];
            const V want = g_w[s.upper].p + face0 * 25.0f - V{0, 0, 20};
            for (float c : curls) {
                t.hand[0] = t.hand[1] = Hand{};
                t.hand[side] = hand_at(side, want, M3{}, c);
                for (int i = 0; i < 30; i++) frame(t);
                const M3 hr = g_f[s.hand].r;
                const V fx = hand_fingers_world(side, hr), bk = hand_back_world(side, hr);
                const V gy = cross(bk, fx) * (side == 1 ? 1.0f : -1.0f);
                for (int f = 0; f < 5; f++) {
                    ov_hand::Vec3 o[4];
                    ov_hand::finger_points(f, c, 1.0f, o);
                    for (int i = 0; i < 4; i++) {
                        const V d = g_f[i < 3 ? s.finger[f][i] : s.finger[f][2] + 1].p - g_f[s.hand].p;
                        const V g{dot(d, bk), dot(d, gy), 9.5f - dot(d, fx)};
                        worst[side] = std::max(worst[side], len(g - V{o[i].x, o[i].y, o[i].z} * 100.0f));
                    }
                }
            }
        }
        std::printf("      the touch's hand against his posed hand (curls %.1f..1): right %.3f units, left %.3f\n",
                    kCurlLeast, worst[1], worst[0]);
        check(worst[1] < 0.05f, "vr/overlay.cpp's hand is his right hand as skin_ik poses it, at every curl");
        check(worst[0] < 0.05f, "and mirrored, his left (the skeleton's left is its right mirrored)");
        const float least = ov_hand::kBackMost;
        check(least == kCurlLeast, "the touch bends a finger back no further than skin_ik draws (kBackMost = kCurlLeast)");
    }

    // ---- his other draws: the same palette, a part of it
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        t.hand[0] = hand_at(0, g_w[g_rig.side[0].upper].p + face0 * 25.0f - V{0, 0, 20}, M3{}, 0.3f);
        for (int i = 0; i < 20; i++) frame(t);
        static float first[kMaxPalette * 16], second[kMaxPalette * 16], part_in[20 * 16], part_out[20 * 16];
        std::memcpy(first, g_tout, sizeof first);
        check(pose(MeshKey{}, g_tbones, kSlots_n, nullptr, nullptr, nullptr, second) &&
                  std::memcmp(first, second, kSlots_n * 64) == 0,
              "the same palette again this frame: the same posed palette");
        // a part of him drawn with 20 of his matrices in another order
        for (int i = 0; i < 20; i++) std::memcpy(part_in + i * 16, g_tbones + (53 - i * 2) * 16, 64);
        const bool any = pose(MeshKey{}, part_in, 20, nullptr, nullptr, nullptr, part_out);
        bool same = true;
        for (int i = 0; i < 20; i++) same = same && std::memcmp(part_out + i * 16, first + (53 - i * 2) * 16, 64) == 0;
        check(any && same, "a part of him with his matrices in another order gets the same posed matrices");
    }

    // ---- the limbs for SpaceWarp (and the touch): his left arm posed to a hand, a crouch, turned to a view
    {
        fresh();
        build(p0);
        Targets t = base_targets(mul(axis_angle(V{0, 0, 1}, 0.5f), face0));
        put(V{0, 0, -15}, t.lean);
        const V hand_to = g_w[g_rig.side[0].upper].p + face0 * 25.0f - V{0, 0, 20};
        t.hand[0] = hand_at(0, hand_to, M3{}, 0.4f);
        for (int i = 0; i < 30; i++) frame(t);
        float a[16][3], b[16][3], rad[16];
        const int n = body_limbs(a, b, rad, 16);
        bool fine = n == 11;
        for (int i = 0; i < n; i++) fine = fine && finite(vec(a[i])) && finite(vec(b[i])) && rad[i] > 0;
        check(fine, "11 limbs (the head hidden), all finite");
        // (0.6.1: the upper arm stretched as posed, at least his own, at most kStretchMost's part)
        const float lu = len(vec(b[0]) - vec(a[0]));
        check(std::fabs(lu - len(g_f[g_rig.side[0].ft].p - g_f[g_rig.side[0].upper].p)) < 0.05f &&
                  lu > g_rig.side[0].l_upper - 0.05f &&
                  lu < g_rig.side[0].l_upper * (1 + (kStretchMost - 1) * kUpperShare) + 0.05f &&
                  std::fabs(len(vec(b[8]) - vec(a[8])) - g_rig.side[0].l_calf) < 0.05f,
              "the limbs are his bones (upper arm as stretched, shin)");
        check(len(vec(a[0]) - g_f[g_rig.side[0].upper].p) < 0.01f && len(vec(a[1]) - g_f[g_rig.side[1].upper].p) < 0.01f &&
                  len(vec(a[6]) - g_f[g_rig.side[0].thigh].p) < 0.01f && len(vec(a[10]) - g_f[g_rig.pelvis].p) < 0.01f,
              "the order: upper arms, forearms, hands, thighs, shins, torso");
        const float want_r[12] = {5.5f, 5.5f, 4.5f, 4.5f, 4.5f, 4.5f, 8.0f, 8.0f, 6.0f, 6.0f, 15.0f, 11.0f};
        bool radii = true;
        for (int i = 0; i < n; i++) radii = radii && std::fabs(rad[i] - want_r[i]) < 1e-4f;
        check(radii, "the radii (cm): upper arms 5.5, forearms 4.5, hands 4.5, thighs 8, shins 6, torso 15");
        const Side& L = g_rig.side[0];
        const Side& R = g_rig.side[1];
        const int ends[11][2] = {{L.upper, L.ft}, {R.upper, R.ft}, {L.ft, L.hand}, {R.ft, R.hand},
                                 {L.hand, L.finger[2][1]}, {R.hand, R.finger[2][1]}, {L.thigh, L.calf},
                                 {R.thigh, R.calf}, {L.calf, L.foot}, {R.calf, R.foot}, {g_rig.pelvis, g_rig.neck}};
        bool at = true;
        for (int i = 0; i < 11 && i < n; i++) {
            at = at && len(vec(a[i]) - g_f[ends[i][0]].p) < 0.01f && len(vec(b[i]) - g_f[ends[i][1]].p) < 0.01f;
        }
        check(at, "every limb runs between his posed joints (shoulder-elbow-wrist-middle finger, hip-knee-ankle, pelvis-neck)");
        check(n >= 3 && len(vec(b[2]) - hand_to) < 0.2f && vec(a[10]).z < g_w[g_rig.pelvis].p.z - 10.0f,
              "the limbs are as posed: his left forearm ends at the player's wrist, the torso lowered by the crouch");
        check(body_limbs(a, b, rad, 4) == 4, "at most `max`");
        begin_frame(++g_fr);
        check(body_limbs(a, b, rad, 16) == 0, "0 on a frame where nothing was posed");
        Targets shown = t;
        shown.hide_head = false;
        frame(shown);
        check(body_limbs(a, b, rad, 16) == 12, "12 with the head drawn");
    }

    // ---- 0.6.5 SpaceWarp's own parts (warp_limbs, session 26): body_limbs' joints with radii fitted to his meshes, his
    // feet and shoulders as parts of their own, the head's only when it is drawn; body_limbs (the touch's) unchanged
    {
        fresh();
        float a[16][3], b[16][3], rad[16];
        check(warp_limbs(a, b, rad, 16) == 0, "warp_limbs: none after a reset");
        build(p0);
        Targets t = base_targets(mul(axis_angle(V{0, 0, 1}, 0.5f), face0));
        put(V{0, 0, -15}, t.lean);
        t.hand[0] = hand_at(0, g_w[g_rig.side[0].upper].p + face0 * 25.0f - V{0, 0, 20}, M3{}, 0.4f);
        for (int i = 0; i < 30; i++) frame(t);
        const int n = warp_limbs(a, b, rad, 16);
        bool fine = n == 15;
        for (int i = 0; i < n; i++) fine = fine && finite(vec(a[i])) && finite(vec(b[i])) && rad[i] > 0;
        check(fine, "warp_limbs: 15 parts (the head hidden), all finite");
        const float sc = rad[0] / 9.0f;
        const float want_r[16] = {9, 9, 6.5f, 6.5f, 9, 9, 12, 12, 11, 11, 18, 10.5f, 10.5f, 11, 11, 15};
        bool radii = n == 15;
        for (int i = 0; i < n; i++) radii = radii && std::fabs(rad[i] - want_r[i] * sc) < 1e-4f;
        check(radii && std::fabs(sc - 1.0f) < 1e-4f, "warp_limbs' radii (cm): upper arms 9, forearms 6.5, hands 9, thighs 12, "
              "shins 11, torso 18, feet 10.5, shoulders 11");
        const Side& L = g_rig.side[0];
        const Side& R = g_rig.side[1];
        const int ends[15][2] = {{L.upper, L.ft}, {R.upper, R.ft}, {L.ft, L.hand}, {R.ft, R.hand},
                                 {L.hand, L.finger[2][1]}, {R.hand, R.finger[2][1]}, {L.thigh, L.calf},
                                 {R.thigh, R.calf}, {L.calf, L.foot}, {R.calf, R.foot}, {g_rig.pelvis, g_rig.neck},
                                 {-1, -1}, {-1, -1}, {L.clav, L.upper}, {R.clav, R.upper}};
        bool at = n == 15;
        for (int i = 0; i < 15 && at; i++) {
            if (ends[i][0] < 0) continue;
            at = at && len(vec(a[i]) - g_f[ends[i][0]].p) < 0.01f && len(vec(b[i]) - g_f[ends[i][1]].p) < 0.01f;
        }
        check(at, "warp_limbs: every part between his posed joints (body_limbs' eleven, then the clavicles to the upper arms)");
        // the feet: from 4 cm under the ankle (the bind's down, turned with the foot) to the toe's nub (as posed)
        bool feet = n == 15;
        for (int s = 0; s < 2 && feet; s++) {
            const Side& sd = g_rig.side[s];
            const int nub = joint(s ? "Bip001_R_Toe0Nub" : "Bip001_L_Toe0Nub");
            const V toe_want = g_f[sd.toe].p + mul(g_f[sd.toe].r, g_rig.local[nub].p * sc);
            const V heel_want = g_f[sd.foot].p + mul(g_f[sd.foot].r, mul(tr(g_rig.bind[sd.foot].r), V{0, 0, -4.0f * sc}));
            feet = feet && nub == sd.toe + 1 && g_rig.parent[nub] == sd.toe && len(vec(b[11 + s]) - toe_want) < 0.01f &&
                   len(vec(a[11 + s]) - heel_want) < 0.01f && std::fabs(len(vec(a[11 + s]) - g_f[sd.foot].p) - 4.0f * sc) < 0.01f;
        }
        check(feet, "warp_limbs: the feet from under the ankle to the toes' tips");
        // body_limbs as before: 11 parts, the same joints, its own radii
        float ta[16][3], tb[16][3], tr_[16];
        const int tn = body_limbs(ta, tb, tr_, 16);
        bool same = tn == 11;
        for (int i = 0; i < 11 && same; i++) {
            same = len(vec(ta[i]) - vec(a[i])) < 1e-4f && len(vec(tb[i]) - vec(b[i])) < 1e-4f && tr_[i] < rad[i];
        }
        check(same, "body_limbs (the touch's) unchanged beside them: 11 parts on the same joints, its smaller radii");
        check(warp_limbs(a, b, rad, 4) == 4, "warp_limbs: at most `max`");
        begin_frame(++g_fr);
        check(warp_limbs(a, b, rad, 16) == 0, "warp_limbs: 0 on a frame where nothing was posed");
        Targets shown = t;
        shown.hide_head = false;
        frame(shown);
        const int hn = warp_limbs(a, b, rad, 16);
        const int hb = body_limbs(ta, tb, tr_, 16);
        check(hn == 16 && hb == 12 && len(vec(a[15]) - vec(ta[11])) < 1e-4f && len(vec(b[15]) - vec(tb[11])) < 1e-4f &&
                  std::fabs(rad[15] - 15.0f * sc) < 1e-4f,
              "warp_limbs: 16 with the head drawn, the head neck to its top (as body_limbs') at 15 cm");
    }

    // ---- 0.6.3 his mask's lens, drawn with the head's matrix alone BEFORE his body in a frame: it goes with the head
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        int slot = -1, far_slot = -1;
        for (int s = 0; s < kSlots_n; s++) {
            if (g_rig.joint_of_slot[s] == g_rig.head) slot = s;
            if (g_rig.joint_of_slot[s] == g_rig.side[0].hand) far_slot = s;
        }
        check(slot >= 0 && far_slot >= 0, "his head's and hand's slots are there");
        float one[32], got[32];
        auto draw = [&](const Targets& with, int s, int count) {
            g_now += kDt;
            g_clock_override = g_now;
            begin_frame(++g_fr);
            set_targets(with);
            for (int k = 0; k < count; k++) std::copy(g_tbones + s * 16, g_tbones + s * 16 + 16, one + k * 16);
            return pose(MeshKey{}, one, count, nullptr, nullptr, nullptr, got);
        };
        const long was = status().pieces_hidden;
        bool gone = draw(t, slot, 1);
        for (int i = 0; i < 12; i++) gone = gone && got[i] == 0;
        check(gone && len(V{got[12], got[13], got[14]} - vec(t.head)) < 1e-3f && status().pieces_hidden == was + 1,
              "the lens before his body: gathered at the head joint (not seen)");
        check(draw(t, slot, 2), "two matrices of the head's: the same");
        g_tbones[far_slot * 16 + 12] += 20;  // (an arm off the rest pose, as in any real one)
        check(!draw(t, far_slot, 1), "a piece on his hand is left as it is");
        g_tbones[far_slot * 16 + 12] -= 20;
        Targets shown = t;
        shown.hide_head = false;
        check(!draw(shown, slot, 1), "third person, his head seen: the lens too");
        Targets other = t;
        other.head[0] += 100;  // another man's head, a metre off
        check(!draw(other, slot, 1), "another's piece is left as it is");
        check(frame(t), "and his body after it is posed as ever");
    }

    // ---- a mirrored world: the player's left hand is his right
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        t.mirrored = true;
        const Side& r = g_rig.side[1];
        const V want = g_w[r.upper].p + face0 * 25.0f - V{0, 0, 20};
        t.hand[0] = hand_at(1, want, M3{}, 0);
        for (int i = 0; i < 30; i++) frame(t);
        check(len(g_f[r.hand].p - want) < 0.2f && status().posed[0], "mirrored: the player's left hand moves his right arm");
    }

    // ---- a hand passing straight through his shoulder (the player's hand at his own chest can be at Spider-Man's
    // shoulder): the shoulder-wrist way would turn half round in a frame (session 16: an elbow 41 units in a frame)
    {
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        const Side& s = g_rig.side[1];
        frame(t);
        const V sh0 = g_f[s.upper].p;
        float most = 0, nearest = 1e9f;
        Fr prev[kJoints_n];
        for (int i = 0; i < 90; i++) {
            const V w = sh0 + face0 * (30.0f - 60.0f * i / 89.0f) + V{0, 0, 0.5f};  // 2.4 m/s, through the shoulder
            t.hand[1] = hand_at(1, w, M3{}, 0.3f);
            frame(t);
            if (i > 20) {
                for (int j = 0; j < kJoints_n; j++) {
                    if (g_rig.slot[j] >= 0 && j != g_rig.head) most = std::max(most, len(g_f[j].p - prev[j].p));
                }
            }
            nearest = std::min(nearest, len(g_f[s.hand].p - g_f[s.upper].p));
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
        }
        const float reach = len(g_w[s.ft].p - g_w[s.upper].p) + len(g_w[s.hand].p - g_w[s.ft].p);
        std::printf("      a hand through his shoulder: the most a joint moved in a frame %.2f; the wrist %.1f from it at "
                    "the nearest (reach %.1f)\n", most, nearest, reach);
        // the hand moves 2.4 m/s = 3.3 units a frame; the arm's way turns at most 20/s = 0.28 rad a frame, at most the
        // whole reach (55) out: 15 a frame. A flip moved the elbow 41.
        check(most < 16.0f && nearest > 0.28f * reach, "a hand through his shoulder: no jump, the arm never folds through itself");
    }

    // ---- body_follow false (the neck camera): nothing but the head's hiding; switched off while posed, it eases back
    {
        fresh();
        build(p0);
        const V view = mul(axis_angle(V{0, 0, 1}, 1.4f), face0);
        Targets t = base_targets(view);
        t.body_follow = false;
        put(V{10, -5, -30}, t.lean);
        for (int h = 0; h < 2; h++) {
            t.hand[h] = hand_at(h, g_w[g_rig.side[h].upper].p + face0 * 25.0f - V{0, 0, 20}, M3{}, 0.8f);
        }
        float ep = 0, er = 0;
        int ej = -1;
        bool none = true;
        for (int i = 0; i < 30; i++) {
            frame(t);
            for (int j = 0; j < kJoints_n; j++) {
                if (g_rig.desc[g_rig.head][j]) continue;  // the hidden head (and what hangs from it: read back as nothing)
                if (len(g_f[j].p - g_w[j].p) > ep) ep = len(g_f[j].p - g_w[j].p), ej = j;
                er = std::max(er, rot_err(g_f[j].r, g_w[j].r));
            }
            none = none && !status().posed[0] && !status().posed[1] && !status().body && status().head_hidden;
        }
        std::printf("      body_follow off: worst joint %.4f units (%s), %.5f rad from the game's\n", ep,
                    ej >= 0 ? kJoints[ej].name : "-", er);
        check(ep < 0.05f && er < 2e-3f, "body_follow off: every joint the game's (turn, lean, arms, legs: none)");
        check(none, "body_follow off: the head still hidden, status says so; no arm, no body posed");
        float a[16][3], b[16][3], rad[16];
        check(body_limbs(a, b, rad, 16) == 11, "body_follow off: his limbs (as the game drew him) still given");
        // on, then off while posed: eased back, no jump
        t.body_follow = true;
        for (int i = 0; i < 40; i++) frame(t);
        check(status().body && status().posed[0] && status().posed[1], "body_follow on: his body and arms follow");
        t.body_follow = false;
        float most = 0;
        Fr prev[kJoints_n];
        for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
        for (int i = 0; i < 30; i++) {
            frame(t);
            for (int j = 0; j < kJoints_n; j++) {
                if (g_rig.slot[j] < 0 || j == g_rig.head) continue;
                most = std::max(most, len(g_f[j].p - prev[j].p));
                prev[j] = g_f[j];
            }
        }
        ep = 0;
        for (int j = 0; j < kJoints_n; j++) {
            if (!g_rig.desc[g_rig.head][j]) ep = std::max(ep, len(g_f[j].p - g_w[j].p));
        }
        std::printf("      body_follow switched off: the most a joint moved in a frame %.2f; then %.4f from the game's\n",
                    most, ep);
        // the 80 degree turn alone moves a joint up to 12.4 a frame (above); the arms and the crouch ease out with it
        check(most < 16.0f && ep < 0.05f, "body_follow switched off: eased back to the game's (no faster than the turn and arms' eases)");
    }

    // ---- a half turn: the view straight behind him, standing (the fastest ease there is)
    {
        fresh();
        build(p0);
        const V view = mul(axis_angle(V{0, 0, 1}, 179.0f * kDeg), face0);
        Targets t = base_targets(view);
        float most = 0, worst_rate = 0;
        Fr prev[kJoints_n];
        from_the_game(t);
        frame(t);
        for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
        for (int i = 0; i < 60; i++) {
            frame(t);
            for (int j = 0; j < kJoints_n; j++) {
                if (g_rig.slot[j] < 0 || j == g_rig.head) continue;
                const float st = len(g_f[j].p - prev[j].p);
                most = std::max(most, st);
                // its step against its distance from the head's vertical: the turn's rate (radians a frame)
                const float rr = len(perp(prev[j].p - g_w[g_rig.head].p, V{0, 0, 1}));
                if (rr > 20.0f) worst_rate = std::max(worst_rate, st / rr);
                prev[j] = g_f[j];
            }
        }
        const float ap = angle_about(face0, facing(g_f[g_rig.pelvis], g_rig.face_pelvis, V{0, 0, 1}), V{0, 0, 1}) / kDeg;
        std::printf("      a half turn: the most a joint moved in a frame %.2f units (%.3f rad a frame); turned %.1f deg\n",
                    most, worst_rate, ap);
        // From a fresh start the turn is the 25/s spring's angle times the whole body's own ease in (smoothstep over
        // 0.15 s): that product peaks at 29.5 rad/s, 0.41 rad a frame; the body's blend carries the joints along chords
        // (its root's place is blended straight), so a joint's step against its distance from his head's vertical reads
        // a little more. 0.45 bounds it.
        check(worst_rate < 0.45f && std::fabs(std::fabs(ap) - 179.0f) < 2.0f,
              "a half turn: eased (no joint faster than 0.45 rad a frame about his head), and done");
    }

    // ---- 0.6.11 (the owner's 3: "When I walk backwards ... the body's going to go in your view"): running any way round,
    // his chest the player's and his hips never before the eyes; turned all round with no jump
    {
        const V up{0, 0, 1};
        float worst_ahead = -1e9f, worst_chest = 0;
        for (const float deg : {0.0f, 45.0f, 90.0f, 135.0f, 170.0f, 180.0f, -135.0f, -90.0f}) {
            fresh();
            build(p0);
            const V view = mul(axis_angle(up, deg * kDeg), face0);
            Targets t = base_targets(view);
            t.body_state = 1;
            for (int i = 0; i < 90; i++) frame(t);
            const float ahead = dot(g_f[g_rig.pelvis].p - g_f[g_rig.head].p, view);
            const V fc = facing(g_f[g_rig.spine2], g_rig.face_spine2, up);
            const float chest = std::fabs(angle_about(view, fc, up)) / kDeg;
            std::printf("      running %.0f degrees off the view: his hips %.2f units before his head joint, his chest %.1f deg off\n",
                        deg, ahead, chest);
            worst_ahead = std::max(worst_ahead, ahead);
            worst_chest = std::max(worst_chest, chest);
        }
        check(worst_ahead < 3.0f && worst_chest < 4.0f,
              "0.6.11 running any way round (backwards too): his chest faces the view, his hips never before his head joint");
        // the view turned all round (360 degrees in 2 s) while he runs: no joint jumps
        fresh();
        build(p0);
        static float steps[150][kJoints_n];
        Fr prev[kJoints_n];
        float most = 0;
        for (int i = 0; i < 150; i++) {
            const V view = mul(axis_angle(up, 2.4f * kDeg * static_cast<float>(i)), face0);
            Targets t = base_targets(view);
            t.body_state = 1;
            frame(t);
            for (int j = 0; j < kJoints_n; j++) {
                steps[i][j] = i > 0 ? len(g_f[j].p - prev[j].p) : 0.0f;
                if (i > 0 && g_rig.slot[j] >= 0 && j != g_rig.head) most = std::max(most, steps[i][j]);
                prev[j] = g_f[j];
            }
        }
        float worst = 0;
        char where[96] = "";
        const int n = count_spikes(steps + 1, 149, 0, worst, where);
        std::printf("      running, the view all round: %d jumps, a joint's most in a frame %.2f units\n", n, most);
        check(n == 0 && most < 14.0f, "0.6.11 running, the view turned all round: no joint jumps");
    }
    // ---- 0.6.11 standing, the game's pose leaning back (a stop): his hips moved back level under the eyes, eased, his
    // feet planted; trunk_behind off: as before
    {
        const V up{0, 0, 1};
        Pose pb = p0;
        pb.extra[g_rig.root] = axis_angle(cross(face0, up), 0.35f);  // his top back, his hips before his head
        float ahead[2] = {0, 0}, slide[2] = {0, 0};
        for (int on = 0; on < 2; on++) {
            fresh();
            build(pb);
            Targets t = base_targets(face0);
            t.trunk_behind = on == 1;
            for (int i = 0; i < 120; i++) frame(t);
            ahead[on] = dot(g_f[g_rig.pelvis].p - g_f[g_rig.head].p, face0);
            for (int k = 0; k < 2; k++) slide[on] = std::max(slide[on], len(g_f[g_rig.side[k].foot].p - g_w[g_rig.side[k].foot].p));
        }
        std::printf("      standing leaning back: his hips %.2f units before his head joint (guard off: %.2f), feet %.2f off theirs\n",
                    ahead[1], ahead[0], slide[1]);
        check(ahead[0] > 5.0f && ahead[1] < std::max(3.0f, ahead[0] - 14.0f) && slide[1] < 0.5f,
              "0.6.11 standing leaning back: his hips moved back under the eyes (15 cm at most), his feet planted");
    }
    // ---- 0.6.11 (option body_parts): which of his matrices are drawn, gathered into a point or left out by the shader
    // (mark [7]); the marks [3] (arm 0, clavicle 0.5, else 1) and [11] (slot + 1); his shadow's palette whole.
    // 1.0.0 (b73; the owner: "options to also hide the torso, show arms only, show arms and legs only, etc."): the whole set,
    // 0-8 (skin_ik.h parts_show_*): each choice draws exactly its parts (by slot: upper arms, forearms and hands, legs,
    // clavicles, trunk), gathers each hidden part where it closes what stays, SpaceWarp's hidden capsules radius 0; 0-4
    // exactly as 0.6.11 made them (b68's mark_slot, kept below as it was, against every number of every matrix).
    {
        const char* names[kPartsChoices] = {"whole body", "arms and torso", "arms and legs", "arms only", "legs only",
                                            "torso and legs", "torso only", "hands only", "none"};
        // 0.6.11's mark_slot (b68), word for word but for its name and the frames it reads (the test's g_f)
        const auto mark_slot_0611 = [](int j, const Fr* F, int choice, float sc, float* b) {
            const Rig& r = g_rig;
            int side = 0;
            const BodyPart part = part_of(j, side);
            const Side& s = r.side[side];
            bool hide = false, gather = false;
            V to;
            if (choice == 1 && part == kPartLeg) {
                gather = true, to = F[s.thigh].p;
            } else if (choice == 4 && part != kPartLeg) {
                gather = true, to = (F[r.side[0].thigh].p + F[r.side[1].thigh].p) * 0.5f;
            } else if ((choice == 2 || choice == 3) && part != kPartArm && !(choice == 2 && part == kPartLeg)) {
                if (part == kPartClav) {
                    gather = true, to = F[s.upper].p + unit(F[s.clav].p - F[s.upper].p) * (3.0f * sc);
                } else if (choice == 2 && (j == r.pelvis || j == r.spine)) {
                    gather = true, to = (F[r.side[0].thigh].p + F[r.side[1].thigh].p) * 0.5f;
                } else {
                    hide = true;
                }
            }
            if (gather && finite(to)) {
                for (int i = 0; i < 12; i++) b[i] = 0;
                put(to, b + 12);
                b[15] = 1;
            }
            b[3] = part == kPartArm ? 0.0f : part == kPartClav ? 0.5f : 1.0f;
            b[7] = hide ? kPartHide : 0.0f;
        };
        bool all_ok = true, shadow_ok = true, same_0611 = true, gather_ok = true, limbs_ok = true;
        float worst_0611 = 0, worst_gather = 0;
        for (int choice = 0; choice < kPartsChoices; choice++) {
            fresh();
            build(p0);
            Targets t = base_targets(face0);
            t.parts = choice;
            for (int i = 0; i < 20; i++) frame(t);
            int shown[5] = {0, 0, 0, 0, 0}, total[5] = {0, 0, 0, 0, 0};
            bool marks_ok = true;
            const V hips = (g_f[g_rig.side[0].thigh].p + g_f[g_rig.side[1].thigh].p) * 0.5f;
            for (int sl = 0; sl < kSlots_n; sl++) {
                const int j = g_rig.joint_of_slot[sl];
                if (j == g_rig.head || j == g_rig.neck) continue;
                int side = 0;
                const int part = part_of(j, side);
                const Side& s = g_rig.side[side];
                const float* m = g_tout + sl * 16;
                bool gathered = true;
                for (int i = 0; i < 11; i++) gathered = gathered && (i % 4 == 3 || m[i] == 0.0f);
                const bool drawn = !gathered && m[7] < 1.5f;
                // 0 upper arms, 1 forearms and hands, 2 legs, 3 clavicles, 4 trunk
                const int grp = part == kPartArm ? (j == s.upper ? 0 : 1) : part == kPartLeg ? 2 : part == kPartClav ? 3 : 4;
                total[grp]++;
                shown[grp] += drawn ? 1 : 0;
                const float cls = part == kPartArm ? 0.0f : part == kPartClav ? 0.5f : 1.0f;
                marks_ok = marks_ok && m[3] == cls && m[11] == static_cast<float>(sl + 1);  // (no eyes told: no ring)
                if (choice <= 4) {  // as 0.6.11 made it: from the same posed matrix (g_posed), every number
                    float want[16];
                    std::memcpy(want, g_posed + sl * 16, 64);
                    mark_slot_0611(j, g_f, choice, g_fsc, want);
                    want[11] = static_cast<float>(sl + 1);
                    for (int i = 0; i < 16; i++) {
                        const float d = std::fabs(m[i] - want[i]);
                        if (i >= 12 && i <= 14 && gathered) {
                            worst_0611 = std::max(worst_0611, d);  // (a gathered point: from F there, the read-back g_f here)
                        } else if (d != 0.0f) {
                            same_0611 = false;
                        }
                    }
                } else {  // 1.0.0's: where each hidden part is gathered, and its mark
                    V want{};
                    bool gather_want = false;
                    if ((choice == 5 || choice == 6) && part == kPartArm) {
                        gather_want = true, want = g_f[s.upper].p;  // into its shoulder joint
                    } else if (choice == 6 && part == kPartLeg) {
                        gather_want = true, want = g_f[s.thigh].p;  // into its hip joint
                    } else if (choice == 7 && (grp == 0 || grp == 3)) {
                        gather_want = true, want = g_f[s.ft].p;  // upper arm and clavicle into the elbow
                    } else if (choice == 8) {
                        gather_want = true, want = hips;
                    }
                    gather_ok = gather_ok && gather_want == gathered;
                    if (gather_want) worst_gather = std::max(worst_gather, len(V{m[12], m[13], m[14]} - want) / g_fsc);
                    const float hid = choice == 7 && (grp == 2 || grp == 4) ? kPartHideHands : choice == 8 ? kPartHide : 0.0f;
                    gather_ok = gather_ok && m[7] == hid;
                }
            }
            const bool arms = parts_show_upper_arms(choice), hands = parts_show_hands(choice), legs = parts_show_legs(choice),
                       trunk = parts_show_trunk(choice);
            const bool ok = marks_ok && shown[0] == (arms ? total[0] : 0) && shown[1] == (hands ? total[1] : 0) &&
                            shown[2] == (legs ? total[2] : 0) && shown[3] == (trunk ? total[3] : 0) &&
                            shown[4] == (trunk ? total[4] : 0);
            std::printf("      body_parts %d (%s): drawn upper arms %d/%d, forearms and hands %d/%d, legs %d/%d, clavicles %d/%d, "
                        "trunk %d/%d, marks %s\n", choice, names[choice], shown[0], total[0], shown[1], total[1], shown[2],
                        total[2], shown[3], total[3], shown[4], total[4], marks_ok ? "right" : "WRONG");
            float core[3], start[16][3], end[16][3], radii[16];
            const int count = warp_limbs(start, end, radii, 16);
            int visible = 0;
            for (int i = 0; i < count; ++i) visible += radii[i] > 0;
            // SpaceWarp's parts: 0-1 upper arms, 2-5 forearms and hands, 6-9 + 11-12 legs and feet, 10 + 13-14 torso, shoulders
            const int expected[kPartsChoices] = {15, 9, 12, 6, 6, 9, 3, 4, 0};
            limbs_ok = limbs_ok && count == 15 && visible == expected[choice] && body_core(core);
            for (int i = 0; i < count; ++i) {
                const bool leg = (i >= 6 && i <= 9) || i == 11 || i == 12;
                const bool want = i < 2 ? arms : i < 6 ? hands : leg ? legs : trunk;
                limbs_ok = limbs_ok && (radii[i] > 0) == want;
            }
            all_ok = all_ok && ok;
            // his shadow (a draw the eyes do not see): every matrix as posed, nothing hidden, no marks
            static float sh[kMaxPalette * 16];
            std::memcpy(sh, g_tout, sizeof(float) * kSlots_n * 16);
            set_draw_for_eyes(false);
            head_for_shadow(sh, kSlots_n);
            set_draw_for_eyes(true);
            shadow_ok = shadow_ok && g_posed_n == kSlots_n && std::memcmp(sh, g_posed, sizeof(float) * kSlots_n * 16) == 0;
            for (int sl = 0; sl < kSlots_n; sl++) shadow_ok = shadow_ok && sh[sl * 16 + 3] == 0 && sh[sl * 16 + 7] == 0 && sh[sl * 16 + 11] == 0;
        }
        std::printf("      body_parts 0-4 against 0.6.11's: gathered points within %.5f units; 5-8 gathered points within %.4f cm\n",
                    worst_0611, worst_gather);
        check(all_ok, "1.0.0 body_parts: each of the 9 choices draws exactly its parts (whole, arms and torso, arms and legs, arms, "
                      "legs, torso and legs, torso, hands, none)");
        check(same_0611 && worst_0611 < 0.01f, "1.0.0 body_parts 0-4: every matrix as 0.6.11 made it (its mark_slot, kept in the test)");
        check(gather_ok && worst_gather < 0.05f, "1.0.0 body_parts 5-8: arms into the shoulder joints, legs into the hips, the upper "
                                                 "arm and clavicle into the elbow, none: all between the hips; the marks");
        check(limbs_ok, "1.0.0 body_parts: SpaceWarp's capsules of the hidden parts 0, the rest whole; the collar closed");
        check(shadow_ok, "0.6.11 body_parts and the closed neck: his shadow's palette whole for every choice (as posed, no marks)");
    }
    // ---- 1.0.0 (b73) hands only (7) and torso (5, 6) on his own skin. His meshes' skin (the default suit's and the symbiote's
    // measured, the same groups): the upper arm shares vertices with the trunk and clavicle (shoulder, armpit) and with the
    // forearm (round the elbow); no vertex joins his forearm or hand to his trunk. Hands only: the upper arm and clavicle drawn
    // into the elbow, the trunk left out by kPartHideHands: a dot of the upper arm's skin that shares any of the trunk is drawn
    // at all only within 1.5 cm of the elbow (with 0.6.11's kPartHide the same dots drew a sliver up the arm), the elbow's own
    // skin (upper arm with forearm) always whole, so the forearm closes there. Torso: an arm's own skin all in its shoulder
    // joint (no area), what it shares with the clavicle and trunk drawn toward it, never past where the shoulder is.
    {
        const auto skin = [](const V& v, const int* slot, const float* w, int n, V& at, float& hidden) {
            at = V{0, 0, 0}, hidden = 0;
            for (int k = 0; k < n; k++) {
                const float* m = g_tout + slot[k] * 16;
                at = at + V{m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12], m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13],
                            m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]} * w[k];
                hidden += w[k] * m[7];
            }
        };
        const Side& L = g_rig.side[0];
        const int s_upper = g_rig.slot[L.upper], s_ft = g_rig.slot[L.ft], s_clav = g_rig.slot[L.clav];
        const int s_trunk[2] = {g_rig.slot[g_rig.spine2], g_rig.slot[g_rig.spine1]};
        // bind places (cm): the top of his shoulder, his armpit, the front of his shoulder, the middle of his upper arm
        const V up_arm[4] = {{20.5f, 5.0f, 147.5f}, {17.5f, 7.0f, 131.0f}, {19.0f, -3.5f, 139.0f}, {29.0f, 3.0f, 132.0f}};
        const float shares[] = {1.0f, 0.995f, 0.99f, 0.98f, 0.97f, 0.96f, 0.95f, 0.9f, 0.8f, 0.7f, 0.5f, 0.3f};
        float worst_new = 0, worst_old = 0, worst_s5 = 0, over_s5 = 0;
        bool elbow_whole = true, arm_at_shoulder = true;
        for (int pose_i = 0; pose_i < 2; pose_i++) {
            fresh();
            build(p0);
            Targets t = base_targets(face0);
            if (pose_i == 1) {  // his hands up before his chest, the elbows bent
                for (int k = 0; k < 2; k++) t.hand[k].wrist[2] += 25, t.hand[k].wrist[1] -= 15;
            }
            t.parts = 7;
            for (int i = 0; i < 20; i++) frame(t);
            const V E = g_f[L.ft].p;
            for (const V& v : up_arm) {
                for (const float u : shares) {
                    for (int o = 0; o < 3; o++) {  // the rest: his chest, his waist, half each with his clavicle
                        const int sl[3] = {s_upper, o == 2 ? s_clav : s_trunk[o], s_trunk[0]};
                        const float w[3] = {u, o == 2 ? 0.5f * (1 - u) : 1 - u, o == 2 ? 0.5f * (1 - u) : 0.0f};
                        V at;
                        float hidden;
                        skin(v, sl, w, 3, at, hidden);
                        const float d = len(at - E) / g_fsc;
                        if (tvr::glx::parts_shown(hidden) > 0 || tvr::glx::parts_drawn_hard(hidden)) worst_new = std::max(worst_new, d);
                        const float old_hidden = (w[1] * (sl[1] == s_clav ? 0.0f : 1.0f) + w[2]) * kPartHide;  // 0.6.11's mark
                        if (tvr::glx::parts_shown(old_hidden) > 0) worst_old = std::max(worst_old, d);
                    }
                }
            }
            for (int k = 0; k < 8; k++) {  // the elbow's ring (bind: round the elbow, 5 cm out), upper arm with forearm
                const float a = k * 0.785398f;
                const V v = g_rig.bind[L.ft].p + V{0, 5 * std::cos(a), 5 * std::sin(a)};
                for (const float u : {0.2f, 0.5f, 0.7f, 0.9f}) {
                    const int sl[2] = {s_upper, s_ft};
                    const float w[2] = {u, 1 - u};
                    V at;
                    float hidden;
                    skin(v, sl, w, 2, at, hidden);
                    elbow_whole = elbow_whole && tvr::glx::parts_shown(hidden) == 1.0f && tvr::glx::parts_drawn_hard(hidden);
                }
            }
            // torso and legs (5): the same skin
            t.parts = 5;
            for (int i = 0; i < 20; i++) frame(t);
            const V S = g_f[L.upper].p;
            for (const V& v : up_arm) {
                for (const float u : shares) {
                    const int sl[2] = {s_upper, s_clav};
                    const float w[2] = {u, 1 - u};
                    V at, place;
                    float hidden;
                    skin(v, sl, w, 2, at, hidden);
                    const float w1[1] = {1.0f};
                    skin(v, sl + 1, w1, 1, place, hidden);  // where his clavicle holds that dot
                    if (u == 1.0f) arm_at_shoulder = arm_at_shoulder && len(at - S) / g_fsc < 0.001f;
                    worst_s5 = std::max(worst_s5, len(at - S) / g_fsc);
                    over_s5 = std::max(over_s5, len(at - S) - len(place - S) * (1 - u) * 1.0001f);
                }
                const float* fm = g_tout + s_ft * 16;  // his forearm's matrix: gathered there too
                arm_at_shoulder = arm_at_shoulder && len(V{fm[12], fm[13], fm[14]} - S) / g_fsc < 0.05f && fm[0] == 0 && fm[5] == 0;
            }
        }
        std::printf("      hands only: the upper arm's skin shared with his trunk drawn up to %.2f cm from the elbow (0.6.11's mark: "
                    "%.2f cm); torso: his shoulder's skin within %.1f cm of the joint (past where his clavicle holds it: %.4f)\n",
                    worst_new, worst_old, worst_s5, over_s5);
        check(worst_new < 1.5f && worst_old > 5.0f && elbow_whole, "1.0.0 body_parts hands only: no sliver from the elbow up his "
                                                                     "arm (the shared skin within 1.5 cm of it), the elbow closed");
        check(arm_at_shoulder && over_s5 < 0.01f, "1.0.0 body_parts torso: an arm's own skin all in its shoulder joint, the shoulder "
                                                  "closed toward it");
    }

    // ---- random animation, places, scales, hands, leans, states: never NaN, the bones keep their lengths
    {
        std::mt19937 rng(1234);
        std::uniform_real_distribution<float> u(-1, 1);
        bool fine = true;
        float worst_len = 0, worst_step = 0;
        int worst_trial = -1, worst_frame = -1, worst_joint = -1;
        int spikes = 0;
        float worst_spike = 0;
        char spike_at[96] = "";
        int spikes_always = 0;  // 0.6.10 (arms_always): the same runs, his arms on the hands from the first frame
        for (int run = 0; run < 400; run++) {
            const int trial = run % 200;
            const bool always = run >= 200;
            if (run == 200) rng.seed(1234);
            fresh();
            Pose p;
            p.yaw = u(rng) * kPi;
            p.sc = trial % 3 == 0 ? 1.1f : 1.0f;
            p.at = V{u(rng) * 5000, u(rng) * 5000, u(rng) * 500};
            for (int j = 0; j < kJoints_n; j++) {
                const float amt = (j == g_rig.root) ? 0.4f : 0.5f;
                p.extra[j] = axis_angle(unit(V{u(rng), u(rng), u(rng)}), amt * u(rng));
            }
            build(p);
            const V view = unit(V{u(rng), u(rng), 0.0f});
            Targets t = base_targets(len(view) > 0.1f ? view : V{1, 0, 0});
            t.arms_always = always;
            t.body_state = trial % 4;
            put(V{u(rng), u(rng), u(rng)} * 35.0f, t.lean);
            for (int h = 0; h < 2; h++) {
                const Side& s = g_rig.side[h];
                if (trial % 5 == 4 && h == 1) continue;
                t.hand[h] = hand_at(h, g_w[s.upper].p + V{u(rng), u(rng), u(rng)} * 60.0f,
                                    axis_angle(unit(V{u(rng), u(rng), u(rng)}), u(rng) * 3.0f), (u(rng) + 1) / 2);
            }
            from_the_game(t);
            // each slotted joint's step every frame (the head left out: hidden), for the jump check below
            static float steps[30][kJoints_n];
            Fr prev[kJoints_n];
            int frames = 0;
            for (int i = 0; i < 30; i++) {
                if (!frame(t)) {
                    fine = false;
                    break;
                }
                fine = fine && all_finite(g_tout, kSlots_n * 16);
                worst_len = std::max(worst_len, lengths_err(g_f, p.sc));
                for (int j = 0; j < kJoints_n; j++) {
                    steps[i][j] = i > 0 ? len(g_f[j].p - prev[j].p) : 0.0f;
                    if (i > 0 && g_rig.slot[j] >= 0 && j != g_rig.head && steps[i][j] > worst_step) {
                        worst_step = steps[i][j];
                        worst_trial = trial, worst_frame = i, worst_joint = j;
                    }
                    prev[j] = g_f[j];
                }
                frames = i + 1;
            }
            // (arms_always: his arms on the hands from the first frame his body is drawn, so its first step has no step
            // before it to be measured against: counted from the second)
            if (always) {
                float dummy = 0;
                char where[96] = "";
                if (frames > 1) spikes_always += count_spikes(steps + 1, frames - 1, trial, dummy, where);
            } else {
                spikes += count_spikes(steps, frames, trial, worst_spike, spike_at);
            }
        }
        std::printf("      200 random poses x 30 frames: lengths worst %.3f units, a joint's most in a frame %.2f (trial %d "
                    "state %d, frame %d, %s); %d jumps (the worst step %.2f times its neighbours'%s)\n",
                    worst_len, worst_step, worst_trial, worst_trial % 4, worst_frame,
                    worst_joint >= 0 ? kJoints[worst_joint].name : "-", spikes, worst_spike, spike_at);
        check(fine, "random poses: always his, never NaN");
        check(worst_len < 0.1f, "random poses: upper arm, forearm, thigh and calf keep their lengths");
        check(spikes == 0, "random poses: no joint jumps (no frame's step over twice the steps either side of it + 2 units)");
        std::printf("      arms_always, the same runs: %d jumps\n", spikes_always);
        check(spikes_always == 0, "0.6.10 random poses, arms_always: no joint jumps");
        // The fastest any ease moves a joint: the whole body's half turn on the 25/s spring, pi * 25 / e = 28.9 rad/s,
        // 0.40 rad a frame, at his farthest joint from his head (his toes: 2.1 m at scale 1.1) = 84 units a frame.
        // (Session 16's first bound, 45, was below this: a view behind him turns him that fast by design.)
        check(worst_step < 88.0f, "random poses: no joint faster than a half turn eased in 0.15 s (88 units a frame)");
    }

    // ---- moving targets: the hands on random smooth paths, the view turning, the lean moving, the state and the
    // hands' tracking changing now and then: no jumps, never NaN
    {
        std::mt19937 rng(99);
        std::uniform_real_distribution<float> u(-1, 1);
        bool fine = true;
        int spikes = 0;
        float worst_spike = 0, worst_len = 0;
        char spike_at[96] = "";
        int spikes_always = 0;  // 0.6.10 (arms_always): the same runs, each hand tracked from the start
        float worst_always = 0;
        char always_at[96] = "";
        for (int run = 0; run < 120; run++) {
            const int trial = run % 60;
            const bool always = run >= 60;
            if (run == 60) rng.seed(99);
            fresh();
            Pose p;
            p.yaw = u(rng) * kPi;
            for (int j = 0; j < kJoints_n; j++) p.extra[j] = axis_angle(unit(V{u(rng), u(rng), u(rng)}), 0.3f * u(rng));
            build(p);
            V centre[2], radius[2], spin[2];
            float rate[2];
            for (int h = 0; h < 2; h++) {
                centre[h] = g_w[g_rig.side[h].upper].p + V{u(rng), u(rng), u(rng)} * 35.0f;
                radius[h] = V{u(rng), u(rng), u(rng)} * 30.0f;
                spin[h] = unit(V{u(rng), u(rng), u(rng)});
                rate[h] = 2.0f + 4.0f * (u(rng) + 1);  // radians a second round the path (up to ~3 m/s)
            }
            const float view0 = u(rng) * kPi, view_rate = u(rng) * 3.0f;
            static float steps[120][kJoints_n];
            Fr prev[kJoints_n];
            int frames = 0;
            for (int i = 0; i < 120; i++) {
                const float tt = i * kDt;
                const V view = mul(axis_angle(V{0, 0, 1}, view0 + view_rate * tt), V{0, -1, 0});
                Targets t = base_targets(view);
                t.arms_always = always;
                t.body_state = (i / 40 + trial) % 4;
                put(V{std::sin(tt * 3.0f) * 20.0f, std::cos(tt * 2.0f) * 15.0f, -10.0f + 10.0f * std::sin(tt * 4.0f)},
                    t.lean);
                for (int h = 0; h < 2; h++) {
                    if ((i / 30 + h + trial) % 4 == 3 && (!always || i >= 30)) continue;  // this hand not tracked for a while
                    const V w = centre[h] + mul(axis_angle(spin[h], rate[h] * tt), radius[h]);
                    t.hand[h] = hand_at(h, w, axis_angle(spin[h], 0.7f * rate[h] * tt), 0.5f + 0.5f * std::sin(tt * 5.0f));
                }
                if (!frame(t)) {
                    fine = false;
                    break;
                }
                fine = fine && all_finite(g_tout, kSlots_n * 16);
                worst_len = std::max(worst_len, lengths_err(g_f, p.sc));
                for (int j = 0; j < kJoints_n; j++) {
                    steps[i][j] = i > 0 ? len(g_f[j].p - prev[j].p) : 0.0f;
                    prev[j] = g_f[j];
                }
                frames = i + 1;
            }
            if (always) {
                if (frames > 1) spikes_always += count_spikes(steps + 1, frames - 1, trial, worst_always, always_at);
            } else {
                spikes += count_spikes(steps, frames, trial, worst_spike, spike_at);
            }
        }
        std::printf("      60 moving runs x 120 frames: lengths worst %.3f; %d jumps (the worst step %.2f times its "
                    "neighbours'%s)\n", worst_len, spikes, worst_spike, spike_at);
        check(fine && worst_len < 0.1f, "moving targets: always his, never NaN, the bones their lengths");
        check(spikes == 0, "moving targets: no joint jumps");
        std::printf("      arms_always: the same runs, each hand tracked from the start then lost and back now and then: %d "
                    "jumps (the worst step %.2f times its neighbours'%s; frames counted from 1)\n", spikes_always, worst_always,
                    always_at);
        check(spikes_always == 0, "0.6.10 moving targets, arms_always: a hand lost and back, no joint jumps");
    }

    // ---- 0.6.1: his arm as long as the player's. The wrist on the controller wherever the player's hand is within the
    // longest arm (kStraight of kStretchMost's reach from his shoulder); the reach learned as the hand goes out, ebbing
    // back slowly while it stays in; status gives the drawn wrist and line of each settled hand
    {
        fresh();
        build(p0);
        g_reach_k = kStretchFirst;
        Targets t = base_targets(face0);
        const Side& s = g_rig.side[0];
        const V left = cross(V{0, 0, 1}, face0);
        const float arm = s.l_upper + s.l_fore;
        // a hand held out 60 cm (his own arm is 44): the wrist on it at once (the stretch it needs), the reach learned
        const V out60 = g_w[s.upper].p + unit(face0 * 1.0f + left * 0.25f - V{0, 0, 0.3f}) * 60.0f;
        t.hand[0] = hand_at(0, out60, M3{}, 0.2f);
        float worst = 0;
        for (int i = 0; i < 80; i++) {
            frame(t);
            if (i >= 14) worst = std::max(worst, len(g_f[s.hand].p - out60));
        }
        const float learned = g_reach_k;
        // (the clavicle turned toward the far hand brings his shoulder a little nearer it)
        const float need = len(out60 - g_f[s.upper].p) / (kStraight * arm);
        std::printf("      a hand 60 cm out: the wrist %.3f units off at most once eased in; the reach learned %.3f (%.1f cm; "
                    "it needs %.3f)\n", worst, learned, learned * arm, need);
        check(worst < 0.05f, "a hand 60 cm out (his arm 44): the wrist on the controller (under 0.5 mm)");
        check(need > 1.28f && std::fabs(learned - need) < 0.01f, "and the player's reach learned from it in about a second");
        const Status st = status();
        check(st.settled[0] && !st.settled[1] && len(vec(st.wrist[0]) - g_f[s.hand].p) < 0.01f &&
                  dot(vec(st.line[0]), unit(vec(t.hand[0].fingers))) > 0.999f && std::fabs(st.reach - learned * arm) < 0.01f,
              "status: that hand settled, its drawn wrist and line, the reach");
        // the hand back in, 35 cm: the wrist still on it (the elbow bent more); the reach ebbs over a minute
        const V in35 = g_w[s.upper].p + unit(face0 * 1.0f + left * 0.3f - V{0, 0, 0.6f}) * 35.0f;
        t.hand[0] = hand_at(0, in35, M3{}, 0.2f);
        worst = 0;
        for (int i = 0; i < 72 * 60; i++) {
            frame(t);
            if (i >= 30) worst = std::max(worst, len(g_f[s.hand].p - in35));
        }
        std::printf("      the hand 35 cm out for a minute: the wrist %.3f units off at most; the reach %.3f\n", worst,
                    g_reach_k);
        check(worst < 0.05f, "a hand 35 cm out: the wrist on the controller");
        const float left_of = (g_reach_k - kStretchFirst) / (learned - kStretchFirst);  // e^-0.5 for one arm's minute
        check(left_of > 0.55f && left_of < 0.66f, "the reach ebbs slowly while the hands stay in (kReachEbb)");
        // random places within the longest arm: the wrist on the controller every time
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> u(-1, 1);
        worst = 0;
        int n = 0;
        for (int k = 0; k < 150; k++) {
            V d = V{u(rng), u(rng), u(rng)};
            if (len(d) < 0.2f) continue;
            d = unit(d);
            if (dot(d, face0) < -0.3f) d = d - face0 * (2.0f * dot(d, face0));  // not through his own chest
            const float r = 30.0f + 32.0f * (0.5f + 0.5f * u(rng));             // 30 to 62 cm
            const V want = g_w[s.upper].p + d * r;
            t.hand[0] = hand_at(0, want, axis_angle(d, u(rng)), 0.3f);
            for (int i = 0; i < 40; i++) frame(t);
            worst = std::max(worst, len(g_f[s.hand].p - want));
            n++;
        }
        std::printf("      %d random hands 30 to 62 cm out: the wrist %.3f units off at most\n", n, worst);
        check(worst < 0.1f, "random hands within the longest arm: the wrist on the controller (under 1 mm)");
        g_reach_k = kStretchFirst;
    }

    // ---- 0.6.1: in the air the turn is about his heading, not the pelvis's front: a flip (pitched forward 0, 60, 120
    // degrees) turns him the same way (the front alone points backwards past 90 degrees of a flip)
    {
        const V view = mul(axis_angle(V{0, 0, 1}, 1.4f), face0);  // 80 degrees to his left
        float turned[3] = {};
        const float pitch[3] = {0.0f, 60.0f, 120.0f};
        for (int k = 0; k < 3; k++) {
            fresh();
            Pose p = p0;
            const Fr& b = g_rig.bind[g_rig.root];
            p.extra[g_rig.root] = mul(mul(tr(b.r), axis_angle(V{1, 0, 0}, pitch[k] * kDeg)), b.r);
            build(p);
            Targets t = base_targets(view);
            t.body_state = 2;
            for (int i = 0; i < 60; i++) frame(t);
            turned[k] = status().turned;
        }
        std::printf("      in the air, pitched 0, 60, 120 deg: turned %.1f, %.1f, %.1f deg toward the view\n", turned[0],
                    turned[1], turned[2]);
        check(std::fabs(turned[0] - 80) < 2 && std::fabs(turned[1] - 80) < 2 && std::fabs(turned[2] - 80) < 2,
              "in the air: a flip turns him toward the player's chest the same way (his heading kept)");
    }

    // ---- 0.6.1: on a wall lying along it (his long axis level): the pelvis the game's, the chest twisted about his
    // own long axis toward the player's chest, 50 degrees at most; the axis itself kept. 1.0.1 (item 55 b, ON PURPOSE: was
    // 50 only): 20 degrees with wall_natural (the default), 50 with it off
    for (const bool natural : {true, false}) {
        fresh();
        Pose p = p0;
        const Fr& b = g_rig.bind[g_rig.root];
        p.extra[g_rig.root] = mul(mul(tr(b.r), axis_angle(V{1, 0, 0}, 90.0f * kDeg)), b.r);  // face down, head forward
        build(p);
        const V axis0 = unit(g_w[g_rig.neck].p - g_w[g_rig.pelvis].p);
        const V left = cross(V{0, 0, 1}, face0);
        Targets t = base_targets(left);  // the player's chest: his left, level (square to his long axis)
        t.body_state = 3;
        t.wall_natural = natural;
        for (int i = 0; i < 60; i++) frame(t);
        const V axis1 = unit(g_f[g_rig.neck].p - g_f[g_rig.pelvis].p);
        const V f0 = unit(perp(mul(g_w[g_rig.spine2].r, g_rig.face_spine2), axis0));
        const V f1 = unit(perp(mul(g_f[g_rig.spine2].r, g_rig.face_spine2), axis0));
        const float tw = angle_about(f0, f1, axis0) / kDeg, want = angle_about(f0, left, axis0) / kDeg;
        const float pelvis = rot_err(g_f[g_rig.pelvis].r, g_w[g_rig.pelvis].r) / kDeg;
        std::printf("      lying on a wall (wall_body_natural %d): the axis level %.2f; the chest twisted %.1f deg about it (the "
                    "view %.1f), the pelvis %.2f deg off, the axis %.2f deg off\n", natural, std::fabs(dot(axis0, V{0, 0, 1})),
                    tw, want, pelvis, std::acos(std::clamp(dot(axis0, axis1), -1.0f, 1.0f)) / kDeg);
        check(std::fabs(dot(axis0, V{0, 0, 1})) < 0.2f && std::fabs(std::fabs(tw) - (natural ? 20 : 50)) < 3 && tw * want > 0 &&
                  pelvis < 0.5f && dot(axis0, axis1) > std::cos(3.0f * kDeg),
              natural ? "1.0.1 lying on a wall: the chest twisted about his own long axis toward the view (20 deg), the pelvis the game's"
                      : "lying on a wall, wall_body_natural off: the chest twisted toward the view (50 deg, 0.6.1's), the pelvis the game's");
    }

    // ---- 1.0.1 (item 55 b; the owner: "when on a wall and climbing, and looking behind you or something, the body can look
    // weird ... make it so that looks better, more natural"; option wall_body_natural): climbing a wall in front of him (its
    // normal out of it toward him, as the game's player+0x428), the player's view swept all round in 15 degree steps, his
    // lean none, into the wall, away from it and to the side: his chest twisted 20 degrees at most about his own long axis,
    // no joint of his trunk (spine, neck, head, clavicles) more than 1 cm deeper into the wall than the game's own pose has
    // it, his pelvis and legs the game's (turned not at all, his legs as the game has them from his pelvis); with it off,
    // 0.6.1's (the chest 50 degrees round, the trunk bent into the wall by a lean into it)
    {
        const V up{0, 0, 1};
        const V n = face0 * -1.0f;  // (he faces the wall)
        const int trunk[7] = {g_rig.spine, g_rig.spine1, g_rig.spine2, g_rig.neck, g_rig.head, g_rig.side[0].clav,
                              g_rig.side[1].clav};
        const auto deepest = [&](const Fr* B) {
            float d = 1e30f;
            for (int j : trunk) d = std::min(d, dot(B[j].p, n));
            return d;
        };
        const V leans[4] = {V{}, face0 * 20.0f, n * 20.0f, cross(face0, up) * 15.0f};  // none, into it, away, to his right
        const char* lean_name[4] = {"none", "20 cm into the wall", "20 cm away", "15 cm to the side"};
        float most[2][4] = {}, deep[2][4] = {}, pelvis_most[2] = {}, legs_most[2] = {};
        for (int natural = 1; natural >= 0; natural--) {
            for (int k = 0; k < 4; k++) {
                for (int a = 0; a < 360; a += 15) {
                    fresh();
                    build(p0);
                    const float game_deep = deepest(g_w);
                    const V view = mul(axis_angle(up, static_cast<float>(a) * kDeg), face0);
                    Targets t = base_targets(view);
                    t.body_state = 3;
                    t.wall_natural = natural != 0;
                    t.wall_valid = true;
                    put(n, t.wall_n);
                    put(leans[k], t.lean);
                    from_the_game(t);
                    for (int i = 0; i < 40; i++) frame(t);
                    // (about his long axis as posed: a lean bends it, and the chest's tilt with it is no twist)
                    const V axis1 = unit(g_f[g_rig.neck].p - g_f[g_rig.pelvis].p);
                    const V f0 = unit(perp(mul(g_w[g_rig.spine2].r, g_rig.face_spine2), axis1));
                    const V f1 = unit(perp(mul(g_f[g_rig.spine2].r, g_rig.face_spine2), axis1));
                    most[natural][k] = std::max(most[natural][k], std::fabs(angle_about(f0, f1, axis1)) / kDeg);
                    deep[natural][k] = std::max(deep[natural][k], game_deep - deepest(g_f));
                    pelvis_most[natural] = std::max(pelvis_most[natural], rot_err(g_f[g_rig.pelvis].r, g_w[g_rig.pelvis].r) / kDeg);
                    for (const Side& S : g_rig.side) {
                        const int legs[3] = {S.thigh, S.calf, S.foot};
                        for (int j : legs) {
                            const V own = mul(tr(g_f[g_rig.pelvis].r), g_f[j].p - g_f[g_rig.pelvis].p);
                            const V game = mul(tr(g_w[g_rig.pelvis].r), g_w[j].p - g_w[g_rig.pelvis].p);
                            legs_most[natural] = std::max(legs_most[natural], len(own - game));
                        }
                    }
                }
                std::printf("      1.0.1 on a wall, the view all round, lean %s (wall_body_natural %d): the chest twisted %.1f deg "
                            "at most, his trunk %.2f cm deeper than the game's at most\n", lean_name[k], natural, most[natural][k],
                            deep[natural][k]);
            }
            std::printf("      ... (wall_body_natural %d) his pelvis turned %.2f deg off the game's at most, his legs from it "
                        "%.2f units off\n", natural, pelvis_most[natural], legs_most[natural]);
        }
        bool twist_ok = true, deep_ok = true;
        for (int k = 0; k < 4; k++) twist_ok = twist_ok && most[1][k] < 20.5f, deep_ok = deep_ok && deep[1][k] < 1.0f;
        check(twist_ok, "1.0.1 on a wall (wall_body_natural): the view anywhere round him, any lean: his chest twisted 20 degrees "
              "at most about his own long axis");
        check(deep_ok, "1.0.1 on a wall (wall_body_natural): no joint of his trunk more than 1 cm deeper into the wall than the "
              "game's own pose, whatever the view and the lean");
        check(pelvis_most[1] < 0.5f && legs_most[1] < 0.3f, "1.0.1 on a wall (wall_body_natural): his pelvis and legs the game's");
        check(most[0][0] > 45.0f && deep[0][1] > 2.0f, "on a wall, wall_body_natural off: 0.6.1's own (the chest 50 degrees round, "
              "a lean into the wall bends his trunk into it): the test above tells them apart");
    }
    {  // 1.0.1 (item 55 b): his body as it was in every other state (0 standing, 1 running, 2 in the air, 4 swinging): the
       // option and a wall's normal change nothing there, to the last bit
        const V up{0, 0, 1};
        const V view = mul(axis_angle(up, 2.6f), face0);
        float diff = 0;
        for (const int state : {0, 1, 2, 4}) {
            Fr a[kJoints_n];
            for (int pass = 0; pass < 2; pass++) {
                fresh();
                build(p0);
                Targets t = base_targets(view);
                t.body_state = state;
                put(V{8, -5, -6}, t.lean);
                t.wall_natural = pass == 0;
                t.wall_valid = pass == 0;
                put(face0 * -1.0f, t.wall_n);
                from_the_game(t);
                for (int i = 0; i < 40; i++) frame(t);
                for (int j = 0; j < kJoints_n; j++) {
                    if (pass == 0) a[j] = g_f[j];
                    else diff = std::max(diff, len(a[j].p - g_f[j].p) + rot_err(a[j].r, g_f[j].r));
                }
            }
        }
        std::printf("      1.0.1 states 0, 1, 2, 4 with wall_body_natural and a wall's normal against without: %.6f at most\n", diff);
        check(diff == 0.0f, "1.0.1 standing, running, in the air and swinging: wall_body_natural changes nothing");
    }
    {  // 1.0.1 (item 55 b): onto the wall and off it again, looking behind him and leaning into it: no joint jumps (the
       // turn's own ease, 14 units a frame at most, and no spike: what the lean into the wall no longer bends comes back
       // on the eases, never in a frame)
        const V up{0, 0, 1};
        const V view = mul(axis_angle(up, 3.0f), face0);
        float most[2] = {0, 0}, worst = 0;
        char where[96] = "";
        int spikes = 0;
        static float steps[101][kJoints_n];
        for (int natural = 0; natural < 2; natural++) {
            fresh();
            build(p0);
            Targets t = base_targets(view);
            t.body_state = 2;
            t.wall_natural = natural != 0;
            put(face0 * 20.0f, t.lean);
            put(face0 * -1.0f, t.wall_n);
            from_the_game(t);
            for (int i = 0; i < 30; i++) frame(t);
            Fr prev[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
            for (int i = 0; i < 100; i++) {
                t.body_state = i < 50 ? 3 : 2;
                t.wall_valid = i < 50;
                frame(t);
                for (int j = 0; j < kJoints_n; j++) {
                    steps[i + 1][j] = len(g_f[j].p - prev[j].p);
                    if (g_rig.slot[j] >= 0 && j != g_rig.head) most[natural] = std::max(most[natural], steps[i + 1][j]);
                    prev[j] = g_f[j];
                }
            }
            if (natural) spikes = count_spikes(steps + 1, 100, 0, worst, where);
        }
        std::printf("      1.0.1 onto the wall and off it, looking behind, leaning in: a joint's most in a frame %.2f units "
                    "(wall_body_natural off %.2f), %d spikes (the most against its neighbours %.2f%s)\n", most[1], most[0],
                    spikes, worst, where);
        check(most[1] < 14.0f && spikes == 0, "1.0.1 onto the wall and off it (wall_body_natural): eased, no joint jumps");
    }

    {  // 0.6.8 head_drawn: only while his head is collapsed lately
        fresh();
        build(p0);
        Targets t = base_targets(face0);
        for (int i = 0; i < 5; i++) frame(t);
        float off[3] = {0, 0, 0};
        const bool now = head_drawn(off);
        for (int i = 0; i < 3; i++) begin_frame(++g_fr);
        const bool later = head_drawn(off);
        t.hide_head = false;
        for (int i = 0; i < 5; i++) frame(t);
        const bool shown = head_drawn(off);
        check(now && !later && !shown, "0.6.8 head_drawn: true while his head is collapsed, false three frames on without "
                                       "his palette, false with his head shown");
    }

    // ---- 1.0.0 his arms' near-eye fade by rings (skin_ik.h TVR_ARM_RINGS; the owner's 0.6.10 video at 360.3 s: a raised
    // forearm cut by a curve that left a thin dark horn by the elbow). Rings of skin round his forearm, weighted as his
    // suits' meshes are (a ring shares its weights), his forearm raised before his face: how unlike the dots of one ring are
    // shown. By each dot's own distance (0.6.10's way) a ring is half gone, half there.
    {
#ifdef TVR_ARM_RINGS
        fresh();
        Pose p;
        build(p);
        const V view{0, -1, 0}, up{0, 0, 1}, rt = unit(cross(view, up));
        const V eye = g_w[g_rig.head].p + up * 7.0f + view * 10.0f;
        const float gone = 10, full = 22;
        float eyes[2][3];
        put(eye - rt * 3.2f, eyes[0]), put(eye + rt * 3.2f, eyes[1]);
        float worst_old = 0, worst_new = 0, most = 0, least = 1, hold = 0;
        int faded = 0;
        bool far_ok = true, slots_ok = true, plain_ok = true;
        const Side& R = g_rig.side[1];
        for (int k = 0; k < 40; k++) {
            Targets t = base_targets(view);
            t.neck_lid = true;
            // his right wrist from far before him in to his face and over it, the elbow coming by his eyes
            const float a = static_cast<float>(k) / 39.0f;
            const V w = eye + rt * (14 - 26 * a) + view * (46 - 30 * a) + up * (-12 + 20 * a);
            for (int h = 0; h < 2; h++) {
                t.hand[h].valid = true;
                put(h == 1 ? w : eye - rt * 25.0f + view * 45.0f - up * 25.0f, t.hand[h].wrist);
                put(unit(h == 1 ? view * 0.6f + up * 0.8f - rt * 0.2f : view), t.hand[h].fingers);
                put(unit(h == 1 ? view * -0.8f + up * 0.6f : up), t.hand[h].back);
            }
            set_fade_eyes(eyes, gone, full);
            for (int i = 0; i < (k == 0 ? 80 : 12); i++) frame(t);
            const auto q_of = [&](int slot) {
                const float m = g_tout[slot * 16 + 11];
                slots_ok = slots_ok && static_cast<int>(m) == slot + 1 && m - std::floor(m) > 0.01f && m - std::floor(m) < 0.99f;
                return m - std::floor(m);
            };
            for (int s = 0; s < kSlots_n; s++) q_of(s);
            const int sf = g_rig.slot[R.ft], s1 = g_rig.slot[R.ft1], sh = g_rig.slot[R.hand], su = g_rig.slot[R.upper];
            const V E = g_f[R.ft].p, M = g_f[R.ft1].p, W = g_f[R.hand].p;
            const V ax = unit(W - E), n1 = unit(cross(ax, std::fabs(ax.z) < 0.9f ? up : rt)), n2 = cross(ax, n1);
            for (int r = 0; r <= 10; r++) {
                const float u = static_cast<float>(r) / 10;  // 0 the elbow .. 1 the wrist
                const V c = u < 0.5f ? E + (M - E) * (2 * u) : M + (W - M) * (2 * u - 1);
                // (his mesh: the elbow's ring half his upper arm's, the middle's 0.6 / 0.4, the wrist's 0.4 / 0.6)
                const float q = u < 0.2f   ? 0.5f * (1 - 5 * u) * q_of(su) + (0.5f + 2.5f * u) * q_of(sf)
                                : u < 0.5f ? q_of(sf) * (1 - 0.4f * (u - 0.2f) / 0.3f) + q_of(s1) * 0.4f * (u - 0.2f) / 0.3f
                                : u < 0.8f ? q_of(sf) * 0.6f * (0.8f - u) / 0.3f + q_of(s1) * (1 - 0.6f * (0.8f - u) / 0.3f)
                                           : q_of(s1) * (1 - 0.6f * (u - 0.8f) / 0.2f) + q_of(sh) * 0.6f * (u - 0.8f) / 0.2f;
                const float rad = 5.2f - 2.2f * u;
                float o0 = 1, o1 = 0;
                const float shown = tvr::glx::ring_shown(q);  // (one for the whole ring: its weights are one)
                for (int d = 0; d < 24; d++) {
                    const V at = c + (n1 * std::cos(d * 15 * kDeg) + n2 * std::sin(d * 15 * kDeg)) * rad;
                    if (dot(at - c, eye - at) < 0) continue;  // (its far side is not seen)
                    const float own = std::clamp((len(at - vec(eyes[1])) - gone) / (full - gone), 0.0f, 1.0f);
                    o0 = std::min(o0, own), o1 = std::max(o1, own);
                }
                worst_old = std::max(worst_old, o1 - o0);
                // nothing that was whole is now faded past a light touch, nothing gone at the eye is now solid
                if (o0 >= 1) hold = std::max(hold, 1 - shown);
                if (o1 < 0.35f) worst_new = std::max(worst_new, shown);
                most = std::max(most, shown), least = std::min(least, shown);
                if (shown < 1) faded++;
            }
            far_ok = far_ok && std::fabs(q_of(g_rig.slot[g_rig.spine2]) - 0.98f) < 1e-3f;
        }
        std::printf("      1.0.0 arm rings: a ring's own dots differed by up to %.2f (by each dot's distance), now 0; shown %.2f to "
                    "%.2f, %d rings faded; a ring whole before at least %.2f shown, one nearly gone before at most %.2f\n",
                    worst_old, least, most, faded, 1 - hold, worst_new);
        check(worst_old > 0.3f && least < 0.1f && most == 1 && faded > 20,
              "1.0.0 arm rings: his forearm before his eyes, faded in and out (and by each dot's own distance a ring was cut through)");
        check(hold < 0.75f && worst_new < 0.45f, "1.0.0 arm rings: gone at the eyes, whole where it was whole for both of them");
        check(slots_ok && far_ok, "1.0.0 arm rings: each matrix's slot still read from its mark, his trunk never faded by them");
        set_fade_eyes(nullptr);
        Targets t = base_targets(view);
        frame(t);
        for (int s = 0; s < kSlots_n; s++) plain_ok = plain_ok && g_tout[s * 16 + 11] == static_cast<float>(s + 1);
        check(plain_ok, "1.0.0 arm rings: no eyes told (the near fade off): the marks as 0.6.11's");
#else
        check(false, "1.0.0 arm rings: his arms' near-eye fade cut by each dot's own distance (a horn by the elbow)");
#endif
    }

    // ---- 1.0.0 (session 74) his arms against people's: arms within a person's joints' ranges (players 1.5 to 2 m, standing),
    // the controller where their wrist and hand are: his forearm wound no further than a forearm turns, his elbow near theirs
    {
        std::mt19937 rng(7);
        std::normal_distribution<float> n01(0, 1);
        std::uniform_real_distribution<float> u01(0, 1);
        const V fwd{0, -1, 0}, up{0, 0, 1}, right = cross(fwd, up);
        build(Pose{});
        std::vector<float> elbows;
        int wound = 0, arms = 0;
        float wrist = 0, most_wound = 0;
        for (int i = 0; i < 2400; i++) {
            const int side = i & 1;
            const float out = side == 1 ? 1.0f : -1.0f, ht = 150 + 50 * u01(rng);
            // the upper arm's way from hanging (th), from the side (0) to ahead (90) and across; its turn in; the elbow's bend;
            // the forearm's turn (+: the palm down), the wrist's bend and its tilt
            const float th = std::clamp(45 + 45 * n01(rng), 0.0f, 170.0f) * kDeg, az = std::clamp(60 + 50 * n01(rng), -80.0f, 130.0f) * kDeg;
            const float psi = std::clamp(15 + 30 * n01(rng), -80.0f, 80.0f) * kDeg, el = (5 + 135 * u01(rng)) * kDeg;
            const float turn = std::clamp(15 + 40 * n01(rng), -85.0f, 85.0f) * kDeg, flex = std::clamp(-5 + 25 * n01(rng), -65.0f, 65.0f) * kDeg;
            const float tilt = std::clamp(5 + 10 * n01(rng), -20.0f, 35.0f) * kDeg;
            // (a right arm: x to his side, y ahead, z up; the left its mirror image)
            const V d{std::sin(th) * std::cos(az), std::sin(th) * std::sin(az), -std::cos(th)};
            const V side_of = mul(mul(axis_angle(d, -psi), between(V{0, 0, -1}, d)), V{1, 0, 0});  // the elbow's outer side
            const V fore = mul(axis_angle(side_of, el), d);
            V palm = mul(axis_angle(fore, -turn), -side_of), f = fore;
            const M3 bend = axis_angle(unit(cross(f, palm)), flex);
            f = mul(bend, f), palm = mul(bend, palm);
            f = mul(axis_angle(unit(cross(f, -cross(f, palm))), tilt), f);
            const auto world = [&](V a) { return right * (a.x * out) + fwd * a.y + up * a.z; };
            const V shoulder = g_w[g_rig.head].p + up * (7 - 0.118f * ht) + fwd + right * (out * 0.1125f * ht);
            const V elbow = shoulder + world(d) * (0.186f * ht), w = elbow + world(fore) * (0.146f * ht);
            const auto off_trunk = [&](V q) {
                const V a = g_w[g_rig.pelvis].p, b = g_w[g_rig.neck].p - a;
                return len(q - (a + b * std::clamp(dot(q - a, b) / dot(b, b), 0.0f, 1.0f)));
            };
            if (off_trunk(elbow) < 14 || off_trunk(w) < 14) continue;  // (no arm through himself)
            fresh();
            Targets t = base_targets(fwd);
            t.span_m = 0.00889f * ht;  // (measured: wrist to wrist)
            t.hand[side].valid = true;
            put(w, t.hand[side].wrist), put(world(f), t.hand[side].fingers), put(-world(palm), t.hand[side].back);
            frame(t), frame(t);
            const Side& s = g_rig.side[side];
            const V S = g_f[s.upper].p, E = g_f[s.ft].p, W = g_f[s.hand].p;
            // his forearm's turn against the elbow's hinge: 0 the palm facing in, the thumb up, 90 either way a person's most
            const auto back = [&](V a) { return V{dot(a, right) * out, dot(a, fwd), dot(a, up)}; };
            const V a1 = unit(back(E - S)), a2 = unit(back(W - E)), in = unit(cross(a1, a2)) * -1.0f;
            const V hf = unit(back(world(f))), hp = unit(perp(back(world(palm)), hf));
            const M3 hand = mul(cols(hf, hp, cross(hf, hp)), tr(cols(a2, in, cross(a2, in))));
            const Q q = to_quat(mul(tr(between(a2, hf)), hand));
            const float got = std::fabs(wrap(2 * std::atan2(q.x * a2.x + q.y * a2.y + q.z * a2.z, q.w))) / kDeg;
            wound += got > 95;
            most_wound = std::max(most_wound, got);
            wrist = std::max(wrist, len(W - w));
            elbows.push_back(len(E - elbow));
            arms++;
        }
        std::sort(elbows.begin(), elbows.end());
        const float share = 100.0f * wound / std::max(arms, 1), e50 = elbows[arms / 2], e99 = elbows[arms * 99 / 100];
        std::printf("      %d people's arms: the forearm wound past 95 deg in %.1f%% (%.0f at most), the elbow %.1f cm off theirs in the middle, "
                    "99 of 100 within %.1f; the wrist %.3f off at most\n", arms, share, most_wound, e50, e99, wrist);
        check(arms > 2000 && share < 1.5f, "1.0.0 people's arms: his forearm turned no further than a forearm turns (the palm down at the side, up ahead)");
        check(e50 < 9.5f && e99 < 24.0f, "1.0.0 people's arms: his elbow near theirs");
        check(wrist < 0.5f, "1.0.0 people's arms: his wrist on the controller (a 2 m player's farthest reach within 5 mm)");
    }

    // ---- 1.0.0 (session 74) the player crouches deep, kneels, sits down on the floor, or stands up from a seated centre: his
    // head stays at the eyes (0.6.x: his legs folded 44 cm and no more; the eyes sank up to 75 cm into his chest)
    {
        float worst[4] = {0, 0, 0, 0}, feet = 0, step = 0;
        for (int state : {0, 1, 3}) {
            fresh();
            build(p0);
            Targets t = base_targets(face0);
            t.body_state = state;
            for (int i = 0; i < 30; i++) frame(t);
            Fr prev[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
            // down 1.2 m at 1 m/s, then up to 40 cm over where he stood
            for (int i = 0; i <= 200; i++) {
                const float z = i <= 86 ? -i * 1.395f : std::min(40.0f, -120.0f + (i - 86) * 1.6f);
                put(V{0, 0, z}, t.lean);
                frame(t);
                worst[state] = std::max(worst[state], len(g_f[g_rig.head].p - (g_w[g_rig.head].p + V{0, 0, z})));
                if (state == 0 && i <= 40) {  // (to 56 cm down his feet stay where they are)
                    for (const Side& s : g_rig.side) feet = std::max(feet, len(g_f[s.foot].p - g_w[s.foot].p));
                }
                for (int j = 0; j < kJoints_n; j++) {
                    if (g_rig.slot[j] >= 0 && j != g_rig.head) step = std::max(step, len(g_f[j].p - prev[j].p));
                    prev[j] = g_f[j];
                }
            }
        }
        std::printf("      down 1.2 m and up to +0.4: his head off the eyes' at most %.1f standing, %.1f running, %.1f on a wall (units); "
                    "his feet moved %.2f to 56 cm down; a joint's most in a frame %.1f\n", worst[0], worst[1], worst[3], feet, step);
        check(worst[0] < 4.0f && worst[1] < 4.0f && worst[3] < 1.0f, "1.0.0 a deep crouch, the floor, standing up: his head at the player's all the way");
        check(feet < 0.3f, "1.0.0 ... his feet planted as far as a deep squat goes");
        check(step < 9.0f, "1.0.0 ... with no jump (the knees as the straight legs begin to bend)");
    }

    // ---- 1.0.0 (session 74) the player's span measured (the owner's 1.48 m): far reaches end on the controller, and his arms
    // keep their length as the game's animation draws his shoulders together
    {
        const Side& s = g_rig.side[1];
        float worst = 0, least = 1e9f, longest = 0;
        for (int k = 0; k < 2; k++) {
            fresh();
            Pose p;
            for (const Side& q : g_rig.side) {
                const float in = k == 0 ? 0.0f : dot(mul(axis_angle(V{0, 0, 1}, 0.4f), g_rig.bind[q.upper].p - g_rig.bind[q.clav].p),
                                                    g_rig.bind[q.upper].p - g_rig.bind[q.clav].p) > 0 ? 0.5f : -0.5f;
                p.extra[q.clav] = axis_angle(V{0, 1, 0}, in);
            }
            build(p);
            Targets t = base_targets(V{0, -1, 0});
            t.span_m = 1.48f;
            for (const V& d : {V{0, -0.30f, -0.2f}, V{0, -1, 0}, V{0, -0.2f, 1}, V{-1, 0, 0}, V{0.2f, -1, 0.3f}}) {
                const float far = d.y == -0.30f ? 35.0f : 64.0f;
                t.hand[1] = hand_at(1, g_w[s.upper].p + unit(d) * far, M3{}, 0.2f);
                for (int i = 0; i < 40; i++) frame(t);
                worst = std::max(worst, len(g_f[s.hand].p - vec(t.hand[1].wrist)));
                if (far < 40) {
                    const float arm = len(g_f[s.ft].p - g_f[s.upper].p) + len(g_f[s.hand].p - g_f[s.ft].p);
                    least = std::min(least, arm), longest = std::max(longest, arm);
                }
            }
        }
        std::printf("      a span of 1.48 m: hands to 64 cm from his shoulder: the wrist %.2f units off at most; his arm %.1f to %.1f long "
                    "as the game's shoulders move\n", worst, least, longest);
        check(worst < 0.1f, "1.0.0 a measured span: the wrist on the controller in every far reach");
        check(longest - least < 0.1f, "1.0.0 a measured span: his arms one length whatever the game's shoulders do");
    }

    // ---- 1.0.0 (session 74) landings and leaps: the game's head drops or rises by up to 60 cm in a moment and the eyes follow it
    // steadied (Targets.bob), the player standing or crouched by half a metre: his head stays at the eyes all the way (0.6.x: up to
    // 34 cm off; his chest in the eyes, or the whole of him hung under them)
    {
        float most = 0, step = 0;
        for (int run = 0; run < 20; run++) {
            const float off0 = 30.0f * (run % 5 - 2), low = run < 10 ? 0.0f : -50.0f;
            const bool leap = run / 5 % 2 == 1;
            fresh();
            build(Pose{});
            Targets t = base_targets(V{0, -1, 0});
            t.lean[2] = low;
            t.body_state = leap ? 0 : 2;
            for (int i = 0; i < 40; i++) frame(t);
            t.body_state = leap ? 2 : 0;
            Fr prev[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
            for (int i = 0; i < 60; i++) {
                t.bob[2] = off0 * std::exp(-i * kDt / 0.12f) * std::min(1.0f, (i + 1) / 4.0f);
                frame(t);
                most = std::max(most, len(g_f[g_rig.head].p - (g_w[g_rig.head].p + vec(t.lean) + vec(t.bob))));
                for (int j = 0; j < kJoints_n; j++) {
                    if (g_rig.slot[j] >= 0 && j != g_rig.head) step = std::max(step, len(g_f[j].p - prev[j].p));
                    prev[j] = g_f[j];
                }
            }
        }
        std::printf("      landings and leaps, the eyes up to 60 cm off the game's head: his head %.1f units off them at most; a joint's most in "
                    "a frame %.1f (the eyes' own 15)\n", most, step);
        check(most < 7.0f && step < 25.0f, "1.0.0 landings and leaps: his head at the eyes all the way");
    }

    // ---- 1.0.1 (item 96, vr/steady_view.h) the still view in a fight: the eyes stay over his place at his standing height while the game
    // has his head up to 45 cm lower, 60 cm aside and 20 cm higher, and turns him over (a flip): his head at the eyes all the way, his
    // trunk under it, nothing jumps, and it comes and goes without a jolt
    {
        float most = 0, step = 0, tilt = 0;
        for (int run = 0; run < 6; run++) {
            fresh();
            build(Pose{});
            Targets t = base_targets(V{0, -1, 0});
            t.body_state = 0;
            for (int i = 0; i < 40; i++) frame(t);
            Fr prev[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j];
            for (int i = 0; i < 300; i++) {
                const float in = std::clamp(std::min(i, 299 - i) / 25.0f, 0.0f, 1.0f), p = in * in * (3 - 2 * in), s = i * kDt;
                t.steady = p;
                t.bob[0] = p * 60.0f * std::sin(s * (2.0f + run * 0.4f));
                t.bob[1] = p * 40.0f * std::sin(s * 2.7f + run);
                t.bob[2] = p * (12.0f + 33.0f * std::sin(s * 4.0f + run));
                frame(t);
                most = std::max(most, len(g_f[g_rig.head].p - (g_w[g_rig.head].p + vec(t.lean) + vec(t.bob))));
                const V axis = unit(g_f[g_rig.neck].p - g_f[g_rig.pelvis].p);
                tilt = std::max(tilt, std::acos(std::clamp(axis.z, -1.0f, 1.0f)) / kDeg);
                for (int j = 0; j < kJoints_n; j++) {
                    if (g_rig.slot[j] >= 0 && j != g_rig.head) step = std::max(step, len(g_f[j].p - prev[j].p));
                    prev[j] = g_f[j];
                }
            }
        }
        std::printf("      the still view: his head %.1f units off the eyes at most, his trunk %.0f deg off upright, a joint's most in a frame %.1f\n", most, tilt, step);
        check(most < 7.0f && step < 14.0f && tilt < 60.0f, "1.0.1 the still view in a fight: his head at the eyes, his body under them");
    }
    // (review98) ... and with the game really turning him over: a flip forward and back (0.6 s), knocked down flat (0.4 s, down a second, up
    // again), a leap kick 80 cm up lying back 70 degrees. The eyes stand over his place at his calm head's height.
    {
        const char* kWhat[6] = {"a flip forward", "a flip back", "knocked down flat", "a leap kick", "a flip forward in the air", "a flip back in the air"};
        const auto bob_to = [](Targets& t, V eyes, float part) {
            const V d = (eyes - g_w[g_rig.head].p) * part;
            t.bob[0] = d.x, t.bob[1] = d.y, t.bob[2] = d.z;
        };
        for (int run6 = 0; run6 < 6; run6++) {
            const int run = run6 % 4;
            fresh();
            Pose p;
            build(p);
            Targets t = base_targets(V{0, -1, 0});
            t.body_state = 0;
            const V calm = g_w[g_rig.head].p - p.at, eyes = p.at + V{0, 0, calm.z};
            for (int i = 0; i < 60; i++) t.steady = std::min(1.0f, i / 25.0f), bob_to(t, eyes, t.steady), frame(t);
            Fr prev[kJoints_n], was[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) prev[j] = g_f[j], was[j] = g_w[j];
            float most = 0, step = 0, his = 0, tilt = 0, high = 9999;
            const M3 rest = g_rig.bind[g_rig.root].r;
            for (int i = 0; i < 200; i++) {
                const float s = i * kDt;
                float turn = 0, lift = 0;  // degrees back; units
                const auto part = [&](float a, float b) { const float x = std::clamp((s - a) / (b - a), 0.0f, 1.0f); return x * x * (3 - 2 * x); };
                if (run < 2) turn = (run ? 360.0f : -360.0f) * part(0.1f, 0.7f), lift = 70.0f * std::sin(3.14159f * std::clamp((s - 0.1f) / 0.6f, 0.0f, 1.0f));
                if (run == 2) turn = 88.0f * (part(0.1f, 0.5f) - part(1.5f, 2.1f)), lift = -78.0f * (part(0.1f, 0.5f) - part(1.5f, 2.1f));
                if (run == 3) turn = 70.0f * (part(0.1f, 0.4f) - part(0.6f, 1.0f)), lift = 80.0f * (part(0.1f, 0.4f) - part(0.6f, 1.0f));
                p.extra[g_rig.root] = mul(tr(rest), mul(axis_angle(V{1, 0, 0}, -turn * kDeg), rest));
                p.at.z = 50 + lift;
                build(p);
                t.body_state = run6 > 3 && lift > 3 ? 2 : 0;
                bob_to(t, eyes, 1);
                frame(t);
                most = std::max(most, len(g_f[g_rig.head].p - eyes));
                const V axis = unit(g_f[g_rig.neck].p - g_f[g_rig.pelvis].p);
                tilt = std::max(tilt, std::acos(std::clamp(axis.z, -1.0f, 1.0f)) / kDeg);
                for (int j = 0; j < kJoints_n; j++) {
                    if (g_rig.slot[j] < 0) continue;
                    if (j != g_rig.head) high = std::min(high, eyes.z - g_f[g_rig.spine2].p.z);
                    step = std::max(step, len(g_f[j].p - prev[j].p)), his = std::max(his, len(g_w[j].p - was[j].p));
                    prev[j] = g_f[j], was[j] = g_w[j];
                }
            }
            std::printf("      the still view, %s: his head %.1f units off the eyes at most, his chest at least %.0f under them, his trunk %.0f deg off upright, a joint's most in a frame %.1f (the game's own %.1f)\n",
                        kWhat[run6], most, high, tilt, step, his);
            check(most < 7.0f && tilt < 60.0f && high > 12.0f && step < std::max(14.0f, 1.3f * his), "1.0.1 the still view, him turned over by the game: his head at the eyes, his chest never up in them");
        }
    }

    // ---- 1.0.0 (session 74) his first frame after frames without him stands as he will stand: never swung in before the eyes
    {
        float off[5] = {0, 0, 0, 0, 0};
        const V view = mul(axis_angle(V{0, 0, 1}, 2.4f), face0);  // (the view 137 degrees off the way the game has him)
        for (int state = 0; state < 5; state++) {
            fresh();
            build(p0);
            Targets t = base_targets(view);
            t.body_state = state;
            put(view * 12.0f + V{0, 0, -25}, t.lean);
            for (int h = 0; h < 2; h++) t.hand[h] = hand_at(h, g_w[g_rig.head].p + view * 35.0f + V{0, 0, h ? -40.0f : -30.0f}, M3{}, 0.3f);
            frame(t);
            Fr first[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) first[j] = g_f[j];
            for (int i = 0; i < 90; i++) frame(t);
            for (int j = 0; j < kJoints_n; j++) {
                if (g_rig.slot[j] >= 0 && j != g_rig.head) off[state] = std::max(off[state], len(first[j].p - g_f[j].p));
            }
        }
        std::printf("      the first frame against the settled one: a joint's most %.2f standing, %.2f running, %.2f in the air, %.2f on a wall, "
                    "%.2f swinging (units)\n", off[0], off[1], off[2], off[3], off[4]);
        check(std::max({off[0], off[1], off[2], off[3], off[4]}) < 3.0f, "1.0.0 his first frame after a cut stands where he will stand (nothing swings in)");
    }

    // ---- 1.0.1 (session 76; GitHub "looking up in a swing, his boots can rise into view") in a swing his legs come up as
    // the game has them, exactly as 1.0.0 (the owner: "I love ... the legs coming up"); only a knee, ankle or toe that would
    // rise up to the eyes' height is held under it (lower_legs: from 17 cm under his head joint, softly, never past 9 cm)
    {
        const Fr& b = g_rig.bind[g_rig.root];
        // the game's swing: lying back `back` degrees, his hips bent `hip` (his knees toward his chest), his knees `knee`
        const auto swing_pose = [&](float back, float hip, float knee) {
            Pose p = p0;
            p.extra[g_rig.root] = mul(mul(tr(b.r), axis_angle(V{1, 0, 0}, -back * kDeg)), b.r);
            for (int k = 0; k < 2; k++) {
                const Side& s = g_rig.side[k];
                const M3 bt = g_rig.bind[s.thigh].r, bc = g_rig.bind[s.calf].r;
                p.extra[s.thigh] = mul(mul(tr(bt), axis_angle(V{1, 0, 0}, -hip * kDeg)), bt);
                p.extra[s.calf] = mul(mul(tr(bc), axis_angle(V{1, 0, 0}, knee * kDeg)), bc);
            }
            return p;
        };
        // the most a leg's joint turned against its parent from the game's (degrees): 0 = his legs the game's pose
        const auto legs_off = [&]() {
            float most = 0;
            for (int k = 0; k < 2; k++) {
                const Side& s = g_rig.side[k];
                const int js[3] = {s.calf, s.foot, s.toe};
                for (int j : js) {
                    const int pa = g_rig.parent[j];
                    most = std::max(most, rot_err(mul(tr(g_w[pa].r), g_w[j].r), mul(tr(g_f[pa].r), g_f[j].r)) / kDeg);
                }
                // the thigh against his pelvis
                most = std::max(most, rot_err(mul(tr(g_w[g_rig.pelvis].r), g_w[s.thigh].r),
                                              mul(tr(g_f[g_rig.pelvis].r), g_f[s.thigh].r)) / kDeg);
            }
            return most;
        };
        // the highest knee, ankle or toe against his head joint (the eyes' height), units (cm); and the highest knee against his hips
        const auto highest = [&](float& knee_over_hips) {
            float most = -1e9f;
            knee_over_hips = -1e9f;
            for (int k = 0; k < 2; k++) {
                const Side& s = g_rig.side[k];
                const int js[3] = {s.calf, s.foot, s.toe};
                for (int j : js) most = std::max(most, g_f[j].p.z - g_f[g_rig.head].p.z);
                knee_over_hips = std::max(knee_over_hips, g_f[s.calf].p.z - g_f[s.thigh].p.z);
            }
            return most;
        };
        const auto swing = [&](const Pose& p, int state, bool follow, bool look_up) {
            fresh();
            build(p);
            Targets t = base_targets(face0);
            t.body_state = state;
            t.body_follow = follow;
            if (look_up) {  // the player looking 50 degrees up
                t.look_valid = true;
                put(unit(face0 * std::cos(50.0f * kDeg) + V{0, 0, std::sin(50.0f * kDeg)}), t.look);
                put(unit(face0 * -std::sin(50.0f * kDeg) + V{0, 0, std::cos(50.0f * kDeg)}), t.look_up);
            }
            for (int i = 0; i < 90; i++) frame(t);
        };
        // (a) his legs up in a swing (lying back 70, hips bent 100, knees 40): exactly the game's, nothing turned
        float kh = 0;
        const long low0 = status().legs_lowered;
        swing(swing_pose(70, 100, 40), 4, true, false);
        const float off_a = legs_off(), top_a = highest(kh), kh_a = kh;
        const long low_a = status().legs_lowered - low0;
        // (b) legs up and tucked in a flip in the air (lying back 60, hips bent 125, knees 110)
        swing(swing_pose(60, 125, 110), 2, true, false);
        const float off_b = legs_off(), top_b = highest(kh), kh_b = kh;
        const long low_b = status().legs_lowered - low0 - low_a;
        std::printf("      legs up in a swing: his knees %.0f cm over his hips, the highest of them %.0f cm under the eyes; a leg joint "
                    "%.3f deg off the game's, turned down %ld frames; tucked in a flip: knees %.0f over the hips, %.0f under "
                    "the eyes, %.3f deg off, %ld frames\n", kh_a, -top_a, off_a, low_a, kh_b, -top_b, off_b, low_b);
        check(kh_a > 15 && kh_b > 25 && off_a < 0.05f && off_b < 0.05f && low_a == 0 && low_b == 0,
              "1.0.1 his legs coming up in a swing (knees well over his hips, under his shoulders): exactly the game's pose (as 1.0.0)");
        // (c) the flaw: lying back 90, hips bent 120, knees straight (a pike), the player looking up: 1.0.0 had his boots
        // over his head, before the eyes; now every knee, ankle and toe stays under the eyes' height by 9 cm or more
        swing(swing_pose(90, 120, 0), 4, true, true);
        const float top_c = highest(kh), lowered_c = status().legs_lowered_deg;
        const float off_c_knee = [&]() {  // the knee's bend kept: the calf against the thigh the game's
            float most = 0;
            for (int k = 0; k < 2; k++) {
                const Side& s = g_rig.side[k];
                most = std::max(most, rot_err(mul(tr(g_w[s.thigh].r), g_w[s.calf].r), mul(tr(g_f[s.thigh].r), g_f[s.calf].r)) / kDeg);
            }
            return most;
        }();
        swing(swing_pose(90, 120, 0), 2, true, true);
        const float top_c2 = highest(kh);
        std::printf("      a pike in a swing looking up: his highest knee/ankle/toe %.1f cm %s the eyes (in the air %.1f), the legs "
                    "turned down %.0f deg, the knee's bend %.3f deg off the game's\n", std::fabs(top_c),
                    top_c > 0 ? "over" : "under", top_c2, lowered_c, off_c_knee);
        check(top_c < -8.0f && top_c2 < -8.0f && off_c_knee < 0.05f,
              "1.0.1 looking up in a swing his boots never rise to the eyes (9 cm under them at most; the knee's bend the game's)");
        // (d) the neck camera (body_follow off) and standing: the game's legs whatever they do
        swing(swing_pose(90, 120, 0), 4, false, true);
        const float top_d = highest(kh), off_d = legs_off();
        swing(swing_pose(0, 0, 0), 4, true, false);  // hanging legs in a swing
        const float off_e = legs_off();
        std::printf("      the neck camera: the pike's boots %.0f cm over the eyes as the game has them (%.3f deg off); hanging legs "
                    "%.3f deg off\n", top_d, off_d, off_e);
        check(top_d > 0 && off_d < 0.05f && off_e < 0.05f,
              "1.0.1 the neck camera's legs and hanging legs in a swing: the game's, untouched");
    }

#include "ride_ik_case.inl"
#include "fly_ik_case.inl"

    std::printf("%s: %d failed\n", g_fail == 0 ? "ALL PASS" : "FAILED", g_fail);
    return g_fail == 0 ? 0 : 1;
}
