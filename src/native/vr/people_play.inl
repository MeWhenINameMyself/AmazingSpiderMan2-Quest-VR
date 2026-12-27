// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 65, 73; options people_yank, people_pick, blood): people on his web and in his hand, inside tasm2vr.cpp.
// people_play.h says what his hands mean, people_hold.h does it to them, enemy_hurt.h makes it count. people_frame runs before the
// phone, the mask and the walls look at a grip and before the motion looks at a trigger (g_hand_full[h] keeps all of them off that hand);
// people_told right after the game's step (haptics, sounds, the splash), people_draw with the webs.
struct PeopleGlue {
    people_play::Play play;
    people_play::In in;
    blood::Splashes splash;
    ArmSpace space, view;            // his hands in the world; what is seen (the same in first person)
    people_play::Strand strand[2];
    WebLook look[2];
    std::uint32_t look_of[2] = {0, 0};
    bool had[2] = {false, false}, tap_held[2] = {false, false}, busy = false, was_on = false;
    Vec3 hand_was[2];
    float yaw_was[2] = {0, 0};
    bool known[2] = {false, false};

    double bled_at = -10, drip_at = -10, log_at = -10, hint_for = 0;
    // rule 88: gathered in the frame, told every 10 s
    std::string set_was;
    double set_at = -10;
    long frames = 0, asked = 0, begun = 0, feels = 0, drops = 0, lines = 0;
    float us = 0, us_sum = 0, us_most = 0, felt = 0, swung = 0;
    decltype(std::chrono::steady_clock::now()) t0;
    Vec3 player_v;                   // m/s, the world: the splash goes along with him
    float player_was[3] = {};
    bool player_known = false;
} g_people;

// Third person: the camera's own axes, his hands beside the hero's shoulders instead of the camera's.
bool people_spaces(const quest::FrameInfo& fi, const glx::Camera& cam, ArmSpace& hands, ArmSpace& view) {
    if (g_first_person) {
        hands = view = g_arm_space;
        return g_arm_space.valid && g_arm_space.player_ok;
    }
    float at[3];
    if (!cam.valid || !g_projy_known || !g_up_known || !player_position(at)) return false;
    const Mat4 base = leveling(cam, false) * cam.view;
    const float axis[3] = {-cam.forward * g_proj_y, g_proj_y, -cam.forward};  // (warp_view's: the view's axes against tracking's)
    ArmSpace a;
    for (int i = 0; i < 3; i++) {
        a.m.r[i] = base.at(0, i) * axis[0];
        a.m.u[i] = base.at(1, i) * axis[1];
        a.m.f[i] = -base.at(2, i) * axis[2];
    }
    a.scale = g_settings.world_scale;
    a.anchor_pos = g_anchor_pos, a.anchor_yaw = g_anchor_yaw;
    std::copy(at, at + 3, a.player);
    a.player_ok = a.valid = a.scale > 1e-3f;
    camera_position(cam, a.eye);
    view = a;
    std::copy(at, at + 3, a.eye);
    a.eye[g_up_axis] += g_up_sign * 1.62f * a.scale;
    a.centre = relative_to_anchor(fi.head).position;
    hands = a;
    return a.valid;
}

// The same map as overlay_world's, of any of the two spaces.
WorldFromRoom room_in_world(const ArmSpace& a) {
    WorldFromRoom w;
    float o[3], x[3][3];
    if (!arm_world(a, Vec3{0, 0, 0}, o)) return w;
    for (int j = 0; j < 3; j++) {
        if (!arm_world_way(a, Vec3{j == 0 ? 1.0f : 0.0f, j == 1 ? 1.0f : 0.0f, j == 2 ? 1.0f : 0.0f}, x[j])) return w;
    }
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) w.lin[3 * i + j] = a.scale * x[j][i];
        w.t[i] = o[i];
    }
    w.scale = a.scale;
    w.valid = true;
    return w;
}

