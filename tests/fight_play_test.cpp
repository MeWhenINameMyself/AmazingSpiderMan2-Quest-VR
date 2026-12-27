// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 99): the fight's frame as the game runs it: tasm2vr.cpp's combat51 part cut out whole (fight_cut.h) and vr/fight_play.inl
// (fight_play_cut.h), in a stand-in game, in the order of a real frame: the inputs, the pad's frame, the game's step (its warnings,
// flags and places change there, the room's map is known only after it), after the step, the marks. Run by tools/test_fight_play.py.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "core/log.h"
#include "vr/characters.h"
#include "vr/body_state.h"
#include "vr/claims.h"
#include "vr/combat_blow.h"
#include "vr/combat_colours.h"
#include "vr/combat_cue.h"
#include "vr/combat_feel.h"
#include "vr/enemy_hurt.h"
#include "vr/fight_signs.h"
#include "vr/fight_tale.h"
#include "vr/game_events.h"
#include "vr/motion.h"
#include "vr/overlay.h"
#include "vr/play_log.h"
#include "vr/powers.h"
#include "vr/settings.h"
#include "vr/web_taps.h"

static double g_test_time = 100;
static std::vector<std::string> g_log;

namespace tvr {
void vlogf(int, const char* fmt, va_list ap) {
    char s[1200];
    std::vsnprintf(s, sizeof s, fmt, ap);
    g_log.push_back(s);
}
void logf(int level, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vlogf(level, fmt, ap);
    va_end(ap);
}
double now_seconds() { return g_test_time; }
using quest::Vec3;

// ---- the stand-in game: its enemies (world: units, z up; the room's metres are 100 of them), its warnings, what it answers
struct TestFoe {
    FoeSeen f;
    bool near = true;  // his body is read (within 4.5 m)
};
static std::vector<TestFoe> t_foes;
static std::vector<SenseWarn> t_warns;
static std::vector<int> t_hits;
static bool t_stepped = false, t_watch = false, t_boss = false;
static long t_early = 0;  // the room's map asked for before the game's step
static int t_target = -1;

static float t_scale = 100;  // the game's units in a metre of the room (the option World size)
WorldFromRoom overlay_world() {
    WorldFromRoom w;
    if (!t_stepped) {
        t_early++;
        return w;
    }
    w.valid = true, w.scale = t_scale;
    // room x -> world x, room y (up) -> world z, room z (back) -> world -y
    const float m[9] = {t_scale, 0, 0, 0, 0, -t_scale, 0, t_scale, 0};
    std::copy(m, m + 9, w.lin);
    return w;
}
Vec3 room_of(const WorldFromRoom& w, const float p[3]) {
    const float s2 = w.scale * w.scale, d[3] = {p[0] - w.t[0], p[1] - w.t[1], p[2] - w.t[2]};
    return Vec3{(w.lin[0] * d[0] + w.lin[3] * d[1] + w.lin[6] * d[2]) / s2, (w.lin[1] * d[0] + w.lin[4] * d[1] + w.lin[7] * d[2]) / s2,
                (w.lin[2] * d[0] + w.lin[5] * d[1] + w.lin[8] * d[2]) / s2};
}
int foe_states(FoeSeen* out, int most, float reach) {
    int n = 0;
    for (const TestFoe& t : t_foes) {
        if (n < most && std::hypot(t.f.at[0], t.f.at[1]) <= reach && t.f.health > 0) out[n] = t.f, out[n].target = t.f.id == t_target, n++;
    }
    return n;
}
int enemy_skeletons(EnemyJoints* out, int most, float reach) {
    int n = 0;
    for (const TestFoe& t : t_foes) {
        if (n >= most || std::hypot(t.f.at[0], t.f.at[1]) > reach || (t.f.flags & 2u) != 0) continue;
        EnemyJoints& e = out[n++];
        e = EnemyJoints{};
        e.id = t.f.id, e.type = t.f.type, e.air = t.f.air, e.target = t.f.id == t_target;
        std::copy(t.f.at, t.f.at + 3, e.feet);
    }
    return n;
}
int combat_target_id() { return t_target; }
bool combat_enemy_boss(int) { return t_boss; }
bool combat_enemy_health(int id, float& h) {
    for (const TestFoe& t : t_foes) if (t.f.id == id) return h = t.f.health, true;
    return false;
}
void sense_warn_watch(bool on) { t_watch = on; }
int take_sense_warns(SenseWarn* out, int most) {
    int n = 0;
    for (const SenseWarn& w : t_warns) if (n < most && t_watch) out[n++] = w;
    t_warns.clear();
    return n;
}
int take_hit_enemies(int* out, int most) {
    int n = 0;
    for (int i : t_hits) if (n < most) out[n++] = i;
    t_hits.clear();
    return n;
}
SkeletonStats take_skeleton_stats() { return {}; }
CircleBonusStats take_circle_bonus_stats() { return {}; }
void circle_bonus_ask(int, float, double, float) {}
void circle_bonus_step(double) {}
static bool t_arrow_hid = false;
bool g_webless = false;  // (item 103: the one he plays has no webs; vr/ability_play.inl says it)
void hide_blow_arrow(bool hide) { t_arrow_hid = hide; }
static std::vector<int> t_begins;
int take_combat_begins(combat_speed::Began* out, int most) {
    int n = 0;
    for (int skill : t_begins) if (n < most) out[n] = combat_speed::Began{}, out[n].skill = skill, out[n].other = true, n++;
    t_begins.clear();
    return n;
}
static int t_move = 39;
int player_move_type() { return t_move; }
// ... he flies: his speed asked for (world, m/s), a wall between
bool g_hand_full[2] = {false, false};
bool g_physics_on = true, g_gliding = false, g_flies = false, g_glider_rides = false;
int g_body_state = kMoveStanding, g_up_axis = 2;
float g_up_sign = 1;
static std::vector<Vec3> t_launch;
static bool t_wall = false;
void swing_drive_launch(const float v[3]) { t_launch.push_back(Vec3{v[0], v[1], v[2]}); }
static int t_webs_off = 0;  // (his webs let go: the real one is run by tests/move_glue_test.cpp)
void phys_webs_off(double) { t_webs_off++; }
int swing_drive_world_ray(const float*, const float*, float*) { return t_wall ? 1 : 0; }
void world_of(const WorldFromRoom& w, const Vec3& p, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = w.t[i] + w.lin[3 * i] * p.x + w.lin[3 * i + 1] * p.y + w.lin[3 * i + 2] * p.z;
}
static bool t_combo = false;
bool web_combo_open(web_taps::ComboWindow&) { return t_combo; }

Settings g_settings;
#include "pick_cut.h"  // (motion.cpp's pick_along_line)
AimReach aim_reach(bool web) { return web ? AimReach{0.30f, 1500, 45} : AimReach{0.60f, 700, 45}; }
static int t_forgotten = 0;
int hints_forgotten() { return t_forgotten; }
struct TestMenu {
    std::vector<std::string> told;
    void hint(const char* key, const char*, double, bool = false) { told.push_back(key); }
} g_menu;
long g_frames = 0;
bool g_first_person = true;
combat_feel::Accents g_accents;
struct TestMotion {
    bool shut[2] = {false, false};
    bool fist(int h) const { return shut[h]; }
} g_motion;
static int t_clips = 0;
enum Feel : int { kFeelCombat = 0 };
void clip(int, double, float, float, float, Feel = kFeelCombat) { t_clips++; }
blows::Ledger g_blows;
blows::Throw* g_blow_now = nullptr;
tale::Tale g_tale;  // 1.0.2: the fight told in the log
bool g_blow_first = false;
// ... what the moves ask of the port: his hands (claims_body), the powers' charge and rest, the game's damage, the sounds
claims::BodyNow g_claims_body;
claims::Claims g_claims;
unsigned g_claims_here = claims::kFeet | claims::kFight;
struct { float charged[2] = {0, 0}; } g_powers_own;
struct { powers::Cool heavy_rest; } g_powers_small;
struct Hurt { int id; int how; float punches; };
static std::vector<Hurt> t_hurt;
static std::vector<std::string> t_sounds;
static int t_stops = 0;
namespace enemy_hurt {
long hurt(int id, Move m, float punches, bool) { return t_hurt.push_back({id, m, punches}), static_cast<long>(t_hurt.size()); }
bool answered(long no, Result& out) { return out = Result{}, out.no = no, out.before = 100, out.after = 80, true; }
}
void hit_stop_ask(int) { t_stops++; }
void powers_sound_on(JNIEnv*, const char* name, float, int) { t_sounds.push_back(name); }
#include "fight_cut.h"
#include "fight_play_cut.h"
}  // namespace tvr

