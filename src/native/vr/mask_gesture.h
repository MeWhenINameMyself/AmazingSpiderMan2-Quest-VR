// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57, option immersive_mask): his mask on, pulled off, in the hand, dropped and put on again,
// from the two hands' grips alone (pure: tests/mask_test.cpp). The owner: "you would pull it off by grabbing at the bottom of
// your chin and gripping, then pulling up ... put it back on by grabbing it with two hands ... or just ... with one hand, by
// pulling it back to your face and pulling down ... if you ... drop it, it would fall to the ground and fade away. from there,
// you can just pull the mask back onto your face by grabbing near the top of your head, or just take the mask off again by
// grabbing your face and pulling".
//
// Told apart from a fist (the grip alone is always a fist): only a grip that CLOSES, slowly, right at the chin or face (or the
// crown of the head once the mask is off), its trigger not pulled, with nothing else on that hand (a web, the phone, a hold on a
// wall) and never in a fight. The hand that has the mask is the mask's (hand_busy) until it opens.
#pragma once

#include <algorithm>
#include <cmath>

namespace tvr {

struct MaskHandIn {
    bool valid = false;
    float at[3] = {};     // the controller's grip in the head's own frame, metres: x right, y up, z back (the eyes at 0)
    float speed = 0;      // against the head, m/s
    float grip = 0, trigger = 0;
    bool taken = false;   // something else has this hand: a web, a hold on a wall, a wall in reach, the phone
};

struct MaskIn {
    bool on = false;      // the option
    bool play = false;    // his own eyes, 3D play: no menu, cutscene, game camera, phone, held picture
    bool live = false;    // 3D play whatever he looks through (the phone out too): a hand that opens lets go, a fight takes it
    bool fight = false;   // a fight, or an enemy's blow warned
    float dt = 0;
    float mask_at[3] = {};    // the held mask's middle in the head's frame (for the second hand)
    bool mask_known = false;
    bool settled = false;     // the dropped mask has come to rest (or fell out of reach)
    MaskHandIn hand[2];
};

enum class MaskState { kOff, kOn, kPulling, kHeld, kFalling, kGround, kGone };
enum MaskEvent : unsigned {
    kMaskGrab = 1,       // a hand took hold of it at the chin / face
    kMaskTick = 2,       // each step of a pull (off or on)
    kMaskOff = 4,        // it came off, into the hand
    kMaskSlip = 8,       // let go before it was off: it sits again
    kMaskTwo = 16,       // the second hand took hold
    kMaskDrop = 32,      // let go: it falls
    kMaskLand = 64,
    kMaskFaded = 128,
    kMaskCrown = 256,    // a grip at the crown with the mask off: it is there to be pulled down
    kMaskOnOne = 512, kMaskOnTwo = 1024, kMaskOnCrown = 2048,
    kMaskFight = 4096,   // a fight took it out of the hand
    kMaskOneLess = 8192, // two hands had it, one let go
};
constexpr unsigned kMaskOnAny = kMaskOnOne | kMaskOnTwo | kMaskOnCrown;

struct MaskGesture {
    static constexpr float kClose = 0.70f, kOpen = 0.35f;   // the phone's own grip numbers
    static constexpr float kSlow = 0.90f;                   // a hand that takes hold is slow; a punch or a wave is not
    static constexpr float kPullOff = 0.16f;                // metres up (or up and out) that take it off
    static constexpr float kPullOn = 0.13f, kPullOnTwo = 0.09f, kPullCrown = 0.12f;  // metres down that put it on
    static constexpr float kFadeAfter = 1.0f, kFadeFor = 1.8f, kFallMost = 6.0f;

    MaskState state = MaskState::kOff;
    bool has[2] = {false, false};   // the hands holding it
    bool spent[2] = {false, false}; // a hand it just left, its grip not opened yet: no fist springs from it (a fight: at once)
    bool waits[2] = {false, false}; // 1.0.1 (item 86): a grip that closes here now is the mask's: a wall only NEAR that hand leaves it be
    int lead = 0;                   // the hand that pulled it off / holds it first
    bool donning = false, crown = false;
    float progress = 0;             // of the pull under way, 0..1
    float cover = 0;                // how far the mask is down over his eyes: 1 on, 0 off (the view slides with the hand)
    float seen = 0;                 // the view's weight: 0 in a menu, a cutscene, with the option off (eased)
    float fade = 1;                 // the dropped mask: 1 whole .. 0 gone
    float t = 0;                    // seconds in this state
    float top = 0, from[3] = {};
    bool was_away = false;
    bool closed[2] = {true, true};
    int ticks = 0;
    float open_for[2] = {0, 0};
    long pulls = 0, offs = 0, ons = 0, drops = 0, refused_fight = 0, refused_other = 0, refused_fast = 0;

