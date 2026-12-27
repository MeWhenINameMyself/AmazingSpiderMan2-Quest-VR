// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 23d): vr/crime_waypoint.h over a made-up guest memory: the waypoint's whole life with a game that
// points its arrow itself every step (0x45e804), the arrow turned for its own update alone, thousands of made-up evenings beside
// the same evening without the port, and the mark on the wrist's rim (tools/test_crime_waypoint.py).
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <string>

#include "vr/crime_waypoint.h"
#include "vr/phone_map.h"

using namespace tvr;

namespace {
int g_failed = 0, g_checks = 0;
void check(bool ok, const char* what) {
    g_checks++;
    if (ok) return;
    g_failed++;
    if (g_failed < 20) std::printf("FAIL %s\n", what);
}

constexpr std::uint32_t kB = 0x40000000u, kArrow = 0x51000000u, kMgr = 0x52000000u, kScreens = 0x53000000u;
constexpr int kNone = minimap::kNoId, kStory = 250268;

// The game: its target's fields, what its own code does with them in a step, its crimes.
struct Game {
    std::map<std::uint32_t, std::uint32_t> mem;
    Crimes crimes;
    int story = kStory;            // the nearest mission's start (kNone: no mission waits)
    int script = kNone, script_kind = 0;  // a mission's target, set by its script after the arrow's update in the step it comes
    int drawn = kNone;             // where the arrow led in the last step
    ArrowTurn turn;
    int crime_to = kNone;          // what the frame before the step asked for (engine_camera_arrow_to)
    bool shows = true;             // third person: the arrow's update draws it (first person hides it: the hook turns nothing)
    long writes = 0;

