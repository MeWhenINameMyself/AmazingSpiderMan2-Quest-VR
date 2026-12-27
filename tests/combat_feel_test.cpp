// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 51 d, e, h; "cfx"): how his blows feel and look where his fist meets an enemy (src/native/vr/combat_feel.h), on the
// PC: the blow's weight, the hit-stop's length (the hard one 1.0.0's own 60 ms) and its ask (hit_stop.h: 1.0.0's by default),
// the haptics (nothing he felt in 1.0.0 changed; knocks bounded: at most 5 a second a hand), the gate (never in a cutscene, QTE,
// menu, the game's shot, with the phone out, in third person), the enemy's turn along the fist (at most 60 degrees; uppercuts,
// hammer blows and blows past him keep the game's), the game's hit spark moved to the side met and its own flash (in the game's
// "<flags>-<joint>-<kind>-<name>" grammar, past its "E_"), the stroke's way, the blow armed for the game's step, and the drawn
// fist stopping on the body and easing back (never through him, never left there). tools/test_combat_feel.py builds and runs it.
#include "vr/combat_feel.h"
#include "vr/hit_stop.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace tvr;
using namespace tvr::combat_feel;
using quest::Vec3;

namespace {

int g_run = 0, g_failed = 0;
void check(bool ok, const char* what) {
    g_run++;
    if (!ok) {
        g_failed++;
        std::printf("FAIL: %s\n", what);
    }
}
bool near(float a, float b, float e = 1e-4f) { return std::fabs(a - b) <= e; }
bool same(const Buzz& b, float amp, float hold, float fade) { return near(b.amp, amp) && near(b.hold, hold) && near(b.fade, fade); }
float deg(float a[2], float b[2]) {
    const float d = (a[0] * b[0] + a[1] * b[1]) / (std::hypot(a[0], a[1]) * std::hypot(b[0], b[1]));
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, d))) * 57.29578f;
}

void weight_and_stop() {
    check(tier_of(1.0f, false) == kLight && tier_of(2.5f, false) == kMedium && tier_of(3.2f, false) == kHard &&
              tier_of(0.0f, true) == kHeavy && tier_of(NAN, false) == kLight,
          "tiers: light < 2.2 m/s <= medium < 3.2 m/s <= hard; heavy (circle, counter) whatever its speed");
    check(stop_ms(kLight) == 0 && stop_ms(kMedium) == 40 && stop_ms(kHard) == kHitStopMs && stop_ms(kHeavy) == 100,
          "hit-stop: none for a light blow, 40 / 60 (1.0.0's own) / 100 ms");
    check(stop_ms(kHeavy) <= kHitStopMostMs && stop_ms(kMedium) >= kHitStopLeastMs && kHitStopMostMs * 0.001 < kHitStopMost,
          "every length within what the ask takes and ends before the freeze's safety end");
    check(kHardSpeed == kHitStopPeak, "the hard blow is the haptics' and the hit-stop's own hard punch (3.2 m/s)");
}

void haptics() {
    check(same(landing_buzz(kLight), 0.85f, 0.09f, 0.10f) && same(landing_buzz(kMedium), 0.85f, 0.09f, 0.10f),
          "a light or medium blow lands as 1.0.0's soft one (0.85, 0.09, 0.10): nothing he felt changes");
    check(same(landing_buzz(kHard), 1.0f, 0.14f, 0.22f), "a hard blow lands as 1.0.0's hard one (1.0, 0.14, 0.22)");
    check(landing_buzz(kHeavy).hold > landing_buzz(kHard).hold && landing_buzz(kHeavy).amp <= 1.0f, "a heavy blow: longer, never over full");
    check(echo_buzz(kHeavy).amp > 0 && echo_buzz(kHeavy).amp < 0.5f && echo_buzz(kHard).amp == 0, "only a heavy blow is felt faintly in the other hand");
    const Buzz slow = contact_buzz(0.5f), fast = contact_buzz(6.0f);
    check(slow.amp >= 0.30f && fast.amp <= 0.80f && fast.amp > slow.amp && slow.hold < 0.03f, "the knock: short, firmer the faster, bounded");
    check(contact_buzz(NAN).amp == 0 && contact_buzz(-1).amp == 0, "no knock without a speed");
    check(cue_buzz(true, false).amp > 0 && cue_buzz(true, true).amp > cue_buzz(true, false).amp && cue_buzz(false, false).amp > 0 &&
              cue_buzz(false, true).amp == 0,
          "a right answer: a tick then a firmer one; a wrong one: one tap, no second");
    Flurry f;
    int given = 0;
    for (int i = 0; i < 12; i++) given += f.take(0, 10.0 + i * 0.05) ? 1 : 0;  // 20 a second
    check(given == kKnocksMost && f.merged() == 12 - kKnocksMost, "item 53: at most 5 knocks in a second a hand, the rest merged");
    check(f.take(1, 10.3), "the other hand has its own");
    check(f.take(0, 11.5), "a second later the hand knocks again");
    check(!f.take(2, 10.0) && !f.take(-1, 10.0), "no hand, no knock");
}

