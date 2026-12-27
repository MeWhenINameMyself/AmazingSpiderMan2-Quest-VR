// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 78; options pistol, pistol_help): the officers' pistol in the frame, inside tasm2vr.cpp after people_play.inl.
// pistol.h says what it does, pistol_model.h how it looks, enemy_hurt.h makes a shot one of the game's own hits. pistol_frame runs with
// people_frame, before the phone, the mask and the walls look at a grip and before the motion looks at a trigger (g_hand_full[h] keeps all
// of them off the hand that has it); pistol_draw gives it to the overlay. Every shot, draw, miss of the holster: a line (rule 88).
struct PistolGlue {
    pistol::Pistol p;
    pistol::In in;
    bool had[2] = {false, false}, shut[2] = {true, true};
    // where it hangs, as last drawn (the room), and whose thigh that is
    Pose home;   // where it hangs as it is drawn, in the room the picture is seen from
    Pose reach;  // where his hand finds it: the same in first person; in third person beside his own body, not at the figure 4 m ahead of him
    bool home_known = false, on_leg = false;
    double home_at = -10;
    // the last shot's line and where it went in, the game's world
    float from[3] = {}, to[3] = {}, back[3] = {0, 0, 1};
    bool met = false, person = false;
    // drawn a frame ago
    Pose was, holster_was;
    bool was_ok = false, holster_was_ok = false;
    double was_at = -10;
    int mesh[8] = {-1, -1, -1, -1, -1, -1, -1, -1};  // the frame, trigger, slide, right and left holster, flash, line, sparks
    struct Fitted { float thigh[8]; int mesh[2]; };  // the straps, right and left, of each thigh met so far
    std::vector<Fitted> straps;
    Pose leg, leg_was;    // the thigh's own frame there, and how big he is in the room (his bone's length against its rest)
    float size = 1;
    // rule 88
    std::string set_was;
    double log_at = -10, since = 0, near_told = -10, drawn_at = -10;
    long draws = 0, homes = 0, shots = 0, hit_enemy = 0, hit_civ = 0, hit_wall = 0, hit_none = 0, helped = 0, clicks = 0, loads = 0, near_misses = 0, no_ray = 0;
} g_pistol;

const char* pistol_side(int h) { return h == 0 ? "left" : "right"; }
// Heard from a place of the room (item 97): the hand that holds it, his thigh.
void pistol_sound(JNIEnv* env, const ArmSpace& a, const char* name, float gain, const Vec3& room) {
    float at[3];
    if (!arm_world(a, room, at) || !port_sound_at(env, name, gain, at)) port_sound(env, name, gain);
}

