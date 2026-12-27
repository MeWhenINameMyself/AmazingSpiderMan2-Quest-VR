// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (items 65, 73): what the player's hands do with people, by the frame: which grip, trigger, pull and swing means
// what (claims.h's starts), and what he feels, hears and sees of it. people_hold.h does it to them; tasm2vr.cpp (people_play.inl) gives
// the hands in the game's world and carries out what comes back.
//  - THE WEB. Outside a fight: a trigger pulled with somebody in the line of that hand, nothing before him, webs him. In one: the web
//    shot as ever; held on past a tap (the game's B, the wrap of a stunned one, as ever) a pull of that hand, or its grip closed, makes
//    it a line. A pull takes him off his feet toward the hand; he hangs on the line and swings with the hand; trigger and grip let go:
//    thrown on as he goes.
//  - THE HAND (who has the power "throw"): a grip closed slowly on somebody holds him; opened, the hand's own speed throws him.
//  - THE BITE (the power "eat"): the hand that holds him at the mouth. Once until it was away again.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "core/log.h"
#include "vr/claims.h"
#include "vr/people_hold.h"
#include "vr/people_motion.h"
#include "vr/play_log.h"
#include "vr/react.h"

namespace tvr::people_play {

namespace ph = tvr::people_hold;
namespace pm = tvr::people_motion;
using quest::Vec3;

struct HandIn {
    bool valid = false;
    bool free = false;          // nothing in it: no phone, mask, wall, web of his own
    bool webs = false;          // its trigger, pulled now, would be a web (claims.h: no sign, card, circle, mash has it)
    bool grips = false;         // its grip, closed now, would be a fist or a hold on a person (nothing above them has it)
    float grip = 0, trigger = 0;
    float palm[3] = {}, aim[3] = {};  // the world: where it is; the way it points (unit)
    float v[3] = {};            // the world, m/s, over the player
    float turn = 0;             // rad/s about the world's up
    bool behind_hip = false;
    float to_wall = 1e9f;       // m
    bool tap_held = false;      // in a fight its web's trigger is held past a tap
    bool takes = false;         // 1.0.1 (item 103) he has no webs, and its trigger is held on after its blow: it takes whoever comes into its reach
};
struct In {
    double now = 0;
    float dt = 0.014f;
    bool may = false, fight = false, high = false;  // (high: in the air, on a wall: only who is near is webbed)
    bool yank_on = true, hand_on = false, eat_on = false;  // the options, and whether he has the power
    bool reels = false;         // 1.0.1 (item 89b) the power "reel": a web kept held on somebody draws him in by itself
    float strength = 1;         // the slider of the web's pull
    float per_metre = 100;
    float mouth[3] = {}, player[3] = {};  // the world
    bool mouth_known = false;
    HandIn hand[2];
};
enum Sound : int { kNoSound = 0, kShot, kTight, kPulled, kGrabbed, kChomp, kGulp, kThud, kSounds };
struct Feel {
    int hand = 0;
    float amp = 0, hold = 0, fade = 0;
};
struct Strand {
    bool on = false;
    float to[3] = {};           // the world
    float flown = 1, alpha = 1, slack = 0;  // how far out (0..1); as WebStrand has them
    double since = 0;
    std::uint32_t seed = 0;
};
struct Splash {
    float at[3] = {}, way[3] = {};  // the world; the way it goes (unit)
    float hard = 1;
};
struct Out {
    bool full[2] = {false, false};      // the hand is ours: no fist, no web, no wall, no mask, no phone
    float hum[2] = {0, 0};              // what he weighs in it
    Feel feel[16];
    int feels = 0;
    Sound sound[8];
    bool placed[8] = {};        // sound_at says where in the world (item 97); else at him: his own mouth, his own web
    float sound_at[8][3] = {};
    int sounds = 0;
    Splash splash[4];
    int splashes = 0;
    Strand strand[2];
    bool webbed = false, pulled = false, thrown = false, held = false, bit = false;  // this frame (the hints)
};

constexpr float kFar = 22.0f, kFarHigh = 12.0f;   // m: whom a web takes
constexpr float kWide = 0.42f;                    // m off the line
constexpr float kBeside = 0.70f;                  // rad beside it, in a fight: what web_hold.h calls "at an enemy" (its kPastSide), where a tap's shot finds him too
constexpr float kUpMost = 0.55f;                  // (a hand that points higher shoots his swing's web, never at people)
constexpr float kFly = 62.0f;                     // m/s of the web's tip (web_strand.h's own pace)
constexpr double kStays = 0.25;                   // s a line fades after it is let go
constexpr float kBareSlower = 0.7f;               // m/s: an open hand's pull must be that much faster than a closed one's
constexpr double kReelAfter = 0.60, kReelFight = 1.15;  // s the web is held till the reel draws (a fight: past the web tie's second)
constexpr float kReelPull = 1.3f, kReelEnds = 1.4f;     // m/s of a hand's pull (it brings him at 5.5 m/s, slower near); m from the hand
constexpr double kBest = 0.09;                    // s before he lets go that a throw's speed is looked for in
constexpr double kLost = 0.8;                     // s a hand may be out of the cameras' sight before whoever it holds is let go

class Play {
public:
    struct Hand {
        bool ours = false;            // its grip or trigger began something of these and is not let go yet
        bool by_grip = false;         // the hold in the hand (else the web)
        float grip_was = 1, trig_was = 1;  // (1: a grip held as this begins is none)
        double grip_at = -10, hold_at = -10, line_at = -10, gone_at = -10, seen_at = -10;
        int target = 0;               // in a fight: whom the held tap's web is on
        double target_at = -10;
        // (review98) this pull of the trigger is a fight's web, since; a pull of the hand made before the trigger was held past a tap (shot
        // and pulled in one go): how fast; whom his web is seen on while it is held
        bool fights = false;
        double press_at = -10;
        float early = 0;
        int shown = 0;
        claims::PersonPull pull;
        claims::BiteStart bite;
        bool near_told = false, reels = false;
        Strand strand;
        float taut = 0;
        struct V { double t = -10; Vec3 v{0, 0, 0}; } past[12];
        int past_n = 0;
        int id = 0;
        // rule 88: what came near to a start and was none
        double held_at = -10, pull_at = -10;  // the trigger past a tap; the hand's first movement back
        float back_most = 0, came = 0, mouth = 1e9f;  // m/s and m of the pull that is on; m from the mouth
        float pulling = 0;            // m/s: a pull that was made still goes on (one pull, one sound, one tug)
        float kept = 0;               // m/s: a pull made in one go with the shot, before the web was on him: given as it gets there
        int aimed = 0;
        bool flies = false;           // the web on its way
    };

