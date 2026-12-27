// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 89b): the powers of his whole body, in the frame, inside tasm2vr.cpp after mix_play.inl: the thunderclap
// (claims.h ClapStart, powers_mix.h kClap*), the flight (claims.h FlyStart, flight.h, swing_drive.cpp flight_step), the arm that stretches,
// the shield on a forearm (cheats.h shield: where the blow is known). The super speed is the sprint's (sprint_play.inl, climb.cpp).
// mix_body_frame runs right after mix_frame (his palms are known, the stick and A are still his), mix_body_heard after the motion,
// mix_body_draw after mix_draw. Without the power nothing of it runs.
struct MixBody {
    MixCost cost;
    // ---- the clap
    claims::ClapStart clap;
    powers::Cool clap_rest;
    double clap_at = -10;
    float clap_from[3] = {}, clap_way[3] = {};
    long claps = 0, clap_hits = 0, clap_walls = 0;
    // ---- the flight
    claims::FlyStart fly;
    int flights = 0, pose = 0;
    double since = -1, feet_at = -1, other_at = -1, stands_at = -1, told_at = -10, scene_at = -1;
    bool a_was = true, eat_a = false;
    float want = 0, most = 0, metres = 0, top = 0, high = 0;
    long by_fists = 0, by_stick = 0, frames = 0;
    // ---- the arms
    struct Arm { double at = -10; int id = 0; float to[3] = {}; bool struck = true; } arm[2];
    double arm_rest[2] = {-10, -10};
    long reached = 0, short_of = 0;
    // ---- the shield
    powers::ShieldArm shield[2];
    quest::Quat forearm[2], head;
    double shield_hit = -10, shield_since = -1;
    float shield_left = powers::kShieldHolds;
    long raised = 0, held = 0, past = 0;
    float kept = 0;
    bool spent = false;
    int mesh[5] = {-1, -1, -1, -1, -1};
    double log_at = -10;
    long drawn = 0;
} g_mix_body;

const char* flight_name(int h) { return h == 0 ? "left" : "right"; }

// Both open hands clapped: a wall of air goes out before him.
void mix_thunderclap(JNIEnv* env, const quest::FrameInfo& fi, bool may, double now) {
    using namespace powers;
    MixBody& m = g_mix_body;
    PowersGlue& p = g_powers;
    if (m.clap_rest.back(now) && may) for (int h = 0; h < 2; h++) clip(h, now, 0.16f, 0.012f, 0.02f, kFeelTouch);
    if (!may) {
        m.clap = claims::ClapStart{};
        return;
    }
    const bool made = m.clap.step(g_claims_body);
    char t[120];
    if (m.clap.no != nullptr) std::snprintf(t, sizeof t, "%s: %.2f", m.clap.no, static_cast<double>(m.clap.by)), powers_near_miss(now, "the thunderclap", t);
    if (!made) return;
    if (!m.clap_rest.ready(now)) {
        std::snprintf(t, sizeof t, "it comes again in %.1f s", m.clap_rest.left(now));
        powers_near_miss(now, "the thunderclap", t);
        return;
    }
    g_claims.ask(2, claims::kBothClap, g_claims_here);
    if (!g_claims.mine(claims::kBothClap, 2)) return powers_near_miss(now, "the thunderclap", "his hands belong to something else now");
    Vec3 ahead = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
    ahead.y = std::clamp(ahead.y, -0.5f, 0.35f);
    if (!(quest::length(ahead) > 0.1f) || !arm_world_way(p.space, ahead * (1.0f / quest::length(ahead)), m.clap_way) || !p.palm_ok[0] || !p.palm_ok[1]) return;
    const float per = std::max(1.0f, g_settings.world_scale);
    for (int i = 0; i < 3; i++) m.clap_from[i] = 0.5f * (p.palm_w[0][i] + p.palm_w[1][i]);
    m.clap_at = now, m.claps++, m.clap_rest.begin(now, kClapRest);
    people_hold::Stands who[24];
    const int n = people_hold::around(m.clap_from, kClapRound + 0.5f, who, 24);
    int struck = 0, walls = 0, spared = 0;
    for (int i = 0; i < n; i++) {
        people_hold::Trunk tr;
        float at[3], hit[3], along = 0, l = 0;
        if (people_hold::trunk(who[i].id, tr)) for (int k = 0; k < 3; k++) at[k] = 0.4f * tr.hips[k] + 0.6f * tr.neck[k];
        else for (int k = 0; k < 3; k++) at[k] = who[i].feet[k] + (k == g_up_axis ? g_up_sign * 1.1f * per : 0.0f);
        for (int k = 0; k < 3; k++) along += (at[k] - m.clap_from[k]) * m.clap_way[k], l += (at[k] - m.clap_from[k]) * (at[k] - m.clap_from[k]);
        l = std::sqrt(l);
        const float far = l / per, worth = clap_punches(far);
        if (worth <= 0 || (far > 0.8f && along < std::cos(kClapWide) * l)) continue;
        if (who[i].civilian) {
            spared++;
            continue;
        }
        if (far > 1.0f && swing_drive_world_ray(m.clap_from, at, hit) == 1 && quest::length(Vec3{at[0] - hit[0], at[1] - hit[1], at[2] - hit[2]}) > 0.5f * per) {
            walls++;
            continue;
        }
        enemy_hurt::hurt(who[i].id, far < 3.5f ? enemy_hurt::kBlast : enemy_hurt::kHeavier, worth), struck++;
    }
    m.clap_hits += struck, m.clap_walls += walls;
    for (int h = 0; h < 2; h++) clip(h, now, 1.0f, 0.09f, 0.32f, kFeelCombat);
    if (struck > 0) hit_stop_ask(70);
    powers_sound(env, "clap", 1.0f, m.clap_from);
    people_hold::frighten(m.clap_from, nullptr, "a thunderclap");
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 mix: the thunderclap: the hands met at %.1f m/s after %.2f s: %d thrown back within %.0f m before him, %d behind a wall, %d passers-by spared", static_cast<double>(m.clap.peak),
                    static_cast<double>(m.clap.took), struck, static_cast<double>(kClapRound), walls, spared);
}