    Game() {
        for (int i = 0; i < 7; i++) mem[kSetterAt + kB + 4 * i] = kSetterWords[i];
        mem[minimap::kArrowGlobal + kB] = kArrow;
        mem[kQuestsGlobal + kB] = kMgr;
        mem[kMapGlobal + kB] = kScreens;
        mem[kScreens + kMapRefuses] = 0;
        mem[kMgr + kQuestsMode] = 1;
        mem[kArrow + 0x2f0] = 0x01000001;  // (+0x2f0 shown, +0x2f2 no target set, +0x2f3 a byte beside it)
        put(false, kNone, 0);
        crimes.read = true;
    }
    void put(bool set, int id, int kind) {  // its own 0x333044 / 0x333064
        std::uint32_t& f = mem[kArrow + 0x2f0];
        f = (f & 0xff00ffffu) | (set ? 0x00010000u : 0u);
        mem[kArrow + minimap::kArrowId] = static_cast<std::uint32_t>(id);
        mem[kArrow + kArrowKind] = static_cast<std::uint32_t>(kind);
    }
    bool read(std::uint32_t a, void* out, std::size_t n) {
        for (std::size_t i = 0; i < n; i++) {
            const auto it = mem.find((a + i) & ~3u);
            if (it == mem.end()) return false;
            static_cast<std::uint8_t*>(out)[i] = static_cast<std::uint8_t>(it->second >> (8 * ((a + i) & 3u)));
        }
        return true;
    }
    void write(std::uint32_t a, const void* from, std::size_t n) {
        writes++;
        for (std::size_t i = 0; i < n; i++) {
            std::uint32_t& w = mem.at((a + i) & ~3u);
            const unsigned s = 8 * ((a + i) & 3u);
            w = (w & ~(0xffu << s)) | static_cast<std::uint32_t>(static_cast<const std::uint8_t*>(from)[i]) << s;
        }
    }
    GameTarget target() {
        return read_target([this](std::uint32_t a, std::uint32_t& v) { return read(a, &v, 4); }, kB);
    }
    // One step: its quests' manager points the arrow (free roam), the arrow's update looks its target up (the port's hook just
    // before it), then what comes after it in the step; then the port's after_step.
    void step() {
        if (!crimes.any_begun && story != kNone) put(true, story, 0);
        if (shows) {
            turn.turn([this](std::uint32_t a, void* v, std::size_t n) { return read(a, v, n); },
                      [this](std::uint32_t a, const void* v, std::size_t n) { write(a, v, n); }, kB, kArrow, crime_to);
        }
        const GameTarget t = target();
        const bool there = t.set && gone.count(t.id) == 0;
        drawn = there ? t.id : kNone;
        if (t.set && !there) mem[kArrow + 0x2f0] &= 0xff00ffffu;  // (0x3342a0: not in the map: forgotten)
        if (script != kNone) put(true, script, script_kind), script = kNone;
        turn.back([this](std::uint32_t a, void* v, std::size_t n) { return read(a, v, n); },
                  [this](std::uint32_t a, const void* v, std::size_t n) { write(a, v, n); });
    }
    std::set<int> gone;  // ids whose entity the game took away
};

// The port beside it, as tasm2vr.cpp crime_waypoint_frame does it (a look every 4th frame there).
struct Port {
    CrimeBook book;
    CrimeWaypoint way;
    float me[3] = {0, 0, 0};
    double t = 0;
    CrimeWaypoint::Out last;
    std::string said;
    void crime(Game& g, int id, float x_metres, bool begun = false) {
        g.crimes.c[g.crimes.n++] = Crime{id, {x_metres * 100, 0, 0}, begun};
        book.tell(id);
    }
    void look(Game& g, bool fight = false) {
        t += 0.05;
        last = way.step(t, g.crimes, g.target(), [this](int id) { return book.told_of(id); }, me, fight);
        if (last.why != nullptr) said = last.why;
        g.crime_to = fight ? kNone : way.on();
        g.step();
    }
};

void ended(Game& g, int id) {
    int k = 0;
    for (int i = 0; i < g.crimes.n; i++) if (g.crimes.c[i].place_id != id) g.crimes.c[k++] = g.crimes.c[i];
    g.crimes.n = k;
}

void turned() {
    Game g;
    g.step();
    check(g.drawn == kStory && g.writes == 0, "no crime chosen: the arrow leads to the story's next mission, nothing written");
    g.crime_to = 7;
    g.step();
    check(g.drawn == 7, "a crime chosen: the arrow leads to it");
    const GameTarget t = g.target();
    check(t.set && t.id == kStory && t.kind == 0 && g.writes == 6, "... and after the step the game's target is its own again");
    check((g.mem[kArrow + 0x2f0] & 0xff00ffffu) == 0x01000001u, "the bytes beside the flag as they were");
    g.story = kNone;
    g.put(false, kNone, 0);
    g.step();
    check(g.drawn == 7 && !g.target().set && g.target().id == kNone, "no mission waits: the same, back to no target");
    g.script = 7, g.script_kind = 0;
    g.step();
    check(g.target().id == 7 && g.target().kind == 0 && g.target().set, "a mission's target set in the same step, at the very same place: it stands");
    Game other;
    other.mem[kSetterAt + kB + 8]++;
    other.crime_to = 7;
    other.step();
    check(other.drawn == kStory && other.writes == 0, "another library: nothing written");
    Game first;
    first.shows = false, first.crime_to = 7;
    first.step();
    check(first.writes == 0, "first person (the arrow is hidden): nothing written");
    Game lost;
    lost.crime_to = 7, lost.gone.insert(7);
    lost.step();
    check(lost.target().set && lost.target().id == kStory, "the crime's entity gone: the game forgets that target, its own is back");
}

void life() {
    {
        Game g;
        Port p;
        p.crime(g, 7, 200);
        for (int i = 0; i < 40; i++) p.look(g);
        check(g.writes == 0 && g.drawn == kStory && !p.way.any(), "an alert alone sets nothing");
        p.way.chosen(7);
        p.look(g);
        check(p.way.on() == 7 && g.drawn == 7, "his tap, a story mission waiting: the mark and the arrow lead to the crime");
        for (int i = 0; i < 400; i++) p.look(g);
        check(p.way.on() == 7 && g.drawn == 7 && g.target().id == kStory, "... 20 s on too, the game's own target its own");
        p.me[0] = 165 * 100;
        p.look(g);
        check(!p.way.any() && p.said == "he is at it" && g.drawn == kStory, "at it: gone, the arrow the game's again");
    }
    {
        Game g;
        Port p;
        p.crime(g, 7, 200), p.crime(g, 8, 300);
        p.way.chosen(7);
        p.look(g);
        p.way.chosen(8);
        p.look(g);
        check(p.way.on() == 8 && g.drawn == 8, "another chosen: it leads there");
        g.crimes.c[1].begun = true;
        p.look(g);
        check(!p.way.any() && p.said == "he began it", "begun: gone");
        g.crimes.c[1].begun = false;
        p.way.chosen(7);
        p.look(g);
        p.way.chosen(8);
        ended(g, 7);
        p.look(g);
        p.look(g);
        check(p.way.on() == 8, "the first over as another is chosen: the other one still comes");
        ended(g, 8);
        p.look(g);
        check(!p.way.any() && p.said == "the game ended it", "over: gone");
        p.way.chosen(8);
        p.look(g);
        check(!p.way.any() && !p.last.stands, "a crime that is over: not set");
    }
    {
        Game g;
        Port p;
        p.crime(g, 7, 200);
        p.way.chosen(7);
        p.look(g);
        g.crimes.any_begun = true;
        g.script = 555, g.script_kind = 2;
        p.look(g);
        check(!p.way.any() && g.target().set && g.target().id == 555 && g.target().kind == 2, "a mission begins: its target stands, the waypoint is gone");
        p.look(g);
        check(g.drawn == 555, "... and the arrow leads to the mission's place");
        p.way.chosen(7);
        p.look(g);
        check(!p.way.any() && p.said == "a mission is on", "in a mission none is set");
        g.crimes.any_begun = false;
        g.mem[kScreens + kMapRefuses] = 1;
        p.way.chosen(7);
        p.look(g);
        check(!p.way.any(), "nor while the game's own map takes none");
        g.mem[kScreens + kMapRefuses] = 0, g.mem[kMgr + kQuestsMode] = 0;
        p.way.chosen(7);
        p.look(g);
        check(!p.way.any(), "nor outside free roam");
    }
    {
        Game g;
        Port p;
        p.crime(g, 7, 200);
        p.way.chosen(7);
        for (int i = 0; i < 40; i++) p.look(g, true);
        check(p.way.on() == kNone && g.writes == 0, "chosen in a fight: nothing till it ends");
        p.look(g);
        check(p.way.on() == 7 && g.drawn == 7, "... then set");
        p.look(g, true);
        check(p.way.on() == 7 && g.drawn == kStory, "a fight far from it: the arrow is the game's, the waypoint waits");
        p.look(g);
        check(g.drawn == 7, "... and is back after it");
        p.me[0] = 90 * 100;
        p.look(g, true);
        check(!p.way.any() && p.said == "a fight began there", "a fight there: gone");
        p.me[0] = 0;
        p.way.chosen(7);
        p.look(g);
        p.book.take(7);
        p.look(g);
        check(!p.way.any(), "its alert gone (the option off, five newer): gone too");
    }
    {
        Game g;
        Port p;
        p.crime(g, 7, 200);
        p.way.chosen(7);
        p.look(g);
        g.crimes.read = false;
        for (int i = 0; i < 40; i++) p.look(g);
        check(p.way.on() == 7, "2 s unread: it stands");
        g.crimes.read = true;
        p.look(g);
        g.crimes.read = false;
        for (int i = 0; i < 40; i++) p.look(g);
        check(p.way.on() == 7, "read once between: 2 s more");
        for (int i = 0; i < 40; i++) p.look(g);
        check(!p.way.any(), "4 s unread: gone");
        p.way.chosen(7);
        for (int i = 0; i < 80; i++) p.look(g);
        check(!p.way.any(), "chosen and never read: gone after 3 s");
    }
}

// Made-up evenings: whatever comes, in any order, the same evening without the port beside it.
void evenings() {
    std::mt19937 rng(23);
    const auto pick = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    long on = 0, led = 0, off = 0;
    for (int e = 0; e < 4000; e++) {
        Game g, plain;
        Port p;
        int next = 100, asked = kNone;
        std::set<int> chose;
        for (int s = 0; s < 400; s++) {
            switch (pick(16)) {
                case 0: if (g.crimes.n < 4) p.crime(g, next++, 50.0f + static_cast<float>(pick(900))); break;
                case 1: if (g.crimes.n > 0) ended(g, g.crimes.c[pick(g.crimes.n)].place_id); break;
                case 2: if (g.crimes.n > 0) p.way.chosen(asked = g.crimes.c[pick(g.crimes.n)].place_id), chose.insert(asked); break;
                case 3: p.me[0] = static_cast<float>(pick(1000)) * 100; break;
                case 4: if (g.crimes.any_begun) g.script = pick(3) == 0 && asked != kNone ? asked : 50000 + pick(5), g.script_kind = pick(3); break;
                case 5: g.story = pick(4) == 0 ? kNone : kStory + pick(3); break;
                case 6: if (pick(4) == 0 && g.crimes.n > 0) g.gone.insert(g.crimes.c[pick(g.crimes.n)].place_id); break;
                case 7: g.crimes.any_begun = pick(3) == 0; break;
                case 8: g.crimes.read = pick(10) != 0; break;
                case 9: g.shows = pick(3) != 0; break;
                default: break;
            }
            const bool fight = pick(5) == 0;
            const int was = p.way.on();
            plain.crimes = g.crimes, plain.story = g.story, plain.script = g.script, plain.script_kind = g.script_kind, plain.gone = g.gone;
            p.look(g, fight);
            plain.step();
            // (its own target with its entity gone is forgotten as it is looked up: with the port's crime in its place, a step later)
            check(g.mem == plain.mem || g.gone.count(g.target().id) != 0, "between the steps the game's memory is not its own");
            const int now_on = p.way.on();
            if (now_on != kNone) {
                check(chose.count(now_on) != 0, "it leads to a crime he did not choose");
                if (g.crimes.read) {
                    const Crime* c = g.crimes.find(now_on);
                    check(c != nullptr && !c->begun && !g.crimes.any_begun && CrimeBook::metres(*c, p.me) > CrimeBook::kReach, "it stands at a crime that is over or reached");
                }
                if (was != now_on) check(!fight, "it came in a fight");
            }
            if (g.drawn != plain.drawn) {
                led++;
                check((g.drawn == now_on || g.gone.count(now_on) != 0) && !fight && g.shows, "the arrow led somewhere he did not ask for");
            } else if (g.shows && !fight && now_on != kNone) {
                check(g.drawn == now_on || g.gone.count(now_on) != 0, "the arrow did not lead to his crime");
            }
            on += was == kNone && now_on != kNone, off += was != kNone && now_on == kNone;
        }
    }
    check(on > 4000 && led > 20000 && off > 4000, "the evenings had waypoints in them");
    std::printf("  4000 made-up evenings: %ld waypoints, %ld ended, the arrow turned in %ld steps, its fields the game's after every one\n", on, off, led);
}

// The wrist's mark: over the world, against the game's directions.
void mark() {
    float out[2];
    check(way_on_disc(0, 0, 10, 0, 0, -1, out) && out[0] > 0.999f && std::fabs(out[1]) < 1e-3f, "looking north, a crime east: right");
    check(way_on_disc(0, 0, 0, -10, 0, -1, out) && out[1] > 0.999f, "ahead: up");
    check(way_on_disc(0, 0, 0, 10, 0, -1, out) && out[1] < -0.999f, "behind: down");
    check(!way_on_disc(5, 5, 5, 5, 0, -1, out), "on it: none");
    check(!way_on_disc(0, 0, 5, 5, 0, 0, out), "no way he looks known: none");
    // by the city map's frame, against the world's own right hand (x to the right of y seen from above, or its mirror: the map's)
    std::mt19937 rng(5);
    std::uniform_real_distribution<float> u(-1, 1);
    const float hand = (kMapWorld[2] - kMapWorld[0]) * (kMapWorld[3] - kMapWorld[1]) < 0 ? 1.0f : -1.0f;
    float worst = 0;
    for (int i = 0; i < 2000; i++) {
        const float yaw = u(rng) * 3.14159f, fx = std::cos(yaw), fy = std::sin(yaw);
        const float me[2] = {u(rng) * 40000, u(rng) * 40000};
        const float ahead = u(rng) * 30000, right = u(rng) * 30000;
        const float at[2] = {me[0] + fx * ahead + fy * hand * right, me[1] + fy * ahead - fx * hand * right};
        float mx, my, x, y, ux, uy;
        if (!map_px(kMapWorld, me[0], me[1], mx, my) || !map_px(kMapWorld, at[0], at[1], x, y) ||
            !map_way(kMapWorld, fx, fy, ux, uy) || !way_on_disc(mx, my, x, y, ux, uy, out)) continue;
        const float l = std::sqrt(ahead * ahead + right * right);
        if (l < 2000) continue;
        worst = std::fmax(worst, std::fabs(std::atan2(out[0], out[1]) - std::atan2(right, ahead)) > 3.2f ? 0.0f
                          : std::fabs(std::atan2(out[0], out[1]) - std::atan2(right, ahead)));
    }
    std::printf("  the mark's angle against the world's, 2000 places: %.2f degrees off at most (hand %+.0f)\n", worst * 57.2958f, hand);
    check(worst < 0.05f, "the mark points where the crime is");
}
}  // namespace

