// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 19): the Far people option (src/native/vr/far_people.h) on the PC: the game's own skipper (0x1dcb40: the
// count after a step, (int)(min(d^2 / D^2, 1) * N)) run with each mode's values, and the live writes into a fake of the
// game's memory (its reader's guard and its three statics): nothing before the game's reader ran, OutSight never, the
// option's values after it and again on a change, nothing where the values do not look like the game's.
// Run: python -I tools/test_far_people.py
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

#include "vr/far_people.h"

using namespace tvr;

static int g_bad = 0;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace {

constexpr std::uint32_t kBias = 0x1000000;

struct FakeMem {
    std::map<std::uint32_t, std::uint8_t> bytes;
    int writes = 0, stray = 0;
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
        const auto* s = static_cast<const std::uint8_t*>(src);
        for (std::size_t i = 0; i < n; i++) {
            auto it = bytes.find(a + static_cast<std::uint32_t>(i));
            if (it == bytes.end()) { stray++; continue; }
            it->second = s[i];
        }
    }
    void put(std::uint32_t a, const void* src, std::size_t n) {
        const auto* s = static_cast<const std::uint8_t*>(src);
        for (std::size_t i = 0; i < n; i++) bytes[a + static_cast<std::uint32_t>(i)] = s[i];
    }
    std::int32_t i32(std::uint32_t a) const { std::int32_t v = 0; read(a, &v, 4); return v; }
    float f32(std::uint32_t a) const { float v = 0; read(a, &v, 4); return v; }
};

// The game's memory as the library is loaded: the statics' own initial words (the file's .data: 5000.0f, 6, 16) and
// the guard 0 (.bss)
FakeMem game_at_load() {
    FakeMem m;
    const float dist = 5000.0f;
    const std::int32_t in = 6, out = 16;
    const std::uint32_t guard = 0;
    m.put(fpeople::kDistance + kBias, &dist, 4);
    m.put(fpeople::kInSight + kBias, &in, 4);
    m.put(fpeople::kOutSight + kBias, &out, 4);
    m.put(fpeople::kGuard + kBias, &guard, 4);
    return m;
}

// The game's reader 0x1df1b4 (once): the values the options hand it, then the guard set
void game_reader(FakeMem& m, std::int32_t in, float dist, std::int32_t out = 16) {
    m.put(fpeople::kInSight + kBias, &in, 4);
    m.put(fpeople::kDistance + kBias, &dist, 4);
    m.put(fpeople::kOutSight + kBias, &out, 4);
    const std::uint32_t guard = 1;
    m.put(fpeople::kGuard + kBias, &guard, 4);
}

// How many animation steps a person in view at d metres gets in `frames` game frames, by the skipper's own loop
// (count down; below 0: step, the count from the statics as they are at that step)
int steps_in(const FakeMem& m, float d_m, int frames) {
    int count = -1, steps = 0;
    for (int f = 0; f < frames; f++) {
        count--;
        if (count < 0) {
            steps++;
            count = far_people_count(m.i32(fpeople::kInSight + kBias), m.f32(fpeople::kDistance + kBias), d_m * 100.0f);
        }
    }
    return steps;
}

}  // namespace

