// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 86): vr/claims.h, the one table of who owns each hand, button and gesture, against the running code: the
// real motion.cpp, mask_gesture.h, climb_physics.h, swing_physics.h, spidey_sense.h with made-up hands, signs and fights, by the
// million; then the starts of the moves to come. Build and run: python -I tools/test_claims.py (its parts side by side).
//   claims_test <part> [frames in thousands] [seed]     parts: table trigger a hand grip starts mixed
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "vr/claims.h"
#include "vr/climb_physics.h"
#include "vr/mask_gesture.h"
#include "vr/motion.h"
#include "vr/spidey_sense.h"
#include "vr/swing_physics.h"
#include "vr/web_hold.h"
#include "vr/web_taps.h"

namespace tvr {
void logf(int, const char*, ...) {}
}  // namespace tvr

using namespace tvr;
using namespace claims;
using quest::Quat;
using quest::Vec3;

namespace {
long g_checks = 0, g_failed = 0;
void check(bool ok, const char* fmt, ...) {
    g_checks++;
    if (!ok) g_failed++;
    va_list ap;
    va_start(ap, fmt);
    std::printf(ok ? "ok   " : "FAIL ");
    std::vprintf(fmt, ap);
    std::printf("\n");
    va_end(ap);
}
// a kind of difference, counted, its first few shown
std::map<std::string, long> g_diff;
void differs(const char* fmt, ...) {
    char s[400];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(s, sizeof(s), fmt, ap);
    va_end(ap);
    const std::string k(s);
    const std::string kind = k.substr(0, k.find(" |"));
    if (g_diff[kind]++ < 2) std::printf("  differs: %s\n", s);
}
void no_difference(const char* what, long seen) {
    long n = 0;
    for (const auto& d : g_diff) n += d.second, std::printf("  %8ld x %s\n", d.second, d.first.c_str());
    check(n == 0 && seen > 0, "%s: %ld compared, %ld differ", what, seen, n);
    g_diff.clear();
}

constexpr double kFrame = 1.0 / 72.0;
struct Rng {
    std::mt19937 g;
    explicit Rng(unsigned s) : g(s) {}
    float u(float a, float b) { return a + (b - a) * static_cast<float>(g() >> 8) / 16777216.0f; }
    bool p(float x) { return u(0, 1) < x; }
    int n(int k) { return static_cast<int>(g() % static_cast<unsigned>(k)); }
};
Quat look(float yaw, float pitch) {  // yaw to the left, pitch up
    const float cy = std::cos(yaw / 2), sy = std::sin(yaw / 2), cp = std::cos(pitch / 2), sp = std::sin(pitch / 2);
    return Quat{cy * sp, sy * cp, -sy * sp, cy * cp};
}
Vec3 along(const Quat& q) { return quest::rotate(q, Vec3{0, 0, -1}); }
const char* name(Move m) { return m < 0 ? "nobody" : row(m).name; }

// ================================================================================ the table itself
// The moves to come that have a start of their own (claims.h part 3; the test plays each) ...
constexpr Move kNew[] = {kBothSuperJump, kBothCloak, kBothClap, kBothFly, kBothCape, kBothGlide, kBothFlip, kTrigSplat, kHeldTie, kHandPersonWeb, kGripPickUp, kHandBite, kGripHolster, kHandZipStrike,
                         kHandShock, kHandHeavy, kHandWristSwing, kHandWristShot, kGripPhoneSwap, kGripPhoneTwice, kGripPhoneWaist, kAFlipTap, kTurnTargets, kLookBoost};
constexpr int kNews = sizeof(kNew) / sizeof(kNew[0]);
// ... and those that are today's own movement while he holds, rides or watches something (no other movement to tell them from)
constexpr Move kByState[] = {kTrigPistol, kTrigGliderGun, kTrigPower, kTrigBomb, kTrigWebless, kMoveAbility, kTurnAbility, kHeldPerson, kLandPerson, kGripBomb, kGripYank, kBodyBoard, kAGliderOff, kTurnView, kWalkGlider, kHandOwnBlow, kHandGround, kHandDive};
// ... and the ones of both lists that are made by now (their row says so: 0), their starts played here all the same
constexpr Move kMade[] = {kGripPhoneSwap, kGripPhoneTwice, kGripPhoneWaist, kHandGround, kHandDive, kBothCape, kBothGlide, kHandWristSwing, kHandWristShot, kBothFlip, kAFlipTap, kTrigPistol, kTrigPower, kGripHolster, kTrigSplat, kHeldTie, kHandZipStrike, kBothSuperJump, kHandShock, kHandHeavy, kBothCloak, kBothClap, kBothFly, kHandOwnBlow, kTrigBomb, kTrigWebless, kMoveAbility, kTurnAbility, kTrigGliderGun, kGripBomb, kAGliderOff, kWalkGlider, kLookBoost, kBodyBoard};
// The hands of one without webs (item 101: the Goblin, the Flash), and the two sticks' clicks.
// (item 104) one without webs whose line is a grapple gun's: the gun by an open hand's trigger outside a fight, a blow in one
void grapple_trigger() {
    const auto who = [](auto set) { TriggerFacts f; f.play = f.body = f.gestures = f.taps_on = f.physics = f.webless = f.line = f.valid = true, set(f); return winner(kTrigger, trigger_wants(f)); };
    check(who([](TriggerFacts&) {}) == kTrigSwing && who([](TriggerFacts& f) { f.physics = false; }) == kTrigSwing && who([](TriggerFacts& f) { f.valid = false; }) == kTrigSwing, "his grapple gun: an open hand's trigger, with either swing style");
    check(who([](TriggerFacts& f) { f.on_web = true; }) == kTrigTakeWeb, "his other hand takes hold of the cable");
    check(who([](TriggerFacts& f) { f.fist = true; }) == kTrigFist && who([](TriggerFacts& f) { f.phone = true; }) == kTrigPhone, "no gun in a fist, nor in the hand with the phone");
    for (int aim = 0; aim < 4; aim++) {
        check(who([&](TriggerFacts& f) { f.fight = true, f.aim = aim; }) == kTrigStrike, "in a fight an open hand's trigger is a blow, wherever it points (%d)", aim);
    }
    check(who([](TriggerFacts& f) { f.engage = f.at_engage = true; }) == kTrigStrike && who([](TriggerFacts& f) { f.engage = true; }) == kTrigSwing, "at the engage sign a blow; past it the gun");
    check(who([](TriggerFacts& f) { f.line = false; }) == kTrigWebless, "without one: nothing, as before");
}

void webless_trigger() {
    const auto who = [](auto set) { TriggerFacts f; f.play = f.body = f.gestures = f.taps_on = f.physics = f.webless = f.bomb = true, set(f); return winner(kTrigger, trigger_wants(f)); };
    check(who([](TriggerFacts&) {}) == kTrigBomb && who([](TriggerFacts& f) { f.fight = true; }) == kTrigBomb && who([](TriggerFacts& f) { f.fight = true, f.aim = 3; }) == kTrigBomb &&
              who([](TriggerFacts& f) { f.riding = true; }) == kTrigBomb, "the Goblin's open hand: a bomb, on his feet, in a fight, as he rides; never a web, never the glider");
    check(who([](TriggerFacts& f) { f.riding = f.fist = true; }) == kTrigGliderGun && who([](TriggerFacts& f) { f.riding = f.fist = f.fight = true; }) == kTrigGliderGun &&
              who([](TriggerFacts& f) { f.fist = true; }) == kTrigFist, "his closed hand: the guns as he rides, nothing off it");
    check(who([](TriggerFacts& f) { f.bomb = false; }) == kTrigWebless && who([](TriggerFacts& f) { f.bomb = false, f.fist = true; }) == kTrigFist && who([](TriggerFacts& f) { f.bomb = false, f.engage = true; }) == kTrigWebless,
          "no bombs, no fight: his open hand's trigger is nothing, no web, no jump");
    check(who([](TriggerFacts& f) { f.body = f.gestures = false, f.fist = true, f.bomb = false; }) == kTrigWebless && who([](TriggerFacts& f) { f.valid = false; }) == kTrigWebless &&
              who([](TriggerFacts& f) { f.body = f.gestures = false, f.fight = true, f.bomb = false; }) == kTrigWebless, "gestures Off, or a hand nobody sees: no web either");
    {
        TriggerFacts f;
        f.play = f.body = f.gestures = f.webless = f.bomb = f.fight = f.fist = true;
        const Set s = trigger_wants(f);
        check(!s.has(kTrigBomb) && !s.has(kTrigStrike) && !s.has(kTrigWebless), "a closed hand asks for no bomb and no blow by its trigger");
    }
    // (item 103: in a fight it is a blow, wherever the hand points: never a web shot, the long web, the splat or the web button)
    for (const int aim : {0, 1, 2, 3}) {
        for (const bool taps : {true, false}) {
            for (const bool splat : {true, false}) {
                const Move m = who([&](TriggerFacts& f) { f.bomb = false, f.fight = true, f.aim = aim, f.taps_on = taps, f.splat = splat; });
                check(m == kTrigStrike, "one without webs in a fight: a blow by an open hand's trigger (%s)", name(m));
            }
        }
    }
    check(who([](TriggerFacts& f) { f.bomb = false, f.engage = f.at_engage = true; }) == kTrigStrike && who([](TriggerFacts& f) { f.bomb = false, f.fight = f.fist = true; }) == kTrigFist &&
              who([](TriggerFacts& f) { f.bomb = false, f.fight = f.riding = true; }) == kTrigWebless && who([](TriggerFacts& f) { f.bomb = false, f.fight = true, f.valid = false; }) == kTrigWebless,
          "... at the sign that begins a fight too; a closed hand's own punches, a rider and a hand nobody sees strike nothing");
    for (const bool stunned : {true, false}) {  // held on after it: his hand's hold, never the web's wrap, tie, yank or button
        for (const int aim : {0, 1, 3}) {
            HeldFacts q;
            q.webless = q.person = q.tie = true, q.stunned = stunned, q.aim = aim;
            check(winner(kTriggerHeld, held_wants(q)) == kHeldTake, "the trigger held on without webs: his hand takes hold");
        }
    }
    check(who([](TriggerFacts& f) { f.fight = true; }) == kTrigBomb && who([](TriggerFacts& f) { f.bomb = false, f.fight = f.power = true; }) == kTrigPower && who([](TriggerFacts& f) { f.bomb = false, f.fight = f.boss = true; }) == kTrigBoss,
          "his bombs, his power and a boss's own sign go before the blow");
    check(who([](TriggerFacts& f) { f.bomb = false, f.power = true; }) == kTrigPower && who([](TriggerFacts& f) { f.bomb = false, f.power = f.fist = true; }) == kTrigPower &&
              who([](TriggerFacts& f) { f.power = true; }) == kTrigBomb && who([](TriggerFacts& f) { f.power = f.fist = true; }) == kTrigPower, "the Flash: his power from an open hand too; a bomb goes before it");
    check(who([](TriggerFacts& f) { f.webless = f.bomb = false, f.power = f.fist = true; }) == kTrigPower && who([](TriggerFacts& f) { f.webless = f.bomb = false, f.power = true; }) != kTrigPower &&
              who([](TriggerFacts& f) { f.power = f.fist = f.riding = true; }) == kTrigGliderGun && who([](TriggerFacts& f) { f.power = f.fist = f.pistol = true; }) == kTrigPistol,
          "a hand's power with webs: closed only; the guns and the pistol before it");
    check(who([](TriggerFacts& f) { f.phone = true; }) == kTrigPhone && who([](TriggerFacts& f) { f.boss = true; }) == kTrigBoss && who([](TriggerFacts& f) { f.falling = true; }) == kTrigFalling &&
              who([](TriggerFacts& f) { f.chase = true; }) == kTrigChase && who([](TriggerFacts& f) { f.sign = f.at_sign = true; }) == kTrigSign && who([](TriggerFacts& f) { f.busy = true; }) == kTrigHandBusy &&
              who([](TriggerFacts& f) { f.mash = true; }) == kTrigMash, "what the game itself waits for, the phone and a hand that holds something come first");
    for (const bool bomb : {true, false}) {
        for (const int step : {0, 1}) {
            const Move m = who([&](TriggerFacts& f) { f.bomb = bomb, (step ? f.tut_fight : f.tut_jump) = true; });
            check(m != kTrigBomb && m != kTrigWebless, "a tutorial step that waits for the trigger keeps it (%s)", name(m));
        }
    }
    check(who([](TriggerFacts& f) { f.webless = f.bomb = false; }) == kTrigSwing && who([](TriggerFacts& f) { f.webless = f.bomb = false, f.fight = true, f.aim = 1; }) == kTrigTap, "everybody else: his webs, as ever");
}
void stick_clicks() {
    const auto who = [](Input in, auto set) { ClickFacts f; f.play = true, set(f); return winner(in, click_wants(f)); };
    check(who(kMoveClick, [](ClickFacts& f) { f.sense = true; }) == kMoveSense && who(kMoveClick, [](ClickFacts& f) { f.sense = f.ability = true; }) == kMoveAbility &&
              who(kMoveClick, [](ClickFacts& f) { f.ability = true; }) == kMoveAbility, "the walking stick: the Spider-Sense, or his own ability instead of it");
    check(who(kMoveClick, [](ClickFacts& f) { f.sense = f.ability = f.both = true; }) == kMoveRecentre && who(kTurnClick, [](ClickFacts& f) { f.second = f.targets = f.both = true; }) == kTurnRecentre,
          "both sticks clicked: the recentre only");
    check(who(kTurnClick, [](ClickFacts& f) { f.second = true; }) == kTurnAbility && who(kTurnClick, [](ClickFacts& f) { f.second = f.targets = true; }) == kTurnAbility &&
              who(kTurnClick, [](ClickFacts& f) { f.targets = true; }) == kTurnTargets, "the turning stick, short: the slowed world for the Flash, the marks to come for the others");
    check(who(kTurnClick, [](ClickFacts& f) { f.second = f.boss = true; }) == kTurnBoss && who(kTurnClick, [](ClickFacts& f) { f.second = f.sign = true; }) == kTurnSign, "a sign of the game's that asks for it goes first");
    check(who(kMoveClick, [](ClickFacts& f) { f.ability = f.menus = true; }) == kNobody && who(kTurnClick, [](ClickFacts& f) { f.second = f.menus = true; }) == kNobody &&
              who(kMoveClick, [](ClickFacts& f) { f.ability = true, f.play = false; }) == kNobody, "in a menu and in a scene: neither");
    // how long: ShortClick with his longer window
    const auto made = [](double down, double other_at, double most) {
        ShortClick c;
        int n = 0;
        for (int i = 0; i < 200; i++) {
            const double t = i / 72.0;
            n += c.step(t >= 1 && t < 1 + down, other_at >= 0 && t >= other_at && t < other_at + 0.1, true, t, most);
        }
        return n;
    };
    check(made(0.10, -1, ShortClick::kLonger) == 1 && made(0.30, -1, ShortClick::kLonger) == 1 && made(0.45, -1, ShortClick::kLonger) == 0 && made(0.30, -1, ShortClick::kMost) == 0 && made(0.10, -1, ShortClick::kMost) == 1,
          "his short click may last 0.35 s, everybody else's 0.20 s");
    check(made(0.20, 1.05, ShortClick::kLonger) == 0 && made(0.20, 0.85, ShortClick::kLonger) == 0 && made(0.20, 1.12, ShortClick::kLonger) == 0, "never with the other stick's click near it");
}
void part_claims() {
    webless_trigger();
    grapple_trigger();
    stick_clicks();
    int bad = 0;
    for (const Row& r : kRows) {
        const bool own = std::find(std::begin(kNew), std::end(kNew), r.move) != std::end(kNew), state = std::find(std::begin(kByState), std::end(kByState), r.move) != std::end(kByState);
        const bool made = std::find(std::begin(kMade), std::end(kMade), r.move) != std::end(kMade);
        if ((r.next != 0) != ((own || state) && !made) || (own && state) || (made && !own && !state)) bad++, std::printf("  %s: to come %d, its own start %d, by what he does %d\n", r.name, r.next, own, state);
    }
    check(bad == 0, "every move to come (%d, %d of them made by now) is in this test: %d by a start of their own", static_cast<int>(std::size(kNew) + std::size(kByState)),
          static_cast<int>(std::size(kMade)), kNews);
    // any moves at all asking in one frame: one owner an input; one that does not ask (its option Off) changes nothing for the others
    Rng r(3);
    int two = 0, none = 0, off = 0, where = 0;
    for (int n = 0; n < 1000000; n++) {
        Claims c;
        c.begin();
        const int who = r.n(3);
        const Input in = static_cast<Input>(r.n(kInputs));
        const unsigned here = (1u << r.n(5)) | (r.p(0.5f) ? kFight : kCalm);
        Move asked[6];
        int k = 0;
        for (int i = 0; i < 6; i++) {
            const Move m = static_cast<Move>(r.n(kMoves));
            c.ask(who, m, here);
            const bool may = (row(m).where & here & kPlay) && (row(m).where & here & (kFight | kCalm));
            if (c.want[who].has(m) != may) where++;
            if (may && row(m).in == in) asked[k++] = m;
        }
        int owners = 0, highest = kMoves;
        for (int i = 0; i < k; i++) {
            bool again = false;
            for (int j = 0; j < i; j++) again = again || asked[j] == asked[i];
            if (again) continue;
            highest = std::min(highest, static_cast<int>(asked[i]));
            owners += row(asked[i]).kind == kOwns && c.mine(asked[i], who);
        }
        two += owners > 1;
        const Move w = winner(in, c.want[who]);
        bool some = false;
        for (int i = 0; i < k; i++) some = some || row(asked[i]).kind != kBeside;
        none += some && w == kNobody;
        if (w != kNobody && r.p(0.5f)) {   // the winner's option off: the next has it, as if there were no such row
            Claims d;
            d.begin();
            for (int i = 0; i < k; i++) if (asked[i] != w) d.ask(who, asked[i], here);
            off += winner(in, d.want[who]) != second(in, c.want[who]);
        }
    }
    check(two == 0 && none == 0, "a million frames of any moves at once: one owner an input, never two, never nobody");
    check(off == 0, "... one that does not ask (its option Off) takes no part");
    check(where == 0, "... and none asks where its row does not have it");
}
void part_table() {
    std::printf("-- the table\n");
    int bad = 0;
    for (const Pair& p : kPairs) {
        const Input a = row(p.over).in, b = row(p.under).in;
        const bool both = (a == kBoth && b == kHand);  // (both hands' move over one of them)
        if (p.over >= p.under && !both) bad++, std::printf("  the wrong way round: %s / %s\n", name(p.over), name(p.under));
        if (a != b && !both) bad++, std::printf("  not one input: %s / %s\n", name(p.over), name(p.under));
        if (p.why == nullptr || std::strlen(p.why) < 10) bad++;
        for (const Pair& q : kPairs) if (&p != &q && p.over == q.over && p.under == q.under) bad++, std::printf("  twice: %s / %s\n", name(p.over), name(p.under));
    }
    check(bad == 0, "each settled pair is one input's, the winner above, once, with its reason");
    bad = 0;
    for (const Row& r : kRows) {
        const bool texts = r.name && *r.name && r.start && *r.start && r.others && r.from && *r.from && r.where != 0;
        const bool dash = !texts || std::strstr(r.start, "\xe2\x80\x94") || std::strstr(r.name, "\xe2\x80\x94");
        if (dash) bad++, std::printf("  row %d\n", static_cast<int>(r.move));
        if (r.next && r.kind == kNothing) bad++;
    }
    check(bad == 0, "%d rows, each with its words, its place, its source", static_cast<int>(kMoves));
    // every input ends in something that always answers, or in nobody by meaning
    Set all;
    for (int m = 0; m < kMoves; m++) all.add(static_cast<Move>(m));
    int none = 0;
    for (int in = 0; in < kInputs; in++) none += winner(static_cast<Input>(in), all) == kNobody;
    check(none == 0, "every input has an owner in the table");
    // the log line: a few a minute, a pair not twice within half a minute, no more than its lines
    Teller t;
    char line[240];
    int lines = 0, most = 0, longest = 0;
    Rng r(5);
    std::vector<double> at;
    for (double now = 0; now < 1200; now += kFrame) {
        const Pair& p = kPairs[r.n(static_cast<int>(sizeof(kPairs) / sizeof(kPairs[0])))];
        if (!t.tell(r.n(3), p.over, p.under, now, line, sizeof(line))) continue;
        lines++;
        longest = std::max(longest, static_cast<int>(std::strlen(line)));
        at.push_back(now);
    }
    for (std::size_t i = 0; i < at.size(); i++) {
        int n = 0;
        for (std::size_t k = i; k < at.size() && at[k] - at[i] < 60.0; k++) n++;
        most = std::max(most, n);
    }
    check(lines > 40 && lines <= Teller::kLines && most <= 2 * Teller::kPerMinute && longest < 230, "the log: %d lines in 20 minutes of conflicts, %d a minute at most, %d long", lines, most, longest);
    Teller u;
    check(u.tell(1, kTrigFist, kTrigTap, 100, line, sizeof(line)) && std::string(line) == "1.0.1 hands: right, a fist over the web shot (open the hand to shoot)" &&
              !u.tell(1, kTrigFist, kTrigTap, 101, line, sizeof(line)) && !u.tell(1, kNobody, kTrigTap, 101, line, sizeof(line)), "... its words: %s", line);
}

// ================================================================================ a made-up moment of the game, for the real motion.cpp
struct Scene {
    MotionSettings st;
    MotionInput in;       // what the lead would give (fi, now, hands set each frame)
    std::vector<Vec3> foes;
    double until = 0;
};
struct Man {
    Vec3 at[2]{{-0.2f, 1.25f, -0.35f}, {0.2f, 1.25f, -0.35f}};
    Quat aim[2]{{0, 0, 0, 1}, {0, 0, 0, 1}};
    float trig[2] = {0, 0}, grip[2] = {0, 0};
    bool seen[2] = {true, true};
    Vec3 head{0, 1.6f, 0};
};
quest::FrameInfo frame_of(const Man& m) {
    quest::FrameInfo fi;
    fi.views_valid = true;
    fi.head = quest::Pose{m.head, Quat{0, 0, 0, 1}};
    for (int h = 0; h < 2; h++) {
        fi.hand_valid[h] = m.seen[h];
        fi.hand_grip[h] = fi.hand_aim[h] = quest::Pose{m.at[h], m.aim[h]};
    }
    fi.controls.left_trigger = m.trig[0], fi.controls.right_trigger = m.trig[1];
    fi.controls.left_grip = m.grip[0], fi.controls.right_grip = m.grip[1];
    return fi;
}
// What the lead gives together: a tutorial step, a card, a chase ... as tasm2vr.cpp and the game do (the pointer is never in play with
// the circles, a tutorial step, the photo or a boss's sign up; in a fight only for a card: its own condition, checked in test_claims.py)
void upstream(MotionInput& in, bool circles) {
    if (in.pointer_trigger && in.play && !in.menus) {
        const bool card = in.asks.card;
        if (circles || in.asks.tutorial != kTutNone || in.asks.photo || (in.asks.boss_target && !card) || (in.fighting && !card)) in.pointer_trigger = false;
    }
    // (one sign at a time: a fight's boss, a chase, someone falling are missions of their own)
    if (in.asks.chase) in.asks.boss_target = in.asks.falling = false;
    if (in.asks.boss_target) in.asks.falling = false;
    if (in.tap_fast) {  // (the mash is a takedown's own clip: no photo, chase, car, rescue or card in it)
        in.asks.photo = in.asks.chase = in.asks.falling = in.asks.card = in.asks.skill = false;
        in.asks.point = kPointNone;
        if (in.asks.tutorial == kTutCard || in.asks.tutorial == kTutMap || in.asks.tutorial == kTutJump) in.asks.tutorial = kTutNone, in.asks.tutorial_step = -1;
    }
    if (in.on_wall || in.climbing) in.in_air = false;
    if (in.swinging) in.in_air = true;
    if (in.fighting) in.on_wall = in.climbing = in.swinging = false;  // (web_taps.h FightLatch: he left it)
}
Scene random_scene(Rng& r, double now, std::uint32_t id) {
    Scene s;
    MotionInput& in = s.in;
    s.st.swing_style = r.p(0.25f) ? 1 : 0;
    s.st.web_taps = !r.p(0.15f);
    s.st.gestures = !r.p(0.08f);
    s.st.fight_long_web = !r.p(0.15f);
    s.st.left_handed = r.p(0.3f);
    in.play = !r.p(0.04f);
    in.menus = r.p(0.04f);
    in.fighting = r.p(0.45f);
    in.combat = in.fighting || r.p(0.1f);
    in.in_air = r.p(0.3f);
    in.swinging = !in.fighting && r.p(0.08f);
    in.on_wall = !in.fighting && r.p(0.08f);
    in.climbing = in.on_wall && r.p(0.6f);
    in.pointer_trigger = r.p(0.10f);
    in.a_prompt = r.p(0.20f);
    in.finisher_prompt = in.a_prompt && r.p(0.2f);
    in.engage = r.p(0.12f);
    in.fight_exit = !r.p(0.2f);
    PadAsks& a = in.asks;
    a.card = r.p(0.06f), a.card_id = id;
    a.photo = r.p(0.04f);
    a.skill = r.p(0.04f);
    a.chase = r.p(0.05f);
    a.falling = r.p(0.05f);
    if (a.falling && r.p(0.8f)) in.a_prompt = true;
    a.point = r.p(0.12f) ? (r.p(0.5f) ? kPointCar : kPointStill) : kPointNone;
    a.boss_target = r.p(0.06f);
    a.boss_fight = r.p(0.5f) ? 1 : 0;
    a.boss_live = !r.p(0.1f);
    if (r.p(0.12f)) {
        static const int kSteps[] = {8, 10, 2, 0x3f, 4, 0xc, 6, 0x10, 0x1f, 0x2b, 0x3d, 0x12, 0x23, 0x33};
        a.tutorial_step = kSteps[r.n(14)];
        a.tutorial = tutorial_wants(static_cast<std::uint32_t>(a.tutorial_step));
        if (a.tutorial == kTutCard) (a.tutorial_step == 0x2b ? a.skill : a.card) = true;
    }
    if (r.p(0.05f)) in.taps.kind = r.p(0.5f) ? kTapGroup : kTapShoot, in.taps.alone = true;
    if (r.p(0.05f)) in.tap_fast = in.tap_fast_alone = true;
    for (int h = 0; h < 2; h++) {
        in.climb_hand[h] = r.p(0.08f);
        in.web_at[h] = r.p(0.08f);
        in.engage_at[h] = r.p(0.7f);
        in.web_there[h] = !r.p(0.15f);
        const auto way = [&] { return along(look(r.u(-0.6f, 0.6f), r.u(-0.3f, 0.6f))) * 20.0f; };
        in.point_way[h] = way(), in.boss_way[h] = way();
    }
    for (int n = in.fighting ? r.n(4) : 0; n > 0; n--) s.foes.push_back(Vec3{r.u(-6, 6), 1.2f, r.u(-8, 2)});
    in.foe_n = r.p(0.1f) ? -1 : static_cast<int>(s.foes.size());
    upstream(in, in.taps.kind != kTapNone);
    s.until = now + r.u(0.3f, 2.5f);
    return s;
}

// ================================================================================ a trigger pulled: the table's owner = what motion.cpp did
struct TriggerSide {   // what the table's facts need of the past, kept beside the motion as it keeps its own
    bool seen_down[2] = {false, false};
    AskTrust still, map;
    double last_tap = -10, last_blow = -10, quiet = -10;
    bool was_fight = false;
};
Move fired(const MotionEvents& ev, const TriggerFacts& f, int h, bool style_down, int& many) {
    Move did = kNobody;
    const auto got = [&](bool on, Move m) { if (on && did != m) did = did == kNobody ? m : did, many++; };
    many = 0;
    got(ev.mash_tap[h], kTrigMash);
    got(ev.tutorial_tap_by == h, kTrigTutCard);
    got(ev.shutter[h], kTrigShutter);
    got(ev.web_long[h] == 1, kTrigLongNow);
    // (a hold past a tap is kTriggerHeld's, checked by itself; a clear pull let go at once is the same pull's shot)
    if (ev.web_long[h] != 2 && !ev.tap_late[h]) {
        got(ev.web_tap[h], kTrigTap);
        got(ev.web_shot[h] && ev.web_long[h] == 0, kTrigSwing);
        got(style_down && ev.web_long[h] == 0, kTrigSwing);
        got(ev.thwipped[h] && !ev.web_tap[h] && ev.engaged[h] != 2 && !f.menus, kTrigFightB);
    }
    got(ev.web_take[h], kTrigTakeWeb);
    got(ev.point_taken[h], f.falling && (f.boss || f.chase || !(f.gestures && f.fist)) ? kTrigFalling : f.boss ? kTrigBoss : f.chase ? kTrigChase : kTrigSign);
    return did;
}
void part_trigger(long thousand, unsigned seed) {
    std::printf("-- a trigger pulled: the table and motion.cpp\n");
    Rng r(seed);
    Motion m;
    TriggerSide k;
    Man man;
    double now = 100;
    Scene s = random_scene(r, now, 1);
    std::uint32_t id = 1;
    long compared = 0, owners[kMoves] = {}, twice = 0, pulls = 0;
    int per_pull[2] = {0, 0};      // the owning moves of this pull so far
    Move first[2] = {kNobody, kNobody};
    int plan[2] = {0, 0};          // frames until the trigger changes
    float before[2] = {0, 0};
    bool fight_before = false;
    double boss_since = -1;
    bool style_was[2] = {false, false};
    web_taps::Trigger let[2];      // (a fight's tap let back half way is let go)
    int card_taps = 0;
    long held[2] = {0, 0};
    for (long n = 0; n < thousand * 1000; n++) {
        bool changed = false;
        const int style = s.st.swing_style;
        if (now >= s.until) s = random_scene(r, now, ++id), changed = true, card_taps = s.in.asks.skill ? card_taps : 0;
        const bool style_flip = style != s.st.swing_style;  // (every trigger is spent then)
        MotionInput& in = s.in;
        // the hands: slow (no blows here), the triggers pulled in one frame or over a few
        for (int h = 0; h < 2; h++) {
            before[h] = man.trig[h];
            if (r.p(0.03f)) man.aim[h] = look(r.u(-2.8f, 2.8f), r.u(-0.9f, 1.3f));
            if (r.p(0.04f) && in.asks.point != kPointNone) man.aim[h] = look(std::atan2(-in.point_way[h].x, -in.point_way[h].z), std::asin(in.point_way[h].y / 20.0f));
            if (r.p(0.01f)) man.grip[h] = man.grip[h] > 0.5f ? 0.0f : 1.0f;
            if (r.p(0.002f)) man.seen[h] = !man.seen[h];
            if (plan[h] > 0) { plan[h]--; continue; }
            if (man.trig[h] < 0.3f) man.trig[h] = r.p(0.85f) ? 1.0f : r.u(0.31f, 0.54f), plan[h] = 1 + r.n(r.p(0.5f) ? 8 : 60);
            else man.trig[h] = man.trig[h] < 0.55f ? 1.0f : r.p(0.9f) ? 0.0f : r.u(0.31f, 0.54f), plan[h] = 1 + r.n(r.p(0.5f) ? 10 : 50);
        }
        const quest::FrameInfo fi = frame_of(man);
        const bool was_out[2] = {m.web_out(0), m.web_out(1)};
        in.fi = &fi, in.now = now, in.dt = static_cast<float>(kFrame);
        in.foes = s.foes.empty() ? nullptr : s.foes.data();
        in.scene_changed = changed && r.p(0.05f);
        for (int h = 0; h < 2; h++) in.web_held[h] = was_out[h] && r.p(0.5f), in.web_dir[h] = along(man.aim[h]);
        m.configure(s.st);
        PadOut out;
        const bool asked = in.play && !in.menus;
        const bool circles = !in.menus && in.taps.kind != kTapNone && in.taps.alone;
        const int tut = asked ? in.asks.tutorial : kTutNone;
        const bool tut_fight = tut == kTutWeb || tut == kTutBlow || tut == kTutDodge;
        const bool fighting = in.fighting || tut_fight;
        if (!(asked && in.asks.boss_target)) boss_since = -1;
        else if (boss_since < 0) boss_since = now;
        // (the motion's trust in the helicopter's sign, four pulls)
        const bool still = k.still.step(asked && in.asks.point == kPointStill && !in.fighting);
        const bool map = k.map.step(tut == kTutMap && !circles && !in.asks.photo, static_cast<std::uint32_t>(in.asks.tutorial_step));
        // (the arms are the swing's: motion.cpp m_quiet_until)
        const auto arms = [&] {
            return in.swinging || in.on_wall || m.web_out(0) || m.web_out(1) || m.trigger_down(0) || m.trigger_down(1) || (in.in_air && !(in.combat || fighting)) ||
                   circles || (asked && in.asks.photo);
        };
        if (arms()) k.quiet = now + 0.37;
        const bool quiet = now < k.quiet;
        const MotionEvents ev = m.update(in, out);
        // (whichever sign that pull was: with two up the motion counts more than this sees)
        for (int h = 0; h < 2; h++) if (still && let[h].down == false && man.trig[h] >= 0.3f) k.still.presses++;
        k.map.presses += map && ev.tutorial_tap_by >= 0;
        const bool fight_flip = in.fighting != fight_before;
        bool tapped[2];
        for (int h = 0; h < 2; h++) tapped[h] = let[h].step(man.trig[h]);
        for (int h = 0; h < 2; h++) {
            const float t = man.trig[h];
            const bool style_now = s.st.swing_style != 0 && m.trigger_down(h) && !(in.pointer_trigger && (out.value[2] == 0 || man.trig[1 - h] >= 0.3f));
            TriggerFacts f;
            f.play = in.play, f.menus = in.menus, f.gestures = s.st.gestures, f.body = in.play && s.st.gestures;
            f.fight = in.fighting, f.tut_fight = tut_fight, f.taps_on = s.st.web_taps, f.physics = s.st.swing_style == 0;
            f.pointer = in.pointer_trigger, f.circles = circles, f.mash = asked && in.tap_fast && in.tap_fast_alone && !circles;
            const bool a_prompt0 = in.a_prompt || (circles && in.taps.kind == kTapShoot) || (asked && in.asks.card) || (asked && in.asks.photo);
            const bool skill = asked && in.asks.skill && !a_prompt0 && !in.in_air && !in.climbing && !in.fighting;
            f.tut_card = !circles && !in.asks.photo && (map || (tut == kTutCard && ((asked && in.asks.card) || skill)));
            f.photo = asked && in.asks.photo;
            f.falling = asked && in.asks.falling && in.a_prompt && !in.finisher_prompt && !in.fighting;
            f.chase = asked && in.asks.chase;
            f.sign = (asked && in.asks.point == kPointCar && !in.fighting) || still;
            f.at_sign = aims_at(along(man.aim[h]), in.point_way[h]);
            f.taps_over = s.st.web_taps && !fighting && !in.in_air && now - k.last_tap < 0.50;
            f.engage = asked && in.engage && !fighting && !in.in_air && !in.swinging && !in.on_wall && !in.climbing, f.at_engage = in.engage_at[h];
            f.tut_jump = tut == kTutJump && !circles && !f.photo;
            f.valid = man.seen[h], f.busy = in.climb_hand[h], f.fist = m.fist(h);
            f.power = (n / 977 + h) % 3 == 0;  // (item 89b: a closed hand's trigger is that power's, and nothing of the motion's)
            const bool boss_up = asked && in.asks.boss_target && in.asks.boss_live;
            f.boss = boss_up && !f.mash && (in.asks.boss_fight == 1 || aims_at(along(man.aim[h]), in.boss_way[h]));
            f.on_web = in.web_at[h];
            if (s.st.fight_long_web && in.fight_exit && in.foe_n >= 0 && in.web_there[h] && !(in.foe_n > 0 && s.foes.empty()))
                f.aim = web_hold::aim_of(man.at[h], along(man.aim[h]), in.foes, in.foe_n, (h == 1 && ev.web_tap[0]) || now - k.last_tap < web_hold::kHotFor || now - k.last_blow < web_hold::kHotFor);
            const Set want = trigger_wants(f);
            Move owner = winner(kTrigger, want);
            int many = 0;
            const Move did = fired(ev, f, h, style_now && !style_was[h], many);
            if (many > 1 && did != kTrigBoss && did != kTrigChase) differs("two things at once, first %s | n %ld web %d shot %d thwip %d taps %d fight %d tut %d", name(did), n, ev.web_tap[h], ev.web_shot[h], ev.thwipped[h], s.st.web_taps, in.fighting, tut), twice++;
            // one pull, one owner: whatever it was held across
            if (t < 0.3f || !let[h].down || style_flip) per_pull[h] = 0, first[h] = kNobody;
            if (did != kNobody && row(did).kind == kOwns && did != kTrigChase && did != kTrigBoss) {
                if (++per_pull[h] > 1 && did != first[h]) twice++, differs("one pull did two things: %s, then %s | n %ld style %d fight %d tut %d t %.2f before %.2f", name(first[h]), name(did), n, s.st.swing_style, in.fighting, tut, t, before[h]);
                first[h] = did;
            }
            // held on past a tap in a fight: a long web past them all, else the B it began as
            if (ev.tap_held[h] && in.play && !in.menus) {
                HeldFacts q;
                if (s.st.fight_long_web && in.fight_exit && in.foe_n >= 0 && in.web_there[h] && !(in.foe_n > 0 && s.foes.empty()))
                    q.aim = web_hold::aim_of(man.at[h], along(man.aim[h]), in.foes, in.foe_n, false);
                const bool sign = in.pointer_trigger || !let[h].down || f.boss || f.chase || f.falling || f.photo || circles || f.mash || f.tut_card || (f.sign && f.at_sign) || in.climb_hand[h] || m.fist(h) || !man.seen[h];
                if (!sign && fighting) {
                    const Move o = winner(kTriggerHeld, held_wants(q));
                    held[o == kHeldLong]++;
                    if ((o == kHeldLong) != (ev.web_long[h] == 2)) differs("held: the table %s, the code %d | n %ld aim %d fight %d tut %d", name(o), ev.web_long[h], n, q.aim, in.fighting, tut);
                }
            }
            style_was[h] = style_now;
            card_taps += did == kTrigTutCard;
            // a clean pull: let go before, all at once, nothing of that hand's still out
            const bool clean = before[h] < 0.3f && t > 0.55f && !was_out[h] && !in.scene_changed && !fight_flip && !style_flip && man.seen[h];
            if (!clean) continue;
            pulls++;
            if (!in.play || in.menus) {  // (a screen: the pointer's alone where it points at it; past it nothing of play's)
                if (f.pointer && (did != kNobody || (out.value[2] != 0 && !in.climb_r2))) differs("a pull at a screen: %s, R2 %d | n %ld", name(did), out.value[2] != 0, n);
                compared++, owners[kTrigScreen]++;
                continue;
            }
            if (in.asks.point == kPointStill && !in.fighting && k.still.presses >= 3) continue;   // (the same for a helicopter's: both hands' pulls count)
            if (f.tut_card && card_taps >= kAskTries - 1) continue;  // (four taps not taken and the triggers are his again: AskTrust)
            if (owner == kTrigFightB && quiet) continue;   // (web_taps Off: the third of a second after a swing or the air has no B)
            if (owner == kTrigBoss && now - boss_since > 1.0) continue;  // (a sign not taken in 5 s of asking is not believed: pad_asks.h)
            Move want_did = owner;
            if (owner == kTrigScreen || owner == kTrigHandBusy || owner == kTrigFist || owner == kTrigPower || owner == kTrigTapsOver || owner == kTrigCircles) want_did = kNobody;
            if (owner == kTrigBoss || owner == kTrigChase) {  // (asked for until the game takes it: its press may come later)
                if (did != kNobody && did != owner) differs("%s, the code %s | n %ld", name(owner), name(did), n);
                compared++, owners[owner]++;
                continue;
            }
            if (owner == kTrigLongNow && !f.physics) want_did = kNobody;  // (its own style: a fifth of a second later: held; let go: the shot)
            // in the game's own style the engage sign takes the pull alone
            if (owner == kTrigSwing && !f.physics && want.has(kTrigEngage) && ev.engaged[h] == 2) want_did = kNobody;
            if (owner == kTrigTutCard && did == kNobody && ev.tutorial_tap_by == 1 - h) want_did = kNobody;  // (both at once: one tap)
            if (owner == kTrigSign && did == kNobody && ev.point_taken[1 - h]) continue;  // (both at once: one press)
            compared++;
            if (owner >= 0) owners[owner]++;
            if (did != want_did)
                differs("the table %s, the code %s | n %ld play %d menus %d fight %d tut %d fist %d circles %d mash %d card %d photo %d fall %d chase %d boss %d sign %d,%d aim %d style %d air %d | last tap %.2f, engage %d %d r2 %d busy %d other %.2f",
                        name(owner), name(did), n, in.play, in.menus, in.fighting, tut, f.fist, circles, f.mash, f.tut_card, f.photo, f.falling, f.chase, f.boss, f.sign, f.at_sign, f.aim, s.st.swing_style, in.in_air, now - k.last_tap, f.engage, ev.engaged[h], out.value[2] != 0, f.busy, man.trig[1 - h]);
            // beside it
            const bool engage = want.has(kTrigEngage) && owner == kTrigSwing;
            if (engage != (ev.engaged[h] == 2)) differs("the engage sign beside %s: table %d, code %d | n %ld tut %d style %d card %d", name(owner), engage, ev.engaged[h], n, tut, s.st.swing_style, f.tut_card);
        }
        // the past, as the motion keeps it
        for (int h = 0; h < 2; h++) {
            if (ev.web_tap[h]) k.last_tap = now;
            if (ev.punched[h]) k.last_blow = now;
            if (s.st.web_taps && !fighting && !in.in_air && now - k.last_tap < 0.50 && tapped[h]) k.last_tap = now;
        }
        if (arms()) k.quiet = now + 0.37;
        fight_before = in.fighting;
        now += kFrame;
    }
    no_difference("a trigger's owner", compared);
    std::printf("  pulls %ld, by owner:", pulls);
    int kinds = 0;
    for (int i = 0; i < kMoves; i++) if (kRows[i].in == kTrigger && owners[i]) std::printf(" %s %ld,", kRows[i].name, owners[i]), kinds++;
    std::printf("\n");
    int starved = 0;
    for (int i = 0; i < kMoves; i++) {
        if (kRows[i].in != kTrigger || kRows[i].next || kRows[i].kind == kBeside || i == kTrigPhone || i == kTrigPistol || i == kTrigSplat || i == kTrigBomb || i == kTrigStrike || i == kTrigWebless || i == kTrigGliderGun) continue;  // (the splat: its two pulls never reach motion.cpp: powers_glue_test; the pistol: motion.cpp sees a hand that holds something; pistol_glue_test.cpp plays it)
        if (owners[i] < 20) starved++, std::printf("  starved: %s (%ld)\n", kRows[i].name, owners[i]);
    }
    check(starved == 0 && twice == 0, "none of today's %d is starved, no pull does two things", kinds);
    check(held[0] > 20 && held[1] > 20, "held on in a fight: %ld stay B, %ld a long web past them all", held[0], held[1]);
}

// ================================================================================ A pressed
void part_a(long thousand, unsigned seed) {
    std::printf("-- A pressed: the table and motion.cpp\n");
    Rng r(seed);
    double now = 100;
    std::uint32_t id = 1;
    long compared = 0, owners[kMoves] = {};
    for (long n = 0; n < thousand * 1000;) {
        Scene s = random_scene(r, now, ++id);
        MotionInput& in = s.in;
        Motion m;
        m.configure(s.st);
        Man man;
        const bool twice = r.p(0.35f);  // (1.0.1, M4: tapped, and tapped again: soon enough or not)
        const int press = 6 + r.n(10), held = twice ? 2 + r.n(12) : 2 + r.n(60), again = press + held + 2 + r.n(20), frames = twice ? again + 24 : press + held + 10;
        const float lx = r.p(0.4f) ? r.u(-1, 1) : 0, ly = r.p(0.4f) ? r.u(-1, 1) : 0;
        const bool across = r.p(0.05f);
        bool a_was = false, flipped = false;
        for (int k = 0; k < frames; k++, n++) {
            quest::FrameInfo fi = frame_of(man);
            const bool second = twice && k >= again, down = (k >= press && k < press + held) || (second && k < again + 14);
            (s.st.left_handed ? fi.controls.x : fi.controls.a) = down;
            (s.st.left_handed ? fi.controls.right_x : fi.controls.left_x) = lx;
            (s.st.left_handed ? fi.controls.right_y : fi.controls.left_y) = ly;
            in.fi = &fi, in.now = now, in.dt = static_cast<float>(kFrame);
            in.foes = s.foes.empty() ? nullptr : s.foes.data();
            in.scene_changed = across && k == press;
            PadOut out;
            const MotionEvents ev = m.update(in, out);
            const bool asked = in.play && !in.menus;
            const bool circles = !in.menus && in.taps.kind != kTapNone && in.taps.alone;
            const int tut = asked ? in.asks.tutorial : kTutNone;
            AFacts f;
            f.play = in.play, f.menus = in.menus, f.air = in.in_air, f.climbing = in.climbing;
            f.spent = across && !second;
            f.second_tap = second && !across && (again - press) * kFrame <= 0.35 && s.st.air_flip;
            f.prompt = in.a_prompt || (circles && in.taps.kind == kTapShoot) || (asked && (in.asks.card || in.asks.photo || in.asks.items));
            f.skill = asked && in.asks.skill && !f.prompt && !in.in_air && !in.climbing && !in.fighting;
            f.chase = asked && in.asks.chase, f.circles = circles, f.tut_jump = tut == kTutJump && !circles && !in.asks.photo;
            const Move owner = winner(kButtonA, a_wants(f));
            if (down && !a_was) {
                Move did = kNobody;
                int dids = 0;
                const auto got = [&](bool on, Move w) { if (on) did = did == kNobody ? w : did, dids++; };
                got(out.value[14] != 0, kAGame);
                got(ev.skill_pressed, kASkill);
                got(asked && in.asks.chase && ev.chase_ask, kAChase);
                got(ev.climb_jump, kAClimb);
                got(ev.a_jumped, kAJump);
                got(ev.tutorial_r2_by == 2, kATutJump);
                compared++;
                if (owner >= 0) owners[owner]++;
                const Move want = owner == kASpent || owner == kAFlip || owner == kAFlipTap ? kNobody : owner;
                if ((owner == kAFlipTap) != (ev.flip != 0)) differs("two taps: the table %s, a flip at once %d | n %ld apart %d across %d mash %d chase %d tut %d fight %d reach %d", name(owner), ev.flip, n, again - press, across, in.tap_fast, asked && in.asks.chase, tut, in.fighting, in.asks.point);
                if (did != want || dids > 1) differs("the table %s, the code %s, %d at once | n %ld play %d menus %d air %d climb %d prompt %d skill %d chase %d tut %d", name(owner), name(did), dids, n,
                                                     in.play, in.menus, in.in_air, in.climbing, f.prompt, f.skill, f.chase, tut);
            }
            if (ev.flip && !flipped) {
                flipped = true;
                if (owner != kAFlip && owner != kAFlipTap) differs("a flip, the table %s | n %ld", name(owner), n);
            }
            a_was = down;
            now += kFrame;
        }
    }
    no_difference("A's owner", compared);
    int starved = 0;
    for (int i = 0; i < kMoves; i++) {
        if (kRows[i].in != kButtonA || kRows[i].next || i == kAPhone || i == kAGliderOff) continue;
        std::printf("  %s %ld\n", kRows[i].name, owners[i]);
        if (owners[i] < 5) starved++;
    }
    check(starved == 0, "none of today's is starved");
}
// ================================================================================ one hand's stroke, or a shove
// The same stroke twice through the real motion: once in a plain fight (is it a blow, a push at all?), once with what else is up. The
// table, told what the stroke is and what is up, says who has it.
struct Stroke {
    int hand = 1;
    bool fist = true;
    Vec3 from, way;            // unit
    float top = 3, far = 0.45f;  // m/s, m
    int begins = 24;           // frame
};
struct Up {
    bool mash = false, finisher = false, quiet = false, web = false, full = false, calm = false;
    bool dive = false, down = false;  // (item 99) he falls in a fight with one before him; one lies before him
    int warn = 0;     // 1 toward the stroke, 2 the other way
    int arrow = 0;    // 1 the stroke's way, 2 the other way
};
struct Got {
    bool blow = false, push = false, mash = false, finisher = false, waits = false, counter = false, block = false, swept = false;
    bool dive = false, ground = false, hammer = false;
    int x = 0, y = 0, a = 0;     // presses that went to the game
};
Got play(const Stroke& k, const Up& u, int side) {
    Motion m;
    MotionSettings st;
    m.configure(st);
    Man man;
    MotionInput in;
    Got g;
    double now = 100;
    Vec3 at = k.from;
    float gone = 0;
    bool was[3] = {false, false, false};
    const int o = 1 - k.hand;
    in.play = true;
    for (int n = 0; n < 90; n++, now += kFrame) {
        float v = 0;
        if (n >= k.begins && gone < k.far) {
            const float t = gone / k.far;
            v = std::max(0.8f, k.top * std::sqrt(std::max(0.0f, std::min(1.0f, std::min(t, 1 - t) * 5 + 0.15f))));
            const float s = std::min(v * static_cast<float>(kFrame), k.far - gone);
            at = at + k.way * s, gone += s;
        }
        man.at[k.hand] = at;
        man.grip[k.hand] = k.fist ? 1.0f : 0.0f;
        man.grip[o] = 0;
        const quest::FrameInfo fi = frame_of(man);
        in.fi = &fi, in.now = now, in.dt = static_cast<float>(kFrame);
        in.fighting = in.combat = !u.calm;
        in.in_air = u.quiet || u.dive;
        in.dives = u.dive, in.downed = u.down;
        in.swinging = u.web;
        in.climb_hand[k.hand] = u.full;
        in.tap_fast = in.tap_fast_alone = u.mash;
        in.a_prompt = in.finisher_prompt = u.finisher && n >= 10;
        in.warns = moves::Warnings{};
        if (u.warn != 0 && n >= 12) {
            moves::Warn w;
            w.enemy = 7;
            w.at = 100 + 12 * kFrame;
            w.way = moves::flat_unit(u.warn == 1 ? k.way : k.way * -1.0f);
            in.warns.add(w);
        }
        in.qte = QteSeen{};
        if (u.arrow != 0 && n >= 12) {
            in.qte.swipe = kQteSwipe;
            static const int kBack[5] = {kQteNone, 0, 0, 0, 0};
            (void)kBack;
            in.qte.side = side;
            in.qte.clock = static_cast<std::uint32_t>(n);
        }
        PadOut out;
        const MotionEvents ev = m.update(in, out);
        const int h = k.hand;
        g.blow = g.blow || ev.punched[h];
        g.mash = g.mash || ev.mash_tap[h];
        g.finisher = g.finisher || ev.finisher_by != 0;
        g.waits = g.waits || ev.finisher_wait;
        g.counter = g.counter || ev.counter_strike[h];
        g.block = g.block || ev.blocked[h];
        g.push = g.push || (ev.countered[h] && !ev.counter_strike[h] && !ev.blocked[h]);
        g.swept = g.swept || ev.swipe.swept[h];
        g.dive = g.dive || ev.dive[h], g.ground = g.ground || ev.ground[h], g.hammer = g.hammer || (ev.punched[h] && ev.stroke[h] == moves::kStrokeHammer);
        const bool is[3] = {out.value[15] != 0, out.value[13] != 0, out.value[14] != 0};
        g.x += is[0] && !was[0], g.y += is[1] && !was[1], g.a += is[2] && !was[2];
        std::copy(is, is + 3, was);
    }
    return g;
}
void part_hand(long thousand, unsigned seed) {
    std::printf("-- a stroke or a shove: the table and motion.cpp\n");
    Rng r(seed);
    long frames = 0, compared = 0, owners[kMoves] = {};
    while (frames < thousand * 1000) {
        Stroke k;
        k.hand = r.n(2);
        k.fist = r.p(0.7f);
        const float yaw = r.u(-1.5f, 1.5f), pitch = r.p(0.7f) ? r.u(-0.4f, 0.4f) : r.u(-1.3f, 1.3f);
        k.way = along(look(yaw, pitch));
        k.from = Vec3{(k.hand ? 0.18f : -0.18f) - k.way.x * 0.12f, r.u(1.2f, 1.45f), -0.25f - k.way.z * 0.10f};
        k.top = r.u(1.0f, 5.5f), k.far = r.u(0.08f, 0.6f);
        k.begins = 20 + r.n(10);
        Up u;
        u.mash = r.p(0.12f), u.finisher = r.p(0.2f), u.quiet = r.p(0.08f), u.web = r.p(0.06f), u.full = r.p(0.08f);
        u.calm = u.quiet || u.web;
        u.warn = r.p(0.3f) ? 1 + r.n(2) : 0;
        int side = kQteNone;
        if (r.p(0.15f)) {
            // the arrow the stroke's own way, or the other
            u.arrow = 1 + r.n(2);
            const float x = k.way.x, y = k.way.y;
            const int own = std::fabs(x) >= std::fabs(y) ? (x > 0 ? kQteRight : kQteLeft) : (y > 0 ? kQteUp : kQteDown);
            const int other = own == kQteRight ? kQteLeft : own == kQteLeft ? kQteRight : own == kQteUp ? kQteDown : kQteUp;
            const float share = std::max(std::fabs(x), std::fabs(y));
            if (u.arrow == 1 && share < 0.80f) u.arrow = 2;
            side = u.arrow == 1 ? own : other;
        }
        // (as the frame has them: the air attack never beside a sign of the game's, a fallen one only while he stands; tasm2vr.cpp combat51_inputs)
        u.dive = r.p(0.15f) && !u.mash && !u.finisher && !u.calm && !u.full && u.arrow == 0;
        u.down = r.p(0.20f) && !u.dive && !u.calm;
        const Got plain = play(k, Up{}, kQteNone);
        const Got g = play(k, u, side);
        frames += 180;
        HandFacts f;
        f.blow = plain.blow, f.push = plain.push;
        f.full = u.full, f.web = u.web, f.quiet = u.quiet, f.mash = u.mash, f.finisher = u.finisher;
        f.dive = u.dive, f.ground = u.down && plain.hammer;
        f.warned = u.warn == 1 && !u.calm, f.swept = u.arrow == 1 && (g.swept || k.top < 1.4f || k.far < 0.2f);
        if (u.arrow == 1 && !f.swept) f.swept = true;
        if (!f.blow && !f.push) {  // (nothing in a fight: nothing with anything up, but the mash's own shorter strokes, a block, a sweep, a harder judge)
            if (g.blow) differs("no blow by itself, a punch here | mash %d fin %d", u.mash, u.finisher);
            continue;
        }
        if (f.push && f.warned) f.block = g.block;
        if (u.down && !f.ground && g.ground) differs("%s", "no hammer blow, and the ground blow all the same");
        const Move owner = winner(kHand, hand_wants(f));
        compared++;
        if (owner >= 0) owners[owner]++;
        const char* bad = nullptr;
        const int presses = g.x + g.y + g.a;
        switch (owner) {
            case kHandSwept: if (g.blow || g.push || g.counter || g.finisher || g.mash) bad = "something beside the arrow"; break;
            case kHandFull: case kHandWeb: case kHandQuiet: if (g.blow || g.push || g.counter || g.finisher || presses) bad = "something from a hand that rests"; break;
            case kHandMash: if (g.mash != k.fist || g.blow || g.push || g.block || g.counter || g.finisher || g.y || g.a) bad = "not the mash alone"; break;
            case kHandFinisher: if (!(g.finisher || g.waits) || g.blow || g.counter || g.x) bad = "not the finisher alone"; break;
            case kHandCounter: if (!(g.counter || g.block) || g.blow || g.x || g.y != 1) bad = "not the counter alone"; break;
            case kHandDive: if (!g.dive || g.blow || g.counter || g.block || g.push || g.ground || presses) bad = "not the air attack alone"; break;
            case kHandGround: if (!g.ground || g.blow || g.counter || g.block || g.dive || presses) bad = "not the ground blow alone"; break;
            case kHandPunch: if (g.dive || g.ground || !g.blow || g.counter || g.block || g.finisher || g.mash || g.x != 1 || g.y || g.a) bad = "not a punch alone"; break;
            case kHandBlock: case kHandPalm: if (!(g.push || g.block) || g.x || g.a || g.y != 1) bad = "not one counter"; break;
            default: bad = "no owner";
        }
        if (bad && (u.dive || u.down)) std::printf("  (falls %d, one lies %d; dive %d, ground %d)\n", u.dive, u.down, g.dive, g.ground);
        if (bad) differs("%s: %s | fist %d top %.1f far %.2f way %.2f %.2f %.2f up: mash %d fin %d quiet %d web %d full %d warn %d arrow %d; got blow %d push %d mash %d fin %d waits %d counter %d block %d swept %d; x %d y %d a %d", name(owner), bad,
                         k.fist, k.top, k.far, k.way.x, k.way.y, k.way.z, u.mash, u.finisher, u.quiet, u.web, u.full, u.warn, u.arrow, g.blow, g.push, g.mash, g.finisher, g.waits, g.counter, g.block, g.swept, g.x, g.y, g.a);
    }
    no_difference("a stroke's owner", compared);
    int starved = 0;
    for (int i = 0; i < kMoves; i++) {
        if (kRows[i].in != kHand || !owners[i]) continue;
        std::printf("  %s %ld\n", kRows[i].name, owners[i]);
    }
    for (const Move w : {kHandSwept, kHandFull, kHandWeb, kHandQuiet, kHandMash, kHandFinisher, kHandCounter, kHandDive, kHandGround, kHandPunch, kHandPalm}) if (owners[w] < 5) starved++, std::printf("  starved: %s\n", name(w));
    check(starved == 0, "none of today's is starved");
}

// ================================================================================ a grip closing: the frame's order against the table
// The machines of tasm2vr.cpp's frame, each the real one, in the frame's order (phone_frame, mask_frame, climb_hands, the motion,
// phys_web_hands: test_claims.py reads that order and the phone's words in the file); each is also asked alone, without the others:
// that is what the table is told.
struct Gripper {
    // the phone (phone_frame)
    bool phone_down = true, phone_held = false;
    MaskGesture mask;
    LatchState latch;
    NearGrip near_grip;
    LookGrip look_grip;
    bool take_down = true, take_on = false, fist = false;
};
struct GripWorld {
    float hip_back = -1, hip_down = 0.8f, hip_side = 0;  // m behind the eyes' plane ... (behind_hip)
    float head[3] = {0.3f, -0.4f, -0.4f};                // the hand in the head's axes (the mask)
    float wall = -1;                                     // m from the palm, negative none; right on it under 6 cm
    bool other_web = false, own_web = false, air = false, fight = false, own_shot_first = true;
    float speed = 0.3f;
    float trigger = 0;
};
bool behind(const GripWorld& w) { return w.hip_back > 0.05f && w.hip_down > 0.40f && w.hip_down < 1.20f && std::fabs(w.hip_side) < 0.45f; }
Move grip_frame(Gripper& g, const GripWorld& w, float grip, double now, bool with_phone, bool with_mask, bool with_wall, bool with_webs) {
    Move took = kNobody;
    // phone_frame
    const bool down = g.phone_down ? grip > 0.35f : grip > 0.7f;
    const bool edge = down && !g.phone_down;
    g.phone_down = down;
    if (with_phone && edge && !g.phone_held && !w.fight && behind(w) && !(w.air && w.speed > 1.5f) && !(with_webs && (w.own_web || w.other_web || g.take_on)) && w.trigger <= 0.35f) g.phone_held = true, took = kGripPhone;
    // mask_frame
    float after = grip;
    if (with_mask) {
        MaskIn in;
        in.on = in.live = true, in.play = !g.phone_held, in.fight = w.fight, in.dt = static_cast<float>(kFrame);
        MaskHandIn& a = in.hand[1];
        a.valid = true;
        std::copy(w.head, w.head + 3, a.at);
        a.speed = w.speed, a.grip = grip, a.trigger = w.trigger;
        a.taken = (with_wall && (g.latch.latched || (w.wall >= 0 && w.wall <= kClimbReach))) || (with_webs && (w.own_web || g.take_on || w.other_web));
        const unsigned ev = g.mask.step(in);
        if (ev & kMaskGrab) took = kGripMask;
        if (g.mask.hand_busy(1)) after = 0;
    }
    // climb_hands
    const bool own = with_webs && w.own_web, near_other = with_webs && w.other_web;
    if (with_wall) {
        const float shut = g.phone_held ? 0.0f : after;
        const bool right_on = w.wall >= 0 && w.wall <= kClimbReach;
        const bool on = near_grip_step(g.near_grip, g.latch, right_on, with_mask && g.mask.waits[1] ? -1.0f : w.wall, w.speed, w.speed, shut, now);
        LatchIn li;
        li.may = !climb_phone_bars(g.phone_held, with_phone, behind(w), g.latch.latched);
        li.fight = w.fight, li.web = own || g.take_on || near_other, li.on = on, li.grip = shut, li.speed = w.speed, li.now = now;
        if (latch_step(g.latch, li) == LatchEvent::kTaken) took = kGripWall;
    }
    // the motion
    const bool fist_was = g.fist;
    g.fist = !g.latch.latched && !(with_mask && g.mask.hand_busy(1)) && !g.phone_held && grip_closed(g.fist, after);
    // phys_web_hands
    if (with_webs) {
        const bool td = g.take_down;
        g.take_down = after > (td ? 0.35f : 0.55f);
        const bool pressed = g.take_down && !td;
        if (near_other && !w.fight && pressed && !g.latch.latched && !g.phone_held) g.take_on = true, took = kGripOtherWeb;
        if (g.look_grip.step(after, g.latch.latched || g.phone_held || g.take_on, own && !w.fight, w.own_shot_first ? now - 1.0 : now + 9.0, now) && took == kNobody && pressed) took = kGripOwnWeb;
    }
    if (took == kNobody && g.fist && !fist_was) took = kGripFist;
    return took;
}
void part_grip(long thousand, unsigned seed) {
    std::printf("-- a grip closing: the table and the frame's own order\n");
    Rng r(seed);
    long frames = 0, compared = 0, owners[kMoves] = {}, several = 0;
    while (frames < thousand * 1000) {
        GripWorld w;
        w.fight = r.p(0.25f), w.air = r.p(0.3f);
        w.speed = r.p(0.7f) ? r.u(0, 0.8f) : r.u(0, 4);
        if (r.p(0.35f)) w.hip_back = r.u(-0.05f, 0.25f), w.hip_down = r.u(0.3f, 1.3f), w.hip_side = r.u(-0.5f, 0.5f);
        else if (r.p(0.5f)) w.head[0] = r.u(-0.15f, 0.15f), w.head[1] = r.u(-0.3f, 0.1f), w.head[2] = r.u(-0.22f, 0.07f);
        if (r.p(0.4f)) w.wall = r.p(0.4f) ? r.u(0, 0.06f) : r.u(0, 0.35f);
        w.other_web = !w.fight && r.p(0.15f);
        w.own_web = !w.fight && !w.other_web && r.p(0.2f);
        w.own_shot_first = r.p(0.8f);
        if (w.own_web) w.trigger = 1;
        // the grip closes over one to six frames
        const float step = r.p(0.5f) ? 1.0f : r.u(0.16f, 0.6f);
        const auto run = [&](bool phone, bool mask, bool wall, bool webs) {
            Gripper g;
            double now = 100;
            Move first = kNobody, last = kNobody;
            int real = 0;
            float grip = 0;
            for (int n = 0; n < 30; n++, now += kFrame) {
                if (n >= 8) grip = std::min(1.0f, grip + step);
                const Move t = grip_frame(g, w, grip, now, phone, mask, wall, webs);
                if (t == kNobody) continue;
                if (t != kGripFist) real++;
                if (first == kNobody) first = t;
                last = t;
            }
            frames += 30;
            // (a fist for the few frames until the grip is far enough in for the phone or the mask is that grip's way there)
            if (real > 1) several++, differs("one grip took two things | %s then %s", name(first), name(last));
            return real ? last : first;
        };
        const Move did = run(true, true, true, true);
        GripFacts f;
        f.play = true, f.fight = w.fight;
        f.at_phone = run(true, false, false, false) == kGripPhone;
        f.mask = run(false, true, false, false) == kGripMask;
        f.wall = run(false, false, true, false) == kGripWall;
        const Move web = run(false, false, false, true);
        f.other_web = web == kGripOtherWeb || w.other_web;
        f.own_web = w.own_web;
        f.at_hip = behind(w), f.on_wall = w.wall >= 0 && w.wall <= kClimbReach;
        Set want = grip_wants(f);
        Move owner = winner(kGrip, want);
        if (owner == kGripOwnWeb && web != kGripOwnWeb) owner = kGripFist;  // (closed before the shot: a fist on a web)
        compared++;
        if (owner >= 0) owners[owner]++;
        if (did != owner)
            differs("the table %s, the frame %s | fight %d air %d speed %.1f hip %d wall %.2f web %d %d mask %d step %.2f", name(owner), name(did), w.fight, w.air, w.speed, behind(w), w.wall, w.own_web, w.other_web, f.mask, step);
    }
    no_difference("a grip's owner", compared);
    int starved = 0;
    for (const Move w : {kGripPhone, kGripWall, kGripOtherWeb, kGripOwnWeb, kGripMask, kGripFist}) {
        std::printf("  %s %ld\n", name(w), owners[w]);
        if (owners[w] < 20) starved++;
    }
    check(starved == 0 && several == 0, "none of today's is starved, no grip takes two things");
}
// ================================================================================ the starts of the moves to come
// A gesture is a path of both hands (places from the neck), grips, triggers, the knees, the clicks. Each of the new ones is played in
// every situation, by either hand, seated, with the phone in the other hand, by bodies of every size; beside it run today's own
// machines (the real motion, mask, Spider-Sense) and every other start: what begins, and what begins that should not.
struct Key {
    double t;                  // s
    float l[3], r[3];          // side, up, ahead
    float gl, gr, tl, tr;      // grips, triggers
};
struct Gesture {
    const char* name;
    Move move;                 // the new one it is (kNobody: one of today's)
    unsigned where;            // where it is played (Where bits: a place and kFight / kCalm)
    int hands;                 // 1: by either hand (the path is the right one's); 2
    std::vector<Key> path;
    unsigned flags = 0;
    std::vector<Key> rest{};     // the other hand's own movement meanwhile (its keys' right hand, mirrored); none: `path`'s left
    unsigned rest_where = ~0u;   // ... and where that is done
};
enum Flag : unsigned {
    kBends = 1, kPalmOut = 2, kFlicks = 4, kOnBody = 8, kAtMouth = 16, kPhoneOther = 32, kZipped = 128, kSameMan = 256, kClick = 512, kTapsA = 1024,
    kWarned = 2048, kSignA = 4096, kPushUp = 8192, kHoldsMan = 16384, kDucks = 32768, kWallBy = 65536, kHasWeb = 131072, kHoldsA = 262144, kLongClick = 524288, kBothClick = 1048576, kLie = 2097152, kFlicksUp = 4194304,
};

std::vector<Gesture> gestures() {
    const unsigned stand = kFeet | kCalm, fight = kFeet | kFight, fly = kAir | kCalm, both = kFeet | kFight | kCalm;
#define LOW {-0.24f, -0.60f, 0.10f}, {0.24f, -0.60f, 0.10f}
#define GRD {-0.15f, -0.12f, 0.32f}, {0.15f, -0.12f, 0.32f}
#define FREE {-0.28f, -0.30f, 0.30f}, {0.28f, -0.30f, 0.30f}
    std::vector<Gesture> g = {
        // ---- to come
        {"the super jump", kBothSuperJump, stand, 2, {{0, FREE, 0, 0, 0, 0}, {0.35, LOW, 0, 0, 0, 0}, {0.75, LOW, 0, 0, 0, 0}, {0.98, {-0.24f, 0.02f, 0.34f}, {0.24f, 0.02f, 0.34f}, 0, 0, 0, 0}, {1.08, {-0.26f, 0.22f, 0.28f}, {0.26f, 0.22f, 0.28f}, 0, 0, 0, 0}, {1.4, {-0.26f, 0.22f, 0.28f}, {0.26f, 0.22f, 0.28f}, 0, 0, 0, 0}}, kBends},
        {"the camouflage", kBothCloak, kFeet | kAir | kFight | kCalm, 2, {{0, FREE, 0, 0, 0, 0}, {0.3, FREE, 0, 0, 0, 0}, {0.65, {0.09f, -0.35f, 0.21f}, {-0.09f, -0.36f, 0.25f}, 0, 0, 0, 0}, {1.4, {0.09f, -0.35f, 0.21f}, {-0.09f, -0.36f, 0.25f}, 0, 0, 0, 0}}},
        {"the thunderclap", kBothClap, kFeet | kAir | kFight | kCalm, 2, {{0, FREE, 0, 0, 0, 0}, {0.35, {-0.42f, -0.16f, 0.34f}, {0.42f, -0.16f, 0.34f}, 0, 0, 0, 0}, {0.55, {-0.42f, -0.16f, 0.34f}, {0.42f, -0.16f, 0.34f}, 0, 0, 0, 0}, {0.72, {-0.05f, -0.16f, 0.40f}, {0.05f, -0.16f, 0.40f}, 0, 0, 0, 0}, {1.1, {-0.05f, -0.16f, 0.40f}, {0.05f, -0.16f, 0.40f}, 0, 0, 0, 0}}},
        {"the flight, fists ahead", kBothFly, kAir | kFight | kCalm, 2, {{0, FREE, 0, 0, 0, 0}, {0.2, FREE, 1, 1, 0, 0}, {0.5, {-0.17f, 0.02f, 0.60f}, {0.17f, 0.02f, 0.60f}, 1, 1, 0, 0}, {1.2, {-0.17f, 0.02f, 0.60f}, {0.17f, 0.02f, 0.60f}, 1, 1, 0, 0}}},
        {"the flight, fists up", kBothFly, kAir | kCalm, 2, {{0, FREE, 0, 0, 0, 0}, {0.2, FREE, 1, 1, 0, 0}, {0.55, {-0.17f, 0.52f, 0.16f}, {0.17f, 0.52f, 0.16f}, 1, 1, 0, 0}, {1.3, {-0.17f, 0.52f, 0.16f}, {0.17f, 0.52f, 0.16f}, 1, 1, 0, 0}}},
        {"the glide", kBothGlide, fly, 2, {{0, {-0.3f, 0.2f, 0.3f}, {0.3f, 0.2f, 0.3f}, 0, 0, 0, 0}, {0.35, {-0.27f, -0.50f, 0.04f}, {0.27f, -0.50f, 0.04f}, 0, 0, 0, 0}, {0.6, {-0.27f, -0.50f, 0.04f}, {0.27f, -0.50f, 0.04f}, 0, 0, 0, 0}, {0.95, {-0.66f, -0.03f, 0.05f}, {0.66f, -0.03f, 0.05f}, 0, 0, 0, 0}, {1.5, {-0.66f, -0.03f, 0.05f}, {0.66f, -0.03f, 0.05f}, 0, 0, 0, 0}}},
        {"the cape's glide, fists first", kBothCape, fly, 2, {{0, FREE, 0, 0, 0, 0}, {0.2, FREE, 1, 1, 0, 0}, {0.6, {-0.66f, -0.05f, 0.05f}, {0.66f, -0.05f, 0.05f}, 1, 1, 0, 0}, {1.3, {-0.66f, -0.05f, 0.05f}, {0.66f, -0.05f, 0.05f}, 1, 1, 0, 0}}},
        {"the cape's glide, arms first", kBothCape, fly, 2, {{0, FREE, 0, 0, 0, 0}, {0.4, {-0.66f, -0.05f, 0.05f}, {0.66f, -0.05f, 0.05f}, 0, 0, 0, 0}, {0.6, {-0.66f, -0.05f, 0.05f}, {0.66f, -0.05f, 0.05f}, 1, 1, 0, 0}, {1.3, {-0.66f, -0.05f, 0.05f}, {0.66f, -0.05f, 0.05f}, 1, 1, 0, 0}}},
        {"the front flip", kBothFlip, fly, 2, {{0, FREE, 0, 0, 0, 0}, {0.3, {-0.18f, 0.12f, 0.33f}, {0.18f, 0.12f, 0.33f}, 0, 0, 0, 0}, {0.45, {-0.18f, 0.12f, 0.33f}, {0.18f, 0.12f, 0.33f}, 0, 0, 0, 0}, {0.7, {-0.18f, -0.48f, 0.27f}, {0.18f, -0.48f, 0.27f}, 0, 0, 0, 0}, {1.0, {-0.18f, -0.48f, 0.27f}, {0.18f, -0.48f, 0.27f}, 0, 0, 0, 0}}},
        {"the back flip", kBothFlip, fly, 2, {{0, FREE, 0, 0, 0, 0}, {0.3, {-0.18f, -0.46f, 0.27f}, {0.18f, -0.46f, 0.27f}, 0, 0, 0, 0}, {0.45, {-0.18f, -0.46f, 0.27f}, {0.18f, -0.46f, 0.27f}, 0, 0, 0, 0}, {0.7, {-0.18f, 0.14f, 0.33f}, {0.18f, 0.14f, 0.33f}, 0, 0, 0, 0}, {1.0, {-0.18f, 0.14f, 0.33f}, {0.18f, 0.14f, 0.33f}, 0, 0, 0, 0}}},
        {"the web splat", kTrigSplat, fight, 2, {{0, GRD, 0, 0, 0, 0}, {0.3, {-0.06f, -0.14f, 0.47f}, {0.06f, -0.14f, 0.47f}, 0, 0, 0, 0}, {0.5, {-0.06f, -0.14f, 0.47f}, {0.06f, -0.14f, 0.47f}, 0, 0, 0, 0}, {0.55, {-0.06f, -0.14f, 0.47f}, {0.06f, -0.14f, 0.47f}, 0, 0, 1, 1}, {0.7, {-0.06f, -0.14f, 0.47f}, {0.06f, -0.14f, 0.47f}, 0, 0, 1, 1}, {0.75, {-0.06f, -0.14f, 0.47f}, {0.06f, -0.14f, 0.47f}, 0, 0, 0, 0}, {1.1, GRD, 0, 0, 0, 0}}},
        {"the web tie", kHeldTie, fight, 2, {{0, GRD, 0, 0, 0, 0}, {0.4, GRD, 0, 0, 0, 0}, {0.45, GRD, 0, 0, 0, 1}, {0.8, GRD, 0, 0, 0, 1}, {0.85, GRD, 0, 0, 1, 1}, {1.5, GRD, 0, 0, 1, 1}}, kSameMan},
        {"the yank of a person", kHandPersonWeb, both, 1, {{0, GRD, 0, 0, 0, 0}, {0.2, GRD, 0, 0, 0, 1}, {0.6, {-0.15f, -0.12f, 0.32f}, {0.15f, -0.08f, 0.50f}, 0, 0, 0, 1}, {0.7, {-0.15f, -0.12f, 0.32f}, {0.15f, -0.08f, 0.50f}, 0, 1, 0, 1}, {0.95, {-0.15f, -0.12f, 0.32f}, {0.20f, -0.12f, 0.12f}, 0, 1, 0, 1}, {1.2, {-0.15f, -0.12f, 0.32f}, {0.20f, -0.12f, 0.12f}, 0, 1, 0, 1}}, kHasWeb},
        {"the pick-up", kGripPickUp, both, 1, {{0, FREE, 0, 0, 0, 0}, {0.6, {-0.28f, -0.30f, 0.30f}, {0.16f, -0.08f, 0.52f}, 0, 0, 0, 0}, {0.8, {-0.28f, -0.30f, 0.30f}, {0.16f, -0.08f, 0.53f}, 0, 0, 0, 0}, {0.9, {-0.28f, -0.30f, 0.30f}, {0.16f, -0.08f, 0.53f}, 0, 1, 0, 0}, {1.3, {-0.28f, -0.30f, 0.30f}, {0.16f, -0.08f, 0.53f}, 0, 1, 0, 0}}, kOnBody},
        {"the bite", kHandBite, both, 1, {{0, {-0.28f, -0.30f, 0.30f}, {0.16f, -0.08f, 0.53f}, 0, 1, 0, 0}, {0.5, {-0.28f, -0.30f, 0.30f}, {0.03f, -0.02f, 0.30f}, 0, 1, 0, 0}, {1.0, {-0.28f, -0.30f, 0.30f}, {0.03f, -0.02f, 0.30f}, 0, 1, 0, 0}}, kHoldsMan | kAtMouth},
        {"the pistol", kGripHolster, kFeet | kAir | kFight | kCalm, 1, {{0, GRD, 0, 0, 0, 0}, {0.45, {-0.15f, -0.12f, 0.32f}, {0.22f, -0.68f, 0.17f}, 0, 0, 0, 0}, {0.6, {-0.15f, -0.12f, 0.32f}, {0.22f, -0.68f, 0.17f}, 0, 0, 0, 0}, {0.7, {-0.15f, -0.12f, 0.32f}, {0.22f, -0.68f, 0.17f}, 0, 1, 0, 0}, {1.1, GRD, 0, 1, 0, 0}}},
        {"the zip strike", kHandZipStrike, fly, 1, {{0, GRD, 0, 1, 0, 0}, {0.5, {-0.15f, -0.12f, 0.32f}, {0.20f, -0.16f, 0.16f}, 0, 1, 0, 0}, {0.6, {-0.15f, -0.12f, 0.32f}, {0.20f, -0.16f, 0.16f}, 0, 1, 0, 0}, {0.76, {-0.15f, -0.12f, 0.32f}, {0.10f, -0.05f, 0.64f}, 0, 1, 0, 0}, {1.2, GRD, 0, 1, 0, 0}}, kZipped},
        {"the shock", kHandShock, fight, 1, {{0, GRD, 0, 1, 0, 0}, {0.3, {-0.15f, -0.12f, 0.32f}, {0.24f, -0.12f, 0.04f}, 0, 1, 0, 0}, {1.35, {-0.15f, -0.12f, 0.32f}, {0.24f, -0.12f, 0.04f}, 0, 1, 0, 0}, {1.52, {-0.15f, -0.12f, 0.32f}, {0.10f, -0.05f, 0.64f}, 0, 1, 0, 0}, {1.9, GRD, 0, 1, 0, 0}}},
        {"the heavy punch", kHandHeavy, fight, 1, {{0, GRD, 0, 1, 0, 0}, {0.3, {-0.15f, -0.12f, 0.32f}, {0.24f, -0.12f, 0.04f}, 0, 1, 0, 0}, {0.82, {-0.15f, -0.12f, 0.32f}, {0.24f, -0.12f, 0.04f}, 0, 1, 0, 0}, {0.99, {-0.15f, -0.12f, 0.32f}, {0.10f, -0.05f, 0.64f}, 0, 1, 0, 0}, {1.4, GRD, 0, 1, 0, 0}}},
        {"the wrist's web", kHandWristSwing, stand | kAir, 1, {{0, FREE, 0, 0, 0, 0}, {0.3, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.10f, 0.40f}, 0, 0, 0, 0}, {1.2, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.10f, 0.40f}, 0, 0, 0, 0}}, kFlicks},
        {"the wrist's web at an enemy", kHandWristShot, stand | kAir, 1, {{0, FREE, 0, 0, 0, 0}, {0.3, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.10f, 0.40f}, 0, 0, 0, 0}, {1.2, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.10f, 0.40f}, 0, 0, 0, 0}}, kFlicksUp},
        {"the phone to the other hand", kGripPhoneSwap, stand, 1, {{0, {-0.10f, -0.12f, 0.40f}, {0.28f, -0.30f, 0.30f}, 1, 0, 0, 0}, {0.6, {-0.10f, -0.12f, 0.40f}, {-0.05f, -0.10f, 0.40f}, 1, 0, 0, 0}, {0.8, {-0.10f, -0.12f, 0.40f}, {-0.05f, -0.10f, 0.40f}, 1, 0, 0, 0}, {0.9, {-0.10f, -0.12f, 0.40f}, {-0.05f, -0.10f, 0.40f}, 1, 1, 0, 0}, {1.3, {-0.10f, -0.12f, 0.40f}, {-0.05f, -0.10f, 0.40f}, 1, 1, 0, 0}}, kPhoneOther},
        {"the phone by two squeezes", kGripPhoneTwice, stand, 1, {{0, FREE, 0, 0, 0, 0}, {0.3, FREE, 0, 0, 0, 0}, {0.35, FREE, 0, 1, 0, 0}, {0.42, FREE, 0, 1, 0, 0}, {0.47, FREE, 0, 0, 0, 0}, {0.55, FREE, 0, 0, 0, 0}, {0.6, FREE, 0, 1, 0, 0}, {1.2, FREE, 0, 1, 0, 0}}},
        {"the phone at his belt", kGripPhoneWaist, stand, 1, {{0, FREE, 0, 0, 0, 0}, {0.5, {-0.28f, -0.30f, 0.30f}, {0.03f, -0.55f, 0.20f}, 0, 0, 0, 0}, {0.65, {-0.28f, -0.30f, 0.30f}, {0.03f, -0.55f, 0.20f}, 0, 0, 0, 0}, {0.75, {-0.28f, -0.30f, 0.30f}, {0.03f, -0.55f, 0.20f}, 0, 1, 0, 0}, {1.1, {-0.28f, -0.30f, 0.30f}, {0.03f, -0.55f, 0.20f}, 0, 1, 0, 0}}},
        {"the flip by two taps", kAFlipTap, fly, 0, {{0, FREE, 0, 0, 0, 0}, {1.2, FREE, 0, 0, 0, 0}}, kTapsA},
        {"the hands' targets", kTurnTargets, kFeet | kAir | kSwing | kWall | kCalm, 0, {{0, FREE, 0, 0, 0, 0}, {1.2, FREE, 0, 0, 0, 0}}, kClick},
        {"the glider's boost", kLookBoost, kRide | kFight | kCalm, 0, {{0, FREE, 0, 0, 0, 0}, {1.0, FREE, 0, 0, 0, 0}}, kPushUp},
        // ---- today's, and what he does without meaning anything
        {"a straight punch", kNobody, both | kAir, 1, {{0, GRD, 0, 1, 0, 0}, {0.3, {-0.15f, -0.12f, 0.32f}, {0.18f, -0.12f, 0.22f}, 0, 1, 0, 0}, {0.46, {-0.15f, -0.12f, 0.32f}, {0.08f, -0.06f, 0.66f}, 0, 1, 0, 0}, {0.8, GRD, 0, 1, 0, 0}}},
        {"a hook", kNobody, both, 1, {{0, GRD, 0, 1, 0, 0}, {0.3, {-0.15f, -0.12f, 0.32f}, {0.42f, -0.12f, 0.25f}, 0, 1, 0, 0}, {0.5, {-0.15f, -0.12f, 0.32f}, {-0.12f, -0.06f, 0.45f}, 0, 1, 0, 0}, {0.9, GRD, 0, 1, 0, 0}}},
        {"two uppercuts", kNobody, both, 2, {{0, GRD, 1, 1, 0, 0}, {0.3, {-0.2f, -0.45f, 0.25f}, {0.2f, -0.45f, 0.25f}, 1, 1, 0, 0}, {0.55, {-0.2f, -0.45f, 0.25f}, {0.2f, -0.45f, 0.25f}, 1, 1, 0, 0}, {0.75, {-0.15f, 0.15f, 0.42f}, {0.15f, 0.15f, 0.42f}, 1, 1, 0, 0}, {1.1, GRD, 1, 1, 0, 0}}, kBends},
        {"a palm push", kNobody, both, 1, {{0, GRD, 0, 0, 0, 0}, {0.4, {-0.15f, -0.12f, 0.32f}, {0.18f, -0.12f, 0.22f}, 0, 0, 0, 0}, {0.6, {-0.15f, -0.12f, 0.32f}, {0.14f, -0.08f, 0.62f}, 0, 0, 0, 0}, {1.0, GRD, 0, 0, 0, 0}}, kPalmOut},
        {"the guard", kNobody, fight, 2, {{0, FREE, 0, 0, 0, 0}, {0.3, {-0.10f, 0.05f, 0.25f}, {0.10f, 0.05f, 0.25f}, 0, 0, 0, 0}, {0.9, {-0.10f, 0.05f, 0.25f}, {0.10f, 0.05f, 0.25f}, 0, 0, 0, 0}}, kWarned},
        {"a crossed guard", kNobody, fight, 2, {{0, FREE, 0, 0, 0, 0}, {0.3, {0.08f, 0.02f, 0.25f}, {-0.08f, 0.02f, 0.22f}, 0, 0, 0, 0}, {0.9, {0.08f, 0.02f, 0.25f}, {-0.08f, 0.02f, 0.22f}, 0, 0, 0, 0}}, kWarned},
        {"the slam", kNobody, fight, 2, {{0, GRD, 1, 1, 0, 0}, {0.3, {-0.15f, 0.25f, 0.25f}, {0.15f, 0.25f, 0.25f}, 1, 1, 0, 0}, {0.55, {-0.12f, -0.35f, 0.42f}, {0.12f, -0.35f, 0.42f}, 1, 1, 0, 0}, {0.9, GRD, 1, 1, 0, 0}}},
        {"a duck", kNobody, both, 2, {{0, GRD, 0, 0, 0, 0}, {1.2, GRD, 0, 0, 0, 0}}, kDucks},
        {"the reach for a sign", kNobody, stand, 1, {{0, FREE, 0, 0, 0, 0}, {0.5, {-0.28f, -0.30f, 0.30f}, {0.10f, -0.18f, 0.56f}, 0, 0, 0, 0}, {1.3, {-0.28f, -0.30f, 0.30f}, {0.10f, -0.18f, 0.56f}, 0, 0, 0, 0}}, kSignA},
        {"lifting with both hands", kNobody, stand, 2, {{0, FREE, 0, 0, 0, 0}, {0.5, {-0.15f, -0.18f, 0.56f}, {0.15f, -0.18f, 0.56f}, 0, 0, 0, 0}, {1.3, {-0.15f, -0.18f, 0.56f}, {0.15f, -0.18f, 0.56f}, 0, 0, 0, 0}}, kSignA},
        {"the slingshot", kNobody, stand, 2, {{0, FREE, 1, 1, 0, 0}, {0.3, {-0.08f, -0.15f, 0.5f}, {0.08f, -0.15f, 0.5f}, 1, 1, 0, 0}, {0.6, {-0.08f, -0.15f, 0.5f}, {0.08f, -0.15f, 0.5f}, 1, 1, 0, 0}, {0.85, {-0.14f, -0.2f, 0.14f}, {0.14f, -0.2f, 0.14f}, 1, 1, 0, 0}, {1.0, {-0.14f, -0.2f, 0.14f}, {0.14f, -0.2f, 0.14f}, 0, 0, 0, 0}, {1.3, FREE, 0, 0, 0, 0}}, kSignA},
        {"a greeting", kNobody, stand, 1, {{0, FREE, 0, 0, 0, 0}, {0.45, {-0.28f, -0.30f, 0.30f}, {0.24f, 0.14f, 0.36f}, 0, 0, 0, 0}, {1.3, {-0.28f, -0.30f, 0.30f}, {0.24f, 0.14f, 0.36f}, 0, 0, 0, 0}}, kPalmOut},
        {"the Spider-Sense at the temple", kNobody, both | kAir, 1, {{0, FREE, 0, 0, 0, 0}, {0.45, {-0.28f, -0.30f, 0.30f}, {0.13f, 0.12f, 0.14f}, 0, 0, 0, 0}, {1.3, {-0.28f, -0.30f, 0.30f}, {0.13f, 0.12f, 0.14f}, 0, 0, 0, 0}}},
        {"the mask off", kNobody, stand, 1, {{0, FREE, 0, 0, 0, 0}, {0.5, {-0.28f, -0.30f, 0.30f}, {0.02f, -0.02f, 0.24f}, 0, 0, 0, 0}, {0.65, {-0.28f, -0.30f, 0.30f}, {0.02f, -0.02f, 0.24f}, 0, 0, 0, 0}, {0.75, {-0.28f, -0.30f, 0.30f}, {0.02f, -0.02f, 0.24f}, 0, 1, 0, 0}, {1.1, {-0.28f, -0.30f, 0.30f}, {0.02f, 0.22f, 0.26f}, 0, 1, 0, 0}, {1.6, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.30f, 0.30f}, 0, 1, 0, 0}}},
        {"the phone at the hip", kNobody, stand | kAir, 1, {{0, FREE, 0, 0, 0, 0}, {0.5, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.55f, -0.05f}, 0, 0, 0, 0}, {0.7, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.55f, -0.05f}, 0, 0, 0, 0}, {0.8, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.55f, -0.05f}, 0, 1, 0, 0}, {1.3, FREE, 0, 1, 0, 0}}},
        {"a swing", kNobody, stand | kAir, 1, {{0, FREE, 0, 0, 0, 0}, {0.3, {-0.28f, -0.30f, 0.30f}, {0.22f, 0.25f, 0.45f}, 0, 0, 0, 0}, {0.35, {-0.28f, -0.30f, 0.30f}, {0.22f, 0.25f, 0.45f}, 0, 0, 0, 1}, {0.7, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.05f, 0.15f}, 0, 0, 0, 1}, {1.2, {-0.28f, -0.30f, 0.30f}, {0.24f, -0.05f, 0.15f}, 0, 0, 0, 1}}, kHasWeb | kLie},
        {"a two-hand zip", kNobody, kAir | kCalm, 2, {{0, FREE, 0, 0, 0, 0}, {0.3, {-0.18f, 0.2f, 0.5f}, {0.18f, 0.2f, 0.5f}, 0, 0, 1, 1}, {0.7, {-0.18f, 0.2f, 0.5f}, {0.18f, 0.2f, 0.5f}, 1, 1, 1, 1}, {0.85, {-0.22f, -0.15f, 0.1f}, {0.22f, -0.15f, 0.1f}, 1, 1, 1, 1}, {1.3, {-0.22f, -0.5f, 0.1f}, {0.22f, -0.5f, 0.1f}, 0, 0, 0, 0}}, kHasWeb | kLie},
        {"web shots of both hands", kNobody, fight, 2, {{0, GRD, 0, 0, 0, 0}, {0.2, GRD, 0, 0, 1, 0}, {0.3, GRD, 0, 0, 0, 1}, {0.4, GRD, 0, 0, 1, 0}, {0.5, GRD, 0, 0, 0, 1}, {0.6, GRD, 0, 0, 1, 1}, {0.7, GRD, 0, 0, 0, 0}}},
        {"arms at rest", kNobody, both | kAir, 2, {{0, LOW, 0, 0, 0, 0}, {1.6, LOW, 0, 0, 0, 0}}},
        {"arms swinging as he walks", kNobody, both, 2, {{0, {-0.26f, -0.58f, 0.25f}, {0.26f, -0.58f, -0.08f}, 0, 0, 0, 0}, {0.45, {-0.26f, -0.58f, -0.08f}, {0.26f, -0.58f, 0.25f}, 0, 0, 0, 0}, {0.9, {-0.26f, -0.58f, 0.25f}, {0.26f, -0.58f, -0.08f}, 0, 0, 0, 0}, {1.35, {-0.26f, -0.58f, -0.08f}, {0.26f, -0.58f, 0.25f}, 0, 0, 0, 0}}},
        {"arms wide (measuring his reach)", kNobody, stand, 2, {{0, LOW, 0, 0, 0, 0}, {0.6, {-0.68f, -0.05f, 0.05f}, {0.68f, -0.05f, 0.05f}, 0, 0, 0, 0}, {1.6, {-0.68f, -0.05f, 0.05f}, {0.68f, -0.05f, 0.05f}, 0, 0, 0, 0}}},
        {"falling, arms out", kNobody, fly, 2, {{0, {-0.60f, 0.0f, 0.2f}, {0.60f, 0.0f, 0.2f}, 0, 0, 0, 0}, {0.8, {-0.55f, 0.1f, 0.1f}, {0.55f, 0.1f, 0.1f}, 0, 0, 0, 0}, {1.6, {-0.62f, -0.1f, 0.2f}, {0.62f, -0.1f, 0.2f}, 0, 0, 0, 0}}},
        {"flapping his arms", kNobody, fly, 2, {{0, {-0.62f, 0.15f, 0.25f}, {0.62f, 0.15f, 0.25f}, 0, 0, 0, 0}, {0.3, {-0.62f, 0.15f, 0.25f}, {0.62f, 0.15f, 0.25f}, 0, 0, 0, 0}, {0.58, {-0.52f, -0.45f, 0.22f}, {0.52f, -0.45f, 0.22f}, 0, 0, 0, 0}, {0.9, {-0.62f, 0.15f, 0.25f}, {0.62f, 0.15f, 0.25f}, 0, 0, 0, 0}, {1.3, {-0.62f, 0.15f, 0.25f}, {0.62f, 0.15f, 0.25f}, 0, 0, 0, 0}}},
        {"a hand up to aim", kNobody, stand | kAir, 1, {{0, LOW, 0, 0, 0, 0}, {0.4, {-0.24f, -0.60f, 0.10f}, {0.25f, 0.20f, 0.45f}, 0, 0, 0, 0}, {1.2, {-0.24f, -0.60f, 0.10f}, {0.25f, 0.20f, 0.45f}, 0, 0, 0, 0}}},
        {"scratching his chin", kNobody, both, 1, {{0, FREE, 0, 0, 0, 0}, {0.5, {-0.28f, -0.30f, 0.30f}, {0.05f, -0.10f, 0.22f}, 0, 0, 0, 0}, {0.75, {-0.28f, -0.30f, 0.30f}, {0.09f, -0.13f, 0.20f}, 0, 0, 0, 0}, {1.2, FREE, 0, 0, 0, 0}}},
        {"fists at the hips", kNobody, both, 2, {{0, FREE, 0, 0, 0, 0}, {0.15, FREE, 1, 1, 0, 0}, {0.6, {-0.24f, -0.55f, 0.06f}, {0.24f, -0.55f, 0.06f}, 1, 1, 0, 0}, {1.4, {-0.24f, -0.55f, 0.06f}, {0.24f, -0.55f, 0.06f}, 1, 1, 0, 0}}},
        {"a hold on a wall", kNobody, stand | kAir | kWall, 1, {{0, FREE, 0, 0, 0, 0}, {0.5, {-0.28f, -0.30f, 0.30f}, {0.20f, 0.10f, 0.50f}, 0, 0, 0, 0}, {0.6, {-0.28f, -0.30f, 0.30f}, {0.20f, 0.10f, 0.50f}, 0, 1, 0, 0}, {1.0, {-0.28f, -0.30f, 0.30f}, {0.20f, -0.40f, 0.42f}, 0, 1, 0, 0}, {1.3, {-0.28f, -0.30f, 0.30f}, {0.20f, -0.40f, 0.42f}, 0, 0, 0, 0}}, kWallBy},
        {"a push off a wall", kNobody, kAir | kWall | kCalm, 2, {{0, {-0.2f, -0.15f, 0.25f}, {0.2f, -0.15f, 0.25f}, 0, 0, 0, 0}, {0.3, {-0.2f, -0.15f, 0.25f}, {0.2f, -0.15f, 0.25f}, 0, 0, 0, 0}, {0.5, {-0.2f, -0.1f, 0.62f}, {0.2f, -0.1f, 0.62f}, 0, 0, 0, 0}, {1.0, {-0.2f, -0.1f, 0.62f}, {0.2f, -0.1f, 0.62f}, 0, 0, 0, 0}}, kWallBy},
        {"A held in the air", kNobody, fly, 0, {{0, FREE, 0, 0, 0, 0}, {1.2, FREE, 0, 0, 0, 0}}, kHoldsA},
        {"the special action", kNobody, both | kAir, 0, {{0, FREE, 0, 0, 0, 0}, {1.2, FREE, 0, 0, 0, 0}}, kLongClick},
        {"the recentre", kNobody, both | kAir, 0, {{0, FREE, 0, 0, 0, 0}, {1.2, FREE, 0, 0, 0, 0}}, kBothClick},
    };