// The flight. `fg` is the frame the motion gets, `fi_play` its copy.
void mix_flight(JNIEnv* env, const MotionInput& in, const quest::FrameInfo& fi, quest::FrameInfo& fi_play, const quest::FrameInfo*& fg, bool may, float top, double now, float dt) {
    MixBody& m = g_mix_body;
    PowersGlue& p = g_powers;
    const claims::BodyNow& b = g_claims_body;
    const flight::Told told = swing_drive_state().flight;
    const bool left = g_settings.left_handed;
    const bool a = left ? fg->controls.x : fg->controls.a;
    const char* why = nullptr;
    if (in.scene_changed) m.a_was = true;  // (the A that closed the VR menu is no wish to drop)
    if (!g_flies) {
        const bool now_free = may && !g_glider_here && !g_gliding && !g_climb_has && !in.on_wall && !in.climbing;
        if (!now_free) {
            m.fly.since = -1;
        } else {
            const bool made = m.fly.step(b);
            // (near misses: he stands with both fists out; the fists not far enough)
            const bool out = claims::FlyStart::fist_out(b.hand[0], claims::FlyStart::kOut) && claims::FlyStart::fist_out(b.hand[1], claims::FlyStart::kOut);
            if (!(out && b.feet && !b.fight)) m.stands_at = -1;
            else if (m.stands_at < 0) m.stands_at = now;
            else if (now - m.stands_at > 0.8) m.stands_at = now + 20, powers_near_miss(now, "the flight", "he stands on something: jump, then stretch both fists");
            if (const float l = m.fly.nearly(b); l > 0) {
                char t[90];
                std::snprintf(t, sizeof t, "the nearer fist only %.2f m from his neck (%.2f at least)", static_cast<double>(l), static_cast<double>(claims::FlyStart::kOut));
                powers_near_miss(now, "the flight", t);
            }
            if (made) {
                g_claims.ask(2, claims::kBothFly, g_claims_here);
                if (g_claims.mine(claims::kBothFly, 2)) {
                    g_flies = true, m.flights++, m.since = now, m.feet_at = m.other_at = m.scene_at = -1, m.told_at = now;
                    m.most = m.metres = m.high = 0, m.by_fists = m.by_stick = m.frames = 0, m.top = top;
                    for (int h = 0; h < 2; h++) clip(h, now, 0.8f, 0.05f, 0.20f, kFeelSwing);
                    powers_sound(env, "air_dash", 0.9f);
                    LOGI("vr: 1.0.1 flight: %d begins at %.1f m/s, up to %.0f m/s", m.flights, static_cast<double>(std::hypot(g_body_vspeed, g_body_hspeed)), static_cast<double>(top));
                } else {
                    powers_near_miss(now, "the flight", "his hands belong to something else now");
                }
            }
        }
    } else {
        const bool scene = !in.play && !in.menus && !g_opts_shown;
        if (!scene) m.scene_at = -1;
        else if (m.scene_at < 0) m.scene_at = now;
        const bool feet = b.feet && now - m.since > 0.25, other = told.id != m.flights && !feet;
        if (!feet) m.feet_at = -1;
        else if (m.feet_at < 0) m.feet_at = now;
        if (!other) m.other_at = -1;
        else if (m.other_at < 0) m.other_at = now;
        const chars::Character* who = chars::now();
        if (!g_settings.powers || who == nullptr || !who->can("flight")) why = "the power is not his any more";
        else if (scene && now - m.scene_at > 0.25) why = "the game has him";
        else if (in.menus || g_opts_shown) why = nullptr;  // (a menu over the game: he hangs there)
        else if (g_phys[0].rope.live() || g_phys[1].rope.live()) why = "a web bears him";
        else if (g_climb_has || in.on_wall || in.climbing) why = "a wall has him";
        else if (g_glider_here) why = "the glider";
        else if (m.feet_at >= 0 && now - m.feet_at > 0.10) why = "he landed";
        else if (m.other_at >= 0 && now - m.other_at > 0.8) why = "the game has him in a move of its own";
        else if (a && !m.a_was) why = "the jump button", m.eat_a = true;
        else if (m.fly.lets_go(b)) why = "both hands open and low";
        if (why != nullptr) {
            g_flies = false, m.fly = claims::FlyStart{}, m.fly.armed = false;
            for (int h = 0; h < 2; h++) clip(h, now, 0.35f, 0.02f, 0.08f, kFeelSwing);
            LOGI("vr: 1.0.1 flight: %d ends after %.1f s: %s; %.0f m, %.1f m/s at most, %.0f m over the street at most; of %ld frames %ld by the fists, %ld by the stick; steps %ld, at a wall %ld, braked before one %ld, in moves of the game's %ld",
                 m.flights, now - m.since, why, static_cast<double>(m.metres), static_cast<double>(m.most), static_cast<double>(m.high), m.frames, m.by_fists, m.by_stick, told.steps, told.walls, told.braked, told.others);
        }
    }
    if (!a) m.eat_a = false;
    m.a_was = a;
    flight::Ask& ask = g_drive.flight;
    ask.id = g_flies ? m.flights : -1;
    std::fill(ask.want, ask.want + 3, 0.0f);
    Vec3 want;
    const bool steers = g_flies && may;
    if (steers) {
        const Vec3 neck = quest::neck_of(fi.head);
        const float grips = 0.5f * (claims::kGripOpen + claims::kGripShut);
        const auto fist = [&](int h) { return b.hand[h].valid && b.hand[h].free && b.hand[h].grip > grips && b.hand[h].trigger <= claims::kTrigEasy; };
        const Vec3 by_fists = fist(0) && fist(1) ? flight::fists(fi.hand_grip[0].position - neck, fi.hand_grip[1].position - neck) : Vec3{};
        const float x = left ? fi.controls.right_x : fi.controls.left_x, y = left ? fi.controls.right_y : fi.controls.left_y;
        const Vec3 by_stick = flight::stick(x, y, quest::rotate(fi.head.orientation, Vec3{0, 0, -1}), quest::rotate(fi.head.orientation, Vec3{1, 0, 0}));
        want = flight::both(by_fists, by_stick);
        const float l = quest::length(want);
        float way[3];
        if (l > 1e-3f && arm_world_way(p.space, want * (1.0f / l), way)) for (int i = 0; i < 3; i++) ask.want[i] = way[i] * l * top;
        m.frames++, m.by_fists += quest::length(by_fists) > 0.05f, m.by_stick += quest::length(by_stick) > 0.05f;
        m.most = std::max(m.most, told.speed), m.metres += told.speed * dt;
        if (std::isfinite(told.height) && told.height < 1e6f) m.high = std::max(m.high, told.height);
        const float hum = 0.03f + 0.10f * std::clamp(told.speed / flight::kFaster, 0.0f, 1.0f);
        for (int h = 0; h < 2; h++) g_glide_feel[h] = std::max(g_glide_feel[h], hum * (0.8f + 0.2f * static_cast<float>(std::sin(now * 70))));
        g_menu.hint("hint_flight_101", "You fly: both fists out, and you go where they point, the farther out the faster. Or let your hands be and push the left stick: you go where you look. A, or both open hands low, and you drop.", now);
        if (now - m.told_at > 10) {
            m.told_at = now;
            LOGI("vr: 1.0.1 flight: %.1f m/s (asked %.1f), %.1f m over the street, lies %.2f rad; fists %.2f, stick %.2f %.2f", static_cast<double>(told.speed), static_cast<double>(l * top), static_cast<double>(told.height),
                 static_cast<double>(g_fly_lies), static_cast<double>(quest::length(by_fists)), static_cast<double>(x), static_cast<double>(y));
        }
    }
    // his body lies forward by his speed
    float lies = 0;
    if (g_flies && told.id == m.flights) {
        const float yaw = g_chest_valid && g_first_person ? g_chest.yaw : quest::tracking_yaw(fi.head.orientation);
        float chest[3], up[3] = {0, 0, 0};
        up[g_up_axis] = g_up_sign;
        if (arm_world_way(p.space, Vec3{-std::sin(yaw), 0, -std::cos(yaw)}, chest)) lies = flight::lies(Vec3{told.v[0], told.v[1], told.v[2]}, Vec3{up[0], up[1], up[2]}, Vec3{chest[0], chest[1], chest[2]}, top);
    }
    g_fly_lies += (lies - g_fly_lies) * std::min(1.0f, 3.0f * std::max(0.0f, dt));
    if (g_fly_lies < 0.004f && lies <= 0) g_fly_lies = 0;
    // what the game must not hear: his walking stick, his A
    if (steers || m.eat_a) {
        if (fg != &fi_play) fi_play = *fg;
        quest::Controls& o = fi_play.controls;
        if (steers) (left ? o.right_x : o.left_x) = 0, (left ? o.right_y : o.left_y) = 0;
        if (m.eat_a) (left ? o.x : o.a) = false;
        fg = &fi_play;
    }
}

