// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s: the first webs white, then the suit's colour): vr/web_colour.h. A first
// run with no file: white until the game tells the suit's web, then its colour, kept. The next run: that colour from its
// very first frame (the first web never white), the game's own as soon as told (another suit: the new one, kept); Revived's
// "web color matches the suit" off (silk.bdae, white) kept too; a file that cannot be read: white as before.
// Run by tools/test_web_colour.py <a scratch folder>.
#include "vr/web_colour.h"

#include <cstdio>
#include <map>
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
    {  // 1.0.0 (session 75b): the suit worn read ahead (Revived's words: owner, records, id = a ^ b, record +0x2c, name +0x28)
        std::map<std::uint32_t, std::uint32_t> mem;
        std::map<std::uint32_t, std::string> strs;
        const std::uint32_t owner = 0x30000000, recs = 0x30100000;
        auto rd = [&](std::uint32_t a) { auto it = mem.find(a); return it == mem.end() ? 0u : it->second; };
        auto str = [&](std::uint32_t a) -> const char* { auto it = strs.find(a); return it == strs.end() ? nullptr : it->second.c_str(); };
        const char* names[8] = {"", "_iron", "_bagman", "_symbiote", "_future", "_modenscarlet", "_x", "_milesmorales"};
        auto wear = [&](std::uint32_t id) { mem[owner + 0x2a04] = 0x5a5a1234u; mem[owner + 0x2a08] = 0x5a5a1234u ^ id; };
        check(!worn_suit_web(rd, str, true).ok, "worn: no owner yet, not ok");
        mem[kSuitOwner] = owner;
        check(!worn_suit_web(rd, str, true).ok, "worn: no records yet, not ok");
        mem[owner + 0x29f4] = recs;
        for (std::uint32_t i = 0; i < 8; i++) {
            mem[recs + i * 0x3c + 0x2c] = 100 + i;
            mem[recs + i * 0x3c + 0x28] = 0x30200000 + i * 0x40;
            strs[0x30200000 + i * 0x40] = names[i];
        }
        wear(103);
        WornSuitWeb w = worn_suit_web(rd, str, true);
        check(w.ok && w.id == 103 && w.rgb == kSymbiote, "worn: symbiote not read", w.rgb);
        check(worn_suit_web(rd, str, false).rgb == kWhite, "worn: suit webs off not white");
        wear(101);
        check(worn_suit_web(rd, str, true).rgb == kIron, "worn: iron not read");
        wear(105);
        check(worn_suit_web(rd, str, true).rgb == 0xff0000, "worn: scarlet not read");
        wear(107);
        check(worn_suit_web(rd, str, true).rgb == 0xfff8a5, "worn: miles not read");
        wear(106);
        check(worn_suit_web(rd, str, true).ok && worn_suit_web(rd, str, true).rgb == kWhite, "worn: an unknown name not white");
        wear(100);
        check(worn_suit_web(rd, str, true).rgb == kWhite, "worn: the classic suit not white");
        wear(999);
        check(worn_suit_web(rd, str, true).rgb == kWhite, "worn: no record not white");
        wear(0);
        check(worn_suit_web(rd, str, true).rgb == kWhite, "worn: no suit (a == b) not white");
        // a fresh install (no file): the first web already the worn suit's, never white
        std::remove((folder + "/vr_web_colour.txt").c_str());
        wear(103);
        WornSuitWeb ws = worn_suit_web(rd, str, true);
        WebColourHold h;
        check(h.step(false, kWhite, folder, &ev, &ws) == kSymbiote && h.worn_new, "fresh + worn: the first web not the suit's");
        check(h.step(false, kWhite, folder, &ev, &ws) == kSymbiote && !h.worn_new, "fresh + worn: said twice");
        check(h.step(true, kSymbiote, folder, &ev, &ws) == kSymbiote && ev == WebColourHold::Event::kWritten, "fresh + worn: told, not kept");
        // a suit change in the run: the new suit's web at once, before the game tells it again
        wear(101);
        WornSuitWeb wi = worn_suit_web(rd, str, true);
        check(h.step(true, kSymbiote, folder, &ev, &wi) == kIron && h.worn_new, "suit change: the old suit's web drawn");
        check(h.step(true, kIron, folder, &ev, &wi) == kIron && ev == WebColourHold::Event::kWritten, "suit change: told iron, not kept");
        // the game's own wins once told for the suit worn (even if the read-ahead differed)
        WornSuitWeb odd = wi;
        odd.rgb = 0x123456;
        check(h.step(true, kIron, folder, &ev, &odd) == kIron, "told for this suit: the read-ahead won over the game's");
        // the next run after a suit change, before the game tells: the worn suit's, not the file's
        wear(107);
        WornSuitWeb wm = worn_suit_web(rd, str, true);
        WebColourHold n;
        check(n.step(false, kWhite, folder, &ev, &wm) == 0xfff8a5, "next run: the file's colour over the suit worn");
        // the suits not set up: the held colour as before
        WornSuitWeb none;
        WebColourHold q;
        check(q.step(false, kWhite, folder, &ev, &none) == kIron && ev == WebColourHold::Event::kHeld, "not set up: not the held");
    }
    std::remove((folder + "/vr_web_colour.txt").c_str());
    std::printf("web_colour_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
