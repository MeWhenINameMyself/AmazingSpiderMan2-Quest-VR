// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 35; the owner: "the web kind of gets stuck in certain moments ... in combat ... in dialogue ...
// it didn't really go away even after I shot a web"; players: "webs rendering in random directions unprompted"). On the PC:
// the real web_line_life.h in a model of the game's web lines as its update 0x2c313c runs them (state 1 until its "start"
// clip is over, 2 while it is his swing line, 3 until its "end" clip is over, then 0; the pool's shot shows it, W+0x14c bit 0)
// and of the port's rule for a strand from his wrist (tasm2vr.cpp web_strands: a line in state 1 or 2, as
// engine_camera_web_line gives it). 1.0.0's rule (any line in state 1 or 2) beside 1.0.1's on the same steps.
// Build and run: python -I tools/test_web_line_life.py. Exit 0 when every case holds.
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <initializer_list>

#include "vr/web_line_life.h"

using namespace web_line_life;

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* fmt, ...) {
    g_checks++;
    if (ok) return;
    g_failed++;
    if (g_failed > 40) return;
    va_list ap;
    va_start(ap, fmt);
    std::printf("FAIL: ");
    std::vprintf(fmt, ap);
    std::printf("\n");
    va_end(ap);
}

// One web line of the game's (0x2c313c): its state, its clip, whether the game shows it.
struct GameLine {
    std::uint32_t web = 0;
    int state = 0;
    bool shown = false;
    bool clip_runs = true;  // false: its clip's controller stands still (the line stuck)
    double clip_left = 0;
    double end_len = 0.4;

    void shoot(double start_len) {  // the pool 0x2eedfc: reset, "start", shown
        state = 1;
        shown = true;
        clip_left = start_len;
    }
    // one update; `his`: the line is player +0x420 / +0x424
    void update(double dt, bool his) {
        if (state == 1) {
            if (clip_runs) clip_left -= dt;
            if (clip_left <= 0) state = 2;  // "idle", "ev_mc_web_tension"
        } else if (state == 2) {
            if (!his) {
                state = 3;  // "end"
                clip_left = end_len;
            }
        } else if (state == 3) {
            if (clip_runs) clip_left -= dt;
            if (clip_left <= 0) {
                state = 0;  // back in the pool (put away: hidden)
                shown = false;
            }
        }
    }
};

// The port's view of one hand: 1.0.0's strand (state 1 or 2) and 1.0.1's (the same, only while web_line_life says drawn).
struct Port {
    Lives lives;
    long old_drawn = 0, new_drawn = 0, steps = 0;
    bool last_new = false, last_old = false;
    void see(const GameLine& l, bool his, double now) {
        steps++;
        last_old = last_new = false;
        if (l.state < 1 || l.state > 3) return;  // (note_web_line: state 1..3 only)
        const Why why = lives.step(l.web, l.state, his, l.shown, now);
        const bool strand_state = l.state <= 2;  // (web_strands)
        last_old = strand_state;
        last_new = strand_state && why == Why::kDrawn;
        old_drawn += last_old ? 1 : 0;
        new_drawn += last_new ? 1 : 0;
    }
};

constexpr double kStep = 1.0 / 30.0;  // the game's steps (his logs: 278-310 a 10 s)

// A normal shot, flown, held while `hold` seconds as his swing line (0: a combat web, not his), then let go: the strand is
// drawn on exactly the steps 1.0.0 drew it.
void normal_shots() {
    int cases = 0;
    for (double start = 0.10; start <= 0.70; start += 0.15) {
        for (double hold : {0.0, 0.3, 1.0, 4.0, 30.0}) {
            for (double gap : {0.0, 0.05, 0.5}) {  // (the next shot right after, or later)
                GameLine l;
                l.web = 0x1000;
                Port p;
                double t = 100.0;
                for (int shot = 0; shot < 3; shot++) {
                    l.shoot(start);
                    const bool his_line = hold > 0;
                    double held = 0;
                    for (int k = 0; k < 4000 && l.state != 0; k++) {
                        t += kStep;
                        if (l.state == 2) held += kStep;
                        const bool his = his_line && held < hold;
                        l.update(kStep, his);
                        p.see(l, his, t);
                        check(p.last_new == p.last_old, "a normal shot (start %.2f s, held %.1f s, shot %d) drawn %d, 1.0.0 drew %d",
                              start, hold, shot, p.last_new, p.last_old);
                    }
                    t += gap;
                }
                check(p.old_drawn == p.new_drawn && p.new_drawn > 0, "normal shots drawn %ld steps, 1.0.0 %ld", p.new_drawn,
                      p.old_drawn);
                cases++;
            }
        }
    }
    std::printf("normal shots, swing holds up to 30 s, combat webs: %d cases drawn exactly as 1.0.0\n", cases);
}