// A forearm held across before him, its fist closed: the shield is on it, and what comes from there takes nothing.
void mix_shield(JNIEnv* env, const quest::FrameInfo& fi, bool may, double now, float dt) {
    using namespace powers;
    MixBody& m = g_mix_body;
    PowersGlue& p = g_powers;
    const claims::BodyNow& b = g_claims_body;
    const float yaw = quest::tracking_yaw(fi.head.orientation);
    m.head = fi.head.orientation;
    m.shield_left = std::min(kShieldHolds, m.shield_left + dt / kShieldBack);
    if (m.spent && m.shield_left >= 2) m.spent = false;
    int by = -1;
    for (int h = 0; h < 2; h++) {
        const claims::HandNow& k = b.hand[h];
        m.forearm[h] = fi.hand_aim[h].orientation;
        const claims::Place way = claims::place_of(quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}), Vec3{}, yaw);
        const bool was = m.shield[h].up;
        const bool can = may && k.valid && k.free && k.grip >= (was ? claims::kGripOpen : claims::kGripShut) && k.trigger <= claims::kTrigEasy && !b.sign && by < 0;
        const bool up = m.shield[h].step(h, can, k.at.side, k.at.up, k.at.ahead, way.side, k.speed, now);
        if (up) by = h;
        if (up && !was) {
            m.raised++, m.shield_since = now;
            clip(h, now, 0.45f, 0.02f, 0.06f, kFeelTouch), powers_sound(env, "disc_back", 0.5f, powers_palm(h));
            TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 shield: up on the %s forearm, %.0f blows left in it", flight_name(h), static_cast<double>(std::floor(m.shield_left)));
        }
        if (!up && was) TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 shield: down after %.1f s", now - m.shield_since);
    }
    float faces[3];
    Vec3 ahead = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
    ahead.y = 0;
    const bool up = by >= 0 && !m.spent && quest::length(ahead) > 0.1f && arm_world_way(p.space, ahead * (1.0f / std::max(0.1f, quest::length(ahead))), faces);
    cheats::shield(up, faces);
    const cheats::ShieldSeen seen = cheats::shield_seen();
    if (seen.past > 0) {
        char t[90];
        std::snprintf(t, sizeof t, "a blow came past it, %.0f degrees off its middle (75 at most)", static_cast<double>(std::acos(std::clamp(seen.by, -1.0f, 1.0f)) * 57.3f));
        powers_near_miss(now, "the shield", t), m.past += seen.past;
    }
    if (seen.held <= 0) return;
    m.held += seen.held, m.kept += seen.life, m.shield_hit = now, m.shield_left = std::max(0.0f, m.shield_left - static_cast<float>(seen.held));
    if (by >= 0) for (int i = 0; i < 3; i++) clip(by, now + 0.03 * i, 0.95f - 0.2f * static_cast<float>(i), 0.012f, 0.03f, kFeelCombat);
    powers_sound(env, "disc_hit", 1.0f, by >= 0 ? powers_palm(by) : nullptr);
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 shield: it holds %ld blow%s, %.1f of his life kept; %.1f left in it", seen.held, seen.held > 1 ? "s" : "", static_cast<double>(seen.life), static_cast<double>(m.shield_left));
    if (m.shield_left < 1 && !g_no_rest) m.spent = true, powers_near_miss(now, "the shield", "it took all it can: a moment and it holds again");
}

