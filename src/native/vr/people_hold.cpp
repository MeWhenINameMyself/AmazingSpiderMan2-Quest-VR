// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 65, 73): the guest half of people_hold.h. What the game does with its people is read in its code
// (work75/people92/report.md 1, 3): the byte +0x147 (active) at 0 stops an enemy's or a passer-by's own thinking, moving and animation;
// his place is +0x20 (his vtable's +0xd8 sets it), his way +0x19c, his up +0x1a8, the third +0x1b4 (0x2883d0 writes just these);
// 0x28ca70(object, ms, 1) puts his model there; [+0x168] is his animation (vtable +0x10 goes on by ms, +0x20 a clip by its name).
// Everything runs in the hook at 0x331168, once a game step, on the game's thread; the frame asks before it on the same thread.
#include "vr/people_hold.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

#include "core/crash.h"
#include "core/log.h"
#include "vr/combat_contact.h"
#include "vr/enemy_hurt.h"
#include "vr/people_bites.h"
#include "vr/people_guest.h"
#include "vr/fright.h"
#include "vr/react.h"
#include "vr/people_motion.h"
#include "vr/swing_drive.h"

namespace tvr::people_hold {
namespace {

using people::kB;
using people::object;
using people::rd;
using people::rd8;
using people::rdf;
using people::wr;
using people::wr8;
using people_motion::Body;
using quest::Quat;
using quest::Vec3;
namespace pm = people_motion;

constexpr std::uint32_t kNew = 0x1a63ac, kModel = 0x28ca70, kSetPlace = 0x266214, kRemove = 0x4192f0;
constexpr std::uint32_t kTurnOver = 0x27dac4;  // (list, id): his turn to attack is another's (the game's own hurt 0x314b40 calls it)
constexpr std::uint32_t kActive = 0x147, kTargets = 0x14c, kState = 0x2fc, kAnim = 0x168;
constexpr int kSlots = 6;
constexpr double kBumpAgain = 0.35;
constexpr const char* kEnemyAir = "combat_hurt_new_04";       // his fall (HurtData.bin, type 8): its first third is in the air
constexpr const char* kEnemyHeld = "combat_hurt_new_01";      // a flinch, again and again: he struggles
constexpr const char* kEnemyLies = "combat_hurt_liedown_loop";
constexpr const char* kCivHeld = "escape_loop";               // he runs, his feet off the ground: he kicks
constexpr const char* kCivLies = "idle_loop";
constexpr float kAirMs = 330.0f, kFallSkipMs = 900.0f;
constexpr double kLieFor = 1.6, kRiseFor = 0.7;

// Rule 88: what is told of one hold when it ends (the numbers are gathered in the steps, the text is written once).
struct Use {
    int no = 0;
    double at = 0;
    Began began;
    float life = 0, most = 0;
    float s[kHows] = {};           // s on the web, in the hand, in the air, lying ...
    int pulls = 0, walls = 0, grounds = 0, people = 0;
    float pull = 0, fast = 0, weight = 0, threw = 0, hand = 0, hard = 0;  // m/s; m/s2 in the hand
    Vec3 from{0, 0, 0};            // where he was thrown
    float gap_sum = 0, gap_most = 0, jump = 0, flew = 0, was_fast = 0;
    int gaps = 0, jumps = 0, joints = 0;
    bool point_known = false, hips_known = false;
    Vec3 point{0, 0, 0}, rel{0, 0, 0}, hips{0, 0, 0};  // as drawn in the last step: where the hand has him, and that hand from the player
};
struct Slot {
    How how = kNone;
    int hand = -1;
    int id = 0;
    std::uint32_t obj = 0, table = 0;
    bool civ = false, dead = false, gone_after = false, tired = false;
    std::uint8_t was_active = 1;
    std::uint32_t was_targets = 0;
    Body b;
    pm::Line line;
    pm::Grab grab;
    pm::Flight flight;
    Vec3 grab_more{0, 0, 0};      // from the joint to where the palm took him, his own axes
    int joint = -1;
    std::uint32_t node[kJoints] = {};
    const char* clip = nullptr;
    float clip_ms = 0;
    double since = 0, bump_at = -10, ask_at = -10;
    int asks = 0;
    float ground = 0, landed_hard = 0;  // m: the ground where he was taken; m/s of his worst fall
    Vec3 taken_at{0, 0, 0};             // m: his feet there
    long ask = 0;
    int met[4] = {}, met_n = 0;
    int thrown_by = -1;
    bool fresh = false;           // taken since the last step
    int letting = 0;              // let go of since the last step: 1 thrown, 2 gently
    float let_strength = 1;
    HandNow let_hand;
    bites::Record bitten;
    Quat rise_from{0, 0, 0, 1};
    Use use;
};
int g_uses = 0;
double g_no_at = -10;
long g_eaten_ever = 0;
#define PEOPLE_ODD(...) do { g_st.odd++; TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 people: WRONG: " __VA_ARGS__); } while (0)
Slot g_slot[kSlots];
Slot g_fooled[12];         // 1.0.1 (item 79): those who have lost sight of him (how stays kNone: nobody's hold)
FrameIn g_in;
constexpr const char* kHowNames[kHows] = {"", "on the web", "in the hand", "in the air", "lying", "getting up"};
std::uint32_t g_player = 0, g_ground = 0;  // (g_ground: 64 bytes of the game's own memory: a place, a clip's name)
Vec3 g_player_at{0, 0, 0}, g_player_go{0, 0, 0};
Vec3 g_player_v{0, 0, 0};  // m/s, over the last steps
int g_since_frame = 0;     // steps since the hands were last told
double g_step_at = 0;
bool g_bad = false, g_removing = false;
int g_first_calls = 0;
float g_heal = 0;
BitesShown g_bites_shown = nullptr;
struct Look {
    bool ask = false;
    float from[3] = {}, to[3] = {}, wide = 0, beside = 0;
    Near got;
} g_look[2];
Event g_events[32];
int g_event_n = 0;
Stats g_st;

double clock_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
float pm_now() { return g_in.per_metre > 1 ? g_in.per_metre : 100.0f; }

bool calls() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhasePeopleCall);
    if (s_blocked) TVR_LOG_LIMITED(1, kWarn, "vr: 1.0.1 people: nobody is taken this run: the last run crashed while the port held somebody");
    return g_host.cpu_call != nullptr && !s_blocked && !g_bad;
}
std::uint32_t call(std::uint32_t at, const std::uint32_t* args, unsigned long n) {
    using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
    crash::Phase phase(crash::kPhasePeopleCall);
    g_st.calls++;
    return reinterpret_cast<CallFn>(g_host.cpu_call)(at, args, n);
}
void first(const char* what, std::uint32_t fn) {
    if (g_first_calls < 6) g_first_calls++, LOGI("vr: 1.0.1 people: the first of the port's own steps with somebody: %s (0x%x)", what, fn);
}
void event(What w, const Slot& s, float hard = 0, const Vec3* at = nullptr) {
    if (g_event_n >= 32) return;
    Event& e = g_events[g_event_n++];
    e = Event{w, s.hand >= 0 ? s.hand : s.thrown_by, s.id, hard, {}, s.civ};
    const Vec3 p = (at != nullptr ? *at : s.b.middle) * pm_now();
    e.at[0] = p.x, e.at[1] = p.y, e.at[2] = p.z;
}

const char* side(int h) { return h == 0 ? "left" : h == 1 ? "right" : "no"; }
const char* kind(const Slot& s) { return s.civ ? "passer-by" : "enemy"; }
// One hold, told whole as it ends (rule 88).
void ends(const Slot& s, const char* how) {
    const Use& u = s.use;
    if (u.no == 0) return;
    float life = -1;
    if (!s.civ && object(s.obj)) people::life(rd(s.obj + 0x164), life);

    TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d is over after %.1f s: %s %d: %s; %.1f s on the web, %.1f in the hand, %.1f in the air; %d pulls (best %.1f m/s), "
                    "fastest %.1f m/s, heaviest %.0f m/s2; let go at %.1f m/s by a hand at %.1f, flew %.1f m; hit %d walls, the ground %d times, %d people, hardest %.1f m/s; "
                    "bites %d; life %.0f -> %.0f of %.0f%s", u.no, clock_now() - u.at, kind(s), s.id, how, u.s[kLine], u.s[kHand], u.s[kFly], u.pulls, u.pull, u.fast, u.weight,
                    u.threw, u.hand, u.flew, u.walls, u.grounds, u.people, u.hard, s.bitten.n, u.life, life, u.most,
                    s.dead ? ", dead" : "");
    if (u.gaps > 0 || u.jumps > 0) {
        TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d as drawn: off the palm mean %.1f cm, worst %.1f cm in %d steps; jumps over 25 cm: %d, worst %.0f cm; %d of %d joints known",
                        u.no, 100 * u.gap_sum / static_cast<float>(std::max(1, u.gaps)), 100 * u.gap_most, u.gaps, u.jumps, 100 * u.jump, u.joints, kJoints);
    }
}

Vec3 place(std::uint32_t obj) { return Vec3{rdf(obj + 0x20), rdf(obj + 0x24), rdf(obj + 0x28)} * (1.0f / pm_now()); }
bool sane(const Vec3& v) { return pm::finite(v) && std::fabs(v.x) < 1e6f && std::fabs(v.y) < 1e6f && std::fabs(v.z) < 1e6f; }

