// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/game_events.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "core/crash.h"
#include "vr/health_beat.h"
#include "core/log.h"
#include "vr/combat_moves.h"  // 1.0.1 (item 51)
#include "vr/combat_speed.h"
#include "vr/no_webs.h"
#include "vr/own_time.h"
#include "vr/engine_camera.h"
#include "vr/event_feel.h"
#include "vr/game_options.h"
#include "vr/motion.h"
#include "vr/player.h"  // 1.0.1 (item 51: guest_read, the enemies' skeletons)
#include "vr/phone_map.h"  // 1.0.1 (item 23: crime_sound)
#include "vr/climb.h"
#include "vr/spidey_sense.h"
#include "vr/suits.h"  // 1.0.1 (item 69)
#include "vr/swing_drive.h"
#include "vr/threat_feel.h"
#include "vr/web_hold.h"  // 1.0.1 (session 93)
#include "vr/web_sound.h"
#include "vr/ui_search.h"
#include "vr/combat_feel.h"  // 1.0.1 (item 51, cfx)
#include "vr/combat_blow.h"  // 1.0.1 (session 87)
#include "vr/cheats.h"
#include "vr/spawn.h"
#include "vr/trophies.h"  // 1.0.1 (item 102)
#include "vr/house_count.h"  // 1.0.1 (item 107)
#include "vr/enemy_hurt.h"
#include "vr/fight_arm.h"  // 1.0.1 (item 99)
#include "vr/people_hold.h"  // 1.0.1 (item 85)

