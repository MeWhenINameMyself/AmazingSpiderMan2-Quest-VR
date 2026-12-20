// SPDX-License-Identifier: GPL-3.0-or-later
// vr/combat_speed.h against a model of the game's step (0x2f625c): the anim advances first with the speed chosen in the
// last step and fires its events in order, then SelectTarget (the plan), then the attack state's lunge (0x276870: the
// distance left over the clip's own time left to moveend, a step at a time), then the mover. moveend ends the lunge and,
// where the skill lets it (0x27fc60), puts him 100 from the enemy when under 200 remain.
#include "../src/native/vr/combat_speed.h"

#include <cstdio>
#include <initializer_list>
#include <vector>

using namespace combat_speed;

static int g_bad = 0, g_n = 0;
static void check(bool ok, const char* what, double a = 0, double b = 0, double c = 0, double d = 0) {
    g_n++;
    if (!ok) {
        g_bad++;
        std::printf("FAIL %s (%g %g %g %g)\n", what, a, b, c, d);
    }
}

struct Run {
    float hit_ms = -1;    // ms after the attack began that its blow fired
    float hit_left = -1;  // units still to lunge as it did
    float free_ms = -1;   // ... and that the game takes the next blow (switch, or the clip's end after a miss)
    float most = 0;       // the fastest speed asked
    bool order = true;    // movestart, moveend, attack fired in the clip's own order, each once
    bool window_own = true;  // in the combo's window (landed, nothing waiting) the speed stayed the game's
};

static Run run(int mode, const Clip& c, float dist, float dt, bool lands, bool waiting, bool snap, float own = 1.0f) {
    Run r;
    Now n;
    n.dt = dt;
    n.own = own;
    n.waiting = waiting;
    float left = dist > 100 ? dist - 100 : 0;
    float pos = 0, speed = own, t = 0;  // the enter step: the clip at 0, the game's own speed
    bool lunging = false;
    int fired[3] = {0, 0, 0};
    float last = -1;
    for (int i = 0; i < 2000; i++) {
        // the anim advances
        const float to = pos + speed * dt;
        t += dt;
        struct Ev {
            float at;
            int kind;  // 0 movestart, 1 moveend, 2 attack
        };
        Ev ev[3] = {{c.movestart, 0}, {c.moveend, 1}, {c.attack, 2}};
        // in the clip's own order (C5's attack before its moveend)
        for (int a = 0; a < 3; a++)
            for (int b = a + 1; b < 3; b++)
                if (ev[b].at < ev[a].at) std::swap(ev[a], ev[b]);
        for (const Ev& e : ev) {
            if (!(e.at > pos && e.at <= to)) continue;
            if (e.at < last) r.order = false;
            last = e.at;
            fired[e.kind]++;
            if (e.kind == 0) lunging = true;
            if (e.kind == 1) {
                lunging = false;
                if (snap && left < 200) left = 0;
            }
            if (e.kind == 2) {
                r.hit_ms = t;
                r.hit_left = left;
                n.landed = lands;
            }
        }
        pos = std::min(to, c.length + 40.0f);
        // SelectTarget: the plan for the next advance
        n.pos = pos;
        n.since = t;
        n.left = left;
        if (r.hit_ms >= 0 && r.free_ms < 0 && pos >= (lands ? c.sw : c.length)) r.free_ms = t;
        speed = plan(mode, c, n);
        r.most = std::max(r.most, speed);
        if (lands && !waiting && pos >= c.sw && (c.sw_end < 0 || pos < c.sw_end) && speed != own) r.window_own = false;
        // the state's lunge and the mover
        if (lunging) {
            const float rest = c.moveend - pos;
            left -= rest > 1 ? std::min(left, left * dt / rest) : left;
        }
        if (pos >= c.length) break;
    }
    for (int k = 0; k < 3; k++) r.order = r.order && fired[k] == 1;
    return r;
}