// The player's log (vr_log (1).txt 865-1066 s): a line of his left hand stuck flying (its clip stands still), shown, then hidden
// by the game, for three minutes, while he climbs, runs and swings with his other webs. 1.0.0 drew it all along.
void stuck_flying() {
    for (double start : {0.2, 0.5, 0.68}) {
        GameLine l;
        l.web = 0x2000;
        Port p;
        double t = 50.0;
        l.shoot(start);
        l.clip_runs = false;
        long new_after = 0, old_after = 0, after = 0;
        for (int k = 0; k < static_cast<int>(180.0 / kStep); k++) {
            t += kStep;
            if (k == static_cast<int>(30.0 / kStep)) l.shown = false;  // the game hides it (895 s on in his log)
            l.update(kStep, false);
            p.see(l, false, t);
            if (k * kStep > kFlyMost + 2 * kStep) {
                after++;
                new_after += p.last_new ? 1 : 0;
                old_after += p.last_old ? 1 : 0;
            }
        }
        check(new_after == 0, "a stuck flying line (start %.2f s) still drawn %ld of %ld steps past %.1f s", start, new_after, after,
              kFlyMost);
        check(old_after == after, "1.0.0 drew the stuck line %ld of %ld steps (the player's log: nearly every frame)", old_after,
              after);
        check(p.new_drawn * kStep <= kFlyMost + 2 * kStep, "a stuck line drawn %.2f s in all (at most %.1f)", p.new_drawn * kStep,
              kFlyMost);
        // the pool shoots it anew and its clip runs again: drawn from its first update, flown, held, gone, as any shot
        l.clip_runs = true;
        l.shoot(start);
        int seen = 0, first = -1;
        for (int k = 0; k < 600 && l.state != 0; k++) {
            t += kStep;
            const bool his = k * kStep < start + 1.0;
            l.update(kStep, his);
            p.see(l, his, t);
            if (p.last_new && first < 0) first = k;
            seen += p.last_new ? 1 : 0;
            check(p.last_new == p.last_old, "the line shot anew after it was stuck: drawn %d, as a shot %d (step %d)", p.last_new,
                  p.last_old, k);
        }
        check(first == 0 && seen > 0, "the line shot anew drawn from step %d (%d steps)", first, seen);
    }
    std::printf("a line stuck flying for 3 minutes (shown, then hidden by the game): drawn at most %.1f s, 1.0.0 all along; "
                "shot anew it is a web again from its first update\n", kFlyMost);
}

// Stuck while VISIBLE and shot anew without the game hiding it between: the new clip runs, it holds, it is drawn again.
void stuck_visible_reshot() {
    GameLine l;
    l.web = 0x2100;
    Port p;
    double t = 10.0;
    l.shoot(0.4);
    l.clip_runs = false;
    for (int k = 0; k < 900; k++) {
        t += kStep;
        l.update(kStep, false);
        p.see(l, false, t);
    }
    check(!p.last_new, "a visible stuck line still drawn after 30 s");
    l.clip_runs = true;
    l.shoot(0.4);  // (state 1 again: the port cannot tell the new flight from the old one; drawn from its hold)
    bool held_drawn = false;
    for (int k = 0; k < 120; k++) {
        t += kStep;
        l.update(kStep, true);
        p.see(l, true, t);
        if (l.state == 2) held_drawn = held_drawn || p.last_new;
    }
    check(held_drawn, "a visible stuck line shot anew: its hold not drawn");
    std::printf("a visible stuck line shot anew: drawn again from its hold\n");
}

