// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (regress64; the owner's 0.6.9 test, point 6: "as soon as I shoot the web, I should hear the web sound,
// not when it hits the building"). On the PC: the real web_sound.h (copies, drop) and web_swing.h (web_flight) in a model of
// one frame of the port and the game's steps as read in the game's file: the port's sound queue (spidey_sense.cpp game_sound:
// four for each step, taken by the game's step hook), his webs (the shot, the flight, the hold, a miss), the frame's flag
// before the game's step (tasm2vr.cpp), the game starting its swing when the port's web holds and its swing start clip's
// events (anims/spiderman_anim.bdae: "S_audio-p-ev_mc_web_fly" at 66..467 ms of the clip) through the hook (game_events.cpp
// anim_event_hook: left out, or the game plays it). The same cases with 0.6.9's rules show what he heard.
// Build and run: python -I tools/test_web_sound.py. Exit 0 when every case holds.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "vr/web_sound.h"
#include "vr/web_swing.h"

using namespace tvr;

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* fmt, ...) {
    g_checks++;
    if (ok) return;
    g_failed++;
    if (g_failed > 40) return;
    va_list ap;
    va_start(ap, fmt);
    std::printf("FAIL ");
    std::vprintf(fmt, ap);
    std::printf("\n");
    va_end(ap);
}

constexpr double kFrame = 1.0 / 72.0;
// The swing start clips' "S_audio-p-ev_mc_web_fly" (ms into the clip; swing_start_basic, a front one, left_lefthand,
// right_righthand, ground_front_righthand_new, ground_up, bothhands, straight_up2)
constexpr double kClipFly[] = {0.200, 0.100, 0.234, 0.233, 0.467, 0.066, 0.067, 0.167};
constexpr int kClips = sizeof(kClipFly) / sizeof(kClipFly[0]);
const char* const kOther[] = {"swing_web_shoot", "S_audio-p-ev_sfx_whoosh_swing", "S_audio-p-ev_mc_web_shot",
                              "S_audio-p-ev_mc_web_tension", "landing_sound", "combatshootl"};

struct Shot {
    int hand = 0;
    double at = 0;        // the trigger
    float dist = 20;      // where it holds (m); <= 0: a miss
    double hold = 1.0;    // held this long, then let go
    double again = 0;     // the game starts its swing on it again every `again` s while it is held (0: once)
};

struct Sound {
    double t;
    std::string name;
    bool by_port;
    int shot;             // the shot it is for (-1: none of his)
};

struct World {
    bool manager = true, calls = true, hook = true;  // the game's sound manager, the port's calls, the game's step hook
    bool physics = true, first_person = true, play = true, fight = false;
    int step_every = 1;                // a game step every N frames
    std::vector<double> queue_full;    // times at which the four places are taken by other sounds for that frame
    bool rules_069 = false;            // 0.6.9: the shot played "ev_mc_web_shot", nothing was left out
    // 1.0.1: the game holds its play over [held_from, held_until) (the tutorial's cards after a load: the gate 0x400b00 skips
    // the gameplay, its step hook and his animation's events); the HUD's update runs every step while the HUD is up (`hud`),
    // before the gameplay (`hud_first`) or after it; rules_100: 1.0.0's, only the gameplay's step hook took the queue
    double held_from = -1, held_until = -1;
    bool hud = true, hud_first = false, rules_100 = false;
};

struct Web {
    bool live = false, held = false, sounded = false;
    double end_flight = 0, let_go = 0;
    int shot = -1;
};

struct ClipEvent {
    double t;
    const char* name;
    int shot;
};

struct Result {
    std::vector<Sound> sounds;
    std::vector<double> haptic;        // the "leaves the wrist" clip (tasm2vr.cpp: the rope's state 1)
    int left_out = 0;
    int hud_takes = 0;                 // 1.0.1 steps the HUD's update took the queue in
};

