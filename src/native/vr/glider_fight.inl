// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 80): what the Green Goblin fights with, in the frame (glider_arms.h has the rules, enemy_hurt.h makes a hit
// one of the game's own): pumpkin bombs from the bag at his hip (the one without the phone; on foot too), or straight out of an open hand by
// its trigger (item 101: he has no webs), the glider's guns, its nose.
// Inside tasm2vr.cpp after glider_play.inl; glider_fight_frame runs beside pistol_frame, glider_fight_draw beside pistol_draw.
// Does an open hand's trigger throw one? (option bomb_trigger; only of one who has no webs: g_webless)
bool bombs_by_trigger() {
    const chars::Character* who = chars::now();
    return g_settings.bomb_trigger && who != nullptr && who->can("bombs");
}
struct GliderFight {
    static constexpr int kBombs = 4;
    glider_arms::Bomb bomb[kBombs];
    struct Burst { float at[3] = {}; double t = -10; } burst[kBombs];
    int next = 0, held[2] = {-1, -1};
    bool shut[2] = {true, true}, had[2] = {false, false};
    Vec3 was[2][6];
    double was_t[2][6] = {}, seen_at[2] = {-10, -10};  // (seen: when the headset last knew that hand)
    std::uint32_t player = 0;
    int was_n[2] = {0, 0};
    double shot_at[2] = {-10, -10}, near_told = -10;
    struct Tracer { float from[3] = {}, to[3] = {}; bool met = false, person = false; double t = -10; } tracer[2];
    struct Rammed { int id = 0; double t = -10; } rammed[8];
    int rams = 0, mesh[5] = {-1, -1, -1, -1, -1};
    double log_at = -10, scared_at = -10;
    bool pull[2] = {true, true};
    double toss_at = -10, toss_told = -10;
    long tossed = 0, toss_no = 0;
    int toss_said = 0;
    long taken = 0, thrown = 0, dropped = 0, went_off = 0, blown = 0, shots = 0, shot_met = 0, ram_n = 0, no_ray = 0, meant = 0, refused = 0;
} g_gf;

Vec3 glider_up() {
    Vec3 u;
    (&u.x)[g_up_axis] = g_up_sign;
    return u;
}
int glider_around(const Vec3& at, float reach, glider_arms::Body* out, int most, float per) {
    people_hold::Stands who[24];
    const float w[3] = {at.x * per, at.y * per, at.z * per};
    const int n = people_hold::around(w, reach + 0.9f, who, std::min(most, 24));
    for (int i = 0; i < n; i++) out[i] = {who[i].id, who[i].civilian, Vec3{who[i].feet[0], who[i].feet[1], who[i].feet[2]} * (1 / per), who[i].low ? 0.5f : 1.82f};
    return n;
}
// The arm's speed in the room as it lets go: the best 40 ms of its last 120.
Vec3 glider_hand_speed(const GliderFight& g, int h) {
    Vec3 best;
    for (int i = 0; i < std::min(g.was_n[h], 6); i++) {
        for (int j = 0; j < std::min(g.was_n[h], 6); j++) {
            const double t = g.was_t[h][i] - g.was_t[h][j];
            if (t < 0.025 || t > 0.060) continue;
            const Vec3 v = (g.was[h][i] - g.was[h][j]) * static_cast<float>(1.0 / t);
            if (quest::length(v) > quest::length(best)) best = v;
        }
    }
    return best;
}

