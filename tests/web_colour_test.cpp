// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s: the first webs white, then the suit's colour): vr/web_colour.h. A first
// run with no file: white until the game tells the suit's web, then its colour, kept. The next run: that colour from its
// very first frame (the first web never white), the game's own as soon as told (another suit: the new one, kept); Revived's
// "web color matches the suit" off (silk.bdae, white) kept too; a file that cannot be read: white as before.
// Run by tools/test_web_colour.py <a scratch folder>.
#include "vr/web_colour.h"

#include <cstdio>
#include <string>

using namespace tvr;

namespace {
int g_bad = 0;
void check(bool ok, const char* what, unsigned v = 0) {
    if (ok) return;
    g_bad++;
    std::printf("FAIL: %s (#%06x)\n", what, v);
}
constexpr unsigned kWhite = 0xffffff, kSymbiote = 0x161640, kIron = 0xffd79d;
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: web_colour_test <scratch folder>\n");
        return 2;
    }
    const std::string folder = argv[1];
    std::remove((folder + "/vr_web_colour.txt").c_str());
    WebColourHold::Event ev;
    {  // the first run ever (a fresh install): white until told, as 0.6.10
        WebColourHold h;
        check(h.step(false, kWhite, folder, &ev) == kWhite && ev == WebColourHold::Event::kNone, "fresh: not white before told");
        check(h.step(false, kWhite, folder, &ev) == kWhite, "fresh: not white before told (2)");
        check(h.step(true, kSymbiote, folder, &ev) == kSymbiote && ev == WebColourHold::Event::kWritten, "fresh: told, not drawn/kept");
        check(h.step(true, kSymbiote, folder, &ev) == kSymbiote && ev == WebColourHold::Event::kNone, "fresh: written twice");
        unsigned v = 0;
        check(read_web_colour(folder + "/vr_web_colour.txt", v) && v == kSymbiote, "fresh: the file", v);
    }
    {  // the next run, the same suit: its colour from the first frame, never white
        WebColourHold h;
        const unsigned first = h.step(false, kWhite, folder, &ev);
        check(first == kSymbiote && ev == WebColourHold::Event::kHeld, "next run: the first frame's web not the suit's", first);
        for (int f = 0; f < 30; f++) check(h.step(false, kWhite, folder, &ev) == kSymbiote && ev == WebColourHold::Event::kNone,
                                           "next run: white before the game tells it");
        check(h.step(true, kSymbiote, folder, &ev) == kSymbiote && ev == WebColourHold::Event::kNone, "next run: told the same");
    }
    {  // another suit: the last run's until told, then the new one at once, kept
        WebColourHold h;
        check(h.step(false, kWhite, folder, &ev) == kSymbiote, "suit changed: the held one");
        check(h.step(true, kIron, folder, &ev) == kIron && ev == WebColourHold::Event::kWritten, "suit changed: not the new at once");
        unsigned v = 0;
        check(read_web_colour(folder + "/vr_web_colour.txt", v) && v == kIron, "suit changed: the file", v);
    }
    {  // Revived's "web color matches the suit" off: silk.bdae, white, told and kept
        WebColourHold h;
        check(h.step(true, kWhite, folder, &ev) == kWhite && ev == WebColourHold::Event::kWritten, "suit webs off: white not kept");
        WebColourHold n;
        check(n.step(false, kWhite, folder, &ev) == kWhite, "suit webs off: the next run not white");
    }
    {  // no folder to write to: white before told (as 0.6.10), the game's colour once told, said
        WebColourHold h;
        const std::string none = folder + "/no/such/folder";
        check(h.step(false, kWhite, none, &ev) == kWhite && ev == WebColourHold::Event::kNone, "no file: not white");
        check(h.step(true, kSymbiote, none, &ev) == kSymbiote && ev == WebColourHold::Event::kWriteFailed, "no folder: not told");
    }
    {  // a broken file: white
        FILE* f = std::fopen((folder + "/vr_web_colour.txt").c_str(), "w");
        if (f != nullptr) {
            std::fputs("zz\n", f);
            std::fclose(f);
        }
        WebColourHold h;
        check(h.step(false, kWhite, folder, &ev) == kWhite, "broken file: not white");
    }
    std::remove((folder + "/vr_web_colour.txt").c_str());
    std::printf("web_colour_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
