// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/swing_drive.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

#include "core/crash.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/climb.h"
#include "vr/player.h"
#include "vr/glide_flight.h"
#include "vr/grapple_pull.h"
#include "vr/swing_physics.h"
#include "vr/web_swing.h"

namespace tvr {
namespace {

using quest::Vec3;
constexpr std::uint32_t kBias = kGameLoadBias;
constexpr std::uint32_t kPlayer = 0x134f4b0;        // -> the player
constexpr std::uint32_t kWorldHolder = 0x134f4bc;   // -> +0x48: the collision world
constexpr std::uint32_t kSwingUpdate = 0x2dae3c, kReadyUpdate = 0x2cb8a4;
constexpr std::uint32_t kGlobalNew = 0x1a63ac;      // (bytes)
// the state types (body_state.h): 17 ReadySwing, 19 Swing, 20 SwingOut, 21 StraightUp, 32 every jump and fall
constexpr int kReady = 17, kSwing = 19, kOut = 20, kAir = 32;
constexpr float kRiseAfter = 15.0f, kFallAfter = 22.0f;  // m/s2 once the web is let go

std::mutex g_lock;
DriveAsk g_ask;
DriveState g_state;
DriveStats g_stats;
Vec3 g_zip;
double g_zip_until = -1;
bool g_zip_set = false;  // 0.6.5 a launch: his speed becomes g_zip (swing_drive_launch)
bool g_zip_look = false; // 0.6.11 ... the zip where he looks (swing_drive_look)
Vec3 g_boost;            // 0.6.8 a web zip in the air, for the next step on the web (swing_drive_boost)
double g_boost_until = -1;
bool g_boost_together = false;  // 1.0.1 (item 56) ... by both hands together (swing_physics.h zip_begin `together`)

// the game's thread only
bool g_inside = false;
bool g_riding = false;
SwingState g_s;
SwingTuning g_tune;            // 1.0.1 (item 56) ... as its last step had it (leave)
SwingBlock g_block;
Vec3 g_last_at, g_last_move;
float g_last_dt = 0;
double g_stood_since = -1;
float g_lowest = 0;
Vec3 g_air_v;                 // his speed in the air as of the last step
double g_air_at = -10;
bool g_leaving = false;       // let go: the speed to go on with, until the game has him in the air
Vec3 g_leave_v;
double g_leave_until = -1;
bool g_flying = false;        // ... and it goes on
float g_fly_level = 0;
glide::State g_glide;         // 1.0.1 (item 67, glide_flight.h)
glider::Glider g_board;       // 1.0.1 (item 80, glider.h): the Goblin's glider ...
glider::Told g_board_told;    // ... what is said of it
int g_board_calls = 0, g_board_leaves = 0;  // the asks heard
double g_board_jump_at = -10, g_board_feet_since = -1, g_board_other_since = -1;
int g_board_tries = 0;        // jumps asked for in a row that did not take him off his feet
bool g_board_air = false;     // the last step had him in the air on it
flight::Told g_flight;        // 1.0.1 (item 89b, flight.h): his flight ...
Vec3 g_flight_v;              // ... its speed (m/s)
std::uint32_t g_flight_of = 0;  // ... and whose it is
double g_straight_until = -1; // 0.6.11 a zip where he looks: hardly falling until then (swing_physics.h kLookStraight)
double g_step_at = -10;
std::uint32_t g_buffer = 0;   // guest memory for a ray

// 0.6.5 the webs' world rays (swing_drive_web_ray): what each hand's last shot asks, and the answer (under g_lock)
struct WebRayJob {
    int id = 0;               // 0: nothing asked
    int stage = 0;            // what is cast next: 0 the shot's own line and the first ring, then each wider ring
    Vec3 from, dir;           // world, game units; unit
    float reach = 0;          // metres
    AssistHit hits[kAssistMost];  // (0.6.8: 4 rings)
    Vec3 at[kAssistMost];
    int n = 0, rays = 0;
};
WebRayJob g_rays[2];
WebRayHeard g_heard[2];

using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);

std::uint32_t rd(std::uint32_t a) { return guest::read_u32(a); }
// a speed asked for, held to `most` m/s (1.0.1: never refused)
Vec3 held_to(const Vec3& v, float most) {
    const float l = quest::length(v);
    return l > most ? v * (most / l) : v;
}

double clock_now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool calls_allowed() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseSwingCall);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "vr: Physics swinging is the game's own pendulum this run: the last run crashed in its step");
    }
    return g_host.cpu_call != nullptr && !s_blocked;
}
std::uint32_t game_call(std::uint32_t target, const std::uint32_t* args, unsigned long n) {
    crash::Phase phase(crash::kPhaseSwingCall);
    return reinterpret_cast<CallFn>(g_host.cpu_call)(target, args, n);
}

// The movement component (player+0x16c): his own way (+0xa0, unit) and speed (+0xac, at most +0xb0), and a fall along the
// gravity's way (+0xb4, unit): its speed +0xc4 (under 0 he rises), growing by +0xc8 a second.
struct Mover {
    float* way = nullptr;       // +0xa0..+0xb0
    float* down = nullptr;      // +0xb4..+0xc8
    std::uint32_t at = 0;
    bool find(std::uint32_t player) {
        at = player != 0 ? rd(player + 0x16c) : 0;
        if (at == 0 || (at & 3u) != 0) return false;
        way = guest_ptr<float>(at + 0xa0);
        down = guest_ptr<float>(at + 0xb4);
        return way != nullptr && down != nullptr;
    }
    float& speed() const { return way[3]; }
    float& top() const { return way[4]; }
    float& falling() const { return down[4]; }
    float& weight() const { return down[5]; }
    Vec3 total(float sc) const {
        const Vec3 v = (Vec3{way[0], way[1], way[2]} * way[3] + Vec3{down[0], down[1], down[2]} * down[4]) * (1.0f / sc);
        return swing_detail::finite(v) ? v : Vec3{0, 0, 0};
    }
    void set_way(const Vec3& v, float sc) const {  // (m/s) all of it his own
        const float l = quest::length(v);
        if (l > 0.02f) way[0] = v.x / l, way[1] = v.y / l, way[2] = v.z / l;
        speed() = l * sc;
        if (!(top() >= speed())) top() = speed();
    }
    // a throw: the level part his own, the rest the fall's, as the game's jumps have it (0.6.5: `heavy`, the option
    // swing_weight, his weight in the air off the web too)
    void set_throw(const Vec3& v, const Vec3& up, float sc, float heavy = 1) const {
        const Vec3 g{down[0], down[1], down[2]};
        const float rise = swing_detail::dot(v, up);
        if (!(swing_detail::dot(g, up) < -0.9f)) return set_way(v, sc);
        set_way(v - up * rise, sc);
        falling() = -rise * sc;
        weight() = (rise > 0 ? kRiseAfter : kFallAfter) * heavy * sc;
    }
    bool wall(Vec3& out) const {
        const auto* touch = guest_ptr<const std::uint8_t>(at + 0x5d);
        const float* n = guest_ptr<const float>(at + 0x80);
        if (touch == nullptr || n == nullptr || *touch == 0) return false;
        out = Vec3{n[0], n[1], n[2]};
        const float l = quest::length(out);
        if (!(l > 0.5f && l < 2.0f)) return false;
        out = out * (1.0f / l);
        return true;
    }
    // (as climb.cpp's) something holds him in the air: the game's "falling" (more than 100 ms off his feet), as long as they touch
    // nothing: a fall of none is no landing then
    void off_feet() const {
        const auto* feet = guest_ptr<const std::uint8_t>(at + 0x5c);
        auto* ms = guest_ptr<std::int32_t>(at + 0xd8);
        if (feet != nullptr && ms != nullptr && *feet == 0 && *ms < 200) *ms = 200;
    }
};

