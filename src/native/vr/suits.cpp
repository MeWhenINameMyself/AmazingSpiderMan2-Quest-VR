// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/suits.h"

#include <atomic>
#include <chrono>

#include "core/crash.h"
#include "core/host.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/player.h"  // guest_read

namespace tvr {
namespace {

constexpr std::uint32_t kBias = kGameLoadBias;
constexpr std::uint32_t kOwner = 0x134fa90, kSave = 0x134fa08, kPlayer = 0x134f4b0;  // the game's globals (pointers)
constexpr std::uint32_t kSavePart = 0x52d9b0, kBodyAgain = 0x2ed03c, kStrengths = 0x1fb378;

SuitTable g_table;
SuitAsk g_ask;  // (set by the frame before the step, on the thread that runs the step)
SuitPicker g_picker;
std::atomic<int> g_worn{-1};
std::atomic<bool> g_shop{false}, g_refused{false};

double clock_now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
std::uint32_t call(std::uint32_t file_address, const std::uint32_t* args, unsigned long n) {
    crash::Phase phase(crash::kPhaseSuitCall);
    return reinterpret_cast<CallFn>(g_host.cpu_call)(file_address + kBias, args, n);
}
bool calls_allowed() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseSuitCall);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "1.0.1 suits: not changed from the VR menu this run: the last run crashed while a suit was put on");
    }
    return g_host.cpu_call != nullptr && !s_blocked;
}

std::uint32_t owner_now() {
    const std::uint32_t o = guest::read_u32(kOwner + kBias);
    return o >= 0x10000u && o <= 0xffffd000u && guest::read_u32(o + 0x29f4) >= 0x10000u ? o : 0;
}
std::uint32_t* suit_word(std::uint32_t owner) { return owner != 0 ? guest_ptr<std::uint32_t>(owner + 0x2a00) : nullptr; }
int id_now(std::uint32_t owner) {
    const std::uint32_t* w = suit_word(owner);
    return w != nullptr ? guarded_get(w) : -1;
}
void id_set(std::uint32_t owner, int id) {
    std::uint32_t* w = suit_word(owner);
    if (w != nullptr) guarded_set(w, id, (static_cast<std::uint32_t>(clock_now() * 1e6) * 2654435761u) | 0x01000001u);
}

thread_local bool t_own_call = false;  // the port's own call of a hooked function is running: its hook lets it through
struct OwnCall {
    const bool before = t_own_call;
    OwnCall() { t_own_call = true; }
    ~OwnCall() { t_own_call = before; }
    OwnCall(const OwnCall&) = delete;
    OwnCall& operator=(const OwnCall&) = delete;
};

void put_on(std::uint32_t owner, std::uint32_t player, int from, int to) {
    const double t0 = clock_now();
    id_set(owner, to);
    {  // his save has it, as the shop's choice is (no money taken, nothing marked as bought)
        const std::uint32_t save = guest::read_u32(kSave + kBias);
        if (save != 0) {
            OwnCall own;
            const std::uint32_t part = save + 0x2b8;
            call(kSavePart, &part, 1);
        }
    }
    call(kBodyAgain, &player, 1);
    const std::uint32_t strengths = guest::read_u32(player + 0x164);
    if (strengths != 0) call(kStrengths, &strengths, 1);
    const int now = id_now(owner);
    g_picker.done(to, now);
    g_worn.store(now, std::memory_order_relaxed);
    g_refused.store(now != to, std::memory_order_relaxed);
    LOGI("1.0.1 suits: %s put on (it was %s), %.1f ms%s", g_table.name(now), g_table.name(from), (clock_now() - t0) * 1000,
         now != to ? "; NOT the one asked for: left alone" : "; in his save too");
}

}  // namespace

void suits_table(const std::string& text) {
    std::string why;
    if (!suit_table_read(text, g_table, &why)) {
        LOGW("1.0.1 suits: assets/suits.txt could not be read (%zu bytes): the suits are the shop's", text.size());
        return;
    }
    LOGI("1.0.1 suits: %zu in the table%s%s", g_table.suits.size(), why.empty() ? "" : "; left out: ", why.c_str());
}
const SuitTable& suits_known() { return g_table; }

void suits_frame(const SuitAsk& ask) { g_ask = ask; }

void suits_step() {
    if (g_host.cpu_call == nullptr || g_table.suits.empty()) return;
    const std::uint32_t owner = owner_now();
    if (owner == 0) return;
    const int worn = id_now(owner);
    g_worn.store(worn, std::memory_order_relaxed);
    if (!calls_allowed()) {
        g_refused.store(g_ask.want >= 0 && g_ask.want != worn, std::memory_order_relaxed);
        return;
    }
    std::uint32_t player = guest::read_u32(kPlayer + kBias);
    // (his body, its model and his strengths there: what the game's change writes on)
    if (player != 0 && (guest::read_u32(player + 0x164) == 0 || guest::read_u32(player + 0x168) == 0 || guest::read_u32(player + 0x178) == 0)) {
        player = 0;
    }
    const double now = g_ask.now;
    const int to = g_picker.step(g_ask, worn, player, now);
    if (to < 0) {
        if (g_ask.want < 0 || g_ask.want == worn) g_refused.store(false, std::memory_order_relaxed);
        return;
    }
    if (g_table.with_id(to) == nullptr || !suit_row_there([](std::uint32_t a) { return guest::read_u32(a); }, owner, to)) {
        g_picker.done(to, -1);
        g_refused.store(true, std::memory_order_relaxed);
        LOGW("1.0.1 suits: %s (%d) has no row to wear: not put on", g_table.name(to), to);
        return;
    }
    put_on(owner, player, worn, to);
}

int suits_worn() { return g_worn.load(std::memory_order_relaxed); }
bool suits_take_shop() { return g_shop.exchange(false, std::memory_order_relaxed); }
bool suits_refused() { return g_refused.load(std::memory_order_relaxed); }
// 0x52d9b0(the save's part): it writes the suit worn into his save. Only listened to: was it the shop?
bool suit_save_hook(Cpu& cpu) {
    if (t_own_call) return false;
    std::uint32_t* r = guest_regs(cpu);
    const std::uint32_t owner = r != nullptr ? owner_now() : 0;
    if (owner == 0) return false;
    const int worn = id_now(owner);
    if (from_the_shop(r[14] - kBias)) {  // the player put one on in the shop (or gave it back): his last word
        g_shop.store(true, std::memory_order_relaxed);
        g_picker.shop = worn >= 0 && worn < kGameSuits ? worn : 0;
        LOGI("1.0.1 suits: %s put on in the game's shop", g_table.name(worn));
    }
    return false;
}

}  // namespace tvr