void gate() {
    Gate g;
    g.play_3d = g.first_person = true;
    check(allowed(g), "first person 3D play: open");
    Gate c = g;
    c.cutscene = true;
    check(!allowed(c), "never in a cutscene");
    c = g, c.qte = true;
    check(!allowed(c), "never in a QTE");
    c = g, c.menus = true;
    check(!allowed(c), "never in a menu");
    c = g, c.game_cam = true;
    check(!allowed(c), "never in the game's own shot");
    c = g, c.phone = true;
    check(!allowed(c), "never with the phone out");
    c = g, c.first_person = false;
    check(!allowed(c), "never in third person");
}

void reactions() {
    // the enemy at the origin facing the player (who stands at -y): the game's way to him (0, -1); x his right... the player's
    const float face[2] = {0, -1};
    float out[2];
    const float hook[3] = {-1.0f, 0.5f, 0.0f};  // his right hand's hook: to the left and in
    check(reaction_face(face, hook, out), "a hook turns the reaction");
    check(near(deg(const_cast<float*>(face), out), 60.0f, 0.1f), "at most 60 degrees off the game's way");
    check(out[0] > 0, "a hook from the right turns him so he is thrown to the left (he faces back against the blow)");
    const float straight[3] = {0, 1, 0};
    check(reaction_face(face, straight, out) && near(out[0], 0) && near(out[1], -1), "a straight blow: his own way (back along it)");
    const float slight[3] = {-0.3f, 1.0f, 0.0f};
    check(reaction_face(face, slight, out) && near(deg(const_cast<float*>(face), out), std::atan(0.3f) * 57.29578f, 0.1f),
          "a slight angle: turned by just that");
    const float upper[3] = {0.0f, 0.2f, 1.0f}, hammer[3] = {0.1f, 0.1f, -1.0f};
    check(!reaction_face(face, upper, out) && !reaction_face(face, hammer, out), "an uppercut or a hammer blow keeps the game's");
    const float away[3] = {0, -1, 0}, past[3] = {1.0f, -0.1f, 0.0f};
    check(!reaction_face(face, away, out) && !reaction_face(face, past, out), "a blow that does not go toward him keeps the game's");
    const float far_way[2] = {0, -5};
    check(reaction_face(far_way, hook, out) && near(std::hypot(out[0], out[1]), 5.0f, 1e-3f), "the game's way's length kept");
    const float none[2] = {0, 0}, bad[2] = {NAN, 1};
    check(!reaction_face(none, hook, out) && !reaction_face(bad, hook, out), "no way, no turn");
    // the same in another up axis (up = 1, y: the level plane (z, x); up = 2, z: (x, y))
    float oy[3], oz[3];
    const float way_y_up[3] = {0.0f, 0.2f, -1.0f};  // level (z, x) = (-1, 0)
    const float blow_y_up[3] = {0.5f, 0.0f, 1.0f};  // toward him, across: level (1, 0.5)
    check(reaction_way(way_y_up, blow_y_up, 1, oy) && near(oy[1], 0.2f) && std::fabs(oy[0]) > 0.3f,
          "y up: turned in the level plane, the up part kept");
    const float way_z_up[3] = {0.0f, -1.0f, 0.2f}, blow_z_up[3] = {-1.0f, 0.5f, 0.0f};
    check(reaction_way(way_z_up, blow_z_up, 2, oz) && near(oz[2], 0.2f) && oz[0] > 0, "z up: the hook's turn");
    check(!reaction_way(way_z_up, blow_z_up, 3, oz) && !reaction_way(way_z_up, blow_z_up, -1, oz), "no such up axis: the game's");
    const float to[2] = {0, -3}, off[2] = {1, -0.2f};
    check(toward(face, to) && !toward(off, to) && !toward(none, to), "the game's way is the one to the player (or it is left alone)");
}