namespace tvr {
namespace {

// Counted by the hooks (the game's thread), taken by the VR frame.
std::atomic<int> g_hits_given{0};
std::atomic<int> g_hits_taken{0};
std::atomic<int> g_spider_sense{0};
std::atomic<int> g_landings{0};
std::atomic<int> g_swing_webs{0};
std::atomic<int> g_shots[2];
std::atomic<int> g_heavy{0};
std::atomic<int> g_steps{0};
std::atomic<int> g_counters{0};
std::atomic<int> g_aimed_id{-1};
std::atomic<int> g_aimed_kind{0};
std::atomic<int> g_aimed_hand{-1};

// The hands' lines (combat_aim) and the log's numbers: set and read on the game's thread (combat_aim is called by the
// frame before it runs the step, on the thread that runs the step).
CombatAim g_aim[2];
long g_aim_frame = -1;
CombatStats g_stats;

constexpr std::uint32_t kBias = kGameLoadBias;

std::uint32_t rd(std::uint32_t a) { return guest::read_u32(a); }
std::uint8_t rd8(std::uint32_t a) {
    const auto* p = guest_ptr<const std::uint8_t>(a);
    return p != nullptr ? *p : 0;
}

// Whether `obj` is the player: its vtable's slot holds this function (each of the hooked ones is the player class's
// own: report_combat.md, session 13; the vtable word at 0x12fa50c holds 0x2d7934, at 0x12fa534 0x2f1f38, so his
// vtable pointer is 0x12fa490, as civ found by slot +0x50 = 0x12fa4e0). The words in guest memory carry the load bias
// (elf::load relocates them); the file's value is accepted too.
bool is_player(std::uint32_t obj, std::uint32_t slot, std::uint32_t fn) {
    if (obj == 0) return false;
    const std::uint32_t vt = rd(obj);
    if (vt < kBias) return false;  // not a pointer into the game's loaded image
    const std::uint32_t w = rd(vt + slot);
    return w == fn + kBias || w == fn;
}

// The player's character class (the one vtable, around 0x12fa4c0, whose slots hold these two; about 60 game-object classes
// share that layout and none of them has either function, so both run for Spider-Man only):
//  - 0x2be7fc: one of his attacks landed on a target (reached through vtable slot 0x12fa4c8, 0x2bf6ec, only when he
//    is the hit's attacker and there is a target): it looks the attack up in his attack table, gives its points
//    (the HUD's "showCombo", 0x56c664) and its hit effects. Entry: push {r4-r11, lr}.
//  - 0x2e2fd4: he was hurt (vtable slot 0x12fa4c0; the enemies' classes have their own there): his knock-back, the
//    hurt sound, "EV_VO_SPIDERMAN_HURT", the electric sparks on his hands. Entry: push {r4-r11, lr}.
// 1.0.1 (item 51, combat_contact.h): the enemies his blows landed on (r2 at 0x2be7fc, the target: its +0x18 the id; Ghidra:
// FUN_002ce7fc(player, attack, target)), in order, for the frame (the same thread: the step runs inside the frame).
constexpr int kHitIdsMost = 8;
int g_hit_ids[kHitIdsMost];
int g_hit_id_n = 0;
int g_hit_last = 0;
long g_hit_count = 0;
bool hit_given_hook(Cpu& cpu) {
    if (const std::uint32_t* r = guest_regs(cpu)) cheats::blow_lands(r[1], r[2]);  // 1.0.1 (item 62d): a thrown body's, a shot's too
    if (enemy_hurt::inside()) return false;  // 1.0.1 (item 85): a thrown body's, a shot's: no fist's
    g_hits_given.fetch_add(1, std::memory_order_relaxed);
    if (const std::uint32_t* r = guest_regs(cpu)) {
        enemy_hurt::note_hit(r[1]);  // (how hard he strikes now)
        const std::uint32_t e = r[2];
        if (e >= 0x10000u && (e & 3u) == 0) g_hit_last = static_cast<int>(guest::read_u32(e + 0x18)), g_hit_count++;
        if (e >= 0x10000u && (e & 3u) == 0 && g_hit_id_n < kHitIdsMost)
            g_hit_ids[g_hit_id_n++] = static_cast<int>(guest::read_u32(e + 0x18));
    }
    return false;
}

// 0.6.5 where the warning and the blows he takes come from (option haptic_direction; threat_feel.h). All of it on the
// game's thread, in calls where the game itself uses the same objects; only reads. Off: nothing is read.
//  - An object's place in the world: +0x20 (3 floats, game units), its id: +0x18.
//  - The game's objects by id: a std::map in [0x134f4b8] (+0x64 the map: root +8; a node's left +8, right +0xc, id
//    +0x10, object +0x14), searched as 0x413130 does.
//  - The hurt info (r1 at 0x2e2fd4): +0x60 its attacker's id, a guarded number (0x1b888c); the hurt function looks him up
//    (0x2e3298..0x2e32b4) and turns Spider-Man to him (0x268c64: his vtable +0xe0 with object+0x20 - player+0x20); with
//    none it turns him along -(+0xec, +0xf0, +0xf4), the blow's own way (0x2e33b4).
constexpr std::uint32_t kPlayerPtr = 0x134f4b0, kObjectsPtr = 0x134f4b8;
struct ThreatSeen {
    bool sense_new = false, taken_new = false;
    float sense[3] = {}, taken[3] = {};
    std::uint32_t warned_id = 0;  // the enemy that warned last, and when
    double warned_at = -100;
    ThreatStats st;
};
std::atomic<bool> g_threat_on{false};
ThreatSeen g_threat;

double threat_clock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool is_object(std::uint32_t a) { return a >= 0x10000u && (a & 3u) == 0; }

bool place_of(std::uint32_t object, float out[3]) {
    const float* p = is_object(object) ? guest_ptr<const float>(object + 0x20) : nullptr;
    if (p == nullptr) return false;
    std::copy(p, p + 3, out);
    return threat_finite(out);
}

std::uint32_t object_by_id(std::int32_t id) {
    const std::uint32_t manager = rd(kObjectsPtr + kBias);
    const std::uint32_t map = is_object(manager) ? rd(manager + 0x64) : 0;
    std::uint32_t node = is_object(map) ? rd(map + 8) : 0;
    for (int deep = 0; deep < 64 && is_object(node); deep++) {
        const std::int32_t here = static_cast<std::int32_t>(rd(node + 0x10));
        if (here == id) return rd(node + 0x14);
        node = rd(node + (here < id ? 0xc : 8));
    }
    return 0;
}

// From him to an object; false for himself or no object.
bool way_to(std::uint32_t object, float w[3]) {
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    float him[3], it[3];
    return object != player && place_of(player, him) && place_of(object, it) && threat_between(him, it, w);
}

// An enemy warns (r0 at 0x27ec70 and 0x2b7f7c)
void note_threat(std::uint32_t enemy) {
    ThreatSeen& t = g_threat;
    float w[3];
    t.st.warnings++;
    if (!way_to(enemy, w)) return;
    t.st.warned++;
    std::copy(w, w + 3, t.sense);
    t.sense_new = true;
    t.warned_id = rd(enemy + 0x18);
    t.warned_at = threat_clock();
}

// He is hurt (0x2e2fd4: r0 the player, r1 the hurt info)
void note_blow(std::uint32_t player, std::uint32_t info) {
    ThreatSeen& t = g_threat;
    if (player == 0 || player != rd(kPlayerPtr + kBias)) return;
    t.st.blows++;
    float by_id[3], by_way[3], by_warned[3];
    bool attacker = false, way = false;
    if (is_object(info)) {
        std::int32_t id = 0;
        attacker = guarded_int(rd(info + 0x64), rd(info + 0x68), rd(info + 0x6c), id) && way_to(object_by_id(id), by_id);
        const float* v = guest_ptr<const float>(info + 0xec);
        way = v != nullptr && threat_from_way(v, by_way);
    }
    const bool warned = warned_lately(threat_clock(), t.warned_at) &&
                        way_to(object_by_id(static_cast<std::int32_t>(t.warned_id)), by_warned);
    const BlowFrom from = blow_from(attacker, way, warned);
    t.st.from[from]++;
    if (attacker && way) {
        t.st.both++;
        if (threat_agree(by_id, by_way)) t.st.agree++;
    }
    if (from == kBlowNobody) return;
    const float* w = from == kBlowAttacker ? by_id : from == kBlowWay ? by_way : by_warned;
    std::copy(w, w + 3, t.taken);
    t.taken_new = true;
}

bool hit_taken_hook(Cpu& cpu) {
    g_hits_taken.fetch_add(1, std::memory_order_relaxed);
    cheats::blow_taken();  // 1.0.1 (item 62d)
    const bool shield = cheats::shield_up();  // 1.0.1 (item 89b)
    if (g_threat_on.load(std::memory_order_relaxed) || shield) {
        const bool had = g_threat.taken_new;
        g_threat.taken_new = false;
        const std::uint32_t* r = guest_regs(cpu);
        if (r != nullptr) note_blow(r[0], r[1]);
        if (shield && r != nullptr && r[0] == rd(kPlayerPtr + kBias)) cheats::shield_meets(g_threat.taken_new ? g_threat.taken : nullptr);
        g_threat.taken_new = had || (g_threat.taken_new && g_threat_on.load(std::memory_order_relaxed));
    }
    return false;
}

// 0x27eaac: the player's spider-sense shown (r0 the player, r1 which of its four icons 0..3 at +0x61c..+0x628 to show,
// r2 how long, at +0x630). Called where a blow is coming at him (0x32ce34, right before the "ev_sfx_mc_spider_sense"
// sound at 0x32ce3c; 0x31b4d0; 0x3eeaf8). 0x27eb98 hides them all.
bool spider_sense_hook(Cpu&) {
    g_spider_sense.fetch_add(1, std::memory_order_relaxed);
    return false;
}

// ... and the two that know who warns (0x27ec70, 0x2b7f7c: r0 the enemy; 0x27ec70 writes the dodge's way into it)
// 1.0.1 (item 51, combat_moves.h Warnings): each warning's enemy and its side, for the counter by a blow toward him and the
// counter cue on him. 0x27ec70 is FUN_0028ec70(enemy, const char* event): it strstr()s the event name for _L, _R, _D, _U, _A
// (Ghidra, session 83) and writes enemy+0x3bc; r1 is that name at its entry (0x2b7f7c has none: side unknown).
constexpr int kWarnsMost = 8;
SenseWarn g_warns[kWarnsMost];
int g_warn_n = 0;
std::atomic<bool> g_warn_on{false};
void note_warn(std::uint32_t enemy, std::uint32_t name) {
    if (!g_warn_on.load(std::memory_order_relaxed) || !is_object(enemy) || g_warn_n >= kWarnsMost) return;
    SenseWarn& w = g_warns[g_warn_n++];
    w = SenseWarn{};
    w.id = static_cast<int>(rd(enemy + 0x18));
    char buf[25] = {};
    if (name >= 0x10000u) {
        for (int i = 0; i < 24; i++) {
            const std::uint8_t c = rd8(name + static_cast<std::uint32_t>(i));
            if (c == 0) break;
            buf[i] = static_cast<char>(c);
        }
    }
    w.side = name >= 0x10000u ? moves::warn_side_of(buf) : moves::kSideUnknown;
    w.placed = place_of(enemy, w.from);
}
bool sense_enemy_hook(Cpu& cpu) {
    g_spider_sense.fetch_add(1, std::memory_order_relaxed);
    if (g_threat_on.load(std::memory_order_relaxed)) {
        if (const std::uint32_t* r = guest_regs(cpu)) note_threat(r[0]);
    }
    // 1.0.1 (item 51; reads only while the frame watches; 0x2b7f7c's r1 is 1, no name)
    if (const std::uint32_t* r = guest_regs(cpu)) note_warn(r[0], r[1] >= 0x10000u ? r[1] : 0u);
    return false;
}

// 0x27eb98: all four spider-sense icons hidden (r0 the player; push {r4, lr}; mov r4, r0). Enemy message 0xd8's
// handler (inside 0x326aec) calls it at 0x326ca0 and then SHOWS icon 0 itself for 3000 ms (0x326ca4..0x326cbc: [r4 +
// 0x61c]'s vtable +0x4c with r1 = 1, +0x630 = 0xbb8), without 0x27eaac. Only that call (the return address 0x326ca4)
// is the warning; the 11 other callers just hide them. (0.5.2/0.5.3 hooked 0x326ca4 itself, inside the function, which
// turned the AOT engine off: game_events.h.)
bool icons_reset_hook(Cpu& cpu) {
    const std::uint32_t lr = guest_regs(cpu)[14] & ~1u;
    if (lr == 0x326ca4 + kBias) g_spider_sense.fetch_add(1, std::memory_order_relaxed);
    return false;
}

std::atomic<int> g_swing_hand_want{-1};
std::atomic<bool> g_web_pull{false};
std::atomic<bool> g_web_pull_used{false};
std::atomic<long> g_web_pulls{0};

// 0x2da5a0 CanMCDoStraightUpJump (r0 the player; entry push {r4-r8, lr}; mov r5, r0). While the port's web pull is
// pending: yes (r0 = 1), once, then the game's own answer again.
bool straight_up_hook(Cpu& cpu) {
    if (!g_web_pull.load(std::memory_order_relaxed)) return false;
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[0] == 0 || r[0] != rd(0x134f4b0 + kBias)) return false;
    g_web_pull.store(false, std::memory_order_relaxed);
    g_web_pull_used.store(true, std::memory_order_relaxed);
    g_web_pulls.fetch_add(1, std::memory_order_relaxed);
    r[0] = 1;
    return true;
}
std::atomic<long> g_swing_hands_set{0};

// 0.6.4 Physics swinging: the web's end the game's next swing hangs from (set_swing_anchor; world, game units)
std::atomic<bool> g_anchor_on{false};
std::atomic<float> g_anchor[3];
std::atomic<long> g_anchor_pivots{0}, g_anchor_lines{0}, g_anchor_refused{0}, g_swing_enters{0};
std::atomic<float> g_anchor_rope{0};  // the game's rope length at the last swing given our pivot (units)

bool anchor_now(float out[3]) {
    if (!g_anchor_on.load(std::memory_order_relaxed)) return false;
    for (int i = 0; i < 3; i++) {
        out[i] = g_anchor[i].load(std::memory_order_relaxed);
        if (!std::isfinite(out[i]) || std::fabs(out[i]) > 1e7f) return false;
    }
    return true;
}

// 0.6.4 the Swing state's enter 0x2ef280 (r0 the state, r2 the player; push {r4-r11, lr}; mov r1, #0): it takes the
// hold point player+0x354/+0x358/+0x35c as the swing's PIVOT (state+0x64..+0x6c) and the rope's length from it
// (state+0x2c = |pivot - player+0x20|), pushing a pivot that lies behind him ahead first (notes/swarm/session18/
// controls/d3.txt lines 2030-2071); the swing's update 0x2dae3c swings him about that pivot at that length (d3.txt).
// The game's own pick (0x2d8048, as CanSwing passes) and its web shot (0x2ef080) write the same three floats, so a
// write here only changes which point this swing hangs from: the web's end (Physics swinging), checked by the lead
// (web_swing.h anchor_for_game: above him, 3..45 m away). Plain floats in the player's own swing fields; no pointer.
bool swing_enter_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    g_swing_enters.fetch_add(1, std::memory_order_relaxed);
    float a[3];
    if (!anchor_now(a)) return false;
    const std::uint32_t player = rd(0x134f4b0 + kBias);
    float* hold = player != 0 && r[2] == player ? guest_ptr<float>(player + 0x354) : nullptr;
    const float* at = player != 0 ? guest_ptr<const float>(player + 0x20) : nullptr;
    if (hold == nullptr || at == nullptr) {
        g_anchor_refused.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    for (int i = 0; i < 3; i++) hold[i] = a[i];
    const float dx = a[0] - at[0], dy = a[1] - at[1], dz = a[2] - at[2];
    g_anchor_rope.store(std::sqrt(dx * dx + dy * dy + dz * dz), std::memory_order_relaxed);
    g_anchor_pivots.fetch_add(1, std::memory_order_relaxed);
    return false;
}

// ---- his animation events: 0x2f1f38 (player vtable slot +0xa4, word at 0x12fa534), r0 the player, r1 the event's name
// (a C string), once per event as the animation reaches it (report_combat.md session 13, part 5; the names are the
// handler's own strcmp literals, tools: s15 evcmp.py). Entry: push {r4-r11, lr}; mov r4, r0.
int web_ball_out(std::uint32_t player, std::uint32_t* r, bool left);  // 0.6.9 (below, with the web taps)

bool web_shot_heard();  // 1.0.1 (item 77; below, with the web taps)

// 0.6.10 (web_sound.h): the game's own swing web sound is a copy now (web_sound_copies, each frame); its events left out
std::atomic<bool> g_web_sound_copies{false};
std::atomic<int> g_web_sounds_left_out{0};
// 1.0.3 (web_sound.h fly_copy, ZipCopies; WebDoor)
std::atomic<double> g_zip_copies{-1};
std::atomic<bool> g_shot_copies{false};  // 1.0.4 (web_sound.h shot_copy)
std::mutex g_door_m;
WebDoor g_door[24];
int g_door_n = 0;
thread_local std::uint32_t t_clip_from = 0;  // the clips' sound player 0x2e1168 runs on this thread: who called it
thread_local bool t_clip_his = false;

// 0x2e1168 (vtable +0xac; push {r4-r11, lr}; sub sp): plays an animation's sound event, r0 whose, r1 "audio-p-<sound>". Only read.
bool clip_sound_hook(Cpu& cpu) {
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    t_clip_from = r[14];
    t_clip_his = r[0] != 0 && r[0] == rd(kPlayerPtr + kBias);
    return false;
}

// At the door: true = this web sound is a copy of one the port has played: its name is to be read as empty
bool web_door_hook(const std::uint32_t* r, const char* n) {
    if (!web_sound::web_name(n)) return false;
    const bool ours = port_sound_playing(), copies = g_web_sound_copies.load(std::memory_order_relaxed);
    const double now = now_seconds();
    const bool zip = !ours && now < g_zip_copies.load(std::memory_order_relaxed) &&
                     (std::strcmp(n, web_sound::kShotName) == 0 || std::strcmp(n, web_sound::kShot) == 0);
    const bool out = web_sound::fly_copy(n, copies, ours) || web_sound::shot_copy(n, g_shot_copies.load(std::memory_order_relaxed), ours) || zip;
    const std::uint32_t from = r[14];
    const bool by_clip = from >= 0x2e1168u + kBias && from < 0x2e1d50u + kBias;
    std::lock_guard<std::mutex> lock(g_door_m);
    if (g_door_n < static_cast<int>(sizeof g_door / sizeof *g_door)) {
        WebDoor& d = g_door[g_door_n++];
        std::snprintf(d.name, sizeof d.name, "%s", n);
        d.at = now, d.from = from - kBias, d.clip = by_clip ? t_clip_from - kBias : 0, d.his = by_clip && t_clip_his, d.ours = ours, d.left_out = out;
    }
    return out;
}

bool anim_event_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (!is_player(r[0], 0xa4, 0x2f1f38)) return false;
    const char* p = guest_ptr<const char>(r[1]);
    if (p == nullptr) return false;
    char n[32];
    size_t len = 0;
    while (len < sizeof(n) - 1 && p[len] != 0) {
        n[len] = p[len];
        len++;
    }
    if (len == sizeof(n) - 1) return false;  // longer than any it handles
    n[len] = 0;
    g_stats.events++;
    // 0.6.10 (web_sound.h): the swing start's web sound, which the port already played as his web left the hand: left out.
    // For an "S_" name 0x2f1f38 only calls the base handler 0x2c5a58, whose S_ branch (0x2c689c) plays it (vfunc +0xac)
    // and then keeps the name as the last event (+0x2cc: no condition of his graphs reads it); returning skips just that.
    if (web_sound::drop(n, g_web_sound_copies.load(std::memory_order_relaxed))) {
        g_web_sounds_left_out.fetch_add(1, std::memory_order_relaxed);
        TVR_LOG_LIMITED(1, kInfo, "vr: the game's swing web sound left out: the port played it as the web left his hand "
                        "(one web, one sound, at the shot)");
        return true;
    }
    // 1.0.3: the zip's clip; 1.0.4: any web shot of the game's while his own web is out, out of a fight: that web was heard at the trigger
    if (web_sound::shot_event(n) && (g_shot_copies.load(std::memory_order_relaxed) || now_seconds() < g_zip_copies.load(std::memory_order_relaxed))) {
        g_web_sounds_left_out.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    // 1.0.1 (item 77; session 93, web_hold.h): the web shot of a pull whose long web was heard and let go at once: one pull, one sound
    if (web_sound::shot_event(n) && web_shot_heard()) return true;
    // 1.0.2: a web of his fight leaves his hand now, as the game says: the same recording, by the port's quick way (it cannot: the game's own)
    if (web_sound::shot_event(n) && game_sound_quick(web_sound::kShotName)) return true;
    if (std::strcmp(n, "landing_sound") == 0) g_landings.fetch_add(1, std::memory_order_relaxed);
    else if (std::strcmp(n, "swing_web_shoot") == 0) {
        g_swing_webs.fetch_add(1, std::memory_order_relaxed);
        const int want = g_swing_hand_want.load(std::memory_order_relaxed);
        std::uint8_t* hand = want >= 0 ? guest_ptr<std::uint8_t>(r[0] + 0x361) : nullptr;
        if (hand != nullptr) {
            *hand = want == 0 ? 1 : 0;  // the game's 1 = his left
            g_swing_hands_set.fetch_add(1, std::memory_order_relaxed);
        }
    }
    else if (std::strcmp(n, "combatshootl") == 0 || std::strcmp(n, "combatshootr") == 0)
        // 0.6.9: a web ball leaves the hand whose trigger was tapped (0 his left, 1 his right)
        g_shots[web_ball_out(r[0], r, n[11] == 'l')].fetch_add(1, std::memory_order_relaxed);
    else if (std::strcmp(n, "combatsealballshootl") == 0)
        g_shots[0].fetch_add(1, std::memory_order_relaxed);
    else if (std::strcmp(n, "combatsealballshootr") == 0)
        g_shots[1].fetch_add(1, std::memory_order_relaxed);
    else if (std::strcmp(n, "combatshootboth") == 0 || std::strcmp(n, "combatshootbothnotarget") == 0) {
        g_shots[0].fetch_add(1, std::memory_order_relaxed);
        g_shots[1].fetch_add(1, std::memory_order_relaxed);
    } else if (std::strcmp(n, "heavypunch") == 0) g_heavy.fetch_add(1, std::memory_order_relaxed);
    else if (std::strcmp(n, "step_sound") == 0) g_steps.fetch_add(1, std::memory_order_relaxed);
    else if (std::strcmp(n, "counterstart") == 0) g_counters.fetch_add(1, std::memory_order_relaxed);
    return false;
}

// ---- the target by hand: SelectTarget 0x2d7934 (player vtable slot +0x7c, word at 0x12fa50c), r0 the player; it runs
// every step of his update (report_combat.md session 13, part 1). Its own idiom for "this one" (0x2e2fa8/0x2e2fb0,
// 0x32c92c/0x32c934): the setter 0x1f843c(K = [player+0x164], the enemy's id [E+0x18]) (stores K+0x80, refreshes the
// other listed enemies if it changed), then byte player+0x51c = 1 (SelectTarget's own path b keeps a target while it is
// set). The attack state takes K+0x80 as it begins (0x2af728), and the web shot's events end their lines on it, so the
// line must be set before X or B: motion.cpp's lines start on the fist's way out.
// Enemies: his own std::set at player+0x554 (header; root +0x558, leftmost +0x55c, count +0x564; a node's left +8,
// right +0xc, its enemy +0x10), the picker 0x2d6f9c's filter: (+0x14c & 0x40), (+0x14c & 0x80), !(+0x2fc & 2); dead
// byte +0x280 (0x2af424); position +0x20 (world, game units, z up); in the air byte +0x31c.
constexpr std::uint32_t kSetter = 0x1f843c;
constexpr int kMaxEnemies = 64;

// One kind's search: the cone (radians off the line, widened by a body's half width), the farthest.
struct AimRule {
    float cone, max_dist, radius;
};
constexpr AimRule kPunchRule{0.45f, 1000.0f, 45.0f};  // the game zips to an enemy 10 m off for a blow
constexpr AimRule kWebRule{0.30f, 3000.0f, 45.0f};    // the web reaches as far as the air enemies' search (3000)
constexpr float kWebAhead = 1.05f;                    // 0.6.9: none on a tap's line: the nearest within 60 degrees of it

// The live enemies of his set: their aim points (land: the position + 1 m, the chest; air: the position) and pointers.
int read_enemies(std::uint32_t player, float (*pts)[3], std::uint32_t* who, bool lying = false) {  // (lying: 1.0.1, item 99: the ones on the ground too)
    const std::uint32_t header = player + 0x554;
    const std::uint32_t count = rd(player + 0x564);
    if (count > static_cast<std::uint32_t>(kMaxEnemies)) return -1;
    if (count == 0) return 0;
    std::uint32_t stack[kMaxEnemies];
    int sp = 0, seen = 0, n = 0;
    const std::uint32_t root = rd(player + 0x558);
    if (root == 0 || root == header || (root & 3u) != 0) return -1;
    stack[sp++] = root;
    while (sp > 0) {
        const std::uint32_t node = stack[--sp];
        if (++seen > static_cast<int>(count)) return -1;  // more nodes than the count: not a tree as read
        const std::uint32_t e = rd(node + 0x10);
        const std::uint32_t l = rd(node + 8), rt = rd(node + 0xc);
        for (std::uint32_t c : {l, rt}) {
            if (c == 0) continue;
            if (c == header || (c & 3u) != 0 || sp >= kMaxEnemies) return -1;
            stack[sp++] = c;
        }
        if (e == 0) continue;
        if ((e & 3u) != 0) return -1;
        const std::uint32_t flags = rd(e + 0x14c);
        if (lying ? rd8(e + 0x280) != 0 || ((flags & 0xc0u) != 0xc0u && (rd(e + 0x2fc) & 2u) == 0)
                  : (flags & 0x40u) == 0 || (flags & 0x80u) == 0 || (rd(e + 0x2fc) & 2u) != 0 || rd8(e + 0x280) != 0) continue;
        const float x = guest::read_f32(e + 0x20), y = guest::read_f32(e + 0x24), z = guest::read_f32(e + 0x28);
        const bool air = rd8(e + 0x31c) != 0;
        pts[n][0] = x;
        pts[n][1] = y;
        pts[n][2] = z + (air ? 0.0f : 100.0f);
        who[n] = e;
        n++;
    }
    return seen == static_cast<int>(count) ? n : -1;
}

// ---- 0.6.5 how fast his blows land (combat_speed.h; option combat_speed; the owner: "a punch or swing gesture must land
// and register as soon as it is made (change the game's timing if need be)"). In a game step (0x2f625c): his animation
// advances (the clip's events fire there: movestart, moveend, attack, switch), then SelectTarget (combat_step, below),
// then the state machine (an attack's exit and enter), then the mover. combat_step sets the speed the clip plays at in
// the next step's advance; the three hooks (all AOT function entries) answer the attack button for a punch that waits,
// note an attack's start and give the game's own speed back at its end. Only the speed floats SetSpeed 0x237ebc writes
// itself are written (the component's +0x1c, its clip's +0x24), only after the three objects' vtables are the known
// ones and the clip is as long as the table says. No guest call is made. All of it runs on the thread that runs the
// game's step (the VR frame's: game_step), the hooks inside the step.
struct CombatDrive {
    std::atomic<int> mode{0};             // 0 the game's own, 1 fast, 2 instant (0 outside first person)
    std::atomic<bool> tutorial{false};    // 0.6.10: a tutorial step waits for a blow: the game reads its own button then
    std::mutex m;                         // the waiting punches (the frame pushes, the step takes)
    combat_speed::Waiting waiting;
    std::uint32_t player = 0;
    int skill = -1;                       // the attack begun (its skill), -1 none
    float since = 0;                      // ms since it began
    float own = 1;                        // the speed the game set for its clip
    float wrote = 0;                      // the speed last written
    bool ours = false;                    // the clip plays at a speed written here
    bool landed_seen = false;
    long step = 0, answered_step = -100;  // game steps seen; the step a waiting punch answered the button
    bool x_down = false;                  // 0.6.10 the pad's X as the frame last sent it; its last tap: down, up (s)
    double x_at = -10, x_up = -10;
    bool echo_seen = false;               // ... that tap, which the game still remembered, was refused (counted once)
    combat_speed::Begins begins;          // 0.6.10 the button's attacks as they begin, each with its throw (or none)
    CombatSpeedStats st;
};
CombatDrive g_cd;

// 0.6.9 (inputs O, web_taps.h): the web taps in a fight, in the same steps and under the same mutex (g_cd.m) as his blows
struct WebDrive {
    std::atomic<bool> on{false};         // a fight is on and the triggers are its webs (combat_web_frame, each frame)
    std::atomic<bool> gesture_b{false};  // B is down only because a trigger holds or tapped it; 0.6.10: or was, at its last press
                                         // (the game remembers a tap of B after it is up, as it does X's: combat_speed.h)
    std::atomic<bool> mirrored{false};   // the world is the room's mirror: the player's left hand is the game's right
    std::atomic<int> balls[2] = {};      // web balls out by the player's hand, since the frame last took them
    std::atomic<bool> quiet{false};      // 1.0.1 (item 77): the web shot that runs was heard as he pulled (Taps::quiet)
    web_taps::Taps taps;
    long answered = 0, swapped = 0;
    web_taps::ComboWindow combo;         // 1.0.1 (item 99): a web combo may begin now
};
WebDrive g_wd;
// the game's own names of the two events (strings of its file): a ball's event given the other one leaves the other hand
constexpr std::uint32_t kBallLeft = 0x11998dc, kBallRight = 0x1199928;

double combat_clock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// A game vtable word: the file's value plus the load bias (the file's value accepted too, as is_player does).
bool vt_is(std::uint32_t obj, std::uint32_t file_vt) {
    const std::uint32_t v = rd(obj);
    return v == file_vt + kBias || v == file_vt;
}

// His animation component (player+0x168, vtable 0x12f6198: slot +0x48 SetSpeed 0x237ebc) and its clip's timeline
// (component+0x40 the track, vtable 0x131e33c, whose slot +0x44 0x73e274 gives track+0xc, a pointer to the timeline,
// vtable 0x131df44: slot +0x50 0x8e0d70 its speed +0x24, slot 0 0x8e2618 its update: time +4, start +0x10, end
// +0x14), as SetSpeed's own chain 0x23ad4c reads them. False when one is not the known class.
bool combat_anim(std::uint32_t player, std::uint32_t& comp, std::uint32_t& line) {
    comp = rd(player + 0x168);
    if (comp == 0 || (comp & 3u) != 0 || !vt_is(comp, 0x12f6198)) return false;
    const std::uint32_t track = rd(comp + 0x40);
    if (track == 0 || (track & 3u) != 0 || !vt_is(track, 0x131e33c)) return false;
    line = rd(track + 0xc);
    return line != 0 && (line & 3u) == 0 && vt_is(line, 0x131df44);
}

// The speed of his clip as the game means it (1.0.1, item 101: in the Flash's slowed world he plays faster than the clock: own_time.h)
float clip_speed(std::uint32_t comp) { return own_clip_game(guest::read_f32(comp + 0x1c)); }

// What SetSpeed itself writes, both floats
bool combat_set_speed(std::uint32_t player, float s) {
    std::uint32_t comp = 0, line = 0;
    if (!std::isfinite(s) || s < 0.0f || !combat_anim(player, comp, line)) return false;
    float* a = guest_ptr<float>(comp + 0x1c);
    float* b = guest_ptr<float>(line + 0x24);
    if (a == nullptr || b == nullptr) return false;
    *a = *b = own_clip_drawn(s);
    g_cd.wrote = s;
    return true;
}

// 1.0.1 (session 93): he leaves the fight for a long web: his clips' speed is combat_leave_step's alone (below) for these many steps
int g_leave_fast = 0;
void leave_speed_back(std::uint32_t player);

// The game's own speed back, if the speed is still the one written here (a speed the game set since stays)
void combat_give_back() {
    if (g_cd.ours && g_cd.player != 0 && g_cd.player == rd(0x134f4b0 + kBias)) {
        std::uint32_t comp = 0, line = 0;
        if (combat_anim(g_cd.player, comp, line) && clip_speed(comp) == g_cd.wrote) {
            combat_set_speed(g_cd.player, g_cd.own);
        }
    }
    g_cd.ours = false;
}

// Once a game step, at SelectTarget's entry (r0 the player, r1 the step, ms): the speed of his attack's clip for the
// next step's advance.
void combat_step(std::uint32_t player, std::uint32_t dt_ms) {
    if (!is_player(player, 0x7c, 0x2d7934)) return;
    g_cd.step++;
    if (player != g_cd.player) {
        g_cd.player = player;
        g_cd.ours = false;
        g_cd.skill = -1;
    }
    const float dt = dt_ms >= 1 && dt_ms <= 250 ? static_cast<float>(dt_ms) : 0.0f;
    g_cd.since += dt;
    const int mode = g_cd.mode.load(std::memory_order_relaxed);
    // his attack's skill (player+0x4f4: the base enter 0x2af728 writes it, the base exit 0x2c0714 writes -1)
    const int skill = static_cast<int>(rd(player + 0x4f4));
    const combat_speed::Clip* clip = skill == g_cd.skill ? combat_speed::clip_of(skill) : nullptr;
    std::uint32_t comp = 0, line = 0;
    // 0.6.9 (inputs C/H, combat_speed.h Waiting): whether the game can take a waiting punch now: no combat state of his runs
    // (skill -1: the game asks IsCombatMeleeTriggered), or a known clip's blow landed and its combo window is open (it asks
    // IsCombatMeleeComboTriggered). Anything else (his clip before the window or after a miss, another clip, a hit taken, a
    // dodge) holds the punch's 0.6 s until it ends.
    {
        bool busy = skill > 0, to_come = false;
        if (busy && combat_speed::clip_of(skill) != nullptr && combat_anim(player, comp, line)) {
            const combat_speed::Clip& c = *combat_speed::clip_of(skill);
            const float* tl = guest_ptr<const float>(line);
            if (tl != nullptr && combat_speed::clip_matches(c, tl[5] - tl[4])) {
                const float pos = tl[1] - tl[4];
                busy = !(rd8(player + 0x574) != 0 && pos >= c.sw && (c.sw_end < 0 || pos < c.sw_end));
                to_come = rd8(player + 0x574) != 0 && (c.sw_end < 0 || pos < c.sw_end);  // (landed, the window open or to open)
            }
        }
        std::lock_guard<std::mutex> lock(g_cd.m);
        const double at = combat_clock();
        g_cd.waiting.set_busy(at, busy);
        g_wd.combo.step(skill, to_come, at);  // 1.0.1 (item 99)
        // 0.6.9 (inputs O): a web tap waits out any attack, hit or dodge of his (its window's web combo may take it meanwhile)
        if (g_wd.on.load(std::memory_order_relaxed)) g_wd.taps.set_busy(at, skill > 0);
    }
    if (g_leave_fast > 0) return combat_give_back();  // 1.0.1 (session 93)
    // 0.6.9 (inputs O): the web balls' clip: with "instant", the first ball at once, the clip's length the game's
    if (mode >= 2 && skill == web_taps::kBallSkill && g_cd.skill == skill && dt > 0.0f && combat_anim(player, comp, line)) {
        const float* tl = guest_ptr<const float>(line);
        if (tl != nullptr && std::fabs(tl[5] - tl[4] - web_taps::kBallLength) <= combat_speed::kLengthSlack) {
            const float cur = clip_speed(comp);
            if (!g_cd.ours || cur != g_cd.wrote) g_cd.own = cur;
            const float s = web_taps::ball_speed(mode, tl[1] - tl[4], dt, g_cd.since, g_cd.own);
            if ((s != cur || g_cd.ours) && combat_set_speed(player, s)) g_cd.ours = true;
            return;
        }
    }
    if (mode <= 0 || clip == nullptr || dt <= 0.0f || !combat_anim(player, comp, line)) {
        combat_give_back();
        return;
    }
    const float* t = guest_ptr<const float>(line);
    if (t == nullptr) return;
    const float cur = clip_speed(comp);
    if (!g_cd.ours || cur != g_cd.wrote) g_cd.own = cur;  // the game's speed (its enter's, or one it set since)
    if (!combat_speed::clip_matches(*clip, t[5] - t[4])) {
        g_cd.st.unknown++;
        combat_give_back();
        return;
    }
    combat_speed::Now n;
    n.pos = t[1] - t[4];
    n.dt = dt;
    n.landed = rd8(player + 0x574) != 0;  // his blow landed (0x2be7fc sets it, the exit clears it)
    n.since = g_cd.since;
    n.own = g_cd.own;
    {
        std::lock_guard<std::mutex> lock(g_cd.m);
        g_cd.waiting.drop_old(combat_clock());
        n.waiting = g_cd.waiting.n > 0;
        n.web = g_wd.on.load(std::memory_order_relaxed) && g_wd.taps.waiting();  // 0.6.9 (inputs O)
    }
    // Before the lunge is over: how far his target still is. The lunge (0x276870) runs at the target K (player+0x164)
    // gives (its id at K+0x80; the attack's enter locks it, player+0x51c), and stops 100 units from it.
    if (n.pos < clip->attack && n.pos < clip->moveend) {
        const std::uint32_t k = rd(player + 0x164);
        const std::uint32_t id = k != 0 ? rd(k + 0x80) : 0xffffffffu;
        if (id != 0xffffffffu) {
            float pts[kMaxEnemies][3];
            std::uint32_t who[kMaxEnemies];
            const int count = read_enemies(player, pts, who);
            int e = -1;
            for (int i = 0; i < count; i++)
                if (rd(who[i] + 0x18) == id) e = i;
            if (e < 0 || rd8(who[e] + 0x31c) != 0) {  // not among his live enemies, or in the air: the game's own
                g_cd.st.unknown++;
                combat_give_back();
                return;
            }
            const float dx = guest::read_f32(who[e] + 0x20) - guest::read_f32(player + 0x20);
            const float dy = guest::read_f32(who[e] + 0x24) - guest::read_f32(player + 0x24);
            n.left = std::max(0.0f, std::sqrt(dx * dx + dy * dy) - 100.0f);
        }
    }
    if (n.landed && !g_cd.landed_seen) {
        g_cd.landed_seen = true;
        g_cd.st.landed++;
        g_cd.st.to_hit_ms += g_cd.since;
    }
    const float s = combat_speed::plan(mode, *clip, n);
    if (s == cur && !g_cd.ours) return;  // nothing to change
    if (!combat_set_speed(player, s)) return;
    g_cd.ours = true;
    g_cd.st.steps++;
    g_cd.st.speed_most = std::max(g_cd.st.speed_most, s / std::max(g_cd.own, 0.05f));
}

// 0x282fb4 IsBtnPressed (push {r3, lr}; ldr r3, [pc, #0x30]: it reads a global for r0 and asks it for button r1). The
// attack button (12) as the player's condition evaluator 0x3062a8 (r10 the player) asks it: IsCombatMeleeTriggered
// (bl at 0x3070f8, returns to 0x3070fc), IsCombatMeleeComboTriggered (0x307150, returns to 0x307154; it counts only if his
// blow landed, [player+0x574]). A waiting punch answers yes; it is taken when an attack begins, not here (a condition may ask
// more than once). 0.6.10 (regress64; combat_speed.h button_answer): with none waiting, no, whatever state he is in: the game's
// own reading is a tap it remembers after it is up, and a throw's own X was a second attack.
// 0.6.9 (inputs C/H): a combo's condition carries its skill (the graph: "IsCombatMeleeComboTriggered 1 4 63"): the game checks
// the window, the blow landed and the skill bought first, and asks the button at 0x30809c (returns to 0x3080a0); 0x307154
// is the combo asked without one (the air attacks). Until 0.6.9 a kept punch was answered at the second alone.
#include "vr/no_webs_game.inl"  // 1.0.1 (item 103)

// 1.0.1 (item 103): of one without webs it is never down (no_webs.h), and no web combo of his has a window.
// 0.6.9 (inputs O, web_taps.h): the web button (13): IsCombatRangeTriggered (0x3071b0, returns to 0x3071b4) while he stands,
// walks or stops; IsCombatRangeComboTriggered in a landed blow's window (0x308070 -> 0x308074 with the skill, 0x3070d8 ->
// 0x3070dc without). In a fight a waiting tap answers yes; the B a trigger itself holds is no press there (the taps are).
bool web_button(std::uint32_t* r) {
    const std::uint32_t lr = (r[14] & ~1u) - kBias;
    if (no_webs_on() && (lr == 0x3071b4 || lr == 0x308074 || lr == 0x3070dc)) {  // 1.0.1 (item 103)
        r[0] = 0;
        return true;
    }
    if (lr == 0x308074) {  // 1.0.1 (item 99) the blow landed, its window open, that combo bought: only then the game asks here
        std::lock_guard<std::mutex> lock(g_cd.m);
        g_wd.combo.asked(g_cd.skill, combat_clock());
    }
    if (!g_wd.on.load(std::memory_order_relaxed)) return false;
    if (lr != 0x3071b4 && lr != 0x308074 && lr != 0x3070dc) return false;
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_wd.taps.tick(combat_clock());
    if (g_wd.taps.waiting()) {
        r[0] = 1;
        g_wd.answered++;
        return true;
    }
    if (!g_wd.gesture_b.load(std::memory_order_relaxed)) return false;  // the B button itself: the game's own
    r[0] = 0;
    return true;
}

// 0.6.10: how long the game remembers a tap of its attack button (0x3452c8: the button's +0x4c the longest press that is a
// tap, +0x50 the ms after it was let go): the HUD's button 12, [[[hud + 0x24] + 0xc] + 4 * 12] (0x1e43f8), the hud the global
// 0x282fbc loads (0x282fc4 + the word at 0x282ff0)
bool attack_button_memory(float& most_ms, float& window_ms) {
    const std::uint32_t hud = rd(0x134fa70 + kBias);
    const std::uint32_t screen = hud != 0 && (hud & 3u) == 0 ? rd(hud + 0x24) : 0;
    const std::uint32_t list = screen != 0 && (screen & 3u) == 0 ? rd(screen + 0xc) : 0;
    const std::uint32_t button = list != 0 && (list & 3u) == 0 ? rd(list + 4 * 12) : 0;
    if (button == 0 || (button & 3u) != 0) return false;
    most_ms = static_cast<float>(static_cast<std::int32_t>(rd(button + 0x4c)));
    window_ms = static_cast<float>(static_cast<std::int32_t>(rd(button + 0x50)));
    if (!(most_ms >= 0 && most_ms <= 10000 && window_ms >= 0 && window_ms <= 10000)) return false;
    TVR_LOG_LIMITED(1, kInfo, "vr: the game remembers a tap of its attack button (up to %.0f ms long) for %.0f ms after it is let go: "
                    "refused since 0.6.10 (one throw, one attack)", static_cast<double>(most_ms), static_cast<double>(window_ms));
    return true;
}

bool combat_button_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || (r[1] != 12 && r[1] != 13) || r[0] == 0 || r[0] != rd(0x134f4b0 + kBias)) return false;
    if (r[1] == 13) return web_button(r);
    if (g_cd.mode.load(std::memory_order_relaxed) <= 0) return false;
    const std::uint32_t lr = (r[14] & ~1u) - kBias;
    if (lr != 0x3070fc && lr != 0x307154 && lr != 0x3080a0) return false;
    const double now = combat_clock();
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_cd.waiting.drop_old(now);
    const int a = combat_speed::button_answer(g_cd.waiting.n > 0, g_cd.tutorial.load(std::memory_order_relaxed));
    if (a == combat_speed::kAnswerYes) {
        r[0] = 1;
        g_cd.st.answered++;
        g_cd.answered_step = g_cd.step;
        return true;
    }
    if (a != combat_speed::kAnswerNo) return false;
    r[0] = 0;
    if (!g_cd.echo_seen && !g_cd.x_down && g_cd.x_up > 0) {  // (a tap the game still remembers, refused: for the log)
        float most = 0, window = 0;
        if (attack_button_memory(most, window) &&
            combat_speed::tap_remembered(static_cast<float>((g_cd.x_up - g_cd.x_at) * 1000.0),
                                         static_cast<float>((now - g_cd.x_up) * 1000.0), most, window)) {
            g_cd.echo_seen = true;
            g_cd.st.echoes++;
        }
    }
    return true;
}

