// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 104): the grapple gun in the frame, inside tasm2vr.cpp after pistol_play.inl. vr/grapple.h has the gun, the
// hook and the cable, vr/grapple_parts.h where each part is. Whose line it is: characters.txt `line = grapple` (ability_play.inl sets
// g_grapple). What a pull is, where the hook holds, the swing, the climb and the zip are the webs' own code, untouched: grapple_frame runs
// after the frame's strands are known (phys_web_strands, or the game's own line in the other swing style and in third person), takes
// their far ends for its hooks, and gives the cable in their place; grapple_draw gives the guns to the overlay's solid things.
struct GrapplePlay {
    grapple::Gun gun[2];
    float tip_w[2][3] = {};
    bool tip_known[2] = {false, false};
    // as drawn this frame, and the frame before (the headset's made frames)
    grapple::Part part[2][grapple::kMostParts], was[2][grapple::kMostParts];
    int n[2] = {0, 0}, n_was[2] = {0, 0};
    double at = -10;
    int mesh[grapple::kMeshes] = {-1, -1, -1, -1, -1, -1};
    // where the last hook of each hand bit: chips of stone
    float bit_w[2][3] = {}, bit_way[2][3] = {};
    double bit_at[2] = {-10, -10};
    float bit_size[2] = {1, 1};
    grapple::Snap snap[2];      // a lent web's shot
    long lent_was = 0, snaps = 0;
    bool taut = false, hauls = false;  // (grapple_haul) the pull began; the motors run
    double motor_at = -10;
    int voice = 0;
    // rule 88
    int told = -1;
    double log_at = 0, pulled_at[2] = {-10, -10}, no_at = -10;
    float trig_was[2] = {0, 0};
    long outs = 0, shots = 0, bites = 0, misses = 0, homes = 0, frames = 0, late = 0, no_hand = 0;
    float slowest = 0, longest = 0, off_most = 0;
    double cpu = 0;
} g_gr;

// (ability_who, at the frame's start) whose line is what, once at every change
void grapple_who(const chars::Character* who, double now) {
    g_grapple = who != nullptr && who->grapples();
    if (static_cast<int>(g_grapple) == g_gr.told) return;
    if (g_gr.told >= 0 || g_grapple) {
        LOGI("vr: 1.0.1 grapple: %s: his line is %s; swing style %s, %s", who != nullptr ? who->name.c_str() : "nobody known", g_grapple ? "a grapple gun's cable" : "as ever",
             g_settings.swing_style == 0 ? "Physics" : "the game's", g_first_person ? "first person" : "third person");
    }
    g_gr.told = g_grapple ? 1 : 0;
    g_gr.log_at = now;
    if (!g_grapple) {
        for (int h = 0; h < 2; h++) g_gr.gun[h] = grapple::Gun{}, g_gr.tip_known[h] = false, g_gr.n[h] = g_gr.n_was[h] = 0, g_grapple_in[h] = false;
    }
}

void grapple_sound(JNIEnv* env, const WorldFromRoom& w, const char* name, float gain, const Vec3& room) {
    float at[3];
    world_of(w, room, at);
    if (!std::isfinite(at[0] + at[1] + at[2]) || !port_sound_at(env, name, gain, at)) port_sound(env, name, gain);
}