#undef LOW
#undef GRD
#undef FREE
    return g;
}
// everything of one frame the starts ask about
struct Moment {
    BodyNow b;
    Vec3 in_head[2];
    bool closes[2] = {false, false}, pulled[2] = {false, false}, fist[2] = {false, false};
    float out[2] = {0, 0}, back[2] = {0, 0};
    bool warned = false, holsters = false;
    double zip_at = -10, held_at[2] = {-10, -10}, grip_at[2] = {-10, -10}, trig_at[2] = {-10, -10};
    float to_body = 1e9f, to_mouth[2] = {1e9f, 1e9f}, to_phone[2] = {1e9f, 1e9f};
    bool holds_man[2] = {false, false}, web_on_man[2] = {false, false};
    bool same_man = false, a = false, a_may = false, click = false, other_click = false, click_may = false, riding = false, blow[2] = {false, false};
    float sx = 0, sy = 0;
    int gun_side = 1;   // the pistol's side (+1 right)
};
struct Starts {
    SuperJump jump;
    Cloak cloak;
    ClapStart clap;
    FlyStart fly;
    CapeStart cape;
    GlideStart glide;
    HandFlip flip;
    SplatStart splat;
    PersonPull pull[2];
    BiteStart bite[2];
    ZipStrike strike;
    ShockCharge shock;
    HeavyCharge heavy;
    WristFlick wrist[2], hung[2];
    DoubleGrip twice[2];
    DoubleTap tap;
    ShortClick click;
    bool boost = false;
    // the moves that begin this frame, for each hand (2: his whole body's)
    void step(const Moment& m, Claims& c, unsigned here) {
        const BodyNow& b = m.b;
        const auto begin = [&](int who, Move w) { c.ask(who, w, here); };
        if (jump.step(b)) begin(2, kBothSuperJump);
        if (cloak.step(b, m.warned)) begin(2, kBothCloak);
        if (clap.step(b)) begin(2, kBothClap);
        if (fly.step(b)) begin(2, kBothFly);
        if (cape.step(b)) begin(2, kBothCape);
        if (glide.step(b)) begin(2, kBothGlide);
        if (flip.step(b)) begin(2, kBothFlip);
        if (b.fight) {
            const SplatStart::Answer a = splat.step(b, m.pulled);
            if (a == SplatStart::kSplat) begin(2, kTrigSplat);
            if (a == SplatStart::kWasTap) splat.taken();
            const std::uintptr_t who[2] = {m.same_man && b.hand[0].trigger > 0.5f && b.now - m.trig_at[0] > kTapFor ? 7u : 0u, m.same_man && b.hand[1].trigger > 0.5f && b.now - m.trig_at[1] > kTapFor ? 7u : 0u};
            if (TieStart::now_tied(who, m.trig_at)) begin(2, kHeldTie);
        }
        const bool boosts = m.riding && boost_push(boost, m.sx, m.sy);
        if (boosts && !boost) begin(2, kLookBoost);
        boost = boosts;
        if (tap.step(m.a, m.a_may, b.now)) begin(2, kAFlipTap);
        if (click.step(m.click, m.other_click, m.click_may, b.now)) begin(2, kTurnTargets);
        for (int h = 0; h < 2; h++) {
            const HandNow& k = b.hand[h];
            const Vec3& e = m.in_head[h];
            const bool hip = e.z > 0.05f && -e.y > 0.40f && -e.y < 1.20f && std::fabs(e.x) < 0.45f;  // (behind_hip)
            if (m.web_on_man[h] && pull[h].step(PersonPull::holds(m.grip_at[h], m.held_at[h], k.grip), m.back[h], b.dt)) begin(h, kHandPersonWeb);
            if (PickUp::starts(k, m.closes[h], m.to_body, b.wall, hip)) begin(h, kGripPickUp);
            if (bite[h].step(m.holds_man[h], m.to_mouth[h])) begin(h, kHandBite);
            if (m.holsters && HolsterGrip::starts(k, m.closes[h], static_cast<float>(m.gun_side), hip && !b.fight)) begin(h, kGripHolster);
            if (strike.step(h, b, m.zip_at, 1.5f, m.fist[h], m.out[h])) begin(h, kHandZipStrike);
            shock.step(h, k, m.fist[h], b.now);
            heavy.step(h, k, m.fist[h], b.now);
            if (m.blow[h] && shock.charged(h, b.now)) begin(h, kHandShock), shock.spent(h), heavy.spent(h);  // (fight_moves.inl: charged for both, the shock)
            else if (m.blow[h] && heavy.charged(h, b.now)) begin(h, kHandHeavy), heavy.spent(h);
            if (wrist[h].step(k, !b.fight && !b.sign, true, b.now)) begin(h, kHandWristSwing);
            if (hung[h].step_fight(k, b.fight && !b.sign, b.now)) begin(h, kHandWristShot);
            if (!b.fight && PhoneSwap::starts(k, m.closes[h], m.to_phone[h], 1.0)) begin(h, kGripPhoneSwap);
            if (twice[h].step(k, !b.fight && b.feet && !b.sign && k.free, b.now)) begin(h, kGripPhoneTwice);
            if (!b.fight && b.feet && WaistGrab::starts(k, m.closes[h])) begin(h, kGripPhoneWaist);
        }
    }
};
struct Setting {
    unsigned place = kFeet;
    bool fight = false, mirrored = false, seated = false, left_handed = false, phone_other = false;
    float size = 1, quick = 1, shake = 0;
    float off[2][3] = {};   // this time's own way of doing it, m
};
enum Today : unsigned { kTPunch = 1, kTCounter = 2, kTTap = 4, kTShot = 8, kTGuard = 16, kTSlam = 32, kTDodge = 64, kTReach = 128, kTFlip = 256, kTJump = 512, kTPhone = 1024, kTMask = 2048,
                        kTSense = 4096, kTGreet = 8192, kTSpecial = 16384, kTPull = 32768, kTFightB = 65536 };