    // Before the game's step. `in`'s hands are as tracked now, put into the world as the last step left it.
    Out step(const In& in) {
        Out out;
        ph::FrameIn f;
        f.may = in.may;
        f.per_metre = in.per_metre;
        for (int h = 0; h < 2; h++) {
            const HandIn& i = in.hand[h];
            Hand& s = m_hand[h];
            ph::HandNow& n = f.hand[h];
            n.valid = i.valid;
            const Vec3 v{i.v[0], i.v[1], i.v[2]};
            Vec3 gain{0, 0, 0};
            if (i.valid) {
                const Hand::V& last = s.past[(s.past_n + 11) % 12];
                if (in.now - last.t < 0.05 && in.now > last.t) gain = (v - last.v) * static_cast<float>(1.0 / (in.now - last.t));
                s.past[s.past_n++ % 12] = Hand::V{in.now, v};
                if (s.past_n >= 24) s.past_n -= 12;
                m_gain[h] = m_gain[h] + (gain - m_gain[h]) * std::min(1.0f, in.dt / 0.03f);
            } else {
                m_gain[h] = Vec3{0, 0, 0};
            }
            for (int k = 0; k < 3; k++) n.from_player[k] = i.palm[k] - in.player[k];
            n.v[0] = v.x, n.v[1] = v.y, n.v[2] = v.z;
            n.a[0] = m_gain[h].x, n.a[1] = m_gain[h].y, n.a[2] = m_gain[h].z;
            n.turn = i.turn;
            n.web_flies = s.flies;
        }
        m_frame = f;
        ph::frame(f);
        for (int h = 0; h < 2; h++) one(in, h, out);
        for (int h = 0; h < 2; h++) out.full[h] = m_hand[h].ours;
        return out;
    }

