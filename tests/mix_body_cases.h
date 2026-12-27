// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 89b): the powers of his whole body (vr/mix_body.inl as it is), after the nine of his hands in tests/mix_glue_test.cpp: the
// thunderclap, the flight's frame, the arm that stretches, the shield; what may not begin them, their lines and their near misses.
#pragma once

struct Body : Mixer {
    explicit Body(const std::vector<std::string>& powers, float per = 100, bool first = true) : Mixer(powers, per, first) {}
    static Vec3 neck() { return quest::neck_of(Pose{Vec3{0, 1.62f, 0}, Quat{0, 0, 0, 1}}); }
    static Vec3 at(float side, float up, float ahead) { return neck() + Vec3{side, up, -ahead}; }
    void go(const Vec3& l, const Vec3& r, int n) {  // both hands there in n frames
        const Vec3 a = hand[0], b = hand[1];
        for (int i = 1; i <= n; i++) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            hand[0] = a + (l - a) * t, hand[1] = b + (r - b) * t, step(1);
        }
    }
    void clap(int n = 9, float gap = 0.08f) { go(at(-0.42f, -0.16f, 0.34f), at(0.42f, -0.16f, 0.34f), 20), step(4), go(at(-gap / 2, -0.16f, 0.34f), at(gap / 2, -0.16f, 0.34f), n), step(12); }
    void fists_out(float ahead = 0.62f, float up = -0.05f, float side = 0.17f) {
        go(at(-side, up, 0.25f), at(side, up, 0.25f), 12), fist(0, true), fist(1, true), step(3), go(at(-side, up, ahead), at(side, up, ahead), 20);
    }
    void vr_menu(double s) { g_test_time += s, in.scene_changed = true, step(1), in.scene_changed = false; }  // (rev101: no frame comes here while it is open)
    void punch_at(int h) { fist(h, true), step(4), punch[h] = true, step(1); }
    int lines_of(const char* a) const {
        int n = 0;
        for (const std::string& s : g_said) n += s.find(a) != std::string::npos;
        return n;
    }
};
static bool heard(const char* name) {
    for (const std::string& s : s_sounds) if (s == name) return true;
    return false;
}

static void clapping() {
    for (const bool first : {true, false}) {
        for (const float per : {80.0f, 100.0f, 125.0f}) {
            fresh(), s_fight = true;
            Body p({"thunderclap"}, per, first);
            const Vec3 me = Port::me();
            const std::uint32_t near = enemy(100, me.x, me.y + 2.5f * per), far = enemy(100, me.x + 0.6f * per, me.y + 5.5f * per), behind = enemy(100, me.x, me.y - 2.5f * per), off = enemy(100, me.x, me.y + 12 * per),
                                c = passer(me.x - 0.7f * per, me.y + 2.5f * per);
            p.clap();
            CHECK(g_mix_body.claps == 1 && g.life(near) < 85 && g.life(far) < 100 && g.life(near) <= g.life(far), "%s, size %g: the clap throws who is before him: %g, %g", first ? "first" : "third", static_cast<double>(per), static_cast<double>(g.life(near)),
                  static_cast<double>(g.life(far)));
            CHECK(g.life(near) > 0 && g.life(behind) == 100 && g.life(off) == 100 && u8(c + 0x147) != 0, "... nobody behind him, nobody farther off, no passer-by (%g %g)", static_cast<double>(g.life(behind)), static_cast<double>(g.life(off)));
            CHECK(told("the thunderclap: the hands met at") && told("1 passers-by spared") && heard("clap"), "told, heard");
            p.step(30);
            CHECK(g_mix_body.drawn > 30 && g_mix_body.drawn < 45 && p.wrong == 0, "its rings are drawn (%ld)", g_mix_body.drawn);
            const float left = g.life(near);
            p.clap();
            CHECK(g.life(near) == left && told("the thunderclap", "it comes again in"), "not twice in %g s, told", mx::kClapRest);
            p.step(static_cast<int>(72 * mx::kClapRest)), p.clap();
            CHECK(g.life(near) < left, "then again");
        }
    }
    {
        fresh(), s_fight = true;
        Body p({"thunderclap"});
        const Vec3 me = Port::me();
        const std::uint32_t e = enemy(100, me.x, me.y + 300);
        p.clap(70);
        CHECK(g.life(e) == 100 && g_mix_body.claps == 0, "hands put together slowly are no clap");
        p.clap(26);
        CHECK(g.life(e) == 100 && told("the thunderclap", "the hands"), "a slow clap: told why not");
        p.fist(0, true), p.fist(1, true), p.clap(), p.fist(0, false), p.fist(1, false);
        CHECK(g.life(e) == 100, "fists knocked together: none");
        s_wall_y = me.y + 150;
        p.clap();
        CHECK(g.life(e) == 100 && told("the thunderclap", "1 behind a wall"), "a wall between them: he is spared, told");
        s_wall_y = 1e9f, p.step(72 * 7), p.menus = true, p.clap(), p.menus = false, p.scene = true, p.step(30), p.clap();
        CHECK(g.life(e) == 100, "a menu, a scene: none");
        p.scene = false, p.step(5), p.clap();
        CHECK(g.life(e) < 100, "and now");
        p.step(720);
        CHECK(told("his body, these 10 s", "claps"), "the 10 s tell it");
    }
}

