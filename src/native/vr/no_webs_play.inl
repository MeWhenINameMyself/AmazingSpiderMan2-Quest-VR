// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 103, vr/no_webs.h has the rules and the game's own web moves): one without webs, in the frame. Inside
// tasm2vr.cpp after ability_play.inl. ability_who (the frame's start) asks no_webs_lent before it says g_webless; no_webs_frame runs after
// ability_frame, which has kept that pull from the motion; people_play.inl asks no_webs_takes; the game's side is no_webs_game.inl.
struct NoWebsPlay {
    no_webs::Hand hand[2];
    no_webs::Needs needs;            // what the game's step asks for now (last frame's pad)
    no_webs::Lender lender;
    bool b = true, had[2] = {false, false};
    // rule 88
    const chars::Character* who = nullptr;
    int told = -1;
    bool kind_told[no_webs::kBecame] = {};
    long n[no_webs::kBecame] = {}, wrong = 0;
    double log_at = 0;
} g_nwp;

// A mission's own step that needs a web lends him one, for as long as it lasts (0: none).
int no_webs_lent(double now) {
    no_webs::Needs n = g_nwp.needs;
    n.lesson = n.lesson && !g_grapple;  // (item 104: his grapple gun swings: the game's lesson of it is his as he is)
    return g_nwp.lender.step(n, now);
}

// Who, webs or none, and why: one line at every change (ability_who).
void no_webs_told(const chars::Character* who, bool without, int lent, double now) {
    NoWebsPlay& p = g_nwp;
    const int is = who == nullptr ? 0 : who->webs ? 1 : g_settings.webs_for_all ? 2 : lent != 0 ? 10 + lent : 3;
    if (who == p.who && is == p.told) return;
    if (who != p.who) std::fill(p.kind_told, p.kind_told + no_webs::kBecame, false);
    const int was = who == p.who ? p.told : -1;
    p.who = who, p.told = is;
    if (is == 1 && was <= 1 && was != -1) return;
    LOGI("vr: 1.0.1 no webs: %s: webs %s: %s", who != nullptr ? who->name.c_str() : "nobody known", without ? "no" : "yes",
         is == 0 ? "not known who he plays: as ever" : is == 1 ? "his own" : is == 2 ? "given by the option Webs for those without" : is == 3 ? "characters.txt says webs = no: he fights with his body" : no_webs::lent_name(lent));
    if (is > 10 && no_webs::lent_card(lent)[0] != 0) {
        char key[24];
        std::snprintf(key, sizeof key, "hint_lent_%d_103", lent);
        g_menu.hint(key, no_webs::lent_card(lent), now, lent != no_webs::kLentElectro);
    }
}

void no_webs_is(no_webs::Became b, const char* more = "") {
    NoWebsPlay& p = g_nwp;
    p.n[b]++;
    if (p.kind_told[b]) return;
    p.kind_told[b] = true;
    LOGI("vr: 1.0.1 no webs: %s: %s%s", p.who != nullptr ? p.who->name.c_str() : "nobody known", no_webs::became_name(b), more);
}

// The game's buttons that A presses (`shown`, reach_prompts.h PromptButton): a launch point's is the web catapult's, and nothing else shows that one:
// not for one without webs. A is his jump there, and his fists make no slingshot.
std::uint32_t no_webs_buttons(std::uint32_t shown, double now) {
    static double s_seen = -10;
    constexpr std::uint32_t kLaunch = 1u << kPromptAction;
    if (!g_webless || (shown & kLaunch) == 0) return shown;
    if (now - s_seen > 1.0) {
        no_webs_is(no_webs::kSlingNo);
        g_menu.hint("hint_launch_103", "A web catapult: it takes webs, so it is not for you. A jumps as ever.", now, true);
    }
    s_seen = now;
    return shown & ~kLaunch;
}

