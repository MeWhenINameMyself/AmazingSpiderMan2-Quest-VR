// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.11 (v68; the owner's 0.6.10 video 21 at 99.6 s: the first webs WHITE for a frame or two, then the suit's dark colour):
// the suit's web colour is told only as the game loads its first silk*.bdae (game/guest.cpp observe_model; his log 21: the
// web left at 98.283, the colour at 98.371). Until the game tells it this run, the colour told in the last run (kept in a
// small file in the app's files folder, written whenever the game tells another) is drawn; with no file, white (silk.bdae's,
// as before). The game's own colour always wins as soon as it is told.
// 1.0.0 (session 75b): that still left the old colour (white on a fresh install) for ~0.1 s at the first web of a run and after
// a suit change. Revived picks the suit's silk model from plain guest memory (worn_suit_web below), so the port reads the same
// words every frame: the worn suit's web from the very first frame; the game's own colour still wins once it has told it for
// the suit worn.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tvr {

// Each suit's web: main.obb meshes.pak silk*.bdae material RGB, 43672 bytes before EOF (game/guest.cpp's table, as Revived's
// models draw them; a6915 is dark blue-black rather than white: Symbiote's ETC1 base tint; Scarlet its pure red material).
struct SuitWeb {
    const char* model;
    unsigned rgb;
};
inline constexpr SuitWeb kSuitWebs[] = {
    {"silk.bdae", 0xffffff}, {"silk_bagman.bdae", 0x74d0ff},
    {"silk_bigtime.bdae", 0xeeffac}, {"silk_endofearth.bdae", 0x762f2f},
    {"silk_future.bdae", 0xffffff}, {"silk_iron.bdae", 0xffd79d},
    {"silk_milesmorales.bdae", 0xfff8a5}, {"silk_modenscarlet.bdae", 0xff0000},
    {"silk_symbiote.bdae", 0x161640}
};

// Revived v1.10 webs::on_model_load (re/host.dis bf960), as the game loads "silk.bdae": unless debug.asm2.suitwebs is "0",
// owner = [0x234fa90] (the game's file 0x134fa90 + its 16 MB load bias), records = [owner + 0x29f4] (its high half nonzero),
// id = [owner + 0x2a04] ^ [owner + 0x2a08] (equal: no suit); the game's 0x151e794 (file 0x51e794) gives the one of the records,
// 0x3c apart, whose +0x2c is id; its +0x28 the suit's name; one of these 8 names = "silk" + name + ".bdae", else silk.bdae.
// Read with no call into the game. `ok` false: the suits are not set up yet (the colour then as told / held).
struct WornSuitWeb {
    bool ok = false;
    std::uint32_t id = 0;
    unsigned rgb = 0xffffff;
    const char* model = "silk.bdae";
};
inline constexpr std::uint32_t kSuitOwner = 0x234fa90;
inline constexpr const char* kSuitWebNames[] = {"_symbiote", "_iron", "_milesmorales", "_modenscarlet", "_future",
                                                "_endofearth", "_bigtime", "_bagman"};

