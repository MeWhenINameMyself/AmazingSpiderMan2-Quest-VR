// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.5: the max render distance (src/native/vr/render_distance.h), on the PC: a fake of the game's memory laid out as
// the game has it (the NPC manager, its pedestrians, its traffic and the traffic's generator map, the culler's global),
// and the option switched on and off: what is written, that nothing else is touched, and that off puts back EXACTLY
// what the game had (bit for bit), also when the game sets its own values again or makes and destroys its objects.
// Run: python -I tools/test_distance.py
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "vr/render_distance.h"

using namespace tvr;

static int g_bad = 0;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace {

constexpr std::uint32_t kBias = 0x1000000;

// Byte-addressed memory: only what the game "has" is mapped; a read of anything else fails (as guest_read does), and a
// write anywhere not mapped is counted (the port must only write where it just read).
struct FakeMem {
    std::map<std::uint32_t, std::uint8_t> bytes;
    int stray_writes = 0, writes = 0;
    std::vector<std::uint32_t> written_at;
    bool read(std::uint32_t a, void* out, std::size_t n) const {
        auto* o = static_cast<std::uint8_t*>(out);
        for (std::size_t i = 0; i < n; i++) {
            auto it = bytes.find(a + static_cast<std::uint32_t>(i));
            if (it == bytes.end()) return false;
            o[i] = it->second;
        }
        return true;
    }
    void write(std::uint32_t a, const void* src, std::size_t n) {
        writes++;
        written_at.push_back(a);
        const auto* s = static_cast<const std::uint8_t*>(src);
        for (std::size_t i = 0; i < n; i++) {
            auto it = bytes.find(a + static_cast<std::uint32_t>(i));
            if (it == bytes.end()) {
                stray_writes++;
                continue;
            }
            it->second = s[i];
        }
    }
    template <class T>
    void put(std::uint32_t a, T v) {
        std::uint8_t b[sizeof v];
        std::memcpy(b, &v, sizeof v);
        for (std::size_t i = 0; i < sizeof v; i++) bytes[a + static_cast<std::uint32_t>(i)] = b[i];
    }
    template <class T>
    T get(std::uint32_t a) const {
        T v{};
        read(a, &v, sizeof v);
        return v;
    }
    void map_range(std::uint32_t a, std::uint32_t n) {
        for (std::uint32_t i = 0; i < n; i++) bytes.emplace(a + i, 0);
    }
    void unmap_range(std::uint32_t a, std::uint32_t n) {
        for (std::uint32_t i = 0; i < n; i++) bytes.erase(a + i);
    }
};

constexpr std::uint32_t kMgr = 0x20000000, kT = 0x21000000, kGen = 0x23000000;
constexpr std::uint32_t kN0 = 0x22000000, kN1 = 0x22000100, kN3 = 0x22000200;
constexpr float kCarSpawn = 3333.333f, kCarKill = 9001.7f, kClip = 10000.0f;

// The game as it is in the city: LevelSettings.xml's 4000 / 7000, a generator (map key 1) with odd floats.
void make_game(FakeMem& m, std::uint32_t mgr = kMgr, std::int32_t spawn = 4000, std::int32_t kill = 7000) {
    m.map_range(rdist::kNpcManager + kBias, 4);
    m.put<std::uint32_t>(rdist::kNpcManager + kBias, mgr);
    m.map_range(mgr, 356);
    m.put<std::uint32_t>(mgr + rdist::kMgrTraffic, kT);
    m.put<std::int32_t>(mgr + rdist::kMgrPedestrians + rdist::kPedSpawnRadius, spawn);
    m.put<std::int32_t>(mgr + rdist::kMgrPedestrians + rdist::kPedKillRadius, kill);
    m.put<std::int32_t>(mgr + rdist::kMgrPedestrians + 0x84, 600);  // NpcSpawnInterval: never touched
    m.map_range(kT, 0x400);
    m.put<std::uint32_t>(kT + rdist::kTrafficManager, mgr);
    // std::map<int, Gen*>: header at T+0x304 (root at +4); keys 0, 1, 3
    const std::uint32_t header = kT + rdist::kTrafficGenMap;
    m.put<std::uint32_t>(header + 4, kN1);
    for (std::uint32_t n : {kN0, kN1, kN3}) m.map_range(n, 0x18);
    m.put<std::uint32_t>(kN1 + 0x10, 1);
    m.put<std::uint32_t>(kN1 + 0x14, kGen);
    m.put<std::uint32_t>(kN1 + 8, kN0);
    m.put<std::uint32_t>(kN1 + 0xc, kN3);
    m.put<std::uint32_t>(kN0 + 0x10, 0);
    m.put<std::uint32_t>(kN0 + 0x14, 0x24000000);
    m.put<std::uint32_t>(kN3 + 0x10, 3);
    m.put<std::uint32_t>(kN3 + 0x14, 0x25000000);
    m.map_range(kGen, 0x400);
    m.put<float>(kGen + rdist::kGenSpawnRadius, kCarSpawn);
    m.put<float>(kGen + rdist::kGenKillRadius, kCarKill);
    m.put<float>(kGen + rdist::kGenSpawnSquare, kCarSpawn * kCarSpawn);
    m.put<float>(kGen + rdist::kGenKillSquare, kCarKill * kCarKill);
    m.map_range(rdist::kClipDistance + kBias, 8);
    m.put<float>(rdist::kClipDistance + kBias, kClip);
    m.put<float>(rdist::kClipDistance + kBias + 4, 2.0f);  // Culler_ProjThreshold: never touched here
}

bool same(const FakeMem& a, const FakeMem& b) { return a.bytes == b.bytes; }

std::int32_t people(const FakeMem& m, std::uint32_t off, std::uint32_t mgr = kMgr) {
    return m.get<std::int32_t>(mgr + rdist::kMgrPedestrians + off);
}

}  // namespace

