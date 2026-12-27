// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 49, 50; the owner: "make quest 2 and 3 as clear and crisp as possible, while maintaining
// good performance"; a Quest 2 tester: "distant objects appear excessively blurry"). What "Auto (by headset)" is on each
// Quest (Options.java autoByHeadset is the same table: tools/test_clarity.py holds them equal), and dynamic foveation's
// step. Pure: tests/clarity_test.cpp.
//
// The evidence (work75/readings/pass82.md, heli/report.md 49):
// - Quest 3 / 3S (Adreno 740): measured. 120% is ~1 eye-buffer dot per panel dot (panel 2064x2208, 120% = 2016x2112),
//   ~20.8 ms of GPU per game frame typical (SpaceWarp budget 27.8): kept. A mip bias of -0.25 (a quarter step sharper
//   textures at a distance, ~0 ms; 4x anisotropy against the slant's shimmer). 1.0.1 (item 54; the owner: "quest 3/3s
//   image quality/picture can be much clearer"; work75/readings/clarity54.md R1): dynamic foveation at most Medium (2), not
//   High: 1.0.0 sat at Low to Medium in play, the 1.0.1 rule would take it to High in 12-16% of the windows (its blurry
//   edges in busy moments) for 1-2 ms at most (logs (12)(1), (30): L1 21.3, L2 18.3, L3 19.8 ms; the 3S: nothing): High
//   stays a player's choice.
// - Quest 2 / Pro (Adreno 650): RedMemories' runtime gives the game its lighter profile (-1: the 3D scene at 75%, no 4x
//   anti-aliasing, no bloom/god rays: THE blur); Auto gives it the Quest 3's (game_profile Sharp: the launcher writes
//   _userpreferedprofile.dat = 1) paired with Resolution 100% (the size the headset asks for, Meta's own choice for its
//   panel: the scene ~1.1x sharper than 1.0.0's 75% of 120%, with 4x anti-aliasing, at 54% of the Quest 3's dots per eye,
//   est. 25-31 ms GPU on a chip about half as fast, inside the Quest 2's longer processor frame, pass82 A12), foveation
//   Medium at most (dynamic: up only while the graphics chip is late), a mip bias of -0.5 (the eye buffer is 0.79 of the
//   panel: textures one third of a step sharper than the buffer alone picks, ~0 ms).
// - Any other headset (the first Quest, unknown): 1.0.0's values, the game's own profile.
#pragma once

#include <algorithm>
#include <cstring>

#include "vr/headset_model.h"

