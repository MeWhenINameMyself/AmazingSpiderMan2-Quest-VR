// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 89f; the idea: @jasariisari's P012): two small things of the phone and the web wings, plain C++ (tests/phone_moves_test.cpp).
//
//  PhoneStick: the stick of the hand that holds the phone turns its pages. A short click of THAT stick alone gives it back to him (he walks
//  or turns as ever, the phone still in his hand), a second one takes it back. Both sticks clicked stay the recentre, and a stick that is
//  pushed as it changes hands does nothing until it has been let go to the middle: a page never becomes a step, nor a turn a page.
//
//  GlideRecord: how far one glide of his web wings went, level, from place to place (never the head's or the hands' own motion); 25, 75 and
//  150 m are bronze, silver and gold. The farthest is kept in <data folder>/vr_records.txt.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace tvr {

struct PhoneStick {
    static constexpr double kMost = 0.45, kOther = 0.25;  // s: a click this long at most; the other stick's click not nearer than that
    static constexpr float kMiddle = 0.21f;
    bool moves = false;     // the stick is his legs' (or his turn's), not the phone's
    bool rests = false;     // it waits for the middle
    int hand = -1;
    double at = -10, other_at = -10;
    bool was = true, spoiled = true;

    void begin(int h) { *this = PhoneStick{}, hand = h, rests = true; }
    // Once a frame while the phone's screen is on. x, y, click: the holding hand's stick; other: the other stick's click. True: it changed.
    bool step(float x, float y, bool click, bool other, bool may, double now) {
        const bool middle = std::isfinite(x) && std::isfinite(y) && std::fabs(x) < kMiddle && std::fabs(y) < kMiddle;
        if (middle) rests = false;
        if (other) other_at = now;
        bool made = false;
        if (click && !was) at = now, spoiled = !may || now - other_at < kOther;
        if (click && (other || !may)) spoiled = true;
        if (!click && was) made = may && !spoiled && !other && now - at < kMost;
        was = click;
        if (made) moves = !moves, rests = !middle;
        return made;
    }
    bool pages() const { return !moves && !rests; }
    bool legs() const { return moves && !rests; }
};

// ---- small numbers kept between sessions: "word value" lines
struct Records {
    std::map<std::string, float> best;
    std::string file;
    void load(const std::string& path) {
        file = path;
        best.clear();
        if (FILE* f = std::fopen(path.c_str(), "r")) {
            char line[160], word[64];
            float v = 0;
            while (std::fgets(line, sizeof line, f) != nullptr) {
                if (std::sscanf(line, "%63s %f", word, &v) == 2 && std::isfinite(v) && std::fabs(v) < 1e7f) best[word] = v;
            }
            std::fclose(f);
        }
    }
    float get(const char* word) const {
        const auto i = best.find(word);
        return i == best.end() ? 0.0f : i->second;
    }
    // Kept as a whole new file put in the old one's place: a battery that dies as it is written loses nothing.
    bool keep(const char* word, float v) {
        best[word] = v;
        if (file.empty()) return false;
        const std::string part = file + ".new";
        FILE* f = std::fopen(part.c_str(), "w");
        if (f == nullptr) return false;
        bool ok = true;
        for (const auto& b : best) ok = std::fprintf(f, "%s %.2f\n", b.first.c_str(), static_cast<double>(b.second)) > 0 && ok;
        ok = std::fclose(f) == 0 && ok;
#ifdef _WIN32
        if (ok) std::remove(file.c_str());
#endif
        if (ok && std::rename(part.c_str(), file.c_str()) == 0) return true;
        std::remove(part.c_str());
        return false;
    }
};

struct GlideRecord {
    static constexpr float kBronze = 25, kSilver = 75, kGold = 150;  // m
    static constexpr double kStep = 0.10, kGap = 0.35;                // s between two places taken; longer apart is no flight (a loading, a scene)
    static constexpr float kFastest = 120;                             // m/s: farther than that is no flight either (he was put somewhere)
    bool on = false;
    double at = 0, since = 0;
    float x = 0, y = 0, metres = 0;

    static const char* medal(float m) { return m >= kGold ? "gold" : m >= kSilver ? "silver" : m >= kBronze ? "bronze" : ""; }
    // His place in metres, level. `gliding`: his arms are out AND the game has him in the air.
    void step(bool gliding, float px, float py, double now) {
        if (!gliding || !std::isfinite(px) || !std::isfinite(py)) return;
        if (!on) {
            on = true, since = at = now, x = px, y = py, metres = 0;
            return;
        }
        if (now - at < kStep) return;
        const float d = std::hypot(px - x, py - y);
        if (now - at <= kGap && d <= kFastest * static_cast<float>(now - at)) metres += d;
        at = now, x = px, y = py;
    }
    // The glide is over: its metres (0: there was none).
    float end() {
        const float m = on ? metres : 0;
        *this = GlideRecord{};
        return m;
    }
};

}  // namespace tvr
