// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 101) of climb.cpp (inside its unnamed namespace): the Flash's running in the game (speed.h has the rules).
// On the street the game's own step runs him (ground_step_hook), here is his pace, what stands before him and how he goes over it or up
// it; on the wall it is the wall run (WallRun with `super`), here is when he leaves it: the stick let go, the top, a thing that stops him.
speed::Pace g_pace;
struct FlashRun {
    double feet_until = -10;            // a run up a wall begins on his feet: until the game has him off them
    double hop_until = -10, hop_rest = -10;
    Vec3 hop_v;
    bool hop_given = false;
    Vec3 last_at;
    double stuck_since = -1;
    float shoulder = 1;
    float round = 0;                    // round a post, to that side, until then
    double round_until = -10;
    long rounds = 0;
    int rest = 0;
    speed::Round round_it;              // something over him on the wall: round it
    long ledges = 0;
    double wall_rest = -10;             // stopped on a wall: he does not begin on it again until then
    long hops = 0, ups = 0, tops = 0, loose = 0, stuck = 0, looks = 0, blind = 0, thin = 0;
    float hop_high = 0, top_speed = 0;
} g_flash;

// What stands before him: a ray at his shin and one at his chest; how high it is over the street BEFORE it (a stair's next step is a step, however
// far off it is seen); too high to hop it: whether it is wide enough to run up (a lamp post is not).
speed::Ahead flash_look(const Vec3& at, const Vec3& way, float v) {
    speed::Ahead o;
    const float reach = v * speed::kLookS + 1.0f;
    Vec3 low, high, p;
    const Vec3 shin = at + g_up * 0.50f, chest = at + g_up * 1.20f;
    const int a = ray(shin, shin + way * reach, &low), b = ray(chest, chest + way * reach, &high);
    g_flash.looks++;
    if (a < 0 || b < 0) return g_flash.blind++, o;
    const Vec3 side = climb_detail::cross(g_up, way) * 0.30f;  // (to his left)
    if (a != 1 && b != 1) {  // nothing before his middle: something his shoulder would meet (left and right in turn)
        g_flash.shoulder = g_flash.shoulder > 0 ? -g_flash.shoulder : g_flash.shoulder < -0.8f ? 0.45f : 1.1f;
        const Vec3 s = at + g_up * 0.7f + side * g_flash.shoulder;
        if (ray(s, s + way * (0.5f * reach), &p) == 1) o.far = std::max(0.0f, dot(p - s, way)), o.thin = g_flash.shoulder > 0 ? -1.0f : 1.0f, g_flash.thin++;
        return o;
    }
    const float da = a == 1 ? dot(low - shin, way) : 1e9f, db = b == 1 ? dot(high - chest, way) : 1e9f;
    const float far = o.far = std::max(0.0f, std::min(da, db));
    const Vec3 over = at + g_up * speed::kOver;
    if (ray(over, over + way * (far + 0.5f)) == 1) {
        o.high = 99;
    } else {
        const Vec3 near = at + way * (far - 0.08f);
        const float street = ray(near + g_up * 0.49f, near - g_up * 0.4f, &p) == 1 ? std::max(0.0f, dot(p - at, g_up)) : 0.0f;
        for (const float in : {0.04f, 0.30f, 1.1f, 2.0f}) {  // (its edge: a railing has nothing behind it; a car's roof is behind its bonnet)
            const Vec3 from = at + way * (far + in);
            if (ray(from + g_up * speed::kOver, from - g_up * 0.4f, &p) == 1) o.high = std::max(o.high, dot(p - at, g_up));
            if (in == 0.30f && !(o.high - street > speed::kStep)) return o;  // (a stair's next step, a slope)
        }
        return o.met = true, o;
    }
    const Vec3 h = b == 1 ? chest : shin;
    Vec3 l, r;
    if (ray(h - side, h - side + way * (reach + 1), &l) != 1 || ray(h + side, h + side + way * (reach + 1), &r) != 1 || std::fabs(dot(l - r, way)) > 1.6f) {
        g_flash.thin++;
        o.thin = ray(h - side * 1.6f, h - side * 1.6f + way * (far + 1.0f)) == 1 ? 1.0f : -1.0f;
        return o;
    }
    Vec3 n = unit(climb_detail::cross(r - l, g_up));
    if (dot(n, way) > 0) n = n * -1.0f;
    if (quest::length(n) < 0.5f) return o;
    o.n = n, o.met = true;
    return o;
}

// Off his feet by the port: his speed `v`, falling at `weight`; the game told he is far from the ground (hold_in_air's words, his weight
// given back as he is in the air: the game's own states do it).
void flash_lift(const Mover& m, const Vec3& v, float weight) {
    m.set_air(v, g_up, g_sc, weight);
    m.off_feet();
    g_hang = true;
}

