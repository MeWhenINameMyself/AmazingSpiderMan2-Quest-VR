// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 62, 82): the one list of the characters he can play as, assets/roster/characters.txt (how to add
// one: at the top of that file), and who is drawn and played by the options "character" and "outfit". Both store a row's key,
// so that adding, removing or sorting rows never changes anybody's choice. Characters.java reads the same file by the same
// rules. This part is pure (tests/roster_test.cpp); what runs in the game: vr/characters.cpp.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace tvr::glx::roster {
struct Files;
}
namespace tvr::chars {

// Every word a row may use. A new power, weapon or ride: its word here, by whoever builds it.
constexpr std::string_view kPowers[] = {"shock", "camouflage", "reel", "eat", "throw", "cars", "tendrils", "bombs", "talons", "dash", "heavy",
    "comic", "volley", "flight", "speed", "healing", "stretch", "shield", "thunderclap", "repulsor", "beam", "rockets", "lightning", "disc", "fire", "freeze", "ki",
    "magic"};  // (comic: the option Comic effects at "Miles only" is for him; volley: more webs at once)
constexpr std::string_view kWeapons[] = {"pistol"};
constexpr std::string_view kRides[] = {"glider"};
constexpr std::string_view kAbilities[] = {"speed", "glider"};  // (item 101, vr/ability.h: what the Spider-Sense's press is for him)
constexpr std::string_view kLines[] = {"web", "grapple"};       // (item 104, vr/grapple.h: what he swings on)
// (combat_colours.h kNamed's keys, the same words: tests/roster_test.cpp holds the two lists equal)
constexpr std::string_view kFights[] = {"spider", "venom", "gwen", "miles", "symbiote", "gold", "2099", "sixarms", "goblin", "police"};
constexpr std::string_view kBodies[] = {"suit", "gwen", "person", "venom", "goblin"};
constexpr std::string_view kHimself = "spider-man";  // (the options' "" is he too)
constexpr std::string_view kInSuit = "suit";         // the option "outfit": "" own clothes, "suit" his own suit, or a row's key
constexpr std::size_t kMostRows = 500;

struct Character {
    std::string key, name, group;
    std::string model;  // "c31" (assets/roster/c31.bin); "" his own suit, drawn by the game
    std::string extra;  // "x40": an object of its own beside the body; "" none
    std::string body = "suit", suit, weapon, ride, ability, voice, tip, credit;
    std::vector<std::string> powers;
    std::uint32_t web = 0xffffff;
    std::string fight = "spider";   // the fight's arrows and strike circles: a word of kFights; "" the four of its own below
    std::uint32_t fight_own[4] = {};  // arrow rim, arrow line, circle rim, circle line
    int fear = 0;  // item 91: how people in the street take him: 0 as ever, 1 uneasy, 2 frightful, 3 a terror
    bool outfit = false, bare = false, gloves = false, crew = true, webs = true;  // (webs: item 101: no = he shoots none of his own)
    std::string line = "web";  // item 104: "grapple": a grapple gun in his hand, whatever `webs` says of his fights
    bool grapples() const { return line == "grapple"; }
    float thigh[8] = {};  // cm from the thigh's bone to the outside of the cloth where a holster hangs: outward, then every 45 degrees by the front; 0 not given
    std::string mask, under;  // item 84: "own", "none" or the row whose mask it is (read_table fills it in from `face`); whose face is under it
    bool has_mask() const { return mask != "none"; }
    bool himself() const { return model.empty(); }
    bool can(std::string_view power) const {
        for (const std::string& p : powers) {
            if (p == power) return true;
        }
        return false;
    }
};
struct Table {
    std::vector<Character> rows;      // as in the file
    std::vector<std::string> faults;  // one plain line each, for the log and tools/test_roster.py
    const Character* find(std::string_view key) const {
        for (const Character& c : rows) {
            if (c.key == (key.empty() ? kHimself : key)) return &c;
        }
        return nullptr;
    }
};

template <std::size_t N>
constexpr bool known(const std::string_view (&list)[N], std::string_view word) {
    for (const std::string_view w : list) {
        if (w == word) return true;
    }
    return false;
}

inline std::string_view trimmed(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}
// "c31" / "x40" / "c117": a letter and two digits, from 100 on three, so that no row can name a file outside the folder
inline bool file_word(std::string_view s, char letter) {
    const auto digit = [&](std::size_t k) { return s[k] >= '0' && s[k] <= '9'; };
    return s.size() >= 3 && s.size() <= 4 && s[0] == letter && digit(1) && digit(2) && (s.size() == 3 || (s[1] != '0' && digit(3)));
}

inline bool colour_word(std::string_view v, std::uint32_t& out) {  // RRGGBB
    std::uint32_t c = 0;
    for (const char h : v) {
        const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
        if (d < 0) return false;
        c = c << 4 | static_cast<std::uint32_t>(d);
    }
    if (v.size() != 6) return false;
    out = c;
    return true;
}
// The next word of a line of several, taken off its front; "" at the end.
inline std::string_view next_word(std::string_view& rest) {
    rest = trimmed(rest);
    const std::string_view w = rest.substr(0, rest.find(' '));
    rest.remove_prefix(w.size());
    return w;
}

// The file's text to rows. A row that cannot be used is left out and said in `faults`; a word not known is said and skipped.
inline Table read_table(std::string_view text) {
    Table t;
    Character now;
    bool open = false, model = false;
    const auto fault = [&](std::string_view what, std::string_view of) {
        if (t.faults.size() < 40) t.faults.push_back("[" + now.key + "] " + std::string(what) + (of.empty() ? "" : ": ") + std::string(of));
    };
    const auto close = [&] {
        if (!open) return;
        open = false;
        bool good = !now.key.empty();
        for (const char c : now.key) good = good && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-');
        if (!good) return fault("not a key (a to z, 0 to 9, -)", "");
        if (now.key == kInSuit) return fault("this key is a word of the Outfit option", "");
        if (now.name.empty() || now.group.empty() || !model) return fault("name, group or model missing", "");
        if (now.himself() != (now.key == kHimself)) return fault("model = his is Spider-Man's alone", "");
        for (const Character& c : t.rows) {
            if (c.key == now.key || c.name == now.name) return fault("twice in the list", c.name);
        }
        if (t.rows.size() >= kMostRows) return fault("too many rows", "");
        t.rows.push_back(now);
    };
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view line = trimmed(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.empty() || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            close();
            now = Character{};
            now.key = std::string(trimmed(line.substr(1, line.size() - 2)));
            open = true, model = false;
            continue;
        }
        const std::size_t eq = line.find('=');
        if (!open || eq == std::string_view::npos) {
            fault("not a \"word = value\" line", line);
            continue;
        }
        const std::string_view word = trimmed(line.substr(0, eq)), v = trimmed(line.substr(eq + 1));
        const auto yes = [&](bool& to) {
            if (v == "yes" || v == "no") to = v == "yes";
            else fault("yes or no", line);
        };
        if (word == "name") now.name = std::string(v);
        else if (word == "group") now.group = std::string(v);
        else if (word == "model") {
            model = v == "his" || file_word(v, 'c');
            now.model = file_word(v, 'c') ? std::string(v) : std::string();
            if (!model) fault("not a model", v);
        } else if (word == "extra") {
            if (file_word(v, 'x')) now.extra = std::string(v);
            else fault("not an object", v);
        } else if (word == "body") {
            if (known(kBodies, v)) now.body = std::string(v);
            else fault("no such body", v);
        } else if (word == "weapon") {
            if (known(kWeapons, v)) now.weapon = std::string(v);
            else fault("no such weapon", v);
        } else if (word == "thigh") {
            std::string_view rest = v;
            float to[8];
            bool good = true;
            for (float& one : to) {
                const std::string_view w = next_word(rest);
                int whole = 0, tenth = 0, k = 0;
                for (const char h : w) {
                    if (h == '.' && k++ == 0) continue;
                    if (h < '0' || h > '9' || k > 2) good = false;
                    else if (k == 0) whole = whole * 10 + (h - '0');
                    else tenth = h - '0', k++;
                }
                one = static_cast<float>(whole) + 0.1f * static_cast<float>(tenth);
                good = good && w.size() <= 4 && one >= 5 && one <= 25;
            }
            if (good && trimmed(rest).empty()) std::copy(to, to + 8, now.thigh);
            else fault("not eight widths of a thigh (cm, 5 to 25)", v);
        } else if (word == "ride") {
            if (known(kRides, v)) now.ride = std::string(v);
            else fault("no such ride", v);
        } else if (word == "ability") {
            if (known(kAbilities, v)) now.ability = std::string(v);
            else fault("no such ability", v);
        } else if (word == "line") {
            if (known(kLines, v)) now.line = std::string(v);
            else fault("no such line", v);
        } else if (word == "powers") {
            std::string_view rest = v;
            for (std::string_view p = next_word(rest); !p.empty(); p = next_word(rest)) {
                if (known(kPowers, p)) now.powers.emplace_back(p);
                else fault("no such power", p);
            }
        } else if (word == "fear") {
            if (v.size() == 1 && v[0] >= '0' && v[0] <= '3') now.fear = v[0] - '0';
            else fault("fear is 0, 1, 2 or 3", v);
        } else if (word == "web") {
            if (!colour_word(v, now.web)) fault("not a colour (RRGGBB)", v);
        } else if (word == "fight") {
            std::uint32_t c[4];
            std::string_view rest = v;
            bool four = true;
            for (std::uint32_t& one : c) four = colour_word(next_word(rest), one) && four;
            if (known(kFights, v)) {
                now.fight = std::string(v);
            } else if (four && trimmed(rest).empty()) {
                now.fight.clear();
                for (int i = 0; i < 4; i++) now.fight_own[i] = c[i];
            } else {
                fault("not a set of fight colours, nor four of RRGGBB", v);
            }
        } else if (word == "face") {
            if (v == "bare" || v == "masked") now.bare = v == "bare";
            else fault("bare or masked", v);
        } else if (word == "mask") now.mask = std::string(v);
        else if (word == "under") now.under = std::string(v);
        else if (word == "outfit") yes(now.outfit);
        else if (word == "gloves") yes(now.gloves);
        else if (word == "crew") yes(now.crew);
        else if (word == "webs") yes(now.webs);
        else if (word == "suit") now.suit = std::string(v);
        else if (word == "voice") now.voice = std::string(v);
        else if (word == "tip") now.tip = std::string(v);
        else if (word == "credit") now.credit = std::string(v);
        else fault("no such word", word);
    }
    close();
    for (const Character& c : t.rows) {
        if (!c.suit.empty() && (t.find(c.suit) == nullptr || !t.find(c.suit)->outfit)) t.faults.push_back("[" + c.key + "] no such suit: " + c.suit);
    }
    for (Character& c : t.rows) {
        if (c.mask.empty()) c.mask = c.bare ? "none" : "own";
    }
    for (Character& c : t.rows) {  // item 84: the mask and the face under it
        const auto said = [&](const std::string& what) { t.faults.push_back("[" + c.key + "] " + what); };
        if (c.mask != "own" && c.mask != "none") {
            const Character* of = t.find(c.mask);
            // (lent by a row whose own model it is cut from; his own suits' are the game's: read from its draws, not from a file)
            if (of == nullptr || of == &c || of->mask != "own" || of->himself()) said("no such mask: " + c.mask), c.mask = c.bare ? "none" : "own";
        }
        if (c.under.empty()) continue;
        const Character* face = t.find(c.under);
        if (face == nullptr || !face->bare || face->himself()) said("no face to go under it: " + c.under), c.under.clear();
    }
    return t;
}

