// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.5 Climbing with the hands and wall runs, in the game (climb_physics.h has the rules; tests/climb_test.cpp).
// The lead (tasm2vr.cpp) decides each frame which hand holds the world where (latch_step: the hand touch says it is on a
// surface, its grip pressed afresh there) and asks it here; the game's thread moves him at each step:
//   - in the air (a jump, a fall, the end of a swing), by his movement component (as swing_drive.cpp does: his speed and
//     no weight while a hand holds), drawn to the wall until he touches it, and then, as the game asks itself whether he
//     may go onto a wall (0x28e090), its answer is yes (with the game's own conditions on the wall itself);
//   - on a wall (the game's own OnWall state 26, its wall walk and run), by WRAPPING its update 0x2ce3d0: the game's own
//     runs first, told that he goes the way he climbs or runs (his animation, his hold on the wall, its corners and the
//     top: ITS clamber, ClimbToRoof), then his speed along the wall is the hands' or the run's;
//   - on his feet, a hold drawn down asks for a jump (the lead presses R2 for a moment; then the air's rule); 1.0.1 (item
//     55 a, ClimbAsk.feet_direct): a hold on a wall lifts him straight off his feet instead, as in the air (FeetLift).
// A swing or a flight that meets a wall is a wall run (the game's OnWall, his speed kept along the wall, slowing).
// Off the wall (a throw, a jump, a web pulled): the game's own way off it with the jump held (+0x444 = 0), and
// swing_drive.h gives him the speed as he is in the air. The addresses: notes/swarm/session30/climb/report.md.
#pragma once
#include "core/host.h"
#include "xr.h"