int main() {
    // ---- the pure values
    CHECK(far_reach_for(2, false) == 2.0f && far_reach_for(1, false) == 1.0f && far_reach_for(0, false) == 1.0f,
          "far reach: Detail far 2, else 1 (0.6.2's)");
    CHECK(far_reach_for(0, true) == 4.0f && far_reach_for(2, true) == 4.0f, "far reach: max distance 4");
    CHECK(people_radius_want(4000) == 8000 && people_radius_want(7000) == 14000, "people x2");
    CHECK(people_radius_want(25000) == 40000 && people_radius_want(50000) == 50000, "people: never past 400 m, never nearer");
    CHECK(people_radius_want(0) == 0 && people_radius_want(50) == 50 && people_radius_want(-7000) == -7000 &&
              people_radius_want(300000) == 300000,
          "people: not a sane distance: left alone");
    CHECK(car_radius_want(3000.0f) == 6000.0f && car_radius_want(30000.0f) == 40000.0f, "cars x2, at most 400 m");
    CHECK(car_radius_want(NAN) != car_radius_want(NAN) && car_radius_want(1.0f) == 1.0f, "cars: not sane: left alone");
    CHECK(clip_want(10000.0f, false) == 15000.0f && clip_want(10000.0f, true) == 10000.0f && clip_want(8000.0f, false) == 12000.0f,
          "clip: half as far again in third person only");
    {
        const float sq = square_want(9.0e6f, 3000.0f, 6000.0f);
        CHECK(std::fabs(sq - 3.6e7f) < 1.0f, "a square follows its radius (%g)", sq);
        CHECK(square_want(9.0e6f, 3000.0f, 3000.0f) == 9.0e6f && square_want(0.0f, 3000.0f, 6000.0f) == 0.0f,
              "a square stays when its radius does");
    }

    // ---- the map lookup (libstdc++'s red-black tree as the game's 0x262a5c / 0x25b1d4 walk it)
    {
        FakeMem m;
        make_game(m);
        const auto r = [&](std::uint32_t a, std::uint32_t& o) { return m.read(a, &o, 4); };
        CHECK(rb_find_int(r, kT + rdist::kTrafficGenMap, 1) == kGen, "map[1] found");
        CHECK(rb_find_int(r, kT + rdist::kTrafficGenMap, 0) == 0x24000000 && rb_find_int(r, kT + rdist::kTrafficGenMap, 3) == 0x25000000,
              "map[0], map[3] found");
        CHECK(rb_find_int(r, kT + rdist::kTrafficGenMap, 2) == 0 && rb_find_int(r, kT + rdist::kTrafficGenMap, 7) == 0 &&
                  rb_find_int(r, kT + rdist::kTrafficGenMap, -1) == 0,
              "a missing key: 0 (never inserted)");
        m.put<std::uint32_t>(kN0 + 8, kN1);  // a broken tree that loops
        m.put<std::uint32_t>(kN1 + 0x10, 5);
        CHECK(rb_find_int(r, kT + rdist::kTrafficGenMap, 0) == 0, "a loop ends (64 steps at most)");
        CHECK(rb_find_int(r, 0, 1) == 0, "no header: 0");
        FakeMem empty;
        empty.map_range(kT, 0x400);
        const auto r2 = [&](std::uint32_t a, std::uint32_t& o) { return empty.read(a, &o, 4); };
        CHECK(rb_find_int(r2, kT + rdist::kTrafficGenMap, 1) == 0, "an empty map: 0");
    }

    // ---- off from the start: nothing written, ever
    {
        FakeMem m;
        make_game(m);
        const FakeMem before = m;
        RenderDistance s;
        for (int i = 0; i < 20; i++) render_distance_apply(m, s, kBias, false, i % 2 == 0);
        CHECK(same(m, before) && m.writes == 0, "off: the game's memory untouched (%d writes)", m.writes);
    }

    // ---- on, then off: the values, once; then every byte back
    {
        FakeMem m;
        make_game(m);
        const FakeMem before = m;
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        CHECK(people(m, rdist::kPedSpawnRadius) == 8000 && people(m, rdist::kPedKillRadius) == 14000,
              "on: people 8000 / 14000 (%d / %d)", people(m, rdist::kPedSpawnRadius), people(m, rdist::kPedKillRadius));
        CHECK(m.get<float>(kGen + rdist::kGenSpawnRadius) == kCarSpawn * 2 && m.get<float>(kGen + rdist::kGenKillRadius) == kCarKill * 2,
              "on: cars x2");
        const float sq = m.get<float>(kGen + rdist::kGenKillSquare), r = m.get<float>(kGen + rdist::kGenKillRadius);
        CHECK(std::fabs(sq / (r * r) - 1.0f) < 1e-5f, "on: the kill square is the kill radius squared (%g vs %g)", sq, r * r);
        CHECK(m.get<float>(rdist::kClipDistance + kBias) == 15000.0f, "on, third person: clip 15000");
        CHECK(m.get<float>(rdist::kClipDistance + kBias + 4) == 2.0f, "the threshold is never written here");
        CHECK(m.get<std::int32_t>(kMgr + rdist::kMgrPedestrians + 0x84) == 600, "the spawn interval untouched");
        CHECK(m.stray_writes == 0 && m.writes == 7, "7 values written, nowhere else (%d, stray %d)", m.writes, m.stray_writes);
        const int w = m.writes;
        for (int i = 0; i < 10; i++) render_distance_apply(m, s, kBias, true, false);
        CHECK(m.writes == w, "on: written once, not every step (%d more)", m.writes - w);
        render_distance_apply(m, s, kBias, true, true);  // first person: its own far reach; the clip back
        CHECK(m.get<float>(rdist::kClipDistance + kBias) == kClip && people(m, rdist::kPedKillRadius) == 14000,
              "on, first person: the clip the game's, people still far");
        render_distance_apply(m, s, kBias, true, false);
        CHECK(m.get<float>(rdist::kClipDistance + kBias) == 15000.0f, "on, third person again: clip 15000");
        render_distance_apply(m, s, kBias, false, false);
        CHECK(same(m, before), "off: every byte as the game had it");
        CHECK(s.puts_back == 8 && m.stray_writes == 0, "off: 7 put back (+1 clip in first person: %ld)", s.puts_back);
        const int w2 = m.writes;
        for (int i = 0; i < 10; i++) render_distance_apply(m, s, kBias, false, i % 2 == 0);
        CHECK(m.writes == w2 && same(m, before), "off: nothing more");
    }

    // ---- switched a hundred times, first and third person mixed: exact at the end
    {
        FakeMem m;
        make_game(m);
        const FakeMem before = m;
        RenderDistance s;
        for (int i = 0; i < 200; i++) render_distance_apply(m, s, kBias, (i / 3) % 2 == 0, (i / 5) % 2 == 0);
        render_distance_apply(m, s, kBias, false, false);
        CHECK(same(m, before) && m.stray_writes == 0, "a hundred switches: exact");
    }

    // ---- the game sets its own again while on (a mission's script: 0x25e89c; a level's settings)
    {
        FakeMem m;
        make_game(m);
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        m.put<std::int32_t>(kMgr + rdist::kMgrPedestrians + rdist::kPedKillRadius, 6000);
        m.put<float>(kGen + rdist::kGenKillRadius, 5000.0f);
        m.put<float>(kGen + rdist::kGenKillSquare, 2.5e7f);
        render_distance_apply(m, s, kBias, true, false);
        CHECK(people(m, rdist::kPedKillRadius) == 12000 && m.get<float>(kGen + rdist::kGenKillRadius) == 10000.0f,
              "the game's new values doubled (%d, %g)", people(m, rdist::kPedKillRadius), m.get<float>(kGen + rdist::kGenKillRadius));
        CHECK(std::fabs(m.get<float>(kGen + rdist::kGenKillSquare) - 1.0e8f) < 10.0f, "its square too");
        render_distance_apply(m, s, kBias, false, false);
        CHECK(people(m, rdist::kPedKillRadius) == 6000 && m.get<float>(kGen + rdist::kGenKillRadius) == 5000.0f &&
                  m.get<float>(kGen + rdist::kGenKillSquare) == 2.5e7f && people(m, rdist::kPedSpawnRadius) == 4000,
              "off: the game's NEW values back, not the old");
    }
    // ... and sets one in the very step it is switched off: the game's stays
    {
        FakeMem m;
        make_game(m);
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        m.put<float>(kGen + rdist::kGenSpawnRadius, 4321.0f);
        render_distance_apply(m, s, kBias, false, false);
        CHECK(m.get<float>(kGen + rdist::kGenSpawnRadius) == 4321.0f && people(m, rdist::kPedSpawnRadius) == 4000,
              "the game's own value set meanwhile stays");
    }

    // ---- the NPC manager destroyed (0x2006c8: the global 0) and made again
    {
        FakeMem m;
        make_game(m);
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        m.put<std::uint32_t>(rdist::kNpcManager + kBias, 0);
        m.unmap_range(kMgr, 356);  // (freed)
        const int w = m.writes;
        render_distance_apply(m, s, kBias, true, false);
        CHECK(m.stray_writes == 0 && m.writes == w, "no manager: nothing of its written");
        render_distance_apply(m, s, kBias, false, false);
        CHECK(m.stray_writes == 0, "off without a manager: nothing written into freed memory");
        // a new one elsewhere, with the level's values: on writes there from ITS values; off puts them back
        constexpr std::uint32_t kMgr2 = 0x30000000;
        make_game(m, kMgr2, 4500, 7500);
        const FakeMem before = m;
        render_distance_apply(m, s, kBias, true, false);
        CHECK(people(m, rdist::kPedSpawnRadius, kMgr2) == 9000 && people(m, rdist::kPedKillRadius, kMgr2) == 15000,
              "the new manager: its own values doubled");
        render_distance_apply(m, s, kBias, false, false);
        CHECK(same(m, before) && m.stray_writes == 0, "the new manager: exact when off");
    }
    // ... made again at the SAME address with fresh values while on: those are the game's now
    {
        FakeMem m;
        make_game(m);
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        m.put<std::uint32_t>(rdist::kNpcManager + kBias, 0);
        render_distance_apply(m, s, kBias, true, false);
        make_game(m);  // the same address, LevelSettings' 4000 / 7000 again
        render_distance_apply(m, s, kBias, true, false);
        CHECK(people(m, rdist::kPedKillRadius) == 14000, "remade: doubled from its own");
        render_distance_apply(m, s, kBias, false, false);
        CHECK(people(m, rdist::kPedKillRadius) == 7000 && people(m, rdist::kPedSpawnRadius) == 4000, "remade: back to its own");
    }

    // ---- what is not the game's: left alone
    {
        FakeMem m;
        make_game(m);
        m.put<std::uint32_t>(kT + rdist::kTrafficManager, 0x12345678);  // T does not point back at the manager
        const float car = m.get<float>(kGen + rdist::kGenKillRadius);
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        CHECK(m.get<float>(kGen + rdist::kGenKillRadius) == car && people(m, rdist::kPedKillRadius) == 14000,
              "a traffic system not the manager's: cars untouched, people still");
        render_distance_apply(m, s, kBias, false, false);
    }
    {
        FakeMem m;
        make_game(m);
        m.put<float>(rdist::kClipDistance + kBias, NAN);
        m.put<std::int32_t>(kMgr + rdist::kMgrPedestrians + rdist::kPedKillRadius, 0);  // not set yet
        const FakeMem before = m;
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        CHECK(m.get<std::int32_t>(kMgr + rdist::kMgrPedestrians + rdist::kPedKillRadius) == 0 &&
                  std::isnan(m.get<float>(rdist::kClipDistance + kBias)),
              "not a sane value (0, NaN): left alone");
        render_distance_apply(m, s, kBias, false, false);
        CHECK(same(m, before), "and nothing to put back");
    }
    {
        // the culler's clip set by the game AFTER the port first saw it (0x4f0918 runs as its options load): the
        // game's own is what is scaled and put back
        FakeMem m;
        make_game(m);
        m.put<float>(rdist::kClipDistance + kBias, 8000.0f);
        RenderDistance s;
        render_distance_apply(m, s, kBias, true, false);
        CHECK(m.get<float>(rdist::kClipDistance + kBias) == 12000.0f, "clip 8000 -> 12000");
        m.put<float>(rdist::kClipDistance + kBias, 10000.0f);  // the game sets its own (our option's 10000)
        render_distance_apply(m, s, kBias, true, false);
        CHECK(m.get<float>(rdist::kClipDistance + kBias) == 15000.0f, "the game's new clip scaled");
        render_distance_apply(m, s, kBias, false, false);
        CHECK(m.get<float>(rdist::kClipDistance + kBias) == 10000.0f, "and put back");
    }

    std::printf("render_distance_test: %s\n", g_bad == 0 ? "all cases hold" : "FAILED");
    return g_bad != 0;
}