const char* today_name(unsigned bit) {
    static const char* n[] = {"a punch", "a counter", "a web shot", "a web", "the guard", "the slam", "a dodge", "a reach", "a flip", "a jump", "the phone", "the mask", "the Spider-Sense", "a greeting",
                              "the special action", "a swing's pull", "B"};
    for (int i = 0; i < 17; i++) if (bit == (1u << i)) return n[i];
    return "?";
}
struct Seen {
    long begun[kNews] = {};
    int by[kNews] = {};            // whose (0, 1, 2)
    unsigned today = 0;
    std::vector<std::pair<Move, Move>> together;
};
int index_of(Move m) {
    for (int i = 0; i < kNews; i++) if (kNew[i] == m) return i;
    return -1;
}

Seen act(const Gesture& g, const Setting& s, Rng& r, long& frames) {
    Seen seen;
    Starts starts;
    Motion m;
    MotionSettings st;
    st.left_handed = s.left_handed;
    m.configure(st);
    MaskGesture mask;
    bool phone_down[2] = {true, true};
    const int act_hand = s.mirrored ? 0 : 1;   // the hand of a one-hand gesture
    const bool one = g.hands == 1;
    double temple_since[2] = {-1, -1}, greet_since[2] = {-1, -1};
    bool gun[2] = {false, false};  // the pistol taken: that hand is full from there
    Place was[2];
    Vec3 vel[2];
    bool shut[2] = {false, false}, trig_was[2] = {false, false};
    Moment mo;
    const double end = g.path.back().t / s.quick, start = 100;
    const Vec3 head0{0, 1.6f, 0};
    float neck_was = 0;
    for (int n = 0; n * kFrame < end + 0.25; n++, frames++) {
        const double now = start + n * kFrame, t = std::max(0.0, n * kFrame - 0.10) * s.quick;
        Place p[2];
        float grip[2], trig[2];
        for (int h = 0; h < 2; h++) {
            const bool other = h == 0 && !g.rest.empty();
            const std::vector<Key>& path = other ? g.rest : g.path;
            std::size_t i = 0;
            while (i + 1 < path.size() && path[i + 1].t <= t) i++;
            Key a = path[i], c = path[std::min(i + 1, path.size() - 1)];
            if (other) for (Key* k : {&a, &c}) std::copy(k->r, k->r + 3, k->l), k->l[0] = -k->r[0], k->gl = k->gr, k->tl = k->tr;
            const float f = c.t > a.t ? static_cast<float>(std::min(1.0, (t - a.t) / (c.t - a.t))) : 0;
            const float ease = f * f * (3 - 2 * f);
            const float *x = h ? a.r : a.l, *y = h ? c.r : c.l;
            Place q{x[0] + (y[0] - x[0]) * ease, x[1] + (y[1] - x[1]) * ease, x[2] + (y[2] - x[2]) * ease};
            const float ga = h ? a.gr : a.gl, gc = h ? c.gr : c.gl, ta = h ? a.tr : a.tl, tc = h ? c.tr : c.tl;
            q.side = q.side * s.size + s.off[h][0] + r.u(-s.shake, s.shake), q.up = q.up * s.size + s.off[h][1] + r.u(-s.shake, s.shake), q.ahead = q.ahead * s.size + s.off[h][2] + r.u(-s.shake, s.shake);
            if (s.seated && q.up < -0.44f) q.up = -0.44f + (q.up + 0.44f) * 0.35f, q.ahead += q.ahead > 0 ? 0.12f : 0.0f;   // (his lap is in the way)
            const int to = s.mirrored ? 1 - h : h;
            if (s.mirrored) q.side = -q.side;
            p[to] = q, grip[to] = ga + (gc - ga) * f, trig[to] = ta + (tc - ta) * f;
        }
        // the knees
        const double u = n * kFrame / end;
        float bent = 0;
        if ((g.flags & kBends) && !s.seated) bent = u > 0.25 && u < 0.62 ? 0.14f : u >= 0.62 ? std::max(0.0f, 0.14f - static_cast<float>(u - 0.62) * 0.9f) : static_cast<float>(u) * 0.56f;
        if (g.flags & kDucks) bent = u > 0.3 && u < 0.9 ? std::min(0.35f, static_cast<float>(u - 0.3) * static_cast<float>(end) * 1.6f) : 0;
        Man man;
        man.head = head0 - Vec3{0, bent, 0};
        const Vec3 neck = quest::neck_of(quest::Pose{man.head, Quat{0, 0, 0, 1}});
        const float neck_v = n ? (neck.y - neck_was) / static_cast<float>(kFrame) : 0;
        neck_was = neck.y;
        const float flick = (g.flags & (kFlicks | kFlicksUp)) ? static_cast<float>(std::clamp((u - 0.55) * end / 0.12, 0.0, 1.0)) : 0;
        for (int h = 0; h < 2; h++) {
            man.at[h] = Vec3{neck.x + p[h].side, neck.y + p[h].up, neck.z - p[h].ahead};
            const bool acts = !one || h == act_hand;
            const float pitch = acts && (g.flags & kFlicksUp) ? -0.80f + 0.85f * flick : acts && (g.flags & kFlicks) ? 0.05f + 0.85f * flick : (g.flags & kPalmOut) && acts ? 1.2f : g.move == kNobody && std::strstr(g.name, "temple") && acts ? 0.9f : 0.05f;
            man.aim[h] = look(0, pitch);
            man.grip[h] = grip[h], man.trig[h] = trig[h];
            Vec3 v = n ? Vec3{(p[h].side - was[h].side) / static_cast<float>(kFrame), (p[h].up - was[h].up) / static_cast<float>(kFrame), (p[h].ahead - was[h].ahead) / static_cast<float>(kFrame)} : Vec3{0, 0, 0};
            vel[h] = vel[h] * 0.5f + v * 0.5f;
            was[h] = p[h];
        }
        const bool phone_hand[2] = {(s.phone_other || (g.flags & kPhoneOther)) && act_hand == 1, (s.phone_other || (g.flags & kPhoneOther)) && act_hand == 0};
        // (on a wall or a web the hand that does nothing else holds on; both, where the move is no one hand's)
        const bool holds_on = s.place == kWall || s.place == kSwing;
        const bool rests[2] = {holds_on && !(one && act_hand == 0), holds_on && !(one && act_hand == 1)};
        // ---- today's machines
        MotionInput in;
        const quest::FrameInfo raw = frame_of(man);
        quest::FrameInfo fi = raw;
        const double press = n * kFrame;
        const bool a_down = (g.flags & kTapsA) ? (press > 0.3 && press < 0.3 + 0.08) || (press > 0.52 && press < 0.60) : (g.flags & kHoldsA) ? press > 0.3 && press < 1.0 : false;
        const bool click = (g.flags & kClick) ? press > 0.4 && press < 0.54 : (g.flags & kLongClick) ? press > 0.4 && press < 0.8 : (g.flags & kBothClick) ? press > 0.45 && press < 0.60 : false;
        const bool other = (g.flags & kBothClick) && press > 0.40 && press < 0.62;
        (s.left_handed ? fi.controls.x : fi.controls.a) = a_down;
        (s.left_handed ? fi.controls.left_click : fi.controls.right_click) = click;
        (s.left_handed ? fi.controls.right_click : fi.controls.left_click) = other;
        const float push = (g.flags & kPushUp) && press > 0.4 ? 0.95f : 0.0f;
        (s.left_handed ? fi.controls.left_y : fi.controls.right_y) = push;
        // (what the hands hold is taken from the motion, as the frame does: a phone, a person; the phone as it is taken, the mask)
        MaskIn mi;
        mi.on = mi.live = mi.play = true, mi.fight = s.fight, mi.dt = static_cast<float>(kFrame);
        for (int h = 0; h < 2; h++) {
            MaskHandIn& k = mi.hand[h];
            k.valid = true;
            mo.in_head[h] = man.at[h] - man.head;
            k.at[0] = mo.in_head[h].x, k.at[1] = mo.in_head[h].y, k.at[2] = mo.in_head[h].z;
            k.speed = quest::length(vel[h]), k.grip = grip[h], k.trigger = trig[h];
            k.taken = phone_hand[h] || (g.flags & kHoldsMan) || (g.flags & kHasWeb) || rests[h] || gun[h];
        }

        for (int h = 0; h < 2; h++) {
            const Vec3 d = man.at[h] - man.head;
            const bool hip = d.z > 0.05f && -d.y > 0.40f && -d.y < 1.20f && std::fabs(d.x) < 0.45f;
            const bool down = phone_down[h] ? grip[h] > 0.35f : grip[h] > 0.7f;
            if (down && !phone_down[h] && hip && !s.fight && trig[h] <= 0.35f && !(g.flags & kHasWeb)) seen.today |= kTPhone;
            phone_down[h] = down;
            in.climb_hand[h] = mask.hand_busy(h) || (g.flags & kHoldsMan && h == act_hand) || gun[h] || rests[h] || (mo.web_on_man[h] && grip[h] > kGripShut);
            if (phone_hand[h]) (h ? fi.controls.right_grip : fi.controls.left_grip) = 0, (h ? fi.controls.right_trigger : fi.controls.left_trigger) = 0;
            // the Spider-Sense's place, a greeting
            SenseHand sh;
            sh.valid = true, sh.grip_pos = man.at[h], sh.aim_rot = man.aim[h], sh.grip = grip[h], sh.trigger = trig[h];
            const bool temple = temple_read(raw.head, sh, h).in_zone && quest::length(vel[h]) < kTempleStillMax;
            if (!temple) temple_since[h] = -1;
            else if (temple_since[h] < 0) temple_since[h] = now;
            else if (now - temple_since[h] >= 0.30) seen.today |= kTSense;
            const bool raised = d.y >= -0.12f && -d.z >= -0.10f && grip[h] < 0.4f && (g.flags & kPalmOut) && (!one || h == act_hand);
            if (!raised) greet_since[h] = -1;
            else if (greet_since[h] < 0) greet_since[h] = now;
            else if (now - greet_since[h] >= 0.25 && !s.fight) seen.today |= kTGreet;
        }
        in.fi = &fi, in.now = now, in.dt = static_cast<float>(kFrame);
        in.play = true;
        in.fighting = in.combat = s.fight;
        in.in_air = s.place == kAir, in.swinging = s.place == kSwing, in.on_wall = in.climbing = s.place == kWall;
        in.chord = other && click;
        if (in.swinging) in.in_air = true;
        const Vec3 foe{0, 1.3f, -2.5f};
        in.foes = &foe, in.foe_n = s.fight ? 1 : 0, in.fight_exit = true, in.web_there[0] = in.web_there[1] = true;
        if (g.flags & kSignA) in.a_prompt = true, in.a_buttons = 0xffffffffu & ~(1u << 18);
        if (g.flags & kWarned && n > 5) {
            moves::Warn w;
            w.enemy = 5, w.at = 100, w.way = Vec3{0, 0, -1};
            w.at = now - 0.2;
            in.warns.add(w);
        }
        for (int h = 0; h < 2; h++) in.web_held[h] = m.web_out(h) && now - mo.trig_at[h] > 0.15, in.web_dir[h] = along(man.aim[h]);
        PadOut pad;
        const MotionEvents ev = m.update(in, pad);
        for (int h = 0; h < 2; h++) {
            seen.today |= (ev.punched[h] ? kTPunch : 0) | (ev.countered[h] ? kTCounter : 0) | (ev.web_tap[h] ? kTTap : 0) | (ev.web_shot[h] ? kTShot : 0) | (ev.web_pulled[h] ? kTPull : 0) |
                          (ev.thwipped[h] && !ev.web_tap[h] ? kTFightB : 0);
            mo.blow[h] = ev.punched[h];
        }
        seen.today |= (ev.guard ? kTGuard : 0) | (ev.slam ? kTSlam : 0) | (ev.dodged ? kTDodge : 0) | (ev.reach.press() ? kTReach : 0) | (ev.flip ? kTFlip : 0) | (ev.a_jumped ? kTJump : 0) | (pad.value[12] != 0 ? kTSpecial : 0);
        // ---- what the starts are told
        BodyNow& b = mo.b;
        b.now = now, b.dt = static_cast<float>(kFrame);
        b.feet = s.place == kFeet, b.air = s.place == kAir, b.fight = s.fight, b.sign = (g.flags & kSignA) != 0;
        b.bent = bent, b.seated = s.seated;
        b.wall = (g.flags & kWallBy) ? 0.05f : 1e9f;
        mo.warned = (g.flags & kWarned) != 0;
        mo.holsters = true, mo.gun_side = act_hand == 1 ? 1 : -1;
        mo.riding = s.place == kRide;
        mo.sy = push, mo.sx = 0;
        mo.zip_at = (g.flags & kZipped) ? 100.1 : -10;
        mo.same_man = (g.flags & kSameMan) != 0;
        mo.a = a_down, mo.a_may = b.air && !b.sign;
        mo.click = click, mo.other_click = other, mo.click_may = !b.fight && !b.sign;
        mo.to_body = (g.flags & kOnBody) && u > 0.4 ? 0.06f : 1e9f;
        for (int h = 0; h < 2; h++) {
            HandNow& k = b.hand[h];
            const bool acts = !one || h == act_hand;
            const bool web = (g.flags & kHasWeb) && (trig[h] > 0.5f || (h == act_hand && one && trig[h] > 0.3f));
            const bool man_held = (g.flags & kHoldsMan) && acts;
            k.valid = true;
            k.at = p[h], k.way = Place{vel[h].x, vel[h].y, vel[h].z}, k.speed = quest::length(vel[h]);
            k.grip = grip[h], k.trigger = trig[h];
            k.palm_out = (g.flags & kPalmOut) && acts ? 0.9f : -0.4f;
            k.point_up = along(man.aim[h]).y;
            k.free = !phone_hand[h] && !web && !man_held && !mask.hand_busy(h) && !m.web_out(h) && !in.climb_hand[h];
            const bool now_shut = grip[h] > (shut[h] ? kGripOpen : kGripShut);
            mo.closes[h] = now_shut && !shut[h];
            if (mo.closes[h]) mo.grip_at[h] = now;
            shut[h] = now_shut;
            const bool pulled = trig[h] > (trig_was[h] ? 0.3f : 0.55f);
            mo.pulled[h] = pulled && !trig_was[h];
            if (mo.pulled[h]) mo.trig_at[h] = now, mo.held_at[h] = now + 0.2;
            trig_was[h] = pulled;
            mo.fist[h] = m.fist(h);
            const Vec3 o{p[h].side, p[h].up, p[h].ahead};
            const float ol = std::max(quest::length(o), 0.05f);
            mo.out[h] = (vel[h].x * o.x + vel[h].y * o.y + vel[h].z * o.z) / ol;
            mo.back[h] = -vel[h].z;
            mo.web_on_man[h] = web && !(g.flags & kLie) && now > mo.held_at[h];
            mo.holds_man[h] = man_held;
            mo.to_mouth[h] = quest::length(mo.in_head[h] - Vec3{0, -0.065f, -0.09f});
            mo.to_phone[h] = (g.flags & kPhoneOther) && acts && u > 0.35 ? 0.05f : 1e9f;
        }
        (void)neck_v;
        Claims cl;
        cl.begin();
        if (n > 3) starts.step(mo, cl, s.place | (s.fight ? kFight : kCalm));
        for (int h = 0; h < 2; h++) {
            if (cl.mine(kGripHolster, h)) gun[h] = true;
            if (cl.mine(kGripPhoneSwap, h)) gun[h] = true;  // (in the frame a grip's moves come before mask_frame: it finds that hand full)
            mi.hand[h].taken = mi.hand[h].taken || gun[h];
        }
        if (mask.step(mi) & (kMaskGrab | kMaskCrown)) seen.today |= kTMask;
        std::vector<Move> began;
        for (int who = 0; who < 3; who++)
            for (int k = 0; k < kNews; k++) if (cl.want[who].has(kNew[k])) {
                began.push_back(kNew[k]);
                if (cl.mine(kNew[k], who)) seen.begun[k]++, seen.by[k] = who;  // (asked, and not refused by a row above it)
            }
        for (std::size_t x = 0; x < began.size(); x++) for (std::size_t y = x + 1; y < began.size(); y++) seen.together.push_back({std::min(began[x], began[y]), std::max(began[x], began[y])});
    }
    return seen;
}
bool settled(Move a, Move b) {
    for (const Pair& p : kPairs) if ((p.over == a && p.under == b) || (p.over == b && p.under == a)) return true;
    return false;
}
// The other hand does something of its own meanwhile: `other`'s path, mirrored, in the place of the hand that rests.
Gesture with_other(const Gesture& g, const Gesture& other, std::vector<std::string>& names) {
    Gesture m = g;
    m.rest = other.path, m.rest_where = other.where;
    names.push_back(std::string(g.name) + " | the other hand: " + other.name);
    return m;
}
void part_starts(long thousand, unsigned seed, bool mixed = false) {
    std::printf(mixed ? "-- ... while the other hand does something of its own\n" : "-- the moves to come: each from its own gesture, in every situation, and from no other\n");
    Rng r(seed);
    std::vector<Gesture> all = gestures();
    std::vector<std::string> names;
    if (mixed) {
        const std::vector<Gesture> one = all;
        all.clear();
        names.reserve(4096);
        for (const Gesture& g : one) {
            if (g.move == kNobody || g.hands != 1 || (g.flags & kPhoneOther)) continue;
            for (const Gesture& o : one) {
                if (o.move != kNobody || o.hands != 1 || o.flags != 0) continue;
                all.push_back(with_other(g, o, names));
                all.back().name = names.back().c_str();
            }
        }
    }
    long frames = 0;
    int fine = 0, apart = 0;
    // what of today's goes with a new gesture by its nature (the splat's two taps, the shock's punch, a web that is held)
    const auto beside = [](Move m) -> unsigned {
        switch (m) {
            case kTrigSplat: case kHeldTie: return kTTap;
            case kHandPersonWeb: return kTTap | kTShot | kTPull;
            case kHandShock: case kHandHeavy: return kTPunch;
            case kBothFly: return kTPunch;  // (both fists shot out ahead in a fight strike as well)
            case kAFlipTap: return kTFlip;  // (it is made: motion.cpp gives it)
            default: return 0;
        }
    };
    struct Count { long tries = 0, made = 0, today = 0, wrong = 0; };
    std::map<std::string, Count> counts;
    std::map<std::string, long> odd;
    const auto setting = [&](unsigned place, bool fight) {
        Setting s;
        s.place = place, s.fight = fight;
        s.mirrored = r.p(0.5f), s.left_handed = r.p(0.3f);
        s.size = r.u(0.90f, 1.10f), s.quick = r.u(0.80f, 1.25f), s.shake = r.u(0, 0.003f);
        for (auto& h : s.off) for (float& v : h) v = r.u(-0.03f, 0.03f);
        return s;
    };
    const unsigned places[5] = {kFeet, kAir, kSwing, kWall, kRide};
    while (frames < thousand * 1000) {
        for (const Gesture& g : all) {
            for (const unsigned place : places) for (int fight = 0; fight < 2; fight++) {
                const unsigned where = g.move == kNobody ? g.where : row(g.move).where;
                const bool here = (where & place) && (where & (fight ? kFight : kCalm));
                if (!here && g.move == kNobody) continue;
                if (!here && !r.p(0.3f)) continue;
                if (!(g.rest_where & place) || !(g.rest_where & (fight ? kFight : kCalm))) continue;
                Setting s = setting(place, fight != 0);
                s.seated = place == kFeet && r.p(0.25f);
                if (g.hands == 1 && !(g.flags & kPhoneOther) && !fight && !mixed) s.phone_other = r.p(0.2f);
                const Seen seen = act(g, s, r, frames);
                const int own = index_of(g.move);
                Count& c = counts[g.name];
                for (int k = 0; k < kNews; k++) {
                    if (k == own || !seen.begun[k] || (!here && settled(kNew[k], g.move))) continue;
                    // (two of them are Off by default and share their movement by nature: the wrist's web, the two squeezes)
                    odd[std::string(g.name) + " began " + row(kNew[k]).name + (fight ? ", in a fight" : "")]++;
                    c.wrong++;
                }
                for (const auto& two : seen.together) if (!settled(two.first, two.second)) odd[std::string("two at once without a line in kPairs: ") + row(two.first).name + " / " + row(two.second).name]++, c.wrong++;
                if (own < 0) continue;
                if (here) {
                    c.tries++;
                    c.made += seen.begun[own] > 0;
                    if (seen.begun[own] > 0 && g.hands == 1 && seen.by[own] != (s.mirrored ? 0 : 1)) odd[std::string(g.name) + ": the other hand's"]++, c.wrong++;
                    const unsigned extra = mixed ? 0 : seen.today & ~beside(g.move);  // (the other hand's are meant)
                    if (extra) {
                        c.today++;
                        for (int i = 0; i < 17; i++) if (extra & (1u << i)) odd[std::string(g.name) + (fight ? " in a fight" : "") + " is also today's: " + today_name(1u << i)]++;
                    }
                } else if (seen.begun[own]) {
                    odd[std::string(g.name) + " began where it should not: place " + std::to_string(place) + (fight ? " fight" : " calm")]++;
                    c.wrong++;
                }
            }
        }
    }
    for (const Gesture& g : all) {
        const Count& c = counts[g.name];
        if (g.move == kNobody) continue;
        const float share = c.tries ? 100.0f * c.made / c.tries : 0;
        if (mixed && c.tries == 0 && c.wrong == 0) { apart++; continue; }  // (the two are never done in the same place)
        if (mixed && share >= 97.0f && c.wrong == 0) { fine++; continue; }
        check(c.tries > 0 && share >= 97.0f && c.today == 0 && c.wrong == 0, "%s: begun %.1f %% of %ld times, today's moves beside it %ld, others or elsewhere %ld", g.name, share, c.tries, c.today, c.wrong);
    }
    if (mixed) check(fine >= 55 && fine + apart == static_cast<int>(all.size()), "%d of %d pairs of hands: each new move begins, nothing else does; %d never meet (%ld frames)", fine, static_cast<int>(all.size()), apart, frames);
    long wrong = 0;
    if (!mixed) for (const Gesture& g : all) if (g.move == kNobody) wrong += counts[g.name].wrong;
    if (!mixed) check(wrong == 0, "%d of today's gestures and idle movements begin none of them (%ld frames)", static_cast<int>(std::count_if(all.begin(), all.end(), [](const Gesture& g) { return g.move == kNobody; })), frames);
    for (const auto& o : odd) std::printf("  %6ld x %s\n", o.second, o.first.c_str());
}
}  // namespace

int main(int argc, char** argv) {
    const std::string part = argc > 1 ? argv[1] : "table";
    const long thousand = argc > 2 ? std::atol(argv[2]) : 300;
    const unsigned seed = argc > 3 ? static_cast<unsigned>(std::atol(argv[3])) : 86;
    if (part == "table") part_table(), part_claims();
    else if (part == "trigger") part_trigger(thousand, seed);
    else if (part == "a") part_a(thousand, seed);
    else if (part == "hand") part_hand(thousand, seed);
    else if (part == "grip") part_grip(thousand, seed);
    else if (part == "starts") part_starts(thousand, seed);
    else if (part == "mixed") part_starts(thousand, seed, true);
    else return std::printf("no part %s\n", part.c_str()), 2;
    std::printf("claims_test %s: %ld checks, %ld failed\n", part.c_str(), g_checks, g_failed);
    return g_failed ? 1 : 0;
}