    // After the game's step: what it did to them, felt, heard and seen; the lines to draw.
    Out after(const In& in) {
        Out out;
        ph::Event e[32];
        const int n = ph::take_events(e, 32);
        for (int k = 0; k < n; k++) told(in, e[k], out);
        for (int h = 0; h < 2; h++) {
            Hand& s = m_hand[h];
            const ph::View v = ph::view(h);
            Strand& l = s.strand;
            if (v.how == ph::kLine) {
                std::copy(v.chest, v.chest + 3, l.to);
                l.on = true, l.alpha = 1;
                const float t = static_cast<float>(in.now - l.since);
                l.flown = std::clamp(t * kFly / std::max(1.0f, v.far), 0.0f, 1.0f);
                l.slack = v.taut || v.stands ? 0.02f : 0.18f;
                s.gone_at = -10;
                const float want = v.taut ? std::clamp(0.10f + 0.016f * v.pull, 0.10f, 0.85f) : v.stands ? 0.0f : 0.05f;
                s.taut += (want - s.taut) * std::min(1.0f, in.dt / 0.04f);
                out.hum[h] = s.taut;
            } else if (v.how == ph::kHand) {
                l.on = false;
                const float want = std::clamp(0.05f + 0.010f * v.pull, 0.05f, 0.75f) * (v.bites >= 3 ? 0.6f : 1.0f);
                s.taut += (want - s.taut) * std::min(1.0f, in.dt / 0.04f);
                out.hum[h] = s.taut;
                // alive he struggles: a jerk now and then, never the same
                if (!v.dead && in.now >= m_kick[h]) {
                    if (m_kick[h] > 0) feel(out, h, 0.45f, 0.03f, 0.05f);
                    m_kick[h] = in.now + 0.22 + 0.45 * dice();
                }
            } else if (const ph::Near on = s.shown != 0 ? ph::who(s.shown) : ph::Near{}; on.id != 0) {  // (a fight: the held trigger's web stays on him, he goes on fighting)
                std::copy(on.at, on.at + 3, l.to);
                l.on = true, l.alpha = 1, l.slack = 0.16f;
                l.flown = std::clamp(static_cast<float>(in.now - l.since) * kFly / std::max(1.0f, on.far), 0.0f, 1.0f);
                s.gone_at = -10, s.taut = 0, m_kick[h] = 0;
            } else {
                s.taut = 0, m_kick[h] = 0, s.shown = 0;
                if (l.on) {
                    if (s.gone_at < 0) s.gone_at = in.now;
                    const float t = static_cast<float>((in.now - s.gone_at) / kStays);
                    l.alpha = 1.0f - t, l.slack = 0.1f + 0.8f * t;
                    if (t >= 1 || t < 0) l.on = false;
                }
            }
            out.strand[h] = l;
        }
        return out;
    }

    bool ours(int h) const { return h >= 0 && h < 2 && m_hand[h].ours; }
    void reset() { *this = Play{}; }
    float near_him[2] = {1e9f, 1e9f};  // m from each palm to somebody who may be taken
    const char* why = "";   // the last refusal, for the log (one line each)
    int why_hand = 0;
    long refused = 0, webbed = 0, reeled = 0;
    long near_misses = 0;   // (the 10 s line counts them; the log names one a second)

private:
    Hand m_hand[2];
    Vec3 m_gain[2];
    double m_kick[2] = {0, 0}, m_no_at = -10, m_miss_at = -10;
    ph::FrameIn m_frame;
    std::uint32_t m_seed = 0x1f123bb5u;

    float dice() {
        m_seed ^= m_seed << 13, m_seed ^= m_seed >> 17, m_seed ^= m_seed << 5;
        return static_cast<float>(m_seed & 0xffffu) / 65535.0f;
    }
    static void feel(Out& o, int hand, float amp, float hold, float fade) {
        if (o.feels < 16 && hand >= 0 && hand < 2) o.feel[o.feels++] = Feel{hand, amp, hold, fade};
    }
    static void hear(Out& o, Sound s, const float* at = nullptr) {
        if (o.sounds >= 8) return;
        o.sound[o.sounds] = s, o.placed[o.sounds] = at != nullptr;
        for (int i = 0; i < 3; i++) o.sound_at[o.sounds][i] = at != nullptr ? at[i] : 0;
        o.sounds++;
    }
    void no(const In& in, int h, ph::No n, Out& out) {  // (a short flat tick, and the log says why)
        refused++;
        why = ph::kNoNames[n], why_hand = h;
        if (in.now - m_no_at < 0.4) return;
        m_no_at = in.now;
        feel(out, h, 0.20f, 0.02f, 0.01f);
    }
    static Vec3 vec(const float (&p)[3]) { return Vec3{p[0], p[1], p[2]}; }