// 0x2af728, the base of the combat states' enters (r0 the state, its skill at +0x14; r2 the player: it writes
// player+0x4f4, +0x56c, +0x51c and sets the clip's speed, 1.0 or 1.2). A waiting punch is taken by the attack it began
// (combat_speed.h takes_throw); each attack of the button's is noted with its throw, or with none (0.6.10).
bool combat_enter_hook(Cpu& cpu) {
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[2] == 0 || r[2] != g_cd.player) return false;
    const int skill = static_cast<int>(rd(r[0] + 0x14));
    if (skill <= 0) return false;
    no_webs_began(skill);  // 1.0.1 (item 103)
    g_cd.skill = skill;
    g_cd.since = 0;
    g_cd.landed_seen = false;
    {  // 0.6.9 (inputs O): a web shot or a web combo takes the oldest waiting tap
        std::lock_guard<std::mutex> lock(g_cd.m);
        if (g_wd.on.load(std::memory_order_relaxed)) g_wd.taps.begin(skill, combat_clock());
        else g_wd.taps.end();
        g_wd.quiet.store(g_wd.taps.quiet != 0, std::memory_order_relaxed);
        // 1.0.1 (session 87, combat_blow.h): the other states' beginnings too (a counter, a web, the finisher), for whose blow lands
        if (g_cd.mode.load(std::memory_order_relaxed) <= 0 || !combat_speed::by_attack_button(skill)) {
            combat_speed::Began o;
            o.skill = skill;
            o.at = combat_clock();
            o.other = true;
            g_cd.begins.note(o);
        }
    }
    if (skill == web_taps::kBallSkill || web_taps::web_combo(skill)) return false;  // (B's: a waiting punch is not taken)
    if (g_cd.mode.load(std::memory_order_relaxed) <= 0 || !combat_speed::by_attack_button(skill)) return false;
    const double now = combat_clock();
    std::lock_guard<std::mutex> lock(g_cd.m);
    combat_speed::Began b;  // 0.6.9 (inputs S), 0.6.10: the frame logs each attack's throw
    b.skill = skill;
    b.at = now;
    if (combat_speed::takes_throw(skill, g_cd.step - g_cd.answered_step)) {
        b.waited = g_cd.waiting.take(now);
        if (b.waited >= 0) {
            b.from = g_cd.waiting.last_from;
            b.ready = g_cd.waiting.last_ready;
            g_cd.st.wait_ms += b.waited * 1000.0;
        }
    }
    g_cd.begins.note(b);
    return false;
}

// 0x2c0714, the base of the combat states' exits (push {r4-r10, lr}; mov r7, r0; r2 the player: it reads his skill
// table, +0x4f8, and his mover, +0x16c, from it; the punch states' exit 0x2c09b0 passes its own r2, kept in r4): the
// game's own speed back before the next state's clip starts.
bool combat_exit_hook(Cpu& cpu) {
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[2] == 0 || r[2] != g_cd.player) return false;
    combat_give_back();
    leave_speed_back(r[2]);  // 1.0.1 (session 93)
    g_cd.skill = -1;
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_wd.taps.end();
    g_wd.quiet.store(false, std::memory_order_relaxed);
    return false;
}

// 1.0.1 (item 77): the game sounds a web of his fight now: true = not again, the pull it comes from was heard (Taps::hush)
bool web_shot_heard() {
    if (!g_wd.quiet.load(std::memory_order_relaxed)) return false;
    std::lock_guard<std::mutex> lock(g_cd.m);
    const bool out = g_wd.taps.hush(combat_clock());
    g_wd.quiet.store(g_wd.taps.quiet != 0, std::memory_order_relaxed);
    if (out) {
        TVR_LOG_LIMITED(1, kInfo, "vr: 1.0.1 a web shot's own sound left out: the pull it came from was heard as he pulled (one pull, "
                        "one sound)");
    }
    return out;
}

// 0.6.9 (inputs O): a web ball of the web shot's clip leaves now (the event, r1 its name, before the game acts on it): from
// the hand whose trigger asked for it (web_taps.h Taps::ball). The game throws it from the bone the event's name says
// (0x2f1f38: "combatshootl" Bip001_L_Hand, "combatshootr" Bip001_R_Hand, the rest the same), so the other hand's is the
// other name. Returns the game's side it leaves from (0 his left).
int web_ball_out(std::uint32_t player, std::uint32_t* r, bool left) {
    if (!g_wd.on.load(std::memory_order_relaxed) ||
        static_cast<int>(rd(player + 0x4f4)) != web_taps::kBallSkill) {
        return left ? 0 : 1;
    }
    int h = -1;
    {
        std::lock_guard<std::mutex> lock(g_cd.m);
        h = g_wd.taps.ball(combat_clock());
        g_wd.quiet.store(g_wd.taps.quiet != 0, std::memory_order_relaxed);
    }
    const bool mirrored = g_wd.mirrored.load(std::memory_order_relaxed);
    if (h >= 0) {
        const bool want = (h == 0) != mirrored;
        if (want != left) {
            const std::uint32_t name = (want ? kBallLeft : kBallRight) + kBias;
            const char* p = guest_ptr<const char>(name);
            if (p != nullptr && std::memcmp(p, want ? "combatshootl" : "combatshootr", 13) == 0) {
                r[1] = name;
                left = want;
                g_wd.swapped++;
            }
        }
    }
    g_wd.balls[(left ? 0 : 1) ^ (mirrored ? 1 : 0)].fetch_add(1, std::memory_order_relaxed);
    return left ? 0 : 1;
}

bool select_target_hook(Cpu& cpu) {
    g_stats.select_calls++;
    if (const std::uint32_t* r = guest_regs(cpu)) combat_step(r[0], r[1]);  // 0.6.5 first: nothing below may skip it
    // 0.6.9 (inputs O, web_taps.h): in a fight the web lines go tap by tap: the target is that of the ball that leaves next,
    // whichever hand's; while one of his punches is on its way to land, no web line moves it
    int web_hand = -1;
    bool ball_first = false, no_web = false;
    int waiting_hand = -1;  // session 87: the hand whose throw waits for the game to take it
    {
        std::lock_guard<std::mutex> lock(g_cd.m);
        if (g_cd.waiting.n > 0) waiting_hand = g_cd.waiting.from;
    }
    if (g_wd.on.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lock(g_cd.m);
        web_hand = g_wd.taps.aim_hand();
        ball_first = g_wd.taps.shot && web_hand >= 0;
        no_web = combat_speed::clip_of(g_cd.skill) != nullptr && !g_cd.landed_seen;
    }
    if (no_web) web_hand = -1;
    const bool any = g_aim[0].kind != kAimNone || g_aim[1].kind != kAimNone || web_hand >= 0;
    if (!any || g_host.cpu_call == nullptr) return false;
    // 0.6.0: the last run of this version crashed in the setter's call: the game picks its own target this run
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseAimCall);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "vr: aiming by hand is off this run: the last run crashed in the game's target setter");
        return false;
    }
    const std::uint32_t player = guest_regs(cpu)[0];
    if (!is_player(player, 0x7c, 0x2d7934)) return false;
    const std::uint32_t k = rd(player + 0x164);
    if (k == 0) return false;
    const OwnedView ov = engine_camera_owned();
    if (!ov.valid || ov.frame < g_aim_frame - 2) {
        g_stats.no_owned_eye++;
        if (web_hand >= 0) {  // 0.6.9: the game's own pick is that hand's target then too
            std::lock_guard<std::mutex> lock(g_cd.m);
            g_wd.taps.aimed(web_hand);
        }
        return false;
    }
    float pts[kMaxEnemies][3];
    std::uint32_t who[kMaxEnemies];
    const int n = read_enemies(player, pts, who);
    if (n < 0) {
        g_stats.bad_set++;
        return false;
    }
    g_stats.last_count = n;
    // a fist on its way out first (the blow is coming now), then a web hand
    int best = -1, best_hand = -1, best_kind = 0;
    const bool has[2] = {g_aim[0].kind != kAimNone, g_aim[1].kind != kAimNone};
    const double drawn[2] = {g_aim[0].at, g_aim[1].at};
    const int first = blows::first_line(has, drawn, waiting_hand);
    for (int kind : {static_cast<int>(ball_first ? kAimWeb : kAimPunch), static_cast<int>(ball_first ? kAimPunch : kAimWeb)}) {
        for (int turn = 0; turn < 2 && best < 0; turn++) {
            const int h = turn == 0 ? first : 1 - first;
            const CombatAim& a = g_aim[h];
            if (a.kind != kind) continue;
            for (int i = 0; i < n && kind == kAimPunch && a.enemy >= 0; i++) {  // (the one his fist met)
                if (static_cast<int>(rd(who[i] + 0x18)) != a.enemy) continue;
                best = i;
                best_hand = h;
                best_kind = kind;
                g_stats.met++;
                break;
            }
            if (best >= 0) break;
            if (kind == kAimWeb && (no_web || (web_hand >= 0 && h != web_hand))) continue;  // 0.6.9
            const AimRule& rule = kind == kAimPunch ? kPunchRule : kWebRule;
            const float o[3] = {ov.eye[0] + a.from_eye[0], ov.eye[1] + a.from_eye[1], ov.eye[2] + a.from_eye[2]};
            const int i = pick_along_line(o, a.dir, pts, n, rule.cone, rule.max_dist, rule.radius);
            if (i >= 0) {
                best = i;
                best_hand = h;
                best_kind = kind;
            }
        }
        // 0.6.9 (inputs O): a tap whose hand points at no enemy: the nearest ahead of that hand, or of the eyes
        if (best < 0 && kind == kAimWeb && web_hand >= 0) {
            const float* way = g_aim[web_hand].kind == kAimWeb ? g_aim[web_hand].dir : ov.forward;
            best = web_taps::nearest_ahead(ov.eye, way, pts, n, kWebAhead, kWebRule.max_dist);
            if (best < 0) best = web_taps::nearest_ahead(ov.eye, ov.forward, pts, n, kWebAhead, kWebRule.max_dist);
            if (best >= 0) {
                best_hand = web_hand;
                best_kind = kAimWeb;
                g_stats.ahead++;
            }
        }
        if (best >= 0) break;
    }
    if (web_hand >= 0) {  // (the target is settled for that hand's ball: its own, or the game's pick below)
        std::lock_guard<std::mutex> lock(g_cd.m);
        g_wd.taps.aimed(web_hand);
    }
    if (best < 0) {
        g_stats.none_on_line++;
        return false;
    }
    const std::uint32_t id = rd(who[best] + 0x18);
    if (rd(k + 0x80) != id) {
        // the game's own setter, on a nested guest CPU (Cpu::call is static: target, arguments, count; report_combat.md
        // session 16, finding 2; core/host.h types it so since 0.6.0)
        using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
        const auto call = reinterpret_cast<CallFn>(g_host.cpu_call);
        const std::uint32_t args[2] = {k, id};
        {
            crash::Phase phase(crash::kPhaseAimCall);
            call(kSetter + kBias, args, 2);
        }
        g_stats.set_calls++;
        if (rd(k + 0x80) != id) return false;  // it did not take: the game picks as it would
    }
    if (auto* lock = guest_ptr<std::uint8_t>(player + 0x51c)) *lock = 1;
    g_stats.aimed++;
    g_aimed_id.store(static_cast<int>(id), std::memory_order_relaxed);
    g_aimed_kind.store(best_kind, std::memory_order_relaxed);
    g_aimed_hand.store(best_hand, std::memory_order_relaxed);
    return true;  // SelectTarget skipped: the port's pick stands
}

// 1.0.1 (session 93, web_hold.h): the way out of a fight. The game's graph has no jump and no swing inside its fight (MCNormalCombat
// goes on only by "not IsMCInCombat", player+0x30c bit 0), and one function clears that bit: 0x32bbdc (r0 the player), its own "the
// fight is over": the player's update calls it when byte +0x604 is 0 and his enemy set is empty (or he may not fight), and going to
// a dock does. It puts his HUD, his music and his abilities back and leaves the enemies alone: they go on as when he swings past.
constexpr std::uint32_t kLeaveFight = 0x32bbdc, kHasAbility = 0x280250;
constexpr int kLeaveTries = 3, kLeaveGap = 4;  // calls for one leaving, the game's steps between them
constexpr int kLeaveSteps = 45;                // steps after the call in which the short clip goes fast
struct LeaveDrive {
    std::atomic<bool> want{false}, on{false}, may{false}, failed{false};
    std::atomic<int> why{0};
    std::atomic<long> asked{0}, left{0}, back{0};
    int tries = 0, wait = 0;  // the game's step alone (and g_leave_fast)
    bool ours = false, told = false;
    float own = 1;
};
LeaveDrive g_leave;
enum LeaveNo : int { kLeaveMay = 0, kLeaveNoFight, kLeaveElectro, kLeaveScript, kLeaveTied, kLeaveNoSwing, kLeaveNoCalls, kLeaveFailed };

bool leave_calls() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseLeaveCall);
    if (s_blocked) TVR_LOG_LIMITED(1, kWarn, "vr: 1.0.1 no long web out of a fight this run: the last run crashed as he left one");
    return g_host.cpu_call != nullptr && !s_blocked;
}
std::uint32_t leave_call(std::uint32_t fn, const std::uint32_t* args, unsigned long n) {
    using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
    crash::Phase phase(crash::kPhaseLeaveCall);
    return reinterpret_cast<CallFn>(g_host.cpu_call)(fn + kBias, args, n);
}
int leave_no(std::uint32_t player) {
    const std::uint32_t state = rd(player + 0x30c);
    if ((state & 1u) == 0) return kLeaveNoFight;
    if (rd(player + 0x4ac) != 0) return kLeaveElectro;  // (his own fight's graph: the way out writes that word to 0, his fight would break)
    if (rd8(player + 0x604) != 0) return kLeaveScript;  // (the game keeps him in it)
    if ((state & 0x600u) != 0) return kLeaveTied;       // (bound by a boss)
    if (!leave_calls()) return kLeaveNoCalls;
    const std::uint32_t args[2] = {player, 0x10};  // (his swing: a mission may take it, as Venom's does)
    if ((leave_call(kHasAbility, args, 2) & 0xff) == 0) return kLeaveNoSwing;
    return kLeaveMay;
}
void leave_speed_back(std::uint32_t player) {
    std::uint32_t comp = 0, line = 0;
    if (g_leave.ours && combat_anim(player, comp, line) && clip_speed(comp) == g_cd.wrote) combat_set_speed(player, g_leave.own);
    g_leave.ours = false;
}
// Once a game step (step_hook)
void combat_leave_step() {
    LeaveDrive& d = g_leave;
    const std::uint32_t player = d.on.load(std::memory_order_relaxed) || g_leave_fast > 0 ? rd(0x134f4b0 + kBias) : 0;
    if (player == 0 || !is_player(player, 0x7c, 0x2d7934)) {
        d.may = false, d.failed = false;
        d.tries = d.wait = g_leave_fast = 0;
        d.ours = d.told = false;
        return;
    }
    const bool fight = (rd(player + 0x30c) & 1u) != 0;
    const bool want = d.want.load(std::memory_order_relaxed);
    if (!want) d.tries = d.wait = 0, d.told = false;
    if (!fight && !want) d.failed = false;
    int no = d.failed.load(std::memory_order_relaxed) ? static_cast<int>(kLeaveFailed) : leave_no(player);
    if (d.wait > 0) d.wait--;
    if (want && no == kLeaveMay && d.wait == 0) {
        if (d.tries >= kLeaveTries) {
            d.failed = true;
            no = kLeaveFailed;
            leave_speed_back(player);
            g_leave_fast = 0;
            TVR_LOG_LIMITED(20, kWarn, "vr: 1.0.1 the game keeps him in its fight (%d tries): the long web is let go, the fight goes on", d.tries);
        } else {
            const int skill = static_cast<int>(rd(player + 0x4f4));
            const std::uint32_t near = rd(player + 0x564);
            leave_call(kLeaveFight, &player, 1);
            d.tries++;
            d.wait = kLeaveGap;
            d.asked++;
            const bool out = (rd(player + 0x30c) & 1u) == 0;
            if (out) combat_give_back(), g_leave_fast = kLeaveSteps, d.left++;
            if (d.tries > 1) d.back++;
            TVR_LOG_LIMITED(80, kInfo, "vr: 1.0.1 he leaves the fight by the game's own way out (try %d): %s (his state type %d, attack %d, %u "
                            "enemies near)", d.tries, out ? "out" : "still in it", player_move_type(), skill, near);
        }
    }
    d.why = no;
    d.may = no == kLeaveMay || no == kLeaveNoFight;  // (out already, the fight only told a moment longer: his web stays)
    // the clip back to his plain idle (and what was left of a blow's) goes fast, so that the jump comes at once: only in the
    // plain states and the fight's, never past its end
    if (g_leave_fast > 0) {
        g_leave_fast--;
        const int type = player_move_type();
        std::uint32_t comp = 0, line = 0;
        const bool plain = type == 1 || web_taps::combat_type(type);
        const float* t = plain && combat_anim(player, comp, line) ? guest_ptr<const float>(line) : nullptr;
        const float left = t != nullptr ? t[5] - t[1] : 0.0f;
        if (t != nullptr && std::isfinite(left) && left > 20.0f && left < 3000.0f && g_leave_fast > 0) {
            if (!d.ours) d.own = clip_speed(comp);
            if (d.own > 0.05f && d.own < 5.0f && combat_set_speed(player, std::clamp(left / 33.0f, d.own, 6.0f))) d.ours = true;
        } else {
            leave_speed_back(player);
            if (!plain) g_leave_fast = 0;  // (he is up)
        }
    }
}

// The world's rays along his hands' lines in a fight (web_hold.h), one a hand a step at most
struct WebProbe {
    std::mutex m;
    struct Hand {
        bool on = false, there = false;
        float from[3] = {}, way[3] = {}, up[3] = {}, feet = 0, scale = 1, heard[3] = {};
        long id = 0;
    } hand[2];
};
WebProbe g_probe;
void web_probe_step() {
    for (int h = 0; h < 2; h++) {
        WebProbe::Hand q;
        {
            std::lock_guard<std::mutex> lock(g_probe.m);
            if (!g_probe.hand[h].on) continue;
            g_probe.hand[h].on = false;
            q = g_probe.hand[h];
        }
        float a[3], b[3], hit[3];
        for (int i = 0; i < 3; i++) a[i] = q.from[i] + q.way[i] * 0.25f * q.scale, b[i] = q.from[i] + q.way[i] * 100.0f * q.scale;
        bool there = false;
        if (swing_drive_world_ray(a, b, hit) == 1) {
            float far = 0, high = 0;
            for (int i = 0; i < 3; i++) far += (hit[i] - q.from[i]) * (hit[i] - q.from[i]), high += hit[i] * q.up[i];
            there = web_hold::holds(std::sqrt(far) / q.scale, (high - q.feet) / q.scale);
        }
        std::lock_guard<std::mutex> lock(g_probe.m);
        g_probe.hand[h].there = there;
        std::copy(q.way, q.way + 3, g_probe.hand[h].heard);
        g_probe.hand[h].id++;
    }
}

// The hooks, by guest address (the game's ARM32 binary libtasm2arm32.so as RedMemories ship it; addresses as the ELF
// has them, Ghidra's FUN_ names are 0x10000 more). Each is checked against the instruction words expected there before
// it goes in (a different binary: the hook stays out and the log says so). Each is an AOT function entry
// (tools/hook_check.py checks it against libtasm2aot.so's table: anything else turns the AOT engine off).
// 0x331168, once a game step: the swing's speed off the web, his hands on a wall and his wall run (climb.h), then the port's
// slow motion and sounds, and the hit-stop
bool people_remove_hook(Cpu& cpu) { return people_hold::remove_hook(cpu); }  // 1.0.1 (item 73)
bool people_fright_hook(Cpu& cpu) { return people_hold::fright_hook(cpu); }  // 1.0.1 (item 82)
bool trophy_count_hook(Cpu& cpu) { return trophies::count_hook(cpu); }  // 1.0.1 (item 102)
bool trophy_card_hook(Cpu& cpu) { return trophies::card_hook(cpu); }
bool house_list_hook(Cpu& cpu) { return houses::list_hook(cpu); }  // 1.0.1 (item 107)
bool step_hook(Cpu& cpu) {
    suits_step();  // 1.0.1 (item 69): a suit chosen in the VR menu, before anything else of his in this step
    swing_drive_step();
    climb_drive_step();
    engine_camera_room_step();  // 1.0.1 (item 76)
    combat_leave_step();        // 1.0.1 (session 93)
    no_webs_step(rd(0x134f4b0 + kBias));  // 1.0.1 (item 103)
    web_probe_step();
    enemy_hurt::step();         // 1.0.1 (item 85)
    people_hold::step();        // 1.0.1 (items 65, 73)
    spawn::step();              // 1.0.1 (item 62c)
    cheats::step();             // 1.0.1 (item 62d)
    trophies::step();           // 1.0.1 (item 102): after all that counts in this step
    const bool r = spidey_slowmo_hook(cpu);
    hit_stop_step();  // 0.6.5: after it (a Spider-Sense begun in this step keeps its slow motion)
    return r;
}

// 0.6.5 (option haptic_events; event_feel.h): the game's sounds. 0x4ddf00 plays a sound event (r0 the handle it makes, r1
// the sound manager, r2 the event's name, a C string; r3 where, float[3]; on the stack another name or 0 and two bytes),
// called from 329 places (the game's logic, its scripts, its menus and the port's own spidey_sense.cpp sounds, whose names
// are none of these): any thread may run it, so atomics only. Off (the frame sets it before each step), it returns at its
// first line; on, it reads the name (no further than its end: the game reads it whole itself right after, a std::string
// made of it at 0x4ddf2c -> 0x4dd2e8 -> 0x149cb4), counts the few event_feel.h feels, and for a blast its place (r3:
// the exploding object's +0x20 at each of the five places that play one) and his. It never writes and never calls:
// the game's own code goes on at once.
std::atomic<bool> g_event_on{false};
std::atomic<int> g_event_seen[kEventFeelNames];
std::atomic<long> g_event_runs{0};
std::atomic<float> g_blast_way[3];
std::atomic<float> g_blast_dist{-1};
std::atomic<int> g_blast_placed{0};

