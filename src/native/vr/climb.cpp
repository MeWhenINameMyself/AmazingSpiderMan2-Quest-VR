// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/climb.h"
#include "vr/own_time.h"  // 1.0.1 (item 101)
#include "vr/speed.h"
#include "vr/sprint.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

#include "core/crash.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/climb_physics.h"
#include "vr/player.h"
#include "vr/swing_drive.h"

namespace tvr {
namespace {

using quest::Vec3;
using climb_detail::dot;
using climb_detail::finite;
using climb_detail::flat;
using climb_detail::unit;
constexpr std::uint32_t kBias = kGameLoadBias;
constexpr std::uint32_t kPlayer = 0x134f4b0;        // -> the player
// OnWallMoveState (type 26): its vtable as the object holds it (the state factory 0x30ad98's case 0x30b704), its update
constexpr std::uint32_t kOnWallVtable = 0x12f78a0, kOnWallUpdate = 0x2ce3d0;
constexpr std::uint32_t kOntoWall = 0x28e090;       // (player): may he go onto the wall he touches; puts him there
constexpr std::uint32_t kStickOf = 0x282200;        // (player) -> his stick: +0xd held, +0x30 ms held
// the player's: his facing, the wall's normal, what happens on the wall (constants.txt MCOnWallState: 0 off it, 1 on it,
// 3 ClimbToRoof, 4 RunToRoof, 5 ToGround, 6 ChangeSide, 7 RunOutOfWall, 13 JumpObstacle), "came onto it running", and
// how the camera's turn bends the stick (+0x694; under -1000: the stick's way is taken against +0x698..+0x6a0)
constexpr std::uint32_t kFacing = 0x19c, kWallNormal = 0x428, kOnWallState = 0x444, kWallFresh = 0x440, kStickBend = 0x694;
// the state types (body_state.h): 26 OnWall, 27..30 the wall's canned moves, 31 AirToWall, 32 every jump and fall,
// 17 ReadySwing, 18 a swing that found no hold, 19 Swing, 20 SwingOut, 21 StraightUp
constexpr int kOnWall = 26, kAirToWall = 31, kAir = 32, kReady = 17, kNoSwing = 18, kSwing = 19, kSwingOut = 20,
              kStraightUp = 21;
constexpr int kIdle = 13;  // 1.0.1 (item 55 a): MCIdleState, the one state on his feet a hold lifts him from (FeetLift)
constexpr float kFallAfter = 22.0f;     // m/s2 once let go (swing_drive.cpp's), where the game's own is not known
constexpr float kJumpAsk = 0.10f;       // m: on his feet, a hold drawn down this far asks for a jump ...
constexpr double kJumpPress = 0.25;     // ... R2 down this long at most ...
constexpr double kJumpRest = 0.60;      // ... and again no sooner than this after the last
constexpr float kDraw = 0.8f;           // m/s to the wall a hand holds, until his body touches it ...
constexpr float kDrawMost = 1.0f;       // ... m at most (a hold on something small: he hangs by it in the air)
constexpr float kRunDraw = 1.0f;        // m/s into the wall while a run is not on it yet
constexpr double kRunAttach = 0.7;      // s: the game takes him onto the wall within this (a swing's end asks after 0.2 s,
                                        // a jump's start after 0.5), or the run was none
constexpr double kLeaveLongest = 0.45;  // s to get off the wall
constexpr double kLedgeWait = 0.5;      // s at a ledge in the game's wall state before the port's own clamber ...
constexpr double kLedgeAway = 0.3;      // ... away from it this long (no flicker of a look), the wait begins again
constexpr float kFaceTurn = 4.0f;       // rad/s his facing turns up the wall while he climbs
constexpr float kFarGround = 15.0f;     // m: his height as the game is told it while a hand holds him in the air

std::mutex g_lock;
ClimbAsk g_ask;
ClimbDriveState g_state;
ClimbDriveStats g_stats;

// the game's thread only
bool g_inside = false, g_inside_attach = false;
bool g_active = false;        // climbing or wall runs on, as of this step
double g_step_at = -10;
float g_sc = 100;
Vec3 g_up{0, 0, 1};
ClimbState g_cs;
ClimbIn g_in;                 // this step's holds
int g_holds = 0;              // ... how many held him at the last step
int g_checked[2] = {0, 0}, g_bad[2] = {0, 0};  // the hold looked up in the world; the one that is not there
Vec3 g_held_n;                // the surface the last hold was on
float g_drawn = 0;            // m he was drawn to the wall since he last touched it
bool g_weightless = false;    // a hand, a run or a clamber took his weight in the air
float g_weight = 0;           // ... the game's own then (units/s2)
double g_press_at = -10;
// 1.0.1 (item 55 a, option climb_from_feet_direct): a hold on a wall lifts him straight off his feet (climb_physics.h FeetLift)
FeetLift g_feet;
bool g_feet_lift = false;     // ... it did at the last step
float g_feet_weight = 0;      // ... and his weight on his feet before it (units/s2), given back if he stays on them
int g_throw_id = 0, g_jump_id = 0;
bool g_ids_known = false;
// how he is moved this step: in the air at once, on the wall by its update
enum class Mode { kNone, kHands, kRun, kLeave };
Mode g_mode = Mode::kNone;
bool g_hang = false;          // in the air, not falling: the game is told he is far from the ground
bool g_want_wall = false;     // onto the wall he touches, if the game asks
bool g_air_on = false;
Vec3 g_air_v;                 // his speed in the air this step (climb_after_swing)
double g_no_wall_until = -10;
// off the wall
struct Leave {
    bool on = false;
    Vec3 v;
    double since = 0;
    int steps = 0;
    double no_wall = kNoWall;  // 0.6.8: the game's own wall not again for this long once he is off (a throw, a push: longer)
} g_leave;
PushOff g_push;                // 0.6.8 a push off the wall with open hands
// the ledge
Clamber g_clamber;
struct { bool on = false; Vec3 top, in; double until = 0; } g_clamber_next;
double g_ledge_since = -1, g_ledge_seen = -1;
int g_ledge_rest = 0;
std::uint32_t g_wall_result = 1;
bool g_game_clamber = false;  // (told once a climb)
// the run
WallRun g_run;
bool g_run_on_wall = false;
double g_run_from = -10, g_run_touch_at = -10, g_canned_since = -1;
// what he does before he meets a wall
Vec3 g_free_v;
double g_free_at = -10;
bool g_touched = false;
int g_edge_rest = 0;
bool g_edge_open = false;
// what the wall's update is told
bool g_feed = false;
Vec3 g_feed_way;
// 1.0.1 (item 101) the Flash (climb_speed.inl)
bool g_flash_wall = false;    // he may run up walls

double clock_now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::uint32_t rd(std::uint32_t a) { return guest::read_u32(a); }

using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
bool calls_allowed() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseClimbCall);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "vr: climbing by hand and wall runs are off this run: the last run crashed in one of their "
                        "calls into the game");
    }
    return g_host.cpu_call != nullptr && !s_blocked;
}
std::uint32_t game_call(std::uint32_t target, const std::uint32_t* args, unsigned long n) {
    crash::Phase phase(crash::kPhaseClimbCall);
    return reinterpret_cast<CallFn>(g_host.cpu_call)(target + kBias, args, n);
}

