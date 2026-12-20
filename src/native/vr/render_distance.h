// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.5: the "Max render distance" option (key max_distance, off by default; the owner: "everything
// rendered from afar, say when on top of a skyscraper: you can see NPCs, cars, etc. from afar ... takes effect
// instantly"). The pure part (no guest memory), tested on the PC by tests/render_distance_test.cpp; the game's side is
// game_options.cpp render_distance_step.
//
// What hides people, cars and small things far away (PROVEN in the game's code, file addresses; notes/swarm/session28/
// distance/report.md and session29/distance/report.md):
// - People: the NPC manager (global 0x134fc38, made by 0x26264c) holds the pedestrian manager at +0x68. Its
//   NpcSpawnRadius (+0x7c) and NpcKillRadius (+0x80), ints in cm from LevelSettings.xml (4000 / 7000), are read on EVERY
//   call of the spawner 0x24fda4 and the despawner 0x24759c (both from the traffic update, each game step): a person
//   farther than the kill radius from a point 0.75 x radius ahead of the camera is removed. That 70 m is what empties
//   the streets far below a rooftop (the culler keeps a person to ~120-156 m in first person).
// - Cars: the traffic system T = [manager + 0x128]; its generator Gen = T's std::map<int, Gen*> (+0x300) entry 1. Gen's
//   floats +0x2f4 (spawn radius) and +0x2f8 (kill radius) are read on EVERY traffic update by the car spawner 0x262a5c
//   and despawner 0x25b1d4; +0x2fc / +0x300 are their squares (set together by 0x25e89c from the level's scripts).
// - The plain culler 0x50e438 reads Culler_ClipDistance (float, 0x133c434: everything nearer is kept) and
//   Culler_ProjThreshold (0x133c438: past it, a box is kept while half-diagonal^2 > depth * thr^2 * tan(fovy / 2)) on
//   EVERY run; 0x4f0918 sets both once at start and nothing else writes them (Ghidra refs). First person already scales
//   the threshold every step (engine_camera.cpp scale_threshold, CamPlan::far_reach).
//
// The option, while on: the people's and the cars' spawn and kill radii twice the game's (the game's own pattern, twice
// the size: they appear out of sight farther off and stay to twice the distance), first person keeps small things four
// times as far as the game's camera (far_reach 4; Detail distance far alone: 2), and where first person does not draw
// (third person, the big screen) Culler_ClipDistance is half as far again. Off: every value back to exactly what the
// game had (saved as first read; re-read whenever the game sets one again). How many people and cars there are is the
// game's own (their counts were not proven safe to change): the same number spread over the bigger area.
// What it does NOT change: the city's streaming (its radius and LOD ranges are read once, as the streamer is made,
// 0x4bbde8, and pick pieces by the camera's position alone: loader 0x4cc474, LOD select 0x4c4dcc), so the fixed pools
// (ForceVertexBufferSize / ForceIndexBufferSize, game_options.cpp) need nothing more: no walls go missing with it on.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <type_traits>