    // ---- "nothing happened when I did that" (rule 88): which condition failed and by how much
    void missed(const In& in, int h, const char* what, int id, float far, const char* because) {
        near_misses++;
        if (in.now - m_miss_at < 1.0) return;
        m_miss_at = in.now;
        TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: near miss, %s hand, %s: %d at %.2f m: %s", h == 0 ? "left" : "right", what, id, far, because);
    }
    void web_missed(const In& in, int h, bool closed) {  // a trigger pulled, nobody on the web
        const HandIn& i = in.hand[h];
        const float most = in.high ? kFarHigh : kFar, wide = in.fight ? 1.3f * kWide : kWide;
        const Vec3 aim = vec(i.aim), palm = vec(i.palm), from = palm + aim * (0.15f * in.per_metre), to = palm + aim * (1.35f * most * in.per_metre);
        const float a[3] = {from.x, from.y, from.z}, b[3] = {to.x, to.y, to.z};
        const ph::Near n = ph::on_line(a, b, wide), s = ph::seen(h);
        const int id = n.id != 0 ? n.id : n.miss_id;
        if (id == 0) return;  // (nobody about: a web like any other)
        const float far = n.id != 0 ? n.far : n.miss_far;
        char t[150];
        if (!i.free) std::snprintf(t, sizeof t, "the hand had something else (a web of his own, a wall, the phone, the mask)");
        else if (!i.webs) std::snprintf(t, sizeof t, "that pull of the trigger was another move's");
        else if (closed) std::snprintf(t, sizeof t, "the grip was closed: a swing's web");
        else if (aim.z > kUpMost) std::snprintf(t, sizeof t, "the hand pointed %.0f degrees up (%.0f at most: higher is a swing's web)", 57.3f * std::asin(std::min(1.0f, aim.z)), 57.3f * std::asin(kUpMost));
        else if (n.id == 0 && n.miss_off > wide) std::snprintf(t, sizeof t, "%.2f m beside the hand's line (%.2f at most%s)", n.miss_off, wide, in.fight ? ", or an enemy he may take within 40 degrees of it" : "");
        else if (far > most) std::snprintf(t, sizeof t, "too far (%.0f m at most%s)", most, in.high ? " from the air or a wall" : "");
        else if (s.wall > 0) std::snprintf(t, sizeof t, "something of the world stands before him, %.1f m from the hand", s.wall);
        else std::snprintf(t, sizeof t, "the hand came onto him in this very frame");
        missed(in, h, "the web", id, far, t);
    }
    void hand_missed(const In& in, int h, float speed) {  // a grip closed, nobody in it
        const HandIn& i = in.hand[h];
        const ph::Near n = ph::nearest(i.palm, 0.5f);
        if (n.id == 0) return;
        char t[150];
        if (n.why != ph::kOk) std::snprintf(t, sizeof t, "%s", ph::kNoNames[n.why]);
        else if (!i.free) std::snprintf(t, sizeof t, "the hand had something else (a web of his own, a wall, the phone, the mask)");
        else if (n.far > claims::PickUp::kOn) std::snprintf(t, sizeof t, "%.0f cm from the palm (%.0f at most)", 100 * n.far, 100 * claims::PickUp::kOn);
        else if (speed > claims::PickUp::kSlow) std::snprintf(t, sizeof t, "the hand went %.1f m/s (%.1f at most: faster is a fist)", speed, claims::PickUp::kSlow);
        else if (i.trigger > claims::kTrigEasy) std::snprintf(t, sizeof t, "the trigger was pulled (%.2f, %.2f at most)", i.trigger, claims::kTrigEasy);
        else if (n.far > i.to_wall) std::snprintf(t, sizeof t, "a wall was nearer to the palm (%.0f cm)", 100 * i.to_wall);
        else if (i.behind_hip) std::snprintf(t, sizeof t, "the hand was behind the hip (the phone's place)");
        else if (!i.grips) std::snprintf(t, sizeof t, "that closing of the grip was another move's");
        else std::snprintf(t, sizeof t, "not taken");
        missed(in, h, "the grip", n.id, n.far, t);
    }
    // A pull back along the line, watched beside the start rule: how fast and how far it got; one that was none is told as it ends.
    void pulls_at(const In& in, int h, int id, float far, float back, float slower, bool made) {
        Hand& s = m_hand[h];
        if (back >= 0.5f) {
            if (s.back_most <= 0) s.pull_at = in.now, s.came = 0;
            s.back_most = std::max(s.back_most, back), s.came += back * in.dt;
        }
        if (made) return void(s.back_most = 0);
        if (back >= 0.3f || s.back_most <= 0) return;
        if (s.came > 0.04f) {
            char t[150];
            std::snprintf(t, sizeof t, "it got to %.1f m/s over %.0f cm (%.1f m/s over %.0f cm take him%s)", s.back_most, 100 * s.came, claims::PersonPull::kPull + slower, 100 * claims::PersonPull::kTravel,
                          slower > 0 ? ", with a closed grip 0.7 less" : "");
            missed(in, h, "the pull", id, far, t);
        }
        s.back_most = 0;
    }
    float pull_took(const In& in, int h) const { return static_cast<float>(1000 * std::clamp(in.now - m_hand[h].pull_at, 0.0, 9.0)); }

