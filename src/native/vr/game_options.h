// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the game's own graphics profile values (GameOptions_Android.json: shadows, draw distances, crowds,
// effects) set from the port's Performance options, handed to the game as it reads them.
//
// The game reads each value through GameOptions::GetBool / GetInt / GetFloat(key, default) (0x61a08c / 94 / 9c), which
// RedMemories' runtime already hooks (its MSAA, RTA_ScaleRatio, Culler_MultiThreaded): those addresses are theirs and
// are never hooked again. Each getter ends in the selected profile's own lookup, a tail branch the port hooks instead:
//   bool 0x634a24, int 0x633c38, float 0x634330 (r0 the profile, r1 const std::string& key, r2 the default; a float
//   comes and goes as its bits in r2 / r0: the game is softfp)
// so the runtime's answers come first and the port's only for the keys below. Read as the game starts (its options are
// set up then): changed in the headset, they apply at the next start.
#pragma once

#include "core/host.h"

namespace tvr {

bool option_bool_hook(Cpu& cpu);
bool option_int_hook(Cpu& cpu);
bool option_float_hook(Cpu& cpu);

// 0.6.5 the max render distance (option max_distance; render_distance.h), applied LIVE: once after every step of the
// game, on its thread inside EngineGuard (tasm2vr.cpp game_step). While on: the people's and the cars' spawn and kill
// radii twice the game's, Culler_ClipDistance half as far again where first person does not draw (`first_person`: the
// step's camera was the eyes', whose far reach CamPlan::far_reach gives); off: every value back to the game's own. Its
// 10 s log line: the values in force, people and cars and the farthest of each, the step's time with it on and off.
void render_distance_step(double now, bool first_person, double step_ms);
// 1.0.1 (item 79, a car struck): the traffic's car whose middle is nearest to `at` (world), within `within` m; its middle. False: none,
// or not in the city. Reads only.
bool traffic_car_near(const float at[3], float within, float middle[3]);

// 1.0.1 (item 19) the Far people option (far_people; far_people.h), LIVE: once after every step of the game, on its
// thread inside EngineGuard, after render_distance_step. Once the game has read its animation thinning, the option's
// values are written whenever the game's differ; its 10 s line: the values in force and the step's time by mode.
void far_people_step(double now, double step_ms);

}  // namespace tvr
