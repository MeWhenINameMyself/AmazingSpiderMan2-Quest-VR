// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s: the first webs WHITE for a frame or two, then the suit's dark colour):
// the suit's web colour is told only as the game loads its first silk*.bdae (game/guest.cpp observe_model; his log 21: the
// web left at 98.283, the colour at 98.371). Until the game tells it this run, the colour told in the last run (kept in a
// small file in the app's files folder, written whenever the game tells another) is drawn; with no file, white (silk.bdae's,
// as before). The game's own colour always wins as soon as it is told.
#pragma once

#include <cstdio>
#include <string>

namespace tvr {

inline bool read_web_colour(const std::string& path, unsigned& rgb) {
    FILE* f = std::fopen(path.c_str(), "r");
    if (f == nullptr) return false;
    unsigned v = 0;
    const bool ok = std::fscanf(f, "%6x", &v) == 1 && v <= 0xffffffu;
    std::fclose(f);
    if (ok) rgb = v;
    return ok;
}

inline bool write_web_colour(const std::string& path, unsigned rgb) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (f == nullptr) return false;
    const bool ok = std::fprintf(f, "%06x\n", rgb & 0xffffffu) > 0;
    return std::fclose(f) == 0 && ok;
}

struct WebColourHold {
    enum class Event { kNone, kHeld, kWritten, kWriteFailed };
    bool loaded = false;    // the last run's colour read (once)
    bool have = false;      // ... and there was one
    unsigned last = 0xffffff;  // the colour in the file (the last run's, or this run's once written)
    // Each frame: `known` the game told the suit's web this run (guest::silk_known), `rgb` what it told (guest::silk_rgb).
    // The colour to draw; `ev` what happened (kHeld: the first frame the last run's colour is drawn in its place).
    unsigned step(bool known, unsigned rgb, const std::string& folder, Event* ev = nullptr) {
        if (ev != nullptr) *ev = Event::kNone;
        if (!loaded) {
            loaded = true;
            have = read_web_colour(folder + "/vr_web_colour.txt", last);
            if (!known && have && ev != nullptr) *ev = Event::kHeld;
        }
        if (!known) return have ? last : rgb;
        if (!have || last != rgb) {
            const bool ok = write_web_colour(folder + "/vr_web_colour.txt", rgb);
            have = true;
            last = rgb;
            if (ev != nullptr) *ev = ok ? Event::kWritten : Event::kWriteFailed;
        }
        return rgb;
    }
};

}  // namespace tvr