    // The hand's speed as it lets go: the best of the last moment (the fingers open late, the hand is slowing by then).
    Vec3 best(const Hand& s, double now) const {
        Vec3 a{0, 0, 0}, b{0, 0, 0};
        for (const Hand::V& p : s.past) {
            if (now - p.t > kBest || p.t > now) continue;
            if (quest::length(p.v) > quest::length(a)) b = a, a = p.v;
            else if (quest::length(p.v) > quest::length(b)) b = p.v;
        }
        return quest::length(b) > 0 ? (a + b) * 0.5f : a;
    }
    void let_go(const In& in, int h, Out& out) {
        const ph::View v = ph::view(h);
        if (v.how == ph::kNone) return;
        mouth_missed(in, h, v.id);
        const Vec3 go = best(m_hand[h], in.now);
        ph::HandNow& n = m_frame.hand[h];
        n.v[0] = go.x, n.v[1] = go.y, n.v[2] = go.z;
        ph::frame(m_frame);
        ph::let_go(h, in.strength, false);
        const float hard = std::max(quest::length(go), v.speed);
        if (!v.stands) feel(out, h, std::clamp(0.25f + 0.09f * hard, 0.25f, 0.95f), 0.03f, 0.06f), out.thrown = hard > 2;
        else feel(out, h, 0.25f, 0.02f, 0.02f);
    }
    void line_begins(const In& in, int h, bool shot, Out& out) {
        Hand& s = m_hand[h];
        s.ours = true, s.by_grip = false;
        s.hold_at = in.now;
        s.pull = claims::PersonPull{}, s.pulling = s.kept = 0, s.flies = shot;
        if (shot || s.shown == 0 || !s.strand.on) {  // (else: the web he sees on him already)
            s.strand = Strand{};
            s.strand.on = true, s.strand.since = shot ? in.now : in.now - 1.0;
            s.strand.seed = ++m_seed;
        }
        s.shown = 0, s.reels = false;
        s.id = ph::held_id(h);
        out.webbed = true, webbed++;
        if (shot) hear(out, kShot);
        else hear(out, kTight);
        feel(out, h, shot ? 0.55f : 0.40f, 0.03f, 0.04f);
    }

