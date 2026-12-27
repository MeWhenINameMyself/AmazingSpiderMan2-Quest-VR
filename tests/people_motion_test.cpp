// vr/people_motion.h: the weight on his web, in his hand, in the air (items 65, 73).
#include <cstdio>
#include "vr/people_motion.h"
using namespace tvr::people_motion;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
struct Place { float ground = 0, wall_y = 1e9f; };  // a floor and a wall facing -y
static int ray(void* c, Vec3 a, Vec3 b, Vec3& hit) {
    const Place& p = *static_cast<Place*>(c);
    float t = 2;
    if (a.z > p.ground && b.z <= p.ground) t = std::min(t, (a.z - p.ground) / (a.z - b.z));
    if (a.y < p.wall_y && b.y >= p.wall_y) t = std::min(t, (p.wall_y - a.y) / (b.y - a.y));
    if (t > 1) return 0;
    return hit = a + (b - a) * t, 1;
}
constexpr float kDt = 1 / 72.0f;
int main() {
    Place place;
    const World w{ray, &place};
    {  // standing on the line; the yank brings him; stronger slider and stronger pull bring him faster; the line never grows again
        float reach[3] = {};
        const float strong[3] = {1, 1, 2}, pull[3] = {1.2f, 4.0f, 4.0f};
        for (int k = 0; k < 3; k++) {
            Body b;
            b.stand({0, 8, 0}, {0, -1, 0});
            CHECK(std::fabs(b.face().y + 1) < 1e-4f && std::fabs(b.feet().z) < 1e-4f, "stands, looks at him");
            Line l;
            const Vec3 hand{0, 0.4f, 1.4f};
            for (int i = 0; i < 60; i++) line_step(b, l, hand, {0, 0, 0}, w, kDt);
            CHECK(l.stands && std::fabs(b.middle.y - 8) < 1e-4f, "a line alone moves nobody");
            yank(b, l, hand, pull[k], strong[k]);
            CHECK(!l.stands && b.v.y < -3, "the yank takes him: %g", b.v.y);
            reach[k] = -b.v.y;
            float was = l.length;
            bool grew = false, under = false;
            for (int i = 0; i < 200; i++) {
                line_step(b, l, hand, {0, 0, 0}, w, kDt);
                grew = grew || l.length > was + 1e-4f, was = l.length, under = under || b.middle.z < kFlat - 0.02f;
            }
            CHECK(!grew && !under && good(b), "the line only shortens, he never sinks");
        }
        CHECK(reach[1] > reach[0] * 1.3f && reach[2] > reach[1] * 1.4f, "harder pull, stronger slider: %g %g %g", reach[0], reach[1], reach[2]);
    }
    {  // swung round: a circling hand keeps him off the ground and fast; let go he goes the way he went, farther than he was swung
        Body b;
        b.stand({0, 2.5f, 0}, {0, -1, 0});
        Line l;
        yank(b, l, {0, 0, 1.6f}, 2, 1);
        float most = 0, pull = 0;
        Vec3 hand{0, 0, 1.6f}, hv{0, 0, 0};
        for (int i = 0; i < 72 * 5; i++) {
            const float a = 7.0f * static_cast<float>(i) * kDt;
            const Vec3 h{0.45f * std::cos(a), 0.45f * std::sin(a), 1.7f};
            hv = (h - hand) * (1 / kDt);
            hand = h;
            line_step(b, l, hand, i == 0 ? Vec3{0, 0, 0} : hv, w, kDt);
            most = std::max(most, quest::length(b.v)), pull = std::max(pull, l.pull);
            CHECK(quest::length(b.middle - hand) < l.length + 0.6f && good(b), "the line holds: %g of %g", quest::length(b.middle - hand), l.length);
        }
        const float round = quest::length(b.v);
        CHECK(round > 3.5f && pull > 9 && most <= kFastest + 0.01f, "round he goes: %.1f m/s, the hand feels %.0f", round, pull);
        const Vec3 way = unit(b.v);
        let_go(b, hv, 1, false);
        CHECK(dot(unit(b.v), way) > 0.98f && quest::length(b.v) >= round, "thrown as he went");
    }
    {  // in the hand: held by the neck he hangs upright, by the ankle head down; swings with the hand; nothing under the floor
        for (int foot = 0; foot < 2; foot++) {
            Body b;
            b.stand({0, 0.5f, 0}, {0, -1, 0});
            Grab g{foot ? Vec3{0.1f, 0, 0.1f} : Vec3{0, 0.08f, 1.5f}, 0};
            for (int i = 0; i < 72 * 6; i++) hand_step(b, g, {0, 0.5f, 2.2f}, {0, 0, 0}, {0, 0, 0}, 0, w, kDt);
            const float up = b.up().z;
            CHECK(foot ? up < -0.9f : up > 0.97f, "hangs %s: %g", foot ? "by the foot" : "by the neck", up);
            CHECK(quest::length(b.middle - Vec3{0, 0.5f, 2.2f}) < 1.1f, "at the hand");
            CHECK(std::fabs(g.pull - kGravity) < 0.1f, "his weight");
        }
        Body b;
        b.stand({0, 0.5f, 0}, {0, -1, 0});
        Grab g{Vec3{0, 0.08f, 1.5f}, 0};
        float least = 9, swung = 0;
        for (int i = 0; i < 72 * 4; i++) {
            const float z = std::max(0.5f, 1.6f - 0.6f * static_cast<float>(i) * kDt);
            hand_step(b, g, {0, 0.5f, z}, {0, 0, -0.6f}, {0, 0, 0}, 0, w, kDt);
            for (float p : {0.0f, kMiddle, kTall}) least = std::min(least, (b.feet() + b.up() * p).z);
        }
        CHECK(least > -0.06f, "nothing of him under the floor: %g", least);
        b.stand({0, 0.5f, 0.9f}, {0, -1, 0});
        for (int i = 0; i < 60; i++) hand_step(b, g, {0, 0.5f, 2.4f}, {0, 0, 0}, {i < 8 ? 30.0f : 0.0f, 0, 0}, 0, w, kDt), swung = std::max(swung, std::fabs(b.up().x));
        CHECK(swung > 0.15f && swung < 0.95f, "a jerk swings him: %g", swung);
    }
    {  // thrown: with the hand's speed, against a wall, down, he lies; the harder the more punches; a drop is none
        Body b;
        b.stand({0, 0, 1.0f}, {0, 1, 0});
        let_go(b, {0, 6, 2.5f}, 1, true);
        CHECK(b.v.y > 7.5f, "thrown with the hand");
        place.wall_y = 4;
        Flight f;
        Bump m, wall;
        int i = 0;
        float past = 0;
        for (; i < 72 * 13; i++) {
            const bool lies = fly_step(b, f, w, kDt, m);
            if (!m.ground) wall.more(m);
            past = std::max(past, b.middle.y);
            CHECK(good(b) && b.middle.z > kFlat - 0.03f, "sinks: %g", b.middle.z);
            if (lies) break;
        }
        CHECK(wall.hard > 5 && std::fabs(wall.normal.y + 1) < 0.05f, "the wall met at %g", wall.hard);
        CHECK(past < 3.75f, "never through it: %g", past);
        CHECK(i < 72 * 5 && std::fabs(b.up().z) < 0.36f && b.middle.z < 0.55f, "he lies after %d steps (%g high)", i, b.middle.z);
        CHECK(punches(wall.hard) > 1.5f && punches(3.2f) == 0 && punches(20) == 9 && punches(9) > punches(6), "what it is worth");
        for (int k = 0; k < 33; k++) {  // as fast as he ever goes: 33 cm a step, from every distance
            b.stand({0, 3.0f - 0.01f * static_cast<float>(k), 1.0f}, {0, 1, 0}), b.v = {0, kFastest, 0};
            f = Flight{}, past = 0;
            for (int n = 0; n < 12; n++) fly_step(b, f, w, kDt, m), past = std::max(past, b.middle.y);
            CHECK(past < 4 - 0.2f, "fast: %g", past);
        }
        place.wall_y = 1e9f;
    }
    {  // a hundred throws of all kinds: all come to lie, none through the floor
        unsigned s = 3;
        const auto r = [&] { return s = s * 1103515245u + 12345u, static_cast<float>((s >> 16) & 0x7fff) / 32767.0f; };
        for (int k = 0; k < 100; k++) {
            Body b;
            b.stand({0, 0, r() * 6}, {r() - 0.5f, r() - 0.5f, 0});
            b.spin = {r() * 8 - 4, r() * 8 - 4, r() * 8 - 4};
            let_go(b, {r() * 16 - 8, r() * 16 - 8, r() * 8 - 2}, r() * 2, r() < 0.5f);
            place.wall_y = r() < 0.5f ? 1.0f + r() * 5 : 1e9f;
            Flight f;
            Bump m;
            int i = 0;
            while (i < 72 * 13 && !fly_step(b, f, w, kDt, m)) i++;
            CHECK(good(b) && b.middle.z > 0.1f && b.middle.z < 1.05f && f.for_s < 11, "throw %d: %g high after %g s, up %g", k, b.middle.z, f.for_s, b.up().z);
        }
        place.wall_y = 1e9f;
    }
    {  // no world to ask (no calls this run): he still comes to an end
        Body b;
        b.stand({0, 0, 0}, {0, 1, 0});
        Flight f;
        Bump m;
        int i = 0;
        while (i < 72 * 13 && !fly_step(b, f, World{}, kDt, m)) i++;
        CHECK(f.for_s <= kFlightMost + 0.1 && good(b), "an end without a world");
    }
    std::printf("people_motion: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
