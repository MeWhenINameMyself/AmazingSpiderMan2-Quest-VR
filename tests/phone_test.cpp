// SPDX-License-Identifier: GPL-3.0-or-later
// phone.h (Spider-Man's phone: its size, its body's triangles, where it is in the hand and the fingers round it, the
// game's menu over it, when it is looked at, the touch) on the PC, without GL. his_fingers.inc is his own hand's tables
// and finger_points, cut out of src/native/vr/overlay.cpp by tools/test_phone.py: the fingers checked are the ones drawn.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <tuple>
#include <vector>

#include "vr/phone.h"
#include "vr/phone_map.h"

using namespace tvr;
using quest::Pose;
using quest::Quat;
using quest::Vec3;
static int g_bad = 0;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static constexpr float kDeg = 3.14159265f / 180.0f;
static Vec3 V(const float* p) { return Vec3{p[0], p[1], p[2]}; }
static Vec3 cross3(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 unit(Vec3 a) { return a * (1.0f / std::max(1e-9f, quest::length(a))); }
static Quat axis_angle(Vec3 a, float rad) {
    const float s = std::sin(rad * 0.5f);
    return Quat{a.x * s, a.y * s, a.z * s, std::cos(rad * 0.5f)};
}
static float angle(Vec3 a, Vec3 b) { return std::acos(std::clamp(dot3(unit(a), unit(b)), -1.0f, 1.0f)) / kDeg; }
static const char* side(int left) { return left ? "left" : "right"; }

namespace his {
static Vec3 turn(Vec3 v, Vec3 k, float a) {
    return v * std::cos(a) + cross3(k, v) * std::sin(a) + k * (dot3(k, v) * (1.0f - std::cos(a)));
}
#include "his_fingers.inc"
// the hand's frame in the grip, as overlay.cpp hand_in_grip
static Vec3 in_grip(Vec3 h, bool left) { return Vec3{(h.x + 0.030f) * (left ? -1.0f : 1.0f), h.z - 0.046f, -h.y}; }
}  // namespace his

// A grip pose whose axes are these (right-handed, unit).
static Quat from_axes(Vec3 x, Vec3 y, Vec3 z) {
    const float t = x.x + y.y + z.z;
    if (t > 0) {
        const float s = std::sqrt(t + 1) * 2;
        return {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    }
    if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
        return {0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    }
    if (y.y > z.z) {
        const float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
        return {(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    }
    const float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    return {(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
}

// The grip of a relaxed raised hand: the eyes at 0, his shoulders 19 cm to the side, 25 under and 5 behind them, the
// upper arm 30 cm and the forearm with the hand 33.5, the elbow hanging down, the wrist straight, the fist's tube leaning
// 12 degrees toward the fingers (as a hand closed on a handle has it), the forearm turned `palm_up` degrees from a level
// thumbs-up hand toward the palm up.
static Pose raised_hand(bool left, Vec3 hand, float palm_up) {
    const float m = left ? -1.0f : 1.0f;
    hand.x *= m;  // (worked out for the right arm, mirrored at the end)
    const Vec3 shoulder{0.19f, -0.25f, 0.05f};
    constexpr float kUpper = 0.30f, kFore = 0.335f;
    const Vec3 span = hand - shoulder;
    const float d = std::min(quest::length(span), kUpper + kFore - 0.005f);
    const Vec3 a = unit(span);
    const float c = std::clamp((kUpper * kUpper + d * d - kFore * kFore) / (2 * kUpper * d), -1.0f, 1.0f);
    const Vec3 down = unit(Vec3{0, -1, 0} - a * dot3(Vec3{0, -1, 0}, a));
    const Vec3 elbow = shoulder + a * (kUpper * c) + down * (kUpper * std::sqrt(1 - c * c));
    const Vec3 f = unit(hand - elbow);
    Vec3 thumb = unit(Vec3{0, 1, 0} - f * f.y);
    Vec3 palm = cross3(thumb, f);  // out of the right palm: to the left
    const float s = palm_up * kDeg;
    const Vec3 palm2 = palm * std::cos(s) + thumb * std::sin(s), thumb2 = thumb * std::cos(s) - palm * std::sin(s);
    const float v = -12 * kDeg;
    const Vec3 fingers = f * std::cos(v) + thumb2 * std::sin(v), tube = thumb2 * std::cos(v) - f * std::sin(v);
    Vec3 x = palm2 * -1.0f, y = fingers * -1.0f, z = tube * -1.0f;
    Vec3 at = hand;
    if (left) {  // mirrored across the room's YZ plane: the grip's +X is then out of the palm
        const auto flip = [](Vec3 q) { return Vec3{-q.x, q.y, q.z}; };
        at = flip(at);
        x = flip(x) * -1.0f, y = flip(y), z = flip(z);
    }
    return Pose{at, from_axes(x, y, z)};
}

static Pose looking(Vec3 from, Vec3 at) {
    const Vec3 d = at - from;
    Pose h;
    h.position = from;
    h.orientation = quest::yaw_quat(std::atan2(-d.x, -d.z)) *
                    axis_angle(Vec3{1, 0, 0}, std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)));
    return h;
}

// How far `l` (the phone's space) is out of its body (negative: in it).
static float out_of_body(const PhoneSpec& s, Vec3 l) {
    const float qx = std::fabs(l.x) - s.width * 0.5f, qy = std::fabs(l.y) - s.length * 0.5f,
                qz = std::fabs(l.z) - s.thickness * 0.5f;
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f), oz = std::max(qz, 0.0f);
    return std::sqrt(ox * ox + oy * oy + oz * oz) + std::min(std::max({qx, qy, qz}), 0.0f);
}

int main() {
    // 1. the size: upright, the picture PhoneUi's shape, inside the glass, the phone a phone's shape
    const float kAspect = static_cast<float>(kPhoneScreenW) / kPhoneScreenH;
    for (float len : {0.10f, 0.15f, 0.16f, 0.20f, 0.30f, 0.40f}) {
        const PhoneSpec s = phone_spec(len);
        CHECK(std::fabs(s.length - len) < 1e-6f, "length %.2f -> %.3f", len, s.length);
        CHECK(s.length > s.width * 1.9f && s.length < s.width * 2.3f, "%.2f: not an upright phone's shape", len);
        CHECK(std::fabs(s.screen_w / s.screen_h - kAspect) < 1e-3f, "%.2f: the picture %.4f x %.4f is not %d x %d", len,
              s.screen_w, s.screen_h, kPhoneScreenW, kPhoneScreenH);
        CHECK(s.screen_w < s.width - 2 * s.chamfer && s.screen_h < s.length - 2 * s.chamfer, "%.2f: the picture overhangs",
              len);
        CHECK(s.screen_w > s.width * 0.88f && s.screen_h > s.length * 0.88f, "%.2f: the glass is not used", len);
        // the picture's square corners inside the glass's round ones
        const float ix = s.width * 0.5f - s.corner, iy = s.length * 0.5f - s.corner;
        const float dx = s.screen_w * 0.5f - ix, dy = s.screen_h * 0.5f - iy;
        if (dx > 0 && dy > 0) {
            CHECK(std::sqrt(dx * dx + dy * dy) <= s.corner - s.chamfer, "%.2f: the picture's corners stand out of the glass", len);
        }
        CHECK(s.thickness >= 0.007f && s.thickness <= 0.012f, "%.2f: %.4f thick", len, s.thickness);
    }
    {
        const PhoneSpec d;  // the header's own numbers are the default phone's, about
        const PhoneSpec s = phone_spec(0.16f);
        CHECK(std::fabs(d.width - s.width) < 1e-3f && std::fabs(d.screen_w - s.screen_w) < 1e-3f &&
                  std::fabs(d.screen_h - s.screen_h) < 1e-3f, "the default phone: %.4f %.4f %.4f", s.width, s.screen_w, s.screen_h);
        const PhoneSpec odd = phone_spec(NAN, NAN);
        CHECK(std::isfinite(odd.length) && std::isfinite(odd.screen_w) && odd.screen_w > 0.05f, "no number: the default");
        CHECK(phone_spec(5.0f).length <= 0.40f && phone_spec(0.01f).length >= 0.10f, "the length is clamped");
        CHECK(kPhoneCamTop >= 0 && kPhoneCamTop + kPhoneCamHeight <= kPhoneScreenH &&
                  std::fabs(static_cast<float>(kPhoneScreenW) / kPhoneCamHeight - 9.0f / 16.0f) < 1e-3f,
              "the camera's picture is not 9:16 on the screen");
    }

    // 2. the body: every triangle turned out, inside the phone's box (the camera bump 2 mm out of the back, the buttons
    // 1 mm out of the sides), the back's parts drawn before the glass, one picture quad upright, its frame closed
    const PhoneSpec s = phone_spec(0.16f);
    {
        std::vector<PhoneVertex> m;
        const int tris = build_phone_mesh(s, m);
        CHECK(tris > 300 && static_cast<int>(m.size()) == tris * 3, "%d triangles, %zu vertices", tris, m.size());
        int wrong = 0, outside = 0, screen = 0, last_back = -1, first_front = 1 << 30, right_button = 0, left_button = 0;
        float module_x = 0, module_y = 0;
        int module_n = 0, cam_n = 0;
        std::map<std::tuple<int, int, int, int, int, int>, int> edges;  // the shell's (back, frame, front) edges
        const auto key = [](Vec3 p) { return std::make_tuple(static_cast<int>(std::lround(p.x * 2e5f)),
                                                             static_cast<int>(std::lround(p.y * 2e5f)),
                                                             static_cast<int>(std::lround(p.z * 2e5f))); };
        for (int i = 0; i + 2 < static_cast<int>(m.size()); i += 3) {
            const Vec3 p[3] = {V(m[i].pos), V(m[i + 1].pos), V(m[i + 2].pos)};
            const Vec3 n = V(m[i].nrm) + V(m[i + 1].nrm) + V(m[i + 2].nrm);
            if (dot3(cross3(p[1] - p[0], p[2] - p[0]), n) <= 0) wrong++;
            bool shell = true;
            for (int k = 0; k < 3; k++) {
                if (std::fabs(p[k].x) > s.width * 0.5f + 0.0010f || std::fabs(p[k].y) > s.length * 0.5f + 1e-5f ||
                    p[k].z > s.thickness * 0.5f + 0.0005f || p[k].z < -s.thickness * 0.5f - 0.0020f) {
                    outside++;
                }
                if (p[k].x > s.width * 0.5f + 0.0003f) {
                    right_button++;
                    CHECK(p[k].y > 0, "the power button is low");
                }
                if (p[k].x < -s.width * 0.5f - 0.0003f) left_button++;
                if (std::fabs(p[k].z) > s.thickness * 0.5f + 1e-6f) shell = false;
                if (m[i + k].kind > 0.5f && m[i + k].kind < 1.5f) {
                    screen++;
                    CHECK(std::fabs(std::fabs(p[k].x) - s.screen_w * 0.5f) < 1e-5f &&
                              std::fabs(std::fabs(p[k].y) - s.screen_h * 0.5f) < 1e-5f, "the picture's size");
                    // u to the screen's right, v down from the phone's top end
                    CHECK((m[i + k].uv[1] < 0.5f) == (p[k].y > 0) && (m[i + k].uv[0] > 0.5f) == (p[k].x > 0),
                          "the picture is not upright");
                } else if (p[k].z > s.thickness * 0.5f + 0.00005f) {
                    cam_n++;  // the front camera and the speaker
                    CHECK(p[k].y > s.screen_h * 0.5f && p[k].y < s.length * 0.5f - s.chamfer, "the front camera at %.4f", p[k].y);
                }
                if (p[k].z < -s.thickness * 0.5f - 0.0010f) module_x += p[k].x, module_y += p[k].y, module_n++;
            }
            // (the buttons and what lies on the faces are laid on the shell: its own pieces are the two faces and frame)
            const bool button = m[i].kind > 2.5f && std::fabs(m[i].col[0] - 0.36f) < 0.01f;
            if (shell && !button) {
                for (int k = 0; k < 3; k++) {
                    const auto a = key(p[k]), b = key(p[(k + 1) % 3]);
                    const auto lo = std::min(a, b), hi = std::max(a, b);
                    edges[{std::get<0>(lo), std::get<1>(lo), std::get<2>(lo), std::get<0>(hi), std::get<1>(hi), std::get<2>(hi)}]++;
                }
            }
            const float nz = n.z / std::max(1e-6f, quest::length(n));
            if (nz < -0.9f && !button) last_back = i;
            if (nz > 0.9f && !button) first_front = std::min(first_front, i);
        }
        int open = 0;
        for (const auto& e : edges) open += e.second != 2 ? 1 : 0;
        CHECK(wrong == 0, "%d triangles face in", wrong);
        CHECK(outside == 0, "%d corners outside the phone", outside);
        CHECK(open == 0, "the body is not closed: %d edges of %zu without their two faces", open, edges.size());
        CHECK(screen == 6, "the picture: %d corners", screen);
        CHECK(last_back < first_front, "the glass is drawn before the back (%d, %d)", last_back, first_front);
        CHECK(module_n > 0 && cam_n > 0, "a camera is missing");
        CHECK(right_button > 0 && left_button > right_button, "the buttons: %d corners right, %d left", right_button, left_button);
        // the cameras on the back at the top left seen from behind: the phone's +x, its upper half
        CHECK(module_x / module_n > 0.005f && module_y / module_n > s.length * 0.2f, "the rear cameras at %.3f %.3f",
              module_x / module_n, module_y / module_n);
    }

    // 3. in the hand: upright in either hand, in the palm, and upright to the eyes of a relaxed raised hand
    float most_face = 0, most_up = 0, mid_face = 0, mid_up = 0;
    for (int left = 0; left < 2; left++) {
        const Pose ph = phone_hold_pose(Pose{}, left == 1, s);
        const Vec3 up = quest::rotate(ph.orientation, Vec3{0, 1, 0}), n = quest::rotate(ph.orientation, Vec3{0, 0, 1});
        const Vec3 out{left ? 1.0f : -1.0f, 0, 0};  // out of the palm
        CHECK(up.z < -0.6f && dot3(n, out) > 0.6f, "%s: not held upright with its glass out of the palm", side(left));
        CHECK(n.y > 0.2f, "%s: its glass is not turned toward the wrist", side(left));
        CHECK(quest::length(ph.position) < 0.10f, "%s: %.3f m from the palm", side(left), quest::length(ph.position));
        const float ql = ph.orientation.x * ph.orientation.x + ph.orientation.y * ph.orientation.y +
                         ph.orientation.z * ph.orientation.z + ph.orientation.w * ph.orientation.w;
        CHECK(std::fabs(ql - 1) < 1e-4f, "%s: no unit turn (%.5f)", side(left), ql);
        // the palm's middle by its lower half and its near edge (the right edge in the right hand)
        const Vec3 palm = quest::rotate(quest::conjugate(ph.orientation), Vec3{left ? -0.017f : 0.017f, -0.016f, 0} - ph.position);
        CHECK(palm.y < -0.15f * s.length && palm.y > -0.35f * s.length, "%s: held at %.3f of its length", side(left), palm.y / s.length);
        CHECK((left ? -palm.x : palm.x) > s.width * 0.4f, "%s: the palm is not at its near edge", side(left));
        // the arm: hands 33..46 cm ahead, 19..33 cm under the eyes, from the middle to 18 cm out
        for (float x : {0.0f, 0.06f, 0.12f, 0.18f}) {
            for (float y : {-0.33f, -0.26f, -0.19f}) {
                for (float z : {-0.35f, -0.40f, -0.46f}) {
                    // the forearm turned as suits him, between 25 and 50 degrees (80 is all it can); the middle: 37
                    float face = 180, tilt = 180;
                    for (float palm_up : {25.0f, 31.0f, 37.0f, 43.0f, 50.0f}) {
                        const Pose p = phone_hold_pose(raised_hand(left == 1, Vec3{left ? -x : x, y, z}, palm_up), left == 1, s);
                        const Pose glass = phone_glass_pose(p, s);
                        const Vec3 eye = unit(glass.position * -1.0f);
                        const float off = angle(quest::rotate(p.orientation, Vec3{0, 0, 1}), eye);
                        const Vec3 view_up = Vec3{0, 1, 0} - eye * eye.y;
                        const Vec3 pu = quest::rotate(p.orientation, Vec3{0, 1, 0});
                        const float roll = angle(pu - eye * dot3(pu, eye), view_up);
                        if (std::max(off, roll) < std::max(face, tilt)) face = off, tilt = roll;
                        if (palm_up == 37.0f && z == -0.40f && y == -0.26f) {
                            CHECK(off < 16.0f && roll < 16.0f, "%s hand at %.2f %.2f %.2f, its palm at 37: the glass %.0f degrees "
                                  "off the eyes, %.0f from upright", side(left), x, y, z, off, roll);
                            mid_face = std::max(mid_face, off), mid_up = std::max(mid_up, roll);
                        }
                        CHECK(phone_looked_at(p, looking(Vec3{0, 0, 0}, glass.position)), "%s: read in a raised hand: not looked at", side(left));
                    }
                    most_face = std::max(most_face, face), most_up = std::max(most_up, tilt);
                    CHECK(face < 20.0f, "%s hand at %.2f %.2f %.2f: the glass %.0f degrees off the eyes", side(left), x, y, z, face);
                    CHECK(tilt < 20.0f, "%s hand at %.2f %.2f %.2f: %.0f degrees from upright", side(left), x, y, z, tilt);
                }
            }
        }
        // the hand turned by 25 degrees either way still reads and wakes it
        for (float turn : {12.0f, 62.0f}) {
            const Pose p = phone_hold_pose(raised_hand(left == 1, Vec3{left ? -0.1f : 0.1f, -0.26f, -0.40f}, turn), left == 1, s);
            CHECK(phone_looked_at(p, looking(Vec3{0, 0, 0}, p.position)), "%s: the palm at %.0f: not looked at", side(left), turn);
        }
        // the glass pose: on its face
        const Pose glass = phone_glass_pose(ph, s);
        CHECK(std::fabs(dot3(glass.position - ph.position, n) - s.thickness * 0.5f) < 0.001f, "the glass's plane");
        // looked at: from 35 cm before it, not away from it, not from behind, not far off, not with its glass to the floor
        const Pose head = looking(ph.position + n * 0.35f, ph.position);
        CHECK(phone_looked_at(ph, head), "%s: read face on, not looked at", side(left));
        CHECK(!phone_looked_at(ph, looking(head.position, head.position + n)), "looking away: looked at");
        CHECK(!phone_looked_at(ph, looking(ph.position - n * 0.35f, ph.position)), "from behind: looked at");
        CHECK(!phone_looked_at(ph, looking(ph.position + n * 1.2f, ph.position)), "at arm's length and more: looked at");
        // (an arm hanging at his side: the fingers to the floor)
        Pose hang;
        hang.position = Vec3{left ? -0.25f : 0.25f, -0.75f, 0.0f};
        const Pose low = phone_hold_pose(hang, left == 1, s);
        CHECK(!phone_looked_at(low, looking(Vec3{0, 0, 0}, Vec3{0, 0, -1})), "%s: hanging at his side: looked at", side(left));
    }

    // 4. his fingers round it: none through its body, the middle and ring fingertips round the far edge (beside it, in
    // front of its back), no fingertip over the picture, the thumb along the near edge; at every size none through it
    for (float len : {0.12f, 0.13f, 0.14f, 0.15f, 0.16f, 0.17f, 0.18f, 0.20f, 0.22f, 0.25f, 0.30f}) {
        const PhoneSpec q = phone_spec(len);
        float curl[5];
        phone_hold_curls(q, curl);
        constexpr float kThick[5] = {0.0095f, 0.0085f, 0.0088f, 0.0085f, 0.0078f};
        for (int left = 0; left < 2; left++) {
            const Pose ph = phone_hold_pose(Pose{}, left == 1, q);
            const float mirror = left ? -1.0f : 1.0f;  // (in the right hand the near edge is +x)
            for (int f = 0; f < 5; f++) {
                Vec3 pts[4], l[4];
                his::finger_points(f, curl[f], 1.0f, pts);
                float least = 1;
                for (int j = 0; j < 4; j++) l[j] = quest::rotate(quest::conjugate(ph.orientation), his::in_grip(pts[j], left == 1) - ph.position);
                for (int j = 0; j < 3; j++) {
                    for (int i = 0; i <= 8; i++) {
                        const float u = static_cast<float>(i) / 8.0f;
                        least = std::min(least, out_of_body(q, l[j] + (l[j + 1] - l[j]) * u) - kThick[f] * (j == 2 ? 1.0f - 0.15f * u : 1.0f));
                    }
                }
                CHECK(least > -0.0022f, "%.2f m, %s hand: finger %d is %.1f mm in the phone", len, side(left), f, -least * 1000);
                CHECK(least < 0.006f, "%.2f m, %s hand: finger %d is %.1f mm off the phone", len, side(left), f, least * 1000);
                const Vec3 tip = l[3];
                const bool over_glass = std::fabs(tip.x) < q.screen_w * 0.5f && std::fabs(tip.y) < q.screen_h * 0.5f && tip.z > q.thickness * 0.5f;
                if (len >= 0.145f) CHECK(!over_glass, "%.2f m, %s hand: finger %d's tip is over the picture", len, side(left), f);
                if (len == 0.16f && f == 0) {
                    CHECK(tip.x * mirror > q.width * 0.5f && l[2].x * mirror > q.width * 0.5f, "%s: the thumb is not along the near edge", side(left));
                }
                if (len == 0.16f && (f == 2 || f == 3 || f == 4)) {
                    CHECK(tip.x * mirror < -q.width * 0.5f && tip.z > 0, "%s: finger %d does not reach round the far edge (%.1f %.1f mm)",
                          side(left), f, tip.x * 1000, tip.z * 1000);
                }
            }
        }
    }

    // 5. the game's menu over the phone: 16:9, clear of its top edge by 2 cm, level with it, its top toward the eyes
    for (int left = 0; left < 2; left++) {
        const Pose ph = phone_hold_pose(raised_hand(left == 1, Vec3{left ? -0.1f : 0.1f, -0.26f, -0.40f}, 37.0f), left == 1, s);
        const Pose g = phone_game_pose(ph, s, kPhoneGameWidth, 16.0f / 9.0f);
        const float h = kPhoneGameWidth * 9.0f / 16.0f;
        const auto in_phone = [&](Vec3 p) { return quest::rotate(quest::conjugate(ph.orientation), p - ph.position); };
        const Vec3 low = in_phone(g.position + quest::rotate(g.orientation, Vec3{0, -h * 0.5f, 0}));
        const Vec3 high = in_phone(g.position + quest::rotate(g.orientation, Vec3{0, h * 0.5f, 0}));
        CHECK(std::fabs(low.y - s.length * 0.5f - 0.02f) < 1e-4f && std::fabs(low.x) < 1e-4f &&
                  std::fabs(low.z - s.thickness * 0.5f) < 1e-4f, "%s: its lower edge at %.3f %.3f %.3f", side(left), low.x, low.y, low.z);
        CHECK(high.z > 0.03f && std::fabs(quest::length(high - low) - h) < 1e-4f, "%s: its top edge", side(left));
        const float face = angle(quest::rotate(g.orientation, Vec3{0, 0, 1}), g.position * -1.0f);
        CHECK(face < 25.0f, "%s: the game's menu %.0f degrees off the eyes", side(left), face);
    }

    // 6. the touch: a fingertip over the picture within 6 mm of the glass is a touch at that pixel, from either hand's
    // phone at any turn; held until 14 mm off and 7 cm through; off the picture, behind the phone, none
    {
        Pose grip;
        grip.position = Vec3{0.15f, 1.15f, -0.30f};
        grip.orientation = axis_angle(Vec3{0, 1, 0}, 0.4f) * axis_angle(Vec3{1, 0, 0}, 0.70f);
        for (int left = 0; left < 2; left++) {
            const Pose ph = phone_hold_pose(grip, left == 1, s);
            const Pose glass = phone_glass_pose(ph, s);
            const Vec3 ax = quest::rotate(glass.orientation, Vec3{1, 0, 0});
            const Vec3 ay = quest::rotate(glass.orientation, Vec3{0, 1, 0});
            const Vec3 n = quest::rotate(glass.orientation, Vec3{0, 0, 1});
            // the pixel (u, v) of the picture (from its top left) at a height over the glass
            const auto at = [&](float u, float v, float over) {
                return glass.position + ax * ((u - 0.5f) * s.screen_w) + ay * ((0.5f - v) * s.screen_h) + n * over;
            };
            const float us[] = {0.02f, 0.25f, 0.5f, 0.81f, 0.98f}, vs[] = {0.03f, 0.4f, 0.5f, 0.77f, 0.97f};
            int bad = 0;
            for (float u : us) {
                for (float v : vs) {
                    const PhoneTouch t = phone_touch(glass, s, at(u, v, 0.004f), false);
                    if (!t.down || !t.over || std::fabs(t.u - u) > 1e-3f || std::fabs(t.v - v) > 1e-3f) bad++;
                    const int px = static_cast<int>(t.u * (kPhoneScreenW - 1) + 0.5f), py = static_cast<int>(t.v * (kPhoneScreenH - 1) + 0.5f);
                    if (std::abs(px - static_cast<int>(u * (kPhoneScreenW - 1) + 0.5f)) > 1 ||
                        std::abs(py - static_cast<int>(v * (kPhoneScreenH - 1) + 0.5f)) > 1) {
                        bad++;
                    }
                }
            }
            CHECK(bad == 0, "%s hand: %d touches on the glass at the wrong pixel", side(left), bad);
            // the top left of the screen is the top left as he sees it: up the phone, to the left seen from its glass
            const Vec3 corner = at(0, 0, 0) - ph.position;
            CHECK(dot3(corner, quest::rotate(ph.orientation, Vec3{0, 1, 0})) > s.length * 0.4f &&
                      dot3(corner, quest::rotate(ph.orientation, Vec3{1, 0, 0})) < -s.width * 0.4f, "the screen's corner");
            CHECK(phone_touch(glass, s, at(0.5f, 0.5f, 0.0055f), false).down, "5.5 mm over the glass: no touch");
            CHECK(!phone_touch(glass, s, at(0.5f, 0.5f, 0.007f), false).down, "7 mm over the glass: a touch");
            CHECK(phone_touch(glass, s, at(0.5f, 0.5f, 0.013f), true).down, "a touch let go at 13 mm (it holds to 14)");
            CHECK(!phone_touch(glass, s, at(0.5f, 0.5f, 0.015f), true).down, "a touch held at 15 mm");
            CHECK(phone_touch(glass, s, at(0.5f, 0.5f, -0.02f), false).down, "a finger 2 cm through the glass: no touch");
            CHECK(!phone_touch(glass, s, at(0.5f, 0.5f, -0.04f), false).over, "4 cm behind the glass: over it");
            CHECK(phone_touch(glass, s, at(0.5f, 0.5f, -0.06f), true).down, "a deep poke let go 6 cm through: a second tap on the way back");
            CHECK(!phone_touch(glass, s, at(0.5f, 0.5f, -0.08f), true).down, "8 cm through the glass: held");
            CHECK(!phone_touch(glass, s, at(1.2f, 0.5f, 0.005f), false).down, "beside the picture: a touch");
            CHECK(!phone_touch(glass, s, at(0.5f, -0.2f, 0.005f), false).down, "above the picture: a touch");
            CHECK(phone_touch(glass, s, at(1.1f, 0.5f, 0.0f), true).down, "a finger drawn just off the picture: let go");
            const PhoneTouch near = phone_touch(glass, s, at(0.3f, 0.6f, 0.03f), false);
            CHECK(near.over && !near.down && std::fabs(near.depth - 0.03f) < 1e-4f, "3 cm over: near, not down");
            CHECK(!phone_touch(glass, s, Vec3{NAN, 0, 0}, false).over, "no number: a touch");
            // 0.6.9 (inputs I): the finger itself taps. A quick poke 3 cm in front to 4 cm behind the glass in one frame
            // (no frame within 6 mm of it): a touch where it crossed; the same move from behind the phone: none
            const Vec3 from = at(0.30f, 0.40f, 0.03f), to = at(0.34f, 0.44f, -0.04f);
            const PhoneTouch swept = phone_touch(glass, s, to, false, &from, 0.0f);
            const float k = 0.03f / 0.07f;
            CHECK(swept.down && std::fabs(swept.u - (0.30f + 0.04f * k)) < 2e-3f && std::fabs(swept.v - (0.40f + 0.04f * k)) < 2e-3f,
                  "0.6.9 I: a quick poke through the glass: down %d at %.3f, %.3f", swept.down, swept.u, swept.v);
            CHECK(!phone_touch(glass, s, to, false, nullptr, 0.0f).down, "0.6.9 I: (without the sweep it was missed)");
            const Vec3 behind = at(0.30f, 0.40f, -0.02f);
            CHECK(!phone_touch(glass, s, at(0.3f, 0.4f, -0.05f), false, &behind, 0.0f).down,
                  "0.6.9 I: a finger from behind the phone: a touch");
            const Vec3 off_from = at(1.4f, 0.4f, 0.03f);
            CHECK(!phone_touch(glass, s, at(1.4f, 0.4f, -0.04f), false, &off_from, 0.0f).down,
                  "0.6.9 I: a poke beside the picture: a touch");
            // only a pointing finger begins a touch (a curled finger, a fist, the palm: none); held, it stays down as ever
            CHECK(phone_touch(glass, s, at(0.5f, 0.5f, 0.003f), false, nullptr, 0.2f).down, "0.6.9 I: a pointing finger: no touch");
            CHECK(!phone_touch(glass, s, at(0.5f, 0.5f, 0.003f), false, nullptr, 0.8f).down, "0.6.9 I: a curled finger: a touch");
            CHECK(!phone_touch(glass, s, to, false, &from, 0.9f).down, "0.6.9 I: a fist's poke: a touch");
            CHECK(phone_touch(glass, s, at(0.5f, 0.5f, 0.003f), true, nullptr, 0.8f).down,
                  "0.6.9 I: a touch held as the finger curls: let go");
            // the finger stops on the glass: from in front, through it up to 7 cm: moved out by its depth (drawn on it);
            // from behind the phone, or deeper: let be
            PhoneFingerStop stop;
            CHECK(stop.step(glass, s, at(0.5f, 0.5f, 0.02f)) == 0.0f, "0.6.9 I: in front: no stop");
            CHECK(std::fabs(stop.step(glass, s, at(0.5f, 0.5f, -0.012f)) - 0.012f) < 1e-4f, "0.6.9 I: 12 mm through: out by 12 mm");
            CHECK(std::fabs(stop.step(glass, s, at(0.52f, 0.5f, -0.05f)) - 0.05f) < 1e-4f, "0.6.9 I: 5 cm through: out by 5 cm");
            CHECK(stop.step(glass, s, at(0.5f, 0.5f, -0.09f)) == 0.0f, "0.6.9 I: 9 cm through: let be");
            CHECK(stop.step(glass, s, at(0.5f, 0.5f, -0.03f)) == 0.0f, "0.6.9 I: back from deep behind: let be");
            PhoneFingerStop round;
            CHECK(round.step(glass, s, at(1.6f, 0.5f, -0.01f)) == 0.0f && round.step(glass, s, at(0.5f, 0.5f, -0.01f)) == 0.0f,
                  "0.6.9 I: a finger come round from behind the phone: stopped");
        }
    }
    // 0.6.9 (inputs I; Astra): one touch is one tap: the place held through a tremble of 5 mm, a drag once past 6 mm
    {
        const PhoneSpec s = phone_spec(0.16f);
        PhoneSlop slop;
        float u = 0.5f, v = 0.5f;
        slop.apply(true, u, v, s.screen_w, s.screen_h);
        u = 0.5f + 0.004f / s.screen_w, v = 0.5f + 0.003f / s.screen_h;
        slop.apply(true, u, v, s.screen_w, s.screen_h);
        CHECK(u == 0.5f && v == 0.5f, "0.6.9 I: a 5 mm tremble moved the touch: %.4f, %.4f", u, v);
        u = 0.5f + 0.009f / s.screen_w, v = 0.5f;
        slop.apply(true, u, v, s.screen_w, s.screen_h);
        CHECK(u > 0.5f, "0.6.9 I: a 9 mm slide is no drag");
        u = 0.5f + 0.004f / s.screen_w;
        slop.apply(true, u, v, s.screen_w, s.screen_h);
        CHECK(u > 0.5f, "0.6.9 I: a drag once begun follows the finger");
        slop.apply(false, u, v, s.screen_w, s.screen_h);
        u = 0.2f, v = 0.3f;
        slop.apply(true, u, v, s.screen_w, s.screen_h);
        CHECK(u == 0.2f && v == 0.3f && !slop.moving, "0.6.9 I: a new touch where it went down");
    }

    // 1.0.1 (item 44): the Game app's Close closes the game's menu, every way, and says how it ended. A frame every 1/72 s.
    {
        using C = PhoneMenuCloser;
        struct Run { int starts = 0, bs = 0; double first_press = -1; C::End end = C::kBusy; double end_at = -1; };
        // menus(t): the game's menu up at t; presses change it via the lambda's state
        auto run = [](C& c, double from, double to, auto menus_at, auto blocked_at, auto press) {
            Run r;
            for (double t = from; t < to; t += 1.0 / 72) {
                const C::Press p = c.step(menus_at(t), blocked_at(t), t);
                if (p != C::kNone && r.first_press < 0) r.first_press = t;
                if (p == C::kStart) r.starts++;
                if (p == C::kB) r.bs++;
                if (p != C::kNone) press(p, t);
                if (c.end != C::kBusy && r.end == C::kBusy) r.end = c.end, r.end_at = t;
            }
            return r;
        };
        auto never = [](double) { return false; };
        // (a) the menu up: Start at once, it closes, said closed; no B after it went
        {
            C c;
            double gone = 1e9;
            c.arm(0.0, 0.0, 0.0);
            Run r = run(c, 0.0, 3.0, [&](double t) { return t < gone; }, never,
                        [&](C::Press p, double t) { if (p == C::kStart) gone = t + 0.15; });
            CHECK(r.starts == 1 && r.bs == 0 && r.first_press < 0.02 && r.end == C::kClosed && !c.armed(),
                  "44: the menu up, Close: one Start (%d), no B (%d), closed (%d)", r.starts, r.bs, r.end);
        }
        // (b) Close before the menu came (its opening Start already sent): nothing pressed until it stands, then closed as it
        // comes, never a Start within the settle of its coming (0.6.5 went Home and the menu then opened over Home)
        {
            C c;
            double gone = 1e9;
            const double came = 0.8;
            c.arm(0.3, C::kSettle, 0.0 + 1.5);
            Run r = run(c, 0.3, 4.0, [&](double t) { return t >= came && t < gone; }, never,
                        [&](C::Press p, double t) { if (p == C::kStart) gone = t + 0.15; });
            CHECK(r.starts == 1 && r.first_press >= came + C::kSettle - 1e-6 && r.end == C::kClosed,
                  "44: closed before the menu came: it waits, then one Start %.2f s after it came (%d), closed (%d)",
                  r.first_press - came, r.starts, r.end);
        }
        // (c) Close before the menu came, and it never does: nothing pressed, said so at the card's own 1.5 s
        {
            C c;
            c.arm(0.3, C::kSettle, 1.5);
            Run r = run(c, 0.3, 3.0, never, never, [](C::Press, double) {});
            CHECK(r.starts + r.bs == 0 && r.end == C::kNeverCame && r.end_at >= 1.5 && r.end_at < 1.53 && !c.armed(),
                  "44: the menu never came: no press (%d), said at %.2f s (%d)", r.starts + r.bs, r.end_at, r.end);
        }
        // (d) a sub-screen: Start then B a level each press until it goes (here two levels after the Start)
        {
            C c;
            int levels = 3;
            c.arm(0.0, 0.0, 0.0);
            Run r = run(c, 0.0, 6.0, [&](double) { return levels > 0; }, never, [&](C::Press, double) { levels--; });
            CHECK(r.starts == 1 && r.bs == 2 && r.end == C::kClosed, "44: a sub-screen: Start + 2 B (%d + %d), closed (%d)",
                  r.starts, r.bs, r.end);
        }
        // (e) it stays open whatever is pressed: Start + kMaxB B, then SAID (kStayed), never a silent give-up; Close again works
        {
            C c;
            c.arm(0.0, 0.0, 0.0);
            Run r = run(c, 0.0, 8.0, [](double) { return true; }, never, [](C::Press, double) {});
            CHECK(r.starts == 1 && r.bs == C::kMaxB && r.end == C::kStayed && !c.armed(),
                  "44: it stays open: Start + %d B (%d + %d), then said (%d)", C::kMaxB, r.starts, r.bs, r.end);
            c.arm(8.0, 0.0, 8.0);
            CHECK(c.armed() && c.step(true, false, 8.0) == C::kStart, "44: Close again after it stayed: a fresh Start");
        }
        // (f) under the VR menu nothing is pressed (the Start would be swallowed, a B would close the VR menu); after it
        // closes a settle, then the close goes on (0.6.5's presses waited with no settle)
        {
            C c;
            double gone = 1e9;
            c.arm(0.0, 0.0, 0.0);
            Run r = run(c, 0.0, 6.0, [&](double t) { return t < gone; }, [](double t) { return t < 3.0; },
                        [&](C::Press p, double t) { if (p == C::kStart) gone = t + 0.15; });
            CHECK(r.first_press >= 3.0 + C::kSettle - 1e-6 && r.starts == 1 && r.end == C::kClosed,
                  "44: under the VR menu: the first press %.2f s after it closed (%d Start), closed (%d)", r.first_press - 3.0,
                  r.starts, r.end);
        }
        // (g) a second Close while closing is the same close (no second Start: Start is the game's toggle)
        {
            C c;
            c.arm(0.0, 0.0, 0.0);
            CHECK(c.step(true, false, 0.0) == C::kStart, "44: the first Start");
            c.arm(0.1, 0.0, 0.1);
            CHECK(c.step(true, false, 0.7) == C::kB, "44: a second Close while closing sent another Start");
        }
        std::printf("phone_test: 1.0.1 (item 44) the Game app's Close: closed at once, closed as a late menu comes, never-came "
                    "said, sub-screens backed out, a menu that stays said, nothing pressed under the VR menu\n");
    }

    // 7. the holding hand's stick: one press at a push, again after 0.45 s held, then every 0.12 s; a stick held as it
    // began says nothing until the centre
    {
        StickNav nav;
        double t = 0;
        int presses = 0, first = 0;
        for (int i = 0; i < 72; i++, t += 1.0 / 72) presses += nav.step(0, -0.9f, t) != 0 ? 1 : 0;
        CHECK(presses == 0, "a stick held as the phone woke pressed %d times", presses);
        nav.step(0, 0, t);
        t += 0.1;
        first = nav.step(0, -0.9f, t);
        CHECK(first == kPhoneNavDown, "down: %d", first);
        presses = 1;
        const double from = t;
        for (int i = 0; i < 72; i++) {
            t += 1.0 / 72;
            if (nav.step(0, -0.9f, t) != 0) presses++;
        }
        // 1 s held: the first, one at 0.45, then at 0.57, 0.69, 0.81, 0.93 (+- a frame)
        CHECK(presses >= 5 && presses <= 7, "1 s held down: %d presses (%.2f s)", presses, t - from);
        CHECK(nav.step(0, 0, t + 0.01) == 0, "the centre: a press");
        CHECK(nav.step(0.9f, 0.1f, t + 0.02) == kPhoneNavRight, "right");
        CHECK(nav.step(0, 0, t + 0.03) == 0 && nav.step(-0.8f, 0, t + 0.04) == kPhoneNavLeft, "left");
        CHECK(nav.step(0, 0, t + 0.05) == 0 && nav.step(0.1f, 0.7f, t + 0.06) == kPhoneNavUp, "up");
        CHECK(nav.step(0.0f, 0.5f, t + 0.07) == 0, "a press while held under the repeat time");
        CHECK(nav.step(NAN, NAN, t + 0.2) == 0, "no number: a press");
    }

    // 8. 0.6.5 the Camera: its pictures 9:16; the selfie lens's own picture (the middle 9:16 of it, all its height); the
    // back lens's part of the eye's picture where the phone's back points, narrowed by the zoom, kept inside the eye's
    // columns; the two lenses on the phone, looking out of its back and out of its glass
    {
        CHECK(kPhoneCamTexW * 16 == kPhoneCamTexH * 9 && kPhonePhotoW * 16 == kPhonePhotoH * 9, "the pictures 9:16");
        const PhoneCrop m = phone_middle_crop(2544, 1984);
        CHECK(m.valid && m.h == 1984 && m.w == 1984 * 9 / 16 && m.x == (2544 - m.w) / 2 && m.y == 0,
              "middle of 2544 x 1984: %d x %d at %d, %d", m.w, m.h, m.x, m.y);
        const PhoneCrop tall = phone_middle_crop(100, 1000);
        CHECK(tall.valid && tall.w == 100 && tall.h == 177 && tall.x == 0 && tall.y == (1000 - 177) / 2,
              "a narrow picture: %d x %d at %d, %d", tall.w, tall.h, tall.x, tall.y);
        CHECK(!phone_middle_crop(10, 10).valid && !phone_middle_crop(0, 500).valid, "too small: none");

        const Pose eye{Vec3{0, 1.6f, 0}, Quat{0, 0, 0, 1}};
        const float fov[4] = {-45 * kDeg, 45 * kDeg, 45 * kDeg, -45 * kDeg};
        const auto middle = [](const PhoneCrop& c, float& x, float& y) {
            x = static_cast<float>(c.x) + 0.5f * static_cast<float>(c.w);
            y = static_cast<float>(c.y) + 0.5f * static_cast<float>(c.h);
        };
        float x = 0, y = 0;
        PhoneCrop c = phone_camera_crop(eye, fov, 0, 1000, 1000, Vec3{0, 0, -1}, 1.0f);
        middle(c, x, y);
        CHECK(c.valid && c.h == 600 && std::abs(c.w * 16 - c.h * 9) <= 16 && std::fabs(x - 500) <= 1 &&
              std::fabs(y - 500) <= 1, "ahead: %d x %d, its middle %.0f, %.0f", c.w, c.h, x, y);
        c = phone_camera_crop(eye, fov, 0, 1000, 1000, Vec3{0, 0, -1}, 2.0f);
        CHECK(c.valid && c.h == 300, "zoom 2: %d high", c.h);
        c = phone_camera_crop(eye, fov, 0, 1000, 1000, Vec3{std::sin(20 * kDeg), 0, -std::cos(20 * kDeg)}, 2.0f);
        middle(c, x, y);
        CHECK(c.valid && std::fabs(x - 500.0f * (1 + std::tan(20 * kDeg))) <= 1.5f && std::fabs(y - 500) <= 1,
              "20 degrees right: its middle %.0f, %.0f", x, y);
        c = phone_camera_crop(eye, fov, 0, 1000, 1000, Vec3{0, std::sin(20 * kDeg), -std::cos(20 * kDeg)}, 2.0f);
        middle(c, x, y);
        CHECK(c.valid && std::fabs(y - 500.0f * (1 + std::tan(20 * kDeg))) <= 1.5f && std::fabs(x - 500) <= 1,
              "20 degrees up (GL's rows from the bottom): its middle %.0f, %.0f", x, y);
        c = phone_camera_crop(eye, fov, 0, 1000, 1000, Vec3{std::sin(60 * kDeg), 0, -std::cos(60 * kDeg)}, 1.0f);
        CHECK(c.valid && c.x + c.w == 1000 && c.y >= 0 && c.y + c.h <= 1000, "60 degrees right: kept inside (%d + %d)",
              c.x, c.w);
        c = phone_camera_crop(eye, fov, 0, 1000, 1000, Vec3{0, 0, 1}, 1.0f);
        middle(c, x, y);
        CHECK(c.valid && std::fabs(x - 500) <= 1 && std::fabs(y - 500) <= 1, "behind the eye: the middle");
        c = phone_camera_crop(eye, fov, 0, 1000, 1000, Vec3{NAN, 0, -1}, NAN);
        middle(c, x, y);
        CHECK(c.valid && c.h == 600 && std::fabs(x - 500) <= 1, "no numbers: the middle, no zoom");
        c = phone_camera_crop(eye, fov, 300, 800, 1000, Vec3{0, 0, -1}, 1.0f);
        middle(c, x, y);
        CHECK(c.valid && c.x >= 300 && c.x + c.w <= 800 && std::fabs(x - 550) <= 1, "the eye's columns 300..800: %.0f", x);
        const Pose turned{eye.position, axis_angle(Vec3{0, 1, 0}, 90 * kDeg)};  // (looking along -x)
        c = phone_camera_crop(turned, fov, 0, 1000, 1000, Vec3{-std::cos(20 * kDeg), 0, -std::sin(20 * kDeg)}, 1.0f);
        middle(c, x, y);
        CHECK(c.valid && std::fabs(x - 500.0f * (1 + std::tan(20 * kDeg))) <= 1.5f,
              "an eye turned left, the lens 20 degrees right of it: %.0f", x);
        const float bad[4] = {45 * kDeg, -45 * kDeg, 45 * kDeg, -45 * kDeg};
        CHECK(!phone_camera_crop(eye, bad, 0, 1000, 1000, Vec3{0, 0, -1}, 1).valid, "a field of view the wrong way: none");
        CHECK(!phone_camera_crop(eye, fov, 500, 505, 1000, Vec3{0, 0, -1}, 1).valid, "5 columns: none");

        // the lenses: the phone before the eyes, its glass to them
        const Pose held{Vec3{0.05f, 1.45f, -0.38f}, Quat{0, 0, 0, 1}};
        const Pose back = phone_back_lens(held, s), front = phone_front_lens(held, s);
        const Vec3 b_in = quest::rotate(quest::conjugate(held.orientation), back.position - held.position);
        const Vec3 f_in = quest::rotate(quest::conjugate(held.orientation), front.position - held.position);
        CHECK(angle(quest::rotate(back.orientation, Vec3{0, 0, -1}), Vec3{0, 0, -1}) < 0.1f &&
              angle(quest::rotate(back.orientation, Vec3{0, 1, 0}), Vec3{0, 1, 0}) < 0.1f,
              "the back lens looks out of its back, upright");
        CHECK(std::fabs(b_in.x) < s.width * 0.5f && b_in.y > 0.3f * s.length && b_in.y < 0.5f * s.length &&
              b_in.z < 0, "the back lens on its back, near its top: %.3f %.3f %.3f", b_in.x, b_in.y, b_in.z);
        CHECK(angle(quest::rotate(front.orientation, Vec3{0, 0, -1}), Vec3{0, 0, 1}) < 0.1f &&
              angle(quest::rotate(front.orientation, Vec3{0, 1, 0}), Vec3{0, 1, 0}) < 0.1f &&
              angle(quest::rotate(front.orientation, Vec3{1, 0, 0}), Vec3{-1, 0, 0}) < 0.1f,
              "the selfie lens looks out of the glass, upright, its right the phone's left");
        CHECK(std::fabs(f_in.x) < 0.01f && f_in.y > 0.4f * s.length && f_in.y < 0.5f * s.length && f_in.z > 0,
              "the selfie lens in the glass's top bar: %.3f %.3f %.3f", f_in.x, f_in.y, f_in.z);
        const Vec3 eyes{0, 1.6f, 0};
        CHECK(angle(quest::rotate(front.orientation, Vec3{0, 0, -1}), eyes - front.position) < 30.0f,
              "held up before the eyes, the selfie lens sees them (%.0f degrees off)",
              angle(quest::rotate(front.orientation, Vec3{0, 0, -1}), eyes - front.position));
        CHECK(kPhoneSelfieFovY > 50 * kDeg && kPhoneSelfieFovY < 90 * kDeg, "the selfie lens's field of view");
    }

    {
        // 0.6.9 (selfie_live) the world behind him turned into the live selfie lens: for directions all round, the lens's
        // clip x, y (over w) taken by phone_backdrop_turn to where the backdrop's camera shows the same direction. The game's
        // kind of cameras: its view rotated and placed anywhere (the backdrop's elsewhere: no parallax counts), a
        // projection with y flipped (as TASM2's), the lens's matrix after the game's projection (set_lens's).
#ifdef TVR_PHONE_BACKDROP
        const auto view_of = [](float yaw, float pitch, float x, float y, float z) {
            const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
            Mat4 ry = Mat4::identity(), rx = Mat4::identity(), t = Mat4::identity();
            ry.at(0, 0) = cy, ry.at(0, 2) = sy, ry.at(2, 0) = -sy, ry.at(2, 2) = cy;
            rx.at(1, 1) = cp, rx.at(1, 2) = -sp, rx.at(2, 1) = sp, rx.at(2, 2) = cp;
            t.at(0, 3) = -x, t.at(1, 3) = -y, t.at(2, 3) = -z;
            return rx * ry * t;
        };
        const auto proj = [](float tan_h, float tan_v, bool flip_y) {
            Mat4 p{};
            const float n = 10.0f, f = 50000.0f;
            p.at(0, 0) = 1.0f / tan_h;
            p.at(1, 1) = (flip_y ? -1.0f : 1.0f) / tan_v;
            p.at(2, 2) = -(f + n) / (f - n);
            p.at(2, 3) = -2.0f * f * n / (f - n);
            p.at(3, 2) = -1.0f;
            return p;
        };
        const Mat4 cam_v = view_of(0.7f, -0.1f, 1200.0f, 300.0f, -800.0f), cam_p = proj(1.1f, 1.0f, true);
        const Mat4 lens_v = view_of(0.7f + 3.0f, 0.15f, 1180.0f, 290.0f, -770.0f);
        const Mat4 lens_p = proj(std::tan(0.5f * kPhoneSelfieFovY) * 9.0f / 16.0f, std::tan(0.5f * kPhoneSelfieFovY), true);
        const Mat4 back_v = view_of(0.7f + 3.1f, 0.05f, 1500.0f, 310.0f, -600.0f);
        const Mat4 back_p = proj(std::tan(0.5f * kPhoneSelfieBackFovY), std::tan(0.5f * kPhoneSelfieBackFovY), true);
        Mat4 cam_vi, cam_pi;
        const bool inv_ok = invert(cam_v, cam_vi) && invert(cam_p, cam_pi);
        const Mat4 corr = lens_p * lens_v * cam_vi * cam_pi;  // (set_lens's: the camera's clip space to the lens's)
        // (and a picture taken looking the other way: every direction the lens sees is behind it)
        const Mat4 away_v = view_of(0.7f + 0.1f, 0.0f, 1500.0f, 310.0f, -600.0f);
        double kl[9], kb[9], ka[9];
        phone_direction_rows(corr * cam_p, cam_v, kl);
        phone_direction_rows(back_p, back_v, kb);
        phone_direction_rows(back_p, away_v, ka);
        float h[9], mid[2], ha[9], mida[2];
        bool front = false, front_a = true;
        const bool made = inv_ok && phone_backdrop_turn(kl, kb, h, mid, front) &&
                          phone_backdrop_turn(kl, ka, ha, mida, front_a);
        float most = 0;
        int tried = 0, behind_right = 0, behind = 0;
        for (int i = 0; i < 400 && made; i++) {
            const float a = 0.37f * static_cast<float>(i), b = 0.11f * static_cast<float>(i % 23) - 1.2f;
            const float d[3] = {std::cos(b) * std::sin(a), std::sin(b), std::cos(b) * std::cos(a)};
            const auto clip = [&](const Mat4& m, float o[4]) {  // (a direction: w 0 in)
                for (int r = 0; r < 4; r++) o[r] = m.at(r, 0) * d[0] + m.at(r, 1) * d[1] + m.at(r, 2) * d[2];
            };
            float l[4], k[4], ka4[4];
            clip(corr * cam_p * cam_v, l);
            clip(back_p * back_v, k);
            clip(back_p * away_v, ka4);
            if (l[3] <= 1e-3f) continue;  // (behind the lens)
            const float lx = l[0] / l[3], ly = l[1] / l[3];
            float q[3], qa = 0;
            for (int r = 0; r < 3; r++) q[r] = h[r] * lx + h[3 + r] * ly + h[6 + r];
            qa = ha[2] * lx + ha[5] * ly + ha[8];
            if (ka4[3] <= 0) {
                behind++;
                behind_right += qa <= 0 ? 1 : 0;
            }
            if (k[3] <= 0) {
                behind++;
                behind_right += q[2] <= 0 ? 1 : 0;
                continue;
            }
            if (k[3] < 1e-3f) continue;  // (grazing its plane)
            tried++;
            if (q[2] <= 0) {
                most = 1e9f;
                continue;
            }
            const float kx = k[0] / k[3], ky = k[1] / k[3];
            most = std::max({most, std::fabs(q[0] / q[2] - kx) / std::max(1.0f, std::fabs(kx)),
                             std::fabs(q[1] / q[2] - ky) / std::max(1.0f, std::fabs(ky))});
        }
        float lc[4];
        // the lens's middle: its own look in the world
        Mat4 lens_vi;
        invert(lens_v, lens_vi);
        const float look[3] = {-lens_vi.at(0, 2), -lens_vi.at(1, 2), -lens_vi.at(2, 2)};
        for (int r = 0; r < 4; r++) lc[r] = (back_p * back_v).at(r, 0) * look[0] + (back_p * back_v).at(r, 1) * look[1] +
                                          (back_p * back_v).at(r, 2) * look[2];
        const float mid_off = lc[3] > 0 ? std::max(std::fabs(mid[0] - lc[0] / lc[3]), std::fabs(mid[1] - lc[1] / lc[3])) : 1e9f;
        CHECK(made && tried > 40 && most < 2e-4f,
              "the live selfie's backdrop: %d directions the lens and its picture both see, each where the picture shows it "
              "(at most %.6f off, of the picture's half width or of the place's own size)", tried, most);
        CHECK(made && behind > 20 && behind_right == behind,
              "the live selfie's backdrop: %d of %d directions behind its picture's camera told so", behind_right, behind);
        CHECK(made && front && !front_a && mid_off < 2e-4f, "the live selfie's backdrop: the lens's middle where its look is in "
              "the picture (%.6f off), and told behind a picture taken the other way", mid_off);
        double bad[9] = {};
        float hb[9], mb[2];
        bool fb = true;
        CHECK(!phone_backdrop_turn(bad, kb, hb, mb, fb), "the live selfie's backdrop: no turn from a lens of no rows");
        std::printf("phone_test: 0.6.9 the live selfie's backdrop: %d directions the lens and its picture both see, at most "
                    "%.2g off; %d of %d behind its picture told so; the lens's middle %.2g off\n", tried, most, behind_right,
                    behind, mid_off);
#else
        CHECK(false, "the live selfie's backdrop: none (0.6.8: the selfie lens a whole frame now and then)");
#endif
    }

    {  // 1.0.1 (item 23) the Map app and its crime alerts (phone_map.h)
        const float logged[9] = {-108008.0f, 194546.0f, 120013.0f, -174650.0f, 1704.0f, 2762.4f, 80.0f, 0.0f, 0.0f};
        CHECK(map_frame_usable(logged), "23: the game's own frame (every log) is the city map's");
        float bad[9];
        std::copy(logged, logged + 9, bad);
        bad[2] = NAN;
        CHECK(!map_frame_usable(bad), "23: a frame not read right (NaN) is not used");
        std::copy(logged, logged + 9, bad);
        bad[3] = 0.0f;  // (another shape)
        CHECK(!map_frame_usable(bad), "23: a frame of another shape is not used");
        const float zero[9] = {};
        CHECK(!map_frame_usable(zero), "23: an empty frame is not used");
        float x = -1, y = -1;
        CHECK(map_px(kMapWorld, kMapWorld[0], kMapWorld[1], x, y) && std::fabs(x) < 1e-3f && std::fabs(y) < 1e-3f,
              "23: the world rect's first corner is the map's top left (%.3f, %.3f)", x, y);
        CHECK(map_px(kMapWorld, kMapWorld[2], kMapWorld[3], x, y) && std::fabs(x - kMapW) < 0.01f &&
                  std::fabs(y - kMapH) < 0.01f, "23: its second the bottom right (%.2f, %.2f)", x, y);
        CHECK(map_px(kMapWorld, 0.5f * (kMapWorld[0] + kMapWorld[2]), 0.5f * (kMapWorld[1] + kMapWorld[3]), x, y) &&
                  std::fabs(x - kMapW / 2) < 0.01f && std::fabs(y - kMapH / 2) < 0.01f, "23: its middle the middle");
        // the world's square on the map is square (the picture's shape is the rect's): 100 m east = 100 m south in map px
        float ax, ay, bx, by, cx, cy;
        map_px(kMapWorld, 0, 0, ax, ay);
        map_px(kMapWorld, 10000, 0, bx, by);
        map_px(kMapWorld, 0, -10000, cx, cy);
        CHECK(std::fabs((bx - ax) - (cy - ay)) < 0.01f * (bx - ax) && std::fabs(by - ay) < 1e-3f && std::fabs(cx - ax) < 1e-3f,
              "23: a world square is a map square (%.3f x %.3f map px)", bx - ax, cy - ay);
        float ux, uy;
        CHECK(map_way(kMapWorld, 1, 0, ux, uy) && std::fabs(ux - 1) < 1e-5f && std::fabs(uy) < 1e-5f,
              "23: the world's +x is the map's right");
        CHECK(map_way(kMapWorld, 0, 1, ux, uy) && std::fabs(ux) < 1e-5f && std::fabs(uy + 1) < 1e-5f,
              "23: the world's +y is the map's up (its rect's y falls down the picture)");
        CHECK(map_way(kMapWorld, 3, 3, ux, uy) && std::fabs(ux * ux + uy * uy - 1) < 1e-5f && std::fabs(ux + uy) < 2e-3f,
              "23: a way between them, unit, at 45 degrees on the map too (the rect is square to 0.1%%)");

        CHECK(!map_way(kMapWorld, 0, 0, ux, uy), "23: no way from a standstill");
        CHECK(!map_px(kMapWorld, NAN, 0, x, y), "23: no place from an unread one");
        const float least = map_zoom_least(), bw = kMapBoxR - kMapBoxL, bh = kMapBoxB - kMapBoxT;
        CHECK(kMapW * least <= bw + 1e-3f && kMapH * least <= bh + 1e-3f &&
                  (std::fabs(kMapW * least - bw) < 1e-3f || std::fabs(kMapH * least - bh) < 1e-3f),
              "23: the slider's bottom shows the whole city in the box (%.0f x %.0f of %.0f x %.0f)", kMapW * least,
              kMapH * least, bw, bh);
        CHECK(std::fabs(map_zoom_at(0) - least) < 1e-6f && std::fabs(map_zoom_at(1) - kMapZoomMost) < 1e-4f &&
                  map_zoom_at(-1) == map_zoom_at(0) && map_zoom_at(2) == map_zoom_at(1),
              "23: the slider from the whole city to %.0f picture px a map px, held at its ends", kMapZoomMost);
        bool rising = true;
        for (int i = 1; i <= 16; i++) {
            const float r = map_zoom_at(i / 16.0f) / map_zoom_at((i - 1) / 16.0f);
            rising = rising && r > 1.0f && std::fabs(r - std::pow(kMapZoomMost / least, 1.0f / 16.0f)) < 1e-3f;
        }
        CHECK(rising, "23: the slider zooms evenly (the same ratio each step)");
        float px, py;
        map_on_picture(600, 900, 2.0f, 600, 900, px, py);
        CHECK(std::fabs(px - 0.5f * (kMapBoxL + kMapBoxR)) < 1e-3f && std::fabs(py - 0.5f * (kMapBoxT + kMapBoxB)) < 1e-3f,
              "23: the view's centre is the box's");
        map_on_picture(600, 900, 2.0f, 610, 880, px, py);
        CHECK(std::fabs(px - 0.5f * (kMapBoxL + kMapBoxR) - 20) < 1e-3f && std::fabs(py - 0.5f * (kMapBoxT + kMapBoxB) + 40) < 1e-3f,
              "23: a map px is `zoom` picture px");
        CHECK(kMapBoxL < kMapSlideX - 40 && kMapSlideX + 40 < kMapBoxR && kMapBoxT < kMapSlideT && kMapSlideB < kMapBoxB,
              "23: the slider inside the box's right side");
        // the crime's sound, read no further than its end
        CHECK(crime_sound("ev_sfx_map_new_mision") && crime_sound("ev_sfx_map_new_mision||0|3000"),
              "23: the game's sound of a crime started (and with the game's suffix)");
        const char cut[] = {'e', 'v', '_', 's', 'f', 'x', 0, 'm', 'a', 'p'};
        CHECK(!crime_sound("ev_sfx_map_new_mis") && !crime_sound("ev_sfx_map_new_mision2") && !crime_sound(nullptr) &&
                  !crime_sound("EV_VO_SPIDERMAN_NEWMISSION") && !crime_sound("ev_sfx_phone_ring_lp") && !crime_sound(cut),
              "23: no other sound (nor a part, a longer one, the voice line, a name cut short)");
        // the alert: its place is the game's target as it changes after the sound; the buzz after a fight
        CrimeAlerts a;
        float cx2 = -1, cy2 = -1;
        CHECK(a.step(0.0, true, 5, 1, 2, cx2, cy2) == CrimeAlerts::kNothing, "23: no alert without the sound");
        a.sound(10.0, 5);
        CHECK(a.step(10.1, true, 5, 100, 200, cx2, cy2) == CrimeAlerts::kNothing && a.waiting(),
              "23: the target it had before the sound is not the crime's");
        a.sound(10.5, 7);  // (a second sound meanwhile: the target before the first still the one to differ from)
        CHECK(a.step(10.6, false, CrimeAlerts::kNoTarget, NAN, NAN, cx2, cy2) == CrimeAlerts::kNothing,
              "23: no target read: waits");
        CHECK(a.step(10.7, true, 9, 300, 400, cx2, cy2) == CrimeAlerts::kPlaced && cx2 == 300 && cy2 == 400 && !a.waiting(),
              "23: a new target after the sound is the crime's place");
        CHECK(!a.buzz(10.7, true) && !a.buzz(25.0, true), "23: no buzz in a fight");
        CHECK(a.buzz(26.0, false) && !a.buzz(26.1, false) && a.buzz(26.0 + CrimeAlerts::kTickGap, false) &&
                  !a.buzz(27.0, false), "23: a soft double tick once the fight is over, once");
        CrimeAlerts b;
        b.sound(0.0, CrimeAlerts::kNoTarget);
        CHECK(b.step(CrimeAlerts::kWait - 0.01, true, CrimeAlerts::kNoTarget, 0, 0, cx2, cy2) == CrimeAlerts::kNothing &&
                  b.step(CrimeAlerts::kWait, true, CrimeAlerts::kNoTarget, 0, 0, cx2, cy2) == CrimeAlerts::kUnplaced,
              "23: no new target within %.0f s: an alert without a place", CrimeAlerts::kWait);
        CHECK(!b.buzz(CrimeAlerts::kWait + CrimeAlerts::kBuzzWait + 0.1, true) &&
                  !b.buzz(CrimeAlerts::kWait + CrimeAlerts::kBuzzWait + 1, false) && b.unbuzzed == 1,
              "23: a buzz kept back by a fight longer than %.0f s is dropped (the alert waits on the phone)",
              CrimeAlerts::kBuzzWait);
        // 1.0.1 (item 53): the buzz never nags: once per crime, and at least kBuzzGap between buzzes
        CrimeAlerts d;
        float dx = 0, dy = 0;
        d.sound(0.0, 1);
        CHECK(d.step(0.5, true, 9, 1, 1, dx, dy) == CrimeAlerts::kPlaced && d.buzz(0.5, false) &&
                  d.buzz(0.5 + CrimeAlerts::kTickGap, false) && d.buzzed == 1, "53: a new crime: its double tick");
        d.sound(5.0, 9);  // the game's crime sound again for the same crime (its target goes 9 -> 4 -> 9)
        d.step(5.1, true, 4, 2, 2, dx, dy);
        d.sound(6.0, 4);
        CHECK(d.step(6.1, true, 9, 1, 1, dx, dy) == CrimeAlerts::kPlaced && !d.buzz(6.1, false) && !d.buzz(7.0, false) &&
                  d.same == 1, "53: the same crime told again: no buzz");
        d.sound(10.0, 9);
        CHECK(d.step(10.1, true, 11, 3, 3, dx, dy) == CrimeAlerts::kPlaced && !d.buzz(10.1, false) && d.quieted >= 1,
              "53: another crime 10 s later: told on the phone, no buzz (%.0f s apart at least)", CrimeAlerts::kBuzzGap);
        d.sound(60.0, 11);
        CHECK(d.step(60.1, true, 12, 4, 4, dx, dy) == CrimeAlerts::kPlaced && d.buzz(60.1, false) && d.buzzed == 2,
              "53: a new crime a minute later: its double tick");
        long ticks = 0;
        CrimeAlerts e;
        for (int i = 0; i < 40; ++i) {  // the crime sound 40 times in 10 minutes, a new target each time
            e.sound(i * 15.0, i);
            e.step(i * 15.0 + 0.2, true, 100 + i, 1, 1, dx, dy);
            for (double t = i * 15.0 + 0.2; t < i * 15.0 + 1.0; t += 0.05) ticks += e.buzz(t, false) ? 1 : 0;
        }
        CHECK(e.buzzed <= 600 / CrimeAlerts::kBuzzGap + 1 && ticks == 2 * e.buzzed, "53: 40 crimes in 10 min: %ld buzzes, at most "
              "one per %.0f s", e.buzzed, CrimeAlerts::kBuzzGap);
        // 1.0.1 (item 53): a crime he reaches or begins: no alert, or it leaves the phone; its buzz dropped
        CrimeAlerts r;
        r.sound(0.0, 1);
        CHECK(r.step(0.3, true, 20, 5, 5, dx, dy) == CrimeAlerts::kPlaced && r.reached(0.3, 20, 25.0f, false) &&
                  !r.buzz(0.3, false) && !r.buzz(1.0, false) && r.buzzed == 0, "53: a crime 25 m away as it starts: no alert, no buzz");
        CrimeAlerts r2;
        r2.sound(0.0, 1);
        r2.step(0.3, true, 21, 5, 5, dx, dy);
        CHECK(!r2.reached(0.3, 21, 300.0f, false) && !r2.reached(5.0, 21, 200.0f, true), "53: 300 m off; a fight 200 m off: not reached");
        CHECK(r2.reached(30.0, 21, 90.0f, true) && !r2.reached(31.0, 21, 10.0f, false), "53: a fight 90 m from it: reached, once");
        CrimeAlerts r3;
        r3.sound(0.0, 1);
        r3.step(0.3, true, 22, 5, 5, dx, dy);
        CHECK(!r3.reached(1.0, 22, 120.0f, false) && r3.reached(60.0, 22, 35.0f, false), "53: he swings to it: reached at 35 m");
        CrimeAlerts r4;
        r4.sound(0.0, CrimeAlerts::kNoTarget);
        r4.step(CrimeAlerts::kWait, true, CrimeAlerts::kNoTarget, 0, 0, dx, dy);
        CHECK(!r4.reached(10.0, 5, 10.0f, false) && r4.reached(60.0, 5, 500.0f, true), "53: no place: a fight soon after = reached");
        CrimeAlerts r5;
        r5.sound(0.0, CrimeAlerts::kNoTarget);
        r5.step(CrimeAlerts::kWait, true, CrimeAlerts::kNoTarget, 0, 0, dx, dy);
        CHECK(!r5.reached(CrimeAlerts::kUnplacedLife + 10.0, 5, 10.0f, true), "53: no place: a fight much later is another");
        CrimeAlerts c2;
        c2.sound(0.0, 3);
        c2.clear();
        CHECK(c2.step(1.0, true, 8, 1, 1, cx2, cy2) == CrimeAlerts::kNothing && !c2.buzz(1.0, false),
              "23: the option off: nothing waits");
        std::printf("phone_test: 1.0.1 (item 23) the Map: the world rect to the city map (corners, square, ways), the slider "
                    "from the whole city (%.3f) to %.0f picture px a map px, the crime's sound alone, its place from the "
                    "target's change, its buzz after fights\n", least, kMapZoomMost);
    }

    std::vector<PhoneVertex> all;
    std::printf("phone_test: %d triangles in a %.1f x %.1f cm phone, its picture %.1f x %.1f cm; in a relaxed raised hand "

                "its glass %.0f degrees off the eyes and %.0f from upright (anywhere before the chest at most %.0f and %.0f): %s\n", build_phone_mesh(s, all),
                s.width * 100, s.length * 100, s.screen_w * 100, s.screen_h * 100, mid_face, mid_up, most_face, most_up,
                g_bad == 0 ? "all cases hold" : "FAILED");
    return g_bad != 0;
}
