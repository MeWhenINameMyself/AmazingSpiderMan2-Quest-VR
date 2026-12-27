// 1.0.1 (item 56 again) Kept momentum (swing_physics.h SwingTuning.keep): a zip's and a dive's speed goes on through the next
// web, becomes height and speed again as gravity has it, and only the air takes it; off: as 1.0.0, to the bit.
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "../src/native/vr/swing_physics.h"
using namespace tvr;
using quest::Vec3;
static int g_checks = 0, g_failed = 0;
#define CHECK(c, ...) do { g_checks++; if (!(c)) { g_failed++; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static float speed(const Vec3& v) { return quest::length(v); }
static const Vec3 kHand{0, 0, 0.6f};

struct Man {
    SwingState s;
    SwingIn in;
    SwingTuning t = swing_tuning(true, 1, 1);
    Vec3 at{0, 0, 60};
    int id = 0;
    Man(bool keep = true, float drag = 1) { t.keep = keep, t.drag = drag; }
    void web(const Vec3& anchor) {  // a new web, as swing_drive.cpp ride() begins one
        const Vec3 v = s.v;
        s = SwingState{};
        s.v = v;
        in.hold[0] = {true, ++id, anchor, kHand};
        in.hold[1].on = false;
    }
    void step(float dt) { swing_step(s, at, in, t, dt), at = at + s.move * dt; }
    void fly(float seconds, float dt) {  // off the web: the air of swing_drive.cpp (kRiseAfter, kFallAfter are near this)
        for (float u = 0; u < seconds; u += dt) s.v.z -= 17.0f * dt, at = at + s.v * dt;
        in.hold[0].on = false;
    }
};
// a web ahead and above, across no part of his speed: the catch itself takes nothing
static Vec3 ahead(const Man& m, float up = 40) {
    const float v = speed(m.s.v);
    const Vec3 way = m.s.v * (1.0f / v);
    const Vec3 side{-way.z, 0, way.x};
    return m.at + (side.z > 0 ? side : side * -1.0f) * up + kHand;
}

