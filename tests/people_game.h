// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A small stand-in for the game's people on the PC (items 65, 73, 85): its memory, objects by id, the player with his enemies' set and
// attack table, enemies and civilians, and the functions the port calls, each as read in the game's code (work75/people92/report.md 1,
// 3; NOT the game itself). For tests/enemy_hurt_game_test.cpp and tests/people_hold_game_test.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/crash.h"
#include "core/log.h"
#include "game/guest.h"

extern double g_test_time;

namespace pg {
using namespace tvr;
constexpr std::uint32_t kB = kGameLoadBias, kFirst = 0x2800000;
inline std::vector<unsigned char> g_mem(96u << 20);
inline std::uint8_t* g_mem_at = nullptr;
inline std::uint32_t& u32(std::uint32_t a) { return *reinterpret_cast<std::uint32_t*>(g_mem_at + a); }
inline float& f32(std::uint32_t a) { return *reinterpret_cast<float*>(g_mem_at + a); }
inline unsigned char& u8(std::uint32_t a) { return g_mem_at[a]; }
inline int bits(float v) { int i; std::memcpy(&i, &v, 4); return i; }
inline float as_float(int i) { float v; std::memcpy(&v, &i, 4); return v; }

inline std::uint32_t turned(std::uint32_t k) { return k >> 24 | (k >> 8 & 0xff00u) | (k << 8 & 0xff0000u) | k << 24; }
inline void put(std::uint32_t f, int v) {  // the game's setter: a new key each time
    static std::uint32_t s_key = 0x12345;
    s_key = s_key * 1103515245u + 12345u;
    const std::uint32_t k = s_key | f;
    u32(f + 8) = k, u32(f + 4) = static_cast<std::uint32_t>(v) ^ k, u32(f + 0xc) = static_cast<std::uint32_t>(v) ^ turned(k);
}
inline int get(std::uint32_t f) {
    const std::uint32_t a = u32(f + 4) ^ u32(f + 8), b = u32(f + 0xc) ^ turned(u32(f + 8));
    return a == b ? static_cast<int>(a) : 0;
}
inline void putf(std::uint32_t f, float v) { put(f, bits(v)); }
inline float getf(std::uint32_t f) { return as_float(get(f)); }

struct Clip { std::string name; bool loop = false; float ms = 0; float length = 900; };
struct Game {
    std::uint32_t next = kFirst;
    std::uint32_t player = 0, objects = 0, tree = 0, common_vt = 0, civ_vt = 0, boss_vt = 0, player_vt = 0, story_vt = 0, city = 0;
    std::map<int, std::uint32_t> by;              // the objects' map
    std::map<std::uint32_t, Clip> clip;           // by the animator
    std::set<int> hit;                            // player+0x538
    std::map<int, int> kills, reactions, removed; // the sweep's count, the last reaction, by id
    std::vector<int> quest;                       // the crime's list
    std::vector<std::string> calls;
    std::map<int, int> by_class;                  // (item 102) the class of his attack as the sweep counted that one: 1 a counter, 2 wide, 3 sealed; 0 none
    int quest_ended = 0, combo = 0, blows = 0, ids = 20007, wrong_calls = 0, empty_clips = 0;
    bool ctor_bad = false;                        // (a test: the blow's layout is not as read)
    double step_ms = 0;

