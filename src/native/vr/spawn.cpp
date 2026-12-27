// SPDX-License-Identifier: GPL-3.0-or-later
// spawn.h has the story.
#include "vr/spawn.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "core/crash.h"
#include "core/log.h"
#include "vr/people_guest.h"
#include "vr/people_hold.h"
#include "vr/people_motion.h"  // (Vec3)
#include "vr/swing_drive.h"

namespace tvr::spawn {
namespace {
using namespace people;
using quest::Vec3;
constexpr std::uint32_t kNew = 0x1a63ac, kMake = 0x41aae8, kModel = 0x28ca70, kSetPlace = 0x266214, kRemove = 0x4192f0, kOutOfSet = 0x2abdf8;
constexpr std::uint32_t kActive = 0x147, kInSet = 0x5d, kBeaten = 0x280, kPart = 0x164, kAimed = 0x80;  // (his part +0x80: the id he aims at, 0x1df020)
struct One {
    int id = 0, type = 0;
    std::uint32_t obj = 0;
    double at = 0, fell = 0;
    bool joined = false, told = false;
    const char* leave = nullptr;  // he goes as soon as he may (a hand of his holds him now)
} g_one[kMost];
In g_in;
Order g_order;
int g_coming = 0, g_nth = 0, g_tries = 0, g_beaten = 0;
double g_next = 0;
bool g_bad = false;
const char* g_why = "";
std::uint32_t g_ground = 0, g_player = 0;  // the game's own memory for the calls' answers and places

double clock_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool can_call() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseSpawnCall);
    if (s_blocked) TVR_LOG_LIMITED(1, kWarn, "vr: 1.0.1 spawn: nobody is made this run: the last run crashed as the port made somebody");
    return g_host.cpu_call != nullptr && !s_blocked;
}
bool calls() { return can_call() && !g_bad; }  // (somebody new; those there are taken away whatever went wrong)
struct Told {                                  // item 88: 10 s of it
    long asked = 0, refused = 0, made = 0, gone = 0, blind = 0;
    double most_ms = 0, at = 0;
} g_told;
std::uint32_t call(std::uint32_t at, std::initializer_list<std::uint32_t> args) {
    using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
    std::uint32_t a[4] = {};
    std::copy(args.begin(), args.end(), a);
    crash::Phase phase(crash::kPhaseSpawnCall);
    return reinterpret_cast<CallFn>(g_host.cpu_call)(at, a, args.size());
}
void off(const char* what) {
    g_bad = true, g_coming = 0;
    g_why = "The game would not make them. The log says why.";
    TVR_LOG_LIMITED(4, kWarn, "vr: 1.0.1 spawn: WRONG: %s: nobody more is made in this run", what);
}
const char* name_of(int type) {
    for (const Type& t : kTypes) if (t.id == type) return t.name;
    return "?";
}
int count() {
    int n = 0;
    for (const One& o : g_one) n += o.id != 0 ? 1 : 0;
    return n;
}
bool there(const One& o) { return o.id != 0 && by_id(o.id) == o.obj && common_enemy(o.obj); }
bool code(std::uint32_t fn) { return fn >= kB + 0x10000u && fn < kB + 0x12f0000u; }

// Out of his set, off his aim, switched off, out of the game: as its quests clean up (0x47193c).
void take_away(One& o, const char* why) {
    if (o.id != 0 && by_id(o.id) == o.obj) {  // (whatever he is: he is ours)
        if (people_hold::has(o.id)) return void(o.leave = why);  // (in his hand: when he lets go)
        const std::uint32_t player = player_now(), objects = rd(kObjectsAt + kB), sleep = rd(rd(o.obj) + 0x74);
        if (player == 0 || !object(objects) || !can_call() || !code(sleep)) return void(o.leave = why);
        if (rd8(o.obj + kInSet) != 0) call(kOutOfSet + kB, {player, o.obj});
        const std::uint32_t aim = rd(rd(player) + 0x7c), part = rd(player + kPart);  // (only if it is him he aims at, as 0x2af424: a body that goes leaves his fight alone)
        if (code(aim) && object(part) && rd(part + kAimed) == static_cast<std::uint32_t>(o.id)) call(aim, {player, 0});
        call(sleep, {o.obj, 0});
        call(kRemove + kB, {objects, static_cast<std::uint32_t>(o.id)});
        if (by_id(o.id) != 0) off("one taken away is still in the game's list");
    }
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 spawn: %s %d is gone after %.0f s: %s", name_of(o.type), o.id, clock_now() - o.at, why);
    g_told.gone++;
    o = One{};
}