void sparks() {
    check(dummy_for(kPartChest, 0.10f, 0) == kDummyLeft && dummy_for(kPartChest, -0.10f, 1) == kDummyRight,
          "the chest: the side met (the player's right is his left)");
    check(dummy_for(kPartHead, 0.0f, 1) == kDummyLeft && dummy_for(kPartHead, 0.01f, 0) == kDummyRight,
          "near the middle: the side the hand came from");
    check(dummy_for(kPartStomach, 0.2f, 1) == kDummyBelly && dummy_for(kPartLegLeft, 0, 0) == kDummyBelly, "low: the belly");
    check(dummy_for(kPartArmLeft, 0, 1) == kDummyLeft && dummy_for(kPartArmRight, 0, 0) == kDummyRight, "an arm: its side");
    check(dummy_for(kPartNone, 0, 1) == kDummyNone, "nowhere: none");
    check(dummy_by_hand(1, 0) == kDummyLeft && dummy_by_hand(0, 0) == kDummyRight && dummy_by_hand(1, 0.8f) == kDummyBelly &&
              dummy_by_hand(-1, 0) == kDummyNone,
          "without a touch: his right hand's blow on the enemy's left, a low one the belly");
    char out[160];
    check(redirect("f-dummy_hurtpoint_belly-spark-ground_fight_hit_a", kDummyLeft, out, sizeof out) &&
              std::strcmp(out, "f-dummy_hurtpoint_leftchest-spark-ground_fight_hit_a") == 0,
          "the game's spark moved to the side met (as the player gets it, past its E_)");
    check(redirect("E_f-dummy_hurtpoint_rightchest-spark-x_y_shield", kDummyBelly, out, sizeof out) &&
              std::strcmp(out, "E_f-dummy_hurtpoint_belly-spark-x_y_shield") == 0,
          "with its E_ and a suffix (_shield): the rest as it was");
    check(redirect("f-dummy_hurtpoint_belly-bdae-vfx_a", kDummyRight, out, sizeof out) &&
              std::strcmp(out, "f-dummy_hurtpoint_rightchest-bdae-vfx_a") == 0,
          "a .bdae hit effect too");
    check(!redirect("f-Bip001_Head-spark-x", kDummyLeft, out, sizeof out) && !redirect("nothing", kDummyLeft, out, sizeof out) &&
              !redirect("f-dummy_hurtpoint_belly-loop-x", kDummyLeft, out, sizeof out),
          "anything else: left as the game made it");
    check(!redirect("f-dummy_hurtpoint_belly-spark-x", kDummyNone, out, sizeof out) &&
              !redirect("f-dummy_hurtpoint_belly-spark-x", kDummyLeft, out, 20) && !redirect(nullptr, kDummyLeft, out, sizeof out),
          "no side, no room, no string: left alone");
    // the flash, in the game's grammar: 4 parts split by '-', the flag f, a hurt point, bdae, a file name with no '-'
    for (int b = kBurstHit; b <= kBurstBad; b++) {
        for (int d = kDummyNone; d <= kDummyRight; d++) {
            check(burst_event(b, d, out, sizeof out), "the flash's event made");
            int dashes = 0;
            for (const char* c = out; *c; c++) dashes += *c == '-' ? 1 : 0;
            check(dashes == 3 && std::strncmp(out, "f-dummy_hurtpoint_", 18) == 0 && std::strstr(out, "-bdae-vfx_") != nullptr &&
                      std::strstr(out, "E_") == nullptr && std::strstr(out, ".bdae") == nullptr,
                  "\"f-<hurt point>-bdae-<file>\": no E_ (the player gets it past that), no .bdae (the player adds it)");
        }
    }
    check(burst_event(kBurstHit, kDummyLeft, out, sizeof out) &&
              std::strcmp(out, "f-dummy_hurtpoint_leftchest-bdae-vfx_ground_fight_ha01_shield_enemy_hit") == 0,
          "a hard blow: the game's own impact burst on the side met");
    check(!burst_event(kBurstNone, kDummyLeft, out, sizeof out) && !burst_event(kBurstHit, kDummyLeft, out, 10), "none, or no room");
    check(burst_for(kMedium, false, false, false) == kBurstNone && burst_for(kHard, false, false, false) == kBurstHit &&
              burst_for(kLight, true, false, false) == kBurstGood && burst_for(kHard, false, true, true) == kBurstGood &&
              burst_for(kHard, true, true, false) == kBurstBad,
          "the flash: a prompt's answer first, then a circle, then a hard or heavy blow; a medium one none");
}