    void one(const In& in, int h, Out& out) {
        const HandIn& i = in.hand[h];
        Hand& s = m_hand[h];
        near_him[h] = 1e9f;
        const float to_grip = s.grip_was < claims::kGripShut ? claims::kGripShut : claims::kGripOpen;
        const bool closed = i.grip > to_grip || i.takes, closes = closed && s.grip_was < claims::kGripShut;
        const bool pulled = i.trigger > (s.trig_was < claims::kTrigPull ? claims::kTrigPull : claims::kTrigEasy);
        const bool pulls = pulled && s.trig_was < claims::kTrigPull;
        if (closes) s.grip_at = in.now;
        // (below: 0 open, 1 shut: the two thresholds' memory)
        s.grip_was = closed ? 1.0f : 0.0f;
        s.trig_was = pulled ? 1.0f : 0.0f;
        const ph::View v = ph::view(h);
        if (s.ours) {
            const bool holds = s.by_grip ? closed : closed || pulled;
            if (v.how == ph::kNone) {  // he is gone (the game took him, eaten whole, a scene): the hand is his again once it is open
                if (!closed && !pulled) s.ours = false;
                return;
            }
            if (!in.may) return;       // (people_hold lets him go; the hand waits as above)
            if (i.valid) s.seen_at = in.now;
            else if (in.now - std::max(s.seen_at, s.hold_at) > kLost) return ph::let_go(h, in.strength, true);
            if (i.valid && !holds) {
                let_go(in, h, out);
                s.ours = false;
                return;
            }
            if (v.how == ph::kLine) reel(in, h, v, closed, out);
            else eat(in, h, v, out);
            return;
        }
        if (!in.may || !i.valid) {
            s.target = s.shown = 0, s.fights = s.near_told = false;
            return;
        }
        // the web
        const Vec3 aim = vec(i.aim), palm = vec(i.palm);
        const bool looks = in.yank_on && i.free && i.webs && !closed && aim.z <= kUpMost && (!in.fight || pulled);
        const ph::Near seen = ph::seen(h);  // (the last step's answer: to where this hand pointed a frame ago)
        if (looks) {
            const Vec3 to = palm + aim * ((in.high ? kFarHigh : kFar) * in.per_metre), from = palm + aim * (0.15f * in.per_metre);
            const float a[3] = {from.x, from.y, from.z}, b[3] = {to.x, to.y, to.z};
            ph::look(h, a, b, in.fight ? 1.3f * kWide : kWide, in.fight ? kBeside : 0.0f);
        }
        if (looks && !in.fight && pulls && seen.id != 0) {
            ph::Began b;
            b.speed = quest::length(vec(i.v)), b.off = seen.off, b.to_wall = i.to_wall;
            const ph::No why_not = ph::take(h, seen, ph::kLine, i.palm, b);
            if (why_not == ph::kOk) return line_begins(in, h, true, out);
            no(in, h, why_not, out);
        } else if (pulls && in.yank_on && !in.fight) {
            web_missed(in, h, closed);
        }
        // a fight: a tap is the web shot, whatever the hand does with it. Held on past a tap (motion.cpp ev.tap_held, 0.30 s) his web is on the
        // enemy it went to, and seen there; a pull back then, or one made before in one go with the shot, or the grip, makes it a line
        if (pulls) s.fights = in.fight && in.yank_on && i.webs && i.free && !closed, s.press_at = in.now, s.target = s.shown = s.aimed = 0, s.early = 0, s.pull.travel = 0;
        if (!pulled) s.fights = false;
        if (in.fight && in.yank_on && pulled && i.free && (s.fights || i.tap_held)) {
            if (i.tap_held && s.held_at < 0) s.held_at = in.now;
            ph::Near he = s.target != 0 ? ph::who(s.target) : ph::Near{};
            const auto back_from = [&](const ph::Near& n) {
                const Vec3 way = vec(n.at) - palm;
                const float l = quest::length(way);
                return n.id != 0 && l > 1 ? -pm::dot(vec(i.v), way) / l : 0.0f;
            };
            float back = back_from(he);
            // (whom it points at now; not while it is on its way back: the wrist turns with the arm)
            if (looks && seen.id != 0 && (he.id == 0 || seen.id == s.target || (back < 0.5f && s.early <= 0))) {
                if (seen.id != s.target) s.pull.travel = 0, s.shown = 0, he = ph::who(seen.id), back = back_from(he);
                s.target = s.aimed = seen.id, s.target_at = in.now;
            }
            if (he.id != 0 && in.now - s.target_at < 0.8) {
                const float slower = closed ? 0.0f : kBareSlower;
                const bool now_pulled = s.pull.step(true, back - slower, in.dt);
                if (now_pulled || s.early > 0) s.early = std::max(s.early, back);
                if (!i.tap_held && back >= 0.5f && s.pull_at < s.press_at) s.pull_at = in.now;  // (for the log: when that pull began)
                // (not held yet: on to the hand below, which goes on watching who is within its reach)
                if (i.tap_held && s.shown == 0 && he.why == ph::kOk) {  // held: he sees and feels on whom it is
                    s.shown = s.target;
                    s.strand = Strand{};
                    s.strand.on = true, s.strand.since = in.now, s.strand.seed = ++m_seed;
                    feel(out, h, 0.30f, 0.02f, 0.03f);
                }
                if (i.tap_held && s.early <= 0) pulls_at(in, h, s.target, quest::length(vec(he.at) - palm) / in.per_metre, back, slower, false);
                // (the reel begins by itself after the web tie's own second, and never while the other hand's web is held too)
                const bool reeled = in.reels && i.tap_held && looks && seen.id == s.target && he.why == ph::kOk && !in.hand[1 - h].tap_held && in.now - s.held_at > kReelFight;
                if (i.tap_held && (s.early > 0 || closes || reeled)) {
                    const float fast = s.early;
                    ph::Began b;
                    b.fight = true, b.speed = quest::length(vec(i.v)), b.off = seen.id == s.target ? seen.off : 0, b.held = static_cast<float>(in.now - s.press_at);
                    b.back = fast, b.to_wall = i.to_wall;
                    const ph::No why_not = ph::take(h, he, ph::kLine, i.palm, b);
                    s.back_most = 0, s.early = 0;
                    s.target = 0;
                    if (why_not == ph::kOk) {
                        line_begins(in, h, false, out);
                        if (fast > 0) yanked(in, h, fast, out);
                        return;
                    }
                    s.shown = 0;
                    no(in, h, why_not, out);
                }
            } else {
                s.target = s.shown = 0, s.early = 0, s.pull.travel = 0;
            }
        } else {
            if (s.held_at >= 0 && s.aimed == 0 && in.fight) web_missed(in, h, closed);  // (held on, and nobody was ever on its line)
            s.held_at = -10, s.back_most = 0;
            s.target = s.shown = 0, s.early = 0, s.pull.travel = 0;
        }
        // the hand
        const float speed = quest::length(vec(i.v));
        if (!in.hand_on || !i.free) {
            if (in.hand_on && closes && !i.takes) hand_missed(in, h, speed);
            return;
        }
        const ph::Near n = speed <= 1.5f * claims::PickUp::kSlow ? ph::nearest(i.palm, 0.35f) : ph::Near{};
        const bool there = n.id != 0 && n.far <= claims::PickUp::kOn && n.why == ph::kOk;
        if (there && !s.near_told && !closed) feel(out, h, 0.25f, 0.015f, 0.02f);  // (he is there to take)
        s.near_told = there;
        if (n.why == ph::kOk) near_him[h] = n.far;
        claims::HandNow hand;
        hand.valid = i.valid, hand.free = i.free, hand.speed = speed, hand.grip = i.grip, hand.trigger = i.takes ? 0.0f : i.trigger;
        if (n.id == 0 || !i.grips || !claims::PickUp::starts(hand, closes || i.takes, n.far, i.to_wall, i.behind_hip)) {
            if (closes && !i.takes) hand_missed(in, h, speed);
            return;
        }
        ph::Began b;
        b.fight = in.fight, b.speed = speed, b.off = n.far, b.to_wall = i.to_wall;
        const ph::No why_not = ph::take(h, n, ph::kHand, i.palm, b);
        if (why_not != ph::kOk) return no(in, h, why_not, out);
        s.ours = s.by_grip = true;
        s.hold_at = in.now, s.id = n.id;
        s.bite = claims::BiteStart{}, s.mouth = 1e9f;
        s.bite.armed = to_mouth(in, ph::view(h)) > claims::BiteStart::kAt;  // (taken at the mouth: first away, then a bite)
        out.held = true;
        hear(out, kGrabbed);
        feel(out, h, 0.85f, 0.05f, 0.08f);
    }

