// SPDX-License-Identifier: GPL-3.0-or-later
// vr/web_lift.h on the PC (the game's Web Lift skill with Physics swinging): python -I tools/test_web_lift.py
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>

#include "vr/swing_physics.h"
#include "vr/web_lift.h"

using namespace tvr;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

constexpr std::uint32_t kBias = 0x1000000;

// Guest memory as the game leaves it: words by guest address (0 where nothing is).
struct Mem {
    std::map<std::uint32_t, std::uint32_t> w;
    std::uint32_t operator()(std::uint32_t a) const {
        const auto i = w.find(a);
        return i == w.end() ? 0u : i->second;
    }
    // a guarded number at `at` (the game's 0x1b888c layout: +4 value ^ key, +8 key, +0xc value ^ the key's bytes turned)
    void guarded(std::uint32_t at, std::uint32_t value, std::uint32_t key) {
        const std::uint32_t turned = key >> 24 | (key >> 8 & 0xff00u) | (key << 8 & 0xff0000u) | key << 24;
        w[at + 4] = value ^ key;
        w[at + 8] = key;
        w[at + 12] = value ^ turned;
    }
};

// The game's own read of a guarded byte as 0x39f0d8 does it inline for skill 15 (Ghidra, lift39 report): v = [+8] ^ [+4],
// 0 unless the key's bytes turned ^ [+0xc] equal it; the low byte.
static int game_byte(const Mem& m, std::uint32_t at) {
    const std::uint32_t k = m(at + 8), v = k ^ m(at + 4);
    const std::uint32_t turned = (k & 0xff) << 24 | (k >> 8 & 0xff) << 16 | (k >> 16 & 0xff) << 8 | k >> 24;
    return static_cast<int>((v != (turned ^ m(at + 12)) ? 0u : v) & 0xff);
}

static Mem skills(std::uint32_t mgr, int bought, int level, std::uint32_t key) {
    Mem m;
    m.w[kSkillManager + kBias] = mgr;
    const std::uint32_t s = mgr + 0x34 + 0x1d0 * 14;  // 0x51e784(mgr, 14)
    m.guarded(s + 0x190, static_cast<std::uint32_t>(bought), key);
    m.guarded(s + 0x140, static_cast<std::uint32_t>(level), key * 2654435761u + 1);
    // the other skills, all bought at level 3: none of them is Web Lift's
    for (int i = 0; i < 23; i++) {
        if (i == 14) continue;
        m.guarded(mgr + 0x34 + 0x1d0 * i + 0x190, 1, key + i);
        m.guarded(mgr + 0x34 + 0x1d0 * i + 0x140, 3, key + 7 * i);
    }
    return m;
}

static bool same_bits(const float a[3], const float b[3]) { return std::memcmp(a, b, 3 * sizeof(float)) == 0; }

