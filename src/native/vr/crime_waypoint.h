// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 23d): a waypoint toward the crime he chose on the phone (its alert's card, the Map's Crime
// button: a tap or A; never the alert or its sound). The wrist map has a red mark on its rim, the way to it; in third person,
// where the game shows its 3D arrow, that arrow leads there too.
//
// The game's target, from its code (libtasm2arm32.so, file addresses; 0x45e804, 0x333044 and 0x413130 were run on made-up
// quests by the review, work75/rev_world/report.md):
//  - the arrow [0x134feb8]: +0x2f2 (a byte) a target is set, +0x2f4 its id in the entities' map, +0x2f8 its kind (0 a waypoint
//    or a quest's start, 1 and 2 a mission's). 0x333044 sets one, 0x333064 clears it (id -1, 0, 0).
//  - in free roam the game sets it itself, EVERY step (0x21eb34, 0x4854b8, 0x4852e8, 0x485334 -> 0x45e804): the start of the
//    nearest story mission, else of the nearest other one. A target written between its steps is gone one step later (its own
//    map's waypoint too), and in the owner's logs that arrow stands for minutes. So nothing is written there for good: the
//    three fields are turned to the crime only while the arrow's own update runs (0x333e30, the one that looks the target up;
//    engine_camera.cpp's hook), and are the game's again after the step. A mission's target can never be lost.
//  - in a mission, or in a crime begun, the game's target is the mission's: no waypoint. [[0x134fa8c]+0x1ac] set (0x485400,
//    0x1fe5b4) or the quests' manager's +0x224 0 (0x45e608): no free roam, none either.
// Pure (readers and writers handed in): tests/crime_waypoint_test.cpp (tools/test_crime_waypoint.py).
#pragma once

#include <cmath>
#include <cstdint>

#include "vr/crime_places.h"

namespace tvr {

inline constexpr std::uint32_t kArrowKind = 0x2f8, kSetterAt = 0x333044;
inline constexpr std::uint32_t kSetterWords[7] = {0xe52d4004, 0xe3a04001, 0xe58012f4, 0xe1a01003,
                                                  0xe5c042f2, 0xe58022f8, 0xe49d4004};
inline constexpr std::uint32_t kQuestsMode = 0x224;  // of the quests' manager
inline constexpr std::uint32_t kMapGlobal = 0x134fa8c, kMapRefuses = 0x1ac;

// The game's target now (for the log), and whether it is free roam.
struct GameTarget {
    bool read = false;
    bool set = false;  // one is set (else the arrow goes by the minimap's circle)
    int id = minimap::kNoId, kind = 0;
    bool refuses = false;  // no free roam
};

// `rd(address, u32&)` a guest read that may fail.
template <class Read>
GameTarget read_target(Read&& rd, std::uint32_t bias) {
    GameTarget t;
    std::uint32_t arrow = 0, quests = 0, screens = 0, flags = 0, id = 0, kind = 0, mode = 0, refuses = 0;
    if (!rd(minimap::kArrowGlobal + bias, arrow) || arrow == 0 || !rd(kQuestsGlobal + bias, quests) || quests == 0 ||
        !rd(kMapGlobal + bias, screens) || screens == 0 || !rd(arrow + (minimap::kArrowSet & ~3u), flags) ||
        !rd(arrow + minimap::kArrowId, id) || !rd(arrow + kArrowKind, kind) || !rd(quests + kQuestsMode, mode) ||
        !rd(screens + kMapRefuses, refuses)) {
        return t;
    }
    t.set = ((flags >> (8 * (minimap::kArrowSet & 3u))) & 0xffu) != 0;
    t.id = static_cast<int>(id);
    t.kind = static_cast<int>(kind);
    t.refuses = (refuses & 0xffu) != 0 || mode == 0;
    t.read = true;
    return t;
}

// The arrow turned to the crime for its own update alone: `turn` as that update begins (on the game's thread, in its step),
// `back` after the step. `rd(address, void*, bytes)`, `wr(address, const void*, bytes)` guest access that may fail.
struct ArrowTurn {
    static constexpr std::uint8_t kOurs = 2;  // "set" as the port writes it: the game asks for not 0 everywhere and writes 1
    std::uint32_t at = 0;  // the arrow it is turned in (0: none)
    int to = minimap::kNoId;
    int id = 0, kind = 0;     // the game's own
    std::uint8_t set = 0;
    int known = -1;           // the library's setter is the one read here (kSetterWords): the fields are these. -1 not looked yet

