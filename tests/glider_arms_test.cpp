// 1.0.1 (item 80) vr/glider_arms.h: the bombs' throw, flight, fuse and blast, the ram. tools/test_glider.py builds and runs it.
#include <cstdio>
#include "vr/glider_arms.h"
using namespace tvr;
using namespace tvr::glider_arms;
static int g_all = 0, g_bad = 0;
#define CHECK(ok, ...) do { g_all++; if (!(ok)) g_bad++, std::printf("FAIL "), std::printf(__VA_ARGS__), std::printf("\n"); } while (0)
static unsigned s_dice = 3;
static float rnd(float a, float b) { return s_dice = s_dice * 1103515245u + 12345u, a + (b - a) * static_cast<float>((s_dice >> 8) & 0xffff) / 65535.0f; }
int main() {
    const Vec3 up{0, 0, 1};
    constexpr float kDt = 1.0f / 72.0f;
    // a street at z 0: flown until it goes off
    const auto fly = [&](Vec3 from, Vec3 v, const Body* who, int n, float& took, int& beeps, int& hops) {
        Bomb b;
        b.take(1, 0), b.fly(from, v, 0);
        double now = 0;
        for (int i = 0; i < 1000; i++) {
            now += kDt;
            const Vec3 to = b.next(up, kDt);
            const bool met = to.z < kBombR && b.at.z >= 0;
            Vec3 where = to;
            where.z = 0;
            const bool off = b.step(up, met, where, up, who, n, now, kDt);
            beeps += b.beep(now) ? 1 : 0;
            if (off) return took = static_cast<float>(now), hops = b.hops, b.at;
        }
        return took = 1e9f, b.at;
    };
    {  // onto the empty street: it hops, beeps, goes off soon after
        float t = 0;
        int beeps = 0, hops = 0;
        const Vec3 at = fly({0, 0, 1.5f}, {0, 10, 2}, nullptr, 0, t, beeps, hops);
        CHECK(t > kFuse + 0.4f && t < kFuse + 1.2f && beeps >= 6 && hops >= 2, "the street: off after %.2f s, %d beeps, %d hops", t, beeps, hops);
        CHECK(at.z > -0.01f && at.z < 1.0f && at.y > 6 && at.y < 14, "... where it rolled (%.1f m on, %.2f up)", at.y, at.z);
        beeps = hops = 0;
        fly({0, 0, 4000}, {0, 1, 0}, nullptr, 0, t, beeps, hops);
        CHECK(std::fabs(t - kFliesMost) < 0.05f, "from the sky: off in the air after %.1f s", t);
    }
    int hit = 0, meant = 0, wrong = 0;
    for (int k = 0; k < 400; k++) {  // thrown roughly at one of several: it finds that one, from the street and from the glider
        Body who[4];
        for (int i = 0; i < 4; i++) who[i] = {i + 1, i == 3, {rnd(-12, 12), rnd(5, 20), rnd(0, 0.5f)}, 1.8f};
        const Vec3 from{0, 0, 1.4f + (k % 2) * rnd(0, 6)}, d = middle(who[0], up) - from, dl = d - up * dot3(d, up);
        const float far = quest::length(dl), s = rnd(9, 14), t = far / s, off = rnd(-0.15f, 0.15f);
        const Vec3 f = dl * (1 / far), r{f.y, -f.x, 0};
        const Vec3 v = (f * std::cos(off) + r * std::sin(off)) * s + up * ((dot3(d, up) + 0.5f * kG * t * t) / t + rnd(-3, 3));
        bool alone = true;
        for (int i = 1; i < 3; i++) {
            const Vec3 o = middle(who[i], up) - from, ol = o - up * dot3(o, up);
            alone = alone && std::acos(std::clamp(dot3(ol, f) / quest::length(ol), -1.0f, 1.0f)) > 0.45f;
        }
        const Vec3 civ = who[3].foot - from;
        alone = alone && std::acos(std::clamp(dot3(civ - up * civ.z, f) / quest::length(civ - up * civ.z), -1.0f, 1.0f)) > 0.45f;
        if (!alone) continue;
        const Vec3 thrown = throw_speed(v * (1 / kArm), k % 2 ? Vec3{rnd(-8, 8), rnd(-8, 8), 0} : Vec3{}, from, up, who, 4, true);
        float took = 0;
        int beeps = 0, hops = 0;
        const Vec3 at = fly(from, thrown, who, 4, took, beeps, hops);
        meant++, hit += off_body(who[0], up, at) < 0.45f && beeps == 0, wrong += off_body(who[3], up, at) < 0.45f;
    }
    CHECK(meant > 60 && hit > meant * 95 / 100 && wrong == 0, "of %d throws at one of them %d meet him, %d a passer-by", meant, hit, wrong);
    int through = 0;
    for (int k = 0; k < 200; k++) {  // the hardest throw in the longest frame (50 ms): 1.7 m a step, never through somebody
        const Body b{1, false, {0, 4 + rnd(0, 1.7f), 0}, 1.8f};
        Bomb o;
        o.take(0, 0), o.fly({0, 0, 1.2f}, {0, kThrowMost, 0}, 0);
        bool met = false;
        for (int i = 1; i < 8 && !met; i++) met = o.step(up, false, {}, up, &b, 1, i * 0.05, 0.05f);
        through += met ? 0 : 1;
    }
    CHECK(through == 0, "never through somebody (%d of 200)", through);
    CHECK(quest::length(throw_speed({0, 0.5f, 0}, {}, {}, up, nullptr, 0, true)) < kThrowLeast, "let go softly: it drops");
    CHECK(quest::length(throw_speed({0, 60, 0}, {}, {}, up, nullptr, 0, true)) < kThrowMost + 0.1f, "never faster than it may");
    CHECK(blast_at(0.5f) == 1 && blast_at(kBlast) == 0 && blast_at(3) > 0.4f && blast_at(3) < 0.7f && blast_punches(1) == 5 && blast_punches(0) == 0, "the blast wears off with the way");
    {  // the nose
        const Body b{1, false, {0, 1.2f, 0}, 1.8f}, civ{2, true, {0, 1.2f, 0}, 1.8f};
        const Vec3 feet{0, 0, 0.45f};
        CHECK(ram(feet, {0, 24, 0}, up, b, kDt) > 2 && ram(feet, {0, 46, 0}, up, b, kDt) == 5, "rammed: %.1f punches at 24 m/s", ram(feet, {0, 24, 0}, up, b, kDt));
        CHECK(ram(feet, {0, 6, 0}, up, b, kDt) == 0 && ram(feet, {0, -24, 0}, up, b, kDt) == 0 && ram(feet, {24, 0, 0}, up, b, kDt) == 0, "slow, away, past him: no");
        CHECK(ram(feet, {0, 24, 0}, up, civ, kDt) == 0, "a passer-by never");
        CHECK(ram({0, 0, 6}, {0, 24, 0}, up, b, kDt) == 0, "from 6 m over him: no");
        int missed = 0;
        for (int k = 0; k < 200; k++) {  // at any speed, any frame: never flown through
            const float s = rnd(10, 46);
            bool got = false;
            for (float y = -5 + rnd(0, 0.6f); y < 5; y += s * kDt) got = got || ram({rnd(-0.3f, 0.3f), y, 0.45f}, {0, s, 0}, up, b, kDt) > 0;
            missed += got ? 0 : 1;
        }
        CHECK(missed == 0, "never flown through (%d of 200)", missed);
    }
    std::printf("glider_arms_test: %d checks, %d failed; %d of %d throws met the one they were for\n", g_all, g_bad, hit, meant);
    return g_bad != 0;
}