// 1.0.1 (item 23, phone_map.h crime_sound): the game's "a crime started near him" sound counted for the phone's crime
// alerts while that is on (its own flag: the game events' option, haptics and the view do not rule it). g_event_on is now
// "the hook reads": either on (both off, it still returns at its first line); g_feel_on the game events' own.
std::atomic<bool> g_feel_on{false};
std::atomic<bool> g_crime_on{false};
std::atomic<bool> g_names_on{false};  // 1.0.1 (item 88)
playlog::Heard g_names;
}  // namespace
playlog::Heard& game_names_heard(bool on) {
    g_names_on.store(on, std::memory_order_relaxed);
    return g_names;
}
namespace {
std::atomic<int> g_crime_seen{0};

bool sound_event_hook(Cpu& cpu) {
    {   // 1.0.3 (web_sound.h fly_copy): one web, one sound: the game's copy of a web the port has sounded is read as no name
        std::uint32_t* w = guest_regs(cpu);
        const char* n = w != nullptr && w[2] >= 0x10000u ? guest_ptr<const char>(w[2]) : nullptr;
        if (n != nullptr && n[0] == 'e' && web_door_hook(w, n)) {
            w[2] += static_cast<std::uint32_t>(std::strlen(n));
            g_web_sounds_left_out.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
    }
    // 1.0.1 (item 77, web_sound.h): the game's own "web tension" on a web of the port's that sounded: its name is read as empty
    // (0x4ddf3c..0x4ddf50: an empty name makes an empty handle, as the game's own callers without a sound get)
    if (g_web_sound_copies.load(std::memory_order_relaxed)) {
        std::uint32_t* w = guest_regs(cpu);
        const char* n = w != nullptr && w[2] >= 0x10000u ? guest_ptr<const char>(w[2]) : nullptr;
        if (web_sound::drop_tension(n, true, port_sound_playing())) {
            w[2] += static_cast<std::uint32_t>(sizeof("ev_mc_web_tension") - 1);
            g_web_sounds_left_out.fetch_add(1, std::memory_order_relaxed);
            TVR_LOG_LIMITED(1, kInfo, "vr: 1.0.1 the game's own web tension sound left out: the port played it as his web took hold");
            return false;
        }
    }
    // 1.0.1 (session 93): ... and the web combos' own, which the game's code asks for
    if (g_wd.quiet.load(std::memory_order_relaxed)) {
        std::uint32_t* w = guest_regs(cpu);
        const char* n = w != nullptr && w[2] >= 0x10000u ? guest_ptr<const char>(w[2]) : nullptr;
        if (web_sound::shot_sound(n, port_sound_playing()) && web_shot_heard()) {
            w[2] += static_cast<std::uint32_t>(sizeof("ev_mc_web_shot") - 1);
            return false;
        }
    }
    if (no_webs_on()) {  // 1.0.1 (item 103): he has no webs: what one sounds like is not heard of him
        std::uint32_t* w = guest_regs(cpu);
        const char* n = w != nullptr && w[2] >= 0x10000u ? guest_ptr<const char>(w[2]) : nullptr;
        if (no_webs_sound(n)) {
            w[2] += static_cast<std::uint32_t>(std::strlen(n));
            return false;
        }
    }
    // 1.0.1 (item 88): the game's sounds by name, for the log
    if (g_names_on.load(std::memory_order_relaxed)) {
        const std::uint32_t* w = guest_regs(cpu);
        g_names.add(w != nullptr && w[2] >= 0x10000u ? guest_ptr<const char>(w[2]) : nullptr, now_seconds(), port_sound_playing());
    }
    if (!g_event_on.load(std::memory_order_relaxed)) return false;
    const bool feel = g_feel_on.load(std::memory_order_relaxed), crime = g_crime_on.load(std::memory_order_relaxed);
    if (feel) g_event_runs.fetch_add(1, std::memory_order_relaxed);
    const std::uint32_t* r = guest_regs(cpu);
    const char* name = r != nullptr && r[2] >= 0x10000u ? guest_ptr<const char>(r[2]) : nullptr;
    if (crime && crime_sound(name)) {
        g_crime_seen.fetch_add(1, std::memory_order_release);
        return false;
    }
    if (!feel) return false;
    const int i = event_feel_match(name);
    if (i < 0) return false;
    if (kEventFeel[i].kind == kEvBlast) {
        float him[3], w[3], dist = -1;
        const float* at = is_object(r[3]) ? guest_ptr<const float>(r[3]) : nullptr;
        if (place_of(rd(kPlayerPtr + kBias), him) && blast_way(at, him, w, dist)) {
            for (int k = 0; k < 3; k++) g_blast_way[k].store(w[k], std::memory_order_relaxed);
            g_blast_dist.store(dist, std::memory_order_relaxed);
            g_blast_placed.fetch_add(1, std::memory_order_release);
        }
    }
    g_event_seen[i].fetch_add(1, std::memory_order_release);
    return false;
}

// 0.6.10 (opt65, option game_code_fast "Faster game code"; vr/ui_search.h, its proof tests/ui_search_test.cpp): the game's UI
// (gameswf) asks for its elements by a dotted path; a miss of its direct lookup walks the WHOLE display tree breadth-first,
// twice (0xf4dcdc -> 0xf3d8c4 level 0 from the start node, then from the root): 1 ms a step on average, 4-7 ms in fights and
// their 50 ms hitches (session 64's profile). The port does that walk itself, same order, same result, same memory: a dry
// run first, written into the game's two arrays only when it needs no growth and every object's is() is a pure function it
// could run (else the game's own code, untouched). Level 0 only (its own deeper levels run when its own code does); one
// search at a time (another thread, or the check below: the game's code). The first answered search and every 64th the game's
// own code runs instead (Cpu::call, the hook standing aside) and its result and arrays are compared with the dry run's: a
// difference = the game's own code for the rest of the run, with a warning. Off, or after a crash in it: 0.6.9's way.
std::atomic<bool> g_ui_on{false};
std::atomic<bool> g_ui_busy{false};
std::atomic<bool> g_ui_bad{false};
thread_local bool t_ui_checking = false;
ui_search::Scratch g_ui_scratch;  // (g_ui_busy keeps it to one search at a time)
ui_search::SharedWalk g_ui_shared;  // 1.0.1 (perf87): one walk for the runtime's button names asked in a row (under g_ui_busy too)
std::uint32_t g_ui_answered = 0;
// 0.6.11 (p68): the is() functions refused in play, each logged once (8 at most), and the last one for the 10 s line
std::uint32_t g_ui_refused_logged[8] = {};
std::atomic<std::uint32_t> g_ui_last_refused{0};
struct UiCount {
    std::atomic<long> calls{0}, native{0}, checks{0}, differ{0}, busy{0}, walked{0}, pushed{0};
    std::atomic<long> left[ui_search::kOutcomes] = {};
    std::atomic<long long> native_ns{0}, check_native_ns{0}, check_game_ns{0};
};
UiCount g_ui;
struct UiPath {  // the paths asked most (space-saving count; written under g_ui_busy)
    std::uint32_t at = 0;
    long n = 0, found = 0;
    char text[48] = {};
};
UiPath g_ui_paths[8];
// 1.0.1 (fight, item 45; work75/readings/pass81.md): the fights' UI-search storm, its cost a game step and what asks it (the 10 s
// "1.0.1 the fights' UI search" line). set_game_code_fast (before each game step) closes a step; the hook adds to it (both under
// g_ui_busy). The live check: the first, then every 64th at most once a second (ui_search::check_due).
long long g_ui_last_check_ns = 0;
constexpr long kStormAsks = 10;  // asks in one step past this: the storm
struct UiStep {
    long long ns = 0;  // the hook's time in this step
    long asks = 0;
    ui_search::StepAsks pairs;
};
UiStep g_ui_step;
struct UiStorm {
    std::atomic<long> steps{0}, storm_steps{0}, storm_asks{0}, most_asks{0}, repeats{0}, from_root{0}, done{0}, parent_walks{0};
    std::atomic<long> runtime_asks{0}, shared{0};  // 1.0.1 (perf87): asks for the runtime's names; answered by another's walk
    std::atomic<long long> ns{0}, storm_ns{0}, most_ns{0};
};
UiStorm g_storm;
struct UiCaller {  // who asks: the caller of 0xf4dcdc (through 0xf4ddcc and FlashFX::Find 0x1ababc when it is them)
    std::uint32_t at = 0;
    long n = 0;
};
UiCaller g_ui_callers[6];
constexpr std::uint32_t kParentWalkLr = 0xf4dd8c, kFinderLr = 0xf4ddf4, kFlashFindLr = 0x1abb00;

// (under g_ui_busy) an ask counted in this step; an answered one's start, path and asker
void ui_step_note(const ui_search::GuestMem& m, const std::uint32_t* r, std::uint32_t self, bool done) {
    g_ui_step.asks++;
    const std::uint32_t lr = r[14] & ~1u;
    if (lr == kParentWalkLr + kBias) g_storm.parent_walks.fetch_add(1, std::memory_order_relaxed);
    if (!done || g_ui_scratch.q_size0 <= 0) return;
    const std::uint32_t lv0 = m.u32(g_ui_scratch.lv_data);
    if (static_cast<std::int32_t>(lv0) < 0 || static_cast<std::int32_t>(lv0) >= g_ui_scratch.q_size0) return;
    const std::uint32_t start = m.u32(g_ui_scratch.q_data + 8u * lv0), path = m.u32(g_ui_scratch.q_data + 8u * lv0 + 4u);
    g_storm.done.fetch_add(1, std::memory_order_relaxed);
    if (g_ui_step.pairs.seen(start, path)) g_storm.repeats.fetch_add(1, std::memory_order_relaxed);
    // the root as 0xf4dcdc takes it (0xf71a08: [[self+0x3c]+0x10]; 0xf4dcdc is the only caller of level 0)
    const std::uint32_t holder = m.ok(self + 0x3c) ? m.u32(self + 0x3c) : 0;
    if (m.ok(holder) && m.u32(holder + 0x10) == start) g_storm.from_root.fetch_add(1, std::memory_order_relaxed);
    // the asker: 0xf4dcdc's caller (the tail call's lr); through 0xf4ddcc ([sp+12]) and FlashFX::Find ([sp+76]) when it is them
    std::uint32_t who = lr;
    const std::uint32_t sp = r[13];
    if (lr == kFinderLr + kBias && m.ok(sp) && m.ok(sp + 80)) {
        who = m.u32(sp + 12) & ~1u;
        if (who == kFlashFindLr + kBias) who = m.u32(sp + 76) & ~1u;
    }
    UiCaller* slot = nullptr;
    for (UiCaller& c : g_ui_callers)
        if (c.n > 0 && c.at == who) slot = &c;
    if (slot == nullptr) {
        slot = &g_ui_callers[0];
        for (UiCaller& c : g_ui_callers)
            if (c.n < slot->n) slot = &c;
        slot->at = who;  // (n carries on: space-saving)
    }
    slot->n++;
}

long long ui_now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 1.0.1 (fight; under g_ui_busy) the hook's time, into this step's
void ui_step_time(long long t0) {
    const long long now = ui_now_ns();
    g_ui_step.ns += now - t0;
    g_ui_shared.end_ns = now;  // 1.0.1 (perf87): the runtime's next name must come right after
}

void ui_count_path(const ui_search::GuestMem& m, std::uint32_t path, bool found) {
    UiPath* slot = nullptr;
    for (UiPath& p : g_ui_paths)
        if (p.at == path && p.n > 0) slot = &p;
    if (slot == nullptr) {
        slot = &g_ui_paths[0];
        for (UiPath& p : g_ui_paths)
            if (p.n < slot->n) slot = &p;
        slot->at = path;
        slot->found = 0;  // (n carries on: space-saving)
        size_t k = 0;
        for (; k + 1 < sizeof slot->text && m.ok(path + static_cast<std::uint32_t>(k)); k++) {
            const char c = static_cast<char>(m.u8(path + static_cast<std::uint32_t>(k)));
            if (c == 0) break;
            slot->text[k] = (c >= 32 && c < 127 && c != '"') ? c : '?';
        }
        slot->text[k] = 0;
    }
    slot->n++;
    if (found) slot->found++;
}

// 1.0.1 (perf87): which of the runtime's 18 button names this ask is (ui_search.h, SharedWalk), asked by the runtime itself:
// 0xf4dcdc's root search for 0xf4ddcc for FlashFX::Find called from outside the game's code (Cpu::call); else -1
int ui_runtime_ask(const ui_search::GuestMem& m, const std::uint32_t* r) {
    const std::uint32_t self = r[0], sp = r[13];
    if ((r[14] & ~1u) != kFinderLr + kBias || !m.ok(sp) || !m.ok(sp + 80) || (m.u32(sp + 12) & ~1u) != kFlashFindLr + kBias) return -1;
    const std::uint32_t who = m.u32(sp + 76) & ~1u;
    if (who >= ui_search::kGameText + kBias && who < ui_search::kGameTextEnd + kBias) return -1;
    if (!m.ok(self) || !m.ok(self + 0x24) || m.u32(self + ui_search::kLevels + 4) != 1 || m.u32(self + ui_search::kQueue + 4) != 1) return -1;
    const std::uint32_t q = m.u32(self + ui_search::kQueue);
    return m.ok(q) ? ui_search::runtime_name(m, m.u32(q + 4)) : -1;
}

bool ui_search_hook(Cpu& cpu) {
    if (!g_ui_on.load(std::memory_order_relaxed) || g_ui_bad.load(std::memory_order_relaxed)) return false;
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[1] != 0 || g_host.mem_base == nullptr || *g_host.mem_base == nullptr) return false;
    if (t_ui_checking) return false;  // the check's own run of the game's code
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseUiSearch);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "vr: Faster game code: the UI search is the game's own this run (the last run crashed in it)");
        return false;
    }
    g_ui.calls.fetch_add(1, std::memory_order_relaxed);
    if (g_ui_busy.exchange(true, std::memory_order_acquire)) {
        g_ui.busy.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    crash::Phase phase(crash::kPhaseUiSearch);
    const ui_search::GuestMem m{*g_host.mem_base};
    const std::uint32_t self = r[0];
    const long long t0 = ui_now_ns();
    // 1.0.1 (perf87): the runtime's names in a row share one walk; any other ask ends that
    const int name = ui_runtime_ask(m, r);
    static std::atomic<std::uint32_t> s_threads{0};
    thread_local const std::uint32_t t_thread = s_threads.fetch_add(1, std::memory_order_relaxed) + 1;
    ui_search::Result res;
    if (name < 0) g_ui_shared.clear();
    const bool shared = name >= 0 && g_ui_shared.reuse(m, self, name, t0, t_thread, g_ui_scratch, res);
    if (!shared) {
        res = ui_search::search(m, self, 0, g_ui_scratch, false, name >= 0 ? &g_ui_shared : nullptr);
        if (name >= 0) g_ui_shared.keep(m, self, name, g_ui_scratch, res, t_thread);
    }
    if (name >= 0) {
        g_storm.runtime_asks.fetch_add(1, std::memory_order_relaxed);
        if (shared) g_storm.shared.fetch_add(1, std::memory_order_relaxed);
    }
    const long long t1 = ui_now_ns();
    ui_step_note(m, r, self, res.outcome == ui_search::kDone);  // 1.0.1 (fight)
    if (res.outcome != ui_search::kDone) {
        g_ui.left[res.outcome].fetch_add(1, std::memory_order_relaxed);
        if (res.outcome == ui_search::kUnknownIs) {  // 0.6.11: the refusal names itself (once per function, 8 at most)
            const std::uint32_t fn = g_ui_scratch.refused_fn;
            g_ui_last_refused.store(fn, std::memory_order_relaxed);
            for (std::uint32_t& k : g_ui_refused_logged) {
                if (k == fn) break;
                if (k == 0) {
                    k = fn;
                    LOGW("vr: Faster game code: an is() it cannot run: 0x%x (file 0x%x), its first word %08x, the node's vtable 0x%x "
                         "(that search: the game's own code)", fn, fn - kBias, g_ui_scratch.refused_word, g_ui_scratch.refused_vt);
                    break;
                }
            }
        }
        ui_step_time(t0);  // 1.0.1
        g_ui_busy.store(false, std::memory_order_release);
        return false;
    }
    if (g_ui_scratch.q_size0 > 0) {
        const std::uint32_t lv0 = m.u32(g_ui_scratch.lv_data);
        if (static_cast<std::int32_t>(lv0) >= 0 && static_cast<std::int32_t>(lv0) < g_ui_scratch.q_size0)
            ui_count_path(m, m.u32(g_ui_scratch.q_data + 8u * lv0 + 4u), res.found != 0);
    }
    // the live check: the first answered search, every 64th (1.0.1: at most once a second), and (0.6.11) a search that used a
    // learned is() answer not yet proven by two checks
    if ((ui_search::check_due(g_ui_answered++, t1, g_ui_last_check_ns) || g_ui_scratch.n_unproven > 0) && g_host.cpu_call != nullptr) {
        using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
        const auto call = reinterpret_cast<CallFn>(g_host.cpu_call);
        const std::uint32_t args[2] = {self, 0};
        t_ui_checking = true;
        const std::uint32_t game = call(0xf3d8c4 + kBias, args, 2);
        t_ui_checking = false;
        const long long t2 = ui_now_ns();
        g_ui_last_check_ns = t2;  // 1.0.1
        g_ui.checks.fetch_add(1, std::memory_order_relaxed);
        g_ui.check_native_ns.fetch_add(t1 - t0, std::memory_order_relaxed);
        g_ui.check_game_ns.fetch_add(t2 - t1, std::memory_order_relaxed);
        if (!ui_search::same_as_game(m, self, g_ui_scratch, res, game)) {
            g_ui_bad.store(true, std::memory_order_relaxed);
            g_ui.differ.fetch_add(1, std::memory_order_relaxed);
            LOGW("vr: Faster game code: the UI search differed from the game's own (the port 0x%x, the game 0x%x; %u entries, "
                 "%u levels): the game's own code from now on this run", res.found, game, res.visited, res.levels);
        } else {
            g_ui_scratch.prove();  // 0.6.11: the learned answers it used held against the game's own code
        }
        r[0] = game;  // the game's own run stands (its arrays are its own)
        ui_step_time(t0);  // 1.0.1
        g_ui_busy.store(false, std::memory_order_release);
        return true;
    }
    ui_search::commit(m, self, g_ui_scratch);
    r[0] = res.found;
    g_ui.native.fetch_add(1, std::memory_order_relaxed);
    g_ui.walked.fetch_add(res.visited, std::memory_order_relaxed);
    g_ui.pushed.fetch_add(res.pushed, std::memory_order_relaxed);
    g_ui.native_ns.fetch_add(ui_now_ns() - t0, std::memory_order_relaxed);
    ui_step_time(t0);  // 1.0.1
    g_ui_busy.store(false, std::memory_order_release);
    return true;  // the game's search skipped: the port's answer and arrays stand
}

// 1.0.0 (hud74; game_events.h set_hud_clips): the spoken lines' clip and the cutscene's Skip. 0x56a848 is the update of the HUD
// component that shows every spoken line (r0 the component, vtable 0x1303f00; push {r4-r11, lr}; mvn r2, #0), run each step of
// the HUD, in play and in a cutscene. The component's clip "txt_living" is the handle at +4 (its text +0x98 and box +0xbc are in
// it, so the line the update shows is never seen while the clip is hidden); the Skip's component is the 66th, its clip "Skip" at
// +4 too. A handle's character is its +8 while the weak link at +4 lives (+2); its "visible" byte is +0xa4. The game's own calls:
// setVisible 0xf83810 (handle, bool), setMember 0xf84d88 (handle, a string, a value), the string's maker 0x1dee24 (it, chars).
constexpr std::uint32_t kLinesVt = 0x1303f00, kSkipVt = 0x12fcf88, kHudList = 0x134fa98, kSkipSlot = 66;
constexpr std::uint32_t kClipVisible = 0xf83810, kClipMember = 0xf84d88, kUiString = 0x1dee24, kAlphaName = 0x11face8,
                        kGuestNew = 0x1a63ac;
std::atomic<bool> g_lines_on{true};
std::atomic<float> g_skip_alpha{1.0f};
std::atomic<bool> g_blow_arrow_hid{false};  // 1.0.1 (item 99): the game's own swipe arrow for an enemy's blow: our sign on him says the same
std::atomic<int> g_skip_seen{-1};       // the game shows its Skip: 1, 0; -1 no step yet
std::atomic<long> g_clip_steps{0}, g_clip_hides{0}, g_clip_shows{0}, g_clip_alphas{0};
bool g_lines_hid = false;               // the port hid the clip (the game's step only)
std::uint32_t g_clip_words = 0;         // 48 bytes of the game's own memory: a string (20) and a value (12)
std::uint32_t g_skip_char = 0;          // the Skip's character the alpha was last put on, and that alpha
float g_skip_put = -1;
// 1.0.1 (item 99): the swipe arrow, component 27 (its vtable 0x1303898; every component's clip is at +4: their one Show, 0x561d10): its
// _alpha alone, so that the game still has it up and takes its answer.
constexpr std::uint32_t kArrowVt = 0x1303898, kArrowSlot = 27;
std::uint32_t g_arrow_char = 0;         // the character the alpha was last put on, and that alpha
float g_arrow_put = -1;
std::atomic<long> g_arrow_hides{0};
// 1.0.1 (item A): the Menu glyph beside the Skip (the three-line disc) is the movie's own clip "Start_icon", placed at the root of
// Iphone5_Ingame.xxx beside "Skip" (depth 1884 and 1504: siblings), so the Skip's _alpha never reached it and it stayed alone over
// the film. The game shows it at 0x3b5134 (a pad: setVisible on "Start_icon" when "Skip.btnskip" is there), finding both with
// 0x1ababc (out, r1, path; r1's +0x10 the movie's player = a handle's first word) and freeing the handle with 0xf6869c: the same
// alpha goes on it each time it goes on the Skip, through a handle found the same way (36 bytes) and freed again at once.
constexpr std::uint32_t kFindClip = 0x1ababc, kHandleFree = 0xf6869c, kStartIcon = 0x119e82c;
std::uint32_t g_icon_words = 0;         // 40 bytes of the game's memory for that handle
std::atomic<long> g_icon_alphas{0};

