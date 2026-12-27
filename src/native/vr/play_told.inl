// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 88): play in plain words, inside tasm2vr.cpp after recorder_play.inl; its parts are vr/play_log.h's.
// play_told, once a frame after the motion: each swing, each time in the air, each pull of a trigger in a fight, each try that became
// nothing, an arm off its controller, a sound late or twice: a line at once, so many a minute; every 10 s the buzzes and sounds.
// Every frame's numbers behind them are in the recording (recorder_play.inl).
const char* told_state(int s) {
    return s == kMoveStanding ? "standing" : s == kMoveRunning ? "running" : s == kMoveAir ? "in the air" : s == kMoveWall ? "on a wall" : s == kMoveSwinging ? "swinging" : "another state";
}
const char* const kHandWord[2] = {"left", "right"};

// (tasm2vr.cpp: his web leaves his hand) its sound, and how long after his trigger
void shot_told(int h, const char* sound, double now) {
    static playlog::Cap s_cap{30};
    if (!s_cap.take(now)) return;
    const double after = g_trigger_at[h] > 0 ? (now - g_trigger_at[h]) * 1000.0 : -1.0;
    LOGI("vr: 1.0.1 web shot (%s): %.0f ms after the trigger, its sound %s; %s, %.0f m/s; %ld lines left out", kHandWord[h], after, sound, told_state(g_body_state),
         static_cast<double>(std::hypot(g_body_hspeed, g_body_vspeed)), s_cap.gone());
}

// (tasm2vr.cpp phone_screen_frame) a touch of the glass, and what the phone made of it (PhoneUi.java's own line: vr_android.txt)
void phone_touch_told(bool down, float u, float v, int finger, bool on, int nav, int answer, double now) {
    static bool s_down = false;
    static double s_at = -1, s_up = -100;
    static float s_u = 0, s_v = 0;
    static playlog::Cap s_cap{40};
    g_told_touch.u = u, g_told_touch.v = v;
    if (down && !s_down) {
        s_at = now, s_u = u, s_v = v;
    } else if (!down && s_down && s_cap.take(now)) {
        LOGI("vr: 1.0.1 phone touch: the %s hand's %s, %.2f s after the one before, held %.0f ms, at %.2f %.2f, moved %.3f %.3f: the phone answered %s%s; his hand %.1f m/s; %ld lines left out",
             kHandWord[finger], on || g_phone_finger ? "finger" : "finger or pointer", s_at - s_up, (now - s_at) * 1000.0, s_u, s_v, u - s_u, v - s_v,
             (answer & kPhClick) != 0 ? "a tap" : "nothing", nav != 0 ? " (the stick or a button too)" : "", static_cast<double>(g_hand_speed[finger].speed()), s_cap.gone());
    }
    if (!down && s_down) s_up = now;
    s_down = down;
}

