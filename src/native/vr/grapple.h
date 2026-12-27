// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 104; the owner: "give batman a grappling hook that automatically appears in his hand when he clicks trigger
// to swing, with the grapple hook shooting from the gun properly, working similar to the webs but with more of an actual grapple pull to
// them when you web zip with both triggers"): the gun, its hook and its cable, of a character whose line is one (characters.txt
// `line = grapple`). What holds and how he swings on it is the web's (web_swing.h, swing_physics.h): this is what is SEEN of it: the gun
// comes up out of his palm as the trigger goes down, the hook leaves its muzzle with its claws opening, bites where the line holds, and
// runs back into the muzzle as he lets go; 0.4 s later the gun is gone. Pure: tests/grapple_test.cpp; the frame: vr/grapple_play.inl;
// how it looks: vr/grapple_model.h.
#include <algorithm>
#include <cmath>

#include "vr/web_strand.h"
#include "xr/rig.h"

namespace tvr::grapple {

using quest::Pose;
using quest::Vec3;

constexpr float kComes = 0.08f;       // s: out of the palm
constexpr float kGoes = 0.16f;        // s: back into it
constexpr float kStays = 0.40f;       // s it stays after the line is let go of
constexpr float kWants = 0.20f;       // the trigger from here on means a shot: the gun comes
constexpr float kHomeFast = 150.0f;   // m/s the hook runs back ...
constexpr float kHomeLeast = 0.10f, kHomeMost = 0.45f;  // ... s, at least and at most
constexpr float kOpens = 0.07f;       // s the claws take to spread in flight
constexpr float kFolded = 0.0f, kSpread = 1.0f, kGripped = 0.70f;  // the claws: in the muzzle, flying, dug in
constexpr float kDrum = 0.021f;       // m: the reel's radius (it turns as the cable runs)
constexpr float kHookLong = 0.062f;   // m from the cable's eye to the claws' root
constexpr float kCableHalf = 0.0021f; // m: half the cable's width (a web's: 0.0055)
constexpr unsigned kCableRgb = 0x565b63;
constexpr float kCableSheen = 0.55f;

enum Line : int { kNoLine = 0, kFlies = 1, kBites = 2 };

struct In {
    double now = 0;
    float dt = 0.011f;
    bool may = false;      // that hand can hold it (no phone, nobody, no mask, no menu)
    bool wants = false;    // its trigger is on its way to a shot
    int line = kNoLine;
    Vec3 tip;              // the line's end now (the room): where the hook is
    Vec3 muzzle;           // this frame's
    float slack = 0;       // m the held line hangs (swing_physics.h: how far from taut)
};
struct Told {
    bool out = false, shot = false, bit = false, let_go = false, missed = false, home = false, away = false;
};

inline float smooth(float k) {
    k = std::clamp(k, 0.0f, 1.0f);
    return k * k * (3 - 2 * k);
}

struct Gun {
    float out = 0;          // 0 away .. 1 in his hand
    int line = kNoLine;
    double since = -10;     // out since ...
    double shot_at = -10, bit_at = -10, free_at = -10, home_at = -10;
    float back = -1;        // 0 .. 1: the hook's way home; below 0: not on it
    float back_for = 0.2f;
    Vec3 tip;               // where the hook is, or (on its way home) was let go of: the glue carries it with the world
    float claws = 0;
    float drum = 0;         // rad
    float cable = 0;        // m of it out now
    bool held = false;      // this line did bite

    bool here() const { return out > 0.001f; }
    bool flown() const { return line != kNoLine || back >= 0; }  // the hook is not in its muzzle