// 0.6.9 (inputs S): a fight's steps as game_events.cpp runs them, with the punches that wait (Waiting). His attack (the
// punch that began it already taken) or a hit reaction (no clip of the table: never sped) at t 0, in reach. Each step:
// the frame first (a punch thrown by now is pushed), the anim advances (its events in order), SelectTarget (busy as
// combat_step works it out; the plan for a known clip only), then the state machine: the clip or the reaction at its end
// frees him; free, or a landed blow's window with that combo bought, a waiting punch begins the next attack.
struct Fight {
    int seen_step = -1;    // the step whose SelectTarget first saw the punch
    int taken_step = -1;   // the step whose state machine began the attack it asked for
    double waited_ms = -1;
    bool combo = false;    // taken as the combo (in the window), not as a new attack
    bool order = true;     // the first clip's events each once, in the clip's own order
    int blows = 0;         // blows of the first clip
    long taken = 0, late = 0;
    float pos_at_take = -1;
    float most = 0;
};
static Fight fight(const Clip* c, float hit_len, float throw_ms, float dt, bool lands, bool combo_bought, int mode = 2) {
    Fight f;
    Waiting q;
    const double t0 = 100.0;  // s, the clock
    q.set_busy(t0, true);
    float pos = 0, speed = 1, hpos = 0, last = -1;
    bool attack = c != nullptr, hit = c == nullptr, landed = false, pushed = false;
    int fired[5] = {0, 0, 0, 0, 0};
    float t = 0;
    for (int i = 1; i < 2000 && (attack || hit); i++) {
        t += dt;
        const double now = t0 + t / 1000.0;
        if (!pushed && throw_ms <= t) {
            q.push(t0 + throw_ms / 1000.0);
            pushed = true;
        }
        // the anim advances
        if (attack) {
            const float to = pos + speed * dt;
            struct Ev {
                float at;
                int kind;  // 0 movestart, 1 moveend, 2 attack, 3 switch (the window), 4 the end
            };
            Ev ev[5] = {{c->movestart, 0}, {c->moveend, 1}, {c->attack, 2}, {c->sw, 3}, {c->length, 4}};
            for (int a = 0; a < 5; a++)
                for (int b = a + 1; b < 5; b++)
                    if (ev[b].at < ev[a].at) std::swap(ev[a], ev[b]);
            for (const Ev& e : ev) {
                if (!(e.at > pos && e.at <= to)) continue;
                if (e.at < last) f.order = false;
                last = e.at;
                fired[e.kind]++;
                if (e.kind == 2) {
                    f.blows++;
                    landed = lands;
                }
            }
            pos = std::min(to, c->length + 40.0f);
        }
        if (hit) hpos += dt;
        // SelectTarget
        bool busy = attack || hit;
        if (attack && landed && pos >= c->sw && (c->sw_end < 0 || pos < c->sw_end)) busy = false;
        q.set_busy(now, busy);
        q.drop_old(now);
        if (pushed && f.seen_step < 0) f.seen_step = i;
        if (attack) {
            Now n;
            n.pos = pos;
            n.dt = dt;
            n.landed = landed;
            n.since = t;
            n.waiting = q.n > 0;
            speed = plan(mode, *c, n);
            f.most = std::max(f.most, speed);
        }
        // the state machine
        if (attack && landed && combo_bought && !busy && q.n > 0) {
            f.pos_at_take = pos;
            f.waited_ms = q.take(now) * 1000.0;
            f.taken_step = i;
            f.combo = true;
            break;
        }
        if (attack && pos >= c->length) attack = false;
        if (hit && hpos >= hit_len) hit = false;
        if (!attack && !hit) {
            q.set_busy(now, false);
            if (q.n > 0) {
                f.pos_at_take = pos;
                f.waited_ms = q.take(now) * 1000.0;
                f.taken_step = i;
            }
        }
    }
    if (c != nullptr && f.taken_step >= 0 && !f.combo) {
        for (int k = 0; k < 5; k++) f.order = f.order && fired[k] == 1;
    }
    f.taken = q.taken;
    f.late = q.late;
    return f;
}

