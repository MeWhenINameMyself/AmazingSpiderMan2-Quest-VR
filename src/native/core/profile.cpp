// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/profile.h"

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <link.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/log.h"

namespace tvr::profile {
namespace {

constexpr int kRate = 200;             // samples a second of the thread's own time
constexpr std::uint32_t kRing = 8192;  // 40 s of them
struct Sample {
    std::uintptr_t pc, lr;
};
Sample g_ring[kRing];
std::atomic<std::uint32_t> g_count{0};
std::atomic<int> g_tid{0};
timer_t g_timer;
bool g_running = false, g_failed = false, g_handler_set = false;

// On the sampled thread, between two of its instructions: two stores, nothing else.
void on_sample(int, siginfo_t*, void* uc) {
    const int saved = errno;
    if (static_cast<int>(syscall(SYS_gettid)) == g_tid.load(std::memory_order_relaxed) && uc != nullptr) {
#if defined(__aarch64__)
        const auto& m = static_cast<ucontext_t*>(uc)->uc_mcontext;
        const std::uint32_t i = g_count.fetch_add(1, std::memory_order_relaxed);
        g_ring[i % kRing] = Sample{static_cast<std::uintptr_t>(m.pc), static_cast<std::uintptr_t>(m.regs[30])};
#endif
    }
    errno = saved;
}

struct Module {
    std::uintptr_t lo = 0, hi = 0, base = 0;
    std::string name;
};

// 0.6.10 (opt65): the game's functions by RedMemories' own table in libtasm2aot.so (its aot_function table: the guest
// addresses at +0xb0a4, 4 bytes each, ended by 0; the host code of each at +0x70a6f58, 8 bytes each; tools/prof_sym.py and
// hook_check.py read the same), so the 10 s line can name EVERY sample's game function, not only the hottest 64-byte places.
// Read once, the first report; another library (the table not there): no such line, said once.
constexpr std::uintptr_t kAotGuestTable = 0xb0a4, kAotHostTable = 0x70a6f58;
constexpr std::uint32_t kAotMost = 60000, kGuestBias = 0x1000000;
struct AotFn {
    std::uintptr_t host;  // offset in libtasm2aot.so
    std::uint32_t guest;  // the function's address in the game's own library (as HANDOFF.md names them)
};
std::vector<AotFn> g_aot;
bool g_aot_tried = false;

struct Segs {
    const char* want;
    std::uintptr_t base = 0;
    std::vector<std::pair<std::uintptr_t, std::uintptr_t>> load;  // every PT_LOAD of that library, mapped
};

int on_segments(dl_phdr_info* info, size_t, void* out) {
    auto& s = *static_cast<Segs*>(out);
    const char* n = info->dlpi_name != nullptr ? info->dlpi_name : "";
    const char* slash = std::strrchr(n, '/');
    if (std::strncmp(slash != nullptr ? slash + 1 : n, s.want, std::strlen(s.want)) != 0 || !s.load.empty()) return 0;
    s.base = info->dlpi_addr;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const auto& p = info->dlpi_phdr[i];
        if (p.p_type == PT_LOAD) s.load.emplace_back(info->dlpi_addr + p.p_vaddr, info->dlpi_addr + p.p_vaddr + p.p_filesz);
    }
    return 0;
}

void load_aot_table() {
    g_aot_tried = true;
    Segs s{"libtasm2aot"};
    dl_iterate_phdr(&on_segments, &s);
    const auto mapped = [&](std::uintptr_t a, std::uintptr_t n) {
        for (const auto& [lo, hi] : s.load)
            if (a >= lo && a + n <= hi) return true;
        return false;
    };
    std::vector<AotFn> v;
    for (std::uint32_t i = 0; s.base != 0 && i < kAotMost; i++) {
        const std::uintptr_t ga = s.base + kAotGuestTable + 4u * i, ha = s.base + kAotHostTable + 8u * i;
        if (!mapped(ga, 4) || !mapped(ha, 8)) break;
        std::uint32_t g;
        std::uint64_t h;
        std::memcpy(&g, reinterpret_cast<const void*>(ga), 4);
        std::memcpy(&h, reinterpret_cast<const void*>(ha), 8);
        if (g == 0) break;
        if (h == 0 || g < kGuestBias) continue;
        const std::uintptr_t off = h >= s.base ? static_cast<std::uintptr_t>(h) - s.base : static_cast<std::uintptr_t>(h);
        v.push_back(AotFn{off, g - kGuestBias});
    }
    if (v.size() < 1000) {
        LOGI("profile: the recompiled game's function table is not where it was (another libtasm2aot.so): no per-function line");
        return;
    }
    std::sort(v.begin(), v.end(), [](const AotFn& a, const AotFn& b) { return a.host < b.host; });
    g_aot = std::move(v);
    LOGI("profile: the recompiled game's function table: %zu functions (the 10 s lines name each sample's game function)",
         g_aot.size());
}

// the game function holding an offset of libtasm2aot.so (0: before the first)
std::uint32_t aot_function(std::uintptr_t off) {
    auto it = std::upper_bound(g_aot.begin(), g_aot.end(), off, [](std::uintptr_t o, const AotFn& f) { return o < f.host; });
    return it == g_aot.begin() ? 0u : std::prev(it)->guest;
}

int on_module(dl_phdr_info* info, size_t, void* out) {
    auto& v = *static_cast<std::vector<Module>*>(out);
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const auto& p = info->dlpi_phdr[i];
        if (p.p_type != PT_LOAD || (p.p_flags & PF_X) == 0) continue;
        Module m;
        m.base = info->dlpi_addr;
        m.lo = info->dlpi_addr + p.p_vaddr;
        m.hi = m.lo + p.p_memsz;
        const char* n = info->dlpi_name != nullptr ? info->dlpi_name : "";
        const char* slash = std::strrchr(n, '/');
        m.name = slash != nullptr ? slash + 1 : n;
        v.push_back(std::move(m));
    }
    return 0;
}

}  // namespace

