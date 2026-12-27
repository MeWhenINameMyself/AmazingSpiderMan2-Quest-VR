// 1.0.1 (item 99, vr/fight_signs.h; part of tasm2vr.cpp): the fight's signs on the frame. After the game's step
// (fight_signs_step, from combat51_after_step): the enemies as the game has them (lying, stunned, to be countered, to be dodged),
// in the room. As the marks are planned (fight_signs_marks): what each sign says to do, its button while he has not learned it, at
// most one on an enemy and two in view. What he did (fight_signs_pad, after the pad's frame): the sign answered, after how long.

struct FightPlay {
    static constexpr int kFoes = 16;
    signs::Foe foes[kFoes];
    int foe_n = 0;
    double foes_at = -10;
    signs::Offers offers;
    signs::Window win[moves::kWarnMost];
    int win_n = 0;
    bool loaded = false;
    int forgot = 0;
    double save_at = 0, line_at = 0, over_at = -10, up_at = -10;
    bool over_missed = false, shown_was = false;
    long most_signs = 0, cut_marks = 0, reads = 0;
    double cost_ms = 0;
    long frames = 0;
    // 2. the dazed ones, and how long a web is held (the trigger of an open hand, or B)
    signs::Dazes dazes;
    double pulled_at[2] = {-1, -1}, wrap_for[2] = {0, 0}, b_at = -1, wrap_near = -10, wrap_told = -10;
    int held_by = -1;              // 0, 1 a hand's trigger, 2 B
    double held_for = 0;
    int down_id = -1;              // 5. whose chevrons stand
    double down_from = 0, down_seen = -10;
    // 4. the target ring
    signs::RingPick ring;
    int ring_hand = -1;            // the hand whose web it is for, -1: a fist's
    double ring_s = 0, marks_at = 0;
    long ring_right = 0, ring_other = 0;
    int dazed[kFoes] = {}, dazed_n = 0;  // who was dazed a step ago, to know him tied
    struct Seen { int enemy = -1, rank = 0, kind = 0; } seen[2];  // the signs in view, for the recorder (rule 88)
    int seen_n = 0;
};
FightPlay g_signs;

const signs::Foe* fight_foe(int id) {
    for (int i = 0; i < g_signs.foe_n && id >= 0; i++) {
        if (g_signs.foes[i].id == id) return &g_signs.foes[i];
    }
    return nullptr;
}
std::string fight_lessons_file() { return g_settings.data_folder + "/vr_fight_signs.txt"; }
void fight_lessons_load() {
    signs::Offers& o = g_signs.offers;
    if (g_signs.loaded && g_signs.forgot == hints_forgotten()) return;
    const bool again = g_signs.loaded;
    g_signs.loaded = true;
    g_signs.forgot = hints_forgotten();
    for (auto& l : o.lesson) l = signs::Lesson{};
    if (again) {
        std::remove(fight_lessons_file().c_str());
        LOGI("vr: 1.0.1 fight signs: the buttons beside them are shown as to a new player again (Show hints again)");
        return;
    }
    std::ifstream in(fight_lessons_file());
    std::string line;
    while (std::getline(in, line)) signs::read_lesson(line.c_str(), o.lesson);
    LOGI("vr: 1.0.1 fight signs: on (arrows on enemies %d, the buttons beside them: %s)", g_settings.combat_prompts,
         g_settings.fight_buttons == 0 ? "off" : g_settings.fight_buttons == 1 ? "as needed" : "always");
}
void fight_lessons_save(double now) {
    if (!g_signs.offers.changed || now < g_signs.save_at) return;
    g_signs.save_at = now + 10.0;
    g_signs.offers.changed = false;
    char text[600];
    const int n = signs::write_lessons(g_signs.offers.lesson, text, sizeof text);
    std::ofstream out(fight_lessons_file(), std::ios::binary | std::ios::trunc);
    out.write(text, n);
}

