// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 102): the achievements, the game's side (trophies.h has the plain part). Every address is read in the game's
// code (work75/trophy103/report.md):
//   the list [0x134f9f8]: +8 its 84 records of 0x4c (the goals, what each pays, its two texts, its kind); the state of number i at
//   +0x14 + 0x10 i: id, +4 the count, +0xc bronze, +0xd silver, +0xe gold, +0xf "one step only".
// Read there, never written: the game counts, unlocks, pays and saves by itself. What the port writes into the game is his way along a wall
// (player+0x3c0, no save has it); as_attack.h has the other word (player+0x60c, for the length of one count). What it calls: the
// counter 0x38d1a0 for a picture of the phone's, the texts 0x1a8a50. Only on the game's own thread, in the hook at 0x331168.
#include "vr/trophies.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "core/crash.h"
#include "core/log.h"
#include "vr/climb.h"
#include "vr/people_guest.h"
#include "vr/phone_moves.h"  // Records
#include "vr/spawn.h"

namespace tvr::trophies {

int have(const Trophy& t) {
    const int k = t.next();
    if (k > 2) return t.goal[2];
    const int to = t.goal[k];
    if (t.count > 0) return std::min(t.count, to);  // (the game adds this one up itself)
    if (t.best <= 0) return -1;
    if (less_is_better(t.id)) return t.best <= to ? -1 : t.best;
    return t.best >= to ? -1 : t.best;
}
float share(const Trophy& t) {
    const int k = t.next(), h = have(t);
    if (k > 2) return 1;
    if (h < 0 || t.goal[k] <= 0) return 0;
    if (less_is_better(t.id)) return std::clamp(static_cast<float>(t.goal[k]) / static_cast<float>(std::max(1, h)), 0.0f, 0.99f);
    return std::clamp(static_cast<float>(h) / static_cast<float>(t.goal[k]), 0.0f, 1.0f);
}

int next_up(const Trophy* all, int n, int* out, int most) {
    int k = 0;
    for (int i = 0; i < n; i++) {
        const Trophy& t = all[i];
        if (reach(t.id) != kCan || t.next() > 2 || !(share(t) > 0)) continue;
        int at = std::min(k, most - 1);
        if (k == most && !(share(t) > share(all[out[most - 1]]))) continue;
        for (; at > 0 && share(t) > share(all[out[at - 1]]); at--) out[at] = out[at - 1];
        out[at] = i;
        if (k < most) k++;
    }
    return k;
}

std::string filled(const std::string& text, int goal) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); i++) {
        if (text[i] != '%' || i + 1 >= text.size()) out += text[i];
        else if (text[++i] == '%') out += '%';
        else if (text[i] == 's' || text[i] == 'd') out += std::to_string(goal);
        else out += '%', out += text[i];
    }
    return out;
}

std::string card_words(const Got& got, int many, const std::string& name, int pay, bool one_step) {
    if (many > 1) return std::to_string(many) + " new achievements. They are on your phone, in Achievements.";
    std::string out = one_step ? "Achievement: " : std::string("Achievement, ") + kTierNames[got.tier] + ": ";
    std::string plain = name;
    plain.erase(std::remove(plain.begin(), plain.end(), '|'), plain.end());  // (the game's Japanese: where a line may end)
    out += plain.empty() ? "see your phone" : plain;
    if (got.paid && pay > 0) out += (out.back() == '!' || out.back() == '.' || out.back() == '?' ? " +" : ". +") + std::to_string(pay) + " Spider Points";
    return out;
}