// After the game's own ground step ran him: his pace, and what is before him. `is` m/s as that step left it.
void flash_ground(const Mover& m, const SprintSay& say, float is, double now, float dt) {
    FlashRun& f = g_flash;
    const std::uint32_t player = rd(kPlayer + kBias);
    const float* pos = guest_ptr<const float>(player + 0x20);
    const Vec3 way = unit(flat(Vec3{m.way[0], m.way[1], m.way[2]}, g_up));
    if (now < f.feet_until || now < f.hop_until) {  // (on his way up: this step's word was the game's: ours again)
        const Vec3 v = now < f.feet_until ? g_run.v - g_run.n * speed::kDrawn : f.hop_v;
        flash_lift(m, v, now < f.feet_until ? 0.0f : speed::kFall);
        return;
    }
    const float v = g_super_v = g_pace.step(is, say.fast, now, dt);
    f.top_speed = std::max(f.top_speed, v);
    m.way[3] = v * g_sc, g_sprint_fast++;
    if (!(m.way[4] >= m.way[3])) m.way[4] = m.way[3];
    own_clip_say(speed::clip_speed(v));
    if (f.round != 0 && now < f.round_until) {  // round a post: the game's step turns him back to the stick after it
        const Vec3 to = unit(way + climb_detail::cross(g_up, way) * (f.round * 0.30f));
        m.way[0] = to.x, m.way[1] = to.y, m.way[2] = to.z;
    } else {
        f.round = 0;
    }
    if (pos == nullptr || quest::length(way) < 0.5f || v < 8.0f || say.fast < speed::Stick::kSlowest || now < f.hop_rest) return;
    const Vec3 at = vec_at(pos) * (1.0f / g_sc);
    speed::Ahead a = flash_look(at, way, v);
    if (a.thin != 0 && a.far < 0.16f * v + 1.0f && f.round == 0) f.round = a.thin, f.round_until = now + (a.far + 0.6f) / v, f.rounds++;
    if (Vec3 n; !a.met && a.thin == 0 && f.round == 0 && m.wall(n) && -dot(way, n) > 0.6f && std::fabs(dot(n, g_up)) < 0.5f) a = {true, 0.3f, 1.4f, n};  // (something the rays do not see holds him: over it)
    const speed::What w = speed::what(a, v);
    if (w == speed::kHop) {
        f.hop_v = way * v + g_up * speed::hop_speed(a.high), f.hop_until = now + 0.30, f.hop_rest = now + 0.55, f.hop_given = false;
        f.hops++, f.hop_high = std::max(f.hop_high, a.high);
        flash_lift(m, f.hop_v, speed::kFall);
    } else if (w == speed::kUp) {
        Vec3 up_v;
        if (!g_flash_wall || !speed::onto(way * v, a.n, g_up, up_v)) return;
        g_run.begin_at(up_v, a.n), g_run.super = say.fast;
        g_run_on_wall = false, g_run_from = g_run_touch_at = now, g_canned_since = -1, g_wall_result = 1;
        f.feet_until = now + 0.35, f.stuck_since = -1, f.ups++;
        flash_lift(m, g_run.v - g_run.n * speed::kDrawn, 0);
        std::lock_guard<std::mutex> hold(g_lock);
        g_state.runs++, g_state.run_start_speed = v, g_stats.runs++;
    }
}

// Once a step in climb_drive_step, before the wall run: a hop that is in the air now flies on by itself; round a ledge he comes back to the wall.
void flash_hop(const Mover& m, const Vec3& at, bool air, bool ground, double now, float dt) {
    FlashRun& f = g_flash;
    if (f.round_it.on && !g_leave.on) {
        Vec3 v;
        if (!air || g_run.on || g_holds > 0) {
            f.round_it.on = false;
        } else if (f.round_it.step(at, g_up, now, v)) {
            hold_in_air(m, v);
        } else {  // (over it: to the wall again, which takes him as any he meets)
            v = f.round_it.n * -speed::kBack + f.round_it.along + g_up * std::max(6.0f, 0.6f * f.round_it.rise);
            if (f.round_it.late) v = f.round_it.n * 3.0f + f.round_it.along, f.stuck++;
            const float s[3] = {v.x, v.y, v.z};
            let_fall(m, v);
            swing_drive_launch(s);
            g_no_wall_until = now;
        }
    }
    if (now >= f.hop_until || f.hop_given) return;
    if (ground) {
        g_hang = true;
        f.hop_v = f.hop_v - g_up * (speed::kFall * dt);
        return;
    }
    if (!air) return;
    const float v[3] = {f.hop_v.x, f.hop_v.y, f.hop_v.z};
    m.set_air(f.hop_v, g_up, g_sc, speed::kFall);
    swing_drive_launch(v);
    f.hop_given = true;
}

