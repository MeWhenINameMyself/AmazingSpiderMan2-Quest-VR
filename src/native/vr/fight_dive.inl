// TASM2 Quest VR 1.0.1 (item 99, slice 8): the air attack. In the air or on a web in a fight, a fist thrown toward the enemy he looks at (or X)
// takes him there and strikes; he lands before him, in the game's own stance. The game has such an attack only for the fall that belongs to its
// fight (its state 61, MCFalling: X, as until now); from a jump and from a web it has none (MC.graphml: to the fight only from the ground).
// The rules: vr/fight_signs.h (dive_*). Included by fight_play.inl, after fight_moves.inl.
void phys_webs_off(double now);    // (tasm2vr.cpp: every web of his let go)
struct FightDive {
    int on = -1;                   // the one a blow would go to now
    bool own = false;              // ... the game's own fall: X is its attack, nothing of ours
    float far = 0, way[3] = {};    // m to him; the world, unit
    double since = -1, at = -10, clear_at = -10;
    bool clear = true;
    int clear_id = -1;
    signs::DiveNo why = signs::kDiveNobody;
    bool peak_was[2] = {false, false};
    // on his way
    int to = -1, hand = -1;
    double nearest = 99, from_far = 0;
    const char* how = "";
    float was[3] = {}, going[3] = {};
    bool was_ok = false;
    double was_at = 0;
    long dives = 0, struck = 0, short_of = 0, ringed = 0;
};
FightDive g_fd;

