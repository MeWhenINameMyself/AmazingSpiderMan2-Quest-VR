// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107, point 9): WHAT HOUSES HIDE, COUNTED ONLY. The game has a check of its own for things that stand behind
// houses (EnableDynamicOcclusion); it stays off, since 0.6.2: its list is two pictures old and it asks one eye. Whether a check of the port's
// own is worth its cost, only the owner's own ways through the city can tell. So, while the test recorder is on, one picture in kEvery is
// looked at: which of the city's things that the game is about to draw stand behind one house for BOTH eyes. Nothing is ever left out.
// The houses: the game's own 486 boxes (level_01.docc: "DOCC", version, how many, then 8 corners of 3 floats each, in cm; z is up).
// The rule is the game's (0x1568bc, 0x1566a4): a thing is hidden when all 8 corners of its box lie in the shadow of ONE house. What a box
// (convex) hides from a place is convex too, so then all of the thing lies in it. Pure: no game, no GL. Tests: tests/house_shadow_test.cpp.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tvr::houses {

struct P {
    float x = 0, y = 0, z = 0;
};
inline P operator-(P a, P b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline P operator+(P a, P b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline P operator*(P a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float far_apart(P a, P b) { return std::sqrt(dot(a - b, a - b)); }

struct Box {
    P lo, hi;
};

constexpr int kMostHouses = 16;         // that hide things in one picture: more hide hardly more (work75/perf109/report.md)
constexpr float kReach = 40000;         // cm: houses further off hide nothing worth asking for
constexpr float kClear = 100;           // cm: nearer to a house than this it hides nothing (his eyes may be in it)
constexpr long kEvery = 36;             // one picture in so many
constexpr long kBack = 10;              // pictures after which the hidden ones are looked at again
constexpr std::size_t kMostThings = 20000;

// The game's file. False: `why`; what is not a box along the axes is left out and counted (`turned`): none is made bigger than it is.
inline bool read(const std::uint8_t* d, std::size_t n, std::vector<Box>& out, int& turned, const char*& why) {
    out.clear(), turned = 0;
    std::uint32_t many = 0;
    if (d == nullptr || n < 12 || std::memcmp(d, "DOCC", 4) != 0) return why = "it does not begin as a file of houses does", false;
    std::memcpy(&many, d + 8, 4);
    if (many == 0 || many > 4096 || n != 12 + std::size_t{many} * 96) return why = "its size is not that of its houses", false;
    for (std::uint32_t i = 0; i < many; i++) {
        float f[24];
        std::memcpy(f, d + 12 + std::size_t{i} * 96, 96);
        Box b{{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
        for (int k = 0; k < 24; k++) {
            if (!std::isfinite(f[k]) || std::fabs(f[k]) > 1e7f) return out.clear(), why = "a corner is no place", false;
            float &lo = (&b.lo.x)[k % 3], &hi = (&b.hi.x)[k % 3];
            lo = std::min(lo, f[k]), hi = std::max(hi, f[k]);
        }
        bool along = b.hi.x - b.lo.x > 50 && b.hi.y - b.lo.y > 50 && b.hi.z - b.lo.z > 50;
        int seen = 0;  // (each of the 8 corners once)
        for (int k = 0; k < 8 && along; k++) {
            int which = 0;
            for (int a = 0; a < 3; a++) {
                const float v = f[3 * k + a], lo = (&b.lo.x)[a], hi = (&b.hi.x)[a];
                along = along && std::min(v - lo, hi - v) < 2.0f;
                which |= (hi - v < v - lo ? 1 : 0) << a;
            }
            seen |= 1 << which;
        }
        if (along && seen == 255) out.push_back(b);
        else turned++;
    }
    return out.empty() ? (why = "none of its houses stands along the axes", false) : true;
}

// From where a picture is looked at: both his eyes, the way ahead, level.
struct Looks {
    P eye[2], ahead;
    P middle() const { return (eye[0] + eye[1]) * 0.5f; }
};
inline bool holds(const Box& b, P p, float grown) {
    return p.x > b.lo.x - grown && p.x < b.hi.x + grown && p.y > b.lo.y - grown && p.y < b.hi.y + grown && p.z > b.lo.z - grown && p.z < b.hi.z + grown;
}
// The houses that hide the most in a picture: the biggest to his eyes of those before him.
struct Some {
    std::array<Box, kMostHouses> box;
    int n = 0;
};
inline void choose(const std::vector<Box>& all, const Looks& l, Some& out) {
    std::array<float, kMostHouses> size{};
    out.n = 0;
    const P at = l.middle();
    const float flat = std::max(1e-3f, std::sqrt(l.ahead.x * l.ahead.x + l.ahead.y * l.ahead.y)), ax = l.ahead.x / flat, ay = l.ahead.y / flat;
    for (const Box& b : all) {
        const float dx = std::max({b.lo.x - at.x, 0.0f, at.x - b.hi.x}), dy = std::max({b.lo.y - at.y, 0.0f, at.y - b.hi.y});
        if (dx * dx + dy * dy > kReach * kReach || holds(b, l.eye[0], kClear) || holds(b, l.eye[1], kClear)) continue;
        const float cx = (b.lo.x + b.hi.x) * 0.5f - at.x, cy = (b.lo.y + b.hi.y) * 0.5f - at.y, before = cx * ax + cy * ay, beside = std::fabs(cx * ay - cy * ax);
        if (before <= 0 || beside > 1.43f * before) continue;
        const float s = (b.hi.z - b.lo.z) * (b.hi.x - b.lo.x + b.hi.y - b.lo.y) / (10000 + cx * cx + cy * cy);
        int k = out.n < kMostHouses ? out.n++ : kMostHouses;
        if (k == kMostHouses && s <= size[kMostHouses - 1]) continue;
        for (k = std::min(k, kMostHouses - 1); k > 0 && size[static_cast<std::size_t>(k - 1)] < s; k--) {
            out.box[static_cast<std::size_t>(k)] = out.box[static_cast<std::size_t>(k - 1)], size[static_cast<std::size_t>(k)] = size[static_cast<std::size_t>(k - 1)];
        }
        out.box[static_cast<std::size_t>(k)] = b, size[static_cast<std::size_t>(k)] = s;
    }
}
// Does the way from his eye to `p` meet the house?
inline bool behind(const Box& b, P eye, P p) {
    float from = 0, to = 1;
    for (int a = 0; a < 3; a++) {
        const float e = (&eye.x)[a], d = (&p.x)[a] - e, lo = (&b.lo.x)[a], hi = (&b.hi.x)[a];
        if (std::fabs(d) < 1e-6f) {
            if (e < lo || e > hi) return false;
            continue;
        }
        const float u = (lo - e) / d, v = (hi - e) / d;
        from = std::max(from, std::min(u, v)), to = std::min(to, std::max(u, v));
        if (from > to) return false;
    }
    return true;
}
// Is all of the thing, made bigger by `grown` cm on every side (his way in one picture), behind one house for both his eyes?
inline bool hidden(const Some& s, const Looks& l, const Box& thing, float grown) {
    const P lo = thing.lo - P{grown, grown, grown}, hi = thing.hi + P{grown, grown, grown};
    for (int i = 0; i < s.n; i++) {
        const Box& b = s.box[static_cast<std::size_t>(i)];
        bool all = true;
        for (int e = 0; e < 2 && all; e++) {
            for (int k = 0; k < 8 && all; k++) all = behind(b, l.eye[e], {k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z});
        }
        if (all) return true;
    }
    return false;
}

// What the game's city test (0x4c2198) looks with, at its fourth word: planes whose way is out of the picture, and the box round it (READ).
struct Picture {
    P eye;
    float far_[4], left[4], right[4];
    Box round;
};
inline bool beyond(const float p[4], const Box& b) {  // (its corner that lies furthest in)
    return p[3] + p[0] * (p[0] < 0 ? b.hi.x : b.lo.x) + p[1] * (p[1] < 0 ? b.hi.y : b.lo.y) + p[2] * (p[2] < 0 ? b.hi.z : b.lo.z) > 0;
}
inline bool in_picture(const Picture& p, const Box& b) {  // as the game asks, before its own houses
    if (b.hi.x < p.round.lo.x || b.hi.y < p.round.lo.y || b.hi.z < p.round.lo.z || b.lo.x > p.round.hi.x || b.lo.y > p.round.hi.y || b.lo.z > p.round.hi.z) return false;
    return !beyond(p.far_, b) && !beyond(p.left, b) && !beyond(p.right, b);
}

// ---- the count
struct Thing {               // of the city's list, as the game keeps it (28 bytes)
    Box box;
    std::uint32_t id = 0;
};
static_assert(sizeof(Thing) == 28);

struct Told {                // since the last line
    long looked = 0;                           // pictures
    double in = 0, out = 0;                    // things in view, of them hidden
    long in_most = 0, out_most = 0;
    float share_most = 0;                      // of the things in view hidden in one picture, at the most
    long by_height[3] = {0, 0, 0};             // looked at: with him under 10 m over the street, under 40, over that
    double in_h[3] = {0, 0, 0}, out_h[3] = {0, 0, 0};
    double near_in = 0, near_out = 0;          // of those within 100 m
    double again = 0, back = 0;                // hidden ones looked at again kBack pictures on, of them in plain view then
    double stale = 0;                          // hidden by the list of two pictures before though this one shows it: with nothing grown, as the game's own does
    double houses = 0;
    float fast_most = 0;                       // cm a picture he went at the most
    double ms = 0, ms_most = 0;
    long strange = 0;                          // lists that were none
};
class Count {
public:
    std::vector<Box> all;    // the houses; none: nothing is counted
    Told told;

    bool ready() const { return !all.empty(); }
    // Is this picture's list worth reading (one to look at, or one of those just before it)?
    bool wants(long picture) const {
        const long since = picture - looked_at_;
        return looked_at_ < 0 || since <= 0 || since == kBack - 1 || since == kBack || since >= kEvery - 2;
    }
    // Picture number `picture` is looked at from `l` (told by each part of its list). True: its things are to be read and given.
    bool begin(long picture, const Looks& l) {
        if (picture != now_) next(picture, l);
        return look_ || again_;
    }
    // Its things, or a part of them (the game shares its list among two threads).
    void list(const Picture& p, const Thing* things, std::size_t n) {
        for (std::size_t i = 0; i < n; i++) {
            const Thing& t = things[i];
            if (!in_picture(p, t.box)) continue;
            if (look_) {
                in_++;
                const P mid = (t.box.lo + t.box.hi) * 0.5f;
                const bool near = far_apart(mid, looks_[0].middle()) < 10000;
                const bool hides = hidden(some_, looks_[0], t.box, way_);
                near_in_ += near;
                if (hides) {
                    out_++, near_out_ += near;
                    marked_.push_back(t.id);
                } else if (known_ > 2 && hidden(old_, looks_[2], t.box, 0) && !hidden(some_, looks_[0], t.box, 0)) {
                    stale_++;
                }
            } else if (std::binary_search(marked_.begin(), marked_.end(), t.id)) {
                told.again++, told.back += hidden(some_, looks_[0], t.box, way_) ? 0 : 1;
            }
        }
    }
    void took(double ms) {
        told.ms += ms, ms_ += ms;
        told.ms_most = std::max(told.ms_most, ms_);
    }
    // The last picture looked at goes into what is told (before a line is written, too).
    void close() {
        if (!look_ || in_ == 0) return void(look_ = false);
        look_ = false;
        told.looked++, told.in += in_, told.out += out_, told.in_most = std::max(told.in_most, in_), told.out_most = std::max(told.out_most, out_);
        told.share_most = std::max(told.share_most, static_cast<float>(out_) / static_cast<float>(in_));
        told.near_in += near_in_, told.near_out += near_out_, told.stale += stale_, told.houses += some_.n;
        const float high = looks_[0].middle().z - foot_;
        const int h = high < 1000 ? 0 : high < 4000 ? 1 : 2;
        told.by_height[h]++, told.in_h[h] += in_, told.out_h[h] += out_;
    }

private:
    void next(long picture, const Looks& l) {
        close();
        if (picture != now_ + 1) known_ = 0;  // (pictures missed: what was before is not the one before)
        now_ = picture, ms_ = 0;
        looks_[2] = looks_[1], looks_[1] = looks_[0], looks_[0] = l, known_ = std::min(known_ + 1, 3);
        way_ = known_ > 1 ? far_apart(looks_[0].middle(), looks_[1].middle()) : 0;
        if (way_ > 400) way_ = 0, known_ = 1;  // (put elsewhere)
        told.fast_most = std::max(told.fast_most, way_);
        again_ = looked_at_ >= 0 && picture == looked_at_ + kBack;
        look_ = !again_ && (looked_at_ < 0 || picture >= looked_at_ + kEvery || picture < looked_at_);
        if (!look_ && !again_) return;
        if (foot_ > 1e8f) {  // (the street: where half of the houses stand higher)
            std::vector<float> z;
            for (const Box& b : all) z.push_back(b.lo.z);
            std::nth_element(z.begin(), z.begin() + static_cast<std::ptrdiff_t>(z.size() / 2), z.end());
            foot_ = z[z.size() / 2];
        }
        choose(all, looks_[0], some_);
        if (again_) return std::sort(marked_.begin(), marked_.end());
        looked_at_ = picture, in_ = out_ = stale_ = near_in_ = near_out_ = 0;
        marked_.clear();
        if (known_ > 2) choose(all, looks_[2], old_);
    }
    long now_ = -10, looked_at_ = -1;
    bool look_ = false, again_ = false;
    int known_ = 0;                // so many of `looks_` are of pictures one after another
    Looks looks_[3];               // this picture's, the last one's, the one before
    float way_ = 0, foot_ = 1e9f;
    double ms_ = 0;
    Some some_, old_;
    long in_ = 0, out_ = 0, stale_ = 0, near_in_ = 0, near_out_ = 0;
    std::vector<std::uint32_t> marked_;  // the things hidden in the last picture looked at
};

}  // namespace tvr::houses
