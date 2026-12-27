// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 62, 82, 83): the characters in the game (characters.h). The list is read once at the start; a
// choice makes a worker thread read that character's files and hand them to the GL layer (gl/roster_draw.inl), which makes a
// piece a frame and draws him in his body's place. Whatever is missing or damaged: his own suit, and a line in the log.
#include "vr/characters.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#include "core/log.h"
#include "gl/gl_layer.h"
#include "vr/powers_mix.h"
#include "gl/roster_face.h"
#if __has_include("vr/combat_colours.h")
#include "vr/combat_colours.h"
#endif

namespace tvr::chars {
namespace {
Table g_table;
std::function<std::vector<std::uint8_t>(const std::string&)> g_read;
std::atomic<const Character*> g_now{nullptr}, g_drawn{nullptr};
std::atomic<const Character*> g_mixed{nullptr};  // g_now with the player's mix of powers (item 89b); nullptr: his own
std::atomic<int> g_turn{0};  // of choose(): a worker whose turn is over stops
std::mutex g_said_mutex;
std::string g_said;  // the last choice told in the log
// A change from its beginning to its end, for the log (seconds of now_seconds())
std::atomic<double> g_chosen_at{0}, g_read_at{0};
std::atomic<int> g_wanted{-1};        // the model on its way, -1 none
std::atomic<bool> g_no_files{false};  // it could not be read: said already

// How much light his surface throws back in the game's own light (its specular picture, plain): cloth, a suit, wet Venom
int shine_of(const Character& c) {
    if (c.body == "venom") return 130;
    if (c.body == "goblin") return 80;
    return c.bare && c.body != "suit" ? 26 : 60;
}

std::atomic<int> g_loading{0};  // files being read now

std::vector<int> g_choice;  // the options power_<word>, in powers::kMix's order
// Another choice of character or powers. A copy that was given out is kept: the drawing's thread may hold it still (some hundred bytes each).
void remix() {
    static std::vector<std::unique_ptr<Character>> kept;
    const Character* who = g_now.load();
    if (who == nullptr) return;
    std::vector<std::string> has = static_cast<int>(g_choice.size()) == powers::kMixN ? powers::mixed(who->powers, g_choice.data()) : who->powers;
    if (has == who->powers) {
        g_mixed = nullptr;
        return;
    }
    kept.push_back(std::make_unique<Character>(*who));
    kept.back()->powers = std::move(has);
    std::string can;
    for (const std::string& s : kept.back()->powers) can += " " + s;
    g_mixed = kept.back().get();
    LOGI("vr: 1.0.1 powers: %s with a mix of his own:%s", who->name.c_str(), can.empty() ? " none" : can.c_str());
}

void load(int turn, const Character* c) {
    const auto began = std::chrono::steady_clock::now();
    std::size_t memory = 0;
    const auto read = [turn](const std::string& name) { return g_turn.load() == turn ? g_read(name) : std::vector<std::uint8_t>(); };
    for (const bool extra : {false, true}) {
        const std::string& file = extra ? c->extra : c->model;
        if (file.empty()) continue;
        const auto files = std::make_shared<glx::CharacterFiles>();
        std::string why;
        const bool good = glx::roster::gather(file[0], std::atoi(file.c_str() + 1), !extra && c->has_mask() && (c->mask == "own" || !c->bare), shine_of(*c), read, *files, why);
        if (g_turn.load() != turn) return;  // (another was chosen meanwhile)
        if (!good) {
            LOGW("vr: 1.0.1 character %s: %s: %s", c->name.c_str(), why.c_str(), extra ? "without his own object" : "his own suit stays");
            if (!extra) {
                g_no_files = true;
                return;
            }
            continue;
        }
        memory += files->memory;
        glx::give_character(files, extra);
        if (!extra) g_read_at = now_seconds();
    }
    LOGI("vr: 1.0.1 character %s: files read in %.0f ms on a thread of their own, %.1f MB for the graphics chip", c->name.c_str(),
         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), static_cast<double>(memory) / 1048576.0);
}
}  // namespace