Result run(const World& w, const std::vector<Shot>& shots, double until, const std::vector<ClipEvent>& extra = {}) {
    Result r;
    Web web[2];
    struct Queued {
        const char* name = nullptr;
        int shot = -1;
    } queue[4];
    web_sound::Copies copies_state;
    std::vector<ClipEvent> events = extra;  // the game's animation events still to come
    web_sound::Takers takers;  // 1.0.1 (spidey_sense.cpp: the gameplay's step hook, the HUD's update)
    // (frames counted, not times summed: a time on a frame's edge is that one frame's)
    const auto frame_of = [](double at) { return static_cast<int>(std::ceil(at / kFrame - 1e-6)); };
    for (int frame = 0; frame * kFrame < until; frame++) {
        const double t = frame * kFrame;
        // the port's frame: motion.cpp shoots only out of fights, with Physics, in play (a fight lets his webs go)
        for (int h = 0; h < 2; h++) {
            Web& b = web[h];
            if (b.live && (w.fight || !w.physics || t >= b.let_go)) b = Web{};
            if (b.live && !b.held && t >= b.end_flight) {
                const Shot& s = shots[b.shot];
                if (s.dist <= 0) {
                    b = Web{};  // a miss: slack, gone
                } else {
                    b.held = true;  // it holds: the game starts its swing on it at its next step, the clip's sound in it
                    const int c = b.shot % kClips;
                    for (double k = 0; k < s.hold - 0.05; k += s.again > 0 ? s.again : 1e9) {
                        const double start = t + k + kFrame * w.step_every;
                        events.push_back({start, "swing_web_shoot", b.shot});
                        events.push_back({start + kClipFly[c], web_sound::kGameCopy, b.shot});
                        events.push_back({start + kClipFly[c], "S_audio-p-ev_sfx_whoosh_swing", b.shot});
                    }
                }
            }
        }
        for (std::size_t i = 0; i < shots.size(); i++) {
            const Shot& s = shots[i];
            if (frame_of(s.at) != frame) continue;
            if (!w.physics) {  // the game's own style: its own swing and its own web, its clip's sound as always
                const double start = t + kFrame * w.step_every;
                events.push_back({start + kClipFly[i % kClips], web_sound::kGameCopy, static_cast<int>(i)});
                continue;
            }
            if (w.fight || !w.play || !w.first_person) continue;
            Web& b = web[s.hand];
            b = Web{};
            b.live = true;
            b.shot = static_cast<int>(i);
            b.end_flight = t + web_flight(s.dist > 0 ? s.dist : kWebReach);
            b.let_go = t + (s.dist > 0 ? web_flight(s.dist) : web_flight(kWebReach)) + s.hold;
            r.haptic.push_back(t);
            bool full = false;
            for (double q : w.queue_full) full = full || frame_of(q) == frame;
            const auto push = [&](const char* name) {
                if (full) return false;
                for (auto& slot : queue) {
                    if (slot.name == nullptr) {
                        slot.name = name;
                        slot.shot = static_cast<int>(i);
                        return true;
                    }
                }
                return false;
            };
            if (w.rules_069) {
                push("ev_mc_web_shot");
            } else {
                // tasm2vr.cpp: p.sounded = game_sounds_work() && game_sound(web_sound::kShot)
                const bool works = w.calls && w.manager && takers.fresh(t);
                b.sounded = works && push(web_sound::kShot);
            }
        }
        // the frame's flag, before the game's step (tasm2vr.cpp)
        const bool live[2] = {web[0].live, web[1].live};
        const bool sounded[2] = {web[0].sounded, web[1].sounded};
        const bool held_on = copies_state.frame(live, sounded, t);
        const bool copies = !w.rules_069 && w.play && w.first_person && w.physics && held_on;
        if (frame % w.step_every != 0) continue;
        // the game's step: its step hook takes the queue (spidey_slowmo_hook), then his animation's events; 1.0.1: the HUD's
        // update (game_sounds_hud_step) takes it in a step whose gameplay the game skipped
        const bool held = t >= w.held_from && t < w.held_until;
        const auto take = [&] {
            for (auto& slot : queue) {
                if (slot.name != nullptr && w.calls && w.manager) r.sounds.push_back({t, slot.name, true, slot.shot});
                slot = Queued{};
            }
        };
        const auto hud = [&] {
            if (w.hud && !w.rules_100 && takers.hud(t)) {
                take();
                r.hud_takes++;
            }
        };
        if (w.hud_first) hud();
        if (w.hook && !held) {
            takers.step(t);
            take();
        }
        if (!w.hud_first) hud();
        if (held) continue;  // (his animation runs again with the gameplay)
        for (std::size_t i = 0; i < events.size();) {
            if (events[i].t > t + 1e-9) {
                i++;
                continue;
            }
            const ClipEvent e = events[i];
            events.erase(events.begin() + static_cast<long>(i));
            if (web_sound::drop(e.name, copies)) {
                r.left_out++;
                continue;
            }
            if (std::strncmp(e.name, "S_", 2) == 0 && w.manager) {  // the base handler's S_ branch: the sound (name + 2)
                r.sounds.push_back({t, e.name + 2 + 8, false, e.shot});  // ("audio-p-" off: the event's own name, 0x2e1168 splits it at "-")
            }
        }
    }
    return r;
}

