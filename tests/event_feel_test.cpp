// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.5: the game's own events felt in the hands (src/native/vr/event_feel.h, option haptic_events), on the PC: the hook's
// reading of a sound's name (every felt name found, near misses and long names not, never past a name's end); what each
// event plays (how many clips, which hands, when, how strong: never past kEvAmpMost); a blast on its side, near and far;
// the player that plays them in time (each kind's gap never shorter than what it plays, the ring stopped, too late,
// full). tools/test_event_feel.py builds and runs it.
#include "vr/event_feel.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

using namespace tvr;

namespace {

int g_run = 0, g_failed = 0;
void check(bool ok, const char* what) {
    g_run++;
    if (!ok) {
        g_failed++;
        std::printf("FAIL: %s\n", what);
    }
}
bool close(double a, double b, double e = 1e-4) { return a - b <= e && b - a <= e; }

void names() {
    for (int i = 0; i < kEventFeelNames; i++) {
        const char* n = kEventFeel[i].name;
        check(std::strncmp(n, "ev_", 3) == 0 && std::strlen(n) < kEventNameMost, "a felt name the hook can read");
        check(event_feel_index(n, std::strlen(n)) == i, "every felt name found");
        check(event_feel_match(n) == i, "every felt name matched as the hook reads it");
        for (int j = 0; j < i; j++) check(std::strcmp(n, kEventFeel[j].name) != 0, "no name twice");
    }
    check(kEventFeel[event_feel_match("ev_sfx_phone_ring_lp")].kind == kEvRing, "the ring");
    check(kEventFeel[event_feel_match("ev_sfx_phone_hang")].kind == kEvRingStop, "the hang-up");
    check(kEventFeel[event_feel_match("ev_sfx_ui_mission_failed")].kind == kEvLong, "a mission failed: long");
    check(kEventFeel[event_feel_match("ev_sfx_electrical_box_explosion")].kind == kEvBlast, "a box blowing up: a blast");
    check(event_feel_match("ev_sfx_ui_qte_goo") < 0, "one letter short: none");
    check(event_feel_match("ev_sfx_ui_qte_goodX") < 0, "one letter more: none");
    check(event_feel_index("ev_sfx_ui_qte_goodX", 18) == event_feel_match("ev_sfx_ui_qte_good"), "the length is the name's");
    check(event_feel_match("") < 0 && event_feel_match("e") < 0 && event_feel_match("ev") < 0 && event_feel_match("ev_") < 0,
          "short: none");
    check(event_feel_match(nullptr) < 0 && event_feel_index(nullptr, 3) < 0, "no name: none");
    check(event_feel_match("EV_SFX_UI_QTE_GOOD") < 0 && event_feel_match("sfx_ui_qte_good") < 0, "another name: none");
    check(event_feel_match("ev_sfx_phone_ring_lp||0|3000") < 0, "the script's whole string is not the name");
    check(event_feel_match("ev_mc_web_shot") < 0 && event_feel_match("ev_mc_web_tension") < 0 &&
              event_feel_match("ev_sfx_mc_spider_sense") < 0,
          "the port's own sounds (spidey_sense.cpp's) match nothing");
    // 39 letters: read to its end; 40 or more: given up at the 40th, never read past it
    std::string n39 = "ev_sfx_ui_qte_good";
    n39.resize(39, 'x');
    check(event_feel_match(n39.c_str()) < 0, "39 letters: none");
    char n40[kEventNameMost + 1];
    std::memcpy(n40, "ev_sfx_ui_qte_good", 18);
    std::memset(n40 + 18, 'x', kEventNameMost - 18);
    n40[kEventNameMost] = 0;
    check(event_feel_match(n40) < 0, "40 letters: none");
    char cut[kEventNameMost];  // no end in the 40 letters read
    std::memset(cut, 'x', sizeof cut);
    std::memcpy(cut, "ev_sfx_ui_qte_good", 18);
    check(event_feel_index(cut, 18) >= 0, "a name's letters alone, the length given");
}

float span(const EvClip* c, int n) {
    double most = 0;
    for (int i = 0; i < n; i++) most = std::max(most, c[i].at + c[i].hold + c[i].fade);
    return static_cast<float>(most);
}

void clips() {
    EvClip c[kEvClipsMost];
    for (int hand = 0; hand < 2; hand++) {
        const int n = event_feel_clips(kEvRing, hand, nullptr, -1, c);
        check(n == 2 * kRingCycles, "the ring: two trills a ring, three rings");
        const double at[6] = {0, 0.45, 1.4, 1.85, 2.8, 3.25};
        bool ok = true;
        for (int i = 0; i < n; i++) {
            ok = ok && c[i].hand == hand && close(c[i].at, at[i]) && close(c[i].amp, 0.35) && close(c[i].hold, 0.26) &&
                 close(c[i].fade, 0.04) && c[i].group == kEvGroupMenu && c[i].kind == kEvRing;
        }
        check(ok, hand == 0 ? "the ring in the left hand" : "the ring in the right hand");
    }
    check(event_feel_clips(kEvRing, 7, nullptr, -1, c) == 6 && c[0].hand == 0, "the ring: a hand not known, the left");
    check(event_feel_clips(kEvRingStop, 0, nullptr, -1, c) == 0, "the hang-up plays nothing");
    struct Want {
        EventFeelKind k;
        int n;
        float amp, hold, fade;
        double second;  // the second pulse's moment (Bad)
        EventFeelGroup g;
    };
    const Want want[] = {{kEvGood, 2, 0.5f, 0.04f, 0.06f, -1, kEvGroupMenu},
                         {kEvBad, 4, 0.45f, 0.05f, 0.05f, 0.12, kEvGroupMenu},
                         {kEvTick, 2, 0.25f, 0.02f, 0.03f, -1, kEvGroupMenu},
                         {kEvLong, 2, 0.4f, 0.35f, 0.25f, -1, kEvGroupMenu},
                         {kEvSurge, 2, 0.6f, 0.10f, 0.20f, -1, kEvGroupCombat}};
    for (const Want& w : want) {
        const int n = event_feel_clips(w.k, 1, nullptr, -1, c);
        bool ok = n == w.n;
        int hands[2] = {};
        for (int i = 0; ok && i < n; i++) {
            ok = close(c[i].amp, w.amp) && close(c[i].hold, w.hold) && close(c[i].fade, w.fade) && c[i].group == w.g &&
                 c[i].kind == w.k && (close(c[i].at, 0) || (w.second > 0 && close(c[i].at, w.second)));
            hands[c[i].hand]++;
        }
        check(ok && hands[0] == hands[1], "an event's clips: both hands alike");
    }
    // a blast: near full (never past kEvAmpMost), weaker the further, none past 40 m or with no place
    check(close(blast_amp(0), kEvAmpMost) && close(blast_amp(1000), kEvAmpMost) && close(blast_amp(3000), 0.45f) &&
              close(blast_amp(3900), kBlastLeast) && blast_amp(4001) == 0 && blast_amp(-1) == 0 &&
              blast_amp(std::numeric_limits<float>::quiet_NaN()) == 0,
          "a blast's strength by how far");
    check(event_feel_clips(kEvBlast, 0, nullptr, 1000, c) == 2 && c[0].hand != c[1].hand && close(c[0].amp, kEvAmpMost) &&
              close(c[1].amp, kEvAmpMost) && c[0].group == kEvGroupSound && close(c[0].hold, 0.12) && close(c[0].fade, 0.25),
          "a blast with no side: both hands");
    check(event_feel_clips(kEvBlast, 0, nullptr, 4500, c) == 0, "a blast 45 m off: nothing (the sound's rumble)");
    check(event_feel_clips(kEvBlast, 0, nullptr, -1, c) == 0, "a blast with no place: nothing");
    // nothing too strong, nothing a buzz: every kind's gap at least what it plays
    for (int k = 0; k < kEvKinds; k++) {
        for (float d : {0.0f, 500.0f, 2000.0f, 3999.0f}) {
            const int n = event_feel_clips(static_cast<EventFeelKind>(k), 0, nullptr, d, c);
            bool ok = n <= kEvClipsMost;
            for (int i = 0; i < n; i++) {
                ok = ok && c[i].amp > 0 && c[i].amp <= kEvAmpMost && c[i].hold >= 0 && c[i].fade >= 0;
            }
            check(ok, "never past kEvAmpMost");
            if (k != kEvRingStop) check(kEvGap[k] >= span(c, n) - 1e-4f, "a kind's gap at least what it plays");
        }
    }
}

// The room the same as the world (threat_room: x right, y up, z back), the head looking along -z.
ThreatAxes plain() {
    ThreatAxes m{};
    m.f[2] = -1;
    m.r[0] = 1;
    m.u[1] = 1;
    return m;
}

void sides() {
    const ThreatAxes m = plain();
    const float him[3] = {500, 20, -300};
    EvClip c[kEvClipsMost];
    const auto feel = [&](float x, float z, float out[2]) {
        const float at[3] = {him[0] + x, him[1], him[2] + z};
        float w[3], dist = -1;
        out[0] = out[1] = -1;
        if (!blast_way(at, him, w, dist)) return false;
        const ThreatFeel f = threat_feel(m, w, 0, -1, 1.0f);
        const int n = event_feel_clips(kEvBlast, 0, &f, dist, c);
        for (int i = 0; i < n; i++) out[c[i].hand] = c[i].amp;
        return n == 2;
    };
    float a[2];
    check(feel(1000, 0, a) && a[1] > a[0] && close(a[1], kEvAmpMost), "a blast 10 m to his right: the right hand");
    check(feel(-1000, 0, a) && a[0] > a[1] && close(a[0], kEvAmpMost), "10 m to his left: the left hand");
    check(feel(0, -1500, a) && close(a[0], a[1]) && a[0] > 0.5f, "ahead: both alike");
    check(feel(0, 1500, a) && close(a[0], a[1]) && a[0] < 0.9f, "behind: both alike, less");
    check(feel(3000, 0, a) && a[1] > a[0] && close(a[1], 0.45f), "30 m right: weaker");
    check(!feel(4500, 0, a), "45 m: nothing");
    float w[3], d = 0;
    const float zero[3] = {0, 0, 0}, nan[3] = {std::numeric_limits<float>::quiet_NaN(), 0, 0};
    check(!blast_way(zero, him, w, d), "a sound placed nowhere (zeros): no way");
    check(!blast_way(nan, him, w, d) && !blast_way(him, nan, w, d), "not finite: no way");
    check(!blast_way(nullptr, him, w, d) && !blast_way(him, nullptr, w, d), "no place: no way");
    // straight above him: no side known, both hands the same
    const float above[3] = {him[0], him[1] + 1000, him[2]};
    ThreatFeel f;
    if (blast_way(above, him, w, d)) f = threat_feel(m, w, 0, -1, 1.0f);
    check(event_feel_clips(kEvBlast, 0, &f, d, c) == 2 && close(c[0].amp, c[1].amp), "straight above: both alike");
}

void player() {
    EventFeelPlayer p;
    EvClip out[kEvQueueMost];
    check(p.start(kEvRing, 1, nullptr, -1, 0.0) == kEvStarted && p.waiting() == 6, "a ring queued");
    check(p.due(0.0, out) == 1 && out[0].hand == 1 && p.due(0.2, out) == 0 && p.due(0.46, out) == 1, "the trills in time");
    check(p.start(kEvRing, 1, nullptr, -1, 1.0) == kEvTooSoon && p.count.too_soon == 1, "the ring again within 4 s: once");
    p.start(kEvRingStop, 1, nullptr, -1, 1.0);
    check(p.waiting() == 0 && p.count.ring_stopped == 4, "the hang-up stops the rest");
    check(p.start(kEvRing, 0, nullptr, -1, 4.1) == kEvStarted, "a ring after 4 s");
    p.stop_ring();
    check(p.waiting() == 0, "the phone taken out: the ring stops");
    check(p.start(kEvTick, 0, nullptr, -1, 10.0) == kEvStarted && p.start(kEvTick, 0, nullptr, -1, 10.1) == kEvTooSoon &&
              p.due(10.1, out) == 2 && p.start(kEvTick, 0, nullptr, -1, 10.31) == kEvStarted,
          "ticks: one in 0.3 s");
    check(p.start(kEvGood, 0, nullptr, -1, 10.31) == kEvStarted, "another kind is not held up");
    check(p.due(10.32, out) == 4, "both due at once");
    check(p.start(kEvBlast, 0, nullptr, 800, 20.0) == kEvStarted && p.start(kEvBlast, 0, nullptr, 800, 20.2) == kEvTooSoon &&
              p.start(kEvBlast, 0, nullptr, 800, 20.41) == kEvStarted,
          "blasts: one in 0.4 s");
    check(p.start(kEvSurge, 0, nullptr, -1, 20.41) == kEvStarted, "a super combo with them");
    const long late = p.count.late;
    check(p.due(21.5, out) == 0 && p.count.late == late + 6 && p.waiting() == 0, "too late (the game stood still): dropped");
    check(p.start(kEvBlast, 0, nullptr, 5000, 30.0) == kEvNothing && p.count.nothing == 1, "a far blast: nothing, counted");
    // 16 at once at most: the ring (6), bad (4), long (2), surge (2), good (2); the tick then finds no room
    EventFeelPlayer q;
    q.start(kEvRing, 0, nullptr, -1, 50);
    q.start(kEvBad, 0, nullptr, -1, 50);
    q.start(kEvLong, 0, nullptr, -1, 50);
    q.start(kEvSurge, 0, nullptr, -1, 50);
    q.start(kEvGood, 0, nullptr, -1, 50);
    check(q.waiting() == kEvQueueMost && q.start(kEvTick, 0, nullptr, -1, 50) == kEvFull && q.count.full == 1,
          "full: left out");
    const int n = q.due(50.2, out);  // the ring's first trill, bad's four (at 0 and 0.12), long's, surge's, good's two
    bool order = true;
    for (int i = 1; i < n; i++) order = order && out[i - 1].at <= out[i].at;
    check(n == 11 && order && close(out[n - 1].at, 50.12), "eleven due by 0.2 s, in time order");
    q.clear();
    check(q.waiting() == 0, "cleared");
    check(q.start(static_cast<EventFeelKind>(99), 0, nullptr, -1, 60) == kEvNothing, "no such kind: nothing");
}

}  // namespace

int main() {
    names();
    clips();
    sides();
    player();
    std::printf("event_feel_test: %d checks, %d failed\n", g_run, g_failed);
    return g_failed == 0 ? 0 : 1;
}
