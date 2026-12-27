// 1.0.1 (item 99, slice 9; inside fight_play.inl): the enemies' guards. While one is up the game gives a blow none of his life: the sign on it says
// what opens him, the log what became of each blow. The rules and what the game does: vr/fight_signs.h (9).
struct FightGuard {
    signs::Guards all;
    int on = -1;                  // whose guard wears the sign
    double since = 0;
    int breaker = 0;              // the last of his moves that opens a guard by itself (a skill), and when it began
    double breaker_at = -10, lost_at = -10;
    long ups = 0, blows = 0, lost = 0, opened = 0, by_move = 0, ran_out = 0;
};
FightGuard g_fg;

const char* fight_guard_name(int type) { return signs::foe_kind(type) == signs::kShield ? "a shield" : signs::foe_kind(type) == signs::kBaton ? "an electric baton" : "a guard"; }
// After the game's step, the enemies read.
void fight_guard_look(const Vec3& eye, const Vec3& look, double now) {
    FightGuard& s = g_fg;
    FightPlay& p = g_signs;
    for (int i = 0; i < p.foe_n; i++) {
        const signs::Foe& f = p.foes[i];
        signs::Guards::One* o = nullptr;
        const auto c = s.all.step(f, now, o);
        const bool baton = signs::foe_kind(f.type) == signs::kBaton;
        if (c == signs::Guards::kUp) {
            s.ups++;
            TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 fight signs: enemy %d (template %d) has %s up, %.1f m off: %s", f.id, f.type, fight_guard_name(f.type), static_cast<double>(f.dist),
                            baton ? "no blow hurts him while it has its current; a counter takes it off" : "blows wear it down, a counter breaks it");
            if (!baton) TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 fight signs: ... enemy %d's guard has %d points", f.id, f.guard);
        } else if (c == signs::Guards::kWorn) {
            s.blows++;
            TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 fight signs: a blow on enemy %d's guard: %d points, then %d of %d", f.id, o->was, o->points, o->whole);
        } else if (c == signs::Guards::kRanOut) {
            s.ran_out++;
            TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.1 fight signs: enemy %d's baton is without its current by itself after %.1f s: blows hurt him for 10 s", f.id, now - o->since);
        } else if (c == signs::Guards::kOpened && f.health > 0 && (f.flags & signs::kFoeTied) == 0) {
            const bool by_move = now - s.breaker_at < signs::kOpensWithin;
            s.opened++, s.by_move += by_move ? 1 : 0;
            const char* how = !by_move ? "blows" : s.breaker == 69 ? "the web combo" : "a counter";
            fight_done(baton ? signs::kTeachCurrent : signs::kTeachOpen, f.id, now, how);
            for (int h = 0; h < 2; h++) clip(h, now, 0.90f, 0.07f, 0.20f, kFeelCombat);
            hit_stop_ask(60);
            fight_sound("power_hit", 1.0f, f.id);
            TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 fight signs: enemy %d is open: his %s after %.1f s and %d blows on it, by %s (skill %d, %.0f ms after it began)", f.id,
                            baton ? "baton has no current" : "guard is broken", now - o->since, o->blows, how, by_move ? s.breaker : 0, by_move ? (now - s.breaker_at) * 1000.0 : -1.0);
        }
    }
    const int i = signs::open_pick(p.foes, p.foe_n, eye, look), id = i >= 0 ? p.foes[i].id : -1;
    if (id != s.on) s.on = id, s.since = now;
}
void fight_guard_began(int skill, double now) {
    if (signs::breaks_guard(skill)) g_fg.breaker = skill, g_fg.breaker_at = now;
}
// A blow of his landed on that one.
void fight_guard_hit(int id, double now) {
    FightGuard& s = g_fg;
    const signs::Guards::One* o = s.all.of(id);
    if (o == nullptr || o->kind != signs::kGuardCurrent || now - s.breaker_at < signs::kOpensWithin) return;
    s.lost++;
    if (now - s.lost_at < 1.0) return;
    s.lost_at = now;
    TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 fight signs: a blow on enemy %d did nothing: his baton has its current (for %.1f s more, or until he is countered)", id, static_cast<double>(signs::kCurrentFor - o->ms) * 0.001);
}
// Its sign, in the place of the next blow's arrow on him. How many marks there are now.
int fight_guard_marks(CombatMark* m, int n, const marks::MarkIn& in, double now) {
    const signs::Foe* f = fight_foe(g_fg.on);
    if (f == nullptr) return n;
    int k = 0;
    for (int i = 0; i < n; i++) if (m[i].enemy != f->id || m[i].rank != kRankNext) m[k++] = m[i];
    const int teach = signs::guard_of(*f) == signs::kGuardCurrent ? signs::kTeachCurrent : signs::kTeachOpen;
    return k + signs::open_marks(*f, g_fg.all.worn(f->id), static_cast<float>(now - g_fg.since), in, fight_button(teach, f->id, now), m + k, kCombatMarksMax - k);
}
void fight_guard_line() {  // every 10 s of a fight
    FightGuard& s = g_fg;
    if (s.ups + s.blows + s.lost + s.opened + s.ran_out > 0) {
        LOGI("vr: 1.0.1 fight signs over 10 s: guards seen up %ld, blows on them %ld, blows lost on a baton's current %ld, opened %ld (%ld by a counter or the web combo), batons out of current by themselves %ld", s.ups, s.blows,
             s.lost, s.opened, s.by_move, s.ran_out);
    }
    s.ups = s.blows = s.lost = s.opened = s.by_move = s.ran_out = 0;
}
