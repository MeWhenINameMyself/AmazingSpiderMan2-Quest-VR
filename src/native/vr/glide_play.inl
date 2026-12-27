// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 67): the glide in the frame, inside tasm2vr.cpp after claims_play.inl. His hands down at his sides in the
// air, then both out wide: his arms bear him (claims.h GlideStart, glide_flight.h; swing_drive.cpp steps it). Arms in, a grip, a
// trigger (that web flies at once), a wall, the ground: it ends and his speed is his.
// Item 104: one with a cape (Batman, option cape_glide) glides on that instead, and only so: in the air, arms wide, both fists shut (claims.h
// CapeStart). A trigger in such a fist shoots its grapple; an opened fist or arms brought in let the cape go.
// claims_body: his hands and himself as the moves to come ask for them (claims.h part 3), once a frame, for all of them.
claims::BodyNow g_claims_body;
bool g_gliding = false;       // he glides, as far as the hands go (the drive says whether the game has him in the air)
float g_glide_spread = 0;     // 0..1 how far out his arms are, eased (the web wings)

void claims_body(const MotionInput& in, const quest::FrameInfo& fi, double now, float dt) {
    claims::BodyNow& b = g_claims_body;
    static Vec3 s_was[2];
    static bool s_had[2] = {false, false};
    b.now = now, b.dt = dt;
    const bool play = in.play && !in.menus;
    const Vec3 neck = quest::neck_of(fi.head);
    static Vec3 s_neck;
    const float yaw = g_chest_valid && g_first_person ? g_chest.yaw : quest::tracking_yaw(fi.head.orientation);
    b.wall = 1e9f;
    for (int h = 0; h < 2; h++) {
        claims::HandNow& n = b.hand[h];
        const Vec3 at = fi.hand_grip[h].position;
        n.valid = fi.hand_valid[h] && std::isfinite(at.x + at.y + at.z);
        n.free = play && !in.climb_hand[h] && !g_hand_full[h] && !in.web_held[h] && !g_take[h].on && !g_phys[h].rope.live() &&
                 !((g_phone_held || g_phone_linger) && h == g_phone_hand);
        n.at = claims::place_of(at, neck, yaw);
        if (n.valid && s_had[h] && !in.scene_changed && dt > 1e-4f) {  // (back from the VR menu: where his hand was before it is no movement)
            const Vec3 v = (at - s_was[h] - (neck - s_neck)) * (1.0f / dt);
            const claims::Place way = claims::place_of(v, Vec3{}, yaw);
            const float k = std::min(1.0f, dt / 0.03f);
            n.way.side += (way.side - n.way.side) * k, n.way.up += (way.up - n.way.up) * k, n.way.ahead += (way.ahead - n.way.ahead) * k;
        } else {
            n.way = claims::Place{};
        }
        n.speed = std::sqrt(n.way.side * n.way.side + n.way.up * n.way.up + n.way.ahead * n.way.ahead);
        s_was[h] = at, s_had[h] = n.valid;
        n.grip = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
        n.trigger = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        const claims::Place palm = claims::place_of(quest::rotate(fi.hand_grip[h].orientation, Vec3{h == 0 ? 1.0f : -1.0f, 0, 0}), Vec3{}, yaw);
        n.palm_out = palm.ahead;
        n.point_up = quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}).y;
        if (g_climb[h].palm_off >= 0) b.wall = std::min(b.wall, g_climb[h].palm_off);
    }
    s_neck = neck;
    b.feet = play && (g_body_state == kMoveStanding || g_body_state == kMoveRunning);
    b.air = play && g_body_state == kMoveAir && !in.swinging && !in.on_wall && !in.climbing;
    b.fight = in.fighting || in.combat;
    b.sign = in.asks.point != kPointNone || in.asks.card || in.asks.photo || in.asks.falling || in.asks.chase || in.taps.kind != kTapNone ||
             (in.tap_fast && in.tap_fast_alone) || (in.qte.swipe != 0 && in.qte.alone);
    if (fi.views_valid) {  // 1.0.1 (item 79): his knees, and whether he sits whatever the VR setup says
        static claims::Knees s_knees;
        static bool s_sat = false;
        const bool floor = fi.head_above_floor >= 0;
        const float off = floor ? fi.head_above_floor - fi.head.position.y : 0.0f;
        const float stands = g_settings.play_stance == 0 && g_settings.body_eye > 0 ? g_settings.body_eye + quest::neck_of(Pose{}).y : NAN;
        const float bent = s_knees.step(neck.y + off, floor, stands, now);
        b.seated = g_settings.play_stance == 1 || s_knees.sits;
        b.bent = b.seated ? 0.0f : bent;
        if (b.seated != s_sat) {
            s_sat = b.seated;
            TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.1 his stance: %s (%s); his neck at %.2f m, as he stands or sits %.2f m, by the VR setup %.2f m", b.seated ? "he sits: the super jump asks no bent knees, faster arms" : "he stands",
                            g_settings.play_stance == 1 ? "the VR setup" : "his height", static_cast<double>(neck.y + off), static_cast<double>(s_knees.top), static_cast<double>(stands));
        }
    }
}

