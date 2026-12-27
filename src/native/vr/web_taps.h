// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 0.6.9 (inputs O) Webs from the trigger in a fight (option web_taps, On; the owner: "when in combat ... quickly tapping /
// rapidly tapping the web trigger will shoot webs at the enemies"). Pure logic, no game memory (game_events.cpp and
// tasm2vr.cpp feed it; tests/web_taps_test.cpp drives it): when he is in a fight, what a tap of a trigger is, and the taps
// that wait for the game to take them.
//
// The game's web shot (read from its graph and its event handler, 0x2f1f38): B while he stands or walks begins the attack
// MCLanuchBullet (skill 21, a clip of 266 ms), which throws TWO web balls, each flying to the target he has as it leaves: one at 100 ms,
// one at 233 ms. B in the window of a blow that landed begins a web combo (skills 68-70, 74-76: those he has bought). At any other
// moment B is asked by nobody, so until 0.6.8 a tap during a shot, a punch, a hit taken was lost; two hands shared the one B.
//
// So: every tap is kept, one a hand, until the game takes it: a web shot, the second ball of the shot that runs (a tap made during it: that
// ball leaves the tapping hand, at what it points at), or a web combo. Nothing is fired the game would not fire: its balls, its damage, its pace.
#include <algorithm>
#include <cmath>