// The middle of the rings: where he looked, no further than he sees (a wall before it: just this side of it), and how high the ground is
// that he stands on or hangs over: nobody is put behind a wall, or on another floor.
Vec3 g_mid;
float g_level = 0;
void middle() {
    const float per = std::max(1.0f, g_order.per_metre);
    const auto m = [&](const float* v) { return Vec3{v[0], v[1], v[2]} * (1 / per); };
    const Vec3 up = m(g_order.up) * per, feet = m(g_order.feet), eye = feet + up * 1.4f, to = m(g_order.at) + up * 1.4f;
    const auto ray = [&](const Vec3& p, const Vec3& q, Vec3& hit) {
        const float f[3] = {p.x * per, p.y * per, p.z * per}, t[3] = {q.x * per, q.y * per, q.z * per};
        float h[3];
        const int met = swing_drive_world_ray(f, t, h);
        hit = m(h);
        return met;
    };
    const auto high = [&](const Vec3& p) { return p.x * up.x + p.y * up.y + p.z * up.z; };
    Vec3 hit;
    g_mid = to - up * 1.4f;
    if (ray(eye, to, hit) == 1) {
        const Vec3 way = hit - eye;
        const float l = quest::length(way);
        g_mid = feet + way * (std::max(0.0f, l - 0.6f) / std::max(0.01f, l));
        g_told.blind++;
        LOGI("vr: 1.0.1 spawn: a wall %.1f m before him: they come this side of it", static_cast<double>(l));
    }
    g_level = ray(feet + up * 0.5f, feet - up * 14.0f, hit) == 1 ? high(hit) : high(feet);
}
// A place for the nth: rings round where he looked, on the ground, seen from its middle, away from him and the others.
bool place_for(int tried, Vec3& out) {
    const float per = std::max(1.0f, g_order.per_metre);
    const auto m = [&](const float* v) { return Vec3{v[0], v[1], v[2]} * (1 / per); };
    const Vec3 up = m(g_order.up) * per, mid = g_mid, feet = m(g_order.feet);
    Vec3 x = std::fabs(up.z) > 0.5f ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
    const Vec3 y{up.y * x.z - up.z * x.y, up.z * x.x - up.x * x.z, up.x * x.y - up.y * x.x};
    const float a = 2.39996f * static_cast<float>(tried), r = kApart * std::sqrt(static_cast<float>(tried));
    const Vec3 at = mid + x * (r * std::cos(a)) + y * (r * std::sin(a));
    const auto ray = [&](const Vec3& p, const Vec3& q, Vec3& hit) {
        const float f[3] = {p.x * per, p.y * per, p.z * per}, t[3] = {q.x * per, q.y * per, q.z * per};
        float h[3];
        const int met = swing_drive_world_ray(f, t, h);
        hit = m(h);
        return met;
    };
    Vec3 ground, wall;
    if (ray(at + up * 2.0f, at - up * 14.0f, ground) != 1) return false;
    if (std::fabs(ground.x * up.x + ground.y * up.y + ground.z * up.z - g_level) > kFloor) return false;  // (another floor, a roof, a pit)
    if (tried > 0 && ray(mid + up * 1.0f, ground + up * 1.0f, wall) != 0) return false;
    if (ray(ground + up * 0.2f, ground + up * 1.9f, wall) != 0) return false;  // (a roof on his head)
    if (quest::length(ground - feet) < kNearest) return false;
    for (const One& o : g_one) {
        if (o.id == 0 || !there(o)) continue;
        const float p[3] = {rdf(o.obj + 0x20), rdf(o.obj + 0x24), rdf(o.obj + 0x28)};
        if (quest::length(m(p) - ground) < 0.8f * kApart) return false;
    }
    out = ground;
    return true;
}

