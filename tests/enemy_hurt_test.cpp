// The pure half of vr/enemy_hurt.h: its rows against the game's own reaction table (argv: HurtData's type,special pairs), refusals, the ledger.
#include <cstdio>
#include <cstdlib>
#include "vr/enemy_hurt.h"
using namespace tvr::enemy_hurt;
static int g_bad = 0, g_all = 0;
static void check(bool ok, const char* what) { g_all++; if (!ok) { g_bad++; std::printf("FAIL %s\n", what); } }
int main(int argc, char** argv) {
    for (const Row& r : kRows) {
        bool in = r.type == kOnlyDamage;
        for (int i = 1; i + 1 < argc; i += 2) in = in || (std::atoi(argv[i]) == r.type && std::atoi(argv[i + 1]) == r.special);
        check(in, r.name);
    }
    check(argc > 80, "the game's table was given");
    Facts f; f.calls = f.found = f.common = f.read = true; f.health = 50;
    check(refuse(f, true) == kOk && refuse(f, false) == kOk, "a common enemy may be hurt and ended");
    { Facts g = f; g.calls = false; check(refuse(g, false) == kNoCalls, "no calls"); }
    { Facts g = f; g.scene = true; check(refuse(g, false) == kInScene, "a scene"); }
    { Facts g = f; g.found = false; check(refuse(g, false) == kGone, "gone"); }
    { Facts g = f; g.boss = true; check(refuse(g, true) == kBoss, "a boss"); }
    { Facts g = f; g.common = false; check(refuse(g, true) == kOtherClass, "the story's"); }
    { Facts g = f; g.dead = true; check(refuse(g, true) == kDeadAlready, "dead"); }
    { Facts g = f; g.health = 0; check(refuse(g, false) == kDeadAlready, "no life"); }
    { Facts g = f; g.immune = true; check(refuse(g, false) == kKeptByScript, "immune"); }
    { Facts g = f; g.least_percent = 20; check(refuse(g, true) == kKeptByScript && refuse(g, false) == kOk, "a floor in percent"); }
    { Facts g = f; g.least = 5; check(refuse(g, true) == kKeptByScript && refuse(g, false) == kOk, "a floor"); }
    Ended e; int counted = 0;
    for (int bite = 0; bite < 5; bite++) counted += e.add(20007) ? 1 : 0;
    check(counted == 1, "five bites count once");
    for (int i = 0; i < 63; i++) e.add(30000 + i);
    check(e.has(20007), "64 are remembered");
    e.clear(); check(!e.has(20007) && e.add(20007), "a load forgets");
    std::printf("enemy_hurt: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
