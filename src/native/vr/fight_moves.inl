// 1.0.1 (item 99; inside fight_play.inl): the fight's moves that are ours, each on its own option: the heavy punch.

struct FightMoves {
    // 3. the heavy punch
    claims::HeavyCharge charge;
    float charged[2] = {0, 0}, best[2] = {0, 0};
    double buzz_at[2] = {0, 0}, best_at[2] = {-10, -10}, held_from = -1;
    bool told[2] = {false, false};
    struct Armed { bool on = false; double at = -10; } armed[2];
    double heavy_at = -10, near_at = -10;
    long threw = 0, landed = 0, nobody = 0, nears = 0;
    // 5. blows at one who lies; the takedown's tap-fast
    int down = -1;                 // his id: a blow down reaches him now
    signs::DownNo down_why = signs::kDownNobody;
    double ground_at = -10, ground_rest = 0;
    long grounds = 0, slams = 0;
    int mash = -1;                 // the game's gauge, -1: no tap-fast up
    double mash_from = -1, mash_up = 0;
    int mash_most = 0;
    // 6. the web combo's window
    bool combo = false;
    int combo_on = -1;             // whom his last blow landed on
    double combo_from = 0, combo_ms = 0;
    long combos = 0, combo_taken = 0, combo_most = 0;
    // what the game made of a blow of ours (rule 88)
    struct Ask { long no = 0; int id = 0; const char* what = ""; double at = 0; } ask[6];
    long took = 0, refused = 0;
    // the sounds of this step, for the frame that may play them
    struct Sound { const char* name = nullptr; float gain = 1; int id = 0; } sound[4];
    int sounds = 0;
};
FightMoves g_fm;

void fight_near(double now, const char* what, const char* why) {  // rule 88: a move that nearly began, one a second
    g_fm.nears++;
    if (now - g_fm.near_at < 1.0) return;
    g_fm.near_at = now;
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 fight signs: near miss, %s: %s", what, why);
}
// A blow of ours through the game's own damage; what came of it is told as it is known (fight_answers).
long fight_hurt(int id, enemy_hurt::Move how, float punches, const char* what, double now) {
    const long no = enemy_hurt::hurt(id, how, punches);
    FightMoves::Ask* a = &g_fm.ask[0];
    for (auto& o : g_fm.ask) if (o.no == 0 || (a->no != 0 && o.at < a->at)) a = &o;
    *a = FightMoves::Ask{no, id, what, now};
    if (no == 0) {
        g_fm.refused++;
        TVR_LOG_LIMITED(30, kInfo, "vr: 1.0.1 fight signs: %s on enemy %d: the game's damage could not be asked", what, id);
    }
    return no;
}
void fight_answers(double now) {
    for (auto& a : g_fm.ask) {
        if (a.no == 0) continue;
        enemy_hurt::Result r;
        if (!enemy_hurt::answered(a.no, r)) {
            if (now - a.at < 1.0) continue;
            a.no = 0, g_fm.refused++;
            TVR_LOG_LIMITED(10, kWarn, "vr: 1.0.1 fight signs: WRONG: %s on enemy %d was never answered by the game", a.what, a.id);
            continue;
        }
        (r.why == enemy_hurt::kOk && !r.guarded ? g_fm.took : g_fm.refused)++;
        TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 fight signs: %s on enemy %d: %s (his life %.0f, then %.0f%s)", a.what, a.id, r.guarded ? "his guard took it" : r.why == enemy_hurt::kOk ? "the game took it" : enemy_hurt::kNoNames[r.why],
                        static_cast<double>(r.before), static_cast<double>(r.after), r.ended ? r.counted ? ": beaten, counted as his" : ": beaten" : "");
        a.no = 0;
    }
}
void fight_sound(const char* name, float gain, int id) {
    if (g_fm.sounds < 4) g_fm.sound[g_fm.sounds++] = FightMoves::Sound{name, gain, id};
}
void fight_sounds(JNIEnv* env) {  // (each from the chest of whom it strikes)
    for (int i = 0; i < g_fm.sounds; i++) powers_sound_on(env, g_fm.sound[i].name, g_fm.sound[i].gain, g_fm.sound[i].id);
    g_fm.sounds = 0;
}