int main() {
    // 1. the level as the game keeps it
    {
        const std::uint32_t mgr = 0x1a2b3c40;
        CHECK(mgr + 0x34 + 0x1d0 * 14 == mgr + 0x1994, "skill 14's place");
        for (std::uint32_t key : {0x12345678u, 0u, 0xffffffffu, 0x80000001u, 0x00ff00ffu}) {
            Mem m = skills(mgr, 0, 0, key);
            WebLiftRead r = web_lift_read(m, kBias);
            CHECK(r.read && r.level == 0, "not bought: level 0, read (key %08x)", key);
            for (int lv = 1; lv <= 3; lv++) {
                m = skills(mgr, 1, lv, key);
                r = web_lift_read(m, kBias);
                CHECK(r.read && r.level == lv, "bought at level %d: %d (key %08x)", lv, r.level, key);
                CHECK(game_byte(m, mgr + 0x1994 + 0x190) == 1, "the game's own inline read agrees: bought");
            }
            m = skills(mgr, 1, 4, key);
            CHECK(web_lift_read(m, kBias).level == 3, "a level over 3 counts as 3");
            m = skills(mgr, 1, 0, key);
            CHECK(web_lift_read(m, kBias).level == 0, "bought with level 0: none");
            m = skills(mgr, 1, -2, key);
            CHECK(web_lift_read(m, kBias).level == 0, "a negative level: none");
            m = skills(mgr, 0x100, 2, key);
            CHECK(web_lift_read(m, kBias).level == 0, "bought's low byte 0 (as the game's ldrb): not bought");
            m = skills(mgr, 1, 2, key);
            m.w[mgr + 0x1994 + 0x190 + 12] ^= 1u << (key % 32);
            r = web_lift_read(m, kBias);
            CHECK(!r.read && r.level == 0, "bought's words disagree: no level, not read");
            CHECK(game_byte(m, mgr + 0x1994 + 0x190) == 0, "... as the game takes 0 then");
            m = skills(mgr, 1, 2, key);
            m.w[mgr + 0x1994 + 0x140 + 4] ^= 0x10;
            r = web_lift_read(m, kBias);
            CHECK(!r.read && r.level == 0, "the level's words disagree: no level");
        }
        for (std::uint32_t bad : {0u, 0x10u, 0x1a2b3c42u, 0xfffff0u}) {
            Mem m = skills(0x1a2b3c40, 1, 3, 77);
            m.w[kSkillManager + kBias] = bad;
            const WebLiftRead r = web_lift_read(m, kBias);
            CHECK(!r.read && r.level == 0, "no manager there (%08x): no level", bad);
        }
        Mem none;
        CHECK(web_lift_read(none, kBias).level == 0 && !web_lift_read(none, kBias).read, "nothing mapped yet: no level");
    }
    // 2. the game's ratios (MCSettings Jump StraightUp_1_Gravity_0..3: -3500, -3800, -4000, -4200)
    CHECK(web_lift_rise(0) == 1.0f && web_lift_rise(-1) == 1.0f && web_lift_rise(4) == 1.0f, "no level: 1");
    CHECK(web_lift_rise(1) == 3800.0f / 3500.0f && web_lift_rise(2) == 4000.0f / 3500.0f &&
          web_lift_rise(3) == 4200.0f / 3500.0f, "levels 1..3: the game's StraightUp speeds over none");
    CHECK(web_lift_rise(1) < web_lift_rise(2) && web_lift_rise(2) < web_lift_rise(3), "each level more");
    // 3. NO LEVEL: every throw exactly as before, bit for bit (and the other values a read can give but 1..3)
    std::mt19937 rng(39);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    const float ups[4][3] = {{0, 0, 1}, {0, 1, 0}, {0, -1, 0}, {1, 0, 0}};
    long untouched = 0;
    for (int n = 0; n < 400000; n++) {
        float v[3], was[3];
        const float scale = n % 7 == 0 ? 1e30f : n % 5 == 0 ? 60.0f : 38.0f;
        for (int i = 0; i < 3; i++) v[i] = u(rng) * scale;
        if (n % 97 == 0) v[n % 3] = NAN;
        if (n % 101 == 0) v[n % 3] = INFINITY;
        if (n % 13 == 0) v[0] = -0.0f;
        std::memcpy(was, v, sizeof v);
        const int level = n % 4 == 0 ? 0 : n % 4 == 1 ? -1 : n % 4 == 2 ? 4 : 1000;
        const bool changed = web_lift_throw(v, ups[n % 4], level, kLaunchCap);
        untouched += !changed && same_bits(v, was);
        if (changed || !same_bits(v, was)) {
            CHECK(false, "level %d changed a throw", level);
            break;
        }
    }
    CHECK(untouched == 400000, "no level: %ld of 400000 throws untouched", untouched);
    // 4. levels 1..3: the upward part the level's, the rest bit for bit as it was, never over the cap, never NaN
    for (int n = 0; n < 300000; n++) {
        const float* up = ups[n % 4];
        int a = 0;
        while (up[a] == 0) a++;
        float v[3], was[3];
        for (int i = 0; i < 3; i++) v[i] = u(rng) * 30.0f;
        if (n % 3 == 0) v[a] = std::fabs(v[a]) * up[a];  // upward
        std::memcpy(was, v, sizeof v);
        const int level = 1 + n % 3;
        const float rise = was[a] * up[a];
        const float len = std::sqrt(was[0] * was[0] + was[1] * was[1] + was[2] * was[2]);
        const bool changed = web_lift_throw(v, up, level, kLaunchCap);
        const float now_len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        bool rest = true;
        for (int i = 0; i < 3; i++) {
            if (i != a) rest = rest && std::memcmp(&v[i], &was[i], sizeof(float)) == 0;
        }
        if (!(rise > 0)) {
            CHECK(!changed && same_bits(v, was), "level %d changed a throw that is not upward", level);
            continue;
        }
        if (len >= kLaunchCap) {  // (at the cap or over it already: nothing to add)
            CHECK(!changed && same_bits(v, was), "level %d changed a throw at the cap (%.3f)", level, len);
            continue;
        }
        const float want = rise * web_lift_rise(level);
        const float got = v[a] * up[a];
        bool ok = changed && rest && std::isfinite(now_len) && now_len <= std::fmax(len, kLaunchCap) * 1.0001f && got >= rise;
        // within the cap: the level's ratio exactly (to float rounding); past it: as much as the cap leaves
        const float full = std::sqrt(len * len - rise * rise + want * want);
        const bool whole = std::fabs(got - want) <= 1e-4f * want, capped = std::fabs(now_len - kLaunchCap) <= 1e-3f;
        if (full <= kLaunchCap * (1 - 1e-5f)) ok = ok && whole;
        else if (full >= kLaunchCap * (1 + 1e-5f)) ok = ok && capped;
        else ok = ok && (whole || capped);
        if (!ok) {
            CHECK(false, "level %d: rise %.4f -> %.4f (want %.4f), length %.3f -> %.3f, rest kept %d", level, rise, got, want,
                  len, now_len, rest);
            break;
        }
    }
    // 5. a launch at the cap (38 m/s) stays at most there, a zip under it gets the whole ratio; the drive's limit (40) holds
    {
        float v[3] = {0, 20.0f, 32.0f};  // 37.7 m/s, mostly up
        const float up[3] = {0, 0, 1};
        CHECK(web_lift_throw(v, up, 3, kLaunchCap), "a launch near the cap still rises");
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        CHECK(l <= kLaunchCap * 1.0001f && l < 40.0f && v[1] == 20.0f, "... to the cap at most (%.3f), its level part kept", l);
        float z[3] = {3.0f, 4.0f, 12.0f};  // a zip of 13 m/s
        CHECK(web_lift_throw(z, up, 2, kLaunchCap) && std::fabs(z[2] - 12.0f * 4000.0f / 3500.0f) < 1e-4f && z[0] == 3.0f &&
              z[1] == 4.0f, "a zip: its up times the level's ratio, the rest kept");
        float big[3] = {0, 0, 45.0f};  // (over the cap already: never more)
        CHECK(!web_lift_throw(big, up, 3, kLaunchCap) && big[2] == 45.0f, "already over the cap: untouched");
        // the heights the game's own ratios give (speed squared): 1.18, 1.31, 1.44 times as high
        CHECK(std::fabs(web_lift_rise(3) * web_lift_rise(3) - 1.44f) < 1e-4f, "level 3: 1.44 times as high");
    }
    printf("web_lift_test: %d of %d checks failed\n", g_bad, g_all);
    return g_bad == 0 ? 0 : 1;
}
