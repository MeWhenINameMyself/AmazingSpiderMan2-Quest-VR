// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 69) Every suit in the game's files, worn from the VR menu (option suit), the game's own way.
//
// The game (file addresses): a table of suits, rows of 0x3c bytes from [owner+0x29f4] to [owner+0x29f8] (owner = [0x134fa90];
// MCSuitInfo.bin, read at 0x53f084); the worn one's id a guarded int at owner+0x2a00; 0x51e794(owner, id) gives an id's row and
// every user of a suit (his body, effects, strengths, Revived's web colour) asks it. The shop puts a suit on (0x4405c0, 0x4408e8)
// by: the id, the save's part 0x52d9b0([0x134fa08]+0x2b8), then for a player in the world 0x2ed03c(player) (his body made anew:
// the clip, its time and speed kept) and 0x1fb378([player+0x164]) (his strengths). The same here.
// The game's table has eight (0 to 7). Revived 1.12 (item 106) adds the two whose bodies lay unused in meshes.pak, Big Time (8)
// and Bag-Man (9): their rows, shop items, pictures and their place in the save (its hooks at 0x3986d4, 0x4d8698, 0x51e794, 0x44e794,
// 0x520eb8, 0x52d7c4). Until then the port had rows and a painted Bag-Man of its own: gone, Revived's are used as they are.
// The suits themselves: assets/suits.txt (1.0.1, item 82: one table, stable words as keys; the menus read the same file).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace tvr {

struct Cpu;

inline constexpr int kGameSuits = 10;  // the game's eight and Revived 1.12's two

struct Suit {
    std::string key, name;
    int id = 0;  // its row's, as his save has it
};

// assets/suits.txt. A block it cannot use is left out and named in `why`; false: nothing usable at all.
struct SuitTable {
    std::vector<Suit> suits;
    const Suit* with_id(int id) const {
        for (const Suit& s : suits) {
            if (s.id == id) return &s;
        }
        return nullptr;
    }
    const Suit* with_key(const std::string& key) const {
        for (const Suit& s : suits) {
            if (s.key == key) return &s;
        }
        return nullptr;
    }
    const char* name(int id) const {
        const Suit* s = with_id(id);
        return s != nullptr ? s->name.c_str() : "?";
    }
};
inline std::string table_trim(const std::string& w) {
    const std::size_t a = w.find_first_not_of(" \t\r"), b = w.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string{} : w.substr(a, b - a + 1);
}
inline bool plain_word(const std::string& s, std::size_t most) {  // letters, digits, '_', '.', '-'
    if (s.empty() || s.size() > most) return false;
    for (const char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return false;
    }
    return true;
}
inline bool suit_table_read(const std::string& text, SuitTable& out, std::string* why = nullptr) {
    out = SuitTable{};
    Suit s;
    std::string row;
    bool open = false;
    const auto put = [&] {  // the block read, into the table
        if (!open) return;
        open = false;
        s.id = row.size() == 1 && row[0] >= '0' && row[0] < '0' + kGameSuits ? row[0] - '0' : -1;
        const bool ok = plain_word(s.key, 24) && !s.name.empty() && s.id >= 0 && out.with_key(s.key) == nullptr && out.with_id(s.id) == nullptr;
        if (!ok) {
            if (why != nullptr) *why += (why->empty() ? "[" : ", [") + s.key.substr(0, 40) + "]";
            return;
        }
        out.suits.push_back(s);
    };
    std::size_t from = 0;
    while (from < text.size()) {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        const std::string line = table_trim(text.substr(from, to - from));
        from = to + 1;
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            put();
            s = Suit{}, row.clear(), open = true;
            s.key = table_trim(line.substr(1, line.find(']') == std::string::npos ? std::string::npos : line.find(']') - 1));
            continue;
        }
        const std::size_t eq = line.find('=');
        if (!open || eq == std::string::npos) continue;
        const std::string word = table_trim(line.substr(0, eq)), value = table_trim(line.substr(eq + 1));
        if (word == "name") s.name = value;
        if (word == "suit") row = value.empty() ? "?" : value;
    }
    put();
    return !out.suits.empty();
}

