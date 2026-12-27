// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/mods.h"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>

#if !defined(TVR_MODS_TEST_FILES)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "core/crash.h"
#include "core/log.h"
#include "gl/gl_layer.h"
#include "vr/menu_link.h"
#include "vr/settings.h"

namespace tvr {
namespace {

struct Seen {
    std::uint64_t key;
    int w, h;
    unsigned form;
    bool hd;
};
std::mutex g_lock;  // (pictures come on the game's loading threads too)
std::vector<Seen> g_new;
std::set<std::uint64_t> g_known;
std::string g_table;
bool g_table_known = false;
int g_broken = 0;  // packs that could not be read
bool g_blocked = false;
std::string g_off;  // the ones off, as the drawing knows it

void picture_seen(std::uint64_t key, int w, int h, unsigned form, bool hd) {
    std::lock_guard<std::mutex> hold(g_lock);
    if (g_known.size() < 20000 && g_known.insert(key).second) g_new.push_back({key, w, h, form, hd});
}

std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool plain_key(const std::string& k) {
    if (k.empty() || k.size() > 40) return false;
    for (const char c : k) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

// The whole file, mapped (the launcher never writes into one: a new one takes its name, so what is mapped stays whole).
std::shared_ptr<const void> whole_file(const std::string& path, std::size_t& size) {
#if defined(TVR_MODS_TEST_FILES)
    std::ifstream in(path, std::ios::binary);
    if (!in) return nullptr;
    auto data = std::make_shared<std::string>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    size = data->size();
    return std::shared_ptr<const void>(data, data->data());
#else
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return nullptr;
    struct stat st = {};
    void* p = MAP_FAILED;
    if (fstat(fd, &st) == 0 && st.st_size >= 16) {
        size = static_cast<std::size_t>(st.st_size);
        p = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    }
    close(fd);
    if (p == MAP_FAILED) return nullptr;
    const std::size_t n = size;
    return std::shared_ptr<const void>(p, [n](const void* q) { munmap(const_cast<void*>(q), n); });
#endif
}

}  // namespace

std::vector<ModLine> read_mod_list(const std::string& text) {
    std::vector<ModLine> out;
    std::set<std::string> have;
    bool taken = false;
    std::istringstream in(text);
    for (std::string raw; std::getline(in, raw);) {
        const std::string line = trimmed(raw);
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            const auto end = line.find(']');
            const std::string key = trimmed(line.substr(1, end == std::string::npos ? std::string::npos : end - 1));
            taken = plain_key(key) && have.insert(key).second && out.size() < 200;
            if (taken) out.push_back({key, key, ""});
            continue;
        }
        const auto eq = line.find('=');
        if (!taken || eq == std::string::npos) continue;
        const std::string word = trimmed(line.substr(0, eq)), value = trimmed(line.substr(eq + 1));
        if (word == "name" && !value.empty()) out.back().name = value;
        if (word == "author") out.back().author = value;
    }
    return out;
}

std::string picture_name(const std::string& table, unsigned long long number) {
    char hex[20];
    std::snprintf(hex, sizeof hex, " %016llx", number);
    const auto at = table.find(hex);
    if (at == std::string::npos) return "";
    auto from = table.rfind('\n', at);
    from = from == std::string::npos ? 0 : from + 1;
    const std::string line = table.substr(from, at - from);
    int spaces = 0;
    for (const char c : line) spaces += c == ' ';
    return line.substr(0, line.find(' ')) + (spaces > 2 ? " (its see-through part)" : "");
}

void mods_start() {
    if (g_settings.picture_names) {
        glx::set_picture_seen(&picture_seen);
        std::ofstream(g_settings.folder + "/picture_names.txt", std::ios::trunc | std::ios::binary)
            << "The game's pictures as they came this run: number, width x height, the game's name. A mod names a picture by either "
               "(VR menu > Mods).\n";
        LOGI("vr: 1.0.1 mods: the pictures' names go into picture_names.txt (option picture_names)");
    }
    const std::string folder = g_settings.data_folder + "/mods/";
    std::ifstream in(folder + "list.txt", std::ios::binary);
    if (!in) return;
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const std::vector<ModLine> list = read_mod_list(text);
    if (list.empty()) return;
    if (crash::last_crash_in(crash::kPhaseMods)) {
        g_blocked = true;
        LOGW("vr: 1.0.1 mods: none this run: the last run crashed while a mod's picture was put up");
        return;
    }
    glx::mods::Packs packs;
    std::size_t pictures = 0;
    for (const ModLine& m : list) {
        glx::mods::Pack p;
        p.key = m.key, p.name = m.name;
        std::size_t size = 0;
        std::string why = "the file is not there";
        p.hold = whole_file(folder + m.key + ".pak", size);
        if (p.hold == nullptr || !glx::mods::read_pack(static_cast<const unsigned char*>(p.hold.get()), size, p, why)) {
            g_broken++;
            LOGW("vr: 1.0.1 mods: \"%s\" left out: %s", m.name.c_str(), why.c_str());
            continue;
        }
        pictures += p.pictures.size();
        LOGI("vr: 1.0.1 mods: \"%s\"%s%s: %zu pictures, %zu MB%s", m.name.c_str(), m.author.empty() ? "" : " by ", m.author.c_str(),
             p.pictures.size(), size >> 20, p.refused > 0 ? ", some not usable" : "");
        packs.add(std::move(p));
    }
    g_off = g_settings.mods_off;
    packs.switch_off(g_off);
    LOGI("vr: 1.0.1 mods: %zu mods, %zu pictures (off:%s)", packs.all().size(), pictures, g_settings.mods_off.empty() ? " none" : g_settings.mods_off.c_str());
    glx::set_mods(std::move(packs));
}

void mods_options(bool say) {
    if (g_settings.mods_off == g_off) return;
    g_off = g_settings.mods_off;
    glx::switch_mods(g_off);
    if (say) LOGI("vr: 1.0.1 mods: off now:%s", g_off.empty() ? " none" : g_off.c_str());
}

bool mods_wants_names() {
    static int s_frames = 0;  // (the game's activity is there a little later than its first frame: asked once a second)
    return g_settings.picture_names && !g_table_known && s_frames++ % 72 == 0;
}
void mods_names(const std::string& table) {
    static int s_tries = 0;
    g_table = table;
    g_table_known = !table.empty() || ++s_tries >= 30;
}

void mods_frame(double now, bool menu_open) {
    static double s_next = 0;
    if (now < s_next) return;
    s_next = now + (menu_open ? 0.5 : 2.0);
    if (g_table_known) {
        std::vector<Seen> fresh;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            fresh.swap(g_new);
        }
        if (!fresh.empty()) {
            std::ofstream out(g_settings.folder + "/picture_names.txt", std::ios::app | std::ios::binary);
            for (const Seen& s : fresh) {
                char line[80];
                std::snprintf(line, sizeof line, "%016llx  %dx%d  ", static_cast<unsigned long long>(s.key), s.w, s.h);
                const std::string name = picture_name(g_table, s.key);
                out << line << (name.empty() ? "(no name)" : name) << (s.hd ? "  (Revived's HD picture is in use)" : "") << '\n';
            }
        }
    }
    if (!menu_open) return;
    const glx::ModsStatus s = glx::mods_status();
    if (g_blocked) {
        menu::say("mods", "none this time: the game closed last time as a mod's picture was put up");
    } else if (s.packs + g_broken > 0) {
        char t[200];
        int n = std::snprintf(t, sizeof t, "%d of %d on, %d pictures in use (%zu MB)", s.on, s.packs + g_broken, s.shown, s.bytes >> 20);
        const auto more = [&](const char* fmt, long v) {
            if (v > 0 && n > 0 && n < static_cast<int>(sizeof t)) n += std::snprintf(t + n, sizeof t - static_cast<std::size_t>(n), fmt, v);
        };
        more(", %ld mods could not be read", g_broken);
        more(", %ld pictures refused by the headset", s.refused);
        more(", %ld change when the game loads them again", s.waits);
        more(", too much at once: %ld left as the game's", s.full);
        menu::say("mods", t);
    }
}

}  // namespace tvr
