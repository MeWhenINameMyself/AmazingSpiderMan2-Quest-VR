// vr/enemy_hurt.cpp as it is, against the stand-in game of tests/people_game.h: the order of its calls, the crime of five ended by five
// different moves, a random run. An argument "crashed": the last run crashed in one of these calls.
#include "people_game.h"
#include "vr/enemy_hurt.h"
using namespace pg;
namespace eh = tvr::enemy_hurt;
double g_test_time = 100;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c) && g_bad++ < 12) { std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static void step(int n = 1) {
    for (int i = 0; i < n; i++) eh::step(), g.quest_step(), g_test_time += 1 / 60.0;
}
static std::vector<eh::Result> results() {
    eh::Result r[32];
    const int n = eh::take_results(r, 32);
    return {r, r + n};
}
static bool said(const char* what) {
    for (const std::string& s : tvr::g_said) if (s.find(what) != std::string::npos) return true;
    return false;
}

int main(int argc, char** argv) {
    g.open();
    g_host.cpu_call = &cpu_call;
    eh::may(true);
    step();
    if (argc > 1 && std::string(argv[1]) == "crashed") {
        tvr::crash::s_last = tvr::crash::kPhaseHurtCall;
        const std::uint32_t e = g.enemy();
        eh::end(g.id(e), eh::kBite);
        step(3);
        const auto r = results();
        CHECK(g.calls.empty() && r.size() == 1 && r[0].why == eh::kNoCalls && g.life(e) == 100, "after a crash in it nothing is called");
        std::printf("enemy_hurt_game (crashed): %d checks, %d failed\n", g_all, g_bad);
        return g_bad != 0;
    }
    if (argc > 1 && std::string(argv[1]) == "layout") {  // the game's blow is not as read: never sent, off, no one hurt
        g.ctor_bad = true;
        const std::uint32_t e = g.enemy();
        eh::hurt(g.id(e), eh::kSlammed, 2), step(2), eh::end(g.id(e), eh::kBite), step(2);
        CHECK(g.blows == 0 && g.life(e) == 100 && results().size() == 2, "a blow of another layout is never sent (%d blows)", g.blows);
        std::printf("enemy_hurt_game (layout): %d checks, %d failed\n", g_all, g_bad);
        return g_bad != 0;
    }

    {  // one blow: the order of the calls, the life, the reaction, no kill
        const std::uint32_t e = g.enemy(100);
        const long no = eh::hurt(g.id(e), eh::kSlammed, 2);
        step();
        const auto r = results();
        const std::vector<std::string> want = {"1a63ac", "1b8b54", "1fc1cc", "1b90f0"};
        CHECK(g.calls == want, "the calls of a first blow in the game's own order");
        CHECK(no > 0 && r.size() == 1 && r[0].no == no && r[0].why == eh::kOk && !r[0].ended, "one answer");
        CHECK(std::fabs(g.life(e) - 76) < 0.01f && r[0].before == 100 && std::fabs(r[0].after - 76) < 0.01f, "two punches of 12%% each: %g", g.life(e));
        CHECK(g.reactions[g.id(e)] == 8 && g.combo == 1 && u8(e + 0x280) == 0 && u32(g.player + 0x564) == 1, "he falls, the combo counts, he is still in the fight");
        // his own punch told how hard he strikes
        const std::uint32_t info = g.make(0x200);
        put(info + 0x10, 6), putf(info + 0x30, 5.0f);
        eh::note_hit(info);
        CHECK(eh::punch_now() == 5.0f, "the player's punch is known");
        put(info + 0x10, 23), putf(info + 0x30, 50.0f);
        eh::note_hit(info);
        CHECK(eh::punch_now() == 5.0f, "a launcher is no measure of a punch");
        eh::hurt(g.id(e), eh::kShot, 3), step();
        CHECK(std::fabs(g.life(e) - 61) < 0.01f, "three punches of 5: %g", g.life(e));
        eh::hurt(g.id(e), eh::kBlast, 100), step();
        CHECK(std::fabs(g.life(e) - 1) < 0.01f, "no more than twelve punches at once: %g", g.life(e));
        results();
    }
    {  // his guard is up (a shield): the game gives his life back, it is told as that and is nothing wrong
        g.open(), step();
        const std::uint32_t e = g.enemy(100);
        u8(e + 0x2f4) = u8(e + 0x3d9) = u8(e + 0x344) = 1, u32(e + 0x3dc) = 300;
        const auto s0 = eh::take_stats();
        (void)s0;
        eh::hurt(g.id(e), eh::kSlammed, 2), step();
        auto r = results();
        CHECK(r.size() == 1 && r[0].why == eh::kOk && r[0].guarded && r[0].guard > 0 && r[0].guard < 300 && g.life(e) == 100 && eh::take_stats().odd == 0, "his guard took it: %d points left", r.empty() ? -1 : r[0].guard);
        u32(e + 0x3dc) = 0, eh::hurt(g.id(e), eh::kSlammed, 2), step(), r = results();
        CHECK(r.size() == 1 && !r[0].guarded && g.life(e) < 100, "his guard broken: it hurts him");
        for (const eh::Move m : {eh::kBite, eh::kTied}) {
            const std::uint32_t b = g.enemy(100);
            u8(b + 0x2f4) = u8(b + 0x3d9) = u8(b + 0x344) = 1, u32(b + 0x3dc) = 101600;
            eh::end(g.id(b), m), step(2), r = results();
            CHECK(r.size() == 1 && r[0].ended && !r[0].guarded && !(g.life(b) > 0), "a move that ends one goes past a guard: %s, answers %d, why %d, ended %d, guarded %d, life %g, points %u", eh::kRows[m].name,
                  static_cast<int>(r.size()), r.empty() ? -1 : r[0].why, r.empty() ? -1 : r[0].ended, r.empty() ? -1 : r[0].guarded, g.life(b), u32(b + 0x3dc));
        }
        for (const std::uint32_t kind : {150001u, 150011u, 150000u}) {  // (the electric batons; a shield)
            const std::uint32_t b = g.enemy(100);
            u32(b + 0x1c) = kind, u8(b + 0x2f4) = u8(b + 0x3d9) = u8(b + 0x344) = 1, u32(b + 0x3dc) = 101600, u32(b + 0x2f0) = 2500;
            eh::end(g.id(b), eh::kTied), step(2), r = results();
            const bool shield = kind == 150000u;
            CHECK(r.size() == 1 && r[0].ended && !(g.life(b) > 0) && g.empty_clips == 0, "%u tied: ended, no clips by an empty name (%d)", kind, g.empty_clips);
            CHECK((u8(b + 0x2f4) == 0) == !shield && (u32(b + 0x2f0) == 0) == !shield && (u32(b + 0x3dc) == 0) == shield, "... %s: its current %d for %u ms, its points %u", shield ? "a shield loses its points" : "a baton its current, as by a counter",
                  u8(b + 0x2f4), u32(b + 0x2f0), u32(b + 0x3dc));
        }
    }
    {  // refused, each with its reason
        g.open(), step();
        const std::uint32_t e = g.enemy(50), civ = g.person(g.civ_vt, 0, 0, 100, 0), story = g.enemy(100, 0, 0, 0, g.story_vt), kept = g.enemy(100), immune = g.enemy(100);
        put(u32(kept + 0x164) + 0x60, 20), u8(immune + 0x3ec) = 1;
        eh::hurt(g.id(civ), eh::kThrown, 1), eh::hurt(g.id(story), eh::kThrown, 1), eh::end(g.id(kept), eh::kBite), eh::hurt(g.id(immune), eh::kThrown, 1);
        eh::hurt(777, eh::kThrown, 1), eh::hurt(g.id(g.player), eh::kThrown, 1);
        step(4);
        const eh::No want[6] = {eh::kCivilian, eh::kOtherClass, eh::kKeptByScript, eh::kKeptByScript, eh::kGone, eh::kGone};
        const auto r = results();
        CHECK(r.size() == 6 && g.blows == 0, "six answers, no blow (%d)", g.blows);
        for (std::size_t i = 0; i < r.size() && i < 6; i++) CHECK(r[i].why == want[i], "refusal %d: %s", static_cast<int>(i), eh::kNoNames[r[i].why]);
        eh::hurt(g.id(kept), eh::kThrown, 12), eh::hurt(g.id(kept), eh::kThrown, 12), step(2);
        CHECK(g.life(kept) == 20 && u8(kept + 0x280) == 0, "a floor of the mission's holds: %g", g.life(kept));
        eh::may(false), eh::end(g.id(e), eh::kBite), step(10);
        CHECK(g.life(e) == 50, "nothing in a scene");
        eh::may(true), step();
        CHECK(g.life(e) == 0 && u8(e + 0x280) == 1 && g.kills[g.id(e)] == 1, "... and right after it, once");
        results();
        const std::uint32_t e2 = g.enemy(50);
        eh::may(false), eh::end(g.id(e2), eh::kBite), step(60), eh::may(true), step(3);
        const auto r2 = results();
        CHECK(g.life(e2) == 50 && r2.size() == 1 && r2[0].why == eh::kInScene, "a long scene drops it");
        eh::hurt(g.id(e2), eh::kThrown, 1), u32(0x134f4b0 + kB) = 0, step(), u32(0x134f4b0 + kB) = g.player, step(2);
        CHECK(g.life(e2) == 50, "a load forgets what was asked before it");
    }
    {  // a boss: as one punch, never ended, his last bit left
        g.open(), step(), results();
        const std::uint32_t b = g.enemy(100, 0, 0, 0, g.boss_vt);
        eh::hurt(g.id(b), eh::kBlast, 12), step();
        CHECK(std::fabs(g.life(b) - 95) < 0.01f && g.reactions[g.id(b)] == 5, "a blast on a boss is one punch: %g", g.life(b));
        eh::end(g.id(b), eh::kTied), step();
        CHECK(g.life(b) > 94 && u8(b + 0x280) == 0, "a boss is never ended by ours");
        for (int i = 0; i < 40; i++) eh::hurt(g.id(b), eh::kShot, 3), step();
        CHECK(g.life(b) >= 79 && g.life(b) <= 85.01f, "a burst of 40 shots in 0.7 s is no way round his fight: %g", g.life(b));
        for (int i = 0; i < 40; i++) eh::hurt(g.id(b), eh::kShot, 3), step(20);
        CHECK(g.life(b) >= 5 && g.life(b) <= 10.01f, "his last bit is the fight's: %g", g.life(b));
        u8(b + 0x5d) = 0, putf(u32(b + 0x164) + 0x10, 90), eh::hurt(g.id(b), eh::kShot, 3), step();
        CHECK(g.life(b) == 90, "a boss out of the fight is left alone");
        results();
    }
    {  // THE CRIME OF FIVE, each ended by another move (rule 85, 7)
        g.open(), step(), results(), tvr::g_said.clear();
        std::uint32_t e[5];
        for (auto& x : e) x = g.enemy(100), g.quest.push_back(g.id(x));
        put(u32(e[0] + 0x164) + 0x118, 1);                               // (getting up as he is bitten: untouchable for a moment)
        eh::end(g.id(e[0]), eh::kBite), step();
        for (int bite = 2; bite <= 5; bite++) eh::end(g.id(e[0]), eh::kBite), step();
        CHECK(g.kills[g.id(e[0])] == 1 && g.blows == 1, "the first bite ends him, the others count nothing (%d kills, %d blows)", g.kills[g.id(e[0])], g.blows);
        CHECK(g.reactions.count(g.id(e[0])) == 0, "... and no reaction pulls him out of the hand");
        eh::end(g.id(e[1]), eh::kTied), step();
        CHECK((u32(e[1] + 0x2fc) & 0x40) != 0, "tied: the game's own web-up end");
        CHECK(g.quest_ended == 0, "three are up: the crime goes on");
        for (int i = 0; i < 40 && u8(e[2] + 0x280) == 0; i++) eh::hurt(g.id(e[2]), eh::kSlammed, 4), step();
        for (int i = 0; i < 40 && u8(e[3] + 0x280) == 0; i++) eh::hurt(g.id(e[3]), eh::kHitByBody, 6), step();
        CHECK(g.quest_ended == 0 && u32(g.player + 0x564) == 1, "one is up");
        for (int i = 0; i < 40 && u8(e[4] + 0x280) == 0; i++) eh::hurt(g.id(e[4]), eh::kShot, 5), step();
        step(5);
        CHECK(g.quest_ended == 1, "it ends once (%d)", g.quest_ended);
        int counted = 0;
        for (auto x : e) counted += g.kills[g.id(x)];
        CHECK(counted == 5 && u32(g.player + 0x564) == 0, "five counted, none twice (%d)", counted);
        CHECK(said("1.0.1 defeat: bitten, counted by the game, 4 left") && said("1.0.1 defeat: shot, counted by the game, 0 left"), "the log says each");
        int ends = 0;
        for (const auto& r : results()) ends += r.ended ? 1 : 0;
        CHECK(ends == 5, "five answers of an end (%d)", ends);
    }
    {  // the game's achievements ask which attack it was (item 102): tied by hand is sealed, a blast is a wide blow, anything else is neither
        g.open(), step(), results();
        const std::uint32_t tied = g.enemy(100), blast = g.enemy(3), thrown = g.enemy(3);
        eh::end(g.id(tied), eh::kTied), step();
        CHECK(g.kills[g.id(tied)] == 1 && g.by_class[g.id(tied)] == 3, "tied: sealed in the web (class %d)", g.by_class[g.id(tied)]);
        CHECK(u32(g.player + 0x60c) == 1, "... and his own attack is again what it was (%u)", u32(g.player + 0x60c));
        eh::hurt(g.id(blast), eh::kBlast, 12), step();
        CHECK(g.kills[g.id(blast)] == 1 && g.by_class[g.id(blast)] == 2, "blown up: a wide blow (class %d)", g.by_class[g.id(blast)]);
        eh::hurt(g.id(thrown), eh::kThrown, 12), step();
        CHECK(g.kills[g.id(thrown)] == 1 && g.by_class[g.id(thrown)] == 0 && u32(g.player + 0x60c) == 1, "thrown: neither (class %d)", g.by_class[g.id(thrown)]);
        const std::uint32_t none = g.enemy(100);  // (a character without such an attack: counted as it is)
        for (std::uint32_t r = u32(g.player + 0x4f8); r < u32(g.player + 0x4fc); r += 0xd8) u32(r + 0x34) = 0;
        eh::end(g.id(none), eh::kTied), step();
        CHECK(g.kills[g.id(none)] == 1 && g.by_class[g.id(none)] == 0 && u32(g.player + 0x60c) == 1, "no such attack: nothing is written");
        results();
    }
    {  // the random run: hundreds of mixed moves; at the end each is counted once or alive
        unsigned seed = 7;
        const auto rnd = [&](int n) { seed = seed * 1103515245u + 12345u; return static_cast<int>((seed >> 16) % static_cast<unsigned>(n)); };
        long ends = 0;
        for (int run = 0; run < 200; run++) {
            g.open(), step(), results();
            std::vector<std::uint32_t> e;
            const int n = 1 + rnd(8);
            for (int i = 0; i < n; i++) e.push_back(g.enemy(static_cast<float>(20 + rnd(300)))), g.quest.push_back(g.id(e.back()));
            std::map<int, int> ended;
            for (int k = 0; k < 120; k++) {
                const std::uint32_t x = e[static_cast<std::size_t>(rnd(n))];
                const eh::Move m = static_cast<eh::Move>(rnd(eh::kMoves));
                if (rnd(9) == 0) eh::may(false); else eh::may(true);
                if (rnd(4) == 0 && g.life(x) > 0) {  // a punch of his own between them: his hit, and the game's sweep later
                    putf(u32(x + 0x164) + 0x10, std::max(0.0f, g.life(x) - 9)), g.hit.insert(g.id(x));
                    if (rnd(3) == 0) g.sweep();
                }
                if (eh::kRows[m].ends) { if (rnd(3) == 0) eh::end(g.id(x), m); } else eh::hurt(g.id(x), m, static_cast<float>(rnd(5)));
                step(1 + rnd(3));
                for (const auto& r : results()) if (r.ended) ended[r.id]++;
            }
            eh::may(true), step(20), g.sweep(), g.quest_step();
            for (const auto& r : results()) if (r.ended) ended[r.id]++;
            bool all = true;
            for (auto x : e) {
                const int who = g.id(x);
                const bool dead = u8(x + 0x280) != 0;
                all = all && dead;
                ends += dead;
                if (dead != !(g.life(x) > 0)) { CHECK(false, "run %d: enemy %d: dead byte and life disagree", run, who); break; }
                if (ended[who] > 1) { CHECK(false, "run %d: enemy %d ended %d times", run, who, ended[who]); break; }
                if (g.kills[who] > 1) { CHECK(false, "run %d: enemy %d counted %d times", run, who, g.kills[who]); break; }
            }
            CHECK(g.quest_ended == (all ? 1 : 0), "run %d: the crime ended %d times, all down %d", run, g.quest_ended, all);
        }
        CHECK(ends > 300, "enough of them were beaten (%ld)", ends);
    }
    CHECK(g.wrong_calls == 0, "no call the game does not have (%d)", g.wrong_calls);
    std::printf("enemy_hurt_game: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