int g_cape_says = 0;  // its sound, given by glide_wind: 1 it fills with a snap, 2 it falls

void glide_frame(const MotionInput& in, const quest::FrameInfo& fi, const glx::Camera& cam, double now, float dt) {
    static claims::GlideStart s_start;
    static claims::CapeStart s_cape;
    static bool s_hint = false;
    static double s_since = 0;
    static float s_path = 0, s_down = 0, s_fast = 0, s_bank = 0;  // (item 88: how it went, for the log)
    static long s_walls = 0, s_seen = 0, s_all = 0;  // (... frames his look was known in, of all)
    static Vec3 s_look{0, 0, -1};
    const claims::BodyNow& b = g_claims_body;
    const bool caped = g_grapple && g_settings.cape_glide;
    const bool may = (caped || g_settings.glide) && !g_glider_here && !g_flies && g_first_person && in.play && !in.menus && !g_opts_shown && !g_climb_has;
    const float reach = std::clamp(0.40f * (g_settings.body_eye > 1.0f ? g_settings.body_eye : 1.68f) + 0.02f, 0.55f, 0.85f);  // (his arm, from his height)
    const DriveState d = swing_drive_state();
    const char* why = nullptr;
    if (!g_gliding) {
        if (!may || caped) s_start.clear();
        else if (s_start.step(b, reach)) g_claims.ask(2, claims::kBothGlide, g_claims_here);
        if (!may || !caped) s_cape.clear();
        else if (s_cape.step(b, reach)) g_claims.ask(2, claims::kBothCape, g_claims_here);
        else if (!s_hint && b.air && !b.fight && !b.sign && s_cape.air_since >= 0 && now - s_cape.air_since > 1.2) {  // (a long way down, and he has not taken it yet)
            s_hint = true;
            g_menu.hint("hint_cape_glide_104", "Your cape: as you fall, hold both arms out wide and shut both fists. You have it in your hands and glide. Lower one fist to turn, both forward to dive, both back to slow. Open a fist to let go.", now);
        }
        g_cape_glides = may && caped && g_claims.mine(claims::kBothCape, 2);
        if (g_cape_glides || (may && g_claims.mine(claims::kBothGlide, 2))) {
            g_gliding = true, s_since = now;
            s_path = s_down = s_fast = s_bank = 0, s_walls = s_seen = s_all = 0;
            for (int h = 0; h < 2; h++) clip(h, now, g_cape_glides ? 0.70f : 0.45f, 0.05f, 0.12f, kFeelSwing);  // (the cape: the grab, then it fills, below)
            LOGI("vr: 1.0.1 the glide begins at %.1f m/s", static_cast<double>(std::hypot(g_body_vspeed, g_body_hspeed)));
            if (g_cape_glides) {
                LOGI("vr: 1.0.1 cape glide: both fists have his cape: %.2f and %.2f m out (%.2f asked), %.2f and %.2f m from his neck's height, he fell for %.2f s, going down at %.1f m/s", static_cast<double>(-b.hand[0].at.side),
                     static_cast<double>(b.hand[1].at.side), static_cast<double>(claims::CapeStart::width(reach)), static_cast<double>(b.hand[0].at.up), static_cast<double>(b.hand[1].at.up), now - s_cape.air_since,
                     static_cast<double>(-g_body_vspeed));
                g_drive.glide_bank = g_drive.glide_pitch = 0;
                g_cape_says = 1;
            }
        }
    } else {
        // (the game's own mover touches a wall: a wing folds there)
        if (!may || g_cape_glides != caped) why = "the game has him";  // (... or he is somebody else now, or the option went)
        else if (b.fight) why = "a fight";
        else if (!b.air && now - s_since > 0.1) why = b.feet ? "he landed" : "he is off the air";
        else if (d.gliding && d.wall && now - s_since > 0.2) why = "a wall";
        else if (g_cape_glides) why = claims::CapeStart::why(s_cape.lets_go(b)), why = *why != 0 ? why : nullptr;
        else if (!b.hand[0].easy() || !b.hand[1].easy()) why = "a hand is wanted for something else";
        else if (!claims::GlideStart::goes_on(b)) why = "his arms are in";
        if (why != nullptr) {
            g_gliding = false;
            glide_told(g_glide_record.end(), b.fight, now);  // 1.0.1 (item 89f)
            LOGI("vr: 1.0.1 the glide%s ends after %.1f s at %.1f m/s: %s; %.0f m flown, %.0f m down, %.1f m/s at most, the steepest bank %.2f, %ld frames at a wall; his look known in %ld of %ld frames", g_cape_glides ? " on his cape" : "", now - s_since,
                 static_cast<double>(d.speed), why, static_cast<double>(s_path), static_cast<double>(s_down), static_cast<double>(s_fast), static_cast<double>(s_bank), s_walls, s_seen, s_all);
            if (g_cape_glides) {
                s_cape.clear();
                g_cape_says = 2;
                if (d.wall) s_cape.rest_until = now + claims::CapeStart::kWallRest;
                for (int h = 0; h < 2; h++) clip(h, now, 0.35f, 0.03f, 0.18f, kFeelSwing);  // (it slips out of his hands)
            }
        }
    }
    // (a fist that held it as its trigger went down goes on as an open hand till that is let go: the grapple's shot, claims.h kTrigSwing)
    for (int h = 0; h < 2; h++) g_cape_fist[h] = (g_cape_glides && g_gliding) || (g_cape_fist[h] && b.hand[h].trigger > 0.2f);
    g_cape_glides = g_cape_glides && g_gliding;
    g_drive.glide = g_gliding;
    g_drive.cape = g_cape_glides;
    const float wide = std::clamp((b.hand[1].at.side - b.hand[0].at.side - 0.5f) / (2 * reach + 0.1f - 0.5f), 0.0f, 1.0f);
    g_glide_spread += ((b.hand[0].valid && b.hand[1].valid ? wide : 0.0f) - g_glide_spread) * std::min(1.0f, 12.0f * dt);
    if (!g_gliding) return;
    {  // 1.0.1 (item 89f): how far, level, from place to place
        float at[3] = {};
        const float m = 1.0f / std::max(1.0f, g_settings.world_scale);
        const int p = g_up_axis == 0 ? 1 : 0, q = g_up_axis == 2 ? 1 : 2;
        if (player_position(at)) g_glide_record.step(d.gliding, at[p] * m, at[q] * m, now);
    }
    s_path += d.speed * dt, s_down -= g_body_vspeed * dt, s_fast = std::max(s_fast, d.speed), s_bank = std::max(s_bank, std::fabs(g_drive.glide_bank)), s_walls += d.wall ? 1 : 0;
    const float bank_was = g_drive.glide_bank, pitch_was = g_drive.glide_pitch;
    if (!g_cape_glides || (b.hand[0].valid && b.hand[1].valid)) glide::hands_steer(b.hand[0].at.up, b.hand[1].at.up, b.hand[0].at.ahead, b.hand[1].at.ahead, reach, g_drive.glide_bank, g_drive.glide_pitch);
    const auto& c = fi.controls;
    glide::stick_steer(g_settings.left_handed ? c.right_x : c.left_x, g_settings.left_handed ? c.right_y : c.left_y, g_drive.glide_bank, g_drive.glide_pitch);
    if (g_cape_glides) g_drive.glide_bank = glide::soft(bank_was, g_drive.glide_bank, dt), g_drive.glide_pitch = glide::soft(pitch_was, g_drive.glide_pitch, dt);
    const WorldFromRoom w = room_before_step(fi, cam);
    s_all++, s_seen += w.valid ? 1 : 0;
    if (w.valid) {
        const Vec3 look = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
        const float s = 1.0f / std::max(1e-3f, w.scale);
        for (int i = 0; i < 3; i++) g_drive.look[i] = (w.lin[3 * i] * look.x + w.lin[3 * i + 1] * look.y + w.lin[3 * i + 2] * look.z) * s;
        const float* l = w.lin;
        g_drive.axes = l[0] * (l[4] * l[8] - l[5] * l[7]) - l[1] * (l[3] * l[8] - l[5] * l[6]) + l[2] * (l[3] * l[7] - l[4] * l[6]) < 0 ? -1.0f : 1.0f;
    }
    // the wind under his palms: a soft flutter, more of it the faster he is, the lower hand's more in a turn
    if (d.gliding) {
        const float fast = std::clamp((d.speed - 8.0f) / 40.0f, 0.0f, 1.0f);
        const float beat = 0.5f + 0.5f * static_cast<float>(std::sin(now * (34.0 + 22.0 * static_cast<double>(fast))));
        for (int h = 0; h < 2; h++) {
            const float side = std::clamp((h == 1 ? 1.0f : -1.0f) * d.glide_turn, -1.0f, 1.0f);
            g_glide_feel[h] = (0.03f + 0.10f * fast) * (0.6f + 0.4f * beat) * (1.0f + 0.5f * side);
            if (g_cape_glides) g_glide_feel[h] = glide::cape_feel(static_cast<float>(now - s_since), std::fmod(now, 600.0), h, fast) * (1.0f + 0.4f * side);
        }
    }
}