Vec3 up_of(const DriveAsk& a) {
    Vec3 u{0, 0, 0};
    (a.up_axis == 0 ? u.x : a.up_axis == 1 ? u.y : u.z) = a.up_sign;
    return u;
}

// The ray the game's own swing casts (d3.txt: the world's slot +0x3c, the nearest hit with its point) from `a` to `b`
// (world, game units): 1 met something (`hit` its point), 0 nothing, -1 could not cast it.
int world_ray(std::uint32_t player, const Mover& m, const Vec3& a, const Vec3& b, Vec3& hit) {
    if (!calls_allowed()) return -1;
    const std::uint32_t holder = rd(kWorldHolder + kBias);
    const std::uint32_t world = holder != 0 ? rd(holder + 0x48) : 0;
    const std::uint32_t table = world != 0 ? rd(world) : 0;
    const std::uint32_t fn = table >= kBias ? rd(table + 0x3c) : 0;
    if (fn < kBias || player == 0 || m.at == 0) return -1;
    if (g_buffer == 0) {
        const std::uint32_t bytes = 0x90;
        g_buffer = game_call(kGlobalNew + kBias, &bytes, 1);
    }
    auto* mem = g_buffer != 0 ? guest_ptr<unsigned char>(g_buffer) : nullptr;
    if (mem == nullptr) return -1;
    std::memset(mem, 0, 0x90);
    const float ends[6] = {a.x, a.y, a.z, b.x, b.y, b.z};
    std::memcpy(mem, ends, sizeof ends);
    const std::uint32_t far = 0x7f7fffffu;
    std::memcpy(mem + 0x20 + 0x24, &far, 4);
    const std::uint32_t args[7] = {world, g_buffer, g_buffer + 12, 1, 0x77, g_buffer + 0x20, rd(m.at + 0x4c)};
    const std::uint32_t met = game_call(fn, args, 7);
    if ((met & 0xff) == 0) return 0;
    float p[3];
    std::memcpy(p, mem + 0x20 + 8, sizeof p);
    hit = Vec3{p[0], p[1], p[2]};
    return swing_detail::finite(hit) ? 1 : 0;
}

// How far his feet are over what is under him: the world's ray from his hips down. NAN: nothing within 16 m.
float height_under(std::uint32_t player, const Mover& m, const Vec3& at, const Vec3& up, float sc) {
    Vec3 p;
    const int met = world_ray(player, m, (at + up * 0.9f) * sc, (at - up * 16.0f) * sc, p);
    if (met < 0) return NAN;
    std::lock_guard<std::mutex> hold(g_lock);
    g_stats.rays++;
    if (met == 0) return NAN;
    const float h = swing_detail::dot(at - p * (1.0f / sc), up);
    if (!std::isfinite(h) || h < -1.0f || h > 16.5f) return NAN;
    g_stats.ray_hits++;
    return std::max(h, 0.0f);
}

// 0.6.5 each hand's web just shot, along the world: one stage of its rays a step (web_swing.h assist_way: the shot's own
// line and the first ring, then the next ring), until one holds it (assist_pick) or none can.
void web_rays(std::uint32_t player, const Mover& m, const DriveAsk& ask) {
    const float sc = ask.per_metre;
    const Vec3 up = up_of(ask);
    for (int h = 0; h < 2; h++) {
        WebRayJob job;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            job = g_rays[h];
        }
        if (job.id == 0) continue;
        WebRayHeard heard;
        heard.id = job.id;
        bool cannot = !(sc > 1);
        const auto cast = [&](int ring, const Vec3& way) {
            if (cannot || job.n >= static_cast<int>(sizeof job.hits / sizeof job.hits[0])) return;
            Vec3 p;
            const int met = world_ray(player, m, job.from + way * (0.25f * sc), job.from + way * (job.reach * sc), p);
            job.rays++;
            if (met < 0) {
                cannot = true;
                return;
            }
            if (met == 0) return;
            job.hits[job.n] = AssistHit{ring, (p - job.from) * (1.0f / sc)};
            job.at[job.n++] = p;
        };
        if (job.stage == 0) cast(-1, job.dir);
        const int ring = job.stage;
        if (ring < kAssistRings) {
            for (int k = 0; k < kAssistRays[ring]; k++) cast(ring, assist_way(job.dir, up, ring, k));
        }
        const int pick = cannot ? -1 : assist_pick(job.hits, job.n, up);
        heard.rays = job.rays;
        if (cannot) {
            heard.state = 3;
        } else if (pick >= 0) {
            heard.state = 1;
            heard.ring = job.hits[pick].ring;
            heard.at[0] = job.at[pick].x, heard.at[1] = job.at[pick].y, heard.at[2] = job.at[pick].z;
        } else if (ring + 1 >= kAssistRings) {
            heard.state = 2;
        }
        std::lock_guard<std::mutex> hold(g_lock);
        if (g_rays[h].id != job.id) continue;  // (shot again meanwhile)
        g_stats.web_rays += job.rays - g_rays[h].rays;
        if (heard.state == 0) {
            job.stage++;
            g_rays[h] = job;
            continue;
        }
        g_rays[h] = WebRayJob{};
        g_heard[h] = heard;
        (heard.state == 1 ? (heard.ring < 0 ? g_stats.web_hits : g_stats.web_helped)
                          : heard.state == 2 ? g_stats.web_nothing : g_stats.web_cannot)++;
    }
}

bool take_zip(Vec3& v, double now) {
    std::lock_guard<std::mutex> hold(g_lock);
    if (now > g_zip_until) return false;
    if (g_zip_set) {  // (a launch: aimed, so his speed is the throw's; along it, more if he has more already)
        const float s = quest::length(g_zip);
        const Vec3 way = s > 1e-3f ? g_zip * (1.0f / s) : Vec3{0, 0, 0};
        v = way * std::max(s, swing_detail::dot(v, way));
    } else {
        v = v + g_zip;
    }
    g_zip_until = -1;
    g_zip_set = false;
    if (g_zip_look) g_straight_until = now + kLookStraight;  // 0.6.11
    g_zip_look = false;
    g_stats.zips++;
    return true;
}

// 0.6.11 a zip where he looks, asked and not in the air yet (the game still ends its swing): its speed
bool look_waits(Vec3& v, double now) {
    std::lock_guard<std::mutex> hold(g_lock);
    if (!g_zip_look || now > g_zip_until) return false;
    v = g_zip;
    return true;
}
void look_on(const Mover& m, const Vec3& v, float sc) {
    if (!(sc > 1)) return;
    m.set_way(v, sc);
    m.falling() = m.weight() = 0;
}