void start(Source source) {
    if (!g_table.rows.empty()) return;
    g_read = std::move(source.read);
    const auto there = [&](const std::string& name) { return std::find(source.names.begin(), source.names.end(), name) != source.names.end(); };
    const std::vector<std::uint8_t> text = g_read ? g_read("characters.txt") : std::vector<std::uint8_t>();
    g_table = read_table({reinterpret_cast<const char*>(text.data()), text.size()});
    for (const std::string& f : g_table.faults) LOGW("vr: 1.0.1 characters.txt: %s", f.c_str());
    std::string waiting;
    const std::size_t all = g_table.rows.size();
    std::erase_if(g_table.rows, [&](Character& c) {
        if (!c.himself() && !there(c.model + ".bin")) {
            waiting += (waiting.empty() ? "" : ", ") + c.name;
            return true;
        }
        if (!c.extra.empty() && !there(c.extra + ".bin")) {
            LOGW("vr: 1.0.1 character %s: %s.bin is not there: without his own object", c.name.c_str(), c.extra.c_str());
            c.extra.clear(), c.ride.clear();
        }
        return false;
    });
    if (g_table.find("") == nullptr) {  // (no list at all, or a damaged one: the game as it is)
        Character himself;
        himself.key = std::string(kHimself), himself.name = "Spider-Man", himself.group = "Spider-People", himself.outfit = true;
        g_table.rows.insert(g_table.rows.begin(), himself);
        LOGW("vr: 1.0.1 characters: no list (assets/vr/roster/characters.txt, %zu bytes): Spider-Man alone", text.size());
    }
    g_now = g_drawn = g_table.find("");
    LOGI("vr: 1.0.1 characters: %zu to choose from%s%s%s", g_table.rows.size(), waiting.empty() ? "" : "; not shown, their files are not there: ",
         waiting.c_str(), all == 0 ? " (the list is empty)" : "");
}

void choose(const std::string& character, const std::string& outfit) {
    if (g_table.rows.empty()) return;
    const Character* who = g_table.find(character);
    bool unknown = false;
    const Character* drawn = look(g_table, character, outfit, &unknown);
    if (who == nullptr) who = g_table.find("");
    if (drawn == nullptr) drawn = who;
    const std::string said = character + "/" + outfit;
    {
        std::lock_guard<std::mutex> lock(g_said_mutex);
        if (g_said == said && g_turn.load() != 0) return;  // (another option changed)
        g_said = said;
    }
    if (unknown) {
        LOGW("vr: 1.0.1 character \"%s\", outfit \"%s\": not in this version's list: %s in %s (the option stays as it is)", character.c_str(), outfit.c_str(),
             who->name.c_str(), drawn == who ? "his own clothes" : drawn->name.c_str());
    }
    const bool same = g_drawn.load() == drawn && g_turn.load() != 0;
    g_now = who, g_drawn = drawn, remix();
    LOGI("vr: 1.0.1 character: %s%s%s%s", who->name.c_str(), drawn != who ? " in the suit of " : "", drawn != who ? drawn->name.c_str() : "",
         drawn->himself() ? ": the game's own model" : "");
    if (same) return;
    const int turn = ++g_turn;
    g_chosen_at = now_seconds(), g_read_at = 0, g_no_files = false;
    g_wanted = drawn->himself() ? -1 : std::atoi(drawn->model.c_str() + 1);
    if (drawn->himself()) {
        glx::set_character(-1, -1);
        return;
    }
    glx::set_character(std::atoi(drawn->model.c_str() + 1), drawn->extra.empty() ? -1 : std::atoi(drawn->extra.c_str() + 1));
    ++g_loading;
    std::thread([turn, drawn] {
        load(turn, drawn);
        --g_loading;
    }).detach();
}

const Table& table() { return g_table; }
const Character* now() {
    const Character* m = g_mixed.load();
    return m != nullptr ? m : g_now.load();
}
void mix(const int* choice, int n) {
    std::vector<int> c(choice, choice + n);
    if (c == g_choice) return;
    g_choice = std::move(c), remix();
}
const Character* drawn() { return g_drawn.load(); }

namespace {
// The change he chose, followed to its end: read, on the graphics chip, drawn for the first time; or what it waits for.
void follow_change(const glx::CharacterStatus& s) {
    static double s_of = 0, s_ready = 0;  // of which choice; when it was whole
    static long s_bodies = 0;
    static bool s_done = true, s_late = false;
    const double chosen = g_chosen_at.load();
    const int want = g_wanted.load();
    if (chosen != s_of) s_of = chosen, s_ready = 0, s_done = want < 0, s_late = false;
    if (s_done || g_no_files.load()) return;
    const double now = now_seconds(), read = g_read_at.load();
    if (s_ready == 0 && s.shown == want) s_ready = now, s_bodies = s.bodies + s.bodies_sun;
    if (s_ready != 0 && s.bodies + s.bodies_sun > s_bodies) {
        LOGI("vr: 1.0.1 character: model %d on his body %.0f ms after the choice (files read after %.0f, whole on the graphics chip after %.0f, %d pieces, the longest %.1f ms)", want,
             (now - chosen) * 1000, (read - chosen) * 1000, (s_ready - chosen) * 1000, s.pieces, s.longest_ms);
        s_done = true;
    } else if (!s_late && now - chosen > 10) {
        s_late = true;
        LOGW("vr: 1.0.1 character: model %d chosen %.0f s ago and not on his body: %s (%d could not be made, %ld draws of him not known, %ld with a vertex array, %ld left to the suit shop)", want,
             now - chosen, read == 0 ? "its files are still being read" : s_ready == 0 ? "not whole on the graphics chip" : "whole, but the game has drawn no body of his since", s.failed,
             s.unknown_piece, s.vertex_array, s.shop);
    }
}
}  // namespace

