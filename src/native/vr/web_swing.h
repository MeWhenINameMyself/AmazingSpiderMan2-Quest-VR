// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.4 Physics swinging (option swing_style 0, the default; the owner's 0.6.3 test: "shooting a web must not auto-jump:
// shoot a web, then pull to enter the swing"): the port's own web from the hand that shot it. It flies out along the
// hand at 110 m/s, holds where the scene's depth shows a surface along it within the game's own reach (SilkPredLen
// 4000 units = 40 m) or, with web_attach "Anywhere", in the air at that reach (as the game: the sky included); with
// "Buildings only" a web that meets nothing falls away. Held, it is a rope: slack while the hand is nearer than its
// length, and once it bears him the swing on it is swing_physics.h's (swing_drive.cpp gives the game his speed, and the
// web's end as its swing's pivot: game_events.h set_swing_anchor). From the ground the pull that starts it is motion.cpp's
// (MotionEvents.web_pulled); in the air a web that holds bears him at once.
// What the references gave (the owner's): SpidyVR (air anchors at most reach, a rope that only pulls, a yank of the hand
// starts it), the openRAC port's fling (a hard yank along the swing), the GameCube Spider-Man 2 VR's web-swing.lua (the
// rope taken in by the hand's pull, never written to the game mid-swing; its feel_tension: web_strand.h WebTension).
// 0.6.5 (the owner: webs attach to the BUILDINGS by default, "as proper as possible"; a web that hits nothing falls away
// into the distance and fades; it shoots out with the game's twirl first, then holds, taut, in the hand): where it holds
// is the game's own collision along the shot first (swing_drive.h swing_drive_web_ray, with the aim's help round it),
// the scene's depth second (shot_decided); it reaches kWebReach; it flies out in the game's twirl (web_strand.h web_twirl).
// 0.6.8 (the owner: webs should catch buildings much farther): kWebReach 100 m, SpidyVR's web range (logs 13/14: half the
// shots met nothing within 50 m, and those that held were caught 40..56 m off on average, hard against that reach); a far
// web flies faster past its first 40 m (web_flown), so it holds as soon as a 70 m one did.
// Pure functions (tests/web_test.cpp); tasm2vr.cpp drives it: the room (tracking, metres, +y up) as it lies now.
#pragma once
#include <algorithm>
#include <cmath>

#include "vr/web_strand.h"
#include "xr.h"

