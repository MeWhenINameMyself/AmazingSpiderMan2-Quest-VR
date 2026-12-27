// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59 D) a loading's end, frame by frame as tasm2vr.cpp runs it (vr/load_card.h, vr/dark_cover.h, menu_guard.h's
// MenuCard), with the steps' lengths and the game's black of the owner's logs: (22) 43.6 (the opening after the app's start), (12)
// (1) 182.0 (a quest from play's pause), (24) 33.8 (Continue). What the headset shows, second by second (a frame stays up while the
// next one's step runs): the loading's picture, the game's black "Loading..." card, the calm place alone, the old place with no
// card, a black world, the game's 3D. `kOld`: the same loop without load_card.h, as 1.0.1 was: it must show what the videos do.
// Run by tools/test_load_card.py.
#include "vr/load_card.h"

#include "vr/dark_cover.h"
#include "vr/menu_guard.h"

#include <cstdio>
#include <vector>

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (%.3f)\n", what, v);
}

enum Kind { kMenu, kWait, kFlat, k3d, kFilm };  // kFilm: a film on the screen in the room (option cutscenes 1, or no 3D for it)
enum Shown { kArt, kBlackCard, kCalm, kOldPlace, kBlackWorld, kGame, kMenuPicture, kShownKinds };

struct Loop {
    bool fixed = true;       // load_card.h in it
    const char* name = "_MainMenu.mainmenu";
    bool snap = false;       // a paused world's picture behind the menu
    bool big = false;        // the big screen
    bool stage = true;       // the calm place made (dark_stage and menu_room on)
    bool wanted = false;     // a card of the game's in 3D waits for him
    bool played = false;
    LoadCard load;
    MenuCard menu_card;
    DarkCover dark;
    double now = 0;
    double seconds[kShownKinds] = {};
    Shown shown = kArt;
    bool prev_3d = false, prev_stage_only = false;
    int pending = -1;
    bool pending_black = false;
    double next_count = 0;
    double film_from = -1;   // the film's picture lit since (counted 0.25 s later: skip_button_lit)
    bool panel_art = true;   // what the card's last picture is

    // one frame: its step `s` seconds; `black` the 3D picture, or the game's own 2D one, black; `play` its play flag after it
    void frame(Kind k, double s, bool black, bool play = false, int ui = 40) {
        seconds[shown] += s;  // (the last frame stays up while this one's step runs)
        const bool three = k == k3d && !big, menus = k == kMenu;
        const double at = now;
        now += s;
        const bool play_menu = menus && played && !big;
        const MenuCardShow card = menu_card.step(play_menu, play_menu && play, ui, at);
        if (k == kFilm && !black && film_from < 0) film_from = at;
        const bool lit = k == kFilm && film_from >= 0 && at - film_from >= 0.25;
        bool hold = false;
        if (!three && fixed) {
            hold = menus ? load.menu(LoadCard::main_menu(name), play, s, at) : load.flat(k == kWait || (k == kFilm && !lit), big || (k == kFilm && lit), at);
        }
        if (three) {
            name = "-";
            if (!prev_3d) dark.opens();
            if (stage && !prev_3d && prev_stage_only) {
                dark.assume(at);
                next_count = at;
                pending = -1;
            }
            if (pending >= 0 && --pending < 0) dark.count(pending_black, at);
            if (pending < 0 && at >= next_count) pending = 1, pending_black = black, next_count = at + DarkCover::kEvery;
            const float a = dark.step(stage, true, at, static_cast<float>(s < 0.0334 ? s : 0.0334));
            const bool art = fixed && load.in_3d(dark.on, wanted, at);
            // the calm place under the picture weighted `a`, the loading's card between them; more than half covered: what is under
            shown = a > 0.5f ? (black ? kBlackWorld : kGame) : art ? kArt : kCalm;
            prev_3d = true, prev_stage_only = false, played = true;
            return;
        }
        dark.step(false, false, at, 0);
        const bool eyes = play_menu && snap;
        const bool hide = card == kCardHide && (eyes || stage) && !hold;
        const bool keep = hold || (!hide && card != kCardShow);
        if (card == kCardShow && !hold) panel_art = !black;
        const bool visible = hold || (k != kWait && !hide);
        (void)keep;
        shown = visible ? (panel_art ? kArt : kBlackCard) : eyes ? kOldPlace : kCalm;
        if (k == kFilm && !hold) shown = black ? kBlackCard : kGame;
        prev_3d = false;
        prev_stage_only = (!eyes || (fixed && load.on)) && stage;
    }
    void run(Kind k, double seconds_, double step, bool black) {
        for (double t = 0; t < seconds_; t += step) frame(k, step, black);
    }
};