    bool worn() const { return state == MaskState::kOn || state == MaskState::kPulling; }
    bool in_hand() const { return state == MaskState::kHeld; }
    // Drawn over the scene and moving on its own: the smoother motion stands by (it knows the scene's depth only, and would move
    // it as what is behind it). The review, session 88: in its fall too; lying on the ground it is where the ground's depth is.
    bool loose() const { return state == MaskState::kHeld || state == MaskState::kFalling; }
    bool dropped() const { return state == MaskState::kFalling || state == MaskState::kGround; }
    // the hand is the mask's: no fist, web, hold or prompt of the game's by it
    bool hand_busy(int h) const { return h >= 0 && h < 2 && (has[h] || spent[h]); }

    static bool at_chin(const float p[3]) {
        return std::fabs(p[0]) < 0.11f && p[1] > -0.26f && p[1] < -0.055f && p[2] > -0.19f && p[2] < 0.05f;
    }
    static bool at_face(const float p[3]) {
        return std::fabs(p[0]) < 0.10f && p[1] >= -0.055f && p[1] < 0.05f && p[2] > -0.17f && p[2] < -0.03f;
    }
    static bool at_crown(const float p[3]) {
        return std::fabs(p[0]) < 0.14f && p[1] > 0.055f && p[1] < 0.30f && p[2] > -0.17f && p[2] < 0.19f;
    }
    // where a mask in the hand begins to go on: before the face or over the head
    static bool at_head(const float p[3]) {
        return std::fabs(p[0]) < 0.17f && p[1] > -0.12f && p[1] < 0.36f && p[2] > -0.26f && p[2] < 0.19f;
    }
    static float dist(const float a[3], const float b[3]) {
        const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    }

    // Whether a grip closing now would take the mask, however far it has closed (a wall's hold begins at half a grip, the mask's at 0.7:
    // near a wall which of them it was hung on how fast he closed his hand).
    bool would_take(const MaskIn& in, int h) const {
        const MaskHandIn& m = in.hand[h];
        if (!in.on || !in.play || in.fight || !m.valid || m.taken || m.trigger > 0.35f || !(m.speed <= kSlow)) return false;
        if (state == MaskState::kOn) return at_chin(m.at) || at_face(m.at);
        return (state == MaskState::kFalling || state == MaskState::kGround || state == MaskState::kGone) && at_crown(m.at);
    }

    // Once a frame. Returns what happened (MaskEvent bits).
    unsigned step(const MaskIn& in) {
        const unsigned ev = step_it(in);
        for (int h = 0; h < 2; h++) waits[h] = would_take(in, h);
        return ev;
    }

