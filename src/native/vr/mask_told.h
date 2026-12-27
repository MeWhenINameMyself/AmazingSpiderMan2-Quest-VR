// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 84, 88): what the log says of his hands at the mask, in numbers: how each use began and ended, why a grip
// that was near it did not take it and by how much it missed, how the mask sat in the hand that held it. Pure: it looks at what
// mask_gesture.h was given and gave and changes nothing of it; mask_play.inl writes the lines. Checked by tests/mask_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "vr/mask_gesture.h"

namespace tvr {

struct MaskTold {
    enum No { kPlace, kNotPlay, kFight, kBusy, kTrigger, kFast, kSoft, kNos };
    long uses = 0;
    double pull_at = -1, off_at = -1, drop_at = -1;
    double say_at = -10, say_often_at = -10;  // the last "not taken" line; the last of a fight or a busy hand (they come in heaps)
    float peak[2] = {0, 0};                   // a grip that closed only halfway at the mask
    long no[kNos] = {};                       // since the last summary
    // in the hand, since it came off
    long n = 0;
    double apart = 0;
    float apart_most = 0, jump_most = 0;
    float drawn_ms = -1;  // from coming off to the first picture with it in the hand
    // since the last summary
    long sum_n = 0, sum_uses = 0;
    double sum_apart = 0, sum_s = 0;
    float sum_apart_most = 0, sum_jump_most = 0, sum_drawn = -1;
};

// How far outside a box (cm), and on which side it is out the most.
inline float mask_outside(const float p[3], const float lo[3], const float hi[3], const char*& side) {
    static const char* const kSides[3][2] = {{"too far left", "too far right"}, {"too low", "too high"}, {"too far ahead", "too far back"}};
    float sum = 0, most = 0;
    side = "";
    for (int i = 0; i < 3; i++) {
        const float d = std::max({lo[i] - p[i], p[i] - hi[i], 0.0f}) * 100;
        sum += d * d;
        if (d > most) most = d, side = kSides[i][p[i] < lo[i] ? 0 : 1];
    }
    return std::sqrt(sum);
}
// Where a grip would take the mask in this state, and how far that hand is from there (cm; 0: at it). Negative: a grip means nothing.
inline float mask_from_place(const MaskGesture& g, const MaskIn& in, int h, const char*& where, const char*& side) {
    const float* p = in.hand[h].at;
    side = "";
    if (g.state == MaskState::kOn) {
        static constexpr float kChin[2][3] = {{-0.11f, -0.26f, -0.19f}, {0.11f, -0.055f, 0.05f}}, kFace[2][3] = {{-0.10f, -0.055f, -0.17f}, {0.10f, 0.05f, -0.03f}};
        where = "the chin";
        const char* other = "";
        const float a = mask_outside(p, kChin[0], kChin[1], side), b = mask_outside(p, kFace[0], kFace[1], other);
        if (b < a) side = other;
        return std::min(a, b);
    }
    if (g.dropped() || g.state == MaskState::kGone) {
        static constexpr float kCrown[2][3] = {{-0.14f, 0.055f, -0.17f}, {0.14f, 0.30f, 0.19f}};
        where = "the top of the head";
        return g.crown ? -1.0f : mask_outside(p, kCrown[0], kCrown[1], side);
    }
    if (g.in_hand() && !g.has[h] && in.mask_known) {
        where = "the mask in the other hand";
        side = "too far off";
        return std::max(0.0f, (MaskGesture::dist(p, in.mask_at) - 0.22f) * 100);
    }
    return -1;
}

// A grip that closed (or half closed) near the mask and did not take it: which condition failed, by how much. `was`: before the step;
// `busy`: what else has each hand, null: nothing. True: a line is due (one a second at most; of a fight or a busy hand one in five).
inline bool mask_not_taken(MaskTold& t, const MaskGesture& was, const MaskIn& in, const char* const busy[2], double now, char* out, std::size_t size) {
    constexpr float kNear = 10;  // cm
    bool due = false;
    for (int h = 0; h < 2; h++) {
        const MaskHandIn& m = in.hand[h];
        const char *where = "", *side = "";
        const float far = in.on && in.live && m.valid ? mask_from_place(was, in, h, where, side) : -1.0f;
        if (far < 0 || far > kNear) {
            t.peak[h] = 0;
            continue;
        }
        const bool closes = !was.closed[h] && m.grip > MaskGesture::kClose;
        const float peak = t.peak[h];
        t.peak[h] = closes || was.closed[h] || m.grip < 0.2f ? 0.0f : std::max(peak, m.grip);
        MaskTold::No no = MaskTold::kNos;
        char what[120] = "";
        if (!closes) {
            if (!(peak > 0.40f && m.grip < 0.2f) || !in.play || in.fight || far > 0) continue;
            no = MaskTold::kSoft;
            std::snprintf(what, sizeof(what), "the grip closed to %.0f%% only (%.0f%% takes it)", 100 * peak, 100 * MaskGesture::kClose);
        } else if (!in.play) {
            no = MaskTold::kNotPlay;
            std::snprintf(what, sizeof(what), "not his own eyes in play now (the phone, a held picture, the view from behind)");
        } else if (in.fight) {
            no = MaskTold::kFight;
            std::snprintf(what, sizeof(what), "a fight: his hands are for it");
        } else if (m.taken) {
            no = MaskTold::kBusy;
            std::snprintf(what, sizeof(what), "that hand has something else: %s", busy[h] != nullptr ? busy[h] : "it is not said what");
        } else if (far > 0) {
            no = MaskTold::kPlace;
            std::snprintf(what, sizeof(what), "%.1f cm outside its place, %s", static_cast<double>(far), side);
        } else if (m.trigger > 0.35f) {
            no = MaskTold::kTrigger;
            std::snprintf(what, sizeof(what), "its trigger is pulled %.0f%% (35%% at most)", 100 * m.trigger);
        } else if (m.speed > MaskGesture::kSlow) {
            no = MaskTold::kFast;
            std::snprintf(what, sizeof(what), "too fast: %.2f m/s (%.2f at most)", m.speed, MaskGesture::kSlow);
        } else {
            continue;  // (it took it)
        }
        t.no[no]++;
        const bool heap = no == MaskTold::kFight || no == MaskTold::kBusy || no == MaskTold::kNotPlay;
        if (due || now - t.say_at < 1.0 || (heap && now - t.say_often_at < 5.0)) continue;
        t.say_at = now;
        if (heap) t.say_often_at = now;
        std::snprintf(out, size, "a grip of the %s hand at %s did not take it: %s; the hand %.1f cm %s, %.1f %s, %.1f %s his eyes, %.2f m/s", h == 0 ? "left" : "right", where, what, std::fabs(m.at[0]) * 100,
                      m.at[0] < 0 ? "left" : "right", std::fabs(m.at[1]) * 100, m.at[1] < 0 ? "below" : "above", std::fabs(m.at[2]) * 100, m.at[2] < 0 ? "ahead of" : "behind", m.speed);
        due = true;
    }
    return due;
}

// The held mask against the hand that has it, a frame: the nearest of its cloth to the fingers, and how far its middle moved against the
// hand since the last picture (cm).
inline void mask_held_frame(MaskTold& t, float apart, float jump, float dt) {
    if (!std::isfinite(apart) || !std::isfinite(jump)) return;
    t.n++, t.apart += apart, t.apart_most = std::max(t.apart_most, apart), t.jump_most = std::max(t.jump_most, jump);
    t.sum_n++, t.sum_apart += apart, t.sum_apart_most = std::max(t.sum_apart_most, apart), t.sum_jump_most = std::max(t.sum_jump_most, jump), t.sum_s += dt;
}
inline void mask_held_drawn(MaskTold& t, double now) {
    if (t.off_at < 0 || t.drawn_ms >= 0) return;
    t.drawn_ms = static_cast<float>((now - t.off_at) * 1000), t.sum_drawn = std::max(t.sum_drawn, t.drawn_ms);
}

// The numbers of what just happened, to stand after its words. `was`: the gesture before the step, `g`: after it.
inline void mask_numbers(MaskTold& t, unsigned ev, const MaskGesture& was, const MaskGesture& g, const MaskIn& in, const char* whose, float land_m, double now, char* out, std::size_t size) {
    out[0] = 0;
    const MaskHandIn& m = in.hand[g.lead];
    const auto held = [&](char* o, std::size_t n) {
        std::snprintf(o, n, "%.1f s in the hand: cloth to fingers %.1f cm in the mean, %.1f at most, its middle at most %.1f cm on from picture to picture, first drawn there after %.0f ms", t.off_at >= 0 ? now - t.off_at : 0.0,
                      t.n > 0 ? t.apart / static_cast<double>(t.n) : 0.0, t.apart_most, t.jump_most, t.drawn_ms);
    };
    if (ev & (kMaskGrab | kMaskCrown)) {
        t.uses++, t.sum_uses++, t.pull_at = now;
        std::snprintf(out, size, "use %ld, %s: the hand %.1f cm %s, %.1f %s, %.1f %s his eyes, %.2f m/s, grip %.0f%%", t.uses, whose, std::fabs(m.at[0]) * 100, m.at[0] < 0 ? "left" : "right", std::fabs(m.at[1]) * 100,
                      m.at[1] < 0 ? "below" : "above", std::fabs(m.at[2]) * 100, m.at[2] < 0 ? "ahead of" : "behind", m.speed, 100 * m.grip);
    } else if (ev & kMaskSlip) {
        std::snprintf(out, size, "%s at %.0f%% of the pull (%.0f of %.0f cm) after %.2f s", in.fight ? "a fight began" : "the grip opened", 100 * was.progress, 100 * was.progress * MaskGesture::kPullOff, 100 * MaskGesture::kPullOff,
                      now - t.pull_at);
    } else if (ev & kMaskOff) {
        std::snprintf(out, size, "a pull of %.2f s, %.0f cm up", now - t.pull_at, 100 * (m.at[1] - was.from[1]));
        t.off_at = now, t.n = 0, t.apart = 0, t.apart_most = t.jump_most = 0, t.drawn_ms = -1;
    } else if (ev & kMaskOnAny) {
        const float need = ev & kMaskOnCrown ? MaskGesture::kPullCrown : ev & kMaskOnTwo ? MaskGesture::kPullOnTwo : MaskGesture::kPullOn;
        char h[220] = "";
        if (was.in_hand()) held(h, sizeof(h));
        std::snprintf(out, size, "%.0f%% of the %.0f cm down%s; it was off for %.1f s%s%s", 100 * (g.closed[g.lead] ? 1.0f : was.progress), 100 * need, g.closed[g.lead] ? "" : " when the grip opened", t.off_at >= 0 ? now - t.off_at : 0.0,
                      h[0] != 0 ? "; " : "", h);
        t.off_at = -1;
    } else if (ev & kMaskDrop) {
        held(out, size);
        t.drop_at = now;
    } else if (ev & kMaskTwo) {
        const int o = 1 - g.lead;
        std::snprintf(out, size, "the other hand %.0f cm from its middle, %.2f m/s", 100 * MaskGesture::dist(in.hand[o].at, in.mask_at), in.hand[o].speed);
    } else if (ev & kMaskLand) {
        std::snprintf(out, size, "a fall of %.1f s, %.1f m from his head", t.drop_at >= 0 ? now - t.drop_at : 0.0, land_m);
    } else if (ev & kMaskFaded) {
        std::snprintf(out, size, "%.1f s after it was let go", t.drop_at >= 0 ? now - t.drop_at : 0.0);
    }
}

// Every ten seconds, and only when his hands were at it: the uses, the grips not taken by their reason, the feel. False: nothing was.
inline bool mask_summary(MaskTold& t, long wrong, char* out, std::size_t size) {
    long nos = 0;
    for (const long n : t.no) nos += n;
    const bool any = nos > 0 || t.sum_uses > 0 || t.sum_n > 0 || wrong > 0;
    if (any) {
        std::snprintf(out, size, "%ld uses begun; grips near it not taken %ld (beside its place %ld, too fast %ld, not closed far enough %ld, trigger pulled %ld, the hand busy %ld, a fight %ld, not in play %ld); "
                      "%.1f s in the hand: cloth to fingers %.1f cm in the mean, %.1f at most, from picture to picture at most %.1f cm, first drawn after %.0f ms at most; wrong things %ld", t.sum_uses, nos, t.no[MaskTold::kPlace],
                      t.no[MaskTold::kFast], t.no[MaskTold::kSoft], t.no[MaskTold::kTrigger], t.no[MaskTold::kBusy], t.no[MaskTold::kFight], t.no[MaskTold::kNotPlay], t.sum_s, t.sum_n > 0 ? t.sum_apart / static_cast<double>(t.sum_n) : 0.0,
                      t.sum_apart_most, t.sum_jump_most, std::max(0.0f, t.sum_drawn), wrong);
    }
    std::fill(std::begin(t.no), std::end(t.no), 0L);
    t.sum_n = t.sum_uses = 0, t.sum_apart = t.sum_s = 0, t.sum_apart_most = t.sum_jump_most = 0, t.sum_drawn = -1;
    return any;
}

}  // namespace tvr
