// SPDX-License-Identifier: GPL-3.0-or-later
// "Unlock all suits" (Options.java UNLOCK_ALL, key unlock_all) against RedMemories' Revived v1.10 suit grant.
//
// Revived (re/host.dis, costumes::frame at be260) decides its suit mode once per run, at its first check:
//   restricted = access(".../files/revived_costumes_off", F_OK) == 0 || debug.asm2.costumes[0] == '0'
// (the property, else the environment variable DEBUG_ASM2_COSTUMES, which wrap.cpp sets: "1" On, "0" Off). Restricted
// grants only the suits bought in the shop (files/revived_costumes_bought); otherwise every suit the profile lacks.
// revived_costumes_off is written by Revived only when the player confirms the game's own Options > Reset (its hook
// on_hard_reset_answer, "Reinizia il gioco", calls costumes::disable at bf4dc, which also empties the bought list):
// from then on that save earns its suits. Nothing else writes it: a fresh save has none.
//
// With Unlock all suits On that marker would win and the option would unlock nothing; so, with the option On only,
// the runtime's access() of that one file answers "not there". The file itself is never opened, moved or deleted:
// with the option Off again (no hook at all) Revived sees it as before. Suits granted while On were added to the
// game's own profile and stay in that save, as any grant always has (Revived never takes a suit away).
#pragma once

#include <cerrno>
#include <cstring>

namespace tvr::revived {

// Revived's marker of a reset save, in the app's internal files folder (its path in libtasmr.so carries the
// package name build.py writes in; only the folder and the name are matched).
inline bool is_reset_marker(const char* path) {
    static constexpr char kTail[] = "/files/revived_costumes_off";
    if (path == nullptr) return false;
    const size_t n = std::strlen(path);
    const size_t m = sizeof kTail - 1;
    return n > m && std::strcmp(path + n - m, kTail) == 0;
}

// The runtime's access() with Unlock all suits: the marker reads as absent (errno ENOENT) when unlock_all; everything
// else, and everything when !unlock_all, is `real`'s own answer. `there` (may be null), only for the marker: 1 when the
// file is in this save, 0 when not; left alone for any other path.
inline int suit_access(int (*real)(const char*, int), bool unlock_all, const char* path, int mode, int* there) {
    if (!unlock_all || !is_reset_marker(path)) return real(path, mode);
    const int found = real(path, 0) == 0 ? 1 : 0;  // 0 = F_OK: is it there at all
    if (there != nullptr) *there = found;
    errno = ENOENT;
    return -1;
}

}  // namespace tvr::revived
