// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.8 (session 44, move44; the owner: "the menu popped up while i was swinging. i dont recall clicking
// anything ... be sure all inputs are proper ... cant accidentally be triggered"): no menu opens by accident in 3D play.
//
// Every way a menu opens in 3D play (logs_14 71.657 "_Igm.igm" with no press logged; the code of 0.6.7):
//  - the game's pause (_Igm): the pad's Start (HID 17, motion.cpp value[17]) let go: its handler 0x3b2d10 (the pad's
//    dispatch 0x3e75e8 / 0x3e7764, button 12) calls the HUD's pause 0x1e46f0(hud, 1) at once when no card or line is up.
//    The port presses Start for (a) a tap of the LEFT controller's Menu button (tasm2vr.cpp menu_button), (b) the phone's
//    game app (phone_game_open) and its closing (phone_closing), (c) a trigger on the tutorial's minimap card (0x12, 0x23,
//    0x33: motion.cpp m_tut_menu, AskTrust). Button 0 of the same dispatch (0x3e7824) pauses too: HID 18 SELECT / 19 BACK,
//    which the port never sends; Android's BACK key goes only to the game's menus (tasm2vr.cpp gamepad).
//  - a touch of the HUD's minimap (HUD button 15, MiniMap: the same pause, 0x1e46f0 checks it shown and enabled): the HUD
//    pointer works in 3D play while the game holds its play, in a cutscene around him and while someone talks; his trigger
//    is a finger there, where the hand points. logs_14 66.768-67.297: the trigger he still held from the tutorial's swing
//    became 8 touches of the HUD as the step ended (the game still held its play).
//  - the port's VR options (Menu held 1 s) and the phone (the grip behind the hip).
//  - the game's skills page: the D-pad's left (HID 9) the port sends for A only while the quest's skill button is up.
// What stops each by accident (a deliberate press works as ever):
//  - MenuGuard (below): while he swings, is in the air, on a wall or holding one, holds a web or fights, the Menu button's
//    tap (the pause) and hold (the VR options) count only from a still, open left hand: never while that hand's grip is
//    squeezed (a fist, a hold, a landing's clench: the thumb lies on the button then) and never while the controller moves
//    faster than kMenuStillMax. Refused: a double tick in the left hand and one log line; standing, walking or running on
//    his feet, as 0.6.7.
//  - the HUD pointer in 3D play: a trigger already held as the pointer comes (a swing, a web) is no touch until let go, and
//    no touch begins on the minimap (hud_on_minimap: its clip's square, which a touch of the button may take): the pause is
//    the Menu button's. (A tutorial's minimap card is answered by any trigger, motion.cpp m_tut_menu: the pointer is off then.)
//  - A on the quest's skill button (the D-pad's left: its skills page) never in a fight (motion.cpp).
//  - busy is never while the game holds its play (a card, a line, a tutorial step: nothing moves, a press is deliberate).
// The one line as the game's menus come up while he plays (tasm2vr.cpp: its play flag going off): "vr: the game's pause menu
// opened: by ..." naming the port's last press that opens one (MenuCause: the Menu button's tap, the phone's game app or its
// closing, the tutorial's minimap card, the pointer's touch on the HUD, A on the skill button) or the game itself.
//  - the phone: taken while he is in the air, swinging or on a wall only by a hand that has slowed at the hip (an arm
//    swung back past it is no reach for the phone).
// Plain math here (tests/menu_guard_test.cpp); tasm2vr.cpp reads the frame and the game.
#pragma once

#include <algorithm>
#include <cmath>

#include "xr.h"