// The hand's place as pistol.h wants it, and the shot into the world.
void pistol_shoot(JNIEnv* env, const ArmSpace& a, double now) {
    PistolGlue& g = g_pistol;
    const pistol::Shot& s = g.p.shot;
    const int h = g.p.hand;
    const float per = std::max(1.0f, g_settings.world_scale);
    clip(h, now, 1.0f, 0.045f, 0.10f, kFeelCombat);
    if (s.kick < 1) clip(1 - h, now, 0.55f, 0.03f, 0.07f, kFeelCombat);
    pistol_sound(env, a, "pistol_shot", 1.0f, s.from);
    g.shots++;
    float way[3];
    if (!arm_world(a, s.from, g.from) || !arm_world_way(a, s.way, way)) {
        g.no_ray++;
        return;
    }
    for (int i = 0; i < 3; i++) g.to[i] = g.from[i] + way[i] * pistol::kReach * per, g.back[i] = -way[i];
    float at[3] = {};
    const int wall = swing_drive_world_ray(g.from, g.to, at);
    const auto metres = [&](const float* q) { return Vec3{q[0], q[1], q[2]} * (1.0f / per); };
    const Vec3 o = metres(g.from), d{way[0], way[1], way[2]};
    const float far = wall == 1 ? quest::length(metres(at) - o) : pistol::kReach;
    people_hold::Stands who[24];
    const int n = people_hold::standing(g.from, way, far + 1.0f, who, 24);
    pistol::Target t[24];
    for (int i = 0; i < n; i++) {
        t[i].id = who[i].id, t[i].civilian = who[i].civilian;
        t[i].foot = metres(who[i].feet), t[i].head = t[i].foot;
        (&t[i].head.x)[g_up_axis] += g_up_sign * (who[i].low ? 0.5f : 1.82f);
        if (who[i].low) t[i].radius = 0.40f;
    }
    const pistol::Hit k = pistol::hit(o, d, t, n, g_settings.pistol_help ? pistol::kConeMost : 0.0f, far);
    g.met = k.target >= 0 || wall == 1, g.person = k.target >= 0;
    if (k.target < 0) people_hold::frighten(g.from, wall == 1 ? at : nullptr, "a pistol shot");  // 1.0.1 (item 82)
    if (k.target >= 0) {
        g.to[0] = k.point.x * per, g.to[1] = k.point.y * per, g.to[2] = k.point.z * per;
        g.helped += k.helped ? 1 : 0;
        people_hold::frighten(g.from, g.to, "a pistol shot");
    } else if (wall == 1) {
        std::copy(at, at + 3, g.to);
    }
    long no = 0;
    const char* what = wall < 0 ? "nothing (the world could not be asked)" : wall == 1 ? "a wall" : "nothing";
    if (k.target >= 0 && !t[k.target].civilian) {
        no = enemy_hurt::hurt(t[k.target].id, enemy_hurt::kShot, pistol::worth(k.up));
        g.hit_enemy++, what = "an enemy";
    } else if (k.target >= 0) {
        g.hit_civ++, what = "a passer-by (nothing is done to them)";
    } else {
        (wall == 1 ? g.hit_wall : g.hit_none)++;
    }
    static playlog::Cap s_cap{40};
    if (s_cap.take(now)) {
        LOGI("vr: 1.0.1 pistol: shot %ld, the %s hand%s: %s%s, %.1f m off, height %.2f of him, %.1f punches (blow %ld); %d people near the line, the wall at %.1f m; %d left; %ld shots not told before",
             g.p.fired_n, pistol_side(h), s.kick < 1 ? ", both on it" : "", what, k.helped ? " (by the aim's help)" : "", static_cast<double>(k.target >= 0 ? k.at : far), static_cast<double>(k.up),
             k.target >= 0 ? static_cast<double>(pistol::worth(k.up)) : 0.0, no, n, static_cast<double>(far), g.p.shots, s_cap.gone());
    }
}