// The net between his arms and his sides (gl/web_wings.h): how far out each arm is, how fast the air passes him.
void web_wings_frame(const MotionInput& in, float dt) {
    static float s_grown = 0;
    const claims::BodyNow& b = g_claims_body;
    const DriveState d = swing_drive_state();
    const bool want = !g_grapple && in.play && !in.menus && (g_settings.web_wings == 2 || (g_settings.web_wings == 1 && (g_gliding || d.gliding)));  // (item 104: he has his cape, no web)
    // (out in a quarter of a second as he spreads them, back in a third)
    s_grown = std::clamp(s_grown + (want ? 4.0f : -3.0f) * std::clamp(dt, 0.0f, 0.05f), 0.0f, 1.0f);
    glx::wings::Look l;
    l.grown = s_grown * s_grown * (3 - 2 * s_grown);
    l.rgb = g_silk_now & 0xffffffu;
    l.dt = dt;
    const float speed = d.gliding ? d.speed : std::hypot(g_body_vspeed, g_body_hspeed);
    l.wind = std::isfinite(speed) ? std::fabs(speed) : 0.0f;
    for (int h = 0; h < 2; h++) {
        const claims::HandNow& n = b.hand[h];
        if (!g_first_person || !n.valid) {
            l.spread[h] = d.gliding ? 1.0f : 0.4f;
            continue;
        }
        // (from his shoulder: a hand's breadth under the neck, 18 cm out)
        const float side = (h == 0 ? -n.at.side : n.at.side) - 0.18f, up = n.at.up + 0.06f;
        l.spread[h] = std::clamp(std::atan2(std::max(0.0f, side), -up) / 1.35f, 0.0f, 1.0f);
        l.push[h] = -n.way.ahead;
    }
    glx::set_web_wings(l);
}

