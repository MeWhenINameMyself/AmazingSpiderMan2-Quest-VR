// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.10 (vis67) the calm place under the game's black pictures (vr/dark_cover.h): the owner's 0.6.9 log 19 at 45.594-46.391
// (the watch over the eyes' pictures at levels 1, 2 and 0 "a dark moment of the game's") was the opening of the game's
// first cutscene, black dot for dot for about 5 s in every log with counts. Here, as the frame runs it at 72 Hz with the
// counts four a second: that black covered by the calm place from the second black count and cross-faded to it, drawn
// again faded back in at the first count that is drawn, never stuck covered without counts of drawn pictures, not stuck
// by frames with no new picture, the 3D picture after the calm place alone covered from its very first frame, a single
// black count (a cut) never covering, the option off or the calm place not made never covering, and its log's counts.
// Run by tools/test_dark_cover.py.
#include "vr/dark_cover.h"

#include <cmath>
#include <cstdio>

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%g)\n", what, v);
}

constexpr double kFrame = 1.0 / 72.0;

// The frame's loop: counts started every 0.25 s (the option on and the calm place made: tasm2vr.cpp dots_every), each
// ready two frames later.
struct Run {
    DarkCover d;
    double now = 0, next = 0;
    int pending = -1;  // frames until a started count is ready
    bool pending_black = false;
    long dark_frames = 0;  // frames the eyes showed black uncovered (the picture black, alpha 1)
    long frames = 0;
    // one frame: `black` the game's picture this frame; `fresh` a new one drawn; `allowed` the option and the calm place
    float frame(bool black, bool fresh = true, bool allowed = true) {
        if (pending >= 0 && --pending < 0) d.count(pending_black, now);
        if (fresh && pending < 0 && now >= next) {
            pending = 2;
            pending_black = black;
            next = now + DarkCover::kEvery;
        }
        const float a = d.step(allowed, fresh, now, static_cast<float>(kFrame));
        if (black && a > 0.999f) dark_frames++;
        frames++;
        now += kFrame;
        return a;
    }
    void seconds(double s, bool black, bool fresh = true, bool allowed = true) {
        const double until = now + s;
        while (now < until) frame(black, fresh, allowed);
    }
};
}  // namespace