// The button that stands beside a sign (a mark kind), kMarkNone: none. Offered from now if it was not.
int fight_button(int teach, int enemy, double now) {
    const signs::Offer* o = g_signs.offers.show(teach, enemy, g_settings.fight_buttons, now);
    return o != nullptr && o->button ? signs::button_mark(signs::kTeachRows[teach].button, g_settings.left_handed) : kMarkNone;
}
void fight_done(int teach, int enemy, double now, const char* how) {
    const double ms = g_signs.offers.done(teach, enemy, now);
    if (ms < 0) return;
    g_tale.met++;
    TVR_LOG_LIMITED(600, kInfo, "vr: 1.0.1 fight signs: %s answered %.0f ms after its sign, by %s (enemy %d)", signs::kTeachRows[teach].key, ms, how, enemy);
}

void fight_wrapped(int id, const char* by, double now);
#include "vr/fight_moves.inl"
#include "vr/fight_guard.inl"
#include "vr/fight_dive.inl"

// Is one of its options On (then the enemies are read)?
bool fight_signs_on() { return g_settings.combat_prompts || g_settings.target_ring || g_settings.heavy_punch || g_settings.ground_blow || g_settings.air_attack; }
// Before the motion: a blow down reaches one who lies (as the last step left them).
bool fight_downed() { return g_c51.gate && g_fm.down >= 0; }
// After the game's step, the room's map of it known (combat51_after_step). `on`: a fight in first person, one of its options on.
void fight_signs_step(bool on, const WorldFromRoom& w, const quest::FrameInfo& fi, double now) {
    FightPlay& s = g_signs;
    s.seen_n = 0;
    s.foe_n = 0;
    if (!on) s.pulled_at[0] = s.pulled_at[1] = s.b_at = -1, g_fm.armed[0].on = g_fm.armed[1].on = false, fight_heavy_clear();
    g_fm.down = -1, g_fm.down_why = signs::kDownNobody;
    fight_answers(now);
    if (on) fight_combo(now);
    else g_fm.combo = false, g_fm.combo_on = -1;
    if (!on) g_fd.on = g_fd.to = -1, g_fg.on = -1;
    if (!on || !w.valid || w.scale < 1e-3f) return;
    const auto t0 = std::chrono::steady_clock::now();
    fight_lessons_load();
    FoeSeen f[FightPlay::kFoes];
    const int n = foe_states(f, FightPlay::kFoes, 30.0f * w.scale);
    s.reads++;
    const Vec3 neck = fi.views_valid ? quest::neck_of(fi.head) : fi.head.position;
    for (int i = 0; i < n; i++) {
        signs::Foe& a = s.foes[s.foe_n];
        a = signs::Foe{};
        a.feet = room_of(w, f[i].at);
        if (!contact::finite(a.feet)) continue;
        a.id = f[i].id, a.type = f[i].type, a.flags = f[i].flags, a.avoid = f[i].avoid, a.air = f[i].air, a.target = f[i].target;
        a.left = static_cast<float>(f[i].up_in) * 0.001f, a.health = f[i].health;
        a.guard = signs::guard_up(f[i].weapon, f[i].guards, f[i].armed, f[i].guard) ? f[i].guard : 0, a.weapon_ms = f[i].weapon_ms;
        if (a.guard > 0 && combat_enemy_boss(a.id)) a.guard = 0;  // (a boss's fight is his own)
        Vec3 d = a.feet - neck;
        d.y = 0;
        a.dist = quest::length(d);
        a.tall = std::clamp(100.0f / w.scale, 0.2f, 5.0f);
        s.foe_n++;
    }
    s.foes_at = now;
    fight_down_look(s.foes, s.foe_n, fi.head.position, quest::rotate(fi.head.orientation, Vec3{0, 0, -1}));
    fight_guard_look(fi.head.position, quest::rotate(fi.head.orientation, Vec3{0, 0, -1}), now);
    fight_dive_lands(w, fi, now);
    fight_dive_look(w, fi, g_settings.air_attack, now);
    // who was dazed and is tied now: wrapped
    for (int i = 0; i < s.foe_n; i++) {
        const signs::Foe& f = s.foes[i];
        bool was = false;
        for (int j = 0; j < s.dazed_n; j++) was = was || s.dazed[j] == f.id;
        if (was && (f.flags & signs::kFoeTied) != 0) fight_wrapped(f.id, "he is tied", now);
    }
    s.dazed_n = 0;
    for (int i = 0; i < s.foe_n; i++) {
        if ((s.foes[i].flags & signs::kFoeStunned) == 0 || (s.foes[i].flags & signs::kFoeTied) != 0) continue;
        s.dazed[s.dazed_n++] = s.foes[i].id;
        if (s.dazes.since(s.foes[i].id, now) < 0) {
            TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 fight signs: enemy %d lies dazed for %.1f s, %.1f m off%s", s.foes[i].id, static_cast<double>(s.foes[i].left), static_cast<double>(s.foes[i].dist),
                            s.foes[i].dist > signs::kWrapReach * s.foes[i].tall ? " (further than the game wraps: 400 of its units)" : "");
        }
        s.dazes.share(s.foes[i], now);
    }
    // the game's own window of each live warning
    const moves::Warnings& ws = g_c51.warns;
    signs::Window next[moves::kWarnMost];
    int k = 0;
    for (int i = 0; i < ws.n; i++) {
        signs::Window a;
        a.enemy = ws.w[i].enemy, a.at = ws.w[i].at;
        for (int j = 0; j < s.win_n; j++) {
            if (s.win[j].enemy == a.enemy && s.win[j].at == a.at) a = s.win[j];
        }
        const bool was = a.over;
        const signs::Foe* foe = fight_foe(a.enemy);
        a.step(foe != nullptr ? foe->flags : 0u, now);
        if (a.over && !was) {
            s.over_at = now, s.over_missed = !ws.w[i].answered;
            TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 fight signs: enemy %d's blow (template %d): the game's own window %.0f ms, from %.0f ms after the warning; %s",
                            a.enemy, foe != nullptr ? foe->type : 0, a.ms(), (a.from - a.at) * 1000.0, ws.w[i].answered ? "answered" : "not answered");
        }
        next[k++] = a;
    }
    std::copy(next, next + k, s.win);
    s.win_n = k;
    s.cost_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    s.frames++;
}

