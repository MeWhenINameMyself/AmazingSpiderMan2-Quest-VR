// SPDX-License-Identifier: GPL-3.0-or-later
// Session 62 (item T): the port's pop-up hints and the game's own tutorial cards. Built with vr/vr_menu.cpp by
// tools/test_hints.py: no hint pops up (or is spent) while one of the game's cards is up, one showing goes and comes back
// after it, the hints the game's cards teach never pop up, the fight's quiet as before; pad_asks.h game_card_up.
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
bool first_time(const char* key) { return g_seen_test.insert(key).second; }
void logf(int, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::printf("\n");
}
}  // namespace tvr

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
    std::printf("vr_menu_test: %d failed\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
