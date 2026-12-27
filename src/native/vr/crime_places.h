// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59 D): the game's own street crimes ("random quests") read from its quests' manager, for the
// phone's crime alerts (phone_map.h): where each one is, whether he began it, whether it still runs. Up to here an alert's
// place was "the arrow's target as it changes within 3 s of the sound" (any other mission he swung closer to was then "the
// crime", and with a nearer mission none was found), and an alert stayed on the phone after its crime was over (the game ends
// one he swings away from, and all of them as a mission begins).
// From the game's code (libtasm2arm32.so, file addresses; read, not run):
//  - [0x134fa94] the quests' manager (pad_asks.h reads it too). +0x64 a std::map of the quests that run, by id: its header
//    +0x68, root +0x6c, count +0x78 (0x484688 puts a started one in; 0x4754dc looks them up there).
//  - a quest: +0x12c it runs (vtable +0x38 0x45aaf8; 0x475388 ends it), +0x143 he began it (0x475660, 0x47543c never end
//    those), vtable +0x40 a random one (0x45aacc: 1, a story one's 0x45aac4: 0), +0x2a4 its start's id in the entities' map
//    (0x413130, the map minimap.cpp reads the arrow's target from), that entity's place at +0x20: 0x47543c takes these very
//    fields to end a crime he is too far from (manager +0x2c8).
//  - the sound: 0x484a50 starts up to 4 of them at once, wherever they are, then plays it once.
// Pure (a reader handed in): tests/crime_places_test.cpp (tools/test_crime_places.py) walks a made-up memory with it.
#pragma once

#include <cmath>
#include <cstdint>

#include "vr/minimap.h"

namespace tvr {

struct Crime {
    int place_id = 0;  // its start's id: the same corner of the city = the same id
    float pos[3] = {};
    bool begun = false;
};

struct Crimes {
    static constexpr int kMost = 24;  // (the game has 27 of them, and starts 4 at most)
    bool read = false;                // the manager and its map were read whole
    bool any_begun = false;           // he is in one of the quests that run: a mission, or a crime (as 0x45e6b8 asks it)
    int n = 0;
    Crime c[kMost];
    const Crime* find(int place_id) const {
        for (int i = 0; i < n; i++) {
            if (c[i].place_id == place_id) return &c[i];
        }
        return nullptr;
    }
};

inline constexpr std::uint32_t kQuestsGlobal = 0x134fa94, kQuestsHeader = 0x68, kQuestsRoot = 0x6c, kQuestsCount = 0x78;
inline constexpr std::uint32_t kQuestRuns = 0x12c, kQuestBegun = 0x143, kQuestStart = 0x2a4;
inline constexpr std::uint32_t kQuestIsRandomSlot = 0x40, kQuestIsRandom = 0x45aacc;

// `rd(address, u32&)` a guest read that may fail; `bias` minimap.h's kGameLoadBias.
template <class Read>
Crimes read_crimes(Read&& rd, std::uint32_t bias) {
    Crimes out;
    const auto byte = [&](std::uint32_t at, bool& v) {
        std::uint32_t w = 0;
        if (!rd(at & ~3u, w)) return false;
        v = ((w >> (8 * (at & 3u))) & 0xffu) != 0;
        return true;
    };
    std::uint32_t quests = 0, root = 0, count = 0, world = 0, places = 0, places_root = 0;
    if (!rd(kQuestsGlobal + bias, quests) || quests == 0 || !rd(quests + kQuestsRoot, root) || !rd(quests + kQuestsCount, count) ||
        !rd(minimap::kEntitiesGlobal + bias, world) || world == 0 || !rd(world + minimap::kEntitiesMap, places) || places == 0 ||
        !rd(places + minimap::kMapRoot, places_root)) {
        return out;
    }
    if (count > 200 || (count != 0) != (root != 0)) return out;  // (not a map of quests)
    std::uint32_t stack[minimap::kMaxDepth];
    int deep = 0;
    std::uint32_t seen = 0;
    if (root != 0) stack[deep++] = root;
    while (deep > 0) {
        const std::uint32_t node = stack[--deep];
        std::uint32_t left = 0, right = 0, quest = 0;
        if (++seen > count || !rd(node + minimap::kNodeLeft, left) || !rd(node + minimap::kNodeRight, right) ||
            !rd(node + minimap::kNodeValue, quest)) {
            return out;
        }
        for (std::uint32_t child : {right, left}) {
            if (child == 0) continue;
            if (deep >= minimap::kMaxDepth) return out;
            stack[deep++] = child;
        }
        std::uint32_t table = 0, random = 0, start = 0, entity = 0;
        bool runs = false;
        Crime c;
        if (quest == 0 || !byte(quest + kQuestBegun, c.begun)) continue;
        out.any_begun = out.any_begun || c.begun;
        if (!rd(quest, table) || !rd(table + kQuestIsRandomSlot, random) || random != kQuestIsRandom + bias) continue;
        if (!byte(quest + kQuestRuns, runs) || !runs || !rd(quest + kQuestStart, start)) continue;
        c.place_id = static_cast<int>(start);
        if (c.place_id == minimap::kNoId ||
            minimap::map_find(rd, places + minimap::kMapHeader, places_root, c.place_id, entity) != 1) {
            continue;
        }
        bool ok = true;
        for (int i = 0; i < 3; i++) {
            std::uint32_t w = 0;
            ok = ok && rd(entity + minimap::kPosition + 4 * i, w);
            static_assert(sizeof(float) == sizeof w);
            __builtin_memcpy(&c.pos[i], &w, sizeof w);
            ok = ok && std::isfinite(c.pos[i]);
        }
        if (ok && out.n < Crimes::kMost) out.c[out.n++] = c;
    }
    out.read = seen == count;
    return out;
}

// The game's now (minimap.cpp).
Crimes read_crimes();

// Which crimes the phone tells of now, and why one leaves it.
struct CrimeBook {
    static constexpr int kMostTold = 5;  // (PhoneMap.java MOST_ALERTS)
    static constexpr float kReach = 40.0f, kFightNear = 120.0f;  // metres (phone_map.h CrimeAlerts': the owner's item 53)
    enum Over { kStays = 0, kBegun, kAtIt, kFightThere, kEnded };