// What the danger on that enemy asks of him now; false: his blow is over.
bool fight_danger(int enemy, signs::DangerLook& l) {
    int side = moves::kSideUnknown;
    for (int i = 0; i < g_c51.warns.n; i++) {
        if (g_c51.warns.w[i].enemy == enemy) side = g_c51.warns.w[i].side;
    }
    for (int i = 0; i < g_signs.win_n; i++) {
        if (g_signs.win[i].enemy == enemy && g_signs.win[i].over) return false;
    }
    l.foe = fight_foe(enemy);
    l.d = signs::danger_of(side, l.foe);
    return true;
}

bool fight_can_wrap() {
    for (int i = 0; i < g_signs.foe_n; i++) if (signs::can_wrap(g_signs.foes[i])) return true;
    return false;
}
// How long his web has been held: an open hand's trigger, or the web button itself.
void fight_web_hold(const quest::FrameInfo& fi, const MotionEvents& mev, double now) {
    FightPlay& s = g_signs;
    const float t[2] = {fi.controls.left_trigger, fi.controls.right_trigger};
    s.held_for = 0, s.held_by = -1;
    for (int h = 0; h < 2; h++) {
        const bool down = t[h] > (s.pulled_at[h] >= 0 ? 0.35f : 0.55f) && !g_motion.fist(h) && !g_hand_full[h];  // (a full hand's trigger is what it holds)
        s.pulled_at[h] = down ? (s.pulled_at[h] >= 0 ? s.pulled_at[h] : now) : -1;
        if (down && now - s.pulled_at[h] >= s.held_for) s.held_for = now - s.pulled_at[h], s.held_by = h;
    }
    const bool b = g_settings.left_handed ? fi.controls.y : fi.controls.b;
    s.b_at = b ? (s.b_at >= 0 ? s.b_at : now) : -1;
    if (b && now - s.b_at >= s.held_for) s.held_for = now - s.b_at, s.held_by = 2;
    (void)mev;
}
// Is that hand's held web a dazed one's wrap now (then it is no web on a person, people_play.inl)? The pull that wrapped him is spent until it
// is let go; one the game did not take after kWrapGivesUp is the hand's own again.
bool fight_wrap_offered(int h) {
    FightPlay& s = g_signs;
    if (g_webless) return false;  // (item 103)
    const signs::Foe* near = nullptr;
    for (int i = 0; i < s.foe_n; i++) if (signs::can_wrap(s.foes[i]) && (near == nullptr || s.foes[i].dist < near->dist)) near = &s.foes[i];
    const double from = h >= 0 && h < 2 ? s.pulled_at[h] : -1;
    if (from >= 0 && s.wrap_told >= from) return true;
    if (near == nullptr) return false;
    const bool gives_up = from >= 0 && s.foes_at - from > signs::kWrapGivesUp;
    if (from >= 0 && s.foes_at - from > signs::kWrapHold && s.wrap_for[h] != (gives_up ? -from : from)) {
        s.wrap_for[h] = gives_up ? -from : from;
        TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 fight signs: the %s hand's held web %s (enemy %d, dazed, %.1f m off)", h == 0 ? "left" : "right",
                        gives_up ? "was not taken by the game as a wrap: it goes to whom it points at" : "is the wrap of a dazed one, no web on a person", near->id, static_cast<double>(near->dist));
    }
    return !gives_up;
}
// The game's own wrap of a dazed one begins (its SuperSeal, skill 78), or one seen dazed is tied.
void fight_wrapped(int id, const char* by, double now) {
    FightPlay& s = g_signs;
    if (now - s.wrap_told < 1.0) return;
    s.wrap_told = now;
    fight_done(signs::kTeachWrap, id, now, by);
    for (int h = 0; h < 2; h++) {  // (its own feel: drawn tight, the holding hand harder)
        const float k = s.held_by == h ? 1.0f : 0.45f;
        clip(h, now, 0.50f * k, 0.05f, 0.04f, kFeelCombat), clip(h, now + 0.12, 0.70f * k, 0.05f, 0.04f, kFeelCombat), clip(h, now + 0.26, 0.95f * k, 0.09f, 0.20f, kFeelCombat);
    }
    TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 fight signs: enemy %d is wrapped (%s; the web held %.0f ms by %s)", id, by, s.held_for * 1000.0, s.held_by == 2 ? "B" : s.held_by == 0 ? "the left hand" : s.held_by == 1 ? "the right hand" : "nobody now");
}
void fight_began(int skill, double now) {  // (an attack of his begins: combat_begins_frame)
    if (skill == 78) fight_wrapped(-1, "the game's wrap began", now);
    fight_combo_began(skill, now), fight_guard_began(skill, now);
}