int fly_sounds(const Result& r, int shot = -2) {
    int n = 0;
    for (const Sound& s : r.sounds) n += s.name == "ev_mc_web_fly" && (shot == -2 || s.shot == shot) ? 1 : 0;
    return n;
}

double first_fly(const Result& r, int shot) {
    for (const Sound& s : r.sounds) {
        if (s.name == "ev_mc_web_fly" && s.shot == shot) return s.t;
    }
    return -1;
}

const char* kDistName(float d) {
    static char b[32];
    if (d <= 0) return "a miss";
    std::snprintf(b, sizeof(b), "%.0f m", d);
    return b;
}

void one_web_one_sound_at_the_shot() {
    const float dists[] = {3, 8, 15, 30, 45, 70, 100, -1};
    const double holds[] = {0.25, 1.2, 3.0};
    const int rates[] = {1, 2};
    int n = 0, worst_ms = 0;
    for (int rate : rates) {
        for (float d : dists) {
            for (double hold : holds) {
                for (int off = 0; off < 3; off++) {
                    World w;
                    w.step_every = rate;
                    Shot s;
                    s.at = 0.6 + off * 0.0047;
                    s.dist = d;
                    s.hold = hold;
                    s.again = 0.8;  // (the game starts its swing on the held web again: still one sound)
                    const Result r = run(w, {s}, 0.6 + web_flight(kWebReach) + hold + 1.5);
                    const double at = first_fly(r, 0);
                    const int ms = static_cast<int>(std::lround((at - s.at) * 1000.0));
                    worst_ms = std::max(worst_ms, ms);
                    check(fly_sounds(r) == 1, "one web, one sound (%s, held %.2f s, a step every %d frames): %d sounds",
                          kDistName(d), hold, rate, fly_sounds(r));
                    check(at >= s.at && at - s.at <= 0.05, "the sound as it leaves the hand (%s): %d ms after the trigger",
                          kDistName(d), ms);
                    check(!r.haptic.empty() && std::fabs(r.haptic[0] - at) <= 0.05,
                          "the haptic at the same moment (%s): %.0f ms apart", kDistName(d),
                          r.haptic.empty() ? 999.0 : std::fabs(r.haptic[0] - at) * 1000.0);
                    int other = 0;
                    for (const Sound& x : r.sounds) other += x.name == "ev_sfx_whoosh_swing" ? 1 : 0;
                    const int clips = d > 0 ? 1 + static_cast<int>((hold - 0.05) / 0.8 - 1e-9) : 0;
                    check(other == clips, "the clip's other sounds stay (%s, held %.2f): %d of %d", kDistName(d), hold,
                          other, clips);
                    n++;
                }
            }
        }
    }
    std::printf("one web, one sound, at the shot: %d cases, the latest %d ms after the trigger\n", n, worst_ms);
}

void never_silent_when_the_port_cannot_play() {
    const char* why[] = {"the game's sound manager not made yet", "the port's calls off after a crash",
                         "neither the game's step hook nor the HUD's update running", "the queue full in that frame"};
    for (int k = 0; k < 4; k++) {
        for (float d : {10.0f, 60.0f}) {
            World w;
            if (k == 0) w.manager = false;
            if (k == 1) w.calls = false;
            if (k == 2) w.hook = w.hud = false;
            if (k == 3) w.queue_full = {0.6};
            Shot s;
            s.at = 0.6;
            s.dist = d;
            s.hold = 1.0;
            const Result r = run(w, {s}, 3.0);
            check(r.left_out == 0, "%s (%s): the game's own copy is not left out (%d were)", why[k], kDistName(d), r.left_out);
            if (k == 0) continue;  // (no sound manager: the game itself plays nothing either, as in 0.6.9)
            check(fly_sounds(r) == 1, "%s (%s): never silent: the game's own at its swing start (%d sounds)", why[k],
                  kDistName(d), fly_sounds(r));
        }
    }
}