// ---- who there is
// The city's passers-by: its manager's two lists (civilians.h). One a mission made is in neither.
template <typename F>
void each_civilian(F&& f) {
    const std::uint32_t mgr = rd(people::kCityAt + kB);
    if (!object(mgr)) return;
    for (std::uint32_t at : {0x90u, 0x9cu}) {
        const std::uint32_t from = rd(mgr + at), to = rd(mgr + at + 4);
        if (!object(from) || to < from || to - from > 4u * 256u) continue;
        for (std::uint32_t p = from; p + 4 <= to; p += 4) {
            const std::uint32_t o = rd(p);
            if (people::civilian(o)) f(o);
        }
    }
}
bool listed(std::uint32_t obj) {
    bool in = false;
    each_civilian([&](std::uint32_t o) { in = in || o == obj; });
    return in;
}
// The game's objects by id (a std::map), whole.
template <typename F>
void each_object(F&& f) {
    const std::uint32_t manager = rd(people::kObjectsAt + kB), map = object(manager) ? rd(manager + 0x64) : 0;
    std::uint32_t todo[48];
    int n = 0;
    std::uint32_t node = object(map) ? rd(map + 8) : 0;
    for (int seen = 0; seen < 4096 && (object(node) || n > 0); seen++) {
        while (object(node) && n < 48) todo[n++] = node, node = rd(node + 8);
        if (n == 0) return;
        const std::uint32_t here = todo[--n];
        const std::uint32_t o = rd(here + 0x14);
        if (object(o)) f(o);
        node = rd(here + 0xc);
    }
}
Slot* slot_of(int id, std::uint32_t obj = 0) {
    for (Slot& s : g_slot) if (s.how != kNone && (s.id == id || (obj != 0 && s.obj == obj))) return &s;
    return nullptr;
}
No may_take(std::uint32_t o, bool civ) {
    if (!object(o)) return kNobody;
    if (civ) return people::civilian(o) && listed(o) ? kOk : kStory;
    if (people::civilian(o)) return kStory;  // (a mission's own)
    if (people::boss(o)) return kBoss;
    if (!people::common_enemy(o)) return people::slot_is(o, 0x30, 0x2b6c2c) ? kStory : kNobody;
    if (rd8(o + 0x31c) != 0) return kFlier;
    if (rd8(o + kActive) == 0 && slot_of(people::id_of(o), o) == nullptr && (g_put_to_sleep == nullptr || !g_put_to_sleep(people::id_of(o)))) return kStory;  // (the game keeps him still: a script's, not come yet)
    float life = 0;
    const std::uint32_t part = rd(o + 0x164);
    if (rd8(o + 0x280) != 0 || (rd(o + kState) & 0x840u) != 0 || !people::life(part, life) || !(life > 0)) return kDown;
    std::int32_t least = 0, percent = 0;
    if (rd8(o + 0x3ec) != 0 || (people::guarded(part + 0x70, least) && least > 0) || (people::guarded(part + 0x60, percent) && percent > 0 && percent <= 100)) return kNeeded;
    return kOk;
}
bool shown(std::uint32_t o) { return (rd(o + kTargets) & 1u) != 0; }
// Nobody to run into: beaten, or lying already (his axes stay upright: his line would stand there in the air).
bool down(std::uint32_t o) { return people::common_enemy(o) && (rd8(o + 0x280) != 0 || (rd(o + kState) & 0x42u) != 0); }
Slot* in_hand(int h) {
    for (Slot& s : g_slot) if ((s.how == kLine || s.how == kHand) && s.hand == h && s.letting == 0) return &s;
    return nullptr;
}
// One of ours a hand may still take: in the air after a throw, or on the other hand's web.
bool to_catch(const Slot& s) { return s.letting == 0 && ((s.how == kFly && s.hand < 0) || s.how == kLine || s.how == kHand); }
// Everybody near enough to matter: enemies and passers-by. f(object, civilian)
template <typename F>
void each_person(F&& f) {
    each_object([&](std::uint32_t o) {
        if (people::common_enemy(o) || people::boss(o)) f(o, false);
        else if (people::slot_is(o, 0x30, 0x2b6c2c)) f(o, false);
        else if (people::civilian(o) && !listed(o)) f(o, false);  // (a mission's: seen, never taken)
    });
    each_civilian([&](std::uint32_t o) { f(o, true); });
}
// Why he may not be taken, in numbers (rule 88).
void refused(int hand, const Near& n, No why) {
    g_st.no[why]++;
    const double now = clock_now();
    if (now - g_no_at < 1.0) return;  // (counted in the 10 s line)
    g_no_at = now;
    const std::uint32_t o = object(n.object) && people::id_of(n.object) == n.id ? n.object : 0, part = o != 0 && !n.civilian ? rd(o + 0x164) : 0;
    float life = -1;
    std::int32_t least = 0, percent = 0;
    if (part != 0) people::life(part, life), people::guarded(part + 0x70, least), people::guarded(part + 0x60, percent);
    TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: the %s hand does not take %s %d, %.1f m off: %s (life %.0f, least %d or %d%%, untouchable %d, active %d, state %x, beaten %d; %d ours)",
                    side(hand), n.civilian ? "passer-by" : "enemy", n.id, n.far, kNoNames[why], life, least, percent, o != 0 && !n.civilian ? rd8(o + 0x3ec) : 0, o != 0 ? rd8(o + kActive) : 0,
                    o != 0 && !n.civilian ? rd(o + kState) : 0, o != 0 && !n.civilian ? rd8(o + 0x280) : 0, holding());
}
Near near_of(std::uint32_t o, bool civ, float far, const Vec3& at) {
    Near n;
    n.id = people::id_of(o), n.object = o, n.civilian = civ, n.far = far;
    const Vec3 w = at * pm_now();
    n.at[0] = w.x, n.at[1] = w.y, n.at[2] = w.z;
    n.why = may_take(o, civ);
    return n;
}
void body_line(std::uint32_t o, Vec3& feet, Vec3& head) {
    feet = place(o);
    Vec3 up{rdf(o + 0x1a8), rdf(o + 0x1ac), rdf(o + 0x1b0)};
    if (!pm::finite(up) || std::fabs(quest::length(up) - 1.0f) > 0.1f) up = Vec3{0, 0, 1};
    head = feet + up * pm::kTall;
    feet = feet + up * 0.1f;
}

// ---- his joints (as game_events.cpp finds an enemy's, civilians.cpp a passer-by's)
int joint_named(std::uint32_t node) {
    const std::uint32_t p = rd(node + 0xc);
    const char* s = p >= 0x10000u && rd(p) == 0x30706942u ? guest_ptr<const char>(p) : nullptr;  // "Bip0"
    if (s == nullptr) return -1;
    const char* const* names = body_joint_names();
    for (int j = 0; j < kJoints; j++) {
        const std::size_t l = std::strlen(names[j]);
        if (std::strncmp(s, names[j], l + 1) == 0) return j;
    }
    return -1;
}
void find_joints(std::uint32_t root, std::uint32_t (&out)[kJoints]) {
    std::fill(out, out + kJoints, 0u);
    std::uint32_t node = root;
    for (int seen = 0; seen < 3000 && object(node); seen++) {
        const int j = joint_named(node);
        if (j >= 0 && out[j] == 0) out[j] = node;
        const std::uint32_t child = rd(node + 0xd4);
        if (child != 0 && child != node + 0xd4) {
            node = child - 4;
            continue;
        }
        for (int up = 0;; up++) {
            if (node == root || up > 200) return;
            const std::uint32_t next = rd(node + 4), parent = rd(node + 0xd0);
            if (!object(parent)) return;
            if (next != 0 && next != parent + 0xd4) {
                node = next - 4;
                break;
            }
            node = parent;
        }
    }
}
bool node_at(std::uint32_t node, Vec3& out) {
    if (!object(node) || (rd(node + 0xf4) & 0x800u) != 0) return false;
    out = Vec3{rdf(node + 0x40), rdf(node + 0x44), rdf(node + 0x48)} * (1.0f / pm_now());
    return sane(out);
}
// A joint in his own axes, from his feet, as the game drew him last.
bool joint_local(const Slot& s, int j, Vec3& out) {
    Vec3 w;
    if (j < 0 || j >= kJoints || !node_at(s.node[j], w)) return false;
    out = quest::rotate(quest::conjugate(s.b.q), w - s.b.feet());
    return quest::length(out - Vec3{0, 0, pm::kMiddle}) < 1.8f;
}

