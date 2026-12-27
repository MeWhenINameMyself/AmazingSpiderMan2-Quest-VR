// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.4 Physics swinging in the game: while the player holds a web, the game's Swing state (and the ReadySwing before it)
// keeps his animations, his turn and his collisions, and his speed is swing_physics.h's. Off the web, the speed he had goes
// on: the game would cut it to 25 m/s and pull him down at 30..52 m/s2. The addresses: notes/swarm/session24/swing_design.md.
#pragma once
#include "core/host.h"
#include "xr.h"
#include "vr/flight.h"
#include "vr/glider.h"

namespace tvr {

struct DriveHold {
    bool on = false;
    int id = 0;                    // RopeHold.id
    float anchor[3] = {0, 0, 0};   // where the web sticks (world, game units)
    float hand[3] = {0, 0, 0};     // the hand, from the player's point (world, game units)
    float turned[3] = {0, 0, 0};   // 1.0.1 RopeHold.turned (game units)
};
struct DriveAsk {
    bool physics = false;          // Physics swinging, his own view
    bool boosted = true;           // option swing_boost
    float weight = 1, speed = 1;   // 0.6.5 options swing_weight, swing_speed (swing_physics.h swing_tuning)
    float zip_strength = 1;        // 1.0.1 (item 64) the option: past 1 a zip's bounds grow with it (swing_physics.h zip_big)
    bool keep = false;             // 1.0.1 options swing_keep, swing_drag (swing_physics.h Kept momentum)
    float drag = 1;
    DriveHold hold[2];
    float steer[3] = {0, 0, 0};    // the stick as a level way in the world, 0..1
    // 1.0.1 (item 67, glide_flight.h): he glides: his hands' part of the steering, and where he looks (world). Works with the
    // game's own swing style too (`physics` off).
    bool glide = false, cape = false;  // `cape`: his cape bears him (item 104, glide_flight.h kCape), not the net of his arms
    float glide_bank = 0, glide_pitch = 0;
    float look[3] = {0, 0, 0};
    bool haul = false;             // 1.0.1 (item 104, grapple_pull.h) both his grapple guns' motors pull him up their cables
    glider::Ask glider;            // 1.0.1 (item 80, glider.h) the Goblin's glider
    flight::Ask flight;            // 1.0.1 (item 89b, flight.h) he flies by himself
    float axes = 1;                // +1 the world's axes are right-handed, -1 not
    float per_metre = 100;
    int up_axis = 2;
    float up_sign = 1;
};
// Before each step of the game (the same thread; locked all the same).
void swing_drive_set(const DriveAsk& ask);
// A web zip: this much speed (world, m/s) the moment he is in the air or on the web; forgotten after 0.8 s.
void swing_drive_zip(const float mps[3]);
// 0.6.5 a launch off a web stuck to something (swing_physics.h launch_throw): his speed BECOMES this (world, m/s; along
// it, what he has already if more), the moment he is in the air or on the web; forgotten after 0.8 s.
void swing_drive_launch(const float mps[3]);
// 0.6.11 the web zip where he looks (swing_physics.h look_throw): as swing_drive_launch, his webs let go with it: given the
// game's next step, also while the game still ends its own swing, and flown straight for kLookStraight.
void swing_drive_look(const float mps[3]);
// 0.6.8 the web zip in the air (swing_physics.h zip_boost): this much speed (world, m/s) added along his swing over
// kZipBurst, the web still held (let go meanwhile, the rest goes with him); forgotten after 0.5 s if no web bears him.
// Both hands at once: both (swing_physics.h zip_begin's limit). 1.0.1 (item 56) `together`: this hand's zip comes with the
// other hand's (kZipTogether): zip_begin's two-hand bounds (a hand's own zip growing with its pull: false).
void swing_drive_boost(const float mps[3], bool together = false);
// 0.6.5 his speed handed on from a wall run (climb.cpp, the game's thread, after this step's swing_drive_step): as if a web
// had let go at it, it goes on in the air, or on the web that bears him next, within 0.5 s.
void swing_drive_carry(const float mps[3]);

struct DriveState {
    bool riding = false;           // he swings on the port's speed (as of the last step)
    bool stood = false;            // ... and stands on something, a web still in hand: the swing is over
    float speed = 0;               // m/s
    float height = NAN;            // metres over what is under him
    float pull[2] = {0, 0};        // m/s2 each hand's web gave him in the last step
    float loose[2] = {0, 0};       // metres each rope is from taut
    bool skimming = false;
    // 0.6.5 (for what comes after the swing, e.g. wall runs: read them, the drive keeps them up to date each step):
    float v[3] = {0, 0, 0};        // his speed on the web or in the air after it (world axes, m/s)
    bool wall = false;             // the game's mover touches a wall (player+0x16c +0x5d) ...
    float wall_normal[3] = {0, 0, 0};  // ... facing this way (unit, world axes; +0x80)
    bool flying = false;           // off the web, on the speed he had (or a zip, a launch)
    bool gliding = false;          // 1.0.1 (item 67) his arms bear him (as of the last step) ...
    float glide_turn = 0;          // ... rad/s to the right
    int haul = 0;                  // 1.0.1 (item 104) the pull: 0 none, 1 it hauls, 2 over the edge (his cables let go), 3 at the hooks, no edge there
    float haul_left = 0;           // ... metres to the hooks
    glider::Told glider;           // 1.0.1 (item 80) his glider
    flight::Told flight;           // 1.0.1 (item 89b) his flight
};
DriveState swing_drive_state();
struct DriveStats {
    long rides = 0, steps = 0, kept = 0, zips = 0, releases = 0, flights = 0, blocked = 0, skims = 0, rays = 0, ray_hits = 0;
    long fast_catches = 0;   // 1.0.1 (item 56) webs that caught him past his top speed ...
    float fast_catch = 0;    // ... and the fastest (m/s)
    long glides = 0;         // 1.0.1 (item 67) begun ...
    float glide_s = 0, glide_m = 0;  // ... s and m on the level in them
    long board_rides = 0;    // 1.0.1 (item 80) the glider under his feet
    float fastest = 0, let_go_at = 0, highest = 0;  // m/s, m/s (the last let-go), m risen above the lowest of the last swing
    // 0.6.5 the webs' world rays: shots asked, rays cast, shots that met something on their own line, by the aim's help
    // (a ring round it), nothing within reach, could not ask (no calls this run)
    long web_asks = 0, web_rays = 0, web_hits = 0, web_helped = 0, web_nothing = 0, web_cannot = 0;
};
DriveStats swing_drive_stats();    // since the last call

// 0.6.5 (the owner: webs attach to the buildings, "as proper as possible"): the world's own rays along a web just shot,
// the buildings as the game's collision has them wherever the eyes look (the ray the swing casts: d3.txt, the world's
// slot +0x3c), cast at the game's next steps: the shot's own line and a first ring round it, then a wider ring a step
// (web_swing.h assist_way, assist_pick). `from` where it left the hand and `dir` its way (world, game units; unit),
// `reach_m` metres. A new ask for a hand replaces the last.
void swing_drive_web_ray(int hand, int id, const float from[3], const float dir[3], float reach_m);
struct WebRayHeard {
    int id = 0;
    int state = 0;                 // 1 met something, 2 nothing within reach, 3 cannot (no calls into the game this run)
    float at[3] = {0, 0, 0};       // met: where (world, game units)
    int ring = -1;                 // ... on the shot's own line (-1) or which ring round it
    int rays = 0;                  // rays cast for it
};
// The answer to a hand's last ask, once (false while there is none).
bool swing_drive_web_heard(int hand, WebRayHeard& out);

// 0.6.5 the world's own ray (the one the swing casts) from `a` to `b` (world, game units): 1 it met something (`hit` its
// point), 0 nothing, -1 it cannot be cast (no calls into the game this run). The game's thread only (climb.cpp's step).
int swing_drive_world_ray(const float a[3], const float b[3], float hit[3]);

// The hooks (game_events.cpp lists them): the Swing state's update 0x2dae3c, ReadySwing's 0x2cb8a4, once a game step.
bool swing_update_hook(Cpu& cpu);
bool ready_swing_update_hook(Cpu& cpu);
void swing_drive_step();

}  // namespace tvr