namespace tvr {

constexpr float kWebSpeed = 140.0f;   // m/s out of the wrist (0.6.3/0.6.4: 110; 0.6.5 quicker to hold, the owner: responsive)
// metres a web reaches (0.6.4: 40, the game's own swing reach, MCSettings SilkPredLen 4000 units; 0.6.5, webs on the
// buildings by default: a building across the avenue or up ahead too: 50; 0.6.8: 100, SpidyVR's web range, its default)
constexpr float kWebReach = 100.0f;
// 0.6.8 a web flies its first kWebFarFrom metres at kWebSpeed (as 0.6.5: every web as near as before looks and holds as
// it did), on past it at kWebFarSpeed: a web 100 m out holds in 0.49 s (at kWebSpeed alone: 0.71)
constexpr float kWebFarFrom = 40.0f;
constexpr float kWebFarSpeed = 300.0f;
// metres a web has flown `t` seconds after the shot, and the seconds it takes to fly `d` metres
inline float web_flown(float t) {
    if (!(t > 0) || !std::isfinite(t)) return 0.0f;
    const float near = kWebFarFrom / kWebSpeed;
    return t <= near ? t * kWebSpeed : kWebFarFrom + (t - near) * kWebFarSpeed;
}
inline float web_flight(float d) {
    if (!(d > 0) || !std::isfinite(d)) return 0.0f;
    return d <= kWebFarFrom ? d / kWebSpeed : kWebFarFrom / kWebSpeed + (d - kWebFarFrom) / kWebFarSpeed;
}
constexpr float kWebQuick = 1.7f;     // 1.0.1 (M6, option web_straight): this much faster all the way
constexpr float kWebNearest = 1.5f;   // a surface nearer than this along the shot is the hand's own wall: not held
constexpr float kAirReach = 30.0f;    // a web held in the air sticks this far out (a shorter rope: a rounder, quicker swing)
constexpr float kAirLeastUp = 0.42f;  // ... and is at least this steep (sin 25 degrees): a swing hangs
constexpr float kWebFallSeconds = 0.35f;  // a web let go drops away this long
constexpr float kWebMissSeconds = 0.9f;   // 0.6.5 a web that met nothing flies on, falls away into the distance and fades
constexpr float kWebMissDrift = 24.0f;    // ... going on out at first this fast (m/s), slowing
constexpr float kAnchorLeastAbove = 2.5f;  // the game's swing is given the anchor only this far above him at least ...
constexpr float kAnchorNearest = 3.0f;     // ... this far from him at least ...
constexpr float kAnchorFarthest = kWebReach + 5.0f;  // ... and no farther (the web's reach, and a little; 0.6.7: 55)

enum class RopeState : int { kNone = 0, kFlying = 1, kHeld = 2, kSwinging = 3, kFalling = 4 };

// 0.6.9 (fix15; the owner: "I definitely was hitting buildings with the web. They just weren't sticking"): a web held but
// not swung on yet (kHeld) that he has left far behind lets go. 0.6.4 cut it past 65 m (its reach was 40, then 50: 15 m
// past the reach); 0.6.8 raised the reach to 100 m and kept the 65, so EVERY web that caught past 65 m was let go on the
// very frame it caught (logs_15: 5-7 a 10 s held past 50 m, caught 68-80 m off on average, almost none pulled on). Now:
// left behind only once its rope is kLeftBehindPast longer than it was as it caught, and never under 0.6.4's 65 m.
constexpr float kLeftBehindLeast = 65.0f;  // metres: 0.6.4's (a near web, as ever)
constexpr float kLeftBehindPast = 15.0f;   // metres farther than at the catch (0.6.4's margin past its reach)
inline bool web_left_behind(float length, float span_at_catch) {
    if (!std::isfinite(length)) return true;
    const float catch_at = std::isfinite(span_at_catch) ? std::max(0.0f, span_at_catch) : 0.0f;
    return length > std::max(kLeftBehindLeast, catch_at + kLeftBehindPast);
}

// The scene's depth along a shot (Overlay::web_answer): how many of its points the picture had, and the first surface
// met (metres along the shot from where it left the hand).
struct RayAnswer {
    int seen = 0;
    bool hit = false;
    float dist = 0;
    float lo = 0, hi = 0;  // hit: the stretch it lies in (the asked points before and after it)
    // 0.6.5: how far along the shot the picture showed it free (metres; a "nothing" says nothing past it), and a hit off
    // the shot's own line (the aim's help: the game's world rays round it): its way from where the shot left the hand
    float clear_to = 0;
    quest::Vec3 way{0, 0, 0};
    int ring = -1;  // 0.6.9: the world's hit: -1 on the shot's own line, 0.. a ring of the aim's help round it
};

// A shot's way for a web held in the air: its heading kept, lifted to kAirLeastUp at least.
inline quest::Vec3 air_dir(quest::Vec3 d) {
    const float l = quest::length(d);
    if (!(l > 1e-4f) || !std::isfinite(l)) return quest::Vec3{0, kAirLeastUp, -std::sqrt(1 - kAirLeastUp * kAirLeastUp)};
    d = d * (1.0f / l);
    if (d.y >= kAirLeastUp) return d;
    float fx = d.x, fz = d.z;
    const float fl = std::sqrt(fx * fx + fz * fz);
    if (fl < 1e-4f) fx = 0, fz = -1;  // (straight down: ahead)
    else fx /= fl, fz /= fl;
    const float flat = std::sqrt(1 - kAirLeastUp * kAirLeastUp);
    return quest::Vec3{fx * flat, kAirLeastUp, fz * flat};
}

// Where a shot holds: on the surface the depth met, or (Anywhere, attach 0) in the air at the reach along air_dir;
// with Buildings only (attach 1) nowhere unless a surface was met. `answered`: the depth has spoken (false: it never
// will, e.g. the shot went out of every picture: Anywhere holds in the air, Buildings only does not).
struct WebHold {
    bool holds = false;
    bool surface = false;
    float dist = 0;
    quest::Vec3 dir;
};
inline WebHold web_hold(quest::Vec3 dir, const RayAnswer& a, bool answered, int attach) {
    WebHold w;
    w.dir = dir;
    if (answered && a.hit && std::isfinite(a.dist) && a.dist >= kWebNearest && a.dist <= kWebReach + 1.0f) {
        w.holds = w.surface = true;
        w.dist = a.dist;
        const float l = quest::length(a.way);
        if (l > 0.5f && std::isfinite(l)) w.dir = a.way * (1.0f / l);  // (a ray of the aim's help: its own way)
        return w;
    }
    if (attach == 1) return w;
    w.holds = true;
    w.dir = air_dir(dir);
    w.dist = kAirReach;
    return w;
}

// 0.6.5 what is known along a shot: the game's world (its collision, wherever the eyes look: swing_drive.h
// swing_drive_web_ray) and the scene's depth (what the eyes saw: Overlay::web_answer). Each: not yet, met something, met
// nothing as far as it can tell, or cannot answer (no calls into the game this run / the shot out of every picture).
enum class Heard : int { kWaiting = 0, kHit = 1, kNothing = 2, kCannot = 3 };
struct ShotHeard {
    Heard world = Heard::kWaiting, depth = Heard::kWaiting;
    RayAnswer w, d;
};
// Whether the shot is decided now, and on what (`out`, for WebRope::answer).
// 0.6.9 (inputs N; the owner: "when a web looks like its hitting a wall, it doesnt attach, which is lame. if it hits the
// wall, ATTACH it"): the attach follows the DRAWN web. Its tip flies the shot's own line (WebRope::strand), so:
//  - a surface ON that line holds it where the tip meets it: the game's collision ray along it (the world's own line) or the
//    scene's depth along it (the picture), the nearer of the two (the picture's only when kNearerBy nearer: the depth's
//    precision); each waits for the other's word only until the tip gets there (no time lost: it holds as it arrives);
//  - the aim's help (the world's rings round the line, a building above) only once the line itself met nothing in the
//    picture, or the tip has flown kHelpFlown without its word;
//  - "nothing" only once neither can still show a surface on the line: the world met nothing (or cannot say) and the
//    picture saw nothing, or the tip has flown `nothing_by` (Buildings only: the reach; Anywhere: where it holds in the air).
// Until 0.6.8 the world's "nothing" decided at once, before the picture had spoken: a building the game's collision lacks
// there (far ones, not loaded) was flown through and fell away though it stood in the picture; and the world's hit decided
// at once even with a nearer wall in the picture: the web flew through that wall.
constexpr float kHelpFlown = 10.0f;  // metres
constexpr float kNearerBy = 1.5f;    // metres
inline bool shot_decided(const ShotHeard& s, RayAnswer& out, float flown, float nothing_by) {
    out = RayAnswer{};
    const bool w_own = s.world == Heard::kHit && s.w.ring < 0;
    const bool w_help = s.world == Heard::kHit && s.w.ring >= 0;
    const bool d_hit = s.depth == Heard::kHit;
    if (w_own || d_hit) {
        const bool use_d = d_hit && (!w_own || s.d.dist < s.w.dist - kNearerBy);
        const RayAnswer& a = use_d ? s.d : s.w;
        const bool other_spoke = use_d ? s.world != Heard::kWaiting : s.depth != Heard::kWaiting;
        if (other_spoke || !(flown < a.dist - 0.5f)) {
            out = a;
            return true;
        }
        return false;
    }
    const bool depth_spoke = s.depth != Heard::kWaiting;
    if (w_help && (depth_spoke || flown >= kHelpFlown)) {
        out = s.w;
        return true;
    }
    if (!w_help && s.world != Heard::kWaiting && (depth_spoke || flown >= nothing_by)) {
        out.seen = std::max(s.w.seen, s.d.seen);
        return true;
    }
    return false;
}
// (0.6.5's call: the tip not yet out, Buildings only)
inline bool shot_decided(const ShotHeard& s, RayAnswer& out) { return shot_decided(s, out, 0.0f, kWebReach); }
// 0.6.9: why a shot met nothing (its log line)
inline const char* shot_nothing_why(const ShotHeard& s) {
    if (s.world == Heard::kNothing && s.depth == Heard::kNothing) return "neither the game's collision nor the picture had a surface on its line";
    if (s.world == Heard::kNothing) return "the game's collision had none on its line, and the picture never showed its line";
    if (s.world == Heard::kCannot && s.depth == Heard::kNothing) return "the picture had no surface on its line (the game's rays unable)";
    if (s.world == Heard::kCannot) return "neither could tell (the game's rays unable, its line out of the picture)";
    return "nothing known before it flew its reach";
}
// 0.6.5 what the picture's first answer says when it met nothing: "nothing" only when it showed the shot clear most of
// its reach (up to 0.6.4 four points were enough, all near the hand: a building above the view was "nothing", log 10);
// else it waits (for the world's rays, or the web flies its reach).
constexpr float kDepthClearShare = 0.7f;
inline Heard depth_heard(const RayAnswer& a) {
    if (a.hit) return Heard::kHit;
    return a.seen >= 4 && a.clear_to >= kDepthClearShare * kWebReach ? Heard::kNothing : Heard::kWaiting;
}

// 0.6.5 the aim's help (the owner: webs attach to the buildings "as proper as possible"): the shot's own line first; where
// it meets nothing, rings of rays round it, the nearer ring first, take a building ABOVE him (a web to swing from).
// 0.6.8 (the owner: better help toward the AIMED building): a first ring 3 degrees round the shot, so a shot just past a
// building's edge holds on that building, not on a taller one beside it 6 degrees off (0.6.7's first ring: 6, 13, 21)
constexpr int kAssistRings = 4;
constexpr float kAssistDegrees[kAssistRings] = {3.0f, 6.0f, 13.0f, 21.0f};
constexpr int kAssistRays[kAssistRings] = {6, 6, 8, 8};
constexpr int kAssistMost = 1 + 6 + 6 + 8 + 8;  // rays a shot casts at most: its own line and the rings
constexpr float kAssistLeastAbove = 2.0f;  // metres over where the shot left the hand
// The k-th ray of ring `ring` round the shot `dir` (unit), `up` the world's (unit): the first one straight over the shot.
inline quest::Vec3 assist_way(quest::Vec3 dir, quest::Vec3 up, int ring, int k) {
    using quest::Vec3;
    const auto cross = [](const Vec3& a, const Vec3& b) {
        return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    };
    if (ring < 0 || ring >= kAssistRings) return dir;
    Vec3 right = cross(dir, up);
    float rl = quest::length(right);
    if (rl < 1e-3f) right = cross(dir, Vec3{up.y, up.z, up.x}), rl = quest::length(right);  // (straight up: any)
    if (!(rl > 1e-6f)) return dir;
    right = right * (1.0f / rl);
    const Vec3 over = cross(right, dir);
    const float a = kAssistDegrees[ring] * 0.017453293f;
    const float round = 6.2831853f * static_cast<float>(k) / static_cast<float>(kAssistRays[ring]) +
                        (ring % 2 == 1 ? 3.14159265f / static_cast<float>(kAssistRays[ring]) : 0.0f);
    const Vec3 v = dir * std::cos(a) + (over * std::cos(round) + right * std::sin(round)) * std::sin(a);
    const float l = quest::length(v);
    return l > 1e-6f ? v * (1.0f / l) : dir;
}
// A ray's hit: `way` from where the shot left the hand to it (metres, the world's axes), `ring` -1 the shot's own line.
struct AssistHit {
    int ring = -1;
    quest::Vec3 way;
};
// Which of `n` hits holds the web: the shot's own line's if it met something no nearer than kWebNearest; else, of the
// nearest ring with one, the hit highest over the hand (kAssistLeastAbove at least). -1: none.
inline int assist_pick(const AssistHit* hits, int n, quest::Vec3 up) {
    int best = -1;
    float best_up = 0;
    for (int i = 0; i < n; i++) {
        const AssistHit& h = hits[i];
        const float l = quest::length(h.way);
        if (!std::isfinite(l) || l < kWebNearest || l > kWebReach + 1.0f) continue;
        if (h.ring < 0) return i;
        const float rise = h.way.x * up.x + h.way.y * up.y + h.way.z * up.z;
        if (rise < kAssistLeastAbove) continue;
        if (best < 0 || h.ring < hits[best].ring || (h.ring == hits[best].ring && rise > best_up)) best = i, best_up = rise;
    }
    return best;
}

// The sag of a rope `length` long between two points `span` apart (a parabola's: its arc is span + 8 s^2 / 3 span),
// never more than a third of the span.
inline float rope_sag(float length, float span) {
    if (!(span > 1e-3f) || !(length > span) || !std::isfinite(length)) return 0.0f;
    return std::min(std::sqrt(3.0f * span * (length - span) / 8.0f), span / 3.0f);
}

// What happened to a web this frame.
struct RopeEvents {
    bool caught = false;   // it reached where it holds
    bool missed = false;   // Buildings only: it met nothing and falls away
};

// 0.6.5 how the world's up is in the room (tracking: +y)
constexpr float kRoomUp[3] = {0, 1, 0};

class WebRope {
public:
    RopeState state = RopeState::kNone;
    quest::Vec3 origin;    // where it left the wrist (the room as it lies now: place() carries it)
    quest::Vec3 dir;       // its way (unit)
    float target = kWebReach;  // metres along `dir` to where it holds
    bool decided = false;  // the depth has spoken (or the web reached its reach first)
    bool holds = false;    // ... and it holds (a surface, or the air)
    bool surface = false;
    int attach = 0;        // web_attach
    float length = 0;      // held: the rope's length (as long as it was at the catch; paid out, never taken in by
                           // the hand coming nearer, which leaves it slack; taut once he swings)
    double shot_at = -10, held_at = -10, gone_at = -10;
    float span_at_catch = 0;
    float loose = 0;       // swinging: metres the rope is from taut (swing_physics.h), for its look
    double tug_at = -10;   // ... and the last jerk on it: it quivers
    float tug = 0;         // 0..1
    // 0.6.5
    float side = 1;        // the hand that shot it: +1 his right, -1 his left (its twirl bows outward)
    WebLook look;          // 0.6.8 its own look (web_strand.h web_look; set after shoot(): 0.6.5's twirl till then)
    bool missed = false;   // falling: it met nothing (or was let go on its way): it flies on, falls away and fades
    bool loose_known = false;
    quest::Vec3 loose_at;  // let go of: where the hand let go, from `origin` (that end falls; where it sticks holds)

