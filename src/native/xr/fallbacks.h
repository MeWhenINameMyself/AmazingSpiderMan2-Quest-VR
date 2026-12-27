// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 25: a Quest 2, 3S or Pro, or any headset that lacks something the port uses): what runs instead,
// in the log's words, so an option that is On never goes quiet where the headset or its graphics chip cannot do it (the
// owner, session 68: "On means it runs"). Pure: tests/fallbacks_test.cpp plays model headsets that lack each.
//  - the refresh rate (XR_FB_display_refresh_rate): the option's rate where the headset offers it; else the most it offers
//    below it (a Quest Pro offers 72 and 90 Hz: 80 is 72 there, 120 is 90); below all it has, the lowest; a runtime with no
//    rates at all keeps its own (xr_openxr.cpp set_refresh);
//  - the scene's anti-aliasing where the game made none (the Game page's Anti-aliasing Off, or the game's own lighter
//    graphics profile, which RedMemories' runtime gives an older graphics chip): Anti-aliasing on the chip then has nothing
//    to work on, and the picture's line says so (tasm2vr.cpp log_picture_now);
//  - foveation where the graphics chip offers none (no GL_QCOM_framebuffer_foveated or GL_QCOM_texture_foveated): every dot
//    drawn whole, said in the picture's line.
#pragma once

#include <cstdio>
#include <string>
#include <vector>

namespace quest {

struct RefreshPick {
    float chosen = 0;    // 0: none asked (no rate wanted, or none offered)
    bool exact = false;  // the option's own rate
};

inline RefreshPick pick_refresh(float wanted, const std::vector<float>& offered) {
    RefreshPick p;
    float below = 0, lowest = 0;
    for (const float rate : offered) {
        if (!(rate > 1.0f)) continue;
        if (rate <= wanted + 0.5f && rate > below) below = rate;
        if (lowest <= 0.0f || rate < lowest) lowest = rate;
    }
    if (!(wanted > 0.0f) || lowest <= 0.0f) return p;
    p.chosen = below > 0.0f ? below : lowest;
    p.exact = p.chosen > wanted - 0.5f && p.chosen < wanted + 0.5f;
    return p;
}

// The log's line for what pick_refresh chose ("[openxr] refresh rate 90 Hz" where the option's own rate is offered).
inline std::string refresh_words(float wanted, const std::vector<float>& offered, const RefreshPick& p) {
    char line[240];
    if (p.chosen <= 0.0f) {
        std::snprintf(line, sizeof line, "[openxr] 1.0.1 refresh rate: the headset offers none to choose from: its own rate "
                      "(the option's %d Hz not asked)", static_cast<int>(wanted + 0.5f));
        return line;
    }
    if (p.exact) {
        std::snprintf(line, sizeof line, "[openxr] refresh rate %d Hz", static_cast<int>(p.chosen + 0.5f));
        return line;
    }
    std::string rates;
    for (const float rate : offered) rates += (rates.empty() ? "" : " ") + std::to_string(static_cast<int>(rate + 0.5f));
    std::snprintf(line, sizeof line, "[openxr] 1.0.1 refresh rate: %d Hz (the option) is not offered by this headset (it "
                  "offers %s Hz): %d Hz, %s", static_cast<int>(wanted + 0.5f), rates.c_str(),
                  static_cast<int>(p.chosen + 0.5f), p.chosen < wanted ? "the nearest below it" : "the lowest it has");
    return line;
}

// A runtime without XR_FB_display_refresh_rate: the headset's own rate.
inline std::string refresh_missing_words(float wanted) {
    char line[200];
    std::snprintf(line, sizeof line, "[openxr] 1.0.1 refresh rate: the runtime has no XR_FB_display_refresh_rate: the "
                  "headset's own rate (the option's %d Hz not asked)", static_cast<int>(wanted + 0.5f));
    return line;
}

// The picture's line where the game's scene has no multisampled anti-aliasing: `seen` 3D frames drawn already,
// `chip_option` Performance > Anti-aliasing on the chip, `fov_offered` the chip's foveation (-1 not asked yet, 0 none, 1).
inline std::string aa_none_words(bool seen, bool chip_option, int fov_offered) {
    if (!seen) return "not made yet (the game's first surfaces)";
    std::string s = "NONE: the game draws its 3D scene without its 4x anti-aliasing (the Game page's Anti-aliasing (4x MSAA) "
                    "Off, or the game's own lighter graphics profile for this graphics chip: the runtime's \"profilo "
                    "preferito\" line names it); the scene a texture, ";
    s += fov_offered == 0 ? "not foveated (the chip offers no foveation)" : "foveated";
    s += chip_option ? "; Anti-aliasing on the chip: On, nothing to work on here"
                     : "; Anti-aliasing on the chip: off (Performance > Anti-aliasing on the chip)";
    return s;
}

// The picture's line's foveation: the level now and the option (as up to 1.0.0), and where the chip offers none, that.
inline std::string foveation_words(int now, int option, bool dynamic, int fov_offered) {
    char line[260];
    std::snprintf(line, sizeof line, "foveation %d now (option %d%s)%s", now, option, dynamic ? " dynamic" : "",
                  fov_offered == 0 ? "; NOT OFFERED by this graphics chip (no GL_QCOM_framebuffer_foveated or "
                                     "GL_QCOM_texture_foveated): every dot drawn whole" : "");
    return line;
}

}  // namespace quest
