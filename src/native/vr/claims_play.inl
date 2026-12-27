// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 86): claims.h's table in the frame, inside tasm2vr.cpp. claims_frame runs right before the motion's own
// frame: from there g_claims says who would have each input if it began now, by today's moves. The moves to come ask after it, on
// the line the frame marks for them, and do their thing where g_claims.mine(move, who) is true. claims_told writes the log line.
// g_hand_full (tasm2vr.cpp): the moves to come that take a hand by its GRIP set it (a person, the pistol, a bomb, the phone from the
// other hand); the phone at the hip, the mask, the walls, the webs and the blows all leave that hand alone until it is false again.
claims::Claims g_claims;      // [0] the left hand's, [1] the right hand's, [2] both hands', the body's, the buttons', the sticks'
unsigned g_claims_here = 0;   // where he is now (claims::Where), for ask()

claims::TriggerFacts claims_trigger(const MotionInput& in, int h) {
    claims::TriggerFacts f;
    const bool asked = in.play && !in.menus;
    const int tut = asked ? in.asks.tutorial : kTutNone;
    f.play = in.play, f.menus = in.menus, f.gestures = g_settings.gestures, f.body = in.play && g_settings.gestures;
    f.fight = in.fighting, f.tut_fight = tut == kTutWeb || tut == kTutBlow || tut == kTutDodge;
    f.taps_on = g_settings.web_taps, f.physics = g_settings.swing_style == 0;
    f.pointer = in.pointer_trigger;
    f.circles = !in.menus && in.taps.kind != kTapNone && in.taps.alone;
    f.mash = asked && in.tap_fast && in.tap_fast_alone && !f.circles;
    f.photo = asked && in.asks.photo;
    f.tut_card = !f.circles && !f.photo && (tut == kTutMap || (tut == kTutCard && asked && in.asks.card));
    f.falling = asked && in.asks.falling && in.a_prompt && !in.finisher_prompt && !in.fighting;
    f.chase = asked && in.asks.chase;
    f.sign = asked && !in.fighting && in.asks.point != kPointNone;
    f.engage = asked && in.engage && !in.fighting && !in.in_air && !in.swinging && !in.on_wall && !in.climbing;
    f.at_engage = in.engage_at[h];
    f.tut_jump = tut == kTutJump && !f.circles && !f.photo;
    f.phone = (g_phone_held || g_phone_linger) && h == g_phone_hand;
    f.valid = in.fi->hand_valid[h], f.busy = in.climb_hand[h], f.fist = g_motion.fist(h) && !g_cape_fist[h];
    const Vec3 line = quest::rotate(in.fi->hand_aim[h].orientation, Vec3{0, 0, -1});
    f.at_sign = aims_at(line, in.point_way[h]);
    f.boss = asked && in.asks.boss_target && in.asks.boss_live && !f.mash && (in.asks.boss_fight == 1 || aims_at(line, in.boss_way[h]));
    f.on_web = in.web_at[h];
    f.pistol = g_pistol_in[h];  // 1.0.1 (item 78)
    f.webless = g_webless, f.bomb = g_webless && bombs_by_trigger();  // 1.0.1 (item 101)
    f.line = g_grapple;  // 1.0.1 (item 104)
    f.riding = g_glider_rides;  // 1.0.1 (item 80)
    f.power = g_mix_has[h];  // 1.0.1 (item 89b)
    return f;
}

claims::GripFacts claims_grip(const MotionInput& in, const quest::FrameInfo& raw, int h) {
    claims::GripFacts f;
    f.play = in.play && !in.menus && !g_hand_full[h], f.fight = in.fighting || in.combat;  // (full: its grip holds what it has)
    f.phone_out = g_phone_held || g_phone_linger;
    f.at_hip = behind_hip(raw, h);
    f.at_phone = f.at_hip && g_settings.phone_menus;
    f.wall_far = g_climb[h].palm_off >= 0 ? g_climb[h].palm_off : 1e9f;
    f.wall = g_climb[h].palm_off >= 0;
    f.on_wall = f.wall && g_climb[h].palm_off <= 0;
    f.other_web = g_take[h].near_it || g_take[h].on;
    f.own_web = g_phys[h].rope.live();
    f.mask = g_mask.waits[h];
    f.holster = g_pistol_near[h];  // 1.0.1 (item 78)
    f.bomb = g_bomb_near[h];       // 1.0.1 (item 80)
    f.person_far = g_people_near[h], f.person = f.person_far <= claims::PickUp::kOn;  // (items 65, 73: people_frame)
    f.web_on_person = people_hold::view(h).how == people_hold::kLine;
    return f;
}

claims::HandFacts claims_hand(const MotionInput& in, int h) {
    claims::HandFacts f;  // (a blow or a push is the motion's to find: what bars the hand before it is known here)
    f.phone = (g_phone_held || g_phone_linger) && h == g_phone_hand;
    f.full = in.climb_hand[h];
    f.web = in.web_held[h] || g_take[h].on;
    f.quiet = !in.fighting && (in.in_air || in.on_wall || in.swinging);
    f.mash = in.play && !in.menus && in.tap_fast && in.tap_fast_alone;
    f.ground = in.downed, f.dive = in.dives;
    f.person_web = people_hold::view(h).how == people_hold::kLine, f.bite = g_people_bite[h];
    return f;
}