void the_games_own_ways_untouched() {
    // the game's own swing style (Physics off): its own web, its own sound in its clip, one each, none left out
    {
        World w;
        w.physics = false;
        const Result r = run(w, {Shot{0, 0.5f, 20, 1, 0}, Shot{1, 2.0f, 20, 1, 0}}, 4.0);
        check(fly_sounds(r) == 2 && r.left_out == 0, "the game's own swing style: its own sound for each swing (%d, %d left out)",
              fly_sounds(r), r.left_out);
    }
    // third person (Physics is first person only): the game's
    {
        World w;
        w.first_person = false;
        Result r = run(w, {Shot{0, 0.5f, 20, 1, 0}}, 3.0, {{1.0, web_sound::kGameCopy, -1}});
        check(fly_sounds(r) == 1 && r.left_out == 0, "third person: the game's own (%d, %d left out)", fly_sounds(r), r.left_out);
    }
    // a fight: the triggers are its webs (no web of the port's out): a combat clip's own web sounds as it always did
    {
        World w;
        w.fight = true;
        const std::vector<ClipEvent> combat = {{0.7, "combatshootl", -1}, {0.7, web_sound::kGameCopy, -1},
                                               {0.75, "S_audio-p-ev_mc_web_shot", -1}};
        const Result r = run(w, {Shot{0, 0.5f, 20, 1, 0}}, 2.0, combat);
        int shot_sounds = 0;
        for (const Sound& s : r.sounds) shot_sounds += s.name == "ev_mc_web_shot" ? 1 : 0;
        check(fly_sounds(r) == 1 && shot_sounds == 1 && r.left_out == 0,
              "a fight: the game's own web sounds as now (%d fly, %d shot, %d left out)", fly_sounds(r), shot_sounds, r.left_out);
    }
    // a menu (not in play): nothing of his out, the game's own
    {
        World w;
        w.play = false;
        const Result r = run(w, {}, 1.0, {{0.5, web_sound::kGameCopy, -1}});
        check(fly_sounds(r) == 1 && r.left_out == 0, "out of play: the game's own (%d)", fly_sounds(r));
    }
    // his web let go: a swing of the game's after it keeps its sound
    {
        World w;
        Shot s{0, 0.3, 10, 0.4, 0};
        const Result r = run(w, {s}, 3.0, {{2.0, web_sound::kGameCopy, -1}});
        check(fly_sounds(r, 0) == 1 && fly_sounds(r, -1) == 1, "after his web is let go the game's own swing sounds (%d, %d)",
              fly_sounds(r, 0), fly_sounds(r, -1));
    }
}

void two_hands() {
    // both hands, overlapping: one sound each, each at its shot
    {
        World w;
        const Result r = run(w, {Shot{0, 0.5, 25, 1.5, 0.7}, Shot{1, 1.1, 40, 1.5, 0.7}}, 4.0);
        check(fly_sounds(r) == 2, "two hands: one sound each (%d)", fly_sounds(r));
        bool at_shots = false;
        for (const Sound& s : r.sounds) at_shots = at_shots || (s.name == "ev_mc_web_fly" && std::fabs(s.t - 1.1) <= 0.05);
        check(at_shots, "two hands: the second at its own shot");
    }
    // the second's sound could not be queued while the first (sounded) is still out: the game's copy of the second's swing
    // start plays (never silent), at most once more
    {
        World w;
        w.queue_full = {1.1};
        const Result r = run(w, {Shot{0, 0.5, 25, 2.0, 0}, Shot{1, 1.1, 40, 1.5, 0}}, 4.0);
        check(fly_sounds(r, 1) == 1, "two hands, the second not queued: its own swing start sounds (%d)", fly_sounds(r, 1));
        check(fly_sounds(r) >= 2 && fly_sounds(r) <= 3, "two hands, the second not queued: %d sounds (2..3)", fly_sounds(r));
    }
    // the same hand again before the first is gone (a new web replaces it): one each
    {
        World w;
        const Result r = run(w, {Shot{1, 0.5, 30, 0.5, 0}, Shot{1, 1.5, 30, 0.5, 0}, Shot{1, 2.5, -1, 0.5, 0}}, 4.0);
        check(fly_sounds(r) == 3, "three shots of one hand (one a miss): three sounds (%d)", fly_sounds(r));
    }
}

