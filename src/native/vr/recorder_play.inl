// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 88): the recorder (vr/recorder.h) in the frame, inside tasm2vr.cpp. trace_begin runs as the headset has
// given the frame's hands and nothing has touched them yet: it writes the frame before (whole by now) and keeps this one's raw
// values; trace_note, after the motion's own frame, what the game was doing and what the port made of it. A new field: a line in
// trace_fields. moment(): a place in the log and the trace to look at, his own with both eyes' pictures.
rec::Writer g_trace;
rec::Moments g_moments;
struct TraceNow {
    bool any = false, noted = false;
    quest::FrameInfo fi;
    double now = 0;
    MotionInput in;
    MotionEvents mev;
    signed char trig[2] = {-1, -1}, grip[2] = {-1, -1}, hand[2] = {-1, -1}, both = -1, a = -1;
    int moment = 0;
    float work_ms = 0, gpu_ms = 0;
    float buzz[2] = {0, 0}, off_cm[2] = {0, 0}, off_deg[2] = {0, 0}, speed = 0, up_speed = 0, touch_u = 0, touch_v = 0;
    bool unset[2] = {false, false}, touch = false, gliding = false;
    int character = -1, body_state = 0;
};
struct {
    float u = 0, v = 0;
} g_told_touch;             // where the phone's glass was last touched
int g_told_character = -1;  // whose model is drawn: its row in assets/roster/characters.txt
TraceNow g_tr;

