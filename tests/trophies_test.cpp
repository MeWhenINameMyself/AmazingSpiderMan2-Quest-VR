// 1.0.1 (item 102): vr/trophies.h and vr/trophies.cpp as they are, beside the game's own counter, pay and save as read (0x38d1a0, 0x3907e0,
// 0x38d0e0, 0x364f7c: work75/trophy103/report.md), written here a second time. Arguments: "crashed", "layout".
#include <cstdarg>
#include <string>
#include <vector>

#include "people_game.h"
#include "trophy_table.h"
#include "vr/climb.h"
#include "vr/phone_moves.h"
#include "vr/spawn.h"
#include "vr/trophies.h"
using namespace pg;
namespace tr = tvr::trophies;
double g_test_time = 100;
static int g_bad = 0, g_all_n = 0;
#define CHECK(c, ...) do { g_all_n++; if (!(c) && g_bad++ < 12) { std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::set<int> s_ours;
static bool s_by_hand = false;
namespace tvr {
struct Cpu { std::uint32_t r[16] = {}; };
std::uint32_t* guest_regs(Cpu& c) { return c.r; }
ClimbDriveState climb_drive_state() { ClimbDriveState s; s.climbing = s_by_hand; return s; }
namespace spawn {
bool ours(int id) { return s_ours.count(id) != 0; }
State state() { State s; s.here = static_cast<int>(s_ours.size()); return s; }
}  // namespace spawn
}  // namespace tvr

