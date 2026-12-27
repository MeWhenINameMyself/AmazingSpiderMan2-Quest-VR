// SPDX-License-Identifier: GPL-3.0-or-later
// Session 62 (item T): the port's pop-up hints and the game's own tutorial cards. Built with vr/vr_menu.cpp by
// tools/test_hints.py: no hint pops up (or is spent) while one of the game's cards is up, one showing goes and comes back
// after it, the hints the game's cards teach never pop up, the fight's quiet as before; pad_asks.h game_card_up.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "vr/pad_asks.h"
#include "vr/settings.h"
#include "vr/vr_menu.h"

namespace tvr {
Settings g_settings;
std::set<std::string> g_seen_test;
bool hint_seen(const char* key) { return g_seen_test.count(key) != 0; }
void hint_told(const char* key) { g_seen_test.insert(key); }
#ifdef OLD_VR_MENU  // (rev_world: the VrMenu before, which asked and marked in one)
bool first_time(const char* key) { return g_seen_test.insert(key).second; }
#endif
void logf(int, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::printf("\n");
}
}  // namespace tvr

// (1.0.0's VrMenu has no wait_on: the test then runs without it, and fails on what it shows)
template <class M>
auto wait_on_of(M& m, bool on, int) -> decltype(m.wait_on(on)) { m.wait_on(on); }
template <class M>
void wait_on_of(M&, bool, long) {}
#define WAIT_ON(on) wait_on_of(m, on, 0)
// (session 91: nor a done(): the test then runs without it, and fails on what it shows)
template <class M>
auto done_of(M& m, const char* key, int) -> decltype(m.done(key)) { m.done(key); }
template <class M>
void done_of(M&, const char*, long) {}

namespace {

struct Fake : quest::Headset {
    std::string now;  // what the headset shows ("" none)
    std::vector<std::string> shown;
    bool start(const quest::XrSettings&, std::string&) override { return true; }
    bool begin_frame(quest::FrameInfo&) override { return false; }
    void target_size(quest::Target, int& w, int& h) const override { w = h = 0; }
    unsigned acquire(quest::Target) override { return 0; }
    void finish_frame(bool, bool, const quest::PanelLayer&) override {}
    void haptic(quest::Hand, float, float, float) override {}
    void show_notice(const char* text) override {
        now = text ? text : "";
        if (text) shown.push_back(text);
    }
    void show_pointer(const quest::PointerLayers&) override {}
    bool wants_exit() const override { return false; }
    void stop() override {}
};

int g_failed = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) g_failed++;
}

}  // namespace

