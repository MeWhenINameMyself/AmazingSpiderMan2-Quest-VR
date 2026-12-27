// SPDX-License-Identifier: GPL-3.0-or-later
// vr/speed_punch_play.inl as it is (items 101, 103) in the speed effects' stand-in game (tests/speed_fx_glue_test.cpp): the Flash strikes, his fist
// seen touching or only the game's word for it, in both views: each blow once, at the place struck, heard from there, felt in that hand after the
// blow, gone soon, his alone, nothing with the effects Off. tools/test_speed_punch_glue.py.
#include "speed_fx_glue_test_inl.h"  // (tests/speed_fx_glue_test.cpp, its main another name)
#include "vr/speed_punch.h"
namespace tvr {
#include TVR_SPEED_PUNCH_INL  // (vr/speed_punch_play.inl)
}

struct Fight : Flash {
    int longest = 0, after = 0;
    Fight(int mode, bool first) : Flash(mode, first) {
        speed = 0, legs = false, s_runs = false;
        g_punch = SpeedPunchPlay{}, s_hits = 0, g_settings.flash_fx = mode;
        g_combat_contact[0] = g_combat_contact[1] = CombatContact{};
        frame(), props_begin(), punch();
        s_sounds.clear(), s_heard.clear(), s_clips = 0;
    }
    void punch() { speed_punch_draw(nullptr, w, fi, play, g_test_time); }
    void go(int n) {  // frames; the touch lasts one
        for (int i = 0; i < n; i++) {
            frame(), props_begin(), punch();
            g_combat_contact[0].on = g_combat_contact[1].on = false;
            after = g_props.n > 0 ? 0 : after + 1, longest += g_props.n > 0;
        }
    }
    void touch(int h, const Vec3& at) {
        CombatContact& k = g_combat_contact[h];
        k = CombatContact{}, k.on = true, k.hand = h, k.point = at, k.normal = Vec3{0, 0, 1}, k.speed = 5;
    }
    static int heard() { return static_cast<int>(std::count(s_sounds.begin(), s_sounds.end(), std::string("spark_hit"))); }
};

static int him() { return static_cast<int>(u32(enemy(f32(g.player + 0x20), f32(g.player + 0x24) + 90, f32(g.player + 0x28)) + 0x18)); }  // he stands before him
static void punch_pictures(const char* file) {  // (moments for tests/speed_fx_pics_gl.cpp: his other lightning with it)
    std::FILE* f = std::fopen(file, "wb");
    if (f == nullptr) return;
    for (const int mode : {1, 2}) {
        for (const bool first : {true, false}) {
            fresh();
            Fight p(mode, first);
            p.look_pitch = first ? -0.6f : 0.0f, s_runs = true, s_hit_id = him();
            const auto both = [&](int n) { for (int i = 0; i < n; i++) p.frame(), p.punch(), g_combat_contact[1].on = false; };
            both(3), p.touch(1, p.hand[1] + Vec3{0, 0, -0.12f}), s_hits++, both(4);
            std::copy(g_punch.bolt, g_punch.bolt + 4, g_fx.stroke), std::copy(g_punch.crackle, g_punch.crackle + 4, g_fx.crackle);  // (the same shapes)
            write_scene(f, first ? (mode == 1 ? "light_punch" : "full_punch") : (mode == 1 ? "light_punch_outside" : "full_punch_outside"), p);
        }
    }
    std::fclose(f);
}