std::string clean(const char* text, std::size_t most) {
    std::string out;
    if (text == nullptr) return out;
    const auto* p = reinterpret_cast<const unsigned char*>(text);
    for (std::size_t i = 0; i < most && p[i] != 0;) {
        const unsigned c = p[i];
        const int more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : -1;  // (four bytes: JNI's UTF-8 has none)
        if (more < 0) { i++; continue; }
        unsigned v = more == 0 ? c : more == 1 ? c & 0x1f : c & 0x0f;
        int k = 0;
        for (; k < more && i + 1 + static_cast<std::size_t>(k) < most && (p[i + 1 + static_cast<std::size_t>(k)] & 0xc0) == 0x80; k++) v = v << 6 | (p[i + 1 + static_cast<std::size_t>(k)] & 0x3fu);
        if (k < more) { i++; continue; }
        const bool good = more < 2 || (v >= 0x800 && !(v >= 0xd800 && v < 0xe000));
        if (more == 0) out += c < 0x20 || c == 0x7f ? ' ' : static_cast<char>(c);
        else if (good) out.append(text + i, static_cast<std::size_t>(more) + 1);
        i += static_cast<std::size_t>(more) + 1;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

namespace {

using people::kB;
using people::object;
using people::rd;
using people::rd8;

constexpr std::uint32_t kListAt = 0x134f9f8, kTextsAt = 0x134f1c8, kTextOf = 0x1a8a50, kPhoto = 81;
constexpr std::uint32_t kHeads[kKinds + 1] = {96, 121, 144, 159, 245, 260, 77};  // (text ids: the kinds in their order, then the page's own)
constexpr int kTextsAStep = 12, kPhotosWaiting = 8;
constexpr double kLinesApart = 0.25, kFrameLives = 5.0;
constexpr double kOursLately = 3.0;  // s after the last of the Spawn page's people was in his fight: his combo is still theirs

struct Read {  // a trophy as the game has it
    int count = 0;
    bool got[3] = {false, false, false};
};

std::mutex g_m;  // what the frame's thread and the game's share; never held over a call into the game
Ask g_ask;
Got g_got[kCount];
int g_got_n = 0;
std::string g_lines, g_name[kCount];
long g_lines_no = 0;
Trophy g_all[kCount];
bool g_all_known = false;
int g_photos = 0;
bool g_no_seen[kNos] = {};
Told g_told;
Records g_best;
bool g_best_new = false;

std::atomic<bool> g_want{false}, g_look{false};
std::atomic<double> g_framed{-1e9};  // when frame() ran last
// the game's thread alone
bool g_touched[kCount] = {}, g_paid[kCount][3] = {};
Read g_was[kCount];
std::string g_text[kCount], g_head[kKinds + 1];
int g_reading = -1;  // the next of the texts to be read; -1: none asked for
bool g_texts = false, g_changed = false;
double g_ours_at = -1e9, g_told_at = 0, g_wrote_at = -1e9;
long g_asked[kCount] = {};
Crawl g_crawl;

double clock_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

bool calls() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseTrophyCall);
    if (s_blocked) TVR_LOG_LIMITED(1, kWarn, "vr: 1.0.1 trophies: no names and no phone pictures counted this run: the last run crashed in one of these calls; the game counts as ever");
    return g_host.cpu_call != nullptr && !s_blocked;
}
std::uint32_t call(std::uint32_t fn, const std::uint32_t* args, unsigned long n) {
    using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);
    crash::Phase phase(crash::kPhaseTrophyCall);
    return reinterpret_cast<CallFn>(g_host.cpu_call)(fn + kB, args, n);
}

// The game's list, if it is there and as it was read (0: not yet).
std::uint32_t list_now() {
    const std::uint32_t l = rd(kListAt + kB), first = object(l) ? rd(l + 8) : 0;
    if (!object(first)) return 0;
    if (rd(first + 0x2c) != 0 || rd(first + 0x4c * 83 + 0x2c) != 83 || rd(l + 0x14) != 0 || rd(l + 0x14 + 0x10 * 83) != 83) {
        TVR_LOG_LIMITED(3, kWarn, "vr: 1.0.1 trophies: WRONG: the game's list is not as it was read (first record %u, last %u, states %u and %u)", rd(first + 0x2c), rd(first + 0x4c * 83 + 0x2c), rd(l + 0x14),
                        rd(l + 0x14 + 0x10 * 83));
        return 0;
    }
    return l;
}
Read read_state(std::uint32_t list, int id) {
    const std::uint32_t s = list + 0x14 + 0x10 * static_cast<std::uint32_t>(id);
    Read r;
    r.count = static_cast<int>(rd(s + 4));
    for (std::uint32_t k = 0; k < 3; k++) r.got[k] = rd8(s + 0xc + k) != 0;  // (of one with a single step the first two are 1 from the start: Trophy.one)
    return r;
}