void the_decision() {
    check(web_sound::drop(web_sound::kGameCopy, true), "the swing start's web sound is left out while it is a copy");
    check(!web_sound::drop(web_sound::kGameCopy, false), "... and not while it is not");
    for (const char* n : kOther) check(!web_sound::drop(n, true), "\"%s\" is never left out", n);
    check(!web_sound::drop(nullptr, true), "no name: nothing left out");
    check(!web_sound::drop("S_audio-p-ev_mc_web_fly2", true) && !web_sound::drop("S_audio-p-ev_mc_web_fl", true),
          "only that very name");
    check(std::strcmp(web_sound::kGameCopy + 2 + 8, web_sound::kShot) == 0,
          "the port plays the very sound the clip names (\"S_\" + \"audio-p-\" + the event: %s)", web_sound::kShot);
    const bool t[2] = {true, true}, f[2] = {false, false}, tf[2] = {true, false}, ft[2] = {false, true};
    check(!web_sound::copies(f, t), "no web out: no copy");
    check(web_sound::copies(tf, tf) && web_sound::copies(ft, ft) && web_sound::copies(t, t), "every web out sounded: a copy");
    check(!web_sound::copies(t, tf) && !web_sound::copies(t, ft) && !web_sound::copies(ft, tf),
          "a web out that did not sound: the game's own stays");
}

void what_he_heard_in_069() {
    int late = 0, n = 0, most = 0;
    for (float d : {8.0f, 20.0f, 45.0f, 90.0f}) {
        World w;
        w.rules_069 = true;
        Shot s{0, 0.5, d, 1.0, 0};
        const Result r = run(w, {s}, 3.0);
        const double at = first_fly(r, 0);
        const int ms = static_cast<int>(std::lround((at - s.at) * 1000.0));
        late += at - s.at > 0.1 ? 1 : 0;
        most = std::max(most, ms);
        n++;
    }
    check(late == n, "the model shows his report: 0.6.9's swing web sound came at the hit (%d of %d)", late, n);
    std::printf("0.6.9 (as he heard it): the swing's web sound came after the web hit, up to %d ms after the trigger, in %d of %d "
                "shots\n", most, late, n);
}

}  // namespace

