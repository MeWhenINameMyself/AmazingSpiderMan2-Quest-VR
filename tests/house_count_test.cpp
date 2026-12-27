// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107): vr/house_count.cpp as it is on a made-up game memory: the list, the picture's planes and the main camera
// where the game has them (READ at 0x4c2198, 0x4cb0c0; engine_camera.cpp): on, off, two halves on two threads, another camera's list, a
// list that is none, no houses. Built by tools/test_house_shadow.py, which breaks it on purpose, too.
#include <cstdio>
#include <map>
#include <string>
#include <thread>

#include "vr/house_count.cpp"

static std::vector<std::uint8_t> g_mem(1 << 20);
static std::uint32_t g_camera_word = 0;
static std::atomic<long> g_reads{0};
static std::string g_said;
namespace tvr {
struct Cpu { std::uint32_t r[16] = {}; };
std::uint32_t* guest_regs(Cpu& c) { return c.r; }
bool guest_read(std::uint32_t a, void* out, std::size_t n) {
    g_reads++;
    if (a == 0x134f9c8 + kGameLoadBias && n == 4) return std::memcpy(out, &g_camera_word, 4), true;
    if (a < 0x10000 || a + n > g_mem.size()) return false;
    return std::memcpy(out, g_mem.data() + a, n), true;
}
void logf(int, const char* fmt, ...) {
    char b[4096];
    va_list ap;
    va_start(ap, fmt), std::vsnprintf(b, sizeof b, fmt, ap), va_end(ap);
    g_said += b, g_said += "\n";
}
}  // namespace tvr

namespace {
using namespace tvr;
int g_bad = 0, g_n = 0;
void check(bool ok, const char* what) {
    g_n++, g_bad += !ok;
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}
template <typename T>
void put(std::uint32_t a, const T& v) { std::memcpy(g_mem.data() + a, &v, sizeof v); }
constexpr std::uint32_t kCamera = 0x20000, kNode = 0x21000, kThings = 0x30000, kCall = 0x40000, kOther = 0x41000;
void planes(std::uint32_t at, houses::P e, float turn) {  // the game's: eye, far, near, left, right, bottom, top (each a way out and how far), the box
    const float c = std::cos(turn), s = std::sin(turn), w = 0.819f, k = 0.574f;  // (110 degrees wide)
    const float way[6][3] = {{c, s, 0}, {-c, -s, 0}, {-s * k - c * w, c * k - s * w, 0}, {s * k - c * w, -c * k - s * w, 0}, {0, 0, -1}, {0, 0, 1}};
    const float off[6] = {50000, -10, 0, 0, 50000, 50000};
    put(at, e);
    for (std::uint32_t i = 0; i < 6; i++) {
        put(at + 0xc + 16 * i, way[i]);
        put(at + 0x18 + 16 * i, -(way[i][0] * e.x + way[i][1] * e.y + way[i][2] * e.z) - off[i]);
    }
    put(at + 0x6c, houses::P{-90000, -90000, -90000}), put(at + 0x78, houses::P{90000, 90000, 90000});
}
void call(std::uint32_t from, std::uint32_t to, std::uint32_t frustum, std::uint32_t at = kCall) {
    const std::uint32_t w[5] = {kThings + 28 * from, kThings + 28 * to, 0x1234, frustum, 0x5678};
    put(at, w);
    Cpu c;
    c.r[0] = at;
    if (houses::list_hook(c)) check(false, "the hook lets the game go on");
}
bool said(const char* s) { return g_said.find(s) != std::string::npos; }
// frames till the 10 s line is said, each with `calls` after it but the last
template <typename F>
void ten_seconds(double& now, long draws, F calls) {
    g_said.clear();
    for (int i = 0; i < 1000; i++) {
        houses::frame(true, 6.4f, draws, now += 0.0125);
        if (said("these 10 s")) return;
        calls(i);
    }
}
std::vector<std::uint8_t> the_houses() {
    std::vector<std::uint8_t> d(12 + 96);
    const std::uint32_t h[2] = {1, 1};
    std::memcpy(d.data(), "DOCC", 4), std::memcpy(d.data() + 4, h, 8);
    for (std::uint32_t k = 0; k < 8; k++) {
        const float f[3] = {k & 1 ? 2000.0f : 1000.0f, k & 2 ? 500.0f : -500.0f, k & 4 ? 3000.0f : 0.0f};
        std::memcpy(d.data() + 12 + 12 * k, f, 12);
    }
    return d;
}
}  // namespace