void stroke_way() {
    StrokeWay w;
    double t = 0;
    Vec3 p{0, 1.2f, 0};
    for (int i = 0; i < 20; i++, t += 1.0 / 72) {  // still
        w.frame(1, p, true, t);
    }
    Vec3 way;
    check(!w.way(1, t, 0.3, way), "a still hand: no stroke");
    const double punch_from = t;
    for (int i = 0; i < 12; i++, t += 1.0 / 72) {  // a punch: forward (-z) and a little left at 3.5 m/s
        p = p + Vec3{-0.01f, 0.0f, -3.5f / 72};
        w.frame(1, p, true, t);
    }
    const double punched = t;
    for (int i = 0; i < 40; i++, t += 1.0 / 72) {  // back slowly
        p = p + Vec3{0.0f, 0.0f, 0.6f / 72};
        w.frame(1, p, true, t);
    }
    float speed = 0;
    check(w.way(1, punched + 0.15, 0.35, way, &speed) && way.z < -0.97f && way.x < 0 && near(speed, 3.57f, 0.1f),
          "the stroke's way at its fastest, around the punch");
    check(!w.way(0, punched, 0.35, way), "the other hand made none");
    check(!w.way(1, t, 0.2, way), "the slow way back is no stroke");
    (void)punch_from;
    w.frame(1, Vec3{NAN, 0, 0}, true, t);
    w.frame(1, p, false, t + 0.01);
    check(w.way(1, punched + 0.15, 0.35, way), "a lost frame keeps what was seen");
}

void blows() {
    BlowIn in;
    in.now = 20.0;
    in.hand = 1;
    in.thrown = 19.8;
    in.peak = 2.5f;
    in.way_known = true;
    in.way = Vec3{0, 0, -1};
    check(!arm_blow(in).on, "the gate shut (or every option off): no blow");
    in.allowed = true;
    Blow b = arm_blow(in);
    check(b.on && b.hand == 1 && b.tier == kMedium && b.dummy == kDummyLeft && b.burst == kBurstNone && !b.heavy && b.way_known,
          "a firm punch on its way: medium, the enemy's left side, no flash");
    in.peak = 3.6f;
    b = arm_blow(in);
    check(b.tier == kHard && b.burst == kBurstHit, "a hard one: its flash");
    in.thrown = 19.1;
    check(!arm_blow(in).on, "a punch 0.9 s old: no blow (the next landing is not its)");
    in.thrown = 19.8;
    in.way = Vec3{0, -0.9f, -0.3f};
    check(arm_blow(in).dummy == kDummyBelly, "a low blow: the belly");
    in.way = Vec3{0, 0, -1};
    // his fist met the body (cin's contact): its way, place and speed
    in.touch.on = true;
    in.touch.hand = 0;
    in.touch.by = kByTouch;
    in.touch.part = kPartChest;
    in.touch.normal = Vec3{-1, 0, 0};  // the player's left side of him: his right chest
    in.touch.dir = Vec3{0.6f, 0, -0.8f};
    in.touch.speed = 2.0f;
    in.touch.enemy = 7;
    in.touch_at = 19.95;
    b = arm_blow(in);
    check(b.on && b.hand == 0 && b.touched && b.dummy == kDummyRight && near(b.way.x, 0.6f) && b.enemy == 7 && b.tier == kLight,
          "a touch: the hand that touched, the side it met, the fist's way there, its own speed");
    in.touch.is_circle = true;
    b = arm_blow(in);
    check(b.heavy && b.circle && b.tier == kHeavy && b.burst == kBurstGood, "a strike circle met: heavy, the game's success flash");
    in.touch.is_circle = false;
    in.touch_at = 19.5;
    b = arm_blow(in);
    check(b.on && b.hand == 1 && !b.touched, "a touch 0.5 s old is not this blow's");
    in.cue.on = true;
    in.cue.kind = kCueCounter;
    in.cue.ok = true;
    in.cue_at = 19.9;
    b = arm_blow(in);
    check(b.heavy && b.burst == kBurstGood, "a counter answered right: heavy, the success flash");
    in.cue.ok = false;
    in.cue.kind = kCueArrow;
    b = arm_blow(in);
    check(!b.heavy && b.burst == kBurstBad, "an arrow answered the wrong way: the fail flash, not heavy");
    in.cue_at = 19.3;
    check(arm_blow(in).burst == kBurstHit, "an answer 0.7 s old is not this blow's");
}