claims::AFacts claims_a(const MotionInput& in) {
    claims::AFacts f;
    const bool asked = in.play && !in.menus;
    f.circles = !in.menus && in.taps.kind != kTapNone && in.taps.alone;
    f.play = in.play, f.menus = in.menus, f.air = in.in_air, f.climbing = in.climbing;
    f.phone = g_phone_held || g_phone_linger;
    f.riding = g_glider_rides || g_flies;  // 1.0.1 (items 80, 89b)
    f.prompt = in.a_prompt || (f.circles && in.taps.kind == kTapShoot) || (asked && (in.asks.card || in.asks.photo || in.asks.items));
    f.skill = asked && in.asks.skill && !f.prompt && !in.in_air && !in.climbing && !in.fighting;
    f.chase = asked && in.asks.chase;
    f.tut_jump = asked && in.asks.tutorial == kTutJump && !f.circles && !in.asks.photo;
    return f;
}

claims::ClickFacts claims_clicks(const MotionInput& in) {  // 1.0.1 (item 101)
    claims::ClickFacts f;
    const auto& c = in.fi->controls;
    const bool asked = in.play && !in.menus;
    f.play = in.play, f.menus = in.menus, f.both = in.chord || (c.left_click && c.right_click);
    f.sense = g_settings.spidey_sense && g_settings.spidey_sense_with == kSenseClick;
    f.boss = asked && in.asks.boss_target && in.asks.boss_fight == 1, f.sign = asked && in.asks.point != kPointNone;
    return f;  // (his abilities ask for themselves: ability_play.inl)
}

void claims_frame(const MotionInput& in, const quest::FrameInfo& raw) {
    g_claims.begin();
    g_claims_here = !in.play || in.menus ? claims::kScene
                    : (in.fighting || in.combat ? claims::kFight : claims::kCalm) |
                          (g_glider_rides ? claims::kRide : in.on_wall || in.climbing ? claims::kWall : in.swinging ? claims::kSwing : in.in_air ? claims::kAir : claims::kFeet);
    for (int h = 0; h < 2; h++) {
        g_claims.today(h, claims::trigger_wants(claims_trigger(in, h)));
        g_claims.today(h, claims::grip_wants(claims_grip(in, raw, h)));
        g_claims.today(h, claims::hand_wants(claims_hand(in, h)));
    }
    g_claims.today(2, claims::a_wants(claims_a(in)));
    g_claims.today(2, claims::click_wants(claims_clicks(in)));  // 1.0.1 (item 101)
}

// The log: "1.0.1 hands: <winner> over <loser> (<why>)", as a trigger is pulled, a grip closes, A goes down, a blow is given to
// another move than the punch. Only what did happen (a sign that did not take the pull is not said to have).
void claims_told(const MotionEvents& mev, const MotionInput& in, double now) {
    static claims::Teller s_tell;
    static bool s_trig[2] = {true, true}, s_grip[2] = {true, true}, s_a = true;
    if (in.fi == nullptr) return;
    const auto& c = in.fi->controls;  // (as the motion had them: the phone's hand gives none)
    char line[240];
    const auto tell = [&](int who, claims::Move over, claims::Move under) {
        if (s_tell.tell(who, over, under, now, line, sizeof(line))) LOGI("vr: %s", line);
    };
    const claims::Input kT = claims::kTrigger, kG = claims::kGrip;
    for (int h = 0; h < 2; h++) {
        const bool trig = (h == 0 ? c.left_trigger : c.right_trigger) > (s_trig[h] ? claims::kTrigEasy : claims::kTrigPull);
        const bool grip = (h == 0 ? c.left_grip : c.right_grip) > (s_grip[h] ? claims::kGripOpen : claims::kGripShut);
        if (trig && !s_trig[h] && in.play) {
            const claims::Move w = claims::winner(kT, g_claims.want[h]), l = claims::second(kT, g_claims.want[h]);
            const bool sign = w == claims::kTrigFalling || w == claims::kTrigBoss || w == claims::kTrigChase || w == claims::kTrigSign;
            const bool did = sign ? mev.point_taken[h] : w == claims::kTrigTutCard ? mev.tutorial_tap_by == h : true;
            if (did && !mev.taps_over && mev.web_long[h] == 0) tell(h, w, l);
            if (mev.taps_over) tell(h, claims::kTrigTapsOver, claims::kTrigSwing);
        }
        if (grip && !s_grip[h] && in.play) {
            const claims::Move w = claims::winner(kG, g_claims.want[h]), l = claims::second(kG, g_claims.want[h]);
            if (l != claims::kGripFist) tell(h, w, l);
        }
        s_trig[h] = trig, s_grip[h] = grip;
        if (mev.counter_strike[h]) tell(h, claims::kHandCounter, claims::kHandPunch);
    }
    if (mev.finisher_by != 0) tell(2, claims::kHandFinisher, claims::kHandPunch);
    const bool a = g_settings.left_handed ? c.x : c.a;
    if (a && !s_a && in.play) tell(2, claims::winner(claims::kButtonA, g_claims.want[2]), claims::second(claims::kButtonA, g_claims.want[2]));
    s_a = a;
}
