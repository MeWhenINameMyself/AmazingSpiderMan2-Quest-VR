// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.9 (session 56, inputs; the owner, end of session 53: "make sure, again, all inputs work properly.
// There's no inputs that could be accidentally triggered. There isn't some kind of lingering bullshit that happens. No weird,
// like things getting stuck"; and "the first cutscene ... a skip cutscene button. I was pointing my pointer towards it ... it
// wasn't responding").
//
// A  CineSkip: the cutscene's Skip is the game's pad Start prompt (the Touch controllers are its pad: every prompt is a pad
//    glyph), so a touch of it does nothing (logs 17, 43.253-46.094: 7 pulls of the trigger on it, the cutscene played on to
//    its end). While a cutscene plays (around him or on the screen), a FRESH trigger pull with the pointer's dot on the panel
//    is the game's Start for kSkipStart (a Menu tap's way, which skipped cutscenes in 0.6.0 and logs 17 ~210.5), with the
//    touch as ever. One pull = one Start (spent until let go); a trigger already held as the cutscene began is none until let
//    go; Starts at least kSkipAgain apart. Each press is logged (where, Start sent or why not), and kSkipCheck later whether
//    the cutscene ended (the next log tells whether the game took it).
// B  Nothing held across a change of the scene (SceneKey: a menu of the game's opens or closes, a cutscene begins or ends, the
//    VR options close, the game regains focus):
//    - PadSpent: every button the port holds down to the game (the HID buttons: L2 R2, the D-pad, L1 R1, Y A X B, Start, the
//      sticks' axes excepted) is sent up at the change and kept up until the port's own value for it goes up (let go). logs 17
//      250.483: a B held from play became Android's BACK on the pause menu's first frame (its "Main Menu?").
//    - BACK (B in the game's menus) only from a B pressed while the menu is up (back_edge).
//    - Motion (motion.cpp MotionInput::scene_changed): a trigger held across it shoots no web and jumps nothing, A held across
//      it presses nothing, until let go.
//    - PressLog: the last 2 s of presses the port sent (its buttons' rises, the Menu button, the pointer's touches), named in
//      the one line as the game's pause opens "by the game itself" (the next log names the cause).
// Plain math here (tests/input_guard_test.cpp); tasm2vr.cpp reads the frame and the game.
#pragma once

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace tvr {

// ---- A: the cutscene's Skip by the pointer
inline constexpr double kSkipStart = 0.1;  // the Start held this long (a Menu tap's)
inline constexpr double kSkipCheck = 0.5;  // the log's look: did the cutscene end?
inline constexpr double kSkipAgain = 0.4;  // a second Start no sooner than this after one

struct SkipIn {
    double now = 0;
    bool cutscene = false;  // a cutscene plays (around him in 3D, or on the screen): its Skip is up
    bool on_panel = false;  // the pointer's dot on the panel the cutscene's HUD is drawn on
    bool press = false;     // the pointer's trigger down (one held as the pointer came is not: the caller's stale)
    float u = 0, v = 0;     // the dot on the panel, 0..1 (y down)
};
struct SkipOut {
    bool pressed = false;  // a fresh pull in a cutscene (log it)
    bool start = false;    // ... and it is the game's Start (kSkipStart from now)
    bool held = false;     // ... refused: held as the cutscene began (none until let go)
    bool soon = false;     // ... refused: within kSkipAgain of the last Start
    bool check = false;    // kSkipCheck after a Start: `ended` says whether the cutscene ended
    bool ended = false;
};

class CineSkip {
public:
    SkipOut update(const SkipIn& in) {
        SkipOut out;
        if (in.cutscene && !m_cut_was && in.press) m_held = true;  // (held as it began: his swing, his web)
        if (!in.press) m_held = false;
        const bool edge = in.press && !m_was;
        m_was = in.press;
        m_cut_was = in.cutscene;
        if (edge && in.cutscene) {
            out.pressed = true;
            if (m_held) {
                out.held = true;
            } else if (!in.on_panel) {
                // (off the panel: no Start; the line says where the dot was)
            } else if (in.now - m_last < kSkipAgain) {
                out.soon = true;
            } else {
                out.start = true;
                m_last = in.now;
                m_check_at = in.now + kSkipCheck;
                starts++;
            }
        }
        if (m_check_at > 0 && in.now >= m_check_at) {
            out.check = true;
            out.ended = !in.cutscene;
            m_check_at = -1;
            if (out.ended) ended++;
        }
        return out;
    }
    long starts = 0, ended = 0;

private:
    bool m_was = false, m_cut_was = false, m_held = false;
    double m_last = -10, m_check_at = -1;
};

// ---- B: the scene the inputs are for; a change of it spends every press held across it
// key: what the game shows (the caller's: a menu 1, a cutscene 2); `away`: nothing goes to the game now (the VR options open,
// the game unfocused): the first frame back is a change.
class SceneKey {
public:
    bool step(bool away, int key) {
        if (away) {
            m_last = -1;
            return false;
        }
        const bool changed = m_last != key;
        m_last = key;
        if (changed) changes++;
        return changed;
    }
    long changes = 0;

private:
    int m_last = -1;
};

// The HID codes the port sends the game (motion.cpp PadOut): 3-6 are the sticks' axes, every other code a button.
inline bool pad_button(int code) { return code >= 1 && code <= 21 && !(code >= 3 && code <= 6); }
inline const char* pad_name(int code) {
    switch (code) {
        case 1: return "L2";
        case 2: return "R2";
        case 7: return "D-pad up";
        case 8: return "D-pad down";
        case 9: return "D-pad left";
        case 10: return "D-pad right";
        case 11: return "L1";
        case 12: return "R1";
        case 13: return "Y";
        case 14: return "A";
        case 15: return "X";
        case 16: return "B";
        case 17: return "Start";
        default: return "a button";
    }
}

class PadSpent {
public:
    // value[0..21]: the port's values this frame; a button spent is sent 0. Returns how many were spent by this change.
    int filter(double* value, bool changed) {
        int n = 0;
        for (int c = 1; c <= 21; c++) {
            if (!pad_button(c)) continue;
            const bool down = value[c] > 0.5;
            if (changed && down && !m_spent[c]) {
                m_spent[c] = true;
                n++;
                spent_total++;
            }
            if (!down) m_spent[c] = false;
            if (m_spent[c]) value[c] = 0;
        }
        return n;
    }
    bool spent(int code) const { return code >= 0 && code <= 21 && m_spent[code]; }
    long spent_total = 0;

private:
    bool m_spent[22] = {};
};

// BACK (Android's back key, which the game's menus take) from B: only a B pressed while a menu is up; one held as the menu
// came (or across any change) is none until let go.
class BackEdge {
public:
    // b: the B (Y left-handed) now; menus: the game's menus up; changed: the scene changed this frame. True: BACK down now.
    bool update(bool b, bool menus, bool changed) {
        const bool fresh = b && !m_was && !changed;
        m_was = b;
        if (changed) m_down = false;  // (BACK let go as the scene changes: the VR options, a menu gone)
        if (menus && fresh) m_down = true;
        if (!menus || !b) m_down = false;
        return m_down;
    }
    bool down() const { return m_down; }

private:
    bool m_was = true;  // (a B held as the game starts is none)
    bool m_down = false;
};

// The last presses the port sent, for the one line as the game's pause opens by itself.
class PressLog {
public:
    static constexpr int kSize = 32;
    void add(double now, const char* what) {
        Entry& e = m_e[m_next];
        e.at = now;
        std::snprintf(e.what, sizeof(e.what), "%s", what != nullptr ? what : "?");
        m_next = (m_next + 1) % kSize;
        if (m_count < kSize) m_count++;
    }
    // "A 0.42 s before, Start 0.10 s before" (oldest first), the presses within `within` seconds; "none" when there are none
    const char* recent(double now, double within, char* buf, int size) const {
        if (size <= 0) return buf;
        buf[0] = 0;
        int used = 0, n = 0;
        for (int i = 0; i < m_count; i++) {
            const Entry& e = m_e[(m_next - m_count + i + kSize) % kSize];
            if (now - e.at > within || now < e.at) continue;
            const int w = std::snprintf(buf + used, static_cast<size_t>(size - used), "%s%s %.2f s before", n > 0 ? ", " : "",
                                        e.what, now - e.at);
            if (w < 0 || used + w >= size) break;
            used += w;
            n++;
        }
        if (n == 0) std::snprintf(buf, static_cast<size_t>(size), "none");
        return buf;
    }
    int count() const { return m_count; }

private:
    struct Entry {
        double at = -1e9;
        char what[40] = {};
    };
    Entry m_e[kSize];
    int m_next = 0, m_count = 0;
};

}  // namespace tvr
