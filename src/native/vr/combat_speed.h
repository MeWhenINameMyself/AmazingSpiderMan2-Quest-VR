// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 0.6.5 How fast his blows land (option combat_speed: 0 the game's own, 1 fast, 2 instant; the owner: "a punch or swing
// gesture must land and register as soon as it is made"). Pure logic, no game memory (game_events.cpp reads and writes
// it; tests/combat_speed_test.cpp drives it): the speed his ground attack's clip plays at from the next game step on,
// and the punches thrown that wait for the game to take them.
//
// The game's step (0x2f625c) advances his animation FIRST (the anim component, +0x168), then asks SelectTarget (where
// the port's hook calls this), then runs the state machine (an attack begins there: its enter sets the clip's speed to
// 1.0, or 1.2), then the mover. So a speed chosen here plays in the next step's advance. The advance (the timeline,
// 0x8e2618) fires every event between the old and the new time, in order, however far it goes: a fast start-up still
// fires movestart, moveend, attack and switch one by one: nothing is skipped or forged. The lunge to the enemy is left
// to the game (its speed is worked out from the clip's own time left to moveend, 0x276870, so a clip that runs ahead
// leaves him short): the start-up runs ahead only once he is already within reach of the enemy, or once the lunge is over.
#include <algorithm>
#include <cmath>

