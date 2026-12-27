// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR (0.6.5): the hit-stop (option hit_stop, on by default): a hard punch freezes the world for a split
// second as it lands. The game's OWN slow motion (SetSlowMotion 0x330f70, ended by the game's own timer, as the
// Spider-Sense's: spidey_sense.h), never over another one: the game's, or the Spider-Sense's. The rules below are plain
// (tests/hit_stop_test.cpp runs them on a PC against a stand-in for the game's slow motion); the frame's side is in
// tasm2vr.cpp, the game's in spidey_sense.cpp.
#pragma once

#include <cmath>

namespace tvr {

inline constexpr int kHitStopFactor = 20;        // the world's speed in it, percent (SetSlowMotion's r0)
inline constexpr int kHitStopMs = 60;            // its length, real ms (r1): four or five frames at 72 Hz
inline constexpr int kHitStopLeastMs = 20, kHitStopMostMs = 120;  // 1.0.1: the lengths a blow may ask (combat_feel.h stop_ms)
inline constexpr double kHitStopRest = 0.35;     // seconds from one to the next, at least
inline constexpr double kHitStopRestUp = 0.15;   // 1.0.1 (session 87): ... to a longer one than the last (a hard blow right after a
                                                 // firm one keeps its freeze: 1.0.0 gave the firm one none, so it never ate it)
inline constexpr float kHitStopPeak = 3.2f;      // m/s: the haptics' own hard blow
inline constexpr double kHitStopThrown = 0.8;    // a blow that lands this soon after the throw is that punch's (the haptics')
inline constexpr double kHitStopLate = 0.15;     // ... and may prove hard this long after it landed (a punch that goes to the
                                                 // game as it counts lands while its fist still speeds up)
inline constexpr double kHitStopAskFor = 0.10;   // an ask the game has not answered by then is dropped (it stood still)
inline constexpr double kHitStopMost = 0.25;     // a freeze still there this long after it began (the game's timer stood
                                                 // still) is ended

// ---- The frame's side: which of his blows ask for one (once a punch, as its hard clip is felt).
struct PunchNow {
    bool on = false;         // the option on, 3D play
    bool landed = false;     // a blow of his landed this frame
    int hand = -1;           // the hand that last punched or shot a web (-1 none)
    double thrown = -100;    // when
    float peak = 0;          // its stroke's peak so far, m/s (0 for a web)
    // 1.0.1 (item 51, option combat_impact; combat_feel.h stop_ms): the peak that asks for one (a medium blow's too, then its
    // length by its weight), and a heavy blow (a strike circle met, a counter's) asks whatever its speed. As 1.0.0 by default.
    float least = kHitStopPeak;
    bool heavy = false;
    bool sure = false;       // 1.0.1 (session 87): this landing is known to be that throw's (combat_blow.h), however long it took
};
class HitStopPunches {
public:
    bool frame(const PunchNow& p, double now) {
        if (!p.on) {
            m_soft_at = -100;
            return false;
        }
        const double t = now - p.thrown;
        const bool mine = p.hand >= 0 && t >= 0 && (p.sure || t < kHitStopThrown) && p.thrown != m_asked_for;
        if (!mine) return false;
        if (p.landed) m_soft_at = now, m_soft_for = p.thrown;
        const bool hit = m_soft_for == p.thrown && now - m_soft_at >= 0 && now - m_soft_at <= kHitStopLate;
        if (!hit || !(p.heavy || p.peak >= p.least)) return false;
        m_asked_for = p.thrown;
        return true;
    }

private:
    double m_asked_for = -1e9;            // the throw that has had its freeze
    double m_soft_at = -100, m_soft_for = -1e9;  // the last blow that landed, and its throw
};

// ---- The game's side: once a game step, at the entry of the game's slow-motion update (0x331168, before it counts the
// step off its timer).
struct SlowNow {              // the game's slow motion now
    int ms = 0;               // its timer (0x134feec): 0 none, below 0 one that lasts until the game ends it
    int frames = 0;           // its frame count (0x134fee8)
    int factor = 0;           // percent (0x133c294; 0 once ended)
    float clock = 1;          // the game clock's speed (0x1340d78)
};
// Another slow motion than the freeze: any timer (one "until ended" is -1), a frame count, or a clock not at its own speed.
inline bool slow_already(const SlowNow& s) {
    return s.ms != 0 || s.frames != 0 || !(std::fabs(s.clock - 1.0f) < 0.01f);
}

enum class HitStopDo { kNothing, kFreeze, kEnd };  // kFreeze: SetSlowMotion(kHitStopFactor, kHitStopMs, 0); kEnd: 0x3310e0

struct HitStopCount {
    long asked = 0, frozen = 0, ended = 0;                // asked by a hard punch, done, ended by the port before the timer
    long busy = 0, rest = 0, late = 0, blocked = 0;       // left out: another slow motion, too soon, too old, no call made
};

class HitStop {
public:
    bool on() const { return m_on; }  // a freeze begun that has not been seen to end
    // Whether the slow motion the game has is the port's freeze (asked once a step or more, before the update: its timer
    // is less than at the last step's; one the game set since, at the same speed, is not).
    bool running(const SlowNow& s) const {
        return m_on && s.frames == 0 && s.factor == kHitStopFactor && s.ms > 0 && s.ms < m_left;
    }
    // `allowed`: the option on and 3D play (no cutscene, menu or VR options); `asked_at` when a hard punch asked (below 0:
    // none), for how long (`ms`, combat_feel.h stop_ms).
    HitStopDo step(const SlowNow& s, bool allowed, bool can_call, double asked_at, double now, int ms = kHitStopMs) {
        const bool ask = asked_at >= 0;
        if (ask) count.asked++;
        if (m_on) {
            m_on = running(s);  // over, or another's by now
            m_left = s.ms;
        }
        if (m_on) {
            if (ask) count.busy++;
            if (allowed && now - m_at <= kHitStopMost) return HitStopDo::kNothing;
            m_on = false;
            if (!can_call) return HitStopDo::kNothing;
            count.ended++;
            return HitStopDo::kEnd;
        }
        if (!ask || !allowed) return HitStopDo::kNothing;
        if (now - asked_at > kHitStopAskFor) {
            count.late++;
        } else if (slow_already(s)) {
            count.busy++;
        } else if (now - m_at < (ms > m_ms ? kHitStopRestUp : kHitStopRest)) {
            count.rest++;
        } else if (!can_call) {
            count.blocked++;
        } else {
            return HitStopDo::kFreeze;
        }
        return HitStopDo::kNothing;
    }
    // After the call: what the game has now (1.0.1: `ms` the length asked, combat_feel.h stop_ms; 1.0.0's kHitStopMs).
    void began(const SlowNow& s, double now, int ms = kHitStopMs) {
        m_on = s.frames == 0 && s.factor == kHitStopFactor && s.ms == ms;
        m_left = ms;
        m_ms = ms;
        m_at = now;
        if (m_on) count.frozen++;
        else count.blocked++;
    }
    HitStopCount count;

private:
    bool m_on = false;
    int m_left = 0;          // its timer when last seen
    int m_ms = kHitStopMs;   // ... and how long it was asked for
    double m_at = -1e9;      // when the last one began
};

}  // namespace tvr