// Whether `best` would have given the step he is on (and the game says it has not).
bool past_a_step(std::uint32_t list, int id, int best) {
    const std::uint32_t r = rd(list + 8) + 0x4c * static_cast<std::uint32_t>(id);
    const Read s = read_state(list, id);
    if (s.got[2]) return false;
    const int goal = static_cast<int>(rd(r + (rd(r + 0x10) == 0 || s.got[1] ? 0xcu : s.got[0] ? 0x24u : 4u)));
    return less_is_better(id) ? best <= goal : best >= goal;
}

// Who was beaten, webbed up ...: the register that holds him at this call of the counter (-1: that call has no one).
int him_in(std::uint32_t from) {
    switch (from) {
        case 0x2af0f4: case 0x2af12c: case 0x2af318: case 0x2af334: case 0x2af354: case 0x2af388: case 0x2af3a4: case 0x2af3f8: return 5;
        case 0x2af524: case 0x2af6c0: case 0x2af6dc: case 0x2af70c: return 9;
        case 0x2b0ca4: case 0x2b0d50: case 0x2b0d6c: case 0x2b0d9c: return 6;
        case 0x2b6c0c: case 0x2fb7ac: return 4;
        case 0x324e2c: case 0x325510: case 0x3255f0: case 0x32561c: return 5;
        default: return -1;
    }
}

// Whether one of the Spawn page's people is in his fight (the game's set at player+0x554, as cheats.cpp walks it).
bool ours_in_fight(std::uint32_t player) {
    if (player == 0 || spawn::state().here == 0) return false;
    std::uint32_t todo[32], node = rd(player + 0x558);
    int n = 0;
    for (int seen = 0; seen < 256 && (object(node) || n > 0); seen++) {
        while (object(node) && n < 32) todo[n++] = node, node = rd(node + 8);
        if (n == 0) return false;
        const std::uint32_t here = todo[--n], o = rd(here + 0x10);
        if (object(o) && spawn::ours(people::id_of(o))) return true;
        node = rd(here + 0xc);
    }
    return false;
}

void tell_unlock(int id, int tier, bool paid, const std::string& name) {
    LOGI("vr: 1.0.1 trophies: UNLOCKED %d \"%s\" %s%s", id, name.empty() ? "(name not read yet)" : name.c_str(), kTierNames[tier], paid ? ", the game paid for it" : ", without pay (the game was in a silent state)");
}

// What the counts of this step changed: told, and put in the line for the cards.
void see_changes(std::uint32_t list) {
    for (int id = 0; id < kCount; id++) {
        if (!g_touched[id]) continue;
        g_touched[id] = false;
        const Read now = read_state(list, id), was = g_was[id];
        if (now.count != was.count) {
            g_changed = true;
            std::lock_guard<std::mutex> hold(g_m);
            g_told.counts++;
            TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 trophies: %d \"%s\" counted: %d -> %d", id, g_name[id].c_str(), was.count, now.count);
        }
        for (int k = 2, top = -1; k >= 0; k--) {
            if (!now.got[k] || was.got[k]) continue;
            g_changed = true;
            std::lock_guard<std::mutex> hold(g_m);
            tell_unlock(id, k, g_paid[id][k], g_name[id]);
            g_told.unlocked++;
            if (top < 0 && g_got_n < kCount) g_got[g_got_n++] = Got{id, k, g_paid[id][k]}, top = k;
            g_paid[id][k] = false;
        }
    }
}

void crawl_step(std::uint32_t player) {
    if (player == 0) return void(g_crawl.had = 0);
    const float now_has = people::rdf(player + 0x3c0);
    const bool on_wall = rd(player + 0x444) != 0;
    float put = 0;
    const bool fell = on_wall && now_has < g_crawl.had;  // (only then does it matter by what he climbs)
    if (!g_crawl.step(on_wall, fell && climb_drive_state().climbing, now_has, clock_now(), put)) return;
    if (auto* p = guest_ptr<float>(player + 0x3c0)) *p = put;
    std::lock_guard<std::mutex> hold(g_m);
    g_told.kept++;
}

