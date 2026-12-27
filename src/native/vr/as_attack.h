// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 102): which of his attacks it was. The game's own count of those he beat (0x2af424) looks the attack up by
// player+0x60c in his table (0xd8 bytes a record: its id +0xa8, its class +0x34) and counts one more achievement by the class: 1 a counter,
// 2 a wide blow ("Cast a Wide Web"), 3 sealed in the web ("Spider-Man Unleashed!"). The port's own moves are none of his attacks: while this
// lives, his attack is one of that class, and then again what it was. Only on the game's own thread.
#include "vr/people_guest.h"

namespace tvr {

class AsAttack {
public:
    static int of_class(std::uint32_t player, int kind) {  // -1: he has none
        const std::uint32_t from = people::rd(player + 0x4f8), to = people::rd(player + 0x4fc);
        if (!people::object(from) || to <= from || to - from > 0xd8u * 400u) return -1;
        for (std::uint32_t r = from; r + 0xd8 <= to; r += 0xd8) {
            if (static_cast<int>(people::rd(r + 0x34)) == kind) return static_cast<int>(people::rd(r + 0xa8));
        }
        return -1;
    }
    // `kind` 0: as it is.
    AsAttack(std::uint32_t player, int kind) {
        const int attack = kind > 0 && player != 0 ? of_class(player, kind) : -1;
        if (attack < 0) return;
        m_player = player, m_was = people::rd(player + 0x60c), m_as = static_cast<std::uint32_t>(attack);
        people::wr(player + 0x60c, m_as);
    }
    ~AsAttack() {
        if (m_player != 0 && people::rd(m_player + 0x60c) == m_as) people::wr(m_player + 0x60c, m_was);
    }
    AsAttack(const AsAttack&) = delete;
    AsAttack& operator=(const AsAttack&) = delete;

private:
    std::uint32_t m_player = 0, m_was = 0, m_as = 0;
};

}  // namespace tvr