void frame(double seconds, bool menu, const float* player) {
    static bool s_menu = false;
    if (menu || s_menu) glx::set_character_menu(menu, player);
    s_menu = menu;
    static double s_next = 0;
    static long s_frames = 0;
    static glx::CharacterStatus s_last;
    s_frames++;
    const glx::CharacterStatus s = glx::character_status();
    follow_change(s);
    if (seconds < s_next) return;
    s_next = seconds + 10;
    const long frames = std::exchange(s_frames, 0);
    const long bodies = s.bodies - s_last.bodies, sun = s.bodies_sun - s_last.bodies_sun;
    if (bodies + sun > 0) {
        LOGI("vr: 1.0.1 character over 10 s: model %d drawn %ld times (%ld the lighter one) and %ld in the sun's map; %ld graphics calls; a drawing of %ld triangles, %ld in the sun's map; "
             "left out %ld bits and %ld lenses of his suit; %ld from a cutscene's older rig, %ld left to the suit shop; %ld in his own eyes, %ld from outside (third person, a cutscene), %ld while the selfie's picture was made", s.shown, bodies, s.far - s_last.far, sun, s.draws - s_last.draws,
             (s.triangles - s_last.triangles) / std::max(1L, bodies), (s.triangles_sun - s_last.triangles_sun) / std::max(1L, sun), s.left_out - s_last.left_out, s.lenses_out - s_last.lenses_out,
             s.old_rig - s_last.old_rig, s.shop - s_last.shop, s.own_eyes - s_last.own_eyes, bodies - (s.own_eyes - s_last.own_eyes), s.lens - s_last.lens);
        LOGI("vr: 1.0.1 character over 10 s: cost %.2f ms of the processor a frame (%ld frames), %.0f triangles a frame; %ld changes between the near and the far model, the camera now %.1f m from his head; "
             "left the game's own: %ld draws not known as his, %ld with a vertex array",
             (s.draw_seconds - s_last.draw_seconds) * 1000 / std::max(1L, frames), frames, static_cast<double>(s.triangles - s_last.triangles + s.triangles_sun - s_last.triangles_sun) / std::max(1L, frames),
             s.switches - s_last.switches, s.eye_cm / 100, s.unknown_piece - s_last.unknown_piece, s.vertex_array - s_last.vertex_array);
        if (const long asked = s.after_asked - s_last.after_asked; asked > 0) {  // 1.0.1 (item 101)
            LOGI("vr: 1.0.1 after-images over 10 s: asked for in %ld frames, seen in %ld, %.1f a frame%s", asked, s.after_frames - s_last.after_frames, static_cast<double>(s.after_images - s_last.after_images) / static_cast<double>(asked),
                 asked > 60 && s.after_images == s_last.after_images ? " (WRONG: none was drawn)" : "");
        }
        if (const glx::own_view::Sum o = glx::take_own_view(); o.looks > 0) {
            const double all = glx::own_view::kSide * glx::own_view::kSide, n = static_cast<double>(o.looks);
            const auto mean = [&](double sum, int r) { return o.rings[r] > 0 ? sum / static_cast<double>(o.rings[r]) : -1.0; };
            char head[200];
            if (o.with_head == 0) std::snprintf(head, sizeof head, "nothing of his head or neck");
            else std::snprintf(head, sizeof head, "his head or neck in %ld of them, at the worst %.1f%% of the left eye and %.1f%% of the right, looking %.0f deg off straight down himself, the nearest %.0f cm away",
                               o.with_head, o.head_most[0] / all * 100, o.head_most[1] / all * 100, o.most_down, o.nearest_cm);
            LOGI("vr: 1.0.1 character %d in his own eyes over 10 s, looked at %ld times: %s; his body fills %.0f%% of an eye; the cloth's rings off their places on his joints (cm, mean / most): wrists left %.1f / %.1f "
                 "right %.1f / %.1f, shoulders left %.1f / %.1f right %.1f / %.1f (-1: none seen)", s.shown, o.looks, head, o.body / n / all * 100, mean(o.wrist[0], 0), o.ring_most[0], mean(o.wrist[1], 1),
                 o.ring_most[1], mean(o.shoulder[0], 2), o.ring_most[2], mean(o.shoulder[1], 3), o.ring_most[3]);
        }
    } else if (const Character* c = g_drawn.load(); c != nullptr && !c->himself() && s.shown >= 0) {
        LOGI("vr: 1.0.1 character over 10 s: model %d ready, his body not drawn", s.shown);
    }
    s_last = s;
}

