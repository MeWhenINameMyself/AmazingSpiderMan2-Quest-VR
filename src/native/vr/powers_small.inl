// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 79): the small touches, each by its word in assets/roster/characters.txt: `dash` (in the air, no web out, no fight
// begun: a fist thrown takes her that way, twice before she touches ground, and whom she meets she kicks), `talons` (in a fight an open hand
// raked across or down somebody slashes him), `heavy` (a hard blow that lands knocks him off his feet), `volley` (each web shot of a fight
// takes two more webs along to the next ones). Inside powers_play.inl, after powers_own.inl.
struct PowersSmall {
    // ---- the dash
    float was[3] = {}, going[3] = {};       // where he was the frame before; how he moves, m/s, the world's axes
    float fist_was[2][3] = {}, thrown[2][3] = {};  // each palm against him the frame before; the way it moves now
    bool fist_ok[2] = {false, false}, was_ok = false, kicks = false;
    int dashes = 0;                          // since he last stood, hung or swung
    double dash_at = -10, stroke_was[2] = {-10, -10};
    powers::Peak peak[2];
    // ---- the talons
    float raked[2] = {0, 0}, rake_way[2][2] = {};
    bool rake_done[2] = {false, false};
    powers::Cool rake_rest[2];
    struct Slash { double at = -100; int id = 0; float turn = 0; } slash[4];
    int next_slash = 0;
    // ---- the heavy blows
    long hits_seen = -1;
    float hard = 0;
    double hard_at = -10;
    int hard_hand = 1;
    powers::Cool heavy_rest;
    // ---- the volley
    powers::Cool volley_rest;
    struct Shot { double at = -100; float from[3] = {}, to[3] = {}; } shot[6];
    int next_shot = 0;
    int mesh[2] = {-1, -1};                  // the claws' marks, a web's thread
    // ---- rule 88
    double log_at = -10;
    long dashed = 0, kicked = 0, slashes = 0, raked_air = 0, heavies = 0, light = 0, volleys = 0, extra = 0, alone = 0;
} g_powers_small;

float powers_outward(const claims::HandNow& k) {  // m/s away from his neck
    const float al = std::sqrt(k.at.side * k.at.side + k.at.up * k.at.up + k.at.ahead * k.at.ahead);
    return al > 0.05f ? (k.way.side * k.at.side + k.way.up * k.at.up + k.way.ahead * k.at.ahead) / al : 0.0f;
}