// ---- the game's side of him
bool ours_memory() {
    if (g_ground != 0) return true;
    const std::uint32_t bytes = 64;
    first("the game's memory for it", kNew);
    g_ground = call(kNew + kB, &bytes, 1);
    if (!object(g_ground) || guest_ptr<std::uint8_t>(g_ground) == nullptr) {
        g_ground = 0, g_bad = true;
        g_st.odd++;
        LOGW("vr: 1.0.1 people: WRONG: the game gave no memory: nobody is taken for the rest of this run");
        return false;
    }
    std::memset(guest_ptr<std::uint8_t>(g_ground), 0, 64);
    return true;
}
// A function's address as a table of the game's holds it: its code lies under its tables (0x12f....), ARM (four bytes a word).
bool code(std::uint32_t fn) { return fn >= kB + 0x10000u && fn < kB + 0x12f0000u && (fn & 3u) == 0; }
void animate(Slot& s, float ms) {
    const std::uint32_t anim = rd(s.obj + kAnim);
    const std::uint32_t fn = object(anim) && rd(anim) >= kB ? rd(rd(anim) + 0x10) : 0;
    if (!code(fn)) PEOPLE_ODD("the animation of %d is not as read (%x): it stands still", s.id, fn);
    if (!(ms >= 1) || !code(fn)) return;
    const std::uint32_t args[2] = {anim, static_cast<std::uint32_t>(ms)};
    first("his animation goes on", fn);
    call(fn, args, 2);
    s.clip_ms += ms;
}
void play(Slot& s, const char* name, bool loop) {
    if (s.clip == name) return;
    const std::uint32_t anim = rd(s.obj + kAnim);
    char* text = guest_ptr<char>(g_ground + 16);
    const std::uint32_t fn = object(anim) && rd(anim) >= kB ? rd(rd(anim) + 0x20) : 0;
    if (!code(fn) || text == nullptr || std::strlen(name) >= 47) return;
    std::strcpy(text, name);
    s.clip = name, s.clip_ms = 0;
    const std::uint32_t args[5] = {anim, g_ground + 16, loop ? 1u : 0u, 0, 0};
    first("a clip of his by its name", fn);
    call(fn, args, 5);
}
void put(Slot& s, float ms) {
    const Vec3 up = s.b.up(), face = s.b.face(), side = pm::cross(face, up);
    const Vec3 at = s.b.feet() * pm_now();
    float* p = guest_ptr<float>(g_ground);
    if (p == nullptr || !sane(at * (1.0f / pm_now()))) return;
    p[0] = at.x, p[1] = at.y, p[2] = at.z;
    if (people::slot_is(s.obj, 0xd8, kSetPlace)) {
        const std::uint32_t args[2] = {s.obj, g_ground};
        first("his place", kSetPlace);
        call(rd(rd(s.obj) + 0xd8), args, 2);
    } else {
        PEOPLE_ODD("the place of %d is set by another function (%x): written only", s.id, rd(rd(s.obj) + 0xd8));
    }
    float* o = guest_ptr<float>(s.obj);
    o[0x20 / 4] = at.x, o[0x24 / 4] = at.y, o[0x28 / 4] = at.z;
    o[0x19c / 4] = face.x, o[0x1a0 / 4] = face.y, o[0x1a4 / 4] = face.z;
    o[0x1a8 / 4] = up.x, o[0x1ac / 4] = up.y, o[0x1b0 / 4] = up.z;
    o[0x1b4 / 4] = side.x, o[0x1b8 / 4] = side.y, o[0x1bc / 4] = side.z;
    wr(s.obj + 0x1f0, 0), wr(s.obj + 0x1f4, 0);  // (no turn of the game's own under way)
    if (s.civ) wr(s.obj + 0x314, rd(s.obj + 0x2f8));  // (a sitting one looks round every 4 s: not in the hand)
    const std::uint32_t args[3] = {s.obj, static_cast<std::uint32_t>(ms), 1};
    first("his model there", kModel);
    call(kModel + kB, args, 3);
}
void keep(Slot& s) {
    wr8(s.obj + kActive, 0);
    if (!s.civ) wr(s.obj + kTargets, rd(s.obj + kTargets) & ~0xc0u);
}
void wake(Slot& s) {  // his own thinking again, and his target bits as they were
    if (!s.civ && !s.dead) wr(s.obj + kTargets, (rd(s.obj + kTargets) & ~0xc0u) | s.was_targets);
    wr8(s.obj + kActive, s.was_active);
}
// An enemy on whom the player's list of attackers ([player + 0x27c]: ids from +0 to +4) waits: his turn goes to the others while he is held.
void turn_over(const Slot& s, std::uint32_t player) {
    const std::uint32_t list = rd(player + 0x27c), from = object(list) ? rd(list) : 0, to = object(list) ? rd(list + 4) : 0;
    if (!object(from) || to < from || to - from > 4u * 64u || (to & 3u) != 0) return;
    for (std::uint32_t p = from; p < to; p += 4) {
        if (static_cast<int>(rd(p)) != s.id) continue;
        const std::uint32_t args[2] = {list, static_cast<std::uint32_t>(s.id)};
        first("his turn to attack given to the others", kTurnOver);
        call(kTurnOver + kB, args, 2);
        return;
    }
}
// Out of the city's circle: its despawner (0x24759c) looks at the level distance alone ([manager + 0xe8] from a point 3/4 of that ahead of
// the player): so far, toward the city's middle (never over its edge).
void out_of_the_city(Slot& s) {
    const std::uint32_t mgr = rd(people::kCityAt + kB);
    const int round = object(mgr) ? static_cast<int>(rd(mgr + 0xe8)) : 0;
    const float far = 3.0f * static_cast<float>(round >= 500 && round <= 60000 ? round : 10000) / pm_now();
    Vec3& m = s.b.middle;
    if (std::fabs(m.x) > std::fabs(m.y)) m.x += m.x > 0 ? -far : far;
    else m.y += m.y > 0 ? -far : far;
}
// Back to the game: as he stands (or lies: a beaten one).
void give_back(Slot& s, const char* how) {
    float life = 0;
    if (s.bitten.n > 0 && !s.civ && rd8(s.obj + 0x280) == 0 && people::life(rd(s.obj + 0x164), life) && life > 0) {
        // the game never took his end (a script began to keep him alive): a mission may wait for him: whole again, where he was taken
        PEOPLE_ODD("the game keeps %d alive after a bite (life %.0f, asked %d times): he is back, whole, where he was taken", s.id, life, s.asks);
        s.dead = false, s.bitten = bites::Record{};
        s.b.stand(s.taken_at, s.b.face());
        put(s, 0);
    }
    if (s.bitten.n > 0) {  // what is left of a bitten one is never seen whole again: far below, where the game ends him (a passer-by: the city takes him back)
        s.b.middle = s.b.middle + Vec3{0, 0, -400.0f};
        if (s.civ) out_of_the_city(s);
        put(s, 0);
    }
    if (!s.civ && s.dead) wr(s.obj + kState, rd(s.obj + kState) | 2u);  // (he lies: the game's own end goes on from there)
    wake(s);
    g_st.back++;
    ends(s, how);
    event(kBack, s);
    const int id = s.id;
    const bool remove = s.gone_after;
    s = Slot{};
    if (remove) {
        const std::uint32_t args[2] = {rd(people::kObjectsAt + kB), static_cast<std::uint32_t>(id)};
        if (object(args[0])) {
            LOGI("vr: 1.0.1 people: the mission had taken %d away while he was held: now (0x%x)", id, kRemove);
            g_removing = true;
            call(kRemove + kB, args, 2);
            g_removing = false;
        }
    }
}

// ---- the world, for people_motion.h
struct RayCtx {
    float floor = 0;       // the ground where he was taken, for when the game's own ray cannot be asked
    bool lost = false;
};
int cast(void* ctx, Vec3 a, Vec3 b, Vec3& hit) {
    RayCtx& c = *static_cast<RayCtx*>(ctx);
    const float k = pm_now();
    const float from[3] = {a.x * k, a.y * k, a.z * k}, to[3] = {b.x * k, b.y * k, b.z * k};
    float h[3] = {};
    const int met = c.lost ? -1 : swing_drive_world_ray(from, to, h);
    if (met >= 0) {
        if (met == 1) hit = Vec3{h[0], h[1], h[2]} * (1.0f / k);
        return met == 1 && pm::finite(hit) ? 1 : 0;
    }
    if (!(a.z > c.floor && b.z <= c.floor)) return 0;
    hit = a + (b - a) * ((a.z - c.floor) / (a.z - b.z));
    return 1;
}

float dt_ms(float dt) { return dt * 1000.0f; }

// Somebody he runs into in the air: an enemy is knocked down by the game's own blow, a passer-by bowled over; he loses speed.
Slot* free_slot() {
    for (Slot& s : g_slot) if (s.how == kNone) return &s;
    return nullptr;
}
bool start(Slot& s, const Near& n, How how) {
    if (!calls()) return false;
    s = Slot{};
    s.how = how, s.id = n.id, s.obj = n.object, s.table = rd(n.object), s.civ = n.civilian;
    s.was_active = rd8(s.obj + kActive) != 0 ? rd8(s.obj + kActive) : 1;
    s.was_targets = rd(s.obj + kTargets) & 0xc0u;
    const Vec3 feet = place(s.obj);
    s.b.stand(feet, Vec3{rdf(s.obj + 0x19c), rdf(s.obj + 0x1a0), 0});
    s.ground = feet.z, s.taken_at = feet;
    s.since = clock_now();
    find_joints(rd(s.obj + 0x178), s.node);
    s.use.no = ++g_uses, s.use.at = s.since;
    for (const std::uint32_t node : s.node) s.use.joints += node != 0 ? 1 : 0;
    if (s.use.joints < 8) PEOPLE_ODD("%s %d has %d of %d joints: held and bitten by his line alone", kind(s), s.id, s.use.joints, kJoints);
    if (!s.civ) people::life(rd(s.obj + 0x164), s.use.life), people::most_life(rd(s.obj + 0x164), s.use.most);
    keep(s);
    return true;
}
void bowl(Slot& s) {
    const float speed = quest::length(s.b.v);
    if (speed < 3.5f) return;
    each_person([&](std::uint32_t o, bool civ) {
        if (o == s.obj || slot_of(people::id_of(o), o) != nullptr || !shown(o) || down(o)) return;
        Vec3 feet, head;
        body_line(o, feet, head);
        const Vec3 to = contact::nearest_on(s.b.middle, feet, head) - s.b.middle;
        const float far = quest::length(to);
        if (!(far < 0.75f) || pm::dot(to, s.b.v) < 0) return;
        const int id = people::id_of(o);
        for (int i = 0; i < std::min(s.met_n, 4); i++) if (s.met[i] == id) return;
        s.met[s.met_n++ % 4] = id;
        const Vec3 at = s.b.middle + to * 0.5f;
        g_st.bowled++, s.use.people++, s.use.hard = std::max(s.use.hard, speed);
        event(kPerson, s, speed, &at);
        const float worth = 0.6f * pm::punches(speed) + 1.0f;
        if (!civ) {
            enemy_hurt::hurt(id, enemy_hurt::kHitByBody, worth);
        } else if (Slot* f = free_slot(); f != nullptr && may_take(o, true) == kOk) {
            const Vec3 v = s.b.v;
            Near n;
            n.id = id, n.object = o, n.civilian = true;
            if (start(*f, n, kFly)) f->thrown_by = s.thrown_by >= 0 ? s.thrown_by : s.hand, pm::let_go(f->b, v * 0.5f + Vec3{0, 0, 1.2f}, 1, true);
        }
        if (!s.civ && !s.dead) enemy_hurt::hurt(s.id, enemy_hurt::kThrown, 0.5f * worth, true);
        s.b.v = s.b.v * 0.6f;
        TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d: %d runs into %s %d at %.1f m/s, %.2f m from his middle: worth %.1f punches", s.use.no, s.id, civ ? "passer-by" : "enemy", id, speed, far,
                        worth);
    });
}
void bumped(Slot& s, const pm::Bump& m, double now) {
    if (!(m.hard >= 2.0f) || now - s.bump_at < kBumpAgain) return;
    s.bump_at = now;
    s.met_n = 0;
    g_st.bumps++;
    (m.ground ? s.use.grounds : s.use.walls)++, s.use.hard = std::max(s.use.hard, m.hard);
    event(m.ground ? kGround : kWall, s, m.hard, &m.at);
    const float worth = pm::punches(m.hard);
    TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d: %d hits %s at %.1f m/s (%.1f punches), its way out %.2f %.2f %.2f, %s", s.use.no, s.id, m.ground ? "the ground" : "a wall", m.hard, worth,
                    m.normal.x, m.normal.y, m.normal.z, kHowNames[s.how]);
    if (m.ground && s.how == kFly) s.landed_hard = std::max(s.landed_hard, m.hard);  // (the game's own fall takes it, below)
    else if (worth > 0 && !s.civ && !s.dead) enemy_hurt::hurt(s.id, enemy_hurt::kSlammed, worth, true);
}

