// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 99): the fight's signs (vr/fight_signs.h): what a danger asks for, whose sign shows, when a button stands beside it,
// what he has learned. Run: tools/test_fight_signs.py (with mutations of the header)
#include <cstdio>
#include <cstring>

#include "vr/fight_arm.h"
#include "vr/fight_signs.h"
using namespace tvr;
using namespace tvr::signs;
using quest::Vec3;

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s\n", what);
}
static int count(const CombatMark* m, int n, int kind) {
    int k = 0;
    for (int i = 0; i < n; i++) k += m[i].kind == kind;
    return k;
}
static const CombatMark* first(const CombatMark* m, int n, int kind) {
    for (int i = 0; i < n; i++) if (m[i].kind == kind) return &m[i];
    return nullptr;
}

static void dangers() {
    Foe f;
    f.id = 7, f.type = 40000;
    check(danger_of(moves::kSideUnknown, nullptr).answer == kAnswerStrike, "nothing known of him: struck back, as until now");
    f.flags = kFoeCounter;
    check(danger_of(moves::kSideUnknown, &f).answer == kAnswerStrike && danger_of(moves::kSideUnknown, &f).told, "the game takes a counter: strike");
    f.flags = kFoeDodge, f.avoid = 4;
    check(danger_of(moves::kSideAir, &f).answer == kAnswerStrike, "to be dodged in place: the game's block, no move asked");
    for (int side = 0; side < 4; side++) {
        f.avoid = side;
        const Danger d = danger_of(moves::kSideUnknown, &f);
        check(d.answer == kAnswerDodge && d.side == side && d.told, "a blow with a side: only that way out of it");
    }
    f.flags = 0;
    check(danger_of(moves::kSideLeft, &f).answer == kAnswerDodge && danger_of(moves::kSideLeft, &f).side == moves::kSideLeft, "the warning's own name says the side before the flag");
    for (int t : {150002, 150003, 150009, 40008, 150004}) {
        f.type = t;
        const Danger d = danger_of(moves::kSideUnknown, &f);
        check(d.answer == kAnswerDodge && d.side == moves::kSideUnknown, "a gun, a rocket, a giant: out of the way, either side");
        f.flags = kFoeCounter;
        check(danger_of(moves::kSideUnknown, &f).answer == kAnswerStrike, "... but the game's own word comes first");
        f.flags = 0;
    }
}