// The opening after the app's start: log (22) 43.595 to 47.0.
Loop opening(bool fixed) {
    Loop l;
    l.fixed = fixed;
    l.run(kMenu, 1.0, 0.016, false);
    l.frame(kMenu, 1.121, false);
    l.run(kMenu, 0.3, 0.033, false);
    l.frame(kMenu, 1.159, true, true, 7);  // (the game's black "Loading...", its play flag on)
    l.frame(k3d, 1.661, true);
    l.frame(kWait, 0.208, true);
    l.run(kWait, 0.35, 0.016, true);
    l.run(k3d, 1.0, 0.033, true);
    l.run(k3d, 2.0, 0.033, false);
    return l;
}
// A quest begun from play's pause: log (12) (1) 182.018 to 185.1, video 230905 at 15.1 s.
Loop from_play(bool fixed) {
    Loop l;
    l.fixed = fixed;
    l.snap = l.played = true;
    l.run(kMenu, 1.0, 0.016, false);
    l.frame(kMenu, 4.158, false);
    l.run(kMenu, 0.3, 0.033, false);
    l.frame(kMenu, 0.986, true, true, 7);
    l.frame(k3d, 1.389, true);
    l.frame(k3d, 0.159, true);
    l.run(k3d, 1.2, 0.033, true);
    l.run(k3d, 2.0, 0.033, false);
    return l;
}
// Continue into the city: log (24) 33.8.
Loop resume(bool fixed) {
    Loop l;
    l.fixed = fixed;
    l.run(kMenu, 1.0, 0.016, false);
    l.frame(kMenu, 0.958, true, true, 7);
    l.frame(k3d, 1.976, false);
    l.frame(k3d, 0.21, false);
    l.run(k3d, 2.0, 0.033, false);
    return l;
}
void told(const char* what, const Loop& l) {
    std::printf("%-28s the loading's picture %.2f s, black card %.2f, calm place alone %.2f, the old place alone %.2f, black "
                "world %.2f, the game %.2f\n", what, l.seconds[kArt], l.seconds[kBlackCard], l.seconds[kCalm],
                l.seconds[kOldPlace], l.seconds[kBlackWorld], l.seconds[kGame]);
}
}  // namespace

