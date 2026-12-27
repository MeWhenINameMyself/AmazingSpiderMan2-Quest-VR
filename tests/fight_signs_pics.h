// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 99): the signs of tests/fight_signs_gl_test.cpp, each made by the rules the game uses. `at`: his feet, `mid`: where to look.
struct Pic {
    const char* name;
    float near, far;
    int least;       // dots it changes at least, near and far
    bool keeps;      // it keeps its size to the eye
    int (*make)(Vec3 at, float dist, CombatMark* m, Vec3& mid);
};
EnemyBody man(Vec3 feet, int id) {
    EnemyBody b;
    contact::body_from_place(feet, false, b);
    b.id = id, b.target = true;
    return b;
}
int danger(Vec3 at, float dist, CombatMark* m, Vec3& mid, int flags, int avoid, int type, int glyph) {
    EnemyBody b = man(at, 1);
    moves::Warnings w;
    moves::Warn a;
    a.enemy = 1, a.at = 9.7, a.dist = dist, a.way = Vec3{0, 0, -1};
    w.add(a);
    marks::MarkIn in;
    in.gate = true, in.eye = Vec3{0, 1.62f, 0}, in.neck = Vec3{0, 1.45f, 0}, in.fwd = Vec3{0, 0, -1}, in.right = Vec3{1, 0, 0};
    in.bodies = &b, in.body_count = dist < 4.5f ? 1 : 0;  // (further off the bodies are not read)
    in.warns = &w, in.now = 10;
    int n = marks::plan(in, m, kCombatMarksMax);
    signs::Foe foe;
    foe.id = 1, foe.flags = static_cast<unsigned>(flags), foe.avoid = avoid, foe.type = type, foe.feet = at, foe.dist = dist;
    n = signs::dress_dangers(m, n, kCombatMarksMax, in, [&](int, signs::DangerLook& l) {
        l.foe = &foe, l.d = signs::danger_of(moves::kSideUnknown, &foe), l.glyph = glyph;
        return true;
    });
    n = signs::cut(m, n);
    if (n > 0) mid = m[0].at;
    return n;
}
marks::MarkIn seen_from(double now) {
    marks::MarkIn in;
    in.gate = true, in.eye = Vec3{0, 1.62f, 0}, in.neck = Vec3{0, 1.45f, 0}, in.fwd = Vec3{0, 0, -1}, in.right = Vec3{1, 0, 0}, in.now = now;
    return in;
}
int guarded(Vec3 at, float dist, CombatMark* m, int type, float worn, int glyph) {
    signs::Foe f;
    f.id = 1, f.type = type, f.health = 1, f.guard = 900, f.feet = at, f.dist = dist;
    return signs::open_marks(f, worn, 1, seen_from(10), glyph, m, kCombatMarksMax);
}
int dazed(Vec3 at, float dist, CombatMark* m, bool lies, float left, float held, int glyph) {
    signs::Foe f;
    f.id = 1, f.flags = signs::kFoeStunned | (lies ? signs::kFoeLies : 0), f.left = left, f.health = 1, f.feet = at, f.dist = dist;
    return signs::wrap_marks(f, left, held, 1.0f, seen_from(10), glyph, m, kCombatMarksMax);
}
signs::Foe one(Vec3 at, float dist, unsigned flags = 0) {
    signs::Foe f;
    f.id = 1, f.flags = flags, f.health = 1, f.feet = at, f.dist = dist;
    return f;
}
// his own left arm, held up before him as a watch is read; `far`: hanging lower in his guard
int own_arm(float dist, CombatMark* m, int combo, bool resting, bool lights) {
    arm::ArmNow a[2];
    a[0].valid = true, a[0].wrist = Vec3{0.02f, 1.62f - 0.45f * dist, -dist}, a[0].fingers = Vec3{0.88f, 0.42f, -0.22f}, a[0].back = Vec3{-0.29f, 0.80f, 0.52f};
    const float rest[arm::kLights] = {1, resting ? 0.35f : 1.0f, 1, resting ? 0.0f : 1.0f, resting ? 0.4f : 1.0f};
    for (int i = 0; i < arm::kLights; i++) a[0].light[i] = {true, rest[i], false};
    arm::ArmSigns s;
    int n = 0;
    for (int i = 0; i < 40; i++) n = s.step(a, lights, combo, true, Vec3{0, 1.62f, 0}, Vec3{0, 0, -1}, 5 + i / 72.0, 1 / 72.0f, m, kCombatMarksMax);
    return n;
}
const Pic kPics[] = {
    {"guard_shield_x", 1.4f, 6, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return guarded(at, d, m, 150000, 0, kMarkX); }},
    {"guard_shield_worn", 1.4f, 6, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return guarded(at, d, m, 150000, 0.65f, kMarkNone); }},
    {"guard_baton_y", 1.4f, 6, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return guarded(at, d, m, 150001, 0, kMarkY); }},
    {"air_attack_x", 3, 9, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return signs::dive_marks(one(at, d), 1, seen_from(10), kMarkX, m, kCombatMarksMax); }},
    {"heavy_charging", 1.6f, 6, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return signs::heavy_marks(one(at, d), 0.6f, 1, seen_from(10), m, kCombatMarksMax); }},
    {"heavy_ready", 1.6f, 6, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return signs::heavy_marks(one(at, d), 1, 1, seen_from(10), m, kCombatMarksMax); }},
    {"down_blow", 1.3f, 2.7f, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return signs::down_marks(one(at, d, signs::kFoeLies), true, 1, seen_from(10), m, kCombatMarksMax); }},
    {"tap_fast_x", 1.6f, 4, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return signs::mash_marks(one(at, d), 60, 1, seen_from(10), kMarkX, m, kCombatMarksMax); }},
    {"web_combo_b", 1.6f, 5, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return signs::combo_marks(one(at, d), 0.5f, seen_from(10), kMarkB, m, kCombatMarksMax); }},
    {"own_lights_ready", 0.55f, 0.8f, 200, false, [](Vec3, float d, CombatMark* m, Vec3&) { return own_arm(d, m, 0, false, true); }},
    {"own_lights_resting", 0.55f, 0.8f, 200, false, [](Vec3, float d, CombatMark* m, Vec3&) { return own_arm(d, m, 0, true, true); }},
    {"own_combo_7", 0.42f, 0.7f, 100, false, [](Vec3, float d, CombatMark* m, Vec3&) { return own_arm(d, m, 7, false, false); }},
    {"own_combo_124", 0.42f, 0.7f, 100, false, [](Vec3, float d, CombatMark* m, Vec3&) { return own_arm(d, m, 124, false, false); }},
    {"target_ring", 2.0f, 8, 200, false, [](Vec3 at, float d, CombatMark* m, Vec3&) { signs::Foe f; f.id = 1, f.feet = at, f.dist = d; return m[0] = signs::ring_mark(f, 1), 1; }},
    {"wrap_begins_b", 1.6f, 4, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return dazed(at, d, m, true, 0.9f, 0, kMarkB); }},
    {"wrap_held_half", 1.6f, 4, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return dazed(at, d, m, true, 0.6f, 0.5f, kMarkNone); }},
    {"wrap_last_moment", 1.6f, 4, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3&) { return dazed(at, d, m, false, 0.25f, 0, kMarkB); }},
    {"counter_y", 1.6f, 10, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3& mid) { return danger(at, d, m, mid, signs::kFoeCounter, 4, 0, kMarkY); }},
    {"dodge_left_y", 1.6f, 10, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3& mid) { return danger(at, d, m, mid, signs::kFoeDodge, 3, 0, kMarkY); }},
    {"dodge_right", 1.6f, 10, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3& mid) { return danger(at, d, m, mid, signs::kFoeDodge, 2, 0, kMarkNone); }},
    {"dodge_duck_y", 1.6f, 10, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3& mid) { return danger(at, d, m, mid, signs::kFoeDodge, 0, 0, kMarkY); }},
    {"gun_any_way_y", 2.0f, 12, 300, true, [](Vec3 at, float d, CombatMark* m, Vec3& mid) { return danger(at, d, m, mid, 0, 4, 150002, kMarkY); }},
};