// ---- the game's list, twice: `hooked` runs the port's hooks before its own code, as the runtime does
struct List {
    std::uint32_t at = 0, rec = 0;
    bool hooked = false, silent = false, shut = false;
    long points = 0, saves = 0;
    std::vector<std::pair<int, int>> cards;
    std::vector<std::string> gone;
    std::uint32_t st(int id) const { return at + 0x14 + 0x10 * static_cast<std::uint32_t>(id); }
    void make(bool hooks) {
        *this = List{};
        hooked = hooks;
        at = g.make(0x600), rec = g.make(0x4c * 84);
        u32(at + 8) = rec;
        for (int i = 0; i < 84; i++) {
            for (int k = 0; k < 13; k++) u32(rec + 0x4c * static_cast<std::uint32_t>(i) + 4 + 4 * static_cast<std::uint32_t>(k)) = static_cast<std::uint32_t>(kTrophyTable[i][k]);
            u32(st(i)) = static_cast<std::uint32_t>(i), u32(st(i) + 8) = static_cast<std::uint32_t>(kTrophyTable[i][9]);
            const bool one = kTrophyTable[i][3] == 0;
            u8(st(i) + 0xf) = one, u8(st(i) + 0xc) = u8(st(i) + 0xd) = one;
        }
    }
    void unlock(int id, int tier) {
        u8(st(id) + 0xcu + static_cast<unsigned>(tier)) = 1, u8(at + 0x58c) = 1;
        if (silent) return;
        const int pay = kTrophyTable[id][tier == 0 ? 5 : tier == 1 ? 7 : 6], goal = kTrophyTable[id][tier == 0 ? 0 : tier == 1 ? 8 : 2];
        points += pay;
        tvr::Cpu c;
        c.r[0] = 0x2f00000, c.r[1] = static_cast<std::uint32_t>(id), c.r[2] = static_cast<std::uint32_t>(tier), c.r[14] = 0x37109c + kB;
        if (!hooked || !tr::card_hook(c)) cards.push_back({id, tier});
        u32(at + 0x588) += static_cast<std::uint32_t>(goal);
        for (int k = 0; k < 3; k++) {
            int n = 0;
            for (int i = 0; i < 84; i++) n += u8(st(i) + 0xcu + static_cast<unsigned>(k)) != 0;
            const int all = k == 0 ? 62 : k == 1 ? 63 : 64;
            if (tier == k && u8(st(all) + 0xe) == 0 && n > (k == 0 ? 0x53 : 0x52)) count(all, 1, 1, 0x38dec0);
        }
    }
    void count(int id, int n, int add, std::uint32_t from, int reg = -1, std::uint32_t him = 0) {  // 0x38d1a0
        if (hooked) {
            tvr::Cpu c;
            c.r[0] = at, c.r[1] = static_cast<std::uint32_t>(id), c.r[2] = static_cast<std::uint32_t>(n), c.r[3] = static_cast<std::uint32_t>(add), c.r[14] = from + 4 + kB;
            if (reg >= 0) c.r[reg] = him;
            if (tr::count_hook(c)) return;
        }
        if (shut && id != 56 && id != 7 && id != 42) return;
        const int* r = kTrophyTable[id];
        const std::uint32_t s = st(id);
        if (add) {
            n += static_cast<int>(u32(s + 4)), u32(s + 4) = static_cast<std::uint32_t>(n);
            if (u8(s + 0xe) == 0 && r[11] != 0) u8(at + 0x58c) = 1;
        }
        const bool less = id == 83 || id == 25;
        const auto met = [&](int goal) { return less ? n <= goal : n >= goal; };
        if (u8(s + 0xf) == 0) {
            if (u8(s + 0xc) == 0 && met(r[0])) unlock(id, 0);
            if (u8(s + 0xd) == 0 && met(r[8])) unlock(id, 1);
        }
        if (u8(s + 0xe) == 0 && met(r[2])) unlock(id, 2);
    }
    std::vector<unsigned char> save() {  // 0x395180 -> 0x364f7c
        std::vector<unsigned char> b;
        const auto w = [&](std::uint32_t v) { for (int k = 0; k < 4; k++) b.push_back(static_cast<unsigned char>(v >> (8 * k))); };
        w(u32(at + 0x588)), w(84);
        for (int i = 0; i < 84; i++) w(static_cast<std::uint32_t>(i)), w(u32(st(i) + 4)), b.push_back(u8(st(i) + 0xc)), b.push_back(u8(st(i) + 0xd)), b.push_back(u8(st(i) + 0xe));
        return b;
    }
    std::vector<unsigned char> bytes() const { return {g_mem_at + at + 0xc, g_mem_at + at + 0x590}; }
};
static List s_real, s_alone;
static std::map<std::uint32_t, std::string> s_words;  // text id -> what it says
static std::uint32_t s_texts = 0, s_word_at = 0;
static int s_text_calls = 0;
static std::uint32_t more_calls(std::uint32_t fn, const std::uint32_t* a, unsigned long n, bool& did) {
    if (fn == 0x38d1a0 + kB && n == 4) {
        did = true;
        CHECK(a[0] == s_real.at, "the counter is asked for the game's own list");
        s_real.count(static_cast<int>(a[1]), static_cast<int>(a[2]), static_cast<int>(a[3]), 0x12345678);
        return 0;
    }
    if (fn == 0x1a8a50 + kB && n == 2) {
        did = true, s_text_calls++;
        CHECK(a[0] == s_texts, "the texts are asked of the game's own");
        const auto w = s_words.find(a[1]);
        const std::string t = w == s_words.end() ? "" : w->second;
        std::memcpy(g_mem_at + s_word_at, t.c_str(), t.size() + 1);
        return s_word_at;
    }
    return 0;
}
static bool said(const char* what) {
    for (const std::string& s : tvr::g_said) if (s.find(what) != std::string::npos) return true;
    return false;
}
static tr::Ask ask;
static void step(int n = 1) { for (int i = 0; i < n; i++) tr::frame(ask), tr::step(), g_test_time += 1 / 60.0; }
static std::vector<tr::Got> got() {
    tr::Got o[100];
    const int n = tr::take(o, 100);
    return {o, o + n};
}
static int rnd(int n) { return std::rand() % n; }