static void flying() {
    for (const bool first : {true, false}) {
        fresh(), s_fight = false;
        Body p({"flight"}, 100, first);
        s_fight = false;
        p.fists_out(), p.step(60);
        CHECK(!g_flies && p.ask_of().id <= 0 && told("the flight", "he stands on something"), "on the ground both fists out are no start, told");
        p.air = true, p.step(1);
        p.hand[0] = Body::at(-0.2f, -0.1f, 0.25f), p.hand[1] = Body::at(0.2f, -0.1f, 0.25f), p.step(80);
        p.go(Body::at(-0.17f, -0.12f, 0.36f), Body::at(0.17f, -0.12f, 0.36f), 20), p.step(60);
        CHECK(!g_flies && told("the flight", "the nearer fist only"), "fists half way out: told how far");
        p.go(Body::at(-0.17f, -0.12f, 0.62f), Body::at(0.17f, -0.12f, 0.62f), 12), p.step(30);
        CHECK(g_flies && g_drive.flight.id == g_mix_body.flights && told("flight: 1 begins"), "both out in the air: he flies, told");
        const float* w = g_drive.flight.want;
        CHECK(w[1] > 8.0f && std::fabs(w[0]) < 0.5f && std::fabs(w[2]) < 1.0f, "ahead at 9 m/s (%g %g %g)", static_cast<double>(w[0]), static_cast<double>(w[1]), static_cast<double>(w[2]));
        p.step(120);
        CHECK(g_fly_lies > 0.6f * flight::kLies, "he lies forward (%g)", static_cast<double>(g_fly_lies));
        p.go(Body::at(-0.15f, 0.55f, 0.05f), Body::at(0.15f, 0.55f, 0.05f), 20), p.step(120);
        CHECK(w[2] > 8.5f && g_fly_lies < 0.2f, "up: he rises upright (%g, %g)", static_cast<double>(w[2]), static_cast<double>(g_fly_lies));
        // the stick, hands free
        p.fist(0, false), p.fist(1, false), p.go(Body::at(-0.25f, -0.1f, 0.3f), Body::at(0.25f, -0.1f, 0.3f), 20);
        CHECK(std::fabs(w[0]) + std::fabs(w[1]) + std::fabs(w[2]) < 0.01f && g_flies, "hands free, no stick: he hangs");
        p.fi.controls.left_y = 1, p.step(3);
        CHECK(w[1] > 8.5f && p.fg->controls.left_y == 0 && p.in.fi->controls.left_y == 0 && p.fi.controls.left_y == 1, "the stick flies him where he looks, the game hears none of it");
        p.menus = true, p.step(80);
        CHECK(g_flies && g_drive.flight.id <= 0 + g_mix_body.flights && std::fabs(w[1]) < 0.01f, "a menu: he hangs there");
        p.menus = false, p.step(3);
        CHECK(g_flies && w[1] > 8.5f, "... and flies on");
        p.fi.controls.left_y = 0, p.fi.controls.a = true, p.step(1);
        CHECK(!g_flies && g_drive.flight.id < 0 && !p.fg->controls.a && told("ends after", "the jump button"), "A: he drops, the game hears no jump");
        p.step(5);
        CHECK(!p.fg->controls.a, "... as long as it is held");
        p.fi.controls.a = false, p.step(1), p.fi.controls.a = true, p.step(1);
        CHECK(p.fg->controls.a, "the next is his own again");
        p.fi.controls.a = false, p.step(200);
        CHECK(g_fly_lies == 0, "he stands upright again (%g)", static_cast<double>(g_fly_lies));
    }
    const auto up = [](Body& p) { p.air = true, p.fists_out(), p.step(40); CHECK(g_flies, "he flies"); };
    struct End { const char* why; void (*make)(Body&); };
    const End ends[] = {{"both hands open and low", [](Body& p) { p.fist(0, false), p.fist(1, false), p.go(Body::at(-0.25f, -0.5f, 0.1f), Body::at(0.25f, -0.5f, 0.1f), 20), p.step(45); }},
                        {"he landed", [](Body& p) { p.air = false, p.step(20); }},
                        {"a web bears him", [](Body& p) { g_phys[0].rope.on = true, p.step(2), g_phys[0].rope.on = false; }},
                        {"a wall has him", [](Body& p) { g_climb_has = true, p.step(2), g_climb_has = false; }},
                        {"the glider", [](Body& p) { g_glider_here = true, p.step(2), g_glider_here = false; }},
                        {"the game has him", [](Body& p) { p.scene = true, p.step(30), p.scene = false; }},
                        {"the power is not his any more", [](Body& p) { s_who.powers = {}, p.step(2); }},
                        {"the power is not his any more", [](Body& p) { g_settings.powers = false, p.step(2); }}};
    for (const End& e : ends) {
        fresh(), s_fight = false;
        Body p({"flight"});
        s_fight = false;
        up(p), e.make(p);
        CHECK(!g_flies && g_drive.flight.id < 0 && told("ends after", e.why), "it ends: %s", e.why);
    }
    {  // what may not begin it
        fresh(), s_fight = false;
        Body p({"flight"});
        s_fight = false;
        p.air = true, g_climb_has = true, p.fists_out(), p.step(40);
        CHECK(!g_flies, "a hand at a wall: none");
        g_climb_has = false, g_gliding = true, p.step(40);
        CHECK(!g_flies, "in a glide: none");
        g_gliding = false, p.phone[0] = true, p.sign = true, p.step(40);
        CHECK(!g_flies, "a sign of his hands: none");
        p.sign = false, s_who.powers = {"speed"}, p.step(40);
        CHECK(!g_flies && g_drive.flight.id < 0, "without the power: none");
        s_who.powers = {"flight", "speed"}, p.step(40);
        CHECK(g_flies && g_drive.flight.want[1] > 15, "with speed 16 m/s (%g)", static_cast<double>(g_drive.flight.want[1]));
        p.step(72 * 11);
        CHECK(told("flight: ", "over the street, lies"), "told each 10 s");
    }
}