void photos_step(std::uint32_t list) {
    {
        std::lock_guard<std::mutex> hold(g_m);
        if (g_photos == 0) return;
        if (!calls()) return void(g_photos = 0);
        g_photos--;
    }
    const std::uint32_t a[4] = {list, kPhoto, 1, 1};
    call(kCounter, a, 4);  // (it meets count_hook as the game's own calls do)
    LOGI("vr: 1.0.1 trophies: a picture with the phone counted as one of the game's (%d)", read_state(list, kPhoto).count);
}

std::string text_of(std::uint32_t texts, std::uint32_t id) {
    const std::uint32_t a[2] = {texts, id};
    const std::uint32_t at = call(kTextOf, a, 2);
    return at >= 0x10000u ? clean(guest_ptr<const char>(at), 400) : std::string();
}
// A few texts a step: 2 for each trophy, then the headings.
void texts_step(std::uint32_t list) {
    if (g_reading < 0) return;
    const std::uint32_t texts = rd(kTextsAt + kB), first = rd(list + 8);
    if (!object(texts) || !calls()) {
        g_reading = -1, g_texts = true;  // (without names: the app says so by its own words)
        g_changed = true;
        return;
    }
    static double s_from = 0;
    if (g_reading == 0) s_from = clock_now();
    for (int k = 0; k < kTextsAStep && g_reading >= 0; k++) {
        const int i = g_reading++;
        if (i < 2 * kCount) {
            const std::uint32_t r = first + 0x4c * static_cast<std::uint32_t>(i / 2);
            const std::string t = text_of(texts, rd(r + (i % 2 == 0 ? 0x14u : 0x8u)));
            if (i % 2 != 0) g_text[i / 2] = t;
            else {
                std::lock_guard<std::mutex> hold(g_m);
                g_name[i / 2] = t;
            }
        } else if (i - 2 * kCount <= kKinds) {
            g_head[i - 2 * kCount] = text_of(texts, kHeads[i - 2 * kCount]);
        } else {
            g_reading = -1, g_texts = true, g_changed = true;
            int none = 0;
            for (int t = 0; t < kCount; t++) none += g_name[t].empty() || g_text[t].empty();
            TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.1 trophies: the game's texts read in %.0f ms (\"%s\"; %d without one)", 1000 * (clock_now() - s_from), g_head[kKinds].c_str(), none);
        }
    }
}

// The list as the phone gets it: one line each, its fields apart by tabs (PhoneUi.trophies reads them).
void write_lines(std::uint32_t list) {
    const std::uint32_t first = rd(list + 8);
    std::lock_guard<std::mutex> hold(g_m);
    std::string out = "head";
    for (const std::string& h : g_head) out += "\t" + h;
    out += "\n";
    for (int id = 0; id < kCount; id++) {
        const std::uint32_t r = first + 0x4c * static_cast<std::uint32_t>(id);
        Trophy& t = g_all[id];
        const Read s = read_state(list, id);
        t.id = id, t.kind = static_cast<int>(rd(r + 0x28)), t.one = rd(r + 4) == 0 && rd(r + 0x24) == 0, t.count = s.count;
        t.goal[0] = static_cast<int>(rd(r + 4)), t.goal[1] = static_cast<int>(rd(r + 0x24)), t.goal[2] = static_cast<int>(rd(r + 0xc));
        t.pay[0] = static_cast<int>(rd(r + 0x18)), t.pay[1] = static_cast<int>(rd(r + 0x20)), t.pay[2] = static_cast<int>(rd(r + 0x1c));
        std::copy(s.got, s.got + 3, t.got);
        t.best = static_cast<int>(g_best.get(("t" + std::to_string(id)).c_str()));
        if (reach(id) == kHidden || t.kind < 0 || t.kind >= kKinds) continue;
        const int k = std::min(t.next(), 2);
        char b[160];
        std::snprintf(b, sizeof b, "t\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t", id, t.kind, t.one, static_cast<int>(reach(id)), t.next(), have(t), t.goal[k], static_cast<int>(1000 * share(t)), t.pay[k],
                      less_is_better(id));
        out += b + g_name[id] + "\t" + filled(g_text[id], t.goal[k]) + "\n";
    }
    int up[3];
    const int n = next_up(g_all, kCount, up, 3);
    out += "next";
    for (int i = 0; i < n; i++) out += "\t" + std::to_string(g_all[up[i]].id);
    out += "\n";
    if (g_no_seen[kSpawned]) out += "no\tspawn\n";
    if (g_no_seen[kFightCheat] || g_no_seen[kMoveCheat]) out += "no\tcheat\n";
    if (g_no_seen[kSuitsGiven]) out += "no\tsuits\n";
    g_all_known = true;
    if (out == g_lines) return;
    g_lines = std::move(out);
    g_lines_no++;
}

}  // namespace