int main() {
    // 1. the modes, by the game's own sum
    {
        const FarPeopleValues thin = far_people_values(kFarThinned), own = far_people_values(kFarGameOwn),
                              smooth = far_people_values(kFarSmooth);
        CHECK(thin.in_sight == 10 && thin.distance_cm == 2000.0f, "Thinned is not 1.0.0's 10 / 2000");
        CHECK(own.in_sight == 8 && own.distance_cm == 4000.0f, "the game's own is not its file's 8 / 4000");
        CHECK(far_people_every(thin, 5.0f) == 1 && far_people_every(thin, 10.0f) == 3 &&
                  far_people_every(thin, 20.0f) == 11 && far_people_every(thin, 40.0f) == 11,
              "1.0.0's thinning: 5 m %d, 10 m %d, 20 m %d, 40 m %d (want 1, 3, 11, 11)", far_people_every(thin, 5.0f),
              far_people_every(thin, 10.0f), far_people_every(thin, 20.0f), far_people_every(thin, 40.0f));
        CHECK(far_people_every(own, 14.0f) == 1 && far_people_every(own, 20.0f) == 3 && far_people_every(own, 40.0f) == 9,
              "the game's own: 14 m %d, 20 m %d, 40 m %d (want 1, 3, 9)", far_people_every(own, 14.0f),
              far_people_every(own, 20.0f), far_people_every(own, 40.0f));
        // Smooth: every person in view at every game frame as far as the game keeps people (70 m from a point ahead of
        // the camera: up to ~79 m behind it), every 2nd beyond (only where Max render distance keeps them farther)
        for (float d = 0.0f; d < 79.9f; d += 0.5f) {
            if (far_people_every(smooth, d) != 1) {
                CHECK(false, "Smooth: a person in view %.1f m away steps every %d frames", d, far_people_every(smooth, d));
                break;
            }
        }
        CHECK(far_people_every(smooth, 100.0f) == 2 && far_people_every(smooth, 140.0f) == 2,
              "Smooth past 80 m: every %d frames (want 2)", far_people_every(smooth, 100.0f));
        CHECK(std::fabs(far_people_full_rate_m(thin) - 6.32f) < 0.01f && std::fabs(far_people_full_rate_m(own) - 14.14f) < 0.01f &&
                  far_people_full_rate_m(smooth) == 80.0f,
              "every frame to %.2f / %.2f / %.2f m", far_people_full_rate_m(thin), far_people_full_rate_m(own),
              far_people_full_rate_m(smooth));
        CHECK(far_people_values(7).in_sight == smooth.in_sight, "an unknown mode is not Smooth");
        CHECK(std::strcmp(far_people_name(kFarThinned), "Thinned (1.0.0)") == 0, "Thinned's name");
    }
    // 2. live: nothing before the game's reader ran; after it, the option's values (OutSight never); a change at once
    {
        FakeMem m = game_at_load();
        FarPeopleState s;
        for (int i = 0; i < 5; i++) far_people_apply(m, s, kBias, kFarSmooth);
        CHECK(m.writes == 0 && !s.read, "written before the game's reader ran (%d writes)", m.writes);
        game_reader(m, 10, 2000.0f);  // the start values of a Thinned start
        far_people_apply(m, s, kBias, kFarSmooth);
        CHECK(s.read && s.sane && m.writes == 2 && m.stray == 0, "after the reader: read %d sane %d writes %d stray %d",
              s.read, s.sane, m.writes, m.stray);
        CHECK(m.i32(fpeople::kInSight + kBias) == 1 && m.f32(fpeople::kDistance + kBias) == 8000.0f &&
                  m.i32(fpeople::kOutSight + kBias) == 16,
              "Smooth in the game: InSight %d Distance %.0f OutSight %d", m.i32(fpeople::kInSight + kBias),
              m.f32(fpeople::kDistance + kBias), m.i32(fpeople::kOutSight + kBias));
        CHECK(s.in_sight == 1 && s.distance_cm == 8000.0f && s.out_sight == 16, "the state's values for the log");
        const int people = steps_in(m, 40.0f, 360);
        CHECK(people == 360, "Smooth: a person 40 m away stepped %d times in 360 game frames (want 360)", people);
        for (int i = 0; i < 10; i++) far_people_apply(m, s, kBias, kFarSmooth);
        CHECK(m.writes == 2, "written again while in place (%d writes)", m.writes);
        far_people_apply(m, s, kBias, kFarThinned);  // the headset's menu: Thinned
        CHECK(m.writes == 4 && m.i32(fpeople::kInSight + kBias) == 10 && m.f32(fpeople::kDistance + kBias) == 2000.0f,
              "Thinned at once: writes %d InSight %d Distance %.0f", m.writes, m.i32(fpeople::kInSight + kBias),
              m.f32(fpeople::kDistance + kBias));
        const int thin = steps_in(m, 40.0f, 360);
        CHECK(thin == 33, "Thinned: a person 40 m away stepped %d times in 360 game frames (want 33, 1.0.0's)", thin);
        far_people_apply(m, s, kBias, kFarGameOwn);
        CHECK(m.i32(fpeople::kInSight + kBias) == 8 && m.f32(fpeople::kDistance + kBias) == 4000.0f && m.writes == 6,
              "the game's own at once");
        CHECK(m.i32(fpeople::kOutSight + kBias) == 16 && m.stray == 0, "OutSight touched or a stray write");
    }
    // 3. the start values already the option's: nothing to write; values that are not the game's: left alone
    {
        FakeMem m = game_at_load();
        FarPeopleState s;
        game_reader(m, 1, 8000.0f);
        far_people_apply(m, s, kBias, kFarSmooth);
        CHECK(m.writes == 0 && s.read && s.sane, "the start's own Smooth rewritten (%d writes)", m.writes);
        FakeMem bad = game_at_load();
        FarPeopleState sb;
        game_reader(bad, 100000, -3.0f);
        far_people_apply(bad, sb, kBias, kFarSmooth);
        CHECK(bad.writes == 0 && sb.read && !sb.sane, "wrote over values that are not the game's (%d writes)", bad.writes);
        FakeMem nan = game_at_load();
        FarPeopleState sn;
        game_reader(nan, 10, std::nanf(""));
        far_people_apply(nan, sn, kBias, kFarSmooth);
        CHECK(nan.writes == 0 && !sn.sane, "wrote over a NaN distance");
        FakeMem none;  // nothing mapped (not this game)
        FarPeopleState s0;
        far_people_apply(none, s0, kBias, kFarSmooth);
        CHECK(none.writes == 0 && !s0.read, "wrote where nothing is mapped");
        FakeMem part = game_at_load();  // the guard there, a static not readable
        game_reader(part, 10, 2000.0f);
        part.bytes.erase(fpeople::kOutSight + kBias);
        FarPeopleState sp;
        far_people_apply(part, sp, kBias, kFarSmooth);
        CHECK(part.writes == 0 && !sp.read, "wrote with a static unreadable");
    }
    std::printf("%s  far people (item 19): the game's skipper by mode, live writes after its reader, OutSight kept\n",
                g_bad ? "FAIL" : "PASS");
    return g_bad ? 1 : 0;
}