namespace web_taps {

// ---- the fight: the game's own combat states begin it at once; between his blows the game passes through plain states (its
// idle trick for 3 s, the run to a stop, the start of a shot, a fall after an air attack), which were no fight until 0.6.8:
// the trigger was a swing web in them. Now it goes on as long as the game's own flag (IsMCInCombat, player+0x30c bit 0) says
// so, and ends as that flag goes, or as he leaves: a jump, a swing, a wall.
constexpr int kTypeFirst = 0x27, kTypeLast = 0x35;  // the game's combat states (report_controls)
inline bool combat_type(int t) { return t >= kTypeFirst && t <= kTypeLast; }
// states that say nothing by themselves: the plain one, the flight of an air attack's end (both in the combat graph too), unread
inline bool plain_type(int t) { return t == 0x01 || t == 0x3d || t < 0; }

struct FightNow {
    bool play = false;  // the game's play in 3D (no menu, no cutscene): elsewhere the fight stands still
    int flag = -1;      // the game's own word that he is in a fight: 1, 0; -1 not read
    int type = -1;      // his state's type (player_move_type; -1 not read)
};

struct FightLatch {
    static constexpr double kPlainMost = 4.5;  // s in plain states with the game's flag on (its idle trick is 3 s long)
    static constexpr double kFlagOff = 0.40;   // ... with the flag off, or not read
    static constexpr double kMovedOut = 0.15;  // s in a jump, a swing, a run, on a wall: he left it
    enum Why : int { kNone = 0, kOver = 1, kLeft = 2, kLong = 3 };
    bool on = false;
    int why = kNone;       // of the last end
    double last = -10;     // last seen in a combat state
    double since = 0;      // this fight's begin
    long begins = 0, ends = 0;
    long bridged = 0;      // steps between blows kept in it that 0.6.8 took for no fight
    bool step(const FightNow& n, double now) {
        if (!n.play) {
            if (on) last = now;
            return false;
        }
        if (combat_type(n.type)) {
            if (!on) {
                on = true;
                since = now;
                begins++;
            }
            last = now;
            return true;
        }
        if (!on) return false;
        const bool plain = plain_type(n.type);
        const double most = !plain ? kMovedOut : n.flag == 1 ? kPlainMost : kFlagOff;
        if (now - last > most) {
            on = false;
            ends++;
            why = !plain && n.flag != 0 ? kLeft : n.flag == 1 ? kLong : kOver;
            return false;
        }
        bridged++;
        return true;
    }
};
inline const char* fight_end(int why) {
    return why == FightLatch::kLeft ? "he left it (a jump, a swing, a wall)"
           : why == FightLatch::kLong ? "no combat state of his for 4.5 s"
                                      : "the game says it is over (the enemies down or left behind)";
}

// ---- a tap: a fast finger does not let the trigger all the way out, so a pull counts again once it has come back to about
// half of where it was (or below 0.3, the trigger let go, as everywhere) and goes down by a fifth of its travel
struct Trigger {
    static constexpr float kPull = 0.55f, kOut = 0.30f, kBack = 0.55f, kAgain = 0.20f;
    bool down = false;
    float ext = 0;  // down: the farthest it was pulled; up: the farthest it came out
    // the pull's first frame
    bool step(float v) {
        if (!std::isfinite(v)) return false;
        if (down) {
            ext = std::max(ext, v);
            if (v < kOut || v < kBack * ext) {
                down = false;
                ext = v;
            }
            return false;
        }
        ext = std::min(ext, v);
        if (v > kPull && v > ext + kAgain) {
            down = true;
            ext = v;
            return true;
        }
        return false;
    }
};
constexpr double kHold = 0.30;  // a trigger down longer than this is a hold (the seal), not a tap

// ---- the taps that wait, one a hand
constexpr int kBallSkill = 21;       // WEB_SHOOT_SILK_BULLET: the web balls
constexpr float kBallLength = 266.7f;  // ms, its clip; its balls at:
constexpr float kBall1 = 100.0f, kBall2 = 233.0f;
// 1.0.1 (item 99): when a web shot begins a web combo: the game asks its web button for one only while a blow of his has landed, that clip's
// window is open and the combo is bought. A clip it was asked in once has one from the moment its blow lands (a tap waits for the window).
struct ComboWindow {
    static constexpr double kSince = 0.06;   // s since it was asked last (it asks every step of the window)
    unsigned long long has[2] = {0, 0};      // the clips (skills 0..127) it was asked in
    int skill = -1;                          // the attack that runs
    bool to_come = false;                    // ... its blow landed and its window is not over
    double asked_at = -10, step_at = -10;
    long asks = 0;
    void asked(int s, double now) {
        asks++, asked_at = now;
        if (s >= 0 && s < 128) has[s / 64] |= 1ull << (s % 64);
    }
    void step(int s, bool lands, double now) { skill = s, to_come = lands, step_at = now; }
    bool open(double now) const {
        if (now - step_at > 0.25) return false;  // (no step of the game's: a pause, the fight over)
        if (skill > 0 && now - asked_at >= 0 && now - asked_at < kSince) return true;
        return to_come && skill >= 0 && skill < 128 && (has[skill / 64] >> (skill % 64) & 1ull) != 0;
    }
};
inline bool web_combo(int skill) { return (skill >= 68 && skill <= 70) || (skill >= 74 && skill <= 76); }  // D4 D5 D6, E7 F6 F7

enum Why : int {
    kTaken = 0,
    kOne,      // one of that hand's waits already
    kHeld,     // held past a tap: the hold's (the seal)
    kUnasked,  // the game could take it and did not: no enemy it would shoot at
    kBusy,     // a blow, a hit or a dodge ran all the time it was kept
    kEnded,    // the fight ended
    kFist,     // the hand was a fist
    kScreen,   // the trigger was the screen's (the pointer), a tap circle's, the photo's, a web point's
    kWhys
};
inline const char* why_text(int w) {
    return w == kOne       ? "one of that hand's waited already"
           : w == kHeld    ? "held: a hold is the seal, not a tap"
           : w == kUnasked ? "the game could shoot and did not ask: no enemy it would take"
           : w == kBusy    ? "his blow, a hit or a dodge ran for all of its 0.6 s"
           : w == kEnded   ? "the fight ended"
           : w == kFist    ? "that hand was a fist"
           : w == kScreen  ? "the trigger was the screen's then"
                           : "taken";
}

struct Taps {
    static constexpr double kKeep = 0.35;  // s the game could have taken it and did not
    static constexpr double kMost = 0.60;  // s from the tap whatever: never a web long after he has stopped
    struct Ask {
        bool on = false;
        bool aimed = false;  // the game's target was set by that hand's line since the tap
        bool heard = false;  // 1.0.1 (item 77): its pull shot a long web that was heard, let go at once (web_hold.h)
        double at = 0, ready = 0;
    };
    struct Drop {
        int hand = 0, why = 0;
        double waited = 0;
    };
    Ask ask[2];
    bool busy = false;  // the game asks for no web now (an attack outside its window, a hit, a dodge)
    double mark = -1;
    bool shot = false;   // the web balls' clip runs
    int shot_hand = -1;  // ... begun by this hand's tap (-1: by the B button)
    int balls = 0;       // ... balls out
    // 1.0.1 (item 77, one pull is heard once): the web shot (or the web combo) that runs was asked for by a pull heard already: the
    // game's sounds of its web are left out. A second ball that is another tap's has its own; of a combo, its first web's only.
    static constexpr double kSameWeb = 0.12;  // s: the game sounds one web of a combo twice (F6: 300 and 333 ms)
    enum Quiet : int { kSounds = 0, kShotQuiet = 1, kComboQuiet = 2 };
    int quiet = kSounds;
    bool took_heard = false;  // of the last taken
    double quiet_at = -1;     // a combo's web: its first sound left out
    long hushed = 0;
    long taps[2] = {0, 0};
    long shots = 0, combos = 0, seconds = 0, kept = 0;  // taken: by a shot begun, a web combo, a shot's second ball; kept > 0.1 s
    long refused[kWhys] = {};
    double wait_sum = 0, wait_most = 0;
    Drop drops[8];
    long dropped = 0;