// 1.0.1 (the owner's 1.0.0 log: l.1361 3 of 4, l.2368 0 of 1 shots sounded as the web left his hand; the earlier run 3 of 5):
// each silent shot was made while the game held its play for the tutorial's card that waits for R2 after a load (77.7 s,
// 86.6 s, 213.97 s: the trigger that ends the card shoots the web; the game plays again 0.3-0.5 s later)
void a_shot_while_the_game_holds_its_play() {
    int n = 0, worst_ms = 0;
    for (int rate : {1, 2}) {
        for (bool first : {false, true}) {
            for (float d : {-1.0f, 4.0f, 20.0f, 60.0f}) {
                for (double rest : {0.05, 0.3, 0.5}) {  // the hold goes on this long after the trigger
                    World w;
                    w.step_every = rate;
                    w.hud_first = first;
                    w.held_from = 0.0;
                    w.held_until = 1.3 + rest;
                    Shot s;
                    s.at = 1.3;
                    s.dist = d;
                    s.hold = 1.0;
                    const Result r = run(w, {s}, 5.0);
                    const double at = first_fly(r, 0);
                    const int ms = static_cast<int>(std::lround((at - s.at) * 1000.0));
                    worst_ms = std::max(worst_ms, ms);
                    check(fly_sounds(r) == 1, "held play (%s, %.2f s more, a step every %d, the HUD %s): one sound (%d)",
                          kDistName(d), rest, rate, first ? "first" : "after", fly_sounds(r));
                    check(at >= s.at && at - s.at <= 0.05, "held play (%s, %.2f s more, a step every %d): the sound as it "
                          "leaves the hand: %d ms after the trigger", kDistName(d), rest, rate, ms);
                    World old = w;
                    old.rules_100 = true;
                    const Result o = run(old, {s}, 5.0);
                    const double oat = first_fly(o, 0);
                    check(oat < 0 || oat - s.at > 0.05, "the model shows 1.0.0's: no sound at the shot in a held play (%s: %.0f ms)",
                          kDistName(d), (oat - s.at) * 1000.0);
                    if (d <= 0) check(fly_sounds(o) == 0, "1.0.0: a miss in a held play made no sound (%d)", fly_sounds(o));
                    n++;
                }
            }
        }
    }
    // the gameplay's own steps: the HUD's update never takes the queue (the step hook does, as in 1.0.0), either order
    for (int rate : {1, 2}) {
        for (bool first : {false, true}) {
            World w;
            w.step_every = rate;
            w.hud_first = first;
            Shot a, b;
            a.at = 0.6;
            b.hand = 1;
            b.at = 1.9;
            b.dist = -1;
            const Result r = run(w, {a, b}, 4.0);
            check(r.hud_takes == (first ? 1 : 0), "in play the HUD's update takes nothing but before the first step (%d steps; "
                  "every %d, HUD %s)", r.hud_takes, rate,
                  first ? "first" : "after");
            World no_hud = w;
            no_hud.hud = false;
            const Result q = run(no_hud, {a, b}, 4.0);
            check(q.sounds.size() == r.sounds.size(), "in play the same sounds with or without the HUD (%d, %d)",
                  static_cast<int>(r.sounds.size()), static_cast<int>(q.sounds.size()));
            for (std::size_t i = 0; i < q.sounds.size() && i < r.sounds.size(); i++) {
                check(q.sounds[i].t == r.sounds[i].t && q.sounds[i].name == r.sounds[i].name, "in play the same moment (%d)",
                      static_cast<int>(i));
            }
        }
    }
    {  // a held play with no HUD up: as 1.0.0, never silent for a web that holds (the game's own at its swing start)
        World w;
        w.hud = false;
        w.held_from = 0.0;
        w.held_until = 1.6;
        Shot s;
        s.at = 1.3;
        s.dist = 20;
        const Result r = run(w, {s}, 5.0);
        check(fly_sounds(r) == 1 && r.left_out == 0, "no HUD: the game's own copy (%d sounds, %d left out)", fly_sounds(r),
              r.left_out);
    }
    {  // a cutscene's way (the gameplay every 10th step, the HUD every step): every queued sound plays once
        World w;
        w.held_from = 0.0;
        w.held_until = 3.0;
        Shot s;
        s.at = 0.5;
        s.dist = -1;
        const Result r = run(w, {s}, 4.0);
        check(fly_sounds(r) == 1, "a long hold: one sound (%d)", fly_sounds(r));
    }
    std::printf("a shot while the game holds its play: %d cases, the latest %d ms after the trigger\n", n, worst_ms);
}