void glider_fight_frame(JNIEnv* env, const quest::FrameInfo& fi, const glx::Camera& cam, bool play_3d, bool menus, double now, float dt) {
    using namespace glider_arms;
    GliderFight& g = g_gf;
    const chars::Character* who = chars::now();
    const bool bombs = who != nullptr && who->can("bombs");
    for (bool& b : g_bomb_near) b = false;
    const auto free_hand = [&](int h) {
        if (g.had[h]) g_hand_full[h] = false;
        g.had[h] = false, g.held[h] = -1;
    };
    if (!bombs && !g_glider_has && g.log_at < 0) return;
    ArmSpace hands, view;
    const bool may = play_3d && !menus && !g_opts_shown && !engine_camera_play_held() && !(g_first_person && g_at_game_cam) && g_up_known && people_spaces(fi, cam, hands, view);
    if (const std::uint32_t player = player_object(); player != g.player) {  // (a load: nothing of the street before goes off in the new one)
        int n = 0;
        for (int i = 0; i < GliderFight::kBombs; i++) {
            if (g.bomb[i].is == Bomb::kFlies || g.bomb[i].is == Bomb::kLit) g.bomb[i] = Bomb{}, n++;
        }
        if (n > 0) LOGI("vr: 1.0.1 bomb: %d of them gone with the level", n);
        g.player = player;
    }
    const float per = std::max(1.0f, g_settings.world_scale);
    const Vec3 up = glider_up();
    const glider::Told board = swing_drive_state().glider;
    const Vec3 ride = board.where == glider::kRiding ? board.v : Vec3{};
    const auto units = [&](const Vec3& v, float out[3]) { out[0] = v.x * per, out[1] = v.y * per, out[2] = v.z * per; };
    // ---- the bag: an open hand closes there, slowly (HolsterGrip, the pistol's rule, the other side)
    const float side = g_settings.left_handed ? 1.0f : -1.0f;
    for (int h = 0; h < 2; h++) {
        const float squeeze = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
        const bool shut = squeeze > (g.shut[h] ? claims::kGripOpen : claims::kGripShut), closes = shut && !g.shut[h];
        g.shut[h] = shut;
        if (fi.hand_valid[h]) {
            const int k = g.was_n[h]++ % 6;
            g.was[h][k] = fi.hand_grip[h].position, g.was_t[h][k] = now, g.seen_at[h] = now;
        } else if (now - g.seen_at[h] > 0.15) {
            g.was_n[h] = 0;
        }
        if (g.held[h] >= 0) {
            Bomb& b = g.bomb[g.held[h]];
            if (shut && may && bombs && now - g.seen_at[h] < 1.0) continue;  // (out of the headset's sight for a moment: it stays in his hand)
            float at[3], v[3] = {0, 0, 0};
            const bool seen = g.was_n[h] > 0;  // (from where that hand was seen last)
            const bool known = may && bombs && seen && arm_world(hands, g.was[h][(g.was_n[h] + 5) % 6], at) && arm_world_way(hands, glider_hand_speed(g, h), v, false);
            free_hand(h);
            if (!known) {
                b = Bomb{};
                LOGI("vr: 1.0.1 bomb: the one in the %s hand is back in the bag: %s", h == 0 ? "left" : "right", !bombs ? "he is somebody else" : !may ? "a menu or a scene" : "the hand is out of sight");
                continue;
            }
            const Vec3 from{at[0] / per, at[1] / per, at[2] / per}, hand{v[0], v[1], v[2]};
            Body near[24];
            const int n = glider_around(from, 45, near, 24, per);
            const Vec3 speed = throw_speed(hand, ride, from, up, near, n, g_settings.pistol_help);
            b.fly(from, speed, now);
            const bool dropped = quest::length(speed - ride) < glider_arms::kThrowLeast;
            (dropped ? g.dropped : g.thrown)++;
            clip(h, now, dropped ? 0.25f : 0.7f, 0.02f, 0.05f, kFeelCombat);
            LOGI("vr: 1.0.1 bomb: %s by the %s hand: the arm %.1f m/s, it flies at %.1f (%.1f up), %d enemies and people within 45 m", dropped ? "let fall" : "thrown", h == 0 ? "left" : "right",
                 static_cast<double>(quest::length(hand)), static_cast<double>(quest::length(speed)), static_cast<double>(glide::dot3(speed, up)), n);
            continue;
        }
        if (!may || !bombs || !fi.hand_valid[h] || g_hand_full[h]) continue;
        const claims::HandNow& k = g_claims_body.hand[h];
        const bool hip = behind_hip(fi, h) && !player_fighting(), place = claims::HolsterGrip::in(k.at, side);
        g_bomb_near[h] = place && !hip && k.valid && k.free;
        if (!closes || !place) continue;
        const bool mine = claims::winner(claims::kGrip, g_claims.want[h]) == claims::kGripBomb;  // (a frame ago, as the pistol's)
        if (g_bomb_near[h] && mine && k.trigger <= claims::kTrigEasy && k.speed <= claims::HolsterGrip::kSlow) {
            for (int i = 0; i < GliderFight::kBombs && g.bomb[g.next].is == Bomb::kHeld; i++) g.next = (g.next + 1) % GliderFight::kBombs;
            g.bomb[g.next].take(h, now), g.held[h] = g.next, g.next = (g.next + 1) % GliderFight::kBombs;
            g_hand_full[h] = g.had[h] = true, g.taken++;
            clip(h, now, 0.6f, 0.03f, 0.08f, kFeelTouch), port_sound(env, "bomb_take", 0.7f);
            g_menu.hint("hint_bomb_101", "A pumpkin bomb: swing your arm and let go of the grip. It goes off on an enemy, or a second after it lands.", now);
        } else if (now - g.near_told > 1.0) {
            g.near_told = now, g.refused++;
            LOGI("vr: 1.0.1 bomb: a grip at the bag took none (%s hand, %.1f m/s, trigger %.2f): %s", h == 0 ? "left" : "right", static_cast<double>(k.speed), static_cast<double>(k.trigger),
                 hip ? "behind the hip: the phone's place" : !k.free ? "the hand has something" : k.speed > claims::HolsterGrip::kSlow ? "too fast" : k.trigger > claims::kTrigEasy ? "the trigger was pulled"
                                                                                                                                                                            : "another move's grip");
        }
    }
    // ---- the open hand's trigger (item 101): at once, where that hand points; whom its line picks gets it by the low arc
    for (int h = 0; h < 2; h++) {
        const float t = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        const bool down = t > (g.pull[h] ? claims::kTrigEasy : claims::kTrigPull), fresh = down && !g.pull[h];
        g.pull[h] = down;
        if (!fresh || !may || !g_webless || !bombs_by_trigger() || !g_claims.mine(claims::kTrigBomb, h)) continue;  // (another move's pull: no word of it here)
        const auto no = [&](const char* why) {
            g.toss_no++, clip(h, now, 0.2f, 0.0f, 0.03f, kFeelTouch);
            if (now - g.toss_told > 1.0) g.toss_told = now, LOGI("vr: 1.0.1 bomb: none by the %s trigger: %s", h == 0 ? "left" : "right", why);
        };
        float aim[3], at[3], far_at[3], hit[3];
        if (!fi.hand_valid[h] || !arm_world_way(hands, quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}), aim) || !arm_world(hands, fi.hand_grip[h].position, at)) {
            no("the hand is out of sight");
            continue;
        }
        if (now - g.toss_at < (powers::g_no_rest ? 0.3 : kTossRest)) {
            no("the next one is not in the hand yet (1.2 s)");
            continue;
        }
        int slot = -1;
        for (int i = 0; i < GliderFight::kBombs && slot < 0; i++) slot = g.bomb[i].is == Bomb::kNone ? i : -1;
        if (slot < 0) {
            no("four of them are about");
            continue;
        }
        for (int i = 0; i < 3; i++) far_at[i] = at[i] + aim[i] * kTossFar * per;
        const int wall = swing_drive_world_ray(at, far_at, hit);
        g.no_ray += wall < 0 ? 1 : 0;
        const Vec3 from = Vec3{at[0], at[1], at[2]} * (1 / per), way{aim[0], aim[1], aim[2]};
        const float far = wall == 1 ? quest::length(Vec3{hit[0], hit[1], hit[2]} * (1 / per) - from) : kTossFar;
        Body near[24];
        const int n = glider_around(from, kTossFar, near, 24, per), him = toss_at(from, way, up, near, n, g_settings.pistol_help, far);
        const Vec3 to = him >= 0 ? middle(near[him], up) : from + way * far, start = from + way * 0.12f, speed = toss_speed(start, to, ride, up);
        Bomb& b = g.bomb[slot];
        b = Bomb{}, b.fly(start, speed, now), b.worth = kTossWorth;
        g.toss_at = now, g.tossed++;
        clip(h, now, 0.7f, 0.02f, 0.06f, kFeelCombat), port_sound_at(env, "bomb_take", 0.6f, at);
        LOGI("vr: 1.0.1 bomb: thrown by the %s trigger at %s, %.1f m off, %.1f m/s (%.1f up), his own %.1f m/s", h == 0 ? "left" : "right", him >= 0 ? "an enemy" : wall == 1 ? "what the hand points at" : "the open air",
             static_cast<double>(quest::length(to - from)), static_cast<double>(quest::length(speed)), static_cast<double>(glide::dot3(speed, up)), static_cast<double>(quest::length(ride)));
    }
    if (g.toss_said < 1 && may && g_webless && bombs_by_trigger() && (g_glider_rides || player_fighting())) {  // (told when it is of use: he rides, or fights)
        g.toss_said = 1;
        g_menu.hint("hint_bomb_hand_101", "The Green Goblin has no webs: pull the trigger of an open hand and a pumpkin bomb flies where it points. One from the bag at your hip, thrown with your arm, "
                    "hits harder.", now);
    }
    // ---- those in the air, on the street
    for (int i = 0; i < GliderFight::kBombs && may; i++) {
        Bomb& b = g.bomb[i];
        if (b.is != Bomb::kFlies && b.is != Bomb::kLit) continue;
        const Vec3 to = b.next(up, dt);
        float a[3], c[3], hit[3];
        units(b.at, a), units(to + (quest::length(to - b.at) > 1e-4f ? (to - b.at) * (kBombR / quest::length(to - b.at)) : Vec3{}), c);
        const int met = swing_drive_world_ray(a, c, hit);
        g.no_ray += met < 0 ? 1 : 0;
        Vec3 where, n = up;
        if (met == 1) {  // which way it faces: two rays more, beside the first
            where = Vec3{hit[0], hit[1], hit[2]} * (1 / per);
            const Vec3 way = to - b.at;
            const float l = quest::length(way);
            if (l > 1e-4f) {
                const Vec3 f = way * (1 / l);
                Vec3 s = glide::cross3(f, std::fabs(glide::dot3(f, up)) < 0.9f ? up : Vec3{up.y, up.z, up.x});
                s = s * (1 / std::max(1e-4f, quest::length(s)));
                const Vec3 t = glide::cross3(s, f);
                Vec3 p[2];
                bool ok = true;
                for (int k = 0; k < 2; k++) {
                    const Vec3 o = (k == 0 ? s : t) * 0.04f;
                    float a1[3], c1[3], h1[3];
                    units(b.at + o - f * 0.1f, a1), units(where + o + f * 0.4f, c1);
                    ok = ok && swing_drive_world_ray(a1, c1, h1) == 1;
                    p[k] = Vec3{h1[0], h1[1], h1[2]} * (1 / per) - where;
                }
                Vec3 q = ok ? glide::cross3(p[0], p[1]) : Vec3{};
                if (const float ql = quest::length(q); ql > 1e-6f) n = q * ((glide::dot3(q, f) > 0 ? -1.0f : 1.0f) / ql);
                else n = f * -1.0f;
            }
        }
        Body near[24];
        const int m = glider_around(b.at, kBlast + 1.5f, near, 24, per);
        const bool off = b.step(up, met == 1, where, n, near, m, now, dt);
        if (b.beep(now)) {
            float at[3];
            units(b.at, at), port_sound_at(env, "bomb_beep", 0.75f, at, 6.0f);
        }
        if (!off) continue;
        // it goes off: the game's own blow for each enemy it reaches, by how near he is
        int hurt = 0;
        char told[160] = "";
        for (int k = 0; k < m; k++) {
            const float far = off_body(near[k], up, b.at), force = blast_at(far);
            if (near[k].civilian || force <= 0) continue;
            const long no = enemy_hurt::hurt(near[k].id, enemy_hurt::kBlast, b.worth * blast_punches(force));
            hurt += no != 0 ? 1 : 0;
            const std::size_t l = std::strlen(told);
            if (l < sizeof told - 32) std::snprintf(told + l, sizeof told - l, " %.1f m: blow %ld", static_cast<double>(far), no);
        }
        g.went_off++, g.blown += hurt;
        GliderFight::Burst& f = g.burst[i];
        units(b.at, f.at), f.t = now;
        people_hold::frighten(f.at, nullptr, "a bomb");  // (item 82)
        float me[3];
        const float from_me = player_position(me) ? quest::length(Vec3{me[0], me[1], me[2]} * (1 / per) - b.at) : 10.0f;
        const float loud = std::clamp(1.0f - (from_me - 4.0f) / 55.0f, 0.15f, 1.0f);
        port_sound_at(env, "bomb_blast", loud, f.at);
        for (int h = 0; h < 2; h++) clip(h, now, std::min(1.0f, 1.3f * loud * loud), 0.06f, 0.22f, kFeelCombat);
        LOGI("vr: 1.0.1 bomb: off %.2f s after the hand (%d hops, %s), %.1f m from him: %d of %d near it hit;%s", now - b.since, b.hops, b.is == Bomb::kFlies ? "on somebody" : "its fuse",
             static_cast<double>(from_me), hurt, m, told);
        b = Bomb{};
    }
    // ---- the glider's guns: a closed hand's trigger, held, where that hand points; both hands, both guns
    const bool rides = board.where == glider::kRiding && may;
    for (int h = 0; h < 2 && rides; h++) {
        const float pull = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        if (pull <= claims::kTrigPull || g.held[h] >= 0 || !fi.hand_valid[h] || !g_claims.mine(claims::kTrigGliderGun, h) || now - g.shot_at[h] < 1.0 / kBurst) continue;
        float aim[3], from_hand[3];
        if (!arm_world_way(hands, quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}), aim) || !arm_world(hands, fi.hand_aim[h].position, from_hand)) continue;
        g.shot_at[h] = now, g.shots++;
        // the hand's line finds the mark; the gun under that side of the board shoots at it
        float far_at[3], at[3];
        for (int i = 0; i < 3; i++) far_at[i] = from_hand[i] + aim[i] * 120.0f * per;
        const int wall = swing_drive_world_ray(from_hand, far_at, at);
        const Vec3 o = Vec3{from_hand[0], from_hand[1], from_hand[2]} * (1 / per), d{aim[0], aim[1], aim[2]};
        const float far = wall == 1 ? quest::length(Vec3{at[0], at[1], at[2]} * (1 / per) - o) : 120.0f;
        people_hold::Stands near[24];
        const int n = people_hold::standing(from_hand, aim, far + 1.0f, near, 24);
        pistol::Target t[24];
        for (int i = 0; i < n; i++) {
            t[i].id = near[i].id, t[i].civilian = near[i].civilian, t[i].foot = Vec3{near[i].feet[0], near[i].feet[1], near[i].feet[2]} * (1 / per);
            t[i].head = t[i].foot + up * (near[i].low ? 0.5f : 1.82f);
        }
        const pistol::Hit k = pistol::hit(o, d, t, n, g_settings.pistol_help ? pistol::kConeMost : 0.0f, far);
        GliderFight::Tracer& r = g.tracer[h];
        if (g_glider_placed) glider_at(bomb_model::kMuzzle[h].x, bomb_model::kMuzzle[h].y, bomb_model::kMuzzle[h].z, r.from);
        else std::copy(from_hand, from_hand + 3, r.from);
        const Vec3 end = k.target >= 0 ? k.point : o + d * far;
        if (now - g.scared_at > 0.7) g.scared_at = now, people_hold::frighten(from_hand, wall == 1 ? at : nullptr, "the glider's guns");  // (item 82; a burst is one scare)
        units(end, r.to), r.met = k.target >= 0 || wall == 1, r.person = k.target >= 0, r.t = now;
        if (k.target >= 0 && !t[k.target].civilian) enemy_hurt::hurt(t[k.target].id, enemy_hurt::kShot, 0.35f * pistol::worth(k.up)), g.shot_met++;
        clip(h, now, 0.45f, 0.012f, 0.030f, kFeelCombat), port_sound_at(env, "glider_gun", 0.55f, r.from);
    }
    // ---- its nose
    if (rides && quest::length(ride) >= kRamLeast) {
        float me[3];
        if (player_position(me)) {
            const Vec3 feet = Vec3{me[0], me[1], me[2]} * (1 / per);
            Body near[24];
            const int n = glider_around(feet, 4.0f, near, 24, per);
            for (int i = 0; i < n; i++) {
                const float worth = ram(feet, ride, up, near[i], dt);
                bool again = false;
                for (const GliderFight::Rammed& r : g.rammed) again = again || (r.id == near[i].id && now - r.t < 1.2);
                if (worth <= 0 || again) continue;
                const long no = enemy_hurt::hurt(near[i].id, enemy_hurt::kRammed, worth);
                g.rammed[g.rams++ % 8] = {near[i].id, now}, g.ram_n++;
                for (int h = 0; h < 2; h++) clip(h, now, 0.95f, 0.05f, 0.12f, kFeelCombat);
                float at[3];
                units(middle(near[i], up), at), port_sound_at(env, "body_thud", 1.0f, at, 5.0f);
                LOGI("vr: 1.0.1 glider: rammed at %.1f m/s: %.1f punches (blow %ld)", static_cast<double>(quest::length(ride)), static_cast<double>(worth), no);
            }
        }
    }
    if (now - g.log_at >= 10.0) {
        if (g.log_at > 0 && g.taken + g.thrown + g.tossed + g.toss_no + g.went_off + g.shots + g.ram_n + g.refused > 0) {
            LOGI("vr: 1.0.1 glider's arms, these 10 s: bombs taken %ld (grips that took none %ld), thrown %ld, by the trigger %ld (pulls for none %ld), let fall %ld, off %ld, enemies blown up %ld; guns %ld shots, %ld on enemies; rammed %ld; %ld times "
                 "the world could not be asked", g.taken, g.refused, g.thrown, g.tossed, g.toss_no, g.dropped, g.went_off, g.blown, g.shots, g.shot_met, g.ram_n, g.no_ray);
        }
        g.log_at = now;
        g.taken = g.thrown = g.dropped = g.went_off = g.blown = g.shots = g.shot_met = g.ram_n = g.no_ray = g.refused = g.tossed = g.toss_no = 0;
    }
}

