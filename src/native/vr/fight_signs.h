// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 99; the owner: "basically every combat feature should be properly mapped to a gesture/on screen
// arrow/tirgger/circle/whatever you see fit alongside button prompts as needed ... make combat as good as can be. keeping in mind
// arkham shadow inspiration"): ONE LANGUAGE OF SIGNS for the fight, in the world, in both eyes, in his fight colours (drawn by
// combat_marks.h's quads):
//   ARROW          move this way (lean, duck, swing that hand)
//   CLOSING CIRCLE when: it runs out with the moment
//   BROKEN CIRCLE  this one cannot be struck back: get out of its way
//   TRIGGER MARK   pull the trigger; it fills while he should hold it
//   CHEVRONS DOWN  strike down
//   FIST IN A RING hold the fist back; the ring fills
//   BUTTON         small beside the sign: the button that does the same (option fight_buttons)
// At most one sign on an enemy and two in view; the most urgent wins: danger, finisher, wrap, strike circle, heavy, the next blow,
// the target ring (cut). Pure: no guest memory, no headset (tests/fight_signs_test.cpp).
#include <algorithm>
#include <cmath>
#include <cstring>

#include "vr/combat_colours.h"
#include "vr/combat_marks.h"
#include "vr/combat_moves.h"

namespace tvr::signs {

// ---- what a move is answered with, and whether its button is still shown beside the sign
enum Teach : int {
    kTeachDodge = 0,   // out of the way (a lean, a duck, a hand swept)          Y
    kTeachCounter,     // strike or block toward him                             Y
    kTeachFinisher,    // both fists down                                        A
    kTeachWrap,        // hold the web on a dazed one                            B
    kTeachHeavy,       // the fist held back, then thrown
    kTeachWebCombo,    // a web shot in the combo's window                       B
    kTeachDown,        // a fist down on one who lies
    kTeachAir,         // a blow at him out of the air                           X
    kTeachCurrent,     // an electric baton: counter him, and its current is off    Y
    kTeachOpen,        // a shield, a thick bat: strike until his guard is gone    X
    kTeachMash,        // the takedown's tap-fast: strike and strike              X
    kTeaches
};
enum Button : int { kNoButton = 0, kButtonA, kButtonB, kButtonX, kButtonY };
struct TeachRow {
    const char* key;   // (the file of what he knows; the log)
    int button;        // the game's own button for it (its pad's names)
    int rank;          // its marks' (combat_marks.h MarkRank)
    bool asked = true; // it wants an answer: let go by, it is a miss (else only an offer: he may do something better)
};
constexpr TeachRow kTeachRows[kTeaches] = {
    {"dodge", kButtonY, kRankDanger}, {"counter", kButtonY, kRankDanger}, {"finisher", kButtonA, kRankFinisher}, {"wrap", kButtonB, kRankWrap}, {"heavy", kNoButton, kRankHeavy, false},
    {"web_combo", kButtonB, kRankNext, false}, {"down", kNoButton, kRankNext, false}, {"air", kButtonX, kRankNext, false}, {"current", kButtonY, kRankOpen, false}, {"open", kButtonX, kRankOpen, false},
    {"takedown", kButtonX, kRankFinisher},
};

enum ButtonsOption : int { kButtonsOff = 0, kButtonsAsNeeded = 1, kButtonsAlways = 2 };
constexpr int kTeachFirst = 4;   // the first times a move is offered
constexpr int kTeachMisses = 2;  // ... and again after so many missed in a row
struct Lesson {
    int offered = 0, missed = 0;  // missed: in a row
    bool known = false;           // he has done it well: gone for good
    bool operator==(const Lesson&) const = default;
};
constexpr bool button_shown(int option, const Lesson& l) {
    if (option <= kButtonsOff) return false;
    if (option >= kButtonsAlways) return true;
    return !l.known && (l.offered < kTeachFirst || l.missed >= kTeachMisses);
}
// The mark of a button of the game's as he presses it: left-handed, the hands' buttons change places.
constexpr int button_mark(int button, bool left_handed) {
    if (left_handed) button = button == kButtonA ? kButtonX : button == kButtonX ? kButtonA : button == kButtonB ? kButtonY : button == kButtonY ? kButtonB : button;
    return button == kButtonA ? kMarkA : button == kButtonB ? kMarkB : button == kButtonX ? kMarkX : button == kButtonY ? kMarkY : kMarkNone;
}

// Every sign that is up is an OFFER: when it came, whether its button stands by it (settled as it comes), done or missed. The log's
// and the lessons' one place.
struct Offer {
    int teach = -1, enemy = -1;
    double since = 0, seen = 0;
    bool button = false, done = false;
    double drawn = -1;     // in the picture last
};
struct Ended {
    int teach = -1, enemy = -1;
    double lasted = 0;
    bool done = false;
};
struct Tally {
    long offered = 0, done = 0, missed = 0;
    double ms = 0, ms_most = 0;  // from the sign to the answer
};
class Offers {
public:
    static constexpr int kMost = 8;
    static constexpr double kGone = 0.15;    // s not shown: it is over
    static constexpr double kCounts = 0.30;  // up shorter than this it was no chance: no miss
    Lesson lesson[kTeaches];
    Tally tally[kTeaches];
    bool changed = false;  // (the file is to be written)