void frame(const Ask& ask) {
    g_framed.store(clock_now(), std::memory_order_relaxed);
    bool write = false;
    {
        std::lock_guard<std::mutex> hold(g_m);
        g_ask = ask;
        if (g_best.file.empty() && !ask.folder.empty()) g_best.load(ask.folder + "/vr_trophies.txt");
        write = g_best_new && !g_best.file.empty();
    }
    static double s_written = -1e9;
    if (const double now = clock_now(); write && now - s_written > 5) {
        s_written = now;
        std::lock_guard<std::mutex> hold(g_m);
        g_best_new = false;
        if (!g_best.keep("version", 1)) TVR_LOG_LIMITED(3, kWarn, "vr: 1.0.1 trophies: his bests could not be written (vr_trophies.txt)");
    }
}

bool count_hook(Cpu& cpu) {
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[1] >= static_cast<std::uint32_t>(kCount)) return false;
    const int id = static_cast<int>(r[1]), n = static_cast<int>(r[2]);
    const bool adds = r[3] != 0;
    const std::uint32_t list = r[0], from = (r[14] & ~1u) - 4 - kB;
    Ask ask;
    {
        std::lock_guard<std::mutex> hold(g_m);
        ask = g_ask;
    }
    bool spawned = false;
    if (farm(id) == kFight) {
        if (const int q = him_in(from); q >= 0) {
            const std::uint32_t him = r[q];
            const bool known = object(him) && people::by_id(people::id_of(him)) == him;
            spawned = known && spawn::ours(people::id_of(him));
            if (!known) TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 trophies: WRONG: who was beaten could not be read (trophy %d, asked at %x, %x): it counts", id, from, him);
        } else if (id == 9 || id == 10 || id == 20) {  // (a combo, a finisher, his own life: nobody is named)
            const double now = clock_now();
            if (ours_in_fight(people::player_now())) g_ours_at = now;
            spawned = now - g_ours_at < kOursLately;
        }
    }
    if (const No no = refuse(id, ask.now, spawned); no != kCounts) {
        std::lock_guard<std::mutex> hold(g_m);
        g_told.refused++;
        if (!g_no_seen[no]) g_no_seen[no] = true, g_changed = true;
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 trophies: %d \"%s\" does not count: %s", id, g_name[id].c_str(), kNoWhy[no]);
        return true;
    }
    if (list == rd(kListAt + kB) && object(list)) {
        if (!g_touched[id]) g_was[id] = read_state(list, id), g_touched[id] = true, g_paid[id][0] = g_paid[id][1] = g_paid[id][2] = false;
        g_asked[id]++;
        if (!adds && n > 0 && !(id >= 37 && id <= 41)) {
            std::lock_guard<std::mutex> hold(g_m);
            const std::string key = "t" + std::to_string(id);
            const int best = static_cast<int>(g_best.get(key.c_str()));
            // (one that goes past a step this save has not given is another save's, or was done where the game does not count: it begins again)
            if (best <= 0 || past_a_step(list, id, best) || (less_is_better(id) ? n < best : n > best)) {
                if (best != n) g_best.best[key] = static_cast<float>(n), g_best_new = g_changed = true;
            }
        }
    }
    return false;
}