// Both triggers: the motors haul him up (grapple_pull.h; the step itself: swing_drive.cpp haul_step). Before the frame's gestures; the answer
// is whether they pull now. Physics swinging in first person: with the game's own swing style the game moves him, and no cable can.
bool grapple_haul(const quest::FrameInfo& fi, bool play, double now) {
    static grapple::Puller s_pull;
    static double s_why = -10;
    static float s_from = 0, s_fastest = 0;
    g_gr.hauls = false;
    if (!g_grapple) return s_pull = grapple::Puller{}, false;
    const auto& c = fi.controls;
    const float trig[2] = {c.left_trigger, c.right_trigger};
    grapple::Puller::In in;
    in.now = now;
    in.may = play && g_first_person && g_physics_on && !player_fighting();
    for (int h = 0; h < 2; h++) {
        in.held[h] = trig[h] > 0.55f || (s_pull.was[h] && trig[h] >= 0.3f);
        in.bites[h] = g_phys[h].rope.holding() && g_phys[h].placed && !g_phys[h].by_grip;
    }
    const DriveState drv = swing_drive_state();
    const int t = s_pull.step(in);
    static int s_swings = 0;  // (told once, after a few swings on one cable)
    static bool s_bit = false;
    const bool bit = in.bites[0] || in.bites[1];
    if (bit && !s_bit && in.may && ++s_swings == 4) {
        g_menu.hint("hint_grapple_pull_104", "The grapple's pull: point both hands at a roof and pull both triggers together. The motors haul you up the cables for as long as you hold them, and over the edge.", now);
    }
    s_bit = bit;
    if (t > 0) {
        s_from = drv.speed, s_fastest = 0, g_gr.taut = true;
        for (int h = 0; h < 2; h++) clip(h, now, 0.80f, 0.04f, 0.05f, kFeelSwing);
    }
    static playlog::Cap s_cap{40};
    if (t != 0 && s_cap.take(now)) {
        LOGI("vr: 1.0.1 grapple pull %s: hooks holding %d and %d, triggers %.2f s apart, he goes %.1f m/s%s; %.1f m/s at most, %.2f s, %ld not told before", t > 0 ? "begins" : "is over (a trigger or a hook let go)",
             in.bites[0] ? 1 : 0, in.bites[1] ? 1 : 0, std::fabs(s_pull.down[0] - s_pull.down[1]), static_cast<double>(drv.speed), drv.riding ? "" : " (not on a cable yet)", static_cast<double>(s_fastest),
             now - s_pull.at, s_cap.gone());
    }
    if (t == 0 && !s_pull.on && !s_pull.spent && in.held[0] && in.held[1] && !(in.may && (in.bites[0] || in.bites[1])) && now - s_why > 1.0) {
        s_why = now;
        LOGI("vr: 1.0.1 grapple pull asked for (both triggers) and not given: %s", !g_first_person ? "third person" : !g_physics_on ? "the game's own swing style" : !play ? "not in play" : player_fighting() ? "a fight" : "no hook holds yet");
    }
    if (!s_pull.on) return false;
    s_fastest = std::max(s_fastest, drv.speed);
    if (drv.haul >= 2) {
        const bool over = drv.haul == 2;
        LOGI("vr: 1.0.1 grapple pull: at the hooks after %.2f s (%.1f m/s before it, %.1f at most): %s", now - s_pull.at, static_cast<double>(s_from), static_cast<double>(s_fastest),
             over ? "up and over the edge, both cables let go" : "no edge to go over: he hangs on them");
        for (int h = 0; h < 2; h++) {
            clip(h, now, 1.00f, 0.05f, 0.10f, kFeelSwing);
            PhysWeb& p = g_phys[h];
            if (!over || !p.rope.live()) continue;
            p.rope.let_go(now, g_frame_hands_valid && g_frame_hand[h].valid ? &g_frame_hand[h].grip.position : nullptr);
            p.cut = true, p.by_grip = false, p.launch.on = false;
            g_take[h] = WebTake{};
        }
        s_pull.done();
        return false;
    }
    // the motor in both hands: a low whirr that rises to the pull and goes on with it
    const float up = std::clamp(static_cast<float>((now - s_pull.at) / grapple::kPullTaut), 0.0f, 1.0f);
    for (int h = 0; h < 2; h++) g_glide_feel[h] = std::max(g_glide_feel[h], (0.10f + 0.16f * up) * (0.8f + 0.2f * std::sin(static_cast<float>(std::fmod(now, 60.0)) * 120.0f)));
    g_gr.hauls = true;
    return s_pull.hauls(now);
}