static marks::MarkIn view() {
    marks::MarkIn in;
    in.gate = true;
    in.eye = Vec3{0, 1.6f, 0}, in.neck = Vec3{0, 1.48f, 0.1f}, in.fwd = Vec3{0, 0, -1}, in.right = Vec3{1, 0, 0};
    return in;
}
static void dressed() {
    const marks::MarkIn in = view();
    CombatMark cue;
    cue.kind = kMarkCue, cue.rank = kRankDanger, cue.enemy = 7, cue.rgb = kMarkSense, cue.size = 0.12f, cue.at = Vec3{0, 1.99f, -2};
    Foe foe;
    foe.id = 7, foe.feet = Vec3{0, 0, -2};
    const auto run = [&](CombatMark* m, int n, Danger d, int glyph, const Foe* f) {
        return dress_dangers(m, n, kCombatMarksMax, in, [&](int, DangerLook& l) { l.d = d, l.glyph = glyph, l.foe = f; return true; });
    };
    CombatMark m[kCombatMarksMax];
    m[0] = cue;
    int n = run(m, 1, Danger{kAnswerStrike, moves::kSideUnknown, true}, kMarkNone, &foe);
    check(n == 1 && m[0].kind == kMarkCue, "to be struck back: the Spider-Sense's lines alone, as before");
    m[0] = cue;
    n = run(m, 1, Danger{kAnswerDodge, moves::kSideLeft, true}, kMarkY, &foe);
    const CombatMark* a = first(m, n, kMarkArrow);
    check(n == 3 && count(m, n, kMarkBroken) == 1 && a != nullptr && a->way.x < -0.9f && a->at.x < 0 && a->own && a->rgb == kMarkSense,
          "to the left: a broken circle and one arrow left, in the danger's colour");
    check(first(m, n, kMarkY) != nullptr && first(m, n, kMarkY)->at.x > 0, "its button on the free side");
    for (int i = 0; i < n; i++) check(m[i].enemy == 7 && m[i].rank == kRankDanger, "all of it one sign, on that enemy");
    m[0] = cue;
    n = run(m, 1, Danger{kAnswerDodge, moves::kSideDown, true}, kMarkNone, &foe);
    a = first(m, n, kMarkArrow);
    check(a != nullptr && a->way.y < -0.9f && a->at.y - a->size > 1.75f + 0.05f, "a duck: the arrow down, over his face, never on it");
    m[0] = cue;
    n = run(m, 1, Danger{kAnswerDodge, moves::kSideUnknown, false}, kMarkNone, &foe);
    check(count(m, n, kMarkArrow) == 2, "either way: two arrows");
    // far off, in view, his body not read: marks::plan put the cue at the edge with an arrow toward him
    CombatMark edge = cue, toward = cue;
    edge.edge = true, edge.at = Vec3{0.8f, 1.5f, 0}, edge.size = 0.07f;
    toward.kind = kMarkArrow, toward.way = Vec3{1, 0, 0};
    foe.feet = Vec3{1, 0, -11};
    m[0] = edge, m[1] = toward;
    n = run(m, 2, Danger{kAnswerStrike, moves::kSideUnknown, true}, kMarkNone, &foe);
    check(n == 1 && !m[0].edge && m[0].at.z < -10.9f && m[0].at.y - m[0].size > 1.70f, "a gunman 11 m ahead: his sign over his head, not at the edge of the view");
    const float near_deg = sign_size(2.0f) / 2.0f, far_deg = sign_size(12.0f) / 12.0f;
    check(far_deg > 0.7f * near_deg, "a sign keeps its size to the eye up to 12 m");
    // behind him: the edge stays, and its arrow, unless the danger has a side of its own
    foe.feet = Vec3{0.3f, 0, 4};
    m[0] = edge, m[1] = toward;
    n = run(m, 2, Danger{kAnswerStrike, moves::kSideUnknown, true}, kMarkNone, &foe);
    check(n == 2 && m[0].edge, "behind him: the cue and its arrow at the edge, as before");
    m[0] = edge, m[1] = toward;
    n = run(m, 2, Danger{kAnswerDodge, moves::kSideLeft, true}, kMarkNone, &foe);
    check(count(m, n, kMarkArrow) == 1 && first(m, n, kMarkArrow)->way.x < -0.9f, "... with a side: one arrow alone, the way to go");
    m[0] = edge, m[1] = toward;
    n = dress_dangers(m, 2, kCombatMarksMax, in, [](int, DangerLook&) { return false; });
    check(n == 0, "his blow over: nothing of it stays");
}

static void cutting() {
    const auto mark = [](int enemy, int rank, float shown) { CombatMark m; m.kind = kMarkArrow, m.enemy = enemy, m.rank = rank, m.pulse = shown; return m; };
    CombatMark m[kCombatMarksMax] = {mark(1, kRankNext, 1), mark(1, kRankDanger, 0.2f), mark(1, kRankDanger, 0.2f), mark(2, kRankRing, 5), mark(3, kRankFinisher, 0.1f), mark(4, kRankWrap, 2)};
    int n = cut(m, 6);
    check(n == 3 && m[0].rank == kRankDanger && m[1].rank == kRankDanger && m[2].enemy == 3, "one sign an enemy, two in view, the most urgent");
    CombatMark q[4] = {mark(5, kRankDanger, 0.1f), mark(6, kRankDanger, 0.6f), mark(8, kRankDanger, 0.3f), mark(9, kRankNext, 3)};
    n = cut(q, 4);
    check(n == 2 && q[0].enemy == 6 && q[1].enemy == 8, "three attack: the two whose blows began first");
    CombatMark d[2] = {mark(1, kRankNext, 1), mark(2, kRankWrap, 1)};
    check(cut(d, 2, kSignsMost, kRankDanger) == 0, "the game's own dodge arrow up: no sign but the danger's");
}

