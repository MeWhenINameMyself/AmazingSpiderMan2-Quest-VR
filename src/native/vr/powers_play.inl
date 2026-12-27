// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 79; COVERAGE G2, G3; option powers): the powers and the new moves in the frame, inside tasm2vr.cpp after
// pistol_play.inl. powers.h has their rules and numbers, claims.h how each begins and whom it may not disturb, enemy_hurt.h makes each
// blow one of the game's own. powers_frame runs after the hands are known and before the motion looks at a trigger (it may show the
// motion another trigger than his: a splat's two pulls are no two taps); powers_heard after the motion; powers_draw gives the overlay the
// nets and the lines. With no move begun nothing is changed: no trigger, no hand, no line.
struct PowersGlue {
    // ---- the web splat, the web tie
    claims::SplatStart splat;
    powers::Held trig[2];
    powers::Cool splat_rest, tie_rest;
    powers::OnHim on[2];
    bool down[2] = {true, true}, tap_held[2] = {false, false};
    double pulled_at[2] = {-10, -10}, looked_at[2] = {-10, -10};
    struct Lands { bool on = false; double at = 0; int id = 0; float to[3] = {}; } lands;   // a splat on its way
    struct Ties { bool on = false; int id = 0; double at = 0; long no = 0; bool told = false; } ties;
    bool tie_spent = false;           // these two holds made their tie (or were refused): let go of one first
    int tie_near = 0;                 // (the pair of holds told as a near miss already)
    // ---- the zip strike
    claims::ZipStrike strike;
    int zips_seen = 0;
    double zip_at = -10, stroke_at[2] = {-10, -10};
    float stroke_speed[2] = {0, 0}, stroke_way[2][3] = {};
    bool zip_struck = false;
    // ---- the super jump
    claims::SuperJump jump;
    powers::JumpMiss jump_miss;
    powers::Cool jump_rest;
    double jump_at = -10;
    float jump_from[3] = {}, jump_high = 0;
    bool jumping = false, jump_left = false;
    // ---- their picture
    double ring_at = -100;
    float ring_place[3] = {};
    struct Net { int id = 0; double at = -100, stays = 0; bool wound = false; float from[3] = {}; float size = 1; } net[12];
    int next_net = 0;
    struct Line { double at = -100; int id = 0; float to[3] = {}; WebLook look; bool stuck = false; } line[2];
    int mesh[5] = {-1, -1, -1, -1, -1};   // three nets, one wound round him, the ring
    std::uint32_t seed = 0x51f15eedu;
    float palm_w[2][3] = {}, neck_w[3] = {}, fist_way[2][3] = {}, aim_w[2][3] = {};  // this frame's, in the world: his palms, his neck, from it to each fist, where each hand points
    bool palm_ok[2] = {false, false}, fist_way_ok[2] = {false, false}, may = false;
    int bolts[4] = {-1, -1, -1, -1};
    ArmSpace space, view;
    // ---- rule 88
    std::string set_was;
    double set_at = -10, log_at = -10, near_told = -10;
    long splats = 0, splat_hit = 0, splat_walls = 0, was_taps = 0, ties_n = 0, tied = 0, refused = 0, near_misses = 0, waited = 0, drawn = 0, sounds = 0, sounds_ok = 0, zips = 0, strikes = 0, jumps = 0;
    float wait_most = 0, us_most = 0;
} g_powers;

