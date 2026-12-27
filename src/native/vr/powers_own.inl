// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 79; COVERAGE G6): the powers only some have, by the words of assets/roster/characters.txt (never a name):
// `shock` (a fist held back till it is charged: its next blow jumps from him to three more), `camouflage` (the wrists crossed on the
// chest: for 6 s he is half see-through and no enemy but a boss knows where he is; a blow of his ends it), `tendrils` (G7: what he swings on
// is a living tendril round his web), `cars` (G7: a fist that meets a car dents it, and who stands round it is thrown over). Inside
// powers_play.inl.
void comic_burst(const float at[3], float size, double now);  // (comic_play.inl)
bool powers_small_draw(const WorldFromRoom& w, const float silk[3], double now);  // (powers_small.inl)
struct PowersOwn {
    // ---- the shock
    claims::ShockCharge charge;
    float charged[2] = {0, 0}, best[2] = {0, 0};
    double buzz_at[2] = {0, 0}, best_at[2] = {-10, -10};
    bool ready_told[2] = {false, false};
    powers::Cool shock_rest;
    struct Chain {
        bool on = false;
        int hand = 0, n = 0, walls = 0, id[powers::kShockMost] = {};
        double next_at = 0;
        float last[3] = {};
    } chain;
    struct Bolt {
        double at = -100;
        int from_id = 0, to_id = 0, hand = -1;   // (from: that hand's fist, else somebody)
        bool fine = false;                       // (item 89b: the lightning that streams: thinner, its own blue)
        float from[3] = {}, to[3] = {};
    } bolt[8];
    int next_bolt = 0;
    // ---- the camouflage
    powers::CloakRun cloak;
    claims::Cloak cloak_start;
    powers::Cool cloak_rest;
    double fool_at = 0, near_since = -1;
    int lost = 0, lost_most = 0, bosses = 0;
    bool veiled = false;
    // ---- a car struck
    double car_at[2] = {-10, -10};
    powers::Cool car_people;
    powers::Peak car_peak[2];
    struct Dent { double at = -100; float mid[3] = {}, first[3] = {}, place[3] = {}, out[3] = {}, turn = 0; } dent[4];
    int next_dent = 0;
    // ---- the tendrils
    WebStrand vine[2];
    bool vine_was[2] = {false, false};
    double vine_at[2] = {-10, -10}, vine_from[2] = {-10, -10};
    int mesh[4] = {-1, -1, -1, -1};   // a tendril's piece, a feeler, a dent, sparks
    // ---- rule 88
    long cars = 0, car_threw = 0, car_walls = 0, vines = 0, vine_frames = 0;
    double log_at = -10;
    long shocks = 0, shocked = 0, cloaks = 0, veil_draws = 0, bolts_drawn = 0;
} g_powers_own;

bool powers_can(const chars::Character* who, const char* word) { return who != nullptr && who->can(word); }
// His own colour (the fight's: vr/combat_colours.h), for what glows.
void powers_colour(float out[3]) {
    const unsigned c = g_fight_character != nullptr ? g_fight_character->arrow : fight_colours::kClassic.arrow;
    for (int k = 0; k < 3; k++) out[k] = static_cast<float>((c >> (16 - 8 * k)) & 255u) / 255.0f;
}

void powers_bolt(int hand, int from_id, const float from[3], int to_id, const float to[3], double now, bool fine = false) {
    PowersOwn& o = g_powers_own;
    PowersOwn::Bolt& b = o.bolt[o.next_bolt];
    o.next_bolt = (o.next_bolt + 1) % 8;
    b.at = now, b.hand = hand, b.from_id = from_id, b.to_id = to_id, b.fine = fine;
    std::copy(from, from + 3, b.from), std::copy(to, to + 3, b.to);
}
bool powers_chest(int id, float out[3]) {
    people_hold::Trunk t;
    if (!people_hold::trunk(id, t)) return false;
    for (int i = 0; i < 3; i++) out[i] = t.hips[i] + (t.neck[i] - t.hips[i]) * 0.65f;
    return true;
}