static void stretching() {
    for (const int h : {0, 1}) {
        for (const bool first : {true, false}) {
            for (const float per : {80.0f, 125.0f}) {
                fresh(), s_fight = true;
                Body p({"stretch"}, per, first);
                const std::uint32_t e = p.foe(h, 4);
                p.punch_at(h), p.step(5);
                CHECK(g.life(e) == 100, "not before the arm is there");
                CHECK(g_props.n > 0 && p.wrong == 0, "the arm is drawn on its way");
                p.step(8);
                const float took = 100 - g.life(e);
                CHECK(took > 6 && took < 30 && told("arm stretches to", h == 0 ? "left" : "right"), "%s hand, %s, size %g: it lands on him 4 m off as a punch (%g)", h == 0 ? "left" : "right", first ? "first" : "third", static_cast<double>(per), static_cast<double>(took));
                p.step(12);
                CHECK(p.nets == 0, "and is back");
            }
        }
    }
    {
        fresh(), s_fight = true;
        Body p({"stretch"});
        const std::uint32_t e = p.foe(0, 0.9f), f = p.foe(0, 8), c = p.by_stander(1, 3);
        p.punch_at(0), p.step(30);
        CHECK(g.life(e) == 100 && g_mix_body.reached == 0, "who stands at his fist gets the fist itself, not both");
        g.remove(g.id(e)), p.step(3), p.punch_at(0), p.step(30);
        CHECK(g.life(f) == 100 && told("the stretching arm", "m off (5.0 at most)"), "too far off: told by how much");
        g.remove(g.id(f)), p.step(80), p.punch_at(1), p.step(30);
        CHECK(u8(c + 0x147) != 0 && g_mix_body.reached == 0 && told("the stretching arm", "no enemy"), "a passer-by: never");
        const std::uint32_t k = p.foe(0, 3);
        p.step(3), p.punch_at(0), p.step(9), p.punch_at(0), p.step(30);
        CHECK(g_mix_body.reached == 1 && g.life(k) < 100, "one arm, one blow at a time (%ld)", g_mix_body.reached);
        s_who.powers = {}, p.step(40), p.punch_at(0), p.step(30);
        CHECK(g_mix_body.reached == 1, "nobody else's punches stretch");
        s_who.powers = {"stretch"}, p.step(720);
        CHECK(told("his body, these 10 s", "the arm stretched to 1"), "the 10 s tell it");
    }
}

