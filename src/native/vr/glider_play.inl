// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 80): the Green Goblin's glider in the frame, inside tasm2vr.cpp after glide_play.inl. The owner's newest word
// (session 102): the LEFT stick's click calls it and sends it off, only that; an open hand's pull is a bomb (glider_fight.inl).
// ability_play.inl hears the press, glider.h flies it, swing_drive.cpp makes its speed his, gl/skin_ik.cpp stands him on it,
// gl/roster_draw.inl draws it (the table's `extra`). Here: who has one, what his head and sticks ask of it, the jump that lifts him onto it,
// its place under his feet, its sound, what the hands feel, the log.
namespace {
struct GliderPlay {
    bool eat_a = false, a_was = true, boost = false;
    int calls = 0, leaves = 0;
    Vec3 middle;          // his neck's own middle over the board (the room, slowly)
    float top = 0;        // ... and how high it stands
    bool placed = false;
    double held_since = -1;  // the game has him (a film)
    const char* gone = "the game has him";
    // the log
    glider::Where was = glider::kAway;
    double since = 0, told = 0;
    float lean_most = 0, crouch_most = 0, bank_most = 0;
    long frames = 0, boosted = 0, stick = 0, jumps_kept = 0, seen = 0, by_hand = 0;  // (seen: frames his look was known in; by_hand: frames his hand steered)
} g_gp;

// A way in the room (unit) as the world has it (unit); false while the world's place is not known.
bool glider_way(const WorldFromRoom& w, const Vec3& v, float out[3]) {
    if (!w.valid) return false;
    float o[3], l = 0;
    for (int i = 0; i < 3; i++) o[i] = w.lin[3 * i] * v.x + w.lin[3 * i + 1] * v.y + w.lin[3 * i + 2] * v.z, l += o[i] * o[i];
    l = std::sqrt(l);
    if (!(l > 1e-6f) || !std::isfinite(l)) return false;
    for (int i = 0; i < 3; i++) out[i] = o[i] / l;
    return true;
}
const char* glider_why(glider::Why w) {
    constexpr const char* kSaid[] = {"nothing said", "he asked", "the game has him", "a web bears him", "a hand holds a wall", "the game would not let him rise", "he was not to be found"};
    return kSaid[std::clamp(static_cast<int>(w), 0, 6)];
}
}  // namespace