int main(int argc, char** argv) {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    if (argc == 3 && std::strcmp(argv[1], "draws") == 0) return punch_pictures(argv[2]), 0;
    for (const int mode : {1, 2}) {
        for (const bool super : {false, true}) {
            fresh();
            Fight p(mode, true);
            s_runs = super;
            const Vec3 at = p.hand[1] + Vec3{0, 0, -0.12f};
            p.touch(1, at), p.go(1);
            s_hits++, s_hit_id = him();  // (the game's word for the same blow comes a frame or two later: on somebody who stands there)
            p.go(4);
            const float most = speed_fx::much(mode).alpha * 1.15f;
            float bright = 0, off = 9, reach = 0;
            for (int i = 0; i < g_props.n; i++) {
                const PropDraw& d = g_props.list[i];
                bright = std::max(bright, d.alpha), off = std::min(off, quest::length(Flash::from(d) - at));
                for (int k = 0; k < 4; k++) if (d.mesh == g_punch.bolt[k]) reach = std::max(reach, std::max(quest::length(Flash::to(d) - at), quest::length(Flash::from(d) - at)));
                CHECK(d.over && d.light, "a soft light, in one go with the others");
            }
            CHECK(g_props.n == 2 + (mode == 1 ? 1 : 2) + (super ? 1 : 0), "mode %d, super %d: arcs, bolts, one from his wrist (%d)", mode, super, g_props.n);
            CHECK(off < 0.03f && reach > 0.15f && reach < 0.6f, "... at the place struck (%g m off, %g m)", static_cast<double>(off), static_cast<double>(reach));
            CHECK(super ? bright > 0.55f * most : bright > 0.3f * most && bright < 0.65f * most, "... stronger in super speed (%g of %g)", static_cast<double>(bright), static_cast<double>(most));
            CHECK(Fight::heard() == 1 && s_heard["spark_hit"].loose == 0, "... heard once, from there (%d)", Fight::heard());
            CHECK(s_clips == 0, "... the thump of the blow first");
            p.go(6);
            CHECK(s_clips == 2, "... then two small crackles in that hand (%d)", s_clips);
            p.go(20);
            CHECK(p.longest <= 18 && p.after > 5 && Fight::heard() == 1 && s_clips == 2, "... and gone (%d frames)", p.longest);
        }
    }
    {  // blows quickly one after the other, left and right: each its own; the same fist still in him: not again
        fresh();
        Fight p(2, true);
        for (int i = 0; i < 6; i++) p.touch(i & 1, p.hand[i & 1] + Vec3{0, 0, -0.1f}), p.go(1), p.touch(i & 1, p.hand[i & 1] + Vec3{0, 0, -0.1f}), p.go(6);
        CHECK(Fight::heard() == 6, "six blows, six times (%d)", Fight::heard());
    }
    for (const bool first : {true, false}) {  // no fist seen touching: the game's word, on him it struck
        fresh();
        Fight p(1, first);
        s_hit_id = him();
        p.go(3);
        const int none = Fight::heard();
        s_hits++, p.go(4);
        CHECK(none == 0 && Fight::heard() == 1 && g_props.n >= 2, "by the game's word, %s person: once (%d, %d drawn)", first ? "first" : "third", Fight::heard(), g_props.n);
        s_hits++, s_hit_id = 987654, p.go(30), s_hits++, p.go(3);
        CHECK(Fight::heard() == 1, "nobody known there: nothing (%d)", Fight::heard());
    }
    const auto none = [](const char* what, auto&& make) {
        fresh();
        Fight p(2, true);
        make(p);
        const int asked = s_limb_calls;
        p.touch(1, p.hand[1]), s_hits++;
        speed_punch_draw(nullptr, p.w, p.fi, p.play, g_test_time);
        CHECK(g_props.n == 0 && Fight::heard() == 0 && s_clips == 0 && s_limb_calls == asked, "%s: nothing (%d)", what, g_props.n);
    };
    none("Off", [](Fight&) { props_begin(), g_settings.flash_fx = 0; });
    none("somebody else", [](Fight&) { props_begin(), s_his = false; });
    none("a menu", [](Fight& p) { props_begin(), p.play = false; });
    {  // Off and on again later, blows between: none of them comes afterwards
        fresh();
        Fight p(1, true);
        s_hit_id = him(), g_settings.flash_fx = 0, p.go(2), s_hits += 5, p.go(2), g_settings.flash_fx = 1, p.go(10);
        CHECK(Fight::heard() == 0 && g_props.n == 0, "blows of before: not afterwards (%d)", Fight::heard());
    }
    {  // the log
        fresh();
        Fight p(1, true);
        g_said.clear(), p.go(72 * 10), p.touch(0, p.hand[0]), p.go(72 * 11);
        CHECK(logged("lightning of his blows", "1 where his fist touched") && !logged("WRONG"), "the log says it");
    }
    std::printf("speed_punch_glue_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