// ---- The guarded int (0x1b888c reads and re-keys it, 0x1b8938 writes it): value = [+4]^[+8], and [+0xc] = value ^ the key's
// bytes turned round (another value there reads as 0).
inline std::uint32_t turned(std::uint32_t k) { return k >> 24 | (k >> 8 & 0xff00u) | (k << 8 & 0xff0000u) | k << 24; }
inline int guarded_get(const std::uint32_t w[4]) {
    const std::uint32_t v = w[1] ^ w[2];
    return (v ^ turned(w[2])) == w[3] ? static_cast<int>(v) : 0;
}
inline void guarded_set(std::uint32_t w[4], int value, std::uint32_t key) {
    w[1] = static_cast<std::uint32_t>(value) ^ key;
    w[2] = key;
    w[3] = static_cast<std::uint32_t>(value) ^ turned(key);
}

// ---- A row's id in the game's table (0x3c apart, the id at +0x2c): is there one? `rd(address)`: a guest word, 0 when not mapped.
inline constexpr std::uint32_t kSuitRow = 0x3c;
template <class ReadU32>
inline bool suit_row_there(ReadU32 rd, std::uint32_t owner, int id) {
    const std::uint32_t from = rd(owner + 0x29f4), to = rd(owner + 0x29f8);
    if (from < 0x10000u || to <= from || (to - from) % kSuitRow != 0 || (to - from) / kSuitRow > 64) return false;
    for (std::uint32_t r = from; r != to; r += kSuitRow) {
        if (rd(r + 0x2c) == static_cast<std::uint32_t>(id)) return true;
    }
    return false;
}

// ---- When: what the frame says (tasm2vr.cpp), asked in the game's own gameplay update (the hook at 0x331168: past the game's
// gates for a pause, a load and its boxes, before the objects' update, so the new body is posed in the step that draws it).
struct SuitAsk {
    int want = -1;               // option suit: -1 as the shop has it, else an id of the table
    const char* wait = nullptr;  // why not now, in the player's words (null: now)
    bool feet = false;           // he stands or runs, in 3D play
    double now = 0;              // the frame's time (s)
};
class SuitPicker {
public:
    // The suit to put on now, or -1. `worn` the id worn; `player` the game's player (0 none); `now` seconds.
    int step(const SuitAsk& a, int worn, std::uint32_t player, double now) {
        if (a.want != want_) want_ = a.want, given_up = false;
        if (worn >= 0 && worn < kGameSuits) shop = worn;  // (what his save holds)
        if (player != player_) player_ = player, fresh_ = player != 0, since_ = -1;
        const int to = target(worn);
        if (player == 0 || to == worn || given_up) return since_ = -1, fresh_ = false, -1;
        // his first update after a load: at once, before he is seen in the suit the save has
        if (fresh_) {
            fresh_ = false;
            if (a.wait == nullptr) return to;
        }
        if (a.wait != nullptr || !a.feet) return since_ = -1, -1;
        if (since_ < 0 || now < since_) since_ = now;
        return now - since_ >= kSettle ? to : -1;
    }
    // It was tried: `worn` the id after it. Not taken: never tried again until another is chosen.
    void done(int to, int worn) { since_ = -1, given_up = worn != to; }
    int target(int worn) const { return want_ >= 0 ? want_ : worn >= kGameSuits ? shop : worn; }
    static constexpr double kSettle = 0.2;
    int shop = 0;            // the game's own suit (its save's)
    bool given_up = false;

private:
    int want_ = -1;
    std::uint32_t player_ = 0;
    bool fresh_ = false;
    double since_ = -1;
};

// A call of the save's part from one of the shop's two put-on functions (r14, the file's address): the player chose there.
inline bool from_the_shop(std::uint32_t return_to) { return return_to == 0x4406f8u || return_to == 0x4409f8u; }

// ---- The guest side (suits.cpp). The game's thread, but the hooks (any of the game's).
void suits_table(const std::string& text);  // assets/suits.txt, once, before the first ask
const SuitTable& suits_known();
void suits_frame(const SuitAsk& ask);  // each frame, before the game's step
void suits_step();                     // in the hook at 0x331168
int suits_worn();                      // the id worn (-1: the suits not set up yet)
bool suits_take_shop();                // once: a suit was put on in the shop while one was chosen here (the shop's stays)
bool suits_refused();                  // the chosen one could not be put on
bool suit_save_hook(Cpu& cpu);         // 0x52d9b0

}  // namespace tvr