bool running() { return g_running; }

void start() {
    if (g_running || g_failed) return;
    if (!g_handler_set) {
        struct sigaction sa {};
        struct sigaction old {};
        sa.sa_sigaction = &on_sample;
        sigfillset(&sa.sa_mask);
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
        if (sigaction(SIGPROF, nullptr, &old) != 0 || (old.sa_flags & SA_SIGINFO) != 0 || old.sa_handler != SIG_DFL ||
            sigaction(SIGPROF, &sa, nullptr) != 0) {
            g_failed = true;  // someone else's signal: left alone
            LOGI("profile: the sampling signal is in use: no profile");
            return;
        }
        g_handler_set = true;
    }
    const int tid = static_cast<int>(syscall(SYS_gettid));
    g_tid.store(tid);
    g_count.store(0);
    sigevent ev{};
    ev.sigev_notify = SIGEV_THREAD_ID;
    ev.sigev_signo = SIGPROF;
    ev.sigev_notify_thread_id = tid;
    if (timer_create(CLOCK_THREAD_CPUTIME_ID, &ev, &g_timer) != 0) {
        g_failed = true;
        LOGI("profile: no timer on the thread's clock: no profile");
        return;
    }
    itimerspec t{};
    t.it_interval.tv_nsec = t.it_value.tv_nsec = 1000000000L / kRate;
    if (timer_settime(g_timer, 0, &t, nullptr) != 0) {
        timer_delete(g_timer);
        g_failed = true;
        LOGI("profile: the timer would not start: no profile");
        return;
    }
    g_running = true;
}

void stop() {
    if (!g_running) return;
    timer_delete(g_timer);
    g_running = false;
}