// rev101: the VR menu opens (or the headset comes off) in the middle of it: nothing goes on by itself, nothing flies as it closes.
static void behind_the_menu() {
    for (const int h : {0, 1}) {
        fresh(), s_fight = true;
        Body p({"fire", "ki", "repulsor", "shield", "flight"});
        const char* const side = h == 0 ? "left" : "right";
        const auto has = [&](mx::Attack a) { g_settings.power_left = g_settings.power_right = a, p.fist(h, true), p.pull(h, 0), p.step(4); };
        has(mx::kFire), p.pull(h, 1), p.step(36);
        CHECK(g_mix.out[h].streams, "fire from the %s hand", side);
        p.pull(h, 0), p.vr_menu(30);
        CHECK(!g_mix.out[h].streams && told("fire from the", " hand, 0.5 s of it") && told("fire from the", "a menu"), "over, and the menu's time is not told as fire's");
        has(mx::kKi), p.pull(h, 1), p.step(30);
        long sent = g_mix.sent[mx::kKi];
        p.pull(h, 0), p.vr_menu(5), p.step(10);
        CHECK(g_mix.sent[mx::kKi] == sent && g_mix.out[h].charge == 0, "a ball that grew as the menu came does not fly when it closes");
        p.pull(h, 1), p.step(30), p.pull(h, 0), p.step(2);
        CHECK(g_mix.sent[mx::kKi] == sent + 1, "the next one does");
        has(mx::kRepulsor), sent = g_mix.sent[mx::kRepulsor];
        p.pull(h, 1), p.vr_menu(3), p.step(20);
        CHECK(g_mix.sent[mx::kRepulsor] == sent, "the trigger that closed the menu, held yet: no bolt");
        p.pull(h, 0), p.step(2), p.pull(h, 1), p.step(2);
        CHECK(g_mix.sent[mx::kRepulsor] == sent + 1, "pulled anew: one");
        p.pull(h, 0), g_settings.power_left = g_settings.power_right = -2, p.step(100);
        // the shield: put off in the menu while it is up: cheats.cpp has let it down by itself, no picture of it stays
        const float in = h == 0 ? 1.0f : -1.0f;
        p.fist(h, true), p.fi.hand_grip[h].orientation = p.fi.hand_aim[h].orientation = quest::yaw_quat(-in * 1.35f), p.hand[h] = Body::at(in * 0.12f, -0.12f, 0.32f), p.step(20);
        CHECK(s_shield && p.nets > 0, "the shield is up and drawn");
        s_shield = false, s_who.powers = {"flight"}, p.vr_menu(8), p.step(5);
        CHECK(!g_mix_body.shield[h].up && p.nets == 0, "put off in the menu: gone, no picture stays (%d)", p.nets);
    }
    fresh(), s_fight = false;
    Body p({"flight"});
    s_fight = false, p.air = true, p.fists_out(), p.step(40);
    CHECK(g_flies, "he flies");
    p.fi.controls.a = true, p.vr_menu(6), p.step(10);
    CHECK(g_flies, "the A that closed the menu does not drop him");
    p.fi.controls.a = false, p.step(2), p.fi.controls.a = true, p.step(1);
    CHECK(!g_flies, "the next A does");
    p.fi.controls.a = false;
}

