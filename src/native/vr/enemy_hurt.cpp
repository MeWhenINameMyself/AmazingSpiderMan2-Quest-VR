// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 85, notes/swarm/session93/rule85.md): the game's own damage, called for the new moves. Every address is
// read in the game's code (work75/people92/report.md 1); the order of the calls is the game's own (0x29ca78, its smallest script blow):
//   info = new 0x210 bytes, once; ctor 0x1b8b54(info); its fields written; 0x1fc1cc(part, info); dtor 0x1b90f0(info)
// ... which takes the life, gives the combo and the hit its due (attacker = the player), plays the reaction. At life 0 the player's own
// sweep 0x2af424 is run at once (the game runs it as each attack of his ends): the dead byte every quest looks at, the kill and trophy
// counters, out of the enemies' set. If the byte is still 0 then: the game's setter of it, 0x275bdc.
#include "vr/enemy_hurt.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

#include "core/crash.h"
#include "core/log.h"
#include "vr/as_attack.h"  // 1.0.1 (item 102)
#include "vr/people_guest.h"

namespace tvr::enemy_hurt {
namespace {

using people::kB;
using people::rd;
using people::rd8;

constexpr std::uint32_t kNew = 0x1a63ac, kInfoCtor = 0x1b8b54, kInfoDtor = 0x1b90f0, kBlow = 0x1fc1cc, kSweep = 0x2af424, kSetDead = 0x275bdc;
constexpr std::uint32_t kInfoBytes = 0x210;
// the blow's fields (each one of the game's guarded values)
constexpr std::uint32_t kReaction = 0x10, kDamage = 0x30, kAttacker = 0x60, kSpecial = 0xd0, kAttack = 0x108, kTakeAll = 0x118, kDouble = 0x128;
constexpr int kQueue = 16, kResults = 32;
constexpr double kWaits = 0.6;  // s a blow waits out a scene before it is refused

struct Ask {
    long no = 0;
    int id = 0;
    Move move = kThrown;
    float punches = 0;
    double at = 0;
    bool quiet = false;
};
std::mutex g_m;
Ask g_asks[kQueue];
int g_ask_n = 0;
long g_no = 0;
Result g_results[kResults];
int g_result_n = 0;
Result g_told[32];     // the last ones, for answered()
int g_told_n = 0;
Ended g_ended;
std::atomic<bool> g_may{false};
std::atomic<float> g_punch{0};
// the game's thread alone
std::uint32_t g_info = 0, g_player = 0;
bool g_inside = false, g_bad = false, g_proven = false;
Stats g_st;

double clock_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

bool calls() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseHurtCall);
    if (s_blocked) TVR_LOG_LIMITED(1, kWarn, "vr: 1.0.1 hurt: the new moves hurt nobody this run: the last run crashed in one of their blows");
    return g_host.cpu_call != nullptr && !s_blocked && !g_bad;
}
std::uint32_t call(std::uint32_t fn, const std::uint32_t* args, unsigned long n) {
    using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
    crash::Phase phase(crash::kPhaseHurtCall);
    return reinterpret_cast<CallFn>(g_host.cpu_call)(fn + kB, args, n);
}
void off(const char* what) {
    g_bad = true;
    g_st.odd++;
    TVR_LOG_LIMITED(3, kWarn, "vr: 1.0.1 hurt: WRONG: %s: the new moves hurt nobody for the rest of this run", what);
}

void answer(const Result& r) {
    std::lock_guard<std::mutex> hold(g_m);
    if (g_result_n < kResults) g_results[g_result_n++] = r;
    g_told[g_told_n++ % 32] = r;
}

// The attack id as his own table has it (0xd8 bytes a record, its id at +0xa8), else the first record's: with one that is not
// there the game would count nothing.
int attack_of(std::uint32_t player, int want) {
    const std::uint32_t from = rd(player + 0x4f8), to = rd(player + 0x4fc);
    if (!people::object(from) || to <= from || to - from > 0xd8u * 400u) return -1;
    for (std::uint32_t r = from; r + 0xd8 <= to; r += 0xd8) {
        if (static_cast<int>(rd(r + 0xa8)) == want) return want;
    }
    return static_cast<int>(rd(from + 0xa8));
}