// Before the motion.
void mix_body_frame(JNIEnv* env, MotionInput& in, const quest::FrameInfo& fi, quest::FrameInfo& fi_play, const quest::FrameInfo*& fg, double now, float dt) {
    using namespace powers;
    const auto t0 = std::chrono::steady_clock::now();
    MixBody& m = g_mix_body;
    const chars::Character* who = chars::now();
    const auto can = [&](const char* word) { return g_settings.powers && who != nullptr && who->can(word); };
    const bool may = g_powers.may && g_settings.powers;
    if (can("thunderclap") || m.clap_at > 0) mix_thunderclap(env, fi, may && can("thunderclap") && !g_glider_rides, now);
    if (can("flight") || g_flies || g_fly_lies > 0 || m.eat_a) {
        mix_flight(env, in, fi, fi_play, fg, may && can("flight"), can("speed") ? flight::kFaster : flight::kFast, now, dt);
        in.fi = fg;
    } else {
        g_drive.flight.id = -1;
    }
    if (can("shield") || cheats::shield_up() || m.shield[0].up || m.shield[1].up) mix_shield(env, fi, may && can("shield"), now, dt);
    // ---- the arms that stretched: they land
    for (MixBody::Arm& a : m.arm) {
        if (a.struck || now - a.at < kStretchOut) continue;
        a.struck = true;
        const int h = static_cast<int>(&a - m.arm);
        people_hold::Trunk t;
        if (people_hold::trunk(a.id, t)) for (int i = 0; i < 3; i++) a.to[i] = 0.4f * t.hips[i] + 0.6f * t.neck[i];
        enemy_hurt::hurt(a.id, enemy_hurt::kStretched, kStretchPunches), m.reached++;
        clip(h, now, 0.85f, 0.04f, 0.10f, kFeelCombat), hit_stop_ask(40);
        powers_sound_on(env, "power_hit", 0.9f, a.id);
    }
    m.cost.add(t0);
    if (now - m.log_at >= 10.0) {
        if (m.log_at > 0 && m.claps + m.reached + m.short_of + m.raised + m.held + m.past > 0) {
            LOGI("vr: 1.0.1 mix, his body, these 10 s: claps %ld (%ld thrown, %ld behind walls); the arm stretched to %ld, %ld short; the shield up %ld times, held %ld blows (%.1f of his life), %ld past it; drawn in %ld frames; %.0f us of a frame, %.0f at most", m.claps,
                 m.clap_hits, m.clap_walls, m.reached, m.short_of, m.raised, m.held, static_cast<double>(m.kept), m.past, m.drawn, m.cost.mean(), m.cost.most);
        }
        m.claps = m.clap_hits = m.clap_walls = m.reached = m.short_of = m.raised = m.held = m.past = m.drawn = 0, m.kept = 0, m.cost = MixCost{}, m.log_at = now;
    }
}