// The shock's next one: hurt, and the stroke to him; then whom it goes to from there.
void powers_shock_goes_on(JNIEnv* env, double now) {
    PowersGlue& p = g_powers;
    PowersOwn& o = g_powers_own;
    PowersOwn::Chain& c = o.chain;
    if (!c.on || now < c.next_at) return;
    const float per = std::max(1.0f, g_settings.world_scale);
    int id = c.n == 0 ? c.id[0] : 0;
    float at[3], wall[3];
    if (c.n > 0) {
        people_hold::Stands who[10];
        const int n = people_hold::around(c.last, powers::kShockJump, who, 10);
        for (int i = 0; i < n && id == 0; i++) {
            bool had = who[i].civilian;
            for (int k = 0; k < c.n; k++) had = had || c.id[k] == who[i].id;
            if (had || !powers_chest(who[i].id, at)) continue;
            if (swing_drive_world_ray(c.last, at, wall) == 1 && quest::length(Vec3{at[0] - wall[0], at[1] - wall[1], at[2] - wall[2]}) > 0.5f * per) c.walls++;
            else id = who[i].id;
        }
    } else if (!powers_chest(id, at)) {
        id = 0;
    }
    if (id != 0) {
        enemy_hurt::hurt(id, enemy_hurt::kShock, powers::kShockPunches[c.n]);
        powers_bolt(c.n == 0 ? c.hand : -1, c.n == 0 ? 0 : c.id[c.n - 1], c.n == 0 ? p.palm_w[c.hand] : c.last, id, at, now);
        if (c.n == 0) {
            clip(c.hand, now, 1.0f, 0.06f, 0.20f, kFeelCombat), clip(1 - c.hand, now, 0.35f, 0.03f, 0.10f, kFeelCombat);
            powers_sound(env, "shock_hit", 1.0f, at);
        } else {
            clip(c.hand, now, 0.45f, 0.02f, 0.05f, kFeelCombat);
        }
        std::copy(at, at + 3, c.last);
        c.id[c.n] = id, c.n++, c.next_at = now + powers::kShockHop, o.shocked++;
    }
    if (id != 0 && c.n < powers::kShockMost) return;
    c.on = false;
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the shock of the %s fist went through %d: %d %d %d %d; %d kept from it by a wall; it comes again in %.0f s", c.hand == 0 ? "left" : "right", c.n, c.id[0], c.id[1], c.id[2],
                    c.id[3], c.walls, powers::kShockRest);
}

void powers_shock(JNIEnv* env, bool may, double now) {
    PowersOwn& o = g_powers_own;
    const claims::BodyNow& b = g_claims_body;
    powers_shock_goes_on(env, now);
    if (o.shock_rest.back(now) && may) for (int h = 0; h < 2; h++) clip(h, now, 0.16f, 0.012f, 0.02f, kFeelTouch);
    if (!may || !b.fight || b.sign || !o.shock_rest.ready(now)) {
        o.charge = claims::ShockCharge{}, o.charged[0] = o.charged[1] = 0, o.ready_told[0] = o.ready_told[1] = false;
        return;
    }
    for (int h = 0; h < 2; h++) {
        const float was = o.charged[h], c = o.charged[h] = o.charge.step(h, b.hand[h], g_motion.fist(h), now);
        if (c > 0 && c >= was) o.best[h] = c, o.best_at[h] = now;
        if (c >= 1 && !o.ready_told[h]) o.ready_told[h] = true, powers_sound(env, "shock_ready", 0.7f, powers_palm(h)), clip(h, now, 0.70f, 0.04f, 0.08f, kFeelCombat);
        if (c < 1) o.ready_told[h] = false;
        if (const float buzz = powers::charge_buzz(c); buzz > 0 && now >= o.buzz_at[h]) {
            o.buzz_at[h] = now + powers::charge_every(c);
            clip(h, now, buzz, 0.018f, 0.02f, kFeelCombat);
        }
    }
}