// The room in the world BEFORE the game's step, for what he asks of it by a look or an aim: the last step's map (third person: the
// camera's). overlay_world() is this step's own, known only once the game has drawn it: asked before the step it is never there.
WorldFromRoom room_before_step(const quest::FrameInfo& fi, const glx::Camera& cam) {
    ArmSpace hands, view;
    if (g_first_person && g_frames - g_arm_space.frame > 3) return WorldFromRoom{};
    return people_spaces(fi, cam, hands, view) ? room_in_world(view) : WorldFromRoom{};
}

// What the hands feel and hear of it, and the splash.
void people_carry_out(JNIEnv* env, const people_play::Out& out, double now) {
    PeopleGlue& p = g_people;
    for (int k = 0; k < out.feels; k++) {
        clip(out.feel[k].hand, now, out.feel[k].amp, out.feel[k].hold, out.feel[k].fade, kFeelCombat);
        p.feels++, p.felt = std::max(p.felt, out.feel[k].amp);
    }
    for (int k = 0; k < out.sounds; k++) {
        bool ok = false;
        const char* name = "";
        switch (out.sound[k]) {
            case people_play::kShot: ok = game_sound(name = web_sound::kShot); break;
            case people_play::kTight: ok = game_sound(name = web_sound::kTension); break;
            case people_play::kPulled: continue;  // 1.0.4: felt, not heard: that web was heard at the trigger (web_sound.h shot_copy)
            case people_play::kGrabbed: ok = port_sound(env, name = "grab", 0.8f); break;
            case people_play::kChomp: ok = port_sound(env, name = "chomp", 1.0f); break;
            case people_play::kGulp: ok = port_sound(env, name = "gulp", 0.9f); break;
            case people_play::kThud: name = "body_thud", ok = out.placed[k] ? port_sound_at(env, name, 0.8f, out.sound_at[k], 5.0f) : port_sound(env, name, 0.8f); break;
            default: continue;
        }
        p.asked++, p.begun += ok ? 1 : 0;
        if (!ok) TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 people: WRONG: the sound \"%s\" was asked and not begun", name);
    }
    if (g_settings.blood) {
        const float k = 1.0f / p.in.per_metre;
        for (int i = 0; i < out.splashes; i++) {
            const people_play::Splash& s = out.splash[i];
            p.splash.add(Vec3{s.at[0], s.at[1], s.at[2]} * k, Vec3{s.way[0], s.way[1], s.way[2]}, s.hard, p.player_v, now);
            p.bled_at = now;
        }
    }
}

// What is set and what really runs, once and whenever it changes (rule 88).
void people_set(const chars::Character* who, bool yanks, bool eats, bool picks) {
    char t[640];
    const auto on = [](bool b) { return b ? "On" : "Off"; };
    const auto yes = [](bool b) { return b ? "yes" : "NO"; };
    std::snprintf(t, sizeof t, "set: web and throw people %s, pick people up %s, blood %s, gestures %s, pull strength %.2f; he is %s: may hold people %s, may bite %s; %s person; runs: the web %s, the hand %s, the "
                  "bite %s; the game's calls for holding %s, for damage %s; %d of the game's shader builds can lose a bitten piece (4 or more wanted)", on(g_settings.people_yank), on(g_settings.people_pick), on(g_settings.blood),
                  on(g_settings.gestures), g_settings.zip_now(), who != nullptr ? who->name.c_str() : "nobody known", who != nullptr && who->can("throw") ? "yes" : "no",
                  who != nullptr && who->can("eat") ? "yes" : "no", g_first_person ? "first" : "third", yes(yanks && g_settings.gestures && people_hold::works()), yes(picks && people_hold::works()),
                  yes(eats && people_hold::works()), yes(people_hold::works()), yes(enemy_hurt::works()), glx::bite_programs());
    if (g_people.set_was == t) return;
    g_people.set_was = t;
    TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 people: %s", t);
}

