// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (items 65, 73, 85): what enemy_hurt.cpp and people_hold.cpp read of the game's people, and how. Addresses are the
// FILE's (+ kGameLoadBias in memory). Only the game's own thread, between its steps or in the hook at 0x331168.
#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/guest.h"
#include "vr/health_beat.h"
#include "vr/threat_feel.h"  // guarded_int

namespace tvr::people {

constexpr std::uint32_t kB = kGameLoadBias;
constexpr std::uint32_t kPlayerAt = 0x134f4b0, kObjectsAt = 0x134f4b8, kCityAt = 0x134fc38;
constexpr std::uint32_t kCivilianTable = 0x12f6a48;
constexpr std::uint32_t kCommonHurt = 0x314b40;  // (vtable +0x30 of the three classes of common enemies)

inline std::uint32_t rd(std::uint32_t a) { return guest::read_u32(a); }
inline std::uint8_t rd8(std::uint32_t a) {
    const auto* p = guest_ptr<const std::uint8_t>(a);
    return p != nullptr ? *p : 0;
}
inline float rdf(std::uint32_t a) { return guest::read_f32(a); }
inline void wr(std::uint32_t a, std::uint32_t v) {
    if (auto* p = guest_ptr<std::uint32_t>(a)) *p = v;
}
inline void wr8(std::uint32_t a, std::uint8_t v) {
    if (auto* p = guest_ptr<std::uint8_t>(a)) *p = v;
}
inline bool object(std::uint32_t a) { return a >= 0x10000u && (a & 3u) == 0; }
inline bool finite3(const float* v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

// Whether its vtable's slot holds this function (the words in memory carry the load bias; the file's are taken too).
inline bool slot_is(std::uint32_t obj, std::uint32_t slot, std::uint32_t fn) {
    const std::uint32_t vt = object(obj) ? rd(obj) : 0;
    if (vt < kB) return false;
    const std::uint32_t w = rd(vt + slot);
    return w == fn + kB || w == fn;
}
inline std::uint32_t player_now() {
    const std::uint32_t p = rd(kPlayerAt + kB);
    return slot_is(p, 0x7c, 0x2d7934) ? p : 0;
}
inline int id_of(std::uint32_t obj) { return static_cast<int>(rd(obj + 0x18)); }
// The game's objects by id: a std::map (game_events.cpp object_by_id has the layout).
inline std::uint32_t by_id(int id) {
    const std::uint32_t manager = rd(kObjectsAt + kB);
    const std::uint32_t map = object(manager) ? rd(manager + 0x64) : 0;
    std::uint32_t node = object(map) ? rd(map + 8) : 0;
    for (int deep = 0; deep < 64 && object(node); deep++) {
        const int here = static_cast<int>(rd(node + 0x10));
        if (here == id) return rd(node + 0x14);
        node = rd(node + (here < id ? 0xc : 8));
    }
    return 0;
}
inline bool civilian(std::uint32_t o) { return object(o) && rd(o) == kCivilianTable + kB; }
inline bool boss(std::uint32_t o) {
    for (std::uint32_t fn : {0x3ecf60u, 0x3ed25cu, 0x3ed8c4u, 0x5731d4u}) {
        if (slot_is(o, 0x30, fn)) return true;
    }
    return false;
}
inline bool common_enemy(std::uint32_t o) { return slot_is(o, 0x30, kCommonHurt); }

// ---- the game's guarded values (16 bytes: +4 value ^ key, +8 the key, +0xc value ^ the key turned round; its getters take 0 when the
// two disagree). Its setters (0x1b8938, 0x1b899c, 0x1f8e04) only draw a new key first: written with the key that is there, the same value.
inline bool guarded(std::uint32_t field, std::int32_t& v) { return guarded_int(rd(field + 4), rd(field + 8), rd(field + 0xc), v); }
inline bool guarded(std::uint32_t field, float& v) {
    std::int32_t raw = 0;
    if (!guarded(field, raw)) return false;
    std::memcpy(&v, &raw, 4);
    return std::isfinite(v);
}
inline bool guarded_flag(std::uint32_t field, bool& on) {  // (one byte of it is the value)
    std::int32_t raw = 0;
    if (!guarded(field, raw)) return false;
    on = (raw & 0xff) != 0;
    return true;
}
inline bool put_guarded(std::uint32_t field, std::uint32_t raw) {
    std::int32_t was = 0, now = 0;
    if (!guarded(field, was)) return false;  // (no such value there: left alone)
    const std::uint32_t key = rd(field + 8);
    const std::uint32_t turned = key >> 24 | (key >> 8 & 0xff00u) | (key << 8 & 0xff0000u) | key << 24;
    wr(field + 4, raw ^ key);
    wr(field + 0xc, raw ^ turned);
    return guarded(field, now) && now == static_cast<std::int32_t>(raw);
}
inline bool put_guarded(std::uint32_t field, float v) {
    std::uint32_t raw;
    std::memcpy(&raw, &v, 4);
    return put_guarded(field, raw);
}
// The life of a fighter ([his object + 0x164]): at +0x10, the most at +0x30.
inline bool life(std::uint32_t part, float& v) { return object(part) && health_beat::decode(rd(part + 0x14), rd(part + 0x18), rd(part + 0x1c), v); }
inline bool most_life(std::uint32_t part, float& v) { return object(part) && health_beat::decode(rd(part + 0x34), rd(part + 0x38), rd(part + 0x3c), v); }
// His life bar on the game's screen. The game tells it each time it changes his life itself (0x567d00: so many hundredths of its whole width,
// rounded up) and nobody asks again: a life the port writes tells it too, or the bar stays where the blow or the last heal left it.
constexpr std::uint32_t kScreenAt = 0x134fa98, kLifeBar = 0x54, kBarNow = 0x78, kBarWhole = 0x7c;
inline bool tell_life_bar(float v, float most) {
    const std::uint32_t a = rd(kScreenAt + kB), b = object(a) ? rd(a) : 0, bar = object(b) ? rd(b + kLifeBar) : 0;
    if (!object(bar) || !(most > 0) || !std::isfinite(v)) return false;
    const std::uint32_t whole = rd(bar + kBarWhole), now = rd(bar + kBarNow);
    if (whole == 0 || whole > 8192 || now > whole) return false;  // (no bar yet)
    const float part = std::ceil(v / most * 100.0f);
    const std::uint32_t to = whole * static_cast<std::uint32_t>(part < 0 ? 0.0f : part > 100 ? 100.0f : part) / 100;
    if (now != to) wr(bar + kBarNow, to);
    return true;
}

}  // namespace tvr::people