Facts facts_of(int id, std::uint32_t player, std::uint32_t& e) {
    Facts f;
    f.calls = calls();
    f.scene = player == 0 || !g_may.load(std::memory_order_relaxed);
    e = player != 0 ? people::by_id(id) : 0;
    f.found = people::object(e) && e != player && people::id_of(e) == id;
    if (!f.found) return f;
    f.civilian = people::civilian(e);
    f.boss = people::boss(e);
    f.common = people::common_enemy(e);
    f.boss_fights = f.boss && rd8(e + 0x5d) != 0 && (rd(player + 0x30c) & 1u) != 0;
    f.dead = rd8(e + 0x280) != 0;
    f.immune = rd8(e + 0x3ec) != 0;
    f.punch = g_punch.load(std::memory_order_relaxed);
    const std::uint32_t part = rd(e + 0x164);
    f.read = people::life(part, f.health);
    if (float most = 0; f.read && !(f.punch > 0) && people::most_life(part, most)) f.punch = most * 0.12f;  // (none given yet this run: as strength() takes it; a boss keeps his last two then too)
    if (f.read) {
        std::int32_t v = 0;
        if (people::guarded(part + 0x60, v)) f.least_percent = v;
        if (people::guarded(part + 0x70, v)) f.least = v;
    }
    return f;
}

bool fill(std::uint32_t player, const Row& row, bool ends, float damage, bool quiet) {
    for (std::uint32_t at : {kReaction, kDamage, kAttacker, kSpecial, kAttack, kTakeAll, kDouble}) {
        std::int32_t v = 0;
        if (!people::guarded(g_info + at, v)) return false;  // (not the blow as read: never sent)
    }
    const int attack = attack_of(player, row.attack);
    return attack >= 0 && people::put_guarded(g_info + kReaction, static_cast<std::uint32_t>(quiet ? kOnlyDamage : row.type)) &&
           people::put_guarded(g_info + kAttacker, rd(player + 0x18)) && people::put_guarded(g_info + kSpecial, static_cast<std::uint32_t>(row.special)) &&
           people::put_guarded(g_info + kAttack, static_cast<std::uint32_t>(attack)) && people::put_guarded(g_info + kDamage, damage) &&
           people::put_guarded(g_info + kTakeAll, ends ? 1u : 0u) && people::put_guarded(g_info + kDouble, 0u);
}

