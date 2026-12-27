// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 22): vr/health_beat.h on the PC: his health read as the game's own getter reads it (0x1b89fc's
// guard), a torn read dropped, and the heartbeat in both hands only while it is low, faster as it falls.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "vr/health_beat.h"

using namespace tvr::health_beat;

namespace {

int g_failed = 0;

void expect(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_failed++;
}

// A run of `seconds` at 72 frames a second with the health `hp(t)`: the beats (their times and strengths)
struct Run {
    std::vector<double> at;
    std::vector<float> amp;
    bool low_end = false;
};
template <class Hp>
Run run(Beat& b, double& clock, double seconds, Hp hp, bool on = true, std::uint32_t owner = 0x2000000) {
    Run r;
    for (int f = 0; f < static_cast<int>(seconds * 72); f++) {
        BeatIn in;
        in.on = on;
        in.read = true;
        in.health = hp(f / 72.0);
        in.owner = owner;
        in.now = clock;
        const BeatOut o = b.frame(in);
        if (o.amp > 0) r.at.push_back(clock), r.amp.push_back(o.amp);
        r.low_end = o.low;
        clock += 1.0 / 72.0;
    }
    return r;
}

}  // namespace

int main() {
    // ---- the read: the game's own writing (0x1b89fc: the key lrand48() | lrand48() << 16 | the object's address)
    {
        bool all = true;
        const float values[] = {1000.0f, 1.0f, 0.5f, 237.25f, 0.0f, 4410.0f};
        const std::uint32_t keys[] = {0x12345678u | 0x0c0f2a50u, 0xffffffffu, 0x00000001u, 0x8badf00du | 0x0c0f2a50u};
        for (float v : values) {
            for (std::uint32_t k : keys) {
                std::uint32_t w4, wk, wc;
                encode(v, k, w4, wk, wc);
                float got = -1;
                all = all && decode(w4, wk, wc, got) && got == v;
            }
        }
        expect(all, "1.0.1: his health read back exactly from the game's guarded words, whatever its key");
        // torn: the game re-keyed between our reads (the old +4, the new key and +0xc)
        std::uint32_t a4, ak, ac, b4, bk, bc;
        encode(1000.0f, 0x13572468u, a4, ak, ac);
        encode(1000.0f, 0x9abcdef1u, b4, bk, bc);
        float got = -1;
        const bool torn1 = decode(a4, bk, bc, got), torn2 = decode(b4, ak, ac, got), torn3 = decode(a4, ak, bc, got);
        expect(!torn1 && !torn2 && !torn3, "1.0.1: a read torn by the game's re-keying fails its guard and is dropped");
        // not a health: a NaN, below 0, past 1e6 (their guard holds yet they are refused)
        std::uint32_t n4, nk, nc;
        bool none = true;
        for (float v : {-5.0f, 2.0e6f}) {
            encode(v, 0x5555aaaau, n4, nk, nc);
            none = none && !decode(n4, nk, nc, got);
        }
        const std::uint32_t nan_bits = 0x7fc00000u;
        none = none && !decode(nan_bits ^ 0x1u, 0x1u, nan_bits ^ 0x01000000u, got);
        expect(none, "1.0.1: no health from a NaN, a value below 0 or past a million");
        // memory of zeros (no player yet / gone): 0 = no health, never a beat (below)
        const bool zero = decode(0, 0, 0, got) && got == 0.0f;
        expect(zero, "1.0.1: zeroed words read as 0 (nothing left: no heartbeat for it)");
    }
    // ---- the heartbeat
    double clock = 100.0;
    {
        Beat b;
        const Run full = run(b, clock, 10.0, [](double) { return 1000.0f; });
        expect(full.at.empty() && !full.low_end, "1.0.1: full health 10 s: no beat");
        const Run hurt = run(b, clock, 10.0, [](double) { return 600.0f; });
        expect(hurt.at.empty(), "1.0.1: 60% of the most: no beat");
        // 25%: beats begin within 0.3 s, each a lub then a dub 0.16 s after, about 0.92 s apart
        const double t0 = clock;
        const Run low = run(b, clock, 10.0, [](double) { return 250.0f; });
        bool pairs = low.at.size() >= 18 && low.at[0] - t0 <= 0.30;
        double gaps = 0;
        int n = 0;
        for (size_t i = 0; pairs && i + 1 < low.at.size(); i++) {
            const bool lub = (i % 2) == 0;
            pairs = pairs && low.amp[i] == (lub ? kLub : kDubAmp);
            if (lub && i + 1 < low.at.size()) pairs = pairs && low.at[i + 1] - low.at[i] > 0.14 && low.at[i + 1] - low.at[i] < 0.19;
            if (lub && i + 2 < low.at.size()) gaps += low.at[i + 2] - low.at[i], n++;
        }
        const double gap25 = n > 0 ? gaps / n : 0;
        std::printf("   (25%%: %zu pulses, the first %.2f s in, a beat every %.2f s)\n", low.at.size(), low.at.empty() ? -1.0 :
                    low.at[0] - t0, gap25);
        expect(pairs && gap25 > 0.85 && gap25 < 0.99 && low.low_end, "1.0.1: 25% of the most: lub-dub in both hands, 65 a minute");
        // 5%: faster
        const Run lower = run(b, clock, 10.0, [](double) { return 50.0f; });
        gaps = 0, n = 0;
        for (size_t i = 0; i + 2 < lower.at.size(); i += 2) gaps += lower.at[i + 2] - lower.at[i], n++;
        const double gap5 = n > 0 ? gaps / n : 0;
        std::printf("   (5%%: a beat every %.2f s)\n", gap5);
        expect(gap5 > 0.52 && gap5 < 0.64, "1.0.1: 5% of the most: faster (about 103 a minute)");
        // healed to 33% (between 30 and 36: still low), then 40%: it stops
        const Run mid = run(b, clock, 3.0, [](double) { return 330.0f; });
        const Run healed = run(b, clock, 5.0, [](double) { return 400.0f; });
        expect(!mid.at.empty() && healed.at.size() <= 2 && !healed.low_end,
               "1.0.1: healed: still beating at 33%, stopped at 40% (no flicker at the line)");
        // the option off (or no vibration, or a menu): none, however low
        const Run off = run(b, clock, 5.0, [](double) { return 100.0f; }, false);
        expect(off.at.empty(), "1.0.1: the option off: no beat at 10%");
        // dead (0): none
        const Run dead = run(b, clock, 5.0, [](double) { return 0.0f; });
        expect(dead.at.empty() && !dead.low_end, "1.0.1: nothing left (0, his death or no player): no beat");
    }
    {
        // one low read alone (a blow and at once healed, or a stray number): no beat; a new player object starts the most again
        Beat b;
        run(b, clock, 2.0, [](double) { return 1000.0f; });
        const Run blip = run(b, clock, 3.0, [](double t) { return t < 0.1 ? 200.0f : 1000.0f; });
        expect(blip.at.empty(), "1.0.1: low for 0.1 s only: no beat (it must hold 0.25 s)");
        const Run fresh = run(b, clock, 5.0, [](double) { return 300.0f; }, true, 0x3000000);
        expect(fresh.at.empty() && b.most() == 300.0f, "1.0.1: a new level (a new player object): its own most, no beat at its full");
    }
    std::printf(g_failed == 0 ? "health_beat_test: all cases hold\n" : "health_beat_test: %d case(s) failed\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