    void yanked(const In& in, int h, float back, Out& out) {
        ph::yank(h, back, in.strength, pull_took(in, h));
        m_hand[h].back_most = 0, m_hand[h].pulling = back;
        const float hard = std::clamp(pm::yank_speed(back, in.strength) / 14.0f, 0.4f, 1.0f);  // (as strong as the pull)
        feel(out, h, hard, 0.05f + 0.05f * hard, 0.06f + 0.10f * hard);
        if (hard > 0.75f) feel(out, 1 - h, 0.45f * hard, 0.03f, 0.06f);
        hear(out, kPulled);
        out.pulled = true;
    }
    void reel(const In& in, int h, const ph::View& v, bool closed, Out& out) {
        const HandIn& i = in.hand[h];
        Hand& s = m_hand[h];
        const Vec3 way = vec(v.chest) - vec(i.palm);
        const float far = quest::length(way), back = far > 1 ? -pm::dot(vec(i.v), way) / far : 0.0f;
        const bool fast = closed && claims::PersonPull::holds(s.grip_at, s.hold_at, 1.0f);
        const bool there = in.now - s.strand.since > far / in.per_metre / kFly;  // (the web is on him)
        const bool made = s.pull.step(true, back - (fast ? 0.0f : kBareSlower), in.dt);
        s.flies = !there;
        if (!there && (made || s.kept > 0)) return void(s.kept = std::max(s.kept, back));
        if (s.kept > 0) {
            const float was = s.kept;
            s.kept = 0;
            return yanked(in, h, was, out);
        }
        if (s.pulling > 0) {  // the same pull still: he comes as fast as its fastest, told once
            if (back > s.pulling + 0.2f) s.pulling = back, ph::yank(h, back, in.strength, 0, true);
            if (back < 0.5f) s.pulling = 0;
            return;
        }
        pulls_at(in, h, v.id, far / in.per_metre, back, fast ? 0.0f : kBareSlower, false);
        if (made) return yanked(in, h, back, out);
        // 1.0.1 (item 89b): the reel: he comes as long as the web is held, to an arm's length and a half, and hangs there on the short line
        if (!in.reels || !there || in.now - s.hold_at < (in.fight ? 0.10 : kReelAfter)) return void(s.reels = false);
        const float left = far / in.per_metre;
        if (left < (s.reels ? kReelEnds : kReelEnds + 0.4f)) return void(s.reels = false);
        if (!s.reels) {
            s.reels = true, reeled++;
            hear(out, kPulled), feel(out, h, 0.55f, 0.05f, 0.10f);
            TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 people: the %s hand's web reels %d in (his power), %.1f m off, held %.2f s", h == 0 ? "left" : "right", v.id, static_cast<double>(left), in.now - s.hold_at);
        }
        ph::yank(h, kReelPull, in.strength, 0, true);
    }