// After claims_frame, before the motion: `fg` is the frame the motion gets, `fi_play` its copy.
void glider_frame(MotionInput& in, const quest::FrameInfo& fi, quest::FrameInfo& fi_play, const quest::FrameInfo*& fg, const glx::Camera& cam, double now, float dt) {
    GliderPlay& p = g_gp;
    const chars::Character* who = chars::now();
    g_glider_has = who != nullptr && who->ride == "glider";
    const glider::Told told = swing_drive_state().glider;
    const bool rides = told.where == glider::kRiding, may = g_glider_has && in.play && !in.menus && !g_opts_shown;
    glider::Ask& ask = g_drive.glider;
    const auto& c = fg->controls;
    const bool left = g_settings.left_handed;
    // ---- his ability press calls it, or sends it off as he rides (item 101; what refused a click: ability_play.inl says it)
    if (may && g_ab.pressed == ability::kGlider) {
        if (rides) p.leaves++, ask.hop = 0;
        else p.calls++;
        for (int h = 0; h < 2; h++) clip(h, now, (rides ? 0.45f : 0.75f) * (h == g_ab.hand ? 1.0f : 0.6f), rides ? 0.02f : 0.03f, 0.05f, kFeelSwing);
        LOGI("vr: 1.0.1 glider: %s by the walking stick's click (he %s, %.1f m/s down; in his hands: %s, %s)", rides ? "sent off" : told.where == glider::kComing ? "sent back" : "called",
             rides ? "rides" : in.on_wall || in.climbing ? "is on a wall" : in.in_air ? "is in the air" : "stands", static_cast<double>(-g_body_vspeed), g_hand_full[0] ? "something left" : "left free", g_hand_full[1] ? "something right" : "right free");
    }
    // ---- A: off it with a jump
    const bool a = left ? c.x : c.a;
    if (a && !p.a_was && rides && may && g_claims.mine(claims::kAGliderOff, 2)) {
        p.leaves++, ask.hop = 5.5f, p.eat_a = true;
        for (int h = 0; h < 2; h++) clip(h, now, 0.5f, 0.02f, 0.06f, kFeelSwing);
    }
    if (!a) p.eat_a = false;
    p.a_was = a;
    ask.calls = p.calls, ask.leaves = p.leaves;
    // a film or an interior of the game's own: it goes (a flicker of a few frames is none)
    const bool held = !in.play && !in.menus && !g_opts_shown;
    if (!held) p.held_since = -1;
    else if (p.held_since < 0) p.held_since = now;
    float health = 0;
    std::uint32_t owner = 0;
    const bool dead = player_health(health, owner) && !(health > 0);
    const bool off = g_glider_has && !g_ab.his;  // (ability_press Off: he has none)
    ask.body = !g_glider_has || off || dead || (held && now - p.held_since > 0.25);
    if (ask.body) p.gone = off ? "its option is Off" : !g_glider_has ? "he is somebody else now" : dead ? "he is beaten" : "the game has him";
    // ---- what he asks of it: his look, his chest, his stick, his lean
    const WorldFromRoom w = room_before_step(fi, cam);
    p.seen += rides && w.valid ? 1 : 0;
    // (option glider_steer: 1 = it flies where the hand of his flying stick points; that hand not seen: where he looks)
    const int by = left ? 1 : 0;
    const bool by_hand = g_settings.glider_steer == 1 && fi.hand_valid[by];
    p.by_hand += rides && by_hand ? 1 : 0;
    if (glider_way(w, quest::rotate(by_hand ? fi.hand_aim[by].orientation : fi.head.orientation, Vec3{0, 0, -1}), ask.look)) {
        const float* l = w.lin;
        g_drive.axes = l[0] * (l[4] * l[8] - l[5] * l[7]) - l[1] * (l[3] * l[8] - l[5] * l[6]) + l[2] * (l[3] * l[7] - l[4] * l[6]) < 0 ? -1.0f : 1.0f;
    }
    const float yaw = g_chest_valid && g_first_person ? g_chest.yaw : quest::tracking_yaw(fi.head.orientation);
    if (!g_first_person || !glider_way(w, Vec3{-std::sin(yaw), 0, -std::cos(yaw)}, ask.chest)) std::fill(ask.chest, ask.chest + 3, 0.0f);
    const bool game_asks = (in.qte.swipe != 0 && in.qte.alone) || (in.taps.kind != kTapNone && in.taps.alone);  // (its own prompt wants the stick or A)
    const bool flies = rides && may && !game_asks;
    const float rx = left ? c.left_x : c.right_x, ry = left ? c.left_y : c.right_y;
    const bool rest = g_settings.spidey_sense && !g_ab.his && g_settings.spidey_sense_with == kSenseRestStick && (left ? c.right_rest_touch : c.left_rest_touch);
    p.boost = flies && !rest && claims::boost_push(p.boost, rx, ry);
    if (p.boost) g_claims.ask(2, claims::kLookBoost, g_claims_here);
    ask.boost = p.boost && g_claims.mine(claims::kLookBoost, 2);
    ask.x = flies ? (left ? c.right_x : c.left_x) : 0.0f, ask.y = flies ? (left ? c.right_y : c.left_y) : 0.0f;
    const Vec3 neck = quest::neck_of(fi.head);
    if (!rides || !p.placed) p.middle = neck, p.top = neck.y, p.placed = rides;
    const float slow = std::min(1.0f, std::max(0.0f, dt) / 8.0f);
    p.middle = p.middle + (neck - p.middle) * slow;
    p.top += (neck.y - p.top) * (neck.y > p.top ? std::min(1.0f, std::max(0.0f, dt) / 0.4f) : slow);
    ask.lean = ask.crouch = 0;
    if (flies && g_settings.glider_lean) {
        const float side = (neck.x - p.middle.x) * std::cos(yaw) - (neck.z - p.middle.z) * std::sin(yaw);
        if (std::fabs(side) > 0.04f) ask.lean = std::clamp((side - std::copysign(0.04f, side)) / 0.16f, -1.0f, 1.0f);
        ask.crouch = std::clamp((p.top - neck.y - 0.10f) / 0.45f, 0.0f, 1.0f);
        if (ask.lean != 0) g_claims.ask(2, claims::kBodyBoard, g_claims_here);
    }
    // ---- what of that the game must not hear, and its own jump, pressed as the board comes under him
    const bool jump = told.jump && may && !in.a_prompt && !in.finisher_prompt && !game_asks;
    p.jumps_kept += told.jump && !jump ? 1 : 0;
    if (p.eat_a || flies || jump) {
        if (fg != &fi_play) fi_play = *fg;
        quest::Controls& o = fi_play.controls;
        if (flies) (left ? o.right_x : o.left_x) = 0, (left ? o.right_y : o.left_y) = 0;
        if (p.eat_a || jump) (left ? o.x : o.a) = jump && !p.eat_a;
        in.fi = fg = &fi_play;
    }
    // ---- what his hands feel: the jets through his feet, a hum; a wall it brakes at
    if (told.where != glider::kAway && in.play && !in.menus) {
        const float far = quest::length(told.off), near = 1.0f / (1.0f + 0.35f * far);
        const float beat = 0.5f + 0.5f * static_cast<float>(std::sin(now * (150.0 + 90.0 * static_cast<double>(told.push))));
        for (int h = 0; h < 2; h++) {
            const float side = std::clamp((h == 1 ? 1.0f : -1.0f) * told.turn, -1.0f, 1.0f);
            g_glide_feel[h] = std::max(g_glide_feel[h], near * (0.02f + 0.10f * told.push) * (0.7f + 0.3f * beat) * (1.0f + 0.4f * side));
        }
    }
    // ---- the log (item 88): each ride whole, once in 10 s where it is
    if (told.where != p.was) {
        if (told.where == glider::kRiding) {
            for (int h = 0; h < 2; h++) clip(h, now, 0.65f, 0.03f, 0.08f, kFeelSwing);
            LOGI("vr: 1.0.1 glider: ride %d begins, %.2f s after the press%s; %.1f m over the street, %ld jumps asked for", told.rides, static_cast<double>(told.comes),
                 told.caught ? ", it caught him in a fall" : "", static_cast<double>(told.height), told.jumps);
            p.since = p.told = now, p.lean_most = p.crouch_most = p.bank_most = 0, p.frames = p.boosted = p.stick = p.jumps_kept = p.seen = p.by_hand = 0;
        } else if (p.was == glider::kRiding || (told.where == glider::kGoing && p.was == glider::kComing)) {
            LOGI("vr: 1.0.1 glider: ride %d ends after %.1f s: %s; %.0f m, %.1f m/s at most, %.0f m/s2 the hardest, lowest %.2f m, floats %.2f m; the game set him down %ld times, "
                 "%ld steps in a move of its own, %ld at a wall, %ld blind; %ld jumps (%ld kept back)", told.rides, now - p.since, told.why == glider::kFilm ? p.gone : glider_why(told.why), static_cast<double>(told.metres),
                 static_cast<double>(told.fastest), static_cast<double>(told.hardest), static_cast<double>(told.lowest), static_cast<double>(told.lift), told.landed, told.others,
                 told.walls, told.blind, told.jumps, p.jumps_kept);
            LOGI("vr: 1.0.1 glider: ... of %ld frames %ld with the stick, %ld with the boost, his way known in %ld, his hand steered in %ld; lean %.2f, crouch %.2f, bank %.2f rad at most", p.frames, p.stick, p.boosted, p.seen, p.by_hand,
                 static_cast<double>(p.lean_most), static_cast<double>(p.crouch_most), static_cast<double>(p.bank_most));
        }
        p.was = told.where;
    }
    if (rides) {
        p.frames++, p.stick += std::hypot(ask.x, ask.y) > 0.15f ? 1 : 0, p.boosted += ask.boost ? 1 : 0;
        p.lean_most = std::max(p.lean_most, std::fabs(ask.lean)), p.crouch_most = std::max(p.crouch_most, ask.crouch), p.bank_most = std::max(p.bank_most, std::fabs(told.bank));
        if (now - p.told > 10) {
            p.told = now;
            LOGI("vr: 1.0.1 glider: %.1f m/s, %.1f m over the street, stick %.2f %.2f, turns %.2f rad/s, bank %.2f, nose %.2f, jets %.2f; he looks (%.2f %.2f %.2f), the board points (%.2f %.2f %.2f), known in %ld of %ld frames", static_cast<double>(quest::length(told.v)),
                 static_cast<double>(told.height), static_cast<double>(ask.x), static_cast<double>(ask.y), static_cast<double>(told.turn), static_cast<double>(told.bank),
                 static_cast<double>(told.tip), static_cast<double>(told.push), static_cast<double>(ask.look[0]), static_cast<double>(ask.look[1]), static_cast<double>(ask.look[2]),
                 static_cast<double>(told.nose.x), static_cast<double>(told.nose.y), static_cast<double>(told.nose.z), p.seen, p.frames);
        }
    }
    g_glider_rides = rides, g_glider_here = told.where != glider::kAway;
    if (g_glider_has && g_ab.his && in.play && !in.menus && g_settings.hints) {
        if (left) {
            g_menu.hint("hint_glider_left_handed_101", "The Green Goblin (left-handed): click the right stick and your glider comes. Push the right stick to fly where you look, the left one up for more. "
                        "Click it again and it is gone.", now, true);
        } else {
            g_menu.hint("hint_glider_101", "The Green Goblin: click the left stick and your glider comes. Push the left stick to fly where you look, the right one up for more. "
                        "Click it again and it is gone.", now, true);
        }
    }
}