void told_near_misses(const MotionInput& in, const MotionEvents& mev, double now) {
    static playlog::Try s_punch[2], s_zip[2], s_dodge, s_wide;
    static playlog::Cap s_cp{30}, s_cz{30}, s_cd{20}, s_cg{20};
    const bool fight = in.fighting || in.combat;
    static playlog::Cap s_ct{40};
    static playlog::Cap s_cs{40};
    for (int h = 0; h < 2; h++) if (mev.punched[h] && mev.swiped[h] && s_cs.take(now)) {  // (item 89c)
        LOGI("vr: 1.0.1 an open hand's swipe counted as a blow (%s hand, %.1f m/s, %s, %d enemies near; Open-hand swipes %d); %ld lines left out", kHandWord[h], static_cast<double>(mev.punch_peak[h]),
             mev.contact_punch[h] ? "it met him" : "in the air", in.body_count, g_settings.hand_swipes, s_cs.gone());
    }
    for (int h = 0; h < 2; h++) if (mev.missed[h] && s_ct.take(now)) {  // (item 79, option punch_touch)
        LOGI("vr: 1.0.1 a punch that met nobody (%s hand, %.1f m/s, %d enemies near): no attack (Only punches that touch); %ld lines left out", kHandWord[h], static_cast<double>(mev.stroke_peak[h]), in.body_count, s_ct.gone());
    }
    for (int h = 0; h < 2; h++) {
        const auto& n = mev.near_punch[h];
        if (s_punch[h].step(now, n.on, mev.punched[h] || mev.carried[h] || mev.countered[h] || mev.mash_tap[h], std::min(1.0f, n.speed / std::max(0.1f, g_settings.punch_speed)), n.speed,
                            n.travel, n.why) && s_cp.take(now)) {
            const playlog::Try& t = s_punch[h];
            LOGI("vr: 1.0.1 no punch (%s hand): %.1f of %.1f m/s, %.0f cm%s%s%s%s%s%s; %ld lines left out", kHandWord[h], t.a, g_settings.punch_speed, t.b * 100.0f,
                 t.why & 1 ? ", not drawn back since the last" : "", t.why & 2 ? ", too short" : "", t.why & 4 ? ", too slow" : "", t.why & 8 ? ", the hand just found" : "",
                 t.why & 16 ? ", along the body" : "", t.why & 32 ? ", carried by the body" : "", s_cp.gone());
        }
        static double s_last[2] = {-10, -10};
        const Yank& y = g_yank[h];
        const bool zipped = y.last != s_last[h] || (g_look_given.on && now - g_look_given.at < 0.3);
        s_last[h] = y.last;
        const float share = std::min(y.travel / kYankTravel, y.peak / kYankSpeed);
        const int why = (y.travel < kYankTravel ? 1 : 0) | (y.peak < kYankSpeed ? 2 : 0) | (now - y.last < kYankRest ? 4 : 0) |
                        (g_phys[h].rope.holding() && y.begun < yank_from(g_phys[h].rope.held_at) ? 8 : 0);
        const bool pulls = y.travel > 0 && y.travel >= 0.5f * kYankTravel && y.peak >= 0.5f * kYankSpeed;
        if (s_zip[h].step(now, pulls && g_phys[h].rope.holding(), zipped || !g_settings.swing_zip, std::min(1.0f, share), y.travel, y.peak, why) && s_cz.take(now)) {
            const playlog::Try& t = s_zip[h];
            LOGI("vr: 1.0.1 no zip (%s hand's pull): %.0f of %.0f cm, %.1f of %.1f m/s%s%s; %s; %ld lines left out", kHandWord[h], t.a * 100.0f, kYankTravel * 100.0f, t.b, kYankSpeed,
                 t.why & 4 ? ", this web zipped just now" : "", t.why & 8 ? ", begun as the web caught" : "", told_state(g_body_state), s_cz.gone());
        }
    }
    if (s_dodge.step(now, fight && mev.near_dodge >= 0.65f && !mev.dodged, mev.dodged, std::min(1.0f, mev.near_dodge), mev.near_dodge, 0, mev.lean_kept) && s_cd.take(now)) {
        LOGI("vr: 1.0.1 no dodge: a lean of %.0f %% of the speed it needs%s; %ld lines left out", s_dodge.a * 100.0f,
             s_dodge.why == 1 ? ", the body coming back from a blow" : s_dodge.why == 2 ? ", right after his own blow" : "", s_cd.gone());
    }
    // the glide: both hands were down at his sides in the air, then went out, and nothing
    static double s_low = -10;
    const claims::BodyNow& b = g_claims_body;
    const claims::Place &l = b.hand[0].at, &r = b.hand[1].at;
    if (b.air && l.up <= -0.30f && r.up <= -0.30f && std::fabs(l.side) < 0.5f && std::fabs(r.side) < 0.5f) s_low = now;
    const float out = std::min(-l.side, r.side) / claims::GlideStart::kWide;
    const bool caped = g_grapple && g_settings.cape_glide;
    const bool wide = g_settings.glide && !caped && b.air && b.hand[0].valid && b.hand[1].valid && now - s_low < 1.5 && now - s_low > 0.05 && out > 0.6f;
    const int why = (b.fight ? 1 : 0) | (b.sign ? 2 : 0) | (b.wall < claims::GlideStart::kWallNear ? 4 : 0) | (b.hand[0].easy() && b.hand[1].easy() ? 0 : 8) |
                    (now - s_low > claims::GlideStart::kWithin ? 16 : 0) | (std::max(l.up, r.up) > claims::GlideStart::kWideHigh || std::min(l.up, r.up) < claims::GlideStart::kWideLow ? 32 : 0);
    if (s_wide.step(now, wide && !g_gliding, g_gliding, std::min(1.0f, out), out, std::max(l.up, r.up), why) && s_cg.take(now)) {
        LOGI("vr: 1.0.1 no glide: his arms %.0f %% of the way out%s%s%s%s%s%s; %ld lines left out", s_wide.a * 100.0f, s_wide.why & 1 ? ", a fight" : "",
             s_wide.why & 2 ? ", the game asks for something" : "", s_wide.why & 4 ? ", a wall near" : "", s_wide.why & 8 ? ", a hand not empty" : "",
             s_wide.why & 16 ? ", too long after they were down" : "", s_wide.why & 32 ? ", not at shoulder height" : "", s_cg.gone());
    }
    // ... on his cape (item 104): both fists shut in the air and his arms well on their way out, or out and the fists not shut, and nothing
    static playlog::Try s_wings;
    static playlog::Cap s_cw{30};
    static double s_air = -1;
    if (!b.air) s_air = -1;
    else if (s_air < 0) s_air = now;
    using Cape = claims::CapeStart;
    const float reach = std::clamp(0.40f * (g_settings.body_eye > 1.0f ? g_settings.body_eye : 1.68f) + 0.02f, 0.55f, 0.85f);
    const float share = std::min(-l.side, r.side) / Cape::width(reach);
    const bool shut = b.hand[0].grip > claims::kGripOpen && b.hand[1].grip > claims::kGripOpen;
    const bool meant = caped && s_air >= 0 && b.hand[0].valid && b.hand[1].valid && share > (shut ? 0.6f : 0.95f) && std::max(l.up, r.up) < 0.6f && std::min(l.up, r.up) > -0.45f;
    if (s_wings.step(now, meant && !g_gliding, g_gliding, std::min(1.0f, share), share, shut ? 1.0f : 0.0f, Cape::no(b, reach, now - s_air) | (g_first_person ? 0 : 4096)) && s_cw.take(now)) {
        const int w = s_wings.why;
        LOGI("vr: 1.0.1 no cape glide: his arms %.0f %% of the way out, fists %s%s%s%s%s%s%s%s%s%s%s; %ld lines left out", s_wings.a * 100.0f, s_wings.b > 0.5f ? "shut" : "NOT both shut", w & Cape::kNoFight ? ", a fight" : "",
             w & Cape::kNoSign ? ", the game asks for something" : "", w & Cape::kNoWall ? ", a wall near" : "", w & Cape::kNoTrigger ? ", a trigger pulled" : "", w & Cape::kNoHigh ? ", not at shoulder height" : "",
             w & Cape::kNoWide ? ", not wide enough" : "", w & Cape::kNoFall ? ", hardly off the ground" : "", w & Cape::kNoHand ? ", a hand not free or not seen" : "", w & Cape::kNoFast ? ", a hand still thrown" : "",
             w & 4096 ? ", third person" : "", s_cw.gone());
    }
}