void powers_dash(JNIEnv* env, bool may, float dt, double now) {
    PowersGlue& p = g_powers;
    PowersSmall& o = g_powers_small;
    const claims::BodyNow& b = g_claims_body;
    const float per = std::max(1.0f, g_settings.world_scale);
    if (!may) {
        o.was_ok = o.kicks = o.fist_ok[0] = o.fist_ok[1] = false;
        return;
    }
    for (int i = 0; i < 3 && dt > 1e-4f; i++) {  // (smoothed over some frames: his place comes in steps)
        const float v = (p.space.player[i] - o.was[i]) / (per * dt);
        if (o.was_ok && std::fabs(v) < 90) o.going[i] += (v - o.going[i]) * std::min(1.0f, dt / 0.05f);
        else o.going[i] = 0;
        o.was[i] = p.space.player[i];
    }
    o.was_ok = true;
    for (int h = 0; h < 2; h++) {
        for (int i = 0; i < 3; i++) {
            const float rel = p.palm_w[h][i] - p.space.player[i];
            o.thrown[h][i] = o.fist_ok[h] && p.palm_ok[h] ? rel - o.fist_was[h][i] : 0.0f;
            o.fist_was[h][i] = rel;
        }
        o.fist_ok[h] = p.palm_ok[h];
    }
    if (!b.air) o.dashes = 0;
    // ---- the kick: whom she meets on the way
    if (o.kicks && now - o.dash_at > powers::kDashFor) o.kicks = false;
    if (o.kicks) {
        float mid[3] = {p.space.player[0], p.space.player[1], p.space.player[2]};
        mid[g_up_axis] += g_up_sign * 0.9f * per;
        people_hold::Stands who[6];
        const int n = people_hold::around(mid, powers::kKickReach, who, 6);
        for (int i = 0; i < n && o.kicks; i++) {
            if (who[i].civilian) continue;
            o.kicks = false, o.kicked++;
            enemy_hurt::hurt(who[i].id, enemy_hurt::kKicked, powers::kKickPunches);
            float up[3];
            for (int a = 0; a < 3; a++) up[a] = -0.15f * o.going[a] + (a == g_up_axis ? g_up_sign * 7.0f : 0.0f);
            if (g_physics_on) swing_drive_launch(up);  // (she springs off him)
            o.dashes = std::min(o.dashes, powers::kDashes - 1);
            for (int h = 0; h < 2; h++) clip(h, now, 0.95f, 0.06f, 0.14f, kFeelCombat);
            hit_stop_ask(70);
            powers_sound_on(env, "power_hit", 1.0f, who[i].id);
            TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the dash's kick on %d, %.1f m off, %.2f s after the dash", who[i].id, static_cast<double>(who[i].along), now - o.dash_at);
        }
    }
    for (int h = 0; h < 2; h++) {
        const claims::HandNow &k = b.hand[h], &other = b.hand[1 - h];
        const float speed = powers_outward(k), slow = o.peak[h].step(g_motion.fist(h) && k.valid && b.air && !b.fight ? speed : 0);
        if (slow > 1.0f && slow < powers::kDashFist) {
            char s[90];
            std::snprintf(s, sizeof s, "the fist went out at %.1f m/s (%.1f at least)", static_cast<double>(slow), static_cast<double>(powers::kDashFist));
            powers_near_miss(now, "the air dash", s);
        }
        if (!g_motion.fist(h) || !k.valid || !k.free || speed < powers::kDashFist || !b.air || b.fight || b.sign || now - o.stroke_was[h] < 0.35) continue;
        o.stroke_was[h] = now;
        char t[120];
        if (other.valid && other.speed > 0.8f * powers::kDashFist) {
            powers_near_miss(now, "the air dash", "both hands moved: one fist alone is a dash");
            continue;
        }
        if (o.dashes >= powers::kDashes) {
            std::snprintf(t, sizeof t, "%d in one flight already: land, or take hold of a web or a wall", powers::kDashes);
            powers_near_miss(now, "the air dash", t);
            continue;
        }
        if (g_gliding || g_flies) {
            powers_near_miss(now, "the air dash", g_flies ? "he flies: his fists steer the flight" : "he glides: his hands steer the glide");
            continue;
        }
        if (!g_physics_on) {
            powers_near_miss(now, "the air dash", "it needs Swing style: Physics, in first person");
            continue;
        }
        if (now - o.dash_at < powers::kDashRest) powers_near_miss(now, "the air dash", "only 0.4 s after the one before");
        if (now - o.dash_at < powers::kDashRest || now - p.zip_at < 0.25 || !p.fist_way_ok[h]) continue;
        g_claims.ask(h, claims::kHandOwnBlow, g_claims_here);
        if (!g_claims.mine(claims::kHandOwnBlow, h)) continue;
        // (the way it is thrown, a little of where it stands: a hook goes across, a straight ahead)
        const float tl = std::sqrt(o.thrown[h][0] * o.thrown[h][0] + o.thrown[h][1] * o.thrown[h][1] + o.thrown[h][2] * o.thrown[h][2]);
        float v[3], way[3], wl = 0;
        for (int i = 0; i < 3; i++) way[i] = 0.5f * p.fist_way[h][i] + (tl > 1e-4f ? o.thrown[h][i] / tl : p.fist_way[h][i]), wl += way[i] * way[i];
        for (float& x : way) x /= std::max(1e-3f, std::sqrt(wl));
        powers::dash_speed(o.going, way, g_up_axis, g_up_sign, v);
        swing_drive_launch(v);
        o.dashes++, o.dashed++, o.dash_at = now, o.kicks = true;
        clip(h, now, 0.95f, 0.05f, 0.22f, kFeelSwing), clip(1 - h, now, 0.35f, 0.03f, 0.12f, kFeelSwing);
        powers_sound(env, "air_dash", 0.95f);
        TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 powers: air dash %d of %d by the %s fist at %.1f m/s: from %.1f m/s to %.1f m/s", o.dashes, powers::kDashes, h == 0 ? "left" : "right", static_cast<double>(speed),
                        static_cast<double>(quest::length(Vec3{o.going[0], o.going[1], o.going[2]})), static_cast<double>(quest::length(Vec3{v[0], v[1], v[2]})));
    }
}