    // Another suit or character chosen (item 84): its mask is on his face, wherever the old one's was: in a hand, on the ground, gone. That
    // hand makes no fist till it opens. False: the old one's was on, nothing changes.
    bool dressed_anew() {
        if (state == MaskState::kOff || worn()) return false;
        let_go();
        crown = donning = false;
        progress = 0;
        fade = 1;
        go(MaskState::kOn);
        return true;
    }

private:
    unsigned step_it(const MaskIn& in) {
        unsigned ev = 0;
        const float dt = std::clamp(in.dt, 0.0f, 0.1f);
        t += dt;
        bool edge[2];
        for (int h = 0; h < 2; h++) {
            const bool was = closed[h];
            const float g = in.hand[h].valid ? in.hand[h].grip : (has[h] ? 1.0f : 0.0f);  // (a lost hand keeps what it has)
            closed[h] = was ? g > kOpen : g > kClose;
            edge[h] = closed[h] && !was;
            open_for[h] = closed[h] ? 0.0f : open_for[h] + dt;
            if (!closed[h] || in.fight) spent[h] = false;
        }
        if (!in.on) {
            const float s = std::max(0.0f, seen - dt / 0.30f), c = cover;
            if (state != MaskState::kOff) *this = MaskGesture{};
            closed[0] = closed[1] = true;  // (a grip already closed when it is switched on takes nothing)
            seen = s;
            cover = s > 0 ? c : 0.0f;
            return 0;
        }
        if (state == MaskState::kOff) go(MaskState::kOn), cover = 1;  // "when you enable the toggle, you would see the mask view off the bat"

        if (!in.play) {  // a menu, a cutscene, the phone: nothing is taken or put on; what is in the hand waits there
            if (state == MaskState::kPulling) {
                let_go();
                progress = 0;
                go(MaskState::kOn);
            }
            if (state == MaskState::kHeld && in.live) {
                if (in.fight) {
                    ev |= kMaskFight | drop();
                    spent[0] = spent[1] = false;
                } else {
                    for (int h = 0; h < 2; h++) {
                        if (has[h] && open_for[h] > 0.06f) has[h] = donning = false, progress = 0;
                    }
                    if (!has[0] && !has[1]) ev |= drop();
                    else if (!has[lead]) lead = 1 - lead;
                }
                ease(dt, false);
                return ev;
            }
            if (state == MaskState::kOn || state == MaskState::kHeld) {
                ease(dt, false);
                return 0;
            }
        }

        if (in.fight) spent[0] = spent[1] = false;
        const auto may_take = [&](int h) {
            const MaskHandIn& m = in.hand[h];
            if (!in.play || !m.valid || !edge[h]) return false;
            if (in.fight) {
                refused_fight++;
                return false;
            }
            if (m.taken || m.trigger > 0.35f) {
                refused_other++;
                return false;
            }
            if (m.speed > kSlow) {
                refused_fast++;
                return false;
            }
            return true;
        };

        switch (state) {
            case MaskState::kOn:
                for (int h = 0; h < 2; h++) {
                    if (!in.hand[h].valid || !(at_chin(in.hand[h].at) || at_face(in.hand[h].at)) || !may_take(h)) continue;
                    let_go();
                    has[h] = true;
                    lead = h;
                    begin_pull(in.hand[h].at);
                    go(MaskState::kPulling);
                    pulls++;
                    ev |= kMaskGrab;
                    break;
                }
                break;
            case MaskState::kPulling: {
                const MaskHandIn& m = in.hand[lead];
                if (in.fight || !closed[lead]) {
                    let_go();
                    progress = 0;
                    go(MaskState::kOn);
                    ev |= kMaskSlip;
                    break;
                }
                if (!m.valid) break;
                // up, and what it also comes away from the face counts once it is going up (never a push straight ahead)
                const float up = std::max(0.0f, m.at[1] - from[1]);
                const float out = std::min(up, std::max(0.0f, from[2] - m.at[2]));
                ev |= pull_to(std::sqrt(up * up + out * out) / kPullOff);
                if (progress >= 1.0f) {
                    go(MaskState::kHeld);
                    offs++;
                    was_away = false;
                    donning = crown = false;
                    progress = 0;
                    ev |= kMaskOff;
                }
                break;
            }
            case MaskState::kHeld: {
                if (in.fight) {  // his hands are for the fight: it falls out of them
                    ev |= kMaskFight | drop();
                    spent[0] = spent[1] = false;
                    break;
                }
                const int n0 = (has[0] ? 1 : 0) + (has[1] ? 1 : 0);
                for (int h = 0; h < 2; h++) {
                    if (has[h] && open_for[h] > 0.06f) has[h] = false;
                }
                const int n1 = (has[0] ? 1 : 0) + (has[1] ? 1 : 0);
                if (n1 == 0) {  // let go with it nearly on: it is on
                    ev |= progress > 0.6f ? on_now(n0 == 2 ? kMaskOnTwo : kMaskOnOne) : drop();
                    break;
                }
                if (n1 < n0) {
                    ev |= kMaskOneLess;
                    donning = false;
                    progress = 0;
                }
                if (!has[lead]) lead = 1 - lead;
                const int o = 1 - lead;
                if (!has[o] && in.mask_known && in.hand[o].valid && dist(in.hand[o].at, in.mask_at) < 0.22f && may_take(o)) {
                    has[o] = true;
                    donning = false;
                    progress = 0;
                    ev |= kMaskTwo;
                }
                const bool two = has[0] && has[1];
                float p[3] = {};
                bool ok = true;
                for (int h = 0; h < 2; h++) {
                    if (!has[h]) continue;
                    ok = ok && in.hand[h].valid;
                    for (int i = 0; i < 3; i++) p[i] += in.hand[h].at[i] * (two ? 0.5f : 1.0f);
                }
                if (!ok) break;
                if (!near_head(p) || t > 1.2f) was_away = true;
                if (!was_away) break;
                if (!donning) {
                    if (at_head(p)) {
                        donning = true;
                        begin_pull(p);
                    }
                    break;
                }
                if (!near_head(p)) {  // taken away again
                    donning = false;
                    progress = 0;
                    break;
                }
                if (p[1] > top && progress < 0.25f) top = p[1];  // (raised over the head first: the pull is from the highest)
                ev |= pull_to((top - p[1]) / (two ? kPullOnTwo : kPullOn));
                if (progress >= 1.0f) ev |= on_now(two ? kMaskOnTwo : kMaskOnOne);
                break;
            }
            case MaskState::kFalling:
            case MaskState::kGround:
            case MaskState::kGone:
                if (state == MaskState::kFalling && (in.settled || t > kFallMost)) {
                    go(MaskState::kGround);
                    ev |= kMaskLand;
                } else if (state == MaskState::kGround && t > kFadeAfter) {
                    fade = std::clamp(1.0f - (t - kFadeAfter) / kFadeFor, 0.0f, 1.0f);
                    if (fade <= 0.0f) {
                        go(MaskState::kGone);
                        ev |= kMaskFaded;
                    }
                }
                if (crown) {
                    const MaskHandIn& m = in.hand[lead];
                    if (!in.play || in.fight || !closed[lead]) {
                        const bool nearly = in.play && !in.fight && progress > 0.6f;
                        crown = false;
                        let_go();
                        progress = 0;
                        if (nearly) ev |= on_now(kMaskOnCrown);
                        break;
                    }
                    if (!m.valid) break;
                    ev |= pull_to((from[1] - m.at[1]) / kPullCrown);
                    if (progress >= 1.0f) ev |= on_now(kMaskOnCrown);
                    break;
                }
                for (int h = 0; h < 2; h++) {
                    if (!in.hand[h].valid || !at_crown(in.hand[h].at) || !may_take(h)) continue;
                    let_go();
                    has[h] = true;
                    lead = h;
                    crown = true;
                    begin_pull(in.hand[h].at);
                    ev |= kMaskCrown;
                    break;
                }
                break;
            case MaskState::kOff: break;
        }
        ease(dt, in.play);
        return ev;
    }

