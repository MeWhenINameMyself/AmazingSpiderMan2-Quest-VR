// SPDX-License-Identifier: GPL-3.0-or-later
// cheats.h has the story.
#include "vr/cheats.h"

#include <algorithm>
#include <chrono>

#include "core/log.h"
#include "vr/people_guest.h"
#include "vr/people_hold.h"

namespace tvr::cheats {
namespace {
using namespace people;
constexpr std::uint32_t kPart = 0x164, kActive = 0x147, kNoDamage = 0x118, kTakeAll = 0x118, kBeaten = 0x280;
constexpr double kMoves = 2.5;  // s an enemy moves by himself after something happened to him (his fall, his getting up)
Ask g_ask;
Stats g_st;
bool g_flag = false;  // his "takes no damage" is ours
struct Still {
    int id = 0;
    std::uint32_t obj = 0;
    float life = 0;
    double wakes = 0;  // till then he is the game's
    bool on = false;   // his byte is 0 by us
} g_still[64];
int g_still_n = 0;

double clock_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void wake(Still& s) {
    if (s.on && by_id(s.id) == s.obj && s.obj != 0) wr8(s.obj + kActive, 1);
    s.on = false;
}
void wake_all() {
    for (int i = 0; i < g_still_n; i++) wake(g_still[i]);
    g_still_n = 0;
}
// The enemies in the fight with him: the game's set at player+0x554 (game_events.cpp read_enemies has the layout).
template <typename F>
void each_enemy(std::uint32_t player, F&& f) {
    std::uint32_t todo[32], node = rd(player + 0x558);
    int n = 0;
    for (int seen = 0; seen < 256 && (object(node) || n > 0); seen++) {
        while (object(node) && n < 32) todo[n++] = node, node = rd(node + 8);
        if (n == 0) return;
        const std::uint32_t here = todo[--n], o = rd(here + 0x10);
        if (object(o)) f(o);
        node = rd(here + 0xc);
    }
}
// A mission needs him alive, or a script has him: he stays as the game has him.
bool needed(std::uint32_t o, std::uint32_t part) {
    std::int32_t least = 0, percent = 0;
    return rd8(o + 0x3ec) != 0 || (guarded(part + 0x70, least) && least > 0) || (guarded(part + 0x60, percent) && percent > 0 && percent <= 100);
}
long g_steps = 0, g_set_step = -1;  // the blow's record that was given "takes all" last, and when: one record may go to several
std::uint32_t g_set_info = 0;
void still_step(std::uint32_t player, double now) {
    // those there already: gone, his (on a web), hurt, beaten: the game's again
    int left = 0;
    for (int i = 0; i < g_still_n; i++) {
        Still s = g_still[i];
        if (by_id(s.id) != s.obj || !common_enemy(s.obj)) continue;  // (gone: nothing of his is written)
        float life = 0;
        const bool lives = people::life(rd(s.obj + kPart), life) && life > 0 && rd8(s.obj + kBeaten) == 0;
        if (people_hold::has(s.id)) {  // (his byte is people_hold's own now; what it found is put right by froze())
            s.on = false, s.wakes = now + kMoves, s.life = life;
        } else if (!lives) {
            wake(s);
            continue;
        } else {
            if (life < s.life - 0.01f) s.wakes = now + kMoves;
            s.life = life;
            if (now < s.wakes) wake(s);
            else if (rd8(s.obj + kActive) != 0) wr8(s.obj + kActive, 0), s.on = true;
        }
        g_still[left++] = s;
    }
    g_still_n = left;
    each_enemy(player, [&](std::uint32_t o) {
        const int id = id_of(o);
        if (!common_enemy(o) || rd8(o + kActive) == 0 || g_still_n >= 64 || needed(o, rd(o + kPart))) return;
        for (int i = 0; i < g_still_n; i++) if (g_still[i].id == id) return;
        float life = 0;
        if (!people::life(rd(o + kPart), life) || !(life > 0)) return;
        g_still[g_still_n++] = {id, o, life, now + 0.4, false};  // (a moment for his feet to stand)
    });
}
}  // namespace

void frame(const Ask& ask) {
    people_hold::g_put_to_sleep = &froze;
    if (ask.health != g_ask.health || ask.one_hit != g_ask.one_hit || ask.still != g_ask.still) {
        TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 cheats: endless health %s, one hit %s, enemies stand still %s", ask.health ? "ON" : "off", ask.one_hit ? "ON" : "off", ask.still ? "ON" : "off");
    }
    g_ask = ask;
}

void shield_step();
void step() {
    static std::uint32_t s_player = 0;
    const std::uint32_t player = player_now();
    if (player != s_player) s_player = player, g_flag = false, g_still_n = 0;  // (a level, a load: nobody of before is there)
    g_steps++;
    shield_step();
    if (player == 0) return;
    const std::uint32_t part = rd(player + kPart);
    bool on = false;
    if (g_ask.health && object(part) && guarded_flag(part + kNoDamage, on)) {
        if (!on) put_guarded(part + kNoDamage, 1u), g_flag = true;
        float is = 0, most = 0;
        if (life(part, is) && most_life(part, most) && is > 0 && is < most) g_st.full++, put_guarded(part + 0x10, most), tell_life_bar(most, most);
    } else if (g_flag && g_ask.may) {  // (not in a scene: the game may have him untouchable there itself)
        g_flag = false;
        if (object(part)) put_guarded(part + kNoDamage, 0u);
    }
    if (g_ask.still && g_ask.may) still_step(player, clock_now());
    else if (g_still_n > 0) wake_all();
    g_st.still = 0;
    for (int i = 0; i < g_still_n; i++) g_st.still += g_still[i].on ? 1 : 0;
}

void blow_lands(std::uint32_t info, std::uint32_t victim) {
    for (int i = 0; i < g_still_n; i++) if (g_still[i].obj == victim) g_still[i].wakes = clock_now() + kMoves, wake(g_still[i]);  // (he must be awake to be hurt)
    if (!g_ask.one_hit || !object(info) || !object(victim)) return;
    const std::uint32_t part = rd(victim + kPart);
    if (!common_enemy(victim) || !object(part) || needed(victim, part)) {
        if (info == g_set_info && g_steps == g_set_step) put_guarded(info + kTakeAll, 0u);  // (a blow at several: not this one)
        g_st.spared++;
        return;
    }
    if (put_guarded(info + kTakeAll, 1u)) g_st.one++, g_set_info = info, g_set_step = g_steps;
    else g_st.odd++;
}
void blow_taken() {
    if (!g_ask.health) return;
    const std::uint32_t player = player_now(), part = player != 0 ? rd(player + kPart) : 0;
    float most = 0;
    if (object(part) && most_life(part, most) && put_guarded(part + 0x10, most)) g_st.kept++;
    if (most > 0) tell_life_bar(most, most);
}
namespace {
struct { bool up = false; float faces[3] = {}, life = -1; ShieldSeen seen; int since = 0; } g_shield;
}  // namespace
void shield(bool up, const float faces[3]) {
    if (!up || !g_shield.up) g_shield.life = -1;  // (known from the next step on)
    g_shield.up = up, g_shield.since = 0;
    if (up) std::copy(faces, faces + 3, g_shield.faces);
}
bool shield_up() { return g_shield.up; }
void shield_step() {
    if (!g_shield.up) return;
    if (++g_shield.since > 20) return g_shield.up = false, g_shield.life = -1, void();  // (no frame tells it: the VR menu, the headset off: it was up for good)
    const std::uint32_t player = player_now(), part = player != 0 ? rd(player + kPart) : 0;
    float is = 0;
    g_shield.life = object(part) && life(part, is) && is > 0 ? is : -1;
}
void shield_meets(const float* from) {
    if (!g_shield.up || g_shield.life <= 0) return;
    const float c = from == nullptr ? 1.0f : from[0] * g_shield.faces[0] + from[1] * g_shield.faces[1] + from[2] * g_shield.faces[2];
    const std::uint32_t player = player_now(), part = player != 0 ? rd(player + kPart) : 0;
    float is = 0;
    if (!object(part) || !life(part, is)) return;
    if (!(c >= kShieldWide)) {
        g_shield.seen.past++, g_shield.seen.by = c, g_shield.life = std::min(g_shield.life, is);
        return;
    }
    if (is < g_shield.life && put_guarded(part + 0x10, g_shield.life)) g_shield.seen.life += g_shield.life - is;
    if (float most = 0; most_life(part, most)) tell_life_bar(g_shield.life, most);  // (the game has told it the loss)
    g_shield.seen.held++;
}
ShieldSeen shield_seen() {
    const ShieldSeen s = g_shield.seen;
    g_shield.seen = ShieldSeen{};
    return s;
}
bool froze(int id) {
    for (int i = 0; i < g_still_n; i++) if (g_still[i].id == id) return true;
    return false;
}
Stats take_stats() {
    const Stats s = g_st;
    g_st = Stats{}, g_st.still = s.still;
    return s;
}

}  // namespace tvr::cheats