// A blow went to the game: is it a charged fist's?
void powers_shock_thrown(const MotionEvents& mev, bool may, double now) {
    PowersGlue& p = g_powers;
    PowersOwn& o = g_powers_own;
    for (int h = 0; h < 2; h++) {
        if (!mev.punched[h] || !may || !o.shock_rest.ready(now) || o.chain.on) continue;
        if (!o.charge.charged(h, now)) {
            if (now - o.best_at[h] < 1.5 && o.best[h] > 0.30f) {
                char t[100];
                if (o.best[h] >= 1) std::snprintf(t, sizeof t, "the blow came %.1f s after the fist left its place (%.1f at most)", now - o.best_at[h], claims::ShockCharge::kKeeps);
                else std::snprintf(t, sizeof t, "the fist was held back %.1f s (%.1f at least)", static_cast<double>(o.best[h]) * claims::ShockCharge::kFor, claims::ShockCharge::kFor);
                powers_near_miss(now, "the shock", t);
            }
            o.best[h] = 0;
            continue;
        }
        g_claims.ask(h, claims::kHandShock, g_claims_here);
        if (!g_claims.mine(claims::kHandShock, h)) continue;
        int id = mev.contact[h].on && mev.contact[h].enemy > 0 ? mev.contact[h].enemy : 0;
        float at[3], far = 0;
        if (id == 0 && p.fist_way_ok[h]) id = powers_aimed(p.neck_w, p.fist_way[h], 0.8f, std::max(1.0f, g_settings.world_scale), at, &far);
        if (id == 0 || far > powers::kShockReach) {
            char t[100];
            if (id != 0) std::snprintf(t, sizeof t, "the nearest enemy that way was %.1f m off (%.1f at most)", static_cast<double>(far), static_cast<double>(powers::kShockReach));
            else std::snprintf(t, sizeof t, "no enemy where the charged fist went");
            powers_near_miss(now, "the shock", t);  // (it stays charged)
            continue;
        }
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the %s fist's blow is a charged one: the shock begins at %d", h == 0 ? "left" : "right", id);
        o.charge.spent(h), o.shock_rest.begin(now, powers::kShockRest), o.shocks++;
        o.chain = PowersOwn::Chain{};
        o.chain.on = true, o.chain.hand = h, o.chain.id[0] = id, o.chain.next_at = now + powers::kShockLands;
    }
}

void powers_cloak_ends(JNIEnv* env, double now, powers::CloakEnd why) {
    PowersOwn& o = g_powers_own;
    if (!o.cloak.on) return;
    const double lasted = now - o.cloak.at;
    o.cloak.end(now);
    people_hold::unfool();
    const int draws = glx::take_veil_draws();
    o.veil_draws += draws;
    for (int h = 0; h < 2; h++) clip(h, now, 0.45f, 0.03f, 0.10f, kFeelSwing);
    if (env != nullptr) powers_sound(env, "cloak_off", 0.7f);
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the camouflage ends after %.1f s: %s; at most %d had lost sight of him, %d bosses near had not; %d draws of him see-through", lasted, powers::kCloakEndNames[why],
                    o.lost_most, o.bosses, draws);
    if (draws == 0 && lasted > 1.0) TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 powers: WRONG: the camouflage never showed on his body");
}

