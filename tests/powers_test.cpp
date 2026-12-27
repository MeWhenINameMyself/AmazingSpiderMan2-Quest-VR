// SPDX-License-Identifier: GPL-3.0-or-later
// vr/powers.h and vr/powers_model.h (item 79): the rests, the trigger held back and given late, whom a held web is on, what a near miss
// says, and the meshes: whole, of the size said. tools/test_powers.py runs it, and with things broken on purpose.
#include <cstdarg>
#include <cstring>
#include <string>

#include "vr/powers.h"
#include "vr/powers_model.h"

using namespace tvr;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static claims::BodyNow both(float gap, float ahead) {
    claims::BodyNow b;
    for (int h = 0; h < 2; h++) b.hand[h].valid = b.hand[h].free = true, b.hand[h].at = claims::Place{h == 0 ? -gap / 2 : gap / 2, -0.1f, ahead};
    return b;
}
static void mesh(const char* name, const PropMesh& m, const float lo[3], const float hi[3]) {
    CHECK(m.v.size() > 20 && m.v.size() < 20000 && m.idx.size() % 3 == 0 && !m.idx.empty(), "%s: %d corners", name, static_cast<int>(m.v.size()));
    float a[3] = {1e9f, 1e9f, 1e9f}, b[3] = {-1e9f, -1e9f, -1e9f};
    bool ok = true;
    for (const PropVertex& v : m.v) for (int i = 0; i < 3; i++) a[i] = std::min(a[i], v.pos[i]), b[i] = std::max(b[i], v.pos[i]), ok = ok && std::isfinite(v.pos[i] + v.nrm[i]);
    for (const std::uint16_t i : m.idx) ok = ok && i < m.v.size();
    CHECK(ok, "%s: every number and every corner is one", name);
    for (int i = 0; i < 3; i++) CHECK(a[i] >= lo[i] && b[i] <= hi[i] && b[i] - a[i] > 0.4f * (hi[i] - lo[i]) - 1e-3f, "%s: axis %d goes from %g to %g", name, i, a[i], b[i]);
}