void pistol_frame(JNIEnv* env, const quest::FrameInfo& fi, const glx::Camera& cam, bool play_3d, bool menus, double now, float dt) {
    PistolGlue& g = g_pistol;
    const chars::Character* who = chars::now();
    pistol::In& in = g.in;
    in.now = now, in.dt = dt;
    in.carries = g_settings.pistol && who != nullptr && who->weapon == "pistol";
    for (bool& b : g_pistol_near) b = false;
    if (!in.carries && g.p.where == pistol::kNone) return;
    float health = 0;
    std::uint32_t owner = 0;
    const bool alive = !player_health(health, owner) || health > 0;
    ArmSpace hands, view;
    const bool space = play_3d && !menus && people_spaces(fi, cam, hands, view);
    in.may = space && !g_opts_shown && !engine_camera_play_held() && !(g_first_person && g_at_game_cam) && alive && g_up_known;
    in.holster = g.reach, in.holster_known = g.home_known && now - g.home_at < 0.5;
    const float side = g_settings.left_handed ? -1.0f : 1.0f;
    const bool fight = player_fighting();
    const bool there = g.p.where == pistol::kHolstered || g.p.where == pistol::kGoingHome;
    for (int h = 0; h < 2; h++) {
        pistol::HandIn& i = in.hand[h];
        const auto& c = fi.controls;
        i.squeeze = h == 0 ? c.left_grip : c.right_grip, i.trigger = h == 0 ? c.left_trigger : c.right_trigger;
        i.valid = fi.hand_valid[h], i.draws = i.busy = false;
        i.grip = fi.hand_grip[h], i.aim = fi.hand_aim[h];
        const bool shut = i.squeeze > (g.shut[h] ? claims::kGripOpen : claims::kGripShut), closes = shut && !g.shut[h];
        g.shut[h] = shut;
        if (!in.may || !there || !i.valid || g_hand_full[h]) continue;
        const claims::HandNow& k = g_claims_body.hand[h];
        const bool hip = behind_hip(fi, h) && !fight;
        const float off = in.holster_known ? quest::length(i.grip.position - g.reach.position) : 9.0f;
        const bool place = claims::HolsterGrip::in(k.at, side) || off < 0.14f;
        g_pistol_near[h] = place && !hip && k.valid && k.free;  // (claims_play.inl: the thigh's grip is the pistol's, over the fist)
        if (!closes) continue;
        const bool mine = claims::winner(claims::kGrip, g_claims.want[h]) == claims::kGripHolster;  // (a frame ago)
        if (g_pistol_near[h] && mine && k.trigger <= claims::kTrigEasy && k.speed <= claims::HolsterGrip::kSlow) {
            i.draws = true;
        } else if ((place || off < 0.30f) && now - g.near_told > 1.0) {  // (a grip that was meant for it, perhaps)
            g.near_told = now, g.near_misses++;
            LOGI("vr: 1.0.1 pistol: a grip near it did not draw it (%s hand): %.0f cm from it, %.2f aside %.2f under %.2f ahead of his neck, %.1f m/s, trigger %.2f: %s", pistol_side(h),
                 static_cast<double>(off) * 100.0, static_cast<double>(k.at.side), static_cast<double>(k.at.up), static_cast<double>(k.at.ahead), static_cast<double>(k.speed),
                 static_cast<double>(k.trigger), hip ? "behind the hip: the phone's place" : !place ? "beside it" : !k.free ? "the hand has something" : k.speed > claims::HolsterGrip::kSlow ? "too fast: a fist"
                 : k.trigger > claims::kTrigEasy ? "the trigger was pulled" : "another move's grip");
        }
    }
    const pistol::Out o = g.p.step(in);
    for (int h = 0; h < 2; h++) {
        const bool has = g.p.held_by(h);
        if (has) g_hand_full[h] = true;
        else if (g.had[h]) g_hand_full[h] = false;
        g.had[h] = has;
        g_pistol_in[h] = has;
    }
    if (o.drawn) {
        g.draws++, g.drawn_at = now;
        clip(o.hand, now, 0.55f, 0.03f, 0.09f, kFeelTouch), pistol_sound(env, hands, "pistol_draw", 0.7f, in.hand[o.hand].grip.position);
        LOGI("vr: 1.0.1 pistol: drawn with the %s hand, %.0f cm from where it hangs (%s); %d in it", pistol_side(o.hand),
             in.holster_known ? static_cast<double>(quest::length(in.hand[o.hand].grip.position - g.reach.position)) * 100.0 : -1.0, !g_first_person ? "third person: beside his own body" : g.on_leg ? "on his thigh as drawn" : "beside him", g.p.shots);
        g_menu.hint("hint_pistol_101", "The trigger fires it, where the hand points. Empty: flick your wrist, or wait. Let go of the grip and it goes back to your thigh.", now);
    }
    if (o.holstered || o.let_go) {
        LOGI("vr: 1.0.1 pistol: %s after %.1f s: %s", o.holstered ? "holstered" : "let go, on its way home", now - g.drawn_at,
             !in.may ? "a menu, a scene or no body to hold it" : !in.hand[o.hand].valid ? "the hand is out of sight" : "the grip opened");
        if (o.holstered) g.homes++, clip(o.hand, now, 0.40f, 0.03f, 0.06f, kFeelTouch), pistol_sound(env, hands, "pistol_home", 0.6f, in.hand[o.hand].grip.position);
    }
    if (o.home) g.homes++, g.home_known ? pistol_sound(env, hands, "pistol_home", 0.4f, g.reach.position) : static_cast<void>(port_sound(env, "pistol_home", 0.4f));
    if (o.fired) pistol_shoot(env, hands, now);
    if (o.click) g.clicks++, clip(o.hand, now, 0.30f, 0.0f, 0.03f, kFeelTouch), pistol_sound(env, hands, "pistol_click", 0.6f, in.hand[o.hand].grip.position);
    if (o.loading && o.hand >= 0) clip(o.hand, now, 0.35f, 0.05f, 0.10f, kFeelTouch), pistol_sound(env, hands, "pistol_load", 0.7f, in.hand[o.hand].grip.position);
    if (o.loaded) {
        g.loads++;
        if (g.p.where == pistol::kHeld) clip(g.p.hand, now, 0.60f, 0.02f, 0.05f, kFeelTouch);
    }
    // the 10 s of it, if there was any
    if (now - g.log_at >= 10.0) {
        if (g.log_at > 0 && (g.draws + g.shots + g.homes + g.near_misses + g.clicks > 0 || g_props.frames > 0)) {
            LOGI("vr: 1.0.1 pistol, these 10 s: drawn %ld, home %ld, grips that missed it %ld; shots %ld (enemies %ld, by the help %ld, passers-by %ld, walls %ld, nothing %ld, no world to ask %ld), clicks %ld, "
                 "loads %ld; it %s, %s; things of the port's drawn in %ld frames (%ld eyes' pictures, %d groups at most, %.2f ms CPU a frame)%s",
                 g.draws, g.homes, g.near_misses, g.shots, g.hit_enemy, g.helped, g.hit_civ, g.hit_wall, g.hit_none, g.no_ray, g.clicks, g.loads,
                 g.p.where == pistol::kHeld ? "is in a hand" : g.p.where == pistol::kHolstered ? "is holstered" : "goes home", g.on_leg ? "his thigh known" : "HIS THIGH NOT KNOWN: beside him", g_props.frames,
                 g_props.seen, g_props.groups, g_props.cpu / static_cast<double>(std::max(1L, g_props.frames)), g_props.view.failed() ? "; ITS DRAWING FAILED (no pistol is seen)" : "");
        }
        g.log_at = now;
        g.draws = g.homes = g.near_misses = g.shots = g.hit_enemy = g.helped = g.hit_civ = g.hit_wall = g.hit_none = g.no_ray = g.clicks = g.loads = 0;
        g_props.frames = g_props.seen = 0, g_props.groups = 0, g_props.cpu = 0;
    }
    if (in.carries && in.may && g.p.where == pistol::kHolstered && g_first_person) {
        g.since += dt;
        if (g.since > 8.0) g_menu.hint("hint_pistol_draw_101", "Your pistol hangs on your thigh. Reach down to it, a little in front of the hip, and close the grip.", now);
    }
}