// 0.6.10 (regress64): a whole fight at the game's own rules, with everything that can begin an attack: the throws (each also a
// tap of the pad's X, down 90 ms: motion.cpp), the game's memory of that tap (0x3452c8: tap_remembered), the hook's answer, the
// chain C1 -> C3 -> C4 -> C5 -> C6 -> C7 (the graph), each combo asked in a landed blow's window, C1 asked whenever he is
// free. `old`: 0.6.9's rules (two punches wait 0.6 s / 1.5 s, sped up to kMost; the X refused only while a punch held it
// within 0.35 s of a take).
struct Hit {
    float at = 0;        // ms the attack began
    float blow = -1;     // ms its blow came
    int throw_i = -1;    // the throw it took, -1 none
    float waited = -1;   // ms from that throw
};
struct Bout {
    std::vector<Hit> hits;
    int none = 0;
};
static Bout bout(const std::vector<float>& throws, float dt, bool lands, bool bought, float memory, bool old, int mode = 2,
                 float hurt_from = -1, float hurt_to = -1) {
    static const int kChain[] = {61, 63, 64, 65, 66, 67};
    Bout b;
    Waiting q;
    struct Old {
        std::vector<int> kept;  // indices of the throws that wait (two at most)
        float taken = -1e9f;
    } o;
    const double t0 = 100;
    int at = -1;  // the chain's clip he is in, -1 free
    float pos = 0, speed = 1, since = 0;
    bool landed = false, hurt = false;
    std::size_t next = 0;
    int last_pushed = -1;
    float x_at = -1e9f, x_up = -1e9f;
    const float end = (throws.empty() ? 0 : throws.back()) + 4000;
    for (float t = dt; t < end; t += dt) {
        const double now = t0 + t / 1000.0;
        // the frame: the throws made by now
        while (next < throws.size() && throws[next] <= t) {
            last_pushed = static_cast<int>(next);
            if (old) {
                if (o.kept.size() < 2) o.kept.push_back(last_pushed);
            } else {
                q.push(t0 + throws[next] / 1000.0, last_pushed & 1);
            }
            if (throws[next] > x_up) x_at = throws[next];
            x_up = throws[next] + 90;
            next++;
        }
        const bool x_down = t >= x_at && t < x_up;
        if (old) {
            for (std::size_t i = 0; i < o.kept.size();) {
                if (t - throws[o.kept[i]] > 1500) o.kept.erase(o.kept.begin() + static_cast<long>(i));
                else i++;
            }
        }
        // the anim advances
        const Clip* c = at >= 0 ? clip_of(kChain[at]) : nullptr;
        since += dt;
        if (c != nullptr) {
            const float to = pos + speed * dt;
            if (c->attack > pos && c->attack <= to) {
                b.hits.back().blow = t;
                landed = lands;
            }
            pos = std::min(to, c->length + 40.0f);
        }
        const bool window = c != nullptr && landed && pos >= c->sw && (c->sw_end < 0 || pos < c->sw_end);
        // SelectTarget
        hurt = t >= hurt_from && t < hurt_to;
        if (hurt && c != nullptr) at = -1, c = nullptr;  // (a hit taken breaks his attack)
        q.set_busy(now, hurt || (c != nullptr && !window));
        q.drop_old(now);
        const bool waits = old ? !o.kept.empty() : q.n > 0;
        if (c != nullptr) {
            Now n;
            n.pos = pos;
            n.dt = dt;
            n.landed = landed;
            n.since = since;
            n.waiting = waits;
            speed = plan(mode, *c, n);
            if (old && waits && pos >= c->attack) {  // (0.6.9's plan: up to kMost)
                const float to = landed && pos < c->sw + kComboAsk ? c->sw : c->length;
                if (pos < to) speed = std::max(1.8f, std::min(kMost, (to + kOver - pos) / dt));
            }
        }
        // the state machine: the button as the hook answers it
        const auto pressed = [&]() {
            const bool game = !x_down && tap_remembered(x_up - x_at, t - x_up, 500, memory);
            if (old) {
                if (waits) return true;
                if (x_down && t - o.taken < 350) return false;
                return game;
            }
            const int a = button_answer(waits, false);
            return a == kAnswerYes || (a == kAnswerGame && game);
        };
        int begin = -1;
        if (hurt) {
        } else if (c != nullptr) {
            if (window && bought && at + 1 < 6 && pressed()) begin = at + 1;
            else if (pos >= c->length) at = -1;
        } else if (pressed()) {
            begin = 0;
        }
        if (begin >= 0) {
            Hit h;
            h.at = t;
            if (old) {
                if (!o.kept.empty()) {
                    h.throw_i = o.kept.front();
                    h.waited = t - throws[h.throw_i];
                    o.kept.erase(o.kept.begin());
                    o.taken = t;
                }
            } else {
                const double wt = q.take(now);
                if (wt >= 0) h.throw_i = last_pushed, h.waited = static_cast<float>(wt * 1000);
            }
            if (h.throw_i < 0) b.none++;
            b.hits.push_back(h);
            at = begin;
            pos = 0;
            speed = 1;
            since = 0;
            landed = false;
        }
    }
    return b;
}