// 0.6.8 a web zip in the air: begun on the swing (swing_physics.h zip_begin: given along it over kZipBurst)
void take_boost(SwingState& s, double now) {
    std::lock_guard<std::mutex> hold(g_lock);
    if (now > g_boost_until) return;
    zip_begin(s, g_boost, g_boost_together);
    g_boost = Vec3{0, 0, 0};
    g_boost_until = -1;
    g_boost_together = false;
    g_stats.zips++;
}

// 1.0.1 (item 56) for the log: webs that caught him past his top speed, and the fastest of them
void note_catch(float v, const SwingTuning& t) {
    if (!(v > t.most + 0.5f)) return;
    std::lock_guard<std::mutex> hold(g_lock);
    g_stats.fast_catches++;
    g_stats.fast_catch = std::max(g_stats.fast_catch, v);
}

// A step on the web, after the game's own state has had its say (`state`: the Swing state; 0: ReadySwing, or with `air`
// a jump or a fall the game has not made a swing of yet: the web bears him from the moment it holds).
// 1.0.1 (item 104, grapple_pull.h): one step of the grapple's pull in the swing's place. What it is at stays until the ask is gone.
int g_haul = 0;
bool haul_step(const DriveAsk& ask, std::uint32_t player, const Mover& m, const Vec3& at, const SwingIn& in, float big, float fall, float sc, float dt) {
    if (!ask.haul) return g_haul = 0, false;
    if (g_haul == 3) return false;  // (at the hooks: he hangs there as on any web)
    if (g_haul == 2) {              // (over the edge: no cable holds him back until the frame has let them go)
        const Vec3 v = g_s.v;
        g_s.v = v - in.up * (fall * dt), g_s.move = (v + g_s.v) * 0.5f;
        return true;
    }
    Vec3 to{0, 0, 0}, hook{0, 0, 0};
    int n = 0;
    for (int h = 0; h < 2; h++) {
        if (in.hold[h].on) to = to + (in.hold[h].anchor - at - in.hold[h].hand), hook = hook + in.hold[h].anchor, n++;
    }
    if (n == 0) return g_haul = 0, false;
    to = to * (1.0f / static_cast<float>(n)), hook = hook * (1.0f / static_cast<float>(n));
    const grapple::Hauled r = grapple::haul(g_s.v, to, in.up, dt, big, in.wall, in.wall_out);
    const float speed = quest::length(g_s.v);
    g_haul = 1;
    if (r.left <= grapple::pull_near(speed)) {
        // a roof over the hook that he can come onto: the way over it is free, and there is a top to stand on
        g_haul = 3;
        Vec3 way = to - in.up * swing_detail::dot(to, in.up);
        if (quest::length(way) < 0.35f && in.wall) way = in.wall_out * -1.0f;
        const float l = quest::length(way);
        Vec3 none, top;
        if (l > 0.05f) {
            way = way * (1 / l);
            const Vec3 high = hook + in.up * 2.7f;
            if (world_ray(player, m, (high - way * 0.8f) * sc, (high + way * 1.3f) * sc, none) == 0 &&
                world_ray(player, m, (high + way * 1.3f) * sc, (hook + way * 1.3f - in.up * 1.6f) * sc, top) == 1) {
                g_s.v = grapple::over(swing_detail::dot(top * (1.0f / sc) - at, in.up), way, in.up, speed, fall);
                g_haul = 2;
            }
        }
        if (g_haul == 3) return false;
        g_s.move = g_s.v;
        return true;
    }
    g_s.v = r.v, g_s.move = r.move;
    return true;
}

void ride(const DriveAsk& ask, std::uint32_t player, std::uint32_t state, float dt, bool air = false) {
    Mover m;
    const float* pos = guest_ptr<const float>(player + 0x20);
    const float sc = ask.per_metre;
    if (pos == nullptr || !m.find(player) || !(sc > 1)) return;
    const Vec3 up = up_of(ask);
    const Vec3 at = Vec3{pos[0], pos[1], pos[2]} * (1.0f / sc);
    dt = std::clamp(dt, 0.001f, 0.05f);
    const double now = clock_now();
    bool began = false;
    if (!g_riding) {
        g_riding = began = true;
        g_s = SwingState{};
        g_s.v = now - g_air_at < 0.15 ? g_air_v : g_leaving && now < g_leave_until ? g_leave_v : m.total(sc);
        g_block = SwingBlock{};
        g_stood_since = -1;
        g_lowest = swing_detail::dot(at, up);
    } else if (g_last_dt > 0 && state != 0) {  // (only where his speed alone moves him: the Swing state)
        const bool b = g_block.step(g_s.v, g_last_move, (at - g_last_at) * (1.0f / g_last_dt));
        if (b) {
            std::lock_guard<std::mutex> hold(g_lock);
            g_stats.blocked++;
        }
    }
    g_leaving = g_flying = false;
    g_straight_until = -1;  // 0.6.11
    SwingIn in;
    in.up = up;
    in.steer = Vec3{ask.steer[0], ask.steer[1], ask.steer[2]};
    for (int h = 0; h < 2; h++) {
        const DriveHold& a = ask.hold[h];
        in.hold[h].on = a.on;
        in.hold[h].id = a.id;
        in.hold[h].anchor = Vec3{a.anchor[0], a.anchor[1], a.anchor[2]} * (1.0f / sc);
        in.hold[h].hand = Vec3{a.hand[0], a.hand[1], a.hand[2]} * (1.0f / sc);
        in.hold[h].turned = Vec3{a.turned[0], a.turned[1], a.turned[2]} * (1.0f / sc);  // 1.0.1 (rev_move)
    }
    in.height = height_under(player, m, at, up, sc);
    in.wall = m.wall(in.wall_out);
    take_zip(g_s.v, now);
    g_s.big = zip_big(ask.zip_strength);  // 1.0.1 (item 64), before the zip that goes by it
    take_boost(g_s, now);  // 0.6.8
    SwingTuning tune = swing_tuning(ask.boosted, ask.weight, ask.speed);
    tune.keep = ask.keep;  // 1.0.1 (item 56)
    tune.drag = ask.drag;
    g_tune = tune;
    if (began) note_catch(quest::length(g_s.v), tune);
    if (haul_step(ask, player, m, at, in, g_s.big, tune.fall, sc, dt)) {  // 1.0.1 (item 104)
        g_s.kept = -1, g_s.skimming = false, g_s.zip = Vec3{0, 0, 0}, g_s.zip_rate = g_s.over = g_s.kick = 0;
        for (int h = 0; h < 2; h++) {  // (after it each cable is as long as it is then)
            g_s.id[h] = 0, g_s.length[h] = g_s.slack[h] = g_s.loose[h] = 0;
            g_s.pull[h] = in.hold[h].on && g_haul == 1 ? grapple::kPullForce : 0;
        }
    } else {
        swing_step(g_s, at, in, tune, dt);
    }
    if (air) m.set_throw(g_s.move, up, sc, ask.weight);  // (as the game's jumps have it: a fall of none would be a landing)
    else m.set_way(g_s.move, sc), m.falling() = 0;
    m.weight() = 0;
    const int bears = g_s.pull[1] > g_s.pull[0] ? 1 : g_s.pull[0] > 0 ? 0 : in.hold[0].on ? 0 : 1;
    if (state != 0) {
        if (float* f = guest_ptr<float>(state + 0x88)) *f = quest::length(g_s.move) * sc;
        // (its own pull toward the pivot never needed: the rope as long as he is from it, and a little)
        float* pivot = guest_ptr<float>(state + 0x64);
        float* rope = guest_ptr<float>(state + 0x2c);
        const DriveHold& a = ask.hold[bears];
        const Vec3 d = in.hold[bears].anchor - at;
        if (pivot != nullptr && rope != nullptr && swing_detail::dot(d, up) > 2.0f) {
            std::copy(a.anchor, a.anchor + 3, pivot);
            *rope = (quest::length(d) + 1.0f) * sc;
        }
        // the swing goes on for as long as a web is held: its "over" (the end of its canned arc), its "stuck" (he hangs
        // still) and its "hit a wall" are the player's to say now
        if (auto* over = guest_ptr<std::uint8_t>(state + 0x18)) *over = 0;
        if (auto* stuck = guest_ptr<std::uint8_t>(player + 0x360)) *stuck = 0;
        if (auto* out = guest_ptr<std::uint32_t>(player + 0x34c)) {
            if (*out == 2) *out = 0;
        }
    }
    g_last_at = at;
    g_last_move = g_s.move;
    g_last_dt = dt;
    const bool low = std::isfinite(in.height) && in.height < 0.25f && quest::length(g_last_move) < 3.0f &&
                     swing_detail::dot(g_s.v, up) < 0.5f;
    if (!low) g_stood_since = -1;
    else if (g_stood_since < 0) g_stood_since = now;
    const float high = swing_detail::dot(at, up);
    g_lowest = std::min(g_lowest, high);
    std::lock_guard<std::mutex> hold(g_lock);
    g_state.riding = true;
    g_state.stood = low && now - g_stood_since > 0.2;
    g_state.speed = quest::length(g_s.v);
    g_state.height = in.height;
    g_state.skimming = g_s.skimming;
    for (int h = 0; h < 2; h++) g_state.pull[h] = g_s.pull[h], g_state.loose[h] = in.hold[h].on ? g_s.loose[h] : 0;
    g_state.v[0] = g_s.v.x, g_state.v[1] = g_s.v.y, g_state.v[2] = g_s.v.z;
    g_state.wall = in.wall;
    g_state.wall_normal[0] = in.wall ? in.wall_out.x : 0, g_state.wall_normal[1] = in.wall ? in.wall_out.y : 0,
    g_state.wall_normal[2] = in.wall ? in.wall_out.z : 0;
    g_state.flying = false;
    g_state.haul = g_haul;
    g_stats.steps++;
    g_stats.rides += began ? 1 : 0;
    g_stats.kept += state != 0 ? 1 : 0;
    g_stats.skims += g_s.skimming ? 1 : 0;
    g_stats.fastest = std::max(g_stats.fastest, g_state.speed);
    g_stats.highest = std::max(g_stats.highest, high - g_lowest);
}