// The way three axes lie, as a turn.
Quat pistol_turn(const Vec3& x, const Vec3& y, const Vec3& z) {
    const float t = x.x + y.y + z.z;
    Quat q;
    if (t > 0) {
        const float s = std::sqrt(t + 1) * 2;
        q = Quat{(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
        q = Quat{s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
        q = Quat{(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        const float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
        q = Quat{(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s};
    }
    return q;
}

constexpr float kThighLong = 0.423f;  // m, hip to knee, on his skeleton at rest (all characters stand on it)
// Where it hangs in the room, from his thighs as they are drawn this frame. False: not known (kept beside his body instead).
bool pistol_home(const WorldFromRoom& w, const quest::FrameInfo& fi, float side, Pose& out, bool drawn = true) {
    float a[16][3], b[16][3], r[16];
    Vec3 hip[2], knee[2];
    bool ok = false;
    if (!drawn) {  // (beside his own body)
    } else if (g_first_person) {
        if (glx::skin::body_limbs(a, b, r, 16) > 7) {
            for (int s = 0; s < 2; s++) hip[s] = room_of(w, a[6 + s]), knee[s] = room_of(w, b[6 + s]);
            ok = true;
        }
    } else {
        static const char* const kNames[4] = {"Bip001_L_Thigh", "Bip001_R_Thigh", "Bip001_L_Calf", "Bip001_R_Calf"};
        float m[4][16];
        bool there[4] = {};
        if (player_joint_matrices(kNames, 4, m, there, nullptr) == 4 && there[0] && there[1] && there[2] && there[3]) {
            for (int s = 0; s < 2; s++) hip[s] = room_of(w, m[s] + 12), knee[s] = room_of(w, m[2 + s] + 12);
            ok = true;
        }
    }
    const int s = side > 0 ? 1 : 0;
    const Vec3 along = knee[s] - hip[s], across = hip[1] - hip[0];
    const float l = quest::length(along);
    ok = ok && std::isfinite(l + quest::length(across)) && l > 0.2f && l < 0.8f && quest::length(across) > 0.03f;
    Vec3 x, y, z, at;
    if (ok) {
        z = along * (-1.0f / l);  // (up the thigh: the barrel points down it)
        x = across - z * pistol::dot(across, z);
        ok = quest::length(x) > 0.02f;
        if (ok) x = x * (1.0f / quest::length(x));
        at = hip[s] + along * 0.46f;
    }
    if (!ok) {  // beside him, where a hand looks for it (claims.h HolsterGrip)
        const float yaw = g_chest_valid && g_first_person ? g_chest.yaw : quest::tracking_yaw(fi.head.orientation);
        const Vec3 f{-std::sin(yaw), 0, -std::cos(yaw)};
        x = Vec3{std::cos(yaw), 0, -std::sin(yaw)}, z = Vec3{0, 1, 0};
        at = quest::neck_of(fi.head) + x * (side * (claims::HolsterGrip::kSide - 0.09f)) + f * 0.14f + z * -0.66f;
    }
    // a little round the leg toward its front, where the hand finds it before the hip
    const float turn = side * pistol_model::kHolsterTurn;
    y = Vec3{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
    const Vec3 xt = x * std::cos(turn) + y * std::sin(turn);
    g_pistol.leg = Pose{at, pistol_turn(x, y, z)};
    g_pistol.size = ok ? l / kThighLong : 1.0f;
    y = y * std::cos(turn) - x * std::sin(turn);
    x = xt;
    out.orientation = pistol_turn(x, y, z);
    const chars::Character* const who = chars::now();
    const float reach = pistol_model::Legging(who != nullptr ? who->thigh : pistol_model::kNoThigh).reach() - pistol_model::kPlateIn;
    out.position = at + x * (side * (reach * g_pistol.size + pistol_model::kPlateIn)) - y * pistol_model::kLegY - z * pistol_model::kLegZ;
    g_pistol.on_leg = ok;
    return ok;
}
Pose pistol_reach(const quest::FrameInfo& fi, float side) {
    const PistolGlue& g = g_pistol;
    const Pose leg = g.leg;
    const float size = g.size;
    const bool on_leg = g.on_leg;
    Pose out;
    pistol_home(WorldFromRoom{}, fi, side, out, false);
    g_pistol.leg = leg, g_pistol.size = size, g_pistol.on_leg = on_leg;
    return out;
}

// Before props_draw_frame: the pistol, its holster, a shot's light. `w`: the world's place in the room this frame.
void pistol_draw(const quest::FrameInfo& fi, const glx::Camera& cam, const WorldFromRoom& w, bool play, double now) {
    PistolGlue& g = g_pistol;
    if (g.p.where == pistol::kNone || !play || !w.valid || (g_first_person && g_at_game_cam)) {
        g.was_ok = g.holster_was_ok = false;
        return;
    }
    if (g.mesh[0] < 0) {
        namespace m = pistol_model;
        PropMesh made[8] = {m::frame(), m::trigger(), m::slide(), m::holster(), m::mirrored(m::holster()), m::flash(), m::line(), m::sparks()};
        for (int i = 0; i < 8; i++) g.mesh[i] = g_props.view.add(std::move(made[i]));
    }
    const float side = g_settings.left_handed ? -1.0f : 1.0f;
    pistol_home(w, fi, side, g.home);
    g.reach = g_first_person ? g.home : pistol_reach(fi, side);
    g.home_known = true, g.home_at = now;
    pistol::In in = g.in;
    in.now = now, in.holster = g.home, in.holster_known = true;
    if (g.p.where == pistol::kHeld) {
        pistol::HandIn& i = in.hand[g.p.hand];
        if (g_first_person) {
            if (g_frame_hands_valid && g_frame_hand[g.p.hand].valid) i.grip.position = g_frame_hand[g.p.hand].grip.position;
        } else {  // (in the hero's own hand, the way his player points)
            ArmSpace hands, view;
            ArmJoints arm;
            float ax[3][3];
            bool ok = people_spaces(fi, cam, hands, view) && player_arm_joints(g.p.hand, arm);
            const Vec3 unit[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            Vec3 r[3];
            const Vec3 zero = ok ? room_of(w, arm.wrist) : Vec3{};
            for (int k = 0; k < 3 && ok; k++) {
                ok = arm_world_way(hands, quest::rotate(fi.hand_aim[g.p.hand].orientation, unit[k]), ax[k]);
                const float far[3] = {arm.wrist[0] + ax[k][0] * w.scale, arm.wrist[1] + ax[k][1] * w.scale, arm.wrist[2] + ax[k][2] * w.scale};
                r[k] = room_of(w, far) - zero;
            }
            if (ok) i.aim.orientation = pistol_turn(r[0], r[1], r[2]), i.grip.position = zero - r[2] * 0.075f;
            i.valid = i.valid && ok;
        }
    }
    const Pose at = g.p.drawn(in);
    const bool go_on = now - g.was_at < 0.1;
    const auto give = [&](int mesh, int group, const Pose& p, const Pose* then) {
        PropDraw d;
        d.mesh = g.mesh[mesh], d.group = group;
        prop_place(d, p);
        if (then != nullptr) prop_place_was(d, *then);
        props_give(d);
    };
    const auto moved = [](Pose p, float up, float back) {
        p.position = p.position + quest::rotate(p.orientation, Vec3{0, up, back});
        return p;
    };
    const Pose* const was = g.was_ok && go_on ? &g.was : nullptr;
    const float slide = g.p.slide(now) * pistol_model::kSlideBack, trig = g.p.where == pistol::kHeld ? std::clamp(in.hand[g.p.hand].trigger, 0.0f, 1.0f) * pistol_model::kTriggerBack : 0.0f;
    const Pose slid_was = was != nullptr ? moved(*was, 0, slide) : Pose{}, trig_was = was != nullptr ? moved(*was, 0, trig) : Pose{};
    give(0, 1, at, was);
    give(1, 1, moved(at, 0, trig), was != nullptr ? &trig_was : nullptr);
    give(2, 1, moved(at, 0, slide), was != nullptr ? &slid_was : nullptr);
    give(side > 0 ? 3 : 4, g.p.where == pistol::kHolstered ? 1 : 2, g.home, g.holster_was_ok && go_on ? &g.holster_was : nullptr);
    if (const chars::Character* who = chars::now(); g.on_leg && who != nullptr) {
        const float* const cm = who->thigh[0] > 0 ? who->thigh : pistol_model::kNoThigh;
        auto it = std::find_if(g.straps.begin(), g.straps.end(), [&](const PistolGlue::Fitted& f) { return std::equal(cm, cm + 8, f.thigh); });
        if (it == g.straps.end()) {
            PistolGlue::Fitted f;
            std::copy(cm, cm + 8, f.thigh);
            PropMesh m = pistol_model::straps(pistol_model::Legging(cm));
            f.mesh[1] = g_props.view.add(pistol_model::mirrored(m)), f.mesh[0] = g_props.view.add(std::move(m));
            it = g.straps.insert(g.straps.end(), f);
        }
        PropDraw d;
        d.mesh = it->mesh[side > 0 ? 0 : 1], d.group = g.p.where == pistol::kHolstered ? 1 : 2;
        prop_place(d, g.leg, g.size);
        if (g.holster_was_ok && go_on) prop_place_was(d, g.leg_was, g.size);
        props_give(d);
        g.leg_was = g.leg;
    }
    g.was = at, g.holster_was = g.home, g.was_ok = g.holster_was_ok = true, g.was_at = now;
    // a shot: the flash at the muzzle, a streak on its way, sparks where it met something
    const double since = now - g.p.shot.at;
    if (since < 0 || since > 0.25) return;
    if (const float f = g.p.flash(now); f > 0 && g.p.where == pistol::kHeld) {
        PropDraw d;
        d.mesh = g.mesh[5], d.group = 3, d.light = true, d.alpha = f;
        Pose muzzle = moved(at, pistol_model::kBarrelY, pistol_model::kMuzzleZ);
        const float roll = static_cast<float>(g.p.fired_n % 7) * 0.45f;
        muzzle.orientation = muzzle.orientation * Quat{0, 0, std::sin(roll), std::cos(roll)};
        prop_place(d, muzzle, 0.8f + 0.5f * f);
        props_give(d);
    }
    const Vec3 from = room_of(w, g.from), to = room_of(w, g.to);
    const float len = quest::length(to - from);
    if (!std::isfinite(len) || len < 0.3f) return;
    const Vec3 z = (from - to) * (1.0f / len);
    Vec3 x = std::fabs(z.y) < 0.9f ? Vec3{z.z, 0, -z.x} : Vec3{0, -z.z, z.y};
    x = x * (1.0f / quest::length(x));
    const Vec3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
    const Quat along = pistol_turn(x, y, z);
    constexpr float kFast = 420.0f, kStreak = 7.0f;  // m/s as it is shown, m of light
    const float head = std::min(len, static_cast<float>(since) * kFast + 1.0f), tail = std::max(0.0f, static_cast<float>(since) * kFast - kStreak);
    if (tail < len) {
        PropDraw d;
        d.mesh = g.mesh[6], d.group = 4, d.light = true, d.alpha = 0.75f;
        prop_place(d, Pose{from - z * tail, along});
        for (int i = 6; i < 9; i++) d.lin[i] *= std::max(0.05f, head - tail);  // (its third column: as long as the streak)
        props_give(d);
    }
    const double met = since - static_cast<double>(len / kFast);
    if (g.met && met >= 0 && met < 0.16) {
        const float k = static_cast<float>(met / 0.16);
        PropDraw d;
        d.mesh = g.mesh[7], d.group = 5, d.light = true, d.alpha = (1 - k) * (g.person ? 0.45f : 1.0f);
        prop_place(d, Pose{to + z * 0.02f, along}, (g.person ? 0.05f : 0.09f) + 0.16f * k);
        props_give(d);
    }
}

// Third person: the world's place in the room the picture is seen from.
WorldFromRoom pistol_world(const quest::FrameInfo& fi, const glx::Camera& cam) {
    ArmSpace hands, view;
    return people_spaces(fi, cam, hands, view) ? room_in_world(view) : WorldFromRoom{};
}