// Each pull of a trigger in a fight: what it became
void told_triggers(const MotionInput& in, const MotionEvents& mev, const quest::FrameInfo& fi, double now) {
    static struct {
        bool down = false, fight = false;
        double at = -1, up = -1;
        int became = 0, no = 0, foes = 0, hold = 0;  // became: 1 tap, 2 tap late, 4 a hold, 8 the long web, 16 a web of the swing, 32 taken hold of a web, 64 somebody on it
    } s[2];
    static playlog::Cap s_cap{40};
    for (int h = 0; h < 2; h++) {
        auto& t = s[h];
        const float v = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        const bool down = t.down ? v > 0.35f : v > 0.55f;
        if (down && !t.down) t.at = now, t.up = -1, t.became = t.no = t.hold = 0, t.fight = in.fighting, t.foes = in.foe_n, g_trigger_at[h] = now;
        if (!down && t.down) t.up = now;
        t.down = down;
        if (t.at < 0) continue;
        t.became |= (mev.web_tap[h] ? 1 : 0) | (mev.tap_late[h] ? 2 : 0) | (mev.tap_held[h] ? 4 : 0) | (mev.web_long[h] ? 8 : 0) | (mev.web_shot[h] ? 16 : 0) | (mev.web_take[h] ? 32 : 0);
        if (mev.web_no[h] != 0) t.no = mev.web_no[h];
        if (mev.hold_no[h] != 0) t.hold = mev.hold_no[h];
        if (people_hold::view(h).how == people_hold::kLine) t.became |= 64;
        if (t.up < 0 || now - t.up < 0.15) continue;  // (what it became may come a moment after)
        if (t.fight && s_cap.take(now)) {
            LOGI("vr: 1.0.1 a trigger in a fight (%s, held %.0f ms, %d enemies near): %s%s%s%s%s%s%s%s%s%s%s%s; %ld lines left out", kHandWord[h], (t.up - t.at) * 1000.0, t.foes,
                 t.became & 1 ? "a web shot " : "", t.became & 2 ? "(let go of a long web at once) " : "", t.became & 4 ? "a hold " : "", t.became & 8 ? "the long web " : "",
                 t.became & 16 ? "a web to swing " : "", t.became & 32 ? "took hold of a web " : "", t.became & 64 ? "somebody on his web " : "", t.became == 0 ? "NOTHING " : "",
                 t.no != 0 ? web_taps::why_text(t.no) : "", t.hold != 0 ? "(the hold: " : "", web_hold::no_long(t.hold), t.hold != 0 ? ")" : "", s_cap.gone());
        }
        t.at = -1;
    }
}