// The motion's word of this frame, for the next one: a trigger held on past a tap; what else the hands are asked for (circles, an arrow, a card).
void people_heard(const MotionEvents& mev, bool busy) {
    for (int h = 0; h < 2; h++) g_people.tap_held[h] = (g_people.tap_held[h] || mev.tap_held[h]) && mev.web_long[h] == 0;  // (review98: a long web is the swing's, whoever stands under it)
    g_people.busy = busy;
}

// 1.0.1 (item 91): the street's people see who he is and what he does (vr/react.h)
void people_react(const chars::Character* who, bool on, double now) {
    static double s_next = 0, s_ate = -100, s_told = 0;
    static long s_eaten = 0;
    static int s_near = 0, s_ran = 0, s_stood = 0, s_back = 0, s_fresh = 0, s_was = 0;
    const long eaten = people_hold::eaten_ever();
    if (eaten != s_eaten) s_ate = eaten > s_eaten ? now : s_ate, s_eaten = eaten;
    if (!on || now < s_next) return;
    s_next = now + react::kLook;
    const react::Cause c = react::cause(who != nullptr ? who->fear : 0, g_glider_rides, people_hold::holds_civilian(), now - s_ate < 5.0, g_settings.people_react);
    const people_hold::React r = people_hold::react_look(c);
    if (r.fresh > 0) {
        static playlog::Cap s_cap{30};
        if (s_cap.take(now)) {
            LOGI("vr: 1.0.1 react: %s (dread %.2f within %.0f m): %d people near, %d begin to run or cower (the nearest at %.1f m), %d stand, %d have their back turned; %ld lines left out", c.what,
                 static_cast<double>(c.dread), static_cast<double>(c.reach), r.near, r.fresh, static_cast<double>(r.nearest), r.stands, r.unseen, s_cap.gone());
        }
    }
    s_near = std::max(s_near, r.near), s_ran = std::max(s_ran, r.runs), s_stood = std::max(s_stood, r.stands), s_back = std::max(s_back, r.unseen), s_fresh += r.fresh;
    if (now - s_told > 10) {
        if (c.any() || s_was != 0) {
            LOGI("vr: 1.0.1 react, these 10 s: %s, dread %.2f; at most %d near, %d running, %d standing, %d with their back turned; %d began (People react %d)", c.any() ? c.what : "nothing now",
                 static_cast<double>(c.dread), s_near, s_ran, s_stood, s_back, s_fresh, g_settings.people_react);
        }
        s_told = now, s_was = c.any() ? 1 : 0, s_near = s_ran = s_stood = s_back = s_fresh = 0;
    }
}