void air_clip(Slot& s, float dt) {
    if (s.civ) {
        play(s, kCivHeld, true);
        if (!s.dead) animate(s, dt_ms(dt) * 1.3f);
        return;
    }
    play(s, kEnemyAir, false);
    if (s.clip_ms < kAirMs) animate(s, dt_ms(dt));
}

void line_or_hand(Slot& s, double now, float dt) {
    const HandNow& hand = g_in.hand[s.hand];
    const float k = 1.0f / pm_now();
    RayCtx ctx{s.ground, false};
    const pm::World w{&cast, &ctx};
    const Vec3 palm = g_player_at + g_player_go + Vec3{hand.from_player[0], hand.from_player[1], hand.from_player[2]} * k;
    const Vec3 hv = Vec3{hand.v[0], hand.v[1], hand.v[2]} + g_player_go * (1.0f / std::max(dt, 1e-3f));
    if (s.how == kLine) {
        if (hand.web_flies && s.line.stands) s.line.length = 0;  // (as long as the way is when it gets there)
        const pm::Bump m = pm::line_step(s.b, s.line, palm, hv, w, dt);
        if (s.line.stands) {  // (he strains against it, where he stands; an enemy's own clip may be a blow: it never goes on)
            if (!s.civ) play(s, kEnemyHeld, true);
            animate(s, dt_ms(dt) * (s.civ ? 0.25f : 0.5f));
        } else {
            air_clip(s, dt);
            bumped(s, m, now);
            bowl(s);
        }
        return;
    }
    Vec3 at;
    if (joint_local(s, s.joint, at)) s.grab.at = s.grab.at + (at + s.grab_more - s.grab.at) * std::min(1.0f, dt / 0.05f);
    pm::hand_step(s.b, s.grab, palm, hv, Vec3{hand.a[0], hand.a[1], hand.a[2]}, hand.turn, w, dt);
    if (s.dead) return;  // (limp: he hangs as he was)
    play(s, s.civ ? kCivHeld : kEnemyHeld, true);
    animate(s, dt_ms(dt) * (s.civ ? 1.2f : 0.6f));
}

void lies(Slot& s, double now) {
    s.how = kLie;
    s.since = now;
    s.b.v = s.b.spin = Vec3{0, 0, 0};
    s.use.flew = std::hypot(s.b.middle.x - s.use.from.x, s.b.middle.y - s.use.from.y);
    if (s.flight.for_s > pm::kFlightMost) PEOPLE_ODD("%d was in the air for %.1f s and never lay: given back at %.1f %.1f %.1f m", s.id, s.flight.for_s, s.b.middle.x, s.b.middle.y, s.b.middle.z);
    TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d: %s %d lies after %.1f s in the air (hit the ground at %.1f m/s), %.1f m from where he was let go%s", s.use.no, kind(s), s.id,
                    s.flight.for_s, s.landed_hard, quest::length(s.b.middle - s.use.from), s.dead ? ", dead" : "");
}
// On his back with his head where it is, his axes upright: how the game's own lying clips are made.
void upright(Slot& s) {
    Vec3 head = s.b.up();
    head.z = 0;
    const Vec3 mid = s.b.middle;
    Vec3 feet = mid - pm::unit(head, Vec3{0, 1, 0}) * 0.9f;
    feet.z = mid.z - pm::clear_of_ground(s.b);
    s.b.stand(feet, head * -1.0f);
}
bool lie_step(Slot& s, double now, float dt) {  // true: given back
    const double t = now - s.since;
    if (s.bitten.n > 0) {
        if (!s.civ && rd8(s.obj + 0x280) == 0) {  // (his end was asked for in a scene: again, till the game has it)
            if (now - s.ask_at > 0.7 && s.asks < 12) s.ask_at = now, s.asks++, enemy_hurt::end(s.id, enemy_hurt::kBite);
            if (s.asks < 12) return false;
        }
        if (t < 6.0) return false;
        give_back(s, "bitten, gone");
        return true;
    }
    if (s.civ) {
        if (s.how == kLie) {
            if (t < kLieFor) return false;
            s.how = kRise, s.since = now, s.rise_from = s.b.q;
            play(s, kCivLies, true);
            return false;
        }
        Vec3 face = s.b.face();
        Body up;
        const float u = static_cast<float>(std::min(1.0, t / kRiseFor)), soft = u * u * (3 - 2 * u);
        const Vec3 mid = s.b.middle;
        if (std::fabs(face.z) > 0.8f) face = s.b.up() * -1.0f;
        const Vec3 feet{mid.x, mid.y, 0};
        up.stand(feet, face);
        const float c = s.rise_from.x * up.q.x + s.rise_from.y * up.q.y + s.rise_from.z * up.q.z + s.rise_from.w * up.q.w, g = c < 0 ? -soft : soft, o = 1 - soft;
        const Quat to = up.q, from = s.rise_from;
        const float low = mid.z - pm::clear_of_ground(s.b);
        s.b.q = pm::tidy(Quat{from.x * o + to.x * g, from.y * o + to.y * g, from.z * o + to.z * g, from.w * o + to.w * g});
        s.b.middle.z = low + pm::clear_of_ground(s.b);
        animate(s, dt_ms(dt));
        if (t < kRiseFor) return false;
        s.b.stand(Vec3{mid.x, mid.y, low}, face);
        put(s, 0);
        give_back(s, "on his feet");
        return true;
    }
    if (!s.dead) {
        if (s.ask == 0) {  // the game's own fall, with what the ground did to him: it lies him there and gets him up
            s.ask = enemy_hurt::hurt(s.id, enemy_hurt::kThrown, std::max(0.2f, pm::punches(s.landed_hard)));
            s.since = now;
            if (s.ask != 0) return false;
        }
        enemy_hurt::Result r;
        const bool heard = s.ask != 0 && enemy_hurt::answered(s.ask, r);
        if (!heard && t < 1.2) return false;
        s.dead = heard && r.ended;
        if (!s.dead) {
            upright(s);
            if (heard && r.why == enemy_hurt::kOk) animate(s, kFallSkipMs);  // (his fall is behind him: he is down)
            put(s, 0);
            give_back(s, heard && r.why == enemy_hurt::kOk ? "the game's own fall, lying" : "on his feet (the game took no blow)");
            return true;
        }
    }
    upright(s);
    play(s, kEnemyLies, true);
    animate(s, 1);
    put(s, 0);
    give_back(s, "beaten, lying");
    return true;
}

