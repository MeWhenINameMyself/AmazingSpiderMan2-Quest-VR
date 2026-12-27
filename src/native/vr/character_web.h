// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 87; the owner: "make sure the venom characters webs are black"): what colour his webs have. The character's own
// (assets/roster/characters.txt, the word `web`: Venom's black) while one is played; Spider-Man himself: his suit's, to the bit as
// before; or one of ten he picks himself (option web_tint; the names' order: Options.java WEB_TINT_NAMES).
// A web as dark as Venom's would be a flat dark thread, gone at night: it gets a wet shine along its strands (overlay.cpp kWebFs
// u_sheen). His suits' webs never get it (the Symbiote suit's stays as it is).
#pragma once

namespace tvr {

struct SilkLook {
    unsigned rgb = 0xffffff;
    float sheen = 0.0f;  // 0: none (the picture as before); 1: the shine of a black web
};

inline constexpr unsigned kWebTints[] = {0xffffff, 0x8fe8ff, 0x6aa0ff, 0x86f59a, 0xffec86, 0xffb060, 0xff4040, 0xff9ad2, 0xc08cff, 0x101014};
inline constexpr int kWebTintCount = static_cast<int>(sizeof kWebTints / sizeof kWebTints[0]);

// the eye's weight of a colour, 0..1
inline float silk_light(unsigned rgb) {
    return (0.299f * static_cast<float>((rgb >> 16) & 255) + 0.587f * static_cast<float>((rgb >> 8) & 255) +
            0.114f * static_cast<float>(rgb & 255)) / 255.0f;
}

// `suit_rgb` his suit's web (web_colour.h); `character` one of the table is played or worn (not Spider-Man himself), `his_web` its
// colour; `pick` option web_tint: 0 automatic, 1..10 kWebTints
inline SilkLook silk_look(unsigned suit_rgb, bool character, unsigned his_web, int pick) {
    SilkLook s;
    if (pick >= 1 && pick <= kWebTintCount) s.rgb = kWebTints[pick - 1];
    else if (character) s.rgb = his_web & 0xffffffu;
    else return {suit_rgb, 0.0f};
    const float light = silk_light(s.rgb);  // full below 0.14, none from 0.30 on
    s.sheen = light <= 0.14f ? 1.0f : light >= 0.30f ? 0.0f : (0.30f - light) / 0.16f;
    return s;
}

}  // namespace tvr