bool hud_clips_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || rd(r[0]) != kLinesVt + kBias || g_host.cpu_call == nullptr) return false;
    g_clip_steps.fetch_add(1, std::memory_order_relaxed);
    game_sounds_hud_step();  // 1.0.1 the port's sounds in a step whose gameplay the game skipped (web_sound.h Takers)
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseHudClips);
    using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
    const auto call = [](std::uint32_t at, std::uint32_t a, std::uint32_t b, std::uint32_t c, unsigned long n) {
        crash::Phase phase(crash::kPhaseHudClips);
        const std::uint32_t args[3] = {a, b, c};
        return reinterpret_cast<CallFn>(g_host.cpu_call)(at + kBias, args, n);
    };
    const auto character = [](std::uint32_t handle) -> std::uint32_t {  // (0: none, or gone: the game looks it up again)
        const std::uint32_t link = rd(handle + 4), at = rd(handle + 8);
        return link != 0 && at != 0 && rd8(link + 2) != 0 ? at : 0;
    };
    const std::uint32_t lines = r[0] + 4;
    const std::uint32_t mgr = rd(kHudList + kBias), list = mgr != 0 ? rd(mgr) : 0;
    const std::uint32_t skip = list != 0 ? rd(list + 4 * kSkipSlot) : 0;
    const bool skip_ok = skip != 0 && rd(skip) == kSkipVt + kBias;
    g_skip_seen.store(skip_ok && !s_blocked ? (rd8(skip + 0x2c) != 0 ? 1 : 0) : -1, std::memory_order_relaxed);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "1.0.0 the subtitles and the cutscene's Skip button are as the game draws them this run: the "
                        "last run crashed in the port's call for them");
        return false;
    }
    // the spoken lines: the clip hidden whole while the option is Off, as the game has it again when it is On
    const std::uint32_t lc = character(lines);
    if (lc != 0) {
        const bool on = g_lines_on.load(std::memory_order_relaxed);
        if (!on && rd8(lc + 0xa4) != 0) {
            call(kClipVisible, lines, 0, 0, 2);
            g_lines_hid = true;
            if (g_clip_hides.fetch_add(1, std::memory_order_relaxed) == 0) {
                LOGI("1.0.0 subtitles Off: the game's spoken lines hidden (their voices stay)");
            }
        } else if (on && g_lines_hid) {
            g_lines_hid = false;
            call(kClipVisible, lines, rd8(r[0] + 0x2c) != 0 ? 1 : 0, 0, 2);
            g_clip_shows.fetch_add(1, std::memory_order_relaxed);
            LOGI("1.0.0 subtitles On: the game's spoken lines shown again");
        }
    }
    const auto alpha_words = [&](float alpha) {  // g_clip_words: "_alpha" and that value, for setMember
        if (g_clip_words == 0) {
            const std::uint32_t at = call(kGuestNew, 48, 0, 0, 1);
            if (at == 0 || guest_ptr<std::uint8_t>(at) == nullptr) return false;
            g_clip_words = at;
            std::memset(guest_ptr<std::uint8_t>(at), 0, 48);
            call(kUiString, at, kAlphaName + kBias, 0, 2);  // "_alpha"
        }
        std::uint8_t* value = guest_ptr<std::uint8_t>(g_clip_words + 24);
        if (value == nullptr) return false;
        const double percent = 100.0 * std::clamp(alpha, 0.0f, 1.0f);
        std::memset(value, 0, 12);
        value[0] = 2;  // (a number: its double at +4)
        std::memcpy(value + 4, &percent, sizeof percent);
        return true;
    };
    // 1.0.1 (item 99): the game's flat swipe arrow, unseen only while our sign on that enemy says the same
    const std::uint32_t arrow = list != 0 ? rd(list + 4 * kArrowSlot) : 0;
    const std::uint32_t ac = arrow != 0 && rd(arrow) == kArrowVt + kBias && rd8(arrow + 0x2c) != 0 ? character(arrow + 4) : 0;
    if (arrow != 0 && ac == 0 && rd(arrow) != kArrowVt + kBias && g_blow_arrow_hid.load(std::memory_order_relaxed))
        TVR_LOG_LIMITED(1, kWarn, "1.0.1 fight signs: the game's flat swipe arrow stays seen (another kind of clip: %08x)", rd(arrow));
    const float arrow_want = g_blow_arrow_hid.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
    if (ac != 0 && (ac == g_arrow_char ? arrow_want != g_arrow_put : arrow_want < 1.0f) && alpha_words(arrow_want)) {
        call(kClipMember, arrow + 4, g_clip_words, g_clip_words + 24, 3);
        g_arrow_char = ac, g_arrow_put = arrow_want;
        if (arrow_want < 1.0f && g_arrow_hides.fetch_add(1, std::memory_order_relaxed) == 0) LOGI("1.0.1 fight signs: the game's flat swipe arrow is unseen while the sign on the enemy says the same");
    }
    // the Skip: its alpha, put again when the character is a new one (another HUD) or the wish changed
    const std::uint32_t sc = skip_ok ? character(skip + 4) : 0;
    const float want = g_skip_alpha.load(std::memory_order_relaxed);
    if (sc != 0 && (sc != g_skip_char || std::fabs(want - g_skip_put) > 0.004f)) {
        if (!alpha_words(want)) return false;
        call(kClipMember, skip + 4, g_clip_words, g_clip_words + 24, 3);
        if (g_icon_words == 0) {
            const std::uint32_t at = call(kGuestNew, 40, 0, 0, 1);
            if (at != 0 && guest_ptr<std::uint8_t>(at) != nullptr) {
                std::memset(guest_ptr<std::uint8_t>(at), 0, 40);
                g_icon_words = at;
            }
        }
        if (g_icon_words != 0 && rd(skip + 4) != 0) {
            call(kFindClip, g_icon_words, skip + 4 - 0x10, kStartIcon + kBias, 3);  // ([r1 + 0x10] = the Skip handle's player)
            if (character(g_icon_words) != 0) {
                call(kClipMember, g_icon_words, g_clip_words, g_clip_words + 24, 3);
                if (g_icon_alphas.fetch_add(1, std::memory_order_relaxed) == 0) {
                    LOGI("1.0.1 the cutscene's Skip button: its Menu glyph (the movie's Start_icon) fades and comes back with it");
                }
            }
            call(kHandleFree, g_icon_words, 0, 0, 1);
        }
        g_skip_char = sc;
        g_skip_put = want;
        g_clip_alphas.fetch_add(1, std::memory_order_relaxed);
    }
    return false;  // the game's own update runs
}

// 0.6.11 (p68): the is() answers learned while the game's own words are in memory (guest.cpp, at the end of the hooks' install,
// before the runtime's aot::init writes over the first word of each function it compiled ahead of time).
int g_ui_learned = 0;

}  // namespace

void ui_search_learn() {
    if (g_host.mem_base == nullptr || *g_host.mem_base == nullptr) {
        LOGW("0.6.11 Faster game code: the game's memory is not reachable at the install: no is() learned (every search: the "
             "game's own code)");
        return;
    }
    const ui_search::GuestMem m{*g_host.mem_base};
    std::uint32_t skip[64];
    int n_skip = 0;
    for (const guest::HookSpec& h : game_hook_list())
        if (n_skip < 64) skip[n_skip++] = h.address + kBias;
    int vtables = 0;
    const long long t0 = ui_now_ns();
    g_ui_learned = ui_search::learn(m, ui_search::kGameData + kBias, ui_search::kGameDataEnd + kBias, ui_search::kGameText + kBias,
                                    ui_search::kGameTextEnd + kBias, kBias, g_ui_scratch.is, skip, n_skip, &vtables);
    LOGI("0.6.11 Faster game code: %d is() answers learned before the recompiled engine (%d vtables, %.2f ms)%s", g_ui_learned,
         vtables, static_cast<double>(ui_now_ns() - t0) / 1e6,
         g_ui_learned > 0 ? "" : ": none, so every search stays the game's own code (another game binary?)");
}

// ---- 1.0.1 (item 51 d, e; "cfx"; vr/combat_feel.h): his blow's hit spark at the side his fist met (+ the game's own flash on a
// hard or heavy one), and the enemy's hurt along the fist. Read in the game's code (session 83/84):
//  - his blow landing (0x2be7fc) picks one of the attack's hit effects ("E_f-dummy_hurtpoint_<belly|leftchest|rightchest>-spark-
//    ...", at random) and plays it past its "E_" (0x2bebdc) through the ENEMY's vtable +0xa8 = 0x2f4a08 (every class's: the
//    effect-event player, "<flags>-<joint>-<spark|bdae>-<name>"), its one call `blx r3` at 0x2bec84, r0 the enemy, r1 the string
//    (a C string: the player copies it into a std::string at once);
//  - the common enemies' hurt (0x314b40) turns him to face his attacker by vtable +0xe0 = 0x2883d0 (SetFacing: r1 the way, 3
//    floats, the caller's own; r0 him), called at 0x316354; his hurt clip (chosen by the attack) throws him back from where he
//    faces. The way made toward the blow (at most 60 degrees off; a blow mostly up or down, or one past him: the game's).
// Both hooks return false (the game's own code runs, with the string or the way the port gave); with the options off, no blow
// of his on its way, or any doubt: untouched.
namespace {
constexpr std::uint32_t kEffectPlayer = 0x2f4a08;
constexpr std::uint32_t kHitEffectReturn = 0x2bec88;
constexpr std::uint32_t kHurtFaceReturn = 0x316358;
constexpr std::uint32_t kFxNew = 0x1a63ac;  // the game's global new (bytes)
constexpr std::uint32_t kFxBytes = 0x180, kFxSpark = 0x20, kFxBurst = 0xc0;
constexpr std::size_t kFxSparkMost = 0xa0, kFxBurstMost = 0xc0;
constexpr double kFxLandedFor = 0.25;  // s: a hurt this soon after his blow's hit effect is that blow's
constexpr double kFxArmFor = 0.25;     // s: an arm older than this (the frame stopped setting it: no headset, a hold) is none
std::mutex g_fx_m;
CombatFxArm g_fx;
double g_fx_at = -100;                 // when the frame last set it
std::atomic<long> g_fx_calls_effect{0}, g_fx_calls_face{0};  // every call of the two hooked functions (their cost: the log)
CombatFxStats g_fx_st;
long g_fx_burst_for = 0;     // the blow whose flash was played
double g_fx_landed_at = -100;
std::uint32_t g_fx_buffer = 0;
using FxCallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);

bool fx_calls_allowed() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseCombatFxCall);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "vr: 1.0.1 combat: the hit sparks at the side met and the flashes are the game's own this run: "
                                  "the last run crashed in one of their calls");
    }
    return g_host.cpu_call != nullptr && !s_blocked;
}

std::uint32_t fx_buffer() {
    if (g_fx_buffer == 0 && fx_calls_allowed()) {
        const std::uint32_t bytes = kFxBytes;
        crash::Phase phase(crash::kPhaseCombatFxCall);
        g_fx_buffer = reinterpret_cast<FxCallFn>(g_host.cpu_call)(kFxNew + kBias, &bytes, 1);
    }
    return g_fx_buffer;
}

bool fx_put(std::uint32_t at, const char* str, std::size_t most) {
    const std::size_t n = std::strlen(str) + 1;
    char* p = guest_ptr<char>(at);
    if (p == nullptr || n > most) return false;
    std::memcpy(p, str, n);
    return true;
}
}  // namespace

void combat_fx_arm(const CombatFxArm& a) {
    std::lock_guard<std::mutex> lock(g_fx_m);
    g_fx = a;
    g_fx_at = threat_clock();
}

CombatFxStats take_combat_fx_stats() {
    std::lock_guard<std::mutex> lock(g_fx_m);
    CombatFxStats s = g_fx_st;
    s.calls_effect = g_fx_calls_effect.exchange(0, std::memory_order_relaxed);
    s.calls_face = g_fx_calls_face.exchange(0, std::memory_order_relaxed);
    g_fx_st = CombatFxStats{};
    return s;
}

// The arm as the hooks take it: none once the frame stopped setting it.
CombatFxArm fx_armed() {
    return threat_clock() - g_fx_at <= kFxArmFor && !enemy_hurt::inside() ? g_fx : CombatFxArm{};  // (item 85: no fist's blow)
}

bool combat_fx_effect_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    g_fx_calls_effect.fetch_add(1, std::memory_order_relaxed);
    if (r == nullptr || (r[14] & ~1u) - kBias != kHitEffectReturn) return false;  // only his blow's hit effect
    CombatFxArm a;
    bool burst_due = false;
    {
        std::lock_guard<std::mutex> lock(g_fx_m);
        g_fx_st.landed++;
        g_fx_landed_at = threat_clock();
        a = fx_armed();
        burst_due = a.vfx && a.blow && a.burst != combat_feel::kBurstNone && g_fx_burst_for != a.id;
    }
    if (!a.vfx || !a.blow) return false;
    const char* ev = guest_ptr<const char>(r[1]);
    if (ev == nullptr || !is_object(r[0])) return false;
    char in[kFxSparkMost] = {}, out[kFxSparkMost] = {};
    std::size_t len = 0;
    while (len < kFxSparkMost - 8 && ev[len] != 0) len++;
    if (ev[len] != 0) return false;  // (longer than any hit effect: left alone)
    std::memcpy(in, ev, len);
    // the flash only on a body the game itself puts its hit effects on by hurt point (a thug's: dummy_hurtpoint_*; another
    // model, a boss's, a drone's, would have it at his feet), once a blow
    burst_due = burst_due && std::strstr(in, "-dummy_hurtpoint_") != nullptr;
    if (burst_due) {
        std::lock_guard<std::mutex> lock(g_fx_m);
        g_fx_burst_for = a.id;
    }
    const std::uint32_t buf = fx_buffer();
    if (buf == 0) {
        std::lock_guard<std::mutex> lock(g_fx_m);
        g_fx_st.blocked++;
        return false;
    }
    const std::uint32_t enemy = r[0];
    std::uint32_t spark = r[1];
    bool moved = false;
    if (combat_feel::redirect(in, a.dummy, out, sizeof out) && std::strcmp(in, out) != 0 && fx_put(buf + kFxSpark, out, kFxSparkMost)) {
        spark = buf + kFxSpark;
        moved = true;
    }
    bool flashed = false;
    char flash[kFxBurstMost] = {};
    if (burst_due && combat_feel::burst_event(a.burst, a.dummy, flash, sizeof flash) && fx_put(buf + kFxBurst, flash, kFxBurstMost)) {
        // the game's own flash on that hurt point, by the game's own player, before its spark (a nested call of the hooked
        // function: this hook sees another return address there and lets it run)
        const std::uint32_t args[2] = {enemy, buf + kFxBurst};
        crash::Phase phase(crash::kPhaseCombatFxCall);
        reinterpret_cast<FxCallFn>(g_host.cpu_call)(kEffectPlayer + kBias, args, 2);
        flashed = true;
    }
    r[0] = enemy;  // (as the game gave them: the call is over)
    r[1] = spark;
    std::lock_guard<std::mutex> lock(g_fx_m);
    if (moved) g_fx_st.redirected++;
    else g_fx_st.sparks_kept++;
    if (flashed) g_fx_st.bursts++;
    return false;
}

bool combat_fx_face_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    g_fx_calls_face.fetch_add(1, std::memory_order_relaxed);
    if (r == nullptr || (r[14] & ~1u) - kBias != kHurtFaceReturn) return false;  // only the hurt's turn to his attacker
    CombatFxArm a;
    double landed_at = -100;
    {
        std::lock_guard<std::mutex> lock(g_fx_m);
        a = fx_armed();
        landed_at = g_fx_landed_at;
    }
    if (!a.reactions || !a.blow || !a.way_ok || a.up < 0 || a.up > 2) return false;
    float* way = guest_ptr<float>(r[1]);
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    float at[3], him[3];
    const bool his = g_hits_given.load(std::memory_order_relaxed) > 0 || threat_clock() - landed_at < kFxLandedFor;
    if (way == nullptr || !his || !is_player(player, 0x7c, 0x2d7934) || !place_of(r[0], at) || !place_of(player, him)) {
        std::lock_guard<std::mutex> lock(g_fx_m);
        g_fx_st.face_not_his++;
        return false;
    }
    const int e1 = (a.up + 1) % 3, e2 = (a.up + 2) % 3;
    const float dir[2] = {way[e1], way[e2]}, to_him[2] = {him[e1] - at[e1], him[e2] - at[e2]};
    float turned[3];
    if (!combat_feel::toward(dir, to_him)) {
        std::lock_guard<std::mutex> lock(g_fx_m);
        g_fx_st.face_not_his++;
        return false;
    }
    if (!combat_feel::reaction_way(way, a.way, a.up, turned)) {
        std::lock_guard<std::mutex> lock(g_fx_m);
        g_fx_st.face_kept++;
        return false;
    }
    const float d = (dir[0] * turned[e1] + dir[1] * turned[e2]) /
                    std::max(1e-6f, std::hypot(dir[0], dir[1]) * std::hypot(turned[e1], turned[e2]));
    std::copy(turned, turned + 3, way);
    std::lock_guard<std::mutex> lock(g_fx_m);
    g_fx_st.faced++;
    g_fx_st.turn_most = std::max(g_fx_st.turn_most, std::acos(std::clamp(d, -1.0f, 1.0f)) * 57.29578f);
    return false;
}