void powers_talons(JNIEnv* env, bool may, float dt, double now) {
    PowersGlue& p = g_powers;
    PowersSmall& o = g_powers_small;
    const claims::BodyNow& b = g_claims_body;
    for (int h = 0; h < 2; h++) {
        const claims::HandNow& k = b.hand[h];
        const float across = std::sqrt(k.way.side * k.way.side + k.way.up * k.way.up);
        const bool rakes = may && b.fight && !b.sign && k.valid && k.free && !g_motion.fist(h) && k.grip < 0.3f && k.trigger < 0.2f && k.at.ahead > 0.10f && across >= powers::kRakeFast && across < powers::kRakeMost && across > 1.3f * std::fabs(k.way.ahead);
        if (!rakes) {
            if (o.raked[h] > 0.5f * powers::kRakeLong && !o.rake_done[h] && may) {
                char t[100];
                std::snprintf(t, sizeof t, "the hand went %.0f cm across (%.0f at least)", 100.0 * static_cast<double>(o.raked[h]), 100.0 * static_cast<double>(powers::kRakeLong));
                powers_near_miss(now, "the talons", t);
            }
            o.raked[h] = 0, o.rake_done[h] = false, o.rake_way[h][0] = o.rake_way[h][1] = 0;
            continue;
        }
        o.raked[h] += across * dt, o.rake_way[h][0] += k.way.side * dt, o.rake_way[h][1] += k.way.up * dt;
        if (o.rake_done[h] || o.raked[h] < powers::kRakeLong || !p.palm_ok[h]) continue;
        o.rake_done[h] = true;
        if (!o.rake_rest[h].ready(now)) continue;
        people_hold::Stands who[6];
        const int n = people_hold::around(p.palm_w[h], powers::kRakeReach, who, 6);
        int id = 0;
        float far = 0;
        for (int i = 0; i < n && id == 0; i++) if (!who[i].civilian) id = who[i].id, far = who[i].along;
        if (id == 0) {
            o.raked_air++;
            powers_near_miss(now, "the talons", "no enemy within 1.2 m of that hand");
            continue;
        }
        g_claims.ask(h, claims::kHandOwnBlow, g_claims_here);
        if (!g_claims.mine(claims::kHandOwnBlow, h)) continue;
        enemy_hurt::hurt(id, enemy_hurt::kSlashed, powers::kRakePunches);
        o.rake_rest[h].begin(now, powers::kRakeRest), o.slashes++;
        o.slash[o.next_slash] = PowersSmall::Slash{now, id, std::atan2(o.rake_way[h][1], o.rake_way[h][0])};
        o.next_slash = (o.next_slash + 1) % 4;
        for (int i = 0; i < 3; i++) clip(h, now + 0.028 * i, 0.90f - 0.15f * static_cast<float>(i), 0.012f, 0.02f, kFeelCombat);
        hit_stop_ask(40);
        powers_sound_on(env, "talon_slash", 0.95f, id);
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the %s talons across %d: %.0f cm at %.1f m/s, he %.1f m from the hand", h == 0 ? "left" : "right", id, 100.0 * static_cast<double>(o.raked[h]), static_cast<double>(across), static_cast<double>(far));
    }
}