// 0.6.5 off the web: his speed and the wall he touches, for whoever reads DriveState (wall runs after the swing)
void note_off_web(const Vec3& v, const Mover& m) {
    Vec3 n;
    const bool wall = m.wall(n);
    std::lock_guard<std::mutex> hold(g_lock);
    g_state.v[0] = v.x, g_state.v[1] = v.y, g_state.v[2] = v.z;
    g_state.wall = wall;
    g_state.wall_normal[0] = wall ? n.x : 0, g_state.wall_normal[1] = wall ? n.y : 0, g_state.wall_normal[2] = wall ? n.z : 0;
    g_state.flying = g_flying;
}

// Off the web: the speed he had is his.
void leave(double now) {
    g_haul = 0;  // 1.0.1 (item 104)
    if (!g_riding) return;
    g_riding = false;
    g_leaving = true;
    g_leave_v = leave_speed(g_s, g_tune);  // (0.6.8 a zip under way: all of it: g_s.zip)
    g_leave_until = now + 0.5;
    std::lock_guard<std::mutex> hold(g_lock);
    g_state = DriveState{};
    g_stats.releases++;
    g_stats.let_go_at = quest::length(g_leave_v);
}

bool wrapped(Cpu& cpu, std::uint32_t self, bool swing) {
    if (g_inside) return false;  // our own call: the game's code
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    const std::uint32_t state = r[0], ms = r[1], player = r[2];
    if (state == 0 || player == 0 || player != rd(kPlayer + kBias) || ms == 0 || ms > 250) return false;
    DriveAsk ask;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        ask = g_ask;
    }
    // (0.6.5: a wall run or a hand on a wall has him, whatever web he still holds: climb.h)
    const bool held = ask.physics && (ask.hold[0].on || ask.hold[1].on) && !climb_has_him();
    if (!held || !calls_allowed()) {
        leave(clock_now());
        // 0.6.11 a zip where he looks: the game's last update or two of its swing (its own pendulum) at that speed already,
        // so he goes the moment he yanks; off the swing swing_drive_step gives it (take_zip)
        Vec3 look;
        if (ask.physics && !climb_has_him() && calls_allowed() && look_waits(look, clock_now())) {
            const std::uint32_t last[3] = {state, ms, player};
            g_inside = true;
            game_call(self + kBias, last, 3);
            g_inside = false;
            Mover m;
            if (m.find(player)) {
                look_on(m, look, ask.per_metre);
                if (float* f = swing ? guest_ptr<float>(state + 0x88) : nullptr) *f = m.speed();
            }
            return true;
        }
        if (!climb_has_him() || !calls_allowed()) return false;
        // 0.6.5 a wall run, or a hand on a wall, while the game still ends its swing (its own last update would swing him
        // on its pendulum for a step or two): its update, then the run's speed
        const std::uint32_t last[3] = {state, ms, player};
        g_inside = true;
        game_call(self + kBias, last, 3);
        g_inside = false;
        climb_after_swing(player);
        return true;
    }
    const std::uint32_t args[3] = {state, ms, player};
    g_inside = true;
    game_call(self + kBias, args, 3);
    g_inside = false;
    ride(ask, player, swing ? state : 0, static_cast<float>(ms) * 0.001f);
    return true;
}

}  // namespace

void swing_drive_set(const DriveAsk& ask) {
    DriveAsk a = ask;
    a.weight = std::isfinite(a.weight) ? std::clamp(a.weight, 0.5f, 2.0f) : 1.0f;
    a.speed = std::isfinite(a.speed) ? std::clamp(a.speed, 0.5f, 2.0f) : 1.0f;
    a.drag = std::isfinite(a.drag) ? std::clamp(a.drag, 0.0f, 3.0f) : 1.0f;
    for (DriveHold& h : a.hold) {
        for (int i = 0; i < 3; i++) {
            if (!std::isfinite(h.anchor[i]) || std::fabs(h.anchor[i]) > 1e7f || !std::isfinite(h.hand[i])) h.on = false;
        }
    }
    float l = 0;
    for (float s : a.steer) l += s * s;
    if (!std::isfinite(l)) a.steer[0] = a.steer[1] = a.steer[2] = 0;
    else if (l > 1) for (float& s : a.steer) s /= std::sqrt(l);
    std::lock_guard<std::mutex> hold(g_lock);
    g_ask = a;
}