    // The sign is wanted this frame. The offer it is (never null while there is room).
    const Offer* show(int teach, int enemy, int option, double now) {
        if (teach < 0 || teach >= kTeaches) return nullptr;
        for (int i = 0; i < n; i++) {
            if (o[i].teach == teach && o[i].enemy == enemy) {
                o[i].seen = now;
                return &o[i];
            }
        }
        if (n >= kMost) return nullptr;
        Offer& a = o[n++];
        a = Offer{teach, enemy, now, now, button_shown(option, lesson[teach]), false};
        if (lesson[teach].offered < 1000) lesson[teach].offered++;
        tally[teach].offered++;
        return &a;
    }
    // Once a frame, the marks settled (two in view, one an enemy): a sign that never was in the picture was no offer; one that is no more, over.
    void drawn(const CombatMark* m, int marks, double now) {
        int k = 0;
        for (int i = 0; i < n; i++) {
            Offer& a = o[i];
            bool in = false;
            for (int j = 0; j < marks && a.seen == now; j++) in = in || (m[j].enemy == a.enemy && m[j].rank == kTeachRows[a.teach].rank);
            if (in) changed = changed || a.drawn < 0, a.drawn = now;
            else if (a.seen == now && a.drawn < 0) {
                lesson[a.teach].offered = std::max(0, lesson[a.teach].offered - 1), tally[a.teach].offered--;
                continue;
            } else if (a.seen == now) {
                a.seen = a.drawn;
            }
            o[k++] = a;
        }
        n = k;
    }
    // He did it (to that enemy; -1: to any). The ms since its sign came; -1: no such sign was up (done all the same: he knows it).
    double done(int teach, int enemy, double now) {
        if (teach < 0 || teach >= kTeaches) return -1;
        Lesson& l = lesson[teach];
        changed = changed || !l.known || l.missed != 0;
        l.known = true, l.missed = 0;
        double ms = -1;
        for (int i = 0; i < n; i++) {
            Offer& a = o[i];
            if (a.teach != teach || (enemy >= 0 && a.enemy != enemy) || a.done) continue;
            a.done = true;
            ms = (now - a.since) * 1000.0;
            tally[teach].done++;
            tally[teach].ms += ms;
            tally[teach].ms_most = std::max(tally[teach].ms_most, ms);
        }
        return ms;
    }
    // Once a frame, after the signs: the offers that are over. `quiet`: the gate shut on them: neither done nor missed.
    int sweep(double now, bool quiet, Ended* out, int most) {
        int k = 0, ended = 0;
        for (int i = 0; i < n; i++) {
            const Offer& a = o[i];
            if (now - a.seen <= kGone && now >= a.seen) {
                o[k++] = a;
                continue;
            }
            const double up = a.seen - a.since;
            if (!a.done && !quiet && up >= kCounts && kTeachRows[a.teach].asked) {
                lesson[a.teach].missed++;
                tally[a.teach].missed++;
                changed = true;
            }
            if (ended < most && out != nullptr) out[ended++] = Ended{a.teach, a.enemy, up, a.done};
        }
        n = k;
        return ended;
    }
    int up() const { return n; }

private:
    Offer o[kMost];
    int n = 0;
};

// The file of what he knows: a line a move, "dodge 4 0 1" (offered, missed in a row, known).
inline int write_lessons(const Lesson* l, char* out, int most) {
    int n = 0;
    for (int i = 0; i < kTeaches; i++) {
        char line[64];
        int k = 0;
        const auto ch = [&](char c) { if (k < 63) line[k++] = c; };
        const auto num = [&](int v) {
            char d[12];
            int m = 0;
            v = std::max(0, v);
            do d[m++] = static_cast<char>('0' + v % 10), v /= 10; while (v > 0 && m < 12);
            ch(' ');
            while (m > 0) ch(d[--m]);
        };
        for (const char* p = kTeachRows[i].key; *p != 0; p++) ch(*p);
        num(l[i].offered), num(l[i].missed), num(l[i].known ? 1 : 0);
        ch('\n');
        if (n + k >= most) break;
        std::memcpy(out + n, line, static_cast<size_t>(k));
        n += k;
    }
    if (n < most) out[n] = 0;
    return n;
}
inline void read_lesson(const char* line, Lesson* l) {  // one line; anything else is left alone
    for (int i = 0; i < kTeaches; i++) {
        const size_t k = std::strlen(kTeachRows[i].key);
        if (std::strncmp(line, kTeachRows[i].key, k) != 0 || line[k] != ' ') continue;
        int v[3] = {0, 0, 0}, m = 0;
        const char* p = line + k;
        while (m < 3) {
            while (*p == ' ') p++;
            if (*p < '0' || *p > '9') break;
            while (*p >= '0' && *p <= '9') v[m] = std::min(100000, v[m] * 10 + (*p++ - '0'));
            m++;
        }
        if (m == 3) l[i] = Lesson{v[0], v[1], v[2] != 0};
        return;
    }
}

// ---- the enemies as the game has them (game_events.cpp foe_states), in the room
enum FoeFlag : unsigned {  // the game's EnemyState (enemy+0x2fc)
    kFoeLies = 2, kFoeTied = 0x10, kFoeOnWall = 0x40, kFoeStunned = 0x80, kFoeCharging = 0x200, kFoeCounter = 0x400,
    kFoeThrown = 0x1000, kFoeDodge = 0x4000,
};
enum FoeKind : int { kFists = 0, kBat, kKnife, kShield, kBaton, kGun, kSniper, kGiant, kTaser, kRocket, kFlyer, kBossKind, kFoeKinds };
struct Foe {
    int id = -1, type = 0;
    unsigned flags = 0;
    int avoid = 4;          // (+0x3bc, the game's MCAvoidDir: 0 back or down, 1 up, 2 right, 3 left, 4 in place, 5 any way)
    bool air = false, target = false;
    float left = 0;         // s until he gets up again (while he lies)
    float health = 0;
    quest::Vec3 feet;       // room
    float dist = 0;         // m from his neck, level
    float tall = 1;         // his size in the room, 1 as in life (the option World size: 100 of it is 1)
    int guard = 0;          // points his guard has left, 0: it is not up (guard_up)
    int weapon_ms = 0;      // (an electric baton: ms it has had its current)
};
// So high on him (m on a man of life size), in the room
inline quest::Vec3 on_him(const Foe& f, float high) { return f.feet + quest::Vec3{0, high * f.tall, 0}; }
// A kind of enemy by his template (the game's EnemyData.bin, each record's mesh and clips)
constexpr FoeKind foe_kind(int type) {
    switch (type) {
        case 40010: case 40011: case 150006: case 150007: return kBat;  // (150007: a riot baton without current, a bat to the game)
        case 80000: return kKnife;
        case 40007: case 40012: return kFlyer;                          // (Oscorp's flying machines)
        case 150000: return kShield;
        case 150001: case 150011: return kBaton;                        // (electric)
        case 150002: case 150009: return kGun;
        case 150003: return kSniper;
        case 150004: return kGiant;
        case 150008: return kTaser;
        case 40008: return kRocket;
        default: return kFists;
    }
}

// ---- 1. DANGER SAYS WHAT TO DO: how a blow on its way is answered, by the game's own word (its avoid check 0x2817d8): BeFightBack:
// a strike or a block toward him counters; BeDodgeAction with a side: only a move to that side; with none: a block. No word yet:
// by his kind (a shot, a rocket, a giant's blow: out of the way).
enum Answer : int { kAnswerStrike = 0, kAnswerDodge = 1 };
struct Danger {
    int answer = kAnswerStrike;
    int side = moves::kSideUnknown;  // the side to go to (WarnSide), kSideUnknown: any
    bool told = false;               // the game's own word
};
inline Danger danger_of(int warn_side, const Foe* foe) {
    Danger d;
    const unsigned f = foe != nullptr ? foe->flags : 0;
    if ((f & kFoeDodge) != 0 && foe->avoid >= 0 && foe->avoid <= 3) {
        d.answer = kAnswerDodge, d.side = foe->avoid, d.told = true;
        return d;
    }
    if ((f & (kFoeDodge | kFoeCounter)) != 0) {
        d.told = true;
        return d;
    }
    if (warn_side >= moves::kSideDown && warn_side <= moves::kSideLeft) {  // (the warning's own name says it before the flag is read)
        d.answer = kAnswerDodge, d.side = warn_side;
        return d;
    }
    const FoeKind k = foe != nullptr ? foe_kind(foe->type) : kFists;
    if (k == kGun || k == kSniper || k == kTaser || k == kRocket || k == kFlyer || k == kGiant) d.answer = kAnswerDodge;
    return d;
}

constexpr float kFar = 12.0f;  // m: up to here a sign keeps its size to the eye
inline float sign_size(float dist) { return std::clamp(0.030f + 0.040f * dist, 0.065f, 0.030f + 0.040f * kFar); }

// The arrow(s) of a dodge and the button, beside a danger cue `cue` already placed (combat_marks.h). `right`: his right, level.
// At most three marks. Down: a duck; up: a hand up; no side: either way.
inline int danger_marks(const CombatMark& cue, const Danger& d, quest::Vec3 right, int glyph, CombatMark* out, int most) {
    int n = 0;
    const auto put = [&](const CombatMark& m) { if (n < most) out[n++] = m; };
    CombatMark a = cue;
    a.kind = kMarkArrow, a.own = true, a.size = cue.size * 0.90f;  // (what he is to do is the biggest of it)
    const quest::Vec3 up{0, 1, 0};
    constexpr float kBeside = 1.80f;  // (of the ring's size, from its middle)
    if (d.answer == kAnswerDodge) {
        const auto go = [&](quest::Vec3 way, float out_by) {
            a.way = way;
            if (out_by == 0.0f) a.size = cue.size * 0.66f;  // (in the ring)
            a.at = cue.at + way * (cue.size * out_by);
            put(a);
        };
        if (d.side == moves::kSideLeft) go(right * -1.0f, kBeside);
        else if (d.side == moves::kSideRight) go(right, kBeside);
        else if (d.side == moves::kSideDown) go(up * -1.0f, 0.0f);  // (inside the ring: under it is his face)
        else if (d.side == moves::kSideUp) go(up, kBeside);
        else go(right, kBeside), go(right * -1.0f, kBeside);
    }
    if (glyph != kMarkNone) {
        CombatMark b = cue;
        b.kind = glyph, b.size = cue.size * 0.55f, b.fill = 1, b.own = true;  // (the danger's colour, as its sign: never the attack's)
        const bool right_taken = d.answer == kAnswerDodge && (d.side == moves::kSideRight || d.side == moves::kSideUnknown || d.side == moves::kSideAir);
        b.at = right_taken ? cue.at + up * (cue.size * 1.65f) : cue.at + right * (cue.size * 1.65f);
        put(b);
    }
    return n;
}

// What the frame says of the danger on an enemy: false: his blow is over (no sign any more).
struct DangerLook {
    Danger d;
    const Foe* foe = nullptr;
    int glyph = kMarkNone;
};
// marks::plan's danger cues made to say what to do: a blow that cannot be struck back wears a broken circle and its arrow, an
// attacker in view but further than his body is read has the sign over his head (not at the edge of the view), and each sign keeps
// its size to 12 m, its lower edge always over his head. `look(enemy, DangerLook&)`. How many marks there are now.
template <class Look>
inline int dress_dangers(CombatMark* m, int n, int most, const marks::MarkIn& in, Look look) {
    CombatMark t[kCombatMarksMax];
    int k = 0;
    const quest::Vec3 up{0, 1, 0};
    const auto put = [&](const CombatMark& a) { if (k < kCombatMarksMax && k < most) t[k++] = a; };
    int drop_for = -1;  // (the arrow toward an attacker off the view, which marks::plan puts right after his cue)
    bool drop = false;
    for (int i = 0; i < n; i++) {
        CombatMark a = m[i];
        if (a.rank == kRankDanger && a.kind == kMarkArrow && !a.own) {
            if (!(drop && a.enemy == drop_for)) put(a);
            continue;
        }
        if (a.kind != kMarkCue) {
            put(a);
            continue;
        }
        DangerLook l;
        drop_for = a.enemy, drop = true;
        if (!look(a.enemy, l)) continue;
        drop = false;
        if (a.edge && l.foe != nullptr) {
            const quest::Vec3 way = moves::flat_unit(l.foe->feet - in.neck);
            if (std::acos(std::clamp(moves::dot(moves::flat_unit(in.fwd), way), -1.0f, 1.0f)) < marks::kOffView) {
                a.edge = false, drop = true;
                a.at = on_him(*l.foe, l.foe->air ? 0.4f : 1.62f) + up * 0.24f;
            }
        }
        if (!a.edge) {
            const quest::Vec3 head = a.at - up * 0.24f;
            a.size = std::max(a.size, sign_size(quest::length(head - in.eye)));
            a.at = head + up * (0.14f + a.size);
        }
        if (l.d.answer == kAnswerDodge) {
            a.kind = kMarkBroken, a.own = true;
            drop = drop || (l.d.side >= moves::kSideDown && l.d.side <= moves::kSideLeft);
        }
        put(a);
        CombatMark more[4];
        const int j = danger_marks(a, l.d, in.right, l.glyph, more, 4);
        for (int q = 0; q < j; q++) put(more[q]);
    }
    for (int i = 0; i < k; i++) m[i] = t[i];
    return k;
}

// The game's own window of a blow, by its flags (BeFightBack, BeDodgeAction) as they stand each frame: over once they were seen
// and are gone again. (The warning's 0.95 s stays the longest the sign shows.)
struct Window {
    int enemy = -1;
    double at = -10;                 // the warning's
    double from = -1, last = -1;     // the flags seen
    bool over = false;
    static constexpr double kGap = 0.05;
    void step(unsigned flags, double now) {
        if ((flags & (kFoeDodge | kFoeCounter)) != 0) {
            if (from < 0) from = now;
            last = now;
        } else if (from >= 0 && now - last > kGap) {
            over = true;
        }
    }
    double ms() const { return from >= 0 ? (last - from) * 1000.0 : -1.0; }
};

// ---- 2. THE DAZED ONE: hit hard enough he falls and lies dazed (kFoeStunned, `left` s until he is up again); a web held on him then wraps
// him for good (the game's SuperSeal: its web button held, one so within kWrapReach). A circle that runs out over that time, the trigger in
// it filling as he holds; on one who stands dazed (no time known) the circle stands whole.
constexpr float kWrapReach = 4.0f;    // m at life size (the game's 400 units, 0x3062a8)
constexpr double kWrapHold = 0.30;    // s down until the game has it as held (web_taps.h kHold)
constexpr double kWrapGivesUp = 1.1;  // s held and the game wrapped nobody: the web is the hand's own again
constexpr bool can_wrap(const Foe& f) { return (f.flags & kFoeStunned) != 0 && (f.flags & (kFoeTied | kFoeOnWall)) == 0 && f.dist <= kWrapReach * f.tall && f.health > 0; }
// How long a dazed one had at first: the circle's whole.
struct Dazes {
    static constexpr int kMost = 8;
    struct One { int id = -1; float whole = 0; double seen = -10, since = 0; } one[kMost];
    float share(const Foe& f, double now) {  // of his time that is left, 0..1; 1: not known
        One* o = nullptr;
        for (One& a : one) if (a.id == f.id && now - a.seen < 0.5) o = &a;
        if (o == nullptr) {
            o = &one[0];
            for (One& a : one) if (a.seen < o->seen) o = &a;
            *o = One{f.id, 0, now, now};
        }
        o->seen = now, o->whole = std::max(o->whole, f.left);
        return f.left > 0.05f && o->whole > 0.05f ? std::clamp(f.left / o->whole, 0.0f, 1.0f) : 1.0f;
    }
    double since(int id, double now) const {  // (he is dazed since then; -1: he was not a moment ago)
        for (const One& a : one) if (a.id == id && now - a.seen < 0.5) return a.since;
        return -1;
    }
};
// `held` 0..1: how far his web is held. At most three marks.
inline int wrap_marks(const Foe& f, float share, float held, float shown, const marks::MarkIn& in, int glyph, CombatMark* out, int most) {
    const quest::Vec3 up{0, 1, 0};
    const bool lies = (f.flags & kFoeLies) != 0;
    CombatMark c;
    c.kind = kMarkTime, c.enemy = f.id, c.rank = kRankWrap, c.fill = share, c.pulse = shown;
    const quest::Vec3 mid = on_him(f, lies ? 0.30f : 1.20f);
    c.size = sign_size(quest::length(mid - in.eye)) * 1.15f;
    c.at = lies ? mid + up * c.size : mid + moves::flat_unit(in.eye - mid) * 0.32f;  // (over him as he lies; before his chest as he stands)
    c.alpha = marks::fade(shown, 1.0);
    int n = 0;
    const auto put = [&](const CombatMark& m) { if (n < most && m.alpha > 0.01f) out[n++] = m; };
    put(c);
    CombatMark t = c;
    t.kind = kMarkTrigger, t.size = c.size * 0.60f, t.fill = std::clamp(held, 0.0f, 1.0f);
    t.at = c.at + moves::flat_unit(in.eye - c.at) * 0.01f;
    put(t);
    if (glyph != kMarkNone) {
        CombatMark b = c;
        b.kind = glyph, b.size = c.size * 0.52f, b.fill = 1, b.at = c.at + in.right * (c.size * 1.60f);
        put(b);
    }
    return n;
}

// ---- 3. THE HEAVY PUNCH: a fist in a ring before the chest of the one it is for; the ring fills as he holds his fist back (claims.h HeavyCharge),
// full: throw it.
constexpr double kHeavyRest = 0.5;      // s after one landed until the next may charge (0.4 s more, and its way: never faster than two punches)
constexpr float kHeavyPunches = 1.0f;   // ... it adds to the punch that carries it
constexpr float kHeavyShows = 0.25f;    // of the charge: before that it was only a fist on its way
inline int heavy_marks(const Foe& f, float charge, float shown, const marks::MarkIn& in, CombatMark* out, int most) {
    if (most < 1) return 0;
    CombatMark c;
    c.kind = kMarkFist, c.enemy = f.id, c.rank = kRankHeavy, c.fill = std::clamp(charge, 0.0f, 1.0f), c.pulse = shown;
    const quest::Vec3 mid = on_him(f, f.air ? 0.2f : 1.20f);
    c.size = sign_size(quest::length(mid - in.eye)) * 1.05f;
    c.at = mid + moves::flat_unit(in.eye - mid) * 0.34f;
    c.alpha = marks::fade(shown, 1.0);
    return out[0] = c, 1;
}

// ---- 5. THE FALLEN ONE: chevrons down over an enemy who lies near and is not dazed (then he can be wrapped: that sign first): look at him and
// bring a fist down. The game's own aim leaves out who lies; its damage takes him all the same (enemy_hurt.h kGround). And THE TAKEDOWN's
// tap-fast: a fist in a ring by him that fills as he strikes.
constexpr float kDownReach = 1.9f;     // m, level: a fist brought down reaches him
constexpr float kDownShows = 2.8f;     // ... the sign is there a step sooner
constexpr float kDownLook = 0.62f;     // rad from his look to the middle of the one who lies
constexpr double kGroundRest = 0.28, kSlamRest = 0.60;  // s between two
constexpr float kGroundPunches = 1.0f, kSlamPunches = 1.8f;
constexpr int kMashFull = 100;         // (the game's gauge, qte.h tap_fast_widget: a tap 30, 100 ends it)
constexpr bool can_down(const Foe& f) { return (f.flags & kFoeLies) != 0 && (f.flags & (kFoeTied | kFoeOnWall)) == 0 && f.health > 0; }
enum DownNo : int { kDownOk = 0, kDownNobody, kDownFar, kDownNotSeen, kDownStands };
// The one a blow down goes to (an index), -1: none, `why`: what failed for the nearest who lies. One who stands nearer to his look keeps the blow.
inline int down_pick(const Foe* f, int n, quest::Vec3 eye, quest::Vec3 look, DownNo& why) {
    const auto off = [&](const Foe& a, float high) {
        const quest::Vec3 to = on_him(a, high) - eye;
        const float l = quest::length(to);
        return l > 1e-3f ? std::acos(std::clamp(moves::dot(look, to) / l, -1.0f, 1.0f)) : 0.0f;
    };
    int best = -1, near = -1;
    float least = 9;
    for (int i = 0; i < n; i++) {
        if (!can_down(f[i])) continue;
        if (near < 0 || f[i].dist < f[near].dist) near = i;
        const float o = off(f[i], 0.25f);
        if (f[i].dist <= kDownReach && o < least) least = o, best = i;
    }
    if (near < 0) return why = kDownNobody, -1;
    if (best < 0) return why = kDownFar, -1;
    if (least > kDownLook) return why = kDownNotSeen, -1;
    for (int i = 0; i < n; i++) {
        if ((f[i].flags & (kFoeLies | kFoeTied | kFoeOnWall)) == 0 && f[i].dist < 2.2f && off(f[i], f[i].air ? 0.4f : 1.25f) < least) return why = kDownStands, -1;
    }
    return why = kDownOk, best;
}
// `ready`: a blow down reaches him now.
inline int down_marks(const Foe& f, bool ready, float shown, const marks::MarkIn& in, CombatMark* out, int most) {
    if (most < 1) return 0;
    CombatMark c;
    c.kind = kMarkSlam, c.enemy = f.id, c.rank = kRankNext, c.way = quest::Vec3{0, -1, 0}, c.pulse = shown;
    const quest::Vec3 mid = on_him(f, 0.30f);
    c.size = sign_size(quest::length(mid - in.eye)) * 1.10f;
    c.at = mid + quest::Vec3{0, c.size * 1.2f, 0};
    c.alpha = marks::fade(shown, 1.0) * (ready ? 1.0f : 0.55f);
    return out[0] = c, 1;
}
// `gauge` 0..kMashFull. It beats four times a second: fast.
inline int mash_marks(const Foe& f, int gauge, float shown, const marks::MarkIn& in, int glyph, CombatMark* out, int most) {
    CombatMark c;
    c.kind = kMarkFist, c.enemy = f.id, c.rank = kRankFinisher, c.pulse = shown;
    c.fill = std::clamp(static_cast<float>(gauge) / static_cast<float>(kMashFull), 0.0f, 1.0f);
    const quest::Vec3 mid = on_him(f, (f.flags & kFoeLies) != 0 ? 0.55f : f.air ? 0.2f : 1.15f);
    const float beat = shown * 4.0f - std::floor(shown * 4.0f);
    c.size = sign_size(quest::length(mid - in.eye)) * (1.25f + 0.12f * (1.0f - beat));
    c.at = mid + moves::flat_unit(in.eye - mid) * 0.34f;
    c.alpha = marks::fade(shown, 1.0);
    int n = 0;
    if (n < most) out[n++] = c;
    if (glyph != kMarkNone && n < most) {
        CombatMark b = c;
        b.kind = glyph, b.size = c.size * 0.45f, b.fill = 1, b.at = c.at + in.right * (sign_size(quest::length(mid - in.eye)) * 1.95f);
        out[n++] = b;
    }
    return n;
}

// ---- 6. THE WEB COMBO: after a blow that landed the game takes a web shot as a web combo, for a moment: the trigger by him, only that long.
inline int combo_marks(const Foe& f, float shown, const marks::MarkIn& in, int glyph, CombatMark* out, int most) {
    if ((f.flags & kFoeLies) != 0) return 0;
    CombatMark c;
    c.kind = kMarkTrigger, c.enemy = f.id, c.rank = kRankNext, c.pulse = shown, c.fill = 0;
    const quest::Vec3 mid = on_him(f, f.air ? 0.1f : 0.86f);  // (at his belt: the next blow's arrow has his chest)
    const float s = sign_size(quest::length(mid - in.eye));
    c.size = s * 0.80f;
    c.at = mid + moves::flat_unit(in.eye - mid) * 0.34f;
    c.alpha = std::clamp(shown / 0.04f, 0.3f, 1.0f);  // (a moment only: there at once)
    int n = 0;
    out[n++] = c;
    if (glyph != kMarkNone && n < most) {
        CombatMark b = c;
        b.kind = glyph, b.size = s * 0.52f, b.fill = 1, b.at = c.at + in.right * (s * 1.45f);
        out[n++] = b;
    }
    return n;
}

// ---- 8. THE AIR ATTACK: a ring with a dot (straight in) on the enemy he looks at from the air, up to 9 m off: a fist thrown at him takes him there.
constexpr int kFightFall = 61;           // the game's state MCFalling, the fall that belongs to its fight: X there is its own attack out of the air
constexpr float kDiveFar = 9.0f, kDiveNear = 1.2f;  // m from his eyes to him
constexpr float kDiveLook = 0.40f;       // rad off his look
constexpr float kDiveFist = 2.0f;        // m/s of the fist, away from him
constexpr float kDiveHits = 1.7f, kDivePunches = 1.5f;
constexpr float kDiveSlow = 11.0f, kDiveFast = 22.0f;  // m/s: the way takes about 0.4 s
constexpr double kDiveRest = 0.7, kDiveFor = 1.1;      // s between two; s at most on his way
constexpr double kDiveStroke = 0.25;                   // s: the stroke that threw him is over
enum DiveNo : int { kDiveNobody = 0, kDiveTooFar, kDiveNotSeen, kDiveWall, kDiveOk };
constexpr const char* kDiveNoText[] = {"", "the enemy he looked at was further off than 9 m", "no enemy within 23 degrees of his look", "a wall stood between", ""};
inline quest::Vec3 dive_mid(const Foe& f) { return on_him(f, (f.flags & kFoeLies) != 0 ? 0.3f : f.air ? 0.1f : 1.15f); }
inline int dive_pick(const Foe* f, int n, quest::Vec3 eye, quest::Vec3 look, DiveNo& why) {
    int best = -1;
    float least = kDiveLook;
    why = kDiveNobody;
    for (int i = 0; i < n; i++) {
        if (f[i].health <= 0 || (f[i].flags & (kFoeTied | kFoeOnWall | kFoeLies)) != 0) continue;
        const quest::Vec3 to = dive_mid(f[i]) - eye;
        const float l = quest::length(to);
        if (l > 2 * kDiveFar || l < kDiveNear) continue;
        const float off = std::acos(std::clamp(moves::dot(look, to) / l, -1.0f, 1.0f));
        if (off > kDiveLook) why = why == kDiveNobody && l <= kDiveFar ? kDiveNotSeen : why;
        else if (l > kDiveFar) why = best < 0 ? kDiveTooFar : why;
        else if (off <= least) least = off, best = i;
    }
    return best >= 0 ? (why = kDiveOk, best) : -1;
}
// m from him to the one who is struck: his middle to theirs, a body's height forgiven
inline float dive_gap(const Foe& f, quest::Vec3 eye) {
    quest::Vec3 d = dive_mid(f) - (eye - quest::Vec3{0, 0.6f, 0});
    d.y = std::max(0.0f, std::fabs(d.y) - 0.5f);
    return quest::length(d);
}
// The speed there (`way` the world, unit): the whole of it, whatever he had.
inline void dive_speed(const float way[3], float far, float out[3]) {
    const float v = std::clamp(far / 0.40f, kDiveSlow, kDiveFast);
    for (int i = 0; i < 3; i++) out[i] = way[i] * v;
}
// ... and as he struck: he stops before him, a hand's breadth up, and drops onto his feet.
inline void dive_ends(const float way[3], int up, float up_sign, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = i == up ? up_sign * 1.2f : way[i] * -0.8f;
}
inline int dive_marks(const Foe& f, float shown, const marks::MarkIn& in, int glyph, CombatMark* out, int most) {
    CombatMark c;
    c.kind = kMarkStraight, c.enemy = f.id, c.rank = kRankNext, c.pulse = shown;
    const quest::Vec3 mid = dive_mid(f);
    const float s = sign_size(quest::length(mid - in.eye));
    c.size = s * 1.15f;
    c.at = mid + moves::flat_unit(in.eye - mid) * 0.34f;
    c.alpha = marks::fade(shown, 1.0);
    int n = 0;
    if (n < most) out[n++] = c;
    if (glyph != kMarkNone && n < most) {
        CombatMark b = c;
        b.kind = glyph, b.size = s * 0.52f, b.at = c.at + in.right * (s * 1.75f);
        out[n++] = b;
    }
    return n;
}

// ---- 9. HIS GUARD, as the game has it (its hurt, 0x314b40): while it is up a blow takes none of his life. A shield (150000) and the thick bat
// (40011) have points: each blow takes its damage off them, none left: it is gone for good. An electric baton (150001): no blow takes its
// current; it has it 12 s, then none for 10 s. A counter (skills 52 to 55) opens either at once; so does the web combo D5 (69: a blow, then two
// web shots right after it). THE SIGN stands on the guard: a fist in a ring that fills as he wears it down; the ring of short lines, small and
// still, on one whose blow is to be countered (it is the sign of the counter itself, over his head as he strikes).
enum GuardKind : int { kGuardNone = 0, kGuardWorn, kGuardCurrent };
constexpr bool guard_up(bool weapon, bool guards, bool armed, int points) { return weapon && guards && armed && points > 0; }
constexpr GuardKind guard_of(const Foe& f) { return f.guard <= 0 ? kGuardNone : foe_kind(f.type) == kBaton ? kGuardCurrent : kGuardWorn; }
constexpr bool breaks_guard(int skill) { return (skill >= 52 && skill <= 55) || skill == 69; }
constexpr int kCurrentFor = 12000;       // ms an electric baton has its current
constexpr double kOpensWithin = 1.2;     // s after such a move began its hit may come
constexpr float kOpenFar = 6.0f, kOpenLook = 0.45f;  // m; rad off his look, for one who is not the game's target
struct Guards {
    enum Change : int { kSame = 0, kUp, kWorn, kOpened, kRanOut };
    struct One { int id = -1, points = 0, whole = 0, was = 0, ms = 0, blows = 0; GuardKind kind = kGuardNone; double since = 0, seen = -1e9; } one[8];
    One* of(int id) {
        for (One& o : one) if (o.id == id && id >= 0) return &o;
        return nullptr;
    }
    // Him as this step has him. `o`: what is kept of him (null: he never had a guard up).
    Change step(const Foe& f, double now, One*& o) {
        o = of(f.id);
        const GuardKind k = guard_of(f);
        if (o == nullptr) {
            if (k == kGuardNone) return kSame;
            o = &one[0];
            for (One& a : one) if (a.seen < o->seen) o = &a;
            *o = One{};
            o->id = f.id;
        }
        o->seen = now, o->was = o->points;
        const GuardKind had = o->kind;
        o->kind = k, o->points = f.guard;
        if (had == kGuardNone && k == kGuardNone) return kSame;
        if (had == kGuardNone) return o->whole = std::max(o->whole, f.guard), o->since = now, o->ms = f.weapon_ms, o->blows = 0, kUp;
        const int ms = o->ms;
        o->ms = f.weapon_ms;
        if (k == kGuardNone) return had == kGuardCurrent && ms >= kCurrentFor - 200 ? kRanOut : kOpened;
        if (k == kGuardWorn && o->points < o->was) return o->blows++, kWorn;
        return kSame;
    }
    float worn(int id) {  // 0..1
        const One* o = of(id);
        return o != nullptr && o->whole > 0 ? std::clamp(1.0f - static_cast<float>(o->points) / static_cast<float>(o->whole), 0.0f, 1.0f) : 0.0f;
    }
};
constexpr bool can_open(const Foe& f) { return f.guard > 0 && f.health > 0 && (f.flags & (kFoeLies | kFoeTied | kFoeOnWall | kFoeStunned)) == 0 && f.dist <= kOpenFar; }
// The one whose guard wears the sign (an index), -1 none: the game's target, else the one nearest to his look.
inline int open_pick(const Foe* f, int n, quest::Vec3 eye, quest::Vec3 look) {
    int best = -1;
    float least = kOpenLook;
    for (int i = 0; i < n; i++) {
        if (!can_open(f[i])) continue;
        if (f[i].target) return i;
        const quest::Vec3 to = on_him(f[i], 1.1f) - eye;
        const float l = quest::length(to), off = l > 1e-3f ? std::acos(std::clamp(moves::dot(look, to) / l, -1.0f, 1.0f)) : 0.0f;
        if (off < least) least = off, best = i;
    }
    return best;
}
inline int open_marks(const Foe& f, float worn, float shown, const marks::MarkIn& in, int glyph, CombatMark* out, int most) {
    const GuardKind k = guard_of(f);
    if (k == kGuardNone || most < 1) return 0;
    CombatMark c;
    c.kind = k == kGuardWorn ? kMarkFist : kMarkCue, c.enemy = f.id, c.rank = kRankOpen;
    c.fill = std::clamp(worn, 0.0f, 1.0f), c.pulse = k == kGuardWorn ? shown : 0.0f;  // (the lines stand still: they tremble as he strikes)
    const quest::Vec3 mid = on_him(f, 1.02f);
    const float far = quest::length(mid - in.eye), s = sign_size(far);
    c.size = s * (k == kGuardWorn ? 0.95f : 0.85f);
    c.at = mid + moves::flat_unit(in.eye - mid) * std::min(0.45f, 0.40f * far);  // (before the shield he holds)
    c.alpha = marks::fade(shown, 1.0);
    int n = 0;
    out[n++] = c;
    if (glyph != kMarkNone && n < most) {
        CombatMark b = c;
        b.kind = glyph, b.size = s * 0.52f, b.fill = 1, b.at = c.at + in.right * (s * 1.60f);
        out[n++] = b;
    }
    return n;
}

// ---- 4. THE TARGET RING: a thin ring at the feet of the one the next blow or web goes to, while a fist is shut or a trigger half down.
constexpr float kRingWide = 0.42f;      // m
constexpr double kRingSwaps = 0.12;     // s another one must be the better pick before the ring goes over to him
constexpr float kHalfDown = 0.15f;      // of a trigger
struct RingPick {
    int id = -1, next = -1;
    double since = 0, next_at = 0, seen = -10;
    // `pick`: the one reached now (-1 none). Who wears the ring.
    int step(int pick, double now) {
        if (pick < 0) {
            if (now - seen > kRingSwaps) id = -1;
            next = -1;
            return id;
        }
        seen = now;
        if (id < 0) id = pick, since = now;
        if (pick == id) return next = -1, id;
        if (pick != next) next = pick, next_at = now;
        else if (now - next_at >= kRingSwaps) id = pick, since = now, next = -1;
        return id;
    }
};
inline CombatMark ring_mark(const Foe& f, double shown) {
    CombatMark m;
    m.kind = kMarkFloor, m.enemy = f.id, m.rank = kRankRing, m.size = kRingWide, m.pulse = static_cast<float>(shown);
    m.at = f.feet + quest::Vec3{0, 0.04f, 0};
    m.alpha = 0.85f * marks::fade(shown, 1.0);
    return m;
}

// ---- at most one sign on an enemy, two in view
constexpr int kSignsMost = 2;
// The marks that stay (in place, their order kept): each enemy's most urgent rank, then the `signs` most urgent enemies (the one
// that has shown longest first). `only`: 0, or the least rank that may show (a game's own dodge arrow up: danger alone).
inline int cut(CombatMark* m, int n, int signs = kSignsMost, int only = 0) {
    struct Who { int enemy, rank; float shown; };
    Who who[kCombatMarksMax];
    int w = 0;
    for (int i = 0; i < n; i++) {
        if (m[i].rank < only) continue;
        int k = 0;
        while (k < w && who[k].enemy != m[i].enemy) k++;
        if (k == w) {
            if (w >= kCombatMarksMax) continue;
            who[w++] = Who{m[i].enemy, m[i].rank, m[i].pulse};
        } else if (m[i].rank > who[k].rank) {
            who[k].rank = m[i].rank, who[k].shown = m[i].pulse;
        } else if (m[i].rank == who[k].rank) {
            who[k].shown = std::max(who[k].shown, m[i].pulse);
        }
    }
    std::sort(who, who + w, [](const Who& a, const Who& b) {
        return a.rank != b.rank ? a.rank > b.rank : a.shown != b.shown ? a.shown > b.shown : a.enemy < b.enemy;
    });
    w = std::min(w, signs);
    int k = 0;
    for (int i = 0; i < n; i++) {
        bool stays = false;
        for (int j = 0; j < w; j++) stays = stays || (who[j].enemy == m[i].enemy && who[j].rank == m[i].rank);
        if (stays) {
            if (k != i) m[k] = m[i];
            k++;
        }
    }
    return k;
}

}  // namespace tvr::signs