// Batman's own cape (gl/cape.h): it moves whenever he is the one drawn and the option is On; what it did, every 10 s (item 88).
void cape_play(const MotionInput& in, double now) {
    static double s_log_at = 0;
    static int s_told = -1;
    glx::cape::Look l;
    l.on = g_grapple && g_settings.cape_cloth;
    l.held = g_cape_glides;
    l.own_eyes = g_first_person && !in.menus;
    l.feet = g_body_state == kMoveStanding || g_body_state == kMoveRunning;
    if (l.own_eyes && in.fi != nullptr) {
        const Vec3 look = quest::rotate(in.fi->head.orientation, Vec3{0, 0, -1});
        const float yaw = g_chest_valid ? g_chest.yaw : quest::tracking_yaw(in.fi->head.orientation);
        l.unseen = glx::cape::out_of_sight(look.y, -look.x * std::sin(yaw) - look.z * std::cos(yaw));
    }
    l.up[0] = l.up[1] = l.up[2] = 0, l.up[g_up_axis] = g_up_sign;
    glx::set_cape(l);
    const int told = !g_grapple ? 0 : g_settings.cape_cloth ? 2 : 1;
    if (told != s_told && (told != 0 || s_told > 0)) LOGI("vr: 1.0.1 cape: %s", told == 0 ? "nobody with a cape" : told == 1 ? "Cape cloth is Off: as his model has it" : "Cape cloth is On");
    s_told = told;
    if (now - s_log_at < 10.0) return;
    s_log_at = now;
    const glx::CapeStatus s = glx::cape_status();
    if (s.frames + s.no_body == 0) return;
    const double n = static_cast<double>(std::max(1L, s.frames));
    LOGI("vr: 1.0.1 cape, these 10 s: moved in %ld frames, drawn %ld times and %ld in the sun's map; CPU a frame %.3f ms the cloth, %.3f ms its points (%.3f at most; worked out %ld times for near, %ld far, %ld the sun's map alone; %ld draws had none of it in view); its threads %.2f times their length at most; before his back's line it came to %.0f cm from his head; "
         "at ease (still, or behind his eyes) in %ld, metres off in %ld; held in %ld frames, %.1f cm from his fists at most; broken and laid anew %ld, no body to hang on %ld", s.frames, s.draws, s.draws_sun, s.cloth_ms / n, s.points_ms / n, s.points_most, s.points[0], s.points[1], s.points[2], s.hidden, static_cast<double>(s.stretch),
         static_cast<double>(std::min(999.0f, s.near_eyes)), s.easy, s.far, s.held, static_cast<double>(s.fist), s.bad, s.no_body);
}