// Where the board is drawn (its own axes to the world, cm), for its flames and its guns' mouths too.
float g_glider_place[16] = {};
bool g_glider_placed = false;
void glider_place(const float* m) {
    g_glider_placed = m != nullptr;
    if (m != nullptr) std::copy(m, m + 16, g_glider_place);
    glx::set_extra_place(m);
}
// A place on it (cm, its own axes: x his left, y back, z up) in the world.
void glider_at(float x, float y, float z, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = g_glider_place[i] * x + g_glider_place[4 + i] * y + g_glider_place[8 + i] * z + g_glider_place[12 + i];
}

// Its place in the world, and him on it: `t` has his head joint, up and scale already. Every time his targets are made, so the board and
// his feet are the same frame's.
void glider_targets(glx::skin::Targets& t) {
    const glider::Told g = swing_drive_state().glider;
    if (g.where == glider::kAway) return glider_place(nullptr);
    const Vec3 up{t.up[0], t.up[1], t.up[2]};
    Vec3 nose = g.nose - up * glide::dot3(g.nose, up);
    const float l = quest::length(nose), scale = g_settings.world_scale;
    if (!(l > 0.1f) || !(scale > 1e-3f)) return glider_place(nullptr);
    nose = nose * (1 / l);
    const Vec3 right = glide::cross3(nose, up) * g_drive.axes;
    const Vec3 n = nose * std::cos(g.tip) + up * std::sin(g.tip), u0 = up * std::cos(g.tip) - nose * std::sin(g.tip);
    const Vec3 u = u0 * std::cos(g.bank) + right * std::sin(g.bank);  // (its right side down: its top to the right)
    const float nf[3] = {n.x, n.y, n.z}, uf[3] = {u.x, u.y, u.z};
    float rise = 0;
    for (int i = 0; i < 3 && t.lean_valid; i++) rise += (t.lean[i] + t.bob[i]) * t.up[i] / scale;
    const float under = glx::skin::ride_under(nf, uf, scale, rise);
    const Vec3 at = Vec3{t.head[0], t.head[1], t.head[2]} - up * under + g.off * g_drive.per_metre;
    if (!std::isfinite(at.x + at.y + at.z)) return glider_place(nullptr);
    t.ride = g.where == glider::kRiding;
    t.ride_at[0] = at.x, t.ride_at[1] = at.y, t.ride_at[2] = at.z;
    std::copy(nf, nf + 3, t.ride_nose), std::copy(uf, uf + 3, t.ride_up);
    // the board's own axes: x his left, y back, z up, cm; its foot wells' middle 2 cm behind its own, 4 cm over it
    const Vec3 x = glide::cross3(u, n), from = at + n * 2.0f - u * 4.0f;
    const float m[16] = {x.x, x.y, x.z, 0, -n.x, -n.y, -n.z, 0, u.x, u.y, u.z, 0, from.x, from.y, from.z, 1};
    glider_place(m);
}
// Third person: his body stays the game's but for the board under his feet.
bool glider_third(glx::skin::Targets& t) {
    const glider::Told g = swing_drive_state().glider;
    static const char* const kHead[1] = {"Bip001_Head"};
    float m[1][16];
    bool ok[1] = {false};
    if (g.where == glider::kAway || player_joint_matrices(kHead, 1, m, ok, nullptr) != 1 || !ok[0]) return glider_place(nullptr), false;
    t = glx::skin::Targets{};
    t.on = true, t.hide_head = false, t.arms_always = false, t.scale = g_settings.world_scale, t.body_state = kMoveAir, t.trunk_behind = false;
    std::copy(m[0] + 12, m[0] + 15, t.head);
    t.up[0] = t.up[1] = t.up[2] = 0, t.up[g_up_axis] = g_up_sign;
    glider_targets(t);
    if (!t.ride) return false;
    const Vec3 up{t.up[0], t.up[1], t.up[2]}, right = glide::cross3(g.nose, up);
    t.forward[0] = g.nose.x, t.forward[1] = g.nose.y, t.forward[2] = g.nose.z;
    t.right[0] = right.x, t.right[1] = right.y, t.right[2] = right.z;
    std::copy(t.right, t.right + 3, t.side);
    return true;
}