// After the pad's frame: what he did about it.
void fight_signs_pad(const MotionEvents& mev, const quest::FrameInfo& fi, double now) {
    FightPlay& s = g_signs;
    const double held_was = s.held_for;
    const int by_was = s.held_by;
    fight_web_hold(fi, mev, now);
    fight_heavy(mev, g_c51.gate && g_claims_body.fight && !g_claims_body.sign, now);
    if (g_c51.gate) fight_ground(mev, now);
    fight_dive_pad(mev, now);
    if (mev.finisher_by != 0) fight_done(signs::kTeachFinisher, -1, now, moves::finisher_name(mev.finisher_by));
    if (held_was > 0.9 && s.held_for < held_was && fight_can_wrap() && now - s.wrap_told > 1.5) {
        float near = 99;
        for (int i = 0; i < s.foe_n; i++) if (signs::can_wrap(s.foes[i])) near = std::min(near, s.foes[i].dist);
        TVR_LOG_LIMITED(30, kInfo, "vr: 1.0.1 fight signs: the web was held %.0f ms (%s) with a dazed one %.1f m off and the game wrapped nobody", held_was * 1000.0, by_was == 2 ? "B" : "a trigger", static_cast<double>(near));
    }
    const bool dodge = mev.dodged || mev.swipe.counted, strike = mev.counter_enemy >= 0 || mev.guard || mev.countered[0] || mev.countered[1];
    if (dodge || strike) {
        const char* how = mev.swipe.counted ? "a swipe the arrow's way" : mev.dodged ? (mev.dodge_way < 0 ? "a lean to the left" : mev.dodge_way > 0 ? "a lean to the right" : "a duck")
                          : mev.guard ? "both forearms" : mev.counter_enemy >= 0 ? "a blow toward him" : "a palm push";
        bool any = false;
        for (int i = 0; i < g_c51.warns.n; i++) {
            const moves::Warn& w = g_c51.warns.w[i];
            if (now - w.at > moves::kWarnLive || (mev.counter_enemy >= 0 && w.enemy != mev.counter_enemy)) continue;
            signs::DangerLook l;
            if (!fight_danger(w.enemy, l)) continue;
            any = true;
            fight_done(l.d.answer == signs::kAnswerDodge ? signs::kTeachDodge : signs::kTeachCounter, w.enemy, now, how);
        }
        if (!any && s.over_missed && now - s.over_at < 0.8) {
            s.over_missed = false;
            TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 fight signs: %s came %.0f ms after the blow's window had closed", how, (now - s.over_at) * 1000.0);
        }
    }
}