// The bombs, the guns' streaks, a blast's light. `w`: the world's place in the room this frame.
void glider_fight_draw(const quest::FrameInfo& fi, const WorldFromRoom& w, bool play, double now) {
    using glider_arms::Bomb;
    GliderFight& g = g_gf;
    if (!play || !w.valid || (g_first_person && g_at_game_cam)) return;
    bool any = g_glider_here && g_glider_placed;
    for (int i = 0; i < GliderFight::kBombs; i++) any = any || g.bomb[i].is != Bomb::kNone || now - g.burst[i].t < 0.6;
    for (const GliderFight::Tracer& t : g.tracer) any = any || now - t.t < 0.2;
    if (!any) return;
    if (g.mesh[0] < 0) {
        PropMesh made[5] = {bomb_model::pumpkin(), pistol_model::flash(), pistol_model::line(), pistol_model::sparks(), bomb_model::jet()};
        for (int i = 0; i < 5; i++) g.mesh[i] = g_props.view.add(std::move(made[i]));
    }
    const float per = std::max(1.0f, g_settings.world_scale);
    for (int i = 0; i < GliderFight::kBombs; i++) {
        const Bomb& b = g.bomb[i];
        if (b.is != Bomb::kNone) {
            PropDraw d;
            d.mesh = g.mesh[0], d.group = 6 + i;
            Pose at;
            if (b.is == Bomb::kHeld) {
                if (b.hand < 0 || !fi.hand_valid[b.hand]) continue;
                const Pose& hand = g_first_person && g_frame_hands_valid && g_frame_hand[b.hand].valid ? g_frame_hand[b.hand].grip : fi.hand_grip[b.hand];
                at = hand;
                at.position = hand.position + quest::rotate(hand.orientation, Vec3{b.hand == 0 ? 0.045f : -0.045f, -0.01f, -0.035f});  // (in the palm)
            } else {
                const float p[3] = {b.at.x * per, b.at.y * per, b.at.z * per};
                at.position = room_of(w, p);
                at.orientation = Quat{std::sin(b.spin * 0.5f), 0, 0, std::cos(b.spin * 0.5f)};
                const double lit = now - b.lit;
                if (b.is == Bomb::kLit && std::fmod(lit * (3.0 + 9.0 * lit), 1.0) < 0.4) d.tint[0] = 2.2f, d.tint[1] = 1.6f;
            }
            prop_place(d, at);
            props_give(d);
        }
        const double t = now - g.burst[i].t;
        if (t < 0 || t > 0.6) continue;
        const Vec3 at = room_of(w, g.burst[i].at);
        for (int k = 0; k < 3; k++) {  // a white heart, a ball of fire, the sparks
            const float s = static_cast<float>(t) / (k == 0 ? 0.12f : k == 1 ? 0.35f : 0.6f);
            if (s >= 1) continue;
            PropDraw d;
            d.mesh = g.mesh[k == 0 ? 1 : 3], d.group = 10 + i, d.light = true, d.alpha = (1 - s) * (k == 1 ? 0.9f : 1.0f);
            const float turn = 1.3f * static_cast<float>(k + i);
            prop_place(d, Pose{at, Quat{0, std::sin(turn), 0, std::cos(turn)}}, k == 0 ? 14.0f + 20.0f * s : k == 1 ? 0.8f + 2.6f * std::sqrt(s) : 1.0f + 4.5f * std::sqrt(s));
            if (k != 0) d.tint[1] = 0.75f - 0.35f * s, d.tint[2] = 0.45f - 0.35f * s;
            props_give(d);
        }
    }
    if (g_glider_here && g_glider_placed) {  // the nine jets: short as it hovers, long as it pushes, never still
        const float push = std::clamp(swing_drive_state().glider.push, 0.0f, 1.0f);
        for (int i = 0; i < 9; i++) {
            const bomb_model::Jet& j = bomb_model::kJets[i];
            float a[3], b[3], c[3];
            glider_at(j.x, j.y, j.z, a), glider_at(j.x, j.y + 100, j.z, b), glider_at(j.x + 100, j.y, j.z, c);
            const Vec3 at = room_of(w, a);
            Vec3 z = at - room_of(w, b), x = room_of(w, c) - at;
            const float lz = quest::length(z), lx = quest::length(x);
            if (!(lz > 1e-3f) || !(lx > 1e-3f) || !std::isfinite(lz + lx)) break;
            z = z * (1 / lz), x = x * (1 / lx);
            const float shake = 0.86f + 0.14f * static_cast<float>(std::sin(now * (71 + 7 * i) + i) * std::sin(now * (43 - 3 * i)));
            PropDraw d;
            d.mesh = g.mesh[4], d.group = 16, d.light = true, d.alpha = 0.55f + 0.45f * push;
            prop_place(d, Pose{at, pistol_turn(x, glide::cross3(z, x), z)}, 1.0f);
            const float r = j.r * 0.01f * lx, l = (0.09f + 0.50f * push) * shake * lz;
            for (int k = 0; k < 6; k++) d.lin[k] *= r;
            for (int k = 6; k < 9; k++) d.lin[k] *= l;
            props_give(d);
        }
    }
    for (int h = 0; h < 2; h++) {
        const GliderFight::Tracer& r = g.tracer[h];
        const float t = static_cast<float>(now - r.t);
        if (t < 0 || t > 0.2f) continue;
        const Vec3 from = room_of(w, r.from), to = room_of(w, r.to);
        const float len = quest::length(to - from);
        if (!std::isfinite(len) || len < 0.5f) continue;
        const Vec3 z = (from - to) * (1 / len);
        Vec3 x = std::fabs(z.y) < 0.9f ? Vec3{z.z, 0, -z.x} : Vec3{0, -z.z, z.y};
        x = x * (1 / quest::length(x));
        const Quat along = pistol_turn(x, glide::cross3(z, x), z);
        const float head = std::min(len, t * 300.0f + 1.0f), tail = std::max(0.0f, t * 300.0f - 5.0f);
        if (tail < len) {
            PropDraw d;
            d.mesh = g.mesh[2], d.group = 14 + h, d.light = true, d.alpha = 0.9f;
            prop_place(d, Pose{from - z * tail, along}, 1.0f);
            for (int i = 0; i < 6; i++) d.lin[i] *= 2.4f;
            for (int i = 6; i < 9; i++) d.lin[i] *= std::max(0.05f, head - tail);
            props_give(d);
        }
        if (t < 0.05f) {
            PropDraw d;
            d.mesh = g.mesh[1], d.group = 14 + h, d.light = true, d.alpha = 1 - t / 0.05f;
            prop_place(d, Pose{from, along}, 2.2f);
            props_give(d);
        }
        if (r.met && t > len / 300.0f) {
            PropDraw d;
            d.mesh = g.mesh[3], d.group = 14 + h, d.light = true, d.alpha = r.person ? 0.45f : 0.9f;
            prop_place(d, Pose{to + z * 0.02f, along}, 0.12f + t);
            props_give(d);
        }
    }
}
