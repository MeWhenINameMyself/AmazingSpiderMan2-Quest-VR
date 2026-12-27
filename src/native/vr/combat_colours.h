// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 83; the owner: "we already have combat arrows and circles ... with their own colors, but lets adapt
// those so when youre playing as say, venom, they are black, for gwen, pink or something, and miles black and red ... options in
// the vr menu to turn off auto switching ... and just choose them for yourself"): the colours of the fight's arrows and strike
// circles (combat_marks.h). Each has a LINE and the RIM that glows round it: a black line has a pale rim, so it is seen on a
// dark street and on a white wall alike. The Spider-Sense's danger lines keep their red-orange for everybody: a warning reads
// the same whoever is played. Spider-Man's (kClassic) are 1.0.1's own, to the bit. Pure (tests/fight_colours_test.cpp).
#include "vr/combat_marks.h"

namespace tvr::fight_colours {

struct Colours {
    unsigned arrow, arrow_line;    // the next blow's arrow, the straight ring, the slam: rim, line
    unsigned circle, circle_line;  // the strike circle: rim, line
    bool operator==(const Colours&) const = default;
};
inline constexpr Colours kClassic{kMarkCyan, 0xffffff, kMarkRed, 0xffffff};

// The characters' (the characters' table names one by its key, or gives four colours of its own)
struct Named {
    const char* key;
    Colours c;
};
inline constexpr Named kNamed[] = {
    {"spider", kClassic},
    {"venom", {0xeef2ff, 0x08080a, 0xff3b30, 0x08080a}},       // black in white; the weak spot black in his tongue's red
    {"gwen", {0xff2a8c, 0xffffff, 0x35e0d8, 0xffffff}},        // pink; her shoes' teal
    {"miles", {0xff2030, 0x08080a, 0xffd0d0, 0xe01020}},       // black in red; red in pale red
    {"symbiote", {0xc8d0dc, 0x08080a, 0xffffff, 0x3a3f4a}},    // black in silver; steel in white
    {"gold", {0xffc23a, 0x08080a, 0xfff0b0, 0xe09a10}},        // Black and Gold
    {"2099", {0x2f6bff, 0xffffff, 0xff1744, 0xffffff}},        // his blue and his neon red
    {"sixarms", {0x9a3cff, 0xffffff, 0xff3b6b, 0xffffff}},
    {"goblin", {0x5dff3a, 0xffffff, 0x9336ff, 0xffffff}},      // green and purple
    {"police", {0x3a7bff, 0xffffff, 0xff3030, 0xffffff}},
};
inline const Colours* named(const char* key) {
    for (const Named& n : kNamed) {
        const char *a = n.key, *b = key;
        while (b != nullptr && *a != 0 && *a == *b) a++, b++;
        if (b != nullptr && *a == 0 && *b == 0) return &n.c;
    }
    return nullptr;
}

// His own choice, one of these for each (Options.java COLOUR_NAMES, the same order): rim, line
struct Pick {
    unsigned rim, line;
};
inline constexpr Pick kPicks[] = {
    {0x14223c, 0xffffff},  // 0 white (a dark rim: seen before a white sky)
    {kMarkCyan, 0xffffff}, // 1 cyan (the arrows' own)
    {0x2f6bff, 0xffffff},  // 2 blue
    {0x43e04a, 0xffffff},  // 3 green
    {0xffd21f, 0xffffff},  // 4 yellow
    {0xff8a1f, 0xffffff},  // 5 orange
    {kMarkRed, 0xffffff},  // 6 red (the circles' own)
    {0xff2a8c, 0xffffff},  // 7 pink
    {0x9336ff, 0xffffff},  // 8 purple
    {0xeef2ff, 0x08080a},  // 9 black
};
inline constexpr int kPickCount = sizeof(kPicks) / sizeof(kPicks[0]);
inline constexpr unsigned kSymbioteWeb = 0x161640;  // (web_colour.h silk_symbiote: the suit worn is the Symbiote's)

// `follow` (option fight_colours): the character's, or with none his suit's (the Symbiote's own, else Spider-Man's); off: the
// two he chose
inline Colours choose(bool follow, const Colours* character, bool suit_known, unsigned suit_web, int arrow, int circle) {
    if (follow) {
        if (character != nullptr) return *character;
        if (suit_known && suit_web == kSymbioteWeb) return *named("symbiote");
        return kClassic;
    }
    const Pick& a = kPicks[arrow >= 0 && arrow < kPickCount ? arrow : 1];
    const Pick& c = kPicks[circle >= 0 && circle < kPickCount ? circle : 6];
    return {a.rim, a.line, c.rim, c.line};
}

inline void paint(CombatMark* m, int n, const Colours& c) {
    for (int i = 0; i < n; i++) {
        if ((m[i].kind == kMarkCue && m[i].rank != kRankOpen) || m[i].kind == kMarkNone || m[i].own) continue;  // (the danger stays the danger's)
        const bool circle = m[i].kind == kMarkCircle;
        m[i].rgb = circle ? c.circle : c.arrow;
        m[i].line = circle ? c.circle_line : c.arrow_line;
        if (m[i].kind >= kMarkA && m[i].kind <= kMarkY) m[i].line = 0xffffff;  // (item 99: a button's letter, on its dark disc)
    }
}

}  // namespace tvr::fight_colours