// After the motion: the game's blow that landed on somebody, with a hard fist behind it (or none known: a button's, third person's).
void powers_heavy(JNIEnv* env, const MotionEvents& mev, bool may, double now) {
    PowersSmall& o = g_powers_small;
    for (int h = 0; h < 2; h++) {
        const float peak = std::max({mev.punch_peak[h], mev.stroke_peak[h], mev.contact[h].on ? mev.contact[h].speed : 0.0f});
        if (peak <= 0) continue;
        if (now - o.hard_at > 0.35 || peak > o.hard) o.hard = peak, o.hard_hand = h;
        o.hard_at = now;
    }
    long hits = 0;
    const int id = hit_enemy_last(hits);
    const bool landed = o.hits_seen >= 0 && hits != o.hits_seen;
    o.hits_seen = hits;
    if (!landed || !may) return;
    const bool known = now - o.hard_at < 0.9;
    if (known && o.hard < powers::kHeavyFast) {
        o.light++;
        return;
    }
    if (!o.heavy_rest.ready(now) || people_hold::boss(id)) return;  // (a boss's fight stays as long as it is)
    enemy_hurt::hurt(id, enemy_hurt::kHeavier, powers::kHeavyPunches);
    o.heavy_rest.begin(now, known ? powers::kHeavyRest : 2.5 * powers::kHeavyRest), o.heavies++;
    if (known) clip(o.hard_hand, now, 1.0f, 0.08f, 0.20f, kFeelCombat);
    else for (int h = 0; h < 2; h++) clip(h, now, 0.7f, 0.06f, 0.14f, kFeelCombat);
    hit_stop_ask(80);
    powers_sound_on(env, "heavy_blow", 1.0f, id);
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: a heavy blow on %d (%s, %.1f m/s): it knocks him off his feet", id, known ? "his fist" : "a button's", static_cast<double>(known ? o.hard : 0.0f));
}

// After the motion: a web shot of a fight takes two more along, from his sides, to the next ones before him.
void powers_volley(const MotionEvents& mev, const quest::FrameInfo& fi, bool may, double now) {
    PowersGlue& p = g_powers;
    PowersSmall& o = g_powers_small;
    const int h = mev.web_tap[0] ? 0 : mev.web_tap[1] ? 1 : -1;
    if (h < 0 || !may || !g_claims_body.fight || g_claims_body.sign || !o.volley_rest.ready(now)) return;
    const float per = std::max(1.0f, g_settings.world_scale);
    float ahead[3], right[3];
    if (!arm_world_way(p.space, quest::rotate(fi.head.orientation, Vec3{0, 0, -1}), ahead) || !arm_world_way(p.space, quest::rotate(fi.head.orientation, Vec3{1, 0, 0}), right)) return;
    float at[3], hit[3];
    const int first = p.palm_ok[h] ? powers_aimed(p.palm_w[h], p.aim_w[h], 1.2f, per, at, nullptr) : 0;  // (the one the shot itself goes to)
    people_hold::Stands who[10];
    const int n = people_hold::around(p.neck_w, powers::kVolleyFar, who, 10);
    int sent = 0;
    bool skipped = first != 0;
    for (int i = 0; i < n && sent < powers::kVolleyMore; i++) {
        if (who[i].civilian || who[i].id == first) continue;
        people_hold::Trunk t;
        if (!people_hold::trunk(who[i].id, t)) continue;
        float d = 0, l = 0;
        for (int k = 0; k < 3; k++) at[k] = 0.4f * t.hips[k] + 0.6f * t.neck[k], d += (at[k] - p.neck_w[k]) * ahead[k], l += (at[k] - p.neck_w[k]) * (at[k] - p.neck_w[k]);
        l = std::sqrt(l);
        if (d < 0.45f * l) continue;  // (not before him)
        if (!skipped) {
            skipped = true;  // (whom the shot goes to is not known: the nearest is left to it)
            continue;
        }
        PowersSmall::Shot& s = o.shot[o.next_shot];
        for (int k = 0; k < 3; k++) s.from[k] = p.neck_w[k] + (sent == 0 ? 0.20f : -0.20f) * per * right[k] - (k == g_up_axis ? g_up_sign * 0.42f * per : 0.0f);
        if (swing_drive_world_ray(s.from, at, hit) == 1 && quest::length(Vec3{at[0] - hit[0], at[1] - hit[1], at[2] - hit[2]}) > 0.5f * per) continue;
        std::copy(at, at + 3, s.to);
        s.at = now + 0.03 * sent, o.next_shot = (o.next_shot + 1) % 6;
        enemy_hurt::hurt(who[i].id, enemy_hurt::kSplat, powers::kVolleyPunches);
        powers_net(who[i].id, s.from, now, powers::kVolleyStays, false, 0.7f);
        sent++;
    }
    if (sent == 0) {
        o.alone++;
        return;
    }
    o.volley_rest.begin(now, powers::kVolleyRest), o.volleys++, o.extra += sent;
    clip(h, now + 0.05, 0.55f, 0.02f, 0.05f, kFeelCombat), clip(1 - h, now + 0.05, 0.35f, 0.02f, 0.04f, kFeelCombat);
    game_sound(web_sound::kShot);
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: a volley with the %s hand's web shot: %d more webs, on the next ones before him", h == 0 ? "left" : "right", sent);
}