Vec3 vec_at(const float* p) { return Vec3{p[0], p[1], p[2]}; }

// The movement component (player+0x16c), as swing_drive.cpp has it: his way (+0xa0, unit) and speed (+0xac, top +0xb0),
// the fall along the gravity's way (+0xb4, unit) at +0xc4 growing by +0xc8 a second; what he touches: his feet +0x5c, a
// wall +0x5d (its normal +0x80, its kind +0x98: 2 one he can be on); +0xd8 ms since his feet touched anything.
struct Mover {
    float* way = nullptr;
    float* down = nullptr;
    std::uint32_t at = 0;
    bool find(std::uint32_t player) {
        at = player != 0 ? rd(player + 0x16c) : 0;
        if (at == 0 || (at & 3u) != 0) return false;
        way = guest_ptr<float>(at + 0xa0);
        down = guest_ptr<float>(at + 0xb4);
        return way != nullptr && down != nullptr;
    }
    Vec3 total(float sc) const {
        const Vec3 v = (Vec3{way[0], way[1], way[2]} * way[3] + Vec3{down[0], down[1], down[2]} * down[4]) * (1.0f / sc);
        return finite(v) ? v : Vec3{0, 0, 0};
    }
    void set_way(const Vec3& v, float sc) const {
        const float l = quest::length(v);
        if (l > 0.02f) way[0] = v.x / l, way[1] = v.y / l, way[2] = v.z / l;
        way[3] = l * sc;
        if (!(way[4] >= way[3])) way[4] = way[3];
    }
    // as a jump has it: the level part his own, the rise the fall's (negative), and `weight` (m/s2; 0: something holds him)
    void set_air(const Vec3& v, const Vec3& up, float sc, float weight) const {
        const Vec3 g{down[0], down[1], down[2]};
        if (!(dot(g, up) < -0.9f)) {
            set_way(v, sc);
        } else {
            const float rise = dot(v, up);
            set_way(v - up * rise, sc);
            down[4] = -rise * sc;
        }
        down[5] = weight * sc;
    }
    void all_his_own(const Vec3& v, float sc) const {  // (on a wall, in the Swing state: no fall of its own)
        set_way(v, sc);
        down[4] = down[5] = 0;
    }
    bool wall(Vec3& out) const {
        const auto* touch = guest_ptr<const std::uint8_t>(at + 0x5d);
        const float* n = guest_ptr<const float>(at + 0x80);
        if (touch == nullptr || n == nullptr || *touch == 0) return false;
        out = vec_at(n);
        const float l = quest::length(out);
        if (!(l > 0.5f && l < 2.0f)) return false;
        out = out * (1.0f / l);
        return true;
    }
    std::uint32_t kind() const { return rd(at + 0x98); }
    // a hand holds him in the air: the game's "falling" (more than 100 ms off his feet), as long as they touch nothing
    void off_feet() const {
        const auto* feet = guest_ptr<const std::uint8_t>(at + 0x5c);
        auto* ms = guest_ptr<std::int32_t>(at + 0xd8);
        if (feet != nullptr && ms != nullptr && *feet == 0 && *ms < 200) *ms = 200;
    }
};

Vec3 up_of(const ClimbAsk& a) {
    Vec3 u{0, 0, 0};
    (a.up_axis == 0 ? u.x : a.up_axis == 1 ? u.y : u.z) = a.up_sign;
    return u;
}

bool swing_type(int t) { return t == kReady || t == kSwing; }
bool air_type(int t) {
    return t == kAir || t == kSwingOut || t == kStraightUp || t == kAirToWall || t == kNoSwing || swing_type(t);
}
bool ground_type(int t) {
    const Move m = move_of_type(t);
    return m == kMoveStanding || m == kMoveRunning;
}

// The holds as the pure rules have them (metres).
ClimbIn holds_in(const ClimbAsk& a) {
    const float k = 1.0f / a.per_metre;
    ClimbIn in;
    in.up = up_of(a);
    in.turned = a.turned;  // 1.0.1 (move87)
    for (int h = 0; h < 2; h++) {
        const ClimbAskHold& s = a.hold[h];
        ClimbHold& c = in.hold[h];
        c.on = a.climbing && !a.web && s.on && s.id != g_bad[h];
        c.id = s.id;
        c.anchor = vec_at(s.anchor) * k;
        c.hand = vec_at(s.hand) * k;
        c.n = unit(vec_at(s.n));
        if (!finite(c.anchor) || !finite(c.hand) || quest::length(c.n) < 0.5f) c.on = false;
    }
    return in;
}

// The world's own ray (metres): 1 met something (`hit`), 0 nothing, -1 it cannot be cast.
int ray(const Vec3& a, const Vec3& b, Vec3* hit = nullptr) {
    const float fa[3] = {a.x * g_sc, a.y * g_sc, a.z * g_sc}, fb[3] = {b.x * g_sc, b.y * g_sc, b.z * g_sc};
    float p[3] = {0, 0, 0};
    const int met = swing_drive_world_ray(fa, fb, p);
    if (met == 1 && hit != nullptr) *hit = vec_at(p) * (1.0f / g_sc);
    std::lock_guard<std::mutex> hold(g_lock);
    g_stats.rays++;
    return met;
}

// Whether the holds have brought him to a top he can get onto (climb_physics.h ledge_near): nothing before his eyes where
// the wall would go on, and the top of it found from above, between the hold and his eyes. Looked at every third step.
bool top_here(const ClimbAsk& ask, const Vec3& at, Vec3& top, Vec3& in) {
    if (!ask.eye_valid) return false;
    const Vec3 eye = at + vec_at(ask.eye) * (1.0f / g_sc);
    Vec3 hold;
    if (!finite(eye) || !ledge_near(eye, g_in, hold, in)) {
        g_ledge_rest = 0;
        return false;
    }
    if (g_ledge_rest-- > 0) return false;
    g_ledge_rest = 2;
    const float ahead = std::clamp(dot(hold - eye, in), 0.0f, 1.5f);
    const Vec3 high = eye + g_up * 0.10f;
    if (ray(high, high + in * (ahead + 0.60f)) != 0) return false;
    const Vec3 over = high + in * (ahead + 0.35f);
    const float down = dot(high - hold, g_up) + 0.35f;
    Vec3 p;
    if (ray(over, over - g_up * down, &p) != 1 || !finite(p)) return false;
    top = hold + g_up * dot(p - hold, g_up);
    return true;
}