    static bool near_head(const float p[3]) {
        return std::fabs(p[0]) < 0.24f && p[1] > -0.34f && p[1] < 0.46f && p[2] > -0.33f && p[2] < 0.27f;
    }
    void go(MaskState s) {
        state = s;
        t = 0;
    }
    void let_go() {
        for (int h = 0; h < 2; h++) spent[h] = spent[h] || (has[h] && closed[h]), has[h] = false;
    }
    void begin_pull(const float p[3]) {
        std::copy(p, p + 3, from);
        top = p[1];
        progress = 0;
        ticks = 0;
    }
    unsigned pull_to(float p) {
        if (std::isfinite(p)) progress = std::clamp(p, 0.0f, 1.0f);  // (a place that is no number moves nothing)
        const int n = static_cast<int>(progress * 8.0f);
        const bool tick = n > ticks;
        ticks = std::max(ticks, n);  // (each step of a pull felt once, however the hand trembles)
        return tick ? static_cast<unsigned>(kMaskTick) : 0u;
    }
    unsigned drop() {
        let_go();
        donning = false;
        progress = 0;
        fade = 1;
        drops++;
        go(MaskState::kFalling);
        return kMaskDrop;
    }
    unsigned on_now(unsigned how) {
        let_go();
        crown = donning = false;
        progress = 0;
        fade = 1;
        ons++;
        go(MaskState::kOn);
        return how;
    }
    // the view: down over his eyes, lifted as it is pulled, drawn down as it goes on; a menu or a cutscene: faded out
    void ease(float dt, bool play) {
        float want = 0;
        if (state == MaskState::kOn) want = 1;
        else if (state == MaskState::kPulling) want = 1.0f - 0.80f * progress;
        else if (donning || crown) want = 0.80f * progress;
        cover += (want - cover) * (1.0f - std::exp(-(state == MaskState::kPulling || donning || crown ? 16.0f : 9.0f) * dt));
        if (std::fabs(want - cover) < 0.004f) cover = want;
        seen = std::clamp(seen + (play ? dt / 0.35f : -dt / 0.20f), 0.0f, 1.0f);
    }
};

}  // namespace tvr