// After the motion: a punch thrown toward somebody a few metres off gets there.
void mix_body_heard(JNIEnv* env, const MotionEvents& mev, double now) {
    using namespace powers;
    MixBody& m = g_mix_body;
    PowersGlue& p = g_powers;
    const chars::Character* who = chars::now();
    if (!g_settings.powers || who == nullptr || !p.may || !who->can("stretch")) return;
    const float per = std::max(1.0f, g_settings.world_scale);
    for (int h = 0; h < 2; h++) {
        if (!mev.punched[h] || !p.palm_ok[h] || g_hand_full[h] || g_claims_body.sign || now < m.arm_rest[h]) continue;
        float at[3], far = 0;
        const float* const way = p.fist_way_ok[h] ? p.fist_way[h] : p.aim_w[h];
        int id = powers_aimed(p.palm_w[h], way, kStretchWide, per, at, &far);
        if (id == 0) id = powers_aimed(p.palm_w[h], p.aim_w[h], kStretchWide, per, at, &far);
        if (id != 0 && far <= kStretchNear) continue;  // (the fist itself reaches him: the game's own blow)
        if (id == 0 || far > kStretchFar) {
            char t[90];
            if (id == 0) std::snprintf(t, sizeof t, "no enemy the way the fist went");
            else std::snprintf(t, sizeof t, "the one the fist went to stands %.1f m off (%.1f at most)", static_cast<double>(far), static_cast<double>(kStretchFar));
            m.short_of++, powers_near_miss(now, "the stretching arm", t);
            continue;
        }
        m.arm[h] = MixBody::Arm{now, id, {at[0], at[1], at[2]}, false}, m.arm_rest[h] = now + kStretchRest;
        clip(h, now, 0.5f, 0.05f, 0.08f, kFeelCombat), powers_sound(env, "disc_throw", 0.55f, p.palm_w[h]);
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 mix: the %s arm stretches to %d, %.1f m off", flight_name(h), id, static_cast<double>(far));
    }
}