    bool live() const { return state == RopeState::kFlying || state == RopeState::kHeld || state == RopeState::kSwinging; }
    bool holding() const { return state == RopeState::kHeld || state == RopeState::kSwinging; }
    quest::Vec3 end() const { return origin + dir * target; }
    float flown(double now) const {
        return web_flown(static_cast<float>(now - shot_at)) * quick;  // (0.6.8: faster past kWebFarFrom)
    }
    // How far it has flown for shot_decided's waits (the aim's help gets as long as ever: metres at the plain speed), until it
    // is as far as it goes.
    float heard_by(double now, float nothing_by) const {
        const float f = flown(now);
        return f >= nothing_by ? f : f / quick;
    }
    float quick = 1;  // 1.0.1 (M6): kWebQuick with straight webs

    void shoot(quest::Vec3 from, quest::Vec3 way, int attach_mode, double now, float hand_side = 1) {
        *this = WebRope{};
        const float l = quest::length(way);
        state = RopeState::kFlying;
        origin = from;
        dir = l > 1e-4f && std::isfinite(l) ? way * (1.0f / l) : quest::Vec3{0, 0, -1};
        attach = attach_mode;
        target = kWebReach;
        shot_at = now;
        side = hand_side < 0 ? -1.0f : 1.0f;
    }
    // The room moved past the web (his body carried through the world): where its start and way lie now.
    void place(quest::Vec3 from, quest::Vec3 way) {
        const float l = quest::length(way);
        if (!(l > 1e-4f) || !std::isfinite(l) || !std::isfinite(from.x + from.y + from.z)) return;
        origin = from;
        dir = way * (1.0f / l);
    }
    // The depth's word along the shot (once; later words are ignored).
    void answer(const RayAnswer& a) {
        if (state != RopeState::kFlying || decided) return;
        const WebHold w = web_hold(dir, a, true, attach);
        decided = true;
        holds = w.holds;
        surface = w.surface;
        if (w.holds) {
            dir = w.dir;
            target = w.dist;
        }
    }
    // A frame: `shooter` the wrist now (room).
    RopeEvents step(quest::Vec3 shooter, double now) {
        RopeEvents ev;
        if (state == RopeState::kFlying) {
            const float out = flown(now);
            if (!decided && out >= kWebReach) {  // the depth never spoke: Anywhere holds in the air, Buildings only not
                const WebHold w = web_hold(dir, RayAnswer{}, false, attach);
                decided = true;
                holds = w.holds;
                surface = false;
                if (w.holds) dir = w.dir, target = w.dist;
            }
            if (decided && holds && out >= target) {
                state = RopeState::kHeld;
                held_at = now;
                length = span_at_catch = quest::length(end() - shooter);
                ev.caught = true;
            } else if (decided && !holds && out >= kWebReach) {
                state = RopeState::kFalling;
                gone_at = now;
                missed = true;
                ev.missed = true;
            }
        } else if (state == RopeState::kHeld) {
            length = std::max(length, quest::length(end() - shooter));  // paid out as the hand goes further
        } else if (state == RopeState::kSwinging) {
            length = quest::length(end() - shooter) + loose;
        } else if (state == RopeState::kFalling && now - gone_at > (missed ? kWebMissSeconds : kWebFallSeconds)) {
            state = RopeState::kNone;
        }
        return ev;
    }
    // The pull: he swings on it now (taut).
    void swing() {
        if (state == RopeState::kHeld) state = RopeState::kSwinging;
    }
    // He stands again with it still in hand: it holds, and bears nothing.
    void stand() {
        if (state == RopeState::kSwinging) state = RopeState::kHeld;
        loose = 0;
    }
    // Let go (the trigger, a fight, a menu): it drops away. 0.6.5: held, from `hand` (where it was let go: that end falls,
    // where it sticks holds); on its way, it flies on and falls away as a web that met nothing.
    void let_go(double now, const quest::Vec3* hand = nullptr) {
        if (state == RopeState::kNone || state == RopeState::kFalling) return;
        if (state == RopeState::kFlying) {
            target = std::min(target, flown(now));  // (cut where its tip is)
            missed = true;
        } else if (hand != nullptr && std::isfinite(hand->x + hand->y + hand->z)) {
            loose_known = true;
            loose_at = *hand - origin;
        }
        state = RopeState::kFalling;
        gone_at = now;
    }
    // The strand to draw from the wrist `shooter` now (web_strand.h build_strand).
    WebStrand strand(quest::Vec3 shooter, double now) const {
        WebStrand s;
        if (state == RopeState::kNone) return s;
        s.from = shooter;
        s.on = true;
        if (state == RopeState::kFlying) {
            const float reach = decided ? target : kWebReach;
            const float out = std::min(flown(now), reach);
            s.to = origin + dir * out;
            s.slack = 0.015f * out * look.sag;  // flying, it hangs a little behind its tip
            // 0.6.5 the game's twirl (0.6.8 this shot's own, and its ripple running out along it)
            web_fly(s, look, out / std::max(reach, 0.1f), quest::length(s.to - shooter), static_cast<float>(now - shot_at), side);
        } else if (state == RopeState::kFalling && missed) {
            // 0.6.5 (the owner: webs that hit nothing "fall away into the distance and fade"): its tip flies on, slowing,
            // and drops; the end at his wrist leaves it and follows; it fades out
            // (it goes on out level, never on up: a web with nothing to hold arcs down and away)
            const float t = static_cast<float>(now - gone_at);
            const float drop = 0.5f * 9.81f * t * t;
            const float travel = kWebMissDrift * t * std::max(0.0f, 1.0f - 0.5f * t / kWebMissSeconds);
            const quest::Vec3 up{kRoomUp[0], kRoomUp[1], kRoomUp[2]};
            const quest::Vec3 down = up * -1.0f;
            const float rise = dir.x * up.x + dir.y * up.y + dir.z * up.z;
            const quest::Vec3 tip = origin + dir * target + (dir - up * std::max(0.0f, rise)) * travel;
            s.to = tip + down * drop;
            const float e = std::clamp(t / 0.45f, 0.0f, 1.0f);
            const float follow = e * e * (3.0f - 2.0f * e);
            const quest::Vec3 tail = origin + (tip - origin) * 0.55f + down * (0.8f * drop);
            s.from = shooter + (tail - shooter) * follow;
            const float span = quest::length(s.to - s.from);
            s.slack = std::min(0.04f * span + 0.6f * drop, span / 3.0f);
            const float k = t / kWebMissSeconds;
            s.alpha = std::clamp(1.0f - k * k, 0.0f, 1.0f);
            web_twirl(s, 1.0f, span, side, look);
            s.bow *= 1.0f - follow;  // (the last of its twirl)
        } else if (state == RopeState::kFalling) {
            const float t = static_cast<float>(now - gone_at);
            const float drop = 0.5f * 9.81f * t * t;
            if (loose_known) {  // 0.6.5: where it sticks holds; the end his hand let go of falls
                s.from = origin + loose_at - quest::Vec3{0, drop, 0};
                s.to = end();
                const float span = quest::length(s.to - s.from);
                s.slack = std::min(0.05f * span + 2.0f * drop, span / 3.0f);
                if (surface) s.splat = web_splat_size(look, quest::length(end() - origin)), s.splat_seed = look.seed;  // 0.6.8
            } else {
                s.to = end() - quest::Vec3{0, drop, 0};
                const float span = quest::length(s.to - shooter);
                s.slack = std::min(0.05f * span + 2.0f * drop, span / 3.0f);
            }
            s.alpha = std::clamp(1.0f - t / kWebFallSeconds, 0.0f, 1.0f);
        } else {
            s.to = end();
            const float span = quest::length(s.to - shooter);
            s.slack = state == RopeState::kSwinging ? rope_sag(span + loose, span) : rope_sag(length, span);
            // a jerk runs along it: it quivers, and is still again in half a second
            const double since = now - tug_at;
            if (since >= 0 && since < 0.6) {
                s.slack += 0.05f * tug * std::min(1.0f, span / 8.0f) *
                           static_cast<float>(std::exp(-since * 7.0) * std::sin(since * 6.2831853 * 11.0));
            }
            // 0.6.5 the twirl straightens into the line (0.6.8 this shot's own flick, a ripple running back to the hand as
            // it snaps taut, and the splat where it sticks)
            web_catch(s, look, static_cast<float>(now - held_at), span, side, surface);
        }
        const float len = quest::length(s.to - s.from);
        s.on = std::isfinite(len) && len > 0.05f && s.alpha > 0.01f;
        return s;
    }
};

// Whether the game's swing may take the web's end as its hold point (game_events.h set_swing_anchor): world points
// in game units, `up_axis` / `up_sign` the world's up, `per_metre` units in a metre. Above him by kAnchorLeastAbove at
// least (a swing hangs: an anchor below him is the game's own pick), kAnchorNearest..kAnchorFarthest from him, finite.
inline bool anchor_for_game(const float anchor[3], const float player[3], int up_axis, float up_sign, float per_metre) {
    if (up_axis < 0 || up_axis > 2 || !(per_metre > 1e-3f) || !std::isfinite(per_metre)) return false;
    float d2 = 0;
    for (int i = 0; i < 3; i++) {
        if (!std::isfinite(anchor[i]) || !std::isfinite(player[i]) || std::fabs(anchor[i]) > 1e7f) return false;
        const float d = (anchor[i] - player[i]) / per_metre;
        d2 += d * d;
    }
    const float above = (anchor[up_axis] - player[up_axis]) * up_sign / per_metre;
    const float dist = std::sqrt(d2);
    return above >= kAnchorLeastAbove && dist >= kAnchorNearest && dist <= kAnchorFarthest;
}

}  // namespace tvr