bool fight_wrap_offered(int h);  // (vr/fight_play.inl)
bool no_webs_takes(int h, float trigger, double now);  // (vr/no_webs_play.inl, item 103)
void people_frame(JNIEnv* env, const quest::FrameInfo& fi, const glx::Camera& cam, bool play_3d, bool menus, double now, float dt) {
    PeopleGlue& p = g_people;
    p.t0 = std::chrono::steady_clock::now();
    const chars::Character* who = chars::now();
    // 1.0.1 (item 89b) a power he was given himself (On in the mix) runs, whatever the option of people and webs says; and a bite needs a hold
    const auto has = [&](const char* word) { return who != nullptr && who->can(word); };
    const auto given = [&](const char* word) { return g_settings.powers && has(word) && g_settings.power_mix[powers::mix_index(word)] == 1; };
    const bool eats = has("eat") && (g_settings.people_pick || given("eat")), reels = g_settings.powers && has("reel"), yanks = (g_settings.people_yank || given("reel")) && !g_webless;
    const bool by_hand = has("throw") || (g_webless && g_settings.power_mix[powers::mix_index("throw")] != 0);  // (item 103: who has no webs takes them by hand)
    const bool picks = (by_hand && (g_settings.people_pick || given("throw"))) || (eats && (given("eat") || g_settings.power_mix[powers::mix_index("throw")] != 0));
    float health = 0;
    std::uint32_t owner = 0;
    const bool alive = !player_health(health, owner) || health > 0;
    const bool on = play_3d && !menus && !g_opts_shown && !engine_camera_play_held() && !(g_first_person && g_at_game_cam) && !p.busy && alive &&
                    g_up_known && g_up_axis == 2 && g_up_sign > 0;
    enemy_hurt::may(on);
    people_react(who, on, now);
    if (on && now >= p.set_at) p.set_at = now + 1.0, people_set(who, yanks, eats, picks);
    const bool hides = g_settings.powers && who != nullptr && who->can("camouflage");  // (whoever loses sight of him is found here: people_hold::fool)
    const bool any = yanks || hides || eats || picks || people_hold::holding() > 0 || p.had[0] || p.had[1];
    people_play::In& in = p.in;
    const people_play::In was = in;
    in = people_play::In{};
    in.now = now, in.dt = dt;
    in.may = on && any && people_spaces(fi, cam, p.space, p.view);
    in.per_metre = std::max(1.0f, g_settings.world_scale);
    in.fight = player_fighting();
    in.high = g_body_state == kMoveAir || g_body_state == kMoveSwinging || g_body_state == kMoveWall;
    in.yank_on = yanks && g_settings.gestures;
    in.hand_on = picks, in.eat_on = eats, in.reels = reels;
    in.strength = g_settings.zip_now();
    if (!any) {  // (nothing of it: the frame is as it was)
        if (p.was_on) {  // ... and nothing of the last one stays: no line in the air, no hum in a hand, nobody near for the claims
            people_hold::frame({});
            p.play.reset(), p.splash.clear();
            for (int h = 0; h < 2; h++) {
                p.strand[h] = people_play::Strand{}, p.known[h] = p.tap_held[h] = false;
                g_floor[h][5] = Floor{};
                g_people_near[h] = 1e9f, g_people_bite[h] = false;
            }
            p.player_known = false, p.hint_for = 0;
        }
        p.was_on = false;
        return;
    }
    p.was_on = true;
    static const bool s_shown = (people_hold::show_bites_by(&glx::set_bites), true);  // (once: item 73's pieces, to the drawing)
    (void)s_shown;
    const ArmSpace& a = p.space;
    if (in.may) {
        std::copy(a.player, a.player + 3, in.player);
        const Vec3 mouth = fi.head.position + quest::rotate(fi.head.orientation, Vec3{0, -0.065f, -0.09f});
        in.mouth_known = fi.views_valid && arm_world(a, mouth, in.mouth);
        p.player_v = Vec3{0, 0, 0};
        if (p.player_known && dt > 1e-3f) {
            const Vec3 go = Vec3{a.player[0] - p.player_was[0], a.player[1] - p.player_was[1], a.player[2] - p.player_was[2]} * (1.0f / in.per_metre / dt);
            if (quest::length(go) < 60) p.player_v = go;
        }
        std::copy(a.player, a.player + 3, p.player_was);
    } else {
        std::copy(was.player, was.player + 3, in.player);
    }
    p.player_known = in.may;
    const auto& c = fi.controls;
    for (int h = 0; h < 2; h++) {
        people_play::HandIn& i = in.hand[h];
        i.grip = h == 0 ? c.left_grip : c.right_grip;
        i.trigger = h == 0 ? c.left_trigger : c.right_trigger;
        i.valid = in.may && fi.hand_valid[h];
        if (!i.valid) {
            p.known[h] = false;
            for (int k = 0; k < 3; k++) i.palm[k] = was.hand[h].palm[k] + in.player[k] - was.player[k];  // (a hand not seen goes along with him)
            continue;
        }
        const Vec3 at = fi.hand_grip[h].position, line = quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1});
        const Vec3 go = p.known[h] && dt > 1e-3f ? (at - p.hand_was[h]) * (1.0f / dt) : Vec3{0, 0, 0};
        bool ok = arm_world(a, at, i.palm) && arm_world_way(a, line, i.aim);
        if (!(quest::length(go) > 0 && quest::length(go) < 25 && arm_world_way(a, go, i.v, false))) i.v[0] = i.v[1] = i.v[2] = 0;
        float along[3] = {1, 0, 0};
        const Vec3 knuckles = quest::rotate(fi.hand_grip[h].orientation, Vec3{1, 0, 0});
        ok = arm_world_way(a, knuckles, along) && ok;
        const float yaw = std::atan2(along[1], along[0]);
        i.turn = p.known[h] && dt > 1e-3f ? std::clamp(quest::wrap_angle(yaw - p.yaw_was[h]) / dt, -9.0f, 9.0f) : 0.0f;
        p.hand_was[h] = at, p.yaw_was[h] = yaw, p.known[h] = true;
        i.valid = ok;
        i.behind_hip = behind_hip(fi, h) && !in.fight;
        i.to_wall = g_climb[h].palm_off >= 0 ? g_climb[h].palm_off : 1e9f;
        i.free = !(g_phone_held && h == g_phone_hand) && !g_phone_linger && !climb_held(h) && !g_phys[h].rope.live() && !g_take[h].on && !g_take[h].near_it &&
                 !g_mask.hand_busy(h) && (!g_hand_full[h] || p.had[h]);
        const claims::Move pull = claims::winner(claims::kTrigger, g_claims.want[h]), grab = claims::winner(claims::kGrip, g_claims.want[h]);  // (a frame ago)
        i.webs = in.fight ? pull == claims::kTrigTap : pull == claims::kTrigSwing;
        i.grips = grab == claims::kGripFist || grab == claims::kGripPickUp || grab == claims::kGripWall || grab == claims::kGripMask;
        if (!(i.trigger > claims::kTrigEasy)) p.tap_held[h] = false;
        i.takes = no_webs_takes(h, i.trigger, now);
        i.tap_held = p.tap_held[h] && !(in.fight && fight_wrap_offered(h));  // (item 99, claims.h kHeldWrap over kHeldPerson: a dazed one near: the held web is his wrap)
    }
    const people_play::Out out = p.play.step(in);
    for (int h = 0; h < 2; h++) {
        if (out.full[h]) g_hand_full[h] = true;
        else if (p.had[h]) g_hand_full[h] = false;
        p.had[h] = out.full[h];
        g_people_near[h] = p.play.near_him[h];
        g_people_bite[h] = out.bit && out.full[h] && people_hold::view(h).how == people_hold::kHand;
    }
    people_carry_out(env, out, now);
    p.us = static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now() - p.t0).count() * 1e6);
}