bool make(const Vec3& at) {
    One* free = nullptr;
    for (One& o : g_one) if (o.id == 0) free = &o;
    const std::uint32_t objects = rd(kObjectsAt + kB);
    if (free == nullptr || !object(objects) || !calls()) return false;
    if (g_ground == 0) {
        g_ground = call(kNew + kB, {64u});
        if (!object(g_ground)) return g_ground = 0, off("no memory of the game's"), false;
    }
    const int type = type_for(g_order.type, g_nth);
    const float per = std::max(1.0f, g_order.per_metre);
    wr(g_ground, 0);
    const auto t0 = std::chrono::steady_clock::now();
    const std::uint32_t obj = call(kMake + kB, {objects, static_cast<std::uint32_t>(type), g_ground});
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!object(obj)) return off("the factory gave nobody"), false;
    const int id = id_of(obj);
    TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 spawn: %s (type %d) made in %.1f ms: id %d (told %d), table %x, hurt %x", name_of(type), type, ms, id, static_cast<int>(rd(g_ground)), rd(obj),
                    rd(rd(obj) + 0x30));
    g_told.made++, g_told.most_ms = std::max(g_told.most_ms, ms);
    if (id == 0 || by_id(id) != obj) return off("he is not in the game's list"), false;
    One& o = *free;
    o = One{}, o.id = id, o.type = type, o.obj = obj, o.at = clock_now();
    const std::uint32_t vt = rd(obj), show = rd(vt + 0x78), face = rd(vt + 0xdc);
    if (!common_enemy(obj) || !slot_is(obj, 0xd8, kSetPlace) || !code(show) || !code(face)) {
        off("he is no common enemy as this port knows them");
        take_away(o, "not one the port knows");
        return false;
    }
    call(show, {obj, 1});
    wr8(obj + kActive, 1);
    const std::uint32_t pos = g_ground + 16, dir = g_ground + 32;
    const Vec3 p = at * per, feet{g_order.feet[0], g_order.feet[1], g_order.feet[2]}, up{g_order.up[0], g_order.up[1], g_order.up[2]};
    Vec3 d = feet - p;
    d = d - up * (d.x * up.x + d.y * up.y + d.z * up.z);
    const float l = quest::length(d);
    d = l > 1e-3f ? d * (1 / l) : Vec3{1, 0, 0};
    const float v[6] = {p.x, p.y, p.z, d.x, d.y, d.z};
    for (std::uint32_t i = 0; i < 3; i++) {
        std::uint32_t a, b;
        std::memcpy(&a, &v[i], 4), std::memcpy(&b, &v[3 + i], 4);
        wr(pos + 4 * i, a), wr(dir + 4 * i, b);
    }
    call(kSetPlace + kB, {obj, pos});
    call(kModel + kB, {obj, 0, 0});
    call(face, {obj, dir, 1, 0});
    const Vec3 is{rdf(obj + 0x20), rdf(obj + 0x24), rdf(obj + 0x28)};
    if (!(quest::length(is - p) < 0.5f * per)) {
        off("he does not stand where he was put");
        take_away(o, "not in his place");
        return false;
    }
    return true;
}
}  // namespace

