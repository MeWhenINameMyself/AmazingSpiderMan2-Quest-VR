// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 96): the still view (vr/steady_view.h): his animated head as wild as in the owner's logs, the eyes over his place.
// Built and run by tools/test_steady_view.py.
#include <cstdarg>
#include <cstdio>
#include <random>

#include "vr/steady_view.h"

using namespace tvr;
using quest::Vec3;

namespace {
int g_bad = 0, g_all = 0;
void check(bool ok, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    std::printf(ok ? "ok   " : "FAIL ");
    std::vprintf(fmt, a);
    std::printf("\n");
    va_end(a);
    g_all++, g_bad += ok ? 0 : 1;
}
constexpr float kDt = 1.0f / 72.0f, kS = 100.0f;
struct Run {
    SteadyView v;
    long f = 10;
    Vec3 place{1000, 2000, 300}, joint{1000, 2000, 454.5f};
    SteadyView::Out at(bool held, bool calm) { return v.step({f, kDt, kS, held, calm, joint, place, {0, 0, 1}, joint}); }
    SteadyView::Out next(bool held, bool calm = false) { f++; return at(held, calm); }
    void head(float x, float y, float z) { joint = place + Vec3{x * kS, y * kS, z * kS}; }
};
}  // namespace

int main() {
    {  // calm, then a fight: guard, ducks, lunges, a flip
        Run r;
        for (int i = 0; i < 200; i++) r.head(0.08f, 0, 1.55f + 0.004f * std::sin(i * 0.05f)), r.next(false, true);
        check(std::fabs(r.v.calm() - 155.0f) < 0.6f, "his calm height is learned (%.1f units)", r.v.calm());
        float low = 9, high = 0, jolt = 0, last = 0, lastraw = 1.55f, aside = 0, rawlow = 9, rawhigh = 0;
        std::mt19937 rng(7);
        for (int i = 0; i < 72 * 30; i++) {
            const float t = i * kDt;
            const bool flip = i % 400 > 330;
            const float z = flip ? 1.0f + 1.0f * std::sin((i % 400 - 330) * 0.0897f) : 1.25f + 0.3f * std::sin(t * 5.1f) + 0.12f * std::sin(t * 17);
            r.head(0.5f * std::sin(t * 3.3f), 0.35f * std::sin(t * 4.7f), z);
            const auto o = r.next(true);
            const float over = (o.head.z - r.place.z) / kS;
            rawlow = std::min(rawlow, z), rawhigh = std::max(rawhigh, z);
            if (i > 30) {
                low = std::min(low, over), high = std::max(high, over);
                aside = std::max(aside, quest::length(Vec3{o.head.x - r.place.x, o.head.y - r.place.y, 0}) / kS);
            }
            if (i > 0) jolt = std::max(jolt, std::fabs(over - last) - std::fabs(z - lastraw));  // (more than his own head moved)
            last = over, lastraw = z;
        }
        check(high - low < 0.002f && std::fabs(low - 1.55f) < 0.006f, "his head goes from %.2f to %.2f m, the eyes stay at %.3f to %.3f", rawlow, rawhigh, low, high);
        check(aside < 0.002f, "his lunges and sways move the eyes %.4f m aside", aside);
        check(jolt < 0.02f, "it begins without a jolt: %.3f m in a frame at most beyond what his own head moved", jolt);
        // and it lets go again as gently
        float leave = 0;
        r.head(0, 0, 1.3f);
        Vec3 was = r.next(true).head;
        for (int i = 0; i < 60; i++) {
            const Vec3 now = r.next(false).head;
            leave = std::max(leave, quest::length(now - was) / kS), was = now;
        }
        check(leave < 0.02f && quest::length(was - r.joint) < 0.01f, "let go: %.3f m in a frame at most, and his own head has the eyes again", leave);
    }
    {  // his place moves: a run, a kerb, stairs, a dash at an enemy, a jump
        Run r;
        for (int i = 0; i < 100; i++) r.head(0, 0, 1.545f), r.next(true);
        float lag = 0, jolt = 0, last = 0;
        for (int i = 0; i < 300; i++) {
            r.place.x += 7.0f * kDt * kS;
            r.head(0.2f, 0, 1.4f + 0.07f * std::sin(i * 0.26f));
            const auto o = r.next(true);
            lag = std::max(lag, std::fabs(o.head.x - r.place.x) / kS), jolt = std::max(jolt, std::fabs(o.head.z - r.place.z - 154.5f) / kS);
        }
        check(lag < 0.001f && jolt < 0.001f, "a run at 7 m/s: the eyes with him (%.4f m behind), no bob (%.4f m)", lag, jolt);
        float step = 0;
        last = r.next(true).head.z;
        for (int i = 0; i < 200; i++) {
            if (i % 40 == 0) r.place.z += 0.18f * kS;
            r.head(0, 0, 1.5f);
            const float z = r.next(true).head.z;
            step = std::max(step, std::fabs(z - last) / kS), last = z;
        }
        check(step < 0.05f && std::fabs(last - r.place.z - 154.5f) < 3, "stairs of 18 cm: %.3f m in a frame at most", step);
        float speed = 0, behind = 0;
        for (int i = 0; i < 90; i++) {
            const float t = i * kDt, z0 = r.place.z;
            r.place.z += (5.0f - 9.8f * t) * kDt * kS;
            r.head(0, 0, 1.2f);
            const auto o = r.next(true);
            behind = std::max(behind, std::fabs(o.head.z - r.place.z - 154.5f) / kS), speed = std::max(speed, std::fabs(r.place.z - z0));
        }
        check(behind < 0.22f, "a jump at 5 m/s: the eyes at most %.2f m behind his place", behind);
        for (int i = 0; i < 60; i++) r.head(0, 0, 1.5f), r.next(true);
        Vec3 was = r.next(true).head;
        r.place.x += 0.9f * kS, r.head(0, 0, 1.5f);  // the game puts him at an enemy in one step
        float most = 0;
        for (int i = 0; i < 60; i++) {
            const Vec3 now = r.next(true).head;
            most = std::max(most, quest::length(now - was) / kS), was = now;
        }
        check(most < 0.16f && std::fabs(was.x - r.place.x) < 1, "put 90 cm off in one step: the eyes %.2f m in a frame at most, there in the end", most);
        r.place.x += 40 * kS, r.head(0, 0, 1.5f);
        check(std::fabs(r.next(true).head.x - r.place.x) < 1, "another place altogether: there at once");
    }
    {  // the camera is built more than once a frame, with the same or a newer joint
        Run a, b;
        float off = 0;
        for (int i = 0; i < 300; i++) {
            a.head(0.1f, 0, 1.3f + 0.2f * std::sin(i * 0.2f)), b.joint = a.joint;
            const bool held = i > 100 && i < 220;
            const auto one = a.next(held, !held);
            b.next(held, !held), b.at(held, !held);
            const auto two = b.at(held, !held);
            off = std::max(off, quest::length(one.head - two.head));
        }
        check(off < 0.001f, "three builds of a frame are one step (%.5f units apart)", off);
    }
    // (review98) his body is as big in the game's units whatever the World size (20 to 500): held, the eyes stay where his calm head is
    for (const float sc : {60.0f, 80.0f, 100.0f, 150.0f, 250.0f}) {
        for (const bool learns : {false, true}) {
            SteadyView v;
            float off = 0;
            const Vec3 place{1000, 2000, 300};
            for (int i = 0; i < 400; i++) {
                const bool held = i > 200;
                const Vec3 joint = place + Vec3{4, 0, held ? 120.0f : 158.0f};
                const auto o = v.step({i, kDt, sc, held, learns && !held, joint, place, {0, 0, 1}, joint});
                if (i > 300) off = std::max(off, std::fabs(o.head.z - place.z - (learns ? 158.0f : 154.5f)));
            }
            check(off < 0.6f, "World size %.0f, his calm height %s: the held eyes %.1f units off where his calm head is", sc, learns ? "learned" : "not learned yet", off);
        }
    }
    {  // (review98) a dash at an enemy that ends dead: the eyes stop with him, they do not go on past his place and come back
        for (const float mps : {8.0f, 12.0f, 18.0f}) {
            Run r;
            for (int i = 0; i < 100; i++) r.head(0, 0, 1.545f), r.next(true);
            for (int i = 0; i < 18; i++) r.place.y += mps * kDt * kS, r.head(0, 0, 1.4f), r.next(true);
            float past = 0;
            for (int i = 0; i < 60; i++) r.head(0, 0, 1.4f), past = std::max(past, (r.next(true).head.y - r.place.y) / kS);
            check(past < 0.01f, "a dash of %.0f m/s stops dead: the eyes go %.2f m past him", mps, past);
        }
    }
    {  // (review98) he stands and does nothing, held (steady_view 2): the idle breathes, sways, looks at his feet for 3 s: the eyes stay
        Run r;
        for (int i = 0; i < 72 * 6; i++) r.head(0, 0, 1.54f), r.next(true, true);
        float low = 1e9f, high = -1e9f;
        for (int i = 0; i < 72 * 60; i++) {
            const float t = i * kDt, turn = std::fmod(t, 15.0f);
            r.head(0.05f * std::sin(t), 0, 1.54f + 0.02f * std::sin(t * 1.57f) - (turn > 9 && turn < 12 ? 0.18f * std::sin((turn - 9) * 1.0472f) : 0));
            const float over = r.next(true, true).head.z - r.place.z;
            low = std::min(low, over), high = std::max(high, over);
        }
        check(high - low < 1.0f, "a minute of his idle (breath 2 cm, fidgets 18 cm): the held eyes go %.2f cm up and down", high - low);
        // another body (12 cm taller): learned, and gently
        float fast = 0, last = r.next(true, true).head.z;
        for (int i = 0; i < 72 * 25; i++) {
            r.head(0, 0, 1.66f);
            const float z = r.next(true, true).head.z;
            fast = std::max(fast, std::fabs(z - last)), last = z;
        }
        check(std::fabs(last - r.place.z - 166.0f) < 1.0f && fast < 0.2f, "a taller body: his height %.1f units after 25 s, %.2f cm in a frame at most", last - r.place.z, fast);
    }
    {  // (review98) a run down some stairs: the ground's state lost for a moment at every one; then a jump, a fall, a web
        Run r;
        SteadyFeet on;
        double t = 0;
        float low = 1e9f, high = -1e9f;
        for (int i = 0; i < 100; i++) r.head(0, 0, 1.3f), r.next(on.step(true, false, false, t += kDt));
        for (int i = 0; i < 72 * 6; i++) {
            const bool air = i % 30 > 8 && i % 30 < 24;  // (0.2 s)
            r.place.x += 7 * kDt * kS, r.head(0.2f, 0, 1.3f + 0.07f * std::sin(i * 0.26f));
            const float over = r.next(on.step(!air, air, false, t += kDt)).head.z - r.place.z;
            low = std::min(low, over), high = std::max(high, over);
        }
        check(high - low < 0.2f, "off the ground for 0.2 s at every stair: the eyes go %.1f cm up and down", high - low);
        bool jump = true;
        for (int i = 0; i < 70; i++) jump = on.step(false, true, false, t += kDt) && jump;
        for (int i = 0; i < 72; i++) on.step(false, true, false, t += kDt);
        const bool fall = on.step(false, true, false, t += kDt);
        on.step(true, false, false, t += kDt);
        const bool web = on.step(false, true, true, t += kDt), after = on.step(false, true, false, t += kDt);
        check(jump && !fall && !web && !after, "a jump of a second is held on, a long fall and a web are not");
    }
    {  // (review98) back from a cutscene, a menu or a loading into a fight, he in his guard: the view stands where it will be held at once
        Run r;
        for (int i = 0; i < 200; i++) r.head(0, 0, 1.545f), r.next(true);
        r.f += 400;
        r.place.x += 700, r.head(0.3f, 0, 1.15f);
        float low = 1e9f, high = -1e9f;
        for (int i = 0; i < 60; i++) {
            const float over = r.next(true).head.z - r.place.z;
            low = std::min(low, over), high = std::max(high, over);
        }
        check(high - low < 0.5f, "his first second after a cutscene: the held eyes go %.1f cm up and down", high - low);
    }
    {  // nothing it is given breaks it; off it changes nothing
        Run r;
        bool same = true, fine = true;
        for (int i = 0; i < 200; i++) r.head(0.3f, 0, 0.6f), same = same && quest::length(r.next(false).head - r.joint) == 0;
        check(same, "not held: the eyes exactly where they were");
        for (int i = 0; i < 200; i++) {
            if (i % 9 == 0) r.joint.x = NAN;
            else r.head(0, 0, 1.4f);
            if (i % 31 == 0) r.f += 50;
            const auto o = r.next(true);
            fine = fine && (std::isfinite(o.head.x + o.head.y + o.head.z) || i % 9 == 0);
        }
        check(fine, "a lost read or lost frames: no broken place");
    }
    std::printf("steady_view_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