int main() {
    {  // 0.6.11 (the owner's 0.6.10 intro, log 21 at 42.3-47.9): the calm place, 0.9 s of black, the picture 2.9 s, the film's
       // own cut to black of 1.2 s, the picture again; then 1.8 s of black with a second's hitch in it (74.6-76.4)
        Run r;
        r.d.opens();
        r.d.assume(r.now);
        r.next = r.now;
        r.seconds(0.9, true);
        check(r.dark_frames == 0 && r.d.covering, "the opening's black: covered from its first frame");
        r.seconds(2.9, false);
        check(!r.d.on && r.d.alpha == 1.0f, "the first shot: shown");
        float least = 1.0f;
        for (int i = 0; i < 86; i++) least = std::fmin(least, r.frame(true));
        for (int i = 0; i < 72; i++) least = std::fmin(least, r.frame(false));
        check(least == 1.0f && !r.d.on && r.d.covers == 0, "a cut to black between two shots: no backdrop, the picture opaque",
              least);
        for (int i = 0; i < 30; i++) least = std::fmin(least, r.frame(true));
        r.now += 1.0;  // the game's step took a second
        least = std::fmin(least, r.d.step(true, true, r.now, 1.0f));
        for (int i = 0; i < 30; i++) least = std::fmin(least, r.frame(true));
        for (int i = 0; i < 72; i++) least = std::fmin(least, r.frame(false));
        check(least == 1.0f && r.d.covers == 0, "the cut from the film into play, a load's hitch in it: no backdrop", least);
        check(r.d.cuts == 2, "the film's cuts told", static_cast<double>(r.d.cuts));
    }
    {  // a black that lasts after a picture: the calm place after kFilm, not before
        Run r;
        r.seconds(3.0, false);
        r.seconds(DarkCover::kFilm - 0.1, true);
        check(!r.d.on, "a black shorter than kFilm after a picture: the film's own");
        r.seconds(1.2, true);
        check(r.d.covering && r.d.alpha == 0.0f && r.d.covers == 1, "a lasting black: the calm place (never a black world)");
        r.d.opens();
        check(!r.d.seen, "3D begins anew: an opening again");
    }
    {  // log 19: 5 s of the game's black as 3D begins (its first cutscene's opening), then drawn
        Run r;
        check(!r.d.on && r.d.alpha == 1.0f, "not begun: the cover off, the picture opaque");
        const long before = r.dark_frames;
        r.seconds(5.0, true);
        const long black_shown = r.dark_frames - before;
        check(r.d.covering && r.d.on && r.d.alpha == 0.0f, "5 s of black: the calm place alone at the end", r.d.alpha);
        // the black seen before the cover: at most the two counts' wait (0.25 s, two frames each) plus a frame
        check(black_shown <= 72 * 0.5 + 6, "frames of black shown before the calm place covers it (at most 0.5 s)",
              static_cast<double>(black_shown));
        check(r.d.covers == 1, "one cover", static_cast<double>(r.d.covers));
        r.seconds(0.6, false);  // drawn again: the next count (0.25 s) then 0.3 s of fade
        check(!r.d.covering, "drawn again: uncovered");
        r.seconds(0.5, false);
        check(!r.d.on && r.d.alpha == 1.0f, "faded back in, the cover off", r.d.alpha);
        check(r.d.longest > 4.2 && r.d.longest < 5.3, "the longest cover (s)", r.d.longest);
        check(r.d.frames > 0, "frames counted");
        r.d.told();
        check(r.d.covers == 0 && r.d.frames == 0 && r.d.longest == 0, "told: the counts start again");
    }
    {  // the fade is gradual both ways: no jump of more than a frame's step
        Run r;
        float last = 1.0f, most = 0.0f;
        for (int i = 0; i < 72 * 4; i++) {
            const float a = r.frame(true);
            most = std::fmax(most, std::fabs(a - last));
            last = a;
        }
        for (int i = 0; i < 72 * 2; i++) {
            const float a = r.frame(false);
            most = std::fmax(most, std::fabs(a - last));
            last = a;
        }
        check(most <= static_cast<float>(kFrame / DarkCover::kFade) + 1e-4f, "the cross-fade's step a frame", most);
        check(last == 1.0f, "faded in");
    }
    {  // a single black count (a cut, a flash): never covered
        DarkCover d;
        d.count(false, 0.0);
        d.count(true, 0.25);
        check(!d.covering && !d.on, "one black count: not covered");
        d.count(false, 0.5);
        d.count(true, 0.75);
        d.count(false, 1.0);
        check(!d.covering && d.covers == 0, "black counts never two in a row: never covered");
    }
    {  // covered, then no count of a drawn picture for a second: given back (never stuck)
        DarkCover d;
        d.count(true, 0.0);
        d.count(true, 0.25);
        check(d.covering, "two black counts: covered");
        DarkCover::Event ev = DarkCover::Event::kNone;
        double t = 0.25;
        for (int i = 0; i < 72 * 2 && ev == DarkCover::Event::kNone; i++) d.step(true, true, t += kFrame, kFrame, &ev);
        check(ev == DarkCover::Event::kStale && !d.covering, "no counts: given back", t);
        check(t - 0.25 > DarkCover::kStale - 0.05 && t - 0.25 < DarkCover::kStale + 0.1, "given back after kStale (s)", t - 0.25);
        check(d.stales == 1, "the stale told", static_cast<double>(d.stales));
    }
    {  // covered, the game drawing no new picture for 3 s (the last, black, shown): not given back meanwhile
        DarkCover d;
        d.count(true, 0.0);
        d.count(true, 0.25);
        DarkCover::Event ev = DarkCover::Event::kNone;
        double t = 0.25;
        for (int i = 0; i < 72 * 3; i++) d.step(true, false, t += kFrame, kFrame, &ev);
        check(ev == DarkCover::Event::kNone && d.covering && d.alpha == 0.0f, "no new picture: still covered");
        for (int i = 0; i < 10; i++) d.step(true, true, t += kFrame, kFrame, &ev);
        check(d.covering, "pictures again: the clock goes on from where it stood, not stale at once");
    }
    {  // 3D begun after the calm place alone (the loading, a cutscene's wait): covered from the first frame
        Run r;
        r.d.assume(r.now);
        r.next = r.now;  // (the count asked at once)
        const float first = r.frame(true);
        check(first == 0.0f && r.d.on, "the first 3D frame after the calm place: the calm place alone", first);
        r.seconds(3.0, true);
        check(r.dark_frames == 0, "a black opening after the calm place: never a black frame",
              static_cast<double>(r.dark_frames));
        check(r.d.covering && r.d.assumes == 1 && r.d.covers == 0, "assumed, then counted black: still the one cover");
        r.seconds(0.8, false);
        check(!r.d.on && r.d.alpha == 1.0f, "drawn: faded in");
    }
    {  // 3D begun after the calm place, the picture drawn at once: shown within a few frames and a fade
        Run r;
        r.d.assume(r.now);
        r.next = r.now;
        int frames = 0;
        while (r.d.on && frames < 200) r.frame(false), frames++;
        check(frames <= 3 + static_cast<int>(DarkCover::kFade * 72) + 2, "drawn at once: in after the count and the fade",
              frames);
    }
    {  // the option off (or the calm place not made): never covered, the picture as the game has it
        Run r;
        r.seconds(1.0, false, true);
        r.seconds(5.0, true, true, false);
        check(!r.d.on && r.d.alpha == 1.0f && r.d.frames == 0, "not allowed: never covered");
        // allowed again while still black: covered after its counts
        r.seconds(3.5, true, true, true);
        check(r.d.on, "allowed again in the black: covered");
        r.frame(true, true, false);
        check(!r.d.on && !r.d.covering && r.d.alpha == 1.0f, "out of 3D: off at once");
    }
    {  // counts wanted four a second while it covers or doubts, else the watch's pace
        DarkCover d;
        check(!d.wants_counts(), "drawn: no quick counts");
        d.count(true, 0.0);
        check(d.wants_counts(), "a black count: quick counts");
        d.count(false, 0.25);
        check(!d.wants_counts(), "drawn again: not");
    }
    std::printf(g_bad == 0 ? "dark_cover_test: every case holds\n" : "dark_cover_test: %d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