static void plain() {
    int can = 0, hidden = 0;
    for (int i = 0; i < 84; i++) {
        can += tr::reach(i) == tr::kCan, hidden += tr::reach(i) == tr::kHidden;
        CHECK((kTrophyTable[i][12] == 0) == (tr::reach(i) == tr::kHidden), "%d is hidden as the game hides it", i);
    }
    CHECK(can == 84 - 11 - 5 - 2 - 3 && hidden == 11, "63 can be reached (%d), 11 are hidden (%d); 5 want friends, 2 the Arena, 3 all the others", can, hidden);
    tr::Trophy t;
    t.id = 11, t.goal[0] = 100, t.goal[1] = 200, t.goal[2] = 500;
    CHECK(tr::have(t) == -1 && tr::share(t) == 0, "nothing known, nothing said");
    t.count = 137, t.got[0] = true;
    CHECK(tr::have(t) == 137 && t.next() == 1 && std::fabs(tr::share(t) - 0.685f) < 1e-3f, "137 of 200");
    t = {}, t.id = 5, t.goal[0] = 70, t.goal[1] = 140, t.goal[2] = 210, t.best = 66;
    CHECK(tr::have(t) == 66, "his best stands where the game keeps none");
    t.best = 90;
    CHECK(tr::have(t) == -1, "a best past a step the game did not give is another save's");
    t = {}, t.id = 83, t.goal[0] = 3, t.goal[1] = 2, t.goal[2] = 1, t.best = 6;
    CHECK(tr::have(t) == 6 && std::fabs(tr::share(t) - 0.5f) < 1e-3f, "fewer minutes are better");
    std::vector<tr::Trophy> all(84);
    for (int i = 0; i < 84; i++) all[static_cast<std::size_t>(i)].id = i, all[static_cast<std::size_t>(i)].goal[0] = 10, all[static_cast<std::size_t>(i)].goal[1] = 20, all[static_cast<std::size_t>(i)].goal[2] = 30;
    all[11].count = 5, all[12].count = 9, all[21].count = 9, all[57].count = 9, all[13].count = 2, all[14].count = 7, all[15].count = 40, all[15].got[0] = all[15].got[1] = all[15].got[2] = true;
    int up[3];
    CHECK(tr::next_up(all.data(), 84, up, 3) == 3 && up[0] == 12 && up[1] == 14 && up[2] == 11, "the three nearest, none out of reach, none done: %d %d %d", up[0], up[1], up[2]);
    all[14].count = all[11].count = all[13].count = 0;
    CHECK(tr::next_up(all.data(), 84, up, 3) == 1 && up[0] == 12, "one that is not begun is not near");
    CHECK(tr::filled("Fall %s meters, 10%% (%d)", 230) == "Fall 230 meters, 10% (230)", "%s", tr::filled("Fall %s meters, 10%% (%d)", 230).c_str());
    CHECK(tr::filled("100%", 3) == "100%", "a sign at the end");
    CHECK(tr::clean("a\tb\n", 99) == "a b", "no tabs, no line ends");
    CHECK(tr::clean("\xc3\xa9\xff" "x\xf0\x9f\x98\x80y\xe2\x82\xac\xe2\x82", 99) == "\xc3\xa9xy\xe2\x82\xac", "only what JNI takes");
    // the cards: never in a fight, a moment after it, one after the other, many as one
    tr::Cards c;
    tr::Got g0;
    c.add({3, 0, true}), c.add({3, 1, true}), c.add({9, 0, true});
    CHECK(c.n == 2 && c.wait[0].tier == 1, "one achievement, one card, its highest step");
    CHECK(c.step(true, true, 10, g0) == 0 && c.step(true, false, 11, g0) == 0 && c.step(true, false, 11.6, g0) == 1 && g0.id == 3, "1.5 s after the fight");
    CHECK(c.step(true, false, 14, g0) == 0 && c.step(true, false, 16.2, g0) == 1 && g0.id == 9 && c.n == 0, "the next one when the first has gone");
    for (int i = 0; i < 6; i++) c.add({30 + i, 0, true});
    CHECK(c.step(true, false, 40, g0) == 6 && c.n == 0, "many at once: one card");
    c.add({1, 0, true});
    CHECK(c.step(false, false, 60, g0) == 0 && c.n == 0, "off: none, none later");
    // a wall climbed in pulls
    tr::Crawl w;
    float put = 0;
    CHECK(!w.step(true, true, 5000, 1, put) && w.step(true, true, 0, 1.5, put) && put == 5000 && !w.step(true, true, 5100, 1.6, put) && w.had == 5100, "a rest between two pulls is no stop");
    CHECK(!w.step(true, true, 0, 4, put) && w.had == 0, "two seconds are one");
    CHECK(!w.step(true, false, 300, 5, put) && !w.step(true, false, 0, 5.1, put), "the stick's climb is the game's own");
    w.step(true, true, 900, 6, put);
    CHECK(!w.step(false, true, 0, 6.1, put) && !w.step(true, true, 0, 6.2, put), "off the wall is off it");
}

