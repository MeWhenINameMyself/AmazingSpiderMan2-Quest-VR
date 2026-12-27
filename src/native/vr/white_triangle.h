// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 2, the owner's small white triangle): when the GL layer is asked for a frame's small draws
// (gl_layer.h small_draws_next), and which of them is his. Measured in his video: not fixed in the view and not on the
// buildings, but a small thing in the world that goes along with him. So: while he looks up in play, now and then one frame's
// small draws before the eyes are listed, and a draw seen near the eyes twice, at places of the world far apart, is one that
// travels with him: named in the log. A few frames a run, a few lines; nothing is drawn or left out by it.
// Pure: tests/white_triangle_test.cpp (tools/test_white_triangle.py).
#pragma once

#include <cmath>
#include <vector>

#include "gl/gl_layer.h"

namespace tvr {

struct TriangleWatch {
    static constexpr float kUp = 15.0f;        // degrees he looks up
    static constexpr double kHeld = 0.4;       // seconds of it first
    static constexpr double kEvery = 1.5;      // seconds between two frames asked
    static constexpr int kAsks = 24;           // frames asked in a run at most
    static constexpr int kReports = 3;         // and told: the first list, then what travels with him
    static constexpr float kNear = 600.0f;     // game units (cm) before the eyes
    static constexpr float kApart = 400.0f;    // between the two places of the world

    struct Seen {
        unsigned program = 0, tex = 0;
        int count = 0;
        float at[3] = {0, 0, 0};
        bool told = false;
    };
    int asked = 0, reports = 0;
    double up_since = -1, next = 0;
    long judged = -1;
    std::vector<Seen> seen;

    // `play`: first person play, nothing else on (no menu, phone, cutscene or selfie). True: ask for the next frame.
    bool ask(bool play, float pitch, double now) {
        if (!play || !(pitch >= kUp)) {
            up_since = -1;
            return false;
        }
        if (up_since < 0) up_since = now;
        if (now - up_since < kHeld || now < next || asked >= kAsks || reports >= kReports) return false;
        asked++;
        next = now + kEvery;
        return true;
    }

    // A frame's list, once: the draws of it worth telling now. `first`: the run's first (the nearest few, whatever they are).
    std::vector<glx::SmallDraw> judge(const glx::SmallDraws& s, bool& first) {
        std::vector<glx::SmallDraw> out;
        first = false;
        if (s.frame < 0 || s.frame == judged) return out;
        judged = s.frame;
        for (const glx::SmallDraw& d : s.found) {
            if (!(d.ahead < kNear)) continue;
            Seen* was = nullptr;
            for (Seen& k : seen) {
                if (k.program == d.program && k.count == d.count && k.tex == d.tex[0]) was = &k;
            }
            if (was == nullptr) {
                if (seen.size() >= 256) continue;
                Seen k;
                k.program = d.program, k.count = d.count, k.tex = d.tex[0];
                for (int i = 0; i < 3; i++) k.at[i] = d.at[i];
                seen.push_back(k);
                continue;
            }
            const float x = d.at[0] - was->at[0], y = d.at[1] - was->at[1], z = d.at[2] - was->at[2];
            if (was->told || !(std::sqrt(x * x + y * y + z * z) >= kApart) || reports >= kReports) continue;
            was->told = true;
            out.push_back(d);
        }
        if (out.empty() && reports == 0 && !s.found.empty()) {
            first = true;
            for (const glx::SmallDraw& d : s.found) {
                if (out.size() < 8) out.push_back(d);
            }
        }
        if (!out.empty()) reports++;
        return out;
    }
};

}  // namespace tvr