static void lessons() {
    Lesson l;
    check(button_shown(kButtonsAsNeeded, l) && !button_shown(kButtonsOff, l) && button_shown(kButtonsAlways, Lesson{99, 0, true}), "off, as needed, always");
    Offers o;
    double t = 0;
    int with = 0;
    for (int k = 0; k < 8; k++) {  // offered eight times, each up for 1 s; the first missed, the second barely up, never done
        const Offer* a = nullptr;
        for (int i = 0; i < 72; i++) a = o.show(kTeachDodge, 7, kButtonsAsNeeded, t), t += 1 / 72.0;
        with += a->button;
        o.done(kTeachCounter, 7, t);  // (another move: no answer to this one)
        if (k < 4) o.lesson[kTeachDodge].missed = 0;
        t += 0.3;
        o.sweep(t, k >= 4 && k < 6, nullptr, 0);
        if (k < 4) o.lesson[kTeachDodge].missed = 0;
    }
    check(with == 4, "the button stands by it the first four times, then no more while he misses fewer than two in a row");
    Offers p;
    p.lesson[kTeachWrap] = Lesson{9, 2, false};
    check(p.show(kTeachWrap, 1, kButtonsAsNeeded, 1.0)->button, "missed twice in a row: the button again");
    const double ms = p.done(kTeachWrap, 1, 1.25);
    check(ms > 249 && ms < 251 && p.lesson[kTeachWrap].known && p.lesson[kTeachWrap].missed == 0, "done: after how long, and he knows it");
    check(p.done(kTeachWrap, 1, 1.30) < 0, "... once");
    p.sweep(2.0, false, nullptr, 0);
    p.lesson[kTeachWrap].missed = 5;
    check(!p.show(kTeachWrap, 1, kButtonsAsNeeded, 3.0)->button, "what he has done once: its button gone for good");
    Offers r;
    r.show(kTeachDown, 1, 1, 0), r.show(kTeachDown, 1, 1, 0.2);
    Ended e[2];
    check(r.sweep(0.3, false, e, 2) == 0 && r.sweep(0.5, false, e, 2) == 1 && !e[0].done && r.lesson[kTeachDown].missed == 0, "up for 0.2 s: no chance, no miss");
    r.show(kTeachDown, 2, 1, 1.0), r.show(kTeachDown, 2, 1, 1.6), r.sweep(2.0, true, e, 2);
    check(r.lesson[kTeachDown].missed == 0, "the gate shut on it: no miss");
    r.show(kTeachDown, 2, 1, 3.0), r.show(kTeachDown, 2, 1, 3.6), r.sweep(4.0, false, e, 2);
    check(r.lesson[kTeachDown].missed == 0, "an offer let go by is no miss");
    const auto up = [&](double t, double s, bool quiet) { r.show(kTeachWrap, 2, 1, t), r.show(kTeachWrap, 2, 1, t + s), r.sweep(t + s + 0.4, quiet, e, 2); return r.lesson[kTeachWrap].missed; };
    check(up(5, 0.2, false) == 0 && up(6, 0.6, true) == 0, "one that asks an answer: barely up, or the gate shut: no miss");
    check(up(8, 0.6, false) == 1, "up 0.6 s and not done: missed");
    char text[600];
    Lesson back[kTeaches], from[kTeaches];
    from[kTeachDodge] = Lesson{4, 1, true}, from[kTeachOpen] = Lesson{120, 0, false};
    const int k = write_lessons(from, text, sizeof text);
    for (const char* q = text; q < text + k;) { char line[64]; int i = 0; while (*q != '\n') line[i++] = *q++; line[i] = 0; q++; read_lesson(line, back); }
    bool same = true;
    for (int i = 0; i < kTeaches; i++) same = same && back[i] == from[i];
    check(same, "written and read back the same");
    read_lesson("dodge x", back), read_lesson("", back), read_lesson("nobody 1 2 1", back);
    check(back[kTeachDodge] == from[kTeachDodge], "a line that is none is left alone");
    check(button_mark(kButtonY, false) == kMarkY && button_mark(kButtonY, true) == kMarkB && button_mark(kButtonA, true) == kMarkX && button_mark(kNoButton, true) == kMarkNone, "left-handed: the buttons change hands");
}