// The game holds its play mid-flight and mid-hold (no updates; the pause menu, a tutorial card, 100 s): never aged by it.
void held_play() {
    for (double pause : {0.3, 5.0, 100.0}) {
        GameLine l;
        l.web = 0x3000;
        Port p;
        double t = 0;
        l.shoot(0.6);
        int k = 0;
        for (; k < 9; k++) {  // 0.3 s of its flight
            t += kStep;
            l.update(kStep, true);
            p.see(l, true, t);
        }
        t += pause;  // no updates
        for (; k < 400 && l.state != 0; k++) {
            t += kStep;
            const bool his = k < 200;
            l.update(kStep, his);
            p.see(l, his, t);
            check(p.last_new == p.last_old, "after the game held its play %.1f s: drawn %d, 1.0.0 %d (step %d, state %d)", pause,
                  p.last_new, p.last_old, k, l.state);
            if (k == 100) t += pause;  // and again while it holds
        }
    }
    std::printf("the game holding its play up to 100 s mid-flight and mid-hold: drawn as 1.0.0 (a pause never ages a line)\n");
}

// A line the game hides while it flies (its own hide, then put away): never drawn while hidden; shown again = a new shot.
void hidden_lines() {
    GameLine l;
    l.web = 0x4000;
    Port p;
    double t = 0;
    l.shoot(0.5);
    l.clip_runs = false;
    l.shown = false;
    for (int k = 0; k < 3000; k++) {
        t += kStep;
        l.update(kStep, false);
        p.see(l, false, t);
        check(!p.last_new, "a hidden line drawn (step %d)", k);
    }
    check(p.old_drawn == 3000, "1.0.0 drew the hidden line %ld of 3000 steps", p.old_drawn);
    l.clip_runs = true;
    l.shoot(0.5);
    t += kStep;
    l.update(kStep, true);
    p.see(l, true, t);
    check(p.last_new, "a hidden line shot anew (shown) not drawn at once");
    std::printf("a line the game hides: never drawn (1.0.0: every step); shown again by a shot: drawn at once\n");
}

// A held line that is no swing line of his and stays held (an owner the update keeps it for: its +0x110 0): a moment at most.
void held_not_his() {
    GameLine l;
    l.web = 0x5000;
    Port p;
    double t = 0;
    l.shoot(0.3);
    long drawn_held = 0;
    for (int k = 0; k < 1800; k++) {
        t += kStep;
        l.update(kStep, true);  // (kept at 2 by the model as if his ...)
        const Why why = p.lives.step(l.web, l.state, false, l.shown, t);  // (... but no swing line of his)
        if (l.state == 2 && why == Why::kDrawn) drawn_held++;
    }
    check(drawn_held * kStep <= kHeldNotHisMost + 2 * kStep, "a held line that is not his drawn %.2f s", drawn_held * kStep);
    // his swing line held 60 s (the game's own swing style, R2 held): drawn all along
    GameLine s;
    s.web = 0x5100;
    Port q;
    s.shoot(0.4);
    long held = 0, drawn = 0;
    for (int k = 0; k < 1800; k++) {
        t += kStep;
        s.update(kStep, true);
        q.see(s, true, t);
        if (s.state == 2) {
            held++;
            drawn += q.last_new ? 1 : 0;
        }
    }
    check(held > 1700 && drawn == held, "his swing line held %ld steps, drawn %ld", held, drawn);
    std::printf("a held line not his: at most %.1f s; his swing line held 60 s: drawn all along\n", kHeldNotHisMost);
}

// Two lines of one hand in turn (the last one going as the next is shot; a stuck one beside new shots): each its own.
void two_lines_one_hand() {
    GameLine stuck, live;
    stuck.web = 0x6000;
    live.web = 0x6100;
    Port p;
    double t = 0;
    stuck.shoot(0.5);
    stuck.clip_runs = false;
    long stuck_drawn_late = 0, live_mismatch = 0;
    for (int k = 0; k < 3000; k++) {
        t += kStep;
        if (k % 45 == 0) live.shoot(0.3);
        const bool his = live.state != 0 && (k % 45) < 30;
        stuck.update(kStep, false);
        live.update(kStep, his);
        p.see(stuck, false, t);
        if (k * kStep > kFlyMost + 2 * kStep && p.last_new) stuck_drawn_late++;
        p.see(live, his, t);
        if (live.state != 0 && p.last_new != p.last_old) live_mismatch++;
    }
    check(stuck_drawn_late == 0, "a stuck line beside new shots of that hand drawn %ld steps", stuck_drawn_late);
    check(live_mismatch == 0, "the new shots beside a stuck line drawn unlike 1.0.0 in %ld steps", live_mismatch);
    std::printf("two lines of one hand: the stuck one never again, the new shots as ever\n");
}