namespace tvr {

// How much farther, while the option is on
constexpr float kMaxPeopleReach = 2.0f;   // NpcSpawnRadius / NpcKillRadius
constexpr float kMaxCarReach = 2.0f;      // the traffic generator's spawn / kill radii (their squares by its square)
constexpr float kMaxClipScale = 1.5f;     // Culler_ClipDistance where first person does not draw
constexpr float kMaxFarReach = 4.0f;      // first person's far-size threshold (engine_camera clamps far_reach to 1..4)
// Never past this (cm): well inside the city the game keeps streamed round the camera (Streaming_RadiusAdd: 55000 the
// game's own, 65000 Near, 70000 Far), so nothing is put where its ground is not loaded
constexpr float kMaxReachCm = 40000.0f;
// What a value must look like to be the game's (cm): anything else is left alone (not read right, or not set yet)
constexpr float kSaneMinCm = 100.0f;
constexpr float kSaneMaxCm = 200000.0f;

// First person's far-size reach (CamPlan::far_reach): Detail distance far keeps small things twice as far as the game's
// camera (0.6.2), the max render distance four times.
inline float far_reach_for(int detail_distance, bool max_distance) {
    if (max_distance) return kMaxFarReach;
    return detail_distance >= 2 ? 2.0f : 1.0f;
}

// The value wanted for a game's own distance `game` at `factor`: never nearer than the game's, never past kMaxReachCm
// (unless the game's own is past it already: then the game's)
inline float reach_scaled(float game, float factor) {
    if (!std::isfinite(game) || !std::isfinite(factor) || factor <= 1.0f) return game;
    const float want = game * factor;
    return std::max(game, std::min(want, kMaxReachCm));
}

inline bool sane_cm(float v) { return std::isfinite(v) && v >= kSaneMinCm && v <= kSaneMaxCm; }

// One of the game's values the option changes while on, and puts back exactly when off. T is its type in the game
// (int: the people's radii; float: the rest).
template <class T>
struct LiveValue {
    std::uint32_t addr = 0;  // where it was (guest); another address: another object, nothing of ours there
    T game{};                // the game's own, as last set by the game
    T written{};             // what the port put there
    bool wrote = false;      // the port's value is in place (to be put back)
};

enum class LiveAct { kNone, kWrite };

template <class T>
bool live_number(T v) {
    if constexpr (std::is_floating_point_v<T>) {
        return std::isfinite(v);
    } else {
        return true;
    }
}

// A step of one value: `addr` where it is now (0: not there: its object is gone), `cur` its value there (read: `ok`),
// `want` what the option wants from the game's own (called only while on). Returns kWrite with `out` to store, or kNone.
// - first read, or the game set it again (cur is not what the port wrote): that is the game's own now
// - on: the wanted value written (once; again if the game set its own, or if what is wanted changed)
// - off, or the game's own wanted: the game's own put back, only if the port's value is still the one there (if the
//   game set it again meanwhile, its own stays)
template <class T, class Want>
LiveAct live_value_step(LiveValue<T>& v, std::uint32_t addr, bool ok, T cur, bool on, Want want, T& out) {
    if (addr == 0 || !ok || !live_number(cur)) {
        v = LiveValue<T>{};  // its object is gone (or unreadable, or not a number): nothing left to put back
        return LiveAct::kNone;
    }
    if (addr != v.addr) {
        v = LiveValue<T>{};
        v.addr = addr;
    }
    if (!v.wrote || cur != v.written) {
        v.game = cur;
        v.wrote = false;
    }
    const T w = on ? want(v.game) : v.game;
    if (w == v.game) {  // the game's own wanted (off; or not a sane distance, or already as far)
        if (!v.wrote) return LiveAct::kNone;
        v.wrote = false;
        out = v.game;
        return LiveAct::kWrite;
    }
    if (v.wrote && v.written == w) return LiveAct::kNone;  // ours is in place
    v.written = w;
    v.wrote = true;
    out = w;
    return LiveAct::kWrite;
}

// The wanted values (the game's own in, the option's out)
inline std::int32_t people_radius_want(std::int32_t game) {
    const float g = static_cast<float>(game);
    if (!sane_cm(g)) return game;
    return static_cast<std::int32_t>(std::lround(reach_scaled(g, kMaxPeopleReach)));
}
inline float car_radius_want(float game) { return sane_cm(game) ? reach_scaled(game, kMaxCarReach) : game; }
// a radius' square follows its radius (0x25e89c sets them together): times the radius' own factor squared
inline float square_want(float game_sq, float radius_game, float radius_want) {
    if (!std::isfinite(game_sq) || !(game_sq > 0) || !sane_cm(radius_game) || !(radius_want > radius_game)) return game_sq;
    const float k = radius_want / radius_game;
    return game_sq * k * k;
}
inline float clip_want(float game, bool first_person) {
    if (first_person || !sane_cm(game)) return game;
    return reach_scaled(game, kMaxClipScale);
}

// libstdc++'s std::map<int, V*>::find through a reader (the game's map: its header at `header`, the root at header + 4;
// a node: left +8, right +0xc, key +0x10, value +0x14). 0 when the key is not there or anything is unreadable. At most
// 64 steps (a tree of 2^32 keys is 64 deep at most; a broken one never loops).
template <class Read>
std::uint32_t rb_find_int(Read read_u32, std::uint32_t header, std::int32_t key) {
    std::uint32_t node = 0, best = header;
    if (header == 0 || !read_u32(header + 4, node)) return 0;
    for (int i = 0; node != 0 && i < 64; i++) {
        std::uint32_t k = 0, next = 0;
        if (!read_u32(node + 0x10, k)) return 0;
        if (static_cast<std::int32_t>(k) < key) {
            if (!read_u32(node + 0xc, next)) return 0;
        } else {
            best = node;
            if (!read_u32(node + 8, next)) return 0;
        }
        node = next;
    }
    if (node != 0 || best == header) return 0;
    std::uint32_t k = 0, value = 0;
    if (!read_u32(best + 0x10, k) || static_cast<std::int32_t>(k) != key || !read_u32(best + 0x14, value)) return 0;
    return value;
}

// ---------------------------------------------------------------------------------------------------------------
// Where everything is (FILE addresses of the game's globals: the guest's are + kGameLoadBias; the rest are offsets in
// the game's own objects). PROVEN: render_distance.h's head, session 29's report.

namespace rdist {
constexpr std::uint32_t kNpcManager = 0x134fc38;    // the NPC manager (0x26264c's singleton; 0 while none)
constexpr std::uint32_t kClipDistance = 0x133c434;  // Culler_ClipDistance (float, cm)
// the NPC manager's
constexpr std::uint32_t kMgrPedestrians = 0x68;     // the pedestrian manager inside it
constexpr std::uint32_t kMgrTraffic = 0x128;        // the traffic system T (T + 0x2f4 = the manager again)
// the pedestrian manager's
constexpr std::uint32_t kPedSpawnRadius = 0x7c;     // NpcSpawnRadius (int, cm)
constexpr std::uint32_t kPedKillRadius = 0x80;      // NpcKillRadius (int, cm)
constexpr std::uint32_t kPedWalkers = 0x28;         // std::vector<Person*> (begin, end)
constexpr std::uint32_t kPedStanders = 0x34;
constexpr std::uint32_t kPersonPos = 0x20;          // a person's x, y (world, cm)
// the traffic system's
constexpr std::uint32_t kTrafficManager = 0x2f4;
constexpr std::uint32_t kTrafficGenMap = 0x304;     // std::map<int, Gen*>'s header (the map at +0x300)
constexpr std::uint32_t kTrafficCars = 0x330;       // the cars: a list (node: +0 the car, +8 the next)
constexpr std::uint32_t kTrafficCarCount = 0x338;   // how many (int)
constexpr std::uint32_t kCarBody = 0x2fc;           // a car's body: its position at +0x14 (x, y, z)
// the generator's (the map's entry 1)
constexpr std::uint32_t kGenSpawnRadius = 0x2f4;    // floats, cm
constexpr std::uint32_t kGenKillRadius = 0x2f8;
constexpr std::uint32_t kGenSpawnSquare = 0x2fc;
constexpr std::uint32_t kGenKillSquare = 0x300;
}  // namespace rdist

struct RenderDistance {
    LiveValue<std::int32_t> spawn, kill;  // people
    LiveValue<float> car_spawn, car_kill, car_spawn_sq, car_kill_sq;
    LiveValue<float> clip;
    std::uint32_t mgr = 0, ped = 0, traffic = 0, gen = 0;  // as found this step (0: none)
    long writes = 0, puts_back = 0;
    // in force now (the game's own where the port has not changed it)
    template <class T>
    static T now(const LiveValue<T>& v) { return v.wrote ? v.written : v.game; }
};

// One step of the option (game_options.cpp render_distance_step: each step of the game, after it, inside EngineGuard).
// `mem`: read(addr, out, n) -> bool (false where unmapped), write(addr, src, n) (only ever where read just read).
// `bias` the game's load bias (kGameLoadBias; the test's own). Each object is found again every step (the game makes
// and destroys the NPC manager: 0x2006c8 deletes it and sets the global to 0).
template <class Mem>
void render_distance_apply(Mem& mem, RenderDistance& s, std::uint32_t bias, bool on, bool first_person) {
    const auto rd32 = [&](std::uint32_t a, std::uint32_t& out) { return a != 0 && mem.read(a, &out, 4); };
    const auto step = [&](auto& v, std::uint32_t addr, auto want) {
        using T = std::decay_t<decltype(v.game)>;
        T cur{}, out{};
        const bool ok = addr != 0 && mem.read(addr, &cur, sizeof cur);
        const bool was = v.wrote;
        if (live_value_step(v, addr, ok, cur, on, want, out) == LiveAct::kWrite) {
            mem.write(addr, &out, sizeof out);
            if (v.wrote) {
                s.writes++;
            } else if (was) {
                s.puts_back++;
            }
        }
    };
    std::uint32_t mgr = 0, traffic = 0, back = 0;
    if (!rd32(rdist::kNpcManager + bias, mgr)) mgr = 0;
    if (mgr != 0 && (!rd32(mgr + rdist::kMgrTraffic, traffic) || traffic == 0 ||
                     !rd32(traffic + rdist::kTrafficManager, back) || back != mgr)) {
        traffic = 0;  // not the traffic system this manager made
    }
    s.mgr = mgr;
    s.ped = mgr != 0 ? mgr + rdist::kMgrPedestrians : 0;
    s.traffic = traffic;
    s.gen = traffic != 0 ? rb_find_int(rd32, traffic + rdist::kTrafficGenMap, 1) : 0;
    const std::uint32_t ped = s.ped, gen = s.gen;
    step(s.spawn, ped != 0 ? ped + rdist::kPedSpawnRadius : 0, people_radius_want);
    step(s.kill, ped != 0 ? ped + rdist::kPedKillRadius : 0, people_radius_want);
    step(s.car_spawn, gen != 0 ? gen + rdist::kGenSpawnRadius : 0, car_radius_want);
    step(s.car_kill, gen != 0 ? gen + rdist::kGenKillRadius : 0, car_radius_want);
    // the squares follow their radii (as the game's own setter 0x25e89c sets them together)
    const float sr_game = s.car_spawn.game, sr_now = RenderDistance::now(s.car_spawn);
    const float kr_game = s.car_kill.game, kr_now = RenderDistance::now(s.car_kill);
    step(s.car_spawn_sq, gen != 0 ? gen + rdist::kGenSpawnSquare : 0,
         [&](float sq) { return square_want(sq, sr_game, sr_now); });
    step(s.car_kill_sq, gen != 0 ? gen + rdist::kGenKillSquare : 0,
         [&](float sq) { return square_want(sq, kr_game, kr_now); });
    step(s.clip, rdist::kClipDistance + bias, [&](float g) { return clip_want(g, first_person); });
}

}  // namespace tvr