// The wind he hears while his arms bear him (VrSound.wind, made in code): louder and higher the faster he is, a touch of it more
// in a turn; it comes in half a second and dies in one. Told at most every 40 ms, once more when it is gone.
void glide_wind(JNIEnv* env, double now, float dt) {
    static float s_gain = 0, s_rate = 1;
    static double s_told = 0;
    static bool s_blows = false;
    if (g_cape_says != 0 && env != nullptr) port_sound(env, g_cape_says == 1 ? "cape_open" : "cape_fall", g_cape_says == 1 ? 0.75f : 0.45f);
    g_cape_says = 0;
    if (env == nullptr || g_sound_cls == nullptr || g_sound_wind == nullptr) return;
    const DriveState d = swing_drive_state();
    float gain = 0, rate = s_rate;
    glide::wind_sound(d.gliding || d.flight.id != 0 ? d.speed : speed_wind(now), d.glide_turn, gain, rate);
    const float step = std::clamp(dt, 0.0f, 0.05f);
    s_gain += std::clamp(gain - s_gain, -1.0f * step, 2.0f * step);
    s_rate += (rate - s_rate) * std::min(1.0f, 4.0f * step);
    const bool blows = s_gain > 0.004f;
    if ((!blows && !s_blows) || (blows && now - s_told < 0.04)) return;
    s_told = now, s_blows = blows;
    env->CallStaticVoidMethod(g_sound_cls, g_sound_wind, static_cast<jfloat>(blows ? s_gain : 0.0f), static_cast<jfloat>(s_rate));
    if (env->ExceptionCheck()) env->ExceptionClear();
}