bool powers_webs(const chars::Character* who) { return who != nullptr && !g_webless; }  // (items 101, 103: characters.txt `webs = no`, or webs_for_all)
void powers_near_miss(double now, const char* what, const char* why) {
    PowersGlue& p = g_powers;
    if (why[0] == 0) return;
    p.near_misses++;
    if (now - p.near_told < 1.0) return;
    p.near_told = now;
    TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 powers: near miss, %s: %s", what, why);
}
// `at`: where it happens in the world (item 97; none: in the middle, as his own body's). Full within 5 m.
void powers_sound(JNIEnv* env, const char* name, float gain, const float* at = nullptr) {
    g_powers.sounds++, g_powers.sounds_ok += (at != nullptr ? port_sound_at(env, name, gain, at, 5.0f) : port_sound(env, name, gain)) ? 1 : 0;
}
void powers_sound_on(JNIEnv* env, const char* name, float gain, int id) {  // from the chest of whom it strikes
    people_hold::Trunk t;
    float at[3];
    const bool known = people_hold::trunk(id, t);
    if (known) for (int i = 0; i < 3; i++) at[i] = t.hips[i] + (t.neck[i] - t.hips[i]) * 0.65f;
    powers_sound(env, name, gain, known ? at : nullptr);
}
const float* powers_palm(int h) { return g_powers.palm_ok[h] ? g_powers.palm_w[h] : nullptr; }
void powers_net(int id, const float from[3], double now, double stays, bool wound, float size) {
    PowersGlue& p = g_powers;
    PowersGlue::Net& n = p.net[p.next_net];
    p.next_net = (p.next_net + 1) % 12;
    n = PowersGlue::Net{};
    n.id = id, n.at = now, n.stays = stays, n.wound = wound, n.size = size;
    std::copy(from, from + 3, n.from);
}
void powers_line(int h, int id, const float to[3], double now, bool stuck) {
    PowersGlue::Line& l = g_powers.line[h];
    l.at = now, l.id = id, l.stuck = stuck, l.look = web_look(++g_powers.seed, 0, 0, 0, l.look.set);
    std::copy(to, to + 3, l.to);
}
// Which enemy a line of the world from `from` along `way` meets first, nothing of the world before him (a passer-by in between hides
// nobody, one a web holds already counts). `at`: his chest, `far`: how far, m. 0: nobody.
int powers_aimed(const float from[3], const float way[3], float wide, float per, float at[3], float* far) {
    people_hold::Stands who[24];
    const int n = people_hold::standing(from, way, powers::kWebFar, who, 24);
    const Vec3 w{way[0], way[1], way[2]};
    for (int i = 0; i < n; i++) {
        if (who[i].civilian) continue;
        const Vec3 feet = Vec3{who[i].feet[0] - from[0], who[i].feet[1] - from[1], who[i].feet[2] - from[2]} * (1.0f / per), on = w * who[i].along;
        const Vec3 body = contact::nearest_on(on, feet, feet + Vec3{0, 0, 1.75f});
        if (quest::length(body - on) > wide) continue;
        const Vec3 chest = feet + Vec3{0, 0, 1.2f};
        float to[3] = {from[0] + chest.x * per, from[1] + chest.y * per, from[2] + chest.z * per}, a[3], hit[3];
        for (int k = 0; k < 3; k++) a[k] = from[k] + way[k] * 0.15f * per;
        if (swing_drive_world_ray(a, to, hit) == 1 && quest::length(Vec3{to[0] - hit[0], to[1] - hit[1], to[2] - hit[2]}) > 0.5f * per) continue;
        std::copy(to, to + 3, at);
        if (far != nullptr) *far = quest::length(chest);
        return who[i].id;
    }
    return 0;
}

#include "vr/powers_own.inl"
#include "vr/comic_play.inl"
#include "vr/powers_small.inl"

bool powers_shown() {  // something of theirs is to be drawn: the depth of the scene is wanted
    const PowersGlue& p = g_powers;
    const double now = p.log_at < 0 ? 0 : g_claims_body.now;
    if (g_comic.on && (g_claims_here & claims::kFight) != 0) return true;  // (before the first burst, not after it)
    for (const PowersGlue::Net& n : p.net) if (n.id != 0 && now - n.at < n.stays + powers::kNetGoes) return true;
    return now - p.ring_at < powers::kRingFor || powers_own_shown(now) || powers_small_shown(now);
}

void powers_set(const chars::Character* who) {
    char t[420];
    std::string can;
    if (who != nullptr) for (const std::string& s : who->powers) can += (can.empty() ? "" : " ") + s;
    std::snprintf(t, sizeof t, "set: powers %s, gestures %s, the web shot by the trigger %s; he is %s: web tie, web splat, zip strike and super jump %s (the jump's height needs Swing style Physics: %s), his own words \"%s\"; the game's damage for them %s", g_settings.powers ? "On" : "Off",
                  g_settings.gestures ? "On" : "Off", g_settings.web_taps ? "On" : "Off", who != nullptr ? who->name.c_str() : "nobody known", powers_webs(who) ? "yes" : "no (characters.txt: webs = no)", g_physics_on ? "it runs" : "NO, the game's own jump then",
                  can.c_str(), enemy_hurt::works() ? "runs" : "DOES NOT RUN this time");
    if (g_powers.set_was == t) return;
    g_powers.set_was = t;
    TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 powers: %s", t);
}

// A splat's web gets there: everybody round him.
void powers_splat_lands(JNIEnv* env, double now) {
    PowersGlue& p = g_powers;
    p.lands.on = false;
    const float per = std::max(1.0f, g_settings.world_scale);
    people_hold::Trunk him;
    float mid[3];
    std::copy(p.lands.to, p.lands.to + 3, mid);
    if (people_hold::trunk(p.lands.id, him)) for (int i = 0; i < 3; i++) mid[i] = 0.5f * (him.hips[i] + him.neck[i]);
    people_hold::Stands who[powers::kSplatMost];
    const int n = people_hold::around(mid, powers::kSplatRound, who, powers::kSplatMost);
    int hit = 0, walls = 0, bystanders = 0;
    for (int i = 0; i < n; i++) {
        if (who[i].civilian) { bystanders++; continue; }
        float at[3] = {who[i].feet[0], who[i].feet[1], who[i].feet[2]}, wall[3];
        at[g_up_axis] += g_up_sign * 1.1f * per;
        if (who[i].id != p.lands.id && swing_drive_world_ray(mid, at, wall) == 1) { walls++; continue; }
        enemy_hurt::hurt(who[i].id, enemy_hurt::kSplat, powers::kSplatPunches);
        powers_net(who[i].id, p.space.player, now, 2.2, false, who[i].id == p.lands.id ? 1.15f : 0.95f);
        hit++;
    }
    p.splat_hit += hit, p.splat_walls += walls;
    for (int h = 0; h < 2; h++) clip(h, now, std::min(1.0f, 0.45f + 0.12f * static_cast<float>(hit)), 0.04f, 0.10f, kFeelCombat);
    powers_sound(env, "web_splat", 0.9f, mid);
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the web splat lands on %d: %d webbed over within %.2f m (a punch's %.1f each), %d behind a wall, %d passers-by left alone", p.lands.id, hit,
                    static_cast<double>(powers::kSplatRound), static_cast<double>(powers::kSplatPunches), walls, bystanders);
}