void told_moves(const MotionInput& in, const MotionEvents& mev, double now) {
    static playlog::Swing s_swing;
    static double s_let_go[2] = {-10, -10};
    static playlog::Cap s_cs{30}, s_ca{20}, s_cc{20};
    float at[3] = {};
    const float up = player_position(at) ? at[g_up_axis] * static_cast<float>(g_up_sign) / std::max(1.0f, static_cast<float>(g_settings.world_scale)) : NAN;
    const DriveState d = swing_drive_state();
    const float speed = d.riding ? d.speed : std::hypot(g_body_hspeed, g_body_vspeed);
    float rope = 0;
    int which = 0;
    for (int h = 0; h < 2; h++) {
        if (mev.web_let_go[h]) s_let_go[h] = now;
        if (!g_phys[h].rope.holding()) continue;
        which |= 1 << h;
        const float l = g_frame_hands_valid && g_frame_hand[h].valid ? quest::length(g_phys[h].rope.end() - g_frame_hand[h].grip.position) : 0.0f;
        rope = rope > 0 ? std::min(rope, l) : l;
    }
    if (s_swing.step(in.play && g_body_state == kMoveSwinging, now, speed, up, rope, which) && s_cs.take(now)) {
        const playlog::Swing& s = s_swing;
        const char* how = now - std::max(s_let_go[0], s_let_go[1]) < 0.25 ? "he let go" : !in.play ? "no play" : which != 0 ? "a web still held" : "not by his trigger";
        LOGI("vr: 1.0.1 swing: %.1f s by the %s web%s, in at %.1f m/s, out at %.1f, fastest %.1f, down %.1f m and up %.1f, rope %.1f m (%.1f at its shortest); %s, then %s; %ld lines left out",
             now - s.from, s.hands == 3 ? "left and right" : s.hands == 2 ? "right" : s.hands == 1 ? "left" : "game's", s.hands == 3 ? "s" : "", s.in, s.last, s.fastest, s.start - s.low,
             s.high - s.low, s.rope, s.shortest < 1e8f ? s.shortest : 0.0f, how, told_state(g_body_state), s_cs.gone());
    }
    // a time in the air
    static int s_state = -1;
    static double s_air = -1;
    static int s_from = -1;
    static float s_in = 0, s_down = 0, s_height = 0, s_top = 0;
    if (g_body_state != s_state) {
        if (g_body_state == kMoveAir) {
            s_air = now, s_from = s_state, s_in = speed, s_height = s_top = up, s_down = 0;
        } else if (s_state == kMoveAir && s_air > 0 && now - s_air > 0.35 && in.play && s_ca.take(now)) {
            LOGI("vr: 1.0.1 air: %.1f s from %s at %.1f m/s, up %.1f m, then down %.1f, fastest down %.1f m/s, then %s%s; %ld lines left out", now - s_air, told_state(s_from), s_in,
                 std::isfinite(s_top - s_height) ? s_top - s_height : 0.0f, std::isfinite(s_top - up) ? s_top - up : 0.0f, -s_down, told_state(g_body_state),
                 mev.climb_jump ? " (a climb's jump)" : "", s_ca.gone());
        }
        s_state = g_body_state;
    }
    if (g_body_state == kMoveAir) {
        s_down = std::min(s_down, g_body_vspeed);
        if (std::isfinite(up)) s_top = std::isfinite(s_top) ? std::max(s_top, up) : up;
    }
    // a grip closed at a surface that took no hold: which of the reasons just counted (climbing's own 10 s line)
    static long s_was[6] = {};
    const long no[6] = {g_cl.no_fight, g_cl.no_web, g_cl.no_phone, g_cl.no_off, g_cl.no_floor, g_cl.no_touch};
    static const char* const kNo[6] = {"a fight", "that hand's web", "the phone in it", "climbing is off", "a floor, not a wall", "the game found nothing to hold"};
    for (int i = 0; i < 6; i++) {
        if (no[i] > s_was[i] && s_cc.take(now)) {
            LOGI("vr: 1.0.1 no hold: %s; his palms %.0f and %.0f cm from a surface, %s; %ld lines left out", kNo[i], g_climb[0].palm_off >= 0 ? g_climb[0].palm_off * 100.0f : -1.0f,
                 g_climb[1].palm_off >= 0 ? g_climb[1].palm_off * 100.0f : -1.0f, told_state(g_body_state), s_cc.gone());
        }
        s_was[i] = no[i];
    }
}