void fist_stop() {
    FistStop s;
    const Vec3 point{0, 1.3f, -0.50f}, out_of_him{0, 0, 1};
    check(!s.active(0) && quest::length(s.offset(point, 0)) == 0, "nothing until his fist meets a body");
    s.begin(point, out_of_him, 3.0f, 10.0);
    const Vec3 real{0, 1.3f, -0.55f};  // the real grip 5 cm past the surface
    const Vec3 off = s.offset(real, 10.0);
    const float drawn_z = real.z + off.z;
    check(off.z > 0 && near(drawn_z, point.z + contact::kFist + (kKickLeast + kKickPerSpeed * 3.0f), 1e-3f),
          "the drawn fist on the surface (its size in front of it) and kicked back a little");
    check(near(s.offset(real, 10.0 + kStopHold * 0.5).z, off.z, 0.02f) && s.weight(10.0 + kStopHold * 0.5) == 1,
          "held there for a few frames");
    const float mid = s.weight(10.0 + kStopHold + kStopEase * 0.5);
    check(mid > 0.2f && mid < 0.8f, "then eased back");
    check(quest::length(s.offset(real, 10.0 + kStopHold + kStopEase + 0.01)) == 0 && !s.active(10.3), "then gone: his own hand");
    s.begin(point, out_of_him, 3.0f, 20.0);
    check(quest::length(s.offset(Vec3{0, 1.3f, -1.5f}, 20.0)) <= kStopMost + 1e-5f, "a hand a metre through: at most 20 cm");
    const Vec3 outside{0, 1.3f, -0.20f};
    check(s.offset(outside, 20.0).z >= 0 && s.offset(outside, 20.0).z < kKickMost + 1e-4f, "a hand already out: only the kick");
    s.clear();
    check(quest::length(s.offset(real, 20.01)) == 0, "cleared (the gate shut): his own hand at once");
    s.begin(point, Vec3{0, 0, 0}, 3.0f, 30.0);
    check(!s.active(30.0), "no way out of the body: no stop");
    s.begin(Vec3{NAN, 0, 0}, out_of_him, 3.0f, 30.0);
    check(!s.active(30.0), "no place: no stop");
}

void hit_stop_ask() {
    HitStopPunches a;
    PunchNow p;
    p.on = true;
    p.landed = true;
    p.hand = 1;
    p.thrown = 9.9;
    p.peak = 2.5f;
    check(!a.frame(p, 10.0), "1.0.0's ask by default: a firm blow freezes nothing");
    HitStopPunches b;
    p.least = kMediumSpeed;
    check(b.frame(p, 10.0), "combat_impact: a firm blow asks");
    HitStopPunches c;
    p.least = kHitStopPeak;
    p.peak = 0.5f;
    p.heavy = true;
    check(c.frame(p, 10.0), "a heavy blow asks whatever its speed");
    HitStop s;
    SlowNow g;
    g.ms = 100;
    g.factor = kHitStopFactor;
    s.began(g, 10.0, 100);
    check(s.on() && s.running(SlowNow{90, 0, kHitStopFactor, 0.2f}), "a 100 ms one is the port's");
    HitStop t;
    g.ms = kHitStopMs;
    t.began(g, 10.0);
    check(t.on(), "1.0.0's 60 ms by default");
    HitStop u;
    u.began(g, 10.0, 100);
    check(!u.on(), "the game holding another length: not the port's");
}

}  // namespace

int main() {
    weight_and_stop();
    haptics();
    gate();
    reactions();
    sparks();
    stroke_way();
    blows();
    fist_stop();
    hit_stop_ask();
    std::printf("combat_feel_test: %d of %d checks hold\n", g_run - g_failed, g_run);
    return g_failed == 0 ? 0 : 1;
}