void trace_fields(rec::Pack& p, const TraceNow& t) {
    const quest::FrameInfo& f = t.fi;
    const quest::Controls& c = f.controls;
    const MotionInput& in = t.in;
    const MotionEvents& e = t.mev;
    p.f32("t", static_cast<float>(t.now - log_start_seconds()));  // the log's own clock
    p.u16("frame_ms", static_cast<float>(f.frame_seconds * 1000.0), 500);
    p.u16("work_ms", t.work_ms, 500), p.u16("gpu_ms", t.gpu_ms, 500);
    p.pose("head", f.head);
    p.pose("left_grip", f.hand_grip[0]), p.pose("right_grip", f.hand_grip[1]);
    p.pose("left_aim", f.hand_aim[0]), p.pose("right_aim", f.hand_aim[1]);
    p.i16("floor", f.head_above_floor, 1000);
    p.axis("lx", c.left_x), p.axis("ly", c.left_y), p.axis("rx", c.right_x), p.axis("ry", c.right_y);
    p.pull("lt", c.left_trigger), p.pull("rt", c.right_trigger), p.pull("lg", c.left_grip), p.pull("rg", c.right_grip);
    p.bits("buttons", {{"a", c.a}, {"b", c.b}, {"x", c.x}, {"y", c.y}, {"menu", c.menu}, {"l_click", c.left_click}, {"r_click", c.right_click},
                       {"l_first", c.left_first_touch}, {"r_first", c.right_first_touch}, {"l_thumb", c.left_thumb_touch}, {"r_thumb", c.right_thumb_touch},
                       {"l_rest", c.left_rest_touch}, {"r_rest", c.right_rest_touch}, {"l_valid", f.hand_valid[0]}, {"r_valid", f.hand_valid[1]},
                       {"focused", f.focused}, {"render", f.should_render}, {"recentred", f.recentred}, {"views", f.views_valid},
                       {"l_stick", f.stick_active[0]}, {"r_stick", f.stick_active[1]}});
    p.bits("state", {{"noted", t.noted}, {"play", in.play}, {"menus", in.menus}, {"combat", in.combat}, {"fighting", in.fighting}, {"in_air", in.in_air},
                     {"swinging", in.swinging}, {"on_wall", in.on_wall}, {"climbing", in.climbing}, {"first_person", g_first_person},
                     {"game_cam", g_at_game_cam}, {"cutscene", g_cine_3d}, {"options", g_opts_shown}, {"phone", g_phone_held}, {"phone_right", g_phone_hand == 1},
                     {"a_prompt", in.a_prompt}, {"finisher", in.finisher_prompt}, {"tap_fast", in.tap_fast}, {"engage", in.engage}, {"fight_exit", in.fight_exit},
                     {"l_climb", in.climb_hand[0]}, {"r_climb", in.climb_hand[1]}, {"l_web", in.web_held[0]}, {"r_web", in.web_held[1]},
                     {"l_web_there", in.web_there[0]}, {"r_web_there", in.web_there[1]}, {"l_full", g_hand_full[0]}, {"r_full", g_hand_full[1]},
                     {"warp", g_warp_on}, {"gliding", t.gliding}, {"glass", t.touch}, {"l_arm_not", t.unset[0]}});  // (32: a group holds no more)
    p.bits("did", {{"l_punch", e.punched[0]}, {"r_punch", e.punched[1]}, {"l_counter", e.countered[0]}, {"r_counter", e.countered[1]},
                   {"l_thwip", e.thwipped[0]}, {"r_thwip", e.thwipped[1]}, {"l_tap", e.web_tap[0]}, {"r_tap", e.web_tap[1]}, {"l_tap_late", e.tap_late[0]},
                   {"r_tap_late", e.tap_late[1]}, {"l_shot", e.web_shot[0]}, {"r_shot", e.web_shot[1]}, {"l_pull", e.web_pulled[0]}, {"r_pull", e.web_pulled[1]},
                   {"l_let_go", e.web_let_go[0]}, {"r_let_go", e.web_let_go[1]}, {"l_take", e.web_take[0]}, {"r_take", e.web_take[1]},
                   {"dodge", e.dodged}, {"jump", e.a_jumped}, {"climb_jump", e.climb_jump}, {"snap_turn", e.snap_turn}, {"swing_on", e.swing_started},
                   {"swing_off", e.swing_ended}, {"finisher", e.finisher_by_punch}, {"l_mash", e.mash_tap[0]}, {"r_mash", e.mash_tap[1]}, {"x_down", e.x_down},
                   {"x_button", e.x_button}, {"b_button", e.b_button}, {"flip", e.flip != 0}});
    p.u8("flip", static_cast<unsigned>(e.flip));
    p.u8("lean_kept", static_cast<unsigned>(e.lean_kept));
    for (int h = 0; h < 2; h++) {
        const bool l = h == 0;
        p.u16(l ? "l_punch_peak" : "r_punch_peak", e.punch_peak[h], 1000), p.u16(l ? "l_stroke_peak" : "r_stroke_peak", e.stroke_peak[h], 1000);
        p.u16(l ? "l_pull_speed" : "r_pull_speed", e.pull_speed[h], 1000);
        p.i8(l ? "l_web_no" : "r_web_no", e.web_no[h]), p.i8(l ? "l_web_long" : "r_web_long", e.web_long[h]);
        const PhysWeb& w = g_phys[h];
        p.u8(l ? "l_rope" : "r_rope", static_cast<unsigned>(w.rope.state));
        p.place(l ? "l_rope_end" : "r_rope_end", w.rope.live() ? w.rope.end() : Vec3{}, 100);  // the room, cm
        p.i8(l ? "l_trig_owner" : "r_trig_owner", t.trig[h]), p.i8(l ? "l_grip_owner" : "r_grip_owner", t.grip[h]);
        p.i8(l ? "l_hand_owner" : "r_hand_owner", t.hand[h]);
    }
    p.i8("both_owner", t.both), p.i8("a_owner", t.a);
    p.pull("l_buzz", t.buzz[0]), p.pull("r_buzz", t.buzz[1]);  // what each hand was given this frame
    for (int h = 0; h < 2; h++) {  // his arm as drawn against the controller
        p.u8(h == 0 ? "l_off_cm" : "r_off_cm", static_cast<unsigned>(std::clamp(t.off_cm[h], 0.0f, 255.0f)));
        p.u8(h == 0 ? "l_off_deg" : "r_off_deg", static_cast<unsigned>(std::clamp(t.off_deg[h], 0.0f, 180.0f)));
    }
    p.pull("touch_u", t.touch_u), p.pull("touch_v", t.touch_v);
    p.i16("speed", t.speed, 100), p.i16("up_speed", t.up_speed, 100);
    p.u8("body_state", static_cast<unsigned>(std::max(0, t.body_state)));
    p.i8("character", t.character);
    float at[3] = {};
    const bool known = in.play && player_position(at);
    p.f32("game_x", known ? at[0] : 0), p.f32("game_y", known ? at[1] : 0), p.f32("game_z", known ? at[2] : 0);
    p.f32("camera_yaw", in.camera_yaw), p.f32("anchor_yaw", in.anchor_yaw), p.f32("own_minus_camera", in.own_minus_camera);
    p.u8("foes", static_cast<unsigned>(std::max(0, in.foe_n)));
    {  // 1.0.1 (item 99): the fight: what he did of its moves, the signs in view (vr/fight_play.inl), whom the ring is on, how far a heavy punch is held
        const FightPlay& s = g_signs;
        p.bits("fight_is", {{"on", g_c51.active}, {"gate", g_c51.gate}, {"danger", g_c51.danger_gate}, {"downed", in.downed}, {"dives", in.dives}, {"flies_at", g_fd.to >= 0},
                            {"combo_open", g_fm.combo}, {"l_ground", e.ground[0]}, {"r_ground", e.ground[1]}, {"slam", e.slam}, {"l_dive", e.dive[0]}, {"r_dive", e.dive[1]},
                            {"l_strike_back", e.counter_strike[0]}, {"r_strike_back", e.counter_strike[1]}, {"guard", e.guard}, {"l_swipe", e.swiped[0]}, {"r_swipe", e.swiped[1]},
                            {"r_arm_not", t.unset[1]}});
        p.pull("l_heavy", g_fm.charged[0]), p.pull("r_heavy", g_fm.charged[1]);
        p.u8("signs", static_cast<unsigned>(s.seen_n));
        const FightPlay::Seen none, &one = s.seen_n > 0 ? s.seen[0] : none, &two = s.seen_n > 1 ? s.seen[1] : none;
        p.f32("sign_on", static_cast<float>(one.enemy)), p.u8("sign_rank", static_cast<unsigned>(one.rank)), p.u8("sign_kind", static_cast<unsigned>(one.kind));
        p.f32("sign2_on", static_cast<float>(two.enemy)), p.u8("sign2_rank", static_cast<unsigned>(two.rank)), p.u8("sign2_kind", static_cast<unsigned>(two.kind));
        p.f32("ring_on", static_cast<float>(g_c51.active ? s.ring.id : -1));
    }
    {  // 1.0.1 (item 80): the glider and his bombs, as the frame's step left them
        const glider::Told g = swing_drive_state().glider;
        const glider::Ask& a = g_drive.glider;
        const auto real = [](float v) { return std::isfinite(v) ? std::clamp(v, -300.0f, 300.0f) : 0.0f; };
        p.u8("glider", static_cast<unsigned>(g.where)), p.u8("glider_why", static_cast<unsigned>(g.why));
        p.i16("glider_vx", real(g.v.x), 100), p.i16("glider_vy", real(g.v.y), 100), p.i16("glider_vz", real(g.v.z), 100);
        p.i16("glider_nx", g.nose.x, 1000), p.i16("glider_ny", g.nose.y, 1000), p.i16("glider_nz", g.nose.z, 1000);
        p.i16("glider_off", std::min(300.0f, real(quest::length(g.off))), 100), p.i16("glider_turn", real(g.turn), 1000);
        p.i16("glider_bank", g.bank, 1000), p.i16("glider_tip", g.tip, 1000), p.pull("glider_push", g.push), p.i16("glider_high", real(g.height), 100);
        p.i16("glider_lift", g.lift, 1000), p.i16("glider_lean", a.lean, 1000), p.pull("glider_crouch", a.crouch);
        p.i16("look_x", a.look[0], 1000), p.i16("look_y", a.look[1], 1000), p.i16("look_z", a.look[2], 1000);
        p.bits("glider_is", {{"boost", a.boost}, {"jump", g.jump}, {"caught", g.caught}, {"body", a.body}, {"l_bomb", g_gf.held[0] >= 0}, {"r_bomb", g_gf.held[1] >= 0},
                             {"l_bag", g_bomb_near[0]}, {"r_bag", g_bomb_near[1]}});
        int flies = 0;
        for (const glider_arms::Bomb& b : g_gf.bomb) flies += b.is == glider_arms::Bomb::kFlies || b.is == glider_arms::Bomb::kLit ? 1 : 0;
        p.u8("bombs", static_cast<unsigned>(flies));
    }
    {  // 1.0.1 (items 62, 78, 79): the powers, the pistol, who is frightened, fooled or made by the Spawn page, the cheats that are On
        const PowersGlue& w = g_powers;
        const auto count = [](int n) { return static_cast<unsigned>(std::clamp(n, 0, 255)); };
        p.bits("power_is", {{"may", w.may}, {"splat", w.lands.on}, {"tie", w.ties.on}, {"strike", w.zip_struck}, {"super_jump", w.jumping},
                            {"jump_left", w.jump_left}, {"l_web_held", w.tap_held[0]}, {"r_web_held", w.tap_held[1]}});
        const MixGlue& mix = g_mix;  // (item 89b: what each hand sends out, his flight, his shield, his super speed)
        const auto has = [&](int h) { return static_cast<int>(mix.has[h]); };
        p.i8("l_power", has(0)), p.i8("r_power", has(1));
        p.bits("mix_is", {{"flies", g_flies}, {"shield", cheats::shield_up()}, {"l_shield", g_mix_body.shield[0].up}, {"r_shield", g_mix_body.shield[1].up}, {"l_stream", mix.out[0].streams}, {"r_stream", mix.out[1].streams},
                          {"l_holds", mix.out[0].in_hand}, {"r_holds", mix.out[1].in_hand}, {"l_hot", mix.hand[0].hot}, {"r_hot", mix.hand[1].hot}, {"super", sprint_super()}});
        p.i16("fly_x", g_drive.flight.want[0], 100), p.i16("fly_y", g_drive.flight.want[1], 100), p.i16("fly_z", g_drive.flight.want[2], 100);
        p.bits("pistol_is", {{"l_near", g_pistol_near[0]}, {"r_near", g_pistol_near[1]}, {"l_in", g_pistol_in[0]}, {"r_in", g_pistol_in[1]}});
        const spawn::State made = spawn::state();
        p.u8("spawned", count(made.here)), p.u8("spawn_coming", count(made.coming)), p.u8("spawn_beaten", count(made.beaten));
        p.u8("frightened", count(people_hold::frightened())), p.u8("fooled", count(people_hold::fooled()));
        p.bits("cheat_is", {{"health", g_settings.cheat_health}, {"one_hit", g_settings.cheat_one_hit}, {"still", g_settings.cheat_still},
                            {"swing", g_settings.cheat_swing}, {"light", g_settings.cheat_light}, {"infinite", g_settings.cheat_infinite}});
    }
    p.u8("moment", static_cast<unsigned>(std::min(255, t.moment)));
}