// His arms as drawn against his controllers (the frame before's drawing): off, or not posed at all, at once
void told_arms(const MotionInput& in, double now, long* off) {
    static playlog::Cap s_cap[2] = {{6}, {6}}, s_cu[2] = {{4}, {4}};
    static double s_since[2] = {-1, -1};
    static bool s_told[2] = {false, false};
    for (int h = 0; h < 2; h++) {
        const HandOff& o = g_hand_off[h];
        const bool see = in.play && !in.menus && g_first_person && g_frame_hands_valid && g_frame_hand[h].valid;
        const bool far = see && o.unset == 0 && (o.cm > 6.0f || o.deg > 25.0f);
        off[h] += far ? 1 : 0;
        if (far && s_since[h] < 0) s_since[h] = now;
        if (!far) s_since[h] = -1, s_told[h] = false;
        if (far && !s_told[h] && now - s_since[h] > 0.10 && s_cap[h].take(now)) {
            s_told[h] = true;
            LOGI("vr: 1.0.1 his %s arm is off his controller: %.1f cm, %.0f deg; %s, his hand %.1f m/s, a hold %d, a web %d, the phone %d, held things %d, character %d; %ld lines left out",
                 kHandWord[h], o.cm, o.deg, told_state(g_body_state), static_cast<double>(g_hand_speed[h].speed()), climb_held(h) ? 1 : 0, g_phys[h].rope.live() ? 1 : 0,
                 g_phone_held && g_phone_hand == h ? 1 : 0, g_hand_full[h] ? 1 : 0, g_told_character, s_cap[h].gone());
        }
        if (see && o.unset == 36 && s_cu[h].take(now)) {
            LOGW("vr: 1.0.1 his %s arm has not followed for 36 frames (not posed): %s, character %d", kHandWord[h], told_state(g_body_state), g_told_character);
        }
    }
}

