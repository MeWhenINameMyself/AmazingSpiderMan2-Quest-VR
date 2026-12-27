// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 88; the owner: the test's logs give "EVERYTHING and ANYTHING you need to refine and perfect"): what
// the log says of play beside the features' own lines: every buzz and sound asked for and what became of it, the tries that became
// nothing (a punch too short, a pull too soft) with their numbers, each swing in one line. Pure (tests/play_log_test.cpp); in the
// frame: vr/play_told.inl.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

namespace tvr::playlog {

// So many lines a minute, the rest counted (gone(): how many since it was last asked).
struct Cap {
    int most = 20;
    double from = -1e9;
    int n = 0;
    long left = 0;
    bool take(double now) {
        if (now - from >= 60.0 || now < from) from = now, n = 0;
        if (n < most) return n++, true;
        left++;
        return false;
    }
    long gone() {
        const long l = left;
        left = 0;
        return l;
    }
};

// The buzzes: frames each hand was given one, by kind, and those an option kept from him.
struct Feels {
    static constexpr int kKinds = 5;  // tasm2vr.cpp Feel: combat, swing, touch, menu, sound
    long n[2][kKinds] = {}, off[kKinds] = {};
    float most[2][kKinds] = {};
    float now[2] = {0, 0};  // the last frame's (the recorder's)
    void given(int hand, int kind, float s) {
        if (hand < 0 || hand > 1 || kind < 0 || kind >= kKinds) return;
        n[hand][kind]++;
        most[hand][kind] = std::max(most[hand][kind], s);
        now[hand] = std::max(now[hand], s);
    }
    void refused(int kind) {
        if (kind >= 0 && kind < kKinds) off[kind]++;
    }
    // "left: combat 12 (0.80), ...; right: ...; kept off by an option: ..."; empty: none. Starts over.
    std::string words() {
        static const char* const kName[kKinds] = {"combat", "swing", "touch", "menu", "sound"};
        std::string out;
        char t[64];
        for (int h = 0; h < 2; h++) {
            bool any = false;
            for (int k = 0; k < kKinds; k++) {
                if (n[h][k] == 0) continue;
                std::snprintf(t, sizeof t, "%s%s %ld (%.2f)", any ? ", " : h == 0 ? "left: " : out.empty() ? "right: " : "; right: ", kName[k], n[h][k],
                              static_cast<double>(most[h][k]));
                out += t, any = true;
            }
        }
        bool any = false;
        for (int k = 0; k < kKinds; k++) {
            if (off[k] == 0) continue;
            std::snprintf(t, sizeof t, "%s%s %ld", any ? ", " : out.empty() ? "kept off by an option: " : "; kept off by an option: ", kName[k], off[k]);
            out += t, any = true;
        }
        const float keep[2] = {now[0], now[1]};
        *this = Feels{};
        now[0] = keep[0], now[1] = keep[1];
        return out;
    }
};

// The port's sounds through the game (spidey_sense.cpp game_sound): asked on one thread, begun on another. `name` a literal.
class Sounds {
public:
    struct Told {
        const char* name = nullptr;
        double waited = 0, since_same = -1;  // s; -1: none before it
        bool ok = false;
    };
    void asked(const char* name, bool queued) {
        std::lock_guard<std::mutex> l(m_);
        Row& r = row(name);
        r.asked++;
        if (!queued) r.full++;
    }
    void begun(const char* name, double asked_at, double now, bool ok) {
        std::lock_guard<std::mutex> l(m_);
        Row& r = row(name);
        Told t{name, asked_at > 0 ? now - asked_at : 0.0, r.last > 0 ? now - r.last : -1.0, ok};
        if (ok) r.begun++, r.last = now, r.worst = std::max(r.worst, t.waited);
        else r.refused++;
        // (worth a line of its own: not played, late, or the same one twice)
        if ((!ok || t.waited > 0.030 || (t.since_same >= 0 && t.since_same < 0.12)) && told_n_ < kTold) told_[told_n_++] = t;
    }
    int take(Told* out, int most) {
        std::lock_guard<std::mutex> l(m_);
        const int n = std::min(told_n_, most);
        std::copy(told_.begin(), told_.begin() + n, out);
        told_n_ = 0;
        return n;
    }
    std::string words() {
        std::lock_guard<std::mutex> l(m_);
        std::string out;
        char t[160];
        for (int i = 0; i < n_; i++) {
            Row& r = rows_[i];
            if (r.asked == 0 && r.begun == 0 && r.refused == 0) continue;
            std::snprintf(t, sizeof t, "%s%s asked %ld, begun %ld (%.0f ms at most after)", out.empty() ? "" : "; ", r.name, r.asked, r.begun, r.worst * 1000.0);
            out += t;
            if (r.refused != 0) std::snprintf(t, sizeof t, ", the game refused %ld", r.refused), out += t;
            if (r.full != 0) std::snprintf(t, sizeof t, ", no room %ld", r.full), out += t;
            r.asked = r.begun = r.refused = r.full = 0, r.worst = 0;
        }
        return out;
    }

private:
    struct Row {
        const char* name = "";
        long asked = 0, begun = 0, refused = 0, full = 0;
        double last = -1, worst = 0;
    };
    static constexpr int kRows = 24, kTold = 16;
    Row& row(const char* name) {
        for (int i = 0; i < n_; i++) {
            if (std::strcmp(rows_[i].name, name) == 0) return rows_[i];
        }
        if (n_ < kRows) return rows_[n_++] = Row{name}, rows_[n_ - 1];
        return rows_[kRows - 1];
    }
    std::mutex m_;
    std::array<Row, kRows> rows_{};
    std::array<Told, kTold> told_{};
    int n_ = 0, told_n_ = 0;
};

// The game's own sounds, by the names its code asks for them: how often each, and its web sounds with their time (beside the port's:
// a web heard twice). Names are the game's: read once, copied. Any thread; nothing waits long.
class Heard {
public:
    struct Web {
        char name[48] = "";
        double at = 0;
    };
    void add(const char* name, double now, bool ours) {
        if (name == nullptr || ours) return;
        char n[48];
        std::size_t len = 0;
        while (len < sizeof n - 1 && name[len] != 0) {
            const char c = name[len];
            if (c < 0x21 || c > 0x7e) return;  // (no name)
            n[len++] = c;
        }
        if (len < 3) return;
        n[len] = 0;
        std::lock_guard<std::mutex> l(m_);
        if (std::strstr(n, "web") != nullptr && web_n_ < kWebs) std::memcpy(web_[web_n_].name, n, len + 1), web_[web_n_++].at = now;
        unsigned at = 2166136261u;
        for (std::size_t i = 0; i < len; i++) at = (at ^ static_cast<unsigned char>(n[i])) * 16777619u;
        for (int k = 0; k < kNames; k++) {
            Row& r = rows_[(at + static_cast<unsigned>(k)) % kNames];
            if (r.name[0] == 0) std::memcpy(r.name, n, len + 1);
            else if (std::strcmp(r.name, n) != 0) continue;
            r.n++;
            return;
        }
        more_++;
    }
    int webs(Web* out, int most) {
        std::lock_guard<std::mutex> l(m_);
        const int n = std::min(web_n_, most);
        std::copy(web_.begin(), web_.begin() + n, out);
        web_n_ = 0;
        return n;
    }
    // the names since the last time, the most heard first, as many as fit in `room` letters
    std::string words(std::size_t room = 850) {
        std::lock_guard<std::mutex> l(m_);
        std::array<const Row*, kNames> by{};
        int n = 0;
        for (const Row& r : rows_) {
            if (r.n > 0) by[static_cast<std::size_t>(n++)] = &r;
        }
        std::sort(by.begin(), by.begin() + n, [](const Row* a, const Row* b) { return a->n != b->n ? a->n > b->n : std::strcmp(a->name, b->name) < 0; });
        std::string out;
        char t[72];
        int i = 0;
        for (; i < n; i++) {
            std::snprintf(t, sizeof t, "%s%s %ld", out.empty() ? "" : ", ", by[static_cast<std::size_t>(i)]->name, by[static_cast<std::size_t>(i)]->n);
            if (out.size() + std::strlen(t) > room) break;
            out += t;
        }
        if (i < n) std::snprintf(t, sizeof t, " and %d more names", n - i), out += t;
        for (Row& r : rows_) r.n = 0;
        more_ = 0;
        return out;
    }

private:
    struct Row {
        char name[48] = "";
        long n = 0;
    };
    static constexpr int kNames = 256, kWebs = 16;
    std::mutex m_;
    std::array<Row, kNames> rows_{};
    std::array<Web, kWebs> web_{};
    int web_n_ = 0;
    long more_ = 0;
};

// A try, frame by frame, that becomes the thing or does not: the best it was. step() is true once, when it ended as nothing.
struct Try {
    static constexpr double kGap = 0.12;  // s: seen again within it, the same try
    double begun = -1, last = -1;
    float best = 0, a = 0, b = 0;  // the best share of what it needs, and its two numbers then
    int why = 0;
    bool became = false;
    // `on`: this frame is one; `share` 0..1 how near; `done`: it became the thing (now, or within the gap)
    bool step(double now, bool on, bool done, float share = 0, float na = 0, float nb = 0, int nwhy = 0) {
        if (begun < 0) {
            if (!on || done) return false;
            *this = Try{};
            begun = now;
        }
        if (done) became = true;
        if (on) {
            last = now;
            if (share >= best) best = share, a = na, b = nb, why = nwhy;
            return false;
        }
        if (now - last <= kGap) return false;
        const bool nothing = !became;
        begun = -1;
        return nothing;
    }
};

// One swing, from the web that bears him to its let-go: a line of it.
struct Swing {
    bool on = false;
    double from = 0;
    float in = 0, fastest = 0, last = 0, low = 0, high = 0, start = 0, rope = 0, shortest = 1e9f;
    int hands = 0;  // bits: which hands' webs bore him
    // true once: it is over (`now` - from s long). `up`: m, his height in the world; `length` of the web that bears him, m (0: unknown)
    bool step(bool swinging, double now, float speed, float up, float length, int which) {
        if (!std::isfinite(speed)) speed = last;
        if (!std::isfinite(up)) up = on ? high : 0;
        if (swinging && !on) {
            *this = Swing{};
            on = true, from = now, in = speed, start = low = high = up, rope = length;
        }
        if (!on) return false;
        if (!swinging) return on = false, true;
        last = speed, fastest = std::max(fastest, speed), low = std::min(low, up), high = std::max(high, up), hands |= which;
        if (length > 0) shortest = std::min(shortest, length), rope = rope > 0 ? rope : length;
        return false;
    }
};

}  // namespace tvr::playlog