namespace tvr {

struct ClarityAuto {
    const char* headset;  // headset_name()
    int resolution;       // per cent of the size the headset asks for
    int foveation;        // the most (dynamic) foveation goes to, 0 off .. 4 highest
    float lod_bias;       // textures' mip level bias: negative = sharper far away; 0 = the game's own
    bool sharp_profile;   // the game's sharp graphics profile (the Quest 3's) written for this headset
    // 1.0.1 (item 54, clarity54 R3): Texture sharpness (anisotropic filtering, x): 8 on a Quest 3 / 3S (streets, roofs and
    // walls at a slant stay sharp further; est. 0.2-0.5 ms of its GPU: the "1.0.1 picture cost" lines show it), 4 elsewhere
    int anisotropy;
    // 1.0.1 (item 54, clarity54 R4): Headset smoothing (the compositor's super-sampling: 0 off, 1 normal, 2 quality): a 3S's
    // eye picture (2016 x 2112) is 1.10x its panel (1832 x 1920): the compositor must minify, quality; a Quest 3's is 0.98x
    // its panel: normal, for the edges; others 0 (1.0.0's)
    int super_sampling;
    // 1.0.1 (item 54, clarity54 R6): dynamic foveation may go off (whole density to the lenses' edges) while the GPU has
    // room (menus, rooms, cutscenes): On on a Quest 3 / 3S, Off elsewhere (their chips have little room)
    bool fov_room;
};

inline ClarityAuto clarity_auto(const char* device, const char* model) {
    const char* n = headset_name(device, model);
    if (lighter_by_runtime(device, model)) return {n, 100, 2, -0.5f, true, 4, 0, false};  // Quest 2, Quest Pro
    if (std::strcmp(n, "Quest 3S") == 0) return {n, 120, 2, -0.25f, false, 8, 2, true};
    if (std::strcmp(n, "Quest 3") == 0) return {n, 120, 2, -0.25f, false, 8, 1, true};
    return {n, 120, 3, 0.0f, false, 4, 0, false};  // the first Quest, unknown: 1.0.0's
}

// game_profile: 2 Auto (by headset), 1 Sharp, 0 the game's own. What the launcher writes to _userpreferedprofile.dat
// before the game starts: "1" or nothing (GameProfile.java; Options.profileFile is the same rule).
inline bool profile_file_written(const char* device, const char* model, int game_profile) {
    if (game_profile == 1) return true;
    if (game_profile == 0) return false;
    return clarity_auto(device, model).sharp_profile;
}

// ---- Dynamic foveation, one 0.5 s step (tasm2vr.cpp update_foveation). 1.0.0's step raised the level only when
// frames were missed while the frame's CPU work (game step + both eyes, 21-30 ms in play) was within 0.9 of ONE display
// period (12.5 ms): under SpaceWarp (two periods a game frame) that is never, so in play the level went down to Low and
// never came back up (pass82 A4: "3 -> 2 -> 1" in the first 6 s of every log, then Low through 80-230 dropped
// displays/10 s). Now: the graphics chip's own time a game frame (the headset's counter, [vr-perf]'s "GPU") against the
// frame's real budget (the display period x the frame's periods: 27.8 ms at 72 Hz with SpaceWarp):
// - late: the GPU over 80% of the budget while displays are missed, or over 95% at all: one level up (never past the
//   option's, `most`);
// - calm: the GPU under 69% of the budget (the misses are the processor's: foveation cannot help them, and one level lower
//   it is still within 80%), or no display missed with the GPU within 80%: after 3 s of calm one level down (never under Low);
// - in between: held.
// Without the counter (a runtime without XR_META_performance_metrics) the CPU rule, against the same real budget.
// 1.0.1 (item 107, another port's rule measured on a Quest 3: a clearer step only if the graphics chip would still have room
// after it): his play's misses are the processor's, and with the chip at 65 to 80% of the frame a level once gone up was HELD:
// soft edges that helped nothing. Now down too up to 69% (11 of the 60 play windows of log 25, 1 or 2 of logs 21, 22, 31), when
// the chip, one level lower, stays inside the late mark: one level costs it 1.16 times (his logs: 21.3 ms at Low, 18.3 at
// Medium), so under 69% (19.2 of 27.8 ms). And a reading over 4 budgets is a load's hitch, not a frame: none (fov_reading).
constexpr double kFovGpuLate = 0.80, kFovGpuOver = 0.95, kFovGpuRoom = 0.65, kFovCpuLate = 0.90, kFovCalmSeconds = 3.0;
constexpr double kFovStepCost = 1.16, kFovReadingMost = 4.0;

inline bool fov_reading(double gpu_ms, double budget_ms) { return gpu_ms > 0.0 && gpu_ms < budget_ms * kFovReadingMost; }

struct FovStep {
    int level;            // the level from now
    bool late, calm;      // what the step saw
    double budget_ms;     // the frame's budget
};

// level: now; most: the option's (>= 1); calm_since: when the last not-calm step was (updated); gpu_ms: the graphics
// chip's mean ms a game frame over the window (<= 0: no counter); cpu_s: the last frame's work; period_s: one display
// period; periods: the frame's display periods (2 with SpaceWarp).
inline FovStep fov_step(int level, int most, double now, double& calm_since, long missed, double gpu_ms, double cpu_s,
                        double period_s, int periods) {
    FovStep r{};
    r.budget_ms = period_s * 1000.0 * std::max(1, periods);
    if (gpu_ms > 0.0) {
        r.late = (gpu_ms > r.budget_ms * kFovGpuLate && missed > 0) || gpu_ms > r.budget_ms * kFovGpuOver;
        r.calm = !r.late && (gpu_ms * kFovStepCost < r.budget_ms * kFovGpuLate || missed == 0);
    } else {
        r.late = missed > 0 && !(cpu_s * 1000.0 > r.budget_ms * kFovCpuLate);
        r.calm = missed == 0;
    }
    most = std::max(1, most);
    if (r.late) {
        if (level < most) level++;
        calm_since = now;
    } else if (!r.calm) {
        calm_since = now;
    } else if (now - calm_since >= kFovCalmSeconds) {
        if (level > 1) level--;
        calm_since = now;
    }
    r.level = std::clamp(level, 1, most);
    return r;
}

// 1.0.1 (item 54, option fov_room "Foveation off when there is room"; clarity54 R6): the same step, and with `room` the
// level may go from Low to off (0: every dot whole to the lenses' edges) only with the headset's GPU counter and the GPU
// under 65% of the budget for 3 s in a row (`room_since`: when it last was not); back to Low the moment the GPU is late,
// as every step up. `room` false: exactly fov_step.
inline FovStep fov_step_room(int level, int most, double now, double& calm_since, double& room_since, bool room, long missed,
                             double gpu_ms, double cpu_s, double period_s, int periods) {
    const bool was_off = room && level == 0;
    FovStep r = fov_step(was_off ? 1 : level, most, now, calm_since, missed, gpu_ms, cpu_s, period_s, periods);
    const bool roomy = gpu_ms > 0.0 && !r.late && gpu_ms < r.budget_ms * kFovGpuRoom;
    if (!room || !roomy) room_since = now;
    if (!room) return r;
    if (was_off) {
        r.level = r.late ? 1 : 0;  // off stays off until the GPU is late (then Low)
        if (r.late) room_since = now;
    } else if (r.level == 1 && level == 1 && now - room_since >= kFovCalmSeconds) {
        r.level = 0;
        room_since = now;
    }
    return r;
}

}  // namespace tvr