// The zip strike: a fist's stroke as he flies in off a zip lands as an enemy is in reach.
void powers_strike(JNIEnv* env, const quest::FrameInfo& fi, bool may, double now) {
    PowersGlue& p = g_powers;
    const claims::BodyNow& b = g_claims_body;
    if (g_ps.zips > p.zips_seen) p.zip_at = now, p.zip_struck = false, p.zips++, p.stroke_at[0] = p.stroke_at[1] = -10;
    p.zips_seen = g_ps.zips;
    if (!may || p.zip_struck || now - p.zip_at > claims::ZipStrike::kAfter + powers::kStrikeKept) {
        p.strike = claims::ZipStrike{}, p.stroke_at[0] = p.stroke_at[1] = -10;
        return;
    }
    const float per = std::max(1.0f, g_settings.world_scale);
    float mid[3] = {p.space.player[0], p.space.player[1], p.space.player[2]};
    mid[g_up_axis] += g_up_sign * 0.9f * per;
    people_hold::Stands who[10];
    const int n = people_hold::around(mid, powers::kStrikeSees, who, 10);
    const Vec3 neck = quest::neck_of(fi.head);
    for (int h = 0; h < 2; h++) {
        const claims::HandNow& k = b.hand[h];
        const Vec3 out = fi.hand_grip[h].position - neck;
        const float l = quest::length(out), al = std::sqrt(k.at.side * k.at.side + k.at.up * k.at.up + k.at.ahead * k.at.ahead);
        const float speed = al > 0.05f ? (k.way.side * k.at.side + k.way.up * k.at.up + k.way.ahead * k.at.ahead) / al : 0.0f;
        if (p.strike.step(h, b, p.zip_at, 0, g_motion.fist(h), speed) && l > 0.05f && arm_world_way(p.space, out * (1.0f / l), p.stroke_way[h])) p.stroke_at[h] = now, p.stroke_speed[h] = speed;
        if (p.stroke_at[h] < 0) continue;
        float nearest = 1e9f;
        int id = 0;
        for (int i = 0; i < n && id == 0; i++) {
            if (who[i].civilian) continue;
            float d = 0, ll = 0;
            for (int a = 0; a < 3; a++) {
                const float v = who[i].feet[a] - mid[a] + (a == g_up_axis ? g_up_sign * 0.9f * per : 0.0f);
                d += v * p.stroke_way[h][a], ll += v * v;
            }
            if (d < 0.2f * std::sqrt(ll) && who[i].along > 1.0f) continue;  // (not the way he struck)
            nearest = std::min(nearest, who[i].along);
            if (who[i].along <= claims::ZipStrike::kEnemy) id = who[i].id;
        }
        if (id != 0) g_claims.ask(h, claims::kHandZipStrike, g_claims_here);
        if (id != 0 && g_claims.mine(claims::kHandZipStrike, h)) {
            p.zip_struck = true, p.strikes++;
            enemy_hurt::hurt(id, enemy_hurt::kZipStrike, powers::kStrikePunches);
            clip(h, now, 1.0f, 0.07f, 0.16f, kFeelCombat), clip(1 - h, now, 0.45f, 0.03f, 0.08f, kFeelCombat);
            hit_stop_ask(90);
            powers_sound_on(env, "power_hit", 1.0f, id);
            TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the zip strike: the %s fist at %.1f m/s, %.2f s after the zip, on %d, %.1f m off, %.0f ms after the stroke", h == 0 ? "left" : "right",
                            static_cast<double>(p.stroke_speed[h]), now - p.zip_at, id, static_cast<double>(nearest), 1000 * (now - p.stroke_at[h]));
            return;
        }
        if (now - p.stroke_at[h] > powers::kStrikeKept) {
            p.stroke_at[h] = -10;
            char t[120];
            if (nearest < 1e8f) std::snprintf(t, sizeof t, "the nearest enemy that way was %.1f m off (%.1f at most)", static_cast<double>(nearest), static_cast<double>(claims::ZipStrike::kEnemy));
            else std::snprintf(t, sizeof t, "no enemy within %.0f m that way", static_cast<double>(powers::kStrikeSees));
            powers_near_miss(now, "the zip strike", t);
        }
    }
}