void swing_drive_zip(const float mps[3]) {
    Vec3 z{mps[0], mps[1], mps[2]};
    if (!swing_detail::finite(z)) return;
    z = held_to(z, 120);  // (1.0.1 item 64: past 40 a zip was refused whole; Yank strength 3 with both hands asks for 81)
    const double now = clock_now();
    std::lock_guard<std::mutex> hold(g_lock);
    const bool both = now < g_zip_until;  // (both hands at once: both)
    g_zip = both ? g_zip + z : z;
    g_zip_set = both && g_zip_set;
    g_zip_look = both && g_zip_look;
    g_zip_until = now + 0.8;
}

void swing_drive_launch(const float mps[3]) {
    Vec3 z{mps[0], mps[1], mps[2]};
    if (!swing_detail::finite(z)) return;
    z = held_to(z, 120);  // (1.0.1 item 64: past 40 a zip was refused whole; Yank strength 3 with both hands asks for 81)
    const double now = clock_now();
    std::lock_guard<std::mutex> hold(g_lock);
    g_zip = z;
    g_zip_set = true;
    g_zip_look = false;
    g_zip_until = now + 0.8;
}

void swing_drive_look(const float mps[3]) {
    const Vec3 z{mps[0], mps[1], mps[2]};
    // (look_throw's most: the top speed x1.6 and 12; 1.0.1 both hands as one: and kZipOverTogether 20)
    if (!swing_detail::finite(z)) return;
    const float fast = quest::length(z);
    const double now = clock_now();
    std::lock_guard<std::mutex> hold(g_lock);
    g_zip = fast > 100 ? z * (100 / fast) : z;  // (1.0.1: past it all of it was lost, his webs let go already)
    g_zip_set = g_zip_look = true;
    g_zip_until = now + 0.8;
    g_boost = Vec3{0, 0, 0};
    g_boost_until = -1;
    g_boost_together = false;
}

void swing_drive_boost(const float mps[3], bool together) {
    Vec3 z{mps[0], mps[1], mps[2]};
    if (!swing_detail::finite(z)) return;
    z = held_to(z, 120);  // (1.0.1 item 64: past 40 a zip was refused whole; Yank strength 3 with both hands asks for 81)
    const double now = clock_now();
    std::lock_guard<std::mutex> hold(g_lock);
    const bool on = now < g_boost_until;
    g_boost = on ? g_boost + z : z;  // (both hands at once: both)
    g_boost_together = (on && g_boost_together) || together;  // 1.0.1 (item 56)
    g_boost_until = now + 0.5;
}

void swing_drive_carry(const float mps[3]) {
    const Vec3 v{mps[0], mps[1], mps[2]};
    if (!swing_detail::finite(v)) return;
    const float fast = quest::length(v);  // (1.0.1: up to 1.0.0 past 60 all of it was lost)
    g_leaving = true;
    g_flying = false;
    g_leave_v = fast > 100 ? v * (100 / fast) : v;
    g_leave_until = clock_now() + 0.5;
}

void swing_drive_web_ray(int hand, int id, const float from[3], const float dir[3], float reach_m) {
    if (hand < 0 || hand > 1 || id == 0) return;
    WebRayJob job;
    job.id = id;
    job.from = Vec3{from[0], from[1], from[2]};
    job.dir = swing_detail::unit(Vec3{dir[0], dir[1], dir[2]});
    // (0.6.8: up to 1.5 x kWebReach, 150 m: the reach is 100 m now; 0.6.7 cut every ray at 80)
    job.reach = std::isfinite(reach_m) ? std::clamp(reach_m, 2.0f, 1.5f * kWebReach) : kWebReach;
    if (!swing_detail::finite(job.from) || std::fabs(job.from.x) + std::fabs(job.from.y) + std::fabs(job.from.z) > 3e7f ||
        quest::length(job.dir) < 0.5f) {
        return;
    }
    std::lock_guard<std::mutex> hold(g_lock);
    g_rays[hand] = job;
    g_heard[hand] = WebRayHeard{};
    g_stats.web_asks++;
}

bool swing_drive_web_heard(int hand, WebRayHeard& out) {
    if (hand < 0 || hand > 1) return false;
    std::lock_guard<std::mutex> hold(g_lock);
    if (g_heard[hand].state == 0) return false;
    out = g_heard[hand];
    g_heard[hand] = WebRayHeard{};
    return true;
}

DriveState swing_drive_state() {
    std::lock_guard<std::mutex> hold(g_lock);
    return g_state;
}
DriveStats swing_drive_stats() {
    std::lock_guard<std::mutex> hold(g_lock);
    const DriveStats s = g_stats;
    g_stats = DriveStats{};
    return s;
}

int swing_drive_world_ray(const float a[3], const float b[3], float hit[3]) {
    const std::uint32_t player = rd(kPlayer + kBias);
    Mover m;
    if (player == 0 || !m.find(player)) return -1;
    const Vec3 from{a[0], a[1], a[2]}, to{b[0], b[1], b[2]};
    if (!swing_detail::finite(from) || !swing_detail::finite(to)) return -1;
    Vec3 p;
    const int met = world_ray(player, m, from, to, p);
    if (met == 1) hit[0] = p.x, hit[1] = p.y, hit[2] = p.z;
    return met;
}

bool swing_update_hook(Cpu& cpu) { return wrapped(cpu, kSwingUpdate, true); }
bool ready_swing_update_hook(Cpu& cpu) { return wrapped(cpu, kReadyUpdate, false); }

// 1.0.1 (item 67): a step of the glide. False: he does not (what follows is as if there were none; as it ends his speed goes on as a
// web's does that he let go: g_leaving).
bool glide_step(const DriveAsk& ask, std::uint32_t player, const Mover& m, double now, float dt) {
    const int type = ask.glide || g_glide.on() ? player_move_type() : 0;
    const bool can = ask.glide && (type == kOut || type == kAir) && !ask.hold[0].on && !ask.hold[1].on && !climb_has_him();
    const Vec3 up = up_of(ask);
    const float sc = ask.per_metre;
    const auto over = [&] {
        if (!g_glide.on()) return;
        g_glide.t = -1;
        std::lock_guard<std::mutex> hold(g_lock);
        g_state.gliding = false, g_state.glide_turn = 0;
    };
    const float* pos = guest_ptr<const float>(player + 0x20);
    if (!can || pos == nullptr || !(sc > 1)) {
        if (g_glide.on() && (type == kOut || type == kAir) && !climb_has_him()) {  // (a web shot, his arms in: his speed is his)
            g_leaving = true, g_leave_v = g_glide.v, g_leave_until = now + 0.5;
        }
        over();
        return false;
    }
    glide::In in;
    in.wing = ask.cape ? glide::kCape : glide::kArms;
    in.up = up;
    in.look = Vec3{ask.look[0], ask.look[1], ask.look[2]};
    in.right = ask.axes < 0 ? -1.0f : 1.0f;
    in.bank = ask.glide_bank, in.pitch = ask.glide_pitch;
    std::copy(ask.steer, ask.steer + 3, in.stick);
    const Vec3 at = Vec3{pos[0], pos[1], pos[2]} * (1.0f / sc);
    in.height = height_under(player, m, at, up, sc);
    if (!std::isfinite(in.height)) in.height = 1e9f;
    const bool began = !g_glide.on();
    if (began) {
        Vec3 v = g_riding ? g_s.v : g_leaving && now < g_leave_until ? g_leave_v : m.total(sc);
        leave(now);
        take_zip(v, now);
        glide::begin(g_glide, v, in);
    } else {
        take_zip(g_glide.v, now);
        Vec3 out;  // (a wall: along it, and what went into it is gone)
        if (m.wall(out)) {
            const float into = swing_detail::dot(g_glide.v, out);
            if (into < 0) g_glide.v = g_glide.v - out * into;
        }
    }
    glide::step(g_glide, in, dt);
    if (!glide::sound(g_glide.v)) {
        over();
        return false;
    }
    m.set_throw(g_glide.v, up, sc, ask.weight);
    m.weight() = 0;
    g_leaving = false;
    g_flying = true;  // (after it: on with the speed he has)
    g_fly_level = quest::length(g_glide.v - up * swing_detail::dot(g_glide.v, up));
    g_air_v = g_glide.v, g_air_at = now;
    note_off_web(g_glide.v, m);
    std::lock_guard<std::mutex> hold(g_lock);
    g_state.gliding = true, g_state.glide_turn = g_glide.turn;
    g_state.speed = quest::length(g_glide.v), g_state.height = in.height;
    g_stats.glides += began ? 1 : 0;
    g_stats.glide_s += dt, g_stats.glide_m += g_fly_level * dt;
    return true;
}