int type_for(const char* key, int nth) {
    for (const Type& t : kTypes) if (key != nullptr && std::strcmp(t.key, key) == 0) return t.id;
    return kTypes[(nth % kTypeN + kTypeN) % kTypeN].id;
}
bool ours(int id) {
    for (const One& o : g_one) if (id != 0 && o.id == id) return true;
    return false;
}
void frame(const In& in) { g_in = in; }
int want(const Order& o) {
    const int room = kMost - count() - g_coming;
    g_why = "";
    if (!calls()) g_why = "Not possible in this run of the game. The log says why.";
    else if (g_in.mission) g_why = "Not during a mission.";
    else if (room <= 0) g_why = "Eight are here already, the beaten ones too.";
    g_told.asked++;
    if (g_why[0] != 0) {
        g_told.refused++;
        LOGI("vr: 1.0.1 spawn: %d of \"%s\" asked for and none comes: %s (%d here, %d on the way)", o.count, o.type, g_why, count(), g_coming);
        return 0;
    }
    g_order = o, g_order.type[sizeof g_order.type - 1] = 0;
    g_tries = 0;
    const int n = std::clamp(o.count, 1, room);
    g_coming += n;
    LOGI("vr: 1.0.1 spawn: %d of \"%s\" asked for, %d here", n, g_order.type, count());
    return n;
}
int clear(const char* why) {
    g_coming = 0;
    for (One& o : g_one) if (o.id != 0) take_away(o, why);
    return count();
}
void step() {
    const std::uint32_t player = player_now();
    if (player != g_player) {  // (a level, a load: the game took them all with it)
        g_player = player, g_coming = 0, g_beaten = 0;
        for (One& o : g_one) o = One{};
    }
    if (player == 0 || (g_coming == 0 && count() == 0)) return;
    if (g_in.mission) return void(clear("a mission begins"));
    const double now = clock_now();
    if (now - g_told.at > 10) {
        if (g_told.at > 0) {
            LOGI("vr: 1.0.1 spawn over 10 s: %d here, %d on the way; asked %ld times (%ld refused), %ld made (%.1f ms the longest), %ld gone, %ld times a wall before him%s", count(), g_coming,
                 g_told.asked, g_told.refused, g_told.made, g_told.most_ms, g_told.gone, g_told.blind, g_bad ? "; NOBODY MORE IS MADE in this run" : "");
        }
        g_told = Told{}, g_told.at = now;
    }
    const float per = std::max(1.0f, g_in.per_metre);
    const Vec3 me{rdf(player + 0x20), rdf(player + 0x24), rdf(player + 0x28)};
    for (One& o : g_one) {
        if (o.id == 0) continue;
        if (!there(o)) {
            TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 spawn: %d: the game took him away after %.0f s", o.id, now - o.at);
            o = One{};
            continue;
        }
        if (o.leave != nullptr) {
            take_away(o, o.leave);
            continue;
        }
        const Vec3 at{rdf(o.obj + 0x20), rdf(o.obj + 0x24), rdf(o.obj + 0x28)};
        if (rd8(o.obj + kBeaten) != 0) {
            if (o.fell == 0) o.fell = now, g_beaten++;
            if (now - o.fell > kBody) take_away(o, "beaten");
            continue;
        }
        if (quest::length(at - me) > kFar * per) {
            take_away(o, "far away");
            continue;
        }
        if (!o.joined && rd8(o.obj + kInSet) != 0) {
            o.joined = true;
            TVR_LOG_LIMITED(100, kInfo, "vr: 1.0.1 spawn: %d fights by the game's own rules %.1f s after he came", o.id, now - o.at);
        } else if (!o.joined && !o.told && now - o.at > 6) {
            o.told = true;
            TVR_LOG_LIMITED(20, kWarn, "vr: 1.0.1 spawn: WRONG: %d is not in his fight 6 s after he came (%.1f m off, flags %x, state %x): he only stands there", o.id,
                            static_cast<double>(quest::length(at - me) / per), rd(o.obj + 0x14c), rd(o.obj + 0x2fc));
        }
    }
    if (g_coming <= 0 || !g_in.may || now < g_next) return;
    Vec3 at;
    if (g_tries == 0) middle();
    for (int k = 0; k < 4; k++) {  // (a few rays a step, no more)
        if (g_tries >= 60) {
            g_why = "No free ground there for all of them.";
            LOGI("vr: 1.0.1 spawn: no ground for %d of them near there", g_coming);
            g_coming = 0;
            return;
        }
        if (!place_for(g_tries++, at)) continue;
        g_next = now + kPause;
        if (make(at)) g_coming--, g_nth++;
        return;
    }
}
State state() {
    State s;
    s.coming = g_coming, s.beaten = g_beaten, s.why = g_why;
    for (const One& o : g_one) s.here += o.id != 0 && o.fell == 0 ? 1 : 0;
    return s;
}

}  // namespace tvr::spawn
