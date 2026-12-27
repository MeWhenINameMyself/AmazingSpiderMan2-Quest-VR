// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 1.0.1 (item 98; the owner: "theres an auto sprint that this game has. i like it, but it seems to not be too consistent/deactivates easily ...
// if youre holding the stick all the way forward in any direction for more than however many seconds you see fit, you will start sprinting",
// "still allow them to walk/jog if they arent holding it ALL THE WAY"). Pure logic; climb.cpp has the hook, tasm2vr.cpp feeds it,
// tests/sprint_test.cpp drives it.
// The game's own (its ground step 0x2c8880): a stick under 0.2 nothing, to 0.8 a walk (3.1 m/s), over it a run (7 m/s), and with
// the stick's held time (stick+0xf4) over 2 s its sprint, to 18 m/s at 3 m/s2. The held time goes back to 0 the very step the stick
// reads under 0.9 (0x33da4c) and whenever that state begins anew (0x2c97c0: every kerb, hop and landing): 2 s + 4 s from the start.
// Here: the stick all the way for a moment = he sprints; a dip, a flick across the middle and a kerb do not end it; eased off he
// jogs or walks, let go he stops. "All the way" is measured by the farthest this stick has been (a worn one may stop at 0.9).
// review98: the game runs from 0.8 of the stick on, so between a walk and the sprint a jog had hardly a finger's breadth, and eased off a
// sprint he fell to a walk: from six tenths of the way on he jogs. A stick off its middle (1.0 one way, 0.88 the other) sprints both ways.
#include <algorithm>
#include <cmath>

namespace tvr {

class SprintKeeper {
public:
    static constexpr float kFull = 0.87f, kEased = 0.80f, kMiddle = 0.35f;     // of the stick's own reach
    static constexpr float kJog = 0.60f, kJogOut = 0.54f, kJogStick = 0.95f;   // from here on he jogs; what the game gets for it
    static constexpr float kStart = 0.45f, kStartFight = 1.0f;                 // s all the way before he sprints
    static constexpr float kEasedFor = 0.40f, kMiddleFor = 0.12f;              // s until easing off, letting go count
    struct In {
        float x = 0, y = 0;  // the walking stick as the headset has it
        float dt = 0;
        float speed = 0;     // his, m/s
        bool fight = false;
        bool feet = false;   // on the ground
    };
    struct Out {
        bool on = false, began = false;
        int ended = 0;          // 1 eased off, 2 let go
        float x = 0, y = 0;     // the stick the game gets
        float quick = 1;        // how much quicker than the game's own he gains speed and turns
    };

    Out step(const In& in) {
        Out o;
        o.x = in.x, o.y = in.y;
        const float r = std::sqrt(in.x * in.x + in.y * in.y);
        if (!std::isfinite(r)) return stop(o, 2);
        const float dt = std::clamp(std::isfinite(in.dt) ? in.dt : 0.0f, 0.0f, 0.1f);
        m_reach = std::clamp(std::max(m_reach, r), 0.88f, 1.0f);
        const float part = r / m_reach;
        if (part > kMiddle) m_x = in.x / r, m_y = in.y / r;
        m_fast = in.feet ? std::max(in.speed, m_fast - 5.0f * dt) : m_fast - 1.5f * dt;
        m_jog = in.feet && !in.fight && part >= (m_jog ? kJogOut : kJog);
        if (m_jog && r < kJogStick) o.x = in.x / r * kJogStick, o.y = in.y / r * kJogStick;
        if (!m_on) {
            m_held = part >= kFull ? m_held + dt : part >= kEased ? m_held : std::max(0.0f, m_held - 4 * dt);
            if (part < kMiddle) m_held = 0;
            if (part < kFull || m_held < (in.fight ? kStartFight : kStart)) return o;
            m_on = o.began = true, m_eased = m_middle = 0, m_fast = in.speed;
        }
        m_eased = part < kEased ? m_eased + (part < kJogOut ? 2 * dt : dt) : 0;  // (right off to a walk: twice as soon)
        m_middle = part < kMiddle ? m_middle + dt : 0;
        if (m_middle > kMiddleFor) return stop(o, 2);
        if (m_eased > kEasedFor) return stop(o, 1);
        o.on = true;
        if (in.feet) o.x = m_x, o.y = m_y;  // (in the air, on a web: the stick is his own)
        o.quick = in.speed < m_fast - 1.5f ? 5.0f : 2.0f;  // (the speed a kerb or a hop took is back at once)
        return o;
    }
    void reset() { m_on = false, m_held = m_eased = m_middle = m_fast = 0; }
    bool on() const { return m_on; }
    float reach() const { return m_reach; }
    float held() const { return m_held; }  // s all the way so far, not sprinting yet
    bool jog() const { return m_jog && !m_on; }

private:
    Out stop(Out o, int why) {
        o.ended = m_on ? why : 0;
        reset();
        return o;
    }
    bool m_on = false, m_jog = false;
    float m_held = 0, m_eased = 0, m_middle = 0, m_fast = 0, m_reach = 0.88f, m_x = 0, m_y = 1;
};

// What the ground step's hook does with it (climb.cpp ground_step_hook)
struct SprintSay {
    bool own = false;  // the port keeps the sprint (else the game's own rule, untouched)
    bool on = false;
    float quick = 1;
    float fast = 0;    // m/s: the super speed (item 89b): a sprint goes up to this instead of the game's 18; 0: the game's
    bool flash = false;  // (item 101) the Flash's: his pace, his way over things and up walls (speed.h)
};
constexpr float kSuperFast = 27.0f, kSuperPicks = 34.0f;  // m/s; m/s2 (from a run to it in 0.6 s)
void sprint_say(const SprintSay& say);
long sprint_steps();  // the ground steps it answered, for the log
bool sprint_super();   // he runs by the super speed now
long sprint_fast_steps();  // ... and those the super speed went on in, past the game's own

}  // namespace tvr