namespace {

std::vector<guest::HookSpec> make_list() {
    std::vector<guest::HookSpec> list;
    // first person by the game's own camera (engine_camera.h): the entry of the camera's matrix builder 0x7b7ae8
    // (mov r3, #832; push {r4-r7, lr}), an AOT function reached through the runtime's table by all its callers. It
    // replaces 0.5.0's hooks in the suit setup (0x2ed3fc and its entry 0x2ed03c), which never ran in play: the head
    // comes from the player's own Bip001_Head joint now (player.h).
    list.push_back({0x7b7ae8, "camera matrices (first person)", &engine_camera_hook, 0xe3a03d0d, 0xe92d40f0});
    // "things de-rendering" (report_cull.md, session 16): the scene manager's draw (ldr r3, [r0]; push {r4-r11, lr}):
    // its culling pass (r2 0) gets the camera built from the eyes before its occluders and cullers run
    list.push_back({0x4f7d98, "scene draw (culling from the eyes)", &engine_camera_scene_hook, 0xe5903000, 0xe92d4ff0});
    // the occluder update (ldrb r3, [r0, #0x38]; push {r4-r11, lr}): a check only, it logs where the camera stands
    list.push_back({0x163384, "occluder update (check)", &engine_camera_occluder_hook, 0xe5d03038, 0xe92d4ff0});
    // haptics: his blows landing, and the blows he takes (push {r4-r11, lr}; sub sp, sp, #N)
    list.push_back({0x2be7fc, "player hit landed", &hit_given_hook, 0xe92d4ff0, 0xe24dd08c});
    list.push_back({0x2e2fd4, "player hurt", &hit_taken_hook, 0xe92d4ff0, 0xe24dd054});
    // the spider-sense warning (push {r4-r6, lr}; mov r4, r0)
    list.push_back({0x27eaac, "spider-sense shown", &spider_sense_hook, 0xe92d4070, 0xe1a04000});
    // ... and the other ways its icon comes up (notes/swarm/report_spidersense.md): an enemy's "VoidHint" (every
    // dodge hint; ldr r3, [pc, #0x158]; ldr r0, [r0, #0x2fc]), message 0xd2's show (cmp r1, #0; push {r4-r9, lr},
    // called right after it), message 0xd8's (its icons' reset 0x27eb98 called from 0x326ca0: push {r4, lr}; mov r4, r0)
    list.push_back({0x27ec70, "spider-sense (dodge hint)", &sense_enemy_hook, 0xe59f3158, 0xe59022fc});
    list.push_back({0x2b7f7c, "spider-sense (enemy message 0xd2)", &sense_enemy_hook, 0xe3510000, 0xe92d43f0});
    list.push_back({0x27eb98, "spider-sense (enemy message 0xd8, icons reset)", &icons_reset_hook, 0xe92d4010, 0xe1a04000});
    // his web leaves the hand you see: the web line's update (push {r4-r6, lr}; mov r4, r0), r0 the line
    list.push_back({0x2c313c, "web line update (web from the hand)", &engine_camera_web_hook, 0xe92d4070, 0xe1a04000});
    // 0.6.1 the web pull up out of a swing (CanMCDoStraightUpJump; push {r4-r8, lr}; mov r5, r0)
    list.push_back({0x2da5a0, "web pull up (StraightUp check)", &straight_up_hook, 0xe92d41f0, 0xe1a05000});
    // the HUD's world markers on the panel by the eyes in first person (push {r4-r9, lr}; mov r4, r0 / push {r4-r11,
    // lr}; mov r5, r0)
    list.push_back({0x7b6c48, "HUD marker projection", &engine_camera_marker_hook, 0xe92d43f0, 0xe1a04000});
    list.push_back({0x18c3bc, "HUD edge marker projection", &engine_camera_marker_edge_hook, 0xe92d4ff0, 0xe1a05000});
    // the objective's 3D arrow, left out in first person (push {r4-r11, lr}; mov r4, r0)
    list.push_back({0x333e30, "objective 3D arrow", &engine_camera_arrow_hook, 0xe92d4ff0, 0xe1a04000});
    // the game's own profile values from the port's Performance options (game_options.h): the selected profile's
    // lookups, reached by a tail branch from GameOptions::GetBool / GetInt / GetFloat (RedMemories hook those
    // getters themselves). Entries: push {r4-r10, lr}; mov r10, r2 / add r9, r0, #28.
    list.push_back({0x634a24, "game option (bool)", &option_bool_hook, 0xe92d47f0, 0xe1a0a002});
    list.push_back({0x633c38, "game option (int)", &option_int_hook, 0xe92d47f0, 0xe1a0a002});
    list.push_back({0x634330, "game option (float)", &option_float_hook, 0xe92d47f0, 0xe280901c});
    // motion combat (0.6.0): the target by hand (push {r4-r11, lr}; mov r5, r0) and his animation events for haptics
    // at their true moment (push {r4-r11, lr}; mov r4, r0)
    list.push_back({0x2d7934, "target pick (SelectTarget, aimed by hand)", &select_target_hook, 0xe92d4ff0, 0xe1a05000});
    list.push_back({0x2f1f38, "his animation events (haptics)", &anim_event_hook, 0xe92d4ff0, 0xe1a04000});
    // 0.6.4 Physics swinging: the swing hangs from his web's end (the Swing state's enter; push {r4-r11, lr}; mov r1, #0)
    list.push_back({0x2ef280, "swing pivot (the web's end)", &swing_enter_hook, 0xe92d4ff0, 0xe3a01000});
    // ... and his speed on it (swing_drive.h): the Swing state's update (push {r4-r11, lr}; mov r7, r0) and ReadySwing's
    // (push {r4-r11, lr}; mov sl, r0)
    list.push_back({0x2dae3c, "swing (his speed on the web)", &swing_update_hook, 0xe92d4ff0, 0xe1a07000});
    list.push_back({0x2cb8a4, "swing's start (his speed on the web)", &ready_swing_update_hook, 0xe92d4ff0, 0xe1a0a000});
    // 0.6.4 the port's slow motion and the game's own sounds, asked at the game's slow-motion update, once a step (push
    // {r4-r6, lr}; ldr r5, [pc, #0xe8])
    list.push_back({0x331168, "slow motion (Spider-Sense), the game's sounds", &step_hook, 0xe92d4070, 0xe59f50e8});
    // 1.0.1 (items 65, 73): a mission takes one of its own away (ldr r2, [r0, #0x64]; push {r4-r6, lr}): not out of his hand
    list.push_back({0x4192f0, "a mission's enemy taken away", &people_remove_hook, 0xe5902064, 0xe92d4070});
    // 1.0.1 (item 82, vr/fright.h): a passer-by's condition (his class's table 0x12f6a48 +0x6c alone points at it; push {r4-r11, lr};
    // mov r6, r0): "an enemy within 10 m?" is yes for those near a shot
    list.push_back({0x24d094, "a passer-by frightened by a shot", &people_fright_hook, 0xe92d4ff0, 0xe1a06000});
    // 0.6.5 how fast his blows land (combat_step above): the attack button asked (IsBtnPressed: push {r3, lr}; ldr r3,
    // [pc, #0x30]), an attack's start (the combat states' base enter: ldr r3, [r0, #0x14]; mov r12, #0) and end (their
    // base exit: push {r4-r10, lr}; mov r7, r0). (Session 25's fourth, 0x276af4, is not taken: the word after it,
    // 0x276af8, is another function, an AOT entry of its own the vtable word at 0x12f7b80 holds; a hook writes over it.)
    list.push_back({0x282fb4, "a punch waiting for the game (attack button)", &combat_button_hook, 0xe92d4008, 0xe59f3030});
    list.push_back({0x2af728, "an attack begins", &combat_enter_hook, 0xe5903014, 0xe3a0c000});
    list.push_back({0x2c0714, "an attack ends", &combat_exit_hook, 0xe92d47f0, 0xe1a07000});
    // 1.0.1 (item 103, no_webs_game.inl): who has no webs: the game begins no web move of his
    list.push_back({0x29c6c0, "may he do that skill (no webs)", &skill_may_hook, 0xe351004d, 0xe92d47f0});
    list.push_back({0x29c09c, "the wrap after his third blow (no webs)", &strap_hook, 0xe92d4ff0, 0xe3a05000});
    list.push_back({0x213bac, "an effect of his moves (no webs)", &his_effect_hook, 0xe92d4ff0, 0xe1a05001});
    list.push_back({0x2fa980, "an enemy pulled by his web (no webs)", &enemy_event_hook, 0xe92d47f0, 0xe1a04000});
    // 0.6.5 climbing by hand and wall runs (climb.h; notes/swarm/session30/climb/report.md): the wall state's update (push
    // {r4-r11, lr}; mov r5, r0), the game's "may he go onto this wall" (ldr r3, [pc, #0x3b8]; push {r4-r8, lr}), his height
    // over the ground (push {r4-r6, lr}...; mov r4, r0), and what the wall's update reads of the stick: its x and y (push
    // {r4-r9, lr}; mov r4, r0) and its way on the wall (push {r4-r8, lr}; sub sp, sp, #32). All five run the game's own
    // code but while a hand or a run has him.
    list.push_back({0x2ce3d0, "on the wall (climbing by hand, wall runs)", &on_wall_update_hook, 0xe92d4ff0, 0xe1a05000});
    list.push_back({0x28e090, "onto the wall he touches", &fall_to_wall_hook, 0xe59f33b8, 0xe92d41f0});
    list.push_back({0x28d770, "his height over the ground", &distance_to_ground_hook, 0xe92d40f0, 0xe1a04000});
    // 1.0.1 (item 98) his step on the ground: push {r4-r11, lr}; mov r9, r0; reached through its vtable word 0x12f6618 alone
    list.push_back({0x2c8880, "his walk, run and sprint", &ground_step_hook, 0xe92d4ff0, 0xe1a09000});
    list.push_back({0x32bf18, "his own time and the speed of his clips", &player_update_hook, 0xe92d4ff0, 0xe1a0b000});  // (item 101, own_time.h)
    // 1.0.1 (item 97) where the game's 3D sound is heard from: push {r4-r9, lr}; mov r5, r0; one branch to it, 0x4e1774
    list.push_back({0x4da898, "the ears of the game's 3D sound", &ear_hook, 0xe92d43f0, 0xe1a05000});
    list.push_back({0x33d008, "the stick on the wall", &wall_stick_hook, 0xe92d43f0, 0xe1a04000});
    list.push_back({0x33d244, "the stick's way on the wall", &wall_way_hook, 0xe92d41f0, 0xe24dd020});
    // 0.6.10 (opt65, Faster game code): the UI's breadth-first search (ldr r2, [r0, #8]; add r12, r1, #1): an AOT entry, both
    // words movable, +4 no entry, reached only by 0xf4dcdc (bl 0xf4dd88, b 0xf4ddb8) and itself (0xf3db60), nothing points or
    // branches at +4 (tools/hook_check.py); guest.cpp has 40 trampolines since 0.6.10 (the sounds' hook stays the list's last)
    list.push_back({0xf3d8c4, "the UI's search (Faster game code)", &ui_search_hook, 0xe5902008, 0xe281c001});
    // 1.0.0 (hud74): the update of the HUD's spoken lines (subtitles off, the cutscene's Skip faded): an AOT entry, both words
    // movable, reached through its vtable alone (0x1303f14)
    list.push_back({0x56a848, "the HUD's spoken lines and Skip", &hud_clips_hook, 0xe92d4ff0, 0xe3e02000});
    // 1.0.1 (item 51, cfx; combat_fx_* above): the game's effect-event player (every class's vtable +0xa8; push {r4-r11, lr};
    // sub sp, sp, #0xc4) for his blow's hit spark, and SetFacing (every class's vtable +0xe0; vldr s12, [r1]; vldr s13, [r1, #4])
    // for the hurt's turn: both act only for their one caller (the return address), else the game's own as it was
    list.push_back({0x2f4a08, "his blow's hit effect (the side met)", &combat_fx_effect_hook, 0xe92d4ff0, 0xe24dd0c4});
    list.push_back({0x2883d0, "the enemy's hurt turn (along the blow)", &combat_fx_face_hook, 0xed916a00, 0xedd16a01});
    // 1.0.1 (item 69, vr/suits.h): the save's part with the suit in it (push {r4-r10, lr}; mov r3, #0x800...): was it the shop?
    // (A suit's row by its id, 0x51e794, is Revived's own hook since 1.12: item 106)
    list.push_back({0x52d9b0, "the suit into his save", &suit_save_hook, 0xe92d47f0, 0xe3a01b02});
    // 1.0.1 (item 102, vr/trophies.h): the game's counter of its achievements (ldr r12, [pc, #0x1fc]; push {r3-r9, lr}): what did not
    // earn it does not count; and its card of one put in the line (push {r4-r11, lr}; add r3, r0, #428): the port's comes instead
    list.push_back({0x38d1a0, "an achievement counted", &trophy_count_hook, 0xe59fc1fc, 0xe92d43f8});
    list.push_back({0x1eee80, "an achievement's card", &trophy_card_hook, 0xe92d4ff0, 0xe2803f6b});
    // 0.6.5: the game's sounds (haptic_events): push {r4-r11, lr}; mov r6, r1. The LAST of guest.cpp's kMaxHooks (32):
    // an AOT entry, both words movable, +4 no entry and nothing points or branches at it, 8 bytes or more from each of
    // RedMemories' own hooks (tools/hook_check.py; the proof: vis3's report, session 34)
    list.push_back({0x4ddf00, "the game's sounds (felt)", &sound_event_hook, 0xe92d4ff0, 0xe1a06001});
    list.push_back({0x2e1168, "a clip's sound (who asks)", &clip_sound_hook, 0xe92d4ff0, 0xe24ddf57});  // 1.0.3
    // 1.0.1 (item 107): where the city's things are culled, once a picture: what houses hide is counted (house_count.h), nothing changed.
    // An AOT entry, both words movable, +4 no entry and no branch into it, none of RedMemories' hooks within 0x400
    list.push_back({0x4c2198, "what houses hide (counted)", &house_list_hook, 0xe92d4ff0, 0xe1a08000});
    return list;
}

}  // namespace

const std::vector<guest::HookSpec>& game_hook_list() {
    static const std::vector<guest::HookSpec> list = make_list();
    return list;
}

void hide_blow_arrow(bool hide) { g_blow_arrow_hid.store(hide, std::memory_order_relaxed); }
void set_hud_clips(bool subtitles, float skip_alpha) {
    g_lines_on.store(subtitles, std::memory_order_relaxed);
    g_skip_alpha.store(skip_alpha, std::memory_order_relaxed);
}

bool hud_skip_offered(bool& known) {
    const int seen = g_skip_seen.load(std::memory_order_relaxed);
    known = seen >= 0;
    return seen == 1;
}

HudClipStats take_hud_clip_stats() {
    HudClipStats s;
    s.steps = g_clip_steps.exchange(0, std::memory_order_relaxed);
    s.hides = g_clip_hides.load(std::memory_order_relaxed);
    s.shows = g_clip_shows.load(std::memory_order_relaxed);
    s.alphas = g_clip_alphas.exchange(0, std::memory_order_relaxed);
    return s;
}

void set_swing_hand(int port_hand) {
    g_swing_hand_want.store(port_hand == 0 || port_hand == 1 ? port_hand : -1, std::memory_order_relaxed);
}

long swing_hands_set() { return g_swing_hands_set.exchange(0, std::memory_order_relaxed); }

// 0.6.2: one yes per gesture (the 0.6.1 log: 1 gesture, 29 yeses: it was set again every frame for 0.8 s)
void set_web_pull(double until_seconds, double now_seconds) {
    static double s_until = 0;
    if (until_seconds != s_until) {
        s_until = until_seconds;
        g_web_pull_used.store(false, std::memory_order_relaxed);
    }
    g_web_pull.store(until_seconds > now_seconds && !g_web_pull_used.load(std::memory_order_relaxed),
                     std::memory_order_relaxed);
}

long web_pulls_given() { return g_web_pulls.exchange(0, std::memory_order_relaxed); }

void set_swing_anchor(bool on, const float world[3]) {
    bool ok = on && world != nullptr;
    for (int i = 0; ok && i < 3; i++) ok = std::isfinite(world[i]) && std::fabs(world[i]) < 1e7f;
    if (ok) {
        for (int i = 0; i < 3; i++) g_anchor[i].store(world[i], std::memory_order_relaxed);
    }
    g_anchor_on.store(ok, std::memory_order_relaxed);
}

// 0.6.4 the web line's update (engine_camera_web_hook calls this first, r0 the line W): his swing line (the one the
// swing's web shot 0x2ef080 keeps at player+0x420, right hand, or +0x424, left) while the game swings him on the port's
// anchor: its end point W+0x2f4..+0x2fc (floats 0x2ef080 itself writes) put there too, so the game's own line ends where
// his web holds. Whether the line's drawn end follows W+0x2f4 (its end node W+0x30c) is not known: counted.
void swing_anchor_line(std::uint32_t web) {
    float a[3];
    if (web == 0 || !anchor_now(a)) return;
    const std::uint32_t player = rd(0x134f4b0 + kBias);
    if (player == 0 || (web != rd(player + 0x420) && web != rd(player + 0x424))) return;
    const std::uint32_t state = rd(web + 0x310);
    if (state != 1 && state != 2) return;
    float* end = guest_ptr<float>(web + 0x2f4);
    if (end == nullptr) return;
    for (int i = 0; i < 3; i++) end[i] = a[i];
    g_anchor_lines.fetch_add(1, std::memory_order_relaxed);
}

SwingAnchorStats swing_anchor_stats() {
    SwingAnchorStats s;
    s.enters = g_swing_enters.exchange(0, std::memory_order_relaxed);
    s.pivots = g_anchor_pivots.exchange(0, std::memory_order_relaxed);
    s.lines = g_anchor_lines.exchange(0, std::memory_order_relaxed);
    s.refused = g_anchor_refused.exchange(0, std::memory_order_relaxed);
    s.rope_units = g_anchor_rope.load(std::memory_order_relaxed);
    return s;
}

namespace {
// Which of these HUD buttons are shown and enabled, bit i for button i.
std::uint32_t hud_buttons_up(const int* ids, int count) {
    const auto word = [](std::uint32_t a, std::uint32_t& out) {
        const std::uint32_t* p = a != 0 ? guest_ptr<const std::uint32_t>(a) : nullptr;
        if (p == nullptr) return false;
        out = *p;
        return out != 0;
    };
    std::uint32_t mgr = 0, state = 0, hud = 0, list = 0;
    if (!word(0x134edb8 + kBias, mgr)) return 0;
    const std::int32_t* idx = guest_ptr<const std::int32_t>(mgr + 0x64);
    if (idx == nullptr || *idx < 0 || *idx > 64) return 0;
    if (!word(mgr + (static_cast<std::uint32_t>(*idx) + 0xc) * 4, state) || !word(state + 0x24, hud) ||
        !word(hud + 0xc, list)) {
        return 0;
    }
    std::uint32_t shown = 0;
    for (int k = 0; k < count; k++) {
        const int i = ids[k];
        std::uint32_t button = 0;
        if (!word(list + 4u * static_cast<std::uint32_t>(i), button)) continue;
        const std::uint8_t* b = guest_ptr<const std::uint8_t>(button + 0x10);
        if (b == nullptr || b[0] == 0 || b[1] == 0) continue;  // +0x10 shown, +0x11 enabled
        shown |= 1u << i;
    }
    return shown;
}
}  // namespace

std::uint32_t hud_a_buttons() {
    static constexpr int kA[] = {2, 3, 18, 0, 1, 4, 6, 9, 14, 17};
    return hud_buttons_up(kA, 10);
}

bool hud_engage_prompt() {  // 1.0.1 (item 40)
    static constexpr int kCombat[] = {10};
    return hud_buttons_up(kCombat, 1) != 0;
}

int near_enemies(float (*pts)[3], int most) {  // 1.0.1 (item 40)
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    if (pts == nullptr || !is_player(player, 0x7c, 0x2d7934)) return -1;
    float all[kMaxEnemies][3];
    std::uint32_t who[kMaxEnemies];
    const int n = std::min(read_enemies(player, all, who), most);
    for (int i = 0; i < n; i++) std::copy(all[i], all[i] + 3, pts[i]);
    return n;
}

// ---- 1.0.1 (item 51 h, combat_contact.h): the near enemies' skeletons, for his fists against their bodies. The model's scene
// nodes as civilians.cpp walks a pedestrian's (the model root +0x178, a node's name +0xc, its link +4, parent +0xd0, children
// +0xd4, world place +0x40, flags +0xf4 with 0x800 = not placed): each enemy's joints found once (one walk a frame at most,
// bounded), their names checked now and then, their places read each frame. Only reads, on the frame's thread after the step.
namespace {
constexpr std::uint32_t kModelRoot = 0x178, kNodeName = 0xc, kNodeLink = 0x4, kNodeParent = 0xd0, kNodeChildren = 0xd4,
                        kNodeAbsPos = 0x40, kNodeFlags = 0xf4;
constexpr int kNodeWalkMost = 3000;
constexpr int kSkelSlots = 8;
struct SkelSlot {
    std::uint32_t enemy = 0, root = 0;
    std::uint32_t node[kJoints] = {};
    long searched = -1000, checked = -1000, seen = -1000;
    bool tried = false;
};
SkelSlot g_skel[kSkelSlots];
long g_skel_frame = 0;
SkeletonStats g_skel_st;

bool node_read(std::uint32_t a, void* out, std::size_t n) { return guest_read(a, out, n); }

// The node's name among the body's joints: its index, -1 none.
int body_joint_of(std::uint32_t node) {
    std::uint32_t p = 0;
    if (!node_read(node + kNodeName, &p, 4) || p == 0) return -1;
    char buf[20] = {};
    if (!node_read(p, buf, 19) && !node_read(p, buf, 12)) return -1;
    if (std::memcmp(buf, "Bip001_", 7) != 0) return -1;
    const char* const* names = body_joint_names();
    for (int j = 0; j < kJoints; j++) {
        const std::size_t l = std::strlen(names[j]);
        if (l < sizeof buf && std::memcmp(buf, names[j], l + 1) == 0) return j;
    }
    return -1;
}

void find_body_joints(std::uint32_t root, std::uint32_t found[kJoints]) {
    std::fill(found, found + kJoints, 0u);
    int left = kJoints;
    std::uint32_t node = root;
    for (int visited = 0; visited < kNodeWalkMost && node != 0; visited++) {
        const int j = body_joint_of(node);
        if (j >= 0 && found[j] == 0) {
            found[j] = node;
            if (--left == 0) return;
        }
        std::uint32_t first = 0;
        if (node_read(node + kNodeChildren, &first, 4) && first != 0 && first != node + kNodeChildren) {
            node = first - kNodeLink;
            continue;
        }
        for (int up = 0;; up++) {
            if (node == root || up > kNodeWalkMost) return;
            std::uint32_t next = 0, parent = 0;
            if (!node_read(node + kNodeLink, &next, 4) || !node_read(node + kNodeParent, &parent, 4) || parent == 0) return;
            if (next != 0 && next != parent + kNodeChildren) {
                node = next - kNodeLink;
                break;
            }
            node = parent;
        }
    }
}

bool node_place(std::uint32_t node, float out[3]) {
    std::uint32_t flags = 0;
    if (node == 0 || !node_read(node + kNodeFlags, &flags, 4) || (flags & 0x800u) != 0) return false;
    return node_read(node + kNodeAbsPos, out, 12) && std::isfinite(out[0] + out[1] + out[2]);
}

SkelSlot* skel_slot(std::uint32_t enemy) {
    SkelSlot* free_slot = nullptr;
    for (SkelSlot& s : g_skel) {
        if (s.enemy == enemy) return &s;
        if (free_slot == nullptr && (s.enemy == 0 || g_skel_frame - s.seen > 600)) free_slot = &s;
    }
    if (free_slot == nullptr) return nullptr;
    *free_slot = SkelSlot{};
    free_slot->enemy = enemy;
    return free_slot;
}
}  // namespace

AimReach aim_reach(bool web) {
    const AimRule& r = web ? kWebRule : kPunchRule;
    return AimReach{r.cone, r.max_dist, r.radius};
}
int combat_target_id() {
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    if (!is_player(player, 0x7c, 0x2d7934)) return -1;
    const std::uint32_t k = rd(player + 0x164);
    return k != 0 ? static_cast<int>(rd(k + 0x80)) : -1;
}

int enemy_skeletons(EnemyJoints* out, int most, float reach) {
    g_skel_frame++;
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    if (out == nullptr || most <= 0 || !is_player(player, 0x7c, 0x2d7934)) return -1;
    float pts[kMaxEnemies][3];
    std::uint32_t who[kMaxEnemies];
    const int n = read_enemies(player, pts, who);
    if (n < 0) return -1;
    float him[3];
    if (!place_of(player, him)) return -1;
    const int target = combat_target_id();
    // the target first (if near), then the nearest within reach
    struct Cand {
        float far;
        int i;
    } cand[kMaxEnemies];
    int k = 0;
    for (int i = 0; i < n; i++) {
        const float dx = pts[i][0] - him[0], dy = pts[i][1] - him[1], dz = pts[i][2] - 100.0f - him[2];
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        const bool is_target = static_cast<int>(rd(who[i] + 0x18)) == target;
        if (!(d <= reach) && !(is_target && d <= 3.0f * reach)) continue;
        cand[k++] = Cand{is_target ? -1.0f : d, i};
    }
    std::sort(cand, cand + k, [](const Cand& a, const Cand& b) { return a.far < b.far; });
    int searches = 0, m = 0;
    for (int q = 0; q < k && m < most; q++) {
        const std::uint32_t e = who[cand[q].i];
        EnemyJoints& o = out[m++];
        o = EnemyJoints{};
        o.id = static_cast<int>(rd(e + 0x18));
        o.type = static_cast<int>(rd(e + 0x490));
        o.air = rd8(e + 0x31c) != 0;
        o.target = o.id == target;
        place_of(e, o.feet);
        SkelSlot* s = skel_slot(e);
        if (s == nullptr) continue;
        s->seen = g_skel_frame;
        const std::uint32_t root = rd(e + kModelRoot);
        if (root != s->root) {
            s->root = root;
            std::fill(s->node, s->node + kJoints, 0u);
            s->searched = -1000;
            s->tried = false;
        }
        if (root == 0 || (root & 3u) != 0) continue;
        if (s->node[kJHead] != 0 && g_skel_frame - s->checked >= 72) {
            s->checked = g_skel_frame;
            if (body_joint_of(s->node[kJHead]) != kJHead) std::fill(s->node, s->node + kJoints, 0u);
        }
        if ((s->node[kJHead] == 0 || s->node[kJPelvis] == 0) && g_skel_frame - s->searched >= 72 && searches < 1) {
            searches++;
            s->searched = s->checked = g_skel_frame;
            find_body_joints(root, s->node);
            g_skel_st.searches++;
            const bool got = s->node[kJHead] != 0 && s->node[kJPelvis] != 0;
            g_skel_st.found += got ? 1 : 0;
            if (!got) g_skel_st.failed++;
            if (!s->tried) {
                int named = 0;
                for (std::uint32_t nd : s->node) named += nd != 0 ? 1 : 0;
                TVR_LOG_LIMITED(6, kInfo, "vr: 1.0.1 combat: enemy %d (type %d) model 0x%08x: %d of %d body joints found%s", o.id,
                                o.type, root, named, kJoints, got ? "" : " (his body from his place)");
            }
            s->tried = true;
        }
        int got = 0;
        for (int j = 0; j < kJoints; j++) {
            o.ok[j] = node_place(s->node[j], o.joint[j]);
            got += o.ok[j] ? 1 : 0;
        }
        g_skel_st.reads += got;
        o.from_joints = o.ok[kJHead] && o.ok[kJPelvis];
    }
    return m;
}

SkeletonStats take_skeleton_stats() {
    const SkeletonStats s = g_skel_st;
    g_skel_st = SkeletonStats{};
    return s;
}

void sense_warn_watch(bool on) {
    g_warn_on.store(on, std::memory_order_relaxed);
    if (!on) g_warn_n = 0;
}

int take_sense_warns(SenseWarn* out, int most) {
    const int n = std::min(g_warn_n, most);
    for (int i = 0; i < n; i++) out[i] = g_warns[i];
    g_warn_n = 0;
    return n;
}

int hit_enemy_last(long& count) { return count = g_hit_count, g_hit_last; }

int take_hit_enemies(int* ids, int most) {
    const int n = std::min(g_hit_id_n, most);
    for (int i = 0; i < n; i++) ids[i] = g_hit_ids[i];
    g_hit_id_n = 0;
    return n;
}

