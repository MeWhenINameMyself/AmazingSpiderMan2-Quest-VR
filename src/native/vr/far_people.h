// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 19; the owner: "npcs render fine when close to them, just from afar the frame rate seems to
// drop for them"): the "Far people" option (key far_people), how often the game steps the animation of people away from
// the camera. The pure part, tested on the PC by tests/far_people_test.cpp (tools/test_far_people.py); the game's side
// is game_options.cpp (the values handed to the game as it starts, far_people_step: written live after each step).
//
// What the game does (PROVEN, Ghidra on libtasm2arm32.so, file addresses; work75/motion/report.md, piece 1):
// - each person's animation player is wrapped in a controller (0x290d94, vtable 0x12f3f2c) whose skipper is made by
//   0x1df1b4: once (guard 0x134f7fc) it reads Anim_FrameSkip_InSight (default 8) into the int at 0x133c128,
//   Anim_FrameSkip_OutSight (16) into the int at 0x133c12c and Anim_FrameSkip_Distance (5000; the game's file 4000)
//   into the float (cm) at 0x133c124;
// - the skipper's update 0x1dcb40 (vtable 0x12f4b80 slot 2, from the controller 0x1d1d3c each game step) counts down;
//   when the count runs out (or the person entered or left the camera's view) the animation steps with the time summed
//   since, and the count becomes (int)(min(d^2 / Distance^2, 1) * N), N = InSight while in view, OutSight while not. It
//   reads the statics at every re-step (0x1dcc5c / 0x1dccac): a value written there applies at once.
// So a person in view steps every (int)(min(d^2 / D^2, 1) * InSight) + 1 game frames. 1.0.0 (Crowds Light, the default,
// game_options.cpp) wrote the game's lowest phone profile's 10 / 2000: past 6.3 m every 2nd frame, 14 m every 6th, 20 m
// on every 11th (3.3 a second at the game's 36 Hz): far people at a low frame rate, near ones fine.
// The cost (log (21), 34744 samples of the game's code in street play): the animation module (0x1c0000-0x1e0000: the
// skipper, the controller) 3 samples; people are few (Light: a pool of 8, all within the 70 m they are kept to), so
// Smooth steps at most a few more people a frame. Its 10 s line splits the game's step time by mode (an A/B on the
// headset), and the option is live in the headset's menu.
#pragma once

#include <cmath>
#include <cstdint>

namespace tvr {

enum FarPeople { kFarThinned = 0, kFarGameOwn = 1, kFarSmooth = 2 };

struct FarPeopleValues {
    std::int32_t in_sight;  // Anim_FrameSkip_InSight
    float distance_cm;      // Anim_FrameSkip_Distance (the game's centimetres)
};

// The option's values (OutSight, for people out of view, is never changed: the game's own 16)
// - Thinned: 1.0.0's (Crowds Light): every frame to 6.3 m, every 11th from 20 m
// - The game's own: its file's base: every frame to 14 m, every 3rd at 20 m, every 9th from 40 m
// - Smooth: every frame to 80 m (past the 70 m the game keeps people to), every 2nd beyond (Max render distance only)
inline FarPeopleValues far_people_values(int mode) {
    switch (mode) {
        case kFarThinned: return {10, 2000.0f};
        case kFarGameOwn: return {8, 4000.0f};
        default: return {1, 8000.0f};
    }
}

inline const char* far_people_name(int mode) {
    switch (mode) {
        case kFarThinned: return "Thinned (1.0.0)";
        case kFarGameOwn: return "the game's own";
        default: return "Smooth";
    }
}

// The skipper's count after a step for a person in view `d_cm` away (0x1dcb40's own sum): the person steps every
// count + 1 game frames
inline int far_people_count(std::int32_t n, float distance_cm, float d_cm) {
    if (!(distance_cm > 0) || n <= 0) return 0;
    float r = (d_cm * d_cm) / (distance_cm * distance_cm);
    if (!(r < 1.0f)) r = 1.0f;
    return static_cast<int>(r * static_cast<float>(n));
}
inline int far_people_every(const FarPeopleValues& v, float d_m) {
    return far_people_count(v.in_sight, v.distance_cm, d_m * 100.0f) + 1;
}
// How far (m) a person in view still steps every frame
inline float far_people_full_rate_m(const FarPeopleValues& v) {
    if (v.in_sight <= 1) return v.distance_cm / 100.0f;
    return v.distance_cm / 100.0f / std::sqrt(static_cast<float>(v.in_sight));
}

// Where the game holds them (FILE addresses: the guest's are + kGameLoadBias)
namespace fpeople {
constexpr std::uint32_t kGuard = 0x134f7fc;     // the reader's once-guard (0x1df1b4): bit 0 set once it has read them
constexpr std::uint32_t kInSight = 0x133c128;   // int
constexpr std::uint32_t kOutSight = 0x133c12c;  // int (read for the log only, never written)
constexpr std::uint32_t kDistance = 0x133c124;  // float, cm
}  // namespace fpeople

// What a value must look like to be the game's animation thinning (anything else: not this game's build, left alone)
inline bool far_people_sane(std::int32_t in_sight, std::int32_t out_sight, float distance_cm) {
    return in_sight >= 0 && in_sight <= 64 && out_sight >= 0 && out_sight <= 64 && std::isfinite(distance_cm) &&
           distance_cm >= 100.0f && distance_cm <= 100000.0f;
}

struct FarPeopleState {
    bool read = false;        // the game's reader has run and its values were read this step
    bool sane = true;         // they look like the game's (false: left alone)
    std::int32_t in_sight = 0, out_sight = 0;  // as the game holds them (after this step's writes)
    float distance_cm = 0;
    long writes = 0;
};

// One step (game_options.cpp far_people_step: each step of the game, after it, inside EngineGuard). `mem`:
// read(addr, out, n) -> bool (false where unmapped), write(addr, src, n) (only ever where read just read). Before the
// game's reader has run nothing is written (it reads the values game_options.cpp hands it as the game starts, from the
// same option); after, the option's values are written whenever the game's differ (a change in the headset: at once).
template <class Mem>
void far_people_apply(Mem& mem, FarPeopleState& s, std::uint32_t bias, int mode) {
    std::uint8_t guard = 0;
    std::int32_t in = 0, out = 0;
    float dist = 0;
    s.read = false;
    if (!mem.read(fpeople::kGuard + bias, &guard, 1) || (guard & 1u) == 0) return;
    if (!mem.read(fpeople::kInSight + bias, &in, 4) || !mem.read(fpeople::kOutSight + bias, &out, 4) ||
        !mem.read(fpeople::kDistance + bias, &dist, 4)) {
        return;
    }
    s.read = true;
    s.sane = far_people_sane(in, out, dist);
    if (s.sane) {
        const FarPeopleValues want = far_people_values(mode);
        if (in != want.in_sight) {
            mem.write(fpeople::kInSight + bias, &want.in_sight, 4);
            in = want.in_sight;
            s.writes++;
        }
        if (dist != want.distance_cm) {
            mem.write(fpeople::kDistance + bias, &want.distance_cm, 4);
            dist = want.distance_cm;
            s.writes++;
        }
    }
    s.in_sight = in;
    s.out_sight = out;
    s.distance_cm = dist;
}

}  // namespace tvr
