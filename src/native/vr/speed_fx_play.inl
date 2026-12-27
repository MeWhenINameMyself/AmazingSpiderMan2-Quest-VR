// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 101): the Flash's speed effects in the frame (vr/speed_fx.h has the rules, speed_fx_model.h the shapes; option
// flash_fx: 0 Off, 1 Light, 2 Full). Lightning round his forearms, light behind each hand, a crackle where a foot comes down, lines of light that
// stand in the street and go by, the wind heard; seen from outside the lightning he leaves behind him. Inside tasm2vr.cpp after powers_play.inl
// (its strokes); speed_fx_draw runs between props_begin and the props' drawing. For everybody else, and with it Off, nothing is asked and no
// model is made. All of it soft lights straight onto the eye's picture, in one go (vr/props.h `over`).
struct SpeedFxPlay {
    speed_fx::Street street;
    speed_fx::Arm arm[2];
    speed_fx::Hand hand[2];
    speed_fx::Ground ground;
    speed_fx::Wake wake[3];
    int arms_[speed_fx::kShapes] = {-1, -1, -1, -1}, stroke[speed_fx::kShapes] = {-1, -1, -1, -1}, crackle[speed_fx::kShapes] = {-1, -1, -1, -1}, line = -1, trail = -1;
    Vec3 v{0, 0, 0};        // his way in the world, m/s
    float was[3] = {};
    double was_at = -10;
    bool on = false;
    int steps = 0;          // his feet that came down since the last frame (the game's own word)
    float wind = -1;        // the air he hears, m/s
    double wind_at = -10;
    // the log (rule 88)
    double log_at = 0;
    long frames = 0, lines = 0, arms = 0, trails = 0, feet = 0, wakes = 0, most = 0, no_room = 0, no_arm = 0, no_foot = 0, stepped = 0;
    float fast = 0;
    int said = -1;
} g_fx;

// The air he hears at his speed, m/s; below 0: none (glide_play.inl glide_wind: one source for the glide's and this).
float speed_wind(double now) { return now - g_fx.wind_at < 0.25 ? g_fx.wind : -1.0f; }
void speed_fx_steps(int n) { g_fx.steps = std::min(4, g_fx.steps + n); }

// The foot that is down (the lower of the two along `up`), on the ground, the world's metres.
bool speed_fx_foot(const float up[3], float per, Vec3& at) {
    float foot[2][3];
    float a[12][3], b[12][3], r[12];
    if (g_first_person && glx::skin::body_limbs(a, b, r, 12) > 9) {
        std::copy(b[8], b[8] + 3, foot[0]), std::copy(b[9], b[9] + 3, foot[1]);
    } else {
        static const char* const kNames[2] = {"Bip001_L_Foot", "Bip001_R_Foot"};
        float m[2][16];
        bool ok[2];
        if (player_joint_matrices(kNames, 2, m, ok, nullptr) != 2 || !ok[0] || !ok[1]) return false;
        std::copy(m[0] + 12, m[0] + 15, foot[0]), std::copy(m[1] + 12, m[1] + 15, foot[1]);
    }
    const auto high = [&](const float* p) { return p[0] * up[0] + p[1] * up[1] + p[2] * up[2]; };
    const float* f = high(foot[0]) < high(foot[1]) ? foot[0] : foot[1];
    at = Vec3{f[0], f[1], f[2]} * per - Vec3{up[0], up[1], up[2]} * 0.08f;  // (the joint is his ankle)
    return true;
}