// A line stuck going (its "end" clip stands still): no web of his past kGoingMost (the depth and the hand read it).
void stuck_going() {
    GameLine l;
    l.web = 0x7000;
    Port p;
    double t = 0;
    l.shoot(0.3);
    bool late = false;
    Why why = Why::kDrawn;
    for (int k = 0; k < 600; k++) {
        t += kStep;
        if (l.state == 3) l.clip_runs = false;
        l.update(kStep, k < 20);
        if (l.state >= 1) why = p.lives.step(l.web, l.state, k < 20, l.shown, t);
        if (l.state == 3 && k > 20 + static_cast<int>((kGoingMost + 0.1) / kStep)) late = late || why == Why::kDrawn;
    }
    check(!late && why == Why::kGoingTooLong, "a line stuck going still counted (%s)", why_text(why));
    std::printf("a line stuck going: none of his past %.1f s\n", kGoingMost);
}

// A web of his own (Physics) as the motion and the port keep it: shot (the trigger holds it), held, stood with, let go by the
// trigger (the port lets it go the same frame), handed to the other hand's grip; and one whose let-go was lost.
void his_own_webs() {
    struct Web {
        bool live = false, by_grip = false;
    };
    long orphans = 0;
    // every way the port's own rules end a web: the guard never acts
    for (int way = 0; way < 4; way++) {
        Web w;
        bool out = false;
        for (int k = 0; k < 400; k++) {
            if (k == 10) out = true;                  // the trigger: a shot (the motion's web out)
            if (k == 11) w.live = true;               // the port shoots it (phys_webs_frame, after the guard)
            if (way == 0 && k == 200) out = w.live = false;  // the trigger let go: web_let_go lets it go that frame
            if (way == 1 && k == 200) out = w.live = false;  // a fight, out of play, a menu: the same
            if (way == 2 && k == 200) {                       // handed to the other hand's grip: that hand's web now
                out = false;
                w.by_grip = true;
            }
            if (way == 2 && k == 300) w.live = w.by_grip = false;  // its grip let go
            if (way == 3 && k == 150) w.live = false;              // the port cut it (landed, thrown out): the motion follows
            if (way == 3 && k == 151) out = false;
            if (his_web_orphaned(w.live, w.by_grip, out)) orphans++;
        }
    }
    check(orphans == 0, "the guard acted %ld times on webs the port's own rules end", orphans);
    // a web live with no trigger and no grip on it (a let-go lost): let go at once (1.0.0 kept it till he was 65 m away)
    check(his_web_orphaned(true, false, false), "a web with no trigger and no grip kept");
    check(!his_web_orphaned(true, true, false) && !his_web_orphaned(true, false, true) && !his_web_orphaned(false, false, false),
          "a web held by a trigger or a grip, or none, counted as left");
    std::printf("his own webs: the guard never acts on a web his trigger or grip holds; one with neither lets go at once\n");
}

}  // namespace

// 1.0.2 (his video 0:46.4 to 0:46.8): the left hand zips where he looks and its web lets go; the game swings on for 0.43 s from the
// right hand, its line held: no strand from the right hand, which has shot nothing. In the game's own swing style its line is his web.
void no_lone_line() {
    struct Moment { bool left_out, right_out; bool left_drawn, right_drawn; };
    const Moment physics[] = {{true, false, true, false}, {false, false, false, false}, {false, true, false, true}, {true, true, true, true}};
    for (const Moment& m : physics) {
        check(game_line_drawn(true, m.left_out) == m.left_drawn, "Physics: the left hand's line only with a web of his there");
        check(game_line_drawn(true, m.right_out) == m.right_drawn, "Physics: the right hand's line only with a web of his there");
    }
    check(game_line_drawn(false, false) && game_line_drawn(false, true), "the game's own swing style: its line is his web");
}

int main() {
    no_lone_line();
    normal_shots();
    stuck_flying();
    stuck_visible_reshot();
    held_play();
    hidden_lines();
    held_not_his();
    two_lines_one_hand();
    stuck_going();
    his_own_webs();
    std::printf("web_line_life_test: %d checks, %d failed\n", g_checks, g_failed);
    if (g_failed == 0) std::printf("web_line_life_test: every case holds\n");
    return g_failed == 0 ? 0 : 1;
}
