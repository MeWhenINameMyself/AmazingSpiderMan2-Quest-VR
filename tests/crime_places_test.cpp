// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59 D): vr/crime_places.h over a made-up guest memory laid out as the game's code reads it (the
// quests' manager, its std::map, quests, the entities' map), beside the rule of before (phone_map.h CrimeAlerts by the
// arrow's target): the same evening of crimes told by both (tools/test_crime_places.py).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "vr/crime_places.h"
#include "vr/phone_map.h"

using namespace tvr;

namespace {
int g_failed = 0, g_checks = 0;
void check(bool ok, const char* what) {
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAIL %s\n", what);
}

constexpr std::uint32_t kB = 0x40000000u;  // a made-up load bias

struct Quest {
    int id, place;
    bool random, runs, begun;
};

struct World {
    std::map<std::uint32_t, std::uint32_t> mem;
    std::map<int, std::vector<float>> places;
    std::vector<Quest> quests;
    float me[3] = {0, 0, 0};
    mutable long reads = 0;
    std::uint32_t next = 0x50000000u;

    void w(std::uint32_t at, std::uint32_t v) { mem[at] = v; }
    void wf(std::uint32_t at, float f) {
        std::uint32_t v;
        std::memcpy(&v, &f, 4);
        w(at, v);
    }
    // a balanced tree of nodes key -> value from a sorted list; its root
    std::uint32_t tree(const std::vector<std::pair<int, std::uint32_t>>& kv, int a, int b) {
        if (a >= b) return 0;
        const int m = (a + b) / 2;
        const std::uint32_t n = next;
        next += 0x20;
        w(n + 0x10, static_cast<std::uint32_t>(kv[m].first));
        w(n + 0x14, kv[m].second);
        w(n + 8, tree(kv, a, m));
        w(n + 0xc, tree(kv, m + 1, b));
        return n;
    }
    void build() {
        mem.clear();
        next = 0x50000000u;
        const std::uint32_t mgr = 0x51000000u, world = 0x52000000u, pmap = 0x52001000u;
        const std::uint32_t story = 0x1300140u + kB, random = 0x1300190u + kB;
        w(story + 0x40, 0x45aac4u + kB);
        w(random + 0x40, 0x45aaccu + kB);
        w(0x134fa94u + kB, mgr);
        w(0x134f4b8u + kB, world);
        w(world + 0x64, pmap);
        std::vector<std::pair<int, std::uint32_t>> kv;
        std::uint32_t at = 0x53000000u;
        for (auto& [id, p] : places) {
            for (int i = 0; i < 3; i++) wf(at + 0x20 + 4 * i, p[i]);
            kv.push_back({id, at});
            at += 0x100;
        }
        w(pmap + 8, tree(kv, 0, static_cast<int>(kv.size())));
        kv.clear();
        at = 0x54000000u;
        std::map<int, const Quest*> by;
        for (const Quest& q : quests) by[q.id] = &q;
        for (auto& [id, q] : by) {
            w(at, q->random ? random : story);
            w(at + 0x12c, q->runs ? 0x01010101u & 0x000000ffu : 0u);
            w(at + 0x140, q->begun ? 0x01000000u : 0u);  // (+0x143, a byte)
            w(at + 0x2a4, static_cast<std::uint32_t>(q->place));
            kv.push_back({id, at});
            at += 0x400;
        }
        w(mgr + 0x6c, tree(kv, 0, static_cast<int>(kv.size())));
        w(mgr + 0x78, static_cast<std::uint32_t>(kv.size()));
    }
    Crimes read() const {
        return read_crimes([this](std::uint32_t a, std::uint32_t& v) {
            reads++;
            const auto it = mem.find(a);
            if (it == mem.end()) return false;
            v = it->second;
            return true;
        }, kB);
    }
    // the arrow's target in free roam: the nearest thing on the map (a mission's marker or a crime's)
    int arrow(float& metres) const {
        int best = -1;
        metres = 1e9f;
        for (auto& [id, p] : places) {
            const float x = p[0] - me[0], y = p[1] - me[1], z = p[2] - me[2];
            const float m = std::sqrt(x * x + y * y + z * z) * 0.01f;
            bool there = id < 100;  // (below 100: the missions' own markers, always there)
            for (const Quest& q : quests) there = there || (q.place == id && q.runs);
            if (there && m < metres) metres = m, best = id;
        }
        return best;
    }
};

// Both rules, a frame at a time, as tasm2vr.cpp runs them; what the phone shows after it.
struct Phone {
    CrimeAlerts arrow_rule, mine;
    CrimeBook book;
    std::vector<int> before, now;  // the alerts up: the place each names (-1: none named)
    int before_ticks = 0, now_ticks = 0, id_before = -1;
    void frame(World& w, double t, bool sound, bool fight) {
        float m = 0, x = 0, y = 0;
        const int id = w.arrow(m);
        if (sound) arrow_rule.sound(t, id_before);  // (the read before the sound, the rule's best case)
        id_before = id;
        const int told = arrow_rule.step(t, id >= 0, id, id >= 0 ? w.places[id][0] : 0, id >= 0 ? w.places[id][1] : 0, x, y);
        const bool reached = arrow_rule.reached(t, id, m, fight);
        if (told != CrimeAlerts::kNothing && !reached) before.push_back(told == CrimeAlerts::kPlaced ? id : -1);
        if (told == CrimeAlerts::kNothing && reached && !before.empty()) before.pop_back();
        before_ticks += arrow_rule.buzz(t, fight);

        const Crimes list = w.read();
        for (int i = book.told() - 1; i >= 0; i--) {
            const int p = book.told_at(i);
            if (CrimeBook::over(list, p, w.me, fight) == CrimeBook::kStays) continue;
            book.take(p);
            mine.over(p);
            for (std::size_t k = 0; k < now.size(); k++) {
                if (now[k] == p) now.erase(now.begin() + static_cast<long>(k)), k--;
            }
        }
        if (sound) {
            const Crime* c = book.started(list, w.me);
            if (c != nullptr && CrimeBook::over(list, c->place_id, w.me, fight) == CrimeBook::kStays) {
                book.tell(c->place_id);
                mine.tell(t, c->place_id);
                now.push_back(c->place_id);
            }
        }
        book.seen(list);
        now_ticks += mine.buzz(t, fight);
    }
};

constexpr double kF = 1.0 / 72;
}  // namespace