int main() {
    // 1. the catch: a zip's speed (one hand 57, two hands 65), a dive's 60: gone in one step before, kept now
    for (float had : {50.0f, 57.0f, 65.0f, 72.0f}) {
        for (float fps : {36.0f, 72.0f, 90.0f}) {
            Man old(false), now(true);
            for (Man* m : {&old, &now}) m->s.v = {had, 0, 0}, m->web(ahead(*m)), m->step(1 / fps);
            CHECK(speed(old.s.v) < 45.2f, "off: cut at once as 1.0.0, %.1f", speed(old.s.v));
            CHECK(speed(now.s.v) > had - 0.6f, "on, %.0f m/s at %.0f fps: %.2f after the catch", had, fps, speed(now.s.v));
        }
    }
    // 2. level flight's worth of it: the air takes it back smoothly, natural in its time, never under the top speed
    {
        Man m;
        m.s.v = {57, 0, 0};
        m.web(ahead(m, 4000));  // (so long a web: hardly a curve)
        m.t.fall = m.t.rise = 0;
        float last = 57, most_step = 0, at3 = 0, at8 = 0;
        for (int i = 0; i < 72 * 8; i++) {
            m.step(1.0f / 72);
            const float v = speed(m.s.v);
            most_step = std::max(most_step, last - v), last = v;
            if (i == 72 * 3) at3 = v;
            at8 = v;
        }
        CHECK(most_step < 0.08f, "no step takes more than the air does: %.3f m/s", most_step);
        CHECK(at3 > 48.5f && at3 < 53, "3 s after a zip %.1f m/s of 57 (top 45)", at3);
        CHECK(at8 > 45 && at8 < 48, "8 s after it %.1f", at8);
    }
    // 3. drag 0: a pendulum gives all of it back; 3: sooner gone
    {
        float back[3];
        const float drags[3] = {0, 1, 3};
        for (int k = 0; k < 3; k++) {
            Man m(true, drags[k]);
            m.t.rise = m.t.fall;
            m.s.v = {58, 0, 0};
            const float e0 = 0.5f * 58 * 58 + m.t.fall * m.at.z;
            m.web(m.at + Vec3{0, 0, 60} + kHand);
            float worst = 1;
            for (int i = 0; i < 72 * 6; i++) {
                m.step(1.0f / 72);
                const float e = 0.5f * speed(m.s.v) * speed(m.s.v) + m.t.fall * m.at.z;
                worst = std::min(worst, e / e0);
            }
            back[k] = worst;
        }
        CHECK(back[0] > 0.97f, "no drag: his energy stays, %.3f of it after 6 s", back[0]);
        CHECK(back[1] < back[0] && back[2] < back[1] && back[2] > 0.5f, "more drag takes more: %.3f %.3f %.3f", back[0], back[1], back[2]);
    }
    // 4. a deep swing: the drop is worth what gravity gives (it stopped at 45 before), and he comes up as high as he was
    {
        for (bool keep : {false, true}) {
            Man m(keep, 1);
            m.s.v = {38, 0, -8};
            m.at.z = 100;
            m.web(m.at + Vec3{70, 0, 25} + kHand);
            float fast = 0, low = m.at.z;
            for (int i = 0; i < 72 * 3; i++) m.step(1.0f / 72), fast = std::max(fast, speed(m.s.v)), low = std::min(low, m.at.z);
            const float natural = std::sqrt(38 * 38 + 64 + 2 * 17 * (100 - low));
            if (keep) CHECK(fast > 47.5f && fast > 0.95f * natural && fast < natural + 0.5f, "a drop of %.0f m: %.1f m/s (gravity alone %.1f)", 100 - low, fast, natural);
            else CHECK(fast <= 45.05f, "off: %.1f", fast);
        }
    }
    // 5. a zip below the top speed, then a drop: its speed counts too (the first way of this change cut it after 0.3 s)
    {
        Man m;
        m.s.v = {34, 0, -6};
        m.web(m.at + Vec3{60, 0, 50} + kHand);
        zip_begin(m.s, Vec3{12, 0, 0});
        float fast = 0;
        for (int i = 0; i < 72 * 2; i++) m.step(1.0f / 72), fast = std::max(fast, speed(m.s.v));
        CHECK(fast > 48, "a zip at 34 m/s, then the drop: %.1f", fast);
    }
    // 6. the zip itself: at or under the top speed as it was, to a tenth; past it, still a boost
    for (float had : {20.0f, 35.0f, 45.0f, 55.0f, 62.0f}) {
        for (bool both : {false, true}) {
            float got[2];
            for (int k = 0; k < 2; k++) {
                Man m(k == 1);
                m.s.v = {had, 0, 0};
                m.web(ahead(m, 60));
                zip_begin(m.s, Vec3{both ? 24.0f : 12.0f, 0, 0}, both);
                float top = 0;
                for (int i = 0; i < 18; i++) m.step(1.0f / 72), top = std::max(top, speed(m.s.v));
                got[k] = top;
            }
            if (had <= 45) CHECK(std::fabs(got[0] - got[1]) < 0.9f, "%d hand(s) at %.0f: %.1f was %.1f", both ? 2 : 1, had, got[1], got[0]);
            else CHECK(got[1] > had + (both ? 11 : 8) && got[1] <= keep_ceiling(45) + 0.1f, "%d hand(s) at %.0f: %.1f", both ? 2 : 1, had, got[1]);
        }
    }
    // 7. swings that never reach the top speed: the very same to the bit, on or off
    {
        std::mt19937 rnd(7);
        std::uniform_real_distribution<float> u(0, 1);
        int same = 0, runs = 0;
        for (int n = 0; n < 400; n++) {
            Man a(false), b(true);
            const Vec3 v{6 + 12 * u(rnd), 8 * u(rnd) - 4, -4 * u(rnd)}, w{12 + 20 * u(rnd), 10 * u(rnd) - 5, 14 + 16 * u(rnd)};
            a.s.v = b.s.v = v;
            a.web(a.at + w), b.web(b.at + w);
            bool under = true, eq = true;
            for (int i = 0; i < 72 * 6; i++) {
                a.step(1.0f / 72), b.step(1.0f / 72);
                under = under && speed(a.s.v) < 44.9f;
                eq = eq && std::memcmp(&a.at, &b.at, sizeof a.at) == 0 && std::memcmp(&a.s.v, &b.s.v, sizeof a.s.v) == 0;
            }
            if (under) runs++, same += eq;
        }
        CHECK(runs > 200 && same == runs, "under the top speed %d of %d swings the same", same, runs);
    }
    // 8. play: swings, flights and zips for minutes, all options, frame rates: never past the end, never nonsense, no step that
    //    cuts him (what the rope's own catch and the street take is counted out by a web that asks nothing of his way)
    {
        std::mt19937 rnd(11);
        std::uniform_real_distribution<float> u(0, 1);
        double sum[2] = {0, 0}, past = 0, all = 0;
        long fast[2] = {0, 0};
        float worst[2] = {0, 0};
        for (int n = 0; n < 160; n++) {
            const float sp = 0.7f + 0.9f * u(rnd), we = 0.6f + 1.2f * u(rnd), dr = n % 4 == 0 ? 0 : n % 4 == 1 ? 3 : 1;
            const float dt = 1.0f / (n % 3 == 0 ? 36 : n % 3 == 1 ? 72 : 90);
            const bool usual = n % 2;
            const unsigned seed = rnd();
            for (int k = 0; k < 2; k++) {
                std::mt19937 r2(seed);
                Man m(k == 1, dr);
                const SwingTuning t = usual ? swing_tuning(true, 1, 1) : swing_tuning(n % 5 != 0, we, sp);
                m.t.fall = t.fall, m.t.rise = t.rise, m.t.most = t.most, m.t.steer = t.steer, m.t.ground_turn = t.ground_turn;
                m.s.v = {25, 0, 0};
                m.at.z = 80;
                for (int swing = 0; swing < 40; swing++) {
                    const float up = 25 + 35 * u(r2), side = 16 * u(r2) - 8, on = 1.0f + 1.4f * u(r2), off = 0.2f + 0.9f * u(r2);
                    const bool zip = u(r2) < 0.4f, two = u(r2) < 0.3f;
                    const float at = 0.2f + 0.6f * u(r2), size = 5 + 9 * u(r2);
                    const Vec3 lv{m.s.v.x, m.s.v.y, 0};
                    const Vec3 way = speed(lv) > 1 ? lv * (1 / speed(lv)) : Vec3{1, 0, 0};
                    const float before = speed(m.s.v);
                    if (swing % 2 && before > m.t.most + 1) {  // a web that asks nothing of his way: the catch takes nothing
                        m.web(ahead(m, up)), m.in.height = NAN, m.step(dt);
                        worst[k] = std::max(worst[k], before - speed(m.s.v) - 25.0f * dt * 1.8f), fast[k]++;
                    } else {
                        m.web(m.at + way * (up * 0.7f) + Vec3{-way.y, way.x, 0} * side + Vec3{0, 0, up});
                    }
                    m.in.height = m.at.z;
                    bool zipped = false;
                    const float came = speed(m.s.v);  // (rev_mom: a dive may come past the end; nothing makes him faster there)
                    for (float q = 0; q < on; q += dt) {
                        if (zip && !zipped && q >= at) zipped = true, zip_begin(m.s, m.s.v * ((two ? 2 : 1) * size / std::max(1.0f, speed(m.s.v))), two);
                        m.in.height = m.at.z;
                        m.step(dt);
                        const float v = speed(m.s.v);
                        CHECK(std::isfinite(v + m.at.x + m.at.y + m.at.z), "not a number");
                        CHECK(v <= (m.t.keep ? std::max(keep_ceiling(m.t.most) + 0.6f, came + 0.1f) : m.t.most + 20) + (m.t.keep ? 0 : 9), "past the end: %.1f (came %.1f, top %.1f)", v, came, m.t.most);
                        if (usual) sum[k] += v * dt, all += k ? 0 : dt, past += k && v > 45 ? dt : 0;
                    }
                    m.fly(off, dt);
                    if (m.at.z < 5) m.at.z = 80;
                }
            }
        }
        CHECK(fast[1] > 60 && worst[1] < 0.6f, "%ld fast catches in play, the most one took past gravity's own: %.2f m/s", fast[1], worst[1]);
        CHECK(fast[0] > 20 && worst[0] > 5, "off: they did cut (%ld, %.1f m/s)", fast[0], worst[0]);
        std::printf("play at the usual options: %.1f m/s on average (off %.1f), past the top speed %.0f%% of the time on a web\n", sum[1] / all, sum[0] / all, 100 * past / all);
    }
    // 9. swings alone, no zip, for four minutes, let go at each one's rise and caught in the fall: the top speed still ends
    //    what the swings themselves gain; a dive from a height is his
    for (int c = 0; c < 5; c++) {
        const float drags[5] = {1, 1, 0, 3, 1};
        Man m(c != 1, drags[c]);
        if (c == 4) m.t.rise = m.t.fall = 13;  // Real
        m.s.v = {25, 0, 0};
        m.at.z = 100;
        const float dt = 1.0f / 72;
        std::vector<float> v;
        double sum = 0;
        while (v.size() < 72 * 240) {
            const Vec3 way = speed(Vec3{m.s.v.x, m.s.v.y, 0}) > 1 ? Vec3{m.s.v.x, m.s.v.y, 0} * (1 / speed(Vec3{m.s.v.x, m.s.v.y, 0})) : Vec3{1, 0, 0};
            m.web(m.at + way * 38 + Vec3{0, 0, 42} + kHand);
            for (float q = 0; q < 5; q += dt) {
                m.in.height = m.at.z;
                m.step(dt), v.push_back(speed(m.s.v)), sum += v.back();
                if (q > 0.5f && m.s.v.z > 0.45f * speed(m.s.v)) break;
            }
            for (float q = 0; q < 6 && !(q > 0.2f && m.s.v.z < -0.3f * speed(m.s.v) && m.at.z < 120); q += dt) m.fly(dt * 0.5f, dt), v.push_back(speed(m.s.v)), sum += v.back();
            if (m.at.z < 30) m.at.z = 60;
        }
        const double mean = sum / v.size();
        std::sort(v.begin(), v.end());
        const char* names[5] = {"natural", "off (1.0.0)", "drag 0", "drag 3", "Real"};
        std::printf("4 minutes of swings, no zip, %-11s: %.1f m/s on average, half over %.1f, a tenth over %.1f, the most %.1f\n", names[c], mean, v[v.size() / 2], v[v.size() * 9 / 10], v.back());
        CHECK(v.back() <= keep_ceiling(45) + 9, "past the end: %.1f", v.back());
        if (c == 0) CHECK(v[v.size() * 9 / 10] < 60, "swings alone run away: a tenth over %.1f", v[v.size() * 9 / 10]);
    }
    // 10. the zip where he looks: never slower than he was along it; at the usual speeds as it was
    {
        const Vec3 up{0, 0, 1}, x{1, 0, 0};
        for (float had = 5; had <= 75; had += 5) {
            const float off = speed(look_throw({had, 0, 0}, x, up, 4, 1, 45, NAN, false, {}));
            const float on = speed(look_throw({had, 0, 0}, x, up, 4, 1, 45, NAN, false, {}, false, true));
            if (had <= 45) CHECK(off == on, "at %.0f: %.1f, was %.1f", had, on, off);
            CHECK(on >= had - 0.01f && on <= keep_ceiling(45) + 0.01f, "at %.0f: %.1f", had, on);
        }
        CHECK(speed(look_throw({70, 0, 0}, {-1, 0, 0}, up, 4, 1, 45, NAN, false, {}, false, true)) <= 57.1f, "turned right round: not past the zip's own end");
    }
    // 11. (rev_mom) a dive that comes past the end (keep_ceiling 75): the air takes it back, at drag 0 too; the web's catch cut
    //     90 -> 75 m/s in one step. Nothing of the web's makes him faster there
    for (float had : {76.0f, 80.0f, 90.0f, 99.0f}) {
        for (float drag : {0.0f, 1.0f, 3.0f}) {
            for (float fps : {24.0f, 36.0f, 72.0f, 120.0f}) {
                Man m(true, drag);
                m.at.z = 300;
                m.s.v = {had * 0.8f, 0, -had * 0.6f};
                m.web(ahead(m, 80));
                float last = had, worst = 0, more = 0, at15 = 0;
                for (float q = 0; q < 1.5f; q += 1 / fps) {
                    m.step(1 / fps);
                    const float v = speed(m.s.v);
                    if (last > 75) worst = std::max(worst, (last - v) * fps), more = std::max(more, v - last);
                    last = at15 = v;
                }
                const float air = kAirDrag * std::max(1.0f, drag) * (had * had - 45 * 45);
                CHECK(worst < air + 18, "%.0f m/s, drag %.0f, %.0f fps: %.1f m/s2 taken at the most (the air %.1f, gravity 17)", had, drag, fps, worst, air);
                CHECK(more < 0.02f, "%.0f m/s, drag %.0f, %.0f fps: %.2f m/s faster in a step past the end", had, drag, fps, more);
                CHECK(at15 < 76, "%.0f m/s, drag %.0f, %.0f fps: %.1f 1.5 s on", had, drag, fps, at15);
            }
        }
    }
    // 12. (rev_mom) let go in a zip's burst: what the zip gives held, never more (two hands from 45: 72, held 65); off: all of it
    for (float had : {30.0f, 45.0f, 60.0f, 72.0f}) {
        for (bool both : {false, true}) {
            for (bool keep : {false, true}) {
                Man m(keep);
                m.s.v = {had, 0, 0};
                m.web(ahead(m, 60));
                m.step(1.0f / 72);
                const float v0 = speed(m.s.v);
                zip_begin(m.s, Vec3{both ? 27.0f : 12.0f, 0, 0}, both);
                Man held = m;
                float top = 0;
                for (int i = 0; i < 18; i++) held.step(1.0f / 72), top = std::max(top, speed(held.s.v));
                for (int i = 0; i < 12; i++) {
                    m.step(1.0f / 72);
                    const Vec3 all = m.s.v + m.s.zip, gone = leave_speed(m.s, m.t);
                    if (!keep) CHECK(std::memcmp(&all, &gone, sizeof all) == 0, "off: the rest of the zip his, %.1f of %.1f", speed(gone), speed(all));
                    else CHECK(speed(gone) <= top + 0.6f && speed(gone) >= speed(m.s.v) - 1e-3f && speed(gone) > std::min(v0 + (both ? 14 : 10), top - 1.5f),
                               "%d hand(s) from %.0f, let go %d steps in: %.1f (on the web %.1f, held to the end %.1f)", both ? 2 : 1, had, i + 1, speed(gone), speed(m.s.v), top);
                }
            }
        }
    }
    // 13. (rev_mom) the zip where he looks, at any angle to his way: no slower than what he takes with him (65 m/s, 45 degrees
    //     aside: 57 up to then); at the usual speeds to the bit as it was; a zip none the less only to the end
    for (float had = 5; had <= 95; had += 5) {
        for (int deg = 0; deg <= 180; deg += 15) {
            for (bool both : {false, true}) {
                const float a = deg / 57.29578f, with = std::cos(a);
                const float takes = had * (with >= 0 ? kLookKeepAside + (1 - kLookKeepAside) * with : kLookKeepAside + (kLookKeepAside - kLookKeepBack) * with);
                const Vec3 look{std::cos(a), std::sin(a), 0};
                const float off = speed(look_throw({had, 0, 0}, look, {0, 0, 1}, 4, 1, 45, NAN, false, {}, both));
                const float on = speed(look_throw({had, 0, 0}, look, {0, 0, 1}, 4, 1, 45, NAN, false, {}, both, true));
                if (had <= 45) CHECK(off == on, "at %.0f, %d deg: %.1f, was %.1f", had, deg, on, off);
                CHECK(on >= takes - 0.01f && on >= off, "at %.0f, %d deg: %.1f, he takes %.1f with him (off %.1f)", had, deg, on, takes, off);
                CHECK(on <= std::max(keep_ceiling(45), takes) + 0.01f, "at %.0f, %d deg: %.1f past the end", had, deg, on);
            }
        }
    }
    // 14. (rev_mom) the option switched while he swings: off cuts as 1.0.0, on again begins with what he has then (a zip of the
    //     time it was off was cut in one step by what was kept before)
    {
        Man m;
        m.s.v = {20, 0, 0};
        m.web(ahead(m, 60));
        for (int i = 0; i < 10; i++) m.step(1.0f / 72);
        m.t.keep = false;
        m.s.v = m.s.v * (45 / speed(m.s.v));
        m.step(1.0f / 72);
        zip_begin(m.s, m.s.v * (12 / speed(m.s.v)));
        for (int i = 0; i < 14; i++) m.step(1.0f / 72);
        const float zipped = speed(m.s.v);
        CHECK(zipped > 55, "off: a zip %.1f", zipped);
        m.t.keep = true;
        m.step(1.0f / 72);
        CHECK(speed(m.s.v) > zipped - 0.5f, "on again after it: %.1f of %.1f", speed(m.s.v), zipped);
        m.t.keep = false;
        m.s.over = 0;
        m.step(1.0f / 72);
        CHECK(speed(m.s.v) < 45.1f, "off again: %.1f", speed(m.s.v));
    }
    // 15. (rev_mom) nothing but a zip or a drop makes his energy: rides by chance (hands that pull, two webs, a web taken over by
    //     the other hand, 24 frames a second to steps of 0.1 s, all drags, from up to 95 m/s): never more of it than he came
    //     with, or than his top speed is worth where he is; what is kept never more than he has; he moves as fast as he goes
    {
        std::mt19937 r(5);
        const auto u = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        float worst = 0, apart = 0, kept_over = 0;
        for (int run = 0; run < 1500; run++) {
            Man m(true, run % 4 == 0 ? 0.0f : run % 4 == 1 ? 3.0f : 1.0f);
            m.at.z = 60;
            m.s.v = {run % 2 ? u(10, 45) : u(40, 95), u(-10, 10), u(-20, 8)};
            const float pulls = run % 3 ? 0.0f : u(0.1f, 0.45f), beat = u(1, 3), top2 = m.t.most * m.t.most;
            const auto web = [&](int h) {
                const Vec3 way = m.s.v * (1 / std::max(1.0f, speed(m.s.v)));
                m.in.hold[h] = {true, ++m.id, m.at + way * u(5, 60) + Vec3{u(-10, 10), u(-10, 10), u(8, 60)}, kHand};
            };
            web(0);
            if (run % 5 == 0) web(1);
            float most = std::max(speed(m.s.v) * speed(m.s.v), top2) + 2 * m.t.fall * m.at.z;
            for (float q = 0; q < 6;) {
                const float dt = run % 5 == 0 ? 1.0f / 24 : run % 5 == 1 ? 1.0f / 36 : run % 5 == 2 ? 1.0f / 72 : run % 5 == 3 ? 1.0f / 120 : u(0.008f, 0.1f);
                for (int h = 0; h < 2; h++) {
                    const Vec3 d = m.in.hold[h].anchor - m.at;
                    m.in.hold[h].hand = kHand - d * (pulls * (1 + std::sin(beat * 6.28f * q + h)) / std::max(0.1f, speed(d)));
                }
                if (u(0, 1) < 0.01f) {
                    const int h = u(0, 1) < 0.5f;
                    if (m.in.hold[1 - h].on && m.in.hold[h].on) m.in.hold[h].on = false;
                    else if (m.in.hold[1 - h].on) m.in.hold[h] = m.in.hold[1 - h], m.in.hold[h].id = ++m.id;
                }
                m.step(dt), q += dt;
                const float v2 = speed(m.s.v) * speed(m.s.v), z = 2 * m.t.fall * m.at.z;
                most = std::max(most, top2 + z);
                if (v2 > 52 * 52) worst = std::max(worst, v2 + z - most);
                kept_over = std::max(kept_over, m.s.kept - v2);
                if (pulls == 0 && v2 > top2 + 100) apart = std::max(apart, speed(m.s.v) - speed(m.s.move));
            }
        }
        CHECK(worst < 90, "energy out of nothing: %.0f m2/s2 (at 60 m/s %.1f m/s)", worst, worst / 120);
        CHECK(kept_over < 1, "kept more than he has: %.1f m2/s2", kept_over);
        CHECK(apart < 6, "he moves %.1f m/s slower than he goes", apart);
    }
    // 16. (rev_mom) two minutes on ONE web, the swings' own gain (Boosted) alone. As far as 60 m of web it ends at the top speed
    //     as in 1.0.0; on the longest (90 to 100 m) he comes down from 80 to 100 m up and has that drop's speed below: about
    //     55 m/s, the air holds it there; with no drag it ends too
    for (float rope : {30.0f, 60.0f, 90.0f, 100.0f}) {
        for (float drag : {0.0f, 1.0f}) {
            Man m(true, drag);
            m.at.z = 300;
            m.s.v = {30, 0, 0};
            m.web(m.at + Vec3{0, 0, rope} + kHand);
            float fast = 0;
            for (int i = 0; i < 72 * 120; i++) m.step(1.0f / 72), fast = std::max(fast, speed(m.s.v));
            CHECK(fast < (rope <= 60 ? 49 : drag > 0 ? 56 : 63), "two minutes on one web of %.0f m, drag %.0f: %.1f m/s", rope, drag, fast);
        }
    }
    // 17. (rev_mom) a throw given him on his web from outside (swing_drive.cpp take_zip) is his; the end with the option Swing
    //     speed at its most; a plain let-go; a second zip while the first is the same one still, and after it; one hand's after
    //     both hands' is one hand's
    {
        Man m;
        m.s.v = {40, 0, 0};
        m.web(ahead(m, 60));
        for (int i = 0; i < 20; i++) m.step(1.0f / 72);
        m.s.v = m.s.v * (62 / speed(m.s.v));
        m.step(1.0f / 72);
        CHECK(speed(m.s.v) > 61.3f, "thrown at 62 on his web: %.1f", speed(m.s.v));
        CHECK(keep_ceiling(72) == kKeepMost && kKeepMost == 95.0f && keep_ceiling(45) == 75.0f, "the end: %.0f, %.0f", keep_ceiling(72), keep_ceiling(45));
        const Vec3 gone = leave_speed(m.s, m.t);
        CHECK(std::memcmp(&gone, &m.s.v, sizeof gone) == 0, "a plain let-go: %.1f of %.1f", speed(gone), speed(m.s.v));
        const auto twice = [&](float after, bool first_both, float size) {
            Man k;
            k.s.v = {45, 0, 0};
            k.web(ahead(k, 80));
            k.step(1.0f / 72);
            const auto zip = [&](float z, bool both) { zip_begin(k.s, k.s.v * (z / speed(k.s.v)), both); };
            zip(first_both ? 20.0f : 10.0f, first_both);
            float top = 0, before = 0;
            for (float q = 0; q < after; q += 1.0f / 72) k.step(1.0f / 72);
            before = speed(k.s.v);
            zip(size, false);
            for (int i = 0; i < 14; i++) k.step(1.0f / 72), top = std::max(top, speed(k.s.v));
            return first_both ? top - before : top;
        };
        CHECK(twice(0.3f, false, 10) < 57.1f, "a second pull 0.3 s after the first: %.1f (1.0.0: 55 to 57)", twice(0.3f, false, 10));
        CHECK(twice(0.7f, false, 10) > 59, "a new zip 0.7 s after the first: %.1f", twice(0.7f, false, 10));
        CHECK(twice(0.8f, true, 24) < 12.6f && twice(0.8f, true, 24) > 9, "one hand (strength 2) after both hands': +%.1f", twice(0.8f, true, 24));
    }
    // (item 64) the yank strength: 1 and less to the bit as before; past it a zip at full speed really is stronger, step by
    // step, one hand and both, kept momentum on and off; never past what the city bears; the wall launch's bounds in order
    for (bool keep : {true, false}) {
        for (bool both : {false, true}) {
            float last = 0;
            for (float s : {0.5f, 1.0f, 1.5f, 2.0f, 3.0f}) {
                float top[2] = {0, 0};
                for (int k = 0; k < 2; k++) {
                    Man m(keep);
                    if (k) m.t.most = 72;
                    const float had = m.t.most;
                    m.s.v = {had, 0, 0};
                    m.web(ahead(m, 60));
                    m.s.big = zip_big(s);
                    zip_begin(m.s, Vec3{boost_speed(6, s) * (both ? 2 : 1), 0, 0}, both);
                    for (int i = 0; i < 20; i++) m.step(1.0f / 72), top[k] = std::max(top[k], speed(m.s.v));
                }
                CHECK(top[1] <= kKeepMost + 0.7f, "keep %d both %d x%.1f at the fastest swing speed: %.1f", keep, both, s, top[1]);
                if (s > 1) CHECK(top[0] > last + 3, "keep %d both %d x%.1f from 45: %.1f, the step before %.1f", keep, both, s, top[0], last);
                if (s <= 1) CHECK(top[0] <= 45 + (both ? 20 : 12) + 0.7f, "x%.1f: as before, %.1f", s, top[0]);
                if (keep) std::printf("yank x%.1f, %s: 45 m/s -> %.1f\n", s, both ? "both hands" : "one hand", top[0]);
                last = top[0];
            }
        }
    }
    for (float s : {NAN, 0.0f, 0.5f, 1.0f, 2.0f, 3.0f, 99.0f}) {
        const LaunchThrow l = launch_throw({0, 0, 1.5f}, {8, 0, 30}, {0, 0, 1}, 6, s, 1);
        CHECK(std::isfinite(l.speed) && l.speed <= launch_cap(s) + 0.01f && l.speed >= 7.9f, "a wall launch at x%.1f: %.1f m/s", s, l.speed);
    }
    CHECK(zip_big(NAN) == 1 && zip_big(0.5f) == 1 && zip_big(99) == kZipStrengthMost && keep_ceiling(45, 1) == keep_ceiling(45) && launch_cap(1) == kLaunchCap, "at 1 and in nonsense: as before");
    std::printf("swing_keep_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