// 1.0.1 (item 80): a step of the Goblin's glider: it comes, carries him, goes. True: he rides it in the air, its speed is his. On his
// feet the game has to jump first (Told.jump: the frame presses its jump just before the board is there); in a state of the game's own
// (a blow, a hit) it stays under him and goes on after it.
bool glider_step(const DriveAsk& ask, std::uint32_t player, const Mover& m, double now, float dt) {
    using namespace glider;
    const Ask& a = ask.glider;
    Told& told = g_board_told;
    // (a load, a restart, a move of the game's: whoever stands there now stands on no board)
    static std::uint32_t s_player = 0;
    static Vec3 s_at;
    static bool s_at_known = false;
    static float s_metre = 100;
    if (a.calls != 0 && ask.per_metre > 1) s_metre = ask.per_metre;  // (a menu over the game asks nothing: its 100 is no World size)
    const float* place = guest_ptr<const float>(player + 0x20);
    const Vec3 stands = place != nullptr ? Vec3{place[0], place[1], place[2]} : Vec3{};
    const bool jumped = s_at_known && quest::length(stands - s_at) > 15.0f * s_metre;
    if (g_board.here() && (player != s_player || jumped)) {
        g_board = Glider{}, g_board_air = false;
        told.where = kAway, told.why = kNoHim, told.jump = false;
        std::lock_guard<std::mutex> hold(g_lock);
        g_state.glider = told;
    }
    s_player = player, s_at = stands, s_at_known = place != nullptr;
    const bool call = a.calls != 0 && a.calls != g_board_calls, leave_it = a.calls != 0 && a.leaves != g_board_leaves;  // (0 calls: nobody asks anything now, a menu over the game: it hovers)
    if (!g_board.here() && !call) {
        g_board_leaves = a.leaves;
        return false;
    }
    const int type = player_move_type();
    const bool air = type == kOut || type == kAir;
    // (on his feet and free to jump: standing, running, a fight's stance; not in a blow, 40, 43, 45, 53)
    const bool feet = type == 13 || type == 14 || type == 15 || type == 16 || type == 33 || type == 41 || type == 46 || type == 47;
    const bool on_wall = !climb_has_him() && type >= 0 && move_of_type(type) == kMoveWall;  // (the game's own wall: its jump takes him off it)
    const Vec3 up = up_of(ask);
    const float sc = s_metre;
    const float* pos = guest_ptr<const float>(player + 0x20);
    const auto say = [&] {
        told.where = g_board.where, told.t = g_board.t, told.comes = g_board.comes, told.nose = g_board.nose, told.off = g_board.off, told.v = g_board.v;
        told.turn = g_board.turn, told.bank = g_board.bank, told.tip = g_board.tip, told.push = g_board.push, told.caught = g_board.caught;
        std::lock_guard<std::mutex> hold(g_lock);
        g_state.glider = told;
    };
    if (pos == nullptr || !(sc > 1)) {
        g_board = Glider{}, told.why = kNoHim, told.jump = false;
        say();
        return false;
    }
    In in;
    in.up = up;
    in.look = Vec3{a.look[0], a.look[1], a.look[2]};
    if (!glide::sound(in.look) || quest::length(in.look) < 0.5f) in.look = g_board.nose;
    in.right = ask.axes < 0 ? -1.0f : 1.0f;
    in.x = a.x, in.y = a.y, in.boost = a.boost, in.lean = a.lean, in.crouch = a.crouch, in.body = a.body, in.chest = Vec3{a.chest[0], a.chest[1], a.chest[2]};
    const Vec3 at = Vec3{pos[0], pos[1], pos[2]} * (1.0f / sc);
    Vec3 met;
    // (deeper than height_under's 16 m: out of a fast fall it has to know the street in time)
    const int below = world_ray(player, m, (at + up * 0.9f) * sc, (at - up * 90.0f) * sc, met);
    const float under = below == 1 ? std::max(0.0f, swing_detail::dot(at - met * (1.0f / sc), up)) : below == 0 ? 1e9f : NAN;
    in.height = std::isfinite(under) ? under : 1e9f;
    if (told.lift < kLift) told.lift = kLift;
    in.lift = told.lift;
    if (in.height < 9.0f && g_board.rides()) {  // near the street: what is before him (from over his head, down)
        const Vec3 l = g_board.v - up * swing_detail::dot(g_board.v, up);
        if (quest::length(l) > 3.0f) {
            const Vec3 there = at + l * kAheadS;
            Vec3 p;
            if (world_ray(player, m, (there + up * 2.6f) * sc, (there - up * 9.0f) * sc, p) == 1) in.ahead = swing_detail::dot(at - p * (1.0f / sc), up);
        }
    }
    if (g_board.rides()) {  // a wall on his way: two rays side by side at his chest tell how it stands
        // (the way he has, and, slow, the way he pushes it)
        const Vec3 right = glide::cross3(up, g_board.nose) * -in.right;
        const Vec3 l = g_board.v - up * swing_detail::dot(g_board.v, up) + (g_board.nose * (in.boost ? 1.0f : in.y) + right * in.x) * 2.0f;
        const float fast = quest::length(l);
        if (fast > 0.5f) {
            const Vec3 way = l * (1.0f / fast), side = glide::cross3(up, way), chest = at + up * 1.3f;
            const float far = 1.5f + fast * fast / (2 * kWallBrake) * 1.4f;
            Vec3 a1, a2;
            if (world_ray(player, m, (chest - side * 0.3f) * sc, (chest - side * 0.3f + way * far) * sc, a1) == 1 &&
                world_ray(player, m, (chest + side * 0.3f) * sc, (chest + side * 0.3f + way * far) * sc, a2) == 1) {
                const Vec3 along = (a2 - a1) * (1.0f / sc);
                Vec3 n = glide::cross3(along, up);
                const float nl = quest::length(n);
                if (nl > 0.2f) {
                    n = n * (1.0f / nl);
                    if (swing_detail::dot(n, way) > 0) n = n * -1.0f;
                    in.before = n, in.before_m = std::max(0.0f, -swing_detail::dot((a1 + a2) * (0.5f / sc) - chest, n));
                }
            }
        }
    }
    Vec3 out;
    const bool wall = m.wall(out);
    if (wall && std::fabs(swing_detail::dot(out, up)) < 0.7f) in.wall = out;
    Vec3 his = g_riding ? g_s.v : g_leaving && now < g_leave_until ? g_leave_v : m.total(sc);
    if (!air && !g_riding && type != kReady && type != kSwing) his = his - up * swing_detail::dot(his, up);

    if (call) {
        g_board_calls = a.calls;
        const bool was = g_board.rides();
        if (g_board.call(in, his) && !was && g_board.where == kComing) {
            const int rides = told.rides;
            told = Told{};
            told.rides = rides + 1, told.lift = in.lift = kLift;
            g_board_tries = 0, g_board_jump_at = g_board_feet_since = g_board_other_since = -10, g_board_air = false;
        }
    }
    const auto off_it = [&](Why why, float hop) {
        if (g_board.rides() && g_board_air) {  // his speed goes on, as a web's does that he let go
            g_leaving = true, g_leave_v = g_board.parting(in) + up * hop, g_leave_until = now + 0.5;
        }
        g_board.leave(in);
        told.why = why, told.jump = false, g_board_air = false;
    };
    if (leave_it) {
        g_board_leaves = a.leaves;
        if (g_board.where != kGoing) off_it(kAsked, std::clamp(std::isfinite(a.hop) ? a.hop : 0.0f, 0.0f, 9.0f));
    }
    if (g_board.where != kGoing && in.body) off_it(kFilm, 0);
    if (g_board.rides() && (ask.hold[0].on || ask.hold[1].on)) off_it(kWeb, 0);
    if (g_board.rides() && climb_has_him()) off_it(kWallHand, 0);

    const Vec3 v_was = g_board.v;
    const bool rode = g_board.rides();
    if (g_board.where == kComing && climb_has_him()) g_board.t = std::min(g_board.t, std::max(0.0f, g_board.comes - dt - 0.10f));  // (a hand holds a wall: it waits by him till he lets go)
    if (!rode || air) g_board.step(in, his, dt);  // (on his feet, in a blow: the board waits under him)
    if (!g_board.rides()) {
        // the game's jump just before it is there: he leaves the street as it comes under him
        told.jump = g_board.where == kComing && (feet || on_wall) && g_board.comes - g_board.t < 0.16f;
        if (told.jump && now - g_board_jump_at > 0.5) g_board_jump_at = now, told.jumps++;
        say();
        return false;
    }
    if (!rode) g_stats.board_rides++;
    if (!air) {
        g_board.v = his;
        if (feet || on_wall) {
            if (g_board_air) {  // the game set him down though the board floats: a little higher from now on
                told.landed++;
                if (told.landed > 1 && in.height < told.lift + 0.3f) told.lift = std::min(kLiftMost, told.lift + 0.15f);
            }
            if (g_board_feet_since < 0) g_board_feet_since = now;
            // (pressed 0.2 s, let go, again: the frame does the pressing)
            told.jump = now - g_board_jump_at < 0.20 || now - g_board_jump_at > 0.45;
            if (now - g_board_jump_at > 0.45) g_board_jump_at = now, told.jumps++, g_board_tries++;
            if (g_board_tries > 8) off_it(kWillNotRise, 0);  // (4 s: indoors, a step of the game's)
            g_board_other_since = -1;
        } else {
            told.others++, told.jump = false;
            if (g_board_other_since < 0) g_board_other_since = now;
        }
        g_board_air = false;
        say();
        return false;
    }
    if (!g_board_air) {  // he is up: from the speed he has, a jump's rise cut short
        const float rise = swing_detail::dot(g_board.v, up);
        if (rode) g_board.v = his;
        const float r = rode ? swing_detail::dot(his, up) : rise;
        if (r > 2.0f && in.height < 3.0f) g_board.v = g_board.v - up * (r - 2.0f);
        g_board_tries = 0, g_board_feet_since = g_board_other_since = -1;
    }
    told.jump = false;
    if (!glide::sound(g_board.v)) {
        g_board = Glider{}, told.why = kNoHim;
        say();
        return false;
    }
    leave(now);  // (off a web: its ride is over)
    Vec3 spent;
    take_zip(spent, now);  // (a zip asked for on it: none)
    m.set_throw(g_board.v, up, sc, 1);
    m.weight() = 0;
    m.off_feet();
    g_leaving = false, g_flying = true;
    g_fly_level = quest::length(g_board.v - up * swing_detail::dot(g_board.v, up));
    g_air_v = g_board.v, g_air_at = now;
    note_off_web(g_board.v, m);
    if (g_board_air && dt > 1e-3f) told.hardest = std::max(told.hardest, quest::length(g_board.v - v_was) / dt);
    g_board_air = true;
    told.height = in.height, told.walls += wall ? 1 : 0, told.blind += std::isfinite(under) ? 0 : 1;
    told.metres += quest::length(g_board.v) * dt, told.fastest = std::max(told.fastest, quest::length(g_board.v)), told.lowest = std::min(told.lowest, in.height);
    say();
    std::lock_guard<std::mutex> hold(g_lock);
    g_state.speed = quest::length(g_board.v), g_state.height = in.height;
    return true;
}