int main() {
    World w;
    // two missions' markers (1, 2), crimes' corners 200.. ; units: cm
    w.places = {{1, {5000, 0, 0}},        {2, {-30000, 0, 0}},     {200, {40000, 0, 1000}}, {201, {0, 60000, 0}},
                {202, {-90000, 0, 0}},    {203, {30000, 30000, 0}}, {204, {-31000, 500, 0}}, {205, {900, 700, 0}}};
    w.quests = {{7, 1, false, true, true}};  // a story quest runs too: never a crime
    w.build();
    check(w.read().read && w.read().n == 0, "a story quest alone: the list read, no crime in it");

    {  // a mission's marker nearer than every crime (the arrow never moves): before, no place at all
        Phone p;
        double t = 0;
        for (int f = 0; f < 72; f++, t += kF) p.frame(w, t, false, false);
        w.quests.push_back({30, 200, true, true, false});
        w.quests.push_back({31, 201, true, true, false});
        w.quests.push_back({32, 202, true, true, false});
        w.build();
        const Crimes list = w.read();
        check(list.read && list.n == 3 && list.find(201) != nullptr && list.find(201)->pos[1] == 60000, "three crimes read, each at its place");
        w.reads = 0;
        w.read();
        std::printf("a read of the list with 3 crimes and a story quest: %ld guest reads\n", w.reads);
        check(w.reads < 150, "a read of the list is cheap");
        for (int f = 0; f < 72 * 4; f++, t += kF) p.frame(w, t, f == 0, false);
        check(p.before.size() == 1 && p.before[0] == -1, "before: a nearer mission: the alert without a place");
        check(p.now.size() == 1 && p.now[0] == 200, "now: the nearest new crime at its own place (400 m)");
        // he swings to it: 45 m, then 39 m
        w.me[0] = 35500;
        w.me[2] = 1000;
        p.frame(w, t += kF, false, false);
        check(p.now.size() == 1, "now: 45 m from it: still told");
        w.me[0] = 36200;
        p.frame(w, t += kF, false, false);
        check(p.now.empty(), "now: at it (38 m): off the phone");
        w.me[0] = w.me[2] = 0;
        w.quests.resize(1);
        w.build();
    }
    {  // he swings past another mission within 3 s of the sound: before, that mission "is" the crime
        Phone p;
        double t = 100;
        for (int f = 0; f < 10; f++, t += kF) p.frame(w, t, false, false);
        w.quests.push_back({30, 202, true, true, false});
        w.build();
        for (int f = 0; f < 72 * 4; f++, t += kF) {
            w.me[0] = -70.0f * static_cast<float>(f);  // 50 m/s, a fast swing: from mission 1 towards mission 2
            p.frame(w, t, f == 0, false);
        }
        check(p.before.size() == 1 && p.before[0] == 2, "before: the mission he swung by told as the crime");
        check(p.now.size() == 1 && p.now[0] == 202, "now: the crime's own place");
        // the game ends the crime (he swung away, or a mission began): before, it stays on the phone for good
        w.quests[1].runs = false;
        w.build();
        for (int f = 0; f < 720; f++, t += kF) p.frame(w, t, false, false);
        check(p.before.size() == 1, "before: the crime is over, its alert stays");
        check(p.now.empty(), "now: over: off the phone");
        w.me[0] = 0;
        w.quests.resize(1);
        w.build();
    }
    {  // two alerts, he goes to the older one and begins it: before, that one stays (the newest alone could leave)
        Phone p;
        double t = 200;
        p.frame(w, t += kF, false, false);
        w.places[1] = {2000000, 0, 0};  // (no mission near: the arrow does go to the crimes)
        w.places[2] = {2100000, 0, 0};
        w.quests.push_back({30, 201, true, true, false});
        w.build();
        p.frame(w, t += kF, true, false);
        p.frame(w, t += kF, false, false);
        for (int f = 0; f < 72 * 50; f++, t += kF) p.frame(w, t, false, false);
        w.quests.push_back({31, 200, true, true, false});
        w.build();
        for (int f = 0; f < 72 * 4; f++, t += kF) p.frame(w, t, f == 0, false);
        check(p.now.size() == 2 && p.now[1] == 200, "now: two crimes told");
        const std::size_t both = p.before.size();
        w.me[1] = 57000;  // at the first, 201
        for (int f = 0; f < 72; f++, t += kF) p.frame(w, t, false, false);
        w.quests[1].begun = true;
        w.build();
        for (int f = 0; f < 72; f++, t += kF) p.frame(w, t, false, true);
        check(both == 2 && p.before.size() == 2, "before: at the older crime, fighting there: both alerts stay");
        check(p.now.size() == 1 && p.now[0] == 200, "now: the older one's alert gone, the other stays");
        check(p.now_ticks == 4 && p.before_ticks == 4, "each crime buzzed once, two ticks, 50 s apart");
        w.me[1] = 0;
        w.quests.resize(1);
        w.build();
    }
    {  // a crime ended before its buzz was due (a fight held it back): no buzz
        Phone p;
        double t = 400;
        p.frame(w, t, false, true);
        w.quests.push_back({30, 200, true, true, false});
        w.build();
        for (int f = 0; f < 72 * 5; f++, t += kF) p.frame(w, t, f == 0, true);
        w.quests.resize(1);
        w.build();
        for (int f = 0; f < 72 * 5; f++, t += kF) p.frame(w, t, false, false);
        check(p.now_ticks == 0 && p.now.empty(), "now: over before its buzz: none");
        check(p.before_ticks == 2, "before: it buzzed for a crime that was over");
        // a sound with a crime 11 m away: never told, no buzz
        w.quests.push_back({30, 205, true, true, false});
        w.build();
        for (int f = 0; f < 72 * 5; f++, t += kF) p.frame(w, t, f == 0, false);
        check(p.now_ticks == 0 && p.now.empty(), "now: a crime that starts where he stands: not told");
        w.quests.resize(1);
        w.build();
    }
    {  // four at once, two passes at the same corners: never one alert twice; the phone's five at most
        Phone p;
        double t = 600;
        for (int k = 0; k < 12; k++) {
            w.quests.resize(1);
            for (int i = 0; i < 4; i++) w.quests.push_back({30 + i, 200 + i, true, true, false});
            w.build();
            p.frame(w, t += 10, true, false);
        }
        bool twice = false;
        for (std::size_t i = 0; i < p.now.size(); i++) {
            for (std::size_t j = i + 1; j < p.now.size(); j++) twice = twice || p.now[i] == p.now[j];
        }
        check(!twice && p.now.size() == 4, "the same crimes' sound 12 times: each told once");
        check(p.now_ticks <= 2 * 3, "12 sounds in 2 minutes: three buzzes at most");
        w.quests.resize(1);
        w.build();
    }
    {  // memory that is not there, or not a map: no list (the arrow's way then), never a loop
        World x;
        check(!x.read().read, "no manager: not read");
        w.quests.push_back({30, 200, true, true, false});
        w.quests.push_back({31, 201, true, true, false});
        w.build();
        const std::uint32_t root = w.mem[0x51000000u + 0x6c];
        w.mem[root + 8] = root;  // a node that points at itself
        w.reads = 0;
        check(!w.read().read && w.reads < 300, "a broken tree: not read, no loop");
        w.build();
        w.mem[0x51000000u + 0x78] = 100000;
        check(!w.read().read, "a count no quests' map has: not read");
        w.build();
        w.mem.erase(0x54000000u + 0x400 + 0x2a4);
        check(w.read().n == 1, "a quest whose start is unreadable: left out, the rest told");
    }
    {   // rev_world: what is read of a quest: begun or not (its byte alone, not its neighbours), a mission begun, places that are none
        World v;
        v.places = {{201, {0, 0, 0}}, {202, {5000, 3000, 4000}}, {50, {0, 0, 0}}};
        v.quests = {{1, 201, true, true, false}, {2, 202, true, true, true}, {3, 50, false, true, false}};
        v.build();
        Crimes c = v.read();
        check(c.read && c.n == 2 && c.find(201) && !c.find(201)->begun && c.find(202) && c.find(202)->begun, "begun: not as the game has it");
        check(c.any_begun, "a crime he began: he is in a quest");
        v.quests[1].begun = false;
        v.build();
        check(!v.read().any_begun, "nothing begun: no quest");
        v.w(0x54000000u + 0x140, 0x00ffffffu);
        check(!v.read().any_begun && !v.read().find(201)->begun, "the bytes beside it taken for begun");
        v.quests[2].begun = true;
        v.build();
        check(v.read().any_begun && v.read().n == 2, "a mission begun: not seen");
        v.mem.erase(0x54000000u + 0x140);
        check(v.read().n == 1 && v.read().find(201) == nullptr, "a crime whose state is unreadable told");
        v.build();
        v.quests.push_back({4, 999, true, true, false});
        v.build();
        check(v.read().n == 2 && v.read().find(999) == nullptr, "a crime whose place is not in the city told");
        v.quests[0].runs = false;
        v.build();
        check(v.read().n == 1 && v.read().find(201) == nullptr, "a crime in the list that does not run told");
        v.quests[0].runs = true;
        v.places[201] = {NAN, 0, 0};
        v.build();
        check(v.read().n == 1, "a place that is not a number told");
        World many;
        for (int i = 0; i < 40; i++) many.places[300 + i] = {float(i), 0, 0}, many.quests.push_back({i, 300 + i, true, true, false});
        many.build();
        check(many.read().read && many.read().n == Crimes::kMost, "more crimes than it holds");
        // which is told: the nearest NEW one, though one that ran before is nearer; else the nearest not told of; none twice
        const float me[3] = {0, 0, 0};
        Crimes before, now;
        before.n = 1, before.c[0] = {201, {1000, 0, 0}, false};
        now.n = 4, now.c[0] = before.c[0], now.c[1] = {203, {9000, 0, 0}, false}, now.c[2] = {204, {6000, 0, 0}, false}, now.c[3] = {205, {2000, 0, 0}, true};
        CrimeBook book;
        book.seen(before);
        check(book.started(now, me) != nullptr && book.started(now, me)->place_id == 204, "the nearest new crime, not one that ran before or one begun");
        book.tell(204);
        check(book.started(now, me)->place_id == 203, "then the next new one");
        book.tell(203);
        check(book.started(now, me)->place_id == 201, "no new one: the nearest not told of");
        book.tell(201);
        check(book.started(now, me) == nullptr, "all told: none again");
        book.take(203);
        check(book.told() == 2 && book.told_at(0) == 204 && book.told_at(1) == 201 && !book.told_of(203), "one taken off: the others stay, in order");
        for (int id : {301, 302, 303, 304}) book.tell(id);
        check(book.told() == 5 && !book.told_of(204) && book.told_of(201) && book.told_of(304), "a sixth: the oldest goes, as on the phone");
        const Crime up{1, {3000, 4000, 12000}, false};
        const float m2[3] = {0, 0, 0}, m3[3] = {3000, 4000, 0};
        check(std::fabs(CrimeBook::metres(up, m2) - 130.0f) < 0.01f && std::fabs(CrimeBook::metres(up, m3) - 120.0f) < 0.01f, "the way to it in metres, its height too");
        Crimes one;
        one.n = 1, one.c[0] = up;
        check(CrimeBook::over(one, 1, m2, true) == CrimeBook::kStays && CrimeBook::over(one, 1, m3, true) == CrimeBook::kFightThere &&
              CrimeBook::over(one, 1, m3, false) == CrimeBook::kStays, "a fight within 120 m of it, no farther");
    }
    {   // the arrow's old wait under way as the game's own list tells the crime: the wait is over, nothing is told twice
        CrimeAlerts a;
        float x = 0, y = 0;
        a.sound(100, 5);
        a.tell(100.5, 7);
        check(!a.waiting() && !a.alert_on(), "the old wait goes on beside the crime told");
        check(a.step(101, true, 9, 1, 1, x, y) == CrimeAlerts::kNothing && a.step(104, true, 9, 1, 1, x, y) == CrimeAlerts::kNothing,
              "a crime told twice: by the list and by the arrow");
        check(a.placed == 1 && a.unplaced == 0 && a.buzz(100.6, false), "the crime told by the list: counted once, its buzz");
        a.over(7);
        check(a.reached_n == 1 && !a.buzz(100.9, false), "a crime over between its two ticks: the second still came");
        a.tell(200, 7);
        check(a.same == 1 && !a.buzz(200.1, false), "the same crime told again: no second buzz");
    }
    std::printf("crime_places_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
