// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 103, no_webs.h): the game itself begins no web move of one who has none. Inside game_events.cpp's unnamed
// namespace, before its combat hooks. Each place is where the GAME decides (file addresses):
//   0x29c6c0  may he do that skill (r0 the player, r1 the skill; its only callers are his graphs' conditions 0x307e74 to 0x3081a0: each web
//             combo names its own): no, for one that is a web
//   0x29c09c  IsShouldEnterStrap (r0 the player; three in ten after his third blow, his seal type +0x520): never
//   0x282fb4  the web button as his graphs ask for it (web_button, game_events.cpp): never down
//   0x213bac  an effect hung on him or flying from him (r1 the joint, r2 its file): not the web's (nothing reads its answer: its nine
//             callers go on at once)
//   0x4ddf00  a sound (r2 its name): not the web's
//   0x2fa980  an enemy hears an event of the clip he shares (r0 the enemy, r1 its name): "webpullstart" gives him a speed toward the player
//             (his mover, +0x16c: the way +0xa0, units a second +0xac); that speed becomes the player's, toward him
struct NoWebs {
    std::atomic<bool> on{false}, unseen{false};  // (unseen: item 104: a grapple gun's: the webs a mission lends him are neither seen nor heard)
    std::atomic<long> became[no_webs::kBecame] = {};
    std::atomic<long> shot{0};          // (item 104) webs of his the game shot unheard
    std::atomic<long> wrong[96] = {};   // a web skill that began all the same: WRONG, for the log
    no_webs::Dash dash;                 // (the game's thread alone)
    std::uint32_t him = 0;
    bool inside = false;                // the port's own call of 0x2fa980
    long dashes = 0;
    float dash_from = 0;
} g_nw;
constexpr std::uint32_t kMoverOf = 0x16c, kMoverWay = 0xa0, kMoverSpeed = 0xac;

bool no_webs_on() { return g_nw.on.load(std::memory_order_relaxed); }
bool webs_unseen() { return no_webs_on() || g_nw.unseen.load(std::memory_order_relaxed); }
void no_webs_became(no_webs::Became b) { g_nw.became[b].fetch_add(1, std::memory_order_relaxed); }

bool skill_may_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (!no_webs_on() || r == nullptr || r[0] == 0 || r[0] != rd(0x134f4b0 + kBias) || !no_webs::barred(static_cast<int>(r[1]))) return false;
    no_webs_became(no_webs::kComboBlow);
    r[0] = 0;
    return true;
}

bool strap_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (!no_webs_on() || r == nullptr || r[0] == 0 || r[0] != rd(0x134f4b0 + kBias)) return false;
    if (std::uint32_t* type = guest_ptr<std::uint32_t>(r[0] + 0x520); type != nullptr) *type = 0;  // (as the game's own "no" leaves it)
    no_webs_became(no_webs::kStrapNo);
    r[0] = 0;
    return true;
}

bool his_effect_hook(Cpu& cpu) {
    if (!webs_unseen()) return false;
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[2] < 0x10000u || r[0] == 0 || r[0] != rd(rd(0x134f4b0 + kBias) + 0x164)) return false;  // (his own [player + 0x164])
    if (!no_webs::web_effect(guest_ptr<const char>(r[2]))) return false;
    no_webs_became(no_webs::kWebUnseen);
    return true;
}

// `name`: the sound the game begins. True: it is a web's, and he has none.
bool no_webs_sound(const char* name) {
    if (!webs_unseen() || !no_webs::web_sound(name)) return false;
    no_webs_became(no_webs::kWebUnheard);
    if (std::strstr(name, "web_shot") != nullptr || std::strstr(name, "web_fly") != nullptr) g_nw.shot.fetch_add(1, std::memory_order_relaxed);
    return true;
}