static void one_throw_one_attack() {
    struct Way {
        const char* what;
        std::vector<float> throws;
        int least;  // attacks at least (at most: the throws)
    };
    const Way ways[] = {
        {"one throw", {500}, 1},
        {"a jab and a cross (0.2 s)", {500, 700}, 2},
        {"a jab and a cross (0.15 s)", {500, 650}, 2},
        {"six, 0.25 s apart", {500, 750, 1000, 1250, 1500, 1750}, 6},
        {"six fast ones, 0.13 s apart", {500, 630, 760, 890, 1020, 1150}, 3},
        {"a throw while a clip runs", {500, 560}, 2},
        {"two slow ones", {500, 1900}, 2},
    };
    int extra_old = 0, single_old = 0;
    for (float dt : {13.9f, 27.8f, 33.3f}) {
        for (float memory : {150.0f, 300.0f, 500.0f}) {
            for (bool lands : {true, false}) {
                for (bool bought : {true, false}) {
                    for (const Way& w : ways) {
                        for (int mode : {1, 2}) {
                            const Bout b = bout(w.throws, dt, lands, bought, memory, false, mode);
                            const int n = static_cast<int>(b.hits.size()), thrown = static_cast<int>(w.throws.size());
                            // (a miss or no combo bought: out of the clip first, so a fast flurry gets fewer)
                            const int least = lands && bought ? w.least : (thrown > 2 ? 2 : w.least);
                            check(n <= thrown, "one throw, one attack: never more attacks than throws", dt, memory, n, thrown);
                            check(n >= least, "... and no throw lost while he is able", dt, memory, n, least);
                            check(b.none == 0, "... every attack has its throw", dt, memory, b.none);
                            float last = -1e9f, last_blow = -1e9f;
                            for (const Hit& h : b.hits) {
                                check(h.waited <= Waiting::kMostWait * 1000 + dt, "... none long after it", dt, h.waited);
                                check(h.at <= w.throws.back() + Waiting::kMostWait * 1000 + dt, "... nothing after he stops", dt, h.at);
                                if (mode == 2 && h.blow > 0) {
                                    check(h.blow - h.at <= 2 * dt + 5, "... its blow at once", dt, h.blow - h.at);
                                    check(h.blow - last_blow >= 80, "... no two blows on top of each other", dt, h.blow - last_blow);
                                    last_blow = h.blow;
                                }
                                last = h.at;
                            }
                            (void)last;
                            // the first, and any thrown while he is free: at once (the next step)
                            check(n > 0 && b.hits[0].at - w.throws[0] <= dt + 0.01f, "... begins at once when he is free", dt,
                                  n > 0 ? b.hits[0].at - w.throws[0] : -1);
                        }
                    }
                    // the same throws at 0.6.9's rules: the second attack of one throw, as the owner saw it
                    const Bout one = bout({500}, dt, lands, bought, memory, true);
                    extra_old += one.hits.size() > 1 ? 1 : 0;
                    single_old++;
                }
            }
        }
    }
    check(extra_old > 0, "0.6.9's rules in this model: one throw was more than one attack (else the model proves nothing)", extra_old);
    const Bout was = bout({500}, 27.8f, true, true, 500, true), is = bout({500}, 27.8f, true, true, 500, false);
    std::printf("one throw at 36 steps a second: 0.6.9 %d attacks, now %d (0.6.9 more than one in %d of %d cases)\n",
                static_cast<int>(was.hits.size()), static_cast<int>(is.hits.size()), extra_old, single_old);
    // thrown through a hit taken: the newest one only, as he is free again
    const Bout hurt = bout({500, 620, 900}, 27.8f, true, true, 500, false, 2, 450, 1200);
    check(hurt.hits.size() == 1 && hurt.hits[0].throw_i == 2 && hurt.hits[0].at <= 1200 + 2 * 27.8f,
          "three throws through a hit taken: one attack, the last throw's, as he is free", static_cast<double>(hurt.hits.size()));
    const Bout hurt_old = bout({500, 620, 900}, 27.8f, true, true, 500, true, 2, 450, 1200);
    std::printf("three throws through a hit taken: 0.6.9 %d attacks, now %d\n", static_cast<int>(hurt_old.hits.size()),
                static_cast<int>(hurt.hits.size()));
    // the pace of a jab and a cross, as the log will show it
    const Bout two = bout({500, 650}, 27.8f, true, true, 300, false);
    if (two.hits.size() == 2)
        std::printf("a jab and a cross 150 ms apart, 36 steps a second: blows at %.0f and %.0f ms after the jab\n", two.hits[0].blow - 500,
                    two.hits[1].blow - 500);
    // a tutorial step that waits for a blow: the game reads its own button again
    check(button_answer(false, true) == kAnswerGame && button_answer(true, true) == kAnswerYes && button_answer(false, false) == kAnswerNo,
          "the button's answer");
}

