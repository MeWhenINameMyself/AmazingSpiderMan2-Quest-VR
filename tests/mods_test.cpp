// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 68): a mod's pack read (gl/picture_mods.h) however broken it is, the launcher's list, the pictures' names, and vr/mods.cpp
// whole with its files. Run by tools/test_mods.py: mods_test <a pack Mods.java made> <assets/pictures.txt> <an empty folder>.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

#include "core/crash.h"
#include "gl/gl_layer.h"
#include "vr/menu_link.h"
#include "vr/mods.h"
#include "vr/settings.h"

static int g_bad = 0;
static void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) g_bad++;
}
static tvr::glx::mods::Packs g_given;
static std::string g_off = "(none)";
static bool g_crashed = false;
static tvr::glx::PictureSeen g_seen = nullptr;
namespace tvr {
Settings g_settings;
void logf(int, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::printf("      log: "), std::vprintf(fmt, ap), std::printf("\n");
    va_end(ap);
}
namespace crash {
bool last_crash_in(const char* phase) { return g_crashed && phase == kPhaseMods; }
}
namespace glx {
void set_mods(mods::Packs p) { g_given = std::move(p); }
void switch_mods(const std::string& off) { g_off = off, g_given.switch_off(off); }
void set_picture_seen(PictureSeen s) { g_seen = s; }
ModsStatus mods_status() { return {static_cast<int>(g_given.all().size()), 1, 5, 2, 0, 0, 3u << 20}; }
}
}  // namespace tvr
using namespace tvr;
using namespace tvr::glx::mods;

static std::string file(const std::string& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

int main(int, char** a) {
    const std::string whole = file(a[1]), table = file(a[2]), dir = a[3];
    const auto* d = reinterpret_cast<const unsigned char*>(whole.data());
    // --- the number, and the launcher's pack
    check(picture_key("", 0) == (0x9E3779B97F4A7C15ull ^ (0x9E3779B97F4A7C15ull >> 29)), "the number of nothing");
    Pack p;
    std::string why;
    const bool good = read_pack(d, whole.size(), p, why);
    check(good && p.pictures.size() == 6 && p.refused == 0, "the pack the launcher made is read whole: " + std::to_string(p.pictures.size()) + " pictures");
    // --- broken in every way: never a byte outside it
    std::mt19937 rng(68u);
    long read = 0, sum = 0;
    for (int t = 0; t < 40000; t++) {
        std::string b = whole.substr(0, rng() % 4 == 0 ? rng() % (whole.size() + 1) : whole.size());
        for (int n = static_cast<int>(rng() % 4); n >= 0 && !b.empty(); n--) {
            const std::size_t head = std::min<std::size_t>(b.size(), 16 + 40 * 3);
            b[rng() % head] = static_cast<char>(rng() % 3 == 0 ? 255 : rng() % 256);
        }
        const std::vector<unsigned char> v(b.begin(), b.end());  // (its own memory: a sanitizer sees a step outside)
        Pack q;
        if (!read_pack(v.data(), v.size(), q, why)) continue;
        read++;
        for (const auto& [key, pic] : q.pictures) {
            if (pic.data < v.data() || pic.data + pic.bytes > v.data() + v.size() || pic.w > kMostSide || pic.h > kMostSide) check(false, "a picture outside its pack");
            sum += pic.data[0] + pic.data[pic.bytes - 1];
        }
    }
    check(read > 1000 && sum >= 0, "40,000 broken packs: refused, or only what is whole in them (" + std::to_string(read) + " still had some)");
    // --- the launcher's list
    const auto list = read_mod_list("# x\r\n[red-suit]\r\nname = Red Suit\r\nauthor = Somebody = Else\r\n[../../evil]\nname = bad\n[Upper]\nname=no\n[red-suit]\nname = twice\n[b2]\n");
    check(list.size() == 2 && list[0].key == "red-suit" && list[0].name == "Red Suit" && list[0].author == "Somebody = Else" && list[1].name == "b2",
          "the list: plain keys alone, each once, a name for each");
    // --- names
    check(picture_name(table, 0x4d3c1f0e85ab75d3ull) == "mc_special_suit_3_d" && picture_name(table, 0x821578f23b024acfull) == "mc_special_suit_3_d (its see-through part)" &&
              picture_name(table, 1).empty(), "a picture's number to its name");
    // --- vr/mods.cpp with files
    g_settings.data_folder = dir, g_settings.folder = dir;
    mods_start();
    check(g_given.empty(), "no list: nothing");
    std::filesystem::create_directories(dir + "/mods");
    std::ofstream(dir + "/mods/one.pak", std::ios::binary) << whole;
    std::ofstream(dir + "/mods/cut.pak", std::ios::binary) << whole.substr(0, 30);
    std::ofstream(dir + "/mods/list.txt", std::ios::binary) << "[cut]\nname = Cut\n[gone]\nname = Gone\n[one]\nname = One\nauthor = Me\n";
    g_settings.mods_off = ",one,";
    g_settings.picture_names = true;
    g_crashed = true;
    mods_start();
    check(g_given.empty(), "the last run crashed in one: none this run");
    menu::link().take(100);
    mods_frame(1, true);
    auto said = menu::link().take(100);
    check(said.size() == 1 && said[0].first == "mods" && said[0].second.find("none this time") == 0, "... and the menu says so");
    g_crashed = false;
    std::filesystem::remove_all(dir + "/picture_names.txt");
    mods_start();
    check(g_given.all().size() == 1 && g_given.all()[0].name == "One" && !g_given.all()[0].on, "one good, one cut short, one missing: the good one, off as chosen");
    g_settings.mods_off = "";
    mods_options();
    check(g_off.empty() && g_given.all()[0].on, "switched on in the menu: at once");
    check(g_seen != nullptr && mods_wants_names(), "the names' list is asked for");
    g_seen(0x4d3c1f0e85ab75d3ull, 1024, 1024, 0x8D64, false), g_seen(0x4d3c1f0e85ab75d3ull, 1024, 1024, 0x8D64, false), g_seen(5, 8, 8, 0x8D64, true);
    mods_names("");
    check(!mods_wants_names(), "the table not there yet: asked again a second later, not each frame");
    for (int i = 0; i < 70; i++) mods_wants_names();
    check(mods_wants_names(), "... then");
    mods_names(table);
    mods_frame(100, false);
    const std::string names = file(dir + "/picture_names.txt");
    check(names.find("4d3c1f0e85ab75d3  1024x1024  mc_special_suit_3_d\n") != std::string::npos && names.find("0000000000000005  8x8  (no name)  (Revived's HD picture is in use)\n") != std::string::npos &&
              names.find("mc_special_suit_3_d\n", names.find("mc_special_suit_3_d\n") + 5) == std::string::npos, "each picture once in the list, by its name");
    std::printf("%s\n", g_bad == 0 ? "PASS" : "FAILED");
    return g_bad != 0;
}