bool powers_small_shown(double now) {
    for (const PowersSmall::Slash& s : g_powers_small.slash) if (now - s.at < powers::kSlashFor) return true;
    for (const PowersSmall::Shot& s : g_powers_small.shot) if (now - s.at < powers::kShotFor) return true;
    return false;
}
bool powers_small_draw(const WorldFromRoom& w, const float silk[3], double now) {
    PowersSmall& o = g_powers_small;
    if (o.mesh[0] < 0) o.mesh[0] = g_props.view.add(powers_model::claws()), o.mesh[1] = g_props.view.add(powers_model::thread());
    float tint[3];
    powers_colour(tint);
    bool any = false;
    const Vec3 neck = room_of(w, g_powers.neck_w);
    for (int i = 0; i < 4; i++) {
        const PowersSmall::Slash& s = o.slash[i];
        const double age = now - s.at;
        people_hold::Trunk t;
        if (age < 0 || age > powers::kSlashFor || !people_hold::trunk(s.id, t)) continue;
        float mid[3];
        for (int k = 0; k < 3; k++) mid[k] = 0.4f * t.hips[k] + 0.6f * t.neck[k];
        const Vec3 at = room_of(w, mid), to = neck - at;
        const float far = quest::length(to);
        if (far < 0.05f) continue;
        const Vec3 way = to * (1.0f / far);
        any = powers_stroke(o.mesh[0], at + way * 0.17f, at + way * 1.17f, s.turn, 0.55f + 0.9f * static_cast<float>(age), tint, 1.0f - static_cast<float>(age / powers::kSlashFor), 100 + i) || any;
    }
    for (int i = 0; i < 6; i++) {
        const PowersSmall::Shot& s = o.shot[i];
        const double age = now - s.at;
        if (age < 0 || age > powers::kShotFor) continue;
        const Vec3 from = room_of(w, s.from), to = room_of(w, s.to);
        const float out = std::min(1.0f, static_cast<float>(age / 0.07));
        any = powers_stroke(o.mesh[1], from, from + (to - from) * out, 0, 1, silk, std::clamp(static_cast<float>((powers::kShotFor - age) / 0.10), 0.0f, 1.0f), 104 + i, false) || any;
    }
    return any;
}

void powers_small_log(double now) {
    PowersSmall& o = g_powers_small;
    if (now - o.log_at < 10.0) return;
    o.log_at = now;
    if (o.dashed + o.slashes + o.raked_air + o.heavies + o.light + o.volleys + o.alone > 0)
        LOGI("vr: 1.0.1 powers of his own, these 10 s: air dashes %ld (%ld kicks), talon slashes %ld (%ld through the air), heavy blows %ld (%ld lighter ones landed), volleys %ld (%ld more webs; %ld shots with nobody else before him)", o.dashed,
             o.kicked, o.slashes, o.raked_air, o.heavies, o.light, o.volleys, o.extra, o.alone);
    o.dashed = o.kicked = o.slashes = o.raked_air = o.heavies = o.light = o.volleys = o.extra = o.alone = 0;
}