// The jets he hears (VrSound.jet, made in code): from where it is, louder and higher as they work.
void glider_sound(JNIEnv* env, double now, float dt) {
    static float s_gain = 0, s_rate = 1;
    static double s_told = 0;
    static bool s_on = false;
    if (env == nullptr || g_sound_cls == nullptr || g_sound_jet == nullptr) return;
    const glider::Told g = swing_drive_state().glider;
    float gain = 0, rate = s_rate;
    if (g.where != glider::kAway) glider::jet_sound(g.push, quest::length(g.v), quest::length(g.off), gain, rate);
    const float step = std::clamp(dt, 0.0f, 0.05f);
    s_gain += std::clamp(gain - s_gain, -2.5f * step, 6.0f * step), s_rate += (rate - s_rate) * std::min(1.0f, 7.0f * step);
    const bool on = s_gain > 0.004f;
    if ((!on && !s_on) || (on && now - s_told < 0.03)) return;
    s_told = now, s_on = on;
    EarGains ears{s_gain, s_gain};
    float at[3];
    if (on && g_glider_placed) glider_at(0, 0, 0, at), ears_now(at, s_gain, 0, ears);  // (item 97)
    env->CallStaticVoidMethod(g_sound_cls, g_sound_jet, static_cast<jfloat>(on ? ears.left : 0.0f), static_cast<jfloat>(on ? ears.right : 0.0f), static_cast<jfloat>(s_rate));
    if (env->ExceptionCheck()) env->ExceptionClear();
}
