// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107, point 9): vr/house_count.h.
#include "vr/house_count.h"

#include <atomic>
#include <chrono>
#include <mutex>

#include "core/log.h"
#include "vr/house_shadow.h"
#include "vr/player.h"

namespace tvr::houses {
namespace {
constexpr std::uint32_t kCamSystem = 0x134f9c8, kCamNode = 0x38, kNodePlanes = 0x13c;  // (engine_camera.cpp: the main camera's node; its planes)

std::atomic<bool> g_on{false};
std::atomic<long> g_picture{0};
std::mutex g_lock;  // of all below
Count g_count;
bool g_asked = false, g_had = false;
float g_apart = 6.4f;
long g_lists = 0, g_others = 0, g_unread = 0;  // the hook's calls, those of another camera, those whose words could not be read
double g_draws = 0;
long g_draws_n = 0;
std::vector<Thing> g_things;

double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double share(double a, double b) { return b > 0 ? 100 * a / b : 0; }

void look(std::uint32_t at, long picture) {
    std::uint32_t w[5] = {}, camera = 0, node = 0;
    if (!guest_read(at, w, sizeof w) || (w[1] - w[0]) % sizeof(Thing) != 0 || (w[1] - w[0]) / sizeof(Thing) > kMostThings) return void(g_count.told.strange++);
    if (!guest_read(kCamSystem + kGameLoadBias, &camera, 4) || camera == 0 || !guest_read(camera + kCamNode, &node, 4) || node == 0) return void(g_unread++);
    float f[33], main[7];  // eye, then far, near, left, right, bottom, top (a way out of the picture and how far), the box round it
    if (!guest_read(w[3], f, sizeof f) || !guest_read(node + kNodePlanes, main, sizeof main)) return void(g_unread++);
    if (w[3] != node + kNodePlanes && std::memcmp(f, main, sizeof main) != 0) return void(g_others++);  // (a copy of the main camera's is his, too)
    for (const float v : f) if (!std::isfinite(v)) return void(g_unread++);
    Picture p;
    p.eye = {f[0], f[1], f[2]};
    std::copy(f + 3, f + 7, p.far_), std::copy(f + 11, f + 15, p.left), std::copy(f + 15, f + 19, p.right);
    p.round = {{f[27], f[28], f[29]}, {f[30], f[31], f[32]}};
    const P side = P{f[15], f[16], f[17]} - P{f[11], f[12], f[13]};
    const float l = std::sqrt(dot(side, side));
    if (!(l > 0.1f)) return void(g_count.told.strange++);
    Looks e;
    e.ahead = {f[3], f[4], f[5]};
    e.eye[0] = p.eye - side * (0.5f * g_apart / l), e.eye[1] = p.eye + side * (0.5f * g_apart / l);
    if (!g_count.begin(picture, e)) return;
    const double t0 = seconds();
    g_things.resize((w[1] - w[0]) / sizeof(Thing));
    if (!g_things.empty() && !guest_read(w[0], g_things.data(), g_things.size() * sizeof(Thing))) return void(g_unread++);
    g_count.list(p, g_things.data(), g_things.size());
    g_count.took((seconds() - t0) * 1000);
}

void line() {
    g_count.close();
    const Told t = g_count.told;
    if (!g_count.ready() || g_lists == 0) return;  // (no houses: said once; no city: nothing to say)
    const double n = static_cast<double>(std::max(1L, t.looked));
    LOGI("vr: 1.0.1 what houses hide, these 10 s (counted only, nothing is left out): looked at %ld pictures, one in %ld: %.0f of the city's things in view in the mean (%ld at most), of them behind one house for both eyes %.0f (%ld), "
         "that is %.1f %% (%.1f %% in one picture at most); of those within 100 m %.1f %%; with him under 10 m up %.1f %% (%ld pictures), under 40 m %.1f %% (%ld), higher %.1f %% (%ld); of the hidden (%.0f looked at again) %.1f %% stood in plain view %ld pictures on; "
         "a list two pictures old, as the game's own is, would have hidden %.2f %% of what is in view; %.1f houses a picture; he went %.2f m a picture at most; CPU %.3f ms a picture looked at (%.3f at most)",
         t.looked, kEvery, t.in / n, t.in_most, t.out / n, t.out_most, share(t.out, t.in), static_cast<double>(t.share_most) * 100, share(t.near_out, t.near_in), share(t.out_h[0], t.in_h[0]), t.by_height[0], share(t.out_h[1], t.in_h[1]), t.by_height[1],
         share(t.out_h[2], t.in_h[2]), t.by_height[2], t.again, share(t.back, t.again), kBack, share(t.stale, t.in), t.houses / n, static_cast<double>(t.fast_most) * 0.01, t.ms / n, t.ms_most);
    LOGI("vr: 1.0.1 what houses hide: %.0f draws with the eyes' matrices a picture in the same 10 s (people, cars and what moves are among them and not looked at here); the city's list came %ld times; in the pictures looked at and the two before each: %ld for another camera, %ld not read, %ld were none",
         g_draws_n > 0 ? g_draws / static_cast<double>(g_draws_n) : -1.0, g_lists, g_others, g_unread, t.strange);
}
}  // namespace

bool list_hook(Cpu& cpu) {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[0] == 0) return false;
    const long picture = g_picture.load(std::memory_order_relaxed);
    const std::lock_guard<std::mutex> lock(g_lock);
    g_lists++;
    if (g_count.ready() && g_count.wants(picture)) look(r[0], picture);
    return false;
}

void frame(bool on, float apart, long draws, double now) {
    static double s_line_at = 0;
    static int s_told = -1;
    g_picture.fetch_add(1, std::memory_order_relaxed);
    const std::lock_guard<std::mutex> lock(g_lock);
    if (static_cast<int>(on) != s_told) {
        if (on || s_told == 1) LOGI("vr: 1.0.1 what houses hide: %s", on ? "counted in one picture of 36 while the test recorder is on; every thing is drawn as ever" : "not counted (the test recorder is off)");
        s_told = on, s_line_at = now;
        g_count.told = Told{}, g_lists = g_others = g_unread = 0, g_draws = 0, g_draws_n = 0;
        g_on.store(on, std::memory_order_relaxed);
    }
    if (!on) return;
    if (std::isfinite(apart) && apart > 1 && apart < 40) g_apart = apart;
    if (draws >= 0) g_draws += static_cast<double>(draws), g_draws_n++;
    if (now - s_line_at < 10) return;
    s_line_at = now;
    line();
    g_count.told = Told{}, g_lists = g_others = g_unread = 0, g_draws = 0, g_draws_n = 0;
}

bool wanted() {
    const std::lock_guard<std::mutex> lock(g_lock);
    return g_on.load(std::memory_order_relaxed) && !g_had && !g_asked;
}
void given(const std::uint8_t* d, std::size_t n, const char* why) {
    const std::lock_guard<std::mutex> lock(g_lock);
    int turned = 0;
    g_asked = true;
    if (d != nullptr && read(d, n, g_count.all, turned, why)) {
        g_had = true;
        LOGI("vr: 1.0.1 what houses hide: %zu houses read from the game's own data (level_01.docc), %d more stand askew and are left out", g_count.all.size(), turned);
    } else {
        LOGW("vr: 1.0.1 what houses hide: not counted: the game's houses (level_01.docc) were not read: %s", why != nullptr ? why : "no reason given");
    }
}

}  // namespace tvr::houses
