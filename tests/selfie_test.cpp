// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.8 (session 44, the owner on 0.6.7's selfie: "my wrist looks fucked up", "the head of my character is not really
// tracking my head"): gl/skin_ik.cpp on the PC, against the real table (as tests/skin_ik_test.cpp), for
//  - the forearm of a hand held as one holds a phone (palm to the face, the fingers round the far edge, the thumb up):
//    its twist natural (a forearm turns about 85 degrees either way from the thumb-up; the elbow's swing takes the
//    rest) and spread along it (no candy-wrapper step at the wrist), with the arms that were natural (a punch, a web
//    shot, a hand held out) drawn exactly as before;
//  - his head and neck turned as the player's head looks (turn, nod, tilt) within a neck's reach, eased, with no look
//    given (0.6.7's targets) nothing changed.
// Built by tools/test_selfie.py (the .cpp is included: its solver lives in an unnamed namespace).
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "gl/skin_ik.cpp"

namespace tvr {
void logf(int, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    std::printf("      log: %s\n", buf);
}
int player_joint_matrices(const char* const*, int n, float (*)[16], bool* ok, unsigned* model) {
    for (int i = 0; i < n; i++) ok[i] = false;
    if (model != nullptr) *model = 1;
    return 0;
}
}  // namespace tvr

namespace {
using namespace tvr::glx::skin;

int g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}

constexpr float kDt = 1.0f / 72.0f;
double g_now = 100.0;
long g_fr = 1000;

// ---- the game's pose: the table's bind, the whole model turned `yaw` about Z, moved (as tests/skin_ik_test.cpp)
constexpr float kYaw = 0.3f;
const V kAt{1000, -2000, 50};
Fr g_w[kJoints_n];
float g_tbones[kMaxPalette * 16];
float g_tout[kMaxPalette * 16];

void build() {
    const Rig& r = g_rig;
    const M3 place = axis_angle(V{0, 0, 1}, kYaw);
    for (int j = 0; j < kJoints_n; j++) {
        g_w[j].r = mul(place, r.bind[j].r);
        g_w[j].p = mul(place, r.bind[j].p) + kAt;
    }
    std::memset(g_tbones, 0, sizeof g_tbones);
    for (int s = 0; s < kSlots_n; s++) {
        const Fr& N = g_w[r.joint_of_slot[s]];
        const float* IB = kInverseBind[s];
        float* P = g_tbones + s * 16;
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i < 3; i++) {
                float v = 0;
                for (int k = 0; k < 3; k++) v += N.r.m[i][k] * IB[c * 3 + k];
                if (c == 3) v += i == 0 ? N.p.x : i == 1 ? N.p.y : N.p.z;
                P[c * 4 + i] = v;
            }
            P[c * 4 + 3] = c == 3 ? 1.0f : 0.0f;
        }
    }
}

V g_face, g_up{0, 0, 1}, g_right;  // he faces g_face; his right (the player's right hand is his, the world not mirrored)

Targets base_targets() {
    Targets t;
    t.on = true;
    put(g_w[g_rig.head].p, t.head);
    put(g_up, t.up);
    put(g_face, t.forward);
    put(g_right, t.right);
    put(g_right, t.side);
    t.scale = 100;
    t.hide_head = true;
    t.body_state = 0;
    t.lean_valid = true;
    return t;
}

Fr g_f[kJoints_n];
float g_fsc = 1;
bool frame(const Targets& t) {
    g_now += kDt;
    g_clock_override = g_now;
    begin_frame(++g_fr);
    set_targets(t);
    const bool r = pose(MeshKey{}, g_tbones, kSlots_n, nullptr, nullptr, nullptr, g_tout);
    game_frames(r ? g_tout : g_tbones, g_f, g_fsc);
    return r;
}
void fresh() {
    reset();
    g_fr += 100;
}

// a hand target: the wrist at `w`, its fingers along `f`, the back of the hand toward `b` (world), curl `c`
Hand hand(V w, V f, V b, float c) {
    Hand h;
    h.valid = true;
    put(w, h.wrist);
    put(unit(f), h.fingers);
    put(unit(perp(unit(b), unit(f))), h.back);
    for (float& x : h.curl) x = c;
    return h;
}