// The 10 s of it, if there was any (rule 88).
void people_ten(double now) {
    PeopleGlue& p = g_people;
    if (now - p.log_at < 10.0) return;
    p.log_at = now;
    const people_hold::Stats s = people_hold::take_stats();
    const enemy_hurt::Stats e = enemy_hurt::take_stats();
    const int marked = glx::take_bitten_draws();
    long no = 0, hurt_no = 0;
    char why[260] = "", hurt_why[260] = "";
    const auto add = [](char (&t)[260], const char* name, long n) {
        const std::size_t l = std::strlen(t);
        std::snprintf(t + l, sizeof t - l, "%s%s %ld", l == 0 ? "" : ", ", name, n);
    };
    for (int k = 1; k < people_hold::kNos; k++) if (s.no[k] > 0) no += s.no[k], add(why, people_hold::kNoNames[k], s.no[k]);
    for (int k = 1; k < enemy_hurt::kNos; k++) if (e.no[k] > 0) hurt_no += e.no[k], add(hurt_why, enemy_hurt::kNoNames[k], e.no[k]);
    if (s.taken + s.yanks + s.thrown + s.back + s.lost + s.bitten + s.steps + no + p.play.near_misses > 0) {
        LOGI("vr: 1.0.1 people, these 10 s: taken %ld (%ld by the hand), pulled %ld, thrown %ld, walls and ground %ld, people hit %ld, given back %ld, gone %ld, kept from the mission %ld, bites %ld, eaten %ld, "
             "%d ours now; not taken %ld (%s); near misses %ld; wrong things %ld; reeled in by his power %ld", s.taken, s.by_hand, s.yanks, s.thrown, s.bumps, s.bowled, s.back, s.lost, s.kept, s.bitten, s.eaten, people_hold::holding(), no, why,
             p.play.near_misses, s.odd, p.play.reeled);
        LOGI("vr: 1.0.1 people, these 10 s, the feel: in the hand he is drawn off the palm mean %.1f cm, worst %.1f cm (%ld steps); jumps over 25 cm %ld, worst %.0f cm; sounds asked %ld, begun %ld; haptics %ld, "
             "strongest %.2f; web drawn in %ld frames, blood drops %ld; CPU a frame mean %.0f us, worst %.0f us, of it the game's step mean %.0f, worst %.0f us, %.1f calls into the game a step",
             100 * s.gap_sum / static_cast<float>(std::max(1L, s.gaps)), 100 * s.gap_most, s.gaps, s.jumps, 100 * s.jump_most, p.asked, p.begun, p.feels, p.felt, p.lines, p.drops,
             p.us_sum / static_cast<float>(std::max(1L, p.frames)), p.us_most, s.us_sum / static_cast<float>(std::max(1L, s.steps)), s.us_most, static_cast<float>(s.calls) / static_cast<float>(std::max(1L, s.steps)));
    }
    if (e.blows + hurt_no + e.odd > 0) {
        LOGI("vr: 1.0.1 hurt, these 10 s: %ld blows by the new moves, %.0f life taken, %ld beaten (%ld by the byte alone), refused %ld (%s), the dearest %.0f us; wrong things %ld", e.blows, e.took, e.ended, e.by_byte,
             hurt_no, hurt_why, e.us_most, e.odd);
    }
    if (marked > 0 || s.bitten > 0) LOGI("vr: 1.0.1 people: %d draws of bitten bodies with the piece gone in these 10 s%s", marked, marked == 0 ? " (WRONG: NONE FOUND: whole in the picture)" : "");
    p.play.refused = p.play.near_misses = p.play.reeled = 0;
    p.frames = p.asked = p.begun = p.feels = p.drops = p.lines = 0;
    p.us_sum = p.us_most = p.felt = 0;
}