// `v` (m/s) in the air this step, with nothing pulling him down.
void hold_in_air(const Mover& m, const Vec3& v) {
    if (!g_weightless) {
        g_weightless = true;
        g_weight = m.down[5];
    }
    m.set_air(v, g_up, g_sc, 0);
    m.off_feet();
    g_hang = g_air_on = true;
    g_air_v = v;
}
// ... and his weight his own again, going on at `v`.
void let_fall(const Mover& m, const Vec3& v) {
    const float w = g_weight / g_sc;
    m.set_air(v, g_up, g_sc, w > 5.0f && w < 80.0f ? w : kFallAfter);
    g_weightless = false;
}

// 1.0.1 (item 55 a) `v` (m/s) off his feet by his hands, as hold_in_air in the air; his own weight noted for when he lets
// go (let_fall) or the game keeps him on his feet (given back at the next step that does not lift him)
void lift_from_feet(const Mover& m, const Vec3& v) {
    if (!g_feet_lift) g_feet_weight = m.down[5];
    g_feet_lift = true;
    hold_in_air(m, v);
    g_weight = g_feet_weight;
}

void end_run() {
    if (!g_run.on && !g_run_on_wall && g_run_from < 0) return;
    g_run.on = false;
    g_run_on_wall = false;
    g_run_from = -10;
    std::lock_guard<std::mutex> hold(g_lock);
    g_stats.run_metres += g_run.metres;
    g_state.run_ends++;
}

// Off the wall (or the hold) at `v`: in the air at once, else as soon as he is (the lead holds R2: want_jump).
void leave_at(const Vec3& v, double now) {
    end_run();
    g_leave = Leave{};
    g_leave.on = finite(v);
    g_leave.v = v;
    g_leave.since = now;
}

void carry(const Vec3& v) {
    const float f[3] = {v.x, v.y, v.z};
    swing_drive_carry(f);
}

void forget(const Mover* m) {
    if (g_weightless && m != nullptr && air_type(player_move_type())) let_fall(*m, m->total(g_sc));
    if (g_feet_lift && m != nullptr && ground_type(player_move_type())) m->down[5] = g_feet_weight;  // (1.0.1)
    g_feet_lift = false;
    g_feet.off();
    g_weightless = false;
    end_run();
    g_cs = ClimbState{};
    g_in = ClimbIn{};
    g_holds = 0;
    g_leave = Leave{};
    g_clamber = Clamber{};
    g_clamber_next.on = false;
    g_touched = false;
    g_ids_known = false;
}

bool wall_normal(std::uint32_t player, Vec3& n) {
    const float* p = guest_ptr<const float>(player + kWallNormal);
    if (p == nullptr) return false;
    n = vec_at(p);
    const float l = quest::length(n);
    if (!(l > 0.5f && l < 1.5f)) return false;
    n = n * (1.0f / l);
    return true;
}

float g_super_v = 0;       // (item 89b) his super speed so far, m/s
long g_sprint_fast = 0;
#include "vr/climb_speed.inl"  // 1.0.1 (item 101)

// Told once a climb: the game (or the port) takes him over the top: the lead lets the hands go.
void clamber_told(bool game) {
    std::lock_guard<std::mutex> hold(g_lock);
    g_state.clambers++;
    g_stats.clambers++;
    g_stats.game_clambers += game ? 1 : 0;
}

}  // namespace

void climb_drive_set(const ClimbAsk& ask) {
    ClimbAsk a = ask;
    for (ClimbAskHold& h : a.hold) {
        for (int i = 0; i < 3; i++) {
            if (!std::isfinite(h.anchor[i]) || std::fabs(h.anchor[i]) > 1e7f || !std::isfinite(h.hand[i]) ||
                std::fabs(h.hand[i]) > 1e4f || !std::isfinite(h.n[i])) {
                h.on = false;
            }
        }
    }
    for (int i = 0; i < 3; i++) {
        if (!std::isfinite(a.throw_v[i])) a.throw_v[0] = a.throw_v[1] = a.throw_v[2] = 0;
        if (!std::isfinite(a.eye[i])) a.eye_valid = false;
    }
    for (int h = 0; h < 2; h++) {  // (0.6.8)
        for (int i = 0; i < 3; i++) {
            if (!std::isfinite(a.push_v[h][i]) || std::fabs(a.push_v[h][i]) > 30.0f) a.push_open[h] = false;
        }
    }
    float l = 0;
    for (float s : a.steer) l += s * s;
    if (!std::isfinite(l)) a.steer[0] = a.steer[1] = a.steer[2] = 0;
    else if (l > 1) for (float& s : a.steer) s /= std::sqrt(l);
    if (!(a.per_metre > 1)) a.climbing = a.wall_run = false;
    std::lock_guard<std::mutex> hold(g_lock);
    g_ask = a;
}

ClimbDriveState climb_drive_state() {
    std::lock_guard<std::mutex> hold(g_lock);
    return g_state;
}
ClimbDriveStats climb_drive_stats() {
    std::lock_guard<std::mutex> hold(g_lock);
    const ClimbDriveStats s = g_stats;
    g_stats = ClimbDriveStats{};
    return s;
}

bool climb_has_him() { return g_active && (g_run.on || g_holds > 0 || g_clamber.on); }

