// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.0 (session 74; the owner: "the game has a skip cutscene button that stays on the screen during cutscenes
// ... make it so thats dynamic. meaning it vanishes by itself and only reappears if you put the controller pointer towards it").
// The game's Skip (its HUD clip "Skip", lower right) while a cutscene plays, around him in 3D or on the screen:
//  - it shows for kHello seconds once the film's picture is there (never over its black), then fades out, the pointer's ray and
//    dot with it;
//  - either hand pointing within kNear of its place brings it back (kIn) with a small tick, a second one as the pointer lands on
//    it; it stays while pointed at and fades out kLeave after the pointer left;
//  - only a pull pointed at its place, with it seen, skips (input_guard.h CineSkip's on_panel): a trigger pulled anywhere else
//    never does. A tap of Menu skips as ever.
// game_events.cpp gives the alpha to the game's clip (its _alpha alone: the clip stays "visible" to the game, whose Start is a
// touch of the clip). Pure math (tests/skip_button_test.cpp, tools/test_skip_button.py).
#pragma once

#include <algorithm>

namespace tvr {

inline constexpr float kSkipU = 1061.0f / 1136.0f, kSkipV = 604.0f / 640.0f;  // its place on the game's picture (y down)

struct SkipButtonIn {
    double now = 0;
    float dt = 0;
    bool cutscene = false;  // a cutscene plays
    bool offered = false;   // the game shows its Skip (one that cannot be skipped has none)
    bool picture = false;   // the film's picture is there (not its opening black, nor a cut to black)
    float off[2] = {9, 9};  // each hand: the angle between its pointing and the button's place from it (9: not tracked)
};
struct SkipButtonOut {
    enum Event { kNone, kShown, kHidden, kBack };
    float alpha = 0;     // the button's, 0..1 (the pointer's ray and dot with it)
    int near_hand = -1;  // the hand pointing at it (the nearer one), -1 none
    int tick = -1;       // a small tick in this hand: it came back, or the pointer landed on it
    Event event = kNone;
};

class SkipButton {
public:
    static constexpr double kHello = 2.5;   // seconds shown as the cutscene starts
    static constexpr double kLeave = 1.0;   // seconds it stays after the pointer left
    static constexpr float kNear = 0.24f;   // 13.75 degrees round its place (it stays to kNearOut once it is up)
    static constexpr float kNearOut = 0.28f;
    static constexpr float kLand = 0.07f;   // 4 degrees: on it
    static constexpr float kIn = 0.18f, kOut = 0.5f;  // the fades, seconds
    static constexpr float kSeen = 0.4f;    // a pull skips from this alpha on

    SkipButtonOut update(const SkipButtonIn& in) {
        SkipButtonOut out;
        if (!in.cutscene || !in.offered) {
            const bool was = m_want;
            *this = SkipButton{};
            if (was) out.event = SkipButtonOut::kHidden;
            return out;
        }
        if (!m_greeted && in.picture) {  // its first moment
            m_greeted = true;
            m_until = in.now + kHello;
        }
        const int h = in.off[1] <= in.off[0] ? 1 : 0;
        const float off = in.off[h];
        const bool near = off < (m_near ? kNearOut : kNear);
        if (near) m_until = std::max(m_until, in.now + kLeave);
        const bool want = m_greeted && in.picture && in.now < m_until;
        if (want != m_want) {
            out.event = !want ? SkipButtonOut::kHidden : m_back ? SkipButtonOut::kBack : SkipButtonOut::kShown;
            if (want && m_back) out.tick = h;
            if (want) m_back = true;  // (from its first showing on, it is brought back)
        }
        m_want = want;
        const bool land = near && want && off < kLand;
        if (land && !m_land && out.tick < 0) out.tick = h;
        m_land = near && want && off < kLand * 1.4f && (land || m_land);
        m_near = near;
        m_alpha = std::clamp(m_alpha + (want ? in.dt / kIn : -in.dt / kOut), 0.0f, 1.0f);
        // (a cut to the film's black hides it at once: never over the black)
        if (!in.picture) m_alpha = 0;
        out.alpha = m_alpha;
        out.near_hand = near ? h : -1;
        return out;
    }

    // May a pull of this hand's trigger skip now: it points at the button's place, and the button is there.
    bool takes(int hand, const SkipButtonIn& in) const {
        return m_want && m_alpha >= kSeen && hand >= 0 && hand < 2 && in.off[hand] < kNearOut;
    }

private:
    bool m_greeted = false, m_want = false, m_back = false, m_near = false, m_land = false;
    double m_until = -1;
    float m_alpha = 0;
};

// 1.0.1 (item 4, review75's first LOW): the game's Skip shown where the port sees no cutscene at all (none around him, on the
// screen, waiting to go round him, or in its gap: an FMV shown as a menu screen, say) was left at alpha 0 by the button above
// (invisible, though its touch worked). Now it is drawn as the game draws it once it has been offered there kOutside s on end;
// the first moments stay hidden, so no cutscene's opening black ever flashes it (the port counts a cutscene within frames).
struct SkipOutside {
    static constexpr double kOutside = 1.0;
    double since = -1;
    float alpha(bool any_cutscene, bool offered, double now) {
        if (any_cutscene || !offered) {
            since = -1;
            return 0.0f;
        }
        if (since < 0) since = now;
        return now - since >= kOutside ? 1.0f : 0.0f;
    }
};

}  // namespace tvr
