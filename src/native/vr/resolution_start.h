// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.7 (the review of the live Resolution, its P3): the Resolution chosen in the headset's VR menu is made at once between
// two frames (tasm2vr.cpp apply_resolution, under the crash phase crash::kPhaseResolution). If the game crashes there, the
// next run refuses live changes (crash::last_crash_in), and it must not START at the Resolution that was being made either
// (200%, say: the size itself may be what crashed). So a live change first keeps the Resolution in force before it (a
// small file of the port's in the data folder, beside vr_eye_guard.txt and vr_eyes.txt), before any of its risky work,
// and forgets it once the change is made and the first frame after it is counted. The start after a crash in that phase
// uses the kept one (100% if it is missing or bad), once: vr_settings.txt is not written (the player's choice stays, the
// launcher shows it) and the start after that one uses the choice again. The crash record is kept until the next crash
// (core/crash.cpp), so the file says "used" once a start has fallen back for it. Pure but for the small file's read and
// write: tests/resolution_test.cpp.
#pragma once

#include <cstdio>
#include <cstring>
#include <string>

namespace tvr::vr {

inline constexpr int kResolutionLeast = 50, kResolutionMost = 200;  // (settings.cpp reads the option within these)
inline constexpr int kResolutionSafe = 100;  // the eyes' pictures the size the headset asks for (0.6.6's)

// The file's one line: "<version> changing <before> <asked>" while a live change is made (written before its risky work),
// "<version> used <before> <asked>" once a start fell back for the crash in it.
struct ResolutionNote {
    bool ok = false;  // read whole, this version's, both values within the option's range
    bool used = false;
    int before = 0, asked = 0;
};
inline std::string resolution_note_text(const char* version, bool used, int before, int asked) {
    char line[96];
    std::snprintf(line, sizeof line, "%s %s %d %d\n", version, used ? "used" : "changing", before, asked);
    return line;
}
inline ResolutionNote resolution_note_parse(const char* text, const char* version) {
    ResolutionNote n;
    char ver[32] = {}, state[16] = {};
    int before = 0, asked = 0;
    if (text == nullptr || version == nullptr || std::sscanf(text, "%31s %15s %d %d", ver, state, &before, &asked) != 4) {
        return n;
    }
    n.used = std::strcmp(state, "used") == 0;
    n.before = before;
    n.asked = asked;
    n.ok = std::strcmp(ver, version) == 0 && (n.used || std::strcmp(state, "changing") == 0) &&
           before >= kResolutionLeast && before <= kResolutionMost && asked >= kResolutionLeast && asked <= kResolutionMost;
    return n;
}

enum class ResolutionWhy {
    kChosen,      // as chosen: no crash in a live change (or one a start has fallen back for already)
    kBefore,      // the one in force before the live change the last run crashed in
    kSafe,        // 100%: the last run crashed in a live change and the one before it is not known
    kChosenAnew,  // as chosen: another one chosen since that crash (the launcher), not the one being made then
};
struct ResolutionStart {
    int percent = kResolutionSafe;  // this run starts at it
    ResolutionWhy why = ResolutionWhy::kChosen;
    bool note_used = false;  // the file written "used" (the start after this one goes as chosen)
    bool forget = false;     // a file left by a run that did not crash in a change: removed
    int before = 0, asked = 0;  // the crashed change's, when known (for the log)
};
// `chosen`: the Resolution in vr_settings.txt; `crashed`: the last run crashed in crash::kPhaseResolution; `text`: the
// kept file's text (nullptr: there is none); `version`: this build's.
inline ResolutionStart resolution_at_start(int chosen, bool crashed, const char* text, const char* version) {
    ResolutionStart s;
    s.percent = chosen;
    if (!crashed) {
        s.forget = text != nullptr;
        return s;
    }
    const ResolutionNote n = resolution_note_parse(text, version);
    if (n.ok && n.used) return s;
    s.note_used = true;
    if (!n.ok) {
        s.percent = kResolutionSafe;
        s.why = ResolutionWhy::kSafe;
        return s;
    }
    s.before = n.before;
    s.asked = n.asked;
    if (chosen != n.asked) {
        s.why = ResolutionWhy::kChosenAnew;
    } else {
        s.percent = n.before;
        s.why = ResolutionWhy::kBefore;
    }
    return s;
}

// The small file itself (the data folder's).
inline std::string resolution_note_path(const std::string& folder) { return folder + "/vr_resolution_before.txt"; }
// False: there is none (`text` empty).
inline bool resolution_note_read(const std::string& path, std::string& text) {
    text.clear();
    FILE* f = std::fopen(path.c_str(), "r");
    if (f == nullptr) return false;
    char line[128] = {};
    const size_t n = std::fread(line, 1, sizeof line - 1, f);
    std::fclose(f);
    text.assign(line, n);
    return true;
}
// False: not written (and the file removed: never an older line read as this one).
inline bool resolution_note_write(const std::string& path, const std::string& text) {
    FILE* f = std::fopen(path.c_str(), "w");
    bool ok = f != nullptr && std::fputs(text.c_str(), f) >= 0;
    if (f != nullptr && std::fclose(f) != 0) ok = false;
    if (!ok) std::remove(path.c_str());
    return ok;
}
inline void resolution_note_forget(const std::string& path) { std::remove(path.c_str()); }

}  // namespace tvr::vr