    Told step(const In& in) {
        Told t;
        const float dt = std::clamp(in.dt, 0.0f, 0.05f);
        const int was = line;
        const float cable_was = cable;
        line = in.may ? in.line : kNoLine;
        if (!in.may) back = -1;
        if (line != kNoLine) tip = in.tip;
        if (line != kNoLine && was == kNoLine) t.shot = true, shot_at = in.now, back = -1, held = false;
        if (line == kBites && was != kBites) t.bit = true, bit_at = in.now, held = true;
        if (line == kNoLine && was != kNoLine) {
            t.let_go = true, t.missed = !held, free_at = in.now;
            if (in.may) back = 0, back_for = std::clamp(quest::length(tip - in.muzzle) / kHomeFast, kHomeLeast, kHomeMost);
        }
        if (back >= 0) {
            back += dt / back_for;
            if (back >= 1) back = -1, t.home = true, home_at = in.now;
        }
        const bool want = in.may && (flown() || in.wants || in.now - std::max(free_at, home_at) < kStays);
        const bool had = here();
        out = std::clamp(out + (want ? dt / kComes : -dt / kGoes), 0.0f, 1.0f);
        if (t.shot) out = 1;  // (a shot is never seen without its gun)
        if (!had && here()) t.out = true, since = in.now;
        if (had && !here()) t.away = true;
        // ---- the claws and the reel
        const float to = line == kFlies ? kSpread : line == kBites ? kGripped : kFolded;
        claws += std::clamp(to - claws, -dt / (kOpens * 1.6f), dt / kOpens);
        cable = flown() ? quest::length(hook(in.muzzle) - in.muzzle) : 0.0f;
        drum = std::fmod(drum + std::clamp(cable - cable_was, -6.0f, 6.0f) / kDrum * 0.35f, 6.2831853f);
        return t;
    }
    // Where the hook is now.
    Vec3 hook(const Vec3& muzzle) const {
        if (line != kNoLine) return tip;
        if (back < 0) return muzzle;
        const float k = 1 - back;  // (fast at first: the motor has it, it snaps in at the end)
        return muzzle + (tip - muzzle) * (k * (0.6f + 0.4f * k));
    }
    // Far off it is shown bigger, to be seen at all (the web's splat is too): 1 within 5 m, up to 2.8.
    static float size(float metres) { return 1.0f + 1.8f * smooth((metres - 5.0f) / 35.0f); }
};

// A mission's step lends him a web (no_webs.h Lent), and the game shoots one: what is seen of it is his hook, out at it along his hand's aim and
// home at once. Not while a cable of his own is out (then the game's sound was that one's).
struct Snap {
    static constexpr double kWait = 0.06, kOut = 0.16;  // s: for his own cable to show itself; the hook's way out
    static constexpr float kFar = 14.0f;                // m
    double asked = -10, at = -10;
    Vec3 way{0, 0, -1};
    void ask(double now) {
        if (now - at > 2.5 * kOut) asked = now;
    }
    // m the hook is out; below 0: no such shot now
    float step(double now, bool may, bool own_line, const Vec3& aim) {
        if (!may || own_line) return asked = at = -10, -1.0f;
        if (asked >= 0 && now - asked >= kWait) at = now, asked = -10, way = aim;
        return at >= 0 && now - at < kOut ? kFar * static_cast<float>((now - at) / kOut) : -1.0f;
    }
};

// (seen in his own glove, work75/batman108/hand_gun.png: with its grip at the palm's middle the fingers closed before it, not on it)
constexpr float kAhead = 0.019f;
// The gun as it is in the hand: `out` swings it up from under the palm, a shot kicks it.
inline Pose in_hand(const Pose& grip, const Pose& aim, float out, double since_shot) {
    const float k = smooth(out), kick = since_shot >= 0 && since_shot < 0.16 ? static_cast<float>(std::sin(3.14159265 * since_shot / 0.16)) * (since_shot < 0.05 ? 1.0f : 0.8f) : 0.0f;
    const float pitch = -1.45f * (1 - k) + 0.10f * kick;  // (rad: from pointing down behind the fingers)
    Pose p;
    p.orientation = aim.orientation * quest::Quat{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)};
    p.position = grip.position + quest::rotate(aim.orientation, Vec3{0, -0.035f * (1 - k), 0.030f * (1 - k) + 0.010f * kick - kAhead * k});
    return p;
}
inline float in_hand_size(float out) { return 0.35f + 0.65f * smooth(out); }

// The hook's own way: its cable's line, turning as it flies.
inline Pose hook_pose(const Vec3& at, const Vec3& way, const Pose& gun, bool in_muzzle, float roll) {
    if (in_muzzle) return Pose{at, gun.orientation};
    const float l = quest::length(way);
    if (!(l > 1e-4f)) return Pose{at, gun.orientation};
    const Vec3 z = way * (-1.0f / l);
    Vec3 x = std::fabs(z.y) < 0.95f ? Vec3{z.z, 0, -z.x} : Vec3{0, -z.z, z.y};
    x = x * (1.0f / quest::length(x));
    const Vec3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
    const Vec3 xr = x * std::cos(roll) + y * std::sin(roll), yr = y * std::cos(roll) - x * std::sin(roll);
    // (three axes as a turn)
    const float t = xr.x + yr.y + z.z;
    quest::Quat q;
    if (t > 0) {
        const float s = std::sqrt(t + 1) * 2;
        q = quest::Quat{(yr.z - z.y) / s, (z.x - xr.z) / s, (xr.y - yr.x) / s, s / 4};
    } else if (xr.x > yr.y && xr.x > z.z) {
        const float s = std::sqrt(1 + xr.x - yr.y - z.z) * 2;
        q = quest::Quat{s / 4, (yr.x + xr.y) / s, (z.x + xr.z) / s, (yr.z - z.y) / s};
    } else if (yr.y > z.z) {
        const float s = std::sqrt(1 + yr.y - xr.x - z.z) * 2;
        q = quest::Quat{(yr.x + xr.y) / s, s / 4, (z.y + yr.z) / s, (z.x - xr.z) / s};
    } else {
        const float s = std::sqrt(1 + z.z - xr.x - yr.y) * 2;
        q = quest::Quat{(z.x + xr.z) / s, (z.y + yr.z) / s, s / 4, (xr.y - yr.x) / s};
    }
    return Pose{at, q};
}

// The cable: from the muzzle to the hook's eye; it hangs a little as it pays out, goes taut as the hook bites (one short shudder), runs
// in loose on its way home. No twirl, no splat: those are a web's.
inline WebStrand cable(const Gun& g, const Vec3& muzzle, const Vec3& eye, float loose, double now) {
    WebStrand s;
    if (!g.flown() || !g.here()) return s;
    s.from = muzzle, s.to = eye;
    const float len = quest::length(eye - muzzle);
    s.on = std::isfinite(len) && len > 0.05f;
    s.half = kCableHalf;
    const float sag = std::min(0.028f * len, 0.8f);
    if (g.line == kFlies) {
        s.slack = sag;
    } else if (g.line == kBites) {
        const float k = static_cast<float>(now - g.bit_at);
        s.slack = sag * std::exp(-k / 0.045f) + std::clamp(std::isfinite(loose) ? loose : 0.0f, 0.0f, 3.0f) * 0.45f;
        if (k >= 0 && k < 0.22f) {
            s.ripple = std::min(0.004f * len, 0.05f) * (1 - k / 0.22f), s.ripple_waves = 4, s.ripple_phase = -55.0f * k;
        }
    } else {
        s.slack = sag * 1.4f;
        s.ripple = std::min(0.010f * len, 0.16f) * std::max(0.0f, g.back) * 2.0f, s.ripple_waves = 2.2f, s.ripple_phase = static_cast<float>(now - g.free_at) * 26.0f;
    }
    return s;
}

}  // namespace tvr::grapple