// Once a game step, after swing_drive_step (so what is written here is what moves him in the air); on the wall the same
// hands and the same run are written by on_wall_update_hook.
void climb_drive_step() {
    const double now = clock_now();
    const float dt = static_cast<float>(std::clamp(now - g_step_at, 0.0, 0.05));
    g_step_at = now;
    ClimbAsk ask;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        ask = g_ask;
    }
    g_mode = Mode::kNone;
    g_hang = g_want_wall = g_air_on = false;
    const std::uint32_t player = rd(kPlayer + kBias);
    Mover m;
    const float* pos = player != 0 ? guest_ptr<const float>(player + 0x20) : nullptr;
    const bool found = pos != nullptr && m.find(player);
    const bool works = calls_allowed();
    g_active = found && works && (ask.climbing || ask.wall_run);
    g_flash_wall = g_active && ask.wall_run && ask.super > 0;
    if (!g_active) {
        forget(found ? &m : nullptr);
        std::lock_guard<std::mutex> hold(g_lock);
        g_state.works = works;
        g_state.climbing = g_state.hanging = g_state.want_jump = g_state.clambering = g_state.running = false;
        g_state.feet_lift = false;
        g_state.run_speed = g_state.slide = g_state.climb_speed = 0;
        g_state.stretch[0] = g_state.stretch[1] = 0;
        return;
    }
    g_sc = ask.per_metre;
    g_up = up_of(ask);
    const Vec3 up = g_up;
    const float sc = g_sc;
    const Vec3 at = vec_at(pos) * (1.0f / sc);
    const Vec3 steer = vec_at(ask.steer);
    const int type = player_move_type();
    const bool air = air_type(type), wall = type == kOnWall, ground = ground_type(type);
    const bool canned = type >= 27 && type <= 30;
    if (!air) g_weightless = false;  // (the game's states give him his weight as they begin)
    if (!g_ids_known) {  // (nothing that happened before this was on)
        g_ids_known = true;
        g_throw_id = ask.throw_id;
        g_jump_id = ask.jump_id;
    }

    // ---- what he touches, and how fast he came to it: the speed of the last step he touched nothing
    Vec3 n;
    const bool touch = m.wall(n);
    const DriveState drive = swing_drive_state();
    float into = 0;
    bool hit = false;
    Vec3 came = drive.riding ? vec_at(drive.v) : m.total(sc);
    if (air && !touch) {
        g_free_v = came;
        g_free_at = now;
    } else if (air && touch) {
        if (now - g_free_at < 0.12) came = g_free_v;
        into = -dot(came, n);
        hit = !g_touched && std::fabs(dot(n, up)) < kClimbWall && into > 1.5f;
    }
    g_touched = touch && (air || wall);

    bool want_jump = false, threw = false, jumped = false, refused[2] = {false, false}, slipped[2] = {false, false};
    bool on_feet = false, lifted = false;  // (1.0.1: a hold had him on his feet; it lifted him straight off them)
    float climb_speed = 0;
    g_in = holds_in(ask);

    // ---- a web pulled: off the wall, the run's speed with him (R2 is the web's own pull, down in this very step: off the
    // wall has to come first in the game's transitions, and 0 does)
    if (ask.web) {
        if (g_run.on) carry(g_run.v * 0.95f + g_run.n * 1.0f);
        end_run();
        g_leave = Leave{};
        g_clamber = Clamber{};
        g_clamber_next.on = false;
        if (wall) {
            if (auto* st = guest_ptr<std::uint32_t>(player + kOnWallState)) *st = 0;
        }
        if (wall || canned || type == kAirToWall) g_no_wall_until = now + kNoWall;
        // (his weight his own again: the web bears him from its next step, and one let go before that bears nothing)
        if (air && g_weightless) let_fall(m, m.total(sc));
        g_weightless = false;
    }

    // ---- let go with a throw; a jump off a hold or a run (@jasariisari's find: not in the moment before a climb over the edge
    // begins either, or the leave starts all over and the climb is lost)
    const bool clambering = g_clamber.on || g_clamber_next.on;
    if (ask.throw_id != g_throw_id) {
        g_throw_id = ask.throw_id;
        if (!ask.web && !clambering && g_holds > 0) {
            const Vec3 v = climb_throw(vec_at(ask.throw_v), g_held_n, up, ask.launch);
            if (quest::length(v) > 0) {
                leave_at(v, now);
                g_leave.no_wall = kPushNoWall;  // (0.6.8: not caught straight back)
                threw = true;
            }
        }
    }
    // ---- 0.6.8 a push off the wall with open hands, no hold: off it and flown as a throw, not caught straight back
    bool pushed = false;
    {
        Vec3 wn{0, 0, 0};
        bool on_it = false;
        if (wall && !g_run.on) on_it = wall_normal(player, wn);
        else if (air && touch && !g_run.on && !swing_type(type) && std::fabs(dot(n, up)) < kClimbWall) wn = n, on_it = true;
        // (move47: never in the game's swing; the lead sends no push with a web out or as he swings either)
        const bool no_hold = g_holds == 0 && !g_in.hold[0].on && !g_in.hold[1].on;
        const bool may = ask.climbing && on_it && no_hold && !ask.web && !clambering && !g_leave.on && !threw;
        const Vec3 arms[2] = {vec_at(ask.push_v[0]), vec_at(ask.push_v[1])};
        const Vec3 arm = g_push.step(ask.push_open, arms, wn, may, now);
        if (quest::length(arm) > 0) {
            const Vec3 v = climb_throw(arm, wn, up, ask.launch);
            if (quest::length(v) > 0) {
                leave_at(v, now);
                g_leave.no_wall = kPushNoWall;
                pushed = true;
            }
        }
    }
    if (ask.jump_id != g_jump_id) {
        g_jump_id = ask.jump_id;
        Vec3 wn = g_run.on ? g_run.n : g_held_n;
        const bool known = g_run.on || g_holds > 0 || (wall && wall_normal(player, wn));
        if (!ask.web && !clambering && known) {
            // (off a hold or at rest the stick says where along it)
            const Vec3 along = g_run.on ? g_run.v : flat(steer, unit(wn)) * 3.0f;
            const Vec3 level = unit(flat(wn, up));
            leave_at(wall_jump(along, quest::length(level) > 0.5f ? level : wn, up), now);
            jumped = true;
        }
    }
    if (g_leave.on) {
        for (ClimbHold& c : g_in.hold) c.on = false;
        if (air && !swing_type(type)) {
            const float f[3] = {g_leave.v.x, g_leave.v.y, g_leave.v.z};
            if (g_clamber_next.on) {
                g_clamber.begin(g_clamber_next.top, g_clamber_next.in);
                g_clamber_next.on = false;
            } else {
                let_fall(m, g_leave.v);
                swing_drive_launch(f);  // (taken at the next step: the speed is kept up as he flies, swing_drive.cpp)
            }
            g_no_wall_until = now + g_leave.no_wall;
            g_leave.on = false;
        } else if (now - g_leave.since > kLeaveLongest) {
            g_leave.on = g_clamber_next.on = false;
        } else {
            want_jump = true;
            if (wall) {
                // (the jump is down from the lead's next frame: until then he goes on along the wall)
                if (g_leave.steps > 0) {
                    if (auto* st = guest_ptr<std::uint32_t>(player + kOnWallState)) *st = 0;
                } else {
                    g_mode = Mode::kLeave;
                }
                g_leave.steps++;
            }
        }
    }

    // ---- the port's clamber over a ledge (begun by the holds, then on its own)
    if (g_clamber.on) {
        for (ClimbHold& c : g_in.hold) c.on = false;
        if (air) {
            const Vec3 v = g_clamber.step(at, up, dt);
            if (g_clamber.on) hold_in_air(m, v);
            else let_fall(m, g_clamber.in * 1.2f);
        } else if (!(type == 1 || swing_type(type))) {  // he stands on it, or the game has him elsewhere
            g_clamber.on = false;
            g_clamber.done = true;
        }
        g_no_wall_until = std::max(g_no_wall_until, now + 0.15);
        if (g_clamber.done) {
            g_clamber.done = false;
            std::lock_guard<std::mutex> hold(g_lock);
            g_state.clambered++;
        }
    }

    // ---- the hands
    for (int h = 0; h < 2; h++) {
        ClimbHold& c = g_in.hold[h];
        if (!c.on || c.id == g_checked[h]) continue;
        g_checked[h] = c.id;  // a new hold: is there anything in the world where it is
        if (!hold_in_world(ray(c.anchor + c.n * kHoldRayOut, c.anchor - c.n * kHoldRayIn))) {
            g_bad[h] = c.id;
            c.on = false;
            refused[h] = true;
        }
    }
    climb_step(g_cs, at, g_in, dt);
    for (int h = 0; h < 2; h++) slipped[h] = g_cs.slip[h];
    if (g_cs.holds > 0) {
        end_run();
        Vec3 hn{0, 0, 0};
        bool wall_hold = false;
        for (int h = 0; h < 2; h++) {
            if (!g_in.hold[h].on || g_cs.slip[h]) continue;
            hn = hn + g_in.hold[h].n;
            wall_hold = wall_hold || climb_wall_hold(g_in.hold[h], up);
        }
        g_held_n = quest::length(unit(hn)) > 0.5f ? unit(hn) : g_held_n;
        Vec3 top, over;
        if (canned) {  // the game moves him itself: over the top, round a corner
            const bool over_top = g_wall_result == 3 || g_wall_result == 4;
            if (over_top) {
                if (!g_game_clamber) clamber_told(true);
                g_game_clamber = true;
            } else {
                slipped[0] = g_in.hold[0].on, slipped[1] = g_in.hold[1].on;
            }
        } else if (wall) {
            g_mode = Mode::kHands;
            climb_speed = quest::length(g_cs.move);
            // a ledge: the game's own climb to the roof takes him; where it does not, the port's
            if (top_here(ask, at, top, over)) {
                if (g_ledge_since < 0 || now - g_ledge_seen > kLedgeAway) g_ledge_since = now;
                g_ledge_seen = now;
                if (now - g_ledge_since > kLedgeWait) {
                    g_ledge_since = -1;
                    leave_at(up * 2.0f, now);
                    g_leave.steps = 1;  // (R2 is down from the next step on: off the wall has to come first in it)
                    want_jump = true;
                    g_clamber_next.on = true;
                    g_clamber_next.top = top;
                    g_clamber_next.in = over;
                    g_mode = Mode::kNone;
                    clamber_told(false);
                }
            } else if (g_ledge_rest == 2) {  // (looked, and none)
                g_ledge_since = -1;
            }
        } else if (ground) {
            // on his feet: a hold drawn down lifts him: a jump first (the lead presses R2), then the air's rule
            // 1.0.1 (item 55 a, option climb_from_feet_direct): a hold on a wall lifts him straight off his feet instead, as
            // in the air (no jump, no wait of the game's: climb_physics.h FeetLift); the jump if the game keeps him on them
            on_feet = true;
            const FeetHold how = g_feet.step(ask.feet_direct, dot(g_cs.off, up) > kJumpAsk, wall_hold && type == kIdle, now);
            if (how == FeetHold::kLift) {
                Vec3 v = g_cs.move;
                if (touch) g_drawn = 0;
                if (wall_hold && !touch && g_drawn < kDrawMost) {  // (to the wall his hand holds, as in the air)
                    v = v - unit(flat(g_held_n, up)) * kDraw;
                    g_drawn += kDraw * dt;
                }
                lift_from_feet(m, v);
                g_want_wall = wall_hold && touch && dot(n, g_held_n) > 0.5f;
                lifted = true;
            } else if (how == FeetHold::kJump) {
                if (now - g_press_at > kJumpRest) {
                    g_press_at = now;
                    std::lock_guard<std::mutex> hold(g_lock);
                    g_stats.presses++;
                }
                want_jump = now - g_press_at < kJumpPress;
            }
        } else if (air) {
            climb_speed = quest::length(g_cs.move);
            if (top_here(ask, at, top, over)) {
                clamber_told(false);
                g_clamber.begin(top, over);
                const Vec3 v = g_clamber.step(at, up, dt);
                hold_in_air(m, v);
            } else {
                Vec3 v = g_cs.move;
                if (touch) g_drawn = 0;
                if (wall_hold && !touch && g_drawn < kDrawMost) {  // to the wall his hand holds, until he touches it
                    v = v - unit(flat(g_held_n, up)) * kDraw;
                    g_drawn += kDraw * dt;
                }
                hold_in_air(m, v);
                g_want_wall = wall_hold && touch && dot(n, g_held_n) > 0.5f;
            }
        }
        std::lock_guard<std::mutex> hold(g_lock);
        if (air) g_stats.climbed += climb_speed * dt;
        g_stats.ground_steps += ground ? 1 : 0;
        g_stats.wall_steps += wall ? 1 : 0;
        g_stats.air_steps += air ? 1 : 0;
    } else {
        g_ledge_since = -1;
        g_game_clamber = false;
        g_drawn = 0;
        // the last hold let go of in the air, gently (or it slipped): he falls from where he is
        if (g_holds > 0 && air && g_weightless && !g_clamber.on) let_fall(m, m.total(sc) * 0.5f);
    }
    g_holds = g_cs.holds;
    if (!on_feet) g_feet.off();
    if (g_feet_lift && !lifted) {  // (1.0.1: the lift is over: in the air the air's rules have his weight; on his feet his own)
        if (ground) m.down[5] = g_feet_weight;
        g_feet_lift = false;
    }

    // ---- the wall run
    bool run_began = false;
    Vec3 run_v;
    flash_hop(m, at, air, ground, now, dt);  // 1.0.1 (item 101)
    if (g_run.on) {
        if (ask.wall_run && ground && g_run.super > 0 && now < g_flash.feet_until && !g_leave.on) {  // 1.0.1 (item 101: up a wall from his feet: the ground step's hook lifts him)
            g_run.step(steer, up, dt);
            g_run_touch_at = now;
            flash_lift(m, g_run.v - g_run.n * speed::kDrawn, 0);
            g_want_wall = true;
        } else if (!ask.wall_run || ground) {
            end_run();
            if (air && g_weightless) let_fall(m, g_run.v);
        } else if (wall) {
            g_run_on_wall = true;
            g_canned_since = -1;
            g_mode = Mode::kRun;  // (stepped by the wall's update, with its own time)
            g_flash.feet_until = -10;
            Vec3 off;
            const char* why = "";
            if (g_run.super > 0 && !g_leave.on && flash_leaves(at, now, off, why)) {  // 1.0.1 (item 101)
                leave_at(off, now);
                std::lock_guard<std::mutex> hold(g_lock);
                g_state.flash_left++, g_state.flash_why = why;
            }
        } else if (canned) {  // over the top, round a corner, over an obstacle: the game's move, his speed kept for after it
            if (g_canned_since < 0) g_canned_since = now;
            if (now - g_canned_since > 1.6) end_run();
        } else if (air && g_run_on_wall) {  // the wall is behind him
            const bool over = g_wall_result == 4 || g_wall_result == 3;
            const Vec3 v = over ? wall_run_over(g_run.v, g_run.n, up) : g_run.v + g_run.n * 1.0f;
            end_run();
            let_fall(m, v);
            carry(v);
            g_no_wall_until = now + kNoWall;
            std::lock_guard<std::mutex> hold(g_lock);
            g_stats.run_over++;
        } else if (air) {  // not on it yet: along it in the air, drawn to it, until the game takes him
            if (touch && std::fabs(dot(n, up)) < kRunWall) {
                g_run.follow(n);
                g_run_touch_at = now;
            }
            const bool lost = now - g_run_from > kRunAttach || now - g_run_touch_at > 0.2;
            if (lost || !g_run.step(steer, up, dt)) {
                const Vec3 v = g_run.v;
                const float went = g_run.metres;
                const bool late = now - g_run_from > kRunAttach, off = now - g_run_touch_at > 0.2;
                end_run();
                let_fall(m, v);
                carry(v);
                std::lock_guard<std::mutex> hold(g_lock);
                g_stats.run_lost++;
                (off ? g_stats.run_lost_touch : late ? g_stats.run_lost_late : g_stats.run_lost_slow)++;  // 1.0.1 (move87)
                g_stats.run_lost_metres = std::max(g_stats.run_lost_metres, went);
            } else {
                hold_in_air(m, g_run.v - g_run.n * (g_run.super > 0 && !touch ? speed::kDrawn : kRunDraw));
                g_want_wall = touch;
            }
        }
    } else if (ask.super > 0 && air && type != kAirToWall && hit && g_holds == 0 && !ask.web && !g_leave.on && !g_clamber.on && into > 5 && flash_over_low(m, at, n, came, now)) {  // 1.0.1 (item 101)
    } else if (ask.wall_run && !ask.web && g_holds == 0 && air && type != kAirToWall && touch && !g_leave.on &&
               !g_clamber.on && now >= g_no_wall_until && now - g_free_at < 0.12 &&
               wall_run_start(came, n, up, m.kind(), -dot(steer, n), run_v)) {
        if (ask.super > 0) speed::onto(came, n, up, run_v);  // 1.0.1 (item 101: all of his speed)
        g_run.begin_at(run_v, n), g_run.super = ask.super;
        run_began = true;
        g_run_on_wall = false;
        g_run_from = g_run_touch_at = now;
        g_canned_since = -1;
        g_wall_result = 1;
        hold_in_air(m, g_run.v - g_run.n * kRunDraw);
        g_want_wall = true;
    }
    if (ask.super > 0 && ask.wall_run && !ask.web && g_holds == 0 && !g_run.on && wall && !g_leave.on && !g_clamber.on && !g_clamber_next.on && flash_from_rest(player, steer, now)) {  // 1.0.1 (item 101)
        g_run.super = ask.super, g_run_on_wall = run_began = true;
        g_run_from = g_run_touch_at = now, g_canned_since = -1;
        g_mode = Mode::kRun;
    }
    if (!g_run.on && !g_run_on_wall) g_run_from = -10;

    const bool step_felt = g_run.footstep();
    std::lock_guard<std::mutex> hold(g_lock);
    g_stats.steps++;
    g_state.works = true;
    g_state.climbing = g_holds > 0;
    g_state.hanging = g_holds > 0 && air;
    g_state.want_jump = want_jump;
    g_state.feet_lift = lifted;
    g_state.feet_lifts = g_feet.lifts;
    g_state.feet_jumps = g_feet.jumps;
    g_state.clambering = g_clamber.on || g_clamber_next.on;
    g_state.running = g_run.on;
    g_state.run_speed = g_run.on ? quest::length(g_run.v) : 0.0f;
    g_state.slide = g_run.on ? std::max(0.0f, -dot(g_run.v, up)) : 0.0f;
    g_state.climb_speed = climb_speed;
    g_state.run_steps += step_felt ? 1 : 0;
    for (int h = 0; h < 2; h++) {
        g_state.stretch[h] = g_holds > 0 && g_in.hold[h].on && std::isfinite(g_cs.stretch[h]) ? g_cs.stretch[h] : 0.0f;
        g_state.slips[h] += slipped[h] ? 1 : 0;
        if (slipped[h]) g_state.slip_far[h] = g_cs.slip[h] && std::isfinite(g_cs.stretch[h]) ? g_cs.stretch[h] : 0.0f;
        g_state.refused[h] += refused[h] ? 1 : 0;
        g_stats.refused += refused[h] ? 1 : 0;
    }
    if (hit) g_state.wall_hits++, g_state.hit_speed = into;
    if (threw || jumped) {
        (threw ? g_state.launches : g_state.jumps)++;
        (threw ? g_stats.launches : g_stats.jumps)++;
        g_state.launch_speed = quest::length(g_leave.v);
        g_stats.launch_most = std::max(g_stats.launch_most, g_state.launch_speed);
    }
    if (pushed) {  // (0.6.8)
        g_state.pushes++;
        g_stats.pushes++;
        g_state.launch_speed = quest::length(g_leave.v);
        g_stats.launch_most = std::max(g_stats.launch_most, g_state.launch_speed);
    }
    if (run_began) {
        g_state.runs++;
        g_state.run_start_speed = quest::length(g_run.v);
        g_stats.runs++;
        g_stats.run_fastest = std::max(g_stats.run_fastest, g_state.run_start_speed);
    }
}

