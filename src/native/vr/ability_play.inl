// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 101): the character's own ability on the left stick's click, in the frame (vr/ability.h has the rules and says
// who gets what; claims.h kMoveAbility, kTurnAbility: whose the clicks are). Inside tasm2vr.cpp before glider_play.inl. ability_who runs at
// the frame's start, ability_frame after claims_frame, right before those who use it: glider_frame, speed_frame.
// Here too: he who has no webs of his own (characters.txt `webs = no`): what his open hand's trigger is instead.
struct AbilityPlay {
    ability::Press press;
    claims::ShortClick turn;
    ability::Is has = ability::kNone;  // what his row gives him
    bool his = false;                  // ... and ability_press is On: the press is that and no Spider-Sense
    ability::Is pressed = ability::kNone;  // this frame's press, his alone
    bool turned = false;               // a short click of the turn stick, this frame, his alone
    int hand = 0;                      // the hand of the walking stick
    bool down[2] = {true, true}, eat[2] = {false, false};
    double no_at = -10, turn_no_at = -10;
    // the log
    int told = -1;
    long presses = 0, turns = 0, refused = 0, empty = 0;
    double log_at = 0;
} g_ab;

// The turn stick's short click: the Flash's slowed world, his alone (ability_press Off: he has none, and flash_time Off: neither).
bool ability_turn_has() { return g_ab.has == ability::kSpeed && g_ab.his && g_settings.flash_time; }

int no_webs_lent(double now);  // (vr/no_webs_play.inl, item 103)
void grapple_who(const chars::Character* who, double now);  // (vr/grapple_play.inl, item 104)
void no_webs_told(const chars::Character* who, bool without, int lent, double now);
void ability_who(double now) {
    AbilityPlay& a = g_ab;
    const chars::Character* who = chars::now();
    a.has = who != nullptr ? ability::of(who->ability) : ability::kNone;
    a.his = a.has != ability::kNone && g_settings.ability_press;
    grapple_who(who, now);
    const int lent = who != nullptr && !who->webs && !g_settings.webs_for_all ? no_webs_lent(now) : 0;  // (item 103: a mission's step that needs one)
    g_webless = who != nullptr && !who->webs && !g_settings.webs_for_all && lent == 0;
    no_webs_told(who, g_webless, lent, now);
    g_menu.no_webs(g_webless);
    const int is = static_cast<int>(a.has) * 8 + (a.his ? 4 : 0) + (g_webless ? 2 : 0) + (ability_turn_has() ? 1 : 0);
    if (is == a.told) return;
    if (a.told > 0 || is != 0) {  // (nobody with one yet: nothing to say)
        LOGI("vr: 1.0.1 ability: %s: the walking stick's click is %s%s; the other stick's short click is %s; webs of his own: %s", who != nullptr ? who->name.c_str() : "nobody known",
             a.his ? ability::name(a.has) : "the Spider-Sense", a.has != ability::kNone && !a.his ? " (ability_press is Off: he has no ability)" : "",
             !ability_turn_has() ? "as for everybody" : "the slowed world", who == nullptr || who->webs ? "yes" : g_webless ? "none" : "given to him");
    }
    a.told = is;
}