bool mix_body_shown(double now) {
    const MixBody& m = g_mix_body;
    return now - m.clap_at < powers::kClapRing || now - m.arm[0].at < 0.4 || now - m.arm[1].at < 0.4 || m.shield[0].up || m.shield[1].up;
}

// What his sleeve looks like, as near as the fight's colours know it: a dark suit's black, Spider-Man's own red, else the rim's colour.
void mix_sleeve(float out[3]) {
    const fight_colours::Colours c = fight_colours::choose(true, g_fight_character, g_fight_suit_known, g_fight_suit_web, 1, 6);
    const unsigned rgb = c.arrow_line == 0x08080a ? 0x1c1c22u : c == fight_colours::kClassic ? 0xa8141eu : c.arrow;
    for (int k = 0; k < 3; k++) out[k] = static_cast<float>((rgb >> (16 - 8 * k)) & 255u) / 255.0f;
}

void mix_body_draw(const WorldFromRoom& w, bool play, double now) {
    using namespace powers;
    MixBody& m = g_mix_body;
    if (!play || !w.valid || !g_settings.powers || !mix_body_shown(now)) return;
    if (m.mesh[0] < 0) {
        PropMesh made[5] = {mix_model::air(), mix_model::disc(), mix_model::limb(), mix_model::fist(), mix_model::disc(true)};
        for (int i = 0; i < 5; i++) m.mesh[i] = g_props.view.add(std::move(made[i]));
    }
    bool any = false;
    // ---- three rings of air go out before him, each wider
    if (const float age = static_cast<float>(now - m.clap_at); age >= 0 && age < kClapRing) {
        const float per = std::max(1.0f, g_settings.world_scale);
        for (int i = 0; i < 3; i++) {
            const float t = std::clamp((age - 0.05f * static_cast<float>(i)) / static_cast<float>(kClapRing - 0.10), 0.0f, 1.0f), out = 1 - (1 - t) * (1 - t), far = 0.25f + (kClapRound - 0.25f) * out;
            if (t <= 0 || t >= 1) continue;
            float at[3], on[3];
            for (int k = 0; k < 3; k++) at[k] = m.clap_from[k] + m.clap_way[k] * far * per, on[k] = at[k] + m.clap_way[k] * per;
            const Vec3 mid = room_of(w, at);
            const float white[3] = {0.82f, 0.90f, 1.0f};
            any = mix_give(m.mesh[0], mid, room_of(w, on) - mid, 0.4f * static_cast<float>(i), 0.5f + 1.1f * far, white, 0.55f * (1 - t) * (1 - 0.2f * static_cast<float>(i)), true, 120 + i) || any;
        }
    }
    // ---- the stretched arms: from his wrist to a fist at him, out and back
    float skin[3];
    mix_sleeve(skin);
    for (int h = 0; h < 2; h++) {
        const double age = now - m.arm[h].at;
        if (age < 0 || age > kStretchOut + kStretchStays + kStretchBack || !g_frame_hand[h].valid) continue;
        const float out = static_cast<float>(age < kStretchOut ? age / kStretchOut : std::clamp(1 - (age - kStretchOut - kStretchStays) / kStretchBack, 0.0, 1.0));
        const Vec3 from = g_first_person ? g_frame_hand[h].grip.position : room_of(w, g_powers.palm_w[h]), to = room_of(w, m.arm[h].to), way = (to - from) * out;
        const float l = quest::length(way);
        if (!(l > 0.05f) || l > 12) continue;
        any = mix_give_along(m.mesh[2], from, way, 1.0f, skin, 1, false, 124 + h) || any;
        any = mix_give(m.mesh[3], from + way, way, 0, 1, skin, 1, false, 124 + h) || any;
    }
    // ---- the shield on his forearm, sparks where it was struck
    const float plain[3] = {1, 1, 1}, spark[3] = {1.0f, 0.88f, 0.60f};
    for (int h = 0; h < 2; h++) {
        if (!m.shield[h].up || !g_frame_hand[h].valid) continue;
        const Vec3 aim = quest::rotate(m.forearm[h], Vec3{0, 0, -1});
        Vec3 head = quest::rotate(m.head, Vec3{0, 0, -1}), face = head - aim * glide::dot3(head, aim);
        face = unit(face, Vec3{0, 0, -1});
        // its straps lie over the forearm, its middle hangs under it: the rim stays under his eyes
        Vec3 along = aim, high = glide::cross3(face, along);
        if (high.y < 0) along = aim * -1.0f, high = high * -1.0f;
        const Vec3 x0 = unit(glide::cross3(std::fabs(face.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, face), Vec3{1, 0, 0}), y0 = glide::cross3(face, x0);  // (as mix_give has them)
        const float roll = std::atan2(glide::dot3(along, y0), glide::dot3(along, x0));
        const Vec3 at = (g_first_person ? g_frame_hand[h].grip.position : room_of(w, g_powers.palm_w[h])) - aim * 0.13f + face * 0.02f - high * mix_model::kDiscHigh;
        any = mix_give(m.mesh[star_shield() ? 4 : 1], at, face, roll, 1, plain, m.spent ? 0.35f : 1.0f, false, 126) || any;
        const float age = static_cast<float>(now - m.shield_hit);
        // (the light bursts from its other side, one group with it: he sees it come round the rim)
        if (age < 0.25f) any = mix_give(m.mesh[0], at + face * (0.08f + 0.3f * age), face, 40 * age, 0.60f + 3.0f * age, spark, 0.55f * (1 - age / 0.25f), true, 126) || any;
    }
    m.drawn += any ? 1 : 0;
}