// 1.0.1 (item 77): the shot's sound is asked for at the trigger, before the game's step, once; a hand not tracked, a sound that
// could not play, and the game's own second "web tension"
void the_shot_sounds_in_its_own_frame() {
    using web_sound::ShotSound;
    {  // the usual shot: heard at the trigger, not again as it leaves
        ShotSound s;
        s.trigger(10.0, true);
        check(s.leaves(10.0, 0.35), "a shot heard at the trigger is not played again");
        s.left(10.0, true);
        check(!s.retry(10.01), "a shot that sounded is not tried again");
        check(!s.leaves(10.2, 0.35), "the next web of that hand has its own sound");
    }
    {  // the hand out of sight at the trigger: it sounds as it leaves
        ShotSound s;
        check(!s.leaves(5.2, 0.35), "no trigger sound: played as it leaves");
    }
    {  // the sound not there: tried for kAgain, then left
        ShotSound s;
        s.trigger(7.0, false);
        check(!s.leaves(7.0, 0.35), "a trigger whose sound could not play counts as unheard");
        s.left(7.0, false);
        int tries = 0;
        for (int i = 1; i <= 72; i++) tries += s.retry(7.0 + i * kFrame) ? 1 : 0;
        check(tries >= 13 && tries <= 15, "tried again for 0.2 s (%d frames)", tries);
    }
    {  // a trigger whose web never left (a menu came up) never keeps a later one silent
        ShotSound s;
        s.trigger(1.0, true);
        check(!s.leaves(2.0, 0.35), "an old trigger's sound is not this web's");
    }
    {  // 1.0.1 (session 93): let go at once in a fight, it was a tap: was the pull heard?
        ShotSound s;
        s.trigger(3.0, true);
        check(s.let_go_as_tap(3.02, true, false), "heard at the trigger, its web still waiting for the hand");
        s.trigger(4.0, true);
        s.leaves(4.0, 0.35), s.left(4.0, true);
        check(s.let_go_as_tap(4.1, false, true), "heard as its web left");
        s.trigger(5.0, false);
        s.leaves(5.0, 0.35), s.left(5.0, false);
        check(s.retry(5.05) && !s.let_go_as_tap(5.1, false, false), "a pull that could not sound was not heard: the game's shot sounds");
        check(!s.retry(5.12), "... and its web, gone, is not sounded late");
        check(!s.let_go_as_tap(6.0, true, true), "the web of an earlier pull is not this one's");
        web_sound::Copies c;
        const bool one[2] = {true, false}, none[2] = {false, false}, yes[2] = {true, true};
        check(c.frame(one, yes, 7.0) && c.frame(none, yes, 7.1), "a web let go: the game's copy may still come");
        c.none();
        check(!c.frame(none, yes, 7.11), "a web that was a tap: no copy of the game's is waited for");
        check(web_sound::shot_event("S_audio-p-ev_mc_web_shot") && !web_sound::shot_event("S_audio-p-ev_mc_web_fly") &&
                  !web_sound::shot_event("ev_mc_web_shot") && !web_sound::shot_event(nullptr), "the clips' web shot, no other");
        check(web_sound::shot_sound("ev_mc_web_shot", false) && !web_sound::shot_sound("ev_mc_web_shot", true) &&
                  !web_sound::shot_sound("ev_mc_web_shot2", false) && !web_sound::shot_sound(nullptr, false), "the code's, never the port's own");
    }
    using web_sound::drop_tension;
    check(drop_tension("ev_mc_web_tension", true, false), "the game's own tension on the port's web is left out");
    check(!drop_tension("ev_mc_web_tension", true, true), "the port's own tension is never left out");
    check(!drop_tension("ev_mc_web_tension", false, false), "the game's swing style and third person keep it");
    check(!drop_tension("ev_mc_web_shot", true, false) && !drop_tension("ev_mc_web_tension2", true, false) &&
              !drop_tension(nullptr, true, false), "no other sound is left out");
}

// 1.0.2: which of the game's sounds the port plays itself at the trigger, and how loud (his video: 0.268 of the recording at 85 %)
void the_quick_way() {
    using namespace web_sound;
    check(voice_of("ev_mc_web_fly") == kVoiceFly && voice_of("ev_mc_web_shot") == kVoiceShot, "the web shot and the zip have a voice");
    check(voice_of("ev_mc_web_tension") == kVoiceNone && voice_of("ev_sfx_mc_spider_sense") == kVoiceNone && voice_of("") == kVoiceNone && voice_of(nullptr) == kVoiceNone,
          "nothing else of the game's has");
    check(std::fabs(voice_gain(kVoiceFly, 0.85f) - 0.268f) < 0.003f, "as loud as the game played it on his video: %.3f", static_cast<double>(voice_gain(kVoiceFly, 0.85f)));
    check(voice_gain(kVoiceShot, 0.85f) > voice_gain(kVoiceFly, 0.85f), "the zip a decibel louder, as in the game's list");
    check(voice_gain(kVoiceFly, 0) == 0 && voice_gain(kVoiceShot, 0) == 0, "the effects slider all the way down: silent");
    check(voice_gain(kVoiceFly, -1) == voice_gain(kVoiceFly, kEffectsUnknown) && voice_gain(kVoiceFly, 7) == voice_gain(kVoiceFly, 1) && voice_gain(kVoiceFly, NAN) == voice_gain(kVoiceFly, kEffectsUnknown),
          "a slider not read, or nonsense: a sane loudness");
}

