// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 99): the cases of tests/fight_play_test.cpp, a slice after the other.
struct Case { const char* name; void (*run)(); };

// 1. danger says what to do
void danger_case() {
    Play p;
    p.foe(7, 0, 1.8f).f.flags = 0;
    p.frame(3);
    check(p.danger() == 0, "no blow on its way: no danger sign", p.ov.mark_count);
    p.warn(7, moves::kSideLeft);
    t_foes[0].f.flags = signs::kFoeDodge, t_foes[0].f.avoid = 3;  // (the game's own: out to the left)
    p.frame(12);
    check(p.count(kMarkBroken, 7) == 1 && p.count(kMarkArrow, 7) == 1 && p.count(kMarkY, 7) == 1, "a blow with a side: the broken circle, one arrow, Y", p.ov.mark_count);
    for (int i = 0; i < p.ov.mark_count; i++) if (p.ov.marks[i].kind == kMarkArrow) check(p.ov.marks[i].way.x < -0.9f && p.ov.marks[i].at.x < -0.05f, "... to his left", p.ov.marks[i].way.x);
    check(t_early == 0, "the room's map is never asked for before the game's step", static_cast<double>(t_early));
    p.mev.dodged = true, p.mev.dodge_way = -1;
    p.frame();
    check(Play::lines("dodge answered") == 1, "the answer is told, with its time", Play::lines("dodge answered"));
    t_foes[0].f.flags = 0;
    p.frame(8);
    check(p.danger() == 0, "answered: the sign goes", p.ov.mark_count);
}
void counter_case() {
    Play p;
    p.foe(3, 0.4f, 2.0f).f.flags = signs::kFoeCounter;
    p.warn(3, moves::kSideUnknown);
    p.frame(12);
    check(p.count(kMarkCue, 3) == 1 && p.count(kMarkBroken) == 0 && p.count(kMarkArrow) == 0, "to be struck back: the red lines, no way out of it", p.ov.mark_count);
    t_foes[0].f.flags = 0;  // (the game's window shuts)
    p.frame(6);
    check(p.danger() == 0, "his blow is over: no sign", p.ov.mark_count);
    check(Play::lines("the game's own window") == 1, "... its window told once", Play::lines("the game's own window"));
    p.mev.counter_enemy = 3, p.mev.blocked[1] = true;
    p.frame();
    check(Play::lines("after the blow's window had closed") == 1, "an answer too late: told by how much");
}
void far_shot_case() {
    Play p;
    p.foe(9, 1, 9, 150002);
    p.warn(9, moves::kSideUnknown);
    p.frame(12);
    check(p.count(kMarkBroken, 9) == 1 && p.count(kMarkArrow, 9) == 2, "a gunman far off: over his head, out of its way to either side", p.ov.mark_count);
    for (int i = 0; i < p.ov.mark_count; i++) check(p.ov.marks[i].at.z < -8 && p.ov.marks[i].at.y > 1.7f, "... where he stands, over his head", p.ov.marks[i].at.y);
}
void two_case() {
    Play p;
    for (int i = 0; i < 4; i++) p.foe(20 + i, -0.9f + 0.6f * static_cast<float>(i), 2.0f), p.warn(20 + i, moves::kSideUnknown);
    p.frame(12);
    int who = 0;
    for (int i = 0; i < 4; i++) who += p.count(kMarkCue, 20 + i);
    check(who == 2, "four strike at once: two signs in view", who);
    check(g_signs.seen_n == 2 && g_signs.seen[0].rank == kRankDanger && g_signs.seen[1].rank == kRankDanger && g_signs.seen[0].enemy != g_signs.seen[1].enemy, "... known to the recorder", g_signs.seen_n);
    check(g_signs.offers.tally[signs::kTeachCounter].offered == 2, "... two of them offered, not four", static_cast<double>(g_signs.offers.tally[signs::kTeachCounter].offered));
}
void unseen_case() {
    Play p;
    p.foe(1, -0.6f, 2), p.foe(2, 0.6f, 2);
    TestFoe* f = &p.foe(3, 0, 3);
    f->f.flags = signs::kFoeStunned | signs::kFoeLies, f->f.up_in = 6000;
    p.warn(1, moves::kSideUnknown), p.warn(2, moves::kSideUnknown);
    p.frame(30);
    check(p.count(kMarkTime, 3) == 0 && p.danger() >= 2, "two strike, a third lies dazed: the two dangers alone", p.ov.mark_count);
    check(g_signs.offers.lesson[signs::kTeachWrap].offered == 0 && !g_signs.offers.lesson[signs::kTeachWrap].known, "his circle was never in the picture: no offer", g_signs.offers.lesson[signs::kTeachWrap].offered);
    p.frame(150);
    check(p.count(kMarkTime, 3) == 1 && g_signs.offers.lesson[signs::kTeachWrap].offered == 1, "they are done: it stands, offered once", g_signs.offers.lesson[signs::kTeachWrap].offered);
    p.warn(1, moves::kSideUnknown), p.warn(2, moves::kSideUnknown), p.frame(40);
    check(Play::lines("wrap on enemy 3 stood") == 1, "it goes for two new dangers: told, with the time it stood", Play::lines("wrap on enemy 3 stood"));
}
void finisher_case() {
    Play p;
    p.foe(1, 0, 1.8f);
    p.frame(3);
    p.in.finisher_prompt = true, p.frame(14);
    const CombatMark* m = nullptr;
    for (int i = 0; i < p.ov.mark_count; i++) if (p.ov.marks[i].kind == kMarkSlam) m = &p.ov.marks[i];
    check(m != nullptr && m->rank == kRankFinisher && p.count(kMarkA, 1) == 1, "a finisher: the chevrons down, the button A beside them", p.ov.mark_count);
    p.mev.finisher_by = moves::kFinSlam, p.frame(), p.in.finisher_prompt = false, p.frame(20);
    check(Play::lines("finisher answered") == 1 && g_signs.offers.lesson[signs::kTeachFinisher].known, "done: told, its button learnt");
    p.in.finisher_prompt = true, p.frame(14);
    check(p.count(kMarkSlam, 1) == 1 && p.count(kMarkA) == 0, "the next one: no button", p.ov.mark_count);
}
void gate_case() {
    Play p;
    p.foe(5, 0, 1.6f);
    p.warn(5, moves::kSideRight);
    t_foes[0].f.flags = signs::kFoeDodge, t_foes[0].f.avoid = 2;
    p.gate.qte = p.gate.qte_blow = true, p.in.qte.swipe = kQteSwipe, p.in.qte.side = moves::kSideRight;  // (the game's own swipe arrow is up for it)
    p.frame(12);
    check(t_arrow_hid, "ours points the same way: the game's flat one is unseen");
    p.in.qte.side = moves::kSideLeft;
    p.frame(2);
    check(!t_arrow_hid, "it points another way: seen");
    p.in.qte.side = moves::kSideRight;
    p.frame(2);
    check(p.count(kMarkBroken, 5) == 1, "the game's own arrow up: the danger's sign still says it", p.ov.mark_count);
    g_c51.circles.open(5, g_test_time, 1);
    p.frame(3);
    check(p.count(kMarkCircle) == 0, "... and nothing else shows");
    check(t_arrow_hid, "... and unseen again");
    p.gate.menus = true, p.marks = false;
    p.frame(2);
    check(!t_arrow_hid, "no picture made, a menu: seen all the same");
    p.marks = true;
    p.frame(2);
    check(!t_arrow_hid, "ours gone: the game's is seen again");
    check(p.ov.mark_count == 0, "a menu: nothing", p.ov.mark_count);
    p.gate = moves::GateIn{}, p.gate.first_person = p.gate.play = true;  // (the fight over, its men gone)
    t_foes.clear();
    p.frame(3);
    check(g_signs.foe_n == 0 && p.ov.mark_count == 0 && g_signs.seen_n == 0, "the fight over: nobody kept", g_signs.foe_n);
}
void learnt_case() {
    Play p;
    p.foe(4, 0, 1.8f);
    const auto blow = [&](bool answers) {
        t_foes[0].f.flags = signs::kFoeDodge, t_foes[0].f.avoid = 3;
        p.warn(4, moves::kSideLeft);
        p.frame(20);
        const bool y = p.count(kMarkY) == 1;
        p.mev.dodged = answers, p.mev.dodge_way = answers ? -1 : 0;
        p.frame();
        t_foes[0].f.flags = 0;
        p.frame(80);
        return y;
    };
    check(blow(false) && blow(false), "not done yet: Y stands beside it");
    check(blow(true), "... until he has done it");
    check(!blow(false), "done: it is gone");
    check(!blow(false) && !blow(false), "... for good");
    g_settings.fight_buttons = 0;
    check(!blow(false), "Off: never");
    t_forgotten++;
    g_settings.fight_buttons = 1;
    blow(true);
    check(Play::lines("Show hints again") == 1, "Show hints again: as to a new player");
    check(Play::lines("fight signs over 10 s") >= 1, "every 10 s: offered, answered, missed");
}
// 2. the dazed one
const CombatMark* mark_of(const Play& p, int kind, int enemy) {
    for (int i = 0; i < p.ov.mark_count; i++) if (p.ov.marks[i].kind == kind && p.ov.marks[i].enemy == enemy) return &p.ov.marks[i];
    return nullptr;
}
void dazed_case() {
    Play p;
    p.foe(8, 0.2f, 2.2f).f.flags = signs::kFoeLies | signs::kFoeStunned;
    t_foes[0].f.pickable = false;
    p.foe(9, 0.5f, 6.5f).f.flags = signs::kFoeLies | signs::kFoeStunned;
    t_foes[1].f.up_in = 3000;
    const auto lie = [&](int ms) { t_foes[0].f.up_in = ms, p.frame(12); };
    lie(3000);
    const CombatMark *c = mark_of(p, kMarkTime, 8), *t = mark_of(p, kMarkTrigger, 8);
    check(c != nullptr && t != nullptr && p.count(kMarkB, 8) == 1, "he lies dazed: the circle, the trigger in it, B", p.ov.mark_count);
    check(p.count(kMarkTime, 9) == 0, "further off than the game wraps: no promise", p.ov.mark_count);
    if (c != nullptr) check(c->fill > 0.95f && c->at.y > 0.3f && c->at.y < 0.8f, "whole at first, low over him", c->at.y);
    if (t != nullptr) check(t->fill == 0, "nothing held yet", t->fill);
    lie(900);
    c = mark_of(p, kMarkTime, 8);
    check(c != nullptr && c->fill > 0.25f && c->fill < 0.35f, "it runs out with his time", c != nullptr ? c->fill : -1);
    p.fi.controls.right_trigger = 1, g_motion.shut[1] = true;
    lie(890);
    t = mark_of(p, kMarkTrigger, 8);
    check(t != nullptr && t->fill == 0, "a fist's trigger holds no web");
    g_motion.shut[1] = false;
    lie(880);
    t = mark_of(p, kMarkTrigger, 8);
    check(t != nullptr && t->fill > 0.4f && t->fill < 0.7f, "the trigger fills as he holds", t != nullptr ? t->fill : -1);
    lie(870);
    t_begins.push_back(78);
    lie(860);
    check(Play::lines("wrap answered") == 1 && Play::lines("is wrapped") == 1 && t_clips == 6, "the game's wrap begins: told and felt, once", t_clips);
    t_foes[0].f.flags = signs::kFoeTied | signs::kFoeLies;
    lie(0);
    check(p.count(kMarkTime, 8) == 0 && Play::lines("is wrapped") == 1, "tied: no sign, not told twice");
}
void dazed_held_case() {
    Play p;
    p.foe(8, 0, 2.0f).f.flags = signs::kFoeStunned;  // (he stands, dazed)
    p.fi.controls.b = true;
    p.frame(90);
    const CombatMark* c = mark_of(p, kMarkTime, 8);
    check(c != nullptr && c->fill == 1 && c->at.y > 1.0f && c->at.z > -1.8f, "one who stands: the whole circle before his chest", c != nullptr ? c->at.y : -1);
    p.fi.controls.b = false;
    p.frame();
    check(Play::lines("the game wrapped nobody") == 1, "held long and nothing came of it: told");
    g_hand_full[1] = true;  // (the pistol: its trigger is no web)
    p.fi.controls.right_trigger = 1;
    p.frame(90);
    const double held = g_signs.held_for;
    p.fi.controls.right_trigger = 0;
    p.frame(10);
    g_hand_full[1] = false;
    check(held == 0 && Play::lines("the game wrapped nobody") == 1, "the trigger of a hand that holds something: no web held, nothing told", held);
    p.warn(8, moves::kSideUnknown);
    p.frame(12);
    check(p.count(kMarkCue, 8) == 1 && p.count(kMarkTime, 8) == 0, "a danger on him first", p.ov.mark_count);
}
// whose the held web is, asked where the game's frame asks it: before the pad's frame of the next one (people_play.inl)
void dazed_whose_case() {
    Play p;
    p.foe(8, 0, 2.0f).f.flags = signs::kFoeLies | signs::kFoeStunned, t_foes[0].f.pickable = false, t_foes[0].f.up_in = 3000;
    p.foe(9, 0.8f, 5.0f);
    p.frame(3);
    check(fight_wrap_offered(1), "a dazed one near: the held web is his wrap");
    p.fi.controls.right_trigger = 1;
    int own = 0;
    for (int i = 0; i < 60; i++) p.frame(), own += !fight_wrap_offered(1);
    check(own == 0 && Play::lines("is the wrap of a dazed one") == 1, "... while the game may take it, told once", own);
    p.frame(30);
    check(!fight_wrap_offered(1) && Play::lines("was not taken by the game") == 1, "held on and the game wraps nobody: the hand's own again");
    p.fi.controls.right_trigger = 0;
    p.frame(3);
    p.fi.controls.right_trigger = 1;
    p.frame(30);
    t_begins.push_back(78), p.frame(), t_foes[0].f.flags = signs::kFoeTied | signs::kFoeLies, p.frame(200);
    check(fight_wrap_offered(1), "he is wrapped: that pull is spent, it yanks nobody after it");
    check(!fight_wrap_offered(0), "... the other hand's web is its own");
    p.fi.controls.right_trigger = 0;
    p.frame(2);
    check(!fight_wrap_offered(1), "let go: his own again");
    t_foes[1].f.flags = signs::kFoeStunned;  // (5 m off: further than the game wraps)
    p.frame(2);
    check(!fight_wrap_offered(1), "too far to be wrapped: a web on a person");
    p.fi.controls.right_trigger = 1, p.frame(3), p.gate.fight = false, p.frame(3);
    check(!fight_wrap_offered(1) && g_signs.pulled_at[1] < 0, "the fight over: nothing kept");
}
// 3. the heavy punch
void heavy_case() {
    Play p;
    p.foe(1, 0, 2), p.foe(2, 3, 3);
    p.frame(5);
    p.hold(1, 0.05);
    check(p.count(kMarkFist) == 0 && t_clips == 0, "a fist just closed there: nothing yet");
    p.hold(1, 0.20);
    const CombatMark* m = mark_of(p, kMarkFist, 1);
    check(m != nullptr && m->fill > 0.4f && m->fill < 0.8f && m->at.y > 1.0f && t_clips > 0 && p.count(kMarkFloor, 1) == 0, "held back: the fist in a ring fills on the one he looks at, felt; no ring at his feet as well", m != nullptr ? m->fill : -1);
    p.hold(1, 0.20);
    m = mark_of(p, kMarkFist, 1);
    check(m != nullptr && m->fill == 1, "full after 0.4 s");
    p.blow(1, 1);
    check(t_hurt.size() == 1 && t_hurt[0].id == 1 && t_hurt[0].how == enemy_hurt::kHeavier && t_hurt[0].punches == 1.0f && t_stops == 1, "thrown and landed: once more his punch, with it", static_cast<double>(t_hurt.size()));
    check(t_sounds.size() == 1 && t_sounds[0] == "heavy_blow" && !g_powers_small.heavy_rest.ready(g_test_time) && Play::lines("the heavy punch landed on enemy 1") == 1 && Play::lines("heavy answered") == 1, "heard, told, and no second one by the powers");
    t_hits.push_back(1), p.frame();
    check(t_hurt.size() == 1, "that punch's second hit: no more of it");
    p.hold(1, 0.42), p.blow(1, 1, 0.05);
    check(t_hurt.size() == 1, "at once again: an ordinary punch (never sooner than two punches)", static_cast<double>(t_hurt.size()));
    p.frame(72);
    p.hold(0, 0.25), p.blow(0, 1);
    check(t_hurt.size() == 1 && Play::lines("the fist was held back 0.2") == 1, "let go too soon: a punch, and the log says by how much");
    p.frame(72);
    p.hold(0, 0.5), p.blow(0, 0), p.frame(100);
    check(t_hurt.size() == 1 && Play::lines("landed on nobody") == 1, "landed on nobody: told");
    p.hold(1, 0.5), p.blow(1, 1, 0.2, true);
    check(t_hurt.size() == 1, "an open hand's swipe carries none");
    p.frame(72);
    p.hold(1, 0.5), p.blow(1, 0, 0.02), g_motion.shut[0] = true, p.mev.punched[0] = true, p.frame(), p.frame(10), t_hits.push_back(2), p.frame();
    check(t_hurt.size() == 1, "the other hand's punch lands: not the charged one");
    p.frame(100);
    p.hold(1, 0.5), p.blow(1, 0, 0.1), p.blow(1, 1);
    check(t_hurt.size() == 1, "that hand's next punch lands, the charged one did not: an ordinary one");
    p.frame(100);
    g_powers_own.charged[1] = 1, p.hold(1, 1.0), p.blow(1, 1);
    check(t_hurt.size() == 1, "one who has the shock, charged: that first");
    p.frame(72);
    g_powers_own.charged[1] = 0.6f, p.hold(1, 0.5), p.blow(1, 1), g_powers_own.charged[1] = 0;
    check(t_hurt.size() == 2, "... its charge not full yet: the heavy punch", static_cast<double>(t_hurt.size()));
    p.frame(72);
    g_settings.heavy_punch = false;
    p.hold(1, 0.5);
    check(p.count(kMarkFist) == 0, "its option Off: no sign");
    p.blow(1, 1);
    check(t_hurt.size() == 2, "... and no heavy punch");
    g_settings.heavy_punch = true, g_settings.combat_prompts = false, p.frame(72);
    p.hold(1, 0.5);
    check(p.count(kMarkFist) == 0, "Arrows on enemies Off: no sign");
    p.blow(1, 1);
    check(t_hurt.size() == 3, "... the punch is one all the same");
    g_settings.combat_prompts = true, p.frame(100), p.hold(1, 0.5);
    check(g_fm.charged[1] >= 1, "(held back and full)");
    p.gate.fight = false, p.frame(200), p.gate.fight = true, p.frame(2);
    check(g_fm.charged[1] < 0.3f && p.count(kMarkFist) == 0, "the fight over, the next one begins with that fist back: it fills anew", g_fm.charged[1]);
    p.frame(800);
    check(Play::lines("heavy punches thrown") >= 1, "told every 10 s");
}
// 5. one who lies; the takedown's tap-fast
void down_case() {
    Play p;
    p.foe(6, 0.1f, 1.4f).f.flags = signs::kFoeLies, t_foes[0].f.pickable = false;
    p.frame(12);
    const CombatMark* m = mark_of(p, kMarkSlam, 6);
    check(m != nullptr && m->way.y < -0.9f && m->at.y > 0.3f && m->at.y < 0.8f && m->alpha < 0.6f && p.downs == 0, "he lies near, not looked at: chevrons down over him, faint; his blows are the game's", m != nullptr ? m->alpha : -1);
    const auto look = [&](float down) { p.fi.head.orientation = quest::Quat{std::sin(-down / 2), 0, 0, std::cos(down / 2)}; };
    look(0.75f);
    p.frame(12);
    m = mark_of(p, kMarkSlam, 6);
    check(m != nullptr && m->alpha > 0.9f && p.downs >= 10, "looked at: whole, and the motion is told", p.downs);
    p.mev.ground[1] = true, p.mev.stroke[1] = moves::kStrokeHammer, p.frame();
    check(t_hurt.size() == 1 && t_hurt[0].id == 6 && t_hurt[0].how == enemy_hurt::kGround && t_hurt[0].punches == 1.0f && t_sounds.size() == 1 && t_stops == 1 && t_clips == 1, "a fist brought down: one punch's worth", static_cast<double>(t_hurt.size()));
    p.frame(2);
    check(Play::lines("the game took it (his life 100, then 80)") == 1 && Play::lines("down answered") == 1, "... and the log says whether the game took it");
    p.mev.ground[0] = true, p.frame();
    check(t_hurt.size() == 1, "two at once: one");
    p.frame(30);
    p.mev.ground[0] = true, p.frame(8), p.mev.slam = true, p.frame();
    check(t_hurt.size() == 3 && std::fabs(t_hurt[1].punches + t_hurt[2].punches - signs::kSlamPunches) < 0.01f, "one fist counted just before both: together no more than both");
    p.frame(50);
    p.mev.slam = true, p.frame(), p.frame(8), p.mev.ground[0] = p.mev.ground[1] = true, p.frame();
    check(t_hurt.size() == 4 && t_hurt[3].punches == signs::kSlamPunches, "both fists: harder, once", static_cast<double>(t_hurt.size()));
    p.frame(60);
    p.foe(7, 0.0f, 1.0f);
    look(0.4f);
    p.frame(12);
    check(!p.in.downed, "one who stands is nearer to his look: his blow is a punch");
    p.mev.punched[1] = true, p.mev.stroke[1] = moves::kStrokeHammer, p.frame();
    check(Play::lines("one who stands was nearer") == 1 && t_hurt.size() == 4, "... and the log says why");
    t_foes.pop_back();
    t_foes[0].f.flags |= signs::kFoeStunned, t_foes[0].f.up_in = 2500;
    look(0.75f);
    p.frame(12);
    check(p.count(kMarkSlam, 6) == 0 && p.count(kMarkTime, 6) == 1 && p.in.downed, "dazed: the wrap's sign; a blow down takes him too", p.ov.mark_count);
    t_foes[0].f.flags = signs::kFoeLies, g_settings.ground_blow = false;
    p.frame(30);
    check(p.count(kMarkSlam) == 0 && !p.in.downed, "its option Off: no sign, his blows all the game's");
    g_settings.ground_blow = true, p.frame(3), p.gate.menus = true, p.frame();
    check(!p.in.downed, "a menu: not told");
    p.gate.menus = false, p.gate.card = true, p.frame(2);
    check(!p.in.downed, "a card of the game's up in the fight: not told either");
    p.gate.card = false, p.frame(800);
    check(Play::lines("blows at a fallen one") >= 1, "told every 10 s");
    t_foes[0].f.at[1] = 230, p.frame(12);
    m = mark_of(p, kMarkSlam, 6);
    check(m != nullptr && !p.in.downed, "a step too far: the sign, no blow yet");
}
void down_dazed_case() {
    Play p;
    p.foe(6, 0.1f, 1.4f).f.flags = signs::kFoeLies | signs::kFoeStunned, t_foes[0].f.pickable = false, t_foes[0].f.up_in = 2500;
    p.frame(30);
    check(p.count(kMarkTime, 6) == 1 && g_signs.offers.lesson[signs::kTeachWrap].offered == 1 && g_signs.offers.lesson[signs::kTeachDown].offered == 0, "dazed as he falls: the wrap is offered, no blow down", g_signs.offers.lesson[signs::kTeachDown].offered);
}
// Item 103: he has no webs: a dazed one is struck down, never wrapped; no window of a web combo; his held trigger is nobody's wrap.
void no_webs_case() {
    struct Without {
        Without() { g_webless = true; }
        ~Without() { g_webless = false; }
    } without;
    Play p;
    p.foe(6, 0.1f, 1.4f).f.flags = signs::kFoeLies | signs::kFoeStunned, t_foes[0].f.pickable = false, t_foes[0].f.up_in = 2500;
    p.frame(30);
    check(p.count(kMarkTime, 6) == 0 && p.count(kMarkB, 6) == 0 && g_signs.offers.lesson[signs::kTeachWrap].offered == 0, "no webs: no wrap is offered", p.ov.mark_count);
    check(p.count(kMarkSlam, 6) == 1 && g_signs.offers.lesson[signs::kTeachDown].offered == 1, "... the blow down is, on a dazed one too", p.count(kMarkSlam, 6));
    p.fi.controls.right_trigger = 1, p.frame(30);
    check(!fight_wrap_offered(1), "... and his held trigger is no wrap: that hand takes hold");
    p.fi.controls.right_trigger = 0, p.frame(2);
    // (one who stands, struck, then the game's window: combo_case()'s own steps, where the sign shows)
    p.foe(2, 1.5f, 2), p.frame(5);
    t_hits.push_back(2), p.frame(2);
    t_combo = true, p.frame(4);
    check(p.count(kMarkTrigger) == 0, "... no web combo's sign", p.count(kMarkTrigger));
    g_webless = false, p.frame(2);
    check(p.count(kMarkTrigger, 2) == 1, "... webs given while the window is open: there it is", p.count(kMarkTrigger, 2));
    t_combo = false, p.frame(6);
    check(p.count(kMarkTime, 6) == 1, "webs given in the middle of the fight: the wrap is offered at once", p.ov.mark_count);
}
// 6. the web combo's window
void combo_case() {
    Play p;
    p.foe(1, 0, 2), p.foe(2, 1.5f, 2);
    p.frame(5);
    t_combo = true;
    p.frame(5);
    check(p.count(kMarkTrigger) == 0, "nobody was struck: nothing");
    t_combo = false, t_hits.push_back(2), p.frame(2);
    check(p.count(kMarkTrigger) == 0, "the game does not ask: nothing");
    t_combo = true, p.frame(4);
    const CombatMark* m = mark_of(p, kMarkTrigger, 2);
    check(m != nullptr && m->alpha > 0.9f && m->fill == 0 && p.count(kMarkB, 2) == 1, "the window open: the trigger by whom he struck, B, at once", m != nullptr ? m->alpha : -1);
    t_begins.push_back(69), p.frame();
    check(Play::lines("web_combo answered") == 1, "the web combo begins: told");
    t_combo = false, p.frame();
    check(p.count(kMarkTrigger) == 0, "the window shut: gone in that frame");
    for (int i = 0; i < 6; i++) t_combo = true, p.frame(40), t_combo = false, p.frame(20);
    check(g_signs.offers.lesson[signs::kTeachWebCombo].missed == 0, "let go by is no miss: he may do something better", g_signs.offers.lesson[signs::kTeachWebCombo].missed);
    t_foes[1].f.flags = signs::kFoeCounter, p.warn(2, moves::kSideUnknown), t_combo = true, p.frame(12);
    check(p.count(kMarkTrigger, 2) == 0 && p.count(kMarkCue, 2) == 1, "his blow on its way: that first");
    t_combo = false, p.frame(800);
    check(Play::lines("a web combo offered") >= 1, "told every 10 s");
}
// 9. a shield, an electric baton
void guard_case() {
    Play p;
    FoeSeen* f = &p.foe(1, 0, 1.6f, 150000).f;
    f->weapon = f->guards = f->armed = true, f->guard = 2000;
    p.foe(2, 1.5f, 2);
    p.frame(12);
    const CombatMark* m = mark_of(p, kMarkFist, 1);
    check(m != nullptr && m->fill == 0 && m->alpha > 0.9f && p.count(kMarkX, 1) == 1 && p.count(kMarkFist) == 1, "a shield up: the fist in an empty ring on it, X", p.ov.mark_count);
    check(Play::lines("has a shield up") == 1 && Play::lines("guard has 2000 points") == 1, "told once");
    f = &t_foes[0].f;
    p.hold(1, 0), p.blow(1, 1), f->guard = 1200, p.frame(12);
    m = mark_of(p, kMarkFist, 1);
    check(m != nullptr && std::fabs(m->fill - 0.4f) < 0.01f && p.count(kMarkArrow, 1) == 0 && p.count(kMarkStraight, 1) == 0, "a blow wears it down: the ring fills, in the place of the next blow's arrow", m != nullptr ? m->fill : -1);
    check(Play::lines("2000 points, then 1200 of 2000") == 1, "... told");
    t_begins.push_back(53), p.frame(20);
    const int clips = t_clips;
    t_sounds.clear(), f->guard = 0, p.frame(2);
    check(p.count(kMarkFist) == 0 && Play::lines("enemy 1 is open: his guard is broken") == 1 && Play::lines("by a counter (skill 53") == 1 && Play::lines("open answered") == 1, "a counter: broken at once, the sign gone, told", p.ov.mark_count);
    check(t_clips == clips + 2 && t_sounds.size() == 1 && t_sounds[0] == "power_hit", "... felt in both hands, heard");
    f->type = 150001, f->guard = 101600, f->weapon_ms = 2000, p.frame(12);
    check(p.count(kMarkCue, 1) == 1 && p.count(kMarkY, 1) == 1 && mark_of(p, kMarkCue, 1)->rank == kRankOpen && p.danger() == 0, "a baton with its current: the counter's lines wait on it, Y", p.ov.mark_count);
    p.frame(80), p.blow(1, 1);
    check(Play::lines("a blow on enemy 1 did nothing") == 1, "a blow on it is lost: told");
    t_foes[0].f.flags = signs::kFoeCounter, p.warn(1, moves::kSideUnknown), p.frame(12);
    check(p.count(kMarkCue, 1) == 1 && p.danger() >= 1, "he strikes: the danger's own sign alone", p.ov.mark_count);
    t_foes[0].f.flags = 0, p.frame(100), t_foes[0].f.weapon_ms = 11990, p.frame(2), t_foes[0].f.weapon = false, t_foes[0].f.weapon_ms = 0, p.frame(2);
    check(p.count(kMarkCue) == 0 && Play::lines("without its current by itself") == 1 && Play::lines("enemy 1 is open") == 1, "its current gone by itself: no sign, told as that");
    t_foes[0].f.weapon = true, g_settings.combat_prompts = false, p.frame(12);
    check(p.count(kMarkCue) == 0, "Arrows on enemies Off: none");
    g_settings.combat_prompts = true, t_boss = true, p.frame(3), t_boss = false;
    check(p.count(kMarkCue) == 0, "a boss: his fight is his own");
    p.frame(800);
    check(Play::lines("guards seen up") >= 1, "told every 10 s");
}
// 8. out of the air
void fly(Play& p, int state = kMoveAir) {
    g_body_state = state, p.gate.swinging = state == kMoveSwinging, t_move = state == kMoveSwinging ? 19 : 32;
    g_claims_here = (state == kMoveSwinging ? claims::kSwing : claims::kAir) | claims::kFight;
}
// A fist thrown ahead at so many m/s, over in 0.1 s.
void throw_at(Play& p, int h, float v) {
    claims::HandNow& k = g_claims_body.hand[h];
    k.valid = k.free = true, k.at.side = 0.1f, k.at.up = -0.1f, k.at.ahead = 0.4f, g_motion.shut[h] = true;
    k.way.ahead = v, k.speed = v, p.frame(8), k.way.ahead = 0, k.speed = 0, p.frame();
}
void dive_case() {
    Play p;
    p.foe(1, 0.5f, 6), p.foe(2, -4, 5);
    p.frame(12);
    check(p.count(kMarkStraight) == 0 && !p.in.dives, "on his feet: none");
    fly(p), p.frame(12);
    const CombatMark* m = mark_of(p, kMarkStraight, 1);
    check(m != nullptr && m->alpha > 0.9f && p.count(kMarkX, 1) == 1 && p.in.dives, "he falls, looks at him 6 m off: the ring with the dot, X; the motion is told", p.ov.mark_count);
    throw_at(p, 1, 1.4f);
    check(t_launch.empty() && t_webs_off == 0, "a slow hand: nothing");
    throw_at(p, 1, 3.5f);
    check(t_launch.size() == 1 && t_launch[0].y > 13 && t_launch[0].y < 17, "a fist: he flies at him", t_launch.empty() ? 0 : t_launch[0].y);
    check(t_webs_off == 1, "... and his webs let go: a rope still on would hold him back on its circle", t_webs_off);
    check(p.in.dives, "... and what is left of that stroke is no punch as well: the motion is told till he is there");
    t_foes[0].f.at[1] = 130, p.frame();
    check(t_hurt.size() == 1 && t_hurt[0].id == 1 && t_hurt[0].how == enemy_hurt::kDive && t_launch.size() == 2 && t_launch[1].y < 0, "there: struck, he stops before him", static_cast<double>(t_hurt.size()));
    p.frame(30);
    check(t_hurt.size() == 1 && t_webs_off == 1, "... once");
    g_body_state = kMoveStanding, g_claims_here = claims::kFeet | claims::kFight, p.frame(3);
    check(!p.in.dives, "there and on his feet: his blows are punches again");
    fly(p, kMoveSwinging), t_foes[0].f.at[1] = 600, t_wall = true, p.frame(80);
    check(p.count(kMarkStraight) == 0, "a wall between: none");
    t_wall = false, p.frame(80);
    check(p.count(kMarkStraight, 1) == 1, "on a web too, where the other signs rest");
    for (bool* f : {&g_glider_rides, &g_gliding, &g_flies}) {
        *f = true, p.frame(3);
        check(p.count(kMarkStraight) == 0 && !p.in.dives, "on the glider, gliding, flying: the drive has him, no throw takes him; his blows stay blows");
        *f = false, p.frame(80);
    }
    fly(p), t_move = signs::kFightFall, p.frame(60);
    check(!p.in.dives, "in the fight's own fall: X is the game's own attack");
    fly(p), g_settings.air_attack = false, p.frame(12);
    check(p.count(kMarkStraight) == 0 && !p.in.dives, "its option Off: none");
}
// World size: 125 of the game's units in a metre of the room (men 0.8 of their size), or 77 (1.3)
void size_case() {
    for (const float scale : {100.0f, 125.0f, 77.0f}) {
        Play p;
        const float man = 100 / scale;
        t_scale = scale;
        TestFoe* f = &p.foe(1, 0, 2);
        p.frame(12), p.hold(1, 0.5), p.frame(20);
        const CombatMark* m = mark_of(p, kMarkFist, 1);
        check(m != nullptr && std::fabs(m->at.y / man - 1.20f) < 0.12f, "the heavy punch's sign: at his chest at any World size", m != nullptr ? m->at.y / man : -1);
        g_motion.shut[1] = false, p.frame(100);
        f->f.guard = 300, f->f.type = 150000, f->f.weapon = f->f.guards = f->f.armed = true, p.frame(12);
        m = mark_of(p, kMarkFist, 1);
        check(m != nullptr && std::fabs(m->at.y / man - 1.02f) < 0.12f, "his guard's too", m != nullptr ? m->at.y / man : -1);
        f->f.guard = 0, p.frame(30);
        f->f.flags = signs::kFoeStunned | signs::kFoeLies, f->f.up_in = 6000, f->f.at[1] = 380, p.frame(12);
        check(p.count(kMarkTime, 1) == 1, "a dazed one 380 of the game's units off: it wraps him, the sign says so", p.ov.mark_count);
        f->f.at[1] = 430, p.frame(30);
        check(p.count(kMarkTime, 1) == 0, "430 off: it does not, no sign", p.ov.mark_count);
        // the ring: he points between two, the game's pick is by its own units
        f->f.flags = 0, f->f.at[1] = 690, f->f.up_in = 0, g_settings.combat_prompts = false, g_motion.shut[1] = true, p.frame(30);
        check(p.count(kMarkFloor, 1) == 1, "one 690 units off, a fist shut: the game's leap reaches him, the ring lies there", p.ov.mark_count);
        f->f.at[1] = 740, p.frame(30);
        check(p.count(kMarkFloor, 1) == 0, "740 off: it does not", p.ov.mark_count);
    }
}
void mash_case() {
    Play p;
    p.foe(1, 0, 1.2f), p.foe(2, 1, 1.5f);
    p.warn(2, moves::kSideUnknown);
    p.frame(12);
    p.gate.qte = p.gate.mash = true, p.gate.mash_gauge = 0;
    p.frame(12);
    const CombatMark* m = mark_of(p, kMarkFist, 1);
    check(m != nullptr && m->fill == 0 && p.count(kMarkX, 1) == 1 && p.ov.mark_count == 2, "the takedown's tap-fast: a fist in an empty ring by him, X, nothing else", p.ov.mark_count);
    p.gate.mash_gauge = 60, p.frame();
    m = mark_of(p, kMarkFist, 1);
    check(m != nullptr && m->fill > 0.59f && m->fill < 0.61f, "it fills as he strikes", m != nullptr ? m->fill : -1);
    p.gate.mash_gauge = 90, p.frame();
    p.gate.qte = p.gate.mash = false, p.gate.mash_gauge = 0, p.frame();
    check(p.count(kMarkFist) == 0 && Play::lines("its ring filled to 90 %") == 1 && Play::lines("takedown answered") == 1, "over: gone, told");
    p.gate.qte = p.gate.mash = true, p.gate.menus = true, p.frame();
    check(p.ov.mark_count == 0, "a menu: nothing");
    p.gate.menus = false, g_settings.combat_prompts = false, p.frame(3);
    check(p.ov.mark_count == 0, "Arrows on enemies Off: none", p.ov.mark_count);
}
// 4. the target ring
void ring_case() {
    Play p;
    g_settings.combat_prompts = false;
    p.foe(1, 0, 3), p.foe(2, 3, 3.5f);
    p.frame(12);
    check(p.count(kMarkFloor) == 0, "open hands, no trigger: no ring");
    g_motion.shut[1] = true;
    p.frame(12);
    check(p.count(kMarkFloor, 1) == 1 && p.count(kMarkFloor) == 1, "a fist shut: the one he looks at", p.ov.mark_count);
    const CombatMark* m = mark_of(p, kMarkFloor, 1);
    if (m != nullptr) check(std::fabs(m->at.x) < 0.01f && std::fabs(m->at.z + 3) < 0.01f && m->at.y < 0.1f, "at his feet", m->at.z);
    t_hits.push_back(1);
    p.frame();
    g_motion.shut[1] = false;
    p.fi.hand_valid[0] = true, p.fi.controls.left_trigger = 0.3f;
    p.fi.hand_aim[0].position = Vec3{-0.2f, 1.2f, -0.4f}, p.fi.hand_aim[0].orientation = quest::yaw_quat(-0.79f);
    p.frame(4);
    check(p.count(kMarkFloor, 1) == 1, "another one is held for a moment: no flicker");
    p.frame(12);
    check(p.count(kMarkFloor, 2) == 1 && p.count(kMarkFloor) == 1, "a trigger half down: the one that hand points at", p.ov.mark_count);
    g_hand_full[0] = true;  // (the pistol in it: its trigger is no web's)
    p.frame(14);
    check(p.count(kMarkFloor) == 0, "that hand holds the pistol: no ring of a web's", p.ov.mark_count);
    g_motion.shut[1] = true;
    p.frame(14);
    check(p.count(kMarkFloor, 1) == 1 && p.count(kMarkFloor) == 1, "... and the other hand's fist has its own", p.ov.mark_count);
    g_hand_full[0] = g_motion.shut[1] = false;
    p.fi.controls.left_trigger = 0;
    p.frame(14);
    check(p.count(kMarkFloor) == 0, "let be: gone");
    g_motion.shut[0] = false, g_settings.combat_prompts = true;  // (foe 2 is not the target: no arrow of the next blow hides a ring on him)
    p.fi.controls.left_trigger = 0.3f;
    p.frame(14);
    check(p.count(kMarkFloor, 2) == 1, "with the arrows on too: the ring on one who is not the target", p.ov.mark_count);
    g_settings.target_ring = false;
    p.frame(14);
    check(p.count(kMarkFloor) == 0, "its option Off: none", p.ov.mark_count);
    p.fi.controls.left_trigger = 0, g_motion.shut[0] = true;
    g_settings.target_ring = true, g_settings.combat_prompts = true;
    p.warn(1, moves::kSideUnknown);
    p.frame(12);
    check(p.count(kMarkCue, 1) == 1 && p.count(kMarkFloor, 1) == 0, "a danger on him: no ring as well");
    p.frame(800);
    check(Play::lines("the target ring shown") >= 1, "told every 10 s");
    p.hz = 120, g_settings.combat_prompts = false, p.frame(1300), g_log.clear(), p.frame(1220);
    double shown = 0;
    for (const std::string& s : g_log) if (const auto k = s.find("the target ring shown "); k != std::string::npos) shown = std::atof(s.c_str() + k + 22);
    check(shown > 9.5 && shown < 10.5, "at 120 frames a second its seconds are seconds", shown);
}
const Case kCases[] = {
    {"his guard", guard_case}, {"out of the air", dive_case}, {"the web combo", combo_case}, {"one who lies", down_case}, {"one who lies dazed", down_dazed_case}, {"the tap-fast", mash_case},
    {"heavy punch", heavy_case}, {"target ring", ring_case}, {"World size", size_case},
    {"whose the held web is", dazed_whose_case},
    {"dazed", dazed_case}, {"dazed, held in vain", dazed_held_case}, {"no webs", no_webs_case},
    {"danger", danger_case}, {"counter", counter_case}, {"far shot", far_shot_case}, {"two in view", two_case}, {"cut away", unseen_case}, {"the finisher", finisher_case}, {"the gate", gate_case}, {"what he learns", learnt_case},
};