// `how`: the Spider-Sense's binding and buttons of this frame; `blocked`: the game's circles or arrow, the phone, a card have the hands (a
// hand on a wall or round a web is no reason here); `front`: the phone or the VR options are before him.
void ability_frame(MotionInput& in, quest::FrameInfo& fi_play, const quest::FrameInfo*& fg, const SpideyHow& how, bool blocked, bool front, double now) {
    AbilityPlay& a = g_ab;
    a.pressed = ability::kNone, a.turned = false;
    const bool play = in.play && !in.menus && !front;
    const auto& c = fg->controls;
    // ---- the press
    if (a.his) {
        SenseButtons b = how.buttons;
        b.blocked = blocked;
        if (play) g_claims.ask(2, claims::kMoveAbility, g_claims_here);
        const bool runs = a.has == ability::kGlider ? g_glider_here : speed_on();
        const ability::Press::Now p = a.press.step(b, play, now, runs);
        if (p.made && g_claims.mine(claims::kMoveAbility, 2)) {
            a.pressed = a.has, a.hand = b.hand, a.presses++;
        } else if (p.no != ability::kNoRefusal && play) {  // (rule 88: "I clicked and nothing happened")
            a.refused++;
            if (now - a.no_at > 1.0) {
                a.no_at = now;
                LOGI("vr: 1.0.1 ability: a click of the walking stick (%.2f s) was none for %s: %s", static_cast<double>(p.held), ability::name(a.has), ability::said(p.no));
            }
        }
    }
    // ---- the other stick's short click, where he has a use for it: never while a sign of the game's asks for that stick
    in.turn_hold = claims::ShortClick::kMost;
    if (ability_turn_has()) {
        const bool left = g_settings.left_handed, click = left ? c.left_click : c.right_click, other = left ? c.right_click : c.left_click;
        const bool sign = in.asks.point != kPointNone || (in.asks.boss_target && in.asks.boss_fight == 1) || in.asks.chase || in.asks.photo || in.asks.card || in.asks.tutorial != kTutNone || in.finisher_prompt;
        const bool may = play && !blocked && !sign && !in.chord;
        if (may) g_claims.ask(2, claims::kTurnAbility, g_claims_here), in.turn_hold = claims::ShortClick::kLonger;
        const bool was = a.turn.was;
        const double at = a.turn.at;
        const bool made = a.turn.step(click, other, may, now, claims::ShortClick::kLonger);
        if (made && g_claims.mine(claims::kTurnAbility, 2)) {
            a.turned = true, a.turns++;
        } else if (was && !click && play && now - a.turn_no_at > 1.0) {
            a.turn_no_at = now, a.refused++;
            LOGI("vr: 1.0.1 ability: a click of the turning stick (%.2f s) was none for the slowed world: %s", now - at,
                 sign ? "the game's sign asks for that stick" : blocked ? ability::said(ability::kBlocked) : now - at >= claims::ShortClick::kLonger ? "held longer it is the game's special action" : "the other stick was clicked with it");
        }
    } else {
        a.turn.was = false, a.turn.spoiled = true;
    }
    // ---- he has no webs of his own: his open hand's trigger is his bomb, his power, or nothing; the motion never sees that pull
    for (int h = 0; h < 2; h++) {
        const float pull = h == 0 ? c.left_trigger : c.right_trigger;
        const bool down = pull > (a.down[h] ? claims::kTrigEasy : claims::kTrigPull);
        if (down && !a.down[h] && g_webless) {
            const claims::Move w = claims::winner(claims::kTrigger, g_claims.want[h]);
            a.eat[h] = w == claims::kTrigBomb || w == claims::kTrigStrike || w == claims::kTrigWebless || (w == claims::kTrigPower && !g_motion.fist(h));
            if (w == claims::kTrigWebless) a.empty++;
        }
        if (!down) a.eat[h] = false;
        a.down[h] = down;
    }
    if (a.eat[0] || a.eat[1]) {
        if (fg != &fi_play) fi_play = *fg;
        if (a.eat[0]) fi_play.controls.left_trigger = 0;
        if (a.eat[1]) fi_play.controls.right_trigger = 0;
        in.fi = fg = &fi_play;
    }
    if (now - a.log_at >= 10.0) {
        if (a.log_at > 0 && a.presses + a.turns + a.refused + a.empty > 0) {
            const SenseClickCount& k = a.press.clicks();
            LOGI("vr: 1.0.1 ability, these 10 s: %ld presses for %s, %ld short clicks of the other stick, %ld refused, %ld pulls of a hand without webs; clicks of this run %ld: counted %ld, held too long %ld, the stick driven out %ld, "
                 "with a button %ld, the game's %ld", a.presses, ability::name(a.has), a.turns, a.refused, a.empty, k.presses, k.counted, k.held, k.by_stick, k.by_button, k.by_blocked);
        }
        a.presses = a.turns = a.refused = a.empty = 0, a.log_at = now;
    }
}