// A moment: by him or by the port itself (`why` plain words). Returns its number, 0: not taken (too many, too soon).
int g_moment_n = 0;
int moment(bool his, const char* why, double now) {
    if (!(his ? g_moments.his() : g_moments.own(now))) return 0;
    g_tr.moment = ++g_moment_n;
    float at[3] = {};
    const bool known = player_position(at);
    const MotionInput& in = g_tr.in;
    LOGI("vr: 1.0.1 MOMENT %d %s: %s | %s%s%s%s%s%s%s | at %.0f %.0f %.0f%s | head %.2f m over the floor | %s person | webs %d %d | phone %s | frame %.1f ms, work %.1f, gpu %.1f",
         g_moment_n, his ? "MARKED BY HIM" : "seen by the port", why, in.play ? "play" : "no play", in.menus ? ", a menu" : "", in.fighting ? ", a fight" : "",
         in.in_air ? ", in the air" : "", in.swinging ? ", swinging" : "", in.on_wall ? ", on a wall" : "", g_cine_3d ? ", a cutscene" : "", at[0], at[1], at[2],
         known ? "" : " (not read)", g_tr.fi.head_above_floor, g_first_person ? "first" : "third", static_cast<int>(g_phys[0].rope.state),
         static_cast<int>(g_phys[1].rope.state), g_phone_held ? "out" : "away", g_tr.fi.frame_seconds * 1000.0, g_tr.work_ms, g_tr.gpu_ms);
    return g_moment_n;
}
const std::string& run_stamp() {  // this run's, in its files' names
    static const std::string s_run = [] {
        char run[32] = "run";
        const time_t t = time(nullptr);
        strftime(run, sizeof run, "%Y%m%d_%H%M%S", localtime(&t));
        return std::string(run);
    }();
    return s_run;
}
// ... with both eyes' last whole picture (as they were before the menu he marks it from): files vr_moment_<run>_<n>_<L|R>.rgba, written by
// a thread of its own; the log's export makes pictures of them.
void moment_pictures(int n) {
    if (n <= 0 || !g_snap_valid || g_snap_w <= 0 || g_snap_h <= 0) return;
    for (int e = 0; e < 2; e++) {
        auto px = std::make_shared<std::vector<unsigned char>>(static_cast<size_t>(g_snap_w) * static_cast<size_t>(g_snap_h) * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, g_snap_fbo[e]);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, g_snap_w, g_snap_h, GL_RGBA, GL_UNSIGNED_BYTE, px->data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const std::string path = std::string(log_folder() != nullptr ? log_folder() : ".") + "/" + rec::moment_file(run_stamp(), n, e);
        const std::int32_t size[2] = {g_snap_w, g_snap_h};
        std::thread([px, path, size] {
            FILE* f = std::fopen(path.c_str(), "wb");
            bool whole = f != nullptr && std::fwrite(size, 4, 2, f) == 2 && std::fwrite(px->data(), 1, px->size(), f) == px->size();
            if (f != nullptr) whole = std::fclose(f) == 0 && whole;
            if (!whole) LOGW("vr: 1.0.1 recorder: %s could not be written whole (the storage is full?)", path.c_str());
        }).detach();
    }
    LOGI("vr: 1.0.1 MOMENT %d: both eyes' pictures kept (%d x %d each)", n, g_snap_w, g_snap_h);
}