    static float metres(const Crime& c, const float me[3]) {
        const float x = c.pos[0] - me[0], y = c.pos[1] - me[1], z = c.pos[2] - me[2];
        return std::sqrt(x * x + y * y + z * z) * minimap::kUnitsToMetres;
    }
    // Is the crime at `place_id` one to tell of still.
    static Over over(const Crimes& now, int place_id, const float me[3], bool fight) {
        const Crime* c = now.find(place_id);
        if (c == nullptr) return kEnded;
        if (c->begun) return kBegun;
        const float m = metres(*c, me);
        return m <= kReach ? kAtIt : fight && m <= kFightNear ? kFightThere : kStays;
    }
    static const char* why(Over o) {
        return o == kBegun ? "he began it" : o == kAtIt ? "he is at it" : o == kFightThere ? "a fight began there"
               : o == kEnded ? "the game ended it" : "";
    }
    // The sound came: the crime to tell of, or null. The nearest of those that were not there at the read before the sound;
    // with none (the same corners again) the nearest the phone does not tell of. Begun ones never.
    const Crime* started(const Crimes& now, const float me[3]) const {
        const Crime* best[2] = {nullptr, nullptr};
        for (int i = 0; i < now.n; i++) {
            const Crime& c = now.c[i];
            if (c.begun || told_of(c.place_id)) continue;
            const int k = m_before.find(c.place_id) == nullptr ? 0 : 1;
            if (best[k] == nullptr || metres(c, me) < metres(*best[k], me)) best[k] = &c;
        }
        return best[0] != nullptr ? best[0] : best[1];
    }
    void seen(const Crimes& now) { m_before = now; }
    bool told_of(int place_id) const {
        for (int i = 0; i < m_n; i++) {
            if (m_told[i] == place_id) return true;
        }
        return false;
    }
    void tell(int place_id) {
        if (m_n == kMostTold) take(m_told[0]);  // (the oldest left the phone's list too)
        m_told[m_n++] = place_id;
    }
    void take(int place_id) {
        int k = 0;
        for (int i = 0; i < m_n; i++) {
            if (m_told[i] != place_id) m_told[k++] = m_told[i];
        }
        m_n = k;
    }
    int told() const { return m_n; }
    int told_at(int i) const { return m_told[i]; }

private:
    Crimes m_before;
    int m_told[kMostTold] = {};  // the oldest first
    int m_n = 0;
};

}  // namespace tvr