// That hand's trigger is held on after its blow: it takes hold of whoever comes into its reach (people_frame).
bool no_webs_takes(int h, float trigger, double now) {
    const no_webs::Hand& k = g_nwp.hand[h];
    return g_webless && k.ours && now - k.at >= no_webs::Hand::kHold && trigger > claims::kTrigEasy;
}

void no_webs_frame(MotionInput& in, const quest::FrameInfo& fi, double now) {
    NoWebsPlay& p = g_nwp;
    const bool play = in.play && !in.menus && !g_opts_shown;
    p.needs.electro = play && in.asks.boss_fight == 1;
    p.needs.pull = play && !in.fighting && (in.taps.kind == kTapPull || in.taps.kind == kTapBoth);
    p.needs.chase = play && in.asks.chase;
    p.needs.falls = play && in.asks.falling;
    p.needs.lesson = play && in.asks.tutorial == kTutJump;
    in.no_webs = g_webless;
    // (a boss's own sign, a car's and a helicopter's are the game's moves, web and all: his other pulls stay his own)
    set_no_webs(g_webless && !(play && (in.asks.boss_target || in.asks.point != kPointNone)));
    set_webs_unseen(g_grapple && !g_settings.webs_for_all);  // (item 104: whatever is lent to him, no white web and no thwip)
    const auto& c = fi.controls;
    for (int h = 0; h < 2; h++) {
        const float t = h == 0 ? c.left_trigger : c.right_trigger;
        const bool down = t > (p.hand[h].down ? claims::kTrigEasy : claims::kTrigPull);
        in.strike[h] = p.hand[h].step(down, g_webless && play && fi.hand_valid[h] && g_claims.mine(claims::kTrigStrike, h), now);
        if (in.strike[h]) {
            clip(h, now, 0.45f, 0.02f, 0.04f, kFeelCombat);  // (a web's pull was felt too)
            no_webs_is(no_webs::kTapBlow);
        }
        const bool has = g_webless && p.hand[h].ours && g_people.had[h];
        if (has && !p.had[h]) no_webs_is(no_webs::kHoldGrab);
        p.had[h] = has;
    }
    const bool b = g_settings.left_handed ? c.y : c.b;
    if (g_webless && play && b && !p.b) {
        if (in.asks.tutorial == kTutWeb) no_webs_is(no_webs::kTutorBlow);
        else if (in.fighting) no_webs_is(no_webs::kButtonBlow);
    }
    p.b = b;
    const NoWebsTold t = take_no_webs();  // (what the game was kept from in its last steps)
    for (int i = 0; i < no_webs::kBecame; i++) {
        if (t.became[i] == 0) continue;
        no_webs_is(static_cast<no_webs::Became>(i));
        p.n[i] += t.became[i] - 1;
    }
    p.wrong += t.wrong;
    if (t.shot > 0 && g_grapple && p.told > 10) g_lent_shot++;
    if (now - p.log_at < 10.0) return;
    long all = p.wrong;
    for (const long n : p.n) all += n;
    if (p.log_at > 0 && all > 0) {
        LOGI("vr: 1.0.1 no webs, these 10 s: blows by a trigger %ld, by the web button %ld, taken hold of by a held trigger %ld; kept from the game: web combos asked for %ld, wraps after the third blow %ld; "
             "far counters he went to %ld; launch points passed by %ld; webs not drawn %ld, not heard %ld; web moves that began all the same %ld%s", p.n[no_webs::kTapBlow], p.n[no_webs::kButtonBlow], p.n[no_webs::kHoldGrab],
             p.n[no_webs::kComboBlow], p.n[no_webs::kStrapNo], p.n[no_webs::kFarGoes], p.n[no_webs::kSlingNo], p.n[no_webs::kWebUnseen], p.n[no_webs::kWebUnheard], p.wrong, p.wrong > 0 ? " (WRONG)" : "");
    }
    std::fill(p.n, p.n + no_webs::kBecame, 0L), p.wrong = 0, p.log_at = now;
}