    std::uint32_t make(std::uint32_t bytes) {
        const std::uint32_t a = next;
        next += (bytes + 63u) & ~63u;
        std::memset(g_mem_at + a, 0, bytes);
        return a;
    }
    std::uint32_t table(std::uint32_t hurt) {
        const std::uint32_t t = make(0x180);
        for (std::uint32_t k = 0; k < 0x180; k += 4) u32(t + k) = 0x237a44 + kB;
        u32(t + 0x30) = hurt + kB;
        u32(t + 0xd8) = 0x266214 + kB, u32(t + 0xe0) = 0x2883d0 + kB;
        return t;
    }
    void rebuild() {  // the map's tree, balanced
        std::vector<std::pair<int, std::uint32_t>> v(by.begin(), by.end());
        auto grow = [&](auto&& self, int a, int b) -> std::uint32_t {
            if (a > b) return 0;
            const int m = (a + b) / 2;
            const std::uint32_t n = make(0x18);
            u32(n + 0x10) = static_cast<std::uint32_t>(v[static_cast<std::size_t>(m)].first), u32(n + 0x14) = v[static_cast<std::size_t>(m)].second;
            u32(n + 8) = self(self, a, m - 1), u32(n + 0xc) = self(self, m + 1, b);
            return n;
        };
        u32(tree + 8) = grow(grow, 0, static_cast<int>(v.size()) - 1);
        // the player's set of enemies: the same shape, its count
        std::vector<std::uint32_t> in;
        for (auto& [id, o] : by) if (o != player && u8(o + 0x5d)) in.push_back(o);
        auto grow2 = [&](auto&& self, int a, int b) -> std::uint32_t {
            if (a > b) return 0;
            const int m = (a + b) / 2;
            const std::uint32_t n = make(0x18);
            u32(n + 0x10) = in[static_cast<std::size_t>(m)];
            u32(n + 8) = self(self, a, m - 1), u32(n + 0xc) = self(self, m + 1, b);
            return n;
        };
        u32(player + 0x558) = grow2(grow2, 0, static_cast<int>(in.size()) - 1);
        u32(player + 0x564) = static_cast<std::uint32_t>(in.size());
    }
    std::uint32_t person(std::uint32_t vt, float life, float x, float y, float z) {
        const std::uint32_t o = make(0x600);
        u32(o) = vt;
        u32(o + 0x18) = static_cast<std::uint32_t>(ids++);
        f32(o + 0x20) = x, f32(o + 0x24) = y, f32(o + 0x28) = z;
        u8(o + 0x147) = 1, u32(o + 0x14c) = 0xc3;
        f32(o + 0x1a0) = 1, f32(o + 0x1b0) = 1;  // facing +y, up +z
        const std::uint32_t mover = make(0x200), anim = make(0x100), node = make(0x200), avt = make(0x80);
        u32(o + 0x16c) = mover, u32(o + 0x168) = anim, u32(o + 0x178) = node;
        for (std::uint32_t k = 0; k < 0x80; k += 4) u32(avt + k) = 0x237a44 + kB;
        u32(anim) = avt;
        u32(avt + 0x10) = 0x1700010, u32(avt + 0x20) = 0x1700020, u32(avt + 0x24) = 0x1700024, u32(avt + 0x2c) = 0x170002c;
        clip[anim] = Clip{"combat_idle_loop", true};
        if (life > 0) {
            const std::uint32_t part = make(0x200);
            u32(o + 0x164) = part, u32(part + 4) = o;
            for (std::uint32_t f : {0x10u, 0x20u, 0x30u}) putf(part + f, life);
            for (std::uint32_t f : {0x60u, 0x70u, 0x98u, 0x88u, 0x118u}) put(part + f, 0);
        }
        by[static_cast<int>(u32(o + 0x18))] = o;
        rebuild();
        return o;
    }
    std::uint32_t enemy(float life = 100, float x = 0, float y = 300, float z = 0, std::uint32_t vt = 0) {
        const std::uint32_t e = person(vt ? vt : common_vt, life, x, y, z);
        u8(e + 0x5d) = 1;
        rebuild();
        return e;
    }
    int id(std::uint32_t o) const { return static_cast<int>(u32(o + 0x18)); }
    float life(std::uint32_t e) const { return getf(u32(e + 0x164) + 0x10); }
    void out_of_set(std::uint32_t e) { u8(e + 0x5d) = 0, rebuild(); }
    void remove(int who) {  // 0x4192f0
        const auto it = by.find(who);
        if (it == by.end()) return;
        const std::uint32_t o = it->second;
        by.erase(it);
        std::memset(g_mem_at + o, 0xcd, 0x600);  // (freed)
        removed[who]++;
        rebuild();
    }
    void open() {
        if (g_mem_at == nullptr) {
            static std::uint8_t* s_base = g_mem.data();
            g_mem_at = s_base;
            g_host.mem_base = &s_base;
        }
        const Game fresh;
        *this = fresh;
        std::memset(g_mem_at + 0x1000000, 0, 0x1000000);
        std::memset(g_mem_at + kFirst, 0, g_mem.size() - kFirst);
        objects = make(0x100), tree = make(0x40), city = make(0x200);
        u32(0x134f4b8 + kB) = objects, u32(objects + 0x64) = tree, u32(0x134fc38 + kB) = city;
        common_vt = table(0x314b40), story_vt = table(0x2b6c2c), boss_vt = table(0x3ecf60), player_vt = table(0x2e2fd4);
        u32(player_vt + 0x7c) = 0x2d7934 + kB;
        civ_vt = 0x12f6a48 + kB;
        for (std::uint32_t k = 0; k < 0x180; k += 4) u32(civ_vt + k) = 0x237a44 + kB;
        u32(civ_vt + 0x30) = 0x2661e0 + kB, u32(civ_vt + 0xd8) = 0x266214 + kB, u32(civ_vt + 0xe0) = 0x2883d0 + kB;
        player = person(player_vt, 500, 0, 0, 0);
        u32(0x134f4b0 + kB) = player;
        u32(player + 0x30c) = 1;
        const int have[4] = {1, 3, 9, 24};
        const std::uint32_t tab = make(0xd8 * 4);
        for (int i = 0; i < 4; i++) u32(tab + 0xd8u * static_cast<std::uint32_t>(i) + 0xa8) = static_cast<std::uint32_t>(have[i]);
        const int kind[4] = {0, 1, 2, 3};
        for (int i = 0; i < 4; i++) u32(tab + 0xd8u * static_cast<std::uint32_t>(i) + 0x34) = static_cast<std::uint32_t>(kind[i]);
        u32(player + 0x4f8) = tab, u32(player + 0x4fc) = tab + 0xd8 * 4, u32(player + 0x60c) = 1;
        rebuild();
    }
    // 0x1fc1cc
    void blow(std::uint32_t part, std::uint32_t info) {
        blows++;
        const std::uint32_t v = u32(part + 4);
        const int type = get(info + 0x10), who = get(info + 0x60), attack = get(info + 0x108), special = get(info + 0xd0);
        if (type == 0x23) wrong_calls++;
        const bool his = who == id(player);
        const int vid = id(v);
        if (his && attack != -1) {
            if (type != 0x1d) combo++;
            hit.insert(vid);
        }
        if (u8(v + 0x3ec) != 0) return;
        if (type != 1) put(part + 0x98, type), put(part + 0x88, 1);
        if ((get(part + 0x118) & 0xff) == 0) {
            const float most = getf(part + 0x30);
            float h = getf(part + 0x10) - ((get(info + 0x118) & 0xff) != 0 ? getf(part + 0x10) : getf(info + 0x30));
            h = std::clamp(h, 0.0f, most);
            const int pct = get(part + 0x60), least = get(part + 0x70);
            if (u8(v + 0x3d9) != 0 && static_cast<int>(u32(v + 0x3dc)) <= 0) {  // (0x3164fc: his guard is gone: his clips without it, by the names of his data; a baton's have none)
                u8(v + 0x3d9) = 0;
                if (u32(v + 0x1c) == 150001 || u32(v + 0x1c) == 150011) empty_clips++;
            }
            if (u8(v + 0x2f4) != 0 && u8(v + 0x3d9) != 0 && u8(v + 0x344) != 0 && static_cast<int>(u32(v + 0x3dc)) > 0) {  // his guard (0x314b40; a plain number): it wears, his life is as it was
                u32(v + 0x3dc) = static_cast<std::uint32_t>(std::max(0, static_cast<int>(u32(v + 0x3dc)) - static_cast<int>(getf(info + 0x30)))), h = most;
            }
            if (pct >= 1 && pct <= 100) h = std::max(h, most * static_cast<float>(pct) * 0.01f);
            if (least > 0) h = std::max(h, static_cast<float>(least));
            putf(part + 0x10, h);
        }
        put(part + 0x80, who);
        if ((u32(v + 0x2fc) & 0x40) != 0 || !(getf(part + 0x10) > 0) || u8(v + 0x280) != 0) {
            if (special != 5) return;
        }
        if (special == 5) {
            u32(v + 0x2fc) |= 0x40, putf(part + 0x10, 0), u8(v + 0x280) = 1, u32(v + 0x14c) &= ~0x40u;
            return;
        }
        if (type != 1) reactions[vid] = type;
    }
    void sweep() {  // 0x2af424 (its achievements: 0x2af6c0 sealed, 0x2af6dc a counter, 0x2af70c wide: the attack's class, by player+0x60c)
        int klass = 0;
        for (std::uint32_t r = u32(player + 0x4f8); r < u32(player + 0x4fc); r += 0xd8) if (u32(r + 0xa8) == u32(player + 0x60c)) klass = static_cast<int>(u32(r + 0x34));
        for (int who : hit) {
            const auto it = by.find(who);
            if (it == by.end() || u32(it->second + 0x164) == 0 || life(it->second) > 0) continue;
            u8(it->second + 0x280) = 1;
            kills[who]++;
            by_class[who] = klass;
            u8(it->second + 0x5d) = 0;
        }
        hit.clear();
        rebuild();
    }
    // the crime: "defeat them all" (0x463918)
    void quest_step() {
        if (quest.empty()) return;
        for (std::size_t i = 0; i < quest.size();) {
            const auto it = by.find(quest[i]);
            if (it == by.end() || u8(it->second + 0x280) != 0) quest.erase(quest.begin() + static_cast<long>(i));
            else i++;
        }
        if (quest.empty()) quest_ended++;
    }
};
inline Game g;

inline std::uint32_t (*g_more)(std::uint32_t fn, const std::uint32_t* a, unsigned long n, bool& did) = nullptr;
inline std::uint32_t cpu_call(std::uint32_t fn, const std::uint32_t* a, unsigned long n) {
    char name[24];
    std::snprintf(name, sizeof name, "%x", fn >= kB && fn < 0x1700000 ? fn - kB : fn);
    g.calls.push_back(name);
    if (fn == 0x1a63ac + kB) {  // (the game's new: its own ground, kept over a level)
        static std::uint32_t s_new = 0x2000000;
        s_new += (a[0] + 63u) & ~63u;
        return s_new - ((a[0] + 63u) & ~63u);
    }
    if (fn == 0x1b8b54 + kB) {
        for (std::uint32_t f : {0u, 0x10u, 0x20u, 0x60u, 0xd0u, 0x118u, 0x128u}) put(a[0] + f, 0);
        putf(a[0] + 0x30, 0);
        put(a[0] + 0x108, -1);
        if (g.ctor_bad) u32(a[0] + 0x6c) ^= 0x55;
        return a[0];
    }
    if (fn == 0x1b90f0 + kB) return 0;
    if (fn == 0x1fc1cc + kB) return g.blow(a[0], a[1]), 0;
    if (fn == 0x2af424 + kB) return g.sweep(), 0;
    if (fn == 0x275bdc + kB) return u8(a[0] + 0x280) = static_cast<unsigned char>(a[1]), 0;
    if (g_more != nullptr) {
        bool did = false;
        const std::uint32_t r = g_more(fn, a, n, did);
        if (did) return r;
    }
    g.wrong_calls++;
    std::printf("a call of %x\n", fn);
    return 0;
}
}  // namespace pg

namespace tvr {
Host g_host;
inline std::vector<std::string> g_said;
void logf(int, const char* fmt, ...) {
    char b[600];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_said.push_back(b);
}
namespace guest {
std::uint32_t read_u32(std::uint32_t a) { return a != 0 && a + 4 <= pg::g_mem.size() ? pg::u32(a) : 0; }
float read_f32(std::uint32_t a) { return pg::as_float(static_cast<int>(read_u32(a))); }
}  // namespace guest
namespace crash {
static const char* s_phase = "";
static const char* s_last = "";
void set_phase(const char* p) { s_phase = p; }
const char* phase() { return s_phase; }
bool last_crash_in(const char* p) { return s_last[0] != 0 && std::strcmp(p, s_last) == 0; }
}  // namespace crash
}  // namespace tvr