int main(int argc, char** argv) {
    const std::string how = argc > 1 ? argv[1] : "";
    if (how.empty()) plain();
    g.open();
    g_host.cpu_call = &cpu_call;
    g_more = &more_calls;
    s_real.make(true), s_alone.make(false);
    tr::look(true);
    step(2);
    CHECK(!said("WRONG"), "no list yet: nothing said");
    u32(0x134f9f8 + kB) = s_real.at;
    s_texts = g.make(64), s_word_at = g.make(1024), u32(0x134f1c8 + kB) = s_texts;
    for (int i = 0; i < 84; i++) s_words[static_cast<std::uint32_t>(kTrophyTable[i][4])] = "Name " + std::to_string(i), s_words[static_cast<std::uint32_t>(kTrophyTable[i][1])] = "Do %s of " + std::to_string(i);
    for (int id : {77, 96, 121, 144, 159, 245, 260}) s_words[static_cast<std::uint32_t>(id)] = "Head " + std::to_string(id);
    std::string lines;
    long seen = 0;
    if (how == "layout") {  // another list than the one read: nothing is asked, nothing written, the game counts as ever
        u32(s_real.st(83)) = 7;
        const auto was = s_real.bytes();
        tr::want(), tr::photo(), step(30);
        CHECK(said("WRONG") && g.calls.empty() && !tr::snapshot(seen, lines) && s_real.bytes() == was, "a list of another build is left alone");
        std::printf("trophies (layout): %d checks, %d failed\n", g_all_n, g_bad);
        return g_bad != 0;
    }
    if (how == "crashed") {
        tvr::crash::s_last = tvr::crash::kPhaseTrophyCall;
        tr::want(), tr::photo(), step(30);
        CHECK(g.calls.empty(), "after a crash in it nothing is called");
        CHECK(tr::snapshot(seen, lines) && lines.find("t\t11\t") != std::string::npos, "the list comes all the same, without names");
        s_real.count(11, 1, 1, 0x2af0f4, 5, g.enemy());
        CHECK(u32(s_real.st(11) + 4) == 1, "the game counts");
        std::printf("trophies (crashed): %d checks, %d failed\n", g_all_n, g_bad);
        return g_bad != 0;
    }
    step();
    CHECK(said("the game's list is there: 0 of 63"), "said once what is there");

    // ---- the save: the same counts with the port's hooks and without, byte for byte, and the same pay
    const std::uint32_t foe = g.enemy();
    long unlocked = 0;
    std::map<int, int> told_of;  // id -> the highest step told
    for (int k = 0; k < 20000; k++) {
        const int id = rnd(84);
        const bool add = !(id <= 9 || id == 20 || (id >= 31 && id <= 41) || id == 77 || id == 83 || (id >= 65 && id <= 72));
        const int n = add ? 1 + rnd(3) / 2 : id == 83 ? 1 + rnd(400) / (1 + k / 200) : rnd(1 + std::min(1100, k / 8));
        if (rnd(400) == 0) s_real.silent = s_alone.silent = !s_real.silent;
        if (rnd(400) == 0) s_real.shut = s_alone.shut = !s_real.shut;
        s_real.count(id, n, add, 0x2af0f4, 5, foe), s_alone.count(id, n, add, 0x2af0f4);
        if (rnd(3) == 0) step();
        if (rnd(900) == 0) tr::want();
        for (const tr::Got& o : got()) unlocked++, told_of[o.id] = std::max(told_of[o.id], o.tier);
        if (s_real.save() != s_alone.save() || s_real.points != s_alone.points) { CHECK(false, "after %d counts the save is another than the game's own", k); break; }
    }
    CHECK(s_real.bytes() == s_alone.bytes(), "the whole list is what the game alone makes of it");
    step();
    for (const tr::Got& o : got()) unlocked++, told_of[o.id] = std::max(told_of[o.id], o.tier);
    CHECK(s_real.points > 5000 && unlocked > 60, "much was unlocked (%ld points, %ld told)", s_real.points, unlocked);
    CHECK(s_real.cards.empty() && s_alone.cards.size() > 50, "the game's own card never comes (%zu without the hook)", s_alone.cards.size());
    for (const auto& [id, tier] : s_alone.cards) CHECK(told_of.count(id) != 0 && told_of[id] >= tier, "a card of the game's own, %d %d, is none of ours", id, tier);

    // ---- what does not count
    s_real.make(true), s_alone.make(false);
    u32(0x134f9f8 + kB) = s_real.at;
    step(), got();
    const std::uint32_t his = g.enemy(), ours = g.enemy();
    s_ours = {g.id(ours)};
    const struct { std::uint32_t from; int reg, id; } kCalls[] = {{0x2af0f4, 5, 11}, {0x2af12c, 5, 11}, {0x2af318, 5, 19}, {0x2af334, 5, 19}, {0x2af354, 5, 13}, {0x2af388, 5, 14}, {0x2af3a4, 5, 13}, {0x2af3f8, 5, 14},
                                                                  {0x2af524, 9, 11}, {0x2af6c0, 9, 19}, {0x2af6dc, 9, 13}, {0x2af70c, 9, 14}, {0x2b0ca4, 6, 11}, {0x2b0d50, 6, 13}, {0x2b0d6c, 6, 19}, {0x2b0d9c, 6, 14},
                                                                  {0x2b6c0c, 4, 12}, {0x2fb7ac, 4, 12}, {0x324e2c, 5, 17}, {0x325510, 5, 16}, {0x3255f0, 5, 15}, {0x32561c, 5, 18}};
    for (const auto& c : kCalls) {
        const auto was = s_real.save();
        s_real.count(c.id, 1, 1, c.from, c.reg, ours);
        CHECK(s_real.save() == was, "one of the Spawn page's people counts at %x", c.from);
        s_real.count(c.id, 1, 1, c.from, c.reg, his);
        CHECK(s_real.save() != was, "a real one does not count at %x", c.from);
    }
    CHECK(said("does not count: one of the Spawn page's"), "said why");
    g.out_of_set(ours), g_test_time += 10;
    s_real.count(9, 150, 0, 0x56ca24);
    CHECK(u8(s_real.st(9) + 0xc) == 1, "a combo on real ones counts");
    u8(ours + 0x5d) = 1, g.rebuild();  // (he joins the fight in this very step)
    s_real.count(10, 10, 1, 0x2b017c), s_real.count(20, 9, 0, 0x32d110);
    CHECK(u32(s_real.st(10) + 4) == 0 && u8(s_real.st(20) + 0xc) == 0, "with one of ours in the fight a finisher does not");
    g.out_of_set(ours), step();
    s_real.count(10, 10, 1, 0x2b017c);
    CHECK(u32(s_real.st(10) + 4) == 0, "... nor right after he fell");
    g_test_time += 4, step(), s_real.count(10, 10, 1, 0x2b017c);
    CHECK(u32(s_real.st(10) + 4) == 10, "... but later");
    s_ours.clear();
    const struct { bool fight, move, suits; int id, n, add; } kCheats[] = {{true, false, false, 11, 1, 1}, {true, false, false, 73, 1, 1}, {true, false, false, 83, 1, 0}, {false, true, false, 0, 50, 0}, {false, true, false, 4, 600, 0}, {false, false, true, 41, 7, 0}};
    for (const auto& c : kCheats) {
        const auto was = s_real.save();
        ask.now = {c.fight, c.move, c.suits}, tr::frame(ask);
        s_real.count(c.id, c.n, c.add, 0x2af0f4, 5, his);
        CHECK(s_real.save() == was, "%d counts with its cheat on", c.id);
        s_real.count(78, 1, 1, 0x4622a0);
        CHECK(s_real.save() != was, "a mission counts with any cheat on");
        ask.now = {}, tr::frame(ask);
        const auto then = s_real.save();
        s_real.count(c.id, c.n, c.add, 0x2af0f4, 5, his);
        CHECK(s_real.save() != then, "%d does not count with the cheat off again", c.id);
    }
    step(), got();
    tr::want(), step(40);
    CHECK(tr::snapshot(seen, lines) && lines.find("no\tspawn\n") != std::string::npos && lines.find("no\tcheat\n") != std::string::npos && lines.find("no\tsuits\n") != std::string::npos, "the app is told what did not count");

    // ---- an unlock is told once, with whether it was paid
    s_real.count(80, 5, 1, 0x462344), step();
    auto o = got();
    CHECK(o.size() == 1 && o[0].id == 80 && o[0].tier == 1 && o[0].paid, "bronze and silver in one step: one card, the higher (%zu)", o.size());
    s_real.silent = true, s_real.count(80, 15, 1, 0x462344), s_real.silent = false, step();
    o = got();
    CHECK(o.size() == 1 && o[0].tier == 2 && !o[0].paid, "a silent one was not paid");
    s_real.count(42, 1, 1, 0x46223c), step(), o = got();
    CHECK(o.size() == 1 && o[0].id == 42 && o[0].tier == 2, "one that has a single step");
    s_real.count(80, 1, 1, 0x462344), step();
    CHECK(got().empty(), "gold stays gold: no card twice");
    u8(s_real.st(79) + 0xe) = 1, step(3);
    CHECK(got().empty(), "a save loaded is no unlock");

    // ---- the game's own card stays away only while somebody is here to show ours
    s_real.cards.clear(), g_test_time += 6, s_real.count(79, 5, 1, 0x4622d8);
    CHECK(s_real.cards.size() == 2 && s_real.cards[0].first == 79, "no frames of the port's: the game's own cards, bronze and silver (%zu)", s_real.cards.size());
    step(), got(), s_real.cards.clear(), s_real.count(82, 20, 1, 0x46235c), step();
    CHECK(s_real.cards.empty() && got().size() == 1, "... and with them ours");
    CHECK(tr::one_step(42) && tr::one_step(65) && !tr::one_step(11), "a chapter has one step, as the game has it (no bronze, no silver goal)");
    CHECK(tr::card_words({11, 1, true}, 1, "Street Cleaner", 70, false) == "Achievement, silver: Street Cleaner. +70 Spider Points", "a card's words");
    CHECK(tr::card_words({10, 2, false}, 1, "Big Finish!", 150, false) == "Achievement, gold: Big Finish!", "... not paid, no points");
    CHECK(tr::card_words({42, 2, true}, 1, "Power Outage", 150, true) == "Achievement: Power Outage. +150 Spider Points", "... one step, no metal");
    CHECK(tr::card_words({42, 2, false}, 1, "ab|cd", 150, true) == "Achievement: abcd", "... no line marks of the game's Japanese");
    CHECK(tr::card_words({42, 2, true}, 6, "x", 150, true).rfind("6 new achievements", 0) == 0, "... many");

    // ---- a picture of the phone's
    const int pictures = static_cast<int>(u32(s_real.st(81) + 4));
    tr::photo(), step(2);
    CHECK(static_cast<int>(u32(s_real.st(81) + 4)) == pictures + 1, "a phone picture is one of the pictures");
    step(5);
    CHECK(static_cast<int>(u32(s_real.st(81) + 4)) == pictures + 1, "... and one only");

    // ---- the wall hand over hand
    u32(g.player + 0x444) = 1, f32(g.player + 0x3c0) = 6400, s_by_hand = true, step();
    f32(g.player + 0x3c0) = 0, step(3);
    CHECK(f32(g.player + 0x3c0) == 6400, "a rest between two pulls: %g", static_cast<double>(f32(g.player + 0x3c0)));
    s_by_hand = false, f32(g.player + 0x3c0) = 0, step();
    CHECK(f32(g.player + 0x3c0) == 0, "with the stick the game's own rule");

    // ---- the lines: only while the app is open, and not at every step
    s_ours.clear();
    tr::look(false), step(20), tr::snapshot(seen, lines);
    for (int m = 30; m < 60; m++) s_real.count(5, m, 0, 0x283ac4), step();
    CHECK(!tr::snapshot(seen, lines), "the phone away: nothing is written");
    tr::look(true);
    int wrote = 0;
    for (int m = 1; m <= 60; m++) s_real.count(5, 60 + m % 5, 0, 0x283ac4), s_real.count(15, m % 30 == 0, 1, 0x3255f0, 5, his), step(), wrote += tr::snapshot(seen, lines);
    CHECK(wrote >= 1 && wrote <= 5, "a second of climbing: %d times", wrote);
    step(20), tr::snapshot(seen, lines);
    CHECK(tr::name_of(11) == "Name 11" && tr::pay_of(11, 2) == 150 && tr::one_step(42) && !tr::one_step(11), "a card has its words");
    s_real.count(11, 1, 1, 0x2af0f4, 5, his), s_real.count(5, 66, 0, 0x283ac4), step(20);
    CHECK(tr::snapshot(seen, lines) && !tr::snapshot(seen, lines), "new lines once");
    CHECK(lines.rfind("head\tHead 96\tHead 121\tHead 144\tHead 159\tHead 245\tHead 260\tHead 77\n", 0) == 0, "the headings");
    const std::string eleven = "t\t11\t1\t0\t0\t0\t" + std::to_string(u32(s_real.st(11) + 4)) + "\t100\t";
    CHECK(lines.find(eleven) != std::string::npos && lines.find("\tName 11\tDo 100 of 11\n") != std::string::npos, "the count, the goal, the words: %s", lines.substr(lines.find("t\t11"), 60).c_str());
    CHECK(lines.find("t\t5\t0\t0\t0\t0\t66\t70\t942\t30\t0\tName 5\tDo 70 of 5\n") != std::string::npos, "his best along a wall: %s", lines.substr(lines.find("t\t5\t"), 60).c_str());
    CHECK(lines.find("\nt\t25\t") == std::string::npos && lines.find("\nt\t57\t") == std::string::npos, "the hidden ones stay hidden");
    CHECK(lines.find("\nnext\t5\t") != std::string::npos, "the nearest first: %s", lines.substr(lines.find("\nnext")).c_str());

    // ---- a best of another save (or one done in the tutorial) does not stand in the way of this one's
    s_real.shut = true, s_real.count(3, 400, 0, 0x2839d8), s_real.shut = false, step(20);
    tr::snapshot(seen, lines);  // (nothing new to say: it is no nearer than before)
    CHECK(lines.find("t\t3\t0\t0\t0\t0\t-1\t200\t") != std::string::npos, "a step not given is not said to be near: %s", lines.substr(lines.find("t\t3\t"), 60).c_str());
    s_real.count(3, 120, 0, 0x2839d8), step(20);
    CHECK(tr::snapshot(seen, lines) && lines.find("t\t3\t0\t0\t0\t0\t120\t200\t") != std::string::npos, "the next try counts: %s", lines.substr(lines.find("t\t3\t"), 60).c_str());

    // ---- his bests outlive the run
    const char* folder = std::getenv("TVR_TEST_DIR");
    if (folder != nullptr) {
        ask.folder = folder, std::remove((ask.folder + "/vr_trophies.txt").c_str());
        tr::frame(ask);  // (the file is read: what was seen before it begins again)
        s_real.count(5, 68, 0, 0x283ac4), g_test_time += 20, tr::frame(ask);
        tvr::Records r;
        r.load(ask.folder + "/vr_trophies.txt");
        CHECK(r.get("t5") == 68, "his best is kept: %g", static_cast<double>(r.get("t5")));
    }
    CHECK(g.wrong_calls == 0, "no call the game does not have (%d)", g.wrong_calls);
    CHECK(s_text_calls >= 175, "all texts read (%d)", s_text_calls);
    std::printf("trophies: %d checks, %d failed\n", g_all_n, g_bad);
    return g_bad != 0;
}