static void shielding() {
    for (const int h : {0, 1}) {
        for (const bool first : {true, false}) {
            fresh(), s_fight = true;
            Body p({"shield"}, 100, first);
            const float in = h == 0 ? 1.0f : -1.0f;
            const Quat across = quest::yaw_quat(-in * 1.35f);  // the forearm's line toward his other side
            const auto guard = [&] { p.fist(h, true), p.fi.hand_grip[h].orientation = p.fi.hand_aim[h].orientation = across, p.hand[h] = Body::at(in * 0.12f, -0.12f, 0.32f), p.step(20); };
            CHECK(!s_shield, "no shield as he stands");
            p.fist(h, true), p.hand[h] = Body::at(-in * 0.12f, -0.12f, 0.32f), p.step(20);
            CHECK(!s_shield, "a fist that points ahead is none");
            guard();
            CHECK(s_shield && s_shield_way.y > 0.99f && p.nets >= 1 && told("shield: up on the", h == 0 ? "left" : "right"), "%s forearm across, %s: it is up, it faces ahead, drawn, told", h == 0 ? "left" : "right", first ? "first" : "third");
            const auto drawn = [&](int which) { int n = 0; for (int i = 0; i < g_props.n; i++) n += g_props.list[i].mesh == g_mix_body.mesh[which]; return n; };
            CHECK(drawn(1) == 1 && drawn(4) == 0, "the plain shield is his");
            s_who.key = "captain-america", p.step(1);
            CHECK(drawn(1) == 0 && drawn(4) == 1, "Captain America's has the star");
            s_who.key = "", p.step(1);
            s_seen.held = 1, s_seen.life = 6, p.step(1);
            CHECK(heard("disc_hit") && told("shield: it holds 1 blow", "6.0 of his life"), "a blow it holds: heard, felt, told");
            s_seen.past = 1, s_seen.by = 0, p.step(72);
            CHECK(told("the shield", "90 degrees off"), "one past it: told by how much");
            for (int i = 0; i < 6; i++) s_seen.held = 1, s_seen.life = 6, p.step(2);
            CHECK(!s_shield && told("the shield", "it took all it can"), "six blows at once are all it takes");
            p.step(static_cast<int>(72 * 2.2f * mx::kShieldBack));
            CHECK(s_shield, "a moment and it holds again");
            p.fist(h, false), p.step(20);
            CHECK(!s_shield && told("shield: down after"), "the hand opens: down");
            guard(), s_who.powers = {}, p.step(20);
            CHECK(!s_shield, "without the power: none");
            s_who.powers = {"shield"}, p.step(20), p.menus = true, p.step(20);
            CHECK(!s_shield, "a menu: none");
            p.menus = false, p.step(720);
            CHECK(told("his body, these 10 s", "the shield up"), "the 10 s tell it");
        }
    }
}