void blow(const Ask& a, std::uint32_t player, std::uint32_t e, const Facts& f) {
    const Row& row = f.boss ? kBossRow : kRows[a.move];
    const bool ends = row.ends;
    const std::uint32_t part = rd(e + 0x164);
    Result r;
    r.no = a.no, r.id = a.id, r.move = a.move, r.before = f.health;
    // (item 99) his guard up (the game's hurt, 0x314b40: vr/fight_signs.h, 9): it gives the life back
    const bool guard = !f.boss && rd8(e + 0x2f4) != 0 && rd8(e + 0x3d9) != 0 && rd8(e + 0x344) != 0 && static_cast<int>(rd(e + 0x3dc)) > 0;
    const bool first = !g_proven;
    const auto t = std::chrono::steady_clock::now();
    if (g_info == 0) {
        const std::uint32_t bytes = kInfoBytes;
        if (first) LOGI("vr: 1.0.1 hurt: the first blow of the port's in this run: the game's memory for it (0x%x)", kNew);
        g_info = call(kNew, &bytes, 1);
        if (!people::object(g_info) || guest_ptr<std::uint8_t>(g_info) == nullptr) return g_info = 0, off("the game gave no memory");
        std::memset(guest_ptr<std::uint8_t>(g_info), 0, kInfoBytes);
    }
    if (first) LOGI("vr: 1.0.1 hurt: ... its empty blow (0x%x)", kInfoCtor);
    call(kInfoCtor, &g_info, 1);
    float most = 0;
    people::most_life(part, most);
    const float damage = ends ? f.health : strength(a.punches, f.punch, most > 0 ? most : f.health, f.boss);
    if (!fill(player, row, ends, damage, a.quiet)) {
        call(kInfoDtor, &g_info, 1);
        r.why = kNoCalls;
        answer(r);
        return off("the game's blow is not as it was read");
    }
    if (ends) {
        bool untouchable = false;  // (getting up, launched: the game takes that off for its own ends too)
        if (people::guarded_flag(part + 0x118, untouchable) && untouchable) people::put_guarded(part + 0x118, 0u);
        if (guard) {  // (his points are a plain number; in his hand, in his webs: a shield is no help)
            // (an electric baton's points never end in the game: that is a shield's way, his clips changed by names a baton's data has not. Its
            // current goes, as the game's own counter takes it: 0x3168e8)
            if (electric(rd(e + 0x1c))) people::wr8(e + 0x2f4, 0), people::wr(e + 0x2f0, 0u);
            else people::wr(e + 0x3dc, 0u);
            TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.1 hurt: \"%s\" goes past enemy %d's guard", kRows[a.move].name, a.id);
        }
    }
    if (first) LOGI("vr: 1.0.1 hurt: ... the game's damage on enemy %d (0x%x)", a.id, kBlow);
    g_inside = true;
    const std::uint32_t args[2] = {part, g_info};
    call(kBlow, args, 2);
    g_inside = false;
    if (first) LOGI("vr: 1.0.1 hurt: ... taken; its end (0x%x)", kInfoDtor);
    call(kInfoDtor, &g_info, 1);
    r.after = r.before;
    if (people::by_id(a.id) == e && rd(e + 0x164) == part) {
        people::life(part, r.after);
        r.guarded = guard && r.after > 0 && !(r.after < r.before), r.guard = r.guarded ? static_cast<int>(rd(e + 0x3dc)) : 0;
    }
    if (!(r.after > 0)) {
        if (first) LOGI("vr: 1.0.1 hurt: ... the player's count of those he beat (0x%x)", kSweep);
        {
            // (item 102) tied by hand is sealed in the web, a blast is a wide blow: the game's two achievements ask which attack it was
            const AsAttack as(player, a.move == kTied ? 3 : a.move == kBlast ? 2 : 0);
            call(kSweep, &player, 1);
        }
        r.counted = rd8(e + 0x280) != 0;
        if (!r.counted) {
            const std::uint32_t dead[2] = {e, 1};
            call(kSetDead, dead, 2);
        }
        r.ended = rd8(e + 0x280) != 0;
        g_ended.add(a.id);
    }
    g_proven = true;
    r.left = static_cast<int>(rd(player + 0x564));
    if (r.left < 0 || r.left > 64) r.left = 0;
    const float us = static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() * 1e6);
    g_st.blows++, g_st.took += std::max(0.0f, r.before - r.after), g_st.us_most = std::max(g_st.us_most, us);
    TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 hurt: %s on %s %d: health %.1f -> %.1f by the game (of %.0f; %s, asked %.1f, a punch of his is %.1f; attack %d, reaction %d.%d%s; %.0f ms after it was asked)",
                    kRows[a.move].name, f.boss ? "boss" : "enemy", a.id, r.before, r.after, most, ends ? "all of it" : "by strength", damage, f.punch, attack_of(player, row.attack),
                    a.quiet ? kOnlyDamage : row.type, row.special, a.quiet ? ", quiet" : "", 1000 * (clock_now() - a.at));
    if (r.ended) {
        g_st.ended++, g_st.by_byte += r.counted ? 0 : 1;
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 defeat: %s, counted by the game%s, %d left", kRows[a.move].name, r.counted ? "" : " (its byte alone)", r.left);
    } else if (r.guarded) {
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 hurt: his guard took it: %s on %d: health %.1f as before, his guard has %d points left (state %x)", kRows[a.move].name, a.id, r.after, r.guard, rd(e + 0x2fc));
    } else if (ends || (damage > 0.5f && !(r.after < r.before))) {
        g_st.odd++;
        TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 hurt: WRONG: the game took nothing from %d for \"%s\" (health %.1f, asked %.1f, untouchable %d, least %d or %d%%, state %x)", a.id, kRows[a.move].name,
                        r.after, damage, f.immune, f.least, f.least_percent, rd(e + 0x2fc));
    }
    answer(r);
}