// Right after the game's step.
void people_told(JNIEnv* env, double now, float dt) {
    PeopleGlue& p = g_people;
    people_ten(now);
    if (!p.was_on) return;
    const auto t = std::chrono::steady_clock::now();
    p.in.now = now;
    const people_play::Out out = p.play.after(p.in);
    people_carry_out(env, out, now);
    for (int h = 0; h < 2; h++) {
        g_floor[h][5] = Floor{out.hum[h], kFeelCombat};
        p.strand[h] = out.strand[h];
        const people_hold::View v = people_hold::view(h);
        if (g_settings.blood && v.how == people_hold::kHand && v.bites > 0 && now - p.bled_at < 4.0 && now - p.drip_at > 0.12) {
            p.drip_at = now;
            p.splash.drip(Vec3{v.chest[0], v.chest[1], v.chest[2]} * (1.0f / p.in.per_metre), Vec3{0, 0, 0}, now);
        }
    }
    p.splash.step(dt, now);
    const bool idle = !p.in.fight && p.in.may;
    p.hint_for = idle ? p.hint_for + dt : 0;
    if (p.hint_for > 20.0 && p.in.yank_on && g_first_person) {
        g_menu.hint("hint_people_yank_101", "Point an open hand at somebody and pull its trigger: your web is on them. Pull that hand back and they come "
                    "flying, swing them round on the line, let go and they are thrown. In a fight, hold the trigger on, then pull.", now);
    }
    if (p.hint_for > 40.0 && p.in.hand_on) {
        if (p.in.eat_on) {
            g_menu.hint("hint_people_hand_101", "Put a hand on somebody and close its grip slowly: you have them. Open it and they are thrown. Bring them to your mouth and you take a bite (Venom's power).", now);
        } else {
            g_menu.hint("hint_people_take_101", "Put a hand on somebody and close its grip slowly: you have them. Swing your arm and open the hand, and they are thrown.", now);
        }
    }
    p.us += static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() * 1e6);
    p.frames++, p.us_sum += p.us, p.us_most = std::max(p.us_most, p.us);
}