namespace combat_speed {

// An attack clip's events, ms from its start at speed 1 (anims/spiderman_anim.bdae, ground_fight_basic_attack_c1..c7);
// sw_end -1: none. The skills as session 25 read them; 0.6.9 (session 62) C2 too, read the same way (its record at 0xd33de8:
// start 458800 ms, end 459767; movestart, moveend, attack, switch, switchend at frames +1, +4, +5, +9, +28 of 30 fps), skill
// 62 = MCAttackType.COMBAT_BASIC_ATTACK_C2 (until then it played at the game's own speed).
struct Clip {
    int skill;
    float movestart, moveend, attack, sw, sw_end, length;
};
constexpr Clip kClips[] = {
    {61, 33, 167, 167, 333, 900, 933},      // C1
    {62, 33, 133, 167, 300, 933, 967},      // C2
    {63, 33, 133, 167, 367, -1, 733},       // C3
    {64, 33, 333, 366, 666, 866, 900},      // C4
    {65, 33, 167, 133, 200, 667, 700},      // C5 (the blow comes before moveend)
    {66, 33, 200, 233, 500, 800, 833},      // C6
    {67, 100, 500, 533, 1033, 1133, 1166},  // C7
};
inline const Clip* clip_of(int skill) {
    for (const Clip& c : kClips)
        if (c.skill == skill) return &c;
    return nullptr;
}
// The clip the game plays is this one: its length (the timeline's end less its start, ms) within kLengthSlack. (C1 933
// and C4 900, C3 733 and C5 700 are 33 ms apart, C2 967 and C1 34: closer than that.)
constexpr float kLengthSlack = 10.0f;
inline bool clip_matches(const Clip& c, float length) {
    return std::isfinite(length) && std::fabs(length - c.length) <= kLengthSlack;
}

struct Now {
    float pos = 0;          // the clip's time, ms from its start
    float dt = 0;           // the game's step, ms (the next one is taken to be as long)
    float left = 0;         // units he still has to lunge to his target (its distance less the game's 100); 0: none
    bool landed = false;    // this attack's blow landed (player +0x574)
    bool waiting = false;   // another punch of his waits for the game
    bool web = false;       // 0.6.9 (inputs O): a web tap of his waits (web_taps.h)
    float since = 0;        // ms since the attack began
    float own = 1;          // the speed the game set for this clip
};

constexpr float kOver = 2.0f;        // ms past an event, so that the step that is to fire it does
constexpr float kMost = 40.0f;       // the clip no faster than this (times its time, a step)
// 0.6.10 (regress64): with a throw waiting, his clip goes on at no more than these, so that the next blow follows the last at a
// pace a man can throw (0.6.9 went at up to kMost: two blows 0.06 s apart, "two punches at the same time"): after a blow that
// landed on to the combo's window (C1: 0.1 s at 36 steps a second), and out of a clip that takes no more (a miss: ~0.15 s)
constexpr float kHurry = 3.0f, kHurryOut = 5.0f;
constexpr float kNear = 60.0f;       // units still to lunge from which a blow lands without the lunge (a fist reaches
                                     // 1.6 m; the game ends a lunge 100 from the enemy)
constexpr float kNearEarly = 50.0f;  // the same for a clip whose blow comes before moveend (C5)
constexpr float kWebWindow = 70.0f;  // 0.6.9: ms past the window's start left for the game to ask for a web combo
constexpr float kComboAsk = 45.0f;   // 0.6.9 (inputs S): the same for a waiting punch's combo (the game asks it in the very
                                     // step the window opens; this leaves it three or four steps)
constexpr float kFastMs = 90.0f;     // "Fast": the blow about this long after the attack began
constexpr float kAfterFast = 1.3f, kAfterInstant = 1.8f;  // after the blow, before the combo's window and after it

// The speed for the coming step (n.own, the game's, when nothing is to change).
inline float plan(int mode, const Clip& c, const Now& n) {
    if (mode <= 0 || !std::isfinite(n.pos) || !std::isfinite(n.left) || !std::isfinite(n.since) ||
        !(n.dt >= 1.0f && n.dt <= 250.0f) || !(n.own > 0.05f && n.own < 5.0f) || n.pos < -1.0f ||
        n.pos > c.length + 50.0f) {
        return n.own;
    }
    // the speed that takes the clip to `t` in one step, never slower than the game's own
    const auto until = [&](float t) { return std::max(n.own, std::clamp((t - n.pos) / n.dt, 0.05f, kMost)); };
    if (n.pos < c.attack) {
        const float near = c.attack < c.moveend ? kNearEarly : kNear;
        if (n.pos < c.moveend && n.left > near) return n.own;  // the game's own lunge brings him in first
        if (mode >= 2 || n.since + n.dt >= kFastMs) return until(c.attack + kOver);
        // Fast: on toward the blow so that it comes about kFastMs after the attack began
        return until(n.pos + (c.attack - kOver - n.pos) * n.dt / (kFastMs - n.since));
    }
    const float after = n.own * (mode >= 2 ? kAfterInstant : kAfterFast);
    if (n.waiting) {
        // landed: on to the point the game takes the next blow (switch); a miss: to the clip's end, where he is free.
        // 0.6.9 (inputs S, the owner: "when i throw a punch, i want it to hit the enemy off the bat"): a punch waiting during
        // his own clip (the miss's recovery, the time after the blow before the window) is taken within a step or two: the
        // clip runs on, every event of it still firing in order. In the window the game's own speed while
        // it may take the punch as the combo; kComboAsk past it unasked (that combo not bought, the chain's last) the clip
        // runs on to its end, where the punch begins a new attack (until 0.6.9 the window and the rest went at the game's
        // speed: C1's ~0.6 s, and the punch was often dropped). Only his own known attack clips come here: a hit taken or a
        // dodge is never sped (game_events.cpp), and one punch is still one attack. 0.6.10: at kHurry / kHurryOut at most.
        const bool window = n.landed && n.pos < c.sw + kComboAsk;
        const float to = window ? c.sw : c.length;
        return n.pos < to ? std::max(after, std::min(until(to + kOver), n.own * (window ? kHurry : kHurryOut))) : n.own;
    }
    if (n.web) {
        // 0.6.9 (inputs O) a web tap: landed, on to the window, where it is a web combo (a few steps there for the game to
        // ask); the window passed unasked (that combo not bought) or a miss: to the clip's end, where it is a web shot
        const float to = n.landed && n.pos < c.sw + kWebWindow ? c.sw : c.length;
        return n.pos < to ? std::max(after, until(to + kOver)) : n.own;
    }
    if (n.landed && n.pos >= c.sw && (c.sw_end < 0 || n.pos < c.sw_end)) return n.own;  // the combo's window: the game's
    return after;
}

// ---- 0.6.10 (regress64; the owner's 0.6.9 test: "I do one throw of a fist, it does two punches at the same time ... one punch,
// one hit"): one throw, one attack.
// What was wrong, read in the game: IsBtnPressed (0x282fb4 -> the HUD button's 0x3452c8) is not "down now" but "a tap that was
// LET GO less than its window ago" (button +0x34 the press's ms <= +0x4c, now - +0x38 < +0x50). A throw reached the game twice:
// the waiting punch the hook answers with, and the pad's X the gesture taps (90 ms; the tutorials and the HUD read it), which
// the game went on remembering after it was up, when the hook let it through. With "Instant" the first blow's combo window
// opens ~0.1 s after the throw, the game still remembered the tap, and the next blow of the chain began from the same throw
// (log 18: C1 at 300.447, C4 at 301.170: the C3 between them had no throw; 7 throws taken, 13 attacks landed).
// Now the attack button, where his attacks ask it, answers for the waiting throw alone; the X button itself is a throw too (one
// press, one attack, as it goes down). Only while a tutorial step waits for a blow does the game read its own button again.
enum ButtonAnswer : int { kAnswerGame = 0, kAnswerYes = 1, kAnswerNo = 2 };
inline int button_answer(bool waiting, bool tutorial) {
    if (waiting) return kAnswerYes;
    return tutorial ? kAnswerGame : kAnswerNo;
}
// The game's own reading of its button, as 0x3452c8 has it (ms): for the log (a remembered tap refused) and the test.
inline bool tap_remembered(float press_ms, float since_up_ms, float most_ms, float window_ms) {
    return press_ms <= most_ms && since_up_ms >= 0 && since_up_ms < window_ms;
}

// The attacks the attack button begins (the fight's graph, MCCombat: every state behind IsCombatMeleeTriggered or
// IsCombatMeleeComboTriggered): the chain C1..C7, the web mixes' blows (D7, E5, E6, G7), the ones in the air. Nothing else (a
// hit taken, a dodge, a counter, the fight's first leap, a web) takes a throw: it waits for them to end.
inline bool by_attack_button(int skill) {
    return clip_of(skill) != nullptr || skill == 27 || (skill >= 29 && skill <= 35) || (skill >= 71 && skill <= 73) || skill == 77;
}
// An attack that begins takes the waiting throw: any of the chain; another one only if the button was just answered for it (the
// blows in the air follow one another by themselves: the leap to the enemy, then the blow).
constexpr long kAnsweredSteps = 3;  // game steps from the answer to the attack it begins (the graph passes a state or two)
inline bool takes_throw(int skill, long steps_since_answer) {
    return clip_of(skill) != nullptr || (by_attack_button(skill) && steps_since_answer >= 0 && steps_since_answer <= kAnsweredSteps);
}

enum From : int { kFromNone = -1, kFromLeft = 0, kFromRight = 1, kFromButton = 2 };  // what a throw was made by
inline const char* from_text(int from) {
    return from == kFromLeft ? "the left fist" : from == kFromRight ? "the right fist" : from == kFromButton ? "the X button" : "nothing";
}

// The throw made and not yet taken by the game: ONE at most, the newest (0.6.10; two until 0.6.9: after a hit taken they came
// out 0.2 s apart, the first 0.7 s after its throw). It waits for his own clip to let the next blow in (a few steps: plan()), a
// hit taken or a dodge to end; kMostWait from the throw it is gone, whatever the game did, so nothing hits after he has stopped.
// 0.6.9 (inputs C/H): its kKeep counts only while the game could take it (`busy` off: the caller's, each game step).
struct Waiting {
    static constexpr double kKeep = 0.4;      // s the game could have taken it and did not
    static constexpr double kMostWait = 0.7;  // s from the throw, however busy the game was
    enum Why : int { kWhyNone = 0, kWhyReady = 1, kWhyMost = 2, kWhyNewer = 3 };
    struct Drop {
        int why = kWhyNone;
        double waited = 0;  // s from the throw
        double ready = 0;   // s of that the game could have taken it
    };
    double at = 0;
    double ready = 0;
    int from = kFromNone;
    int n = 0;          // 0 or 1
    bool busy = false;  // the game cannot take a punch now (an attack clip outside its combo window, another combat state)
    double mark = -1;   // the last time the waiting punch was aged
    long thrown = 0, taken = 0, late = 0, newer = 0;
    long late_ready = 0, late_busy = 0;  // 0.6.9: of `late`, why
    // 0.6.9: the last drops, for the log (the caller takes them)
    Drop drops[8];
    long dropped = 0;  // drops ever (drops[dropped % 8] the next)
    void note(int why, double waited, double ready_s) {
        drops[dropped % 8] = Drop{why, waited, ready_s};
        dropped++;
    }
    // the waiting punch aged by the time since the last mark while the game could take it
    void tick(double now) {
        if (mark >= 0 && !busy && now > mark && n > 0) ready += now - std::max(mark, at);
        mark = now;
    }
    void set_busy(double now, bool b) {
        tick(now);
        busy = b;
    }
    void drop_old(double now) {
        tick(now);
        if (n == 0 || !(ready > kKeep || now - at > kMostWait)) return;
        const bool most = !(ready > kKeep);
        note(most ? kWhyMost : kWhyReady, now - at, ready);
        (most ? late_busy : late_ready)++;
        late++;
        n = 0;
    }
    void push(double now, int by = kFromNone) {
        drop_old(now);
        thrown++;
        if (n > 0) {  // (he throws faster than the game takes them: the newest is the one he means)
            newer++;
            note(kWhyNewer, now - at, ready);
        }
        at = now;
        ready = 0;
        from = by;
        n = 1;
    }
    // seconds it waited, or -1 with none waiting
    double take(double now) {
        drop_old(now);
        if (n == 0) return -1;
        last_ready = ready;
        last_from = from;
        n = 0;
        taken++;
        return now - at;
    }
    double last_ready = 0;       // 0.6.9 (inputs S): of the punch take() gave last, the s the game could have taken it
    int last_from = kFromNone;   // 0.6.10: ... and what threw it
    void clear() { n = 0; }
};

// 0.6.10: each attack of the button's as it begins, for the log: which throw began it, or none (the game's own: the leap that
// opens a fight keeps a press, player+0x528).
struct Began {
    int skill = -1;
    int from = kFromNone;
    double waited = -1, ready = 0;  // s from the throw; of that, the game free to take it; -1: no throw
    // 1.0.1 (session 87, combat_blow.h): when it began (steady clock, s), and whether it is another state than the attack
    // button's (a counter, a web, the finisher; every one with the game's own pace): noted for whose blow lands, not logged
    double at = 0;
    bool other = false;
};
struct Begins {
    Began list[8];
    long n = 0;  // ever (list[n % 8] the next)
    long thrown = 0, none = 0;  // by a throw, by none
    void note(const Began& b) {
        list[n % 8] = b;
        n++;
        if (!b.other) (b.waited >= 0 ? thrown : none)++;
    }
};

inline const char* drop_why(int why) {
    return why == Waiting::kWhyReady ? "the game could take it for 0.4 s and did not ask for an attack"
           : why == Waiting::kWhyMost ? "0.7 s after the throw (his attack, a hit or a dodge ran all that time)"
           : why == Waiting::kWhyNewer ? "he threw another before the game could take it (the newest is the one that lands)"
                                       : "cleared";
}

}  // namespace combat_speed