// The super jump. The answer: the jump button is to be shown as pressed.
bool powers_jump(JNIEnv* env, const quest::FrameInfo& fi, bool may, double now) {
    PowersGlue& p = g_powers;
    const claims::BodyNow& b = g_claims_body;
    if (p.jumping) {  // how high it took him, told as he is down (or on something else) again
        const float high = g_up_sign * (p.space.player[g_up_axis] - p.jump_from[g_up_axis]) / std::max(1.0f, g_settings.world_scale);
        if (std::isfinite(high)) p.jump_high = std::max(p.jump_high, high);
        if (!b.feet) p.jump_left = true;
        if ((b.feet && p.jump_left) || (!p.jump_left && now - p.jump_at > 1.2) || now - p.jump_at > 20) {
            p.jumping = false, p.jump_rest.begin(now, powers::kJumpRest);
            if (p.jump_left) TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the super jump took him %.1f m up; down again %.1f s after it", static_cast<double>(p.jump_high), now - p.jump_at);
            else TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 powers: WRONG: the super jump never left the ground");
        }
    }
    char t[160];
    if (!may || p.jumping) {
        p.jump.clear();
        return p.jumping && now - p.jump_at < powers::kJumpPress;
    }
    const bool thrown = p.jump.step(b);
    if (thrown && !p.jump_rest.ready(now)) {
        std::snprintf(t, sizeof t, "it comes again in %.1f s", p.jump_rest.left(now));
        powers_near_miss(now, "the super jump", t);
    } else if (thrown) {
        g_claims.ask(2, claims::kBothSuperJump, g_claims_here);
    }
    const bool mine = thrown && p.jump_rest.ready(now) && g_claims.mine(claims::kBothSuperJump, 2);
    powers_near_miss(now, "the super jump", p.jump_miss.step(b, thrown, t, sizeof t));
    if (!mine) return false;
    Vec3 ahead = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
    ahead.y = 0;
    const float l = quest::length(ahead);
    float way[3] = {0, 0, 0}, v[3];
    if (l > 0.1f) arm_world_way(p.space, ahead * (1.0f / l), way);
    for (int i = 0; i < 3; i++) v[i] = way[i] * powers::kJumpOn + (i == g_up_axis ? g_up_sign * powers::kJumpUp : 0.0f);
    if (g_physics_on) swing_drive_launch(v);
    p.jumps++, p.jumping = true, p.jump_left = false, p.jump_at = now, p.jump_high = 0;
    std::copy(p.space.player, p.space.player + 3, p.jump_from), std::copy(p.space.player, p.space.player + 3, p.ring_place);
    p.ring_at = now;
    for (int h = 0; h < 2; h++) clip(h, now, 0.95f, 0.08f, 0.30f, kFeelSwing);
    powers_sound(env, "super_jump", 1.0f);
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the super jump: %s, his hands up at %.1f and %.1f m/s; %s", b.seated ? "seated" : "his knees bent", static_cast<double>(b.hand[0].way.up),
                    static_cast<double>(b.hand[1].way.up), g_physics_on ? "21 m/s up, 5 ahead" : "the game's own jump alone (Swing style is not Physics, or third person)");
    return true;
}