// The hand that holds it, in the room the picture is seen from. Third person: the hero's own; it points along its line, or as his player does.
bool grapple_hand(const quest::FrameInfo& fi, const glx::Camera& cam, const WorldFromRoom& w, int h, const Vec3* tip, Pose& grip, Pose& aim) {
    if (!fi.hand_valid[h]) return false;
    grip = fi.hand_grip[h], aim = fi.hand_aim[h];
    if (g_first_person) {
        if (g_frame_hands_valid && g_frame_hand[h].valid) grip.position = g_frame_hand[h].grip.position;
        return true;
    }
    ArmSpace hands, view;
    ArmJoints arm;
    if (!people_spaces(fi, cam, hands, view) || !player_arm_joints(h, arm)) return false;
    const Vec3 wrist = room_of(w, arm.wrist);
    if (tip != nullptr && quest::length(*tip - wrist) > 0.5f) {
        aim = grapple::hook_pose(wrist, *tip - wrist, Pose{}, false, 0);
    } else {
        const Vec3 unit[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        Vec3 r[3];
        for (int k = 0; k < 3; k++) {
            float ax[3];
            if (!arm_world_way(hands, quest::rotate(fi.hand_aim[h].orientation, unit[k]), ax)) return false;
            const float far[3] = {arm.wrist[0] + ax[0] * w.scale, arm.wrist[1] + ax[1] * w.scale, arm.wrist[2] + ax[2] * w.scale};
            r[k] = room_of(w, far) - wrist;
        }
        aim.orientation = pistol_turn(r[0], r[1], r[2]);
    }
    grip.position = wrist + quest::rotate(aim.orientation, Vec3{0, 0, -0.075f});
    grip.orientation = aim.orientation;
    return std::isfinite(grip.position.x + grip.position.y + grip.position.z);
}

// After the frame's strands. `play`: in play, nothing before him.
void grapple_frame(JNIEnv* env, OverlayFrame& ov, const quest::FrameInfo& fi, const glx::Camera& cam, const WorldFromRoom& w, bool play, double now, float dt) {
    GrapplePlay& g = g_gr;
    const auto from = std::chrono::steady_clock::now();
    const auto& c = fi.controls;
    const float slack[2] = {g_phys[0].rope.loose, g_phys[1].rope.loose};
    ov.cable = true, ov.silk_rgb = grapple::kCableRgb, ov.silk_sheen = grapple::kCableSheen;
    if (g.lent_was != g_lent_shot) {  // (the hand whose trigger shot it)
        g.lent_was = g_lent_shot;
        g.snap[g.pulled_at[1] >= g.pulled_at[0] ? 1 : 0].ask(now);
    }
    for (int h = 0; h < 2; h++) {
        grapple::Gun& gun = g.gun[h];
        PhysWeb& p = g_phys[h];
        const WebStrand line = ov.web[h];
        const float trig = h == 0 ? c.left_trigger : c.right_trigger;
        // the line of a web taken hold of by the other hand is that hand's now, and no gun is in this one
        const bool own_style = g_physics_on && g_first_person, by_hand = own_style && (p.by_grip || g_take[h].on || (g_phys[1 - h].by_grip && g_phys[1 - h].rope.live() && !p.rope.live()));
        const bool dropped = own_style && !p.rope.live() && !g_look_line[h].rope.live();  // (let go: a web falls and fades, the hook runs home)
        WebLine its;
        const bool there = line.on && w.valid && !dropped && line.alpha > 0.98f;
        const bool bites = own_style ? p.rope.holding() || g_look_line[h].rope.holding() : engine_camera_web_line(h, its) && its.state == 2;
        grapple::In in;
        in.now = now, in.dt = dt;
        const bool busy = (g_phone_held && h == g_phone_hand) || g_mask.hand_busy(h) || g_hand_full[h] || (climb_held(h) && !there);
        in.may = play && w.valid && !busy && !by_hand;
        in.wants = trig >= grapple::kWants && g_claims.mine(claims::kTrigSwing, h) && (!g_motion.fist(h) || g_cape_fist[h]);
        in.line = !there ? grapple::kNoLine : bites ? grapple::kBites : grapple::kFlies;
        if (there) in.tip = line.from + (line.to - line.from) * std::clamp(line.out, 0.0f, 1.0f);
        if (g.tip_known[h] && w.valid) gun.tip = room_of(w, g.tip_w[h]);
        Pose grip, aim;
        const Vec3* const toward = there ? &in.tip : gun.back >= 0 ? &gun.tip : nullptr;
        const bool hand = in.may && grapple_hand(fi, cam, w, h, toward, grip, aim);
        if (in.may && !hand) g.no_hand++, in.may = false;
        const auto muzzle_now = [&] { return grapple::muzzle_of(grapple::in_hand(grip, aim, gun.out, now - gun.shot_at), grapple::in_hand_size(gun.out)); };
        in.muzzle = hand ? muzzle_now() : gun.tip;
        const Vec3 straight = hand ? quest::rotate(aim.orientation, Vec3{0, 0, -1}) : Vec3{0, 0, -1};
        const float snap = g.snap[h].step(now, hand, there, straight);
        if (snap >= 0) {
            if (g.snap[h].at == now) g.snaps++;
            in.line = grapple::kFlies, in.tip = in.muzzle + g.snap[h].way * snap;
        }
        const grapple::Told t = gun.step(in);
        g.tip_known[h] = gun.flown() && w.valid;
        if (g.tip_known[h]) world_of(w, gun.tip, g.tip_w[h]);
        g_grapple_in[h] = gun.here();
        std::copy(g.part[h], g.part[h] + grapple::kMostParts, g.was[h]);
        g.n_was[h] = g.n[h], g.n[h] = 0;
        // ---- rule 88, what is felt and heard
        if (trig >= grapple::kWants && g.trig_was[h] < grapple::kWants) g.pulled_at[h] = now;
        g.trig_was[h] = trig;
        if (t.out) {
            g.outs++;
            clip(h, now, 0.45f, 0.02f, 0.05f, kFeelSwing);
            if (hand) grapple_sound(env, w, "grapple_out", 0.55f, grip.position);
        }
        if (t.shot) {
            g.shots++;
            const float took = static_cast<float>(now - g.pulled_at[h]);
            if (took >= 0 && took < 2) g.slowest = std::max(g.slowest, took), g.late += took > 0.15f ? 1 : 0;
            clip(h, now, 0.90f, 0.03f, 0.08f, kFeelSwing);
            grapple_sound(env, w, "grapple_shot", 0.85f, in.muzzle);
        }
        const float far = quest::length(in.tip - in.muzzle);
        if (t.bit) {
            g.bites++, g.longest = std::max(g.longest, far);
            std::copy(g.tip_w[h], g.tip_w[h] + 3, g.bit_w[h]);
            const Vec3 back = far > 1e-3f ? (in.muzzle - in.tip) * (1.0f / far) : Vec3{0, 1, 0};
            float to[3];
            world_of(w, in.tip + back, to);
            for (int k = 0; k < 3; k++) g.bit_way[h][k] = to[k] - g.bit_w[h][k];
            g.bit_at[h] = now, g.bit_size[h] = grapple::Gun::size(far);
            grapple_sound(env, w, "grapple_bite", 0.9f, in.tip);
        }
        const bool lent = g.snap[h].at >= 0 && now - g.snap[h].at < 0.5;
        if (t.let_go) g.misses += t.missed && !lent ? 1 : 0;
        if (t.home) {
            g.homes++;
            clip(h, now, 0.40f, 0.015f, 0.05f, kFeelSwing);
            if (hand) grapple_sound(env, w, "grapple_home", 0.5f, in.muzzle);
        }
        static playlog::Cap s_cap{40};
        if ((t.shot || t.bit || t.let_go) && s_cap.take(now)) {
            LOGI("vr: 1.0.1 grapple: the %s hand's hook %s: %.1f m of cable, %.3f s after the trigger began to go down, the gun %.0f%% out; %ld not told before", h == 0 ? "left" : "right",
                 lent ? (t.shot ? "flies out for the web a mission lends him" : "is out, and runs back") : t.shot ? "leaves the muzzle" : t.bit ? "bites" : t.missed ? "met nothing and runs back" : "is let go and runs back", static_cast<double>(t.let_go ? quest::length(gun.tip - in.muzzle) : far),
                 now - g.pulled_at[h], static_cast<double>(gun.out) * 100, s_cap.gone());
        }
        if (!hand || !gun.here()) {
            ov.web[h].on = by_hand && line.on;  // (the cable in a hand that climbs it; else nothing without its gun)
            ov.web[h].half = grapple::kCableHalf, ov.web[h].bow = ov.web[h].splat = 0;
            continue;
        }
        const Pose at = grapple::in_hand(grip, aim, gun.out, now - gun.shot_at);
        const float size = grapple::in_hand_size(gun.out);
        g.n[h] = grapple::parts(gun, at, size, trig, now, g.part[h]);
        const Vec3 muzzle = grapple::muzzle_of(at, size), eye = grapple::eye_of(g.part[h], g.n[h]);
        WebStrand cable = grapple::cable(gun, muzzle, eye, slack[h], now);
        ov.web[h] = cable;
        if (cable.on) g.off_most = std::max(g.off_most, quest::length(cable.from - muzzle));
        g.frames++;
    }
    // a cable in both hands: from the hand that has hold of it, and on from there
    for (int h = 0; h < 2; h++) {
        if (!g_take[h].on || !g_frame_hands_valid || !g_frame_hand[h].valid || g.n[1 - h] == 0) continue;
        WebStrand& low = ov.web[1 - h];
        if (!low.on) continue;
        const Vec3 at = g_frame_hand[h].grip.position;
        ov.web[h] = low, ov.web[h].from = at;
        low.to = at, low.slack = 0.03f, low.ripple = 0;
    }
    // the pull: the cables go taut, then the motors run for as long as they haul (pieces of 0.52 s, each beginning as the last one goes)
    if (g.hauls || g.taut) {
        const int h = g.n[1] > 0 || g.n[0] == 0 ? 1 : 0;
        if (g.taut) grapple_sound(env, w, "grapple_taut", 0.55f, fi.hand_grip[h].position), g.motor_at = now - 0.38 + grapple::kPullTaut;
        else if (now - g.motor_at > 0.38) g.motor_at = now, g.voice ^= 1, grapple_sound(env, w, g.voice ? "grapple_motor#1" : "grapple_motor", 0.50f, fi.hand_grip[h].position);
        g.taut = false;
    }
    g.cpu += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    if (now - g.log_at < 10.0) return;
    if (g.log_at > 0 && g.snaps > 0) LOGI("vr: 1.0.1 grapple, these 10 s: his hook flew out %ld times for a web a mission lent him", g.snaps);
    g.snaps = 0;
    if (g.log_at > 0 && g.outs + g.shots + g.bites + g.homes > 0) {
        LOGI("vr: 1.0.1 grapple, these 10 s: the gun came %ld times, hooks shot %ld, bit %ld (the longest cable %.0f m), met nothing %ld, home %ld; from the trigger to the shot %.3f s at most, over 0.15 s %ld times; "
             "drawn in %ld frames, %.3f ms CPU a frame; frames with no hand to put it in %ld%s", g.outs, g.shots, g.bites, static_cast<double>(g.longest), g.misses, g.homes, static_cast<double>(g.slowest), g.late,
             g.frames, g.cpu / static_cast<double>(std::max(1L, g.frames)), g.no_hand, g_props.view.failed() ? "; THE DRAWING OF SOLID THINGS FAILED (no gun is seen)" : "");
    }
    g.log_at = now;
    g.outs = g.shots = g.bites = g.misses = g.homes = g.frames = g.late = g.no_hand = 0;
    g.slowest = g.longest = g.off_most = 0, g.cpu = 0;
}

// Before props_draw_frame: the guns, their hooks, the grit where one bit.
void grapple_draw(const WorldFromRoom& w, bool play, double now) {
    GrapplePlay& g = g_gr;
    if (!g_grapple || !play || !w.valid) {
        g.n_was[0] = g.n_was[1] = 0;
        return;
    }
    if (g.mesh[0] < 0) for (int i = 0; i < grapple::kMeshes; i++) g.mesh[i] = g_props.view.add(grapple::mesh_of(i));
    const bool go_on = now - g.at < 0.1;
    g.at = now;
    for (int h = 0; h < 2; h++) {
        for (int i = 0; i < g.n[h]; i++) {
            const grapple::Part& p = g.part[h][i];
            PropDraw d;
            d.mesh = g.mesh[p.mesh], d.group = 40 + 2 * h + (p.far ? 1 : 0);
            prop_place(d, p.at, p.size);
            if (go_on && i < g.n_was[h] && g.was[h][i].mesh == p.mesh) prop_place_was(d, g.was[h][i].at, g.was[h][i].size);
            props_give(d);
        }
        const float since = static_cast<float>(now - g.bit_at[h]);
        if (!(since >= 0) || since > 0.45f) continue;
        const Vec3 at = room_of(w, g.bit_w[h]);
        const float end[3] = {g.bit_w[h][0] + g.bit_way[h][0], g.bit_w[h][1] + g.bit_way[h][1], g.bit_w[h][2] + g.bit_way[h][2]};
        const Pose out = grapple::hook_pose(at, at - room_of(w, end), Pose{}, false, 0);  // (its own +z is away from the wall)
        const float k = since / 0.45f;
        PropDraw d;
        d.mesh = g.mesh[grapple::kGrit], d.group = 44 + h;
        Pose fall = out;
        fall.position.y -= 2.4f * since * since;
        prop_place(d, fall, (0.06f + 0.55f * std::sqrt(k)) * 0.5f * g.bit_size[h]);
        d.alpha = 1 - k * k;
        props_give(d);
    }
}