long put(int id, Move move, float punches, bool quiet) {
    if (move < 0 || move >= kMoves) return 0;
    std::lock_guard<std::mutex> hold(g_m);
    if (g_ask_n >= kQueue) return 0;
    g_asks[g_ask_n++] = Ask{++g_no, id, move, punches, clock_now(), quiet};
    return g_no;
}

}  // namespace

long hurt(int id, Move move, float punches, bool quiet) { return put(id, move, punches, quiet); }
long end(int id, Move move) { return move >= 0 && move < kMoves && kRows[move].ends ? put(id, move, 0, false) : 0; }
bool answered(long no, Result& out) {
    std::lock_guard<std::mutex> hold(g_m);
    for (int i = 0; i < std::min(g_told_n, 32); i++) {
        if (g_told[i].no == no) return out = g_told[i], true;
    }
    return false;
}
void may(bool now) { g_may.store(now, std::memory_order_relaxed); }
bool inside() { return g_inside; }
bool works() { return calls(); }
Stats take_stats() {
    const Stats s = g_st;
    g_st = Stats{};
    return s;
}
float punch_now() { return g_punch.load(std::memory_order_relaxed); }

bool ended(int id) {
    std::lock_guard<std::mutex> hold(g_m);
    return g_ended.has(id);
}

int take_results(Result* out, int most) {
    std::lock_guard<std::mutex> hold(g_m);
    const int n = g_result_n < most ? g_result_n : most;
    for (int i = 0; i < n; i++) out[i] = g_results[i];
    for (int i = n; i < g_result_n; i++) g_results[i - n] = g_results[i];
    g_result_n -= n;
    return n;
}

void note_hit(std::uint32_t info) {
    if (g_inside || !people::object(info)) return;
    std::int32_t type = 0;
    float d = 0;
    if (!people::guarded(info + kReaction, type) || type < 5 || type > 7 || !people::guarded(info + kDamage, d) || !(d > 0) || d > 1e5f) return;
    g_punch.store(d, std::memory_order_relaxed);
}

void step() {
    const std::uint32_t player = people::player_now();
    if (player != g_player) {  // (a level, a load: the ids begin again)
        g_player = player;
        std::lock_guard<std::mutex> hold(g_m);
        g_ended.clear();
        g_ask_n = 0;
    }
    const int most = g_proven ? 3 : 1;
    for (int done = 0; done < most;) {
        Ask a;
        {
            std::lock_guard<std::mutex> hold(g_m);
            if (g_ask_n == 0) return;
            a = g_asks[0];
        }
        std::uint32_t e = 0;
        const Facts f = facts_of(a.id, player, e);
        No why = refuse(f, kRows[a.move].ends);
        static double s_boss_shot = -10;
        if (why == kOk && f.boss && a.move == kShot) {
            if (a.at - s_boss_shot < kBossShot && a.at >= s_boss_shot) why = kTooSoon;
            else s_boss_shot = a.at;
        }
        if (why == kInScene && clock_now() - a.at < kWaits) return;  // (it waits a moment: a card, a hit-stop)
        {
            std::lock_guard<std::mutex> hold(g_m);
            if (f.found && f.read && !f.dead && f.health > 0) g_ended.alive(a.id);
            if (kRows[a.move].ends && g_ended.has(a.id)) why = kDeadAlready;
            for (int i = 1; i < g_ask_n; i++) g_asks[i - 1] = g_asks[i];
            g_ask_n--;
        }
        if (why != kOk) {
            Result r;
            r.no = a.no, r.id = a.id, r.move = a.move, r.why = why, r.before = r.after = f.health;
            answer(r);
            g_st.no[why]++;
            if (why == kTooSoon) continue;  // (a gun at a boss: many in a second; the 10 s line counts them)
            TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 hurt: %s on %d refused: %s (health %.1f, beaten %d, untouchable %d, least %d or %d%%, %.0f ms after it was asked)", kRows[a.move].name, a.id,
                            kNoNames[why], f.health, f.dead, f.immune, f.least, f.least_percent, 1000 * (clock_now() - a.at));
            continue;
        }
        blow(a, player, e, f);
        done++;
    }
}

}  // namespace tvr::enemy_hurt