void release(Slot& s, const HandNow& hand, bool gently, float strength) {
    const int h = s.hand;
    const Vec3 hv = Vec3{hand.v[0], hand.v[1], hand.v[2]};
    const bool stood = s.how == kLine && s.line.stands;
    event(kLetGo, s, quest::length(s.b.v));
    s.thrown_by = h, s.hand = -1;
    const char* const was = kHowNames[s.how];
    s.use.from = s.b.middle;
    if (stood) {  // the web just lets go of him: he never left the ground
        const int id = s.id;
        const bool web = !s.civ && !s.dead;
        put(s, 0);
        give_back(s, "never off his feet");
        if (web) enemy_hurt::hurt(id, enemy_hurt::kSplat, 0.1f);  // (the game's own web flinch: his graph begins anew from it, whatever he was doing)
        return;
    }
    const Vec3 go = quest::length(g_player_v) < 45.0f ? g_player_v : Vec3{0, 0, 0};
    if (!gently) pm::let_go(s.b, hv + go * 0.6f, strength, s.how == kHand), g_st.thrown++;
    else s.b.v = pm::no_longer(s.b.v, 2.0f);
    s.how = kFly, s.flight = pm::Flight{}, s.met_n = 0;
    s.landed_hard = 0;
    s.clip = nullptr;
    s.use.threw = quest::length(s.b.v), s.use.hand = quest::length(hv);
    TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d: the %s hand %s %d, %s till now: the hand %.1f m/s, the player %.1f m/s, strength %.2f: he goes at %.1f m/s (%.1f up)", s.use.no, side(h),
                    gently ? "lets go of" : "throws", s.id, was, s.use.hand, quest::length(go), strength, s.use.threw, s.b.v.z);
}
void forget() {
    for (Slot& f : g_fooled) f = Slot{};
    for (Slot& s : g_slot) {
        if (s.how != kNone) {
            g_st.lost++;
            LOGI("vr: 1.0.1 people: #%d: a load, a level's end: %s %d, %s, is forgotten (nothing written)", s.use.no, kind(s), s.id, kHowNames[s.how]);
        }
        s = Slot{};
    }
    g_look[0] = g_look[1] = Look{};
    g_heal = 0;
    g_event_n = 0;
}
// What is bitten off those who are ours, for the drawing (gl_layer.cpp set_bites): as they are put in this step.
void show_bites() {
    static bool s_had = false;
    if (g_bites_shown == nullptr) return;
    bites::Drawn d[bites::kBodies];
    int n = 0;
    for (const Slot& s : g_slot) {
        if (s.how == kNone || s.bitten.n == 0 || n >= bites::kBodies) continue;
        const float k = pm_now();
        bites::Drawn& o = d[n++];
        o.id = s.id;
        const Vec3 mid = s.b.middle * k;
        o.middle[0] = mid.x, o.middle[1] = mid.y, o.middle[2] = mid.z;
        const Vec3 to_mid{0, 0, pm::kMiddle};
        const Vec3 hips = mid + quest::rotate(s.b.q, s.bitten.hips - to_mid) * k, head = mid + quest::rotate(s.b.q, s.bitten.head - to_mid) * k;
        o.hips[0] = hips.x, o.hips[1] = hips.y, o.hips[2] = hips.z, o.head[0] = head.x, o.head[1] = head.y, o.head[2] = head.z;
        for (int i = 0; i < s.bitten.pieces; i++) {
            const bites::Piece& p = s.bitten.p[i];
            const Vec3 base{0, 0, pm::kMiddle};
            const Vec3 a = quest::rotate(s.b.q, p.a - base) * k, b = quest::rotate(s.b.q, p.b - base) * k;
            const Vec3 to = p.r < 0 ? quest::rotate(s.b.q, p.to) : quest::rotate(s.b.q, p.to - base) * k;
            const float v[10] = {a.x, a.y, a.z, b.x, b.y, b.z, to.x, to.y, to.z, p.r * k};
            std::copy(v, v + 10, o.v + o.n);
            o.n += 10;
        }
    }
    if (n > 0 || s_had) g_bites_shown(d, n, pm_now());
    s_had = n > 0;
}
// What he sees, after the step: where the drawn body is against the hand that has it, and whether it went on without a jump (rule 88).
void drawn_now(Slot& s, float dt) {
    Use& u = s.use;
    u.s[s.how] += dt;
    u.fast = std::max(u.fast, quest::length(s.b.v));
    u.weight = std::max(u.weight, s.how == kLine ? s.line.pull : s.how == kHand ? s.grab.pull : 0.0f);
    Vec3 at;
    if (node_at(s.node[kJPelvis], at)) {
        const float fast = quest::length(s.b.v);
        if (u.hips_known) {  // (further than his speed carries him, before or after a wall turned him)
            const float off = std::max(0.0f, quest::length(at - u.hips) - std::max(fast, u.was_fast) * dt);
            u.jump = std::max(u.jump, off), g_st.jump_most = std::max(g_st.jump_most, off);
            if (off > 0.25f) u.jumps++, g_st.jumps++;
        }
        u.hips = at, u.hips_known = true, u.was_fast = fast;
    }
    u.point_known = s.how == kHand && s.hand >= 0 && s.joint >= 0 && node_at(s.node[s.joint], at);
    if (!u.point_known) return;
    const HandNow& h = g_in.hand[s.hand];
    u.point = at + quest::rotate(s.b.q, s.grab_more), u.rel = Vec3{h.from_player[0], h.from_player[1], h.from_player[2]} * (1.0f / pm_now());
}
// ... the hand's own place is known a step later: where the player really went.
void off_the_palm(Slot& s, const Vec3& player) {
    Use& u = s.use;
    if (!u.point_known) return;
    const float gap = quest::length(u.point - player - u.rel);
    u.point_known = false;
    if (!(gap < 50)) return;
    u.gaps++, u.gap_sum += gap, u.gap_most = std::max(u.gap_most, gap);
    g_st.gaps++, g_st.gap_sum += gap, g_st.gap_most = std::max(g_st.gap_most, gap);
}

}  // namespace

bool works() { return calls(); }
void frame(const FrameIn& in) { g_in = in, g_since_frame = 0; }
void show_bites_by(BitesShown fn) { g_bites_shown = fn; }

Near nearest(const float palm[3], float reach_m) {
    Near best;
    if (!people::finite3(palm) || people::player_now() == 0) return best;
    const Vec3 p = Vec3{palm[0], palm[1], palm[2]} * (1.0f / pm_now());
    each_person([&](std::uint32_t o, bool civ) {
        Vec3 feet, head;
        body_line(o, feet, head);
        const Slot* mine = slot_of(people::id_of(o), o);
        if (!sane(feet) || quest::length(feet - p) > 4.0f || !shown(o) || (mine != nullptr && !to_catch(*mine))) return;
        const Vec3 on = contact::nearest_on(p, feet, head);
        const float far = std::max(0.0f, quest::length(p - on) - 0.20f);
        if (far > reach_m || far >= best.far) return;
        best = near_of(o, civ, far, on);
    });
    return best;
}
Near on_line(const float from[3], const float to[3], float wide_m) {
    Near best;
    float miss = 1e9f, miss_far = 0, miss_off = 0;
    int miss_id = 0;
    if (!people::finite3(from) || !people::finite3(to) || people::player_now() == 0) return best;
    const float k = 1.0f / pm_now();
    const Vec3 a = Vec3{from[0], from[1], from[2]} * k, b = Vec3{to[0], to[1], to[2]} * k;
    const float all = quest::length(b - a);
    if (!(all > 0.3f)) return best;
    const Vec3 way = (b - a) * (1.0f / all);
    each_person([&](std::uint32_t o, bool civ) {
        Vec3 feet, head;
        body_line(o, feet, head);
        const Slot* mine = slot_of(people::id_of(o), o);
        if (!sane(feet) || !shown(o) || (mine != nullptr && (!to_catch(*mine) || mine->hand >= 0))) return;
        const Vec3 chest = feet + (head - feet) * 0.68f;
        const float t = pm::dot(chest - a, way);
        if (t < 0.6f || t > 1.5f * pm::kLongest) return;
        const Vec3 on = contact::nearest_on(a + way * t, feet, head);
        const float off = quest::length(on - (a + way * t));
        if (off > wide_m || t > std::min(all + 0.4f, pm::kLongest)) {  // (who came nearest: rule 88)
            if (off < 1.2f && off + 0.05f * t < miss) miss = off + 0.05f * t, miss_id = people::id_of(o), miss_far = t, miss_off = off;
            return;
        }
        if (t >= best.far) return;
        best = near_of(o, civ, t, on);
        best.off = off;
    });
    if (best.id == 0) best.miss_id = miss_id, best.miss_far = miss_far, best.miss_off = miss_off;
    return best;
}
// (review98) A fight's: the enemy who may be taken nearest beside the line, as web_hold.h aim_of has "at an enemy": his half a width taken off.
static Near beside_line(const float from[3], const float to[3], float most) {
    Near best;
    const float k = 1.0f / pm_now();
    const Vec3 a = Vec3{from[0], from[1], from[2]} * k, b = Vec3{to[0], to[1], to[2]} * k;
    const float all = quest::length(b - a);
    if (!(all > 0.3f) || people::player_now() == 0) return best;
    const Vec3 way = (b - a) * (1.0f / all);
    float least = 1e9f;
    each_person([&](std::uint32_t o, bool civ) {
        Vec3 feet, head;
        if (civ) return;
        body_line(o, feet, head);
        const Slot* mine = slot_of(people::id_of(o), o);
        if (!sane(feet) || !shown(o) || (mine != nullptr && (!to_catch(*mine) || mine->hand >= 0))) return;
        const Vec3 chest = feet + (head - feet) * 0.68f, to_him = chest - a;
        const float far = quest::length(to_him);
        if (far < 0.6f || far > std::min(all + 0.4f, pm::kLongest)) return;
        const float off = std::acos(std::clamp(pm::dot(to_him, way) / far, -1.0f, 1.0f)) - std::atan2(0.6f, far);
        if (off > most || off + 0.005f * far >= least) return;  // (as far beside: the nearer one)
        const Near n = near_of(o, false, far, chest);
        if (n.why != kOk) return;
        least = off + 0.005f * far, best = n, best.off = far * std::sin(std::max(0.0f, std::min(1.5f, off + std::atan2(0.6f, far))));
    });
    return best;
}
void look(int hand, const float from[3], const float to[3], float wide_m, float beside) {
    if (hand < 0 || hand > 1 || !people::finite3(from) || !people::finite3(to)) return;
    Look& l = g_look[hand];
    l.ask = true, l.wide = wide_m, l.beside = beside;
    std::copy(from, from + 3, l.from), std::copy(to, to + 3, l.to);
}
Near seen(int hand) { return hand >= 0 && hand < 2 ? g_look[hand].got : Near{}; }
Near who(int id) {
    const std::uint32_t o = people::by_id(id);
    if (!object(o)) return {};
    return near_of(o, people::civilian(o) && listed(o), quest::length(place(o) - g_player_at), place(o) + Vec3{0, 0, 1.3f});
}