using namespace tvr;
static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what, double v = 0) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s (%g)\n", what, v);
}

struct Play {
    quest::FrameInfo fi;
    MotionInput in;
    MotionEvents mev;
    moves::GateIn gate;
    OverlayFrame ov;
    GameEvents ev;
    bool marks = true;  // (the frame gets as far as its picture)
    double hz = 72;
    int downs = 0;      // frames in which the motion is told a blow down reaches one who lies
    Play() {
        g_c51 = Combat51{}, g_signs = FightPlay{}, g_fm = FightMoves{}, g_fd = FightDive{}, g_fg = FightGuard{}, g_blows = blows::Ledger{}, g_claims_body = claims::BodyNow{}, t_hurt.clear(), t_sounds.clear(), t_stops = 0, t_combo = false;
        t_move = 39, g_body_state = kMoveStanding, t_launch.clear(), t_webs_off = 0, t_wall = g_gliding = g_flies = g_glider_rides = false, g_physics_on = true, t_scale = 100, g_claims_here = claims::kFeet | claims::kFight;
        g_powers_own.charged[0] = g_powers_own.charged[1] = 0, g_powers_small.heavy_rest = powers::Cool{};
        t_foes.clear(), t_warns.clear(), t_hits.clear(), t_target = -1, g_log.clear(), t_early = 0, g_motion = TestMotion{}, t_begins.clear(), t_clips = 0;
        g_settings = Settings{};
        g_settings.data_folder = "build/tests/fight_play";
        std::remove("build/tests/fight_play/vr_fight_signs.txt");
        fi.views_valid = true;
        fi.head.position = Vec3{0, 1.62f, 0};
        gate.first_person = gate.play = gate.fight = true;
        g_test_time += 50;
    }
    TestFoe& foe(int id, float side, float ahead, int type = 40000) {
        TestFoe t;
        t.f.id = id, t.f.type = type, t.f.health = 100, t.f.at[0] = side * 100, t.f.at[1] = ahead * 100, t.f.pickable = true;
        t_foes.push_back(t);
        if (t_target < 0) t_target = id;
        return t_foes.back();
    }
    void warn(int id, int side) {  // (comes in the game's next step)
        for (const TestFoe& t : t_foes) {
            if (t.f.id != id) continue;
            SenseWarn w;
            w.id = id, w.side = side, w.placed = true;
            std::copy(t.f.at, t.f.at + 3, w.from);
            t_warns.push_back(w);
        }
    }
    void frame(int n = 1) {
        for (int i = 0; i < n; i++) {
            g_frames++, g_test_time += 1 / hz;
            const double now = g_test_time;
            t_stepped = false;
            g_claims.begin(), g_claims_body.now = now, g_claims_body.fight = gate.fight;
            combat51_inputs(in, gate, gate.fight || gate.engage, now);
            downs += in.downed;
            if (g_c51.dive_gate) fight_dive_fists(now);
            combat51_after_pad(mev, fi, now);
            combat_blows_frame(mev, fi, now);
            t_stepped = true;  // (the game's step)
            combat_begins_frame();
            ev.hits_given = static_cast<int>(t_hits.size());
            combat_blow_landed(ev.hits_given, now);
            combat51_after_step(ev, fi, now);
            fight_sounds(nullptr);
            if (marks) combat51_marks(ov, fi, true, now);
            mev = MotionEvents{}, ev = GameEvents{};
        }
    }
    // His fist held back at the shoulder for so long (0: not), and thrown; `lands`: s later on that one.
    void hold(int h, double s) {
        claims::HandNow& k = g_claims_body.hand[h];
        k.valid = k.free = true, k.speed = 0.1f, k.at.side = h ? 0.2f : -0.2f, k.at.up = -0.1f, k.at.ahead = 0.0f, g_motion.shut[h] = true;
        for (int n = static_cast<int>(s * 72 + 0.5); n > 0; n--) frame();
    }
    void blow(int h, int lands_on, double after = 0.2, bool swipe = false) {
        claims::HandNow& k = g_claims_body.hand[h];
        k.at.ahead = 0.4f, k.speed = 4, frame(6);
        mev.punched[h] = true, mev.swiped[h] = swipe, mev.punch_peak[h] = 3, frame();
        k.speed = 0.2f;
        for (int n = static_cast<int>(after * 72 + 0.5); n > 0; n--) frame();
        if (lands_on > 0) t_hits.push_back(lands_on), frame();
    }
    int count(int kind, int enemy = -1) const {
        int k = 0;
        for (int i = 0; i < ov.mark_count; i++) k += ov.marks[i].kind == kind && (enemy < 0 || ov.marks[i].enemy == enemy);
        return k;
    }
    int danger() const {
        int k = 0;
        for (int i = 0; i < ov.mark_count; i++) k += ov.marks[i].rank == kRankDanger;
        return k;
    }
    static int lines(const char* what) {
        int k = 0;
        for (const std::string& s : g_log) k += s.find(what) != std::string::npos;
        return k;
    }
};

#include "fight_play_cases.h"  // (the slices, one after the other)

int main() {
    for (const Case& c : kCases) {
        const int was = g_failed;
        c.run();
        if (g_failed != was) std::printf("  ... in: %s\n", c.name);
    }
    std::printf("fight_play: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