int main() {
    g_camera_word = kCamera, put(kCamera + 0x38, kNode);
    planes(kNode + 0x13c, {0, 0, 170}, 0), planes(kOther, {0, 0, 9000}, 1);
    for (std::uint32_t i = 0; i < 11; i++) {  // 4 behind the house, 5 beside it in view, 1 behind his back, 1 beyond what is drawn
        const float x = i == 9 ? -4000.0f : i == 10 ? 60000.0f : 4000.0f, y = i < 4 ? 0.0f : 3000.0f;
        put(kThings + 28 * i, houses::Thing{{{x - 50, y - 50, 0}, {x + 50, y + 50, 100}}, 70000 + i});
    }
    double now = 0;
    // off: nothing is read, nothing said
    for (int i = 0; i < 50; i++) houses::frame(false, 6.4f, 1500, now += 0.014), call(0, 11, kNode + 0x13c);
    check(g_reads == 0 && !houses::wanted() && g_said.empty(), "off: the hook reads nothing, nothing is asked for, nothing is said");
    // on, no houses yet: asked for, not counted
    houses::frame(true, 6.4f, 1500, now += 0.014);
    call(0, 11, kNode + 0x13c);
    check(g_reads == 0 && houses::wanted() && said("counted in one picture of 36"), "on: the houses are asked for; without them nothing is read");
    const std::vector<std::uint8_t> d = the_houses();
    houses::given(d.data(), d.size(), nullptr);
    check(!houses::wanted() && said("1 houses read from the game's own data"), "the houses are there, and said");
    // ten seconds, whole and in halves on two threads, another camera's list between
    ten_seconds(now, 1500, [](int i) {
        if (i % 2) {
            std::thread a([] { call(0, 5, kNode + 0x13c, kCall); }), b([] { call(5, 11, kNode + 0x13c, kCall + 64); });
            a.join(), b.join();
        } else {
            call(0, 11, kNode + 0x13c);
        }
        call(0, 11, kOther);
    });
    std::printf("%s", g_said.c_str());
    check(said("9 of the city's things in view in the mean (9 at most), of them behind one house for both eyes 4 (4)") && said("44.4 %"), "ten seconds: 9 in view of 11, 4 hidden, also in halves on two threads");
    check(said("(80 looked at again) 0.0 %") || said("(84 looked at again) 0.0 %") || said("(88 looked at again) 0.0 %"), "... the hidden looked at again: still so, he stands");
    check(said("1500 draws with the eyes' matrices") && !said(" 0 for another camera") && said(" 0 not read, 0 were none"), "... draws a picture; another camera's list told apart");
    // a copy of the main camera's planes is his, too; broken lists are counted, never followed
    planes(kOther, {0, 0, 170}, 0);
    ten_seconds(now, -1, [](int) { call(0, 11, kOther); });
    check(said("behind one house for both eyes 4 (4)") && said(" 0 for another camera") && said("-1 draws"), "a copy of the main camera's planes counts as his");
    ten_seconds(now, 1500, [](int i) { i / 36 % 2 ? call(11, 0, kNode + 0x13c) : call(0, 30000, kNode + 0x13c); });
    check(said("looked at 0 pictures") && !said(" 0 were none"), "a list that ends before it begins or is far too long is none, and counted");
    g_camera_word = 0;
    ten_seconds(now, 1500, [](int) { call(0, 11, kNode + 0x13c); });
    check(said("looked at 0 pictures") && !said(" 0 not read"), "no camera: not read, and counted");
    // a menu: the city is not drawn: no line
    g_said.clear(), g_camera_word = kCamera;
    for (int i = 0; i < 1700; i++) houses::frame(true, 6.4f, -1, now += 0.0125);
    check(!said("these 10 s"), "no city drawn: no line");
    // off again: said once, and still
    g_said.clear(), g_camera_word = kCamera, g_reads = 0;
    for (int i = 0; i < 2000; i++) houses::frame(false, 6.4f, 1500, now += 0.014), call(0, 11, kNode + 0x13c);
    check(g_reads == 0 && g_said == "vr: 1.0.1 what houses hide: not counted (the test recorder is off)\n", "off again: said once, then nothing");
    std::printf("house_count_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