    static float to_mouth(const In& in, const ph::View& v) {
        if (!in.mouth_known || v.how != ph::kHand) return 1e9f;
        const Vec3 m = vec(in.mouth), a = vec(v.feet), b = vec(v.head), ab = b - a;
        const float t = std::clamp(pm::dot(m - a, ab) / std::max(1.0f, pm::dot(ab, ab)), 0.0f, 1.0f);
        return std::max(0.0f, quest::length(m - (a + ab * t)) / in.per_metre - 0.13f);
    }
    void mouth_missed(const In& in, int h, int id) {
        const float near = m_hand[h].mouth;
        m_hand[h].mouth = 1e9f;
        if (near >= 0.28f) return;
        char t[120];
        std::snprintf(t, sizeof t, "he came to %.0f cm of the mouth (%.0f at most)", 100 * near, 100 * claims::BiteStart::kAt);
        missed(in, h, "the bite", id, near, t);
    }
    void eat(const In& in, int h, const ph::View& v, Out& out) {
        Hand& s = m_hand[h];
        if (!in.eat_on) return;
        const float near = to_mouth(in, v);
        const bool was_armed = s.bite.armed;
        if (!s.bite.step(true, near)) {
            if (was_armed) s.mouth = std::min(s.mouth, near);
            if (near > 0.40f) mouth_missed(in, h, v.id);  // (away again)
            return;
        }
        s.mouth = 1e9f;
        const ph::Bitten b = ph::bite(h, in.mouth);
        if (!b.ok) return missed(in, h, "the bite", v.id, near, "at the mouth, but nothing of him was there to bite");
        out.bit = true;
        hear(out, kChomp);
        if (b.whole) hear(out, kGulp);
        feel(out, h, 1.0f, 0.10f, 0.22f);
        feel(out, 1 - h, 0.85f, 0.08f, 0.18f);
        ph::heal(b.whole ? 0.20f : 0.10f);
        const Vec3 m = vec(in.mouth), way = pm::unit(m - vec(in.player) - Vec3{0, 0, 1.5f * in.per_metre}, Vec3{0, 1, 0});
        splash(out, m, Vec3{way.x, way.y, 0.25f}, b.first ? 1.0f : 0.8f);
        if (b.whole) splash(out, m, Vec3{-way.y, way.x, 0.4f}, 0.8f), splash(out, m, Vec3{way.y, -way.x, 0.4f}, 0.8f);
    }
    static void splash(Out& o, Vec3 at, Vec3 way, float hard) {
        if (o.splashes >= 4) return;
        const Vec3 w = pm::unit(way);
        o.splash[o.splashes++] = Splash{{at.x, at.y, at.z}, {w.x, w.y, w.z}, hard};
    }

    void told(const In& in, const ph::Event& e, Out& out) {
        const float near_it = std::clamp(1.4f - quest::length(vec(e.at) - vec(in.player)) / in.per_metre * 0.08f, 0.15f, 1.0f);
        switch (e.what) {
            case ph::kOffFeet: feel(out, e.hand, 0.55f, 0.03f, 0.05f); break;
            case ph::kWall:
            case ph::kGround:
            case ph::kPerson: {
                const float hard = std::clamp(e.hard / 14.0f, 0.12f, 1.0f) * near_it;
                feel(out, e.hand, hard, 0.03f, 0.05f + 0.08f * hard);
                if (e.hard > 9) feel(out, 1 - e.hand, 0.4f * hard, 0.02f, 0.05f);
                if (e.hard > 3.5f) hear(out, kThud, e.at);
                break;
            }
            case ph::kLost: feel(out, e.hand, 0.30f, 0.03f, 0.03f); break;
            default: break;
        }
    }
};

}  // namespace tvr::people_play