int main() {
    {  // as 1.0.1 was: what the owner's videos show
        const Loop a = opening(false), b = from_play(false), c = resume(false);
        told("before, the opening:", a), told("before, a quest from play:", b), told("before, Continue:", c);
        check(a.seconds[kBlackCard] > 1.5 && a.seconds[kCalm] > 1.3, "the loop does not show the videos' opening", a.seconds[kCalm]);
        check(b.seconds[kOldPlace] > 1.3 && b.seconds[kBlackWorld] > 0.15 && b.seconds[kCalm] > 0.7,
              "the loop does not show the video's quest start", b.seconds[kBlackWorld]);
        check(c.seconds[kBlackCard] > 1.9, "the loop does not show Continue's black card", c.seconds[kBlackCard]);
    }
    {  // now
        const Loop a = opening(true), b = from_play(true), c = resume(true);
        told("now, the opening:", a), told("now, a quest from play:", b), told("now, Continue:", c);
        const Loop* all[3] = {&a, &b, &c};
        const char* names[3] = {"the opening", "a quest from play", "Continue"};
        for (int i = 0; i < 3; i++) {
            const Loop& l = *all[i];
            check(l.seconds[kBlackCard] == 0 && l.seconds[kBlackWorld] == 0, names[i], l.seconds[kBlackCard] + l.seconds[kBlackWorld]);
            check(l.seconds[kCalm] == 0 && l.seconds[kOldPlace] == 0, names[i], l.seconds[kCalm] + l.seconds[kOldPlace]);
            check(l.seconds[kGame] > 1.5 && l.shown == kGame && !l.load.on, "the game's picture comes, the card gone", l.seconds[kGame]);
        }
    }
    {  // the pause let go of: no loading, the card goes at once, the world is never covered (0.6.10's way)
        Loop l;
        l.name = "_Igm.igm";
        l.snap = l.played = true;
        l.run(kMenu, 3.0, 0.016, false);
        l.frame(kMenu, 0.05, true, true, 7);
        check(!l.load.on && l.shown == kOldPlace, "the pause let go of taken for a loading");
        l.frame(k3d, 0.1, false);
        check(l.shown == kGame, "the world after the pause covered");
        // ... with a hitch as it came up (log (12) (1) 155.785: 253 ms), and one of 0.5 s (log (22) 82.796)
        Loop h;
        h.name = "_Igm.igm";
        h.snap = h.played = true;
        h.frame(kMenu, 0.253, false);
        h.frame(kMenu, 0.495, false);
        h.frame(kMenu, 0.05, true, true, 7);
        check(!h.load.on, "a pause's hitch taken for a loading");
        // a last checkpoint loaded from the pause menu itself: its long step says so
        Loop r;
        r.name = "_Igm.igm";
        r.snap = r.played = true;
        r.run(kMenu, 1.0, 0.016, false);
        r.frame(kMenu, 2.1, false);
        r.frame(kMenu, 0.9, true, true, 7);
        check(r.load.on && r.shown == kArt, "a loading under the pause menu's name not seen");
        // ... and long after a long step, no
        Loop o;
        o.name = "_Igm.igm";
        o.snap = o.played = true;
        o.frame(kMenu, 1.2, false);
        o.run(kMenu, 2.5, 0.016, false);
        o.frame(kMenu, 0.05, true, true, 7);
        check(!o.load.on, "a long step long ago taken for a loading");
    }
    {  // never stuck
        Loop l;
        l.frame(kMenu, 1.0, true, true, 7);
        check(l.load.on, "no loading");
        l.run(k3d, 11.0, 0.033, true);
        check(l.load.on && l.shown == kArt, "a long black opening: the loading's picture gone too soon");
        l.run(k3d, 2.0, 0.033, true);
        check(!l.load.on, "a picture that never came: the card stays for ever");
        Loop f;  // neither menu nor 3D (the game's camera not there): its own picture after 4 s
        f.frame(kMenu, 1.0, true, true, 7);
        f.run(kFlat, 3.8, 0.02, false);
        check(f.load.on, "2D with no menu: given up too soon");
        f.run(kFlat, 0.4, 0.02, false);
        check(!f.load.on, "2D with no menu: never given up");
        Loop s;  // a film on the screen, lit 0.8 s after the loading: never under the loading's picture (it was for 4 s: rev_world)
        s.frame(kMenu, 1.0, true, true, 7);
        s.run(kFilm, 0.8, 0.02, true);
        check(s.load.on && s.shown == kArt, "a film's black opening on the screen: the loading's picture gone too soon");
        s.run(kFilm, 3.0, 0.02, false);
        check(!s.load.on && s.shown == kGame && s.seconds[kGame] > 2.7, "a film on the screen under the loading's picture", s.seconds[kGame]);
        Loop b;  // the big screen: the game's picture from the next frame on
        b.big = true;
        b.frame(kMenu, 1.0, true, true, 7);
        check(b.shown == kArt, "the big screen: the black card during the first step");
        b.frame(k3d, 1.5, false);
        check(!b.load.on, "the big screen: the loading's picture kept over the game's");
        Loop w;  // a card of the game's waits for him over the black: its HUD at once
        w.frame(kMenu, 1.0, true, true, 7);
        w.wanted = true;
        w.frame(k3d, 1.4, true);
        check(!w.load.on, "a card of the game's hidden by the loading's");
        Loop n;  // no calm place (the option off or not made): the 3D as it is, the loading's picture during the first step only
        n.stage = false;
        n.frame(kMenu, 1.0, true, true, 7);
        check(n.shown == kArt, "no calm place: the black card during the first step");
        n.frame(k3d, 1.4, false);
        check(!n.load.on && n.shown == kGame, "no calm place: the 3D held back");
        Loop m;  // the menu again (its play flag went off): the game's picture
        m.frame(kMenu, 1.0, true, true, 7);
        m.frame(kMenu, 0.02, false);
        check(!m.load.on, "a menu again: held");
    }
    {   // the 3D not come yet, the port waits for it (a film's camera, the game's world): held through it, 12 s from the loading's
        // end at most, however many steps of the loading there were
        LoadCard c;
        c.menu(true, true, 1.0, 10);
        c.menu(true, true, 1.0, 11);
        check(c.on && c.since == 11, "a second step of the same loading counts afresh", c.since);
        check(c.flat(true, false, 15.5) && c.flat(true, false, 22.9), "a wait for the 3D: the loading's picture gone too soon");
        check(!c.flat(true, false, 23.1) && !c.flat(true, false, 23.2), "a wait that never ends: the card stays for ever");
    }
    check(LoadCard::main_menu("") && LoadCard::main_menu("_MainMenu.mainmenu") && LoadCard::main_menu("_Controller."), "names");
    check(!LoadCard::main_menu("-") && !LoadCard::main_menu("_Igm.igm") && !LoadCard::main_menu("_Result.Result"), "names (no)");
    std::printf("load_card_test: %d failed\n", g_bad);
    return g_bad ? 1 : 0;
}