bool card_hook(Cpu& cpu) {
    const std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    if (r[1] < static_cast<std::uint32_t>(kCount) && r[2] < 3) g_paid[r[1]][r[2]] = true;
    if (clock_now() - g_framed.load(std::memory_order_relaxed) > kFrameLives) {  // (nobody here to show ours)
        TVR_LOG_LIMITED(5, kWarn, "vr: 1.0.1 trophies: the port draws no frames now: the game's own card of %u shows", r[1]);
        return false;
    }
    TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 trophies: the game's own card of %u (%s) left out: the port's comes after the fight", r[1], r[2] < 3 ? kTierNames[r[2]] : "?");
    return true;
}

void step() {
    const std::uint32_t list = list_now(), player = people::player_now();
    if (list == 0) return;
    const double now = clock_now();
    static bool s_said = false;
    if (!s_said) {
        s_said = true;
        int done = 0, of = 0;
        for (int i = 0; i < kCount; i++) if (reach(i) == kCan) of++, done += read_state(list, i).got[2];
        LOGI("vr: 1.0.1 trophies: the game's list is there: %d of %d that can be reached are gold; its own card is replaced by the port's; the phone's names and pictures: %s", done, of, calls() ? "on" : "off this run");
    }
    if (ours_in_fight(player)) g_ours_at = now;
    photos_step(list);
    see_changes(list);
    crawl_step(player);
    if (g_want.exchange(false, std::memory_order_relaxed)) g_reading = 0;
    texts_step(list);
    if (g_texts && g_changed && (g_look.load(std::memory_order_relaxed) || !g_all_known) && now - g_wrote_at >= kLinesApart) g_changed = false, g_wrote_at = now, write_lines(list);
    if (now - g_told_at > 10) {
        g_told_at = now;
        static long s_seen[4] = {};
        std::lock_guard<std::mutex> hold(g_m);
        const long is[4] = {g_told.counts, g_told.refused, g_told.unlocked, g_told.kept};
        if (std::equal(is, is + 4, s_seen)) return;
        TVR_LOG_LIMITED(200, kInfo, "vr: 1.0.1 trophies over 10 s: counted %ld, not counted %ld (%s%s%s), unlocked %ld, rests on a wall that were no stop %ld", is[0] - s_seen[0], is[1] - s_seen[1],
                        g_no_seen[kSpawned] ? "people of the Spawn page; " : "", g_no_seen[kFightCheat] || g_no_seen[kMoveCheat] ? "cheats; " : "", g_no_seen[kSuitsGiven] ? "suits given" : "", is[2] - s_seen[2],
                        is[3] - s_seen[3]);
        std::copy(is, is + 4, s_seen);
    }
}

int take(Got* out, int most) {
    std::lock_guard<std::mutex> hold(g_m);
    const int n = std::min(g_got_n, most);
    std::copy(g_got, g_got + n, out);
    std::copy(g_got + n, g_got + g_got_n, g_got);
    g_got_n -= n;
    return n;
}
void want() { g_want.store(true, std::memory_order_relaxed); }
void look(bool open) { g_look.store(open, std::memory_order_relaxed); }
bool snapshot(long& seen, std::string& out) {
    std::lock_guard<std::mutex> hold(g_m);
    if (g_lines_no == seen) return false;
    seen = g_lines_no;
    out = g_lines;
    return true;
}
std::string name_of(int id) {
    std::lock_guard<std::mutex> hold(g_m);
    return id >= 0 && id < kCount ? g_name[id] : std::string();
}
int pay_of(int id, int tier) {
    std::lock_guard<std::mutex> hold(g_m);
    return g_all_known && id >= 0 && id < kCount && tier >= 0 && tier < 3 ? g_all[id].pay[tier] : 0;
}
bool one_step(int id) {
    std::lock_guard<std::mutex> hold(g_m);
    return g_all_known && id >= 0 && id < kCount && g_all[id].one;
}
void photo() {
    std::lock_guard<std::mutex> hold(g_m);
    g_photos = std::min(g_photos + 1, kPhotosWaiting);
}
Told told() {
    std::lock_guard<std::mutex> hold(g_m);
    return g_told;
}


}  // namespace tvr::trophies