void speed_fx_draw(const WorldFromRoom& w, const quest::FrameInfo& fi, bool play, double now) {
    using namespace speed_fx;
    SpeedFxPlay& p = g_fx;
    const bool runs = speed_by_switch() && speed_on(), slow = world_slowed();
    const int mode = play && w.valid && (runs || slow) ? g_settings.flash_fx : 0, feet = std::exchange(p.steps, 0);
    if (mode <= 0) {
        if (p.on) {
            p.street.clear(), p.ground.clear();
            for (Wake& k : p.wake) k.clear();
            p.on = false, p.was_at = -10, p.v = Vec3{0, 0, 0}, p.wind = -1;
        }
        return;
    }
    p.on = true;
    if (p.line < 0) {
        namespace fm = speed_fx_model;
        p.line = g_props.view.add(fm::line()), p.trail = g_props.view.add(fm::trail());
        for (int i = 0; i < kShapes; i++) p.arms_[i] = g_props.view.add(fm::arm_bolt(i)), p.stroke[i] = g_props.view.add(fm::stroke(i)), p.crackle[i] = g_props.view.add(fm::crackle(i));
    }
    if (p.said != g_settings.flash_fx) {
        p.said = g_settings.flash_fx;
        LOGI("vr: 1.0.1 speed effects: %s: its shapes %s; %s", mode == 1 ? "Light" : "Full", p.line >= 0 && p.trail >= 0 && p.crackle[kShapes - 1] >= 0 ? "are made" : "WRONG: NOT MADE", g_first_person ? "seen from his own eyes" : "seen from outside");
    }
    // ---- his way over the ground, in the world's metres
    const float per = 1 / std::max(1.0f, w.scale);
    float me[3];
    const double gone = now - p.was_at;
    const float dt = static_cast<float>(std::clamp(gone, 0.0, 0.05));
    if (player_position(me)) {
        if (gone > 0.001 && gone < 0.1) {
            const Vec3 raw = Vec3{me[0] - p.was[0], me[1] - p.was[1], me[2] - p.was[2]} * (per * static_cast<float>(1 / gone));
            if (quest::length(raw) < 80) p.v = p.v + (raw - p.v) * std::min(1.0f, 12 * dt);
        }
        std::copy(me, me + 3, p.was), p.was_at = now;
    }
    const float fast = quest::length(p.v), strong = runs ? strength(fast) : 0;
    p.wind = runs && fast > 5 ? fast * (mode == 1 ? 0.55f : 0.85f) : -1, p.wind_at = now;
    if (runs && strong > 0) {  // (the air on his palms, as the glide has it)
        const float beat = 0.5f + 0.5f * static_cast<float>(std::sin(now * 47));
        for (float& f : g_glide_feel) f = std::max(f, 0.07f * strong * (0.6f + 0.4f * beat));
    }
    const Vec3 eye = fi.head.position, look = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
    const glx::MaskLight& sun = g_props.light.light;  // (in the dark they are as bright with less)
    const float day = 0.3f * (sun.diffuse[0] + sun.diffuse[1] + sun.diffuse[2]) * 0.6f + 0.3f * (sun.top[0] + sun.top[1] + sun.top[2]) * 0.4f, dim = sun.ok ? std::clamp(0.70f + 0.5f * day, 0.70f, 1.0f) : 1.0f;
    const float warm[3] = {1.0f, 0.62f, 0.16f}, pale[3] = {1.0f, 0.86f, 0.46f};
    long drawn = 0;
    const auto put = [&](int mesh, const Seen& s, float across, const float* tint) {
        const bool ok = powers_stroke(mesh, s.from, s.to, s.turn, across, tint, s.alpha * dim, 300);
        if (ok) g_props.list[g_props.n - 1].over = true;
        drawn += ok, p.no_room += !ok && g_props.n >= PropsView::kMost;
        return ok ? 1 : 0;
    };
    const auto room = [&](const Vec3& m) {
        const float q[3] = {m.x / per, m.y / per, m.z / per};
        return room_of(w, q);
    };
    const auto world = [&](const Vec3& r) {
        float q[3];
        world_of(w, r, q);
        return Vec3{q[0], q[1], q[2]} * per;
    };
    // ---- the arms first (they are his, the street gets what room is left); as he begins they are full of it for a moment
    const float begins = runs ? std::clamp(1 - static_cast<float>(now - g_sp.on.since()) / 0.7f, 0.0f, 1.0f) : 0.0f, on_arms = std::max(begins, slow ? std::max(0.6f, strong) : strong);
    float a[12][3], b[12][3], r[12];
    const int limbs = g_first_person ? glx::skin::body_limbs(a, b, r, 12) : 0;
    Vec3 wrists[2];
    bool has[2] = {false, false};
    for (int h = 0; h < 2; h++) {
        ArmJoints j;
        Vec3 elbow;
        float thick = 0.045f;
        if (limbs > 5) wrists[h] = room_of(w, b[2 + h]), elbow = room_of(w, a[2 + h]), thick = r[2 + h] * per;
        else if (!g_first_person && player_arm_joints(h, j)) wrists[h] = room_of(w, j.wrist), elbow = room_of(w, j.elbow);
        else {
            p.no_arm++;
            continue;
        }
        has[h] = true;
        Seen s[Arm::kMost];
        const int n = p.arm[h].step(mode, wrists[h], elbow, eye, on_arms, now, s);
        for (int i = 0; i < n; i++) p.arms += put(p.arms_[s[i].shape], s[i], std::clamp(thick, 0.03f, 0.07f) * 1.16f / speed_fx_model::kArmRound, (i & 1) != 0 ? warm : pale);  // (the one alone is the yellow one: on red it is seen)
        Seen t;
        const Vec3 at = g_first_person && fi.hand_valid[h] ? fi.hand_grip[h].position : wrists[h];
        if (runs && g_first_person && p.hand[h].step(mode, at, eye, look, strong, now, t)) p.trails += put(p.trail, t, 1.0f, warm);
    }
    if (!runs) {
        p.street.clear();
    } else {
        // ---- where a foot came down
        p.stepped += feet;
        float up[3] = {0, 0, 0};
        if (feet > 0 && strong > 0) {
            Vec3 foot;
            if (!player_model_up(up)) up[g_up_axis] = g_up_sign;
            if (speed_fx_foot(up, per, foot)) p.ground.down(foot, Vec3{up[0], up[1], up[2]}, strong, now);
            else p.no_foot++;
        }
        Seen s[Street::kMost];
        int n = p.ground.step(mode, now, s);
        for (int i = 0; i < n; i++) s[i].from = room(s[i].from), s[i].to = room(s[i].to), p.feet += put(p.crackle[s[i].shape], s[i], 1.0f, (i & 1) != 0 ? pale : warm);
        // ---- behind him, for who sees him from outside: from his back, from his hands
        if (!g_first_person) {
            static const char* const kBack = "Bip001_Spine1";
            float m[1][16];
            bool ok[1];
            const bool back = player_joint_matrices(&kBack, 1, m, ok, nullptr) == 1 && ok[0];
            for (int c = 0; c < 3; c++) {
                const bool there = c < much(mode).chains && strong > 0 && (c == 0 ? back : has[c - 1]);
                const Vec3 at = !there ? Vec3{} : c == 0 ? Vec3{m[0][12], m[0][13], m[0][14]} * per : world(wrists[c - 1]);
                Seen k[Wake::kKept];
                n = p.wake[c].step(there, at, much(mode).alpha * strong, now, k);
                for (int i = 0; i < n; i++) k[i].from = room(k[i].from), k[i].to = room(k[i].to), p.wakes += put(p.stroke[k[i].shape], k[i], c == 0 ? 3.4f : 2.2f, c == 0 ? warm : pale);
            }
        }
        // ---- and himself, as he was a moment ago (gl/after_images.h): at a run only, from outside only
        if (!g_first_person && strong > 0.25f) glx::set_after_images(mode == 1 ? 2 : 4, (mode == 1 ? 0.42f : 0.62f) * strong);
        // ---- the lines in the street
        const Vec3 at = world(eye), sees = world(eye + look) - at;
        n = p.street.step(mode, at, sees, p.v, dt, s);
        for (int i = 0; i < n; i++) s[i].from = room(s[i].from), s[i].to = room(s[i].to), p.lines += put(p.line, s[i], std::clamp(quest::length((s[i].from + s[i].to) * 0.5f - eye) / 2.0f, 1.0f, 2.2f), (i & 1) != 0 ? pale : warm);  // (as thin far off as near)
    }
    p.frames++, p.most = std::max(p.most, drawn), p.fast = std::max(p.fast, fast);
    if (now - p.log_at >= 10.0) {
        if (p.log_at > 0 && p.frames > 30) {
            const double n = static_cast<double>(p.frames);
            LOGI("vr: 1.0.1 speed effects (%s, %s), these 10 s: %ld frames, up to %.1f m/s; a frame: %.1f strokes on his arms, %.1f trails, %.1f lines of the street, %.1f marks of his feet (%ld steps heard), %.1f strokes behind him; "
                 "at most %ld at once; brightness %.2f; no room for %ld, his arms not known %ld times, his feet %ld%s",
                 mode == 1 ? "Light" : "Full", g_first_person ? "his own eyes" : "from outside", p.frames, static_cast<double>(p.fast), static_cast<double>(p.arms) / n, static_cast<double>(p.trails) / n, static_cast<double>(p.lines) / n,
                 static_cast<double>(p.feet) / n, p.stepped, static_cast<double>(p.wakes) / n, p.most, static_cast<double>(dim), p.no_room, p.no_arm, p.no_foot, p.lines + p.arms + p.trails + p.feet + p.wakes == 0 ? " (WRONG: nothing was drawn)" : "");
        }
        p.log_at = now, p.frames = p.lines = p.arms = p.trails = p.feet = p.wakes = p.most = p.no_room = p.no_arm = p.no_foot = p.stepped = 0, p.fast = 0;
    }
}
