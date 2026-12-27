// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 89f): the phone from hand to hand, by two squeezes, at the belt; whose the holding hand's stick is; the glide's
// record. Inside tasm2vr.cpp after glide_play.inl. The movements and their numbers: claims.h part 3 and vr/phone_moves.h.
GlideRecord g_glide_record;

const Records& records_now() {
    if (g_records.file.empty() && !g_settings.data_folder.empty()) g_records.load(g_settings.data_folder + "/vr_records.txt");
    return g_records;
}

// m from his palm to the phone's body in the other hand
float phone_off_palm(const quest::FrameInfo& fi, int h) {
    const PhoneSpec spec = phone_spec_now();
    const Pose body = phone_hold_pose(fi.hand_grip[g_phone_hand], g_phone_hand == 0, spec);
    const Vec3 p = quest::rotate(quest::conjugate(body.orientation), fi.hand_grip[h].position - body.position);
    const auto out = [](float v, float half) { return std::max(0.0f, std::fabs(v) - half); };
    return quest::length(Vec3{out(p.x, spec.screen_w * 0.5f), out(p.y, spec.screen_h * 0.5f), out(p.z, spec.thickness * 0.5f)});
}

// Before phone_frame's own look at a grip: which of the new ways this hand asks for the phone by (claims::kNobody: none). His hands as
// they were a frame ago, the grip and the trigger of now.
int phone_asked(const quest::FrameInfo& fi, int h, bool closes, double now) {
    static claims::DoubleGrip s_twice[2];
    const claims::BodyNow& b = g_claims_body;
    claims::HandNow k = b.hand[h];
    k.valid = k.valid && fi.hand_valid[h];
    k.grip = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
    k.trigger = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
    const bool two = s_twice[h].step(k, g_settings.phone_double_grip && !g_phone_held && !g_phone_linger && b.feet && !b.sign && k.free && b.wall > 0.15f, now);
    claims::Move m = claims::kNobody;
    if (g_phone_held) {
        const bool out = g_phone_state == kPhoneUi || g_phone_state == kPhoneLocked;  // (under the game's menu the free hand is the menu's)
        if (g_settings.phone_swap && out && closes && h != g_phone_hand && fi.hand_valid[g_phone_hand] &&
            claims::PhoneSwap::starts(k, true, phone_off_palm(fi, h), now - g_phone_glass_at)) m = claims::kGripPhoneSwap;
    } else if (two) {
        m = claims::kGripPhoneTwice;
    } else if (closes && g_settings.phone_waist && !g_phone_linger && claims::WaistGrab::starts(k, true)) {
        m = claims::kGripPhoneWaist;
    }
    if (m == claims::kNobody) return m;
    g_claims.ask(h, m, g_claims_here);  // (g_claims: a frame ago, as everything that begins with a grip)
    return g_claims.mine(m, h) ? m : claims::kNobody;
}

// The other hand has it now; its screen, its app and what plays stay.
void phone_hand_over(JNIEnv* env, int h, double now) {
    const int from = g_phone_hand;
    g_phone_hand = h;
    g_phone_new[2]++;
    g_phone_off_hip = true, g_phone_off_hip_since = g_phone_at_hip_since = g_phone_look_since = -1;
    g_phone_finger = g_phone_ptr = g_phone_free_trig_game = false;
    g_phone_ptr_was = g_phone_prev_a = g_phone_prev_b = g_phone_prev_trig = true;  // (what is down now is no press)
    g_phone_tip_frame = -10, g_phone_tip_prev_ok = false;
    g_phone_slop = PhoneSlop{};
    g_phone_nav.reset();
    const bool moves = g_phone_stick.moves;
    g_phone_stick.begin(h);
    g_phone_stick.moves = moves;
    g_phone_redraw = true;
    g_phone_gl.forget_camera();
    haptic(h, 0.45f, 0.04f, kFeelMenu), haptic(from, 0.2f, 0.02f, kFeelMenu);
    port_sound(env, "phone_out", 0.35f);
    LOGI("vr: 1.0.1 the phone from his %s hand to his %s (the %ldth time), %.1f s out", from == 0 ? "left" : "right", h == 0 ? "left" : "right", g_phone_new[2], now - g_phone_since);
}

// A frame of the holding hand's stick: a short click of it alone gives it to his legs or his turn, the next one back to the pages.
void phone_stick_frame(JNIEnv* env, const quest::Controls& c, bool on, double now) {
    const bool left = g_phone_hand == 0;
    const bool made = g_phone_stick.step(left ? c.left_x : c.right_x, left ? c.left_y : c.right_y, left ? c.left_click : c.right_click,
                                         left ? c.right_click : c.left_click, on && g_settings.phone_stick, now);
    if (!g_settings.phone_stick) g_phone_stick.moves = false;
    static int s_said = -1;
    static double s_out = -1;
    const bool walks = left != g_settings.left_handed;  // (the move stick; the other one turns)
    const int say = !g_phone_stick.moves ? 0 : walks ? 1 : 2;
    if (say != s_said || s_out != g_phone_since) {  // (and each time it comes out: Java forgets nothing by itself)
        s_said = say, s_out = g_phone_since;
        if (jstring s = g_ph_status != nullptr ? env->NewStringUTF(say == 0 ? "stick\t\n" : say == 1 ? "stick\tStick: walk\n" : "stick\tStick: turn\n") : nullptr) {
            env->CallStaticVoidMethod(g_phone_cls, g_ph_status, s);
            env->DeleteLocalRef(s);
            if (!java_ok(env, "the phone's stick", g_phone_broken)) return;
        }
        g_phone_redraw = true;
    }
    if (made) {
        g_phone_new[3]++;
        haptic(g_phone_hand, 0.35f, 0.025f, kFeelMenu);
        LOGI("vr: 1.0.1 the phone hand's stick clicked: %s", say == 0 ? "the phone's pages" : say == 1 ? "he walks with it" : "he turns with it");
    }
    if (on && g_settings.phone_stick && now - g_phone_since > 12.0) {
        g_menu.hint("hint_phone_stick_101", "Walk with the phone in your hand: click the stick of the hand that holds it, and that stick walks (or turns) again. Click it once more for the phone's pages.", now, true);
    }
}

// A glide has ended after `metres`: his best is kept; a medal is said, but never into a fight.
void glide_told(float metres, bool fight, double now) {
    const char* medal = GlideRecord::medal(metres);
    if (!g_settings.glide_records || *medal == 0) return;
    const float best = records_now().get("glide");
    const bool more = metres > best;
    const bool kept = more && g_records.keep("glide", metres);
    LOGI("vr: 1.0.1 the glide went %.0f m level: %s%s (his best before %.0f m)%s", static_cast<double>(metres), medal, more ? ", his best" : "", static_cast<double>(best),
         more && !kept ? "; NOT written to vr_records.txt" : "");
    if (fight) return;
    char text[96];
    if (more) std::snprintf(text, sizeof text, "%c%s glide: %.0f m, your best yet", medal[0] - 32, medal + 1, static_cast<double>(metres));
    else std::snprintf(text, sizeof text, "%c%s glide: %.0f m (your best: %.0f m)", medal[0] - 32, medal + 1, static_cast<double>(metres), static_cast<double>(best));
    g_menu.note(text, 2.5, now);
    for (int h = 0; h < 2 && more; h++) clip(h, now, 0.35f, 0.04f, 0.08f, kFeelSwing), clip(h, now + 0.14, 0.45f, 0.05f, 0.10f, kFeelSwing);
}
