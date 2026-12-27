// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/guest.h"

#include <array>
#include <atomic>
#include <utility>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/got.h"
#include "core/log.h"
#include "vr/game_events.h"
#include "vr/suits.h"
#include "vr/web_colour.h"

#include <cstdlib>
#include <sys/system_properties.h>

namespace tvr::guest {
// v1.10 webs::on_model_load receives a guest string handle in r2. Read the same
// handle after Revived has chosen its model. Never call the guest a second time.
static std::atomic<unsigned> silk{0xffffff};
std::uint32_t silk_rgb() { return silk.load(); }
// 0.6.11 (v68): told this run (the game loads silk*.bdae only as the first web leaves: vr/web_colour.h holds the last run's)
static std::atomic<bool> silk_seen{false};
bool silk_known() { return silk_seen.load(); }
// 1.0.0 (session 75b): the suit worn's web, read the way Revived picks it (vr/web_colour.h worn_suit_web), with its
// debug.asm2.suitwebs (else DEBUG_ASM2_SUITWEBS; "0" = silk.bdae, white) read once as Revived does.
bool worn_suit_web(std::uint32_t* id, unsigned* rgb) {
    static const bool on = [] {
        char v[PROP_VALUE_MAX] = {};
        if (__system_property_get("debug.asm2.suitwebs", v) <= 0) {
            const char* e = std::getenv("DEBUG_ASM2_SUITWEBS");
            if (e != nullptr) std::snprintf(v, sizeof v, "%s", e);
        }
        return v[0] != '0';
    }();
    const WornSuitWeb w = tvr::worn_suit_web([](std::uint32_t a) { return read_u32(a); },
                                             [](std::uint32_t a) { return guest_ptr<const char>(a); }, on);
    if (!w.ok) return false;
    *id = w.id;
    *rgb = w.rgb;
    return true;
}
static GuestHook model_load;
static bool observe_model(Cpu& cpu) {
    const bool result = model_load(cpu);
    const auto* regs = guest_regs(cpu);
    if (!regs || regs[2] < 65536 || regs[2] > 0xfffffffc) return result;
    const auto addr = read_u32(regs[2]);
    if (addr < 65536 || addr > 0xffffffdf) return result;
    const char* name = guest_ptr<const char>(addr);
    if (!name || strncasecmp(name, "silk", 4)) return result;
    // main.obb meshes.pak silk*.bdae material RGB, 43672 bytes before EOF.
    // a6915 is dark blue-black rather than white. Use its ETC1 base tint
    // on Symbiote (most common first-subblock texel), Scarlet uses its pure red material.
    // (the table: vr/web_colour.h kSuitWebs, 1.0.0: also read ahead from the suit worn, worn_suit_web)
    for (const auto& m : kSuitWebs) if (!strncasecmp(name, m.model, std::strlen(m.model) + 1)) {
        if (silk.exchange(m.rgb) != m.rgb) LOGI("vr: suit web %s #%06x", m.model, m.rgb);
        silk_seen.store(true);
        break;
    }
    return result;
}

namespace {

using InstallFn = void (*)(void (*)(bool), void (*)(bool));
InstallFn g_original = nullptr;
int g_installed = 0;

// The runtime's JNI_OnLoad loads the game's image into guest memory (elf::load) BEFORE game_hooks::install, and
// compiles ahead of time only around the hooked functions after it (aot::init routes every installed hook's function
// to the JIT): the code is there when the hooks go in, and it is checked then. Once a hook is in, the words at its
// address are the runtime's jump (ldr pc, [pc, #-4]; trampoline), so nothing is read there later.
constexpr int kMaxHooks = 64;  // 0.5.2 has 15; a list longer than this logs the ones left out (0.6.10: 32 -> 40, room for the
                               // UI search and more: the runtime keeps no count of its own, vis3's report, session 34; 1.0.1:
                               // 40 -> 64: 64 bytes each of the runtime's own area, tools/hook_check.py counts them with its own)
const HookSpec* g_spec[kMaxHooks] = {};
std::atomic<int> g_runs[kMaxHooks];

bool run_checked(int i, Cpu& cpu) {
    const HookSpec* h = g_spec[i];
    if (g_runs[i].fetch_add(1, std::memory_order_relaxed) == 0) {
        LOGI("guest: %s at 0x%x runs (the hook works)", h->name, h->address);
    }
    return h->fn(cpu);
}

template <int I>
bool checked_hook(Cpu& cpu) {
    return run_checked(I, cpu);
}

template <int... I>
constexpr std::array<GuestHook, sizeof...(I)> checked_table(std::integer_sequence<int, I...>) {
    return {&checked_hook<I>...};
}
constexpr auto kChecked = checked_table(std::make_integer_sequence<int, kMaxHooks>{});

// The port's hooks (vr/game_events.cpp fills the list: what the game does that the VR side answers).
void install_ours() {
    if (g_host.install_at == nullptr) {
        LOGW("guest: the runtime's hook call is not reachable: the port's game hooks are off");
        return;
    }
    const auto& list = game_hook_list();
    int slot = 0;
    for (size_t i = 0; i < list.size(); i++) {
        const HookSpec& h = list[i];
        if (slot >= kMaxHooks) {
            LOGW("guest: more than %d hooks: %s left out", kMaxHooks, h.name);
            continue;
        }
        // (the file's address in the game: the runtime has it 16 MB up, kGameLoadBias)
        const std::uint32_t w0 = read_u32(h.address + kGameLoadBias);
        const std::uint32_t w1 = read_u32(h.address + kGameLoadBias + 4);
        if ((h.address & 3u) != 0) {
            LOGW("guest: %s at 0x%x is not ARM code: left out", h.name, h.address);
            continue;
        }
        if (w0 == 0 && w1 == 0) {
            LOGW("guest: %s at 0x%x: the game's code is not in memory: left out", h.name, h.address);
            continue;
        }
        if ((h.expect != 0 && w0 != h.expect) || (h.expect2 != 0 && w1 != h.expect2)) {
            LOGW("guest: %s at 0x%x holds %08x %08x, not %08x %08x (another binary): left out", h.name, h.address, w0,
                 w1, h.expect, h.expect2);
            continue;
        }
        if (!runtime_can_move(w0) || !runtime_can_move(w1)) {
            // the runtime would abort the game (0.3.0): never handed to it
            LOGW("guest: %s at 0x%x: the runtime cannot move %08x %08x into a hook: left out", h.name, h.address, w0,
                 w1);
            continue;
        }
        g_spec[slot] = &h;
        g_runs[slot].store(0);
        g_host.install_at(h.address, h.name, kChecked[slot]);
        slot++;
        g_installed++;
    }
    LOGI("guest: %d of the port's %zu game hooks in (each logs when it first runs)", g_installed, list.size());
    ui_search_learn();  // 0.6.11 (p68): while the game's own words are still in memory (Faster game code)
}

void our_install(void (*on_menu)(bool), void (*on_cash)(bool)) {
    if (g_original != nullptr) {
        g_original(on_menu, on_cash);
    }
    install_ours();
}

}  // namespace

bool interpose(const LoadedLib& runtime) {
    void* web = nullptr;
    if (g_host.jit_regs && patch_import(runtime, "_ZN4webs13on_model_loadER3Cpu",
                                         reinterpret_cast<void*>(&observe_model), &web) > 0 && web)
        model_load = reinterpret_cast<GuestHook>(web);
    else LOGW("vr: suit web model unavailable, white strands");
    void* original = nullptr;
    const int n = patch_import(runtime, "_ZN10game_hooks7installEPFvbES1_", reinterpret_cast<void*>(&our_install),
                               &original);
    g_original = reinterpret_cast<InstallFn>(original);
    if (n == 0 || g_original == nullptr) {
        g_original = reinterpret_cast<InstallFn>(g_host.game_hooks_install);
        LOGW("guest: game_hooks::install is not called through an import slot: the port's game hooks are off");
        return false;
    }
    return true;
}

int installed_count() { return g_installed; }

int report_runs(const char* when) {
    std::string line;
    int never = 0, part = 0;
    for (int i = 0; i < kMaxHooks; i++) {
        const HookSpec* h = g_spec[i];
        if (h == nullptr) continue;
        const int runs = g_runs[i].load(std::memory_order_relaxed);
        if (runs == 0) never++;
        char one[160];
        std::snprintf(one, sizeof one, "%s%s 0x%x %d", line.empty() ? "" : "; ", h->name, h->address, runs);
        if (line.size() + std::strlen(one) > 880) {
            LOGI("guest: the hooks' runs %s (%d): %s", when, ++part, line.c_str());
            line.clear();
            std::snprintf(one, sizeof one, "%s 0x%x %d", h->name, h->address, runs);
        }
        line += one;
    }
    LOGI("guest: the hooks' runs %s (%d): %s; %d never ran", when, ++part, line.empty() ? "none in" : line.c_str(), never);
    return never;
}

bool runtime_can_move(std::uint32_t w) {
    // the order of RedMemories' install_fn: the forms it rewrites first, then the four refusals
    if ((w & 0x0f7f0000u) == 0x051f0000u) return true;  // ldr rX, [pc, #imm]: its literal goes with it
    if ((w & 0x0fff0ff0u) == 0x008f0000u && (w >> 28) == 0xeu && (w & 0xfu) != 0xcu) return true;  // add rX, pc, rY
    if ((w >> 24) == 0xeau) return true;                 // b (always): re-aimed
    if ((w & 0x0e000000u) == 0x0a000000u) return false;  // any other branch (b<cond>, bl, blx imm)
    if ((w & 0x000f0000u) == 0x000f0000u) return false;  // bits 16-19 all set (Rn = pc; also bx/blx rX)
    if ((w & 0x0000f000u) == 0x0000f000u) return false;  // Rd = pc
    if ((w & 0x0000000fu) == 0x0000000fu) return false;  // Rm = pc
    return true;
}

std::uint32_t read_u32(std::uint32_t address) {
    const auto* p = guest_ptr<const std::uint8_t>(address);
    if (p == nullptr) {
        return 0;
    }
    std::uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

float read_f32(std::uint32_t address) {
    const std::uint32_t u = read_u32(address);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

void write_f32(std::uint32_t address, float value) {
    auto* p = guest_ptr<std::uint8_t>(address);
    if (p != nullptr) {
        std::memcpy(p, &value, 4);
    }
}

}  // namespace tvr::guest