static bool fooled_there(const Slot& f) { return people::by_id(f.id) == f.obj && rd(f.obj) == f.table; }
int fooled() {
    int n = 0;
    for (const Slot& f : g_fooled) n += f.id != 0 ? 1 : 0;
    return n;
}
void unfool() {
    for (Slot& f : g_fooled) {
        if (f.id != 0 && fooled_there(f)) wake(f);
        f = Slot{};
    }
}
int fool(float reach, int* bosses) {
    if (bosses != nullptr) *bosses = 0;
    if (!calls() || !g_in.may || people::player_now() == 0) return fooled();
    std::uint32_t near[12];
    int n = 0;
    each_person([&](std::uint32_t o, bool civ) {
        if (civ || !shown(o) || down(o) || quest::length(place(o) - g_player_at) > reach) return;
        if (people::boss(o)) {
            if (bosses != nullptr) ++*bosses;
            return;
        }
        for (const Slot& f : g_fooled) if (f.id != 0 && f.obj == o) return;
        if (n < 12 && slot_of(people::id_of(o), o) == nullptr && may_take(o, false) == kOk) near[n++] = o;
    });
    for (int i = 0; i < n; i++) {  // (the game's calls after the walk: they may change its list)
        const std::uint32_t o = near[i];
        Slot* f = nullptr;
        for (Slot& e : g_fooled) if (e.id == 0) f = &e;
        if (f == nullptr || !ours_memory()) break;
        const Vec3 feet = place(o);
        Vec3 on;
        RayCtx ctx{-1e9f, false};
        if (cast(&ctx, feet + Vec3{0, 0, pm::kMiddle}, feet - Vec3{0, 0, 0.5f}, on) != 1) continue;  // (in the air: not now)
        *f = Slot{};
        f->id = people::id_of(o), f->obj = o, f->table = rd(o), f->was_active = rd8(o + kActive) != 0 ? rd8(o + kActive) : 1, f->was_targets = rd(o + kTargets) & 0xc0u;
        turn_over(*f, people::player_now());
        keep(*f);
        play(*f, "combat_idle_loop", true);
    }
    return fooled();
}
static void fooled_step(float dt) {
    for (Slot& f : g_fooled) {
        if (f.id == 0) continue;
        if (!fooled_there(f)) {
            f = Slot{};
        } else if (!g_in.may || !calls() || rd8(f.obj + 0x280) != 0 || down(f.obj)) {  // (a scene, a menu; beaten, or thrown over: the game's)
            wake(f);
            f = Slot{};
        } else {
            keep(f);
            animate(f, dt * 1000);
        }
    }
}
static No take_him(int hand, const Near& n, How how, const float palm[3], const Began& began);
No take(int hand, const Near& n, How how, const float palm[3], const Began& began) {
    const No why = take_him(hand, n, how, palm, began);
    if (why != kOk) refused(hand, n, why);
    return why;
}
static No take_him(int hand, const Near& n, How how, const float palm[3], const Began& began) {
    if (!calls()) return kNoCalls;
    if (!g_in.may) return kInScene;
    if (hand < 0 || hand > 1 || (how != kLine && how != kHand)) return kNobody;
    if (!object(n.object)) return kNobody;
    for (Slot& f : g_fooled) {  // 1.0.1 (item 79): awake first, so that he is given back awake
        if (f.id == 0 || f.id != n.id) continue;
        if (fooled_there(f)) wake(f);
        f = Slot{};
    }
    if (in_hand(hand) != nullptr) return kHandBusy;
    if (people::id_of(n.object) != n.id || (!n.civilian && people::by_id(n.id) != n.object)) return kGone;  // (freed since he was seen: his memory may still look like him)
    const No why = may_take(n.object, n.civilian);
    if (why != kOk) return why;
    const Vec3 p = Vec3{palm[0], palm[1], palm[2]} * (1.0f / pm_now());
    if (how == kLine && quest::length(place(n.object) - p) > pm::kLongest) return kTooFar;
    Slot* s = slot_of(n.id, n.object);
    if (s != nullptr && (!to_catch(*s) || (s->hand >= 0 && how == kLine))) return kHandBusy;
    if (s != nullptr) {  // (caught out of the air, or from the other hand or its web: as he is)
        s->how = how, s->line = pm::Line{}, s->line.stands = false, s->grab = pm::Grab{}, s->joint = -1, s->thrown_by = -1, s->clip = nullptr;
    } else {
        s = free_slot();
        if (s == nullptr) return kFull;
        if (!start(*s, n, how)) return kNoCalls;
        s->fresh = true;
    }
    s->hand = hand;
    if (how == kHand) {
        const Vec3 local = quest::rotate(quest::conjugate(s->b.q), p - s->b.feet());
        float best = 1e9f;
        s->grab.at = Vec3{0, 0.05f, std::clamp(local.z, 0.1f, 1.6f)};
        for (int j = 0; j < kJoints; j++) {
            Vec3 at;
            if (!joint_local(*s, j, at) || quest::length(at - local) >= best) continue;
            best = quest::length(at - local), s->joint = j;
            s->grab_more = pm::no_longer(local - at, 0.10f), s->grab.at = at + s->grab_more;
        }
        s->b.middle = p - quest::rotate(s->b.q, s->grab.at - Vec3{0, 0, pm::kMiddle});
    }
    g_st.taken++, g_st.by_hand += how == kHand ? 1 : 0;
    s->use.began = began;
    char more[120] = "";
    if (how == kLine) std::snprintf(more, sizeof more, "%.2f m beside its line%s", began.off, began.fight ? "" : ", the trigger pulled");
    else std::snprintf(more, sizeof more, "%.0f cm from the palm, a wall %.0f cm off", 100 * began.off, 100 * std::min(9.99f, began.to_wall));
    if (how == kLine && began.fight) std::snprintf(more + std::strlen(more), sizeof more - std::strlen(more), ", the trigger held %.2f s, pulled at %.1f m/s", began.held, began.back);
    TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d: the %s hand takes %s %d %s%s: %.1f m off, %s; the hand %.1f m/s; joint %d of %d known, active %d, targets %x, life %.0f of %.0f; he was at %.0f %.0f %.0f m", s->use.no,
                    side(hand), kind(*s), n.id, how == kLine ? "on its web" : "in it", s->fresh ? "" : " (ours already: caught)", n.far, more, began.speed, s->joint, s->use.joints, s->was_active,
                    s->was_targets, s->use.life, s->use.most, s->taken_at.x, s->taken_at.y, s->taken_at.z);
    event(kTook, *s);
    return kOk;
}

void yank(int hand, float pulled, float strength, float took_ms, bool goes_on) {
    Slot* s = hand >= 0 && hand < 2 ? in_hand(hand) : nullptr;
    if (s == nullptr || s->how != kLine) return;
    const HandNow& h = g_in.hand[hand];
    const Vec3 palm = g_player_at + g_player_go + Vec3{h.from_player[0], h.from_player[1], h.from_player[2]} * (1.0f / pm_now());
    const bool stood = s->line.stands;
    pm::yank(s->b, s->line, palm, pulled, strength);
    if (stood) s->clip = nullptr, event(kOffFeet, *s, quest::length(s->b.v));
    s->use.pull = std::max(s->use.pull, pulled);
    if (goes_on) return;
    g_st.yanks++, s->use.pulls++;
    TVR_LOG_LIMITED(800, kInfo, "vr: 1.0.1 people: #%d: the %s hand pulls %d at %.1f m/s (counted %.0f ms after it began; strength %.2f), %.1f m off%s: he comes at %.1f m/s in this step", s->use.no,
                    side(hand), s->id, pulled, took_ms, strength, quest::length(palm - s->b.middle), stood ? ", off his feet" : "", quest::length(s->b.v));
}
void let_go(int hand, float strength, bool gently) {
    if (Slot* s = hand >= 0 && hand < 2 ? in_hand(hand) : nullptr) s->letting = gently ? 2 : 1, s->let_strength = strength, s->let_hand = g_in.hand[hand];
}

View view(int hand) {
    View v;
    const Slot* s = hand >= 0 && hand < 2 ? in_hand(hand) : nullptr;
    if (s == nullptr) return v;
    v.how = s->how, v.id = s->id, v.civilian = s->civ, v.dead = s->dead;
    v.taut = s->how == kLine && s->line.taut, v.stands = s->how == kLine && s->line.stands;
    const auto out = [](const Vec3& m, float (&w)[3]) { w[0] = m.x * pm_now(), w[1] = m.y * pm_now(), w[2] = m.z * pm_now(); };
    Vec3 at;
    out(node_at(s->node[kJSpine2], at) && quest::length(at - s->b.middle) < 1.5f ? at : s->b.feet() + s->b.up() * 1.3f, v.chest);
    out(node_at(s->node[kJHead], at) && quest::length(at - s->b.middle) < 1.8f ? at : s->b.feet() + s->b.up() * 1.65f, v.head);
    out(s->b.feet(), v.feet);
    const HandNow& h = g_in.hand[hand];
    v.far = quest::length(s->b.middle - g_player_at - Vec3{h.from_player[0], h.from_player[1], h.from_player[2]} * (1.0f / pm_now()));
    v.pull = s->how == kLine ? s->line.pull : s->grab.pull;
    v.speed = quest::length(s->b.v);
    v.bites = s->bitten.n;
    return v;
}
int held_id(int hand) {
    const Slot* s = hand >= 0 && hand < 2 ? in_hand(hand) : nullptr;
    return s != nullptr ? s->id : 0;
}
bool has(int id) { return id != 0 && slot_of(id) != nullptr; }
int holding() {
    int n = 0;
    for (const Slot& s : g_slot) n += s.how != kNone ? 1 : 0;
    return n;
}
int take_events(Event* out, int most) {
    const int n = std::min(most, g_event_n);
    for (int i = 0; i < n; i++) out[i] = g_events[i];
    for (int i = n; i < g_event_n; i++) g_events[i - n] = g_events[i];
    g_event_n -= n;
    return n;
}
Stats take_stats() {
    const Stats s = g_st;
    g_st = Stats{};
    return s;
}