static void windows() {
    Window w;
    w.step(0, 1.0), w.step(0, 1.2);
    check(!w.over && w.ms() < 0, "no flag yet: not over");
    w.step(kFoeCounter, 1.3), w.step(kFoeCounter, 1.5), w.step(0, 1.52);
    check(!w.over, "a frame without it: not over yet");
    w.step(0, 1.6);
    check(w.over && w.ms() > 199 && w.ms() < 201, "seen and gone: over, 200 ms long");
    moves::GateIn g;
    g.first_person = g.play = g.fight = true;
    check(moves::prompt_gate(g) && !moves::danger_gate(g), "no arrow of the game's: the usual gate");
    g.qte = true;
    check(!moves::prompt_gate(g) && !moves::danger_gate(g), "a quick-time event: no sign at all");
    g.qte_blow = true;
    check(!moves::prompt_gate(g) && moves::danger_gate(g), "a blow's own arrow: the danger's sign alone");
    g.cutscene = true;
    check(!moves::danger_gate(g), "... never in a scene");
}

// 3, 5, 6: the heavy punch, one who lies, the tap-fast, the web combo's trigger
static void moves_signs() {
    marks::MarkIn in;
    in.eye = Vec3{0, 1.62f, 0}, in.neck = Vec3{0, 1.45f, 0}, in.fwd = Vec3{0, 0, -1}, in.right = Vec3{1, 0, 0};
    CombatMark m[8];
    Foe f;
    f.id = 3, f.feet = Vec3{0, 0, -2}, f.dist = 2, f.health = 1;
    check(heavy_marks(f, 0.5f, 1, in, m, 8) == 1 && m[0].kind == kMarkFist && m[0].fill == 0.5f && m[0].rank == kRankHeavy && m[0].at.z > -1.7f, "the heavy punch: a fist before his chest, half full");
    check(heavy_marks(f, 1, 1, in, m, 0) == 0, "no room: none");
    Foe two[3] = {f, f, f};
    two[0].id = 1, two[0].flags = kFoeLies, two[0].feet = Vec3{0, 0, -1.4f}, two[0].dist = 1.4f;
    two[1].id = 2, two[1].flags = kFoeLies, two[1].feet = Vec3{1.6f, 0, -0.6f}, two[1].dist = 1.7f;
    DownNo why = kDownOk;
    const auto look = [](float x, float y, float z) { const float l = std::sqrt(x * x + y * y + z * z); return Vec3{x / l, y / l, z / l}; };
    check(down_pick(two, 2, in.eye, look(0, -0.9f, -1), why) == 0, "the one looked at of two who lie");
    check(down_pick(two, 2, in.eye, look(1.6f, -1.2f, -0.6f), why) == 1, "... the other one");
    check(down_pick(two, 2, in.eye, look(0, 0.2f, -1), why) == -1 && why == kDownNotSeen, "he looks up: nobody, and why");
    two[0].dist = 2.4f, two[1].dist = 2.6f;
    check(down_pick(two, 2, in.eye, look(0, -0.9f, -1), why) == -1 && why == kDownFar, "too far: why");
    two[0].dist = 1.4f, two[0].flags = kFoeLies | kFoeTied;
    check(down_pick(two, 1, in.eye, look(0, -0.9f, -1), why) == -1 && why == kDownNobody, "webbed up already: not struck");
    two[0].flags = kFoeLies, two[1].flags = 0, two[1].feet = Vec3{0, 0, -1.0f}, two[1].dist = 1.0f;
    check(down_pick(two, 2, in.eye, look(0, -0.45f, -1), why) == -1 && why == kDownStands, "one who stands nearer to his look keeps the blow");
    two[1].flags = kFoeTied;
    check(down_pick(two, 2, in.eye, look(0, -0.7f, -1), why) == 0, "... not one webbed up");
    check(down_marks(two[0], true, 1, in, m, 8) == 1 && m[0].kind == kMarkSlam && m[0].way.y < -0.9f && m[0].alpha > 0.99f && down_marks(two[0], false, 1, in, m, 8) == 1 && m[0].alpha < 0.6f,
          "chevrons down; faint while no blow reaches him");
    check(mash_marks(f, 60, 0.26f, in, kMarkX, m, 8) == 2 && m[0].kind == kMarkFist && std::fabs(m[0].fill - 0.6f) < 0.01f && m[1].kind == kMarkX, "the tap-fast: full as the game's gauge, X beside");
    const float big = m[0].size;
    mash_marks(f, 60, 0.49f, in, kMarkNone, m, 8);
    check(m[0].size < big, "... it beats");
    check(combo_marks(f, 0.1f, in, kMarkB, m, 8) == 2 && m[0].kind == kMarkTrigger && m[0].fill == 0 && m[0].alpha > 0.99f && m[0].at.y < 1.0f, "the web combo: the trigger at his belt, at once, B beside");
    f.flags = kFoeLies;
    check(combo_marks(f, 0.1f, in, kMarkB, m, 8) == 0, "... not on one who lies");
}

