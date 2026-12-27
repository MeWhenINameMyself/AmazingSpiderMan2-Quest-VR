// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107): vr/house_shadow.h: the file of houses, the rule on made-up houses, against a second reckoning of it
// (tools/test_house_shadow.py writes `cases`, with the game's own houses where the PC has them) and against rays; the count over pictures.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include "vr/house_shadow.h"

namespace {
using namespace tvr::houses;
int g_bad = 0, g_checks = 0;
void check(bool ok, const std::string& what) {
    g_checks++;
    if (!ok) g_bad++;
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
}
std::vector<std::uint8_t> file_of(const std::vector<Box>& boxes, float askew = 0) {
    std::vector<std::uint8_t> d(12 + boxes.size() * 96);
    const std::uint32_t version = 1, n = static_cast<std::uint32_t>(boxes.size());
    std::memcpy(d.data(), "DOCC", 4), std::memcpy(d.data() + 4, &version, 4), std::memcpy(d.data() + 8, &n, 4);
    for (std::size_t i = 0; i < boxes.size(); i++) {
        for (int k = 0; k < 8; k++) {
            const Box& b = boxes[i];
            const float f[3] = {(k & 1 ? b.hi.x : b.lo.x) + (i == 0 && (k & 2) ? askew : 0), k & 2 ? b.hi.y : b.lo.y, k & 4 ? b.hi.z : b.lo.z};
            std::memcpy(d.data() + 12 + i * 96 + static_cast<std::size_t>(k) * 12, f, 12);
        }
    }
    return d;
}
Looks from(P at, P ahead, float apart = 6.4f) {
    const float l = std::sqrt(ahead.x * ahead.x + ahead.y * ahead.y);
    const P side{ahead.y / l, -ahead.x / l, 0};
    return {{at - side * (apart / 2), at + side * (apart / 2)}, ahead};
}
// a picture that takes in all before him within `reach`
Picture wide(const Looks& l, float reach = 60000) {
    const P e = l.middle();
    Picture p{e, {l.ahead.x, l.ahead.y, 0, 0}, {-l.ahead.x, -l.ahead.y, 0, 0}, {-l.ahead.x, -l.ahead.y, 0, 0}, {e - P{reach, reach, reach}, e + P{reach, reach, reach}}};
    p.far_[3] = -(l.ahead.x * e.x + l.ahead.y * e.y) - reach;
    p.left[3] = p.right[3] = l.ahead.x * e.x + l.ahead.y * e.y;
    return p;
}
const Box kHouse{{1000, -500, 0}, {2000, 500, 3000}};
constexpr P kAhead{1, 0, 0};
Box thing(float x, float y, float z = 0, float r = 50) { return {{x - r, y - r, z}, {x + r, y + r, z + 2 * r}}; }

void the_file() {
    std::vector<Box> out;
    int turned = 0;
    const char* why = nullptr;
    const std::vector<Box> two{kHouse, {{-100, 300, -5}, {400, 900, 800}}};
    std::vector<std::uint8_t> d = file_of(two);
    check(read(d.data(), d.size(), out, turned, why) && out.size() == 2 && turned == 0 && out[1].hi.z == 800 && out[1].lo.x == -100 && out[0].hi.y == 500, "the file: its houses are read as they are");
    d = file_of(two, 60);
    check(read(d.data(), d.size(), out, turned, why) && out.size() == 1 && turned == 1, "the file: a house askew is left out and counted");
    d = file_of(two);
    check(!read(d.data(), d.size() - 4, out, turned, why) && why != nullptr && out.empty(), "the file: cut short: refused, with a reason");
    d[0] = 'X';
    check(!read(d.data(), d.size(), out, turned, why) && !read(nullptr, 0, out, turned, why) && !read(d.data(), 3, out, turned, why), "the file: another one, none, three bytes: refused");
    d = file_of(two);
    const float nan = std::nanf("");
    std::memcpy(d.data() + 40, &nan, 4);
    check(!read(d.data(), d.size(), out, turned, why) && out.empty(), "the file: a corner that is no number: refused");
    d = file_of(two);
    const std::uint32_t many = 0x10000001u;
    std::memcpy(d.data() + 8, &many, 4);
    check(!read(d.data(), d.size(), out, turned, why), "the file: more houses than it can hold: refused");
}
void the_rule() {
    Some s;
    const std::vector<Box> all{kHouse};
    const Looks l = from({0, 0, 170}, kAhead);
    choose(all, l, s);
    check(s.n == 1 && hidden(s, l, thing(4000, 0), 0), "a thing right behind a house is hidden");
    check(!hidden(s, l, thing(500, 0), 0), "... one before it is not");
    check(!hidden(s, l, thing(4000, 1950), 0) && hidden(s, l, thing(4000, 900), 0), "... nor one that looks out beside it by a corner");
    check(!hidden(s, l, {{3950, -50, 0}, {4050, 50, 13000}}, 0), "... nor one that looks out over it");
    // the line of sight past the corner (1000, 500): what one eye alone sees stays
    const float edge = 4000 * 0.5f;
    float at = 0;
    for (float y = edge - 400; y < edge + 100 && at == 0; y += 0.5f) if (!hidden(s, l, thing(4000, y), 0)) at = y;
    const Looks left{{l.eye[0], l.eye[0]}, kAhead}, right{{l.eye[1], l.eye[1]}, kAhead};
    check(at > 0 && hidden(s, left, thing(4000, at), 0) != hidden(s, right, thing(4000, at), 0), "one eye alone sees its corner: it is not hidden");
    check(hidden(s, l, thing(4000, 1 - at), 0) && !hidden(s, l, thing(4000, -at), 0), "... nor when it is the other eye, at the other side of the house");
    check(hidden(s, l, thing(4000, at - 1), 0) && !hidden(s, l, thing(4000, at - 1), 20), "his way of one picture is added on every side of the thing");
    // two houses side by side hide what neither hides alone: the rule says no (one house must hide all of it)
    const std::vector<Box> pair{{{1000, -500, 0}, {2000, 0, 3000}}, {{1000, 0, 0}, {2000, 500, 3000}}};
    choose(pair, l, s);
    check(s.n == 2 && !hidden(s, l, thing(4000, 0), 0) && hidden(s, l, thing(4000, 300), 0), "it takes ONE house to hide a thing, as the game has it");
    for (const auto& [eye, ahead, n, what] : {std::tuple<P, P, int, const char*>{{1500, 0, 170}, kAhead, 0, "his eyes in the house: it hides nothing"}, {{950, 0, 170}, kAhead, 0, "his face at its wall: it hides nothing"},
                                               {{800, 0, 170}, kAhead, 1, "two metres off it hides again"}, {{0, 0, 170}, {-1, 0, 0}, 0, "a house behind his back hides nothing"},
                                               {{-41000, 0, 170}, kAhead, 0, "a house beyond the reach is not asked"}}) {
        choose(all, from(eye, ahead), s);
        check(s.n == n, what);
    }
    std::vector<Box> many;
    for (int i = 0; i < 60; i++) many.push_back({{2000.0f + 300 * static_cast<float>(i), -200, 0}, {2200.0f + 300 * static_cast<float>(i), 200, 1000.0f + 10 * static_cast<float>((i * 37) % 60)}});
    choose(many, l, s);
    auto size = [&](const Box& b) { const float c = (b.lo.x + b.hi.x) / 2; return b.hi.z * 600 / (10000 + c * c); };
    std::vector<float> want;
    for (const Box& b : many) want.push_back(size(b));
    std::sort(want.rbegin(), want.rend());
    bool same = s.n == kMostHouses;
    for (int i = 0; i < s.n; i++) same = same && std::fabs(size(s.box[static_cast<std::size_t>(i)]) - want[static_cast<std::size_t>(i)]) < 1e-9f;
    check(same, "of sixty houses the sixteen biggest to his eyes are asked, the biggest first");
}
// What is said to be hidden: no ray from either eye to any place in it may get by; what is not: a corner is seen past each house.
void against_rays() {
    std::mt19937 rnd(112);
    auto in = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rnd); };
    int hid = 0, wrong = 0;
    for (int n = 0; n < 4000; n++) {
        std::vector<Box> all;
        for (int i = 0; i < 6; i++) {
            const float x = in(-9000, 9000), y = in(-9000, 9000), w = in(500, 3000), d = in(500, 3000);
            all.push_back({{x, y, 0}, {x + w, y + d, in(800, 9000)}});
        }
        const float a = in(0, 6.283f);
        const Looks l = from({0, 0, in(100, 5000)}, {std::cos(a), std::sin(a), in(-0.5f, 0.5f)}, 7);
        Some s;
        choose(all, l, s);
        const float r = in(1500, 15000), b = a + in(-0.8f, 0.8f);
        const Box t = thing(r * std::cos(b), r * std::sin(b), in(0, 500), in(20, 400));
        if (!hidden(s, l, t, 0)) continue;
        hid++;
        for (int k = 0; k < 40; k++) {
            const P to{in(t.lo.x, t.hi.x), in(t.lo.y, t.hi.y), in(t.lo.z, t.hi.z)}, eye = l.eye[k & 1];
            bool blocked = false;
            for (int step = 1; step < 4000 && !blocked; step++) {
                const P at = eye + (to - eye) * (static_cast<float>(step) / 4000);
                for (const Box& h : all) blocked = blocked || holds(h, at, 3);  // (3 cm for the steps' width at a corner)
            }
            wrong += !blocked;
        }
    }
    check(hid > 150 && wrong == 0, "made-up towns: " + std::to_string(hid) + " things hidden, of 40 ways of sight to each " + std::to_string(wrong) + " got by");
}
// cases: how many houses, the houses; then per look: eye, ahead (2), how many things, each lo, hi, hidden by the second reckoning
bool against_cases(const char* path) {
    std::ifstream f(path);
    std::size_t n = 0;
    std::string name;
    if (!(f >> name >> n) || n == 0) return false;
    std::vector<Box> all(n);
    for (Box& b : all) f >> b.lo.x >> b.lo.y >> b.lo.z >> b.hi.x >> b.hi.y >> b.hi.z;
    long things = 0, hid = 0, off = 0, looks = 0;
    P e, a;
    int k = 0;
    while (f >> e.x >> e.y >> e.z >> a.x >> a.y >> k) {
        const Looks l{{e, e}, {a.x, a.y, 0}};
        Some s;
        choose(all, l, s);
        looks++;
        for (int i = 0; i < k; i++) {
            Box b;
            int want = 0;
            f >> b.lo.x >> b.lo.y >> b.lo.z >> b.hi.x >> b.hi.y >> b.hi.z >> want;
            const bool is = hidden(s, l, b, 0);
            things++, hid += is, off += is != (want != 0);
        }
    }
    check(looks > 50 && things > 2000 && hid > things / 50 && off * 1000 <= things, name + ": " + std::to_string(things) + " things from " + std::to_string(looks) + " places: hidden " + std::to_string(100.0 * static_cast<double>(hid) / static_cast<double>(std::max(1L, things))) +
          " %, told otherwise than the second reckoning: " + std::to_string(off));
    return true;
}
void the_count() {
    Count c;
    c.all = {kHouse};
    std::vector<Thing> list;
    for (int i = 0; i < 10; i++) list.push_back({thing(4000, i < 4 ? 0.0f : 3000.0f), static_cast<std::uint32_t>(900000 + i)});  // 4 behind the house, 6 beside it
    list.push_back({thing(-3000, 0), 7}), list.push_back({thing(500, 0), 8});       // one behind his back, one near before the house
    auto picture = [&](long n, P at, bool halves = false) {
        if (!c.wants(n)) return false;
        const Looks l = from(at, kAhead);
        const Picture p = wide(l);
        if (!c.begin(n, l)) return false;
        if (!halves) return c.list(p, list.data(), list.size()), true;
        c.list(p, list.data(), 5);
        return c.begin(n, l) && (c.list(p, list.data() + 5, list.size() - 5), true);
    };
    int looked = 0;
    for (long n = 100; n < 100 + 3 * kEvery; n++) looked += picture(n, {0, 0, 170}, n >= 100 + kEvery);
    c.close();
    const Told& t = c.told;
    check(t.looked == 3 && looked == 6, "one picture in " + std::to_string(kEvery) + " is looked at, and the one " + std::to_string(kBack) + " later again");
    check(t.in == 33 && t.out == 12 && t.in_most == 11 && t.out_most == 4 && std::fabs(t.share_most - 4.0f / 11) < 1e-6f, "in view 11 of 12 things, hidden 4, whole or in two halves");
    check(t.near_in == 33 && t.near_out == 12 && t.by_height[0] == 3 && t.out_h[0] == 12 && t.houses == 3, "... by distance and height, by one house");
    check(t.again == 12 && t.back == 0 && t.stale == 0 && t.fast_most == 0, "... he stands: what was hidden is so later, too");
    // he runs to the side, 80 cm a picture: beside the house by the tenth picture; the old list would have hidden what is seen
    c = Count{};
    c.all = {kHouse};
    list.clear();
    for (int i = 0; i < 60; i++) list.push_back({thing(4000, 1200 + 20 * static_cast<float>(i)), static_cast<std::uint32_t>(i)});
    for (long n = 0; n < 2 * kEvery; n++) picture(n, {0, 80 * static_cast<float>(n % kEvery), 170});
    c.close();
    check(std::fabs(c.told.fast_most - 80) < 0.1f && c.told.again > 10 && c.told.back > 5 && c.told.back <= c.told.again, "he runs: some of the hidden come into view ten pictures on");
    c = Count{};
    c.all = {kHouse};
    for (long n = 0; n < 2 * kEvery; n++) picture(n, {0, -80 * static_cast<float>(n), 170});
    c.close();
    const double away = c.told.stale;
    c = Count{};
    c.all = {kHouse};
    for (long n = 0; n < 2 * kEvery; n++) picture(n, {0, -80 * static_cast<float>(kEvery) + 80 * static_cast<float>(n), 170});
    c.close();
    check(away > 0 || c.told.stale > 0, "... and a list two pictures old would have hidden some that this picture shows (" + std::to_string(static_cast<int>(away)) + ", " + std::to_string(static_cast<int>(c.told.stale)) + ")");
    c = Count{};
    c.all = {kHouse};
    for (long n = 0; n < 2 * kEvery; n++) picture(n, {n < kEvery ? 0.0f : -9000.0f, 0, 170});
    c.close();
    check(c.told.looked == 2 && c.told.fast_most == 0 && c.told.stale == 0, "put elsewhere between two pictures is no way he went");
    c = Count{};
    c.all = {kHouse};
    list.clear();
    for (long n = 0; n < 2 * kEvery; n++) picture(n, {0, 0, 170});
    c.close();
    check(c.told.looked == 0, "an empty list is no picture looked at");
}
void the_picture() {
    const Looks l = from({0, 0, 170}, kAhead);
    Picture p = wide(l, 5000);
    check(in_picture(p, thing(4000, 0)) && !in_picture(p, thing(-300, 0)) && in_picture(p, thing(-20, 0)) && !in_picture(p, thing(5200, 0)) && in_picture(p, thing(5020, 0)), "in the picture is what the game keeps: a corner within every plane");
    p.round.hi.z = 1000;
    check(!in_picture(p, thing(1000, 0, 1500)) && in_picture(p, thing(1000, 0, 950)), "... and the box round it");
}
}  // namespace

int main(int argc, char** argv) {
    the_file(), the_rule(), the_picture(), against_rays(), the_count();
    for (int i = 1; i < argc; i++) check(against_cases(argv[i]), std::string("the cases of ") + argv[i]);
    std::printf("house_shadow_test: %d checks, %d failed\n", g_checks, g_bad);
    return g_bad != 0;
}
