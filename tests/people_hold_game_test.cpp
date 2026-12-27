// vr/people_hold.cpp and vr/enemy_hurt.cpp as they are, against the stand-in game (tests/people_game.h): taking somebody on the web and
// in the hand, the yank, the throw, the bites, and every end rule 85 (point 6) names. An argument "crashed": the last run crashed in it.
#include "people_game.h"
#include "vr/combat_contact.h"
#include <numeric>
#include "vr/enemy_hurt.h"
#include "vr/people_guest.h"
#include "vr/people_hold.h"
#include "vr/people_motion.h"
#include "vr/people_play.h"
#include "vr/swing_drive.h"
using namespace pg;
namespace ph = tvr::people_hold;
namespace eh = tvr::enemy_hurt;
using quest::Vec3;
double g_test_time = 100;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c) && g_bad++ < 25) { std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static float s_wall_y = 1e9f;
static bool s_ray_off = false;
namespace tvr {
int swing_drive_world_ray(const float a[3], const float b[3], float hit[3]) {  // a street at 0, a wall at s_wall_y
    if (s_ray_off) return -1;
    float t = 2;
    if (a[2] > 0 && b[2] <= 0) t = std::min(t, a[2] / (a[2] - b[2]));
    if (a[1] < s_wall_y && b[1] >= s_wall_y) t = std::min(t, (s_wall_y - a[1]) / (b[1] - a[1]));
    if (t > 1) return 0;
    for (int i = 0; i < 3; i++) hit[i] = a[i] + (b[i] - a[i]) * t;
    return 1;
}
std::uint32_t* guest_regs(Cpu& cpu) { return reinterpret_cast<std::uint32_t*>(&cpu); }
}  // namespace tvr

// ---- his skeleton: node +4 link, +0xc name, +0x40 place, +0xd0 parent, +0xd4 children
static const Vec3 kBind[tvr::kJoints] = {{0, 0, 1.62f}, {0, 0, 1.48f}, {0, 0, 1.30f}, {0, 0, 0.95f}, {-0.18f, 0, 1.42f}, {-0.40f, 0, 1.30f},
                                         {-0.60f, 0.05f, 1.15f}, {0.18f, 0, 1.42f}, {0.40f, 0, 1.30f}, {0.60f, 0.05f, 1.15f}, {-0.1f, 0, 0.5f}, {0.1f, 0, 0.5f}};
static void skeleton(std::uint32_t o) {
    const std::uint32_t root = u32(o + 0x178);
    std::uint32_t last = 0;
    for (int j = 0; j < tvr::kJoints; j++) {
        const std::uint32_t n = g.make(0x200), name = g.make(32);
        std::strcpy(reinterpret_cast<char*>(g_mem_at + name), tvr::body_joint_names()[j]);
        u32(n + 0xc) = name, u32(n + 0xd0) = root, u32(n + 0xd4) = n + 0xd4;
        if (last == 0) u32(root + 0xd4) = n + 4; else u32(last + 4) = n + 4;
        u32(n + 4) = root + 0xd4, last = n;
    }
    const std::uint32_t nm = g.make(32);
    std::strcpy(reinterpret_cast<char*>(g_mem_at + nm), "root");
    u32(root + 0xc) = nm;
}
static void pose(std::uint32_t o) {
    const auto v = [&](std::uint32_t at) { return Vec3{f32(o + at), f32(o + at + 4), f32(o + at + 8)}; };
    const Vec3 p = v(0x20), face = v(0x19c), up = v(0x1a8), side = tvr::people_motion::cross(face, up);
    std::uint32_t node = u32(u32(o + 0x178) + 0xd4) - 4;
    for (int j = 0; j < tvr::kJoints; j++) {
        const Vec3 w = p + (side * kBind[j].x + face * kBind[j].y + up * kBind[j].z) * 100.0f;
        f32(node + 0x40) = w.x, f32(node + 0x44) = w.y, f32(node + 0x48) = w.z;
        node = u32(node + 4) - 4;
    }
}
static int s_models = 0;
static std::uint32_t more(std::uint32_t fn, const std::uint32_t* a, unsigned long n, bool& did) {
    did = true;
    if (fn == 0x266214 + kB) return std::memcpy(g_mem_at + a[0] + 0x20, g_mem_at + a[1], 12), 0;
    if (fn == 0x28ca70 + kB && n == 3 && a[2] == 1) {
        const std::uint32_t o = a[0];
        const auto v = [&](std::uint32_t at) { return Vec3{f32(o + at), f32(o + at + 4), f32(o + at + 8)}; };
        const Vec3 x = tvr::people_motion::cross(v(0x19c), v(0x1a8)), s = v(0x1b4);
        CHECK(std::fabs(quest::length(v(0x19c)) - 1) < 1e-3f && std::fabs(quest::length(v(0x1a8)) - 1) < 1e-3f && quest::length(x - s) < 1e-3f, "his three axes are a turn");
        s_models++;
        return pose(o), 0;
    }
    if (fn == 0x1700010) return g.clip[a[0]].ms += static_cast<float>(a[1]), 0;
    if (fn == 0x1700020 && n == 5) return g.clip[a[0]] = Clip{reinterpret_cast<char*>(g_mem_at + a[1]), a[2] != 0}, 1;
    if (fn == 0x4192f0 + kB) return g.remove(static_cast<int>(a[1])), 0;
    if (fn == 0x27dac4 + kB && n == 2) {  // (out of the list of those whose turn it is)
        const std::uint32_t from = u32(a[0]), to = u32(a[0] + 4);
        for (std::uint32_t p = from; p < to; p += 4) if (u32(p) == a[1]) { for (; p + 4 < to; p += 4) u32(p) = u32(p + 4); u32(a[0] + 4) -= 4; }
        return 0;
    }
    did = false;
    return 0;
}

static std::vector<std::uint32_t> s_civ;
static void lists() {  // the city's two lists
    const std::uint32_t l = g.make(static_cast<std::uint32_t>(4 * s_civ.size() + 4));
    for (std::size_t i = 0; i < s_civ.size(); i++) u32(l + 4 * static_cast<std::uint32_t>(i)) = s_civ[i];
    u32(g.city + 0x90) = l, u32(g.city + 0x94) = l + 4 * static_cast<std::uint32_t>(s_civ.size());
    u32(g.city + 0x9c) = l, u32(g.city + 0xa0) = l;
}
static std::uint32_t enemy(float life, float x, float y) {
    const std::uint32_t e = g.enemy(life, x, y, 0);
    return skeleton(e), pose(e), e;
}
static std::uint32_t passer(float x, float y) {
    const std::uint32_t c = g.person(g.civ_vt, 0, x, y, 0);
    return skeleton(c), pose(c), s_civ.push_back(c), lists(), c;
}
static ph::FrameIn s_in;
static bool s_may = true;
static void hand(int h, Vec3 at, Vec3 v = {0, 0, 0}) {  // at: metres from the player
    ph::HandNow& n = s_in.hand[h];
    n = ph::HandNow{};
    n.valid = true;
    n.from_player[0] = at.x * 100, n.from_player[1] = at.y * 100, n.from_player[2] = at.z * 100;
    n.v[0] = v.x, n.v[1] = v.y, n.v[2] = v.z;
}
static std::vector<ph::Event> s_events;
static double s_dt = 1 / 72.0;
static void frames(int n) {
    for (int i = 0; i < n; i++) {
        s_in.may = s_may, eh::may(s_may);
        ph::frame(s_in);
        eh::step(), ph::step();
        for (auto& [id, o] : std::map<int, std::uint32_t>(g.by)) {  // the game's own thinking of whoever it has: he stays where he is
            if (o != g.player && u8(o + 0x147) != 0 && u32(o + 0x178) != 0 && u32(u32(o + 0x178) + 0xd4) != 0) pose(o);
        }
        g.quest_step();
        ph::Event e[32];
        const int k = ph::take_events(e, 32);
        s_events.insert(s_events.end(), e, e + k);
        g_test_time += s_dt;
    }
}
static int count(ph::What w, int id = 0) {
    int n = 0;
    for (const auto& e : s_events) n += e.what == w && (id == 0 || e.id == id) ? 1 : 0;
    return n;
}
static void fresh() {
    g.open(), s_civ.clear(), lists(), s_events.clear(), s_in = ph::FrameIn{}, s_may = true, s_wall_y = 1e9f, s_ray_off = false;
    hand(0, {-0.3f, 0.4f, 1.3f}), hand(1, {0.3f, 0.4f, 1.3f});
    frames(2);
    s_events.clear(), g.calls.clear();
}
static bool said(const char* what) {
    for (const std::string& s : tvr::g_said) if (s.find(what) != std::string::npos) return true;
    return false;
}
static Vec3 at_of(std::uint32_t o) { return Vec3{f32(o + 0x20), f32(o + 0x24), f32(o + 0x28)} * 0.01f; }
static bool his(std::uint32_t o) { return u8(o + 0x147) == 0; }
static void palm_at(float out[3], std::uint32_t o, Vec3 up) {
    const Vec3 p = (at_of(o) + up) * 100.0f;
    out[0] = p.x, out[1] = p.y, out[2] = p.z;
}
static ph::No take(int h, std::uint32_t o, ph::How how) {
    const Vec3 p = Vec3{s_in.hand[h].from_player[0], s_in.hand[h].from_player[1], s_in.hand[h].from_player[2]};
    const float w[3] = {p.x, p.y, p.z};
    return ph::take(h, ph::who(g.id(o)), how, w);
}
// ---- the player's hands (people_play.h): what he does, frame by frame
namespace pp = tvr::people_play;
struct Hands {
    pp::Play play;
    pp::In in;
    Vec3 at[2] = {{-0.3f, 0.3f, 1.3f}, {0.3f, 0.3f, 1.3f}};
    int sounds[pp::kSounds] = {}, splashes = 0, refused = 0;
    float felt[2] = {0, 0}, hum[2] = {0, 0};
    pp::Out last, seen;
    Hands() {
        in.may = true, in.hand_on = in.eat_on = true, in.mouth_known = true;
        for (auto& h : in.hand) h.valid = h.free = h.webs = h.grips = true, h.aim[1] = 1;
    }
    void note(const pp::Out& o) {
        for (int k = 0; k < o.feels; k++) felt[o.feel[k].hand] = std::max(felt[o.feel[k].hand], o.feel[k].amp);
        for (int k = 0; k < o.sounds; k++) sounds[o.sound[k]]++;
        for (int h = 0; h < 2; h++) hum[h] = std::max(hum[h], o.hum[h]);
        splashes += o.splashes;
    }
    void run(int n, int moves = -1, Vec3 v = {0, 0, 0}) {  // hand `moves` goes with v m/s
        for (int i = 0; i < n; i++) {
            in.now = g_test_time, in.dt = 1 / 72.0f;
            const Vec3 me{f32(g.player + 0x20), f32(g.player + 0x24), f32(g.player + 0x28)};
            for (int h = 0; h < 2; h++) {
                const Vec3 go = h == moves ? v : Vec3{0, 0, 0};
                at[h] = at[h] + go * in.dt;
                const Vec3 p = me + at[h] * 100.0f;
                for (int k = 0; k < 3; k++) in.hand[h].palm[k] = k == 0 ? p.x : k == 1 ? p.y : p.z, in.hand[h].v[k] = k == 0 ? go.x : k == 1 ? go.y : go.z;
            }
            const Vec3 mouth = me + Vec3{0, 9, 158};
            in.player[0] = me.x, in.player[1] = me.y, in.player[2] = me.z, in.mouth[0] = mouth.x, in.mouth[1] = mouth.y, in.mouth[2] = mouth.z;
            eh::may(in.may);
            last = play.step(in);
            note(last);
            eh::step(), ph::step();
            for (auto& [id, o] : std::map<int, std::uint32_t>(g.by)) {
                if (o != g.player && u8(o + 0x147) != 0 && u32(o + 0x178) != 0 && u32(u32(o + 0x178) + 0xd4) != 0) pose(o);
            }
            g.quest_step();
            seen = play.after(in);
            note(seen);
            g_test_time += 1 / 72.0;
        }
    }
    void point(int h, std::uint32_t o) {  // at his chest
        const Vec3 p = at_of(o) + Vec3{0, 0, 1.25f} - at_of(g.player) - at[h], w = p * (1 / quest::length(p));
        in.hand[h].aim[0] = w.x, in.hand[h].aim[1] = w.y, in.hand[h].aim[2] = w.z;
    }
    void to(int h, Vec3 where, int n) { run(n, h, (where - at[h]) * (72.0f / static_cast<float>(n))); }
    void clear() { std::fill(sounds, sounds + pp::kSounds, 0), splashes = 0, felt[0] = felt[1] = hum[0] = hum[1] = 0; }
};
static void his_reel() {  // 1.0.1 (item 89b): the power "reel"
    const auto far_of = [](Hands& t, int h) { return quest::length(Vec3{ph::view(h).chest[0], ph::view(h).chest[1], ph::view(h).chest[2]} - (at_of(g.player) + t.at[h])) / 100; };
    for (const bool reels : {false, true}) {
        fresh();
        const std::uint32_t c = passer(60, 900);
        Hands t;
        t.in.reels = reels, t.point(1, c), t.run(3), t.in.hand[1].trigger = 1, t.run(35);
        CHECK(ph::held_id(1) == g.id(c) && ph::view(1).stands, "webbed: he stands for half a second");
        t.run(150);
        const float far = far_of(t, 1);
        float near = 9, fast = 0;
        for (int i = 0; i < 72; i++) t.run(1), near = std::min(near, far_of(t, 1)), fast = std::max(fast, ph::view(1).speed);
        if (reels) std::printf("  the reel: %g m off, %g at the nearest, %g m/s at most as he hangs\n", static_cast<double>(far), static_cast<double>(near), static_cast<double>(fast));
        if (!reels) CHECK(ph::view(1).stands && t.play.reeled == 0, "nobody else's web reels: he stands on");
        else CHECK(!ph::view(1).stands && far < 2.2f && far > 0.5f && t.play.reeled >= 1, "the web is kept held: he comes, and hangs before him (%g m)", static_cast<double>(far));
        if (reels) CHECK(near > 0.9f && fast < 2.5f, "... calmly, never into the hand (%g m, %g m/s)", static_cast<double>(near), static_cast<double>(fast));
        t.in.hand[1].trigger = 0, t.run(2);
        CHECK(ph::held_id(1) == 0, "let go: he is let go");
    }
    {  // a fight: past the web tie's second, never while both webs are held (that is the tie's), never without the power
        for (int what = 0; what < 3; what++) {
            fresh();
            const std::uint32_t e = enemy(100, 60, 800);
            Hands t;
            t.in.fight = true, t.in.reels = what != 1, t.point(1, e), t.point(0, e), t.run(3), t.in.hand[1].trigger = 1, t.run(20), t.in.hand[1].tap_held = true;
            if (what == 2) t.in.hand[0].trigger = 1, t.in.hand[0].tap_held = true;
            t.run(70);
            CHECK(ph::holding() == 0, "a second long it is the web shot, and the tie's");
            t.run(110);
            if (what == 0) CHECK(ph::held_id(1) == g.id(e) && far_of(t, 1) < 2.4f, "then he comes (%g m)", static_cast<double>(far_of(t, 1)));
            else CHECK(ph::holding() == 0 && t.play.reeled == 0, what == 1 ? "without the power: never" : "both webs held: the tie's, never a reel");
        }
    }
}
static void his_hands() {
    {  // on the street, no fight: a trigger at a passer-by webs him, a pull brings him, swung, let go: thrown; nothing else in that hand meanwhile
        fresh();
        const std::uint32_t c = passer(60, 900), wall_man = passer(-300, 1500);
        Hands t;
        t.point(1, c), t.run(3);
        CHECK(!t.last.full[1] && ph::holding() == 0, "pointing alone is nothing");
        t.in.hand[1].trigger = 1, t.run(1);
        CHECK(t.last.full[1] && t.last.webbed && ph::held_id(1) == g.id(c) && t.sounds[pp::kShot] == 1, "webbed at the pull of the trigger");
        CHECK(t.seen.strand[1].on && t.seen.strand[1].flown < 0.5f, "the web flies out: %g", t.seen.strand[1].flown);
        t.run(12);
        CHECK(ph::view(1).stands && t.seen.strand[1].flown == 1, "he stands");
        t.clear(), t.run(6, 1, {0, -1.5f, 0});
        CHECK(ph::view(1).stands, "an open hand drawn back at 1.5 m/s: no pull");
        t.run(20), t.to(1, {0.3f, 0.3f, 1.3f}, 20);
        t.run(8, 1, {0, -2.6f, 0.2f});
        CHECK(!ph::view(1).stands && t.sounds[pp::kPulled] == 1 && t.felt[1] > 0.4f, "the pull takes him off his feet (%d, %g)", t.sounds[pp::kPulled], t.felt[1]);
        t.clear(), t.run(60);
        for (int i = 0; i < 100; i++) {
            const float a = 8 * static_cast<float>(i) / 72;
            t.to(1, {0.4f * std::cos(a), 0.4f * std::sin(a), 1.6f}, 1);
        }
        CHECK(t.hum[1] > 0.15f && t.hum[0] == 0, "his weight is in that hand: %g", t.hum[1]);
        t.in.hand[1].trigger = 0, t.run(1);
        CHECK(ph::held_id(1) == 0 && !t.last.full[1] && ph::has(g.id(c)), "let go: he flies");
        t.run(4);
        CHECK(t.seen.strand[1].on && t.seen.strand[1].alpha < 0.9f, "the line falls away");
        t.run(72 * 9);
        CHECK(ph::holding() == 0 && !his(c) && !t.seen.strand[1].on, "back on his feet");
        // a wall before him: the web is the wall's
        s_wall_y = 1200;
        t.at[0] = {-0.3f, 0.3f, 1.3f}, t.point(0, wall_man), t.run(3), t.clear();
        t.in.hand[0].trigger = 1, t.run(2);
        CHECK(!t.last.full[0] && ph::holding() == 0 && t.felt[0] == 0, "nobody behind a wall");
        t.in.hand[0].trigger = 0, s_wall_y = 1e9f, t.run(3);
        // what else has that trigger, a hand that is full, a hand pointing up, the option off
        const std::uint32_t roof = passer(0, 500);
        f32(roof + 0x28) = 900, pose(roof);
        for (int k = 0; k < 4; k++) {
            t.in.hand[0].webs = k != 0, t.in.hand[0].free = k != 1, t.in.yank_on = k != 3;
            t.point(0, k == 2 ? roof : wall_man);
            t.run(3), t.in.hand[0].trigger = 1, t.run(3);
            CHECK(!t.last.full[0] && ph::holding() == 0, "case %d: that trigger is not ours", k);
            t.in.hand[0].trigger = 0, t.run(2);
        }
        t.in.hand[0].webs = t.in.hand[0].free = t.in.yank_on = true;
        // the trigger held as he comes to point at somebody is no shot
        t.in.hand[0].aim[0] = 1, t.in.hand[0].aim[1] = t.in.hand[0].aim[2] = 0, t.in.hand[0].trigger = 1, t.run(5), t.point(0, wall_man), t.run(10);
        CHECK(!t.last.full[0], "a held trigger is no pull");
    }
    {  // in a fight: a tap is the game's; held: nothing till the pull; the grip closed on it, then the pull; a boss: refused, felt, said why
        fresh();
        const std::uint32_t e = enemy(100, 60, 700), boss = enemy(500, -250, 700);
        u32(boss) = g.boss_vt;
        Hands t;
        t.in.fight = true;
        t.point(1, e), t.run(3), t.in.hand[1].trigger = 1, t.run(10);
        CHECK(!t.last.full[1] && ph::holding() == 0, "a tap");
        t.in.hand[1].tap_held = true, t.run(40);
        CHECK(!t.last.full[1] && ph::holding() == 0, "held: the game's own (the wrap)");
        t.run(10, 1, {0, -1.5f, 0});
        CHECK(!t.last.full[1] && ph::holding() == 0, "an open hand drawn back slowly: still the game's own");
        t.to(1, {0.3f, 0.3f, 1.3f}, 30);
        t.run(8, 1, {0, -2.6f, 0});
        CHECK(t.last.full[1] && ph::held_id(1) == g.id(e) && !ph::view(1).stands && ph::view(1).speed > 4, "the pull: he comes (%g)", ph::view(1).speed);
        t.in.hand[1].tap_held = false, t.in.hand[1].grip = 1, t.run(10), t.in.hand[1].trigger = 0, t.run(20);
        CHECK(ph::held_id(1) == g.id(e), "the grip alone holds the line");
        s_wall_y = 1100;
        t.in.strength = 2;
        t.to(1, {0.3f, -0.2f, 1.4f}, 20), t.run(6, 1, {0, 9, 2}), t.in.hand[1].grip = 0, t.run(1);
        CHECK(!t.play.ours(1) && ph::has(g.id(e)), "thrown");
        t.run(72 * 9);
        CHECK(ph::holding() == 0 && g.life(e) < 100, "and hurt: %g", g.life(e));
        t.at[0] = {-0.3f, 0.3f, 1.3f}, t.point(0, boss), t.clear();
        t.in.hand[0].trigger = 1, t.run(3), t.in.hand[0].tap_held = true, t.run(3), t.run(8, 0, {0, -2.6f, 0});
        CHECK(!t.last.full[0] && ph::holding() == 0 && t.felt[0] > 0.1f && std::string(t.play.why) == "a boss", "a boss: %s", t.play.why);
        t.in.hand[0].trigger = 0, t.in.hand[0].tap_held = false, t.run(5);
        // the grip closed after the hold: a line without a pull, he stands
        t.at[0] = {-0.3f, 0.3f, 1.3f};
        const std::uint32_t f = enemy(100, -60, 500);
        t.point(0, f), t.run(3), t.in.hand[0].trigger = 1, t.run(20), t.in.hand[0].tap_held = true, t.run(5), t.in.hand[0].grip = 1, t.run(2);
        CHECK(t.last.full[0] && ph::view(0).stands, "the grip takes the line");
        t.in.hand[0].tap_held = false, t.run(6, 0, {0, -1.6f, 0}), t.run(4, 0, {0, -1.6f, 0});
        CHECK(!ph::view(0).stands, "a closed hand's pull is enough at 1.6 m/s");
    }
    {  // Venom's hand: slowly on him: held; fast: a fist. At the mouth: a bite, once until away again; three to five: whole; life back
        fresh();
        const std::uint32_t e = enemy(100, 40, 60);
        const std::uint32_t part = u32(g.player + 0x164);
        putf(part + 0x30, 200.0f), putf(part + 0x10, 100.0f);
        g.quest = {g.id(e)};
        Hands t;
        t.at[1] = {0.3f, 0.45f, 1.25f};
        t.run(2);
        CHECK(t.felt[1] > 0.1f && !t.last.full[1], "a tick: he is there to take");
        t.run(2, 1, {0, 2.5f, 0}), t.in.hand[1].grip = 1, t.run(1, 1, {0, 2.5f, 0});
        CHECK(!t.last.full[1], "a fast grip is a fist");
        t.in.hand[1].grip = 0, t.at[1] = {0.3f, 0.42f, 1.25f}, t.run(3), t.run(1, 1, {0, 1.3f, 0}), t.in.hand[1].grip = 1, t.run(1, 1, {0, 1.3f, 0});
        CHECK(!t.last.full[1], "so is one at 1.3 m/s");
        t.in.hand[1].grip = 0, t.at[1] = {0.3f, 0.45f, 1.25f}, t.run(3), t.in.hand_on = false, t.in.hand[1].grip = 1, t.run(2);
        CHECK(!t.last.full[1], "nobody without the power");
        t.in.hand[1].grip = 0, t.in.hand_on = true, t.run(3), t.clear(), t.in.hand[1].grip = 1, t.run(1);
        CHECK(t.last.full[1] && t.last.held && ph::view(1).how == ph::kHand && t.sounds[pp::kGrabbed] == 1, "held");
        t.run(20);
        t.in.eat_on = false, t.to(1, {0.0f, 0.12f, 1.55f}, 30), t.run(20);
        CHECK(t.sounds[pp::kChomp] == 0 && g.life(e) > 0, "no bite without the power");
        t.to(1, {0.3f, 0.6f, 1.3f}, 30), t.run(20), t.in.eat_on = true, t.clear();
        int bites = 0;
        for (int k = 0; k < 8 && ph::view(1).how == ph::kHand; k++) {
            t.to(1, {0.0f, 0.12f, 1.55f}, 30), t.run(30);
            CHECK(t.sounds[pp::kChomp] == k + 1, "one bite each time at the mouth (%d of %d)", t.sounds[pp::kChomp], k + 1);
            if (k == 0) CHECK(g.life(e) == 0 && g.kills[g.id(e)] == 1 && t.felt[0] > 0.8f && t.felt[1] > 0.9f && t.splashes >= 1, "the first kills, both hands feel it");
            bites = t.sounds[pp::kChomp];
            if (ph::view(1).how == ph::kHand) t.to(1, {0.3f, 0.75f, 1.3f}, 30), t.run(10);
        }
        CHECK(bites >= 3 && bites <= 5 && t.sounds[pp::kGulp] == 1 && ph::view(1).how == ph::kNone, "eaten whole after %d", bites);
        float life = 0;
        tvr::people::life(part, life);
        CHECK(life > 120 && life <= 200, "it gave him life: %g", life);
        CHECK(t.last.full[1], "the hand is not free before it opens");
        t.in.hand[1].grip = 0, t.run(2);
        CHECK(!t.last.full[1] && g.kills[g.id(e)] == 1, "counted once");
    }
    {  // both hands on one, a menu, a hand lost, thrown by the hand's best speed
        fresh();
        const std::uint32_t c = passer(0, 60);
        Hands t;
        t.at[1] = {0.25f, 0.5f, 1.25f}, t.at[0] = {-0.25f, 0.5f, 1.25f}, t.run(2);
        t.in.hand[1].grip = 1, t.run(10), t.in.hand[0].grip = 1, t.run(2);
        CHECK(ph::held_id(0) == g.id(c) && ph::held_id(1) == 0, "from hand to hand");
        t.in.hand[1].grip = 0, t.run(5);
        CHECK(ph::held_id(0) == g.id(c) && !t.last.full[1], "the first hand opens: he stays in the other");
        t.in.hand[0].valid = false, t.run(30), t.in.hand[0].valid = true, t.run(2);
        CHECK(ph::held_id(0) == g.id(c), "a hand not seen for a moment keeps him");
        t.run(5, 0, {0, 8, 1}), t.run(2, 0, {0, 2, 0}), t.in.hand[0].grip = 0, t.run(1);
        t.run(1);
        CHECK(ph::has(g.id(c)) && f32(c + 0x24) > 0, "thrown");
        const float y = at_of(c).y;
        t.run(20);
        CHECK((at_of(c).y - y) / (20 / 72.0f) > 6.0f, "with the best of its speed: %g m/s", (at_of(c).y - y) / (20 / 72.0f));
        t.run(72 * 9);
        const std::uint32_t d = passer(0, 60);
        t.at[1] = {0.25f, 0.5f, 1.25f}, t.run(2), t.in.hand[1].grip = 1, t.run(5);
        CHECK(ph::held_id(1) == g.id(d), "another");
        t.in.may = false, t.run(5);
        CHECK(ph::held_id(1) == 0 && t.last.full[1], "a menu: he is let go, the hand still closed");
        t.in.hand[1].grip = 0, t.in.may = true, t.run(72 * 8);
        CHECK(!t.last.full[1] && ph::holding() == 0 && !his(d), "all as before");
    }
}

static int s_shown = 0;
static tvr::bites::Drawn s_drawn[tvr::bites::kBodies];
static void shown(const tvr::bites::Drawn* d, int n, float) { s_shown = n, std::copy(d, d + n, s_drawn); }

// Session 96: what a second reader looked for (each fails without its mending).
static void second_reading() {
    {  // freed between the look and the pull, his memory still like him; one the game keeps still
        fresh();
        const std::uint32_t e = enemy(100, 0, 300), waits = enemy(100, 60, 300);
        const ph::Near n = ph::who(g.id(e));
        const float w[3] = {0, 40, 130};
        g.by.erase(g.id(e)), g.rebuild();
        CHECK(n.why == ph::kOk && ph::take(1, n, ph::kLine, w) == ph::kGone && !his(e), "a freed one is not touched");
        u8(waits + 0x147) = 0;
        CHECK(take(1, waits, ph::kLine) == ph::kStory, "one the game keeps still is not taken (nor woken)");
        u8(waits + 0x147) = 1;
        CHECK(take(1, waits, ph::kHand) == ph::kOk, "awake: he is");
        frames(10), hand(1, {0.3f, 0.5f, 1.6f}, {0, 3, 4}), frames(1), ph::let_go(1, 1, false), frames(4);
        CHECK(ph::has(g.id(waits)) && take(0, waits, ph::kHand) == ph::kOk, "ours in the air: caught, still as he is");
    }
    {  // over one who lies: nobody stands there
        fresh();
        const std::uint32_t e = enemy(500, 0, 60), lies = enemy(100, 0, 400), dead = enemy(100, 0, 550);
        u32(lies + 0x2fc) = 2, u8(dead + 0x280) = 1;
        take(1, e, ph::kHand), frames(20), hand(1, {0, 0.5f, 1.6f}, {0, 9, 2}), frames(1), ph::let_go(1, 1, false);
        for (int i = 0; i < 72 * 9 && ph::holding() > 0; i++) frames(1);
        CHECK(count(ph::kPerson) == 0 && g.life(lies) == 100 && at_of(e).y > 5, "thrown over them: %d met, %g m", count(ph::kPerson), at_of(e).y);
    }
    float flew[2] = {0, 0};
    for (int k = 0; k < 2; k++) {  // the player's own speed is in a throw, whatever the headset's rate
        fresh();
        s_dt = k == 0 ? 1 / 72.0 : 1 / 120.0;
        const std::uint32_t e = enemy(500, 0, 60);
        const auto run = [&](int n) { for (int i = 0; i < n; i++) f32(g.player + 0x24) += static_cast<float>(1000 * s_dt), frames(1); };
        take(1, e, ph::kHand), hand(1, {0.3f, 0.5f, 1.8f}, {0, 1, 1}), run(k == 0 ? 72 : 120);
        ph::let_go(1, 1, false), run(1);
        const float y = at_of(e).y;
        run(k == 0 ? 18 : 30);
        flew[k] = (at_of(e).y - y) * 4;
        s_dt = 1 / 72.0;
    }
    CHECK(flew[0] > 7 && std::fabs(flew[0] - flew[1]) < 0.07f * flew[0], "thrown on the run at 72 and at 120 Hz: %g and %g m/s", flew[0], flew[1]);
    {  // a hand out of sight for good lets go of him, softly; the game without the headset's frames too
        fresh();
        const std::uint32_t c = passer(0, 60);
        Hands t;
        t.at[1] = {0.25f, 0.5f, 1.25f}, t.run(2), t.in.hand[1].grip = 1, t.run(10);
        CHECK(ph::held_id(1) == g.id(c), "held");
        t.in.hand[1].valid = false, t.run(40);
        CHECK(ph::held_id(1) == g.id(c), "half a second out of sight: he keeps him");
        t.run(40);
        CHECK(ph::held_id(1) == 0 && t.last.full[1], "a second: let go; the closed hand waits");
        t.run(72 * 8), t.in.hand[1].valid = true, t.in.hand[1].grip = 0, t.run(3);
        CHECK(ph::holding() == 0 && !his(c) && !t.last.full[1], "he stands, the hand is free");
        take(1, c, ph::kHand), frames(10);
        CHECK(his(c), "again");
        for (int i = 0; i < 72 * 9; i++) eh::step(), ph::step(), g_test_time += 1 / 72.0;
        CHECK(ph::holding() == 0 && !his(c), "no frame of the headset comes any more: he is given back");
    }
    {  // whatever is no mission's clean-up takes him at once, and nothing is written to him after it
        fresh();
        const std::uint32_t e = enemy(100, 30, 60), c = passer(-30, 60);
        take(1, e, ph::kHand), take(0, c, ph::kHand), frames(5);
        std::uint32_t r[16] = {g.objects, static_cast<std::uint32_t>(g.id(e))};
        r[14] = 0x41958c + kB;
        CHECK(!ph::remove_hook(reinterpret_cast<tvr::Cpu&>(r)) && ph::held_id(1) == 0 && ph::holding() == 1, "a level's end takes an enemy out of the hand");
        r[1] = static_cast<std::uint32_t>(g.id(c)), r[14] = 0x471a70 + kB;
        CHECK(!ph::remove_hook(reinterpret_cast<tvr::Cpu&>(r)) && ph::holding() == 0, "... and a passer-by");
        g.by.erase(g.id(e)), g.rebuild(), std::memset(g_mem_at + e, 0xcd, 0x600);
        frames(5);
        CHECK(u8(e + 0x147) == 0xcd && count(ph::kLost) == 2, "both hands are told, his old memory is left alone");
    }
    {  // bitten, but a script keeps him alive from that moment: a mission may wait for him: back, whole, where he was; not 400 m under the street
        fresh();
        const std::uint32_t e = enemy(100, 30, 60);
        const Vec3 was = at_of(e);
        take(1, e, ph::kHand), frames(5), u8(e + 0x3ec) = 1;
        CHECK(ph::bite(1, ph::view(1).head).ok, "bitten");
        frames(5), ph::let_go(1, 1, false);
        for (int i = 0; i < 72 * 30 && ph::holding() > 0; i++) frames(1);
        CHECK(ph::holding() == 0 && !his(e) && g.life(e) == 100 && g.kills[g.id(e)] == 0 && quest::length(at_of(e) - was) < 0.1f, "alive where he was: %g m off", quest::length(at_of(e) - was));
        CHECK((u32(e + 0x14c) & 0xc0) == 0xc0 && (u32(e + 0x2fc) & 2) == 0 && s_shown == 0, "a foe like any other again");
    }
    {  // a bitten passer-by: out of the city's circle (its despawner looks at the level distance alone), toward its middle
        fresh();
        u32(g.city + 0xe8) = 6000;
        f32(g.player + 0x20) = 50000, frames(2);
        const std::uint32_t c = passer(50030, 60);
        take(1, c, ph::kHand), frames(5), ph::bite(1, ph::view(1).head), ph::let_go(1, 1, true);
        for (int i = 0; i < 72 * 16 && ph::holding() > 0; i++) frames(1);
        const float far = std::hypot(f32(c + 0x20) - f32(g.player + 0x20), f32(c + 0x24) - f32(g.player + 0x24));
        CHECK(!his(c) && at_of(c).z < -100 && far > 1.75f * 6000 && f32(c + 0x20) < 50000, "the city takes him back: %g units off", far);
    }
    {  // his turn to attack goes to the others while he is held; one who has none: no call
        fresh();
        const std::uint32_t e = enemy(100, 30, 60), f = enemy(100, -30, 60), list = g.make(0x100), ids = g.make(0x40);
        u32(g.player + 0x27c) = list, u32(list) = ids, u32(list + 4) = ids + 8, u32(ids) = 4711, u32(ids + 4) = static_cast<std::uint32_t>(g.id(e));
        take(1, e, ph::kLine), take(0, f, ph::kLine), frames(5);
        CHECK(u32(list + 4) == ids + 4 && u32(ids) == 4711 && std::count(g.calls.begin(), g.calls.end(), "27dac4") == 1, "his turn is free, the other one's stays");
    }
    {  // a load: what is bitten is not drawn into the next level
        fresh();
        const std::uint32_t e = enemy(100, 30, 60);
        take(1, e, ph::kHand), frames(5), ph::bite(1, ph::view(1).head), frames(3);
        CHECK(s_shown == 1, "drawn");
        u32(0x134f4b0 + kB) = 0, frames(1);
        CHECK(s_shown == 0, "no player: nobody bitten");
        u32(0x134f4b0 + kB) = g.player;
    }
    {  // one pull is one pull: a hand that speeds up over half a metre: one sound, one tug; he comes as fast as its fastest. A second one is a second one
        fresh();
        const std::uint32_t c = passer(0, 1000);
        Hands t;
        t.point(1, c), t.run(3), t.in.hand[1].trigger = 1, t.run(20);
        CHECK(ph::held_id(1) == g.id(c) && t.sounds[pp::kPulled] == 0, "webbed");
        for (int i = 0; i < 14; i++) t.run(1, 1, {0, -(1.9f + 0.25f * static_cast<float>(i)), 0});
        CHECK(t.sounds[pp::kPulled] == 1 && ph::view(1).speed > 10.5f, "one pull: %d sounds, he comes at %g m/s", t.sounds[pp::kPulled], ph::view(1).speed);
        t.run(8), t.run(8, 1, {0, 2.0f, 0}), t.run(8, 1, {0, -3.0f, 0});
        CHECK(t.sounds[pp::kPulled] == 2, "the next: %d", t.sounds[pp::kPulled]);
    }
    {  // shot and pulled in one go: the pull is over before the web is on him, and he comes as it gets there
        fresh();
        const std::uint32_t c = passer(0, 1700);
        Hands t;
        t.point(1, c), t.run(3), t.in.hand[1].trigger = 1, t.run(2), t.run(8, 1, {0, -3.5f, 0});
        CHECK(ph::held_id(1) == g.id(c) && t.sounds[pp::kPulled] == 0 && ph::view(1).stands, "the web is on its way (%d held, %d pulls, stands %d)", ph::held_id(1), t.sounds[pp::kPulled], ph::view(1).stands);
        t.run(20);
        CHECK(t.sounds[pp::kPulled] == 1 && !ph::view(1).stands && ph::view(1).speed > 6, "he comes: %d, %g m/s", t.sounds[pp::kPulled], ph::view(1).speed);
    }
    {  // an animation that is not as read: nothing of it is called
        fresh();
        const std::uint32_t e = enemy(100, 30, 60);
        const int wrong = g.wrong_calls;
        u32(u32(u32(e + 0x168)) + 0x10) = 0x1234, u32(u32(u32(e + 0x168)) + 0x20) = 0;
        take(1, e, ph::kHand), frames(20), ph::let_go(1, 1, true), frames(72 * 6);
        CHECK(g.wrong_calls == wrong && ph::holding() == 0, "no call of 0x1234");
    }
}

static std::uint32_t poor_call(std::uint32_t fn, const std::uint32_t* a, unsigned long n) { return fn == 0x1a63ac + kB ? 0 : cpu_call(fn, a, n); }

// Rule 88: what happened to a body, and what the game answered, is read from the log alone.
static void bodies_log_tells() {
    const auto told = [](std::initializer_list<const char*> parts) {
        for (const std::string& s : tvr::g_said) {
            if (std::all_of(parts.begin(), parts.end(), [&](const char* p) { return s.find(p) != std::string::npos; })) return true;
        }
        std::printf("no line with \"%s\" in\n", *parts.begin());
        for (const std::string& s : tvr::g_said) std::printf("    %s\n", s.c_str());
        return false;
    };
    {  // whom he may not take: which condition, with its numbers; ten tries in a blink: one line, ten counted
        fresh();
        tvr::g_said.clear(), ph::take_stats();
        const std::uint32_t kept = enemy(70, 0, 400);
        put(u32(kept + 0x164) + 0x70, 10);
        for (int i = 0; i < 10; i++) take(0, kept, ph::kLine);
        CHECK(told({"the left hand does not take enemy", "4.0 m off", "(life 70, least 10 or 0%"}) && tvr::g_said.size() == 1 && ph::take_stats().no[ph::kNeeded] == 10, "refused (%d lines)",
              static_cast<int>(tvr::g_said.size()));
    }
    {  // thrown into another and at a wall
        fresh();
        tvr::g_said.clear(), ph::take_stats(), eh::take_stats();
        const std::uint32_t e = enemy(60, 30, 60), other = enemy(100, 0, 520);
        g.quest = {g.id(e), g.id(other)};
        take(1, e, ph::kHand), frames(40);
        s_wall_y = 700, hand(1, {0.3f, 0.5f, 1.6f}, {-0.6f, 11, 1.5f}), frames(1), ph::let_go(1, 2, false);
        for (int i = 0; i < 72 * 8 && ph::has(g.id(e)); i++) frames(1);
        CHECK(told({"the right hand throws", "in the hand till now: the hand 1", "strength 2.00: he goes at "}), "the throw");
        CHECK(told({"runs into enemy", "m from his middle: worth", "punches"}) && told({"hits a wall at", "its way out 0.00 -1.00"}), "whom and what he met");
        CHECK(told({"1.0.1 hurt: ", "health 60.0 -> ", "by the game (of 60; by strength, asked ", "reaction ", "ms after it was asked"}), "the call and the game's answer");
        CHECK(told({"1.0.1 defeat: ", "counted by the game, 1 left"}), "counted, how many are left");
        CHECK(told({"is over after", "hit 1 walls", "2 people, hardest", "life 60 -> 0 of 60, dead"}) && told({"jumps over 25 cm: 0, worst", "12 of 12 joints known"}), "the whole of it");
        const ph::Stats s = ph::take_stats();
        const eh::Stats h = eh::take_stats();
        CHECK(s.taken == 1 && s.by_hand == 1 && s.thrown == 1 && s.bowled == 2 && s.back == 1 && s.odd == 0 && s.jumps == 0 && s.gaps > 30 && s.gap_most < 0.5f && s.steps > 40 && s.calls > 0,
              "counted for the 10 s: taken %ld, by the hand %ld, thrown %ld, hit %ld, back %ld, wrong %ld, jumps %ld", s.taken, s.by_hand, s.thrown, s.bowled, s.back, s.odd, s.jumps);
        CHECK(h.blows >= 2 && h.ended == 1 && h.took >= 60 && h.odd == 0, "the damage: %ld blows, %g", h.blows, h.took);
    }
    {  // off the hand and torn away: seen as numbers
        fresh();
        const std::uint32_t e = enemy(60, 30, 60);
        take(1, e, ph::kHand), frames(40), ph::take_stats();
        frames(30);
        const float still = ph::take_stats().gap_most;
        for (int i = 0; i < 20; i++) hand(1, {0.3f, 0.5f, i & 1 ? 1.0f : 1.6f}), frames(1);
        const float shaken = ph::take_stats().gap_most;
        for (int i = 0; i < 20; i++) f32(g.player + 0x24) += i & 1 ? 25.0f : 5.0f, frames(1);  // (the player goes on by jerks: the step cannot know)
        const float torn = ph::take_stats().gap_most;
        CHECK(still < 0.01f && shaken < 0.01f && torn > 0.10f && torn < 0.30f, "drawn off the palm: %g m held still, %g with a hand that leaps 60 cm a frame, %g on a player who goes by jerks", still, shaken, torn);
    }
    {  // who is gone without a word, and by whom
        fresh();
        tvr::g_said.clear();
        const std::uint32_t e = enemy(80, 30, 60), f = enemy(80, -30, 60);
        const int id = g.id(e);
        take(1, e, ph::kHand), take(0, f, ph::kHand), frames(5), ph::take_stats(), g.remove(id), frames(3);
        const long odd = ph::take_stats().odd;
        CHECK(told({"WRONG: enemy", "is no longer there, in the hand after 0."}) && told({"is over after", "the game took him away without a word"}) && odd == 1, "gone (%ld)", odd);
        std::uint32_t r[16] = {g.objects, static_cast<std::uint32_t>(g.id(f))};
        r[14] = 0x41958c + kB;
        ph::remove_hook(reinterpret_cast<tvr::Cpu&>(r));
        CHECK(told({"the game takes enemy", "asked from 0x41958c"}), "by whom");
    }
    {  // a blow the game does not take; one that may not be asked
        fresh();
        tvr::g_said.clear(), eh::take_stats();
        const std::uint32_t e = enemy(80, 0, 300);
        u8(e + 0x3ec) = 1;
        eh::hurt(g.id(e), eh::kThrown, 1), frames(3);
        const eh::Stats h = eh::take_stats();
        CHECK(told({"refused: ", "health 80.0, beaten 0, untouchable 1"}) && h.blows == 0 && std::accumulate(h.no, h.no + eh::kNos, 0L) == 1, "refused, with his numbers");
    }
    {  // in a fight: how long the trigger was held, how fast the pull; a hand that hardly moved tells nothing
        fresh();
        tvr::g_said.clear();
        const std::uint32_t e = enemy(80, 0, 600);
        Hands t;
        t.in.fight = true, t.point(1, e), t.run(3), t.in.hand[1].trigger = 1, t.run(8), t.in.hand[1].tap_held = true, t.run(12);
        t.run(8, 1, {0, -0.7f, 0}), t.run(8);
        CHECK(told({"near miss, right hand, the pull", "it got to 0.7 m/s over 8 cm (1.8 m/s over 12 cm take him"}) && ph::holding() == 0, "a pull too soft");
        t.run(9, 1, {0, -3.0f, 0});
        CHECK(told({"the right hand takes enemy", "the trigger held 0.", "pulled at 3.0 m/s"}), "one that takes him");
        const std::size_t n = tvr::g_said.size();
        t.run(72 * 3);
        CHECK(tvr::g_said.size() <= n + 4, "on the line for three seconds: the street he is dragged over, no line a frame (%d)", static_cast<int>(tvr::g_said.size() - n));
    }
    {  // 1.0.1 (item 82): a shot, and who takes fright at it
        fresh();
        tvr::g_said.clear();
        const auto asks = [&](std::uint32_t o, std::uint32_t what) {
            std::uint32_t r[16] = {o, 0, what};
            r[14] = 0x300b78 + kB;
            const bool ours = ph::fright_hook(reinterpret_cast<tvr::Cpu&>(r));
            return ours ? static_cast<int>(r[0]) : -1;
        };
        const std::uint32_t near = passer(300, 900), far = passer(300, 6000), held = passer(60, 60), e = enemy(100, 0, 900), hostage = g.person(g.civ_vt, 0, 100, 900, 0);
        CHECK(take(1, held, ph::kHand) == ph::kOk, "one in his hand");
        frames(3);
        const float me[3] = {f32(g.player + 0x20), f32(g.player + 0x24), f32(g.player + 0x28)}, wall[3] = {f32(far + 0x20) + 300, f32(far + 0x24), f32(far + 0x28)};
        CHECK(asks(near, 0x1d8) == -1, "no shot: the game's own answer");
        CHECK(ph::frighten(me, nullptr, "a test") == 1, "the one near him alone");
        CHECK(asks(near, 0x1d8) == 1 && asks(near, 0x1d7) == -1 && asks(far, 0x1d8) == -1 && asks(held, 0x1d8) == -1 && asks(e, 0x1d8) == -1 && asks(hostage, 0x1d8) == -1,
              "he fears; his other questions, the far one, the one in the hand, an enemy, a mission's own: the game's");
        CHECK(ph::frighten(me, wall, "a test") == 2 && asks(far, 0x1d8) == 1, "where it hits, too");
        frames(72 * 5);
        CHECK(asks(near, 0x1d8) == 1 && told({"1.0.1 fright: a test:", "2 passers-by near it"}) && told({"fright: in the 2 s after it", "asked and were told yes"}), "5 s later still, and told");
        frames(72 * 6);
        CHECK(asks(near, 0x1d8) == -1 && asks(far, 0x1d8) == -1, "11 s later they are calm");
        ph::frighten(me, nullptr, "a test");
        u32(near + 0x18) += 1000;  // (the game gave his place to another)
        CHECK(asks(near, 0x1d8) == -1, "another in his place is not frightened");
        u32(near + 0x18) -= 1000;
        const float bad[3] = {NAN, 0, 0};
        CHECK(ph::frighten(bad, nullptr, "a test") == 0 && ph::frighten(nullptr, nullptr, "a test") == 0, "no place, no fright");
    }
}

int main(int argc, char** argv) {
    g.open();
    g_host.cpu_call = &cpu_call;
    g_more = &more;
    ph::show_bites_by(&shown);
    const auto log_now = [&] { if (argc > 1) for (const auto& s : tvr::g_said) std::printf("  %s\n", s.c_str()); tvr::g_said.clear(); };
    if (argc > 1 && std::string(argv[1]) == "poor") {  // no memory of the game's for it, with somebody in each hand: both are the game's again
        fresh();
        g_host.cpu_call = &poor_call;
        const std::uint32_t e = enemy(100, 30, 60), f = enemy(100, -30, 60);
        CHECK(take(1, e, ph::kHand) == ph::kOk && take(0, f, ph::kHand) == ph::kOk, "two taken");
        frames(3);
        CHECK(!his(e) && !his(f) && (u32(e + 0x14c) & u32(f + 0x14c) & 0xc0) == 0xc0 && ph::holding() == 0, "neither stays frozen");
        std::printf("people_hold_game (poor): %d checks, %d failed\n", g_all, g_bad);
        return g_bad != 0;
    }
    if (argc > 1 && std::string(argv[1]) == "crashed") {
        tvr::crash::s_last = tvr::crash::kPhasePeopleCall;
        fresh();
        const std::uint32_t e = enemy(100, 0, 200);
        CHECK(take(1, e, ph::kLine) == ph::kNoCalls && !his(e), "after a crash in it nobody is taken");
        frames(5);
        CHECK(g.calls.empty(), "... and nothing called");
        std::printf("people_hold_game (crashed): %d checks, %d failed\n", g_all, g_bad);
        return g_bad != 0;
    }
    bodies_log_tells();  // (first: most lines come a few hundred times a run at most)
    {  // who may be taken, who not, each with its reason
        fresh();
        const std::uint32_t e = enemy(100, 0, 600), boss = enemy(100, 300, 0), story = enemy(100, 400, 0), kept = enemy(100, 500, 0), dead = enemy(100, 600, 0), flier = enemy(100, 700, 0),
                            far = enemy(100, 0, 3500), hostage = g.person(g.civ_vt, 0, 100, 900, 0);
        u32(boss) = g.boss_vt, u32(story) = g.story_vt, put(u32(kept + 0x164) + 0x70, 10), u8(dead + 0x280) = 1, u8(flier + 0x31c) = 1;
        const std::uint32_t c = passer(100, 200);
        CHECK(take(0, boss, ph::kLine) == ph::kBoss && take(0, story, ph::kLine) == ph::kStory && take(0, kept, ph::kHand) == ph::kNeeded &&
              take(0, dead, ph::kLine) == ph::kDown && take(0, flier, ph::kLine) == ph::kFlier && take(0, far, ph::kLine) == ph::kTooFar, "refusals");
        CHECK(ph::who(g.id(hostage)).why == ph::kStory, "a mission's own passer-by is none of the city's: never");
        CHECK(ph::who(9999).why == ph::kNobody && ph::holding() == 0, "nobody");
        s_may = false, frames(1);
        CHECK(take(0, e, ph::kLine) == ph::kInScene, "nothing in a scene");
        s_may = true, frames(1);
        CHECK(!his(e) && take(0, e, ph::kLine) == ph::kOk && his(e) && ph::held_id(0) == g.id(e), "taken");
        CHECK(take(0, c, ph::kLine) == ph::kHandBusy && take(1, e, ph::kLine) == ph::kHandBusy, "one a hand, one hand each");
        CHECK(take(1, c, ph::kHand) == ph::kOk && ph::holding() == 2, "two hands, two people");
        CHECK((u32(e + 0x14c) & 0xc0) == 0, "no target while he is held");
        // the nearest of the line and of the palm
        frames(3);
        ph::let_go(0, 1, true), ph::let_go(1, 1, true), frames(72 * 6);
        const float a[3] = {0, 0, 130}, b[3] = {0, 1500, 130};
        const std::uint32_t mid = enemy(100, 20, 400), behind = enemy(100, 0, 900);
        CHECK(ph::on_line(a, b, 0.4f).id == g.id(mid), "the line meets the first");
        const float side[3] = {900, 0, 130}, near_him[3] = {250, 0, 130};
        CHECK(ph::on_line(near_him, side, 0.4f).why == ph::kBoss || ph::on_line(near_him, side, 0.4f).why == ph::kStory, "... and names what may not be taken");
        float palm[3];
        palm_at(palm, behind, {0.25f, 0, 1.3f});
        CHECK(ph::nearest(palm, 0.12f).id == g.id(behind) && ph::nearest(palm, 0.12f).why == ph::kOk, "a palm on him");
        palm_at(palm, behind, {0.6f, 0, 1.3f});
        CHECK(ph::nearest(palm, 0.12f).id == 0, "a palm beside him");
    }
    {  // on the web: he stands till the pull; let go before it: never moved
        fresh();
        const std::uint32_t e = enemy(100, 0, 700);
        u32(e + 0x14c) = 0x43;  // (only one of the two target bits was on)
        CHECK(take(1, e, ph::kLine) == ph::kOk, "taken");
        frames(30);
        CHECK(quest::length(at_of(e) - Vec3{0, 7, 0}) < 0.02f && ph::view(1).stands && ph::view(1).how == ph::kLine, "he stands");
        ph::let_go(1, 1, false), frames(3);
        CHECK(!his(e) && u32(e + 0x14c) == 0x43 && ph::holding() == 0 && g.life(e) > 95 && count(ph::kBack) == 1, "back as he was (%x)", u32(e + 0x14c));
        CHECK(g.clip[u32(e + 0x168)].name == "combat_hurt_new_01" && g.reactions[g.id(e)] == 16, "no blow of his goes on while he is held; the game's web flinch gives him back (%d)",
              g.reactions[g.id(e)]);
        // the yank: he comes; the slider and the pull say how fast; the same line swung; thrown at a wall: hurt by the game, counted once
        s_events.clear();
        CHECK(take(1, e, ph::kLine) == ph::kOk, "again");
        frames(2);
        ph::yank(1, 3.0f, 1.0f);
        CHECK(ph::view(1).speed > 7 && !ph::view(1).stands && count(ph::kOffFeet) == 0, "yanked at %g", ph::view(1).speed);
        frames(1);
        CHECK(count(ph::kOffFeet) == 1, "told");
        float nearest = 99;
        for (int i = 0; i < 100; i++) frames(1), nearest = std::min(nearest, ph::view(1).far);
        CHECK(nearest < 3.0f && nearest > 0.6f, "he comes near: %g", nearest);
        float most = 0, pull = 0;
        Vec3 was{0.3f, 0.4f, 1.6f};
        for (int i = 0; i < 72 * 4; i++) {
            const float a = 7 * static_cast<float>(i) / 72;
            const Vec3 h{0.45f * std::cos(a), 0.45f * std::sin(a), 1.7f};
            hand(1, h, (h - was) * 72.0f), was = h;
            frames(1);
            most = std::max(most, ph::view(1).speed), pull = std::max(pull, ph::view(1).pull);
        }
        CHECK(most > 3.5f && pull > 9 && his(e), "swung round: %g m/s, %g", most, pull);
        CHECK(g.clip[u32(e + 0x168)].name == "combat_hurt_new_04", "his clip in the air: %s", g.clip[u32(e + 0x168)].name.c_str());
        const Vec3 v{0, 9, 2};
        hand(1, {0.3f, 0.4f, 1.6f}, v);
        ph::let_go(1, 2, false);
        CHECK(ph::held_id(1) == 0 && ph::has(g.id(e)), "thrown");
        for (int i = 0; i < 72 * 8 && ph::has(g.id(e)); i++) frames(1);
        CHECK(!his(e) && !ph::has(g.id(e)) && g.life(e) < 100 && g.life(e) > 0 && g.reactions[g.id(e)] == 8, "the game's own fall ends it: life %g, reaction %d", g.life(e), g.reactions[g.id(e)]);
        CHECK(std::fabs(f32(e + 0x1b0) - 1) < 1e-3f && std::fabs(at_of(e).z) < 0.05f, "upright axes on the ground: up %g, z %g", f32(e + 0x1b0), at_of(e).z);
        CHECK(u32(e + 0x14c) == 0x43, "his target bits as they were");
    }
    {  // in the hand: with weight; the hand takes him along as the player moves; thrown at a wall, hard: beaten, counted once, given back lying
        fresh();
        const std::uint32_t e = enemy(60, 30, 60), other = enemy(100, 0, 520);
        g.quest = {g.id(e), g.id(other)};
        CHECK(take(1, e, ph::kHand) == ph::kOk, "in the hand");
        for (int i = 0; i < 150; i++) hand(1, {0.3f, 0.5f, std::min(2.0f, 1.3f + 0.01f * static_cast<float>(i))}, {0, 0, 0}), f32(g.player + 0x20) += 5, frames(1);
        const ph::View w = ph::view(1);
        CHECK(w.how == ph::kHand && w.far < 1.1f, "at the hand: %g", w.far);
        CHECK(std::fabs(at_of(e).x - (f32(g.player + 0x20) + 30) * 0.01f) < 1.0f, "along with the player");
        CHECK(g.clip[u32(e + 0x168)].name == "combat_hurt_new_01" && g.clip[u32(e + 0x168)].loop, "he struggles");
        f32(g.player + 0x20) = 0, frames(2), f32(g.player + 0x20) = 0;
        s_wall_y = 700;
        hand(1, {0.3f, 0.5f, 1.6f}, {-0.6f, 11, 1.5f}), frames(1);
        ph::let_go(1, 2, false);
        for (int i = 0; i < 72 * 8 && ph::has(g.id(e)); i++) frames(1);
        CHECK(count(ph::kPerson) >= 1 && g.reactions[g.id(other)] == 23, "he knocks the other one down (%d)", g.reactions[g.id(other)]);
        CHECK(g.life(e) == 0 && g.kills[g.id(e)] == 1 && u8(e + 0x280) == 1 && !his(e), "beaten by the wall: life %g, counted %d", g.life(e), g.kills[g.id(e)]);
        CHECK((u32(e + 0x2fc) & 2) != 0 && g.clip[u32(e + 0x168)].name == "combat_hurt_liedown_loop", "given back lying");
        CHECK(g.quest_ended == 0 && at_of(e).y < 7.0f, "the other one is still up; never through the wall");
        log_now();
    }
    {  // a passer-by: taken, thrown, bowls another over; both stand up again, no life to take, counted nowhere
        fresh();
        const std::uint32_t c = passer(30, 60), d = passer(30, 420);
        CHECK(take(1, c, ph::kHand) == ph::kOk, "a passer-by");
        frames(40);
        CHECK(g.clip[u32(c + 0x168)].name == "escape_loop", "he kicks");
        hand(1, {0.3f, 0.5f, 1.3f}, {0, 8, 1}), frames(1), ph::let_go(1, 1, false);
        for (int i = 0; i < 72 * 14 && ph::holding() > 0; i++) frames(1);
        CHECK(ph::holding() == 0 && !his(c) && !his(d) && count(ph::kPerson) == 1, "both back (%d), one bowled over", ph::holding());
        CHECK(std::fabs(f32(c + 0x1b0) - 1) < 1e-3f && std::fabs(f32(d + 0x1b0) - 1) < 1e-3f && std::fabs(at_of(c).z) < 0.06f, "on their feet: %g", at_of(c).z);
        CHECK(g.blows == 0 && g.combo == 0, "no blow for a passer-by");
    }
    {  // THE BITES. An enemy of a crime: the first ends him and counts once; three to five and he is gone; the crime ends while he is held
        fresh();
        const std::uint32_t e = enemy(300, 30, 60);
        const int id = g.id(e);
        g.quest = {id};
        CHECK(take(1, e, ph::kHand) == ph::kOk, "taken");
        frames(20);
        const auto bite = [&](Vec3 local) {
            const Vec3 face{f32(e + 0x19c), f32(e + 0x1a0), f32(e + 0x1a4)}, up{f32(e + 0x1a8), f32(e + 0x1ac), f32(e + 0x1b0)}, side = tvr::people_motion::cross(face, up);
            const Vec3 m = (at_of(e) + side * local.x + face * local.y + up * local.z) * 100.0f;
            const float w[3] = {m.x, m.y, m.z};
            return ph::bite(1, w);
        };
        CHECK(!bite({0, 1.5f, 1.4f}).ok && g.life(e) == 300, "a bite in the air");
        ph::Bitten b = bite({-0.45f, 0.1f, 1.25f});
        CHECK(b.ok && b.first && b.bites == 1 && !b.whole, "the first bite, his arm");
        frames(2);
        CHECK(g.life(e) == 0 && g.kills[id] == 1 && g.quest_ended == 1 && his(e), "it kills, counts at once, he stays in the hand");
        CHECK(s_shown == 1 && s_drawn[0].n == 10 * 1 + 0 && s_drawn[0].id == id, "drawn without it (%d, %d numbers)", s_shown, s_drawn[0].n);
        {  // the crime's end takes him away: not while he is held
            std::uint32_t r[16] = {g.objects, static_cast<std::uint32_t>(id)};
            r[14] = 0x471a70 + kB;
            CHECK(ph::remove_hook(reinterpret_cast<tvr::Cpu&>(r)), "the mission's clean-up waits");
            r[1] = 4711;
            CHECK(!ph::remove_hook(reinterpret_cast<tvr::Cpu&>(r)), "... of him alone");
        }
        frames(30);
        CHECK(g.by.count(id) == 1 && ph::view(1).how == ph::kHand && ph::view(1).dead, "still there");
        const Vec3 where = at_of(e);
        b = bite({0, 0.1f, 1.62f});
        CHECK(b.ok && !b.first && !b.whole, "the head");
        CHECK(quest::length(at_of(e) - where) < 0.3f, "in place");
        bite({0, 0.2f, 1.1f});
        b = bite({0, 0.2f, 1.25f});
        CHECK(b.ok && b.whole && b.bites == 4, "gone after four (%d)", b.bites);
        frames(5);
        CHECK(ph::held_id(1) == 0 && g.kills[id] == 1 && g.blows == 1, "the other bites count nothing");
        for (int i = 0; i < 72 * 8 && ph::holding() > 0; i++) frames(1);
        CHECK(g.by.count(id) == 0 && g.removed[id] == 1, "and now the mission's clean-up goes on (%d)", g.removed[id]);
        CHECK(said("1.0.1 defeat: bitten, counted by the game, 0 left"), "the log says so");
        CHECK(s_shown == 0, "nothing bitten is drawn any more");
        log_now();
    }
    {  // bitten once and thrown away; not bitten and let go = alive; a passer-by eaten counts nowhere
        fresh();
        const std::uint32_t e = enemy(80, 30, 60), f = enemy(80, -30, 60), c = passer(30, -60);
        take(1, e, ph::kHand), take(0, f, ph::kHand), frames(10);
        float m[3];
        palm_at(m, e, {0, 0, 0});
        const ph::View v = ph::view(1);
        CHECK(ph::bite(1, v.head).ok, "bitten");
        ph::let_go(1, 1, false), ph::let_go(0, 1, true);
        frames(4);
        CHECK(s_shown == 1, "the rest is thrown without the bitten piece");
        for (int i = 0; i < 72 * 16 && ph::holding() > 0; i++) frames(1);
        CHECK(g.kills[g.id(e)] == 1 && !his(e) && at_of(e).z < -100, "the rest of him is never seen whole again (%g)", at_of(e).z);
        CHECK(g.life(f) > 60 && u8(f + 0x280) == 0 && !his(f), "let go unbitten: alive (%g)", g.life(f));
        take(1, c, ph::kHand), frames(10);
        const int blows = g.blows;
        for (int i = 0; i < 5; i++) ph::bite(1, i == 0 ? ph::view(1).head : ph::view(1).chest), frames(3);
        CHECK(g.blows == blows, "no blow for a passer-by");
        for (int i = 0; i < 72 * 16 && ph::holding() > 0; i++) frames(1);
        CHECK(!his(c) && at_of(c).z < -30, "the city takes him back (%g)", at_of(c).z);
    }
    {  // rule 85, 6: a bite asked for as a scene begins is given after it; a scene lets go; a load forgets; the game takes him: gone
        fresh();
        std::uint32_t e = enemy(80, 30, 60);
        const std::uint32_t c = passer(-30, 60);
        take(1, e, ph::kHand), take(0, c, ph::kLine), frames(10);
        CHECK(ph::bite(1, ph::view(1).head).ok, "bitten");
        s_may = false, frames(3);
        CHECK(ph::held_id(0) == 0 && ph::held_id(1) == 0, "a scene: both hands are empty");
        frames(72 * 4);
        CHECK(g.life(e) == 80, "nothing is hurt in it");
        s_may = true;
        frames(72 * 9);
        CHECK(g.kills[g.id(e)] == 1 && ph::holding() == 0, "his end is given after it, once (%d)", g.kills[g.id(e)]);
        e = enemy(80, 30, 60);
        take(1, e, ph::kHand), frames(5);
        const int calls = static_cast<int>(g.calls.size());
        u32(0x134f4b0 + kB) = 0, frames(3);
        CHECK(ph::holding() == 0 && static_cast<int>(g.calls.size()) == calls, "a load: forgotten, nothing touched");
        u32(0x134f4b0 + kB) = g.player, frames(2);
        u8(e + 0x147) = 1;
        s_events.clear();
        take(1, e, ph::kHand), frames(5), g.remove(g.id(e)), frames(3);
        CHECK(ph::holding() == 0 && count(ph::kLost) == 1, "taken by the game: the hand is told");
    }
    {  // no world to ask: he still lies on the street he was taken from, and comes back
        fresh();
        s_ray_off = true;
        const std::uint32_t e = enemy(80, 30, 60);
        take(1, e, ph::kHand), frames(10), hand(1, {0.3f, 0.5f, 1.5f}, {0, 5, 2}), ph::let_go(1, 1, false);
        for (int i = 0; i < 72 * 16 && ph::holding() > 0; i++) frames(1);
        CHECK(!his(e) && std::fabs(at_of(e).z) < 0.06f, "back on the street (%g)", at_of(e).z);
    }
    {  // hundreds of mixed moves with ten people: at the end everybody is the game's, dead and counted once, or alive; none under the street but the eaten
        unsigned seed = 11;
        const auto rnd = [&](int n) { return seed = seed * 1103515245u + 12345u, static_cast<int>((seed >> 16) % static_cast<unsigned>(n)); };
        for (int run = 0; run < 25; run++) {
            fresh();
            s_wall_y = rnd(2) ? 900.0f : 1e9f;
            std::vector<std::uint32_t> all, en;
            for (int i = 0; i < 6; i++) en.push_back(enemy(static_cast<float>(20 + rnd(150)), static_cast<float>(rnd(800) - 400), static_cast<float>(rnd(800) - 400))), g.quest.push_back(g.id(en.back()));
            all = en;
            for (int i = 0; i < 4; i++) all.push_back(passer(static_cast<float>(rnd(800) - 400), static_cast<float>(rnd(800) - 400)));
            for (int k = 0; k < 60; k++) {
                const int h = rnd(2);
                const Vec3 v{static_cast<float>(rnd(20) - 10), static_cast<float>(rnd(20) - 10), static_cast<float>(rnd(10) - 3)};
                hand(h, {h ? 0.3f : -0.3f, 0.4f, 1.0f + 0.1f * static_cast<float>(rnd(9))}, v);
                switch (rnd(6)) {
                    case 0: case 1: take(h, all[static_cast<std::size_t>(rnd(10))], rnd(2) ? ph::kHand : ph::kLine); break;
                    case 2: ph::yank(h, static_cast<float>(rnd(6)), 0.5f * static_cast<float>(1 + rnd(5))); break;
                    case 3: ph::let_go(h, 1, rnd(3) == 0); break;
                    case 4: { const ph::View w = ph::view(h); ph::bite(h, rnd(2) ? w.head : w.chest); break; }
                    default: s_may = rnd(8) != 0;
                }
                frames(1 + rnd(30));
            }
            s_may = true;
            ph::let_go(0, 1, false), ph::let_go(1, 1, false);
            for (int i = 0; i < 72 * 30 && ph::holding() > 0; i++) frames(1);
            CHECK(ph::holding() == 0, "run %d: %d never came back", run, ph::holding());
            bool down = true;
            for (auto o : en) {
                const bool dead = u8(o + 0x280) != 0;
                down = down && dead;
                CHECK(!his(o) && dead == !(g.life(o) > 0) && g.kills[g.id(o)] == (dead ? 1 : 0), "run %d: enemy %d dead %d life %g counted %d", run, g.id(o), dead, g.life(o), g.kills[g.id(o)]);
                CHECK(dead || (std::fabs(at_of(o).z) < 0.1f && std::fabs(f32(o + 0x1b0) - 1) < 1e-3f), "run %d: alive and well (%g high)", run, at_of(o).z);
            }
            CHECK(g.quest_ended == (down ? 1 : 0), "run %d: the crime ends once with the last", run);
            for (std::size_t i = 6; i < all.size(); i++) CHECK(!his(all[i]) && std::fabs(f32(all[i] + 0x1b0)) <= 1.001f, "run %d: passer-by back", run);
        }
    }
    his_hands();
    his_reel();
    second_reading();
    CHECK(g.wrong_calls == 0 && s_models > 1000, "only the calls it may make (%d)", g.wrong_calls);
    std::printf("people_hold_game: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