// ---- the forearm's twist as drawn: a mark square to the forearm (the bind's elbow hinge) carried by each skinned joint
// of the arm (UpperArm, ForeTwist, ForeTwist1, Hand) from the bind to its posed turn, seen about the posed forearm. The
// elbow's bend turns about that hinge and leaves the mark; a twist turns it. `step` the largest turn between two of
// them in a row (where the skin between them wrings), `total` the hand's against the upper arm.
struct Wring {
    float total = 0, step = 0;
    float d[3] = {};
};
Wring wring(int side) {
    const Rig& r = g_rig;
    const Side& s = r.side[side];
    const V ua = unit(r.bind[s.fore].p - r.bind[s.upper].p), fa = unit(r.bind[s.hand].p - r.bind[s.fore].p);
    V ref = unit(cross(ua, fa));
    if (len(ref) < 0.5f) ref = unit(perp(V{0, 0, 1}, fa));
    const V a = unit(g_f[s.hand].p - g_f[s.ft].p);
    const int chain[4] = {s.upper, s.ft, s.ft1, s.hand};
    float ang[4];
    V first;
    for (int i = 0; i < 4; i++) {
        const int j = chain[i];
        const V v = unit(perp(mul(mul(g_f[j].r, tr(r.bind[j].r)), ref), a));
        if (i == 0) first = v;
        ang[i] = angle_about(first, v, a);
    }
    Wring w;
    for (int i = 0; i < 3; i++) {
        w.d[i] = wrap(ang[i + 1] - ang[i]) / kDeg;
        w.step = std::max(w.step, std::fabs(w.d[i]));
    }
    w.total = std::fabs(w.d[0] + w.d[1] + w.d[2]);
    return w;
}

// the hand as drawn against the target: its fingers' and back's ways (cos)
void hand_err(int side, const Hand& h, float& wrist, float& fingers, float& back) {
    const Side& s = g_rig.side[side];
    wrist = len(g_f[s.hand].p - vec(h.wrist));
    fingers = dot(mul(g_f[s.hand].r, s.f_l), vec(h.fingers));
    back = dot(mul(g_f[s.hand].r, s.b_l), vec(h.back));
}

// 0.6.8 the player's look into the targets (a build without the look, the base's, leaves it out: its head stays the
// game's, and the checks below say so)
template <typename T>
bool set_look(T& t, V look, V up) {
    if constexpr (requires { t.look_valid; }) {
        t.look_valid = true;
        put(look, t.look);
        put(up, t.look_up);
        return true;
    }
    return false;
}
// 0.6.8 his head's move where it is drawn (head_move; a build without it: none)
template <typename T>
bool head_move_of(T* r, T* from, T* to) {
    if constexpr (requires(T* a) { head_move(a, a, a); }) {
        return head_move(r, from, to);
    }
    return false;
}
// 0.6.9 the live selfie lens's palette for the last pose() (a build without it: none)
template <typename T>
bool lens_of(T* out, int n) {
    if constexpr (requires(T* o) { lens_palette(o, n); }) {
        return lens_palette(out, n);
    }
    return false;
}
// his head as drawn by palette `pal`: the way his face looks and its own up (world)
void head_ways(const float* pal, V& face, V& up) {
    static Fr f[kJoints_n];
    float sc = 1;
    game_frames(pal, f, sc);
    const M3& b = g_rig.bind[g_rig.head].r;
    face = unit(mul(f[g_rig.head].r, mul(tr(b), V{0, -1, 0})));
    up = unit(mul(f[g_rig.head].r, mul(tr(b), V{0, 0, 1})));
}
float deg_between(V a, V b) { return std::acos(std::clamp(dot(unit(a), unit(b)), -1.0f, 1.0f)) / kDeg; }

struct Case {
    const char* name;
    int side;
    V wrist;  // from his head joint (cm, world)
    V fingers, back;
    float curl;
};

}  // namespace