void powers_cloak(JNIEnv* env, const MotionInput& in, bool may, double now) {
    PowersOwn& o = g_powers_own;
    const claims::BodyNow& b = g_claims_body;
    char t[160];
    if (!may) powers_cloak_ends(env, now, powers::kCloakScene);
    if (o.cloak.over(now)) powers_cloak_ends(env, now, powers::kCloakTime);
    if (o.cloak_rest.back(now) && may) for (int h = 0; h < 2; h++) clip(h, now, 0.16f, 0.012f, 0.02f, kFeelTouch);
    if (may && o.cloak_start.step(b, in.warns.n > 0)) {
        if (!o.cloak.on && !o.cloak_rest.ready(now)) {
            std::snprintf(t, sizeof t, "it comes again in %.1f s", o.cloak_rest.left(now));
            powers_near_miss(now, "the camouflage", t);
        } else {
            g_claims.ask(2, claims::kBothCloak, g_claims_here);
            if (!g_claims.mine(claims::kBothCloak, 2)) {
                powers_near_miss(now, "the camouflage", "his hands were another move's");
            } else if (o.cloak.on) {
                powers_cloak_ends(env, now, powers::kCloakAgain);
            } else {
                glx::take_veil_draws();
                o.cloak.begin(now), o.cloak_rest.begin(now, powers::kCloakRest), o.cloaks++;
                o.lost = o.lost_most = people_hold::fool(powers::kCloakReach, &o.bosses);
                o.fool_at = now + 0.25;
                for (int h = 0; h < 2; h++) clip(h, now, 0.55f, 0.10f, 0.30f, kFeelSwing);
                powers_sound(env, "cloak_on", 0.8f);
                TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the camouflage begins, %.0f s%s: %d enemies within %.0f m have lost sight of him, %d bosses have not", powers::kCloakFor, powers::g_no_rest ? " (Infinite Spidey: till he ends it)" : "", o.lost,
                                static_cast<double>(powers::kCloakReach), o.bosses);
            }
        }
        o.near_since = -1;
    } else if (may && !o.cloak.on && o.cloak_start.since < 0) {  // (nearly crossed, held so)
        const char* why = powers::cloak_near_miss(b, t, sizeof t);
        if (why[0] == 0) o.near_since = -1;
        else if (o.near_since < 0) o.near_since = now;
        else if (o.near_since < 1e8 && now - o.near_since > 0.5) o.near_since = 1e9, powers_near_miss(now, "the camouflage", why);
    }
    if (o.cloak.on && now >= o.fool_at) {
        o.fool_at = now + 0.25;
        o.lost = people_hold::fool(powers::kCloakReach, &o.bosses), o.lost_most = std::max(o.lost_most, o.lost);
    }
    if (o.cloak.tick(now)) for (int h = 0; h < 2; h++) clip(h, now, 0.30f, 0.015f, 0.02f, kFeelTouch);
    const float veil = o.cloak.veil(now);
    if (veil > 0 || o.veiled) glx::set_veil(veil, now);
    o.veiled = veil > 0;
}

// He struck: seen again.
void powers_cloak_struck(JNIEnv* env, const MotionEvents& mev, double now) {
    if (!g_powers_own.cloak.on) return;
    bool struck = mev.x_button || g_powers.lands.on || g_powers.ties.on || g_powers_own.chain.on;
    for (int h = 0; h < 2; h++) struck = struck || mev.punched[h] || mev.countered[h] || mev.web_tap[h] || mev.engaged[h] != 0 || mev.mash_tap[h] || people_hold::view(h).how != people_hold::kNone;
    if (struck) powers_cloak_ends(env, now, powers::kCloakAttack);
}

