// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 60): what works in a boss's fight, told by a short card on the game's own retry screen after he lost it,
// never in the fight (the owner's rule: nothing pops up in fights), nor in play at all. Which card, by the last of the fight he was in
// (pad_asks.h); each twice at most while the game runs. Pure: tests/boss_test.cpp steps it.
#pragma once

#include <cstring>

#include "pad_asks.h"

namespace tvr {

enum BossCard : int { kCardNone = 0, kCardElectro, kCardElectroFinish, kCardAleksei, kCardVenomWeb, kCardStones, kCardNoSwing, kBossCards };

inline const char* boss_card_text(int card, bool first_person) {
    switch (card) {
        case kCardElectro: return "Electro: keep running with the left stick, lean or duck away from his lightning, tap a trigger to web him. "
                                  "Once he is bound, pull a trigger or punch at him, then punch as fast as you can.";
        case kCardElectroFinish: return "Electro's finish: pull a trigger at the sign, then answer each circle and arrow with your hands.";
        case kCardAleksei: return first_person ? "Hold Aleksei off: point a hand at him and pull that trigger, as often as you can. It buys time. "
                                                 "Webs and fists for his men."
                                               : "Hold Aleksei off: click the right stick, as often as you can. It buys time. Webs and fists for his men.";
        case kCardVenomWeb: return "When his web holds you, shake your arms or the left stick to tear free.";
        case kCardStones: return "Rhino: press A beside a stone and it flies at him.";
        case kCardNoSwing: return "The game takes the swing away in that part of the fight. Run, dodge, punch and web him.";
        default: return "";
    }
}

// The game's retry screen by its name (game_events.h game_screen): the "_Ingame.Missionfailed" overlay, its play flag off.
inline bool retry_screen(const char* screen) { return screen != nullptr && std::strstr(screen, "Missionfailed") != nullptr; }

class BossCards {
public:
    static constexpr int kMost = 2;             // ... of each, a run
    static constexpr double kRemember = 20.0;   // seconds of play since the fight's last sign: a loss after that is another's
    static constexpr double kSeconds = 9.0;     // a card's stay, if the retry screen stays that long

    // Every frame: `play` the game plays (3D), `fighting` a fight is on, `retry` its retry screen is up. The card to show now (BossCard).
    int step(const PadAsks& a, bool play, bool fighting, bool retry, bool first_person, double now) {
        if (play) {
            const bool electro = a.boss_bar == 1 || (a.boss_fight == 1 && (fighting || (a.boss_target && a.boss_live)));
            const int last = a.control == 20 ? kCardElectroFinish : electro ? kCardElectro
                             : a.boss_target && a.boss_fight != 1 ? kCardAleksei : a.boss_bar == 8 ? kCardStones : kCardNone;
            const bool swing = a.boss_bar != 0 && a.control != 20 && (a.taken & 16u) != 0;
            if (last != kCardNone || a.boss_bar != 0 || a.tied) m_last = last, m_no_swing = swing, m_at = now, m_first = first_person;
            if (a.tied) m_tied = true, m_tied_at = now;
            else if (now - m_tied_at > kRemember) m_tied = false;
            if (now - m_at > kRemember) m_last = kCardNone, m_no_swing = false;
            m_done = m_up = false;
            return kCardNone;
        }
        if (!retry) return m_up = false, kCardNone;
        if (m_done || fighting || a.boss_target || a.tied) return kCardNone;  // (the last blows' seconds: the card waits them out)
        m_done = true;
        const int could[3] = {m_tied ? static_cast<int>(kCardVenomWeb) : 0, m_last, m_no_swing ? static_cast<int>(kCardNoSwing) : 0};
        int card = kCardNone;
        for (int c : could) {  // (the one told least)
            if (c != kCardNone && m_shown[c] < kMost && (card == kCardNone || m_shown[c] < m_shown[card])) card = c;
        }
        m_last = kCardNone, m_no_swing = m_tied = false;
        if (card != kCardNone) m_shown[card]++, m_up = true;
        return card;
    }
    bool up() const { return m_up; }  // the retry screen a card came on is still there: gone, so is the card
    bool first_person() const { return m_first; }

private:
    int m_last = kCardNone;
    bool m_no_swing = false, m_tied = false, m_done = false, m_up = false, m_first = true;
    double m_at = -100, m_tied_at = -100;
    int m_shown[kBossCards] = {};
};

}  // namespace tvr
