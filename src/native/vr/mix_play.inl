// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 89b): the powers a hand sends out, in the frame (powers_mix.h has the rules, claims.h kTrigPower whose the
// trigger is, enemy_hurt.h makes a hit one of the game's own). Inside tasm2vr.cpp after glider_fight.inl. mix_frame runs after
// powers_frame (his palms and lines of this frame are known there), mix_draw after powers_draw. With no such power nothing runs.
struct MixCost {  // (rule 88: what the powers' part of a frame costs, us)
    double all = 0, most = 0;
    long n = 0;
    template <class T>
    void add(const T& since) {
        const double us = std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count() * 1e6;
        all += us, most = std::max(most, us), n++;
    }
    double mean() const { return n > 0 ? all / static_cast<double>(n) : 0; }
};
struct MixGlue {
    MixCost cost;
    static constexpr int kFliers = 12, kBursts = 10;
    powers::Attack has[2] = {powers::kNoAttack, powers::kNoAttack};
    powers::HandAttack hand[2];
    powers::HandSends out[2];
    powers::Flier flier[kFliers];
    struct Beam { double t = -10; float to[3] = {}; bool met = false; powers::Attack is = powers::kNoAttack; int bites = 0; double from = -1, hit_at = -1; long hits = 0; int first = 0; } beam[2];
    bool pulled[2] = {true, true};
    int last_hurt = 0;
    long open = 0;            // pulls of a hand that has a power, but was open: a web
    struct Burst { Vec3 at; float round = 0.3f; double t = -10; powers::Attack is = powers::kNoAttack; } burst[kBursts];
    int next_burst = 0, mesh[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    powers::Weather weather;
    powers::Healing healing;
    bool heals = false;
    int voice[2] = {0, 0};
    double loop_at[2] = {-10, -10}, buzz_at[2] = {-10, -10}, scared_at = -10, log_at = -10;
    std::uint32_t player = 0;
    std::string told, whose;
    double scene_since = -1, ran_at = -1;
    Vec3 was[2][4];           // his palms of the last frames, in the world (m): the arm's own speed
    double was_t[2][4] = {};
    int was_n[2] = {0, 0};
    long sent[powers::kAttacks] = {}, struck[powers::kAttacks] = {}, walls = 0, hot = 0, frozen = 0, burnt = 0, no_ray = 0, spent = 0, drawn = 0;
    float healed = 0;
} g_mix;

// One thing drawn at `at` (the room, m), its +z along `z`, turned by `roll`, `size` times as large.
// Whose shield it is: Captain America has his own, with the star; everybody else the plain one of steel.
bool star_shield() {
    const chars::Character* who = chars::now();
    return who != nullptr && who->key == "captain-america";
}
bool mix_give(int mesh, const Vec3& at, const Vec3& z, float roll, float size, const float tint[3], float alpha, bool light, int group) {
    using powers::unit;
    const Vec3 u = unit(z, Vec3{0, 0, 1}), side = std::fabs(u.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    const Vec3 x0 = unit(glide::cross3(side, u), Vec3{1, 0, 0}), y0 = glide::cross3(u, x0);
    const float c = std::cos(roll) * size, s = std::sin(roll) * size;
    const Vec3 col[3] = {x0 * c + y0 * s, y0 * c - x0 * s, u * size};
    PropDraw d;
    for (int k = 0; k < 3; k++) d.lin[3 * k] = col[k].x, d.lin[3 * k + 1] = col[k].y, d.lin[3 * k + 2] = col[k].z, d.tint[k] = tint[k];
    d.mesh = mesh, d.off[0] = at.x, d.off[1] = at.y, d.off[2] = at.z, d.alpha = alpha, d.light = light, d.group = group;
    return std::isfinite(at.x + at.y + at.z + size) && props_give(d);
}
// One that goes from `from` along `way` as far as that is (its own +z, 1 m long), `across` times as thick.
bool mix_give_along(int mesh, const Vec3& from, const Vec3& way, float across, const float tint[3], float alpha, bool light, int group) {
    const float l = quest::length(way);
    if (!(l > 1e-3f) || !std::isfinite(l + from.x + from.y + from.z)) return false;
    const Vec3 u = way * (1 / l), sd = std::fabs(u.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, x = powers::unit(glide::cross3(sd, u), Vec3{1, 0, 0}) * across, y = glide::cross3(u, x);
    PropDraw d;
    const Vec3 col[3] = {x, y, way};
    for (int k = 0; k < 3; k++) d.lin[3 * k] = col[k].x, d.lin[3 * k + 1] = col[k].y, d.lin[3 * k + 2] = col[k].z, d.tint[k] = tint[k];
    d.mesh = mesh, d.off[0] = from.x, d.off[1] = from.y, d.off[2] = from.z, d.alpha = alpha, d.light = light, d.group = group;
    return props_give(d);
}

const float* mix_tint(powers::Attack a) {
    static constexpr float kTint[powers::kAttacks][3] = {{0.55f, 0.82f, 1.0f}, {1.0f, 0.86f, 0.55f}, {1.0f, 0.55f, 0.20f}, {0.62f, 0.75f, 1.0f}, {1, 1, 1},
                                                         {1.0f, 0.45f, 0.12f}, {0.62f, 0.88f, 1.0f}, {0.50f, 0.80f, 1.0f}, {1.0f, 0.60f, 0.18f}};
    return kTint[a < 0 ? 0 : a];
}
void mix_burst(const Vec3& at, float round, powers::Attack is, double now) {
    MixGlue::Burst& b = g_mix.burst[g_mix.next_burst];
    g_mix.next_burst = (g_mix.next_burst + 1) % MixGlue::kBursts;
    b.at = at, b.round = round, b.t = now, b.is = is;
}
// The palm of a hand that uses its power opens (wanted_curls): 0 a fist, 1 open.
float mix_opens(int h) {
    const powers::HandSends& o = g_mix.out[h];
    const powers::Attack a = g_mix.has[h];
    if (a == powers::kNoAttack || a == powers::kRockets) return 0;  // (the rockets leave his forearm: the fist stays)
    if (a == powers::kDisc) return o.in_hand ? 0.35f : 0.0f;         // (round the strap)
    return g_mix.hand[h].since >= 0 || o.streams || o.in_hand ? 1.0f : 0.0f;
}
void mix_hurt(powers::Attack a, int id, enemy_hurt::Move how, float punches) {
    if (enemy_hurt::hurt(id, how, punches) != 0) g_mix.struck[a]++, g_mix.last_hurt = id;
}
// Rule 88: a stream is over: how long, whom it met, why it ended.
void mix_stream_told(int h, const char* why, double now) {
    MixGlue::Beam& b = g_mix.beam[h];
    if (b.from < 0) return;
    char t[80] = "nobody met";
    if (b.hits > 0) std::snprintf(t, sizeof t, "%ld blows landed, the first on %d after %.1f s", b.hits, b.first, b.hit_at - b.from);
    TVR_LOG_LIMITED(150, kInfo, "vr: 1.0.1 mix: %s from the %s hand, %.1f s of it: %s; %s; heat %.2f", b.is < 0 ? "a stream" : powers::kAttack[b.is].word, h == 0 ? "left" : "right", now - b.from, t, why,
                    static_cast<double>(g_mix.hand[h].heat));
    b.from = -1;
}
// Everybody a burst reaches, by how near he is; nobody behind a wall.
int mix_blast(const powers::Flier& f, const Vec3& at, float per, const Vec3& up, double now) {
    using namespace powers;
    const float round = burst_round(f);
    Body near[24];
    const int n = glider_around(at, round + 1.0f, near, 24, per);
    int hurt = 0;
    for (int i = 0; i < n; i++) {
        const float far = glider_arms::off_body(near[i], up, at), worth = burst_punches(f, std::max(0.0f, far - 0.3f));
        if (near[i].civilian || worth <= 0) continue;
        const Vec3 mid = glider_arms::middle(near[i], up);
        float a[3] = {at.x * per, at.y * per, at.z * per}, c[3] = {mid.x * per, mid.y * per, mid.z * per}, hit[3];
        if (quest::length(mid - at) > 0.8f && swing_drive_world_ray(a, c, hit) == 1) continue;
        mix_hurt(f.is, near[i].id, f.is == kRockets || f.charge > 0.5f ? enemy_hurt::kBlast : enemy_hurt::kEnergy, worth), hurt++;
    }
    mix_burst(at, round, f.is, now);
    return hurt;
}
// The nearest enemy the disc may go on to: not one it met, nothing of the world between.
int mix_next(const powers::Flier& f, float per, const Vec3& up) {
    glider_arms::Body near[24];
    const int n = glider_around(f.at, 9.0f, near, 24, per);
    float least = 9.0f;
    int id = 0;
    for (int i = 0; i < n; i++) {
        bool had = near[i].civilian;
        for (int k = 0; k < f.met_n && k < powers::kDiscMost; k++) had = had || f.met[k] == near[i].id;
        const Vec3 mid = glider_arms::middle(near[i], up);
        const float far = quest::length(mid - f.at);
        if (had || far >= least) continue;
        float a[3] = {f.at.x * per, f.at.y * per, f.at.z * per}, c[3] = {mid.x * per, mid.y * per, mid.z * per}, hit[3];
        if (swing_drive_world_ray(a, c, hit) == 1 && quest::length(Vec3{hit[0], hit[1], hit[2]} * (1 / per) - mid) > 0.6f) continue;
        least = far, id = near[i].id;
    }
    return id;
}

void mix_fly(JNIEnv* env, float per, const Vec3& up, double now, float dt) {
    using namespace powers;
    MixGlue& g = g_mix;
    const auto units = [&](const Vec3& v, float out[3]) { out[0] = v.x * per, out[1] = v.y * per, out[2] = v.z * per; };
    const auto metres = [&](const float v[3]) { return Vec3{v[0], v[1], v[2]} * (1 / per); };
    for (Flier& f : g.flier) {
        if (!f.on()) continue;
        const AttackRow& r = kAttack[f.is];
        const bool disc = f.is == kDisc;
        Vec3 goal;
        bool known = false;
        if (disc && f.back) {
            if ((known = g_powers.palm_ok[f.hand])) goal = metres(g_powers.palm_w[f.hand]);
            else goal = metres(g_powers.space.player) + up * 1.2f, known = true;
            if (quest::length(goal - f.at) < 0.45f || now - f.born > kDiscGone) {
                clip(f.hand, now, 0.6f, 0.02f, 0.06f, kFeelTouch), powers_sound(env, "disc_back", 0.7f, powers_palm(f.hand));
                f = Flier{};
                continue;
            }
        } else if (people_hold::Trunk t; f.target != 0 && people_hold::trunk(f.target, t)) {
            goal = metres(t.hips) + (metres(t.neck) - metres(t.hips)) * 0.65f, known = true;
        }
        const Vec3 to = powers::next(f, known, goal, dt);
        const float step = quest::length(to - f.at);
        if (!std::isfinite(step) || step > 10) {
            g.spent++, f = Flier{};
            continue;
        }
        float a[3], c[3], hit[3];
        units(f.at, a), units(to, c);
        const int wall = disc && f.back ? 0 : swing_drive_world_ray(a, c, hit);  // (on its way home nothing holds it up)
        g.no_ray += wall < 0 ? 1 : 0;
        const float free = wall == 1 ? quest::length(metres(hit) - f.at) : step;
        Body near[24];
        const int n = glider_around(f.at, step + 2.5f, near, 24, per);
        float along = 0;
        const int m = disc && f.back ? -1 : touches(f, f.at, to, up, near, n, disc ? 0.18f : 0.06f, &along);
        const bool him = m >= 0 && along * step <= free + 0.05f;
        f.went += step;
        if (him) {
            const Vec3 at = f.at + (to - f.at) * along;
            float w[3];
            units(at, w);
            if (r.round > 0) {
                const int k = mix_blast(f, at, per, up, now);
                powers_sound(env, "power_burst", 1.0f, w);
                TVR_LOG_LIMITED(150, kInfo, "vr: 1.0.1 mix: %s on %d after %.1f m: %d struck within %.1f m (charge %.2f)", r.word, near[m].id, static_cast<double>(f.went), k, static_cast<double>(burst_round(f)), static_cast<double>(f.charge));
                f = Flier{};
                continue;
            }
            mix_hurt(f.is, near[m].id, f.is == kMagic ? enemy_hurt::kFrozen : f.is == kDisc ? enemy_hurt::kHeavier : enemy_hurt::kEnergy, r.punches);
            mix_burst(at, 0.45f, f.is, now);
            powers_sound(env, disc ? "disc_hit" : "power_hit", 0.9f, w), clip(f.hand, now, 0.35f, 0.02f, 0.05f, kFeelCombat);
            TVR_LOG_LIMITED(150, kInfo, "vr: 1.0.1 mix: %s on %d after %.1f m", r.word, near[m].id, static_cast<double>(f.went));
            if (!disc) {
                f = Flier{};
                continue;
            }
            f.met[f.met_n < kDiscMost ? f.met_n : kDiscMost - 1] = near[m].id, f.met_n++, f.at = at;
            f.target = f.met_n < kDiscMost ? mix_next(f, per, up) : 0;
            if (f.target == 0) f.back = true, f.v = f.v * -1.0f;
            continue;
        }
        if (wall == 1) {
            g.walls++;
            const Vec3 at = metres(hit);
            if (r.round > 0) mix_blast(f, f.at + (at - f.at) * 0.9f, per, up, now);
            else mix_burst(at, disc ? 0.25f : 0.35f, f.is, now);
            powers_sound(env, r.round > 0 ? "power_burst" : disc ? "disc_hit" : "power_wall", 0.8f, hit);
            TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 mix: %s at a wall after %.1f m", r.word, static_cast<double>(f.went - step + free));
            if (disc) f.back = true, f.v = f.v * -1.0f;
            else f = Flier{};
            continue;
        }
        f.at = to;
        if (disc ? !f.back && (f.went > 0.5f * r.reach || now - f.born > 1.4) : f.went > r.reach) {
            if (disc) {
                f.back = true;
            } else {
                TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 mix: %s met nobody and no wall in %.0f m", r.word, static_cast<double>(f.went));
                g.spent++, f = Flier{};
            }
        }
    }
}

// A stream's bite: whom it is on now. `to`: where it ends.
void mix_bite(powers::Attack a, int h, const Vec3& from, const Vec3& way, float per, const Vec3& up, bool bites, double now) {
    using namespace powers;
    MixGlue& g = g_mix;
    const AttackRow& r = kAttack[a];
    PowersGlue& p = g_powers;
    MixGlue::Beam& b = g.beam[h];
    b.t = now, b.is = a, b.met = false;
    float far_at[3], hit[3];
    for (int i = 0; i < 3; i++) far_at[i] = p.palm_w[h][i] + p.aim_w[h][i] * r.reach * per;
    const int wall = swing_drive_world_ray(p.palm_w[h], far_at, hit);
    g.no_ray += wall < 0 ? 1 : 0;
    std::copy(wall == 1 ? hit : far_at, (wall == 1 ? hit : far_at) + 3, b.to), b.met = wall == 1;
    if (a == kFire || a == kIce) {
        if (!bites) return;
        Body near[24];
        const int n = glider_around(from, r.reach, near, 24, per);
        int most = 4, best = -1;
        float least = 9;
        const auto off_line = [&](int i) {  // rad beside his line; 9: not in it
            const Vec3 to = glider_arms::middle(near[i], up) - from;
            const float far = quest::length(to), off = std::acos(std::clamp(glide::dot3(unit(to, way), way), -1.0f, 1.0f));
            return near[i].civilian || far > r.reach + 0.3f || off > (a == kFire ? kFireWide : kIceWide) + std::atan(0.35f / std::max(0.4f, far)) ? 9.0f : off;
        };
        for (int i = 0; i < n; i++) if (const float off = off_line(i); off < least) least = off, best = i;
        for (int i = 0; i < n && most > 0; i++) {
            if (off_line(i) > 8) continue;
            const Vec3 mid = glider_arms::middle(near[i], up);
            const float far = quest::length(mid - from);
            float c[3] = {mid.x * per, mid.y * per, mid.z * per}, w[3];
            if (swing_drive_world_ray(p.palm_w[h], c, w) == 1 && quest::length(Vec3{w[0], w[1], w[2]} * (1 / per) - mid) > 0.6f) continue;
            most--;
            if (a == kFire) {
                mix_hurt(a, near[i].id, b.bites % 3 == 0 ? enemy_hurt::kEnergy : enemy_hurt::kSeared, i == best ? kFireOnOne : r.punches), g.weather.light(near[i].id, now);
            } else if (g.weather.freeze(near[i].id, r.rest, now)) {
                mix_hurt(a, near[i].id, enemy_hurt::kFrozen, 0.8f), g.frozen++, mix_burst(mid, 0.9f, a, now);
                TVR_LOG_LIMITED(80, kInfo, "vr: 1.0.1 mix: %d is frozen, %.1f m off", near[i].id, static_cast<double>(far));
            } else {
                mix_hurt(a, near[i].id, enemy_hurt::kSeared, r.punches);
            }
        }
        b.bites++;
        return;
    }
    float at[3], far = 0;
    const int id = powers_aimed(p.palm_w[h], p.aim_w[h], (g_settings.pistol_help ? 0.35f + 3 * r.help : 0.30f), per, at, &far);
    if (id == 0 || far > r.reach) {
        if (a == kLightning && bites) powers_bolt(h, 0, p.palm_w[h], 0, b.to, now, true);
        return;
    }
    std::copy(at, at + 3, b.to), b.met = true;
    if (!bites) return;
    if (a == kBeam) {
        mix_hurt(a, id, b.bites % 3 == 0 ? enemy_hurt::kEnergy : enemy_hurt::kSeared, r.punches);
    } else {  // the lightning goes on to those beside him
        mix_hurt(a, id, b.bites % 2 == 0 ? enemy_hurt::kShock : enemy_hurt::kSeared, r.punches);
        powers_bolt(h, 0, p.palm_w[h], id, at, now, true);
        people_hold::Stands who[12];
        const int n = people_hold::around(at, kArcHop, who, 12);
        int hops = 1;
        float worth = r.punches;
        for (int i = 0; i < n && hops < kArcMost; i++) {
            if (who[i].civilian || who[i].id == id) continue;
            float c[3] = {who[i].feet[0], who[i].feet[1], who[i].feet[2]}, w[3];
            c[g_up_axis] += g_up_sign * 1.2f * per;
            if (swing_drive_world_ray(at, c, w) == 1) continue;
            hops++, worth *= kArcLess;
            mix_hurt(a, who[i].id, enemy_hurt::kSeared, worth), powers_bolt(-1, id, at, who[i].id, c, now, true);
        }
    }
    b.bites++;
}

// Nothing of it goes on: a scene, a load, somebody else, the option Off.
void mix_clear(const char* why, double now) {
    MixGlue& g = g_mix;
    int n = 0;
    for (powers::Flier& f : g.flier) n += f.on() ? 1 : 0, f = powers::Flier{};
    for (int h = 0; h < 2; h++) mix_stream_told(h, why, now), n += g.out[h].streams || g.out[h].in_hand ? 1 : 0, g.hand[h] = powers::HandAttack{}, g.out[h] = powers::HandSends{}, g.beam[h] = MixGlue::Beam{}, g.was_n[h] = 0;
    for (MixGlue::Burst& b : g.burst) b = MixGlue::Burst{};
    g.weather.forget();
    if (n > 0) TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 mix: %d of it gone: %s", n, why);
}

void mix_frame(JNIEnv* env, const MotionInput& in, const quest::FrameInfo& fi, double now, float dt) {
    using namespace powers;
    const auto t0 = std::chrono::steady_clock::now();
    MixGlue& g = g_mix;
    PowersGlue& p = g_powers;
    const chars::Character* who = chars::now();
    const int choice[2] = {g_settings.power_left, g_settings.power_right};
    const bool on = g_settings.powers && who != nullptr;
    if (on) hands_have(who->powers, choice, g_settings.left_handed, g.has);
    else g.has[0] = g.has[1] = kNoAttack;
    for (int h = 0; h < 2; h++) g_mix_has[h] = g.has[h] != kNoAttack;
    if (std::string t = std::string(g.has[0] < 0 ? "none" : kAttack[g.has[0]].word) + " left, " + (g.has[1] < 0 ? "none" : kAttack[g.has[1]].word) + " right"; t != g.told) {
        g.told = t;
        LOGI("vr: 1.0.1 mix: %s: the hands send out: %s (a closed hand's trigger)", who != nullptr ? who->name.c_str() : "nobody known", t.c_str());
    }
    const bool may = on && p.may;
    if (const std::uint32_t player = player_object(); player != g.player) mix_clear("a load", now), g.player = player;
    if (std::string whose = on ? who->name : ""; whose != g.whose) mix_clear(on ? "he is somebody else" : "powers Off", now), g.whose = std::move(whose);
    if (in.play || in.menus || g_opts_shown) g.scene_since = -1;
    else if (g.scene_since < 0) g.scene_since = now;
    else if (now - g.scene_since > 0.25) mix_clear("a scene", now);
    if (in.scene_changed) {  // (the VR menu was open, the headset off: no frame came here; what his hands held is over, nothing flies by that)
        for (int h = 0; h < 2; h++) mix_stream_told(h, "a menu", g.ran_at), g.hand[h].drop(), g.pulled[h] = true;
    }
    g.ran_at = now;
    const float per = std::max(1.0f, g_settings.world_scale);
    const Vec3 up = glider_up();
    // ---- he heals
    float health = 0;
    std::uint32_t owner = 0;
    g.heals = false;
    if (may && who->can("healing") && player_health(health, owner)) {
        if (const float share = g.healing.step(health, now, dt); share > 0) people_hold::heal(share), g.heals = true, g.healed += share;
    }
    for (int h = 0; h < 2; h++) {
        const Attack a = g.has[h];
        bool away = false;
        for (const Flier& f : g.flier) away = away || (f.is == kDisc && f.hand == h);
        const bool seen = may && p.palm_ok[h] && fi.hand_valid[h];
        if (seen) {
            const int k = g.was_n[h]++ % 4;
            g.was[h][k] = Vec3{p.palm_w[h][0], p.palm_w[h][1], p.palm_w[h][2]} * (1 / per) - Vec3{p.space.player[0], p.space.player[1], p.space.player[2]} * (1 / per), g.was_t[h][k] = now;
        } else {
            g.was_n[h] = 0;
        }
        const bool fist = g_motion.fist(h), his = g_claims.mine(claims::kTrigPower, h), can = seen && a != kNoAttack && !g_hand_full[h] && fist && his;
        const HandSends s = g.out[h] = g.hand[h].step(a, can, p.down[h], away, g_no_rest, now, dt);
        const bool pull = p.down[h] && !g.pulled[h];
        g.pulled[h] = p.down[h];
        if (!s.streams && g.beam[h].from >= 0) {
            mix_stream_told(h, !seen ? "a menu, the phone or a scene" : !p.down[h] ? "let go" : g.hand[h].hot ? "too hot" : g_hand_full[h] ? "that hand holds something" : !fist ? "the hand opened" : "the trigger is another move's", now);
        }
        if (a == kNoAttack || !seen) continue;
        if (pull && !s.begins) {  // (rule 88: why the pull sent nothing)
            char no[90];
            if (g_hand_full[h]) std::snprintf(no, sizeof no, "that hand holds something");
            else if (!fist) no[0] = 0, g.open++;  // (an open hand: its web)
            else if (!his) std::snprintf(no, sizeof no, "the trigger is another move's now");
            else if (s.too_hot) std::snprintf(no, sizeof no, "the hand is hot yet: %.2f (%.2f at most)", static_cast<double>(g.hand[h].heat), static_cast<double>(kCoolEnough));
            else if (away) std::snprintf(no, sizeof no, "the disc is not back yet");
            else std::snprintf(no, sizeof no, "it was down already");
            powers_near_miss(now, kAttack[a].word, no);
        }
        if (s.too_hot) g.hot++, clip(h, now, 0.25f, 0.0f, 0.03f, kFeelTouch), powers_sound(env, "pistol_click", 0.35f, powers_palm(h));
        if (s.cool) clip(h, now, 0.16f, 0.012f, 0.02f, kFeelTouch);
        const AttackRow& r = kAttack[a];
        const Vec3 from = Vec3{p.palm_w[h][0], p.palm_w[h][1], p.palm_w[h][2]} * (1 / per), way{p.aim_w[h][0], p.aim_w[h][1], p.aim_w[h][2]};
        if (s.begins) g_menu.hint("hint_mix_101", "A closed hand's trigger uses that hand's power, where the hand points. An open hand still shoots webs.", now);
        if (s.begins && g_webless && !bombs_by_trigger()) g_menu.hint("hint_mix_103", "A hand's trigger uses that hand's power, where the hand points, the hand open or closed.", now);  // (item 103)
        if ((s.shoots || s.bites) && now - g.scared_at > 0.7) g.scared_at = now, people_hold::frighten(p.palm_w[h], nullptr, "a power");  // (item 82)
        if (s.shoots) {
            Vec3 arm;
            const int k = g.was_n[h];
            if (k >= 4) if (const double t = g.was_t[h][(k - 1) % 4] - g.was_t[h][k % 4]; t > 1e-3 && t < 0.2) arm = (g.was[h][(k - 1) % 4] - g.was[h][k % 4]) * static_cast<float>(1.0 / t);
            const Vec3 aim = a == kDisc && quest::length(arm) >= kDiscArm ? unit(arm, way) : way;
            const float line[3] = {aim.x, aim.y, aim.z};
            float at[3], far = 0;
            const int him = g_settings.pistol_help ? powers_aimed(p.palm_w[h], line, 0.35f + 8 * r.help, per, at, &far) : 0;
            Vec3 side = glide::cross3(way, up);
            side = unit(side, Vec3{1, 0, 0});
            for (int i = 0; i < (a == kRockets ? 2 : 1); i++) {
                const Vec3 start = from + way * 0.10f + side * (a == kRockets ? (i == 0 ? -0.05f : 0.05f) : 0.0f);
                for (Flier& f : g.flier) {
                    if (f.on()) continue;
                    f = launched(a, h, s.charge, start, a == kRockets ? unit(way + side * (i == 0 ? -0.10f : 0.10f), way) : way, arm, him, now);
                    break;
                }
            }
            g.sent[a]++;
            clip(h, now, std::min(1.0f, r.buzz + 0.5f * s.charge), 0.035f, 0.09f, kFeelCombat);
            powers_sound(env, a == kRockets ? "rocket" : a == kDisc ? "disc_throw" : a == kMagic ? "magic" : a == kKi ? "ki_go" : "repulsor", 0.9f, p.palm_w[h]);
            TVR_LOG_LIMITED(150, kInfo, "vr: 1.0.1 mix: %s from the %s hand (charge %.2f, the arm %.1f m/s), sent at %d, %.1f m off", r.word, h == 0 ? "left" : "right", static_cast<double>(s.charge),
                            static_cast<double>(quest::length(arm)), him, static_cast<double>(far));
        }
        if (s.streams) {
            MixGlue::Beam& b = g.beam[h];
            if (s.begins) g.sent[a]++, b.bites = 0, b.hits = 0, b.first = 0, b.from = now;
            const long had = g.struck[a];
            mix_bite(a, h, from, way, per, up, s.bites, now);
            if (g.struck[a] > had && b.hits == 0) b.first = g.last_hurt, b.hit_at = now;
            b.hits += g.struck[a] - had;
            if (now - g.loop_at[h] > 0.38) {  // (a piece of 0.52 s, in two voices for each hand: SfxSynth.java)
                static const char* const kPiece[4][4] = {{"beam", "beam#1", "beam#2", "beam#3"}, {"arc", "arc#1", "arc#2", "arc#3"}, {"flame", "flame#1", "flame#2", "flame#3"}, {"frost", "frost#1", "frost#2", "frost#3"}};
                g.loop_at[h] = now, g.voice[h] ^= 1;
                powers_sound(env, kPiece[a == kBeam ? 0 : a == kLightning ? 1 : a == kFire ? 2 : 3][2 * h + g.voice[h]], 0.7f, p.palm_w[h]);
            }
            if (now - g.buzz_at[h] > 0.05) g.buzz_at[h] = now, clip(h, now, r.buzz * (0.8f + 0.5f * g.hand[h].heat), 0.0f, 0.05f, kFeelCombat);
        }
        if (s.in_hand && a == kKi) {
            if (s.begins) powers_sound(env, "ki_grow", 0.7f, p.palm_w[h]);
            if (now - g.buzz_at[h] > 0.07) g.buzz_at[h] = now, clip(h, now, 0.10f + 0.35f * s.charge, 0.0f, 0.05f, kFeelCombat);
        }
    }
    if (may) mix_fly(env, per, up, now, dt);
    for (Weather::One& o : g.weather.one) if (may && g.weather.burns(o, now)) mix_hurt(kFire, o.id, enemy_hurt::kSeared, kBurnPunches), g.burnt++;
    g.cost.add(t0);
    if (now - g.log_at >= 10.0) {
        long sent = 0;
        char t[300] = "";
        for (int a = 0; a < kAttacks; a++) {
            sent += g.sent[a] + g.struck[a];
            const std::size_t l = std::strlen(t);
            if (g.sent[a] + g.struck[a] > 0 && l < sizeof t - 40) std::snprintf(t + l, sizeof t - l, " %s %ld (%ld hits)", kAttack[a].word, g.sent[a], g.struck[a]);
            g.sent[a] = g.struck[a] = 0;
        }
        if (g.log_at > 0 && (sent > 0 || g.healed > 0 || g.hot > 0)) {
            LOGI("vr: 1.0.1 mix, these 10 s:%s; at walls %ld, spent %ld, frozen %ld, burnt on %ld times, too hot %ld, pulls of an open hand (webs) %ld, no world to ask %ld; healed %.0f%% of his life; drawn in %ld frames; heat %.2f %.2f; %.0f us of a frame, %.0f at most", t, g.walls,
                 g.spent, g.frozen, g.burnt, g.hot, g.open, g.no_ray, static_cast<double>(g.healed) * 100.0, g.drawn, static_cast<double>(g.hand[0].heat), static_cast<double>(g.hand[1].heat), g.cost.mean(), g.cost.most);
        }
        g.walls = g.spent = g.frozen = g.burnt = g.hot = g.open = g.no_ray = g.drawn = 0, g.healed = 0, g.cost = MixCost{}, g.log_at = now;
    }
}

bool mix_shown(double now) {  // something of it is to be drawn: the depth of the scene is wanted
    for (int h = 0; h < 2; h++) if (g_mix.has[h] != powers::kNoAttack && (g_mix.hand[h].since >= 0 || now - g_mix.beam[h].t < 0.1)) return true;
    for (const powers::Flier& f : g_mix.flier) if (f.on()) return true;
    for (const MixGlue::Burst& b : g_mix.burst) if (now - b.t < 0.6) return true;
    return false;
}

void mix_draw(const WorldFromRoom& w, bool play, double now) {
    using namespace powers;
    MixGlue& g = g_mix;
    if (!play || !w.valid || !g_settings.powers || !mix_shown(now)) return;
    if (g.mesh[0] < 0) {
        PropMesh made[8] = {mix_model::orb(), mix_model::puff(0), mix_model::puff(1), mix_model::beam(), mix_model::signs(), mix_model::disc(), mix_model::rocket(), mix_model::disc(true)};
        for (int i = 0; i < 8; i++) g.mesh[i] = g_props.view.add(std::move(made[i]));
    }
    enum { kOrb, kPuffA, kPuffB, kCore, kSigns, kPlainShield, kShell, kStarShield };
    const int kShield = star_shield() ? kStarShield : kPlainShield;
    const float per = std::max(1.0f, g_settings.world_scale);
    const auto room = [&](const Vec3& v) { const float at[3] = {v.x * per, v.y * per, v.z * per}; return room_of(w, at); };
    bool any = false;
    const auto give = [&](int mesh, const Vec3& at, const Vec3& z, float roll, float size, const float tint[3], float alpha, bool light, int group) {
        any = mix_give(g.mesh[mesh], at, z, roll, size, tint, alpha, light, group) || any;
    };
    const float plain[3] = {1, 1, 1}, spin = static_cast<float>(std::fmod(now, 1000.0));
    for (int h = 0; h < 2; h++) {  // at the hand
        const Attack a = g.has[h];
        if (a == kNoAttack || !g_frame_hand[h].valid) continue;
        const HandSends& s = g.out[h];
        Vec3 palm = g_frame_hand[h].grip.position;
        if (!g_first_person) {
            if (!g_powers.palm_ok[h]) continue;
            palm = room_of(w, g_powers.palm_w[h]);
        }
        const float ahead[3] = {g_powers.palm_w[h][0] + g_powers.aim_w[h][0] * per, g_powers.palm_w[h][1] + g_powers.aim_w[h][1] * per, g_powers.palm_w[h][2] + g_powers.aim_w[h][2] * per};
        const Vec3 way = unit(room_of(w, ahead) - room_of(w, g_powers.palm_w[h]), Vec3{0, 0, -1}), out = palm + way * 0.09f;
        const float* const tint = mix_tint(a);
        const bool on = g.hand[h].since >= 0;
        if (a == kDisc && s.in_hand) {  // held flat by its rim, as it flies: he sees over it
            const Vec3 up = unit(Vec3{0, 1, 0} - way * way.y, Vec3{0, 0, 1});
            give(kShield, palm + way * 0.27f, up, 0, 1, plain, 1, false, 70 + h);
        }
        if (a == kKi && s.in_hand) give(kOrb, palm + way * (0.10f + 0.07f * s.charge), way, 3 * spin, 0.06f + 0.16f * s.charge, tint, 0.9f, true, 70 + h);
        if (a == kMagic && on) give(kSigns, palm + way * 0.14f, way, 1.6f * spin, 0.42f, tint, 0.85f, true, 70 + h), give(kSigns, palm + way * 0.16f, way, -2.3f * spin, 0.24f, tint, 0.7f, true, 70 + h);
        if ((a == kRepulsor || a == kBeam) && on) give(kOrb, out, way, 5 * spin, 0.09f, tint, 0.9f, true, 70 + h);
        if (!s.streams || now - g.beam[h].t > 0.05) continue;
        const Vec3 end = room_of(w, g.beam[h].to);
        const float len = quest::length(end - out);
        if (a == kBeam && len > 0.1f && len < 200) {
            any = mix_give_along(g.mesh[kCore], out, end - out, 0.055f + 0.008f * std::sin(61 * spin), tint, 0.95f, true, 72 + h) || any;
            if (g.beam[h].met) give(kOrb, end, end - out, 9 * spin, 0.22f + 0.05f * std::sin(47 * spin), tint, 0.8f, true, 74 + h);
        }
        if (a == kFire || a == kIce) {  // puffs on their way, each again and again, drawn out along it: one tongue, no single balls
            const float reach = std::min(kAttack[a].reach, std::max(0.4f, len));
            constexpr int kPuffs = 9;
            for (int i = 0; i < kPuffs; i++) {
                const float t = std::fmod(spin * (a == kFire ? 2.1f : 2.6f) + static_cast<float>(i) / kPuffs, 1.0f), wide = (a == kFire ? kFireWide : kIceWide) * 0.30f;
                const float r1 = powers_model::dice(1500 + i) - 0.5f, r2 = powers_model::dice(1520 + i) - 0.5f;
                const Vec3 sd = unit(glide::cross3(std::fabs(way.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, way), Vec3{1, 0, 0}), uu = glide::cross3(way, sd);
                const Vec3 at = out + (way + sd * (2 * r1 * wide) + uu * (2 * r2 * wide + (a == kFire ? 0.12f * t : -0.05f * t))) * (reach * t * std::sqrt(t));  // (close together at the hand)
                const float hot[3] = {tint[0], tint[1] * (1.7f - 0.9f * t), tint[2] * (2.6f - 1.9f * t)};
                give(i & 1 ? kPuffA : kPuffB, at, way, 6 * r1 + 2 * spin, 0.10f + 0.26f * reach * t * (a == kFire ? 1.0f : 0.8f), a == kFire ? hot : tint, 0.80f * (1 - t * t) * std::min(1.0f, 8 * t), true, 74 + h);
            }
        }
    }
    int i = 0;
    for (const Flier& f : g.flier) {  // on their way
        i++;
        if (!f.on()) continue;
        const Vec3 at = room(f.at), way = unit(room(f.at + f.v * 0.01f) - at, Vec3{0, 0, -1}), back = way * -1.0f;
        const float* const tint = mix_tint(f.is);
        const int group = 80 + i;
        if (f.is == kDisc) give(kShield, at, Vec3{0.12f, 1, 0.08f}, 21 * spin, 1, plain, 1, false, group);  // (flat, spinning)
        if (f.is == kRockets) give(kShell, at, way, 0, 1, plain, 1, false, group), give(kPuffA, at + back * 0.18f, way, 9 * spin, 0.16f + 0.03f * std::sin(70 * spin), tint, 0.9f, true, group + 20);
        if (f.is == kRepulsor) give(kOrb, at, way, 6 * spin, 0.15f, tint, 0.95f, true, group), give(kOrb, at + back * 0.16f, way, 6 * spin, 0.09f, tint, 0.55f, true, group);
        if (f.is == kKi) give(kOrb, at, way, 4 * spin, 0.14f + 0.36f * f.charge, tint, 0.95f, true, group), give(kPuffB, at + back * (0.12f + 0.2f * f.charge), way, 7 * spin, 0.12f + 0.30f * f.charge, tint, 0.45f, true, group);
        if (f.is == kMagic) give(kSigns, at, way, 9 * spin, 0.50f, tint, 0.95f, true, group), give(kSigns, at + back * 0.10f, way, -7 * spin, 0.34f, tint, 0.6f, true, group);
    }
    for (int k = 0; k < MixGlue::kBursts; k++) {
        const MixGlue::Burst& b = g.burst[k];
        const float age = static_cast<float>(now - b.t);
        if (b.is == kNoAttack || age < 0 || age > 0.45f) continue;
        const float t = age / 0.45f, grown = 1 - (1 - t) * (1 - t), size = 2 * b.round * (0.25f + 0.75f * grown);
        const Vec3 at = room(b.at);
        give(kPuffA, at, Vec3{0, 1, 0}, static_cast<float>(k), size, mix_tint(b.is), 0.80f * (1 - t), true, 100 + k);
        give(kPuffB, at, Vec3{1, 0, 0.4f}, 2.0f * static_cast<float>(k), size, mix_tint(b.is), 0.80f * (1 - t), true, 100 + k);
        if (t < 0.4f) give(kOrb, at, Vec3{0, 1, 0}, 0, 0.6f * size, mix_tint(b.is), 0.9f * (1 - t / 0.4f), true, 100 + k);
    }
    g.drawn += any ? 1 : 0;
}