// The signs of this frame, over marks::plan's (`n` of them). `gate`: every sign may show; `danger`: only the game's own dodge arrow is
// up: the danger's alone.
int fight_reached(const quest::FrameInfo& fi, const marks::MarkIn& in);
int fight_signs_marks(CombatMark* m, int n, const marks::MarkIn& in, const quest::FrameInfo& fi, bool gate, bool danger, double now) {
    FightPlay& s = g_signs;
    g_fm.mash_from = g_fm.mash >= 0 && fi.views_valid ? (g_fm.mash_from >= 0 ? g_fm.mash_from : now) : -1;
    if (g_fm.mash >= 0 && g_settings.combat_prompts && in.gate) {  // 5. the takedown's tap-fast: its ring alone, on the one it is about
        const signs::Foe* f = fight_foe(combat_target_id());
        for (int i = 0; i < s.foe_n && f == nullptr; i++) if (s.foes[i].dist < 3.0f && (s.foes[i].flags & signs::kFoeTied) == 0) f = &s.foes[i];
        n = f != nullptr ? signs::mash_marks(*f, g_fm.mash, static_cast<float>(now - g_fm.mash_from), in, fight_button(signs::kTeachMash, f->id, now), m, kCombatMarksMax) : 0;
    } else if (g_fd.on >= 0 && !danger && g_c51.dive_gate) {  // 8. from the air: that sign alone
        n = fight_dive_marks(in, m, kCombatMarksMax, now);
    } else if (gate || danger) {
        n = signs::dress_dangers(m, n, kCombatMarksMax, in, [&](int enemy, signs::DangerLook& l) {
            if (!fight_danger(enemy, l)) return false;
            l.glyph = fight_button(l.d.answer == signs::kAnswerDodge ? signs::kTeachDodge : signs::kTeachCounter, enemy, now);
            return true;
        });
        for (int i = 0, k = n; i < k && gate && n < kCombatMarksMax; i++) {  // the finisher's chevrons: its button beside them
            if (m[i].rank != kRankFinisher) continue;
            const int glyph = fight_button(signs::kTeachFinisher, m[i].enemy, now);
            if (glyph != kMarkNone) m[n] = m[i], m[n].kind = glyph, m[n].size = m[i].size * 0.52f, m[n].fill = 1, m[n].at = m[i].at + in.right * (m[i].size * 1.60f), n++;
        }
        if (gate && g_settings.combat_prompts) n = fight_guard_marks(m, n, in, now);  // 9. what opens his guard
        const float heavy = gate && g_settings.combat_prompts ? fight_heavy_charge() : 0.0f;
        const int reached = gate ? fight_reached(fi, in) : -1;
        if (const signs::Foe* f = heavy >= signs::kHeavyShows ? fight_foe(reached) : nullptr; f != nullptr) {  // 3. the heavy punch
            s.offers.show(signs::kTeachHeavy, f->id, g_settings.fight_buttons, now);
            n += signs::heavy_marks(*f, heavy, static_cast<float>(now - g_fm.held_from), in, m + n, kCombatMarksMax - n);
        }
        if (const int id = s.ring.step(reached, now); id >= 0 && g_settings.target_ring) {  // 4. the target ring
            if (const signs::Foe* f = fight_foe(id); f != nullptr && gate && n < kCombatMarksMax) m[n++] = signs::ring_mark(*f, now - s.ring.since), s.ring_s += std::clamp(now - s.marks_at, 0.0, 0.1);
        }
        if (gate && g_settings.combat_prompts && !g_webless) {  // 2. the dazed ones (item 103: he has no web to wrap them in)
            for (int i = 0; i < s.foe_n && n < kCombatMarksMax; i++) {
                const signs::Foe& f = s.foes[i];
                if (!signs::can_wrap(f)) continue;
                const float share = s.dazes.share(f, now);
                n += signs::wrap_marks(f, share, static_cast<float>(s.held_for / signs::kWrapHold), static_cast<float>(now - s.dazes.since(f.id, now)), in, fight_button(signs::kTeachWrap, f.id, now), m + n, kCombatMarksMax - n);
            }
        }
        if (const signs::Foe* f = gate && g_settings.combat_prompts && g_fm.combo && !g_webless ? fight_foe(g_fm.combo_on) : nullptr; f != nullptr && n < kCombatMarksMax) {  // 6. the web combo
            n += signs::combo_marks(*f, static_cast<float>(now - g_fm.combo_from), in, fight_button(signs::kTeachWebCombo, f->id, now), m + n, kCombatMarksMax - n);
        }
        if (gate && g_settings.combat_prompts && g_settings.ground_blow) {  // 5. one who lies near, not dazed: strike down
            const signs::Foe* f = fight_foe(g_fm.down);
            for (int i = 0; i < s.foe_n && f == nullptr; i++) if (signs::can_down(s.foes[i]) && s.foes[i].dist <= signs::kDownShows) f = &s.foes[i];
            if (f != nullptr && (g_webless || !signs::can_wrap(*f))) {
                if (f->id != s.down_id || now - s.down_seen > 0.3) s.down_id = f->id, s.down_from = now;
                s.down_seen = now;
                int k = 0;  // (the next blow's arrow on him says the same: once)
                for (int i = 0; i < n; i++) if (m[i].enemy != f->id || m[i].rank != kRankNext) m[k++] = m[i];
                n = k;
                s.offers.show(signs::kTeachDown, f->id, g_settings.fight_buttons, now);
                n += signs::down_marks(*f, f->id == g_fm.down, static_cast<float>(now - s.down_from), in, m + n, kCombatMarksMax - n);
            }
        }
        const int was = n;
        n = signs::cut(m, n, signs::kSignsMost, gate ? 0 : static_cast<int>(kRankDanger));
        s.cut_marks += was - n;
    } else {
        n = 0;
    }
    s.offers.drawn(m, n, now);
    s.seen_n = 0;
    for (int i = 0; i < n && s.seen_n < 2; i++) {
        if (m[i].kind >= kMarkA && m[i].kind <= kMarkY) continue;  // (a button is no sign of its own)
        if (s.seen_n == 0 || s.seen[0].enemy != m[i].enemy) s.seen[s.seen_n++] = FightPlay::Seen{m[i].enemy, m[i].rank, m[i].kind};
    }
    if (n > 0) s.up_at = now;
    // the game's own flat arrow for that blow: unseen while ours stands on the enemy and points the same way, never else
    bool same = false;
    for (int i = 0; i < n && danger && g_c51.qte_side >= 0; i++) {
        signs::DangerLook l;
        same = same || (m[i].rank == kRankDanger && m[i].kind == kMarkArrow && m[i].own && m[i].alpha > 0.3f && fight_danger(m[i].enemy, l) && l.d.side == g_c51.qte_side);
    }
    hide_blow_arrow(same);
    signs::Ended e[signs::Offers::kMost];
    const int k = s.offers.sweep(now, !gate && !danger && g_fm.mash < 0 && g_fd.on < 0, e, signs::Offers::kMost);
    for (int i = 0; i < k; i++) {
        if (e[i].done) continue;
        g_tale.missed++;
        TVR_LOG_LIMITED(600, kInfo, "vr: 1.0.1 fight signs: %s on enemy %d stood %.0f ms and was not answered", signs::kTeachRows[e[i].teach].key, e[i].enemy, e[i].lasted * 1000.0);
    }
    fight_lessons_save(now);
    s.marks_at = now;
    return n;
}