// 7, 10: his own arms (vr/fight_arm.h)
static void arms() {
    using namespace arm;
    ArmNow a[2];
    for (int h = 0; h < 2; h++) {
        a[h].valid = true, a[h].wrist = Vec3{h == 0 ? -0.18f : 0.18f, 1.40f, -0.40f}, a[h].fingers = Vec3{0, 0.6f, -0.8f}, a[h].back = Vec3{0, 0.8f, 0.6f};
        for (LightNow& l : a[h].light) l.has = true;
    }
    const Vec3 eye{0, 1.62f, 0}, ahead{0, 0, -1};
    CombatMark m[kCombatMarksMax];
    ArmSigns s;
    double now = 5;
    int n = 0;
    const auto run = [&](int frames, bool fight, Vec3 look, int combo = 0, bool lights = true) { for (int i = 0; i < frames; i++) now += 1 / 72.0, n = s.step(a, lights, combo, fight, eye, look, now, 1 / 72.0f, m, kCombatMarksMax); };
    run(2, true, ahead);
    check(n == 10 && m[0].alpha < 0.5f, "a fight begins: they come up, not at once");
    run(20, true, ahead);
    check(n == 10 && m[0].alpha > 0.99f && count(m, n, kMarkLight) == 8 && count(m, n, kMarkBar) == 2, "both arms: four lights and a bar each");
    bool apart = true, out = true;
    for (int i = 0; i < 5; i++) {
        const Vec3 d = m[i].at - a[0].wrist;
        out = out && moves::dot(d, a[0].back) > 0.04f && moves::dot(d, a[0].fingers) < -0.05f && moves::dot(d, a[0].fingers) > -0.20f;
        for (int k = 0; k < i; k++) apart = apart && quest::length(m[i].at - m[k].at) > 0.022f && m[i].enemy != m[k].enemy;
    }
    check(apart && out, "one beside the other on the forearm's back, up from the wrist, each its own");
    bool own = true;
    for (int i = 0; i < n; i++) own = own && m[i].own && m[i].enemy < 0;
    check(own && m[0].rgb == kLightRgb[kTie] && m[2].rgb == kLightRgb[kShock], "their own colours, nobody's sign");
    a[0].light[kSplat].ready = 0.4f, a[1].light[kPower] = {true, 0.1f, true}, a[1].light[kCloak].has = false;
    run(3, true, ahead);
    check(n == 9 && std::fabs(m[1].fill - 0.4f) < 0.01f && m[1].alpha < 0.9f && m[n - 1].kind == kMarkBar && m[n - 1].rgb == kHotRgb, "resting: its rim part drawn, fainter; too hot: red; a move he has not: no light");
    const float size = m[1].size;
    a[0].light[kSplat].ready = 1;
    run(1, true, ahead);
    check(s.backs == 1 && m[1].size > 1.3f * size && m[1].fill == 1, "back: bigger for a moment, whole");
    run(60, true, ahead);
    check(s.backs == 1 && std::fabs(m[1].size - size) < 1e-4f, "... then as ever");
    a[0].back = Vec3{0, -0.8f, -0.6f};
    run(20, true, ahead);
    check(n == 4, "that side of the arm away from him: none there");
    a[0].back = Vec3{0, 0.8f, 0.6f}, a[1].valid = false;
    run(20, true, ahead, 7);
    const CombatMark* c = first(m, n, kMarkCount);
    check(n == 6 && c != nullptr && std::fabs(c->fill - 0.007f) < 1e-5f && c->rgb == kCountRgb && moves::dot(c->at - a[0].wrist, a[0].fingers) > 0.05f, "the combo on the left hand's back; a hand not seen: nothing");
    const float still = c != nullptr ? c->size : 0;
    run(1, true, ahead, 21);
    c = first(m, n, kMarkCount);
    check(c != nullptr && c->rgb == kCountGoldRgb && c->size > still * 1.1f, "... gold from 20, it beats as it grows");
    run(1, true, ahead, 1);
    check(first(m, n, kMarkCount) == nullptr, "one blow is no combo");
    run(20, true, ahead, 5, false);
    check(n == 1 && m[0].kind == kMarkCount, "the lights Off: the combo alone");
    run(30, false, Vec3{0, 0.6f, -0.8f}, 5);
    check(n == 0, "no fight, he looks elsewhere: nothing");
    const Vec3 at_arm{-0.18f / 0.5f, -0.30f / 0.5f, -0.35f / 0.5f};
    run(8, false, at_arm);
    check(n == 0, "a passing look: nothing");
    run(30, false, at_arm);
    check(n == 5, "he looks at his arm: its lights");
    // the game's own way to keep a number (0x1b888c)
    std::uint32_t mem[4] = {0, 0, 0xa1b2c3d4u, 0};
    const auto word = [&](std::uint32_t at) { return mem[at / 4]; };
    mem[1] = 37u ^ mem[2], mem[3] = 37u ^ 0xd4c3b2a1u;
    check(kept_number(word, 0) == 37, "the game's kept number read");
    mem[3] ^= 1;
    check(kept_number(word, 0) == -1, "... one that is not whole: not read");
    // the marks' movement (SpaceWarp): each light goes with itself, not with its neighbour
    CombatMark then[2] = {m[0], m[1]}, x = m[1];
    x.at = m[0].at;
    check(marks::mark_was(x, then, 2) == &then[1], "a fast hand: each light is the same light as before");
}