// The rest: the mask not taken, his height and view, the comfort's parts, how soon a character is there, what the renderer counted
void told_rest(const MotionInput& in, const MotionEvents& mev, const quest::FrameInfo& fi, double now) {
    static playlog::Cap s_mask{10}, s_view{10};
    static long s_fight = 0, s_fast = 0, s_other = 0;
    const char* why = g_mask.refused_fight != s_fight ? "a fight" : g_mask.refused_fast != s_fast ? "the hand came too fast" : g_mask.refused_other != s_other ? "the hand has something else" : nullptr;
    s_fight = g_mask.refused_fight, s_fast = g_mask.refused_fast, s_other = g_mask.refused_other;
    if (why != nullptr && s_mask.take(now)) {
        LOGI("vr: 1.0.1 mask: a grip at it did not take it: %s (hands %.1f and %.1f m/s)", why, static_cast<double>(g_hand_speed[0].speed()), static_cast<double>(g_hand_speed[1].speed()));
    }
    // his height and view: what he chose and where his eyes are, at a change that has stood a second
    struct View {
        float raise, ahead, scale;
        bool first;
        bool operator==(const View&) const = default;
    };
    static View s_said{-99, 0, 0, false}, s_was = s_said;
    static double s_same = 0;
    const View v{g_settings.eye_raise, g_settings.view_forward, g_settings.world_scale, g_first_person};
    if (!(v == s_was)) s_was = v, s_same = now;
    if (in.play && !in.menus && !(v == s_said) && now - s_same > 1.0 && s_view.take(now)) {
        s_said = v;
        LOGI("vr: 1.0.1 height and view: %s, his eyes %.2f m over his floor, raised %+.2f, %.2f ahead, %.1f units a metre, character %d", v.first ? "first person" : "third person",
             static_cast<double>(fi.head.position.y), static_cast<double>(v.raise), static_cast<double>(v.ahead), static_cast<double>(v.scale), g_told_character);
    }
    // a character: how long till he stood there, or that he does not
    static int s_who = -2;
    static double s_from = 0;
    static bool s_done = true;
    if (g_told_character != s_who) s_who = g_told_character, s_from = now, s_done = false;
    if (const chars::Character* c = chars::drawn(); !s_done && c != nullptr) {
        const glx::CharacterStatus st = glx::character_status();
        const int model = c->himself() ? -1 : std::atoi(c->model.c_str() + 1);
        if (st.shown == model) {
            s_done = true;
            LOGI("vr: 1.0.1 character %s: ready %.1f s after he was chosen", c->key.c_str(), now - s_from);
        } else if (now - s_from > 8.0) {
            s_done = true;
            LOGW("vr: 1.0.1 character %s: still not there after 8 s: model %d is asked for, %d is drawn, %d refused by the headset", c->key.c_str(), model, st.shown, st.failed);
        }
    }
    static double s_line = 0;
    static long s_vig = 0, s_snaps = 0, s_third = 0, s_frames = 0;
    static float s_most = 0;
    s_frames++, s_vig += g_vignette > 0.02f ? 1 : 0, s_most = std::max(s_most, g_vignette), s_snaps += mev.snap_turn ? 1 : 0, s_third += in.play && !g_first_person ? 1 : 0;
    if (now - s_line < 10.0) return;
    s_line = now;
    if (s_vig + s_snaps + s_third > 0) {
        LOGI("vr: 1.0.1 comfort over 10 s: of %ld frames the vignette in %ld (%.0f %% at most), %ld snap turns, third person in %ld", s_frames, s_vig, static_cast<double>(s_most) * 100.0, s_snaps, s_third);
    }
    s_vig = s_snaps = s_third = s_frames = 0, s_most = 0;
    glx::GlTold& g = glx::g_gl_told;
    const long quads = g.quads.exchange(0), errors = g.errors.exchange(0), night = g.night.exchange(0), webs = g.webs.exchange(0);
    if (quads + errors + night + webs > 0) {
        logf(errors > 0 ? kWarn : kInfo, "gl: 1.0.1 over 10 s: the chip refused %ld times (last 0x%x), %ld interface pictures left out (their texture gone), the night given to programs %ld times, the game's webs painted %ld times",
             errors, g.error.load(), quads, night, webs);
    }
}