// A car struck: a fist's stroke, fast, that meets metal with a car's middle near.
void powers_cars(JNIEnv* env, bool may, double now) {
    PowersGlue& p = g_powers;
    PowersOwn& o = g_powers_own;
    if (!may) return;
    const float per = std::max(1.0f, g_settings.world_scale);
    for (int h = 0; h < 2; h++) {
        const claims::HandNow& k = g_claims_body.hand[h];
        const float al = std::sqrt(k.at.side * k.at.side + k.at.up * k.at.up + k.at.ahead * k.at.ahead);
        const float speed = al > 0.05f ? (k.way.side * k.at.side + k.way.up * k.at.up + k.way.ahead * k.at.ahead) / al : 0.0f;
        float mid[3];
        const float slow = o.car_peak[h].step(g_motion.fist(h) && k.valid ? speed : 0);
        if (slow > 0.8f && slow < powers::kCarFast && p.palm_ok[h] && traffic_car_near(p.palm_w[h], 2.6f, mid)) {
            char t[90];
            std::snprintf(t, sizeof t, "the fist came at %.1f m/s (%.1f at least)", static_cast<double>(slow), static_cast<double>(powers::kCarFast));
            powers_near_miss(now, "a car struck", t);
        }
        if (!g_motion.fist(h) || !k.valid || !k.free || g_claims_body.sign || !p.fist_way_ok[h] || speed < powers::kCarFast || now - o.car_at[h] < powers::kCarRest) continue;
        float a[3], b[3], hit[3];
        for (int i = 0; i < 3; i++) a[i] = p.palm_w[h][i] - p.fist_way[h][i] * 0.25f * per, b[i] = p.palm_w[h][i] + p.fist_way[h][i] * powers::kCarAhead * per;
        if (swing_drive_world_ray(a, b, hit) != 1) continue;
        if (!traffic_car_near(hit, powers::kCarMiddle, mid)) {
            o.car_at[h] = now, o.car_walls++;  // (a wall)
            continue;
        }
        g_claims.ask(h, claims::kHandOwnBlow, g_claims_here);
        if (!g_claims.mine(claims::kHandOwnBlow, h)) continue;
        o.car_at[h] = now, o.cars++;
        PowersOwn::Dent& d = o.dent[o.next_dent];
        o.next_dent = (o.next_dent + 1) % 4;
        d.at = now, d.turn = 6.2831853f * powers_model::dice(static_cast<int>(o.cars) + 900);
        for (int i = 0; i < 3; i++) d.mid[i] = d.first[i] = mid[i], d.place[i] = hit[i] - p.fist_way[h][i] * 0.025f * per - mid[i], d.out[i] = -p.fist_way[h][i];
        comic_burst(hit, 0.42f, now);
        int threw = 0;
        if (o.car_people.ready(now)) {
            people_hold::Stands who[8];
            const int n = people_hold::around(mid, powers::kCarRound, who, 8);
            for (int i = 0; i < n; i++) if (!who[i].civilian) enemy_hurt::hurt(who[i].id, enemy_hurt::kByCar, powers::kCarPunches), threw++;
            if (threw > 0) o.car_people.begin(now, 4.0);
        }
        o.car_threw += threw;
        clip(h, now, 1.0f, 0.06f, 0.18f, kFeelCombat), clip(1 - h, now, 0.40f, 0.03f, 0.10f, kFeelCombat);
        hit_stop_ask(70);
        powers_sound(env, "car_crunch", 1.0f, hit);
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the %s fist strikes a car at %.1f m/s, %.1f m from its middle; %d enemies round it thrown over", h == 0 ? "left" : "right", static_cast<double>(speed),
                        static_cast<double>(quest::length(Vec3{hit[0] - mid[0], hit[1] - mid[1], hit[2] - mid[2]}) / per), threw);
    }
}

void powers_own_off(JNIEnv* env, double now) {
    PowersOwn& o = g_powers_own;
    powers_cloak_ends(env, now, powers::kCloakScene);
    if (o.veiled) glx::set_veil(0, now), o.veiled = false;
    o.chain.on = false, o.charged[0] = o.charged[1] = 0, o.charge = claims::ShockCharge{};
}

bool powers_own_shown(double now) {
    for (const PowersOwn::Bolt& b : g_powers_own.bolt) if (now - b.at < powers::kBoltFor) return true;
    for (const PowersOwn::Dent& d : g_powers_own.dent) if (now - d.at < powers::kDentFor + powers::kDentGoes) return true;
    return g_powers_own.vine[0].on || g_powers_own.vine[1].on || g_powers_own.charged[0] > 0.12f || g_powers_own.charged[1] > 0.12f;
}