// Before the motion. The answer: the triggers it is to see, -1 his own; the third above 0: the jump button pressed.
const float* powers_frame(JNIEnv* env, const MotionInput& in, const quest::FrameInfo& fi, const glx::Camera& cam, double now, float dt) {
    static float s_trig[3];
    PowersGlue& p = g_powers;
    s_trig[0] = s_trig[1] = s_trig[2] = -1;
    const chars::Character* who = chars::now();
    if (p.log_at < 0) p.log_at = now;
    if (!g_settings.powers) {
        for (int h = 0; h < 2; h++) p.down[h] = true, p.trig[h] = powers::Held{}, p.on[h] = powers::OnHim{}, p.tap_held[h] = false;
        p.splat = claims::SplatStart{}, p.lands.on = p.ties.on = p.may = false;
        powers_own_off(env, now);
        if (now >= p.set_at) p.set_at = now + 1.0, powers_set(who);
        return s_trig;
    }
    const auto t0 = std::chrono::steady_clock::now();
    if (now >= p.set_at) p.set_at = now + 1.0, powers_set(who);
    const claims::BodyNow& b = g_claims_body;
    const float per = std::max(1.0f, g_settings.world_scale);
    const bool play = in.play && !in.menus && !g_opts_shown && people_spaces(fi, cam, p.space, p.view);
    const bool webs = play && powers_webs(who) && b.fight && in.fighting && g_settings.web_taps && g_settings.gestures && !b.sign;
    // the rests that are over, felt
    p.jump_rest.back(now);  // (a second: not told)
    for (powers::Cool* c : {&p.splat_rest, &p.tie_rest}) {
        if (c->back(now) && play) for (int h = 0; h < 2; h++) clip(h, now, 0.16f, 0.012f, 0.02f, kFeelTouch);
    }
    const auto& c = fi.controls;
    const float real[2] = {c.left_trigger, c.right_trigger};
    bool pulled[2];
    if (in.scene_changed) p.down[0] = p.down[1] = true;  // (the trigger that closed the VR menu is no pull)
    float palm[2][3], aim[2][3];
    bool seen[2];
    for (int h = 0; h < 2; h++) {
        const bool is = real[h] > (p.down[h] ? claims::kTrigEasy : claims::kTrigPull);
        pulled[h] = is && !p.down[h];
        p.down[h] = is;
        if (pulled[h]) p.pulled_at[h] = now;
        p.palm_ok[h] = seen[h] = play && fi.hand_valid[h] && arm_world(p.space, fi.hand_grip[h].position, palm[h]) && arm_world_way(p.space, quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}), aim[h]);
    }
    p.may = play && in.play;
    {
        const Vec3 neck = quest::neck_of(fi.head);
        if (play) arm_world(p.space, neck, p.neck_w);
        for (int h = 0; h < 2; h++) {
            if (seen[h]) std::copy(palm[h], palm[h] + 3, p.palm_w[h]), std::copy(aim[h], aim[h] + 3, p.aim_w[h]);
            const Vec3 out = fi.hand_grip[h].position - neck;
            const float l = quest::length(out);
            p.fist_way_ok[h] = seen[h] && l > 0.05f && arm_world_way(p.space, out * (1.0f / l), p.fist_way[h]);
        }
    }
    // ---- the splat
    const bool waits = p.splat.first >= 0;
    if (webs && seen[0] && seen[1] && (waits || ((pulled[0] || pulled[1]) && claims::SplatStart::pose(b)))) {
        float mid[3], way[3], at[3] = {}, far = 0;
        for (int i = 0; i < 3; i++) mid[i] = 0.5f * (palm[0][i] + palm[1][i]), way[i] = aim[0][i] + aim[1][i];
        const float l = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        for (float& v : way) v /= std::max(1e-3f, l);
        const int id = l > 0.5f ? powers_aimed(mid, way, powers::kSplatWide, per, at, &far) : 0;
        if (!waits && !p.splat_rest.ready(now)) {
            char t[80];
            std::snprintf(t, sizeof t, "it comes again in %.1f s: two web shots", p.splat_rest.left(now));
            if (pulled[0] && pulled[1]) powers_near_miss(now, "the web splat", t);
        } else if (!waits && id == 0) {
            if (pulled[0] && pulled[1]) powers_near_miss(now, "the web splat", "no enemy between his hands' lines within 22 m, or a wall before him");
        } else {
            for (int h = 0; h < 2; h++) g_claims.ask(h, claims::kTrigSplat, g_claims_here);
            const bool mine = g_claims.mine(claims::kTrigSplat, 0) && g_claims.mine(claims::kTrigSplat, 1);
            const int first = p.splat.first;
            const claims::SplatStart::Answer a = mine ? p.splat.step(b, pulled) : waits ? claims::SplatStart::kWasTap : claims::SplatStart::kNo;
            if (a == claims::SplatStart::kWaits) {
                const int h = p.splat.first;
                if (first < 0) p.trig[h].take(), p.waited++;
            } else if (a == claims::SplatStart::kWasTap) {
                p.trig[p.splat.first].give(now);
                p.wait_most = std::max(p.wait_most, static_cast<float>(now - p.splat.first_at)), p.was_taps++;
                p.splat.taken();
            } else if (a == claims::SplatStart::kSplat) {
                for (int h = 0; h < 2; h++) p.trig[h].take();
                p.splats++, p.splat_rest.begin(now, powers::kSplatRest);
                p.lands.on = true, p.lands.at = now + far / powers::kWebFast, p.lands.id = id;
                if (id != 0) std::copy(at, at + 3, p.lands.to);
                else for (int i = 0; i < 3; i++) p.lands.to[i] = mid[i] + way[i] * 8.0f * per;
                for (int h = 0; h < 2; h++) powers_line(h, id, p.lands.to, now, false), clip(h, now, 0.85f, 0.04f, 0.08f, kFeelCombat);
                game_sound(web_sound::kShot);
                TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the web splat: both triggers %.0f ms apart, his hands %.0f cm apart and %.0f cm ahead; at %d, %.1f m off; it lands in %.0f ms",
                                1000 * std::fabs(p.pulled_at[0] - p.pulled_at[1]), 100.0 * static_cast<double>(claims::apart(b.hand[0].at, b.hand[1].at)),
                                100.0 * static_cast<double>(std::min(b.hand[0].at.ahead, b.hand[1].at.ahead)), id, static_cast<double>(far), 1000.0 * static_cast<double>(far / powers::kWebFast));
            }
        }
    } else if (waits) {  // (the fight is over, a sign is up, a hand is lost: it was a tap)
        p.trig[p.splat.first].give(now), p.was_taps++, p.splat.taken();
    } else if (webs && (pulled[0] || pulled[1])) {
        char t[120];
        powers_near_miss(now, "the web splat", powers::splat_near_miss(b, std::fabs(p.pulled_at[0] - p.pulled_at[1]), t, sizeof t));
    }
    if (p.lands.on && now >= p.lands.at) powers_splat_lands(env, now);
    // ---- the tie: whom each held web is on
    std::uintptr_t on[2] = {0, 0};
    for (int h = 0; h < 2; h++) {
        if (!p.down[h] || !webs) p.tap_held[h] = false;
        int id = 0;
        if (p.tap_held[h] && seen[h] && now - p.looked_at[h] > 0.045) {
            p.looked_at[h] = now;
            float at[3];
            id = powers_aimed(palm[h], aim[h], powers::kWide, per, at, nullptr);
        }
        if (const people_hold::View v = people_hold::view(h); v.how == people_hold::kLine && v.stands) id = v.id;
        p.on[h].step(p.tap_held[h], id, now);
        on[h] = static_cast<std::uintptr_t>(p.on[h].id);
    }
    if (on[0] == 0 || on[1] == 0) p.tie_spent = false, p.tie_near = 0;
    if (!p.tie_spent && !p.ties.on && claims::TieStart::now_tied(on, p.pulled_at)) {
        for (int h = 0; h < 2; h++) g_claims.ask(h, claims::kHeldTie, g_claims_here);
        if (!p.tie_rest.ready(now)) {
            char t[80];
            std::snprintf(t, sizeof t, "it comes again in %.1f s", p.tie_rest.left(now));
            powers_near_miss(now, "the web tie", t), p.tie_spent = true;
        } else if (g_claims.mine(claims::kHeldTie, 0) && g_claims.mine(claims::kHeldTie, 1)) {
            p.tie_spent = true, p.ties_n++;
            p.ties.on = true, p.ties.id = static_cast<int>(on[0]), p.ties.at = now, p.ties.no = 0;
            p.tie_rest.begin(now, powers::kTieRest);
            for (int h = 0; h < 2; h++) people_hold::let_go(h, 1, true);  // (his line on one who stands just lets go of him)
        }
    } else if (!p.tie_spent && p.tie_near == 0 && on[0] != 0 && on[1] != 0) {
        char t[120];
        p.tie_near = 1, powers_near_miss(now, "the web tie", powers::tie_near_miss(on, p.pulled_at, t, sizeof t));
    }
    if (p.ties.on && p.ties.no == 0 && (!people_hold::has(p.ties.id) || now - p.ties.at > 0.5)) {
        p.ties.no = enemy_hurt::end(p.ties.id, enemy_hurt::kTied);
        people_hold::Trunk t;
        if (people_hold::trunk(p.ties.id, t)) for (int h = 0; h < 2; h++) powers_line(h, p.ties.id, t.neck, now, true);
        game_sound(web_sound::kTension);
        if (p.ties.no == 0) p.ties.on = false, p.tie_rest.forget(), p.refused++;  // (the queue is full)
    }
    if (enemy_hurt::Result r; p.ties.on && p.ties.no != 0 && enemy_hurt::answered(p.ties.no, r)) {
        p.ties.on = false;
        const bool ok = r.why == enemy_hurt::kOk && r.ended;
        if (ok) {
            p.tied++;
            powers_net(p.ties.id, p.space.player, now, 6.0, true, 1);
            for (int h = 0; h < 2; h++) clip(h, now, 0.90f, 0.05f, 0.12f, kFeelCombat);
            powers_sound_on(env, "web_tie", 0.9f, p.ties.id);
        } else {
            p.refused++, p.tie_rest.forget();
            for (int h = 0; h < 2; h++) clip(h, now, 0.20f, 0.02f, 0.01f, kFeelCombat);
        }
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 powers: the web tie on %d, both webs held on him, the second %.2f s after the first: %s%s, %.0f ms after it was made", p.ties.id,
                        std::fabs(p.pulled_at[0] - p.pulled_at[1]), ok ? "he is tied up and out of the fight" : "refused: ", ok ? "" : r.guarded ? "his guard is up (a counter opens it)" : enemy_hurt::kNoNames[r.why], 1000 * (now - p.ties.at));
    } else if (p.ties.on && now - p.ties.at > 3.0) {
        p.ties.on = false, p.tie_rest.forget(), p.refused++;
        TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 powers: WRONG: the web tie on %d was never answered by the game", p.ties.id);
    }
    for (int h = 0; h < 2; h++) s_trig[h] = p.trig[h].step(real[h], now);
    const bool moves = play && powers_webs(who) && g_settings.gestures && !in.climbing && !in.on_wall;
    powers_strike(env, fi, moves, now);
    if (powers_jump(env, fi, moves, now)) s_trig[2] = 1;
    const bool own = play && g_settings.gestures;
    powers_shock(env, own && powers_can(who, "shock"), now);
    powers_cloak(env, in, own && powers_can(who, "camouflage"), now);
    powers_cars(env, own && powers_can(who, "cars") && in.play, now);
    powers_dash(env, moves && powers_can(who, "dash"), dt, now);
    powers_talons(env, own && powers_can(who, "talons"), dt, now);
    powers_own_log(now), powers_small_log(now);
    p.us_most = std::max(p.us_most, static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1e6));
    // the 10 s of it, if there was any
    if (now - p.log_at >= 10.0) {
        p.log_at = now;
        if (p.splats + p.ties_n + p.near_misses + p.waited + p.refused + p.strikes + p.jumps > 0) {
            LOGI("vr: 1.0.1 powers, these 10 s: web splats %ld (%ld webbed over, %ld behind walls), web ties %ld (%ld tied, %ld refused), zip strikes %ld in %ld zips, super jumps %ld; near misses %ld; first pulls that waited for a second %ld, %ld of them "
                 "taps after all, %.0f ms late at most; nets drawn in %ld frames; sounds asked %ld, begun %ld; CPU a frame at most %.0f us", p.splats, p.splat_hit, p.splat_walls, p.ties_n, p.tied, p.refused,
                 p.strikes, p.zips, p.jumps, p.near_misses, p.waited, p.was_taps, 1000.0 * static_cast<double>(p.wait_most), p.drawn, p.sounds, p.sounds_ok, static_cast<double>(p.us_most));
        }
        p.splats = p.splat_hit = p.splat_walls = p.ties_n = p.tied = p.refused = p.near_misses = p.waited = p.was_taps = p.drawn = p.sounds = p.sounds_ok = p.zips = p.strikes = p.jumps = 0;
        p.wait_most = p.us_most = 0;
    }
    return s_trig;
}

