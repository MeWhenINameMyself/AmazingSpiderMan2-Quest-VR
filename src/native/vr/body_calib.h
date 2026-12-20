// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.9 (menus F; the owner's item F: body calibration): the player's own size, measured once in the VR
// setup (InGameOptions.java's setup, its Body step) and saved (body_eye, body_span), for his body's IK and the eye height.
//
// The player stands tall, arms straight out to the sides (a T), and holds still. Each frame gives the eyes' height over
// the floor and both wrists (vr/overlay.cpp glove_frame: where his wrists go). A frame counts only in that pose: both
// wrists tracked, about shoulder height (the eyes less 5 to 45 cm), at least 1 m apart, one on each side of the head, the
// head and both wrists still (under 0.2 m/s). Samples that jump from the ones kept (over 4 cm off their median) are left
// out; a run of them, or leaving the pose for over a quarter second, starts the second again. After 1 s of the pose (at
// least 40 samples) the median of each is the answer: the eyes' standing height and the wrists' span.
// Uses (all pure, the PC test tests/body_calib_test.cpp):
//  - the IK (gl/skin_ik.cpp): his arm as long as the player's (calibrated_reach_k: his shoulders are his model's, so the
//    reach from them to the wrists of the T is half the span less half his shoulders' breadth), with a soft extra reach
//    (kSoftReach) for a hand past it; never the world or the eyes' distance scaled.
//  - the eye height (tasm2vr.cpp plan_camera, standing only): the crouch measured from the eyes' calibrated standing
//    height over the floor, not from wherever the head was at the last recentre (eye_height_shift).
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace tvr::calib {

constexpr float kShoulderBelowEyesLeast = 0.05f;  // the wrists of a T: from 5 cm below the eyes
constexpr float kShoulderBelowEyesMost = 0.45f;   // to 45 cm below
constexpr float kSpanLeast = 1.0f;                // wrists at least 1 m apart (a child's T is about that)
constexpr float kSpanMost = 2.3f;
constexpr float kEyeLeast = 0.9f, kEyeMost = 2.2f;  // the eyes over the floor standing (seated players are not measured)
constexpr float kStill = 0.2f;                    // m/s: the head and the wrists held still
constexpr float kJump = 0.04f;                    // m: a sample this far off the kept ones' median is left out
constexpr int kJumpRun = 12;                      // left out so many in a row: the pose changed, start again
constexpr double kNeed = 1.0;                     // s of the pose
constexpr int kNeedSamples = 40;
constexpr double kGrace = 0.25;                   // s out of the pose before the second starts again
constexpr float kSoftReach = 1.07f;               // a hand past the calibrated arm: the arm 7% longer at most
constexpr float kReachLeast = 1.0f, kReachMost = 1.75f;  // the calibrated arm against his (44 cm): 44 to 77 cm

struct V3 {
    float x = 0, y = 0, z = 0;
};

inline float dist(const V3& a, const V3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

inline float median(std::vector<float> v) {
    if (v.empty()) return 0.0f;
    const size_t n = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<long>(n), v.end());
    const float hi = v[n];
    if (v.size() % 2 == 1) return hi;
    const float lo = *std::max_element(v.begin(), v.begin() + static_cast<long>(n));
    return 0.5f * (lo + hi);
}

enum State { kWaiting = 0, kMeasuring = 1, kDone = 2 };

// One frame in the pose? (head: the eyes' middle in the room; right: the head's level right; eye: over the floor, < 0
// the floor unknown: then the height is not checked and none is measured, only the span)
inline bool in_pose(const V3& head, const V3& right, const V3& lw, const V3& rw, const char** why = nullptr) {
    const auto say = [&](const char* w) {
        if (why != nullptr) *why = w;
        return false;
    };
    for (const V3* w : {&lw, &rw}) {
        const float below = head.y - w->y;
        if (!(below >= kShoulderBelowEyesLeast && below <= kShoulderBelowEyesMost)) return say("hands not at shoulder height");
    }
    const float span = dist(lw, rw);
    if (!(span >= kSpanLeast && span <= kSpanMost)) return say("arms not out wide");
    const float sl = (lw.x - head.x) * right.x + (lw.z - head.z) * right.z;
    const float sr = (rw.x - head.x) * right.x + (rw.z - head.z) * right.z;
    if (!(sl < -0.3f && sr > 0.3f)) return say("one hand on each side");
    if (why != nullptr) *why = "";
    return true;
}

class Calibrator {
public:
    void reset() {
        m_state = kWaiting;
        m_eyes.clear();
        m_spans.clear();
        m_time = 0;
        m_out = 0;
        m_jumps = m_rejected = 0;
        m_have_last = false;
        m_eye = m_span = 0;
        m_why = "stand tall, arms straight out";
    }

    // A frame: dt seconds since the last; tracked = the head and both hands tracked. Returns the state.
    State feed(double dt, bool tracked, const V3& head, const V3& right, float eye_above_floor, const V3& lw, const V3& rw) {
        if (m_state == kDone) return m_state;
        if (!(dt > 0 && dt < 0.5)) dt = 0;
        bool ok = tracked;
        const char* why = tracked ? "" : "a hand or the head not tracked";
        if (ok) ok = in_pose(head, right, lw, rw, &why);
        if (ok && m_have_last && dt > 0) {
            const float most = kStill * static_cast<float>(dt);
            if (dist(head, m_last_head) > most || dist(lw, m_last_l) > most * 1.5f || dist(rw, m_last_r) > most * 1.5f) {
                ok = false;
                why = "hold still";
            }
        }
        if (ok && eye_above_floor >= 0 && !(eye_above_floor >= kEyeLeast && eye_above_floor <= kEyeMost)) {
            ok = false;
            why = "stand up tall";
        }
        m_have_last = tracked;
        m_last_head = head;
        m_last_l = lw;
        m_last_r = rw;
        if (!ok) {
            m_out += dt;
            m_why = why;
            if (m_out > kGrace) start_again();
            return m_state;
        }
        m_out = 0;
        m_why = "";
        const float span = dist(lw, rw);
        if (m_spans.size() >= 5) {
            const bool jump = std::fabs(span - median(m_spans)) > kJump ||
                              (eye_above_floor >= 0 && !m_eyes.empty() && std::fabs(eye_above_floor - median(m_eyes)) > kJump);
            if (jump) {
                m_rejected++;
                if (++m_jumps >= kJumpRun) start_again();
                return m_state;
            }
        }
        m_jumps = 0;
        m_state = kMeasuring;
        m_spans.push_back(span);
        if (eye_above_floor >= 0) m_eyes.push_back(eye_above_floor);
        m_time += dt;
        if (m_time >= kNeed && static_cast<int>(m_spans.size()) >= kNeedSamples) {
            m_span = median(m_spans);
            // (the eyes only if most frames knew the floor)
            m_eye = m_eyes.size() * 2 >= m_spans.size() ? median(m_eyes) : 0.0f;
            m_state = kDone;
        }
        return m_state;
    }

    State state() const { return m_state; }
    float progress() const {
        if (m_state == kDone) return 1.0f;
        const float t = static_cast<float>(m_time / kNeed);
        const float n = static_cast<float>(m_spans.size()) / kNeedSamples;
        return std::clamp(std::min(t, n), 0.0f, 1.0f);
    }
    float eye() const { return m_eye; }    // the eyes over the floor standing (m; 0: unknown)
    float span() const { return m_span; }  // wrist to wrist, arms out (m)
    int rejected() const { return m_rejected; }
    const char* why() const { return m_why; }

private:
    void start_again() {
        m_state = kWaiting;
        m_eyes.clear();
        m_spans.clear();
        m_time = 0;
        m_jumps = 0;
    }

    State m_state = kWaiting;
    std::vector<float> m_eyes, m_spans;
    double m_time = 0, m_out = 0;
    int m_jumps = 0, m_rejected = 0;
    bool m_have_last = false;
    V3 m_last_head, m_last_l, m_last_r;
    float m_eye = 0, m_span = 0;
    const char* m_why = "stand tall, arms straight out";
};

// His arm's stretch for the player's calibrated span (gl/skin_ik.cpp): the wrists of the T at the arm's full reach
// (kStraight of it, the elbow never locked) from his own shoulders. span_m: wrist to wrist (m); scale: world units in a
// metre; half_shoulders: half his shoulders' breadth, game_reach: his shoulder to wrist (world units). 0: not calibrated.
inline float calibrated_reach_k(float span_m, float scale, float half_shoulders, float game_reach, float straight) {
    if (!(span_m > 0 && scale > 0 && game_reach > 1e-3f && straight > 0.5f) || !std::isfinite(half_shoulders)) return 0.0f;
    const float k = (0.5f * span_m * scale - half_shoulders) / (straight * game_reach);
    if (!std::isfinite(k)) return 0.0f;
    return std::clamp(k, kReachLeast, kReachMost);
}

// The eyes' height for the view standing (tasm2vr.cpp plan_camera): how far the eyes at the recentre were from the
// calibrated standing height (m: added to the crouch measured from the recentre). anchor_above_floor < 0 (no floor) or
// no calibration: 0. Held within 0.6 m (a floor wrong by more is not believed).
inline float eye_height_shift(float anchor_above_floor, float calibrated_eye) {
    if (!(anchor_above_floor >= 0 && calibrated_eye >= kEyeLeast && calibrated_eye <= kEyeMost)) return 0.0f;
    return std::clamp(anchor_above_floor - calibrated_eye, -0.6f, 0.6f);
}

}  // namespace tvr::calib