// The lines from his wrists and the drops, for both eyes.
void people_draw(OverlayFrame& ov, const quest::FrameInfo& fi, const glx::Camera& cam, bool drawn, double now) {
    PeopleGlue& p = g_people;
    ov.blood_count = 0;
    if (!drawn || !(p.strand[0].on || p.strand[1].on || p.splash.count() > 0)) return;
    ArmSpace hands, view;
    if (!people_spaces(fi, cam, hands, view)) return;
    const WorldFromRoom w = room_in_world(view);
    if (!w.valid) return;
    for (int h = 0; h < 2; h++) {
        const people_play::Strand& s = p.strand[h];
        if (!s.on || !g_frame_hands_valid || !g_frame_hand[h].valid) continue;
        const HandInput& hi = g_frame_hand[h];
        Vec3 wrist, fingers, back;
        glove_frame(hi.grip, h == 0, wrist, fingers, back);
        Vec3 from = hi.curl[4] > 0.6f ? hi.grip.position : web_shooter(wrist, fingers, back);
        if (!g_first_person) {  // (from beside the hero's shoulder, where that hand is for the game)
            float at[3];
            if (!arm_world(hands, from, at)) continue;
            from = room_of(w, at);
        }
        if (p.look_of[h] != s.seed) p.look_of[h] = s.seed, p.look[h] = web_look(s.seed, 0, 0, 0, p.look[h].set);
        WebStrand o;
        o.on = true;
        o.from = from;
        o.to = room_of(w, s.to);
        const float len = quest::length(o.to - o.from), side = h == 0 ? -1.0f : 1.0f;
        if (!std::isfinite(len) || len < 0.05f) continue;
        o.alpha = s.alpha;
        o.slack = s.slack * std::min(1.0f, 0.12f * len);
        if (s.flown < 1) {
            o.to = o.from + (o.to - o.from) * s.flown;
            web_fly(o, p.look[h], s.flown, len * s.flown, static_cast<float>(now - s.since), side);
        } else {
            web_catch(o, p.look[h], static_cast<float>(now - s.since - len / people_play::kFly), len, side, true);
        }
        ov.web[h] = o;
        p.lines++;
    }
    const float k = p.in.per_metre;
    p.splash.each(now, [&](const Vec3& at, const Vec3& v, const blood::Drop& d, float solid) {
        if (ov.blood_count >= kBloodMarksMax) return;
        const float a[3] = {at.x * k, at.y * k, at.z * k}, b[3] = {(at.x + v.x * 0.01f) * k, (at.y + v.y * 0.01f) * k, (at.z + v.z * 0.01f) * k};
        CombatMark& m = ov.blood[ov.blood_count++];
        p.drops++;
        m.kind = d.kind;
        m.at = room_of(w, a);
        m.way = room_of(w, b) - m.at;
        m.size = d.size, m.alpha = solid, m.pulse = d.seed;
        m.rgb = blood::kRim, m.line = blood::kInside;
    });
}