// 4. The one the next web or blow goes to, by the rule the game's pick is given (game_events.cpp combat_target_pick: that hand's line; for a
// fist not yet on its way: where he looks, and the game's own target when nobody is there).
int fight_reached(const quest::FrameInfo& fi, const marks::MarkIn& in) {
    FightPlay& s = g_signs;
    const float t[2] = {fi.controls.left_trigger, fi.controls.right_trigger};
    s.ring_hand = -1;
    bool fist = false;
    for (int h = 0; h < 2; h++) {
        fist = fist || g_motion.fist(h);
        if (!g_motion.fist(h) && !g_hand_full[h] && fi.hand_valid[h] && t[h] >= signs::kHalfDown && (s.ring_hand < 0 || t[h] > t[s.ring_hand])) s.ring_hand = h;
    }
    if (!fist && s.ring_hand < 0) return -1;
    const bool web = s.ring_hand >= 0;
    AimReach r = aim_reach(web);
    // (that rule's axes: z up, its lengths in the game's units: `per` of them in a metre of the room)
    const float per = s.foe_n > 0 ? 100.0f / s.foes[0].tall : 100.0f;
    float pts[FightPlay::kFoes][3];
    int who[FightPlay::kFoes], n = 0;
    for (int i = 0; i < s.foe_n; i++) {
        const signs::Foe& f = s.foes[i];
        if ((f.flags & (signs::kFoeLies | signs::kFoeTied)) != 0) continue;
        const Vec3 mid = signs::on_him(f, 1.2f);
        pts[n][0] = mid.x * per, pts[n][1] = -mid.z * per, pts[n][2] = mid.y * per, who[n++] = i;
    }
    const Vec3 from = web ? fi.hand_aim[s.ring_hand].position : in.eye, way = quest::rotate(web ? fi.hand_aim[s.ring_hand].orientation : fi.head.orientation, Vec3{0, 0, -1});
    const float o[3] = {from.x * per, -from.z * per, from.y * per}, d[3] = {way.x, -way.z, way.y};
    const int i = pick_along_line(o, d, pts, n, r.cone, r.max_dist, r.radius);
    if (i >= 0) return s.foes[who[i]].id;
    for (int k = 0; k < n; k++) if (s.foes[who[k]].target && s.foes[who[k]].dist * per <= r.max_dist) return s.foes[who[k]].id;
    return -1;
}
// A blow of his landed on that one: the ringed one?
void fight_hit(int id, const blows::Throw* t, double now) {
    FightPlay& s = g_signs;
    fight_heavy_lands(id, t, now);
    fight_guard_hit(id, now);
    g_fm.combo_on = id;
    if (s.ring.id < 0 || now - s.ring.since < 0.05) return;
    (id == s.ring.id ? s.ring_right : s.ring_other)++;
}