// `rd(address)` a guest word (0 when not mapped), `str(address)` the guest's chars there (null when not mapped). The records end at
// [owner + 0x29f8]: eight, with Revived 1.12's two suits ten (item 106).
template <typename ReadU32, typename ReadStr>
inline WornSuitWeb worn_suit_web(ReadU32 rd, ReadStr str, bool suit_webs_on) {
    WornSuitWeb w;
    const std::uint32_t owner = rd(kSuitOwner);
    if (owner < 0x10000u || owner > 0xffffd000u) return w;
    const std::uint32_t records = rd(owner + 0x29f4);
    if (records < 0x10000u || records > 0xfffffe00u) return w;
    w.ok = true;
    const std::uint32_t a = rd(owner + 0x2a04), b = rd(owner + 0x2a08);
    if (!suit_webs_on || a == b) return w;
    w.id = a ^ b;
    const std::uint32_t end = rd(owner + 0x29f8), n = end > records && (end - records) % 0x3c == 0 ? (end - records) / 0x3c : 8;
    for (std::uint32_t i = 0; i < n && i < 64; i++) {
        const std::uint32_t r = records + i * 0x3c;
        if (rd(r + 0x2c) != w.id) continue;
        const std::uint32_t at = rd(r + 0x28);
        const char* name = at >= 0x10000u && at <= 0xffffffdfu ? str(at) : nullptr;
        if (name == nullptr) return w;
        for (const char* n : kSuitWebNames) {
            if (std::strncmp(name, n, std::strlen(n) + 1) != 0) continue;
            char model[32];
            std::snprintf(model, sizeof model, "silk%s.bdae", n);
            for (const auto& m : kSuitWebs) {
                if (std::strcmp(m.model, model) == 0) w.model = m.model, w.rgb = m.rgb;
            }
            return w;
        }
        return w;
    }
    return w;
}

inline bool read_web_colour(const std::string& path, unsigned& rgb) {
    FILE* f = std::fopen(path.c_str(), "r");
    if (f == nullptr) return false;
    unsigned v = 0;
    const bool ok = std::fscanf(f, "%6x", &v) == 1 && v <= 0xffffffu;
    std::fclose(f);
    if (ok) rgb = v;
    return ok;
}

inline bool write_web_colour(const std::string& path, unsigned rgb) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (f == nullptr) return false;
    const bool ok = std::fprintf(f, "%06x\n", rgb & 0xffffffu) > 0;
    return std::fclose(f) == 0 && ok;
}

struct WebColourHold {
    enum class Event { kNone, kHeld, kWritten, kWriteFailed };
    bool loaded = false;    // the last run's colour read (once)
    bool have = false;      // ... and there was one
    unsigned last = 0xffffff;  // the colour in the file (the last run's, or this run's once written)
    // Each frame: `known` the game told the suit's web this run (guest::silk_known), `rgb` what it told (guest::silk_rgb).
    // The colour to draw; `ev` what happened (kHeld: the first frame the last run's colour is drawn in its place).
    // 1.0.0: `worn` (worn_suit_web, read this frame) is drawn while the game has not told this run, or has told it only for
    // another suit (told_id); `worn_new` true on the frame a new worn suit's web is first drawn that way (for the log).
    bool told = false;           // the game told the web at least once this run
    unsigned told_rgb = 0xffffff;
    std::uint32_t told_id = 0;   // the suit worn when it last told a new colour
    std::uint32_t drawn_id = 0xffffffffu;
    bool worn_new = false;
    unsigned step(bool known, unsigned rgb, const std::string& folder, Event* ev = nullptr, const WornSuitWeb* worn = nullptr) {
        if (ev != nullptr) *ev = Event::kNone;
        worn_new = false;
        if (!loaded) {
            loaded = true;
            have = read_web_colour(folder + "/vr_web_colour.txt", last);
            if (!known && have && ev != nullptr && (worn == nullptr || !worn->ok)) *ev = Event::kHeld;
        }
        const bool use_worn = worn != nullptr && worn->ok;
        if (known && (!told || rgb != told_rgb)) {
            told = true;
            told_rgb = rgb;
            told_id = use_worn ? worn->id : 0;
        }
        if (known && (!have || last != rgb)) {
            const bool ok = write_web_colour(folder + "/vr_web_colour.txt", rgb);
            have = true;
            last = rgb;
            if (ev != nullptr) *ev = ok ? Event::kWritten : Event::kWriteFailed;
        }
        if (use_worn && (!known || worn->id != told_id)) {
            if (drawn_id != worn->id) worn_new = true;
            drawn_id = worn->id;
            return worn->rgb;
        }
        drawn_id = 0xffffffffu;
        if (!known) return have ? last : rgb;
        return rgb;
    }
};

}  // namespace tvr