// 1.0.3 the owner's video of 1.0.2 (session112/test2/findings.md; log times): his shots, when each web took hold and the game's swing began,
// and when a second web_fly was heard. Every one of those is the game's, asked for while his web that sounded is out: left out now. The
// port's own ask on the game's way, a web that could not sound, and any other sound go through.
void his_video_of_102() {
    const struct { double shot, swing, second; } v[] = {{96.802, 97.361, 97.447}, {101.998, 102.531, 102.665}, {104.124, 104.674, 104.905},
        {106.498, 107.140, 107.433}, {108.204, 108.698, 108.873}, {110.239, 110.653, 110.889}, {112.479, 112.995, 113.481}};
    for (const auto& s : v) {
        web_sound::Copies c;
        const bool live[2] = {true, false}, yes[2] = {true, true}, no[2] = {false, false};
        bool copies = false, bare = true;
        for (double t = s.shot; t <= s.second; t += 1.0 / 72) copies = c.frame(live, yes, t);
        web_sound::Copies c2;
        for (double t = s.shot; t <= s.second; t += 1.0 / 72) bare = c2.frame(live, no, t);
        check(web_sound::fly_copy("ev_mc_web_fly", copies, false), "the second web at %.3f is left out", s.second);
        check(!web_sound::fly_copy("ev_mc_web_fly", copies, true), "the port's own ask is heard (%.3f)", s.shot);
        check(!web_sound::fly_copy("ev_mc_web_fly", bare, false), "a web that could not sound keeps the game's (%.3f)", s.shot);
        for (const char* other : {"ev_mc_web_shot", "ev_mc_web_pellet_shot", "ev_mc_web_fast_shot", "ev_sfx_punch", ""}) {
            check(!web_sound::fly_copy(other, copies, false), "%s is not touched", other);
        }
    }
    web_sound::ZipCopies z;
    z.zipped(10, false);
    check(z.on(10.2) && z.on(10.95) && !z.on(11.05), "a zip's clip is its copy for a second");
    z.zipped(20, true);
    check(!z.on(20.1), "never in a fight");
    z.zipped(40, false), z.end();
    check(!z.on(40.1), "a fight ends it");
    check(web_sound::web_name("ev_mc_web_fly") && web_sound::web_name("ev_mc_web_tension") && !web_sound::web_name("ev_sfx_web_trap_impact"), "the names told");
}

// 1.0.4 his log of 1.0.3 (74.198 the shot, 74.874 the game's own web shot as its swing began on that web; not in a fight): left out now.
void his_log_of_103() {
    web_sound::Copies c;
    const bool live[2] = {true, false}, gone[2] = {false, false}, yes[2] = {true, true}, no[2] = {false, false};
    bool copies = false;
    for (double t = 74.198; t <= 74.874; t += 1.0 / 72) copies = c.frame(live, yes, t);
    check(web_sound::shot_copy("ev_mc_web_shot", copies, false), "the game's web shot on his web that sounded is left out");
    check(!web_sound::shot_copy("ev_mc_web_shot", copies, true), "the port's own ask is heard");
    for (const char* other : {"ev_mc_web_fly", "ev_mc_web_pellet_shot", "ev_mc_web_fast_shot", "ev_sfx_punch", ""}) check(!web_sound::shot_copy(other, copies, false), "%s is not its", other);
    check(!web_sound::shot_copy(nullptr, copies, false), "no name");
    check(!web_sound::shot_copy("ev_mc_web_shot", false, false), "with no web of his out (or in a fight) the game's is heard");
    for (double t = 74.874; t <= 75.6; t += 1.0 / 72) copies = c.frame(gone, no, t);
    check(!copies, "and again once his web is gone for a while");
    web_sound::Copies d;
    check(!d.frame(live, no, 1.0), "a web that could not sound keeps the game's");
}

int main() {
    his_video_of_102();
    his_log_of_103();
    the_quick_way();
    the_decision();
    the_shot_sounds_in_its_own_frame();
    a_shot_while_the_game_holds_its_play();
    one_web_one_sound_at_the_shot();
    never_silent_when_the_port_cannot_play();
    the_games_own_ways_untouched();
    two_hands();
    what_he_heard_in_069();
    std::printf("web_sound_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