// He comes against something in the air: too low to run up it, he goes over it with the speed he has. False: a wall.
bool flash_over_low(const Mover& m, const Vec3& at, const Vec3& n, const Vec3& came, double now) {
    FlashRun& f = g_flash;
    const Vec3 in = unit(flat(n, g_up)) * -1.0f, high = at + g_up * 2.0f;
    if (ray(high, high + in * 1.2f) != 0) return false;
    Vec3 p;
    const Vec3 from = high + in * 0.7f;
    const float top = ray(from, from - g_up * 2.2f, &p) == 1 ? std::max(0.0f, dot(p - at, g_up)) : 0.6f;
    const Vec3 v = flat(came, g_up) + g_up * std::max(dot(came, g_up), speed::hop_speed(top)), away = v + n * 0.2f;
    const float s[3] = {away.x, away.y, away.z};
    m.set_air(v, g_up, g_sc, speed::kFall);
    swing_drive_launch(s);
    f.hop_v = v, f.hop_until = now + 0.10, f.hop_rest = now + 0.35, f.hop_given = true;
    f.hops++, f.hop_high = std::max(f.hop_high, top);
    return true;
}

// Something over him on the wall he runs up: how he gets round it. False: nothing there, or too deep to get round.
bool flash_round(const Vec3& at, float rise, double now, Vec3& out) {
    FlashRun& f = g_flash;
    const Vec3 n = g_run.n;
    float under = 1e9f;
    for (const float off : {-0.05f, 0.25f}) {
        Vec3 p;
        const Vec3 a = at + n * off;
        if (ray(a + g_up * 0.9f, a + g_up * speed::round_look(rise), &p) == 1) under = std::min(under, dot(p - at, g_up));
    }
    if (under > 1e8f) return false;
    for (const float far : {0.8f, 1.4f, 2.1f, 2.9f}) {
        const Vec3 side = at + n * far;
        if (ray(at + n * 0.10f + g_up * 1.2f, side + g_up * 1.2f) != 0) return false;  // (something beside him too)
        if (ray(side + g_up * 0.5f, side + g_up * (under + 2.4f)) != 0) continue;
        for (const float thick : {0.35f, 0.8f, 1.4f, 2.1f}) {
            const Vec3 above = side + g_up * (under + thick);
            if (ray(above, above - n * (far - 0.1f)) != 0) continue;
            f.round_it.begin(at, n, flat(flat(g_run.v, n), g_up), under, far + 0.45f, under + thick, rise, now);  // (0.45: half his width)
            f.ledges++;
            return f.round_it.step(at, g_up, now, out);
        }
        return false;
    }
    return false;
}

// He hangs at a wall without a run (he came to it slowly, or off a web): the stick pushed, he runs up it from there.
bool flash_from_rest(std::uint32_t player, const Vec3& steer, double now) {
    Vec3 n;
    if (now < g_flash.wall_rest || !(quest::length(steer) > 0.45f) || !wall_normal(player, n)) return false;
    n = unit(n);
    const Vec3 side = climb_detail::cross(g_up, n);
    const float a = dot(steer, side), r = -dot(steer, n);
    if (!(quest::length(flat(n, g_up)) > 0.9f) || a * a + r * r < 0.1f) return false;
    g_run.begin_at(side * (6.0f * a) + g_up * (6.0f * r), n);
    return true;
}

// On the wall: true, and why, when he leaves it now, at `out`.
bool flash_leaves(const Vec3& at, double now, Vec3& out, const char*& why) {
    FlashRun& f = g_flash;
    if (g_run.loose > speed::kLoose) {
        f.loose++, why = "the stick let go";
        return out = g_run.n * 3.0f + flat(g_run.v, g_up) * 0.6f + g_up * std::max(0.0f, 0.25f * dot(g_run.v, g_up)), true;
    }
    const float speed = quest::length(g_run.v), rise = dot(g_run.v, g_up);
    if (rise > 3.0f && --f.rest <= 0) {
        f.rest = 2;
        const float up = rise * 0.10f + 1.2f;
        const Vec3 p = at + g_up * up + g_run.n * 0.5f;
        if (ray(p, p - g_run.n * 1.8f) == 0 && ray(at + g_run.n * 0.5f, p) == 0 && ray(at + g_run.n * 0.5f, at - g_run.n * 1.8f) == 1) {  // (nothing over him: a ledge is no top)
            f.tops++, why = "over the top";
            return out = speed::over(g_run.v, g_run.n, g_up, up), true;
        }
        if (flash_round(at, rise, now, out)) return why = "round a ledge", true;
    }
    if (f.stuck_since < 0) f.stuck_since = now, f.last_at = at;
    if (now - f.stuck_since > 0.30) {
        const bool stands = quest::length(at - f.last_at) < 0.2f * speed * 0.30f;
        f.stuck_since = -1;
        if (stands) {
            f.stuck++, f.wall_rest = now + 0.8, why = "something stops him";
            return out = g_run.n * 4.0f, true;
        }
    }
    return false;
}