int main() {
    {  // a rest: not ready till it is over, told once, forgotten if nothing came of it
        powers::Cool c;
        CHECK(c.ready(0) && !c.back(0), "never used: ready, nothing to tell");
        c.begin(10, 4);
        CHECK(!c.ready(13.9) && std::fabs(c.left(12) - 2) < 1e-9 && !c.back(13.9), "it rests");
        CHECK(c.ready(14.1) && c.back(14.1) && !c.back(14.2), "back, told once");
        c.begin(20, 8), c.forget();
        CHECK(c.ready(20.1) && !c.back(20.1), "refused by the game: no rest, no tick");
    }
    {  // the trigger the motion sees
        powers::Held t;
        CHECK(t.step(1, 0) < 0 && t.step(0, 0) < 0, "nothing asked: his own");
        t.take();
        CHECK(t.step(1, 1.0) == 0 && t.step(0.9f, 1.05) == 0, "held back while it is down");
        CHECK(t.step(0.1f, 1.1) == 0 && t.step(1, 1.2) < 0, "let go: the next pull is his");
        t.take(), t.step(1, 2.0), t.give(2.1);
        CHECK(t.step(0, 2.1) == 1 && t.step(0, 2.14) == 1 && t.step(0, 2.16) < 0, "a tap after all, given long enough to be one, though his finger is up");
    }
    {  // whom a held web is on
        powers::OnHim o;
        o.step(false, 7, 0);
        CHECK(o.id == 0, "not held: nobody");
        o.step(true, 7, 1), o.step(true, 0, 1.5);
        CHECK(o.id == 7, "the hand went off him a moment: still him");
        o.step(true, 0, 2);
        CHECK(o.id == 0, "... longer: nobody");
        o.step(true, 7, 3), o.step(true, 9, 3.1);
        CHECK(o.id == 9, "onto another: that one");
        o.step(false, 9, 3.2);
        CHECK(o.id == 0, "let go");
    }
    {  // the near misses say which and by how much; two taps that are nothing like it say nothing
        char t[160];
        const auto says = [&](claims::BodyNow b, double apart, const char* what) { return std::strstr(powers::splat_near_miss(b, apart, t, sizeof t), what) != nullptr; };
        CHECK(says(both(0.30f, 0.45f), 0.02, "30 cm apart"), "too far from each other");
        CHECK(says(both(0.10f, 0.25f), 0.02, "25 cm ahead"), "too near to him");
        CHECK(says(both(0.10f, 0.45f), 0.18, "180 ms after"), "one after the other");
        CHECK(powers::splat_near_miss(both(0.60f, 0.45f), 0.02, t, sizeof t)[0] == 0 && powers::splat_near_miss(both(0.1f, 0.45f), 0.5, t, sizeof t)[0] == 0, "two hands' own taps");
        CHECK(powers::splat_near_miss(both(0.1f, 0.45f), 0.02, t, sizeof t)[0] == 0, "it was one: nothing missed");
        const double since[2] = {1, 1.4}, late[2] = {1, 2.6};
        const std::uintptr_t two[2] = {5, 6}, one[2] = {5, 5}, half[2] = {5, 0};
        CHECK(std::strstr(powers::tie_near_miss(two, since, t, sizeof t), "on 5, the right one on 6") != nullptr, "two men");
        CHECK(std::strstr(powers::tie_near_miss(one, late, t, sizeof t), "1.6 s after") != nullptr, "too late");
        CHECK(powers::tie_near_miss(one, since, t, sizeof t)[0] == 0 && powers::tie_near_miss(half, since, t, sizeof t)[0] == 0, "a tie, or one web alone");
    }
    {  // HIS KNEES (claims.h Knees): a player of 1.75 m (his neck 1.52 m up as he stands), at 72 Hz
        const auto run = [](claims::Knees& k, double& t, double s, float neck, float stands, float wave = 0) {
            float bent = 0;
            for (const double end = t + s; t < end; t += 1 / 72.0) bent = k.step(neck + wave * static_cast<float>(std::sin(t * 7)), true, stands, t);
            return bent;
        };
        for (const float stands : {1.52f, NAN}) {
            claims::Knees k;
            double t = 0;
            CHECK(run(k, t, 5, 1.52f, stands, 0.01f) < 0.03f && !k.sits, "he stands (measured %g)", stands);
            CHECK(std::fabs(run(k, t, 0.6, 1.36f, stands) - 0.16f) < 0.02f && !k.sits, "his knees bent 16 cm");
            CHECK(run(k, t, 1.0, 1.52f, stands) < 0.02f, "up again");
            CHECK(run(k, t, 7.0, 1.30f, stands, 0.06f) > 0.13f, "a long crouch that moves is still bent");
            run(k, t, 1, 1.52f, stands);
            CHECK(run(k, t, 5.0, 1.46f, stands) < 0.02f && !k.sits, "he stands easier now: that is his height");
            CHECK(run(k, t, 1.0, 1.66f, stands) < 0.02f && k.top > 1.64f, "somebody taller has it on");
            CHECK(run(k, t, 0.5, 1.50f, stands) > 0.14f, "... his bend counts from there");
        }
        claims::Knees k;  // he sits down on a chair, the setup says standing
        double t = 0;
        run(k, t, 3, 1.52f, 1.52f);
        CHECK(run(k, t, 2, 1.05f, 1.52f) > 0.4f && !k.sits, "just down: a deep crouch as far as anybody knows");
        CHECK(run(k, t, 3, 1.05f, 1.52f, 0.01f) < 0.03f && k.sits, "he stays there: he sits, no knees are asked of him");
        run(k, t, 1, 1.52f, 1.52f);
        CHECK(!k.sits, "up again: he stands");
        claims::Knees n;  // never measured, sits from the start
        t = 0, run(n, t, 1, 1.02f, NAN);
        CHECK(n.sits, "no height measured, his neck at 1.02 m: he sits");
        claims::Knees r;  // no floor known: the headset's own space
        for (t = 0; t < 2; t += 1 / 72.0) r.step(-0.12f, false, NAN, t);
        CHECK(std::fabs(r.step(-0.25f, false, NAN, t) - 0.13f) < 0.005f && !r.sits, "no floor: the bend is still known");
    }
    {  // THE SUPER JUMP out of those knees, and what each miss says
        const auto go = [](float bent, bool seated, double low, float up, float wide, double late, char* t, int size, bool& made) {
            claims::SuperJump j;
            powers::JumpMiss m;
            claims::BodyNow b;
            b.dt = 1 / 72.0f, b.feet = true, b.seated = seated;
            std::string said;
            made = false;
            float y[2] = {-0.50f, -0.50f};
            for (int f = 0; f < 110; f++) {
                b.now = f / 72.0;
                for (int h = 0; h < 2; h++) {
                    const double at = b.now - low - (h == 1 ? late : 0);
                    const float v = f < 3 ? -1.5f : at > 0 && y[h] < 0.25f ? up : 0;
                    b.hand[h].valid = b.hand[h].free = true, b.hand[h].way = claims::Place{0, v, 0}, b.hand[h].speed = std::fabs(v);
                    y[h] += (f < 3 ? 0 : v) * b.dt;
                    b.hand[h].at = claims::Place{(h == 0 ? -1.0f : 1.0f) * (y[h] > -0.3f ? wide : 0.2f), y[h], 0.2f};
                }
                b.bent = y[0] < -0.3f ? bent : 0;
                const bool now_made = j.step(b);
                made = made || now_made;
                const char* s = m.step(b, now_made, t, size);
                if (s[0] != 0) said += s;
            }
            return said;
        };
        char t[200];
        bool made = false;
        CHECK(go(0.15f, false, 0.4, 3.0f, 0.2f, 0, t, sizeof t, made).empty() && made, "knees bent, both hands thrown up: it is one");
        CHECK(go(0, true, 0.4, 3.0f, 0.2f, 0, t, sizeof t, made).empty() && made, "seated: the arms alone");
        CHECK(go(0, true, 0.4, 2.2f, 0.2f, 0, t, sizeof t, made).find("2.2 m/s (2.6 at least)") != std::string::npos && !made, "seated, too slow: it says so");
        CHECK(go(0.03f, false, 0.4, 3.0f, 0.2f, 0, t, sizeof t, made).find("bent 3 cm (8 at least)") != std::string::npos && !made, "straight knees");
        CHECK(go(0.03f, false, 0.4, 3.0f, 0.2f, 0, t, sizeof t, made) == t, "said once, not every frame");
        CHECK(go(0.15f, false, 0.12, 3.0f, 0.2f, 0, t, sizeof t, made).find("hands were low for") != std::string::npos && !made, "not low long enough: %s", t);
        CHECK(go(0.15f, false, 0.4, 3.0f, 0.2f, 0.35, t, sizeof t, made).find("after the other") != std::string::npos && !made, "one after the other: %s", t);
        CHECK(go(0.15f, false, 0.4, 3.0f, 0.6f, 0, t, sizeof t, made).find("out to the side") != std::string::npos && !made, "arms flung wide: %s", t);
        CHECK(go(0.15f, false, 0.4, 0.8f, 0.2f, 0, t, sizeof t, made).empty() && !made, "arms raised slowly: nothing, and nothing said");
    }
    CHECK(powers::kSplatRest > 2.2 && powers::kTieRest > powers::kSplatRest && powers::kSplatPunches < 1, "a group is never held for ever, and a splat beats nobody");
    CHECK(powers::net_size(0) < 0.3f && std::fabs(powers::net_size(0.2) - 1) < 1e-6f && powers::net_alpha(1, 2) == 1 && powers::net_alpha(2 + powers::kNetGoes, 2) == 0, "a net opens, stays, goes");
    for (int k = 0; k < 3; k++) {
        const float lo[3] = {-0.56f, -0.56f, -0.20f}, hi[3] = {0.56f, 0.56f, 0.04f};
        mesh("a net", powers_model::net(k), lo, hi);
    }
    const float lo[3] = {-0.32f, -0.25f, -0.15f}, hi[3] = {0.32f, 0.25f, 1.15f};
    mesh("wound round him", powers_model::wound(), lo, hi);
    const PropMesh r = powers_model::ring();
    CHECK(!r.v.empty() && r.v[0].nrm[2] > 0.99f, "the ring faces up");
    CHECK(powers::ring_size(0) < 1 && powers::ring_size(powers::kRingFor) > 6.5f && powers::ring_alpha(powers::kRingFor) == 0, "... it spreads and goes");
    // 1.0.1 (item 89h, cheat_infinite): the long rests are over at once, the short ones keep their beat, the camouflage stays till he ends it
    {
        powers::g_no_rest = true;
        powers::Cool c;
        for (const double rest : {powers::kSplatRest, powers::kTieRest, powers::kShockRest, powers::kCloakRest}) { c.begin(10, rest); CHECK(!c.ready(10.2) && c.ready(10.31) && c.back(10.31), "a rest of %.1f s", rest); }
        for (const double rest : {powers::kDashRest, powers::kRakeRest, powers::kHeavyRest, powers::kJumpRest, powers::kVolleyRest}) { c.begin(10, rest); CHECK(!c.ready(10 + rest - 0.01) && c.ready(10 + rest + 0.01), "a beat of %.2f s stays", rest); }
        powers::CloakRun k;
        k.begin(10);
        CHECK(!k.over(10 + 20 * powers::kCloakFor) && !k.tick(10 + powers::kCloakFor - 0.5), "it stays, with no ticks of an end");
        powers::g_no_rest = false;  // (switched off as it is on: it ends as ever)
        CHECK(k.over(10 + 20 * powers::kCloakFor), "off again: over");
        c.begin(10, powers::kTieRest);
        CHECK(!c.ready(17.9) && c.ready(18.1), "off again: the whole rest");
    }
    std::printf("powers_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