bool fight_dives() { return g_fd.on >= 0; }                       // (the ring may show)
bool fight_dive_told() { return g_fd.on >= 0 && !g_fd.own; }      // (the motion: a blow is no attack of the game's)
// ... nor on his way to him, nor what is left of the stroke that threw him (it goes off at 2 m/s; the motion calls it a blow at its 15 cm, some
// frames later: that was a press of X, a second buzz and a throw of the ledger's as well)
bool fight_dive_takes(double now) { return fight_dive_told() || g_fd.to >= 0 || now - g_fd.at < signs::kDiveStroke; }
// After the game's step. `on`: a fight, the option On.
void fight_dive_look(const WorldFromRoom& w, const quest::FrameInfo& fi, bool on, double now) {
    FightDive& s = g_fd;
    const FightPlay& p = g_signs;
    const bool flies = g_body_state == kMoveAir || g_body_state == kMoveSwinging;
    s.own = player_move_type() == signs::kFightFall;
    int i = -1;
    s.why = signs::kDiveNobody;
    const Vec3 eye = fi.head.position, look = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
    if (on && flies && w.valid && s.to < 0 && !g_gliding && !g_glider_rides && !g_flies && (s.own || g_physics_on)) i = signs::dive_pick(p.foes, p.foe_n, eye, look, s.why);
    if (i >= 0) {
        const Vec3 d = signs::dive_mid(p.foes[i]) - eye;
        const float l = std::max(0.01f, quest::length(d));
        s.far = l;
        for (int k = 0; k < 3; k++) s.way[k] = (w.lin[3 * k] * d.x + w.lin[3 * k + 1] * d.y + w.lin[3 * k + 2] * d.z) / (l * w.scale);
        if (now - s.clear_at > 0.15 || s.clear_id != p.foes[i].id) {  // (a wall between: a ray, seven times a second)
            float a[3], b[3], hit[3];
            world_of(w, eye, a);
            for (int k = 0; k < 3; k++) b[k] = a[k] + s.way[k] * std::max(0.1f, l - 0.6f) * w.scale;
            s.clear = swing_drive_world_ray(a, b, hit) != 1, s.clear_at = now, s.clear_id = p.foes[i].id;
        }
        if (!s.clear) i = -1, s.why = signs::kDiveWall;
    }
    const int id = i >= 0 ? p.foes[i].id : -1;
    if (id != s.on) s.since = now, s.ringed += id >= 0 ? 1 : 0;
    s.on = id;
}
int fight_dive_marks(const marks::MarkIn& in, CombatMark* m, int most, double now) {
    const signs::Foe* f = fight_foe(g_fd.on);
    if (f == nullptr || !g_settings.combat_prompts) return 0;
    return signs::dive_marks(*f, static_cast<float>(now - g_fd.since), in, fight_button(signs::kTeachAir, f->id, now), m, most);
}
bool fight_dive_go(int h, const char* how, double now) {
    FightDive& s = g_fd;
    if (!fight_dive_told() || now - s.at < signs::kDiveRest) return false;
    if (h >= 0) {
        g_claims.ask(h, claims::kHandDive, g_claims_here);
        if (!g_claims.mine(claims::kHandDive, h)) return false;
    }
    float v[3];
    signs::dive_speed(s.way, s.far, v);
    phys_webs_off(now);
    swing_drive_launch(v);
    s.at = now, s.to = s.on, s.hand = h, s.how = how, s.nearest = 99, s.from_far = s.far, s.dives++;
    for (int i = 0; i < 2; i++) clip(i, now, i == h || h < 0 ? 0.85f : 0.35f, 0.05f, 0.20f, kFeelCombat);
    fight_sound("air_dash", 1.0f, -1);
    fight_done(signs::kTeachAir, s.on, now, how);
    TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 fight signs: the air attack, by %s: at enemy %d, %.1f m off, %.1f m/s", how, s.on, static_cast<double>(s.far), static_cast<double>(std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])));
    s.on = -1;
    return true;
}
// Before the powers (his hands and himself known: claims_body): a fist thrown his way.
void fight_dive_fists(double now) {
    FightDive& s = g_fd;
    for (int h = 0; h < 2; h++) {
        const claims::HandNow& k = g_claims_body.hand[h];
        const float l = std::sqrt(k.at.side * k.at.side + k.at.up * k.at.up + k.at.ahead * k.at.ahead);
        const float out = l > 0.05f && k.valid && k.free && g_motion.fist(h) ? (k.way.side * k.at.side + k.way.up * k.at.up + k.way.ahead * k.at.ahead) / l : 0.0f;
        const bool is = out >= signs::kDiveFist && k.way.ahead > 0.4f * k.speed;
        if (is && !s.peak_was[h] && !g_claims_body.sign) {
            if (fight_dive_told()) fight_dive_go(h, h == 0 ? "the left fist" : "the right fist", now);
            else if (s.why > signs::kDiveNobody && s.to < 0 && (g_body_state == kMoveAir || g_body_state == kMoveSwinging)) fight_near(now, "an air attack", signs::kDiveNoText[s.why]);
        }
        s.peak_was[h] = is;
    }
}
// After the pad's frame: a blow the motion heard, or the X button.
void fight_dive_pad(const MotionEvents& mev, double now) {
    for (int h = 0; h < 2; h++) if (mev.dive[h]) fight_dive_go(h, h == 0 ? "the left fist" : "the right fist", now);
    if (mev.x_button) fight_dive_go(-1, "X", now);
}
// After the step: on his way to him, and there.
void fight_dive_lands(const WorldFromRoom& w, const quest::FrameInfo& fi, double now) {
    FightDive& s = g_fd;
    if (s.to < 0) return void(s.was_ok = false);
    const signs::Foe* f = fight_foe(s.to);
    const float l = f != nullptr ? signs::dive_gap(*f, fi.head.position) : 99.0f;
    s.nearest = std::min(s.nearest, static_cast<double>(l));
    const bool stands = g_body_state == kMoveStanding || g_body_state == kMoveRunning;
    if (f != nullptr && w.valid && l <= (stands ? signs::kDiveHits + 0.7f : signs::kDiveHits)) {
        float v[3];
        signs::dive_ends(s.way, g_up_axis, g_up_sign, v);
        if (!stands) swing_drive_launch(v);
        s.struck++;
        const long no = fight_hurt(s.to, enemy_hurt::kDive, signs::kDivePunches, "the air attack", now);
        for (int i = 0; i < 2; i++) clip(i, now, i == s.hand || s.hand < 0 ? 1.0f : 0.5f, 0.07f, 0.18f, kFeelCombat);
        hit_stop_ask(90);
        fight_sound("power_hit", 1.0f, s.to);
        TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 fight signs: the air attack struck enemy %d after %.0f ms, %.1f m from him (from %.1f m)%s", s.to, (now - s.at) * 1000.0, static_cast<double>(l), s.from_far,
                        no == 0 ? ": THE GAME DID NOT TAKE IT" : stands ? ", he stood already" : ", he drops before him");
        s.to = -1;
    } else if (now - s.at > signs::kDiveFor || (stands && now - s.at > 0.35)) {
        s.short_of++;
        TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 fight signs: the air attack at enemy %d reached nobody: %.1f m from him at the nearest, of %.1f m (%s)", s.to, s.nearest, s.from_far, stands ? "he stood before he got there" : "its time was over");
        s.to = -1;
    }
}
void fight_dive_line() {  // every 10 s of a fight
    FightDive& s = g_fd;
    if (s.ringed + s.dives > 0) LOGI("vr: 1.0.1 fight signs over 10 s: enemies ringed from the air %ld, air attacks %ld, struck %ld, short of him %ld", s.ringed, s.dives, s.struck, s.short_of);
    s.ringed = s.dives = s.struck = s.short_of = 0;
}