void trace_begin(const quest::FrameInfo& fi, double now) {
    static bool s_tried = false, s_full_told = false;
    static std::vector<unsigned char> s_bytes;
    static double s_line = 0, s_cost = 0;
    static long s_frames = 0;
    const auto from = std::chrono::steady_clock::now();
    if (!g_settings.test_recorder) {
        if (g_trace.on()) {
            LOGI("vr: 1.0.1 recorder: Off now (option test_recorder); %.1f MB written", static_cast<double>(g_trace.bytes()) / 1048576.0);
            g_trace.stop();
            s_tried = false;
        }
        g_tr.any = false;
        return;
    }
    if (!g_trace.on() && !s_tried) {
        s_tried = true;
        const char* folder = log_folder();
        std::string head = "app " + std::string(TASM2VR_VERSION) + "\n";
        rec::Pack tell(nullptr, &head);
        trace_fields(tell, g_tr);
        static int s_times = 0;  // (put Off and On again: a second file beside the first)
        std::string run = run_stamp();
        if (s_times++ > 0) {
            char again[32] = "run";
            const time_t t = time(nullptr);
            strftime(again, sizeof again, "%Y%m%d_%H%M%S", localtime(&t));
            run = again;
        }
        const int gone = folder != nullptr ? rec::forget_old(folder, rec::kRunsKept - 1) : 0;
        if (folder != nullptr && g_trace.start(folder, run, head)) {
            crash::set_last_words([] { g_trace.last_words(); });
            LOGI("vr: 1.0.1 recorder: every frame's head, hands, buttons and state into %s (older ones let go: %d)", g_trace.path().c_str(), gone);
        } else {
            LOGW("vr: 1.0.1 recorder: its file cannot be made in %s: this run has the log's words alone", folder != nullptr ? folder : "(no folder)");
        }
    }
    if (g_tr.any) {  // (what the frame's drawing said after the motion)
        for (int h = 0; h < 2; h++) {
            g_tr.buzz[h] = std::clamp(g_feels.now[h], 0.0f, 1.0f), g_tr.off_cm[h] = g_hand_off[h].cm, g_tr.off_deg[h] = g_hand_off[h].deg;
            g_tr.unset[h] = g_first_person && g_hand_off[h].unset > 0;
        }
        g_tr.touch = g_phone_finger && g_phone_held, g_tr.touch_u = std::clamp(g_told_touch.u, 0.0f, 1.0f), g_tr.touch_v = std::clamp(g_told_touch.v, 0.0f, 1.0f);
        g_tr.gliding = g_gliding, g_tr.speed = g_body_hspeed, g_tr.up_speed = g_body_vspeed, g_tr.body_state = static_cast<int>(g_body_state);
        g_tr.character = g_told_character;
    }
    g_feels.now[0] = g_feels.now[1] = 0;
    const bool writes = g_trace.on() && g_tr.any;
    const int written = writes ? g_tr.moment : 0;
    if (writes) {
        s_bytes.clear();
        rec::Pack put(&s_bytes, nullptr);
        trace_fields(put, g_tr);
        g_trace.frame(s_bytes);
        s_frames++;
        if (g_trace.full() && !s_full_told) {
            s_full_told = true;
            LOGW("vr: 1.0.1 recorder: the run's file is full (%ld MB): the log's words alone from here", rec::kMostBytes >> 20);
        }
    }
    // (a frame far too long while he plays, no loading, no menu: seen by the port itself)
    if (g_tr.any && g_tr.noted && g_tr.in.play && !g_tr.in.menus && !g_cine_3d && now - g_tr.now > 0.075 && now - g_tr.now < 3.0) {
        char why[96];
        std::snprintf(why, sizeof why, "a frame of %.0f ms (the port's own work %.1f ms)", (now - g_tr.now) * 1000.0, g_tr.work_ms);
        moment(false, why, now);
    }
    const int marked = g_tr.moment;
    g_tr = TraceNow{};
    g_tr.any = true, g_tr.fi = fi, g_tr.now = now;
    g_tr.moment = marked != written ? marked : 0;  // (one of the port's own just now: the next frame's)
    g_tr.work_ms = static_cast<float>(g_headset->last_work_seconds() * 1000.0), g_tr.gpu_ms = static_cast<float>(g_headset->last_gpu_ms());
    s_cost += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    if (now - s_line > 60) {
        if (s_line > 0 && s_frames > 0) {
            LOGI("vr: 1.0.1 recorder over 60 s: %ld frames, %.1f MB so far, %.3f ms a frame, %ld left out, %ld bytes the storage refused, moments %d his, %d the port's, %d more not taken", s_frames,
                 static_cast<double>(g_trace.bytes()) / 1048576.0, s_cost / static_cast<double>(s_frames), g_trace.lost(), g_trace.unwritten(), g_moments.by_him, g_moments.by_port, g_moments.left_out);
        }
        s_line = now, s_cost = 0, s_frames = 0;
    }
}

void trace_note(const MotionInput& in, const MotionEvents& mev) {
    if (!g_settings.test_recorder) return;
    TraceNow& t = g_tr;
    t.noted = true;
    t.in = in, t.mev = mev;
    t.in.fi = nullptr, t.in.foes = nullptr;  // (theirs are gone by the time it is written)
    for (int h = 0; h < 2; h++) {
        t.trig[h] = static_cast<signed char>(claims::winner(claims::kTrigger, g_claims.want[h]));
        t.grip[h] = static_cast<signed char>(claims::winner(claims::kGrip, g_claims.want[h]));
        t.hand[h] = static_cast<signed char>(claims::winner(claims::kHand, g_claims.want[h]));
    }
    t.both = static_cast<signed char>(claims::winner(claims::kBoth, g_claims.want[2]));
    t.a = static_cast<signed char>(claims::winner(claims::kButtonA, g_claims.want[2]));
}
