// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 101; the owner: "left stick click may just be used for characters with different abilities to activate certain
// things, replacing spidey sense"): THE ABILITY PRESS. A character whose row in characters.txt has the word `ability` gets that by a short click
// of the LEFT stick (left-handed: the right one), and by nothing else; he has no Spider-Sense then. Everybody else: the Spider-Sense as ever.
// The option ability_press Off is off: nobody has an ability, no other input calls one, and the click is the Spider-Sense for all.
// Pure (tests/ability_test.cpp). In the frame: vr/ability_play.inl.
//
// WHO GETS WHAT (a new one: its word here and in characters.h kAbilities, a line in ability_play.inl that starts and ends it):
//   speed    the Flashes        super speed on and off (vr/speed_play.inl)                                 made
//   glider   the Green Goblin   his glider comes and goes (vr/glider_play.inl)                              made
//   flight   Iron Man, Goku, Doctor Strange: up and away, down again (vr/mix_body.inl has the flight)       to come with their models
//   glide    Batman: his cape opens and shuts (vr/glide_play.inl has the glide)                             to come with his model
//   Venom, Miles and all the Spider-People keep the Spider-Sense: it is theirs. (Miles's camouflage, his shock and Venom's tendrils have
//   movements of their own already.)
//
// BOTH sticks clicked are the recentre only: a click counts as it is let go of, and not if the other stick was clicked near it (SenseClick's
// rule; claims.h ShortClick's for the turn stick). A click made as the stick is driven out STARTS an ability (he clicks as he sets off) but
// never ENDS one (a hard push while he rides or runs would drop him): the Spider-Sense's rule turned round.
#include <string_view>

#include "vr/spidey_sense.h"

namespace tvr::ability {

enum Is : int { kNone = 0, kSpeed = 1, kGlider = 2 };
struct Row {
    Is is;
    const char* word;  // as in characters.txt
    const char* name;  // as the log and the menus say it
};
constexpr Row kKnown[] = {{kSpeed, "speed", "super speed"}, {kGlider, "glider", "the glider"}};
inline Is of(std::string_view word) {
    for (const Row& r : kKnown) {
        if (word == r.word) return r.is;
    }
    return kNone;
}
inline const char* name(Is is) {
    for (const Row& r : kKnown) {
        if (r.is == is) return r.name;
    }
    return "nothing";
}

// Why a click that came near was none.
enum No : int { kNoRefusal = 0, kHeldLong, kDrivenOut, kWithButton, kBlocked, kTooEarly };
inline const char* said(No n) {
    constexpr const char* kSaid[] = {"", "held too long (0.40 s at most): the game's quick items", "the stick was driven out as it was clicked: that never ends one",
                                     "a button or the other stick with it", "the game's sign, the phone or a card had the hands", "no play"};
    return kSaid[n];
}

class Press {
public:
    struct Now {
        bool made = false;
        No no = kNoRefusal;     // a click that was none (told once)
        float held = 0;         // ... how long it was
    };
    // `b`: the walking stick's click as the Spider-Sense gets it; `play`: 3D play with nothing in front; `runs`: the ability is on now.
    Now step(const SenseButtons& b, bool play, double now, bool runs) {
        Now o;
        const SenseClickCount was = m_click.count;
        if (b.click && !m_down) m_at = now;
        m_down = b.click;
        o.made = m_click.update(now, b, play, !runs) != kClickNone;
        const SenseClickCount& n = m_click.count;
        if (n.held > was.held) o.no = kHeldLong;
        else if (n.by_stick > was.by_stick) o.no = kDrivenOut;
        else if (n.by_button > was.by_button) o.no = kWithButton;
        else if (n.by_blocked > was.by_blocked) o.no = kBlocked;
        if (o.no != kNoRefusal) o.held = static_cast<float>(now - m_at);
        return o;
    }
    const SenseClickCount& clicks() const { return m_click.count; }

private:
    SenseClick m_click;
    bool m_down = false;
    double m_at = 0;
};

// Something that is on until it ends: his next press, or what the game does with him. (Never quietly: the frame says each with its why.)
enum End : int { kStill = 0, kHe, kFilm, kLoad, kBeaten, kSomebodyElse, kOption, kTime };
inline const char* said(End e) {
    constexpr const char* kSaid[] = {"it goes on", "he ended it", "a scene took him", "a load", "he is beaten", "he is somebody else now", "its option", "its time is over"};
    return kSaid[e];
}
struct World {            // what the frame knows of him
    bool his = false;     // the one he plays has it, and the option is On
    bool option = true;   // (told apart in the log)
    bool play = false;    // 3D play
    bool menu = false;    // a menu, the VR options: the world stands, it waits
    bool dead = false;
    unsigned player = 0;  // the game's object of him: another one is a load
};
class Lasting {
public:
    static constexpr double kFilmFor = 0.25;  // s without play before it is a scene (a few frames of none are nothing)
    bool on() const { return m_on; }
    double since() const { return m_since; }
    void begin(double now, unsigned player) { m_on = true, m_since = now, m_lost = -1, m_player = player; }
    void end() { m_on = false, m_lost = -1; }
    // Once a frame: kStill, or why it is over now.
    End step(const World& w, double now) {
        if (!m_on) return kStill;
        if (w.play || w.menu) m_lost = -1;
        else if (m_lost < 0) m_lost = now;
        const End e = !w.option ? kOption : !w.his ? kSomebodyElse : w.player != 0 && w.player != m_player ? kLoad : w.dead ? kBeaten : m_lost >= 0 && now - m_lost > kFilmFor ? kFilm : kStill;
        if (e != kStill) end();
        return e;
    }

private:
    bool m_on = false;
    double m_since = 0, m_lost = -1;
    unsigned m_player = 0;
};

}  // namespace tvr::ability
