// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 101; the owner: "right stick click slows down time ... while he stays at normal speed"): THE FLASH SLOWS THE WORLD.
// A short click of the turning stick (vr/ability_play.inl hears it) begins it, the next one ends it. The world is slowed by the game's own slow
// motion (spidey_sense.cpp world_slow_step) with a speed of its own, by which own_time.h knows it and leaves him his: his step, his
// place, his clips, his blows. This file is the rules: how long it lasts, what ends it, what is told. Pure: tests/flash_time_test.cpp.
//
// HOW SLOW: 16, 33 or 51 percent: numbers nobody else has (the Spider-Sense 25 and 55, the hit-stop 20, the game's own 3, 4, 10, 30, 50 and what
// its scripts say, round ones). Not under 13: at 120 frames a second the world's step would be no whole millisecond, and the game stands.
// HOW LONG: a store of seconds (the option's), emptied while it runs, not while a menu holds the game, and filled again in the rest's
// time; it can begin again with one second in it. 0 seconds in the option: until he ends it.
#include <algorithm>
#include <cmath>

#include "vr/ability.h"

namespace tvr::flash_time {

inline constexpr int kSpeeds[] = {16, 33, 51};
inline constexpr int kEase = 67;        // the world's last part back to its speed (SenseRun: kSenseRampMs long)
inline constexpr float kLeast = 1.0f;   // s in the store to begin
inline constexpr float kSoon = 2.0f;    // s before its end he is told
inline constexpr double kAnswer = 1.0;  // s the game has to begin it
constexpr int speed_of(int option) {    // the nearest of the three
    int best = kSpeeds[0];
    for (int s : kSpeeds) if ((s > option ? s - option : option - s) < (best > option ? best - option : option - best)) best = s;
    return best;
}

enum Say : int { kNothing = 0, kBegan, kOver, kGameHas, kEmpty, kSoonOver, kFull };
struct In {
    ability::World world;    // his: the one he plays has it, and its options are On
    bool click = false;
    int answer = 0;          // world_slow_answer
    int length = 10;         // s, 0 until he ends it
    float rest = 15;         // s from empty to full
    double now = 0;
    float dt = 0;
};
struct Out {
    bool ask = false;              // begin it now
    SenseHold hold = kHoldLet;
    Say say = kNothing;
    ability::End why = ability::kStill;  // with kOver
    float ran = 0;                 // ... s it ran
};
class Slow {
public:
    bool on() const { return m_on.on() || m_asked >= 0; }  // (asked for counts: the step that begins it is his at once)
    bool runs() const { return m_on.on(); }
    float left() const { return m_left; }
    Out step(const In& i) {
        Out o;
        const float whole = i.length > 0 ? static_cast<float>(i.length) : 0;
        if (whole != m_whole) m_left = m_whole > 0 && whole > 0 ? std::min(m_left, whole) : whole, m_whole = whole;
        const bool plays = i.world.play && !i.world.menu;
        const float dt = std::clamp(i.dt, 0.0f, 0.1f);
        if (m_asked >= 0) {  // the game's answer
            if (i.answer > 0) {
                m_asked = -1, m_on.begin(i.now, i.world.player), m_ran = 0, m_soon = false;
                m_hold = kHoldKeep, o.say = kBegan;
            } else if (i.answer < 0 || !i.world.his || (plays && i.now - m_asked > kAnswer)) {
                m_asked = -1, m_hold = kHoldEnd, o.say = kGameHas;
            }
        }
        if (m_on.on()) {
            ability::End e = m_on.step(i.world, i.now);
            if (e == ability::kStill && plays) {
                m_ran += dt;
                if (m_whole > 0) m_left = std::max(0.0f, m_left - dt);
                if (i.click) e = ability::kHe;
                else if (m_whole > 0 && m_left <= 0) e = ability::kTime;
                else if (m_whole > 0 && m_left < kSoon && !m_soon && m_whole > kSoon) m_soon = true, o.say = o.say == kNothing ? kSoonOver : o.say;
            }
            if (e != ability::kStill) {
                m_on.end();
                o.say = kOver, o.why = e, o.ran = m_ran;
                m_hold = e == ability::kHe || e == ability::kTime || e == ability::kOption || e == ability::kSomebodyElse ? kHoldEase : kHoldEnd;
            }
        } else if (m_asked < 0) {
            if (plays && m_whole > 0 && m_left < m_whole) {
                m_left = std::min(m_whole, m_left + dt * m_whole / std::max(1.0f, i.rest));
                if (m_left >= m_whole && o.say == kNothing) o.say = kFull;
            }
            if (i.click && plays && i.world.his) {
                if (m_whole > 0 && m_left < std::min(kLeast, m_whole)) o.say = kEmpty;
                else m_asked = i.now, m_hold = kHoldKeep, o.ask = true;
            }
        }
        o.hold = m_hold;
        return o;
    }

private:
    ability::Lasting m_on;
    double m_asked = -1;
    float m_whole = 0, m_left = 0, m_ran = 0;
    bool m_soon = false;
    SenseHold m_hold = kHoldLet;
};

}  // namespace tvr::flash_time