Bitten bite(int hand, const float mouth[3]) {
    Bitten out;
    Slot* s = hand >= 0 && hand < 2 ? in_hand(hand) : nullptr;
    if (s == nullptr || s->how != kHand || !people::finite3(mouth) || s->bitten.whole()) return out;
    const Vec3 m = Vec3{mouth[0], mouth[1], mouth[2]} * (1.0f / pm_now());
    bites::Joints joints;
    for (int j = 0; j < kJoints; j++) joints.ok[j] = joint_local(*s, j, joints.at[j]);
    out.first = s->bitten.n == 0;
    if (!s->bitten.add(quest::rotate(quest::conjugate(s->b.q), m - s->b.feet()), joints)) return out;
    out.ok = true, out.bites = s->bitten.n, out.whole = s->bitten.whole();
    g_st.bitten++;
    TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 people: #%d: bite %d of %s %d: %s, %d pieces gone from the picture%s", s->use.no, out.bites, kind(*s), s->id, bites::kPartNames[s->bitten.last], s->bitten.pieces,
                    out.whole ? "; nothing is left of him" : "");
    if (out.first) {
        if (!s->civ) enemy_hurt::end(s->id, enemy_hurt::kBite), s->ask_at = clock_now(), s->asks = 1;
        s->dead = true;
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 people: the first bite: %s %d is dead%s", s->civ ? "passer-by" : "enemy", s->id, s->civ ? " (counted nowhere)" : "");
    }
    event(kBitten, *s, static_cast<float>(out.bites));
    if (out.whole) {
        g_st.eaten++, g_eaten_ever++;
        s->thrown_by = s->hand, s->hand = -1;
        s->how = kLie, s->since = clock_now() - 60.0;  // (nothing of him is left: straight on to the game's own end ...)
        s->b.v = s->b.spin = Vec3{0, 0, 0};
        s->b.middle = s->b.middle + Vec3{0, 0, -60.0f};  // (... out of sight till then)
    }
    return out;
}

void heal(float share) { g_heal = std::clamp(g_heal + (std::isfinite(share) ? share : 0.0f), 0.0f, 1.0f); }

static void step_now();
void step() {
    const bool any = holding() > 0;
    const auto t = std::chrono::steady_clock::now();
    step_now();
    if (!any) return;
    const float us = static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() * 1e6);
    g_st.steps++, g_st.us_sum += us, g_st.us_most = std::max(g_st.us_most, us);
}
static void fright_step(float dt);
extern fright::Table g_fright;
static void step_now() {
    const double now = clock_now();
    const float dt = static_cast<float>(std::clamp(now - g_step_at, 0.0, 0.05));
    const bool gap = now - g_step_at > 0.5;
    g_step_at = now;
    const std::uint32_t player = people::player_now();
    if (player != g_player) {  // (a level, a load: nobody of before is there; nothing is written)
        g_player = player;
        forget();
        g_fright.clear();
        g_player_go = g_player_v = Vec3{0, 0, 0};
        if (player != 0) g_player_at = place(player);
    }
    if (++g_since_frame > 20) g_in.may = false;  // (the game goes on without the headset's frames: whoever is held is let go)
    if (player == 0) return show_bites();
    fright_step(dt);  // 1.0.1 (item 82)
    const Vec3 at = place(player);
    const Vec3 went = at - g_player_at;
    g_player_go = quest::length(went) < 1.5f && !gap ? went : Vec3{0, 0, 0};  // (what the coming step adds, near enough)
    if (dt > 1e-4f) g_player_v = g_player_v + (g_player_go * (1.0f / dt) - g_player_v) * std::min(1.0f, dt / 0.03f);
    g_player_at = at;
    if (g_heal > 0) {
        const std::uint32_t part = rd(player + 0x164);
        float is = 0, most = 0;
        if (people::life(part, is) && people::most_life(part, most) && is > 0 && most > is) {
            const float to = std::min(most, is + g_heal * most);
            const bool ok = people::put_guarded(part + 0x10, to);
            if (ok) people::tell_life_bar(to, most);
            TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 people: a bite gives him life: %.0f -> %.0f of %.0f%s", is, to, most, ok ? "" : ": NOT taken");
        }
        g_heal = 0;
    }
    fooled_step(dt);
    for (Slot& s : g_slot) {
        if (s.how == kNone) continue;
        const bool there = s.civ ? people::civilian(s.obj) && people::id_of(s.obj) == s.id && listed(s.obj)
                                 : people::by_id(s.id) == s.obj && rd(s.obj) == s.table;
        if (there && !calls()) {  // (the calls went off with him in the hand: he is the game's as he is)
            ends(s, "the game's calls went off: the game's again as he is");
            wake(s);
            event(kLost, s);
            s = Slot{};
            continue;
        }
        if (!there) {
            g_st.lost++;
            const std::uint32_t mine = s.obj;
            s.obj = 0;  // (freed: not read any more)
            ends(s, "the game took him away without a word");
            PEOPLE_ODD("%s %d (at %x) is no longer there, %s after %.1f s", kind(s), s.id, mine, kHowNames[s.how], now - s.since);
            event(kLost, s);
            s = Slot{};
            continue;
        }
        if (!s.civ && !s.dead && rd8(s.obj + 0x280) != 0) s.dead = true;
        if (!ours_memory()) {  // (nothing was moved yet: he is the game's as he was)
            wake(s);
            s = Slot{};
            continue;
        }
        if (s.fresh) {  // (launched by a blow: no ground under him)
            Vec3 on;
            RayCtx ctx{s.ground, false};
            s.fresh = false;
            if (!s.civ) turn_over(s, player);
            if (s.line.stands) s.line.stands = cast(&ctx, s.b.middle, s.b.middle - Vec3{0, 0, pm::kMiddle + 0.4f}, on) == 1;
        }
        if (s.how == kLine || s.how == kHand) {
            if (s.letting != 0) release(s, s.let_hand, s.letting == 2, s.let_strength);
            else if (!g_in.may) release(s, g_in.hand[s.hand], true, 1);  // a scene, a menu over the game
            if (s.how == kNone) continue;
        }
        s.letting = 0;
        if (dt <= 0) continue;
        off_the_palm(s, at);
        keep(s);
        if (s.how == kLine || s.how == kHand) {
            line_or_hand(s, now, dt);
        } else if (s.how == kFly) {
            RayCtx ctx{s.ground, false};
            pm::Bump m;
            const bool down = pm::fly_step(s.b, s.flight, pm::World{&cast, &ctx}, dt, m);
            if (!s.dead || s.clip != nullptr) air_clip(s, dt);
            bumped(s, m, now);
            bowl(s);
            if (down) lies(s, now);
        } else if (lie_step(s, now, dt)) {
            continue;
        }
        if (!pm::good(s.b)) {  // (never)
            s.b.stand(g_player_at + Vec3{0, 1.5f, 0}, Vec3{0, -1, 0});
            PEOPLE_ODD("%d had no place: put before the player", s.id);
        }
        put(s, 0);
        drawn_now(s, dt);
    }
    for (Look& l : g_look) {
        l.got = Near{};
        if (!l.ask) continue;
        l.ask = false;
        Near n = on_line(l.from, l.to, l.wide);
        if (n.id == 0 && l.beside > 0) {
            if (const Near b = beside_line(l.from, l.to, l.beside); b.id != 0) n = b;
        }
        if (n.id == 0) {
            l.got = n;  // (who came nearest: the log's)
            continue;
        }
        const float k = 1.0f / pm_now();
        const Vec3 a = Vec3{l.from[0], l.from[1], l.from[2]} * k, b = Vec3{n.at[0], n.at[1], n.at[2]} * k;
        Vec3 on;
        RayCtx ctx{-1e9f, false};
        if (cast(&ctx, a, b, on) == 1 && quest::length(on - a) < quest::length(b - a) - 0.5f) {  // (a wall, a car between)
            l.got.miss_id = n.id, l.got.miss_far = n.far, l.got.miss_off = n.off, l.got.wall = std::max(0.01f, quest::length(on - a));
            continue;
        }
        l.got = n;
    }
    show_bites();
}

// Only a mission's own clean-up of its list waits (its three calls, by where they return to). Whatever else the game takes away, a level's
// end, a district left, goes at once: nothing of the port's may stay in its lists, and he is ours no more from this moment.
bool a_missions(std::uint32_t lr) {
    lr = (lr & ~1u) - kB;
    return lr == 0x461c14 || lr == 0x471a70 || lr == 0x477670;
}
bool (*g_put_to_sleep)(int id) = nullptr;
fright::Table g_fright;
long g_fright_no = 0;
int frightened() { return g_fright.on; }
float g_fright_told = 0;  // s of steps since the last shot whose answers were not told yet, 0: none