int main() {
    check(build_rig() && g_rig.ok, "the table holds together");
    build();
    g_face = mul(axis_angle(V{0, 0, 1}, kYaw), V{0, -1, 0});
    g_right = cross(g_face, g_up);
    const V head = g_w[g_rig.head].p;
    const V F = g_face, U = g_up, R = g_right;
    const auto tilt = [](V a, V toward, float deg) { return unit(a * std::cos(deg * kDeg) + toward * std::sin(deg * kDeg)); };

    // ---- the arms: the phone's grips (the owner's selfie and the phone held to read it), and arms that were natural
    // (their numbers on 0.6.7 printed; tools/test_selfie.py's run on the base keeps them)
    const Case phone[] = {
        // his right hand holds the phone before his face, the glass to the eyes: palm to the face, the fingers round the
        // far (left) edge, the thumb up the near one (the owner's video, 170 s)
        {"phone in the right hand, read", 1, F * 30 + R * 6 - U * 24, tilt(-R, U, 15), F, 0.5f},
        {"phone in the right hand, held up (selfie)", 1, F * 38 + R * 4 - U * 8, tilt(-R, U, 10), tilt(F, U, 10), 0.5f},
        {"phone in the left hand, read", 0, F * 30 - R * 6 - U * 24, tilt(R, U, 15), F, 0.5f},
        {"phone in the left hand, held up (selfie)", 0, F * 38 - R * 4 - U * 8, tilt(R, U, 10), tilt(F, U, 10), 0.5f},
    };
    const Case natural[] = {
        {"a punch (right, palm down)", 1, F * 52 + R * 14 - U * 22, F, U, 1.0f},
        {"a web shot (right, palm out)", 1, F * 48 + R * 18 - U * 10, tilt(U, F, 30), F, 0.2f},
        {"a hand held out (left, palm in)", 0, F * 45 - R * 15 - U * 25, F, -R, 0.3f},
        {"a swing's pull (right, fist by the shoulder)", 1, F * 10 + R * 22 - U * 18, U, R, 1.0f},
    };
    for (const Case& c : phone) {
        fresh();
        Targets t = base_targets();
        const int h = c.side;  // (the world not mirrored: the player's hand h is his side h)
        t.hand[h] = hand(head + c.wrist, c.fingers, c.back, c.curl);
        for (int i = 0; i < 60; i++) frame(t);
        const Wring w = wring(c.side);
        float dw, of, ob;
        hand_err(c.side, t.hand[h], dw, of, ob);
        const Side& s = g_rig.side[c.side];
        const V E = g_f[s.ft].p, sh = g_f[s.upper].p;
        std::printf("      %s: forearm twist %.0f deg (elbow %.0f, mid %.0f, wrist %.0f); wrist %.2f off, hand %.4f %.4f; "
                    "elbow %.0f cm below the shoulder, %.0f out, %.0f before\n",
                    c.name, w.total, w.d[0], w.d[1], w.d[2], dw, of, ob, dot(sh - E, U), dot(E - sh, c.side == 1 ? R : -R),
                    dot(E - sh, F));
        char what[160];
        std::snprintf(what, sizeof what, "%s: the forearm turns at most 100 degrees, in steps of 40 at most", c.name);
        check(w.total <= 100.0f && w.step <= 40.0f, what);
        std::snprintf(what, sizeof what, "%s: the hand on the controller (wrist, fingers, back)", c.name);
        check(dw < 0.3f && of > 0.999f && ob > 0.999f, what);
        std::snprintf(what, sizeof what, "%s: the elbow not above the shoulder, before the chest's back", c.name);
        check(dot(sh - E, U) > 0.0f && dot(E - sh, F) > -15.0f, what);
    }
    // ---- the same grip after the arm has been about: the forearm's twist is followed from frame to frame (never flipped),
    // so a hand that went round (rolled a whole turn, or the arm circled with the hand held: each loop of the forearm about
    // a held hand turns the twist the hand asks by up to a turn) must not leave his forearm wound up on the phone after.
    {
        const Case& c = phone[0];
        for (int way = 0; way < 3; way++) {
            fresh();
            Targets t = base_targets();
            const int side = c.side;
            const V w0 = head + c.wrist;
            const char* what_way = way == 0 ? "the hand rolled a whole turn and a bit (2 s)"
                                   : way == 1 ? "the arm circled 3 times, the hand held palm down (3 s)"
                                              : "the hand rolled a whole turn back the other way (2 s)";
            if (way == 1) {
                for (int i = 0; i < 216; i++) {
                    const float a = 2.0f * kPi * 3.0f * static_cast<float>(i) / 216.0f;
                    const V at = head + F * 40 + R * 12 - U * 20 + (R * std::cos(a) + U * std::sin(a)) * 22.0f;
                    t.hand[side] = hand(at, F, U, 0.3f);
                    frame(t);
                }
            } else {
                const float sign = way == 0 ? 1.0f : -1.0f;
                for (int i = 0; i < 144; i++) {
                    const float a = sign * (2.0f * kPi + 0.6f) * static_cast<float>(i) / 143.0f;
                    const M3 roll = axis_angle(unit(c.fingers), 0.0f);
                    const V fw = unit(mul(roll, F));
                    const M3 turn = axis_angle(fw, a);
                    t.hand[side] = hand(head + F * 45 + R * 10 - U * 20, fw, mul(turn, U), 0.3f);
                    frame(t);
                }
            }
            // then onto the phone, in half a second, and held there (no joint of the forearm jumps on the way)
            const Hand from = t.hand[side];
            const Side& sd = g_rig.side[side];
            Fr was[2] = {g_f[sd.ft], g_f[sd.ft1]};
            float jump = 0;
            for (int i = 0; i < 108; i++) {
                const float k = std::min(1.0f, static_cast<float>(i) / 36.0f);
                const V w = vec(from.wrist) + (w0 - vec(from.wrist)) * k;
                const V f = unit(vec(from.fingers) * (1 - k) + c.fingers * k);
                const V b = unit(vec(from.back) * (1 - k) + c.back * k);
                t.hand[side] = hand(w, len(f) > 0.5f ? f : c.fingers, len(b) > 0.5f ? b : c.back, c.curl);
                frame(t);
                const Fr now[2] = {g_f[sd.ft], g_f[sd.ft1]};
                for (int k = 0; k < 2; k++) jump = std::max(jump, angle_of(mul(now[k].r, tr(was[k].r))) / kDeg);
                was[0] = now[0], was[1] = now[1];
            }
            const Wring wr = wring(side);
            std::printf("      after %s: the phone grip's forearm twist %.0f deg (elbow %.0f, mid %.0f, wrist %.0f)\n",
                        what_way, wr.total, wr.d[0], wr.d[1], wr.d[2]);
            char what[200];
            std::snprintf(what, sizeof what, "after %s, the phone's grip: no forearm wound up (100 deg at most, steps of 40)",
                          what_way);
            check(wr.total <= 100.0f && wr.step <= 40.0f, what);
            std::printf("      (the forearm's joints turned %.1f deg in a frame at most on the way)\n", jump);
            std::snprintf(what, sizeof what, "after %s: on the way to the phone no forearm joint turns over 12 deg a frame",
                          what_way);
            check(jump <= 12.0f, what);
        }
    }
    // the arms that were natural: 1.0.0's elbow rule (the elbow lies also away from the thumb) winds the punch's and the web shot's
    // forearms less than 0.6.7 did (80 -> 52, 86 -> 69 deg) by moving the elbow ~6 cm: pinned at 1.0.0's (measured on the tree), and
    // never wound over 0.6.7's (its twists + 5 deg) nor the elbow over 7 cm from 0.6.7's
    const float was_elbow[4][3] = {{982.59f, -2031.63f, 180.11f}, {990.83f, -2028.60f, 180.58f},
                                   {1025.47f, -2011.57f, 170.77f}, {974.55f, -2011.68f, 164.59f}};
    const float was_twist[4] = {52, 69, 6, 7};
    const float old_elbow[4][3] = {{986.73f, -2029.66f, 176.94f}, {985.08f, -2030.59f, 181.10f},
                                   {1027.91f, -2011.20f, 171.43f}, {973.13f, -2011.99f, 164.96f}};
    const float old_twist[4] = {80, 86, 2, 6};
    int ni = 0;
    for (const Case& c : natural) {
        fresh();
        Targets t = base_targets();
        t.hand[c.side] = hand(head + c.wrist, c.fingers, c.back, c.curl);
        for (int i = 0; i < 60; i++) frame(t);
        const Wring w = wring(c.side);
        float dw, of, ob;
        hand_err(c.side, t.hand[c.side], dw, of, ob);
        const Side& s = g_rig.side[c.side];
        std::printf("      %s: forearm twist %.0f deg (elbow %.0f, mid %.0f, wrist %.0f); elbow at %.2f %.2f %.2f\n", c.name,
                    w.total, w.d[0], w.d[1], w.d[2], g_f[s.ft].p.x, g_f[s.ft].p.y, g_f[s.ft].p.z);
        char what[160];
        std::snprintf(what, sizeof what, "%s: drawn as 1.0.0 draws it (the elbow within 0.05 cm, the twist within 1 deg; 0.6.7's twist + 5 at most)",
                      c.name);
        check(len(g_f[s.ft].p - V{was_elbow[ni][0], was_elbow[ni][1], was_elbow[ni][2]}) < 0.05f &&
                  std::fabs(w.total - was_twist[ni]) < 1.0f && w.total <= old_twist[ni] + 5.0f &&
                  len(g_f[s.ft].p - V{old_elbow[ni][0], old_elbow[ni][1], old_elbow[ni][2]}) < 7.0f,
              what);
        ni++;
    }
    // ---- 0.6.8 his head follows the player's (turn, nod, tilt) where it is drawn: the selfie lens's own frame
    // (hide_head false); the eyes' own draws (his head hidden there) exactly as before
    {
        const Rig& r = g_rig;
        const auto look_of = [&](float yaw, float pitch) {  // degrees: toward his right, up
            const V level = unit(F * std::cos(yaw * kDeg) + R * std::sin(yaw * kDeg));
            return unit(level * std::cos(pitch * kDeg) + U * std::sin(pitch * kDeg));
        };
        const auto up_of = [&](V look, float tilt) { return mul(axis_angle(look, tilt * kDeg), unit(perp(U, look))); };
        const Hand phone_hand = hand(head + F * 38 + R * 4 - U * 8, tilt(-R, U, 10), tilt(F, U, 10), 0.5f);
        struct Look {
            const char* name;
            float yaw, pitch, tilt;
        };
        const Look looks[] = {{"turned 40 right, down 25, tilted 15", 40, -25, 15},
                              {"turned 60 left, up 10, tilted the other way 20", -60, 10, -20},
                              {"down 45 at the phone", 0, -45, 0},
                              {"up 30, turned 25, tilted 30", 25, 30, 30}};
        for (const Look& lk : looks) {
            fresh();
            Targets t = base_targets();
            t.hide_head = false;  // (the selfie lens's own frame: his head drawn)
            t.hand[1] = phone_hand;
            const V L = look_of(lk.yaw, lk.pitch), Lu = up_of(L, lk.tilt);
            set_look(t, L, Lu);
            for (int i = 0; i < 60; i++) frame(t);
            V hf, hu;
            head_ways(g_tout, hf, hu);
            const float off = deg_between(hf, L), tilt_off = deg_between(unit(perp(hu, L)), unit(perp(Lu, L)));
            std::printf("      the look %s: his face %.2f deg off it, his head's up %.2f deg off the player's\n", lk.name,
                        off, tilt_off);
            char what[200];
            std::snprintf(what, sizeof what, "the selfie: the player's head %s: his head looks the same way (2 deg) "
                          "and tilts as it does (2 deg)", lk.name);
            check(off < 2.0f && tilt_off < 2.0f, what);
        }
        // within a neck's reach: a look past it is followed as far as a neck goes (75 to a side, 55 down), no further
        {
            const Look far[] = {{"120 to the right", 120, 0, 0}, {"80 down", 0, -80, 0}, {"tilted 70", 0, 0, 70}};
            const float want[3] = {75, -55, 35};
            for (int k = 0; k < 3; k++) {
                fresh();
                Targets t = base_targets();
                t.hide_head = false;
                const V L = look_of(far[k].yaw, far[k].pitch), Lu = up_of(L, far[k].tilt);
                set_look(t, L, Lu);
                for (int i = 0; i < 60; i++) frame(t);
                V hf, hu;
                head_ways(g_tout, hf, hu);
                const V cf = unit(mul(g_f[r.spine2].r, r.face_spine2));
                const V cu = unit(perp(mul(g_f[r.spine2].r, r.up_spine2), cf)), cr = cross(cf, cu);
                const float yaw = std::atan2(dot(hf, cr), dot(hf, cf)) / kDeg;
                const float pitch = std::asin(std::clamp(dot(hf, cu), -1.0f, 1.0f)) / kDeg;
                const float tl = angle_about(unit(perp(cu, hf)), unit(perp(hu, hf)), hf) / kDeg;
                const float got = k == 0 ? std::fabs(yaw) : k == 1 ? pitch : std::fabs(tl);
                std::printf("      a look %s: his head %.1f (yaw %.1f, pitch %.1f, tilt %.1f against his chest)\n",
                            far[k].name, got, yaw, pitch, tl);
                char what[160];
                std::snprintf(what, sizeof what, "the selfie: a look %s is followed to a neck's reach, %.0f deg (1.5)",
                              far[k].name, want[k]);
                check(std::fabs(got - want[k]) < 1.5f, what);
            }
        }
        // live: a look that moves (turning and nodding, 0.5 a second) is followed in the same frame, never behind it,
        // and the turn coming on eases in (no snap)
        {
            fresh();
            Targets t = base_targets();
            t.hide_head = false;
            t.hand[1] = phone_hand;
            for (int i = 0; i < 30; i++) frame(t);
            V was, wu;
            head_ways(g_tout, was, wu);
            float most_step = 0, most_off = 0;
            for (int i = 0; i < 216; i++) {
                const float ts = static_cast<float>(i) * kDt;
                const V L = look_of(40.0f * std::sin(kPi * ts), -20.0f + 10.0f * std::sin(2.0f * kPi * ts));
                set_look(t, L, up_of(L, 10.0f * std::sin(kPi * ts)));
                frame(t);
                V hf, hu;
                head_ways(g_tout, hf, hu);
                most_step = std::max(most_step, deg_between(hf, was));
                if (ts > 0.3f) most_off = std::max(most_off, deg_between(hf, L));
                was = hf;
            }
            std::printf("      a moving look: his face at most %.2f deg off it after the ease, %.2f deg a frame at most\n",
                        most_off, most_step);
            check(most_off < 1.0f, "the selfie: a moving look (turn and nod) followed live, within 1 deg every frame");
            check(most_step < 8.0f, "the selfie: the turn coming on eases in (under 8 deg a frame)");
        }
        // nothing else of him moves: his spine, his arms (the clavicles hang from his neck) and his legs are as with no look
        {
            Fr with[kJoints_n], without[kJoints_n];
            for (int pass = 0; pass < 2; pass++) {
                fresh();
                Targets t = base_targets();
                t.hide_head = false;
                t.hand[1] = phone_hand;
                t.hand[0] = hand(head + F * 45 - R * 15 - U * 25, F, -R, 0.3f);
                if (pass == 0) set_look(t, look_of(50, -30), up_of(look_of(50, -30), 20));
                for (int i = 0; i < 60; i++) frame(t);
                for (int j = 0; j < kJoints_n; j++) (pass == 0 ? with : without)[j] = g_f[j];
            }
            float moved = 0, turned = 0;
            for (int j = 0; j < kJoints_n; j++) {
                if (j == r.neck || r.desc[r.head][j]) continue;
                moved = std::max(moved, len(with[j].p - without[j].p));
                turned = std::max(turned, angle_of(mul(with[j].r, tr(without[j].r))) / kDeg);
            }
            const float head_turned = angle_of(mul(with[r.head].r, tr(without[r.head].r))) / kDeg;
            std::printf("      with the look: his head turned %.1f deg; every other joint moved %.4f cm, turned %.4f deg at "
                        "most\n", head_turned, moved, turned);
            check(head_turned > 30.0f && moved < 0.01f && turned < 0.01f,
                  "the selfie: only his neck and head turn to the look (spine, arms, hands, legs as before)");
        }
        // the eyes' own draws (first person, his head hidden) exactly as with no look
        {
            static float eyes[2][kMaxPalette * 16];
            for (int pass = 0; pass < 2; pass++) {
                fresh();
                Targets t = base_targets();
                t.hand[1] = phone_hand;
                if (pass == 0) set_look(t, look_of(50, -30), up_of(look_of(50, -30), 20));
                for (int i = 0; i < 60; i++) frame(t);
                std::memcpy(eyes[pass], g_tout, sizeof eyes[pass]);
            }
            check(std::memcmp(eyes[0], eyes[1], sizeof eyes[0]) == 0,
                  "first person: the eyes' palette is the same to the bit with the look as without (his head hidden there)");
        }
        // what the game puts at its own head (his mask's lenses, gl_layer set_head_follow) goes with his head: head_move is
        // the move his head's own vertices made; none where his head is hidden (the eyes')
        {
            const auto apply = [](const float* M, V q) {
                return V{M[0] * q.x + M[4] * q.y + M[8] * q.z + M[12], M[1] * q.x + M[5] * q.y + M[9] * q.z + M[13],
                         M[2] * q.x + M[6] * q.y + M[10] * q.z + M[14]};
            };
            fresh();
            Targets t = base_targets();
            t.hide_head = false;
            t.hand[1] = phone_hand;
            set_look(t, look_of(40, -25), up_of(look_of(40, -25), 15));
            for (int i = 0; i < 60; i++) frame(t);
            float mr[9] = {}, mf[3] = {}, mt[3] = {};
            const bool got = head_move_of(mr, mf, mt);
            const int hs = r.slot[r.head];
            const V hb = r.bind[r.head].p;
            const V qs[4] = {hb, hb + V{6, 0, 0}, hb + V{0, -9, 4}, hb + V{-3, -8, 12}};
            float most = got ? 0.0f : 1e9f, moved_most = 0;
            for (const V& q : qs) {
                const V game = apply(g_tbones + hs * 16, q), drawn = apply(g_tout + hs * 16, q);
                const V d = game - V{mf[0], mf[1], mf[2]};
                const V want = V{mr[0] * d.x + mr[1] * d.y + mr[2] * d.z, mr[3] * d.x + mr[4] * d.y + mr[5] * d.z,
                                 mr[6] * d.x + mr[7] * d.y + mr[8] * d.z} + V{mt[0], mt[1], mt[2]};
                most = std::max(most, len(want - drawn));
                moved_most = std::max(moved_most, len(drawn - game));
            }
            fresh();
            Targets e = base_targets();
            e.hand[1] = phone_hand;
            set_look(e, look_of(40, -25), up_of(look_of(40, -25), 15));
            for (int i = 0; i < 60; i++) frame(e);
            const bool eyes_none = !head_move_of(mr, mf, mt);
            std::printf("      his head's move (selfie frame): %s; its points moved up to %.2f units, head_move off them by "
                        "%.4f at most; first person: %s\n", got ? "given" : "NONE", moved_most, most,
                        eyes_none ? "none" : "GIVEN");
            check(got && moved_most > 3.0f && most < 0.05f,
                  "the selfie: head_move is the move of his head's own points (0.05 units), for his mask's lenses");
            check(eyes_none, "first person (his head hidden): no head_move");
            // the selfie lens's frame after the eyes' (it comes now and then among them): a piece the game draws before his
            // body (as his mask's lens is in some frames) has the frame before's move, near where his head is then drawn
            g_now += kDt;
            g_clock_override = g_now;
            begin_frame(++g_fr);
            Targets s = e;
            s.hide_head = false;
            set_targets(s);
            const bool early = head_move_of(mr, mf, mt);
            // his mask's small lens piece (0.6.3: two matrices, both his head slot's) drawn first, before his body
            float piece[2 * 16], piece_out[2 * 16];
            std::memcpy(piece, g_tbones + hs * 16, 64);
            std::memcpy(piece + 16, g_tbones + hs * 16, 64);
            const bool piece_posed = pose(MeshKey{}, piece, 2, nullptr, nullptr, nullptr, piece_out);
            const float er[9] = {mr[0], mr[1], mr[2], mr[3], mr[4], mr[5], mr[6], mr[7], mr[8]};
            const V ef{mf[0], mf[1], mf[2]}, et{mt[0], mt[1], mt[2]};
            pose(MeshKey{}, g_tbones, kSlots_n, nullptr, nullptr, nullptr, g_tout);
            float early_most = early ? 0.0f : 1e9f, turned_most = 0, piece_most = piece_posed ? 0.0f : 1e9f;
            for (const V& q : qs) {
                const V game = apply(g_tbones + hs * 16, q), drawn = apply(g_tout + hs * 16, q);
                if (piece_posed) {
                    piece_most = std::max(piece_most, std::max(len(apply(piece_out, q) - drawn),
                                                               len(apply(piece_out + 16, q) - drawn)));
                }
                const V d = game - ef;
                const V want = V{er[0] * d.x + er[1] * d.y + er[2] * d.z, er[3] * d.x + er[4] * d.y + er[5] * d.z,
                                 er[6] * d.x + er[7] * d.y + er[8] * d.z} + et;
                early_most = std::max(early_most, len(want - drawn));
                turned_most = std::max(turned_most, len(drawn - game));
            }
            std::printf("      a selfie frame after the eyes', a piece drawn before his body: %s, off where his head is drawn "
                        "by %.3f at most (its points moved %.2f)\n", early ? "a move" : "NONE", early_most, turned_most);
            check(early && turned_most > 3.0f && early_most < 0.5f,
                  "the selfie: a piece drawn before his body has the frame before's move, within 0.5 units of his head");
            std::printf("      his mask's small lens piece drawn before his body: %s, off his head as drawn by %.3f at most\n",
                        piece_posed ? "moved" : "NOT MOVED", piece_most);
            check(piece_posed && piece_most < 0.5f,
                  "the selfie: his mask's small lens piece drawn before his body goes with his head (0.5 units)");
        }
        // 0.6.9 (selfie_live) the selfie lens drawn LIVE in the eyes' own frames (gl_layer set_lens): the lens's palette beside
        // the eyes' (lens_palette): his head drawn and following the look, every other slot exactly the eyes'; another draw
        // of his gets the lens's own for each of his matrices; someone else's none; his mask's small piece drawn before his
        // body goes with his head as the lens draws it (the frame before's move)
        {
            fresh();
            Targets t = base_targets();  // (first person: his head hidden for the eyes)
            t.hand[1] = phone_hand;
            const V L = look_of(35, -30), Lu = up_of(L, 12);
            set_look(t, L, Lu);
            static float lens[kMaxPalette * 16];
            bool got = false;
            for (int i = 0; i < 60; i++) {
                frame(t);
                got = lens_of(lens, kSlots_n);
            }
            // 0.6.11 (body68): the eyes' palette carries the marks (skin_ik.h TVR_SKIN_MARKS: [3], [7], [11], read only by the
            // VR shaders); the lens's is his whole body, copied before them (no near fade, no part left out in the selfie).
            // So: every other slot's pose (the 13 numbers the game's skinning reads) exactly the eyes', and no mark in the lens
            int same = 0, differ = 0, lens_marked = 0, eyes_marked = 0;
            for (int s = 0; s < kSlots_n; s++) {
                const int j = r.joint_of_slot[s];
                if (j == r.neck || r.desc[r.head][j]) continue;
                bool eq = true;
                for (int i = 0; i < 16; i++) {
                    if (i == 3 || i == 7 || i == 11) continue;
                    eq = eq && std::memcmp(lens + s * 16 + i, g_tout + s * 16 + i, sizeof(float)) == 0;
                }
                (eq ? same : differ)++;
                const float* lm = lens + s * 16;
                const float* em = g_tout + s * 16;
                if (lm[3] != 0.0f || lm[7] != 0.0f || lm[11] != 0.0f) lens_marked++;
                if (em[11] != 0.0f) eyes_marked++;
            }
            std::printf("      the marks: %d of the eyes' other slots marked, %d of the lens's\n", eyes_marked, lens_marked);
            V hf{}, hu{};
            if (got) head_ways(lens, hf, hu);
            const float off = got ? deg_between(hf, L) : 180.0f;
            const float tl = got ? deg_between(unit(perp(hu, L)), unit(perp(Lu, L))) : 180.0f;
            const float* hs = lens + r.slot[r.head] * 16;
            const float head_scale = std::sqrt(hs[0] * hs[0] + hs[1] * hs[1] + hs[2] * hs[2]);
            const float* he = g_tout + r.slot[r.head] * 16;
            const float eyes_scale = std::sqrt(he[0] * he[0] + he[1] * he[1] + he[2] * he[2]);
            std::printf("      the live lens's palette: %s; his face %.2f deg off the look, its up %.2f; head matrix scale "
                        "%.3f (the eyes' %.3f: hidden); %d other slots the eyes', %d not\n",
                        got ? "given" : "NONE", off, tl, head_scale, eyes_scale, same, differ);
            check(got && off < 2.0f && tl < 2.0f && head_scale > 0.5f && eyes_scale < 0.01f,
                  "the live selfie lens's palette: his head drawn (the eyes' hidden), looking and tilting as the player's (2 deg)");
            check(got && differ == 0 && same > 0, "the live selfie lens's palette: every other slot exactly the eyes' (its pose)");
            check(got && lens_marked == 0,
                  "the live selfie lens's palette: no marks (his whole body in the selfie: nothing faded or left out)");
            // another draw of his (some of his matrices, another order) and someone else's (his palette 5 m away)
            static float part[16 * 16], part_out[16 * 16], part_lens[16 * 16];
            const int pick[8] = {r.slot[r.head], r.slot[r.neck], 3, 7, 11, 19, 30, 40};
            for (int k = 0; k < 8; k++) std::memcpy(part + k * 16, g_tbones + pick[k] * 16, 64);
            pose(MeshKey{}, part, 8, nullptr, nullptr, nullptr, part_out);
            const bool part_got = lens_of(part_lens, 8);
            bool part_ok = part_got;
            for (int k = 0; k < 8 && part_ok; k++) part_ok = std::memcmp(part_lens + k * 16, lens + pick[k] * 16, 64) == 0;
            static float other[kMaxPalette * 16], other_out[kMaxPalette * 16], other_lens[kMaxPalette * 16];
            std::memcpy(other, g_tbones, sizeof other);
            for (int s = 0; s < kSlots_n; s++) other[s * 16 + 12] += 500.0f;
            pose(MeshKey{}, other, kSlots_n, nullptr, nullptr, nullptr, other_out);
            const bool other_got = lens_of(other_lens, kSlots_n);
            check(part_ok, "the live selfie lens: another draw of his (8 of his matrices) gets the lens's own for each");
            check(!other_got, "the live selfie lens: someone else's draw gets none");
            // the next frame: his mask's small lens piece (two matrices, his head slot's) drawn BEFORE his body: hidden for
            // the eyes as ever, and for the lens moved with his head as it is then drawn (the frame before's move)
            g_now += kDt;
            g_clock_override = g_now;
            begin_frame(++g_fr);
            set_targets(t);
            const int hsl = r.slot[r.head];
            float piece[2 * 16], piece_out[2 * 16], piece_lens[2 * 16];
            std::memcpy(piece, g_tbones + hsl * 16, 64);
            std::memcpy(piece + 16, g_tbones + hsl * 16, 64);
            const bool piece_eyes = pose(MeshKey{}, piece, 2, nullptr, nullptr, nullptr, piece_out);
            const bool piece_got = lens_of(piece_lens, 2);
            pose(MeshKey{}, g_tbones, kSlots_n, nullptr, nullptr, nullptr, g_tout);
            static float body_lens[kMaxPalette * 16];
            const bool body_got = lens_of(body_lens, kSlots_n);
            const auto apply = [](const float* M, V q) {
                return V{M[0] * q.x + M[4] * q.y + M[8] * q.z + M[12], M[1] * q.x + M[5] * q.y + M[9] * q.z + M[13],
                         M[2] * q.x + M[6] * q.y + M[10] * q.z + M[14]};
            };
            const V hb = r.bind[r.head].p;
            const V qs[4] = {hb, hb + V{6, 0, 0}, hb + V{0, -9, 4}, hb + V{-3, -8, 12}};
            float most = piece_got && body_got ? 0.0f : 1e9f, eyes_most = 0;
            for (const V& q : qs) {
                if (piece_got && body_got) {
                    for (int k = 0; k < 2; k++) most = std::max(most, len(apply(piece_lens + k * 16, q) - apply(body_lens + hsl * 16, q)));
                }
                eyes_most = std::max(eyes_most, len(apply(piece_out, q) - vec(t.head)));
            }
            std::printf("      the live lens: his mask's piece drawn before his body: %s, off his head as the lens draws it by "
                        "%.3f at most; for the eyes %s (%.3f off his head joint)\n", piece_got ? "moved" : "NONE", most,
                        piece_eyes ? "collapsed" : "NOT POSED", eyes_most);
            check(piece_got && body_got && most < 0.5f && piece_eyes && eyes_most < 0.01f,
                  "the live selfie lens: his mask's piece drawn before his body goes with his head there (0.5 units), still "
                  "hidden for the eyes");
        }
    }
    std::printf("%s\n", g_fail == 0 ? "ALL PASS" : "SOME FAILED");
    return g_fail == 0 ? 0 : 1;
}