// Whose row is drawn and played by the two options. Never nothing as long as the table has Spider-Man: a key that is not (or no
// longer) in the list is he, and `unknown` says so for the log.
inline const Character* look(const Table& t, std::string_view character, std::string_view outfit, bool* unknown = nullptr) {
    const Character *self = t.find(""), *own = t.find(character);
    if (unknown != nullptr) *unknown = own == nullptr;
    if (own == nullptr) own = self;
    if (outfit.empty() || own == nullptr) return own;
    if (outfit == kInSuit) {
        const Character* suit = own->suit.empty() ? nullptr : t.find(own->suit);
        return suit != nullptr && suit->outfit ? suit : own;
    }
    const Character* suit = t.find(outfit);
    if (suit != nullptr && suit->outfit) return suit;
    if (unknown != nullptr) *unknown = true;
    return own;
}

// ---- in the game (vr/characters.cpp; tests/characters_test.cpp)
struct Source {
    std::function<std::vector<std::uint8_t>(const std::string& name)> read;  // a file of assets/roster (empty: not there); a worker calls it
    std::vector<std::string> names;                                          // every file there is
};
// Once, before the first choose(): the list read, the rows whose files are not there left out (said in the log).
void start(Source source);
// The options "character" and "outfit": at the start and whenever they change. His own suit stays until the model is whole.
void choose(const std::string& character, const std::string& outfit);
// The list as shown; its rows never move or change after start().
const Table& table();
// Who he plays: powers, weapon, ride, voice, tip. Never null after start(). Any thread.
const Character* now();
void mix(const int* choice, int n);  // 1.0.1 (item 89b): the options power_<word> (powers_mix.h kMix): -1 his own, 0 Off, 1 On
// Whose model is drawn: now(), or the one whose suit he wears (what his hands and head are like). Any thread.
const Character* drawn();
// Every frame on the game's drawing thread, before glx::begin_frame. `menu`: one of the game's own menus is up (no cutscene, no
// loading): its suit shop shows the game's suits, he himself stays the character. `player`: where he is (nullptr: not known).
void frame(double seconds, bool menu, const float* player);
// Item 83: the fight's arrows and strike circles in the colours of whom he looks like: arrow rim, arrow line, circle rim, circle
// line. False: Spider-Man himself (his suit decides, vr/combat_colours.h).
bool fight_colours(unsigned out[4]);
// Item 84: false while a character without a mask stands in his body's place (the row's word "mask"): nothing on his eyes, nothing
// to pull off, and never the mask of the suit he wore before. Goes by the model on the graphics chip, not by the option: until it is
// there, or if its file is damaged, his own suit is drawn and its mask stays.
bool mask_there();
// The row whose model has that number (cNN), for the log; null: none.
const Character* of_model(int id);
// Item 84: whose model his mask is cut from: he himself, or the row his word "mask" names; null: he has none.
const Character* mask_of(const Character& c);
// That row's model with its pictures, read at once (a worker calls it). Null: `why` says it.
std::shared_ptr<const glx::roster::Files> files_of(const Character& c, std::string& why);
// Item 84: whose face is under the mask he has on: his own if he is a bare-faced one in somebody's suit (Gwen Stacy in Venom's), or the
// row's word "under". Null: nobody's is given.
const Character* face_under();
// Every frame, `on`: Immersive mask is on and he has a mask that comes off: that face is read (once) and kept ready; off: let go.
void want_face(bool on);

}  // namespace tvr::chars