int main() {
    using namespace tvr;
    // 1. a game card up: a hint neither shows nor is spent; it shows once the card is gone
    {
        VrMenu m;
        Fake h;
        double t = 0;
        m.card_up(true);
        for (int i = 0; i < 300; i++, t += 1.0 / 72) {  // 4 s with the card up, the hint asked each frame
            m.hint("hint_test_a", "VR-only A", t);
            m.show(h, t);
        }
        check(h.shown.empty() && h.now.empty(), "no pop-up while a game tutorial card is up");
        check(g_seen_test.count("hint_test_a") == 0, "... and the hint is not spent");
        m.card_up(false);
        m.hint("hint_test_a", "VR-only A", t);
        m.show(h, t);
        check(h.now == "VR-only A", "the hint pops up once the card is gone");
    }
    // 2. a hint showing when a card comes up: it goes at once, and comes back after the card
    {
        VrMenu m;
        Fake h;
        double t = 100;
        m.hint("hint_test_b", "VR-only B", t);
        m.show(h, t);
        check(h.now == "VR-only B" && m.hint_showing(t), "a hint shows");
        t += 1;
        m.card_up(true);
        m.show(h, t);
        check(h.now.empty() && !m.hint_showing(t), "a game card comes up: the hint goes at once");
        bool any = false;
        for (int i = 0; i < 300; i++, t += 1.0 / 72) {
            m.show(h, t);
            any = any || !h.now.empty();
        }
        check(!any, "... and nothing pops up while the card stays");
        m.card_up(false);
        m.show(h, t);
        check(h.now == "VR-only B", "... it comes back after the card");
    }
    // 3. the hints the game's cards teach never pop up and are never spent (the Hints page keeps them)
    {
        VrMenu m;
        Fake h;
        double t = 200;
        for (const char* k : kTaughtByTheGame) {
            for (int i = 0; i < 10; i++, t += 0.5) {
                m.hint(k, "taught by the game", t);
                m.show(h, t);
            }
            check(g_seen_test.count(k) == 0, k);
        }
        check(h.shown.empty(), "no hint the game's cards teach ever pops up");
        check(!taught_by_the_game("hint_climb_068") && !taught_by_the_game("hint_swing_068") &&
                  !taught_by_the_game("hint_fp") && !taught_by_the_game("hint_menu_fight_069"),
              "the VR-only hints still pop up (climb, web zip, recentre, the pause in a fight)");
    }
    // 4. the fight's quiet as before
    {
        VrMenu m;
        Fake h;
        double t = 300;
        m.quiet(true);
        m.hint("hint_test_c", "VR-only C", t);
        m.show(h, t);
        check(h.shown.empty() && g_seen_test.count("hint_test_c") == 0, "no pop-up in a fight, not spent");
        m.quiet(false);
        m.hint("hint_test_c", "VR-only C", t);
        m.show(h, t);
        check(h.now == "VR-only C", "after the fight it pops up");
        // a note (an answer to something done) is not a hint: a card does not hide it
        m.note("View recentred", 2.0, t + 20);
        m.card_up(true);
        m.show(h, t + 20.5);
        check(h.now == "View recentred", "a note still shows with a card up");
    }
    // 5. game_card_up: what counts as one of the game's cards
    {
        PadAsks a;
        check(!game_card_up(a), "nothing up: no card");
        a.card = true;
        check(game_card_up(a), "a card only A answers: a card");
        a.dialog = true;
        check(!game_card_up(a), "a dialog's line: not a tutorial card (its own hint may come)");
        a = PadAsks{};
        a.tutorial = kTutCard;
        check(game_card_up(a), "a tutorial step's card waiting for the hands");
        a.tutorial = kTutJump;
        check(game_card_up(a), "the jump/swing card");
        a = PadAsks{};
        a.tutorial_step = 0x30;  // a step that waits for nothing shown (no card)
        check(!game_card_up(a), "a tutorial step with no card up: hints may come");
        a = PadAsks{};
        a.skill = true;
        check(game_card_up(a), "the quest's skill card");
        a = PadAsks{};
        a.photo_wanted = true;
        check(!game_card_up(a), "the photo button on the HUD alone is no card");
    }
    // 1.0.1 (item 3, the owner: our cards "linger a little bit too long ... max ... 7 seconds"): a long hint (the climbing one's
    // length and more) is gone after 7 s, a short one stays at least 5 s; neither past 7
    {
        VrMenu m;
        Fake h;
        double t = 200;
        const std::string long_text(240, 'x');
        m.hint("hint_test_long", long_text.c_str(), t);
        m.show(h, t);
        check(m.hint_showing(t + 6.9), "a long hint gone before 7 s");
        check(!m.hint_showing(t + 7.01), "a long hint still on screen past 7 s");
        check(VrMenu::hint_seconds(long_text.c_str()) <= 7.0, "a long hint's time past 7 s");
        check(VrMenu::hint_seconds("Short") >= 5.0 && VrMenu::hint_seconds("Short") <= 7.0, "a short hint's time not 5 to 7 s");
        for (int n = 0; n <= 255; n += 15) {
            const std::string s(static_cast<size_t>(n), 'y');
            check(VrMenu::hint_seconds(s.c_str()) <= 7.0, "a hint's time past 7 s");
        }
    }
    // 1.0.1 (item 53, review86; the owner: what is told "stops when it no longer applies ... never shows when he is already
    // doing it"): a hint about a prompt up now (hint(..., moment true): the engage prompt, a car or a helicopter sign in reach,
    // a fall) goes when its moment ends or a fight takes it, and never comes back after the fight; it never waits behind
    // another (not spent: it comes the next time); an ordinary hint as before
    {
        VrMenu m;
        Fake h;
        double t = 400;
        m.hint("hint_test_m1", "Moment one", t, true);
        m.show(h, t);
        check(h.now == "Moment one", "a momentary hint shows");
        m.quiet(true);  // (he punched: the fight is on)
        m.show(h, t + 1);
        m.quiet(false);
        m.show(h, t + 2);
        m.show(h, t + 20);
        check(h.now.empty() && h.shown.size() == 1, "a momentary hint a fight took away shown again after the fight");
        m.hint("hint_test_m2", "Moment two", t + 30, true);
        m.show(h, t + 30);
        m.moment_over("hint_test_m2");
        m.show(h, t + 31);
        check(h.now.empty(), "a momentary hint still up after its moment ended");
        m.hint("hint_test_n", "Normal", t + 40);
        m.show(h, t + 40);
        m.hint("hint_test_m3", "Moment three", t + 41, true);
        m.show(h, t + 41);
        check(h.now == "Normal" && g_seen_test.count("hint_test_m3") == 0, "a momentary hint waited behind another or was spent");
        m.moment_over("hint_test_n");
        m.show(h, t + 42);
        check(h.now == "Normal", "moment_over took away a hint that is not its own");
        m.quiet(true);
        m.show(h, t + 43);
        m.quiet(false);
        m.show(h, t + 44);
        check(h.now == "Normal", "an ordinary hint a fight took away does not come back after it (1.0.0's)");
        m.hint("hint_test_m3", "Moment three", t + 60, true);
        m.show(h, t + 60);
        check(h.now == "Moment three", "a momentary hint not shown before does not come the next time");
    }
    // 9. 1.0.1 (item 59 D): a hint about a thing up now (the phone in his hand) as four others wait (log 30 at 151.5 s: four came in
    // one frame after a fight): asked each frame the phone is out (1 to 10 s, again from 40 s), with the flag tasm2vr.cpp gives it
    {
        g_settings.hints = true;
        g_seen_test.clear();
        VrMenu m;
        Fake h;
        const double t = 1000;
        double late = -1, first = -1;
        for (int f = 0; f < 72 * 60; f++) {
            const double at = t + f / 72.0, s = at - t;
            if (f == 0) {
                for (const char* k : {"hint_test_q1", "hint_test_q2", "hint_test_q3", "hint_test_q4"}) m.hint(k, k, at);
            }
            const bool out = (s >= 1 && s < 10) || s >= 40;
            if (!out) m.moment_over("hint_test_phone");
            if (out) m.hint("hint_test_phone", "Your phone: raise it", at, HINT_OF_NOW);
            m.show(h, at);
            if (h.now == "Your phone: raise it") {
                if (first < 0) first = s;
                if (!out) late = s;
            }
        }
        std::printf("the phone's hint, four others before it: first up at %.1f s (the phone out 1 to 10 s, again from 40 s)\n", first);
        check(late < 0, "the phone's hint came up with no phone in his hand");
        check(first >= 0, "the phone's hint never came up");
    }
    // 10. 1.0.1 (item 59 D): two hints of play, a cutscene from 3 to 30 s, a pause of the game from 40 to 50 s; the film's own
    // hint shows in it
    {
        g_seen_test.clear();
        VrMenu m;
        Fake h;
        const double t = 5000;
        double over_film = 0, over_pause = 0, film_own = 0, one = 0, two = 0;
        for (int f = 0; f < 72 * 70; f++) {
            const double at = t + f / 72.0, s = at - t;
            const bool film = s >= 3 && s < 30, pause = s >= 40 && s < 50;
            WAIT_ON(film || pause);
            if (f == 0) {
                m.hint("hint_test_w1", "Swing one", at);
                m.hint("hint_test_w2", "Swing two", at);
            }
            if (!film) m.moment_over("hint_cine_3d_069");
            if (film) m.hint("hint_cine_3d_069", "A cutscene", at, true);
            if (s >= 39 && s < 39.02) m.hint("hint_test_w3", "Swing three", at);
            m.show(h, at);
            const bool play = h.now.rfind("Swing", 0) == 0;
            if (film && play) over_film += 1 / 72.0;
            if (pause && play) over_pause += 1 / 72.0;
            if (film && h.now == "A cutscene") film_own += 1 / 72.0;
            if (!film && !pause && h.now == "Swing one") one += 1 / 72.0;
            if (!film && !pause && h.now == "Swing two") two += 1 / 72.0;
        }
        std::printf("play's hints over a cutscene %.1f s, over the pause %.1f s; the film's own %.1f s; after it %.1f and %.1f s\n", over_film,
                    over_pause, film_own, one, two);
        check(over_film == 0, "a hint of play's over a cutscene");
        check(over_pause == 0, "a hint of play's over the pause");
        check(film_own > 4.9, "the film's own hint did not show in it");
        check(one > 4.9 && two > 4.9, "a hint of play's did not come after the cutscene");
    }
    // 11. 1.0.1 (item 59 D, rev_world): no tip he needs is lost, none nags. Told = up 3 s in all, or begun three times
    {
        const auto told = [](const char* k) { return g_seen_test.count(k) != 0; };
        const auto frames = [](VrMenu& m, Fake& h, double& t, double seconds, auto&& each) {
            for (int f = 0; f < static_cast<int>(seconds * 72); f++, t += 1 / 72.0) each(), m.show(h, t);
        };
        const auto nothing = [] {};
        g_settings.hints = true;
        {   // a car in reach for 0.3 s (a blink): the next car tells it again; up 3 s in all, told
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100;
            frames(m, h, t, 0.3, [&] { m.hint("hint_test_car", "A car", t, true); });
            m.moment_over("hint_test_car");
            frames(m, h, t, 5, nothing);
            check(!told("hint_test_car") && h.now.empty(), "a tip up for a blink counts as told");
            frames(m, h, t, 4, [&] { m.hint("hint_test_car", "A car", t, true); });
            check(told("hint_test_car"), "a tip up for 4 s does not count as told");
            m.moment_over("hint_test_car");
            const size_t n = h.shown.size();
            frames(m, h, t, 20, [&] { m.hint("hint_test_car", "A car", t, true); });
            check(h.shown.size() == n, "a tip told comes again");
        }
        {   // the prompt flickers: three times, then never again
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100;
            for (int i = 0; i < 12; i++) {
                frames(m, h, t, 0.2, [&] { m.hint("hint_test_flicker", "A flicker", t, true); });
                m.moment_over("hint_test_flicker");
                frames(m, h, t, 0.2, nothing);
            }
            check(h.shown.size() == 3 && told("hint_test_flicker"), "a tip of a flickering prompt nags");
        }
        {   // the game closed while two still waited: they come the next time it runs
            g_seen_test.clear();
            {
                VrMenu m;
                Fake h;
                double t = 100;
                for (const char* k : {"hint_test_c1", "hint_test_c2", "hint_test_c3"}) m.hint(k, k, t);
                frames(m, h, t, 4, nothing);
            }
            check(told("hint_test_c1") && !told("hint_test_c2") && !told("hint_test_c3"), "a tip that still waited at the end is lost");
            VrMenu m;
            Fake h;
            double t = 9000;
            for (const char* k : {"hint_test_c1", "hint_test_c2", "hint_test_c3"}) m.hint(k, k, t);
            frames(m, h, t, 30, nothing);
            check(h.shown == std::vector<std::string>({"hint_test_c2", "hint_test_c3"}), "... or does not come the next time");
        }
        {   // asked for each frame while it waits: once in the line
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100;
            m.hint("hint_test_d1", "d1", t);
            frames(m, h, t, 30, [&] { m.hint("hint_test_d2", "d2", t); });
            check(h.shown == std::vector<std::string>({"d1", "d2"}), "a tip asked for each frame waits more than once");
        }
        {   // one of a prompt up now, asked for each frame, as the pause opens over it: not over the pause, again after it
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100, over = 0, after = 0;
            for (int f = 0; f < 72 * 20; f++, t += 1 / 72.0) {
                const bool pause = f >= 72 && f < 72 * 10;
                WAIT_ON(pause);
                m.hint("hint_test_phone2", "Your phone", t, true);
                m.show(h, t);
                if (h.now == "Your phone") (pause ? over : after) += f >= 72 ? 1 / 72.0 : 0;
            }
            check(over == 0, "a prompt's tip back up over the pause that took it away");
            check(after > 4.9, "... and not again after the pause");
        }
#ifndef OLD_VR_MENU
        {   // a note about something up now (a boss's card, item 60) goes with it, and is no hint's third time
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100;
            for (int i = 0; i < 3; i++) m.hint("hint_test_b", "b", t, true), m.note("A boss", 7, t, "boss_card"), m.show(h, t);
            check(h.now == "A boss", "a note of its moment shows");
            m.moment_over("hint_test_b");
            m.show(h, t + 0.1);
            check(h.now == "A boss", "another's moment ended a note");
            frames(m, h, t, 6, nothing);
            m.moment_over("boss_card");
            m.show(h, t + 0.2);
            check(h.now.empty() && !told("hint_test_b"), "a note's moment over: still up, or a hint counted as told by it");
        }
#endif
        {   // a fall (or a QTE) for 6 s, another tip up as it begins: the way tasm2vr.cpp asks (each frame of it) tells it in this
            // very fall; asked in its first frame alone it was refused
            for (const bool each : {false, true}) {
                g_seen_test.clear();
                VrMenu m;
                Fake h;
                double t = 100, seen = 0;
                m.hint("hint_test_play", "Play", t);
                frames(m, h, t, 3, nothing);
                for (int f = 0; f < 72 * 6; f++, t += 1 / 72.0) {
                    if (each || f == 0) m.hint("hint_test_fall", "Falling!", t, true);
                    m.show(h, t);
                    seen += h.now == "Falling!" ? 1 / 72.0 : 0;
                }
                check(each ? seen > 3.5 : seen == 0, each ? "a fall not told as another tip was up at its start" : "the old way tells it: this case proves nothing");
            }
        }
        {   // switched off while one shows and two wait: all gone at once, none spent
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100;
            for (const char* k : {"hint_test_o1", "hint_test_o2", "hint_test_o3"}) m.hint(k, k, t);
            frames(m, h, t, 1, nothing);
            g_settings.hints = false;
            frames(m, h, t, 20, nothing);
            check(h.now.empty() && h.shown.size() == 1 && g_seen_test.empty(), "Hints off: one still comes, or is spent");
            for (int i = 0; i < 5; i++) m.hint("hint_test_o4", "o4", t);
            g_settings.hints = true;
            frames(m, h, t, 20, nothing);
            check(h.shown.size() == 1 && g_seen_test.empty(), "one asked for with Hints off comes as they are on again");
        }
        {   // eight at once: six wait, the eighth is not spent and comes the next time it is asked for
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100;
            for (int i = 0; i < 8; i++) m.hint(("hint_test_e" + std::to_string(i)).c_str(), ("e" + std::to_string(i)).c_str(), t);
            frames(m, h, t, 60, nothing);
            check(h.shown.size() == 7 && !told("hint_test_e7"), "eight at once: not one shown and six after it");
            m.hint("hint_test_e7", "e7", t);
            frames(m, h, t, 5, nothing);
            check(h.shown.size() == 8 && told("hint_test_e7"), "... the eighth lost");
        }
        {   // one that waited its turn is cut by a fight: again after it
            g_seen_test.clear();
            VrMenu m;
            Fake h;
            double t = 100;
            m.hint("hint_test_g1", "g1", t);
            m.hint("hint_test_g2", "g2", t);
            frames(m, h, t, 7, nothing);  // (5 s of the first, 1.5 s of breath: item 53, session 91)
            check(h.now == "g2", "the second after the first");
            m.quiet(true);
            frames(m, h, t, 5, nothing);
            check(h.now.empty(), "a tip in a fight");
            m.quiet(false);
            frames(m, h, t, 4, nothing);
            check(h.now == "g2" && told("hint_test_g2"), "a tip that waited, then cut by a fight, does not come after it");
            g_settings.hints = true;
        }
    }
    // 12. 1.0.1 (item 53, session 91; the owner: what is told "stops when it no longer applies", "never shows when he is already doing it")
    {
        g_seen_test.clear();
        VrMenu m;
        Fake h;
        double t = 9000;
        const auto run = [&](double s) { for (const double end = t + s; t < end; t += 1 / 72.0) m.show(h, t); };
        // a) first asked for while the VR options are up: over them never, after them; the game's own mail screen brings its own
        WAIT_ON(true);
        m.hint("hint_test_k1", "k1", t);
        m.hint("hint_test_k2", "k2", t, true);  // (about a prompt up now: not spent, not kept)
        run(3);
        check(h.now.empty(), "a hint first asked for over the VR options came up over them");
        m.hint("hint_mail_066", "mail", t, true);
        run(0.1);
        check(h.now == "mail", "the mail screen's own hint did not show over it");
        m.moment_over("hint_mail_066");
        run(0.1);
        WAIT_ON(false);
        run(2);
        check(h.now == "k1", "a hint asked for over the VR options did not come after them");
        run(20);
        check(std::find(h.shown.begin(), h.shown.end(), "k2") == h.shown.end(), "one about a prompt up then came after the options");
        // b) three that waited out a fight: a breath between two, and one asked for in the breath does not jump the queue
        h.shown.clear();
        for (const char* k : {"b1", "b2", "b3"}) m.hint((std::string("hint_test_") + k).c_str(), k, t);
        double gap = 9, dark = 0;
        for (int f = 0; f < 72 * 40; f++, t += 1 / 72.0) {
            if (h.shown.size() == 1 && h.now.empty()) m.hint("hint_test_b4", "b4", t);
            m.show(h, t);
            if (h.now.empty()) dark += 1 / 72.0;
            else if (dark > 0) gap = std::min(gap, h.shown.size() > 1 ? dark : 9.0), dark = 0;
        }
        std::printf("the least breath between two hints: %.2f s; order:", gap);
        for (const auto& s : h.shown) std::printf(" %s", s.c_str());
        std::printf("\n");
        check(gap >= 1.4 && gap < 3, "no breath between two hints that waited");
        check(h.shown == std::vector<std::string>{"b1", "b2", "b3", "b4"}, "the hints that waited did not come each once, in their order");
        // c) he does what one that waits teaches: it never comes; what the one that shows teaches: it goes at once; both told
        h.shown.clear();
        run(3);
        for (const char* k : {"c1", "c2", "c3"}) m.hint((std::string("hint_test_") + k).c_str(), k, t);
        run(1);
        done_of(m, "hint_test_c2", 0);
        done_of(m, "hint_test_c1", 0);
        run(0.1);
        check(h.now.empty(), "a hint stays after he did what it teaches");
        run(20);
        check(h.shown == std::vector<std::string>{"c1", "c3"}, "a hint came after he did what it teaches");
        check(hint_seen("hint_test_c1") && hint_seen("hint_test_c2"), "what he did himself is not kept as told");
    }
    // 13. 1.0.1 (session 91's review): what a film or the VR options bring themselves comes over them, whatever of play's waits
    {
        g_seen_test.clear();
        VrMenu m;
        Fake h;
        double t = 9500;
        const auto run = [&](double s) { for (const double end = t + s; t < end; t += 1 / 72.0) m.show(h, t); };
        WAIT_ON(true);
        m.hint("hint_test_play", "play's", t);
        run(1);
        for (const char* k : {"hint_swipe_066", "hint_taps_066", "hint_pull_066", "hint_shoot_066"}) {  // (each asked while its prompt is up)
            m.hint(k, k, t, true);
            run(0.5);
            check(h.now == k, "a quick-time prompt inside a cutscene: how to do it is not told");
            m.moment_over(k);
            run(0.1);
            check(h.now.empty(), "... and stays after its prompt");
        }
        m.hint("hint_smoothing_refused_101", "refused", t);
        run(0.1);
        check(h.now == "refused", "the answer to an option waits behind play's hints");
        run(8);
        check(h.now.empty(), "one of play's came over the VR options");
        WAIT_ON(false);
        run(0.1);
        check(h.now == "play's", "what waited did not come after them");
        run(20);
        // one asked for in the very frame another's time is up: the breath too
        h.shown.clear();
        m.hint("hint_test_e1", "e1", t);
        run(1);
        double end = 0;
        while (m.hint_showing(t)) m.show(h, t), t += 1 / 72.0;
        end = t;
        m.hint("hint_test_e2", "e2", t);
        while (h.now != "e2" && t < end + 5) m.show(h, t), t += 1 / 72.0;
        check(h.now == "e2" && t - end > 1.4, "one asked for as another went came on its heels");
        while (!h.now.empty()) m.show(h, t), t += 1 / 72.0;
        run(0.3), end = t;  // (... and one asked for a moment later, the queue empty; the answer to an option too, in play)
        m.hint("hint_smoothing_refused_101", "again", t);
        g_seen_test.clear();
        m.hint("hint_test_e3", "e3", t), m.hint("hint_smoothing_refused_101", "again", t);
        while (h.now != "e3" && t < end + 5) m.show(h, t), t += 1 / 72.0;
        check(h.now == "e3" && t - end > 1.1, "one asked for just after another went came on its heels");
        run(20);
        check(h.now.empty() && h.shown == std::vector<std::string>{"e1", "e2", "e3", "again"}, "the answer to an option jumped play's queue in play");
        // the fight takes one with another waiting; one asked for in the frame the fight is over does not jump before them
        h.shown.clear();
        m.hint("hint_test_f1", "f1", t), m.hint("hint_test_f2", "f2", t);
        run(1), m.quiet(true), run(1), m.quiet(false);
        m.hint("hint_test_f3", "f3", t);
        run(30);
        check(h.shown == std::vector<std::string>{"f1", "f1", "f2", "f3"}, "one asked for as a fight ended jumped the queue");
        // over the pause six wait, the rest are not spent
        h.shown.clear();
        WAIT_ON(true);
        for (const char* k : {"g1", "g2", "g3", "g4", "g5", "g6", "g7"}) m.hint((std::string("hint_test_") + k).c_str(), k, t);
        run(1);
        WAIT_ON(false);
        run(60);
        check(h.shown.size() == 6 && !hint_seen("hint_test_g7"), "over the pause: not six kept, or the seventh spent");
    }
    // 1.0.1 (item 59 E): what a crash turned off for this one start is told (VrMenu::tell), Hints off too: not in a fight nor
    // over a card, a hint's time, again from the start when a note of the moment took its place, then never again
    {
        VrMenu m;
        Fake h;
        double t = 600;
        g_settings.hints = false;
        m.quiet(true);
        m.tell("Off this start");
        m.show(h, t);
        check(h.now.empty(), "a crash's note popped up in a fight");
        m.quiet(false);
        m.show(h, t + 1);
        check(h.now == "Off this start", "a crash's note does not show after the fight (Hints off)");
        m.quiet(true);
        m.show(h, t + 2);
        check(h.now.empty(), "a crash's note stays as a fight begins");
        m.quiet(false);
        m.show(h, t + 3);
        check(h.now == "Off this start", "a crash's note a fight took away does not come back");
        m.note("View recentred", 2.0, t + 4);
        m.show(h, t + 4);
        check(h.now == "View recentred", "an answer does not show over a crash's note");
        m.show(h, t + 6.1);
        m.show(h, t + 6.2);
        check(h.now == "Off this start", "a crash's note lost to a recentre");
        m.show(h, t + 20);
        m.note("View recentred", 2.0, t + 21);
        m.show(h, t + 21);
        m.show(h, t + 24);
        m.show(h, t + 25);
        check(h.now.empty(), "a crash's note shown again after its time was up");
        m.tell("");
        m.show(h, t + 30);
        check(h.now.empty(), "an empty note shown");
        g_settings.hints = true;
    }
    std::printf("vr_menu_test: %d failed\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