// 1.0.1 (item 89b): a step of the flight (flight.h). True: his speed is its own.
bool flight_step(const DriveAsk& ask, std::uint32_t player, const Mover& m, double now, float dt) {
    static float s_metre = 100;
    const bool on = ask.flight.id > 0 || (ask.flight.id == 0 && g_flight.id != 0 && player == g_flight_of);
    if (ask.flight.id > 0 && ask.per_metre > 1) s_metre = ask.per_metre;  // (a menu over the game asks nothing: its 100 is no World size)
    const auto say = [&] {
        std::lock_guard<std::mutex> hold(g_lock);
        g_state.flight = g_flight;
    };
    const float* pos = guest_ptr<const float>(player + 0x20);
    const int type = on || g_flight.id != 0 ? player_move_type() : 0;
    const bool air = type == kOut || type == kAir, webs = ask.hold[0].on || ask.hold[1].on;
    if (!on || pos == nullptr || webs || climb_has_him() || !air) {
        if (g_flight.id == 0) return false;
        if (on && pos != nullptr && !webs && !climb_has_him()) {  // (a blow, a hit, his feet on something: the frame ends it if it lasts)
            g_flight.others++, g_flight_v = m.total(s_metre);
            return say(), false;
        }
        if (air) g_leaving = true, g_leave_v = g_flight_v, g_leave_until = now + 0.5;  // (his speed goes on, as a web's does that he let go)
        g_flight = flight::Told{};
        return say(), false;
    }
    const Vec3 up = up_of(ask);
    const float sc = s_metre;
    if (g_flight.id == 0 || (ask.flight.id > 0 && ask.flight.id != g_flight.id)) {
        g_flight = flight::Told{}, g_flight.id = ask.flight.id, g_flight_of = player;
        g_flight_v = g_riding ? g_s.v : g_leaving && now < g_leave_until ? g_leave_v : m.total(sc);
    }
    leave(now);
    take_zip(g_flight_v, now);
    flight::In in;
    in.up = up;
    if (ask.flight.id > 0) in.want = Vec3{ask.flight.want[0], ask.flight.want[1], ask.flight.want[2]};
    const Vec3 at = Vec3{pos[0], pos[1], pos[2]} * (1.0f / sc);
    const float height = height_under(player, m, at, up, sc);  // (NAN: over 16 m)
    // what is before him, the way he goes (and, slow, the way he asks for)
    const Vec3 goes = g_flight_v + in.want * 0.3f;
    if (const float fast = quest::length(goes); fast > 0.5f) {
        const Vec3 way = goes * (1.0f / fast), chest = at + up * 1.0f;
        Vec3 side = glide::cross3(way, up);
        side = quest::length(side) > 0.05f ? side * (0.25f / quest::length(side)) : Vec3{0.25f, 0, 0};
        const Vec3 over = glide::cross3(side, way);
        const float far = 1.5f + fast * fast / (2 * flight::kBrakes) * 1.4f;
        const auto meets = [&](const Vec3& from, Vec3& hit) {
            if (world_ray(player, m, (chest + from) * sc, (chest + from + way * far) * sc, hit) != 1) return false;
            return hit = hit * (1.0f / sc), true;
        };
        if (Vec3 a, r, o; meets(Vec3{}, a)) {
            in.before = meets(side, r) && meets(over, o) ? flight::faces(a, r, o, way) : way * -1.0f;
            in.before_m = std::max(0.0f, -swing_detail::dot(a - chest, in.before)), g_flight.braked++;
        }
    }
    Vec3 out;
    if (m.wall(out)) in.wall = out, g_flight.walls++;
    g_flight_v = flight::step(g_flight_v, in, dt);
    if (!flight::sound(g_flight_v)) g_flight_v = Vec3{};
    m.set_throw(g_flight_v, up, sc, 1);
    m.weight() = 0;
    m.off_feet();
    g_leaving = false, g_flying = true;
    g_fly_level = quest::length(g_flight_v - up * swing_detail::dot(g_flight_v, up));
    g_air_v = g_flight_v, g_air_at = now;
    note_off_web(g_flight_v, m);
    g_flight.steps++, g_flight.speed = quest::length(g_flight_v), g_flight.height = height;
    g_flight.v[0] = g_flight_v.x, g_flight.v[1] = g_flight_v.y, g_flight.v[2] = g_flight_v.z;
    say();
    std::lock_guard<std::mutex> hold(g_lock);
    g_state.speed = g_flight.speed, g_state.height = height;
    return true;
}

