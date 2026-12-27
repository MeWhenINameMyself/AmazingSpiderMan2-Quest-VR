// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.4 Physics swinging, the swing itself (the owner: "shouldnt really feel like a reel but more like actual swinging,
// like SpidyVR: if you just hold on to it momentum takes you up, if you yank strong you web zip, you can grab the web to
// pull yourself up with either hand"). His speed is the port's: gravity, and ropes that only pull.
// 0.6.8 the zip in the air is a burst of speed along his swing, the web still held (zip_boost, zip_begin), on a strong
// deliberate yank only (Yank).
//   - a rope is a one-sided limit on how far the hand that holds it may be from where the web sticks: past it, only the
//     part of his speed going away from there is taken. What goes along the arc stays: down, through, up the other side.
//   - it stays taut: where he comes nearer, the rope is that much shorter from then on; what his own hand made slack by
//     reaching along it is kept for the hand to draw back first.
//   - it is held in a HAND: the hand drawn back along it moves him as far and as fast as the hand moves. Nothing winds in.
//   - a hand a little higher on the same rope bears him alone: hand over hand.
//   - coming down near the street on a web he skims it: the fall is turned along the ground, its speed kept.
// After SpidyVR (GPL-3.0, IlyaMez: swing.cpp, the tension-only rope, the hand's pull, the yank, the skim) and Jamie Fristrom's
// account of Spider-Man 2 (2004): a tether is the inside of a sphere, take the slack in, let nothing canned eat momentum.
// Pure functions (tests/swing_test.cpp): metres, metres a second, the game's world; swing_drive.cpp drives the game with it.
#pragma once
#include <algorithm>
#include <cmath>

#include "xr.h"