// The game's swing still ends (its update has just run, with no web held): the run's or the hand's speed is his.
void climb_after_swing(std::uint32_t player) {
    Mover m;
    if (g_air_on && m.find(player)) m.all_his_own(g_air_v, g_sc);
}

// OnWall's update (state r0, ms r1, the owner r2): the game's own first, told which way he goes and how long the stick has
// been held (a walk or a run), so that its animation, its turn of his body, its corners, obstacles and the top work; then,
// where it left him on the wall, his speed along it is the climb's or the run's (what goes into or off the wall stays the
// game's: it keeps him on it).
bool on_wall_update_hook(Cpu& cpu) {
    if (g_inside || g_mode == Mode::kNone) return false;
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    const std::uint32_t state = r[0], ms = r[1], owner = r[2];
    if (state == 0 || ms == 0 || ms > 250 || rd(state) != kOnWallVtable + kBias) return false;
    const std::uint32_t player = rd(kPlayer + kBias);
    if (player == 0 || !calls_allowed()) return false;
    Mover m;
    const float* pos = guest_ptr<const float>(player + 0x20);
    const float* face = guest_ptr<const float>(player + kFacing);
    auto* result = guest_ptr<std::uint32_t>(player + kOnWallState);
    auto* own_move = guest_ptr<std::uint8_t>(state + 0x48);
    Vec3 n;
    if (pos == nullptr || face == nullptr || result == nullptr || own_move == nullptr || !m.find(player) ||
        !wall_normal(player, n)) {
        return false;
    }
    ClimbAsk ask;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        ask = g_ask;
    }
    const float dt = static_cast<float>(ms) * 0.001f, sc = g_sc;
    const Vec3 up = g_up, at = vec_at(pos) * (1.0f / sc);
    const Vec3 wall_up = unit(flat(up, n));
    const Mode mode = g_mode;
    Vec3 want, way;
    bool feed = false;
    std::int32_t held_ms = 0;
    if (mode == Mode::kHands) {
        climb_step(g_cs, at, g_in, dt);
        want = flat(g_cs.move, n);
        // past the wall's side edge there is nothing to be on: no further that way (his facing is up: the game looks only
        // ahead of him)
        const Vec3 side = want - wall_up * dot(want, wall_up);
        if (quest::length(side) > 0.25f) {
            if (g_edge_rest-- <= 0) {
                g_edge_rest = 2;
                const Vec3 a = at + unit(side) * 0.45f + n * 0.35f;
                g_edge_open = ray(a, a - n * 1.5f) == 0;
            }
            if (g_edge_open) {
                want = want - side;
                std::lock_guard<std::mutex> hold(g_lock);
                g_stats.edges++;
            }
        } else {
            g_edge_rest = 0;
            g_edge_open = false;
        }
        const Vec3 f = unit(flat(vec_at(face), n));
        way = turn_on_wall(f, wall_up, n, kFaceTurn * dt);
        feed = quest::length(want) > 0.12f || dot(f, wall_up) < 0.998f;
        held_ms = 60;  // (a walk)
        if (auto* fresh = guest_ptr<std::uint8_t>(player + kWallFresh)) *fresh = 0;  // (no run, however he came onto it)
    } else if (mode == Mode::kRun) {
        g_run.follow(n);
        if (!g_run.step(vec_at(ask.steer), up, dt)) {
            end_run();
            return false;  // slow enough to cling: the game's own from here on
        }
        want = g_run.v;
        way = unit(want);
        feed = true;
        held_ms = 5000;  // (a run)
        if (g_run.super > 0) own_clip_say(std::clamp(quest::length(want) / 10.0f, 1.0f, 2.2f));  // 1.0.1 (item 101)
    } else {
        want = flat(g_leave.v, n);
    }
    // what it reads of the stick
    const std::uint32_t stick = game_call(kStickOf, &player, 1);
    auto* held = stick != 0 ? guest_ptr<std::uint8_t>(stick + 0xd) : nullptr;
    auto* held_for = stick != 0 ? guest_ptr<std::int32_t>(stick + 0x30) : nullptr;
    float* bend = guest_ptr<float>(player + kStickBend);
    if (held == nullptr || held_for == nullptr || bend == nullptr) return false;
    const std::uint8_t held_was = *held;
    const std::int32_t held_for_was = *held_for;
    float bend_was[4];
    std::copy(bend, bend + 4, bend_was);
    *held = feed ? 1 : 0;
    *held_for = feed ? held_ms : 0;
    if (feed) bend[0] = -10000.0f;
    g_feed = feed;
    g_feed_way = way;
    const std::uint32_t args[3] = {state, ms, owner};
    g_inside = true;
    game_call(kOnWallUpdate, args, 3);
    g_inside = false;
    g_feed = false;
    *held = held_was;
    *held_for = held_for_was;
    std::copy(bend_was, bend_was + 4, bend);

    const std::uint32_t said = *own_move != 0 ? rd(state + 0x4c) : *result;
    g_wall_result = said;
    bool handed = false;
    float moved = 0;
    if (said == 1 && *own_move == 0) {
        const Vec3 game = m.total(sc);
        const float game_speed = quest::length(flat(game, n));
        if (mode == Mode::kRun && !(g_run.super > 0) && g_run.t > 0.4f && quest::length(vec_at(ask.steer)) > 0.5f) {
            // the stick along his way, and no faster than the game runs on a wall: its own run goes on from here
            const Vec3 stick_way = wall_up * -dot(vec_at(ask.steer), n) + flat(vec_at(ask.steer), n);
            handed = quest::length(want) <= game_speed + 0.2f && dot(unit(stick_way), way) > 0.7f;
        }
        m.all_his_own(flat(want, n) + n * dot(game, n), sc);
        moved = quest::length(flat(want, n)) * dt;
    } else if (mode == Mode::kHands && said == 3 && !g_game_clamber) {
        g_game_clamber = true;  // the game's own climb over the top begins
        clamber_told(true);
    }
    if (handed) end_run();
    std::lock_guard<std::mutex> hold(g_lock);
    g_stats.wraps++;
    g_stats.fed += feed ? 1 : 0;
    g_stats.run_handed += handed ? 1 : 0;
    if (mode == Mode::kHands) g_stats.climbed += moved;
    return true;
}