    void refuse(int h, int why, double waited) {
        refused[why]++;
        drops[dropped % 8] = Drop{h, why, waited};
        dropped++;
    }
    void lose(int h, int why, double now) {
        if (!ask[h].on) return;
        refuse(h, why, now - ask[h].at);
        ask[h] = Ask{};
    }
    void tick(double now) {
        if (mark >= 0 && !busy && now > mark) {
            for (Ask& a : ask)
                if (a.on) a.ready += now - mark;
        }
        mark = now;
        for (int h = 0; h < 2; h++) {
            if (!ask[h].on) continue;
            if (ask[h].ready > kKeep) lose(h, kUnasked, now);
            else if (now - ask[h].at > kMost) lose(h, busy ? kBusy : kUnasked, now);
        }
    }
    void set_busy(double now, bool b) {
        tick(now);
        busy = b;
    }
    void tap(int h, double now, bool heard = false) {
        tick(now);
        taps[h]++;
        if (ask[h].on) {
            refuse(h, kOne, 0);
            return;
        }
        ask[h].on = true;
        ask[h].aimed = false;
        ask[h].heard = heard;
        ask[h].at = now;
        ask[h].ready = 0;
    }
    void held(int h, double now) { lose(h, kHeld, now); }
    void over(double now) {
        for (int h = 0; h < 2; h++) lose(h, kEnded, now);
        quiet = kSounds;
        shot = false;
        shot_hand = -1;
        balls = 0;
    }
    bool waiting() const { return ask[0].on || ask[1].on; }
    int oldest() const {
        if (ask[0].on && ask[1].on) return ask[0].at <= ask[1].at ? 0 : 1;
        return ask[0].on ? 0 : ask[1].on ? 1 : -1;
    }
    // The hand whose line the game's target is to be now: of the ball that leaves next (-1: none of these)
    int aim_hand() const {
        if (shot && (balls == 0 || !waiting())) return shot_hand;
        return oldest();
    }
    void aimed(int h) {
        if (h >= 0 && h < 2) ask[h].aimed = true;
    }
    int take(double now) {
        tick(now);
        const int h = oldest();
        if (h < 0) return -1;
        const double w = now - ask[h].at;
        if (w > 0.1) kept++;
        wait_sum += w;
        wait_most = std::max(wait_most, w);
        took_heard = ask[h].heard;
        ask[h] = Ask{};
        return h;
    }
    // An attack of his begins
    void begin(int skill, double now) {
        shot = skill == kBallSkill;
        balls = 0;
        shot_hand = -1;
        quiet = kSounds;
        quiet_at = -1;
        if (shot) {
            shot_hand = take(now);
            shots += shot_hand >= 0 ? 1 : 0;
            if (shot_hand >= 0 && took_heard) quiet = kShotQuiet;
        } else if (web_combo(skill)) {
            const bool taken = take(now) >= 0;
            combos += taken ? 1 : 0;
            if (taken && took_heard) quiet = kComboQuiet;
        }
    }
    // The game sounds a web of his now: true = left out, that pull's web was heard as he pulled
    bool hush(double now) {
        if (quiet == kSounds) return false;
        if (quiet == kComboQuiet) {
            if (quiet_at < 0) quiet_at = now;
            if (now - quiet_at > kSameWeb) {
                quiet = kSounds;
                return false;
            }
        }
        hushed++;
        return true;
    }
    void end() {
        quiet = kSounds;
        shot = false;
        shot_hand = -1;
        balls = 0;
    }
    // A ball of the clip leaves now: the hand it is to leave from (-1: the game's own)
    int ball(double now) {
        if (!shot) return -1;
        balls++;
        if (balls >= 2 && shot_hand >= 0) {
            const int h = oldest();
            if (h >= 0 && ask[h].aimed) {  // (its target is that hand's already; else it stays for the next shot)
                take(now);
                seconds++;
                shot_hand = h;
                quiet = took_heard ? kShotQuiet : kSounds;  // (this ball is that tap's: its own sound)
            }
        }
        return shot_hand;
    }
};

// The clip of the balls so that the first leaves at once (option combat_speed "instant", as his blows do) while the pace stays the game's: on to the
// first ball in one step, then just slow enough that the second leaves, and the clip ends, when the game's own would.
inline float ball_speed(int mode, float pos, float dt, float since, float own) {
    if (mode < 2 || !std::isfinite(pos) || !(dt >= 1.0f && dt <= 250.0f) || !(own > 0.05f && own < 5.0f) || pos < -1.0f || pos > kBallLength) return own;
    if (pos < kBall1) return std::max(own, std::min((kBall1 + 2.0f - pos) / dt, 40.0f));
    const float left_game = kBallLength - since * own;  // what is left of the game's own clip, ms at its speed
    const float left = kBallLength - pos;
    if (left_game <= dt * own || left <= 0) return own;
    return std::min(own, own * left / left_game);
}

// The nearest of the enemies ahead, where the tapping hand's line meets none: within `half` radians of the way `dir` (flat: up
// and down does not count) and `most` units; -1 none.
inline int nearest_ahead(const float from[3], const float dir[3], const float (*pts)[3], int n, float half, float most) {
    const float dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    if (!(dl > 1e-3f) || pts == nullptr) return -1;
    int best = -1;
    float best_d = 0;
    for (int i = 0; i < n; i++) {
        const float x = pts[i][0] - from[0], y = pts[i][1] - from[1], z = pts[i][2] - from[2];
        const float flat = std::sqrt(x * x + y * y), d = std::sqrt(flat * flat + z * z);
        if (!std::isfinite(d) || d > most) continue;
        if (flat > 30.0f && (x * dir[0] + y * dir[1]) / (flat * dl) < std::cos(half)) continue;
        if (best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

}  // namespace web_taps