void report(int frames) {
    const std::uint32_t total = g_count.exchange(0);
    const std::uint32_t n = std::min(total, kRing);
    if (n < 50) return;
    std::vector<Module> mods;
    dl_iterate_phdr(&on_module, &mods);
    std::unordered_map<std::string, int> by_module;
    struct Place {
        int hits = 0;
        // 0.6.1: where it was called from (the link register: exact for a leaf such as a division or a tree step):
        // "offset" in the same library, "library+offset" in another
        std::unordered_map<std::string, int> from;
    };
    std::unordered_map<std::string, std::unordered_map<std::uintptr_t, Place>> places;
    const auto find = [&](std::uintptr_t a) -> const Module* {
        for (const Module& m : mods) {
            if (a >= m.lo && a < m.hi) return &m;
        }
        return nullptr;
    };
    for (std::uint32_t i = 0; i < n; i++) {
        const Sample& s = g_ring[i];
        const Module* m = find(s.pc);
        const std::string name = m != nullptr ? m->name : "jit";  // code no library holds: the JIT's
        by_module[name]++;
        const std::uintptr_t off = m != nullptr ? s.pc - m->base : 0;
        Place& p = places[name][off & ~std::uintptr_t{0x3F}];
        p.hits++;
        if (const Module* f = find(s.lr)) {
            char key[96];
            if (f == m) std::snprintf(key, sizeof key, "%zx", static_cast<size_t>(s.lr - f->base));
            else std::snprintf(key, sizeof key, "%s+%zx", f->name.c_str(), static_cast<size_t>(s.lr - f->base));
            p.from[key]++;
        }
    }
    std::vector<std::pair<int, std::string>> shares;
    for (const auto& [name, c] : by_module) shares.emplace_back(c, name);
    std::sort(shares.rbegin(), shares.rend());
    char line[1000];
    int at = std::snprintf(line, sizeof line, "profile: %u samples (%.1f ms of the thread a frame):", total,
                           frames > 0 ? static_cast<double>(total) * 1000.0 / kRate / frames : 0.0);
    for (size_t i = 0; i < shares.size() && i < 10 && at < 900; i++) {
        at += std::snprintf(line + at, sizeof line - static_cast<size_t>(at), " %s %.0f%%", shares[i].second.c_str(),
                            100.0 * shares[i].first / n);
    }
    LOGI("%s", line);
    for (size_t k = 0; k < shares.size() && k < 5; k++) {
        const std::string& name = shares[k].second;
        if (name == "jit" || shares[k].first * 50 < static_cast<int>(n)) continue;
        std::vector<std::pair<int, std::uintptr_t>> top;
        for (const auto& [off, p] : places[name]) top.emplace_back(p.hits, off);
        std::sort(top.rbegin(), top.rend());
        at = std::snprintf(line, sizeof line, "profile: %s:", name.c_str());
        const size_t most = k == 0 ? 60 : 20;
        for (size_t i = 0; i < top.size() && i < most && at < 960; i++) {
            at += std::snprintf(line + at, sizeof line - static_cast<size_t>(at), " %zx*%d",
                                static_cast<size_t>(top[i].second), top[i].first);
        }
        LOGI("%s", line);
        // the hottest library's ten hottest places: who called them (tools/prof_sym.py names both)
        if (k != 0) continue;
        for (size_t i = 0; i < top.size() && i < 10; i++) {
            const Place& p = places[name][top[i].second];
            if (p.from.empty()) continue;
            std::vector<std::pair<int, std::string>> by;
            for (const auto& [key, c] : p.from) by.emplace_back(c, key);
            std::sort(by.rbegin(), by.rend());
            at = std::snprintf(line, sizeof line, "profile: called %s %zx:", name.c_str(),
                               static_cast<size_t>(top[i].second));
            for (size_t j = 0; j < by.size() && j < 6 && at < 900; j++) {
                at += std::snprintf(line + at, sizeof line - static_cast<size_t>(at), " %s*%d", by[j].second.c_str(),
                                    by[j].first);
            }
            LOGI("%s", line);
        }
    }
    // 0.6.10 (opt65): every sample of the recompiled game by its function (the AOT's table), the 25 hottest with their share of
    // ALL the thread's samples; the C library's and the GL driver's hottest places by their exported names (dladdr, on the
    // hottest places only: a few dozen calls), and who calls the C library (the game's function, or the library)
    if (!g_aot_tried) load_aot_table();
    const Module* aot = nullptr;
    for (const Module& m : mods)
        if (m.name.compare(0, 11, "libtasm2aot") == 0) aot = &m;
    const auto who = [&](std::uintptr_t a, char* out, size_t size) {
        const Module* f = find(a);
        if (f == nullptr) std::snprintf(out, size, "jit");
        else if (f == aot && !g_aot.empty()) std::snprintf(out, size, "game %x", aot_function(a - f->base));
        else std::snprintf(out, size, "%s", f->name.c_str());
    };
    if (aot != nullptr && !g_aot.empty()) {
        std::unordered_map<std::uint32_t, int> by_fn;
        int in_aot = 0;
        for (std::uint32_t i = 0; i < n; i++) {
            const Sample& s = g_ring[i];
            if (find(s.pc) != aot) continue;
            by_fn[aot_function(s.pc - aot->base)]++;
            in_aot++;
        }
        std::vector<std::pair<int, std::uint32_t>> top;
        for (const auto& [fn, c] : by_fn) top.emplace_back(c, fn);
        std::sort(top.rbegin(), top.rend());
        at = std::snprintf(line, sizeof line, "profile: the game's functions (%.0f%% of the thread in %zu of them; %% of all):",
                           100.0 * in_aot / n, top.size());
        for (size_t i = 0; i < top.size() && i < 25 && at < 940; i++)
            at += std::snprintf(line + at, sizeof line - static_cast<size_t>(at), " %x %.1f%%", top[i].second, 100.0 * top[i].first / n);
        LOGI("%s", line);
    }
    for (size_t k = 0; k < shares.size() && k < 8; k++) {
        const std::string& name = shares[k].second;
        const bool libc = name.compare(0, 4, "libc") == 0 && name.compare(0, 5, "libc+") != 0;
        const bool gl = name.find("GLES") != std::string::npos || name.find("gsl") != std::string::npos ||
                        name.find("llvm") != std::string::npos || name.find("adreno") != std::string::npos;
        if ((!libc && !gl) || shares[k].first * 50 < static_cast<int>(n)) continue;
        std::vector<std::pair<int, std::uintptr_t>> top;
        for (const auto& [off, p] : places[name]) top.emplace_back(p.hits, off);
        std::sort(top.rbegin(), top.rend());
        const Module* m = nullptr;
        for (const Module& mm : mods)
            if (mm.name == name) m = &mm;
        if (m == nullptr) continue;
        std::unordered_map<std::string, int> by_sym;
        for (size_t i = 0; i < top.size() && i < 40; i++) {
            Dl_info di{};
            const char* sym = dladdr(reinterpret_cast<void*>(m->base + top[i].second), &di) != 0 && di.dli_sname != nullptr
                                  ? di.dli_sname : "?";
            by_sym[sym] += top[i].first;
        }
        std::vector<std::pair<int, std::string>> syms;
        for (const auto& [s, c] : by_sym) syms.emplace_back(c, s);
        std::sort(syms.rbegin(), syms.rend());
        at = std::snprintf(line, sizeof line, "profile: %s by name (its 40 hottest places; %% of all):", name.c_str());
        for (size_t i = 0; i < syms.size() && i < 12 && at < 900; i++)
            at += std::snprintf(line + at, sizeof line - static_cast<size_t>(at), " %.40s %.1f%%", syms[i].second.c_str(),
                                100.0 * syms[i].first / n);
        LOGI("%s", line);
        if (!libc) continue;
        std::unordered_map<std::string, int> callers;
        for (std::uint32_t i = 0; i < n; i++) {
            const Sample& s = g_ring[i];
            if (find(s.pc) != m) continue;
            char key[64];
            who(s.lr, key, sizeof key);
            callers[key]++;
        }
        std::vector<std::pair<int, std::string>> cs;
        for (const auto& [c, cnt] : callers) cs.emplace_back(cnt, c);
        std::sort(cs.rbegin(), cs.rend());
        at = std::snprintf(line, sizeof line, "profile: who calls %s (%% of all):", name.c_str());
        for (size_t i = 0; i < cs.size() && i < 12 && at < 900; i++)
            at += std::snprintf(line + at, sizeof line - static_cast<size_t>(at), " %s %.1f%%", cs[i].second.c_str(), 100.0 * cs[i].first / n);
        LOGI("%s", line);
    }
}

}  // namespace tvr::profile