int main() {
    // 0.6.9 (inputs S): a punch waiting during his own clip is taken soon; 0.6.10: at a pace a man can throw (kHurry, kHurryOut)
    for (float dt : {11.0f, 14.0f, 25.0f, 41.0f}) {
        const auto out = [&](const Clip& c) { return (c.length - c.attack) / kHurryOut + 3 * dt; };  // ms: out of a miss
        const auto in = [&](const Clip& c) { return (c.sw - c.attack) / kHurry + 3 * dt; };          // ... to the window
        const auto past = [&](const Clip& c) { return in(c) + kComboAsk + kOver + (c.length - c.sw) / kHurryOut + 3 * dt; };
        // a punch 100 ms into a missed C1: the clip runs on to its end, the next attack begins there
        const Fight m = fight(&kClips[0], 0, 100, dt, false, true);
        check(m.taken_step >= 0 && m.waited_ms <= out(kClips[0]), "S: a punch 100 ms into a missed C1 lands as he is out of it",
              dt, m.waited_ms, out(kClips[0]));
        check(m.order && m.blows == 1, "S: the missed C1's events each once, in order (nothing skipped or forged)", dt);
        check(m.taken == 1 && m.late == 0 && !m.combo, "S: one punch, one attack", dt);
        check(m.most <= kMost + 0.01f, "S: never past kMost", dt, m.most);
        // landed, that combo bought: taken as the combo in the window, the window not run past
        const Fight l = fight(&kClips[0], 0, 100, dt, true, true);
        check(l.combo && l.waited_ms <= in(kClips[0]) && l.pos_at_take >= kClips[0].sw && l.pos_at_take < kClips[0].sw_end,
              "S: landed, a waiting punch is the combo at the window's start", dt, l.waited_ms, l.pos_at_take);
        // landed, the combo not bought (the game never asks in the window): kComboAsk there, then on to the end
        const Fight u = fight(&kClips[0], 0, 100, dt, true, false);
        check(u.taken_step >= 0 && !u.combo && u.taken == 1 && u.waited_ms <= past(kClips[0]),
              "S: landed, no combo bought: the punch is a new attack after the window's first steps", dt, u.waited_ms, past(kClips[0]));
        check(u.waited_ms < (kClips[0].sw_end - kClips[0].sw) * 0.75f, "S: ... not the game's whole window (~0.6 s) later",
              dt, u.waited_ms);
        // a punch during a hit reaction (0.9 s, never sped) waits for its end; 0.6.10: one more than 0.7 s before it is gone
        const Fight h = fight(nullptr, 900, 300, dt, false, false);
        check(h.taken_step >= 0 && h.taken_step * dt >= 900 - 0.01f && h.late == 0 && h.taken == 1,
              "S: a punch during a hit reaction still waits (the reaction is never cut)", dt, h.taken_step * dt, h.late);
        const Fight h2 = fight(nullptr, 900, 100, dt, false, false);
        check(h2.taken_step < 0 && h2.late == 1 && h2.taken == 0, "S: ... but never lands 0.8 s after its throw", dt, h2.waited_ms);
        // every clip, missed or landed without its combo
        for (const Clip& c : kClips) {
            for (bool lands : {false, true}) {
                const Fight a = fight(&c, 0, 100, dt, lands, false);
                const float bound = std::max(0.0f, c.attack - 100) + (lands ? past(c) : out(c));
                check(a.taken_step >= 0 && a.waited_ms <= bound && a.order && a.blows == 1 && a.taken == 1,
                      "S: every clip: the waiting punch taken soon, the events in order, one blow, one attack", c.skill, dt,
                      a.waited_ms, bound);
            }
        }
        // review62: Fast (mode 1) takes a waiting punch the same way (plan's waiting branch is mode >= 1): whats_new says so
        const Fight fm = fight(&kClips[0], 0, 100, dt, false, true, 1);
        check(fm.taken_step >= 0 && fm.waited_ms <= out(kClips[0]) + 67 && fm.order && fm.blows == 1 && fm.taken == 1,
              "S: Fast too: a punch 100 ms into a missed C1 lands as he is out of it, events in order, one blow", dt, fm.waited_ms);
        // the game's own speed (mode 0): untouched (the hook is off then: the game reads its own button)
        const Fight g = fight(&kClips[0], 0, 400, dt, false, true, 0);
        check(g.waited_ms >= kClips[0].length - 400 - dt - 0.5f, "S: the game's own speed: the clip as the game plays it", dt,
              g.waited_ms);
        if (dt == 14.0f) {
            std::printf("S (14 ms steps): a punch 100 ms into C1: missed, taken %.0f ms after the throw; landed, as the combo %.0f ms; "
                        "landed, no combo bought, %.0f ms; 0.3 s into a 0.9 s hit reaction %.0f ms\n",
                        m.waited_ms, l.waited_ms, u.waited_ms, h.waited_ms);
        }
    }
    one_throw_one_attack();
    for (const Clip& c : kClips) {
        for (float dt : {11.0f, 14.0f, 25.0f, 41.0f, 60.0f, 100.0f}) {
            for (float d : {0.0f, 120.0f, 150.0f, 160.0f, 280.0f, 500.0f, 1000.0f}) {
                for (bool snap : {true, false}) {
                    const Run a = run(2, c, d, dt, true, false, snap), f = run(1, c, d, dt, true, false, snap),
                              g = run(0, c, d, dt, true, false, snap);
                    check(a.hit_ms >= 0 && f.hit_ms >= 0 && g.hit_ms >= 0, "the blow comes", c.skill, dt, d);
                    check(a.order && f.order && g.order, "its events in order, each once", c.skill, dt, d);
                    check(a.hit_ms <= g.hit_ms + 0.01f, "instant: never later than the game's own", c.skill, dt, d,
                          a.hit_ms - g.hit_ms);
                    check(f.hit_ms <= g.hit_ms + 0.01f, "fast: never later than the game's own", c.skill, dt, d,
                          f.hit_ms - g.hit_ms);
                    check(a.hit_ms <= f.hit_ms + 0.01f, "instant: never later than fast", c.skill, dt, d);
                    const float near = c.attack < c.moveend ? kNearEarly : kNear;
                    check(a.hit_left <= std::max(near, g.hit_left) + 0.5f && f.hit_left <= std::max(near, g.hit_left) + 0.5f,
                          "within reach as the blow lands (or as near as the game's own)", c.skill, dt, d, a.hit_left);
                    check(a.most <= kMost + 0.01f && a.most >= 0.05f, "never past its fastest", c.skill, dt, a.most);
                    check(a.window_own && f.window_own, "the combo's window as long as the game's", c.skill, dt, d);
                    if (d <= 100 + near) {
                        // within reach: the step after the attack began plays the start-up through (kMost permitting)
                        check(a.hit_ms <= 2 * dt + c.attack / kMost + 0.5f, "instant: within reach, at once", c.skill, dt,
                              d, a.hit_ms);
                        check(f.hit_ms <= std::max(kFastMs, 2 * dt) + dt + 0.5f, "fast: within reach, about 90 ms",
                              c.skill, dt, d, f.hit_ms);
                    }
                    check(g.hit_ms >= c.attack - 0.01f, "the game's own: untouched", c.skill, dt, g.hit_ms);
                    // a punch waiting: the game is free to take it soon after the blow (kHurry, kHurryOut)
                    for (bool lands : {true, false}) {
                        const Run w = run(2, c, d, dt, lands, true, snap);
                        const float to = lands ? c.sw : c.length;
                        check(w.free_ms >= 0 && w.free_ms <= w.hit_ms + 2 * dt + (to - c.attack) / (lands ? kHurry : kHurryOut) + 0.5f,
                              lands ? "a waiting punch: the next blow's moment soon" : "a waiting punch after a miss: free soon",
                              c.skill, dt, d, w.free_ms - w.hit_ms);
                    }
                }
            }
        }
        // the game's own speed 1.2 (his suit's): kept off, and never slower than it
        const Run o = run(2, c, 0, 14, true, false, true, 1.2f);
        check(o.hit_ms >= 0 && o.most >= 1.2f, "his 1.2: never slower than it", c.skill, o.most);
        // the clip is told by its length alone: none of the others passes for it
        for (const Clip& k : kClips) check(&k == &c || !clip_matches(c, k.length), "the clips told apart", c.skill, k.skill);
        check(clip_matches(c, c.length + 1.0f) && !clip_matches(c, c.length + 20.0f), "its own length matches", c.skill);
    }
    // off, bad numbers: the game's own
    for (const Clip& c : kClips) {
        for (float pos : {0.0f, 100.0f, 400.0f, 900.0f}) {
            Now n;
            n.dt = 14;
            n.pos = pos;
            n.own = 1.2f;
            n.landed = pos > 300;
            n.waiting = true;
            check(plan(0, c, n) == 1.2f, "off: untouched", c.skill, pos);
            Now b = n;
            b.dt = 0;
            check(plan(2, c, b) == 1.2f, "no step time: the game's own", c.skill, pos);
            b = n;
            b.pos = NAN;
            check(plan(2, c, b) == 1.2f, "no clip time: the game's own", c.skill, pos);
            b = n;
            b.own = 0;
            check(plan(2, c, b) == 0.0f, "a stopped clip stays stopped", c.skill, pos);
            b = n;
            b.left = INFINITY;
            check(plan(2, c, b) == 1.2f, "no distance: the game's own", c.skill, pos);
            b = n;
            b.pos = c.length + 200;
            check(plan(2, c, b) == 1.2f, "past its end: the game's own", c.skill, pos);
        }
    }
    check(clip_of(61) == &kClips[0] && clip_of(-1) == nullptr && clip_of(60) == nullptr && clip_of(68) == nullptr, "the skills");
    for (int k = 61; k <= 67; k++) check(clip_of(k) != nullptr && clip_of(k)->skill == k, "C1..C7 (skills 61..67) all known", k);
    {
        // 0.6.9 (session 62): C2 (skill 62) as read from spiderman_anim.bdae (ground_fight_basic_attack_c2, 967 ms: movestart
        // 33, moveend 133, attack 167, switch 300, switchend 933), told apart from C1 (933) by its length
        const Clip* c2 = clip_of(62);
        check(c2 != nullptr && c2->movestart == 33 && c2->moveend == 133 && c2->attack == 167 && c2->sw == 300 &&
                  c2->sw_end == 933 && c2->length == 967,
              "C2's events");
        check(c2 != nullptr && clip_matches(*c2, 967) && !clip_matches(*c2, 933) && !clip_matches(*clip_of(61), 967),
              "C2 and C1 told apart");
        // the game's own speed (mode 0) leaves C2 as it was before it was known: the game's speed at every point
        for (float pos : {0.0f, 100.0f, 167.0f, 300.0f, 600.0f, 960.0f}) {
            Now n;
            n.dt = 14;
            n.pos = pos;
            n.own = 1.0f;
            n.landed = pos > 167;
            n.waiting = pos > 400;
            check(c2 != nullptr && plan(0, *c2, n) == 1.0f, "C2, the game's own speed: untouched", pos);
        }
        // instant, within reach: the blow at once; a punch waiting after it landed: on to switch; the window: the game's
        if (c2 != nullptr) {
            const Run a = run(2, *c2, 0, 14, true, false, true), g = run(0, *c2, 0, 14, true, false, true);
            check(a.hit_ms >= 0 && a.hit_ms <= 2 * 14 + 167 / kMost + 0.5f && g.hit_ms >= 167 - 0.01f && a.order && a.window_own,
                  "C2: instant at once, the game's own untouched, its window the game's", a.hit_ms, g.hit_ms);
            std::printf("C2 (14 ms steps, within reach): the blow %.0f ms after the attack began (the game's own %.0f)\n", a.hit_ms,
                        g.hit_ms);
        }
    }
    Waiting w;
    w.push(1, kFromLeft);
    w.push(1.1, kFromRight);
    w.push(1.15, kFromLeft);
    check(w.n == 1 && w.newer == 2 && w.thrown == 3, "0.6.10: one waits, the newest");
    check(std::fabs(w.take(1.2) - 0.05) < 1e-9 && w.last_from == kFromLeft, "... the last thrown, by its hand");
    check(w.take(1.21) < 0 && w.taken == 1, "... and nothing more");
    w.push(1.3);
    check(w.take(2.0) < 0 && w.late == 1, "an old one is dropped");
    w.push(3);
    w.clear();
    check(w.take(3.1) < 0, "cleared");
    // 0.6.9 (inputs C/H; logs 17: ~45% of clear punches dropped "too old"): a punch's time to live counts only while the game
    // could take it; the game busy (his clip before its window or after a miss, a hit taken, a dodge) holds it
    {
        Waiting q;
        q.set_busy(10.0, true);
        q.push(10.2);
        double t = 10.2;
        for (; t < 10.8; t += 1.0 / 72) q.drop_old(t);
        q.set_busy(10.8, false);
        const double w1 = q.take(10.82);
        check(w1 > 0.6 && w1 < 0.65 && q.late == 0, "a punch while the game is busy 0.6 s is taken as it is free", w1);
        // the game free and not asking 0.4 s: dropped, its reason the game's
        q.push(30.0);
        for (t = 30.0; t < 30.5; t += 1.0 / 72) q.drop_old(t);
        check(q.n == 0 && q.late == 1 && q.late_ready == 1 && q.drops[(q.dropped - 1) % 8].why == Waiting::kWhyReady,
              "the game free 0.4 s and no attack asked for: dropped (why: the game's)");
        // busy past 0.7 s: dropped then, never a blow long after the punch
        q.set_busy(40.0, true);
        q.push(40.0);
        for (t = 40.0; t < 40.65; t += 1.0 / 72) q.drop_old(t);
        check(q.n == 1, "busy 0.65 s: still waiting");
        for (; t < 40.8; t += 1.0 / 72) q.drop_old(t);
        check(q.n == 0 && q.late_busy == 1 && q.drops[(q.dropped - 1) % 8].why == Waiting::kWhyMost,
              "busy 0.7 s: dropped (why: 0.7 s after the throw)");
        q.set_busy(41.6, false);
        // three thrown in one clip: the newest is the next attack, the others none
        q.set_busy(50.0, true);
        q.push(50.0);
        q.push(50.1);
        q.push(50.15);
        check(q.n == 1 && q.drops[(q.dropped - 1) % 8].why == Waiting::kWhyNewer, "three punches in one clip: the newest waits");
        q.set_busy(50.6, false);
        const double a = q.take(50.61);
        check(a > 0.45 && a < 0.47 && q.take(50.62) < 0 && q.taken == 2 && q.late == 2, "... taken by one attack, nothing more");
    }
    // which attacks take a throw (the fight's graph)
    for (int k : {61, 62, 63, 64, 65, 66, 67}) check(takes_throw(k, 1000) && by_attack_button(k), "the chain takes a throw", k);
    for (int k : {27, 29, 32, 33, 34, 35, 71, 72, 73, 77})
        check(takes_throw(k, 1) && !takes_throw(k, 10) && by_attack_button(k), "the button just answered: these take it", k);
    for (int k : {-1, 0, 11, 12, 13, 21, 22, 25, 26, 28, 36, 37, 38, 43, 44, 47, 48, 50, 54, 60, 68, 69, 70, 74, 75, 76, 78})
        check(!takes_throw(k, 0) && !by_attack_button(k), "a hit taken, a counter, a web, the fight's leap take none", k);
    for (float d : {100.0f, 280.0f, 500.0f, 1000.0f}) {
        for (float dt : {14.0f, 41.0f}) {
            const Run a = run(2, kClips[0], d, dt, true, false, true), f = run(1, kClips[0], d, dt, true, false, true),
                      g = run(0, kClips[0], d, dt, true, false, true);
            std::printf("C1 at %4.0f cm, %2.0f ms steps: the blow %3.0f ms after the attack began (fast %3.0f, the game's "
                        "own %3.0f)\n", d, dt, a.hit_ms, f.hit_ms, g.hit_ms);
        }
    }
    std::printf("combat_speed: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
