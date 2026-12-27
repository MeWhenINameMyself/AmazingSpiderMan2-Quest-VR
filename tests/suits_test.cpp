// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (items 69, 106): the suits of the VR menu on the PC: the very vr/suits.cpp and suits.h against a stand-in of the game (its
// memory, its table of suits with Revived 1.12's two at its end, its save; each of its functions at the game's own address, the
// port's hook run before it as the runtime does). tools/test_suits.py builds and runs it. Argument: assets/suits.txt.
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>

#include "core/crash.h"
#include "core/host.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/player.h"
#include "vr/suits.h"
#include "vr/web_colour.h"

namespace tvr {
Host g_host;
std::uint8_t* g_mem = nullptr;
std::string g_logged;
bool g_crashed_before = false;
}  // namespace tvr
using namespace tvr;

static int g_bad = 0;
static void check(bool good, const std::string& what) {
    std::printf("%s%s\n", good ? "ok    " : "FAIL: ", what.c_str());
    g_bad += good ? 0 : 1;
}
static std::string file_of(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

// ---- the stand-in of the game
static constexpr std::uint32_t kB = kGameLoadBias, kSize = 160u << 20;
static std::uint32_t& w(std::uint32_t at) { return *reinterpret_cast<std::uint32_t*>(g_mem + at); }
static const char* s(std::uint32_t at) { return reinterpret_cast<const char*>(g_mem + at); }
struct Game {
    std::uint32_t top = 0x3000000;
    std::uint32_t owner = 0, save = 0, player = 0, table = 0;
    int saved = -1, saves = 0, bodies = 0, strengths = 0;
    std::string body;                             // the model he wears now
    int hooks = 0;
    std::uint32_t make(std::uint32_t n) {
        const std::uint32_t at = top;
        top += (n + 63) & ~63u;
        if (top > kSize) std::abort();
        std::memset(g_mem + at, 0xcd, n);
        return at;
    }
    std::uint32_t text(const std::string& t) {
        const std::uint32_t at = make(static_cast<std::uint32_t>(t.size()) + 1);
        std::memcpy(g_mem + at, t.c_str(), t.size() + 1);
        return at;
    }
    std::uint32_t call(std::uint32_t at, std::initializer_list<std::uint32_t> args, std::uint32_t lr = 0x700000);
    int worn() const { return guarded_get(&w(owner + 0x2a00)); }
    void wear(int id) { guarded_set(&w(owner + 0x2a00), id, 0x5a5a1234u + static_cast<std::uint32_t>(id)); }
};
static Game g;
static std::map<std::uint32_t, std::function<std::uint32_t(std::uint32_t*)>> g_code;

static std::uint32_t run(std::uint32_t at, std::uint32_t* r) {  // a function of the game: the port's hook first, as installed
    GuestHook hook = at == 0x52d9b0 ? &suit_save_hook : nullptr;  // (0x51e794 is Revived's: never the port's)
    Cpu cpu;
    std::memcpy(cpu.r, r, sizeof cpu.r);
    if (hook != nullptr) {
        g.hooks++;
        if (hook(cpu)) return cpu.r[0];
        if (std::memcmp(cpu.r, r, sizeof cpu.r) != 0) check(false, "a hook that lets the game go on leaves its registers alone");
    }
    auto it = g_code.find(at);
    if (it == g_code.end()) {
        std::printf("FAIL: a call of %x, which the stand-in has not\n", at);
        std::exit(1);
    }
    return it->second(r);
}
std::uint32_t Game::call(std::uint32_t at, std::initializer_list<std::uint32_t> args, std::uint32_t lr) {
    std::uint32_t r[24] = {};
    std::size_t i = 0;
    for (std::uint32_t a : args) r[i < 4 ? i : 12 + i] = a, i++;
    r[14] = lr + kB;
    return run(at, r);
}
static std::uint32_t cpu_call(std::uint32_t at, const std::uint32_t* args, unsigned long n) {  // the runtime's Cpu::call
    std::uint32_t r[24] = {};
    for (unsigned long i = 0; i < n; i++) r[i < 4 ? i : 12 + i] = args[i];
    r[14] = 0xfffffff0u;
    return run(at - kB, r);
}
static void build_game(std::uint32_t rows = 10) {  // 8: the game without Revived's two
    g_mem = static_cast<std::uint8_t*>(std::calloc(1, kSize));
    g_host.cpu_call = &cpu_call;
    // the owner, its rows, the save
    g.owner = g.make(0x2a40);
    g.table = g.make(rows * kSuitRow);
    w(g.owner + 0x29f4) = g.table, w(g.owner + 0x29f8) = g.table + rows * kSuitRow;
    static const char* const kBodies[10] = {"spiderman_mesh.bdae", "mc_special_suit_ultimate_mesh.bdae", "mc_special_suit_symbiote_mesh.bdae",
        "mc_special_suit_superior_mesh.bdae", "mc_special_suit_scarlet_mesh.bdae", "mc_special_suit_iron_mesh.bdae",
        "mc_special_suit_future_mesh.bdae", "mc_special_suit_endofearth_mesh.bdae",
        "mc_special_suit_bigtime_mesh.bdae", "mc_special_suit_bagman_mesh.bdae"};
    static const char* const kWebs[10] = {"_", "_milesmorales", "_symbiote", "_", "_modenscarlet", "_iron", "_future", "_endofearth", "_bigtime",
                                          "_bagman"};
    for (int i = 0; i < static_cast<int>(rows); i++) {
        const std::uint32_t r = g.table + static_cast<std::uint32_t>(i) * kSuitRow;
        for (std::uint32_t k = 0; k < kSuitRow; k += 4) w(r + k) = 0x40000000u + k;
        w(r + 0x20) = g.text("spiderman_anim.bdae"), w(r + 0x28) = g.text(kWebs[i]), w(r + 0x2c) = static_cast<std::uint32_t>(i);
        w(r + 0x30) = g.text("item"), w(r + 0x38) = g.text(kBodies[i]);
    }
    g.save = g.make(0x400);
    w(0x134fa90 + kB) = g.owner, w(0x134fa08 + kB) = g.save;
    g.wear(2);
    g_code[0x51e794] = [rows](std::uint32_t* r) {
        for (std::uint32_t i = 0; i < rows; i++) {
            if (w(w(r[0] + 0x29f4) + i * kSuitRow + 0x2c) == r[1]) return w(r[0] + 0x29f4) + i * kSuitRow;
        }
        return w(r[0] + 0x29f4);
    };
    g_code[0x52d9b0] = [](std::uint32_t* r) {
        if (r[0] != g.save + 0x2b8) check(false, "the save's part called with something else");
        g.saved = g.worn(), g.saves++;
        return 0u;
    };
    g_code[0x2ed03c] = [](std::uint32_t* r) {  // his body made anew: the row's model
        if (r[0] != g.player || g.player == 0) check(false, "the body made for no player");
        const std::uint32_t row = g.call(0x51e794, {g.owner, static_cast<std::uint32_t>(g.worn())});
        g.body = s(w(row + 0x38));
        g.bodies++;
        return 0u;
    };
    g_code[0x1fb378] = [](std::uint32_t* r) {
        if (r[0] != w(g.player + 0x164)) check(false, "the strengths of somebody else");
        g.strengths++;
        return 0u;
    };
}
static void player_in() {
    g.player = g.make(0x200);
    w(g.player + 0x164) = g.make(64), w(g.player + 0x168) = g.make(64), w(g.player + 0x178) = g.make(64);
    w(0x134f4b0 + kB) = g.player;
}
static double g_time = 100;
static void frames(int n, SuitAsk a) {
    for (int i = 0; i < n; i++) {
        g_time += 0.0139;
        a.now = g_time;
        suits_frame(a);
        suits_step();
    }
}

static void table_checks(const std::string& text) {
    SuitTable t;
    std::string why;
    check(suit_table_read(text, t, &why) && why.empty(), "assets/suits.txt is read whole" + (why.empty() ? "" : ": left out " + why));
    check(t.suits.size() == kGameSuits, std::to_string(t.suits.size()) + " suits");
    static const char* const kKeys[kGameSuits] = {"classic", "ultimate", "symbiote", "superior", "scarlet", "iron", "future", "endsoftheearth",
                                                    "bigtime", "bagman"};
    for (int i = 0; i < kGameSuits; i++) {
        const Suit* s = t.with_key(kKeys[i]);
        check(s != nullptr && s->id == i, std::string(kKeys[i]) + " is the game's suit " + std::to_string(i) + " (a key never changes)");
    }
    why.clear();
    SuitTable u;
    const bool read = suit_table_read("[a]\nname = A\nsuit = 10\n[b]\nname = B\n[c]\nname = C\nsuit = 1\n[c]\nname = Twice\nsuit = 2\n[../d]\nname = D\nsuit = 3\n"
                                      "[e]\nname = E\nbody = e.bdae\n[f]\nname = F\nsuit = 1\n[g]\nsuit = 4\n[h]\nname = H\nsuit = 9\n", u, &why);
    check(read && u.suits.size() == 2 && u.suits[0].key == "c" && u.suits[1].id == 9 && why == "[a], [b], [c], [../d], [e], [f], [g]",
          "blocks it cannot use are left out and named (" + why + ")");
    check(!suit_table_read("", u) && !suit_table_read("<html>", u), "no table at all is said, not guessed");
    // the guarded number, as the game reads it
    for (int id : {0, 3, 9, 63}) {
        std::uint32_t q[4] = {7, 0, 0, 0};
        guarded_set(q, id, 0x89abcdefu);
        check(guarded_get(q) == id && q[0] == 7, "the game's guarded number keeps " + std::to_string(id));
    }
    std::uint32_t q[4] = {};
    guarded_set(q, 5, 0x89abcdefu);
    q[3] ^= 1;
    check(guarded_get(q) == 0, "one that was tampered with reads 0, as in the game");
}

int main(int argc, char** argv) {
    const std::string text = argc > 1 ? file_of(argv[1]) : "";
    const std::string how = argc > 2 ? argv[2] : "";
    g_crashed_before = how == "crashed";
    build_game(how == "eight" ? 8 : 10);
    if (!how.empty()) {  // (each in a run of its own: suits.cpp keeps what it learned)
        suits_table(text);
        player_in();
        frames(60, {9, nullptr, true, 0});
        check(g.worn() == 2 && g.bodies == 0 && g.saves == 0 && suits_refused(), how == "eight" ? "a game without Revived's two rows: Bag-Man is refused, his suit "
              "stays, the menu says so" : "after a crash while a suit was put on: the shop's suit stays, and the menu says so");
        frames(60, {5, nullptr, true, 0});
        check(g.worn() == (how == "eight" ? 5 : 2), how == "eight" ? "... and the game's own go on as ever" : "... for the whole run");
        std::printf(g_bad == 0 ? "PASS\n" : "%d FAILED\n", g_bad);
        return g_bad == 0 ? 0 : 1;
    }
    table_checks(text);
    SuitTable t;
    suit_table_read(text, t);
    const auto rd = [](std::uint32_t a) { return guest::read_u32(a); };

    // ---- before the table is read, and with nothing chosen: the game's own, untouched
    frames(20, {-1, nullptr, true, 0});
    check(g.worn() == 2 && g.saves == 0, "no table yet: nothing happens");
    suits_table(text);
    player_in();
    frames(200, {-1, nullptr, true, 0});
    check(g.worn() == 2 && g.saves == 0 && g.bodies == 0, "nothing chosen: the suit from the game's shop, no call at all");
    check(suit_row_there(rd, g.owner, 9) && suit_row_there(rd, g.owner, 0) && !suit_row_there(rd, g.owner, 10) && !suit_row_there(rd, g.owner, -1),
          "a row is there or it is not");
    const std::uint32_t end = w(g.owner + 0x29f8);
    w(g.owner + 0x29f8) = end - 4;
    check(!suit_row_there(rd, g.owner, 0), "a table cut short is not read");
    w(g.owner + 0x29f8) = end;

    // ---- every suit, at once, kept in his save; Revived's two like the game's own; the web of each
    for (int id = 0; id < kGameSuits; id++) {
        const int before = g.bodies, saves = g.saves;
        frames(40, {id, nullptr, true, 0});
        const bool same = id == 2 && before == 0;
        check(g.worn() == id && (same || (g.saved == id && g.saves == saves + 1 && g.bodies == before + 1)),
              std::string(t.name(id)) + ": put on once, in his save");
    }
    check(g.body == "mc_special_suit_bagman_mesh.bdae" && g.strengths == g.bodies, "Bag-Man's body; his strengths renewed each time, as the shop does");
    const auto web = [&] { return worn_suit_web(rd, [](std::uint32_t a) { return s(a); }, true); };
    check(web().ok && web().id == 9 && web().rgb == 0x74d0ff, "Bag-Man's web is read from his row");
    g.wear(8);
    check(web().rgb == 0xeeffac, "Big Time's too");
    g.wear(7);

    // ---- waits
    const int bodies = g.bodies;
    frames(300, {4, "after the fight", true, 0});
    check(g.worn() == 7 && g.bodies == bodies, "in a fight: not yet");
    frames(300, {4, nullptr, false, 0});
    check(g.worn() == 7 && g.bodies == bodies, "in the air: not yet");
    frames(8, {4, nullptr, true, 0});
    check(g.worn() == 7, "a moment on his feet first");
    frames(20, {4, nullptr, true, 0});
    check(g.worn() == 4 && g.bodies == bodies + 1, "then at once");
    w(g.player + 0x168) = 0;
    frames(60, {5, nullptr, true, 0});
    check(g.worn() == 4, "a player not made yet: not yet");
    w(g.player + 0x168) = g.make(64);

    // ---- a suit put on in the shop itself, one of Revived's two too
    for (int id : {3, 9}) {
        g.wear(id);
        g.call(0x52d9b0, {g.save + 0x2b8}, 0x4406f8);
        check(suits_take_shop() && g.saved == id && !suits_take_shop(), std::string(t.name(id)) + " put on in the game's shop: told once, in his save");
        frames(60, {-1, nullptr, true, 0});
        check(g.worn() == id, "it stays on");
    }
    g.call(0x52d9b0, {g.save + 0x2b8}, 0x123456);
    check(!suits_take_shop() && g.saved == 9, "the game saving by itself is not the shop");

    // ---- a load: his save's suit, then the chosen one before he is seen
    g.player = 0, w(0x134f4b0 + kB) = 0;
    frames(10, {8, "when the game's own menu is closed", false, 0});
    g.wear(3);
    player_in();
    frames(1, {8, nullptr, false, 0});
    check(g.worn() == 8, "after a load the chosen suit is on in his very first step");
    std::printf("      %d hooked calls in all\n", g.hooks);
    std::printf(g_bad == 0 ? "PASS\n" : "%d FAILED\n", g_bad);
    return g_bad == 0 ? 0 : 1;
}