// May he go onto the wall he touches (conditions 119, 120: asked by the game's jumps, falls and swing-outs): its own test
// wants him going INTO the wall at more than 1 m/s and 2 m over the ground. A hand that holds that wall, and a run along
// it, count as both; the rest (a wall of the kind he can be on, upright enough, the skill) stays the game's.
bool fall_to_wall_hook(Cpu& cpu) {
    if (g_inside_attach || !g_active) return false;
    std::uint32_t* r = guest_regs(cpu);
    const std::uint32_t player = rd(kPlayer + kBias);
    if (r == nullptr || player == 0 || r[0] != player) return false;
    // (1.0.1: nor off the Goblin's glider, nor as he flies: those brake at a wall and slide along it)
    const DriveState drive = swing_drive_state();
    const OntoWall answer = drive.glider.where == glider::kRiding || drive.flight.id != 0 ? OntoWall::kNo : onto_wall(clock_now(), g_no_wall_until, g_clamber.on || g_leave.on, g_want_wall);
    if (answer == OntoWall::kNo) {  // just off it: not back at once
        r[0] = 0;
        std::lock_guard<std::mutex> hold(g_lock);
        g_stats.attach_no++;
        return true;
    }
    Mover m;
    Vec3 n;
    if (answer != OntoWall::kAsk || !calls_allowed() || !m.find(player) || !m.wall(n)) return false;
    float way[4];
    std::copy(m.way, m.way + 4, way);
    float down = m.down[4];
    m.way[0] = -n.x, m.way[1] = -n.y, m.way[2] = -n.z;
    m.way[3] = 5.0f * g_sc;
    m.down[4] = 0;
    g_inside_attach = true;
    const std::uint32_t yes = game_call(kOntoWall, &player, 1);
    g_inside_attach = false;
    std::copy(way, way + 4, m.way);
    m.down[4] = down;
    r[0] = yes;
    std::lock_guard<std::mutex> hold(g_lock);
    g_stats.attach_asked++;
    g_stats.attached += yes != 0 ? 1 : 0;
    return true;
}