int frighten(const float from[3], const float* met, const char* by) {
    if (from == nullptr || !people::finite3(from)) return 0;
    if (met != nullptr && !people::finite3(met)) met = nullptr;
    const float k = pm_now();
    int near = 0, fresh = 0, ours = 0;
    g_fright_no++;
    each_civilian([&](std::uint32_t o) {
        const float at[3] = {rdf(o + 0x20), rdf(o + 0x24), rdf(o + 0x28)};
        if (!people::finite3(at)) return;
        const auto far = [&](const float* p) { return quest::length(Vec3{at[0] - p[0], at[1] - p[1], at[2] - p[2]}) / k; };
        if (far(from) > fright::kNearShooter && (met == nullptr || far(met) > fright::kNearMet)) return;
        const int id = people::id_of(o);
        if (slot_of(id, o) != nullptr) {
            ours++;
            return;
        }
        near++;
        fresh += g_fright.add(o, id, fright::lasts(id, g_fright_no)) ? 1 : 0;
    });
    if (near > 0) g_fright_told = 1e-3f;
    if (near + ours > 0) {
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 fright: %s: %d passers-by near it, %d of them newly frightened, %d left alone (his own); %d frightened now", by, near, fresh, ours, g_fright.on);
    }
    return near;
}
// 1.0.1 (item 91): one look at the street: who sees him, who runs, who stands (vr/react.h). Whoever ran and still sees him runs on.
React react_look(const react::Cause& c) {
    React r;
    if (!c.any() || people::player_now() == 0) return r;
    const std::uint32_t me = people::player_now();
    const float at[3] = {rdf(me + 0x20), rdf(me + 0x24), rdf(me + 0x28)}, k = pm_now();
    if (!people::finite3(at) || !(k > 0)) return r;
    each_civilian([&](std::uint32_t o) {
        const Vec3 to{at[0] - rdf(o + 0x20), at[1] - rdf(o + 0x24), at[2] - rdf(o + 0x28)};
        const float far = quest::length(to) / k;
        if (!std::isfinite(far) || far > c.reach) return;
        const int id = people::id_of(o);
        if (slot_of(id, o) != nullptr) return;
        const Vec3 looks{rdf(o + 0x19c), rdf(o + 0x1a0), rdf(o + 0x1a4)};
        const float way = looks.x * to.x + looks.y * to.y + looks.z * to.z, both = quest::length(looks) * quest::length(to);
        r.near++;
        const react::Does d = react::does(id, c, far, !(both > 1e-6f) || way > -0.2f * both);  // (what he sees: a good half of what is round him)
        if (d == react::kUnseen) r.unseen++;
        if (d == react::kStands) r.stands++;
        if (d != react::kRuns) return;
        r.runs++;
        const bool fresh = g_fright.add(o, id, react::stays(id), react::waits(id, far));
        r.fresh += fresh ? 1 : 0;
        if (fresh && far < r.nearest) r.nearest = far, r.voice = id;
    });
    if (r.fresh > 0 && g_fright_told <= 0) g_fright_told = 1e-3f;
    return r;
}
long eaten_ever() { return g_eaten_ever; }
bool holds_civilian() {
    for (const Slot& s : g_slot) if (s.id != 0 && s.civ && !s.dead && s.how != kNone) return true;
    return false;
}
bool fright_hook(Cpu& cpu) {
    if (g_fright.on == 0) return false;  // (each passer-by asks several things a step: nothing more to do than this)
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[2] != fright::kAsks) return false;
    fright::Table::Mark* m = g_fright.of(r[0]);
    if (m == nullptr) return false;
    if (!people::civilian(r[0]) || people::id_of(r[0]) != m->id || slot_of(m->id, r[0]) != nullptr) {
        g_fright.drop(*m);  // (his place is another's now, or he is in a hand)
        return false;
    }
    g_fright.yes(*m);
    r[0] = 1;
    return true;
}
static void fright_step(float dt) {
    g_fright.step(dt);
    if (g_fright_told > 0 && (g_fright_told += dt) > 2.0f) {
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 fright: in the 2 s after it %d of them asked and were told yes, %ld times%s", g_fright.people, g_fright.answers,
                        g_fright.people == 0 ? " (NOBODY ASKED: the hook at 0x24d094 does not reach them)" : "");
        g_fright_told = 0, g_fright.answers = 0, g_fright.people = 0;
        for (fright::Table::Mark& m : g_fright.mark) m.answered = false;
    }
}

bool remove_hook(Cpu& cpu) {
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || g_removing) return false;
    Slot* s = slot_of(static_cast<int>(r[1]));
    if (s == nullptr) return false;
    if (s->civ || !a_missions(r[14]) || !calls()) {
        TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 people: #%d: the game takes %s %d away, %s (asked from 0x%x): gone from the hand", s->use.no, kind(*s), s->id, kHowNames[s->how], (r[14] & ~1u) - kB);
        ends(*s, "the game took him away");
        g_st.lost++;
        event(kLost, *s);
        *s = Slot{};
        return false;
    }
    if (!s->gone_after) LOGI("vr: 1.0.1 people: the mission takes %d away: he stays till he is let go", s->id);
    s->gone_after = true;
    g_st.kept++;
    return true;
}

int standing(const float from[3], const float way[3], float reach, Stands* out, int most) {
    int n = 0;
    const float k = pm_now();
    each_person([&](std::uint32_t o, bool civ) {
        if (!shown(o) || down(o) || most <= 0) return;
        Stands s;
        for (int i = 0; i < 3; i++) s.feet[i] = rdf(o + 0x20 + 4u * static_cast<std::uint32_t>(i));
        if (!people::finite3(s.feet)) return;
        // (his middle against the line)
        Vec3 d{(s.feet[0] - from[0]) / k, (s.feet[1] - from[1]) / k, (s.feet[2] - from[2]) / k + 0.9f};
        const Vec3 w{way[0], way[1], way[2]};
        s.along = d.x * w.x + d.y * w.y + d.z * w.z;
        const float off = quest::length(d - w * s.along);
        if (!(s.along > 0.0f && s.along < reach && off < 1.6f + 0.06f * s.along)) return;
        s.id = people::id_of(o), s.civilian = civ || people::civilian(o);
        int at = n < most ? n : most;
        while (at > 0 && out[at - 1].along > s.along) at--;
        if (at >= most) return;
        for (int i = std::min(n, most - 1); i > at; i--) out[i] = out[i - 1];
        out[at] = s;
        n = std::min(n + 1, most);
    });
    return n;
}

int around(const float at[3], float reach, Stands* out, int most) {
    int n = 0;
    if (!people::finite3(at) || most <= 0) return 0;
    const float k = pm_now();
    each_person([&](std::uint32_t o, bool civ) {
        if (!shown(o) || down(o)) return;
        Stands s;
        for (int i = 0; i < 3; i++) s.feet[i] = rdf(o + 0x20 + 4u * static_cast<std::uint32_t>(i));
        if (!people::finite3(s.feet)) return;
        s.along = quest::length(Vec3{(s.feet[0] - at[0]) / k, (s.feet[1] - at[1]) / k, (s.feet[2] - at[2]) / k + 0.9f});
        if (!(s.along < reach)) return;
        s.id = people::id_of(o), s.civilian = civ || people::civilian(o);
        int to = n < most ? n : most;
        while (to > 0 && out[to - 1].along > s.along) to--;
        if (to >= most) return;
        for (int i = std::min(n, most - 1); i > to; i--) out[i] = out[i - 1];
        out[to] = s;
        n = std::min(n + 1, most);
    });
    return n;
}

bool boss(int id) { return people::boss(people::by_id(id)); }

bool trunk(int id, Trunk& out) {
    struct Known {  // (his joints are looked for once: a walk of some hundred nodes)
        int id = 0;
        std::uint32_t obj = 0, table = 0, root = 0;
        std::uint32_t node[kJoints] = {};
    };
    static Known s_known[12];
    static int s_next = 0;
    const std::uint32_t o = id != 0 ? people::by_id(id) : 0;
    if (!object(o) || people::id_of(o) != id) return false;
    Known* k = nullptr;
    for (Known& q : s_known) if (q.id == id && q.obj == o && q.table == rd(o) && q.root == rd(o + 0x178)) k = &q;
    if (k == nullptr) {
        k = &s_known[s_next], s_next = (s_next + 1) % 12;
        *k = Known{};
        k->id = id, k->obj = o, k->table = rd(o), k->root = rd(o + 0x178);
        if (object(k->root)) find_joints(k->root, k->node);
    }
    Vec3 feet, head;
    body_line(o, feet, head);
    if (!sane(feet) || !sane(head)) return false;
    Vec3 hips = feet + (head - feet) * 0.50f, neck = feet + (head - feet) * 0.80f, a, b, c;
    out.joints = node_at(k->node[kJPelvis], a) && node_at(k->node[kJNeck], b) && quest::length(a - hips) < 2.5f && quest::length(b - a) > 0.15f && quest::length(b - a) < 1.0f;
    if (out.joints) hips = a, neck = b, head = node_at(k->node[kJHead], c) && quest::length(c - b) < 0.6f ? c : neck + (neck - hips) * 0.4f;
    const auto give = [](const Vec3& m, float (&w)[3]) { w[0] = m.x * pm_now(), w[1] = m.y * pm_now(), w[2] = m.z * pm_now(); };
    give(hips, out.hips), give(neck, out.neck), give(head, out.head);
    const Vec3 face{rdf(o + 0x19c), rdf(o + 0x1a0), rdf(o + 0x1a4)};
    if (pm::finite(face) && std::fabs(quest::length(face) - 1) < 0.1f) out.face[0] = face.x, out.face[1] = face.y, out.face[2] = face.z;
    return true;
}

}  // namespace tvr::people_hold
