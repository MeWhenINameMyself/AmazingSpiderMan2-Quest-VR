// 1.0.1 (item 62d): vr/cheats.cpp as it is against the stand-in game (tests/people_game.h): his health, one hit, enemies who stand still.
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "people_game.h"
#include "vr/cheats.h"
#include "vr/people_hold.h"
using namespace pg;
namespace ch = tvr::cheats;
int g_n = 0, g_bad = 0;
#define CHECK(c, ...) (g_n++, (c) ? 0 : (g_bad++, std::printf("FAIL %d ", __LINE__), std::printf(__VA_ARGS__), std::printf("\n")))
double g_test_time = 100;
static std::vector<int> s_held;
namespace tvr {
namespace people_hold {
bool (*g_put_to_sleep)(int id) = nullptr;
bool has(int id) { return std::find(s_held.begin(), s_held.end(), id) != s_held.end(); }
}  // namespace people_hold
}  // namespace tvr
static void steps(int n) { for (int i = 0; i < n; i++) g_test_time += 1 / 60.0, ch::step(); }
static std::uint32_t blow_record(float damage) {  // the game's record of a blow of his, attack 1
    const std::uint32_t info = g.make(0x200);
    cpu_call(0x1b8b54 + kB, &info, 1);
    putf(info + 0x30, damage), put(info + 0x60, g.id(g.player)), put(info + 0x108, 1);
    return info;
}
static float his_life() { return g.life(g.player); }
static void hits(std::uint32_t e, float damage) {  // (0x1fc1cc: first "my hit landed", then the damage)
    const std::uint32_t info = blow_record(damage);
    ch::blow_lands(info, e);
    g.blow(u32(e + 0x164), info);
}
int main() {
    {  // Off: nothing is written
        g.open();
        const std::uint32_t e = g.enemy(100);
        ch::frame({false, false, false, true}), steps(60);
        hits(e, 20);
        CHECK(g.life(e) == 80 && u8(e + 0x147) == 1 && (get(u32(g.player + 0x164) + 0x118) & 0xff) == 0, "Off: the game as it is (%g)", static_cast<double>(g.life(e)));
    }
    {  // endless health
        g.open();
        const std::uint32_t part = u32(g.player + 0x164), e = g.enemy(100);
        putf(part + 0x10, 120);
        ch::frame({true, false, false, true}), steps(1);
        CHECK(his_life() == 500 && (get(part + 0x118) & 0xff) == 1, "full at once, and nothing takes it: %g", static_cast<double>(his_life()));
        const std::uint32_t info = g.make(0x200);
        cpu_call(0x1b8b54 + kB, &info, 1);
        putf(info + 0x30, 9999), put(info + 0x60, g.id(e));
        g.blow(part, info);
        CHECK(his_life() == 500, "the hardest blow: %g", static_cast<double>(his_life()));
        put(part + 0x118, 0);  // (the game takes its flag back, a blow beats him in the same step)
        g.blow(part, info), ch::blow_taken();
        CHECK(his_life() == 500, "... even then: %g", static_cast<double>(his_life()));
        steps(1);
        CHECK((get(part + 0x118) & 0xff) == 1, "set again");
        ch::frame({false, false, false, true}), steps(2);
        CHECK((get(part + 0x118) & 0xff) == 0, "Off: blows hurt again");
        putf(part + 0x10, 0), ch::frame({true, false, false, true}), steps(3);
        CHECK(his_life() == 0, "beaten is beaten: nobody rises from the dead");
    }
    {  // one hit
        g.open();
        ch::frame({false, true, false, true}), steps(1);
        const std::uint32_t e = g.enemy(100), needed = g.enemy(100, 200), boss = g.enemy(100, 400, 0, 0, g.boss_vt), script = g.enemy(100, 600);
        put(u32(needed + 0x164) + 0x70, 10), u8(script + 0x3ec) = 1;
        hits(e, 12), hits(needed, 12), hits(boss, 12), hits(script, 12);
        CHECK(g.life(e) == 0 && g.life(needed) == 88 && g.life(boss) == 88 && g.life(script) == 100, "the common one alone: %g %g %g %g", static_cast<double>(g.life(e)),
              static_cast<double>(g.life(needed)), static_cast<double>(g.life(boss)), static_cast<double>(g.life(script)));
        g.sweep();
        CHECK(g.kills[g.id(e)] == 1, "counted once, as the game's own");
        const ch::Stats s = ch::take_stats();
        CHECK(s.one == 1 && s.spared == 3 && s.odd == 0, "told: %ld %ld %ld", s.one, s.spared, s.odd);
    }
    {  // one blow at two (an area's): the common one falls, the boss after him keeps his fight
        g.open();
        ch::frame({false, true, false, true}), steps(1);
        const std::uint32_t e = g.enemy(100), boss = g.enemy(100, 400, 0, 0, g.boss_vt), info = u32(g.player + 0x164) + 0x400;
        put(info + 0x118, 0), ch::blow_lands(info, e);
        CHECK((get(info + 0x118) & 0xff) == 1, "all of it for him");
        ch::blow_lands(info, boss);
        CHECK((get(info + 0x118) & 0xff) == 0, "not for the boss");
        steps(1), put(info + 0x118, 1), ch::blow_lands(info, boss);
        CHECK((get(info + 0x118) & 0xff) == 1, "the game's own such blow stays as it is");
    }
    {  // a mission's own man walks on, though the cheat has the others stand
        g.open();
        const std::uint32_t e = g.enemy(100), needed = g.enemy(100, 200), script = g.enemy(100, 600);
        put(u32(needed + 0x164) + 0x70, 10), u8(script + 0x3ec) = 1;
        ch::frame({false, false, true, true}), steps(60);
        CHECK(u8(e + 0x147) == 0 && u8(needed + 0x147) == 1 && u8(script + 0x147) == 1, "the common one alone stands still");
        ch::frame({false, false, false, true}), steps(2);
    }
    {  // Off during a scene: the game may have him untouchable itself then, it is taken back in play
        g.open();
        const std::uint32_t part = u32(g.player + 0x164);
        put(part + 0x118, 0), ch::frame({true, false, false, true}), steps(1);
        ch::frame({false, false, false, false}), steps(2);
        CHECK((get(part + 0x118) & 0xff) == 1, "a scene: left");
        ch::frame({false, false, false, true}), steps(1);
        CHECK((get(part + 0x118) & 0xff) == 0, "in play: his own again");
    }
    {  // they stand still
        g.open();
        s_held.clear();
        const std::uint32_t e = g.enemy(100), held = g.enemy(100, 200), boss = g.enemy(100, 400, 0, 0, g.boss_vt), asleep = g.enemy(100, 600);
        u8(asleep + 0x147) = 0;  // (a script's)
        ch::frame({false, false, true, true}), steps(60);
        CHECK(u8(e + 0x147) == 0 && u8(held + 0x147) == 0 && u8(boss + 0x147) == 1, "still, but for the boss");
        CHECK(ch::froze(g.id(e)) && !ch::froze(g.id(asleep)) && tvr::people_hold::g_put_to_sleep != nullptr && tvr::people_hold::g_put_to_sleep(g.id(e)), "his web may take them, a script's never");
        hits(e, 20);
        CHECK(u8(e + 0x147) == 1, "hit: he is awake in the same moment");
        steps(60);
        CHECK(u8(e + 0x147) == 1, "... and falls and gets up");
        steps(200);
        CHECK(u8(e + 0x147) == 0, "... and stands again");
        s_held = {g.id(held)}, u8(held + 0x147) = 0, steps(20);
        u8(held + 0x147) = 1, s_held.clear(), steps(30);
        CHECK(u8(held + 0x147) == 1, "let go from a web: he lands first");
        steps(200);
        CHECK(u8(held + 0x147) == 0, "... then stands");
        putf(u32(e + 0x164) + 0x10, 0), steps(3);
        CHECK(u8(e + 0x147) == 1, "beaten: he falls");
        g.remove(g.id(held)), steps(3);
        CHECK(u8(held + 0x147) == 0xcd, "gone: nothing is written there");
        ch::frame({false, false, true, false}), steps(2);
        const std::uint32_t f = g.enemy(100, 900);
        steps(60);
        CHECK(u8(f + 0x147) == 1, "a scene: everybody moves");
        ch::frame({false, false, true, true}), steps(60);
        CHECK(u8(f + 0x147) == 0, "after it: still");
        ch::frame({false, false, false, true}), steps(2);
        CHECK(u8(f + 0x147) == 1 && u8(asleep + 0x147) == 0 && !ch::froze(g.id(f)), "Off: awake, a script's as it was");
        ch::frame({false, false, true, true}), steps(60);
        g.open(), steps(2);  // (a level goes, nobody of before is there)
        CHECK(!ch::froze(g.id(f)), "a new level: nobody of before");
        const std::uint32_t again = g.enemy(100);
        steps(60), u8(again + 0x147) = 1, steps(2);
        CHECK(u8(again + 0x147) == 0, "whoever woke him: he stands still again");
        u32(0x134f4b0 + kB) = 0, steps(1), u32(0x134f4b0 + kB) = g.player, steps(1);  // (a load: everybody new, and awake, at the same places)
        ch::frame({false, false, false, true}), steps(2);  // (he sleeps by a script of the new level: his byte is 0 already)
        CHECK(u8(again + 0x147) == 0, "a load, then Off: a sleeper of the new level is nobody the cheat may wake");
    }
    {  // 1.0.1 (item 89b) the shield on his forearm: a blow from where it faces takes nothing, the others all of it
        g.open();
        const std::uint32_t part = u32(g.player + 0x164), e = g.enemy(100);
        ch::frame({false, false, false, true}), ch::shield_seen();
        // (rev101) the game's bar, told by the game with the blow, 240 wide
        const std::uint32_t screen = g.make(0x80), parts = g.make(0x80), bar = g.make(0x100);
        u32(0x134fa98 + kB) = screen, u32(screen) = parts, u32(parts + 0x54) = bar, u32(bar + 0x7c) = 240;
        const auto bar_told = [&] { u32(bar + 0x78) = 240u * static_cast<std::uint32_t>(std::ceil(std::max(0.0f, his_life()) / getf(part + 0x30) * 100)) / 100; };
        const float ahead[3] = {0, 1, 0}, side[3] = {0.97f, 0.24f, 0}, near_side[3] = {0.95f, 0.31f, 0}, behind[3] = {0, -1, 0};
        const auto blow = [&](const float* from, float damage) {
            const std::uint32_t info = g.make(0x200);
            cpu_call(0x1b8b54 + kB, &info, 1);
            putf(info + 0x30, damage), put(info + 0x60, g.id(e));
            g.blow(part, info), bar_told(), ch::shield_meets(from);
            const std::uint32_t shown = u32(bar + 0x78);
            bar_told();
            CHECK(shown == u32(bar + 0x78), "the bar shows the life he has: %u of 240, not %u", u32(bar + 0x78), shown);
        };
        putf(part + 0x10, 90), steps(2), blow(ahead, 20);
        CHECK(his_life() == 70 && ch::shield_seen().held == 0, "no shield: the blow lands (%g)", static_cast<double>(his_life()));
        ch::shield(true, ahead), blow(ahead, 5);
        CHECK(his_life() == 65, "raised in this very step: not yet");
        steps(1), blow(ahead, 20), blow(near_side, 30), blow(nullptr, 5);
        ch::ShieldSeen s = ch::shield_seen();
        CHECK(his_life() == 65 && s.held == 3 && s.past == 0 && s.life == 55, "three from the front: %g, %ld held, %g kept", static_cast<double>(his_life()), s.held, static_cast<double>(s.life));
        blow(ahead, 9999), s = ch::shield_seen();
        CHECK(his_life() == 65 && s.held == 1, "one that would have beaten him: %g", static_cast<double>(his_life()));
        blow(behind, 10), blow(side, 5), blow(ahead, 7), s = ch::shield_seen();
        CHECK(his_life() == 50 && s.held == 1 && s.past == 2 && s.by > 0.2f && s.by < ch::kShieldWide, "from behind, from the side: all of it, and no more given back (%g, %ld past)", static_cast<double>(his_life()), s.past);
        steps(1), ch::shield(false, nullptr), blow(ahead, 10);
        CHECK(his_life() == 40 && ch::shield_seen().held == 0 && !ch::shield_up(), "down: it lands");
        // (rev101) the frame that has it up is told no more (the VR menu open, the headset off): it holds a moment, not for good
        ch::shield(true, ahead), steps(20), blow(ahead, 10);
        CHECK(his_life() == 40 && ch::shield_up(), "a frame that came late: it holds yet (%g)", static_cast<double>(his_life()));
        for (int i = 0; i < 40; i++) ch::shield(true, ahead), steps(1);
        CHECK(ch::shield_up(), "held up frame after frame: it stays");
        steps(20), blow(ahead, 10);
        CHECK(his_life() == 30 && !ch::shield_up(), "nobody holds it: down, the blow lands (%g)", static_cast<double>(his_life()));
        ch::shield(true, ahead), putf(part + 0x10, 0), steps(1), blow(ahead, 1);
        CHECK(his_life() <= 0, "beaten is beaten");
        ch::shield(false, nullptr);
        // Endless health: the bar goes full with it; no bar, or something that is none: nothing is written
        putf(part + 0x10, 20), bar_told(), ch::frame({true, false, false, true}), steps(1);
        CHECK(his_life() == getf(part + 0x30) && u32(bar + 0x78) == 240, "Endless health: the bar is full too (%u)", u32(bar + 0x78));
        u32(bar + 0x78) = 100, ch::blow_taken();
        CHECK(u32(bar + 0x78) == 240, "... after a blow, too (%u)", u32(bar + 0x78));
        u32(bar + 0x78) = 100, u32(bar + 0x7c) = 0xdeadbeef, ch::blow_taken();
        CHECK(u32(bar + 0x78) == 100, "no width: left alone");
        u32(parts + 0x54) = 0, ch::blow_taken(), u32(screen) = 0, ch::blow_taken(), u32(0x134fa98 + kB) = 0, ch::blow_taken();
        CHECK(u32(bar + 0x78) == 100, "no bar: nothing happens");
        ch::frame({false, false, false, true}), steps(1);
    }
    std::printf("cheats_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
