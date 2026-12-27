// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 25: a Quest 2, 3S or Pro, or any headset that lacks something the port uses): model headsets
// and graphics chips that lack each feature, through xr/fallbacks.h: what runs instead, said in the log (never a quiet off).
//  - the refresh rate: each model's offered rates and every option (72, 80, 90, 120): the same choice as up to 1.0.0 (the
//    most offered at or below the option, else the lowest), and a rate not offered is named with what runs instead;
//  - the picture's line where the game made no anti-aliased scene: Anti-aliasing on the chip On says it has nothing to work
//    on (1.0.0 said only "the game's anti-aliasing off", and nothing of the option);
//  - the picture's line where the chip offers no foveation: said (1.0.0 said "foveation 3 now" over nothing foveated).
// Run by tools/test_fallbacks.py.
#include <cstdio>
#include <string>
#include <vector>

#include "xr/fallbacks.h"

namespace {
int bad = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    bad += ok ? 0 : 1;
}
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

// 1.0.0's choice (xr_openxr.cpp set_refresh up to 1.0.0), the reference the pick must keep
float choice_100(float hertz, const std::vector<float>& rates) {
    float chosen = 0, lowest = 0;
    for (const float rate : rates) {
        if (rate <= hertz + 0.5f && rate > chosen) chosen = rate;
        if (lowest <= 0.0f || rate < lowest) lowest = rate;
    }
    if (hertz <= 0.0f || lowest <= 0.0f) return 0;
    return chosen <= 0.0f ? lowest : chosen;
}

struct Model {
    const char* name;
    std::vector<float> rates;
};
}  // namespace

int main() {
    using namespace quest;
    const Model models[] = {{"a Quest 3 (72 80 90 120)", {72, 80, 90, 120}},
                            {"a Quest 2 (60 72 80 90 120)", {60, 72, 80, 90, 120}},
                            {"a Quest 3S offering 72 90 120", {72, 90, 120}},
                            {"a Quest Pro (72 90)", {72, 90}},
                            {"a first Quest (60 72)", {60, 72}},
                            {"a PC headset (90 only)", {90}},
                            {"a runtime that lists no rates", {}}};
    for (const Model& m : models) {
        for (const float want : {72.0f, 80.0f, 90.0f, 120.0f}) {
            const RefreshPick p = pick_refresh(want, m.rates);
            const std::string words = refresh_words(want, m.rates, p);
            bool listed = false;
            for (const float r : m.rates) listed = listed || (r > want - 0.5f && r < want + 0.5f);
            char what[300];
            std::snprintf(what, sizeof what, "%s, the option %d Hz: %d Hz (1.0.0's choice %d), %s: \"%s\"", m.name,
                          static_cast<int>(want), static_cast<int>(p.chosen), static_cast<int>(choice_100(want, m.rates)),
                          p.exact ? "its own" : "not its own", words.c_str());
            bool ok = p.chosen == choice_100(want, m.rates) && p.exact == listed;
            if (m.rates.empty()) {
                ok = ok && p.chosen == 0 && has(words, "offers none") && has(words, "not asked");
            } else if (listed) {
                ok = ok && words == "[openxr] refresh rate " + std::to_string(static_cast<int>(want)) + " Hz";
            } else {
                ok = ok && has(words, "is not offered by this headset") &&
                     has(words, (std::to_string(static_cast<int>(p.chosen)) + " Hz, the").c_str()) &&
                     has(words, p.chosen < want ? "the nearest below it" : "the lowest it has");
            }
            check(ok, what);
        }
    }
    check(pick_refresh(0, {72, 90}).chosen == 0, "no rate wanted: none asked");
    const std::string missing = refresh_missing_words(90);
    check(has(missing, "no XR_FB_display_refresh_rate") && has(missing, "90 Hz not asked"),
          "a runtime without XR_FB_display_refresh_rate: \"" + missing + "\"");

    // the scene's anti-aliasing where the game made none (a Quest 2 or Pro on the game's lighter profile, or its option Off)
    const std::string none_on = aa_none_words(true, true, 1), none_off = aa_none_words(true, false, 1),
                      none_nofov = aa_none_words(true, true, 0), first = aa_none_words(false, true, -1);
    check(has(none_on, "without its 4x anti-aliasing") && has(none_on, "lighter graphics profile") &&
              has(none_on, "Anti-aliasing on the chip: On, nothing to work on") && has(none_on, "foveated") &&
              !has(none_on, "not foveated") && !has(none_on, "the game's anti-aliasing off:"),
          "no anti-aliased scene, the chip's option On: \"" + none_on + "\"");
    check(has(none_off, "Anti-aliasing on the chip: off (Performance > Anti-aliasing on the chip)"),
          "... the option Off: \"" + none_off + "\"");
    check(has(none_nofov, "not foveated (the chip offers no foveation)"), "... and a chip without foveation: \"" + none_nofov + "\"");
    check(first == "not made yet (the game's first surfaces)", "before the first 3D frame: 1.0.0's words");

    // foveation where the chip offers none; where it does (or not asked yet), 1.0.0's words exactly
    check(foveation_words(3, 3, true, 1) == "foveation 3 now (option 3 dynamic)" &&
              foveation_words(1, 3, false, -1) == "foveation 1 now (option 3)",
          "foveation offered: 1.0.0's words");
    const std::string nofov = foveation_words(3, 3, true, 0);
    check(has(nofov, "foveation 3 now (option 3 dynamic); NOT OFFERED by this graphics chip") && has(nofov, "every dot drawn whole"),
          "a chip without foveation: \"" + nofov + "\"");

    std::printf("fallbacks_test: %s\n", bad == 0 ? "every case holds" : "FAILED");
    return bad == 0 ? 0 : 1;
}