bool mask_there() {
    static std::atomic<int> s_shown{-1};
    static std::atomic<bool> s_there{true};
    const int shown = glx::character_status().shown;
    if (shown == s_shown.load()) return s_there.load();
    bool there = true;
    for (const Character& c : g_table.rows) {
        if (shown >= 0 && !c.himself() && std::atoi(c.model.c_str() + 1) == shown) there = c.has_mask();
    }
    if (there != s_there.load()) LOGI("vr: 1.0.1 mask: %s", there ? "his own again" : "none with this character: nothing on his eyes and nothing to pull off (Immersive mask stays as chosen)");
    s_there = there, s_shown = shown;
    return there;
}
const Character* of_model(int id) {
    for (const Character& c : g_table.rows) {
        if (id >= 0 && !c.himself() && std::atoi(c.model.c_str() + 1) == id) return &c;
    }
    return nullptr;
}
const Character* mask_of(const Character& c) { return !c.has_mask() ? nullptr : c.mask == "own" ? &c : g_table.find(c.mask); }
std::shared_ptr<const glx::roster::Files> files_of(const Character& c, std::string& why) {
    const auto f = std::make_shared<glx::CharacterFiles>();
    if (c.himself() || !glx::roster::gather('c', std::atoi(c.model.c_str() + 1), true, shine_of(c), g_read, *f, why)) return nullptr;
    return f;
}
const Character* face_under() {
    const Character *who = g_now.load(), *looks = g_drawn.load();
    if (who == nullptr || looks == nullptr) return nullptr;
    if (who != looks && who->bare) return who;
    return looks->under.empty() ? nullptr : g_table.find(looks->under);
}

void want_face(bool on) {
    static int s_id = -1;
    static std::atomic<int> s_turn{0};
    const Character* looks = g_drawn.load();
    const Character* face = on && looks != nullptr && !looks->himself() ? face_under() : nullptr;
    const int id = face != nullptr && !face->himself() ? glx::roster::face_id(std::atoi(looks->model.c_str() + 1), std::atoi(face->model.c_str() + 1)) : -1;
    if (id == s_id) return;
    s_id = id;
    glx::set_character_face(id);
    const int turn = ++s_turn;
    if (id < 0) return;
    ++g_loading;
    std::thread([turn, looks, face] {
        const auto began = std::chrono::steady_clock::now();
        const auto files = std::make_shared<glx::CharacterFiles>();
        std::string why;
        glx::roster::FaceLook did;
        bool good = false;
        {
            const auto read = [turn](const std::string& name) { return s_turn.load() == turn ? g_read(name) : std::vector<std::uint8_t>(); };
            glx::CharacterFiles his, suit;
            good = glx::roster::gather('c', std::atoi(face->model.c_str() + 1), false, shine_of(*face), read, his, why) &&
                   glx::roster::gather('c', std::atoi(looks->model.c_str() + 1), true, shine_of(*looks), read, suit, why) && glx::roster::dress_face(his, suit, *files, why, &did);
        }
        if (s_turn.load() == turn) {
            if (good) glx::give_character_face(files);
            if (good) LOGI("vr: 1.0.1 mask: under it %s's face, made in %.0f ms: %d triangles, a collar of %d with its edge at %.1f cm, %d points tucked under hood and collar (most %.1f cm)", face->name.c_str(),
                           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), static_cast<int>(files->model.level_corners[0] / 3), did.collar, did.line, did.tucked, did.most);
            else LOGW("vr: 1.0.1 mask: under it %s's face could not be made (%s): his mask stays on his head in every view but his own", face->name.c_str(), why.c_str());
        }
        --g_loading;
    }).detach();
}

bool fight_colours(unsigned out[4]) {
    const Character* c = g_drawn.load();
    if (c == nullptr || c->himself()) return false;
    if (c->fight.empty()) {
        for (int i = 0; i < 4; i++) out[i] = c->fight_own[i];
        return true;
    }
#if __has_include("vr/combat_colours.h")
    if (const auto* n = tvr::fight_colours::named(c->fight.c_str())) {
        out[0] = n->arrow, out[1] = n->arrow_line, out[2] = n->circle, out[3] = n->circle_line;
        return true;
    }
#endif
    return false;
}

}  // namespace tvr::chars