// After the motion: which trigger is held past a tap (its web stays on whom it was shot at).
void powers_heard(JNIEnv* env, const MotionEvents& mev, const quest::FrameInfo& fi, double now) {
    if (!g_settings.powers) return;
    for (int h = 0; h < 2; h++) if (mev.tap_held[h] && g_powers.down[h]) g_powers.tap_held[h] = true;
    powers_shock_thrown(mev, g_powers.may, now);
    powers_cloak_struck(env, mev, now);
    powers_heavy(env, mev, g_powers.may && powers_can(chars::now(), "heavy"), now);
    powers_volley(mev, fi, g_powers.may && powers_can(chars::now(), "volley"), now);
}

// The nets and what is wound round them: the port's own solid things (after props_begin). `w`: the world's place in the room.
void powers_draw(const WorldFromRoom& w, bool play, double now) {
    PowersGlue& p = g_powers;
    if (!play || !w.valid || !g_settings.powers) return;
    if (p.mesh[0] < 0) {
        for (int i = 0; i < 3; i++) p.mesh[i] = g_props.view.add(powers_model::net(i));
        p.mesh[3] = g_props.view.add(powers_model::wound());
        p.mesh[4] = g_props.view.add(powers_model::ring());
        for (int i = 0; i < 4; i++) p.bolts[i] = g_props.view.add(powers_model::bolt(i));
    }
    const float tint[3] = {static_cast<float>((g_silk_now >> 16) & 255u) / 255.0f, static_cast<float>((g_silk_now >> 8) & 255u) / 255.0f, static_cast<float>(g_silk_now & 255u) / 255.0f};
    bool any = false;
    for (int i = 0; i < 12; i++) {
        PowersGlue::Net& n = p.net[i];
        if (n.id == 0) continue;
        const double age = now - n.at;
        people_hold::Trunk t;
        if (age > n.stays + powers::kNetGoes || age < 0 || !people_hold::trunk(n.id, t)) {
            n.id = 0;
            continue;
        }
        const Vec3 hips = room_of(w, t.hips), neck = room_of(w, t.neck), from = room_of(w, n.from), up = neck - hips;
        const float tall = quest::length(up);
        if (!std::isfinite(tall) || tall < 0.05f || tall > 1.5f) continue;
        const float ahead[3] = {t.neck[0] + t.face[0] * w.scale, t.neck[1] + t.face[1] * w.scale, t.neck[2] + t.face[2] * w.scale};
        const Vec3 z = up * (1.0f / tall);
        PropDraw d;
        d.group = 20 + i;
        for (int k = 0; k < 3; k++) d.tint[k] = tint[k];
        d.alpha = powers::net_alpha(age, n.stays);
        const auto across = [&](Vec3 v) {  // (what of v is square to him)
            v = v - z * pistol::dot(v, z);
            const float l = quest::length(v);
            return l > 1e-3f ? v * (1.0f / l) : Vec3{z.y, -z.x, 0};
        };
        if (n.wound) {
            const Vec3 y = across(room_of(w, ahead) - neck), x{y.y * z.z - y.z * z.y, y.z * z.x - y.x * z.z, y.x * z.y - y.y * z.x};
            const float grown = powers::net_size(age);
            const Vec3 col[3] = {x * grown, y * grown, up * std::min(1.0f, static_cast<float>(age / 0.18))};
            for (int k = 0; k < 3; k++) d.lin[3 * k] = col[k].x, d.lin[3 * k + 1] = col[k].y, d.lin[3 * k + 2] = col[k].z;
            d.mesh = p.mesh[3], d.off[0] = hips.x, d.off[1] = hips.y, d.off[2] = hips.z;
        } else {
            const Vec3 out = across(from - neck), side{z.y * out.z - z.z * out.y, z.z * out.x - z.x * out.z, z.x * out.y - z.y * out.x};
            const float s = n.size * powers::net_size(age);
            const Vec3 at = hips + up * 0.62f + out * 0.17f, col[3] = {side * s, z * s, out * s};
            for (int k = 0; k < 3; k++) d.lin[3 * k] = col[k].x, d.lin[3 * k + 1] = col[k].y, d.lin[3 * k + 2] = col[k].z;
            d.mesh = p.mesh[i % 3], d.off[0] = at.x, d.off[1] = at.y, d.off[2] = at.z;
        }
        any = props_give(d) || any;
    }
    if (const double age = now - p.ring_at; age >= 0 && age < powers::kRingFor) {  // the ring of a super jump, on the ground where he left it
        const Vec3 at = room_of(w, p.ring_place);
        PropDraw d;
        d.group = 40, d.mesh = p.mesh[4], d.alpha = 0.8f * powers::ring_alpha(age), d.light = true;
        for (int k = 0; k < 3; k++) d.tint[k] = tint[k];
        const float s = powers::ring_size(age);
        for (float& e : d.lin) e = 0;
        d.lin[0] = s, d.lin[5] = -s, d.lin[7] = s;  // (flat: its +z is up in the room, y)
        d.off[0] = at.x, d.off[1] = at.y + 0.06f, d.off[2] = at.z;
        any = props_give(d) || any;
    }
    any = powers_own_draw(w, p.bolts, now) || any;
    p.drawn += any ? 1 : 0;
}