// A thing of one metre along +z put from one place of the room to another, `across` times as thick, turned round its own line.
bool powers_stroke(int mesh, const Vec3& from, const Vec3& to, float turn, float across, const float tint[3], float alpha, int group, bool light = true) {
    const Vec3 z = to - from;
    const float len = quest::length(z);
    if (!(len > 0.02f) || len > 60 || !std::isfinite(len)) return false;
    const Vec3 u = z * (1.0f / len), side = std::fabs(u.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 x{side.y * u.z - side.z * u.y, side.z * u.x - side.x * u.z, side.x * u.y - side.y * u.x};
    x = x * (1.0f / std::max(1e-3f, quest::length(x)));
    const Vec3 y{u.y * x.z - u.z * x.y, u.z * x.x - u.x * x.z, u.x * x.y - u.y * x.x};
    const float c = std::cos(turn) * across, s = std::sin(turn) * across;
    const Vec3 col[3] = {x * c + y * s, y * c - x * s, z};
    PropDraw d;
    for (int k = 0; k < 3; k++) d.lin[3 * k] = col[k].x, d.lin[3 * k + 1] = col[k].y, d.lin[3 * k + 2] = col[k].z, d.tint[k] = tint[k];
    d.mesh = mesh, d.off[0] = from.x, d.off[1] = from.y, d.off[2] = from.z, d.alpha = alpha, d.light = light, d.group = group;
    return props_give(d);
}

// The strands of this frame, for the tendrils round them: the port's own (first person), else the game's line from his posed hand.
void powers_vines(JNIEnv* env, const WebStrand web[2], const WorldFromRoom& w, bool may, double now) {
    PowersOwn& o = g_powers_own;
    for (int h = 0; h < 2; h++) {
        WebStrand s = may ? web[h] : WebStrand{};
        WebLine line;
        ArmJoints arm;
        if (may && !g_first_person && !s.on && w.valid && engine_camera_web_line(h, line) && line.state <= 2 && line.drawn && player_arm_joints(h, arm)) {
            s.on = true, s.from = room_of(w, arm.wrist), s.to = room_of(w, line.end);
        }
        if (s.on && !o.vine_was[h] && now - o.vine_at[h] > 0.25) {
            o.vines++, o.vine_from[h] = now;
            powers_sound(env, "tendril", 0.8f, powers_palm(h));
            clip(h, now, 0.38f, 0.05f, 0.14f, kFeelSwing);
        }
        if (s.on) o.vine_at[h] = now;
        o.vine_was[h] = s.on, o.vine[h] = s;
    }
}
bool powers_vines_draw(const float tint[3], double now) {
    PowersOwn& o = g_powers_own;
    bool any = false;
    for (int h = 0; h < 2; h++) {
        const WebStrand& s = o.vine[h];
        Vec3 p[kStrandSteps + 1];
        float at[kStrandSteps + 1];
        if (!s.on || !strand_points(s, p, at) || at[kStrandSteps] < 0.05f) continue;
        const auto on = [&](float u) {  // the strand's place at that share of its way, writhing a little between its ends
            const float want = u * at[kStrandSteps];
            int i = 1;
            while (i < kStrandSteps && at[i] < want) i++;
            const float k = std::clamp((want - at[i - 1]) / std::max(1e-4f, at[i] - at[i - 1]), 0.0f, 1.0f), wave = 0.018f * std::sin(3.1415927f * u);
            const float t = static_cast<float>(std::fmod(now, 1000.0));
            return p[i - 1] + (p[i] - p[i - 1]) * k + Vec3{wave * std::sin(4.1f * t - 11 * u), wave * std::sin(3.3f * t - 9 * u + 1), wave * std::cos(3.7f * t - 10 * u)};
        };
        const float turn = 0.6f * static_cast<float>(std::sin(2.2 * now)) + 2.0f * static_cast<float>(h);
        for (int i = 0; i < powers::kVineParts; i++)
            any = powers_stroke(o.mesh[0], on(powers::vine_at(i)), on(powers::vine_at(i + 1)), turn, powers::vine_thick(i), tint, s.alpha, 70 + h, false) || any;
        const Vec3 way = p[kStrandSteps] - p[0];
        const float l = quest::length(way), out = std::clamp(static_cast<float>((now - o.vine_from[h]) / 0.25), 0.0f, 1.0f);
        if (l > 0.05f) for (int k = 0; k < 3; k++) {  // the feelers at his wrist reach out along it and curl
            const float grown = out * (0.95f + 0.20f * static_cast<float>(std::sin(5.0 * now + 2.1 * k)));
            any = powers_stroke(o.mesh[1], p[0], p[0] + way * (grown / l), 2.0944f * static_cast<float>(k) + 0.35f * static_cast<float>(std::sin(3.1 * now + k)), grown, tint, s.alpha, 70 + h, false) || any;
        }
    }
    o.vine_frames += any ? 1 : 0;
    return any;
}
bool powers_dents_draw(const WorldFromRoom& w, double now) {
    PowersOwn& o = g_powers_own;
    const float plain[3] = {1, 1, 1}, spark[3] = {1.0f, 0.8f, 0.5f};
    bool any = false;
    for (int i = 0; i < 4; i++) {
        PowersOwn::Dent& d = o.dent[i];
        const double age = now - d.at;
        if (age < 0 || age > powers::kDentFor + powers::kDentGoes) continue;
        float mid[3];
        if (traffic_car_near(d.mid, 2.0f, mid)) std::copy(mid, mid + 3, d.mid);  // (it drives on: the dent with it)
        else d.at = std::min(d.at, now - powers::kDentFor);                       // (gone: the dent goes)
        if (quest::length(Vec3{d.mid[0] - d.first[0], d.mid[1] - d.first[1], d.mid[2] - d.first[2]}) > 6.0f * w.scale) d.at = std::min(d.at, now - powers::kDentFor);  // (it may have turned)
        float a[3], b[3];
        for (int k = 0; k < 3; k++) a[k] = d.mid[k] + d.place[k], b[k] = a[k] + d.out[k] * w.scale;
        const Vec3 at = room_of(w, a), to = room_of(w, b);
        any = powers_stroke(o.mesh[2], at, to, d.turn, 0.62f, plain, std::clamp(static_cast<float>((powers::kDentFor + powers::kDentGoes - age) / powers::kDentGoes), 0.0f, 1.0f), 80 + i, false) || any;
        if (age < 0.16) any = powers_stroke(o.mesh[3], at, at + (to - at) * (0.25f + 4.0f * static_cast<float>(age)), d.turn, 0.25f + 4.0f * static_cast<float>(age), spark, 1.0f - static_cast<float>(age / 0.16), 84 + i) || any;
    }
    return any;
}

bool powers_own_draw(const WorldFromRoom& w, const int bolts[4], double now) {
    PowersGlue& p = g_powers;
    PowersOwn& o = g_powers_own;
    float tint[3];
    const float hot[3] = {1, 1, 1}, silk[3] = {static_cast<float>((g_silk_now >> 16) & 255u) / 255.0f, static_cast<float>((g_silk_now >> 8) & 255u) / 255.0f, static_cast<float>(g_silk_now & 255u) / 255.0f};
    powers_colour(tint);
    if (o.mesh[0] < 0) o.mesh[0] = g_props.view.add(powers_model::vine()), o.mesh[1] = g_props.view.add(powers_model::feeler()), o.mesh[2] = g_props.view.add(powers_model::dent()), o.mesh[3] = g_props.view.add(pistol_model::sparks());
    bool any = powers_small_draw(w, silk, now);
    any = powers_vines_draw(silk, now) || any;
    any = powers_dents_draw(w, now) || any;
    const int beat = static_cast<int>(now * 30);
    for (int i = 0; i < 8; i++) {
        PowersOwn::Bolt& b = o.bolt[i];
        const double age = now - b.at;
        if (age < 0 || age > powers::kBoltFor) continue;
        if (b.hand >= 0) std::copy(p.palm_w[b.hand], p.palm_w[b.hand] + 3, b.from);
        else if (b.from_id != 0) powers_chest(b.from_id, b.from);
        powers_chest(b.to_id, b.to);
        const Vec3 from = room_of(w, b.from), to = room_of(w, b.to);
        const float across = std::clamp(0.5f + 0.22f * quest::length(to - from), 0.5f, 1.5f), alpha = std::clamp(static_cast<float>((powers::kBoltFor - age) / 0.12), 0.0f, 1.0f);
        const int k = powers::kShockMost * i + beat;
        if (b.fine) {
            const float blue[3] = {0.34f, 0.52f, 1.0f}, pale[3] = {0.80f, 0.90f, 1.0f};
            any = powers_stroke(bolts[k & 3], from, to, 1.7f * static_cast<float>(k), 0.85f * across, blue, 0.75f * alpha, 50 + i) || any;
            any = powers_stroke(bolts[(k + 1) & 3], from, to, 2.9f * static_cast<float>(k), 0.45f * across, pale, 0.80f * alpha, 50 + i) || any;
            o.bolts_drawn++;
            continue;
        }
        any = powers_stroke(bolts[k & 3], from, to, 1.7f * static_cast<float>(k), 1.6f * across, tint, alpha, 50 + i) || any;
        any = powers_stroke(bolts[(k + 1) & 3], from, to, 2.9f * static_cast<float>(k), across, hot, 0.8f * alpha, 50 + i) || any;
        o.bolts_drawn++;
    }
    for (int h = 0; h < 2; h++) {  // the charging fist: short strokes leave it, more and longer
        const float c = o.charged[h];
        if (c <= 0.12f || !p.palm_ok[h]) continue;
        const Vec3 at = room_of(w, p.palm_w[h]);
        for (int k = 0; k < (c >= 1 ? 4 : c > 0.5f ? 3 : 2); k++) {
            const int seed = 13 * (beat / 2) + 7 * k + 101 * h;
            const float a = 6.2831853f * powers_model::dice(seed), z = 2 * powers_model::dice(seed + 1) - 1, r = std::sqrt(std::max(0.0f, 1 - z * z)), len = (0.07f + 0.11f * c) * (0.6f + 0.8f * powers_model::dice(seed + 2));
            any = powers_stroke(bolts[(seed >> 1) & 3], at, at + Vec3{r * std::cos(a), z, r * std::sin(a)} * len, a, 0.35f, (k & 1) != 0 ? hot : tint, 0.35f + 0.65f * c, 60 + h) || any;
        }
    }
    return any;
}

void powers_own_log(double now) {
    PowersOwn& o = g_powers_own;
    if (now - o.log_at < 10.0) return;
    o.log_at = now;
    if (o.shocks + o.cloaks + o.veil_draws > 0)
        LOGI("vr: 1.0.1 powers of his own, these 10 s: shocks %ld (%ld struck, strokes drawn in %ld frames), camouflages %ld (his body see-through in %ld draws)", o.shocks, o.shocked, o.bolts_drawn, o.cloaks, o.veil_draws);
    if (o.cars + o.vines + o.car_walls > 0)
        LOGI("vr: 1.0.1 powers of his own, these 10 s: cars struck %ld (%ld enemies thrown over by them; %ld strokes met a wall, no car), tendrils thrown %ld (drawn in %ld frames)", o.cars, o.car_threw, o.car_walls, o.vines,
             o.vine_frames);
    o.shocks = o.shocked = o.cloaks = o.veil_draws = o.bolts_drawn = o.cars = o.car_threw = o.car_walls = o.vines = o.vine_frames = 0;
}