void no_webs_stop(std::uint32_t player) {
    if (!g_nw.dash.on && g_nw.him == 0) return;
    g_nw.dash.on = false, g_nw.him = 0;
    const std::uint32_t mover = player != 0 ? rd(player + kMoverOf) : 0;
    if (float* go = mover != 0 && (mover & 3u) == 0 ? guest_ptr<float>(mover + kMoverSpeed) : nullptr; go != nullptr) *go = 0;
}

bool enemy_event_hook(Cpu& cpu) {
    if (!no_webs_on() || g_nw.inside) return false;
    std::uint32_t* r = guest_regs(cpu);
    const char* n = r != nullptr && r[1] >= 0x10000u ? guest_ptr<const char>(r[1]) : nullptr;
    if (n == nullptr || std::strncmp(n, "webpull", 7) != 0) return false;
    const std::uint32_t player = rd(0x134f4b0 + kBias), enemy = r[0];
    if (std::strcmp(n, "webpullend") == 0) {
        no_webs_stop(player);
        return false;  // (the enemy's own end of it as it is)
    }
    if (std::strcmp(n, "webpullstart") != 0 || g_host.cpu_call == nullptr || player == 0 || enemy == 0 || enemy == player) return false;
    const std::uint32_t mover = rd(enemy + kMoverOf);
    float* go = mover != 0 && (mover & 3u) == 0 ? guest_ptr<float>(mover + kMoverSpeed) : nullptr;
    if (go == nullptr) return false;
    // the game's own handler first (his clip, his flags), then its speed is taken from him and becomes the player's
    const std::uint32_t args[2] = {r[0], r[1]};
    using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
    g_nw.inside = true;
    reinterpret_cast<CallFn>(g_host.cpu_call)(0x2fa980 + kBias, args, 2);
    g_nw.inside = false;
    g_nw.dash.begin(*go, combat_clock());
    g_nw.him = enemy;
    const float dx = guest::read_f32(enemy + 0x20) - guest::read_f32(player + 0x20), dy = guest::read_f32(enemy + 0x24) - guest::read_f32(player + 0x24);
    g_nw.dash_from = std::sqrt(dx * dx + dy * dy);
    *go = 0;
    g_nw.dashes++;
    no_webs_became(no_webs::kFarGoes);
    TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 no webs: the counter of one who shoots from %.0f units off: no web pulls him, he goes there himself at %.0f units a second", static_cast<double>(g_nw.dash_from),
                    static_cast<double>(g_nw.dash.speed));
    return true;
}

// Each step of his (player_update_hook): the way to the one he counters, until he is there.
void no_webs_step(std::uint32_t player) {
    if (!g_nw.dash.on) return;
    const std::uint32_t mover = rd(player + kMoverOf);
    float* m = mover != 0 && (mover & 3u) == 0 ? guest_ptr<float>(mover + kMoverWay) : nullptr;
    const float from[3] = {guest::read_f32(player + 0x20), guest::read_f32(player + 0x24), guest::read_f32(player + 0x28)};
    const float to[3] = {guest::read_f32(g_nw.him + 0x20), guest::read_f32(g_nw.him + 0x24), guest::read_f32(g_nw.him + 0x28)};
    float way[3], go = 0;
    if (m == nullptr || !g_nw.dash.step(from, to, combat_clock(), way, go)) {
        no_webs_stop(player);
        return;
    }
    m[0] = way[0], m[1] = way[1], m[2] = way[2], m[3] = go;  // (as 0x40e5bc writes them)
}

// An attack of his begins (combat_enter_hook): a web one of one without webs is wrong, whatever road it came by.
void no_webs_began(int skill) {
    if (!no_webs_on() || !no_webs::barred(skill) || skill >= 96) return;
    g_nw.wrong[skill].fetch_add(1, std::memory_order_relaxed);
    TVR_LOG_LIMITED(20, kWarn, "vr: 1.0.1 no webs: WRONG: %s (skill %d) began all the same", no_webs::skill_name(skill), skill);
}