// The lines from his wrists to them, a moment long (after people_draw: a hand's line that is somebody else's stays that one's).
void powers_lines_own(OverlayFrame& ov, const quest::FrameInfo& fi, const glx::Camera& cam, bool drawn, double now) {
    PowersGlue& p = g_powers;
    constexpr double kFor = 0.55;
    if (!drawn || (now - p.line[0].at > kFor && now - p.line[1].at > kFor)) return;
    ArmSpace hands, view;
    if (!people_spaces(fi, cam, hands, view)) return;
    const WorldFromRoom w = room_in_world(view);
    for (int h = 0; h < 2; h++) {
        PowersGlue::Line& l = p.line[h];
        const double age = now - l.at;
        if (!w.valid || age < 0 || age > kFor || g_people.strand[h].on || !g_frame_hands_valid || !g_frame_hand[h].valid) continue;
        const HandInput& hi = g_frame_hand[h];
        Vec3 wrist, fingers, back;
        glove_frame(hi.grip, h == 0, wrist, fingers, back);
        Vec3 from = web_shooter(wrist, fingers, back);
        if (!g_first_person) {
            float at[3];
            if (!arm_world(hands, from, at)) continue;
            from = room_of(w, at);
        }
        if (people_hold::Trunk t; people_hold::trunk(l.id, t)) for (int i = 0; i < 3; i++) l.to[i] = t.hips[i] + (t.neck[i] - t.hips[i]) * 0.62f;
        WebStrand o;
        o.on = true, o.from = from, o.to = room_of(w, l.to);
        const float len = quest::length(o.to - o.from), side = h == 0 ? -1.0f : 1.0f, flown = l.stuck ? 1.0f : std::min(1.0f, static_cast<float>(age) * powers::kWebFast / std::max(1.0f, len));
        if (!std::isfinite(len) || len < 0.05f) continue;
        o.alpha = std::clamp(static_cast<float>((kFor - age) / 0.25), 0.0f, 1.0f);
        if (flown < 1) o.to = o.from + (o.to - o.from) * flown, web_fly(o, l.look, flown, len * flown, static_cast<float>(age), side);
        else web_catch(o, l.look, static_cast<float>(age) - (l.stuck ? 0.0f : len / powers::kWebFast), len, side, true);
        ov.web[h] = o;
    }
}
void powers_lines(JNIEnv* env, OverlayFrame& ov, const quest::FrameInfo& fi, const glx::Camera& cam, bool drawn, double now) {
    if (!g_settings.powers) {
        g_powers_own.vine[0].on = g_powers_own.vine[1].on = false;
        return;
    }
    powers_lines_own(ov, fi, cam, drawn, now);
    const bool may = drawn && powers_can(chars::now(), "tendrils");
    ArmSpace hands, view;
    powers_vines(env, ov.web, may && people_spaces(fi, cam, hands, view) ? room_in_world(view) : WorldFromRoom{}, may, now);
}