// ---- 1.0.1 (item 51 c; combat_moves.h circle_bonus): a strike circle met: the game's own blow on him, then a share of it
// again off his health (his fighter part +0x164, its guarded health at +0x14/+0x18/+0x1c as his own: health_beat.h), never
// his last bit (the game's own blow ends him). Written between the game's steps (the frame's thread runs them), with the key
// the game left there, only when it reads back right.
namespace {
struct BonusAsk {
    bool on = false;
    std::uint32_t enemy = 0;
    int id = -1;
    float before = 0;
    double until = 0;
};
BonusAsk g_bonus;
CircleBonusStats g_bonus_st;

std::uint32_t enemy_by_id(int id) {
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    if (!is_player(player, 0x7c, 0x2d7934)) return 0;
    float pts[kMaxEnemies][3];
    std::uint32_t who[kMaxEnemies];
    const int n = read_enemies(player, pts, who);
    for (int i = 0; i < n; i++) {
        if (static_cast<int>(rd(who[i] + 0x18)) == id) return who[i];
    }
    return 0;
}

bool enemy_health(std::uint32_t enemy, float& h) {
    const std::uint32_t k = is_object(enemy) ? rd(enemy + 0x164) : 0;
    return is_object(k) && health_beat::decode(rd(k + 0x14), rd(k + 0x18), rd(k + 0x1c), h) && h > 0.0f;
}

// A boss: his hurt (vtable +0x30) is one of the bosses' own (Ghidra, cfx session 83; each the slot of one vtable in the file:
// 0x12fec30, 0x12ff640, 0x12ff880, 0x1303fd0; the common enemies' 0x314b40). Item 51 h: his phases and scripted moments are the
// game's: no strike circle, no more damage on him.
bool enemy_boss(std::uint32_t e) {
    for (std::uint32_t fn : {0x3ecf60u, 0x3ed25cu, 0x3ed8c4u, 0x5731d4u}) {
        if (is_player(e, 0x30, fn)) return true;
    }
    return false;
}
}  // namespace

int foe_states(FoeSeen* out, int most, float reach) {  // 1.0.1 (item 99)
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    if (out == nullptr || most <= 0 || !is_player(player, 0x7c, 0x2d7934)) return -1;
    float pts[kMaxEnemies][3], him[3];
    std::uint32_t who[kMaxEnemies];
    const int n = read_enemies(player, pts, who, true);
    if (n < 0 || !place_of(player, him)) return -1;
    const int target = combat_target_id();
    float far[kMaxEnemies];
    int k = 0;
    for (int i = 0; i < n; i++) {
        FoeSeen f;
        const std::uint32_t e = who[i];
        if (!place_of(e, f.at)) continue;
        const float dx = f.at[0] - him[0], dy = f.at[1] - him[1], dz = f.at[2] - him[2];
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!(d <= reach)) continue;
        if (!enemy_health(e, f.health)) continue;  // (his life gone: no sign on him)
        f.id = static_cast<int>(rd(e + 0x18));
        f.type = static_cast<int>(rd(e + 0x1c));
        f.type2 = static_cast<int>(rd(e + 0x490));
        f.flags = rd(e + 0x2fc);
        f.avoid = static_cast<int>(rd(e + 0x3bc));
        f.up_in = (f.flags & 2u) != 0 ? static_cast<int>(rd(e + 0x3b4)) : 0;
        f.air = rd8(e + 0x31c) != 0;
        f.weapon = rd8(e + 0x2f4) != 0, f.guards = rd8(e + 0x3d9) != 0, f.armed = rd8(e + 0x344) != 0;
        f.guard = static_cast<int>(rd(e + 0x3dc)), f.weapon_ms = static_cast<int>(rd(e + 0x2f0));
        f.target = f.id == target;
        f.pickable = (rd(e + 0x14c) & 0xc0u) == 0xc0u && (f.flags & 2u) == 0;
        int at = k < most ? k : most;
        while (at > 0 && far[at - 1] > d) at--;
        if (at >= most) continue;
        for (int j = std::min(k, most - 1); j > at; j--) out[j] = out[j - 1], far[j] = far[j - 1];
        out[at] = f, far[at] = d;
        k = std::min(k + 1, most);
    }
    return k;
}
bool combat_enemy_boss(int enemy_id) {
    const std::uint32_t e = enemy_by_id(enemy_id);
    return e != 0 && enemy_boss(e);
}

bool combat_enemy_health(int enemy_id, float& health) {
    const std::uint32_t e = enemy_by_id(enemy_id);
    return e != 0 && enemy_health(e, health);
}

void circle_bonus_ask(int enemy_id, float share, double now, float before) {
    g_bonus_st.asked++;
    const std::uint32_t e = enemy_by_id(enemy_id);
    float h = 0;
    if (e != 0 && enemy_boss(e)) {  // (never: no circle opens on a boss)
        g_bonus.on = false;
        return;
    }
    if (before > 0 && e != 0) {
        h = before;
    } else if (e == 0 || !enemy_health(e, h)) {
        g_bonus_st.unread++;
        TVR_LOG_LIMITED(4, kWarn, "vr: 1.0.1 combat: a strike circle met, enemy %d's health not read: no more damage", enemy_id);
        g_bonus.on = false;
        return;
    }
    g_bonus = BonusAsk{true, e, enemy_id, h, now + moves::kBonusWait};
    g_bonus_st.share = share;
}

void circle_bonus_step(double now) {
    if (!g_bonus.on) return;
    float h = 0;
    const bool read = enemy_health(g_bonus.enemy, h) && static_cast<int>(rd(g_bonus.enemy + 0x18)) == g_bonus.id;
    if (read && h < g_bonus.before) {
        const float to = moves::circle_bonus(g_bonus.before, h, g_bonus_st.share);
        const std::uint32_t k = rd(g_bonus.enemy + 0x164);
        const std::uint32_t key = rd(k + 0x18);
        std::uint32_t w4 = 0, wk = 0, wc = 0;
        health_beat::encode(to, key, w4, wk, wc);
        auto* p4 = guest_ptr<std::uint32_t>(k + 0x14);
        auto* pc = guest_ptr<std::uint32_t>(k + 0x1c);
        if (to < h && p4 != nullptr && pc != nullptr && wk == key) {
            *p4 = w4;
            *pc = wc;
            float back = -1;
            const bool ok = enemy_health(g_bonus.enemy, back) && std::fabs(back - to) < 1e-3f;
            g_bonus_st.given += ok ? 1 : 0;
            g_bonus_st.last_before = g_bonus.before;
            g_bonus_st.last_after = h;
            g_bonus_st.last_new = to;
            TVR_LOG_LIMITED(12, kInfo, "vr: 1.0.1 combat: strike circle: enemy %d health %.1f -> %.1f by the game's blow, -> %.1f with "
                            "the circle's (%s)", g_bonus.id, g_bonus.before, h, to, ok ? "read back" : "NOT read back");
        }
        g_bonus.on = false;
        return;
    }
    if (now >= g_bonus.until || !read) {
        g_bonus_st.no_blow++;
        g_bonus.on = false;
    }
}

CircleBonusStats take_circle_bonus_stats() {
    const CircleBonusStats s = g_bonus_st;
    g_bonus_st.asked = g_bonus_st.given = g_bonus_st.unread = g_bonus_st.no_blow = 0;
    return s;
}

QteSeen hud_qte() {
    QteSeen q;
    const auto word = [](std::uint32_t a) -> std::uint32_t {
        const std::uint32_t* p = a != 0 ? guest_ptr<const std::uint32_t>(a) : nullptr;
        return p != nullptr ? *p : 0;
    };
    const std::uint32_t pad = word(0x1350bb8 + kBias);
    const std::int16_t* kind = pad != 0 ? guest_ptr<const std::int16_t>(pad + 0x234) : nullptr;
    if (kind == nullptr || (*kind != kQteSwipe && *kind != kQteSwipes)) return q;
    const std::uint32_t mgr = word(0x134fa98 + kBias);
    const std::uint32_t list = mgr != 0 ? word(mgr) : 0;
    const std::uint32_t arrow = list != 0 ? word(list + (*kind == kQteSwipe ? 27u : 33u) * 4u) : 0;
    const std::uint8_t* shown = arrow != 0 ? guest_ptr<const std::uint8_t>(arrow + 0x2c) : nullptr;
    if (shown == nullptr || *shown == 0) return q;
    q.swipe = *kind;
    q.over = shown[2] != 0 || shown[3] != 0 || shown[4] != 0;  // (1.0.1: +0x2e answered, +0x2f failed, +0x30 over)
    const std::int32_t side = static_cast<std::int32_t>(word(arrow + 0x4c));
    if (side >= kQteDown && side <= kQteLeft) q.side = side;
    q.clock = word(arrow + 0x40);  // (1.0.1, item 60)
    return q;
}

bool hud_a_prompt(bool& finisher) {
    const std::uint32_t shown = hud_a_buttons();
    finisher = (shown & (1u << 18)) != 0;
    return shown != 0;
}

// ---- 0.6.6 (session 36, qte): the tap circles, pull bars and shoot bar up now (qte.h TapSeen). READS ONLY, no hook.
namespace {

std::uint32_t tap_word(std::uint32_t a) {
    const std::uint32_t* p = a != 0 ? guest_ptr<const std::uint32_t>(a) : nullptr;
    return p != nullptr ? *p : 0;
}
std::int32_t tap_int(std::uint32_t a) { return static_cast<std::int32_t>(tap_word(a)); }
std::uint8_t tap_byte(std::uint32_t a) {
    const std::uint8_t* p = a != 0 ? guest_ptr<const std::uint8_t>(a) : nullptr;
    return p != nullptr ? *p : 0;
}
float tap_float(std::uint32_t a) {
    const float* p = a != 0 ? guest_ptr<const float>(a) : nullptr;
    return p != nullptr ? *p : std::nanf("");
}

// A gameswf handle (9 words, e.g. widget 30 +0x88): its character as the resolver's fast path has it (0xf82b54: [h+8],
// its proxy [h+4] alive at +2, the character's +0x9c not 0); 0 where only the slow path (which writes) would find it.
std::uint32_t tap_char(std::uint32_t handle) {
    const std::uint32_t proxy = tap_word(handle + 4), ch = tap_word(handle + 8);
    if (ch == 0 || proxy == 0 || tap_byte(proxy + 2) == 0) return 0;
    const std::uint16_t* refs = guest_ptr<const std::uint16_t>(ch + 0x9c);
    return refs != nullptr && *refs != 0 ? ch : 0;
}

// Its animation's frame as the circle's touch reads it (0xf8376c: vt+0x154). The sprites' (vtables 0x1333960, 0x1335ec8)
// is 0xf20a90 `mov r3,#320; ldrsh r0,[r0,r3]; bx lr`: the int16 at +0x140. Any other getter: -1 (not read).
int tap_frame(std::uint32_t handle) {
    const std::uint32_t ch = tap_char(handle);
    if (ch == 0) return -1;
    const std::uint32_t vt = tap_word(ch);
    if (vt == 0 || tap_word(vt + 0x154) != 0xf20a90 + kBias) return -1;
    const std::int16_t* f = guest_ptr<const std::int16_t>(ch + 0x140);
    return f != nullptr && *f >= 0 ? *f : -1;
}

// The x the pad's L1/R1 measures a tap-group circle by (0x3d328c: 0xf84ddc of "<name>.QTE_circleM" = the cached world
// matrix +0x80 of 0xfd7cfc, its x word +0x88): the parent of the circle's animation character (+0x48, its proxy +0x44).
// NaN where it or one above it waits to be recomputed (+0xa1: 0xfd7cfc would recompute it).
float tap_circle_world_x(std::uint32_t anim_handle) {
    const std::uint32_t ch = tap_char(anim_handle);
    if (ch == 0) return std::nanf("");
    const std::uint32_t proxy = tap_word(ch + 0x44), clip = tap_word(ch + 0x48);
    if (clip == 0 || proxy == 0 || tap_byte(proxy + 2) == 0) return std::nanf("");
    std::uint32_t p = clip;
    for (int depth = 0; p != 0 && depth < 12; depth++) {
        if (tap_byte(p + 0xa1) != 0) return std::nanf("");
        const std::uint32_t up = tap_word(p + 0x48), up_proxy = tap_word(p + 0x44);
        p = up != 0 && up_proxy != 0 && tap_byte(up_proxy + 2) != 0 ? up : 0;
    }
    return tap_float(clip + 0x88);
}

// The screen the game measures against (0x3b4320 / 0x3d328c: [0x1350430] -> +0x30c -> +4 -> +0x2c width, +0x30 height).
bool tap_screen(int& w, int& h) {
    const std::uint32_t obj = tap_word(0x1350430 + kBias);
    const std::uint32_t r1 = obj != 0 ? tap_word(obj + 0x30c) : 0;
    const std::uint32_t r2 = r1 != 0 ? tap_word(r1 + 4) : 0;
    w = r2 != 0 ? tap_int(r2 + 0x2c) : 0;
    h = r2 != 0 ? tap_int(r2 + 0x30) : 0;
    if (w < h) std::swap(w, h);
    return w >= 64 && w <= 16384 && h >= 64;
}

// One circle (widget 30, 31, a tap-group circle): its animation handle and its labels (level1 at `levels`, then level2,
// level3, level4: the window is level2 .. level4).
void tap_circle(std::uint32_t w, std::uint32_t anim, std::uint32_t levels, std::uint32_t id, TapTarget& t) {
    t.due = true;
    t.id = id;
    t.frame = tap_frame(w + anim);
    const int open = tap_int(w + levels + 4), close = tap_int(w + levels + 0xc);
    if (open > 0 && open < 1000 && close > open && close < 1000) {
        t.open = open;
        t.close = close;
    }
}

std::atomic<int> g_tap_group_logs{0};

}  // namespace

TapSeen hud_taps() {
    TapSeen q;
    const std::uint32_t mgr = tap_word(0x134fa98 + kBias);
    const std::uint32_t list = mgr != 0 ? tap_word(mgr) : 0;
    if (list == 0) return q;
    const auto shown = [&](int i) -> std::uint32_t {
        const std::uint32_t w = tap_word(list + 4u * static_cast<std::uint32_t>(i));
        return w != 0 && tap_byte(w + 0x2c) != 0 ? w : 0;
    };
    // widget 31 (QTE_17): both circles; zone +0x3c the left ("QTE_16_0", animation +0xb8), +0x40 the right ("QTE_16_2",
    // +0xdc); a zone touched is switched off (+0x11 = 0, 0x552d24); labels from +0x160
    if (const std::uint32_t w = shown(31)) {
        q.kind = kTapBoth;
        q.done = tap_byte(w + 0x2e) != 0;
        q.failed = tap_byte(w + 0x2f) != 0;
        const bool live = !q.done && !q.failed && tap_byte(w + 0x30) == 0;
        for (int s = 0; s < 2; s++) {
            const std::uint32_t zone = tap_word(w + (s == 0 ? 0x3cu : 0x40u));
            if (!live || zone == 0 || tap_byte(zone + 0x11) == 0) continue;
            tap_circle(w, s == 0 ? 0xb8u : 0xdcu, 0x160, w + 1u + static_cast<std::uint32_t>(s), q.side[s]);
            q.side[s].x = s == 0 ? 296.0f : 856.0f;  // (the SWF: QTE_16 at 576, its circles at -280 and +280)
        }
        return q;
    }
    // widget 30 (QTE_16): one circle at a time, +0xd4 odd the left one (0x5542dc, 0x553f18); labels from +0xe4
    if (const std::uint32_t w = shown(30)) {
        q.kind = kTapTurns;
        q.done = tap_byte(w + 0x2e) != 0;
        q.failed = tap_byte(w + 0x2f) != 0;
        const std::int32_t turn = tap_int(w + 0xd4);
        const int s = (turn & 1) != 0 ? 0 : 1;
        if (!q.done && !q.failed && tap_byte(w + 0x30) == 0 && turn > 0) {
            tap_circle(w, 0x88, 0xe4, w + 1u + 2u * static_cast<std::uint32_t>(turn), q.side[s]);
            q.side[s].x = s == 0 ? 296.0f : 856.0f;
        }
        return q;
    }
    // widget 25 (QTE_13): the pull bars, +0x4c the left (zone +0x3c "UpClick", L1), +0x50 the right; 10 a press, 100 full
    if (const std::uint32_t w = shown(25)) {
        q.kind = kTapPull;
        q.done = tap_byte(w + 0x2e) != 0;
        const bool live = !q.done && tap_byte(w + 0x30) == 0;
        for (int s = 0; s < 2; s++) {
            const std::int32_t bar = tap_int(w + (s == 0 ? 0x4cu : 0x50u));
            q.side[s].due = live && bar < 100;
            q.side[s].bar = bar;
            q.side[s].id = w + 1u + static_cast<std::uint32_t>(s);
            q.side[s].x = s == 0 ? 0.0f : 1136.0f;
        }
        return q;
    }
    // widget 15 (the tap group): its circles +0x78 .. +0x7c in the order they come, each placed at the table +0x40 (x) by
    // the order +0x84 (0x55e740); a pad's L1 takes the first one shown whose x is left of the screen's middle, R1 the
    // first one right of it (0x3d328c), answered or not: one answered and still shown blocks its side until it goes
    if (const std::uint32_t w = shown(15)) {
        q.kind = kTapGroup;
        q.done = tap_byte(w + 0x9c) != 0;
        q.failed = tap_byte(w + 0x9d) != 0;
        const bool live = !q.done && !q.failed && tap_byte(w + 0x9e) == 0;
        const std::uint32_t begin = tap_word(w + 0x78), end = tap_word(w + 0x7c);
        const std::uint32_t order = tap_word(w + 0x84), order_end = tap_word(w + 0x88);
        if (begin == 0 || end < begin || end - begin > 7 * 4) return q;
        int sw = 0, sh = 0;
        const bool screen = tap_screen(sw, sh);
        const float half = static_cast<float>(sw / 2);
        bool blocked[2] = {false, false};
        const int n = static_cast<int>((end - begin) / 4);
        for (int i = 0; i < n; i++) {
            const std::uint32_t c = tap_word(begin + 4u * static_cast<std::uint32_t>(i));
            if (c == 0 || tap_byte(c + 0x2c) == 0) continue;
            float stage_x = -1;
            if (order != 0 && order_end >= order + 4u * static_cast<std::uint32_t>(i + 1)) {
                const std::int32_t at = tap_int(order + 4u * static_cast<std::uint32_t>(i));
                if (at >= 0 && at < 6) stage_x = static_cast<float>(tap_int(w + 0x40 + 4u * static_cast<std::uint32_t>(at)));
            }
            // the game's own measure where it can be read; else the stage's x on the screen (the stage fitted to it)
            const float world = tap_circle_world_x(c + 0x88);
            float x = world;
            if (!std::isfinite(x) && screen && stage_x >= 0) {
                const float sc = std::min(static_cast<float>(sw) / 1136.0f, static_cast<float>(sh) / 640.0f);
                const float inner = tap_int(c + 0x34) == 9 ? 1.0f : 0.0f;  // (QTE_9_n: its circle at (1, 1) inside)
                x = (stage_x + inner) * sc + (static_cast<float>(sw) - 1136.0f * sc) * 0.5f;
            }
            int s = 0;
            if (screen && std::isfinite(x)) s = half > x ? 0 : 1;  // (0x3d3b9c: L1 takes it when half > x)
            else s = stage_x >= 0 && stage_x >= kTapStageMiddle ? 1 : 0;
            if (g_tap_group_logs.load(std::memory_order_relaxed) < 24) {
                g_tap_group_logs.fetch_add(1, std::memory_order_relaxed);
                LOGI("qte: tap group circle %d: stage x %.0f, the game's world x %.1f, screen %dx%d -> %s", i, stage_x, world, sw, sh,
                     s == 0 ? "L1" : "R1");
            }
            TapTarget& t = q.side[s];
            if (t.due) continue;  // (that side's first one waiting is found)
            const bool answered = tap_byte(c + 0x2e) != 0 || tap_byte(c + 0x2f) != 0 || tap_byte(c + 0x30) != 0;
            if (answered) {
                blocked[s] = true;
                continue;
            }
            if (!live) continue;
            tap_circle(c, 0x88, 0xe4, c, t);
            t.busy = blocked[s];
            t.x = stage_x;
        }
        return q;
    }
    // widget 24 (QTE_11): the shoot bar; A presses its button (0x3b32e8: [w+0x114]); answered +0x3c; the marker's x (handle
    // +0x68: the local matrix [char+0x54], x +8, as 0xf84fcc) in the blue from +0x108 to +0x10c (0x5629ac)
    if (const std::uint32_t w = shown(24)) {
        q.kind = kTapShoot;
        q.done = tap_byte(w + 0x2e) != 0;
        q.failed = tap_byte(w + 0x2f) != 0;
        q.side[0].due = tap_byte(w + 0x3c) == 0 && !q.done && !q.failed;
        q.side[0].id = w;
        const std::uint32_t ch = tap_char(w + 0x68);
        const std::uint32_t m = ch != 0 ? tap_word(ch + 0x54) : 0;
        const float x = m != 0 ? tap_float(m + 8) : std::nanf("");
        q.shoot_in = std::isfinite(x) && x >= static_cast<float>(tap_int(w + 0x108)) && x <= static_cast<float>(tap_int(w + 0x10c));
        return q;
    }
    return q;
}

int hud_tap_fast(int& gauge) {
    gauge = 0;
    return tap_fast_widget([](std::uint32_t a) { return tap_word(a); }, [](std::uint32_t a) { return tap_byte(a); }, kBias, &gauge);
}

bool player_health(float& health, std::uint32_t& owner) {
    const std::uint32_t player = rd(kPlayerPtr + kBias);
    const std::uint32_t k = player != 0 ? rd(player + 0x164) : 0;
    owner = player;
    return k != 0 && health_beat::decode(rd(k + 0x14), rd(k + 0x18), rd(k + 0x1c), health);
}

bool boss_sign_at(std::int32_t id, float at[3]) {
    if (id == -1 || !place_of(object_by_id(id), at)) return false;
    at[2] += 130.0f;
    return true;
}

PadAsks pad_asks() {
    return read_pad_asks(
        [](std::uint32_t a, std::uint32_t& out) {
            const std::uint32_t* p = guest_ptr<const std::uint32_t>(a);
            if (p == nullptr) return false;
            out = *p;
            return true;
        },
        [](std::uint32_t a, std::uint8_t& out) {
            const std::uint8_t* p = guest_ptr<const std::uint8_t>(a);
            if (p == nullptr) return false;
            out = *p;
            return true;
        },
        kBias);
}

bool game_screen(char (&out)[48]) {
    out[0] = 0;
    const std::uint32_t pad = rd(0x1350bb8 + kBias);
    const std::uint32_t text = pad != 0 ? rd(pad + 0xbc) : 0;
    const char* first = text != 0 ? guest_ptr<const char>(text) : nullptr;
    const char* last = text != 0 ? guest_ptr<const char>(text + sizeof out) : nullptr;
    if (first == nullptr || last == nullptr) return false;
    std::size_t n = 0;
    for (; n + 1 < sizeof out && first[n] >= 32 && first[n] < 127; n++) out[n] = first[n];
    out[n] = 0;
    return n > 0;
}