namespace tvr {

// A trigger held through menu entry is not a new press on a different pointer.
inline bool options_can_transfer(bool pointing, bool held, bool other_held) {
    return !pointing && !held && !other_held;
}

inline constexpr float kMenuGripMax = 0.60f;    // the left grip squeezed past this during the press: a clench, no press
inline constexpr float kMenuStillMax = 1.50f;   // m/s: the left controller faster than this during the press: no press
inline constexpr float kPhoneReachMax = 1.50f;  // m/s: the hand at the hip slower than this as it grips (busy only)
inline constexpr double kMenuHold = 1.0;        // the Menu button held this long: the VR options (0.6.0's)
// 0.6.9 (inputs; logs 17 145.534: a Menu tap mid-fight paused the helipad fight, "a still, open left hand while he was busy":
// between blows the left hand rests open and still, so a thumb brushing Menu passed): in a FIGHT the pause wants a deliberate
// press: Menu held kMenuFightHold (let go before kMenuHold, the VR options' hold) or two taps within kMenuTwice. A lone short
// tap is refused (kMenuWhyQuick: the soft tick and a hint).
inline constexpr double kMenuFightHold = 0.25;
inline constexpr double kMenuTwice = 0.60;

// A controller's speed in the room (tracking space), m/s, a little smoothed (the frames' poses; 0 when not tracked).
class HandSpeed {
public:
    float update(bool valid, quest::Vec3 pos, double now) {
        if (!valid) {
            m_known = false;
            m_speed = 0;
            return 0;
        }
        if (m_known && now > m_at + 1e-4) {
            const float dt = static_cast<float>(std::min(now - m_at, 0.1));
            const float v = quest::length(pos - m_pos) / dt;
            m_speed = std::isfinite(v) ? 0.5f * m_speed + 0.5f * v : m_speed;
        }
        m_known = true;
        m_pos = pos;
        m_at = now;
        return m_speed;
    }
    float speed() const { return m_speed; }

private:
    bool m_known = false;
    quest::Vec3 m_pos;
    double m_at = 0;
    float m_speed = 0;
};

enum MenuPress : int {
    kMenuNone = 0,
    kMenuPause = 1,     // a tap: the game's Start (its pause)
    kMenuOptions = 2,   // held kMenuHold: the VR options open (or close, the caller's)
    kMenuRefused = 3,   // a tap or a hold while busy that was no deliberate press (`why`)
};
enum MenuWhy : int { kMenuWhyNone = 0, kMenuWhyClench = 1, kMenuWhyMoving = 2, kMenuWhyQuick = 3 };

struct MenuGuardIn {
    double now = 0;
    bool button = false;    // the Menu button (the left controller's)
    bool busy = false;      // 3D play and he swings, is in the air, on a wall or holds one, holds a web or fights
    float grip = 0;         // the left grip
    float speed = 0;        // the left controller's speed (HandSpeed), m/s
    bool fight = false;     // 0.6.9: a fight (the game's combat, his fighting states): the pause wants a hold or two taps
};
struct MenuGuardOut {
    int press = kMenuNone;
    int why = kMenuWhyNone;     // with kMenuRefused
    double held = 0;        // how long the button was down (on its let-go; on the hold, kMenuHold)
    float most = 0;         // the press's fastest speed, m/s
    float clench = 0;       // the press's tightest grip
};

// The Menu button's press: a tap (let go before kMenuHold) or a hold (kMenuHold reached), each judged as it happens.
class MenuGuard {
public:
    MenuGuardOut update(const MenuGuardIn& in) {
        MenuGuardOut out;
        if (in.button && !m_down) {
            m_down = true;
            m_since = in.now;
            m_long = false;
            m_busy = in.busy;
            m_most = in.speed;
            m_clench = in.grip;
            m_fight = in.fight;
        } else if (in.button) {
            m_busy = m_busy || in.busy;
            m_fight = m_fight || in.fight;
            m_most = std::max(m_most, in.speed);
            m_clench = std::max(m_clench, in.grip);
        }
        const auto judge = [&](int press) {
            out.most = m_most;
            out.clench = m_clench;
            out.why = !m_busy ? kMenuWhyNone : m_clench > kMenuGripMax ? kMenuWhyClench : m_most > kMenuStillMax ? kMenuWhyMoving : kMenuWhyNone;
            out.press = out.why != kMenuWhyNone ? kMenuRefused : press;
        };
        if (in.button && !m_long && in.now - m_since >= kMenuHold) {
            m_long = true;
            out.held = kMenuHold;
            judge(kMenuOptions);
        }
        if (!in.button && m_down) {
            m_down = false;
            out.held = in.now - m_since;
            if (!m_long) judge(kMenuPause);
            // 0.6.9: in a fight a short tap is no pause, unless it is the second of two within kMenuTwice
            if (out.press == kMenuPause && m_fight && out.held < kMenuFightHold) {
                if (in.now - m_quick_at <= kMenuTwice) {
                    m_quick_at = -10;
                } else {
                    m_quick_at = in.now;
                    out.press = kMenuRefused;
                    out.why = kMenuWhyQuick;
                }
            }
        }
        return out;
    }
    bool down() const { return m_down; }

private:
    bool m_down = false;
    bool m_long = false;
    bool m_busy = false;
    bool m_fight = false;
    double m_since = 0;
    double m_quick_at = -10;  // 0.6.9: a short tap in a fight refused then (the first of two)
    float m_most = 0;
    float m_clench = 0;
};

inline const char* menu_why_name(int why) {
    return why == kMenuWhyClench ? "the left grip squeezed (a fist, a hold or a landing's clench)"
           : why == kMenuWhyMoving ? "the left controller moving fast (a swing, a blow, a landing)"
           : why == kMenuWhyQuick ? "a short tap in a fight (hold Menu a moment, or tap it twice)"
                               : "nothing";
}

// The HUD's minimap (minimap.h: the interface's 1136 x 640 stage, the "MiniMap" clip at (107, 105), its map, ring and rim
// markers within 110): its whole square with a margin (the button's own hit area is the clip's, not its disc): a touch there
// is the game's pause (HUD button 15). u, v: 0..1 over the game's screen (y down), as the pointer touches it.
inline constexpr float kMinimapHalf = 116.0f;  // stage units from the disc's middle (110 and a margin)
inline bool hud_on_minimap(float u, float v) {
    const float x = u * 1136.0f - 107.0f, y = v * 640.0f - 105.0f;
    return std::fabs(x) <= kMinimapHalf && std::fabs(y) <= kMinimapHalf;
}

// 0.6.10 (the owner's 0.6.9 test: "leftover views"; logs_19 77.5, video 3.53-3.77 s): as a menu of the game's goes, its card
// showed two pictures that are no menu: the game's blurred world alone (the menu's interface no longer drawn, its play flag
// not on yet), then the game's own view of him from behind with its HUD (the step that ended the menu: the port had read
// "menu" before it), each for as long as the next step took (0.1 s and more). So, each frame of a menu after its step:
//  - the play flag on now: the next frame is 3D play: no card (the world behind it and the phone stay);
//  - its interface gone from the picture: the card keeps the last one that had it, kMenuCardHold at most (a page between
//    two others, a film: shown as the game draws it from then on);
//  - else: the card shows the game's picture.
enum MenuCardShow { kCardShow = 0, kCardKeep = 1, kCardHide = 2 };
constexpr double kMenuCardHold = 0.4;
constexpr int kMenuCardMany = 8, kMenuCardNone = 2;  // the interface's draws: a menu's page, and as good as none
class MenuCard {
public:
    // `menu`: this frame was begun as a menu's; `play_now`: the game's play flag after its step; `ui`: the interface's
    // draws in the frame's picture.
    MenuCardShow step(bool menu, bool play_now, int ui, double now) {
        if (!menu) {
            m_most = 0;
            m_at = -10;
            return kCardShow;
        }
        if (ui > m_most) m_most = ui;
        if (play_now) return kCardHide;
        if (ui > kMenuCardNone) {
            m_at = now;
            return kCardShow;
        }
        return m_most >= kMenuCardMany && now - m_at <= kMenuCardHold ? kCardKeep : kCardShow;
    }
    int most() const { return m_most; }

private:
    int m_most = 0;     // the most it drew in this menu
    double m_at = -10;  // when it last drew some
};

// What opened a menu in play, for the one log line as it opens: the port's last press that opens one, kept a moment.
struct MenuCause {
    const char* what = nullptr;
    double at = -10;
    void set(const char* w, double now) {
        what = w;
        at = now;
    }
    // the cause if it was pressed within `within` seconds, else nullptr (the game on its own)
    const char* recent(double now, double within = 1.5) const { return what != nullptr && now - at <= within ? what : nullptr; }
};

}  // namespace tvr
