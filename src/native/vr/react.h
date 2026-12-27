// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 91): how the city's people take the sight of him. The owner: "for Venom and Goblin, there should be NPC reactions. Not
// consistent ... majority of them should start running ... or yell or scream ... for certain things like flying ... The Goblin's glider
// flying above NPCs". A passer-by has a nerve of his own (his id's: it stays the same), sees what is before him and near, takes a moment,
// and then runs or cowers by the game's own fear (vr/fright.h); the bravest never do. Pure: tests/react_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tvr::react {

constexpr float kFearless = 0.95f;   // of a hundred people five stand their ground, whatever comes
constexpr float kNear = 5.0f;        // m: this near he is heard: nobody has to face him
constexpr double kLook = 0.4;        // s between two looks at the street
constexpr float kMostWait = 0.9f;    // s: they do not all start in one frame

struct Cause {
    float dread = 0;   // 0 nothing, 1: whoever is not fearless and stands near runs
    float reach = 0;   // m
    const char* what = "";
    bool any() const { return dread > 0 && reach > 0; }
};

inline float share(int id, std::uint32_t salt) {  // 0 to 1, always the same for this person
    std::uint32_t h = static_cast<std::uint32_t>(id) * 2654435761u ^ salt;
    h ^= h >> 15, h *= 2246822519u, h ^= h >> 13, h *= 3266489917u, h ^= h >> 16;
    return static_cast<float>(h & 0xffffu) / 65535.0f;
}
inline float nerve(int id) { return share(id, 0x51ed27u); }

// `fear`: the character's own word (characters.txt, 0 nobody minds him, 1 uneasy, 2 frightful, 3 a terror); `rides` the glider under him;
// `holds` a passer-by in his hand or thrown; `ate` within the last seconds; `how`: the option People react (0 Off, 1 a little, 2 as they would).
inline Cause cause(int fear, bool rides, bool holds, bool ate, int how) {
    constexpr float kDread[] = {0, 0.34f, 0.78f, 0.97f}, kReach[] = {0, 8, 17, 23};
    const int f = std::clamp(fear, 0, 3);
    Cause c{kDread[f], kReach[f], "the sight of him"};
    if (rides) c = {std::max(c.dread, 0.70f) + 0.20f, std::max(c.reach, 17.0f) + 7.0f, "the glider"};
    if (holds) c = {std::max(c.dread + 0.15f, 0.65f), std::max(c.reach, 13.0f), "somebody in his hand"};
    if (ate) c = {1.3f, std::max(c.reach, 24.0f), "somebody eaten"};
    if (how <= 0) return {};
    if (how == 1) c.dread *= 0.55f, c.reach *= 0.75f;
    return c;
}

enum Does { kTooFar, kUnseen, kStands, kRuns };
// `far` m from him, `faces` whether he looks his way at all
inline Does does(int id, const Cause& c, float far, bool faces) {
    if (!c.any() || !(far <= c.reach)) return kTooFar;
    if (!faces && far > kNear && c.dread < 1) return kUnseen;
    const float n = nerve(id);
    if (n >= kFearless) return kStands;
    const float strength = c.dread * (1.0f - 0.55f * far / c.reach);
    return strength > 0.12f + 0.80f * n ? kRuns : kStands;
}
inline float waits(int id, float far) {  // s until he starts: the nearest first, each a little different
    return std::clamp(0.05f + 0.55f * share(id, 0x9e11u) + 0.02f * std::max(0.0f, far), 0.0f, kMostWait);
}
inline float stays(int id) { return 4.0f + 5.0f * share(id, 0x77c3u); }  // s after he last saw it

}  // namespace tvr::react