namespace tvr {

struct SwingTuning {
    float fall = 17.0f;        // gravity going down (m/s2): the classic Spider-Man games' weight, not the earth's
    float rise = 13.0f;        // ... and going up on a web: a swing gains a little each time ("Boosted")
    float steer = 4.0f;        // the stick (m/s2, level): turns a swing, hardly speeds it
    float most = 45.0f;        // the fastest he goes (the game's own swing: 55)
    float ground_turn = 24.0f; // how hard a fall is turned along the street (m/s2)
    float ground_clear = 1.1f; // ... so that his feet pass this far over it
    // 1.0.1 (item 56 again, the owner: "people may wanna keep momentum from the zips ... leave the default as something that
    // maintains momentum as naturally as possible"): options swing_keep, swing_drag (Kept momentum, below). Off: `most` cuts
    bool keep = false;
    float drag = 1.0f;
};
// 1.0.1 Kept momentum (SwingTuning.keep). Up to 1.0.0 `most` was a wall: all he had past it was gone in one step as a web
// caught (after a zip 57 -> 45 m/s, two hands 65 -> 45), and at the bottom of every deep swing. Now nothing cuts what a zip
// or a fall gave him. SwingState.kept is his natural energy, as the speed (squared) it is worth at the height he is at: all
// he has as the web catches; a drop adds to it and a climb takes from it as gravity does (`fall` both ways: the swing's own
// gain, `rise`, never does); a zip adds what it gives; it is never more than he has (a wall, the rope's jerk). Past `most`
// he goes as fast as that is worth, and the air takes it back: kAirDrag x (v2 - most2) m/s a second (a falling man's own:
// 55 m/s at 1 g), times swing_drag. kKeepOver past `most` is the end (kKeepMost: what the world bears, as swing_speed 1.6 has
// it with both hands' zip). The gain of the swings alone still ends at `most`, but for the drop of the very longest webs (90
// to 100 m: 55 m/s at the bottom). (rev_mom) The end is an end to
// what he gains, never a cut: who comes faster (a dive from a tower) is slowed by the air there, at drag 0 too.
constexpr float kAirDrag = 0.003f;   // 1/m
constexpr float kKeepOver = 30.0f;   // m/s
constexpr float kKeepMost = 95.0f;   // m/s
constexpr float kKeepZipAgain = 0.3f;  // seconds: a zip that grows with its pull (ZipGrow) is the same zip for this long
inline float keep_ceiling(float most) { return std::max(most, std::min(most + kKeepOver, kKeepMost)); }
// 1.0.1 (item 64, a player: "a strength slider to make the yank stronger for swinging and web zips"): the option zip_strength
// was there, 0.5 to 2, but at speed it did next to nothing: every zip stopped kZipOverMost (12, both hands 20) past his top
// speed whatever its size (45 m/s, one hand: x1 54.9, x2 57.0). Past 1 those bounds, the end of kept momentum and the wall
// launch's grow with it (kZipStrengthMost: 3 at the most), the end still never past kKeepMost, what the city bears; to 1.0
// all is as it was, to the bit.
constexpr float kZipStrengthMost = 3.0f;
inline float zip_strength_ok(float s) { return std::isfinite(s) ? std::clamp(s, 0.5f, kZipStrengthMost) : 1.0f; }
inline float zip_big(float strength) { return std::max(1.0f, zip_strength_ok(strength)); }
// what a zip may take him to past his top speed: `over` as grown, the sum held to kKeepMost (or to what 1.0 allows, if more)
inline float zip_end(float most, float over, float base) { return over > base ? std::min(most + over, std::max(kKeepMost, most + base)) : most + over; }
inline float keep_ceiling(float most, float big) {
    return big > 1 ? std::max(most, std::min(most + kKeepOver * std::min(big, kZipStrengthMost), kKeepMost)) : keep_ceiling(most);
}
inline SwingTuning swing_tuning(bool boosted) {
    SwingTuning t;
    if (!boosted) t.fall = t.rise = 13.0f;  // "Real": as high as he came from, no higher
    return t;
}
// 0.6.5 the owner's options for 0.6.5 ("more weight, more speed"): `weight` (option swing_weight, 1 the 0.6.4 swing) is
// how heavy he hangs: gravity on the web times it, so he falls faster, swings through harder and turns the street sooner;
// `speed` (option swing_speed) is how much each swing gains and the fastest he goes: the gain (fall over rise) and the
// top speed times it. Both 0.5..2 (the options' range is narrower).
inline SwingTuning swing_tuning(bool boosted, float weight, float speed) {
    SwingTuning t = swing_tuning(boosted);
    weight = std::isfinite(weight) ? std::clamp(weight, 0.5f, 2.0f) : 1.0f;
    speed = std::isfinite(speed) ? std::clamp(speed, 0.5f, 2.0f) : 1.0f;
    const float gain = t.fall - t.rise;  // (Real: none, and none added: as high as he came from)
    t.fall *= weight;
    t.rise = std::max(t.fall * 0.5f, t.fall - gain * weight * speed);
    t.ground_turn *= std::max(1.0f, weight);
    t.most *= speed;
    t.steer *= std::sqrt(speed);
    return t;
}

constexpr float kRopeLeast = 1.2f;       // metres: no rope is shorter
constexpr float kRopeGive = 0.08f;       // it is drawn taut again only past this (no ratchet from the steps' own error)
constexpr float kHandSlack = 0.8f;       // the most a hand's reach leaves slack
constexpr float kHandFastest = 8.0f;     // m/s a hand pulls him at most
// 0.6.8 the yank (the owner, 0.6.7: "whenever I pull the web, it's too sensitive ... I should be able to just like shoot a
// web and swing and like move my arm, gently with the web ... Only if I do like a strong yank, an actual proper strong
// yank, should I then go ahead and zip"). Up to 0.6.7 a yank was 1.7 m/s over 0.14 m in 0.25 s, from 0.06 s after the
// catch, every 0.8 s on the same web (logs 13/14: a hand that hauled 2.1 m/s at most zipped twice in 10 s; nearly every
// ride had one). Now it is a stroke of the hand itself straight back along its web, fast and far: a quarter metre in a
// blink. SpidyVR (GPL-3.0, IlyaMez, swing.cpp): 1.3 m/s over 0.14 m, but ONCE a web, only the hand that bears him, never
// with both hands on one strand: the same here.
constexpr float kYankSpeed = 3.0f;       // a yank: the hand back along its web this fast at its peak (0.6.7: 1.7) ...
constexpr float kYankShort = 0.16f;      // 1.0.1 (M2, option quick_webs): a zip's pull with short pulls, as fast as ever
constexpr float kYankTravel = 0.22f;     // ... this far (0.14) ...
constexpr float kYankWithin = 0.22f;     // ... within this (0.25) ...
constexpr float kYankStraight = 0.6f;    // ... most of the hand's motion along the web (a hand moved across it is none) ...
constexpr float kYankOwn = 0.5f;         // ... and the hand's own, in the room (not the head rising off a still hand)
// 0.6.10 (the owner, 0.6.9: the web zip in the air "not as responsive, say, as like off the floor"): 0.6.9 counted nothing
// in a web's first 0.25 s, so the air's shoot-and-yank (he falls: he yanks the moment it catches) lost its first part and
// zipped late or not at all (log 18: 4 of 7 air zips fired 0.28-0.42 s after the catch, a pull already under way). Now a
// pull BEGUN in a web's first kYankBrace is the brace as it catches and never a yank (Yank.step `from`); one begun after it
// counts from its own start. The thresholds above are unchanged: gentle arm motion with a swing never zips.
constexpr float kYankBrace = 0.12f;      // seconds: a pull begun this soon after its web caught is no yank (0.6.9: 0.25 s
                                         // in which nothing counted; 0.6.7: 0.06)
constexpr float kYankRest = 0.8f;        // seconds before that hand yanks again (0.6.10: on the same web only: each web
                                         // zips once, so a NEW web zips at once, as a chain in the air needs)
constexpr float kZipPerYank = 3.8f;      // the 0.6.4 zip (0.6.8: on his feet or a wall only): this times the hand's speed ...
constexpr float kZipLeast = 7.0f;
constexpr float kZipMost = 16.0f;        // ... m/s toward where the web sticks
// 0.6.8 the web zip in the air (the owner, 0.6.7: "it's almost like it's a grapple shot pulling itself in. This is not a
// grapple shot ... Spidey VR, for example, you web zip, it just gives you an extra little boost in speed and then you
// stick on the web momentum"). Up to 0.6.7 a yank in the air threw him at where the web sticks (on a building, the
// launch: 38 m/s up and over it, logs 13/14 every time). Now it is a burst of speed along his swing, the web still held:
constexpr float kBoostPerYank = 2.0f;    // this times the yank's peak (m/s) ...
constexpr float kBoostLeast = 5.0f;
constexpr float kBoostMost = 10.0f;      // ... m/s along his swing (times the option zip_strength) ...
constexpr float kZipBurst = 0.15f;       // ... given over this long (a pull, then the speed) ...
// 0.6.10 ... but its most at once (the owner: "not as responsive ... as off the floor": the zip off the floor is given in
// one step; 0.6.9's air zip came over kZipBurst, ~18% of it in the game's first 36 fps frame): this share in its first step
constexpr float kZipKick = 0.6f;
constexpr float kZipOverTogether = 20.0f;  // 1.0.1 (item 56) ... both hands' ...
constexpr float kZipOverMost = 12.0f;    // ... past his top speed by its size, this much at most, for a moment ...
constexpr float kZipOverFade = 4.0f;     // ... which fades back at this many m/s a second
constexpr float kZipAlongLeast = 3.0f;   // m/s round where the web sticks: slower than this, the way he looks leads

// One hand's hold on a web this step.
struct RopeHold {
    bool on = false;
    int id = 0;          // another hold (a new web, or taken again elsewhere): another number
    quest::Vec3 anchor;  // where it sticks
    quest::Vec3 hand;    // the hand, from the point of him the game moves
    quest::Vec3 turned;  // 1.0.1 (rev_move): of its way so far, what a snap turn, a recentre or a flip carried it (metres, summed)
};

struct SwingIn {
    RopeHold hold[2];
    quest::Vec3 up{0, 0, 1};
    quest::Vec3 steer;        // level, 0..1
    float height = NAN;       // his feet over what is under him (not finite: nothing near)
    bool wall = false;
    quest::Vec3 wall_out;     // away from it, unit
};

struct SwingState {
    quest::Vec3 v;            // his speed
    quest::Vec3 move;         // ... and what to move him at for this step (the ropes' corrections with it)
    float length[2] = {0, 0}; // each hold's rope
    float slack[2] = {0, 0};  // what that hand's reach left loose
    float loose[2] = {0, 0};  // how far from taut it is now (metres)
    float pull[2] = {0, 0};   // how hard it pulled this step (m/s2)
    bool skimming = false;
    int id[2] = {0, 0};
    quest::Vec3 hand[2];
    quest::Vec3 turned[2];    // 1.0.1 RopeHold.turned as this hold was taken
    // 0.6.8 a web zip under way (zip_begin): the speed still to give (m/s, along his swing), how fast it is given (m/s a
    // second), and how far past the top speed it may take him for now (m/s, fading once it is given)
    quest::Vec3 zip;
    float zip_rate = 0;
    float over = 0;
    float big = 1;            // 1.0.1 (item 64) zip_big of the option zip_strength: how much its bounds grow
    float kick = 0;           // 0.6.10 of `zip`, m/s to give at once in the next step (kZipKick)
    // 1.0.1 Kept momentum (SwingTuning.keep): his natural energy (m2/s2, v squared at this height; < 0: not begun), his speed
    // as the last step left it, the speed the zip under way goes past, and how long ago it had given all
    float kept = -1;
    float left_v2 = 0;
    float zip_from = 0;
    float zip_ago = 1e3f;
};

namespace swing_detail {
inline float dot(const quest::Vec3& a, const quest::Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline quest::Vec3 unit(const quest::Vec3& a) {
    const float l = quest::length(a);
    return l > 1e-5f ? a * (1.0f / l) : quest::Vec3{0, 0, 0};
}
inline bool finite(const quest::Vec3& a) { return std::isfinite(a.x + a.y + a.z); }
}  // namespace swing_detail

// `at`: the point of him the game moves. One step of the game (`dt` seconds), in pieces of 1/240 s at most.
inline void swing_step(SwingState& s, quest::Vec3 at, const SwingIn& in, const SwingTuning& t, float dt) {
    using namespace swing_detail;
    using quest::Vec3;
    s.pull[0] = s.pull[1] = 0;
    s.skimming = false;
    if (!(dt > 1e-5f) || !finite(at) || !finite(s.v)) {
        s.move = finite(s.v) ? s.v : Vec3{0, 0, 0};
        return;
    }
    dt = std::min(dt, 0.1f);
    Vec3 from[2], rate[2];
    for (int h = 0; h < 2; h++) {
        const RopeHold& r = in.hold[h];
        if (!r.on) {
            s.id[h] = 0;
            s.loose[h] = s.length[h] = s.slack[h] = 0;
            continue;
        }
        if (s.id[h] != r.id) {  // taken hold of: as long as it is now
            s.id[h] = r.id;
            s.hand[h] = r.hand;
            s.turned[h] = r.turned;
            s.slack[h] = 0;
            s.length[h] = std::max(kRopeLeast, quest::length(r.anchor - at - r.hand));
        }
        // 1.0.1 (rev_move): the room turned at once about his head (RopeHold.turned): his arm pulled nothing, so the rope goes
        // on from where he held it, and only what the arm itself does since moves him (up to 1.0.0 the hand's jump was a pull
        // of up to kHandFastest: over 1.7 m/s one snap turn in ten). No such turn on this web: the hand itself, to the bit
        const Vec3 by = r.turned - s.turned[h];
        const Vec3 mine = finite(by) ? r.hand - by : r.hand;
        from[h] = s.hand[h];
        Vec3 d = mine - s.hand[h];
        const float far = quest::length(d);
        if (far > kHandFastest * dt) d = d * (kHandFastest * dt / far);  // (a jump of the tracking pulls nobody across town)
        rate[h] = d * (1.0f / dt);
        s.hand[h] = mine;
        if (far > 0.5f) from[h] = mine - d;
    }
    const int n = std::clamp(static_cast<int>(std::ceil(dt * 240.0f)), 1, 24);
    const float st = dt / static_cast<float>(n);
    const Vec3 start = at;
    float height = in.height;
    if (t.keep) {  // 1.0.1 Kept momentum: all he has as the web catches; what the last step's end did not know of (a zip off
                   // the ground, a throw) is his as well
        const float v2 = dot(s.v, s.v);
        s.kept = s.kept < 0 ? v2 : s.kept + std::max(0.0f, v2 - s.left_v2);
    } else {
        s.kept = -1;  // (rev_mom: switched on again on this web: all he has then)
    }
    const float ceiling = t.keep ? keep_ceiling(t.most, s.big) : t.most;
    float cap_now = zip_end(t.most, s.over, kZipOverTogether);  // (1.0.1 item 64: held to what the city bears)
    bool hung = false;  // a web that sticks above him is in a hand
    for (int h = 0; h < 2; h++) hung = hung || (in.hold[h].on && dot(in.hold[h].anchor - at, in.up) > 1.0f);
    for (int i = 0; i < n; i++) {
        const float climb = dot(s.v, in.up);
        const float had = quest::length(s.v);
        s.v = s.v - in.up * ((climb > 0 && hung ? t.rise : t.fall) * st);
        const float rises = dot(s.v, in.up) * st;  // 1.0.1 Kept momentum: the height this piece takes him, credited before the cut
        if (t.keep) s.kept = std::max(0.0f, s.kept - 2.0f * t.fall * rises);
        // the stick: across his way it turns him; along it, it helps only a slow swing
        const float speed = quest::length(s.v);
        s.v = s.v + in.steer * (t.steer * st);
        if (speed > 18.0f) {
            const float now = quest::length(s.v);
            if (now > speed && dot(in.steer, in.steer) > 1e-4f) s.v = s.v * (speed / now);
        }
        // 0.6.8 a web zip under way: its speed given along his swing as it turns (its part toward or away from where a web
        // sticks taken out: never a reel, nothing for the rope to take), past the top speed for a moment if need be
        const bool zips = s.zip_rate > 0 || s.kick > 0;
        if (t.keep) {
            if (zips && s.zip_ago > kKeepZipAgain) s.zip_from = std::max(t.most, speed);  // (a new one: past what he has)
            s.zip_ago = zips ? 0.0f : s.zip_ago + st;
            if (s.zip_ago > kKeepZipAgain) s.over = 0;  // (it is given: his, in `kept`)
        }
        if (zips) {
            const float left = quest::length(s.zip);
            Vec3 way = left > 1e-4f ? s.zip * (1.0f / left) : Vec3{0, 0, 0};
            Vec3 along = way;
            for (int h = 0; h < 2; h++) {
                if (!in.hold[h].on) continue;
                const Vec3 r = unit(in.hold[h].anchor - at - s.hand[h]);
                along = along - r * dot(along, r);
            }
            const float al = quest::length(along);
            if (al > 0.3f) way = along * (1.0f / al);
            const float give = std::min(left, s.zip_rate * st + s.kick);  // (0.6.10 the kick: in this step, at once)
            s.kick = 0;
            s.v = s.v + way * give;
            if (left - give > 1e-3f && finite(s.zip)) s.zip = s.zip * ((left - give) / left);
            else s.zip = Vec3{0, 0, 0}, s.zip_rate = 0;
        } else if (s.over > 0 && !t.keep) {
            s.over = std::max(0.0f, s.over - kZipOverFade * st);
        }
        float most = zip_end(t.most, s.over, kZipOverTogether);
        const float fast = quest::length(s.v);
        if (t.keep) {
            const float top2 = t.most * t.most;
            if (s.kept > top2) {  // the air's
                s.kept -= (s.kept - top2) * std::min(1.0f, 2.0f * kAirDrag * t.drag * std::sqrt(s.kept) * st);
            }
            most = s.kept > top2 ? std::sqrt(s.kept) : t.most;
            if (zips) {
                most = std::max(most, s.zip_from + s.over);
                s.kept = std::max(s.kept, std::min(fast, most) * std::min(fast, most));
            }
            // (rev_mom: past the end already: the air takes it, not the web's catch: 90 -> 75 m/s in one step)
            const float air = had > ceiling ? kAirDrag * std::max(1.0f, t.drag) * (had * had - top2) * st : 0.0f;
            most = std::min(most, std::max(ceiling, had - air));
        }
        cap_now = most;
        if (fast > most) s.v = s.v * (most / fast);
        // the street: the fall turned along it in good time
        const float down = -dot(s.v, in.up);
        if (hung && std::isfinite(height) && down > 0) {
            const float room = height - t.ground_clear;
            if (room <= down * down / (2.0f * t.ground_turn) + down * st) {
                const float keep = quest::length(s.v);
                const float less = room <= 0 ? down : std::min(down, std::max(t.ground_turn, down * down /
                                                                              (2.0f * std::max(room, 0.05f))) * st + t.fall * st);
                Vec3 level = s.v + in.up * down;
                const float lv = quest::length(level);
                const float left = down - less;
                const float want = std::sqrt(std::max(0.0f, keep * keep - left * left));
                if (lv > 0.5f) level = level * (want / lv);
                s.v = level - in.up * left;
                s.skimming = true;
            }
        }
        if (in.wall) {
            const float into = dot(s.v, in.wall_out);
            if (into < 0) s.v = s.v - in.wall_out * into;
        }
        const Vec3 was = at;
        at = at + s.v * st;
        if (std::isfinite(height)) height += dot(s.v, in.up) * st;
        const float u = static_cast<float>(i + 1) / static_cast<float>(n);
        for (int round = 0; round < 2; round++) {
            for (int h = 0; h < 2; h++) {
                const RopeHold& r = in.hold[h];
                if (!r.on) continue;
                const Vec3 hand = at + from[h] + rate[h] * (dt * u);
                const Vec3 d = r.anchor - hand;
                const float span = quest::length(d);
                if (!(span > 0.05f)) continue;
                const Vec3 way = d * (1.0f / span);
                const float reach = dot(rate[h], way);  // the hand along it: toward where it sticks, or drawn back
                if (round == 0) {
                    s.slack[h] = std::clamp(s.slack[h] + reach * st, 0.0f, kHandSlack);
                    s.length[h] = std::min(s.length[h], std::max(kRopeLeast, span + s.slack[h] + kRopeGive));
                }
                s.loose[h] = s.length[h] - span;
                if (s.loose[h] > 0) continue;
                at = at + way * std::min(-s.loose[h], (kHandFastest + (t.keep ? cap_now : t.most)) * st);
                const float out = -dot(s.v + rate[h], way);
                if (out > 0) {
                    s.v = s.v + way * out;
                    s.pull[h] += out / dt;
                }
                s.loose[h] = 0;
            }
        }
        if (t.keep) {  // what the height he won or lost is worth, and never more than he has
            s.kept = std::clamp(s.kept - 2.0f * t.fall * (dot(at - was, in.up) - rises), 0.0f, dot(s.v, s.v) + 1e-3f);
        }
    }
    s.left_v2 = dot(s.v, s.v);
    s.move = (at - start) * (1.0f / dt);
    const float m = quest::length(s.move), cap = (t.keep ? cap_now : zip_end(t.most, s.over, kZipOverTogether)) * 1.3f;
    if (!finite(s.move)) s.move = s.v;
    else if (m > cap) s.move = s.move * (cap / m);
}

// What the world did to the last step: he was to move at `asked`, he moved at `did` (m/s). A wall or a roof took a part:
// that part is gone from his speed too. Only when it lasts (3 steps): a step out of time is not a wall.
struct SwingBlock {
    int steps = 0;
    bool step(quest::Vec3& v, const quest::Vec3& asked, const quest::Vec3& did) {
        using namespace swing_detail;
        const float a = quest::length(asked), b = quest::length(did);
        if (!(a > 1.5f) || !finite(did)) return steps = 0, false;
        const bool blocked = b < 0.15f * a || dot(asked, did) < 0.95f * a * b;
        steps = blocked ? steps + 1 : 0;
        if (steps < 3) return false;
        const quest::Vec3 lost = unit(asked - did);
        const float into = dot(v, lost);
        if (into > 0) v = v - lost * into;
        return true;
    }
};

// 0.6.8 a hand on a web, this frame (m/s): `back` along it away from where it sticks, against the head (drawn toward
// him); `whole` all of its motion against the head; `own` back along it in the room (the hand itself, whatever the head
// does).
struct YankMove {
    float back = 0, whole = 0, own = 0;
};
// A strong pull back along a web that holds (one a hand): web zip. Returns the hand's peak speed the moment it is one,
// 0 otherwise. `web`: which web (0: any); one zip a web (0.6.8).
struct Yank {
    float travel = 0, peak = 0;
    double since = -10, last = -10;
    double spent = 0;            // 0.6.8 the web it last zipped on
    double begun = -10;          // 0.6.10 this pull's first frame
    void clear() { travel = peak = 0, since = -10; }
    // 0.6.10 `from`: a pull begun before this (its web's catch and kYankBrace) is the brace, no yank (yank_from)
    // 1.0.1 (item 56) `least_travel`, `least_peak`: the second hand of a two-hand zip (kYankTogether*); alone, the yank's own
    float step(const YankMove& m, double now, float dt, double web = 0, double from = -1e30, float least_travel = kYankTravel,
               float least_peak = kYankSpeed) {
        if (!std::isfinite(m.back + m.whole + m.own) || !(dt > 0) || dt > 0.1f) return clear(), 0.0f;
        const bool pulled = m.back >= 0.5f && m.back >= kYankStraight * m.whole && m.own >= kYankOwn * m.back;
        if (!pulled || now - since > kYankWithin) travel = peak = 0, since = now;
        if (!pulled) return 0.0f;
        if (travel == 0) begun = now;
        travel += m.back * dt;
        peak = std::max(peak, m.back);
        // (0.6.10: the rest between zips on the same web only, or with no web named; each web zips once)
        const bool resting = now - last < kYankRest && (web == 0 || web == spent);
        if (travel < least_travel || peak < least_peak || resting || (web != 0 && web == spent) || begun < from) return 0.0f;
        last = now;
        spent = web;
        const float p = peak;
        clear();
        return p;
    }
};
// 0.6.8 the 0.6.7 yank, for the log only: what it would have taken for a zip (the pulls that are no yank now)
struct YankBefore {
    float travel = 0, peak = 0;
    double since = -10, last = -10;
    bool step(float back, double now, float dt) {
        if (!std::isfinite(back) || !(dt > 0) || dt > 0.1f) return travel = peak = 0, since = -10, false;
        if (back < 0.5f || now - since > 0.25) travel = peak = 0, since = now;
        if (back < 0.5f) return false;
        travel += back * dt;
        peak = std::max(peak, back);
        if (travel < 0.14f || peak < 1.7f || now - last < 0.8) return false;
        last = now;
        travel = peak = 0, since = -10;
        return true;
    }
};
// 0.6.10 the time from which a pull on a web that caught at `held_at` may be a yank (Yank.step `from`)
inline double yank_from(double held_at) { return held_at + kYankBrace; }
inline float zip_speed(float yank) { return std::clamp(yank * kZipPerYank, kZipLeast, kZipMost); }
// 0.6.5 the option zip_strength (1 the 0.6.4 zip): a yank's zip, and the launch off a web stuck to something, times it
inline float zip_speed(float yank, float strength) {
    strength = zip_strength_ok(strength);
    return zip_speed(yank) * strength;
}

// 0.6.8 the web zip in the air: how much speed a yank of peak `yank` (m/s) adds along his swing, times zip_strength.
// 0.6.9 (inputs J; the owner: "web zip strength/speed should be determined by how strong you pull said hand while holding the
// web ... its good as is really, so dont break it"): up to a 5 m/s yank exactly as 0.6.8 (6 m/s at the least yank, 10 at
// 5); 0.6.8 gave every yank past 5 m/s the same 10, so a hard one felt no different from a firm one. Now the curve goes on,
// easing out, to kBoostHard (1.35 times 0.6.8's most) at a yank of kYankHard: a soft tug a short gentle zip, a hard yank a
// fast strong one, still a boost along his swing (never toward where it sticks), still under the ground zip's kZipMost.
constexpr float kYankHard = 8.0f;       // m/s: a yank this hard or harder gives the most
constexpr float kBoostHard = 13.5f;     // m/s along his swing at the most (times zip_strength)
inline float boost_speed(float yank, float strength) {
    strength = zip_strength_ok(strength);
    const float y = std::isfinite(yank) ? yank : 0.0f;
    const float firm = kBoostMost / kBoostPerYank;  // (5 m/s: 0.6.8's most)
    if (y <= firm) return std::clamp(y * kBoostPerYank, kBoostLeast, kBoostMost) * strength;
    const float k = std::clamp((y - firm) / (kYankHard - firm), 0.0f, 1.0f);
    return (kBoostMost + (kBoostHard - kBoostMost) * (1.0f - (1.0f - k) * (1.0f - k))) * strength;
}
// 0.6.9 (inputs J) the zip goes as the pull does: a yank counts the moment it is one (its peak so far: a hard yank is
// caught early in its pull, often at 3-4 m/s), and for kZipGrow after it the hand still pulling back along its web faster
// than that adds the difference (boost_speed of the faster peak, less what was given). The zip begins at once (as
// responsive as 0.6.8, never later) and ends as strong as the pull was. step: the m/s more to give now (0: none).
constexpr float kZipGrow = 0.12f;  // seconds
struct ZipGrow {
    double at = -10;
    float peak = 0, given = 0, strength = 1;
    void begin(double now, float yank, float speed, float zip_strength) {
        at = now, peak = yank, given = speed, strength = zip_strength;
    }
    void stop() { at = -10; }
    float step(double now, float back) {
        if (!(now - at >= 0.0) || now - at > kZipGrow || !std::isfinite(back) || back <= peak) return 0.0f;
        peak = back;
        const float want = boost_speed(peak, strength);
        const float more = want - given;
        if (!(more > 0.05f)) return 0.0f;
        given = want;
        return more;
    }
};
// ... and its way (`size` long; metres and m/s, the world's axes; `up` unit): along his swing round where the web
// sticks (`anchor`, from the hand that holds it at `hand`), the way he goes (`v` with its part toward or away from there
// taken out); hardly going round it (under kZipAlongLeast), the way he looks (`ahead`, level) turned along the swing, more
// the slower he goes. Never toward where it sticks: no reel. Zero if there is no way to give it.
inline quest::Vec3 zip_boost(const quest::Vec3& v, const quest::Vec3& hand, const quest::Vec3& anchor,
                             const quest::Vec3& up, const quest::Vec3& ahead, float size) {
    using namespace swing_detail;
    using quest::Vec3;
    if (!(size > 0) || !std::isfinite(size) || !finite(v) || !finite(hand) || !finite(anchor) || !finite(ahead)) {
        return Vec3{0, 0, 0};
    }
    const Vec3 r = unit(anchor - hand);
    const Vec3 round = v - r * dot(v, r);
    Vec3 look = ahead - up * dot(ahead, up);
    look = unit(look - r * dot(look, r));
    const float s = quest::length(round);
    Vec3 way = s >= kZipAlongLeast || quest::length(look) < 0.5f ? unit(round)
                                                                 : unit(unit(round) * (s / kZipAlongLeast) +
                                                                        look * (1.0f - s / kZipAlongLeast));
    if (quest::length(way) < 0.5f) {  // (still, straight under it, looking up or down: level, ahead)
        way = unit(ahead - up * dot(ahead, up));
        way = unit(way - r * dot(way, r));
    }
    return quest::length(way) > 0.5f ? way * size : Vec3{0, 0, 0};
}
// 1.0.1 (item 56, the owner: "if you are using two hands, you actually get a bigger speed boost than just one hand ... right
// now ... it'll be the exact same boost"; the cause: every zip stopped at his top speed + kZipOverMost, its size at twice
// that, so at his speeds, 40-45 m/s, the second hand's zip was clipped away): a zip by BOTH hands together (the other hand's
// fresh zip in the air within kZipTogether; a hand's own zip growing with its pull, ZipGrow, is never a second hand) goes
// past his top speed by kZipOverTogether at most, its size up to twice that, its kick at once never more than the biggest a
// one-hand zip has (zip_strength 2); the second hand's yank counts at the two-hands-as-one thresholds of the zip where he
// looks (kLookBothSpeed, kLookBothTravel: a second arm is often a little softer). One hand alone: exactly as before.
constexpr float kZipTogether = 0.15f;        // seconds
// (kZipOverTogether 20 m/s, one hand kZipOverMost 12: with kZipOverMost above)
constexpr float kZipKickTogether = 2.0f * kBoostHard;  // m/s of it that kicks at once at most (x kZipKick)
constexpr float kYankTogetherSpeed = 2.4f;   // m/s (= kLookBothSpeed)
constexpr float kYankTogetherTravel = 0.17f; // metres (= kLookBothTravel)
// 1.0.1 (move87): the stick that steers a swing: the move stick (the right one for the left-handed, as Motion::update and
// the climb have it), and none of the hand that holds the phone (`phone_hand` 0 left, 1 right, -1 none out).
inline void swing_stick(const quest::Controls& c, bool left_handed, int phone_hand, float& x, float& y) {
    x = left_handed ? c.right_x : c.left_x;
    y = left_handed ? c.right_y : c.left_y;
    if (phone_hand == (left_handed ? 1 : 0) || !std::isfinite(x) || !std::isfinite(y)) x = y = 0;
}
// ... and its start on the web (swing_step gives it over kZipBurst): `z` (m/s) added to what is still to give; past his
// top speed by its size for a moment, kZipOverMost at most (1.0.1 `together`: both hands, kZipOverTogether).
inline void zip_begin(SwingState& s, const quest::Vec3& z, bool together = false) {
    using namespace swing_detail;
    if (!finite(z) || !finite(s.zip)) return;
    const float l = quest::length(z);
    if (!(l > 0.05f)) return;
    const bool under_way = s.zip_rate > 0;  // 0.6.9 (inputs J): a zip growing with the pull (ZipGrow): its sizes add
    // 1.0.1 (item 56) a two-hand zip, or more on one while its extra lasts (never cut back): its own bounds
    const float big = std::isfinite(s.big) ? std::clamp(s.big, 1.0f, kZipStrengthMost) : 1.0f;  // 1.0.1 (item 64)
    const float one = kZipOverMost * big, both = kZipOverTogether * big;
    const float cap = 2.0f * (together || s.over > one ? both : one);
    s.zip = s.zip + z;
    const float all = quest::length(s.zip);
    if (all > cap) s.zip = s.zip * (cap / all);
    // 0.6.10 kZipKick of it at once in the next step (the start as off the floor), the rest over kZipBurst
    const float now_all = quest::length(s.zip);
    s.kick = std::min(now_all, (std::isfinite(s.kick) ? s.kick : 0.0f) + kZipKick * std::min(l, kZipKickTogether));  // (one hand's never is past it up to Yank strength 2)
    s.zip_rate = std::max(now_all - s.kick, 0.01f) / kZipBurst;
    s.over = together ? std::min(both, s.over + l)
                      : std::max(s.over, std::min(one, under_way ? s.over + l : std::max(s.over, l)));
}
// 1.0.1 Kept momentum (rev_mom): the speed he goes on with as he lets go: his, and what a zip under way still has to give;
// with `keep` never past what that zip gives on the web (let go in its burst two hands gave 72 m/s from 45, held 65: the
// next web took it up to 1.0.0, now it would be his)
inline quest::Vec3 leave_speed(const SwingState& s, const SwingTuning& t) {
    using namespace swing_detail;
    const quest::Vec3 v = s.v + (finite(s.zip) ? s.zip : quest::Vec3{0, 0, 0});
    const float l = quest::length(v);
    const float most = std::max(quest::length(s.v), std::min(s.zip_from + s.over, keep_ceiling(t.most, s.big)));
    return t.keep && l > most ? v * (most / l) : v;
}
// ... and as it is felt in the hand that yanked (0..1; `t` seconds since, `k` 0..1 how big a zip): the line snaps taut
// (a crack), the speed comes on (a rush that swells over the burst), then it fades into the swing's own pull. The other
// hand feels it at kZipFeelOther of that.
constexpr float kZipCrack = 0.04f;
constexpr float kZipFeelSeconds = 0.5f;
constexpr float kZipFeelOther = 0.35f;
inline float zip_feel(float t, float k) {
    if (!(t >= 0.0f) || t >= kZipFeelSeconds) return 0.0f;
    k = std::isfinite(k) ? std::clamp(k, 0.0f, 1.0f) : 0.0f;
    if (t < kZipCrack) return 1.0f;
    const float top = 0.6f + 0.3f * k;
    const float rush = kZipCrack + kZipBurst;
    if (t < rush) return top * (0.55f + 0.45f * (t - kZipCrack) / kZipBurst);
    return top * (1.0f - (t - rush) / (kZipFeelSeconds - rush));
}

// 0.6.11 the web zip where he LOOKS (the owner, 0.6.10: "if you hold grip and then yank yourself in the direction you're
// looking, I want it to be like a proper web zip in that direction ... actually lunge you or launch you into that direction,
// give you some proper momentum boost in the direction you're looking"; "the current zip that works when only holding
// trigger should remain, the other zip type is ... trigger, then grip at the same time"). In the air, a web held by its
// trigger and then that hand's grip too, a yank as strong as the zip's (Yank's thresholds), pulled back along the web or in
// to him against his look: he is thrown the way the head looks, every web let go. With the trigger only: the zip above.
constexpr float kLookLeast = 18.0f;       // m/s along his look at least (times zip_strength; a proper zip: kZipMost) ...
constexpr float kLookPullOn = 1.5f;       // ... a yank is caught early in its pull: its boost as of one this much faster ...
constexpr float kLookKeepAside = 0.85f;   // ... on top of this much of his speed if he went across his look (all along it) ...
constexpr float kLookKeepBack = 0.35f;    // ... and this much if he went the other way
constexpr float kLookFallSeconds = 0.5f;  // never faster down than the street this many seconds off (kLookClear over it)
constexpr float kLookClear = 1.5f;        // metres
constexpr float kLookRay = 16.0f;         // metres: no street seen under him is one this far down (swing_drive height_under)
constexpr float kLookStraight = 0.25f;    // seconds he goes straight along it (the webs pull), hardly falling ...
constexpr float kLookHang = 3.0f;         // ... at this much gravity (m/s2); then the air's own
constexpr float kLookBothSpeed = 2.4f;    // two hands, trigger and grip held in both, pulled in as one: each this fast ...
constexpr float kLookBothTravel = 0.17f;  // ... this far (one hand, or both on one web: the yank's own)
constexpr float kLookTogether = 0.10f;    // ... within this of each other
constexpr float kLookGripSlack = 0.10f;   // seconds: a grip let go this shortly before the yank is one still counts, and one
                                          // closed this shortly before its web was shot (trigger and grip pressed as one)
// The speed he is thrown at (the world, m/s): `v` his speed now, `look` the way the head looks (unit), `yank` its peak, `most`
// his top speed (swing_tuning), `height` his feet over the street (not finite: none near), `wall_out` away from a wall he
// touches. Zero: no way to throw him (looking into the wall he is at). 1.0.1 (item 56) `both`: both hands as one (LookYank.by
// both): its boost and its least kLookBothMore times bigger, past his top speed by kZipOverTogether at most (one: as before).
constexpr float kLookBothMore = 1.5f;
inline quest::Vec3 look_throw(const quest::Vec3& v, const quest::Vec3& look, const quest::Vec3& up, float yank, float strength,
                              float most, float height, bool wall, const quest::Vec3& wall_out, bool both = false,
                              bool kept = false) {
    using namespace swing_detail;
    using quest::Vec3;
    const Vec3 none{0, 0, 0};
    Vec3 way = unit(look);
    if (!finite(v) || !finite(look) || !finite(up) || !std::isfinite(yank) || quest::length(way) < 0.5f) return none;
    if (wall && finite(wall_out) && dot(way, wall_out) < 0) {
        way = way - wall_out * dot(way, wall_out);
        if (quest::length(way) < 0.35f) return none;
        way = unit(way);
    }
    strength = zip_strength_ok(strength);
    const float had = quest::length(v);
    const float with = had > 0.1f ? dot(v, way) / had : 1.0f;
    const float keep = with >= 0 ? kLookKeepAside + (1.0f - kLookKeepAside) * with
                                 : kLookKeepAside + (kLookKeepAside - kLookKeepBack) * with;
    const float more = both ? kLookBothMore : 1.0f;  // 1.0.1 (item 56)
    const float boost = boost_speed(yank + kLookPullOn, strength) * more;
    float speed = std::max({kLookLeast * strength * more, zip_speed(yank, strength) * more, had * keep + boost});
    const float top = std::isfinite(most) ? most : SwingTuning{}.most;
    const float big = zip_big(strength);  // 1.0.1 (item 64)
    const float over = std::min(boost, (both ? kZipOverTogether : kZipOverMost) * big);  // (as the zips)
    // 1.0.1 `kept` (SwingTuning.keep): past what he takes with him (had * keep), so a zip never slows him, at an angle to his
    // way neither (rev_mom: 65 m/s, 45 degrees aside: 57); its end: keep_ceiling, or what he takes with him if that is more
    const float his = had * keep;
    speed = std::min(speed, kept ? std::max(his, std::min(keep_ceiling(top, big), std::max(top, his) + over)) : zip_end(top, over, std::min(boost, both ? kZipOverTogether : kZipOverMost)));
    Vec3 to = way * speed;
    // never into the street: the part of it too fast down turned along it
    const float room = (std::isfinite(height) ? std::min(height, kLookRay) : kLookRay) - kLookClear;
    const float down = -dot(to, up), may = std::max(0.0f, room / kLookFallSeconds);
    if (down > may) {
        Vec3 level = to + up * down;
        if (quest::length(level) < 0.1f * speed) level = v - up * dot(v, up);
        level = unit(level);
        if (wall && dot(level, wall_out) < 0) level = unit(level - wall_out * dot(level, wall_out));
        to = level * std::sqrt(std::max(0.0f, speed * speed - may * may)) - up * may;
    }
    return finite(to) && quest::length(to) > 1.0f ? to : none;
}
// Trigger, then the grip of the same hand (the owner): whether hand's grip counts for the zip where he looks. A grip already
// closed as its web was shot is a fist: not until it opens and closes again.
struct LookGrip {
    bool down = false;
    double closed_at = -10, held_at = -10;
    // `grip` 0..1, `other`: it holds something else (the phone, a wall); `web`: the hand holds a web of its own by its
    // trigger, shot at `shot_at`.
    bool step(float grip, bool other, bool web, double shot_at, double now) {
        const bool was = down;
        down = !other && grip > (was ? 0.35f : 0.55f);
        if (down && !was) closed_at = now;
        if (down) held_at = now;
        return web && now - held_at <= kLookGripSlack && closed_at >= shot_at - kLookGripSlack;
    }
};
// The yank of it, both hands a frame. `m`: each hand's pull (back along its web, or in to him against his look, the more);
// `with`: that hand has trigger and grip on a web of its own; `shared`: both hands hold one web (then both must yank: one
// hand alone climbs it); `from`: a pull of that hand begun before this is none (yank_from). Its peak speed, or 0.
struct LookYank {
    struct Hand {
        float travel = 0, peak = 0, firm_peak = 0;
        double since = -10, begun = -10, firm = -10, strong = -10;
    } hand[2];
    bool by[2] = {false, false};  // 1.0.1 (the owner: "if u zip using just one hand, then just one web zips"): the last
                                  // zip's hands (both: both hands as one; else the hand that yanked): its lines fly from those
    void clear() { hand[0] = hand[1] = Hand{}; }
    float step(const YankMove m[2], const bool with[2], bool shared, const double from[2], double now, float dt) {
        if (!(dt > 0) || dt > 0.1f) return clear(), 0.0f;
        for (int h = 0; h < 2; h++) {
            Hand& y = hand[h];
            const YankMove& k = m[h];
            const bool pulled = std::isfinite(k.back + k.whole + k.own) && k.back >= 0.5f && k.back >= kYankStraight * k.whole &&
                                k.own >= kYankOwn * k.back;
            if (!pulled || now - y.since > kYankWithin) y.travel = y.peak = 0, y.since = now;
            if (!pulled) continue;
            if (y.travel == 0) y.begun = now;
            y.travel += k.back * dt;
            y.peak = std::max(y.peak, k.back);
            if (y.begun < from[h]) continue;
            if (y.travel >= kLookBothTravel && y.peak >= kLookBothSpeed) y.firm = now, y.firm_peak = y.peak;
            if (y.travel >= kYankTravel && y.peak >= kYankSpeed) y.strong = now;
        }
        const Hand &a = hand[0], &b = hand[1];
        const bool both = shared ? (with[0] || with[1]) && now - a.strong <= kLookTogether && now - b.strong <= kLookTogether
                                 : with[0] && with[1] && now - a.firm <= kLookTogether && now - b.firm <= kLookTogether;
        float peak = both ? std::max(a.firm_peak, b.firm_peak) : 0.0f;
        bool from_hand[2] = {both, both};
        for (int h = 0; h < 2; h++) {
            if (!shared && with[h] && hand[h].strong == now) peak = std::max(peak, hand[h].firm_peak), from_hand[h] = true;
        }
        if (peak > 0) by[0] = from_hand[0], by[1] = from_hand[1], clear();
        return peak;
    }
};
// The way a hand pulls himself on (unit, the room's): in to the chest and against the look, between the two. Zero: neither.
inline quest::Vec3 look_pull_way(const quest::Vec3& hand, const quest::Vec3& chest, const quest::Vec3& look) {
    using namespace swing_detail;
    const quest::Vec3 in = unit(chest - hand) - unit(look);
    return quest::length(in) > 0.5f ? unit(in) : quest::Vec3{0, 0, 0};
}

// 0.6.5 (the owner: "a web stuck to a wall + a pull launches him good and far"): a strong pull on a web that sticks to
// something (a pull from his feet at kLaunchPull or more, or a yank; 0.6.8: on his feet or a wall only, in the air a yank
// is the zip along his swing, zip_boost) throws him up past where it sticks: the
// throw that clears kLaunchOverAbove over it with the least speed (its steepness and speed from the height and the way
// to it, against the air's pull once he is thrown), and kLaunchMargin more, times the option zip_strength. Up the wall
// and over its top, on across the street; the web lets go as he passes it (Launch), so the speed is his to fly on.
constexpr float kLaunchPull = 1.6f;        // m/s: a pull from his feet this fast launches (slower: it swings, as 0.6.4)
constexpr float kLaunchGravity = 15.0f;    // m/s2 against him rising once thrown (swing_drive.cpp kRiseAfter), x weight
constexpr float kLaunchOverAbove = 2.5f;   // metres: he passes over where it sticks this high at least
constexpr float kLaunchMargin = 1.12f;     // and this much faster than just enough: on, past it, far
constexpr float kLaunchHarder = 0.15f;     // a harder pull: up to this much more (a pull 3 m/s over kLaunchPull)
constexpr float kLaunchLeast = 16.0f;      // m/s at least (times zip_strength) ...
constexpr float kLaunchCap = 38.0f;        // ... and never more
inline float launch_cap(float strength) { return kLaunchCap * zip_big(strength); }  // 1.0.1 (item 64)
constexpr float kLaunchSeconds = 1.6f;     // he is let go of the web at most this long after it
struct LaunchThrow {
    quest::Vec3 way{0, 0, 1};              // unit, the axes of `up`
    float speed = 0;                       // m/s
};
// The throw from `hand` at a web stuck at `anchor` (metres; `up` the world's, unit): `pull` the hand's speed (m/s),
// `strength` the option zip_strength, `weight` swing_weight (both 1 as 0.6.4's zip).
inline LaunchThrow launch_throw(const quest::Vec3& hand, const quest::Vec3& anchor, const quest::Vec3& up, float pull,
                                float strength, float weight) {
    using namespace swing_detail;
    strength = zip_strength_ok(strength);
    weight = std::isfinite(weight) ? std::clamp(weight, 0.5f, 2.0f) : 1.0f;
    LaunchThrow t;
    t.way = up;
    const float cap = launch_cap(strength);  // 1.0.1 (item 64)
    t.speed = std::min(kLaunchLeast * strength, cap);
    const quest::Vec3 d = anchor + up * kLaunchOverAbove - hand;
    if (!finite(d) || !finite(up)) return t;
    const float h = dot(d, up);
    const quest::Vec3 flat = d - up * h;
    const float x = quest::length(flat), r = quest::length(d);
    if (!(r > 0.3f)) return t;
    // the least speed that reaches (x, h): v^2 = g (h + r), thrown at tan a = (h + r) / x
    const float g = kLaunchGravity * weight;
    const float least = std::sqrt(std::max(0.0f, g * (h + r)));
    t.way = x > 1e-3f ? unit(flat + up * (h + r)) : up;
    const float harder = 1.0f + kLaunchHarder * std::clamp(std::isfinite(pull) ? (pull - kLaunchPull) / 3.0f : 0.0f, 0.0f, 1.0f);
    t.speed = std::clamp(least * kLaunchMargin * harder * strength, kLaunchLeast * strength, cap);
    return t;
}
// Whether a launched web lets go now: he has come as near to where it sticks as he will (now further than the nearest he
// came, by 0.3 m, once he is on his way: a metre nearer than he began, or 0.6 s on; the pull itself draws the hand
// back first), or within `near` of it, or the time is up.
struct Launch {
    bool on = false;
    double since = -10;
    float first = -1, nearest = 1e9f;
    void begin(double now) { on = true, since = now, first = -1, nearest = 1e9f; }
    bool step(float span, double now, float near = 3.0f) {
        if (!on) return false;
        if (!std::isfinite(span)) return on = false, true;
        if (first < 0) first = span;
        nearest = std::min(nearest, span);
        const bool going = first - nearest > 1.0f || now - since > 0.6;
        if (span <= near || (going && span > nearest + 0.3f) || now - since > kLaunchSeconds) return on = false, true;
        return false;
    }
};

// Whether a hand is at a rope that runs from `low` (the hand that holds it) up to `end`: how far along it (metres from
// `low`), or -1. Not right at the other hand, not past the arms' reach.
constexpr float kTakeWithin = 0.20f;
inline float rope_at_hand(const quest::Vec3& hand, const quest::Vec3& low, const quest::Vec3& end) {
    using namespace swing_detail;
    const quest::Vec3 d = end - low;
    const float len = quest::length(d);
    if (!(len > 0.5f) || !finite(hand)) return -1;
    const quest::Vec3 way = d * (1.0f / len);
    const float along = dot(hand - low, way);
    if (along < 0.05f || along > std::min(1.6f, len)) return -1;
    return quest::length(hand - low - way * along) <= kTakeWithin ? along : -1.0f;
}

// A hand's grip for the webs, each frame: `closed` on one (or free to), `pressed` the frame it closes, which takes hold of the
// other hand's. `other`: it holds something else (the phone, a wall): closed for no web, and once that has let go of it the
// grip has to open first (a hand taken off a wall by a web pulled, A or a slip is still closed: no press of his).
struct WebGrip {
    bool down = false, closed = false, pressed = false;
    void step(float grip, bool other) {
        const bool was = down;
        down = grip > (was ? 0.35f : 0.55f);
        closed = down && !other;
        pressed = closed && !was;
    }
};

}  // namespace tvr
