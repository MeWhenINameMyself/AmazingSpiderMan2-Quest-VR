// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (vis67; the owner's rule: never black). The game's own picture goes black now and then: its first
// cutscene ("story01_mission01") opens with about 5 s of an EXACTLY black screen (every log with the eyes' counts, 0.6.6 to
// 0.6.9: 0 of 4096 dots drawn in both eyes, whatever the port's way: the watch's older ways black too), and it fades in from
// black after a cutscene. Around him in 3D that was a black world. Here: while the eyes' pictures are counted black (the
// watch's counts, tasm2vr.cpp eyes_dots: either eye under 1% drawn), the eyes' layer is laid over the menus' calm place (the
// headset's cube layer, xr/stage.h) and cross-faded to it; the game's picture is still drawn and given each frame, and the
// first count that is not black fades it back in. Coming into 3D from the calm place alone (the loading, a cutscene waiting
// for the game's projection), the picture starts covered and fades in once a count says it is drawn: no black first frames.
// 0.6.11 (v68; the owner's 0.6.10: the intro cutscene "fades back out to like the main menu background and then it goes
// back into the game"): the film's own cuts to black between two shots (0.9 to 1.8 s in his logs 20 and 21) were covered like
// that too. Now only a scene's opening (no picture drawn yet since 3D began) is covered at once; once a picture was shown, a
// black is the film's own and shown as it is, unless it lasts past kFilm seconds of shown frames.
// Pure: tests/dark_cover_test.cpp (tools/test_dark_cover.py); the GL pass: vr/dark_cover_gl.h.
#pragma once

#include <algorithm>

namespace tvr {

struct DarkCover {
    static constexpr int kEnter = 2;          // black counts in a row (a quarter of a second apart) before it covers
    static constexpr float kFade = 0.3f;      // seconds of the cross-fade, either way
    static constexpr double kStale = 1.0;     // seconds with no count while covering: the picture given back (never stuck)
    static constexpr double kEvery = 0.25;    // the counts wanted this often while it covers or doubts
    static constexpr float kFilm = 2.75f;     // 0.6.11: seconds a black after a drawn picture is left as the game's own
    enum class Event { kNone, kCovered, kUncovered, kStale };

    bool on = false;        // the calm place under the eyes' layer this frame (covering, or fading either way)
    bool covering = false;  // the picture taken as black: fading to the calm place, or held there
    bool assumed = false;   // covering since the 3D picture began after the calm place alone (not yet counted)
    float alpha = 1.0f;     // the game's picture over the calm place: 1 opaque (the cover off), 0 the calm place alone
    int black_run = 0;      // black counts in a row
    bool seen = false;      // 0.6.11: a picture was drawn since 3D began (the opening is over)
    float black_for = 0;    // 0.6.11: seconds of frames shown since the first black count in a row (a hitch counts a little)
    double last_count = -1, since = -1;
    // since the last log line: covers begun (counted black, assumed), the longest (s), frames with the cover on, stale
    long covers = 0, assumes = 0, frames = 0, stales = 0;
    long cuts = 0;  // 0.6.11: blacks left as the film's own (two counts or more, ended before kFilm)
    double longest = 0;

    bool wants_counts() const { return on || covering || black_run > 0; }

    // A count of the eyes' pictures as the headset gets them at `now`: `black` either eye's under 1% drawn.
    Event count(bool black, double now) {
        last_count = now;
        if (black) {
            black_run++;
            if (covering) return Event::kNone;
            if (black_run < kEnter) return Event::kNone;
            if (seen && black_for < kFilm) return Event::kNone;  // (0.6.11: the film's own cut to black)
            covering = on = true;
            assumed = false;
            since = now;
            covers++;
            return Event::kCovered;
        }
        if (!covering && black_run >= kEnter) cuts++;
        black_run = 0;
        black_for = 0;
        seen = true;
        if (!covering) return Event::kNone;
        covering = assumed = false;
        longest = std::max(longest, now - since);
        return Event::kUncovered;
    }

    // 0.6.11: 3D begins (after a menu, the loading, a screen): no picture of it drawn yet.
    void opens() { seen = false; }

    // The 3D picture begins after a frame of the calm place alone: covered from its first frame until a count says it is
    // drawn (the count asked at once by the caller).
    void assume(double now) {
        if (covering) return;
        covering = on = assumed = true;
        alpha = 0.0f;
        black_run = kEnter;
        since = last_count = now;
        assumes++;
    }

    // Each frame: `allowed` (the option on, the calm place made, a 3D frame given to the headset), `fresh` (the game drew a
    // new picture this frame: one that can be counted; a frame with none shows the last, so its clock of no counts does
    // not run), `dt` seconds since the last. Returns the game's picture's weight over the calm place this frame (1:
    // opaque, the cover off).
    float step(bool allowed, bool fresh, double now, float dt, Event* stale = nullptr) {
        if (!allowed) {
            if (covering) longest = std::max(longest, now - since);
            on = covering = assumed = false;
            alpha = 1.0f;
            black_run = 0;
            black_for = 0;
            return alpha;
        }
        if (black_run > 0 && !covering) black_for += std::clamp(dt, 0.0f, 0.1f);
        if (!fresh && last_count >= 0) last_count = std::min(now, last_count + std::clamp(static_cast<double>(dt), 0.0, 0.1));
        if (covering && fresh && now - last_count > kStale) {  // (no counts of drawn pictures: never left covered)
            covering = assumed = false;
            black_run = 0;
            black_for = 0;
            longest = std::max(longest, now - since);
            stales++;
            if (stale != nullptr) *stale = Event::kStale;
        }
        const float d = std::clamp(dt, 0.0f, 0.1f) / kFade;
        alpha = covering ? std::max(0.0f, alpha - d) : std::min(1.0f, alpha + d);
        if (!covering && alpha >= 1.0f) on = false;
        if (on) frames++;
        return alpha;
    }

    void told() {
        covers = assumes = frames = stales = cuts = 0;
        longest = 0;
    }
};

}  // namespace tvr