void fight_signs_line(double now) {  // every 10 s of a fight
    FightPlay& s = g_signs;
    if (now - s.line_at < 10.0) return;
    s.line_at = now;
    std::string line;
    for (int t = 0; t < signs::kTeaches; t++) {
        signs::Tally& a = s.offers.tally[t];
        if (a.offered == 0 && a.done == 0 && a.missed == 0) continue;
        char part[160];
        std::snprintf(part, sizeof part, "%s%s offered %ld, answered %ld (%.0f ms, slowest %.0f), missed %ld", line.empty() ? "" : "; ", signs::kTeachRows[t].key,
                      a.offered, a.done, a.done > 0 ? a.ms / static_cast<double>(a.done) : 0.0, a.ms_most, a.missed);
        line += part;
        a = signs::Tally{};
    }
    LOGI("vr: 1.0.1 fight signs over 10 s: %s; marks kept back (one sign an enemy, two in view) %ld; enemies read %.3f ms a frame", line.empty() ? "none offered" : line.c_str(),
         s.cut_marks, s.cost_ms / static_cast<double>(std::max(1L, s.frames)));
    if (s.ring_s > 0) LOGI("vr: 1.0.1 fight signs over 10 s: the target ring shown %.1f s; blows landed on the ringed one %ld, on another %ld", s.ring_s, s.ring_right, s.ring_other);
    s.ring_s = 0, s.ring_right = s.ring_other = 0;
    fight_moves_line();
    fight_guard_line();
    s.cut_marks = 0, s.cost_ms = 0, s.frames = 0;
}