namespace tvr {

struct ClimbAskHold {
    bool on = false;
    int id = 0;                       // another hold: another number
    float anchor[3] = {0, 0, 0};      // where the hand holds (world, game units)
    float n[3] = {0, 0, 1};           // the surface's normal there (world, unit)
    float hand[3] = {0, 0, 0};        // the hand from his place (player+0x20; world, game units)
};
struct ClimbAsk {
    bool climbing = false;            // option climbing, his own view, in play, Physics
    bool wall_run = false;            // option wall_run, ...
    float super = 0;                  // 1.0.1 (item 101) m/s: the Flash's super speed is on: his wall runs are his own (speed.h)
    ClimbAskHold hold[2];
    bool eye_valid = false;
    float eye[3] = {0, 0, 0};         // his eyes from his place (world, game units)
    float steer[3] = {0, 0, 0};       // the stick as a level way in the world, 0..1
    int throw_id = 0;                 // the last hold let go: a new number, with the arm's speed as it would move him
    float throw_v[3] = {0, 0, 0};     // (world, m/s; ThrowMeter)
    int jump_id = 0;                  // A pressed on a hold or a run: a new number
    bool web = false;                 // a web was pulled while the wall had him, until he is off it: it lets him go
    float launch = 1;                 // option climb_launch
    bool turned = false;              // 1.0.1 (move87) a snap turn a moment ago (climb_physics.h kClimbSlipTurn)
    bool feet_direct = false;         // 1.0.1 option climb_from_feet_direct (climb_physics.h FeetLift): false = 1.0.0's jump
    // 0.6.8 a push off the wall (climb_physics.h PushOff): each hand open, free (no hold, web, phone, fight) and at a
    // surface a moment ago (the touch: on or near it), and its arm's speed as it would move him (world, m/s; ThrowMeter)
    bool push_open[2] = {false, false};
    float push_v[2][3] = {{0, 0, 0}, {0, 0, 0}};
    float per_metre = 100;
    int up_axis = 2;
    float up_sign = 1;
};
// Before each step of the game (the same thread; locked all the same).
void climb_drive_set(const ClimbAsk& ask);

struct ClimbDriveState {
    bool works = true;                // false: no calls into the game this run (the last one crashed in one)
    bool climbing = false;            // his hands hold him (as of the last step)
    bool hanging = false;             // ... in the air, not (yet) in the game's wall state
    bool want_jump = false;           // the lead holds R2: from his feet, or off the wall
    bool feet_lift = false;           // 1.0.1 a hold on a wall lifts him straight off his feet at this step (no R2)
    bool clambering = false;
    bool running = false;             // a wall run
    float run_speed = 0;              // m/s
    float slide = 0;                  // m/s he falls along the wall on it
    float climb_speed = 0;            // m/s his hands move him
    float stretch[2] = {0, 0};        // m each hand that holds is from its hold (ClimbState.stretch: the arm's strain)
    // events, counted since the start (the lead compares them with what it saw last)
    long slips[2] = {0, 0};           // that hand was stretched too far, or he was taken from its wall: the lead lets it go
    float slip_far[2] = {0, 0};       // 1.0.1 (move87) ... m it was from its hold then (0: the game took him from its wall)
    long refused[2] = {0, 0};         // ... or the world has nothing where it holds (a person, a car, an effect)
    long launches = 0;                // off a hold with a throw
    long pushes = 0;                  // 0.6.8 off the wall with a push of open hands
    long jumps = 0;                   // off a hold or a run with A
    long clambers = 0;                // a clamber began, the game's or the port's (the lead lets the holds go)
    long clambered = 0;               // ... the port's ended over the edge
    long runs = 0;                    // a wall run began (the lead stands the webs down: the run bears him)
    long flash_left = 0;              // 1.0.1 (item 101) the Flash left a wall, and why
    const char* flash_why = "";
    long run_ends = 0;
    long run_steps = 0;               // his footsteps on it
    long wall_hits = 0;               // he met a wall in the air
    float launch_speed = 0;           // m/s of the last throw or jump
    float run_start_speed = 0;        // m/s the last run began at
    float hit_speed = 0;              // m/s into the wall at the last hit
    long feet_lifts = 0;              // 1.0.1 lifts straight off his feet begun (FeetLift)
    long feet_jumps = 0;              // ... that the game kept on his feet kFeetLiftWait: its jump as before
};
ClimbDriveState climb_drive_state();

struct ClimbDriveStats {              // since the last call (the 10 s log)
    long steps = 0, air_steps = 0, wall_steps = 0, ground_steps = 0, wraps = 0, fed = 0, presses = 0;
    long attach_asked = 0, attached = 0, attach_no = 0, distance_told = 0;
    long pushes = 0;                  // 0.6.8
    long launches = 0, jumps = 0, clambers = 0, game_clambers = 0, runs = 0, run_handed = 0, run_over = 0, run_lost = 0,
         refused = 0, rays = 0, edges = 0;
    long run_lost_touch = 0, run_lost_late = 0, run_lost_slow = 0;  // 1.0.1 (move87) why: no wall touched for 0.2 s, never taken, too slow
    float run_lost_metres = 0;        // ... the longest of them
    float climbed = 0;                // metres his hands moved him (up and down and along)
    float run_metres = 0, run_fastest = 0, launch_most = 0;
};
ClimbDriveStats climb_drive_stats();

// The hooks (game_events.cpp lists them).
bool on_wall_update_hook(Cpu& cpu);       // 0x2ce3d0 OnWall's update
bool fall_to_wall_hook(Cpu& cpu);         // 0x28e090 may he go onto the wall he touches (conditions 119 and 120)
bool distance_to_ground_hook(Cpu& cpu);   // 0x28d770 his height over the ground
bool ground_step_hook(Cpu& cpu);         // 0x2c8880 his walk, run and sprint (sprint.h)
bool wall_stick_hook(Cpu& cpu);           // 0x33d008 the stick's x and y
bool wall_way_hook(Cpu& cpu);             // 0x33d244 its way on the wall
void climb_drive_step();
struct FlashTold {                    // 1.0.1 (item 101) the Flash's running since the last call, for the log (climb_speed.inl)
    long hops = 0, ups = 0, tops = 0, loose = 0, stuck = 0, looks = 0, blind = 0, rounds = 0, ledges = 0;
    float hop_high = 0, top_speed = 0;
};
FlashTold flash_run_told();
float flash_pace();                   // m/s he is run at now (0: the port does not)                  // once a game step, after swing_drive_step
// While the game still ends its swing (its Swing or ReadySwing update runs with no web held): whether a wall run or a
// hand has him, and his speed put back after that update (swing_drive.cpp).
bool climb_has_him();
void climb_after_swing(std::uint32_t player);

}  // namespace tvr