// 3. THE HEAVY PUNCH: a fist held back at the shoulder 0.4 s (its buzz rises, the sign on his target fills), then thrown: his punch lands as ever
// and the same again with it (enemy_hurt: off his feet), so two punches' worth, never sooner than two punches would. The game has no such
// input of its own (its heavy ones, D6 and D7, come at the end of a web string). One who has the shock (0.8 s) has that first.
float fight_heavy_charge() { return std::max(g_fm.charged[0], g_fm.charged[1]); }
void fight_heavy_clear() {  // (nor is a fist held back as one fight ends charged at once in the next)
    FightMoves& s = g_fm;
    s.charge = claims::HeavyCharge{}, s.charged[0] = s.charged[1] = 0, s.told[0] = s.told[1] = false, s.held_from = -1;
}
void fight_heavy(const MotionEvents& mev, bool may, double now) {
    FightMoves& s = g_fm;
    for (int h = 0; h < 2; h++) {
        if (s.armed[h].on && now - s.armed[h].at > 1.2) s.armed[h].on = false, s.nobody++, fight_near(now, "the heavy punch", "it was thrown and landed on nobody");
    }
    if (!may || !g_settings.heavy_punch || now - s.heavy_at < signs::kHeavyRest) {
        fight_heavy_clear();
        return;
    }
    for (int h = 0; h < 2; h++) {
        const bool shock = g_settings.powers && g_powers_own.charged[h] > 0;  // (its own buzz, its own word when it is full)
        const float was = s.charged[h], c = s.charged[h] = s.charge.step(h, g_claims_body.hand[h], g_motion.fist(h), now);
        if (c > 0 && c >= was) s.best[h] = c, s.best_at[h] = now;
        if (c >= 1 && !s.told[h]) {
            s.told[h] = true;
            if (!shock) clip(h, now, 0.75f, 0.04f, 0.08f, kFeelCombat);
        }
        if (c < 1) s.told[h] = false;
        if (const float buzz = powers::charge_buzz(c); buzz > 0 && c >= signs::kHeavyShows && !shock && now >= s.buzz_at[h]) {
            s.buzz_at[h] = now + powers::charge_every(c);
            clip(h, now, buzz, 0.018f, 0.02f, kFeelCombat);
        }
        if (!mev.punched[h] || mev.swiped[h] || mev.finisher_by != 0) continue;
        if (shock && g_powers_own.charged[h] >= 1) {  // (that blow carries the shock)
            s.charge.spent(h), s.best[h] = 0;
            continue;
        }
        if (!s.charge.charged(h, now)) {
            if (now - s.best_at[h] < 1.5 && s.best[h] > 0.40f) {
                char t[100];
                if (s.best[h] >= 1) std::snprintf(t, sizeof t, "the blow came %.1f s after the fist left the shoulder (%.1f at most)", now - s.best_at[h], claims::HeavyCharge::kKeeps);
                else std::snprintf(t, sizeof t, "the fist was held back %.2f s (%.2f at least)", static_cast<double>(s.best[h]) * claims::HeavyCharge::kFor, claims::HeavyCharge::kFor);
                fight_near(now, "the heavy punch", t);
            }
            s.best[h] = 0;
            continue;
        }
        g_claims.ask(h, claims::kHandHeavy, g_claims_here);
        if (!g_claims.mine(claims::kHandHeavy, h)) continue;
        s.armed[h].on = true, s.armed[h].at = now, s.threw++;
        s.charge.spent(h), s.best[h] = 0;
        fight_done(signs::kTeachHeavy, -1, now, "a fist held back and thrown");
        TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 fight signs: the %s fist's punch is a heavy one (%.1f m/s)", h == 0 ? "left" : "right", static_cast<double>(mev.punch_peak[h]));
    }
    s.held_from = fight_heavy_charge() > 0 ? (s.held_from >= 0 ? s.held_from : now) : -1;
}
// A blow of his landed on that one (`t`: the throw it was; null: not known, or its second hit).
void fight_heavy_lands(int id, const blows::Throw* t, double now) {
    FightMoves& s = g_fm;
    if (t == nullptr || t->hand < 0 || t->hand > 1 || t->kind != blows::kPunch) return;
    FightMoves::Armed& a = s.armed[t->hand];
    if (!a.on || std::fabs(t->at - a.at) > 0.02) return;
    a.on = false;
    s.heavy_at = now, s.landed++;
    const long no = fight_hurt(id, enemy_hurt::kHeavier, signs::kHeavyPunches, "the heavy punch", now);
    g_powers_small.heavy_rest.begin(now, powers::kHeavyRest);  // (one whose every hard blow is a heavy one: not twice)
    clip(t->hand, now, 1.0f, 0.08f, 0.20f, kFeelCombat), clip(1 - t->hand, now, 0.35f, 0.03f, 0.10f, kFeelCombat);
    hit_stop_ask(80);
    fight_sound("heavy_blow", 1.0f, id);
    TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 fight signs: the heavy punch landed on enemy %d %.0f ms after its throw: %s", id, (now - a.at) * 1000.0, no != 0 ? "worth two, off his feet" : "THE GAME DID NOT TAKE THE SECOND HALF");
}
// 6. After the step: is a web combo's window open?
void fight_combo(double now) {
    FightMoves& s = g_fm;
    web_taps::ComboWindow w;
    const bool open = web_combo_open(w) && s.combo_on >= 0;
    if (open && !s.combo) s.combo_from = now, s.combos++;
    if (!open && s.combo) s.combo_ms += (now - s.combo_from) * 1000.0, s.combo_most = std::max(s.combo_most, std::lround((now - s.combo_from) * 1000.0));
    s.combo = open;
}
void fight_combo_began(int skill, double now) {
    if (!web_taps::web_combo(skill)) return;
    g_fm.combo_taken++;
    fight_done(signs::kTeachWebCombo, -1, now, "a web shot after the blow");
}
// The takedown's tap-fast (the game's gauge, -1: none): from the inputs, for the marks and the log.
void fight_mash(int gauge, double now) {
    FightMoves& s = g_fm;
    if (gauge >= 0 && s.mash < 0) s.mash_up = now, s.mash_most = 0;
    if (gauge < 0 && s.mash >= 0) {
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 fight signs: the takedown's tap-fast was up %.2f s, its ring filled to %d %%", now - s.mash_up, s.mash_most);
        if (s.mash_most >= 70) fight_done(signs::kTeachMash, -1, now, "blows and blows");
    }
    s.mash = gauge, s.mash_most = std::max(s.mash_most, gauge);
}
bool fight_mashes() { return g_fm.mash >= 0; }
// 5. A FALLEN ONE. After the step: whom a blow down reaches (the next frame's motion is told: MotionInput::downed).
void fight_down_look(const signs::Foe* f, int n, const Vec3& eye, const Vec3& look) {
    FightMoves& s = g_fm;
    const int i = g_settings.ground_blow ? signs::down_pick(f, n, eye, look, s.down_why) : -1;
    s.down = i >= 0 ? f[i].id : -1;
}
void fight_ground(const MotionEvents& mev, double now) {
    FightMoves& s = g_fm;
    for (int h = 0; h < 2; h++) {
        if (!mev.punched[h] || mev.stroke[h] != moves::kStrokeHammer || !g_settings.ground_blow || s.down_why == signs::kDownNobody || s.down >= 0) continue;
        fight_near(now, "a blow at one who lies", s.down_why == signs::kDownFar ? "he lies further off than 1.9 m: it was a punch" : s.down_why == signs::kDownNotSeen ? "he was not looking at him: it was a punch"
                                                                                                                            : "one who stands was nearer to his look: it was a punch");
    }
    const int h = mev.ground[0] ? 0 : mev.ground[1] ? 1 : -1;
    const bool slam = mev.slam && mev.finisher_by == 0;
    if (s.down < 0 || !g_settings.ground_blow || (h < 0 && !slam)) return;
    const double since = now - s.ground_at;
    const bool grows = slam && since < 0.25 && s.ground_rest < signs::kSlamRest;  // (one fist was counted a moment before the other)
    if (since < s.ground_rest && !grows) return;
    s.ground_at = now, s.ground_rest = slam ? signs::kSlamRest : signs::kGroundRest;
    (slam ? s.slams : s.grounds)++;
    fight_hurt(s.down, enemy_hurt::kGround, slam ? signs::kSlamPunches - (grows ? signs::kGroundPunches : 0.0f) : signs::kGroundPunches, slam ? "both fists brought down" : "a fist brought down", now);
    for (int i = 0; i < 2; i++) {
        if (slam || i == h) clip(i, now, slam ? 1.0f : 0.85f, 0.06f, slam ? 0.20f : 0.14f, kFeelCombat);
    }
    hit_stop_ask(slam ? 80 : 50);
    fight_sound(slam ? "heavy_blow" : "body_thud", slam ? 1.0f : 0.8f, s.down);
    fight_done(signs::kTeachDown, s.down, now, slam ? "both fists brought down" : "a fist brought down");
}
void fight_dive_line();
void fight_moves_line() {  // every 10 s of a fight
    FightMoves& s = g_fm;
    fight_dive_line();
    if (s.combos + s.combo_taken > 0) {
        LOGI("vr: 1.0.1 fight signs over 10 s: a web combo offered %ld times (%.0f ms each, %ld at most), taken %ld", s.combos, s.combo_ms / static_cast<double>(std::max(1L, s.combos)), s.combo_most, s.combo_taken);
    }
    s.combos = s.combo_taken = s.combo_most = 0, s.combo_ms = 0;
    if (s.grounds + s.slams + s.took + s.refused > 0) {
        LOGI("vr: 1.0.1 fight signs over 10 s: blows at a fallen one %ld by a fist, %ld by both; of our blows the game took %ld, refused %ld", s.grounds, s.slams, s.took, s.refused);
    }
    s.grounds = s.slams = s.took = s.refused = 0;
    if (s.threw + s.nears > 0) LOGI("vr: 1.0.1 fight signs over 10 s: heavy punches thrown %ld, landed %ld, on nobody %ld; near misses %ld", s.threw, s.landed, s.nobody, s.nears);
    s.threw = s.landed = s.nobody = s.nears = 0;
}