// 1.0.1 (COVERAGE M4, option hand_flips): both open hands swept down before him in the air: a front flip; up: a back flip (claims.h
// HandFlip; the flip is A's, flip_begin). His whole view turns with it.
void hand_flips_frame(const MotionInput& in, double now) {
    static claims::HandFlip s_hands;
    if (!g_settings.hand_flips || !g_first_person || !in.play || in.menus || g_opts_shown || g_climb_has || g_gliding || g_flies || g_glider_here || g_flip.kind != 0) {
        s_hands.top_at = s_hands.bottom_at = -10;
        return;
    }
    const int kind = s_hands.step(g_claims_body);
    if (kind != 0) g_claims.ask(2, claims::kBothFlip, g_claims_here);
    if (kind == 0 || !g_claims.mine(claims::kBothFlip, 2)) return;
    flip_begin(kind, now);
    for (int h = 0; h < 2; h++) clip(h, now, 0.35f, 0.05f, 0.20f, kFeelSwing);
}

// 1.0.1 (COVERAGE M3, option wrist_swing): the webs his wrists hold: how far each trigger counts as pulled for it (0: his own pull).
const float* wrist_webs_frame(const MotionInput& in, const quest::FrameInfo& fi, double now) {
    static WristWeb s_web[2];
    static float s_pull[2];
    const claims::BodyNow& b = g_claims_body;
    const bool may = g_settings.wrist_swing && (!g_webless || (g_grapple && !b.fight)) && g_physics_on && g_first_person && in.play && !in.menus && !g_opts_shown && !in.pointer_trigger;
    for (int h = 0; h < 2; h++) {
        s_pull[h] = 0;
        const claims::HandNow& n = b.hand[h];
        if (s_web[h].kind != 0) {
            const char* why = "";
            s_pull[h] = s_web[h].hold(n, may, in.web_held[h] || g_phys[h].rope.live(), now, b.dt, &why);
            if (s_web[h].kind == 0) LOGI("vr: 1.0.1 the web of his %s wrist ends after %.1f s: %s", h == 0 ? "left" : "right", now - s_web[h].since, why);
            continue;
        }
        const int kind = s_web[h].begins(n, may && !b.sign && fi.hand_valid[h], b.fight, now);
        if (kind == 0) continue;
        const claims::Move move = kind == 2 ? claims::kHandWristShot : claims::kHandWristSwing;
        g_claims.ask(h, move, g_claims_here);
        if (!g_claims.mine(move, h)) continue;
        s_web[h].take(kind, n, now);
        s_pull[h] = 1;
        LOGI("vr: 1.0.1 a flick of his %s wrist: a web%s", h == 0 ? "left" : "right", kind == 2 ? " at an enemy" : "");
    }
    return s_pull;
}

// The view leans into a glide's turn (option glide_lean, Off): world_map turns the world about his level forward.
void glide_lean_frame(float dt) {
    const DriveState d = swing_drive_state();
    const bool on = g_settings.glide_lean && g_first_person && g_gliding && d.gliding;
    if (g_glide_lean == 0 && on) {
        Vec3 f = quest::rotate(g_frame_rel[0].orientation, Vec3{0, 0, -1});
        f.y = 0;
        if (const float l = quest::length(f); l > 0.2f) g_glide_lean_axis = f * (1.0f / l);
    }
    g_glide_lean = glide::lean(g_glide_lean, d.glide_turn, on, dt);
}