    template <class Read, class Write>
    bool turn(Read&& rd, Write&& wr, std::uint32_t bias, std::uint32_t arrow, int crime) {
        if (crime == minimap::kNoId || arrow == 0 || at != 0) return false;
        if (known < 0) {
            std::uint32_t w[7] = {};
            known = rd(kSetterAt + bias, w, sizeof w) ? 1 : 0;
            for (int i = 0; i < 7; i++) known = w[i] == kSetterWords[i] ? known : 0;
        }
        if (known == 0 || !rd(arrow + minimap::kArrowId, &id, 4) || !rd(arrow + kArrowKind, &kind, 4) ||
            !rd(arrow + minimap::kArrowSet, &set, 1)) {
            return false;
        }
        const std::int32_t crime_id = crime, none = 0;
        const std::uint8_t on = kOurs;
        at = arrow;
        to = crime;
        wr(arrow + minimap::kArrowId, &crime_id, 4);
        wr(arrow + kArrowKind, &none, 4);
        wr(arrow + minimap::kArrowSet, &on, 1);
        return true;
    }
    // (the game set one in the same step, after the arrow's update, or cleared it: that stands. The crime's entity gone: the
    // arrow's update made the flag 0, its id is the port's still)
    template <class Read, class Write>
    void back(Read&& rd, Write&& wr) {
        if (at == 0) return;
        const std::uint32_t arrow = at;
        at = 0;
        std::int32_t now_id = 0;
        std::uint8_t now_set = 1;
        if (!rd(arrow + minimap::kArrowId, &now_id, 4) || !rd(arrow + minimap::kArrowSet, &now_set, 1) || now_id != to || now_set == 1) return;
        wr(arrow + minimap::kArrowId, &id, 4);
        wr(arrow + kArrowKind, &kind, 4);
        wr(arrow + minimap::kArrowSet, &set, 1);
    }
};

// The game's now (minimap.cpp).
GameTarget read_target();

struct CrimeWaypoint {
    static constexpr double kUnread = 3.0;  // seconds the game's lists may stay unread
    struct Out {
        const char* why = nullptr;   // something to log: why it is not set, or off
        bool stands = false;         // ... and it was on till now
        int place = minimap::kNoId;  // ... the crime's
    };

    // He chose the crime at `place_id` on the phone.
    void chosen(int place_id) { m_want = place_id; }
    bool any() const { return m_want != minimap::kNoId || m_on != minimap::kNoId; }
    // The crime it leads to (kNoId: none).
    int on() const { return m_on; }

    // Each look (`list` read_crimes, `told` whether the phone still tells of a crime, `game` read_target; `fight` a fight is
    // on: nothing comes up in one).
    template <class Told>
    Out step(double now, const Crimes& list, const GameTarget& game, Told&& told, const float me[3], bool fight) {
        Out o;
        if (!any()) return o;
        if ((list.read && game.read) || m_read_at < 0) m_read_at = now;
        if (!list.read || !game.read) {
            if (now - m_read_at < kUnread) return o;
            const int place = m_on != minimap::kNoId ? m_on : m_want;
            m_want = minimap::kNoId;
            return off(place, "the game's crimes cannot be read");
        }
        if (m_want == m_on) m_want = minimap::kNoId;  // (tapped again: it stands)
        if (m_on != minimap::kNoId) {
            const char* why = over(list, told, m_on, me, fight, game);
            if (why != nullptr) return off(m_on, why);  // (another chosen meanwhile: at the next look)
        }
        if (m_want == minimap::kNoId) return o;
        const char* why = over(list, told, m_want, me, fight, game);
        if (why != nullptr) {
            o.why = why;
            o.place = m_want;
            m_want = minimap::kNoId;
        } else if (!fight) {  // (in one it waits for its end)
            m_on = m_want;
            m_want = minimap::kNoId;
        }
        return o;
    }

private:
    // Why it does not lead to that crime (any more), or null.
    template <class Told>
    static const char* over(const Crimes& list, Told&& told, int place_id, const float me[3], bool fight, const GameTarget& game) {
        const CrimeBook::Over o = CrimeBook::over(list, place_id, me, fight);
        if (o != CrimeBook::kStays) return CrimeBook::why(o);
        if (list.any_begun) return "a mission is on";
        if (game.refuses) return "no free roam now";
        return told(place_id) ? nullptr : "its alert left the phone";
    }
    Out off(int place, const char* why) {
        Out o;
        o.stands = m_on != minimap::kNoId;
        o.why = why;
        o.place = place;
        m_on = minimap::kNoId;
        m_read_at = -1;
        return o;
    }

    int m_want = minimap::kNoId, m_on = minimap::kNoId;
    double m_read_at = -1;
};

// The mark on the wrist map's rim: the way from him to the crime on a disc whose top is the way he looks (as the game's own
// map there turns with him). `me`, `at` and the way (`ux`, `uy`, a unit) in the city map's px, y down (phone_map.h). x right,
// y up, a unit; false: too near to tell.
inline bool way_on_disc(float me_x, float me_y, float at_x, float at_y, float ux, float uy, float out[2]) {
    const float vx = at_x - me_x, vy = at_y - me_y, l = std::sqrt(vx * vx + vy * vy);
    if (!(l > 1e-3f) || !std::isfinite(l) || !(std::fabs(ux * ux + uy * uy - 1.0f) < 0.01f)) return false;
    out[0] = (vy * ux - vx * uy) / l;
    out[1] = (vx * ux + vy * uy) / l;
    return true;
}

}  // namespace tvr