// 8. out of the air: whom, how far, how fast, where he ends
static void dives() {
    const Vec3 eye{0, 4, 0}, look{0, -0.35f, -0.94f};
    Foe f[3];
    for (int i = 0; i < 3; i++) f[i].id = i + 1, f[i].health = 1;
    f[0].feet = Vec3{0.6f, 0, -7}, f[1].feet = Vec3{0, 0, -7.4f}, f[2].feet = Vec3{-6, 0, -3};
    DiveNo why = kDiveNobody;
    check(dive_pick(f, 3, eye, look, why) == 1 && why == kDiveOk, "from the air: the one nearest to his look");
    for (unsigned flag : {unsigned(kFoeTied), unsigned(kFoeOnWall), unsigned(kFoeLies)}) {
        f[1].flags = flag;
        check(dive_pick(f, 3, eye, look, why) == 0, "webbed up, on a wall or lying: not him");
    }
    f[1].flags = 0, f[1].health = 0;
    check(dive_pick(f, 3, eye, look, why) == 0, "a beaten one: not him");
    check(dive_pick(f + 2, 1, eye, look, why) == -1 && why == kDiveNotSeen, "to the side of his look: nobody, and why");
    f[0].feet = Vec3{0, 0, -9.6f};
    check(dive_pick(f, 1, eye, look, why) == -1 && why == kDiveTooFar, "further than 9 m: nobody, and why");
    f[0].feet = Vec3{0, 2.2f, -0.9f};
    check(dive_pick(f, 1, eye, Vec3{0, -0.6f, -0.8f}, why) == -1, "against him already: an ordinary blow");
    check(dive_pick(f, 0, eye, look, why) == -1 && why == kDiveNobody, "no enemy: no reason told");
    Foe a;
    a.feet = Vec3{0, 0, -1.5f};
    check(std::fabs(dive_gap(a, Vec3{0, 1.75f, 0}) - 1.5f) < 0.01f, "standing before him: how far they are apart, level");
    check(std::fabs(dive_gap(a, Vec3{0, 2.15f, 0}) - 1.5f) < 0.01f && dive_gap(a, Vec3{0, 4.75f, 0}) > 2.8f, "a little higher: no further; three metres over him: not there yet");
    const float way[3] = {0.6f, 0, -0.8f};
    float v[3];
    const auto speed = [&] { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); };
    dive_speed(way, 2, v);
    check(std::fabs(speed() - kDiveSlow) < 0.01f && v[0] > 0 && v[2] < 0, "near: never slow, straight at him");
    dive_speed(way, 6, v);
    check(std::fabs(speed() - 15) < 0.01f, "6 m in 0.4 s");
    dive_speed(way, 9, v);
    check(std::fabs(speed() - kDiveFast) < 0.6f, "the furthest: fast, no more than the most");
    dive_ends(way, 2, 1, v);
    check(v[2] == 1.2f && v[0] < 0 && v[0] > -1, "struck: he stops, a little up and back off him");
    dive_ends(way, 1, -1, v);
    check(v[1] == -1.2f && v[0] < 0 && v[2] > 0, "... whichever way up is in that world");
    marks::MarkIn in = view();
    in.eye = eye;
    a.id = 4, a.feet = Vec3{0, 0, -6};
    CombatMark m[4];
    int n = dive_marks(a, 1, in, kMarkX, m, 4);
    check(n == 2 && m[0].kind == kMarkStraight && m[1].kind == kMarkX && m[0].at.y < 1.4f && m[0].at.z > -6 && m[1].at.x > m[0].at.x + m[0].size, "the ring with the dot before his chest, X beside it, clear of his face and of each other");
    check(dive_marks(a, 1, in, kMarkNone, m, 4) == 1 && dive_marks(a, 1, in, kMarkX, m, 1) == 1 && dive_marks(a, 1, in, kMarkX, m, 0) == 0, "no button known: the ring alone; no room: no more than fit");
}