// Once a game step, whatever he does: his speed in the air noted for the next web, a zip from the ground given as he
// leaves it, and the speed he let go with kept up while he flies on.
void swing_drive_step() {
    const double now = clock_now();
    const float dt = static_cast<float>(std::clamp(now - g_step_at, 0.0, 0.05));
    g_step_at = now;
    DriveAsk ask;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        ask = g_ask;
    }
    const std::uint32_t player = rd(kPlayer + kBias);
    Mover m;
    const bool found = player != 0 && m.find(player);
    if (found) web_rays(player, m, ask);  // 0.6.5 a web just shot, along the world
    if (found && glider_step(ask, player, m, now, dt)) return;  // 1.0.1 (item 80)
    if (found && flight_step(ask, player, m, now, dt)) return;  // 1.0.1 (item 89b)
    // 1.0.1 (item 67): his arms bear him: from the speed he has in the air (a swing's, a zip's, a fall's) to the speed he ends with
    if (found && glide_step(ask, player, m, now, dt)) return;
    if (!ask.physics || !found) {
        leave(now);
        g_leaving = g_flying = false;
        return;
    }
    const int type = player_move_type();
    const bool air = type == kOut || type == kAir;
    if (air && (ask.hold[0].on || ask.hold[1].on) && calls_allowed() && !climb_has_him()) {
        ride(ask, player, 0, dt, true);
        return;
    }
    // 0.6.11 a zip where he looks off the game's own swing: his speed from this step on, before the game ends its swing (its
    // last update: wrapped; in the air: take_zip below, for good)
    Vec3 look;
    if ((type == kReady || type == kSwing) && !ask.hold[0].on && !ask.hold[1].on && !climb_has_him() && look_waits(look, now)) {
        leave(now);
        look_on(m, look, ask.per_metre);
        g_air_v = look;
        g_air_at = now;
        note_off_web(look, m);
        return;
    }
    if (g_riding && type != kReady && type != kSwing) leave(now);  // (let go, or the game took him elsewhere)
    if (g_riding) return;
    const Vec3 up = up_of(ask);
    const float sc = ask.per_metre;
    if (climb_has_him()) g_leaving = g_flying = false;  // 0.6.5 a wall run or a hand moves him: the old flight is over
    if (!air || climb_has_him()) {
        g_flying = false;
        if (g_leaving && now > g_leave_until) g_leaving = false;
        note_off_web(m.total(sc), m);
        return;
    }
    Vec3 v = m.total(sc);
    const bool go_on = g_leaving && now < g_leave_until;
    g_leaving = false;
    if (go_on) v = g_leave_v;
    const bool zip = take_zip(v, now);
    if (go_on || zip) {
        m.set_throw(v, up, sc, ask.weight);
        if (now < g_straight_until) m.weight() = kLookHang * sc;  // 0.6.11 (the webs pull him straight along his look)
        g_flying = true;
        g_fly_level = quest::length(v - up * swing_detail::dot(v, up));
        std::lock_guard<std::mutex> hold(g_lock);
        g_stats.flights++;
    } else if (g_flying) {
        Vec3 out;
        const bool wall = m.wall(out);
        const Vec3 way{m.way[0], m.way[1], m.way[2]};
        const Vec3 steer{ask.steer[0], ask.steer[1], ask.steer[2]};
        // the stick against his way slows him, the air hardly
        g_fly_level -= g_fly_level * 0.05f * dt + (swing_detail::dot(way, steer) < -0.3f ? 14.0f * dt : 0.0f);
        if (wall) g_fly_level = 0;
        if (g_fly_level > 4.0f && std::fabs(swing_detail::dot(way, up)) < 0.3f && m.speed() < g_fly_level * sc) {
            m.speed() = g_fly_level * sc;
            if (!(m.top() >= m.speed())) m.top() = m.speed();
        }
        const Vec3 g{m.down[0], m.down[1], m.down[2]};
        if (swing_detail::dot(g, up) < -0.9f) m.weight() = (m.falling() < 0 ? kRiseAfter : kFallAfter) * ask.weight * sc;
        if (now < g_straight_until) m.weight() = std::min(m.weight(), kLookHang * sc);  // 0.6.11
        v = m.total(sc);
    }
    g_air_v = v;
    g_air_at = now;
    note_off_web(v, m);
}

}  // namespace tvr