// His height over the ground as the game asks it: far, while a hand or a run holds him in the air (no landing pose over a
// floor he does not fall to, no dive after 25 m of nothing). Anyone else's is the game's.
bool distance_to_ground_hook(Cpu& cpu) {
    if (!g_hang && !g_inside_attach) return false;
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[0] == 0 || r[0] != rd(kPlayer + kBias)) return false;
    const float far = kFarGround * g_sc;
    std::memcpy(&r[0], &far, 4);
    g_stats.distance_told++;  // (the game's thread; a count for the log)
    return true;
}

// 1.0.1 (item 98, sprint.h): his step on the ground (state, ms, player): how long the stick has been all the way is the port's to
// say (the game's own count is lost at every slip), and a sprint gains speed and turns quicker: its ms is used for those two alone.
SprintSay g_sprint_say;
long g_sprint_steps = 0;
bool g_inside_ground = false;
constexpr std::uint32_t kGroundStep = 0x2c8880;
long sprint_fast_steps() { return g_sprint_fast; }
bool sprint_super() { return g_super_v > 0; }
void sprint_say(const SprintSay& say) {
    if (!say.on) g_super_v = 0;  // (the next one begins at the speed he has then)
    if (!say.flash && g_sprint_say.flash) g_pace.stop(), own_clip_say(1);  // 1.0.1 (item 101)
    else if (say.flash && !say.on && !g_run.on) own_clip_say(1);
    g_sprint_say = say;
}
long sprint_steps() { return g_sprint_steps; }
FlashTold flash_run_told() {
    FlashRun& f = g_flash;
    const FlashTold t{f.hops, f.ups, f.tops, f.loose, f.stuck, f.looks, f.blind, f.rounds, f.ledges, f.hop_high, f.top_speed};
    f.hops = f.ups = f.tops = f.loose = f.stuck = f.looks = f.blind = f.rounds = f.ledges = 0, f.hop_high = f.top_speed = 0;
    return t;
}
float flash_pace() { return g_pace.fresh(clock_now()) ? 0.0f : g_pace.v; }
bool ground_step_hook(Cpu& cpu) {
    if (g_inside_ground) return false;  // our own call: the game's code
    std::uint32_t* r = guest_regs(cpu);
    if (!g_sprint_say.own || r == nullptr || r[1] == 0 || r[1] > 250) return false;
    const std::uint32_t player = rd(kPlayer + kBias);
    if (player == 0 || r[2] != player || !calls_allowed()) return false;
    const std::uint32_t kept[4] = {r[0], r[1], r[2], r[3]};
    const std::uint32_t stick = game_call(kStickOf, &player, 1);
    std::copy(kept, kept + 4, r);
    auto* full_for = stick != 0 ? guest_ptr<std::int32_t>(stick + 0xf4) : nullptr;
    if (full_for == nullptr) return false;
    *full_for = g_sprint_say.on ? 60000 : 0;
    const float dt = static_cast<float>(r[1]) * 0.001f;
    if (g_sprint_say.on) r[1] = std::min<std::uint32_t>(120, static_cast<std::uint32_t>(static_cast<float>(r[1]) * g_sprint_say.quick));
    g_sprint_steps++;
    if (!g_sprint_say.on || (g_sprint_say.fast <= 0 && !g_sprint_say.flash)) return g_super_v = 0, false;
    // 1.0.1 (item 89b) the super speed: the game's own step (his turn, his clip, what it does at a kerb), then its speed taken on from
    // there; nothing of it while that step would not run him (he turns on the spot, a wall stopped him, a mission walks him: under 4 m/s)
    const std::uint32_t args[3] = {r[0], r[1], player};
    g_inside_ground = true;
    game_call(kGroundStep, args, 3);
    g_inside_ground = false;
    Mover m;
    if (!m.find(player) || !(g_sc > 1)) return true;
    const float is = m.way[3] / g_sc;
    const bool lifts = g_sprint_say.flash && (clock_now() < g_flash.feet_until || clock_now() < g_flash.hop_until);  // 1.0.1 (item 101)
    if (!lifts && (!std::isfinite(is) || is < 4)) return g_super_v = 0, true;
    if (g_sprint_say.flash) return flash_ground(m, g_sprint_say, is, clock_now(), dt), true;
    g_super_v = std::min(g_sprint_say.fast, std::max(g_super_v, is) + kSuperPicks * dt);
    if (Vec3 n; m.wall(n)) {  // (into a wall he runs no faster than the game has him; along it he goes on)
        const float into = -dot(Vec3{m.way[0], m.way[1], m.way[2]}, n);
        if (into > 0.3f) g_super_v = is;
    }
    if (g_super_v > is) {
        m.way[3] = g_super_v * g_sc, g_sprint_fast++;
        if (!(m.way[4] >= m.way[3])) m.way[4] = m.way[3];
    }
    return true;
}

// The stick's x and y, and its way on the wall, while on_wall_update_hook runs the game's update for the port.
bool wall_stick_hook(Cpu& cpu) {
    if (!g_feed) return false;
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    float* x = guest_ptr<float>(r[1]);
    float* y = guest_ptr<float>(r[2]);
    if (x == nullptr || y == nullptr) return false;
    *x = 0;
    *y = 1;
    return true;
}
bool wall_way_hook(Cpu& cpu) {
    if (!g_feed) return false;
    const std::uint32_t* r = guest_regs(cpu);
    float* out = r != nullptr ? guest_ptr<float>(r[0]) : nullptr;
    if (out == nullptr) return false;
    out[0] = g_feed_way.x, out[1] = g_feed_way.y, out[2] = g_feed_way.z;
    return true;
}

#include "vr/own_time.inl"  // 1.0.1 (item 101)

}  // namespace tvr
