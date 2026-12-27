// TASM2 Quest VR 1.0.1 (item 99): his moves' lights on the backs of his web shooters and the combo on the back of his left hand (vr/fight_arm.h).
// Included by tasm2vr.cpp after mix_body.inl.
struct FightArm {
    arm::ArmSigns signs;
    long frames = 0, up[2] = {0, 0}, unread = 0;
    int combo = 0;
    double line_at = 0;
    bool told = false;
};
FightArm g_fa;

void fight_arm_now(const quest::FrameInfo& fi, double now, arm::ArmNow (&a)[2]) {
    const chars::Character* who = chars::now();
    const bool webs = powers_webs(who) && g_settings.web_taps && g_settings.gestures, powers_on = g_settings.powers && who != nullptr;
    const auto rest = [&](const powers::Cool& c) { return c.rest > 0 ? static_cast<float>(1.0 - std::min(1.0, c.left(now) / c.rest)) : 1.0f; };
    for (int h = 0; h < 2; h++) {
        arm::ArmNow& m = a[h];
        m.valid = fi.hand_valid[h];
        if (m.valid) glove_frame(fi.hand_grip[h], h == 0, m.wrist, m.fingers, m.back);
        m.light[arm::kTie] = {webs, rest(g_powers.tie_rest), false};
        m.light[arm::kSplat] = {webs, rest(g_powers.splat_rest), false};
        m.light[arm::kShock] = {powers_on && powers_can(who, "shock"), rest(g_powers_own.shock_rest), false};
        m.light[arm::kCloak] = {powers_on && powers_can(who, "camouflage"), g_powers_own.cloak.on ? 0.0f : rest(g_powers_own.cloak_rest), false};
        m.light[arm::kPower] = {powers_on && g_mix.has[h] != powers::kNoAttack, 1.0f - g_mix.hand[h].heat, g_mix.hand[h].hot};
    }
}
void fight_arm_marks(OverlayFrame& ov, const quest::FrameInfo& fi, bool drawn, double now, float dt) {
    FightArm& s = g_fa;
    const bool fight = (g_claims_here & claims::kFight) != 0;
    const bool may = drawn && g_first_person && fi.views_valid && !g_opts_shown && !g_phone_held && !g_phone_linger && (g_settings.arm_lights || g_settings.arm_combo);
    arm::ArmNow a[2];
    if (may) fight_arm_now(fi, now, a);
    const int combo = may && fight && g_settings.arm_combo ? hud_combo() : 0;
    if (combo < 0) s.unread++;
    s.combo = std::max(combo, 0);
    const int n = std::clamp(ov.mark_count, 0, kCombatMarksMax);
    ov.mark_count = n + s.signs.step(a, g_settings.arm_lights, s.combo, fight, fi.head.position, quest::rotate(fi.head.orientation, Vec3{0, 0, -1}), now, dt, ov.marks + n, kCombatMarksMax - n);
    if (!s.told && ov.mark_count > n) {
        s.told = true;
        std::string t;
        for (int i = 0; i < arm::kLights; i++) if (a[0].light[i].has || a[1].light[i].has) t += (t.empty() ? "" : ", ") + std::string(arm::kLightText[i]);
        LOGI("vr: 1.0.1 fight arm: the lights on his forearms are up: %s; the combo on his left hand %s", t.empty() ? "none is his" : t.c_str(), g_settings.arm_combo ? "On" : "Off");
    }
    if (!fight) return void(s.line_at = now);
    s.frames++;
    for (int h = 0; h < 2; h++) s.up[h] += s.signs.shown[h] > 0.5f ? 1 : 0;
    if (now - s.line_at < 10.0) return;
    const auto left = [&](const powers::Cool& c) { return static_cast<double>(c.left(now)); };
    LOGI("vr: 1.0.1 fight arm over 10 s of a fight: seen on the left arm %ld, the right %ld of %ld frames; %ld lights came back; to rest yet: tie %.1f, splat %.1f, shock %.1f, camouflage %.1f s; "
         "heat %.2f left %.2f right; combo %d (most %d)%s", s.up[0], s.up[1], s.frames, s.signs.backs, left(g_powers.tie_rest), left(g_powers.splat_rest), left(g_powers_own.shock_rest),
         left(g_powers_own.cloak_rest), static_cast<double>(g_mix.hand[0].heat), static_cast<double>(g_mix.hand[1].heat), s.combo, s.signs.count_most, s.unread > 0 ? "; WRONG: the game's combo was not read" : "");
    s.frames = s.up[0] = s.up[1] = s.unread = s.signs.backs = 0, s.signs.count_most = 0, s.line_at = now;
}