void play_told(const MotionInput& in, const MotionEvents& mev, const quest::FrameInfo& fi, double now) {
    static double s_line = 0, s_names = 0;
    static long s_off[2] = {0, 0}, s_twice = 0;
    // whose model is drawn
    static const chars::Character* s_drawn = nullptr;
    if (const chars::Character* c = chars::drawn(); c != s_drawn) {
        s_drawn = c;
        const auto& rows = chars::table().rows;
        g_told_character = c != nullptr && !rows.empty() && c >= rows.data() && c < rows.data() + rows.size() ? static_cast<int>(c - rows.data()) : -1;
        LOGI("vr: 1.0.1 character %d is drawn: %s (%s, web #%06x, fight colours %s, gloves %d)", g_told_character, c != nullptr ? c->key.c_str() : "none", c != nullptr ? c->body.c_str() : "",
             c != nullptr ? c->web : 0u, c != nullptr ? c->fight.c_str() : "", c != nullptr && c->gloves ? 1 : 0);
    }
    told_triggers(in, mev, fi, now);
    told_near_misses(in, mev, now);
    told_moves(in, mev, now);
    told_arms(in, now, s_off);
    told_rest(in, mev, fi, now);
    // the sounds: late, refused or the same twice at once; the game's own web sound beside the port's
    static playlog::Cap s_cs{20}, s_cw{10};
    playlog::Sounds::Told told[16];
    for (int i = 0, n = sounds_told().take(told, 16); i < n; i++) {
        if (!s_cs.take(now)) continue;
        if (!told[i].ok) LOGW("vr: 1.0.1 sound: %s was asked for and the game did not play it", told[i].name);
        else if (told[i].since_same >= 0 && told[i].since_same < 0.12) LOGI("vr: 1.0.1 sound: %s twice, %.0f ms apart", told[i].name, told[i].since_same * 1000.0);
        else LOGI("vr: 1.0.1 sound: %s begun %.0f ms after it was asked for", told[i].name, told[i].waited * 1000.0);
    }
    playlog::Heard& names = game_names_heard(g_settings.test_recorder);
    playlog::Heard::Web webs[16];
    for (int i = 0, n = names.webs(webs, 16); i < n; i++) {
        const double after = webs[i].at - g_web_sound_at;
        if (after < -0.05 || after > 1.2) continue;  // (1.0.3: to 1.2 s; at 0.35 the second web of his video, 0.55 to 0.97 s after, went unseen)
        s_twice++;
        if (s_cw.take(now)) LOGI("vr: 1.0.1 sound: the game's own %s %.0f ms after the port's web shot (two for one web?)", webs[i].name, after * 1000.0);
    }
    {   // 1.0.3: every web sound asked of the game's engine, so that one log says whether a web is heard once or twice
        static playlog::Cap s_cd{40};
        static long s_out = 0, s_plays = 0, s_ports = 0;
        WebDoor door[24];
        for (int i = 0, n = web_door(door, 24); i < n; i++) {
            const WebDoor& d = door[i];
            (d.left_out ? s_out : d.ours ? s_ports : s_plays)++;
            if (!s_cd.take(now)) continue;
            char by[24] = "";
            if (d.clip != 0) std::snprintf(by, sizeof by, " by 0x%x", d.clip);
            LOGI("vr: 1.0.3 web sound in the game's engine: %s at %.3f, %.2f s after the port's last web shot, asked by %s (from 0x%x%s): %s", d.name, d.at,
                 d.at - g_web_sound_at, d.ours ? "the port" : d.clip != 0 ? (d.his ? "his own animation" : "an animation of another body") : "the game's code",
                 d.from, by, d.left_out ? "LEFT OUT (the port has played this web)" : "PLAYS");
        }
        static double s_web10 = 0;
        if (now - s_web10 > 10.0) {
            s_web10 = now;
            if (s_out + s_plays + s_ports > 0) LOGI("vr: 1.0.3 web sounds of the game's engine over 10 s: left out %ld, played for the game %ld, for the port %ld", s_out, s_plays, s_ports);
            s_out = s_plays = s_ports = 0;
        }
    }
    if (now - s_line > 10.0) {
        s_line = now;
        const std::string feels = g_feels.words(), sounds = sounds_told().words();
        if (!feels.empty()) LOGI("vr: 1.0.1 buzzes over 10 s, frames (the strongest): %s", feels.c_str());
        if (!sounds.empty() || s_twice > 0) LOGI("vr: 1.0.1 sounds over 10 s: %s; the game's own web sound beside the port's %ld", sounds.c_str(), s_twice);
        if (s_off[0] + s_off[1] > 0) LOGI("vr: 1.0.1 arms over 10 s: frames over 6 cm or 25 deg off the controller: left %ld, right %ld", s_off[0], s_off[1]);
        s_off[0] = s_off[1] = s_twice = 0;
    }
    if (now - s_names > 60.0) {
        s_names = now;
        const std::string heard = names.words();
        if (!heard.empty()) LOGI("vr: 1.0.1 the game's sounds over 60 s by name: %s", heard.c_str());
    }
}
