// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 88): vr/play_log.h: what the log says of play.
#include <cstdio>
#include <thread>

#include "vr/play_log.h"
using namespace tvr::playlog;
static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s\n", what);
}
int main() {
    Cap c{3};
    int n = 0;
    for (int i = 0; i < 600; i++) n += c.take(i * 0.2) ? 1 : 0;  // two minutes
    check(n == 6 && c.gone() == 594 && c.gone() == 0, "three a minute, the rest counted");
    Feels f;
    check(f.words().empty(), "no buzz, no words");
    f.given(1, 1, 0.5f), f.given(1, 1, 0.7f), f.given(0, 0, 1.0f), f.refused(2), f.given(5, 9, 1);
    const std::string w = f.words();
    check(w == "left: combat 1 (1.00); right: swing 2 (0.70); kept off by an option: touch 1", w.c_str());
    check(f.words().empty() && f.now[1] == 0.7f, "... started over, the recorder's value kept");
    f.given(1, 3, 0.2f);
    check(f.words() == "right: menu 1 (0.20)", "the right hand alone");

    Sounds s;
    s.asked("ev_a", true), s.begun("ev_a", 10.0, 10.010, true);
    s.asked("ev_a", true), s.begun("ev_a", 10.05, 10.06, true);  // the same within 0.12 s
    s.asked("ev_b", false);
    s.asked("ev_c", true), s.begun("ev_c", 11.0, 11.2, false);
    Sounds::Told t[8];
    const int k = s.take(t, 8);
    check(k == 2 && std::strcmp(t[0].name, "ev_a") == 0 && t[0].since_same < 0.12 && std::strcmp(t[1].name, "ev_c") == 0 && !t[1].ok && s.take(t, 8) == 0,
          "a double and a refused one have a line of their own, a good one none");
    const std::string sw = s.words();
    check(sw == "ev_a asked 2, begun 2 (10 ms at most after); ev_b asked 1, begun 0 (0 ms at most after), no room 1; ev_c asked 1, begun 0 (0 ms at most after), the game refused 1",
          sw.c_str());
    check(s.words().empty(), "... started over");

    Heard h;
    for (int i = 0; i < 5; i++) h.add("ev_step", i, false);
    h.add("ev_mc_web_shot", 7, false), h.add("ev_mc_web_shot", 8, true), h.add("", 1, false), h.add(nullptr, 1, false), h.add("bad name", 1, false);
    Heard::Web web[4];
    check(h.webs(web, 4) == 1 && web[0].at == 7 && h.webs(web, 4) == 0, "the game's web sound with its time, the port's own not");
    check(h.words() == "ev_step 5, ev_mc_web_shot 1", "the names, the most heard first");
    char name[32];
    for (int i = 0; i < 1000; i++) std::snprintf(name, sizeof name, "ev_%d", i), h.add(name, i, false);
    check(h.words(200).size() < 240, "a thousand names: room for them, and the line stays short");
    std::thread a([&] { for (int i = 0; i < 20000; i++) h.add("ev_x", i, false), s.asked("ev_a", true); });
    for (int i = 0; i < 200; i++) h.words(), s.words();
    a.join();

    Try p;
    n = 0;
    double now = 0;
    const auto run = [&](int frames, bool on, bool done, float share) {
        for (int i = 0; i < frames; i++, now += 1 / 72.0) n += p.step(now, on, done && i == frames - 1, share, share * 2, 3, 7) ? 1 : 0;
    };
    run(10, true, false, 0.8f), run(30, false, false, 0);
    check(n == 1 && p.best == 0.8f && p.a == 1.6f && p.why == 7, "a try that became nothing is told once, at its best");
    run(10, true, true, 0.9f), run(30, false, false, 0);
    check(n == 1, "one that became the thing is not");
    run(5, true, false, 0.7f), run(4, false, false, 0), run(5, true, false, 0.9f), run(30, false, false, 0);
    check(n == 2 && p.best == 0.9f, "a short gap is the same try");

    Swing sg;
    int over = 0;
    for (int i = 0; i <= 72; i++) over += sg.step(i < 72, i / 72.0, 10.0f + static_cast<float>(i) * 0.1f, i < 36 ? 50.0f - static_cast<float>(i) : 14.0f + static_cast<float>(i - 36) * 1.5f, 20.0f, 2) ? 1 : 0;
    check(over == 1 && sg.in == 10.0f && std::fabs(sg.fastest - 17.1f) < 1e-3f && sg.start == 50 && sg.low == 14 && sg.hands == 2 && !sg.step(false, 2, 1, 1, 1, 1),
          "one swing: its speeds, its lowest, its hand");
    std::printf("play_log_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