int main() {
    turned();
    life();
    evenings();
    mark();
    {   // what the log is told of each end and each refusal, and the time the game's lists may stay unread
        const float far_off[3] = {0, 0, 0}, at_it[3] = {50000, 0, 0};
        Crimes list, none;
        list.read = true, list.n = 1, list.c[0] = {7, {50000, 0, 0}, false};
        GameTarget free_roam;
        free_roam.read = true;
        check(!GameTarget{}.read && !GameTarget{}.set && !GameTarget{}.refuses, "a target never read counts as read");
        const auto yes = [](int) { return true; };
        const auto no = [](int) { return false; };
        const auto is = [](const CrimeWaypoint::Out& o, const char* why, bool stands, int place) {
            return o.why != nullptr && std::strcmp(o.why, why) == 0 && o.stands == stands && o.place == place;
        };
        CrimeWaypoint w;
        w.chosen(7);
        check(is(w.step(1, list, free_roam, no, far_off, false), "its alert left the phone", false, 7) && !w.any(), "not set: why, and which");
        w.chosen(7);
        CrimeWaypoint::Out o = w.step(2, list, free_roam, yes, far_off, false);
        check(o.why == nullptr && w.on() == 7, "set: nothing ended");
        check(is(w.step(3, list, free_roam, yes, at_it, false), "he is at it", true, 7) && !w.any(), "off: why, that it stood, and which");
        w.chosen(7);
        w.step(4, list, free_roam, yes, far_off, false);
        check(w.step(6.9, none, free_roam, yes, far_off, false).why == nullptr && w.on() == 7, "unread for 2.9 s: given up too soon");
        check(is(w.step(7.1, none, free_roam, yes, far_off, false), "the game's crimes cannot be read", true, 7), "unread for 3.1 s: still on, or untold");
        w.chosen(7);  // (at once after it, still unread: 3 s of its own)
        check(w.step(7.2, none, free_roam, yes, far_off, false).why == nullptr && w.any(), "chosen as the lists are unread: dropped at once");
        check(is(w.step(10.3, none, free_roam, yes, far_off, false), "the game's crimes cannot be read", false, 7) && !w.any(), "... and never given up");
        // the arrow: turned once a step, counted once
        std::map<std::uint32_t, std::uint8_t> mem;
        const auto rd = [&](std::uint32_t a, void* v, std::size_t n) {
            for (std::size_t k = 0; k < n; k++) {
                if (mem.find(a + static_cast<std::uint32_t>(k)) == mem.end()) return false;
                static_cast<std::uint8_t*>(v)[k] = mem[a + static_cast<std::uint32_t>(k)];
            }
            return true;
        };
        const auto wr = [&](std::uint32_t a, const void* v, std::size_t n) {
            for (std::size_t k = 0; k < n; k++) mem[a + static_cast<std::uint32_t>(k)] = static_cast<const std::uint8_t*>(v)[k];
            return true;
        };
        for (std::uint32_t k = 0; k < 0x20; k++) mem[0x60000000u + 0x2f0 + k] = static_cast<std::uint8_t>(k + 1);
        ArrowTurn t;
        check(!t.turn(rd, wr, 0x1000000u, 0x60000000u, 7) && t.known == 0, "another library: turned all the same");
        wr(kSetterAt + 0x1000000u, kSetterWords, sizeof kSetterWords);
        check(!t.turn(rd, wr, 0x1000000u, 0x60000000u, 7), "looked at again each time");
        ArrowTurn u;
        const auto before = mem;
        check(!u.turn(rd, wr, 0x1000000u, 0, 7) && !u.turn(rd, wr, 0x1000000u, 0x61000000u, 7) && u.at == 0 && mem == before, "no arrow, or one that cannot be read: turned");
        check(u.turn(rd, wr, 0x1000000u, 0x60000000u, 7) && mem != before, "not turned");
        check(!u.turn(rd, wr, 0x1000000u, 0x60000000u, 7), "turned twice in a step");
        u.back(rd, wr);
        check(mem == before, "its bytes, and those beside them, not the game's after the step");
    }
    std::printf("crime_waypoint: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