// 9. his guard: when it is up, what became of it, whose wears the sign
static void guards() {
    check(guard_up(true, true, true, 1) && !guard_up(false, true, true, 900) && !guard_up(true, false, true, 900) && !guard_up(true, true, false, 900) && !guard_up(true, true, true, 0), "his guard is up: all three and points left");
    check(foe_kind(150000) == kShield && foe_kind(150001) == kBaton && foe_kind(40011) == kBat && foe_kind(150007) == kBat && foe_kind(80000) == kKnife && foe_kind(40012) == kFlyer && foe_kind(150008) == kTaser && foe_kind(150009) == kGun, "the kinds as the game's own table has them");
    check(breaks_guard(52) && breaks_guard(55) && breaks_guard(69) && !breaks_guard(51) && !breaks_guard(56) && !breaks_guard(68), "a counter near him and the web combo D5 open it, no other");
    Guards g;
    Guards::One* o = nullptr;
    Foe a;
    a.id = 5, a.type = 150000, a.health = 100, a.dist = 2, a.feet = Vec3{0, 0, -2};
    check(guard_of(a) == kGuardNone && g.step(a, 1, o) == Guards::kSame && o == nullptr, "no guard: nothing kept of him");
    a.guard = 2000;
    check(guard_of(a) == kGuardWorn && g.step(a, 2, o) == Guards::kUp && g.worn(5) == 0, "a shield up");
    check(g.step(a, 2.1, o) == Guards::kSame, "... nothing new");
    a.guard = 1500;
    check(g.step(a, 2.2, o) == Guards::kWorn && std::fabs(g.worn(5) - 0.25f) < 1e-4f && o->was == 2000 && o->blows == 1, "a blow wears it down: a quarter");
    a.guard = 0;
    check(g.step(a, 2.3, o) == Guards::kOpened && g.step(a, 2.4, o) == Guards::kSame, "none left: open, once");
    Foe b = a;
    b.id = 6, b.type = 150001, b.guard = 101600, b.weapon_ms = 3000;
    check(guard_of(b) == kGuardCurrent && g.step(b, 3, o) == Guards::kUp, "an electric baton has its current");
    b.guard = 0, b.weapon_ms = 0;
    check(g.step(b, 4, o) == Guards::kOpened, "gone after 3 s: he opened him");
    b.guard = 101600, g.step(b, 14, o), b.weapon_ms = 11990, g.step(b, 26, o), b.guard = 0, b.weapon_ms = 0;
    check(g.step(b, 26.1, o) == Guards::kRanOut, "gone after its 12 s: by itself");
    for (int i = 0; i < 12; i++) {
        Foe c = a;
        c.id = 20 + i, c.guard = 700;
        check(g.step(c, 30 + i, o) == Guards::kUp && o->id == 20 + i, "more of them than are kept: the one not seen longest makes room");
    }
    const Vec3 eye{0, 1.6f, 0}, look{0, -0.2f, -0.98f};
    Foe f[3];
    for (int i = 0; i < 3; i++) f[i].id = i + 1, f[i].type = 150000, f[i].health = 1, f[i].guard = 900, f[i].feet = Vec3{static_cast<float>(i) - 1.0f, 0, -3}, f[i].dist = 3;
    check(open_pick(f, 3, eye, look) == 1, "the sign: on the one he looks at");
    f[2].target = true;
    check(open_pick(f, 3, eye, look) == 2, "... the game's target before him");
    f[2].dist = 7;
    check(open_pick(f, 3, eye, look) == 1, "... not from further than 6 m");
    for (unsigned flag : {unsigned(kFoeTied), unsigned(kFoeLies), unsigned(kFoeStunned)}) {
        f[1].flags = flag;
        check(open_pick(f + 1, 1, eye, look) == -1, "webbed up, lying or dazed: other signs");
    }
    f[1].flags = 0;
    check(open_pick(f + 1, 1, eye, Vec3{1, 0, 0}) == -1, "he looks elsewhere: none");
    marks::MarkIn in = view();
    CombatMark m[4];
    int n = open_marks(f[1], 0.4f, 1, in, kMarkX, m, 4);
    check(n == 2 && m[0].kind == kMarkFist && std::fabs(m[0].fill - 0.4f) < 1e-4f && m[1].kind == kMarkX && m[0].rank == kRankOpen && m[0].at.y < 1.1f && m[0].at.z > -2.6f && m[1].at.x > m[0].size, "a shield: a fist in a ring as full as it is worn, before it, X beside");
    f[1].type = 150001;
    n = open_marks(f[1], 0, 1, in, kMarkNone, m, 4);
    check(n == 1 && m[0].kind == kMarkCue && m[0].rank == kRankOpen && m[0].pulse == 0, "an electric baton: the counter's ring of short lines, still");
    fight_colours::paint(m, 1, *fight_colours::named("goblin"));
    check(m[0].rgb == 0x5dff3a, "... in his fight colour: the danger's red only as he strikes");
    m[0].rank = kRankDanger, m[0].rgb = kMarkSense;
    fight_colours::paint(m, 1, *fight_colours::named("goblin"));
    check(m[0].rgb == kMarkSense, "... that one keeps the danger's");
    f[1].guard = 0;
    check(open_marks(f[1], 1, 1, in, kMarkY, m, 4) == 0, "open: none");
}

int main() {
    guards(), dives(), dangers(), dressed(), cutting(), lessons(), windows(), moves_signs(), arms();
    std::printf("fight_signs: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