GameEvents take_game_events() {
    GameEvents e;
    e.hits_given = g_hits_given.exchange(0, std::memory_order_relaxed);
    e.hits_taken = g_hits_taken.exchange(0, std::memory_order_relaxed);
    e.spider_sense = g_spider_sense.exchange(0, std::memory_order_relaxed);
    e.landings = g_landings.exchange(0, std::memory_order_relaxed);
    e.swing_webs = g_swing_webs.exchange(0, std::memory_order_relaxed);
    e.shots[0] = g_shots[0].exchange(0, std::memory_order_relaxed);
    e.shots[1] = g_shots[1].exchange(0, std::memory_order_relaxed);
    e.heavy_punches = g_heavy.exchange(0, std::memory_order_relaxed);
    e.steps = g_steps.exchange(0, std::memory_order_relaxed);
    e.counters = g_counters.exchange(0, std::memory_order_relaxed);
    e.web_sounds_left_out = g_web_sounds_left_out.exchange(0, std::memory_order_relaxed);  // 0.6.10
    for (int h = 0; h < 2; h++) e.web_balls[h] = g_wd.balls[h].exchange(0, std::memory_order_relaxed);  // 0.6.9
    e.aimed_id = g_aimed_id.exchange(-1, std::memory_order_relaxed);
    e.aimed_kind = g_aimed_kind.exchange(0, std::memory_order_relaxed);
    e.aimed_hand = g_aimed_hand.exchange(-1, std::memory_order_relaxed);
    e.web_fired = e.swing_webs > 0 || e.shots[0] > 0 || e.shots[1] > 0;
    if (g_threat.sense_new) {
        e.sense_way = true;
        std::copy(g_threat.sense, g_threat.sense + 3, e.sense_from);
    }
    if (g_threat.taken_new) {
        e.taken_way = true;
        std::copy(g_threat.taken, g_threat.taken + 3, e.taken_from);
    }
    g_threat.sense_new = g_threat.taken_new = false;
    return e;
}

void threat_watch(bool on) { g_threat_on.store(on, std::memory_order_relaxed); }

void web_sound_copies(bool on, bool fight) {  // 0.6.10 (web_sound.h)
    g_web_sound_copies.store(on, std::memory_order_relaxed);
    g_shot_copies.store(on && !fight, std::memory_order_relaxed);  // 1.0.4
}
void web_sound_zip(double now, bool fight) {  // 1.0.3
    web_sound::ZipCopies z;
    z.zipped(now, fight);
    g_zip_copies.store(z.until, std::memory_order_relaxed);
}
void web_sound_fight() { g_zip_copies.store(-1, std::memory_order_relaxed); }
int web_door(WebDoor* out, int most) {
    std::lock_guard<std::mutex> lock(g_door_m);
    const int n = std::min(g_door_n, most);
    std::copy(g_door, g_door + n, out);
    g_door_n = 0;
    return n;
}

void event_feel_watch(bool on) {  // (1.0.1: and the crime alerts' flag: the hook reads while either is on)
    g_feel_on.store(on, std::memory_order_relaxed);
    g_event_on.store(on || g_crime_on.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

void crime_watch(bool on) {  // 1.0.1 (item 23; the same thread as event_feel_watch: the frame's)
    g_crime_on.store(on, std::memory_order_relaxed);
    g_event_on.store(on || g_feel_on.load(std::memory_order_relaxed), std::memory_order_relaxed);
}


int take_crimes() { return g_crime_seen.exchange(0, std::memory_order_acquire); }


EventFeelSeen take_event_feel() {
    EventFeelSeen s;
    for (int i = 0; i < kEventFeelNames; i++) s.seen[i] = g_event_seen[i].exchange(0, std::memory_order_acquire);
    s.blasts_placed = g_blast_placed.exchange(0, std::memory_order_acquire);
    if (s.blasts_placed > 0) {  // (the last placed: two in one frame on two threads may mix, each a blast's way)
        for (int k = 0; k < 3; k++) s.blast_way[k] = g_blast_way[k].load(std::memory_order_relaxed);
        s.blast_dist = g_blast_dist.load(std::memory_order_relaxed);
    }
    s.runs = g_event_runs.exchange(0, std::memory_order_relaxed);
    return s;
}

void set_game_code_fast(bool on) {
    g_ui_on.store(on, std::memory_order_relaxed);
    // 1.0.1 (fight): called before each game step: the step before it closed (a search running on another thread now: it goes
    // into the next step)
    if (g_ui_busy.exchange(true, std::memory_order_acquire)) return;
    const long asks = g_ui_step.asks;
    const long long ns = g_ui_step.ns;
    g_ui_step.asks = 0;
    g_ui_step.ns = 0;
    g_ui_step.pairs.clear();
    g_ui_shared.clear();  // 1.0.1 (perf87)
    g_ui_busy.store(false, std::memory_order_release);
    g_storm.steps.fetch_add(1, std::memory_order_relaxed);
    g_storm.ns.fetch_add(ns, std::memory_order_relaxed);
    if (asks > kStormAsks) {
        g_storm.storm_steps.fetch_add(1, std::memory_order_relaxed);
        g_storm.storm_asks.fetch_add(asks, std::memory_order_relaxed);
        g_storm.storm_ns.fetch_add(ns, std::memory_order_relaxed);
    }
    if (ns > g_storm.most_ns.load(std::memory_order_relaxed)) {
        g_storm.most_ns.store(ns, std::memory_order_relaxed);
        g_storm.most_asks.store(asks, std::memory_order_relaxed);
    }
}

namespace {
int ui_proven() {  // (read without the busy flag: a count for the log)
    int n = 0;
    for (int i = 0; i < ui_search::IsCache::kSize; i++)
        if (g_ui_scratch.is.learned[i] && g_ui_scratch.is.proven[i] >= ui_search::IsCache::kProven) n++;
    return n;
}
}  // namespace

void ui_search_report(bool on, long steps) {
    const long calls = g_ui.calls.exchange(0, std::memory_order_relaxed);
    const long native = g_ui.native.exchange(0, std::memory_order_relaxed);
    const long checks = g_ui.checks.exchange(0, std::memory_order_relaxed);
    const long busy = g_ui.busy.exchange(0, std::memory_order_relaxed);
    const long walked = g_ui.walked.exchange(0, std::memory_order_relaxed);
    const long pushed = g_ui.pushed.exchange(0, std::memory_order_relaxed);
    long left[ui_search::kOutcomes];
    for (int i = 0; i < ui_search::kOutcomes; i++) left[i] = g_ui.left[i].exchange(0, std::memory_order_relaxed);
    const double native_ms = static_cast<double>(g_ui.native_ns.exchange(0, std::memory_order_relaxed)) / 1e6;
    const double check_native_ms = static_cast<double>(g_ui.check_native_ns.exchange(0, std::memory_order_relaxed)) / 1e6;
    const double check_game_ms = static_cast<double>(g_ui.check_game_ns.exchange(0, std::memory_order_relaxed)) / 1e6;
    // 1.0.1 (fight, item 45): the storm's cost a step (1.0.0's logs: 7.3 ms a step in the storm's fights, 12.8 at most)
    const long st_steps = g_storm.steps.exchange(0, std::memory_order_relaxed);
    const long st_storm = g_storm.storm_steps.exchange(0, std::memory_order_relaxed);
    const long st_storm_asks = g_storm.storm_asks.exchange(0, std::memory_order_relaxed);
    const long st_most_asks = g_storm.most_asks.exchange(0, std::memory_order_relaxed);
    const long st_repeats = g_storm.repeats.exchange(0, std::memory_order_relaxed);
    const long st_root = g_storm.from_root.exchange(0, std::memory_order_relaxed);
    const long st_done = g_storm.done.exchange(0, std::memory_order_relaxed);
    const long st_runtime = g_storm.runtime_asks.exchange(0, std::memory_order_relaxed);
    const long st_shared = g_storm.shared.exchange(0, std::memory_order_relaxed);
    const long st_parent = g_storm.parent_walks.exchange(0, std::memory_order_relaxed);
    const double st_ms = static_cast<double>(g_storm.ns.exchange(0, std::memory_order_relaxed)) / 1e6;
    const double st_storm_ms = static_cast<double>(g_storm.storm_ns.exchange(0, std::memory_order_relaxed)) / 1e6;
    const double st_most_ms = static_cast<double>(g_storm.most_ns.exchange(0, std::memory_order_relaxed)) / 1e6;
    if (!on && calls == 0) return;  // (off: one line when it is turned off, then nothing)
    // the game's own time for the searches the port answered: from the checks (the same searches run both ways)
    const double ratio = check_native_ms > 0 ? check_game_ms / check_native_ms : 0.0;
    const double saved_ms = native_ms * ratio - native_ms;
    LOGI("vr: Faster game code over 10 s (%s): the UI's search asked %ld times; answered by the port %ld (%.2f ms in all, %ld "
         "entries walked, %ld pushed; the game's own code takes %.1fx as long by %ld checks: about %.1f ms saved, %.2f ms a "
         "step over %ld steps), left to the game: an array grows %ld, an is() it cannot run %ld, an odd state %ld, another "
         "search running %ld (the last is() refused 0x%x; %d learned, %d proven); checks differing so far: %ld%s",
         on ? (g_ui_bad.load(std::memory_order_relaxed) ? "on, but the game's own since a check differed" : "on") : "off",
         calls, native, native_ms, walked, pushed, ratio, checks, saved_ms > 0 ? saved_ms : 0.0,
         saved_ms > 0 && steps > 0 ? saved_ms / static_cast<double>(steps) : 0.0, steps, left[ui_search::kGrow],
         left[ui_search::kUnknownIs], left[ui_search::kOdd],
         busy, g_ui_last_refused.load(std::memory_order_relaxed), g_ui_learned, ui_proven(), g_ui.differ.load(std::memory_order_relaxed),
         g_ui_bad.load(std::memory_order_relaxed) ? " (the game's own code from then on)" : "");
    // the paths asked most (what the game keeps looking for), when no search is running
    if (!g_ui_busy.exchange(true, std::memory_order_acquire)) {
        std::string line;
        UiPath top[8];
        std::copy(std::begin(g_ui_paths), std::end(g_ui_paths), top);
        std::sort(std::begin(top), std::end(top), [](const UiPath& a, const UiPath& b) { return a.n > b.n; });
        for (int i = 0; i < 5 && top[i].n > 0; i++) {
            char one[96];
            std::snprintf(one, sizeof one, "%s\"%s\" %ld (found %ld)", line.empty() ? "" : ", ", top[i].text, top[i].n, top[i].found);
            line += one;
        }
        for (UiPath& p : g_ui_paths) p = UiPath{};
        g_ui_busy.store(false, std::memory_order_release);
        if (!line.empty()) LOGI("vr: Faster game code: the UI paths the port answered most over 10 s: %s", line.c_str());
    }
    if (calls == 0 || st_steps == 0) return;
    std::string who;
    if (!g_ui_busy.exchange(true, std::memory_order_acquire)) {
        UiCaller top[6];
        std::copy(std::begin(g_ui_callers), std::end(g_ui_callers), top);
        std::sort(std::begin(top), std::end(top), [](const UiCaller& a, const UiCaller& b) { return a.n > b.n; });
        for (int i = 0; i < 3 && top[i].n > 0; i++) {
            char one[64];
            const bool game = top[i].at >= ui_search::kGameText + kBias && top[i].at < ui_search::kGameTextEnd + kBias;
            std::snprintf(one, sizeof one, "%s%s0x%x %ld", who.empty() ? "" : ", ", game ? "the game's " : "elsewhere ",
                          game ? top[i].at - kBias : top[i].at, top[i].n);
            who += one;
        }
        for (UiCaller& c : g_ui_callers) c = UiCaller{};
        g_ui_busy.store(false, std::memory_order_release);
    }
    LOGI("1.0.1 the fights' UI search over 10 s (item 45): %ld steps, %ld with over %ld asks (the storm: %ld asks, %.2f ms a step of the "
         "port's search; 1.0.0 measured 7.3), the most in one step %.2f ms (%ld asks), all steps %.2f ms a step; %.1f ns an entry walked "
         "(1.0.0: 45-52 in the storm); live checks %ld (at most one a second after the first); answered asks %ld: from the root %ld, the "
         "same start and path again in its step %ld; parent walks %ld; who asks: %s; the runtime's button names asked %ld times, %ld of them answered by the walk of "
         "the name before (one walk for all 18; 1.0.0: a walk each)",
         st_steps, st_storm, kStormAsks, st_storm_asks, st_storm > 0 ? st_storm_ms / static_cast<double>(st_storm) : 0.0, st_most_ms,
         st_most_asks, st_ms / static_cast<double>(st_steps), walked > 0 ? native_ms * 1e6 / static_cast<double>(walked) : 0.0, checks,
         st_done, st_root, st_repeats, st_parent, who.empty() ? "-" : who.c_str(), st_runtime, st_shared);
}

ThreatStats threat_stats() {
    const ThreatStats s = g_threat.st;
    g_threat.st = ThreatStats{};
    return s;
}

void combat_aim(const CombatAim aim[2], long frame) {
    for (int h = 0; h < 2; h++) {
        g_aim[h] = aim != nullptr ? aim[h] : CombatAim{};
        if (g_aim[h].kind != kAimPunch && g_aim[h].kind != kAimWeb) g_aim[h].kind = kAimNone;
    }
    g_aim_frame = frame;
}

CombatStats combat_stats() { return g_stats; }

void combat_speed_frame(int mode, bool x_down, bool tutorial) {
    g_cd.mode.store(std::clamp(mode, 0, 2), std::memory_order_relaxed);
    g_cd.tutorial.store(tutorial, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(g_cd.m);
    if (x_down != g_cd.x_down) {  // (0.6.10: the pad's X as the game will remember it)
        (x_down ? g_cd.x_at : g_cd.x_up) = combat_clock();
        if (!x_down) g_cd.echo_seen = false;
        g_cd.x_down = x_down;
    }
    if (mode <= 0) {
        g_cd.waiting.clear();
        g_cd.waiting.busy = false;  // 0.6.9 (no game step asks now)
    }
}

// 0.6.9 (inputs C/H): the punches dropped since the last call (each its reason), at most `most`
int take_combat_drops(combat_speed::Waiting::Drop* out, int most) {
    static long s_seen = 0;
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_cd.waiting.drop_old(combat_clock());
    if (g_cd.waiting.dropped - s_seen > 8) s_seen = g_cd.waiting.dropped - 8;
    int n = 0;
    while (s_seen < g_cd.waiting.dropped && n < most) out[n++] = g_cd.waiting.drops[s_seen++ % 8];
    s_seen = g_cd.waiting.dropped;
    return n;
}

// 0.6.10: the attack button's attacks begun since the last call (each its throw and its wait, or none), at most `most`
// 1.0.1 (item 99): a web shot now begins a web combo (web_taps.h ComboWindow)
bool web_combo_open(web_taps::ComboWindow& told) {
    std::lock_guard<std::mutex> lock(g_cd.m);
    told = g_wd.combo;
    return g_wd.combo.open(combat_clock());
}

int take_combat_begins(combat_speed::Began* out, int most) {
    static long s_seen = 0;
    std::lock_guard<std::mutex> lock(g_cd.m);
    const combat_speed::Begins& b = g_cd.begins;
    if (b.n - s_seen > 8) s_seen = b.n - 8;
    int n = 0;
    while (s_seen < b.n && n < most) out[n++] = b.list[s_seen++ % 8];
    s_seen = b.n;
    return n;
}

// ---- 1.0.1 (item 103, no_webs.h)
void set_no_webs(bool on) {
    if (g_nw.on.exchange(on, std::memory_order_relaxed) == on || !on) return;
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_wd.taps.over(combat_clock());  // (a web tap that waits is none any more)
}
void set_webs_unseen(bool on) { g_nw.unseen.store(on, std::memory_order_relaxed); }  // (item 104)
NoWebsTold take_no_webs() {
    NoWebsTold t;
    for (int i = 0; i < no_webs::kBecame; i++) t.became[i] = g_nw.became[i].exchange(0, std::memory_order_relaxed);
    for (auto& w : g_nw.wrong) t.wrong += w.exchange(0, std::memory_order_relaxed);
    t.shot = g_nw.shot.exchange(0, std::memory_order_relaxed);
    return t;
}

// ---- 0.6.9 (inputs O, web_taps.h) the web taps in a fight
void combat_web_frame(bool on, bool gesture_b, bool b_button, bool mirrored) {
    if (gesture_b || b_button) g_wd.gesture_b.store(gesture_b, std::memory_order_relaxed);  // (0.6.10: B up: as it last was)
    g_wd.mirrored.store(mirrored, std::memory_order_relaxed);
    if (g_wd.on.exchange(on, std::memory_order_relaxed) && !on) {
        std::lock_guard<std::mutex> lock(g_cd.m);
        g_wd.taps.over(combat_clock());
        g_wd.quiet.store(false, std::memory_order_relaxed);
        g_wd.taps.busy = false;
    }
}

void combat_web_tap(int hand, bool heard) {
    if (hand < 0 || hand > 1 || !g_wd.on.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_wd.taps.tap(hand, combat_clock(), heard);
}

void combat_web_held(int hand) {
    if (hand < 0 || hand > 1) return;
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_wd.taps.held(hand, combat_clock());
}

void combat_web_refused(int hand, int why) {
    if (hand < 0 || hand > 1 || why <= web_taps::kTaken || why >= web_taps::kWhys) return;
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_wd.taps.refuse(hand, why, 0);
}

bool combat_web_waits(int hand) {
    std::lock_guard<std::mutex> lock(g_cd.m);
    return hand >= 0 && hand < 2 && g_wd.taps.ask[hand].on;
}

int take_web_drops(web_taps::Taps::Drop* out, int most) {
    static long s_seen = 0;
    std::lock_guard<std::mutex> lock(g_cd.m);
    if (g_wd.taps.dropped - s_seen > 8) s_seen = g_wd.taps.dropped - 8;
    int n = 0;
    while (s_seen < g_wd.taps.dropped && n < most) out[n++] = g_wd.taps.drops[s_seen++ % 8];
    return n;
}

WebTapStats take_web_tap_stats() {
    std::lock_guard<std::mutex> lock(g_cd.m);
    web_taps::Taps& t = g_wd.taps;
    WebTapStats s;
    for (int h = 0; h < 2; h++) s.taps[h] = t.taps[h];
    s.shots = t.shots;
    s.combos = t.combos;
    s.seconds = t.seconds;
    s.kept = t.kept;
    std::copy(t.refused, t.refused + web_taps::kWhys, s.refused);
    s.wait_ms = t.wait_sum * 1000.0;
    s.wait_most_ms = t.wait_most * 1000.0;
    s.answered = g_wd.answered;
    s.swapped = g_wd.swapped;
    t.taps[0] = t.taps[1] = t.shots = t.combos = t.seconds = t.kept = 0;
    std::fill(t.refused, t.refused + web_taps::kWhys, 0L);
    t.wait_sum = t.wait_most = 0;
    g_wd.answered = g_wd.swapped = 0;
    return s;
}

// The game's own word that he is in a fight (IsMCInCombat, the checker 0x3062a8's case 0x10e): 1, 0, or -1 not read
int hud_combo() {
    const std::uint32_t mgr = tap_word(0x134fa98 + kBias), list = mgr != 0 ? tap_word(mgr) : 0, w = list != 0 ? tap_word(list) : 0;
    if (w == 0) return -1;
    return tap_byte(w + 0x2c) == 0 ? 0 : arm::kept_number(tap_word, w + 0x144);
}
int player_in_fight() {
    const std::uint32_t player = rd(0x134f4b0 + kBias);
    if (player == 0 || (player & 3u) != 0) return -1;
    const std::uint32_t* p = guest_ptr<const std::uint32_t>(player + 0x30c);
    return p != nullptr ? static_cast<int>(*p & 1u) : -1;
}

void combat_leave_frame(bool want, bool on) {
    g_leave.want = want && on;
    g_leave.on = on;
}

CombatLeave combat_leave_state() {
    CombatLeave s;
    s.may = g_leave.may;
    s.why = g_leave.why;
    s.failed = g_leave.failed;
    s.asked = g_leave.asked, s.left = g_leave.left, s.back = g_leave.back;
    return s;
}

const char* leave_why(int why) {
    switch (why) {
        case kLeaveMay: return "he may";
        case kLeaveNoFight: return "no fight";
        case kLeaveElectro: return "Electro's own fight";
        case kLeaveScript: return "the game keeps him in this one";
        case kLeaveTied: return "he is bound";
        case kLeaveNoSwing: return "the mission has taken his swing";
        case kLeaveNoCalls: return "no calls into the game this run";
        default: return "the game did not let him go";
    }
}

void web_probe_ask(int hand, bool on, const float from[3], const float way[3], const float up[3], float feet, float scale) {
    std::lock_guard<std::mutex> lock(g_probe.m);
    WebProbe::Hand& q = g_probe.hand[hand & 1];
    q.on = on;
    if (!on) return;
    for (int i = 0; i < 3; i++) q.from[i] = from[i], q.way[i] = way[i], q.up[i] = up[i];
    q.feet = feet;
    q.scale = std::max(scale, 1.0f);
}

bool web_probe_heard(int hand, float way[3], bool& there, long& id) {
    std::lock_guard<std::mutex> lock(g_probe.m);
    const WebProbe::Hand& q = g_probe.hand[hand & 1];
    if (q.id == 0) return false;
    std::copy(q.heard, q.heard + 3, way);
    there = q.there;
    id = q.id;
    return true;
}

void combat_punch_thrown(int from) {
    if (g_cd.mode.load(std::memory_order_relaxed) <= 0) return;
    const double now = combat_clock();
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_cd.waiting.push(now, from);
}

CombatSpeedStats take_combat_speed_stats() {
    std::lock_guard<std::mutex> lock(g_cd.m);
    g_cd.waiting.drop_old(combat_clock());
    CombatSpeedStats out = g_cd.st;
    out.thrown = g_cd.waiting.thrown;
    out.taken = g_cd.waiting.taken;
    out.late = g_cd.waiting.late;
    out.newer = g_cd.waiting.newer;
    out.begun = g_cd.begins.thrown;
    out.begun_none = g_cd.begins.none;
    out.late_ready = g_cd.waiting.late_ready;
    out.late_busy = g_cd.waiting.late_busy;
    g_cd.st = CombatSpeedStats{};
    g_cd.waiting.thrown = g_cd.waiting.taken = g_cd.waiting.late = g_cd.waiting.newer = 0;
    g_cd.begins.thrown = g_cd.begins.none = 0;
    g_cd.waiting.late_ready = g_cd.waiting.late_busy = 0;
    return out;
}

}  // namespace tvr
