// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 49, 25): which Quest this is (Android's ro.product.device / ro.product.model) and what
// RedMemories' runtime does with its graphics chip as the game starts (on_read_preferred_profile, decomp notes session 13
// stepcost/h1.txt): an Adreno below 730 (Quest 2 "hollywood", Quest Pro "seacliff": Adreno 650) gets the game's
// preferred profile -1: RTA_ScaleRatio 0.75 (the 3D scene drawn at 75%), its scene 4x MSAA off (set_scene_msaa(false)),
// no scene render target + post-processing; Quest 3 "eureka" and 3S "panther" (Adreno 740) get +1. A number in the
// game's _userpreferedprofile.dat comes first (the launcher writes "1" there on a Quest 2 or Pro with the option
// game_profile Sharp: vr/GameProfile.java; Options.java lighterByRuntime is this same rule).
#pragma once

#include <cctype>
#include <cstring>
#include <string>

namespace tvr {

inline std::string lower_trim(const char* s) {
    std::string out;
    if (s == nullptr) return out;
    for (const char* p = s; *p != 0; p++) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    std::size_t a = 0;
    while (a < out.size() && std::isspace(static_cast<unsigned char>(out[a]))) a++;
    return out.substr(a);
}

// The headset's name for the log ("Quest 2", "Quest Pro", "Quest 3", "Quest 3S", "Quest" (the first), or "unknown").
inline const char* headset_name(const char* device, const char* model) {
    const std::string d = lower_trim(device), m = lower_trim(model);
    if (d == "hollywood" || m == "quest 2" || m == "oculus quest 2" || m == "meta quest 2") return "Quest 2";
    if (d == "seacliff" || m == "quest pro" || m == "meta quest pro") return "Quest Pro";
    if (d == "panther" || m == "quest 3s" || m == "meta quest 3s") return "Quest 3S";
    if (d == "eureka" || m == "quest 3" || m == "meta quest 3") return "Quest 3";
    if (d == "monterey" || m == "quest" || m == "oculus quest") return "Quest";
    return "unknown";
}

// The runtime gives this headset the game's lighter profile (above), unless the file says otherwise.
inline bool lighter_by_runtime(const char* device, const char* model) {
    const char* n = headset_name(device, model);
    return std::strcmp(n, "Quest 2") == 0 || std::strcmp(n, "Quest Pro") == 0;
}

// What the game runs as it starts, for the log. file_number: what _userpreferedprofile.dat holds as the game starts (read
// back by the port: 0 = no file), which the runtime reads before the graphics chip.
inline const char* game_profile_said(const char* device, const char* model, int file_number) {
    if (file_number > 0) {
        return "Sharp, the Quest 3's (_userpreferedprofile.dat = 1: the scene full size, its 4x anti-aliasing; the "
               "runtime's line says \"scelto\")";
    }
    if (file_number < 0) return "the lighter one (_userpreferedprofile.dat below 0: the scene at 75%, no 4x anti-aliasing)";
    if (!lighter_by_runtime(device, model)) {
        return "the runtime's own for this chip (nothing written; on a Quest 3 or 3S the sharp one: the scene full size, "
               "its 4x anti-aliasing)";
    }
    return "Lighter, the runtime's own for this chip (the scene drawn at 75%, NO 4x anti-aliasing: Anti-aliasing and "
           "Anti-aliasing on the chip have nothing to work on; Game > Graphics profile: Auto or Sharp for a clear picture)";
}

}  // namespace tvr
