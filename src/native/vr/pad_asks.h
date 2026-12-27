// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.6: what the game waits for from its pad in play, beside its ten HUD buttons (game_events.h
// hud_a_buttons) and its quick-time events (qte.h): the cards, the photo mode, the quest's skill button, the web points and
// a boss's target. The port makes other things of the buttons in play (A the jump, the triggers the webs), so it has to know
// when one of these is up.
//
// Proven in libtasm2arm32.so (file addresses; guest = file + 0x1000000):
//  - A (0x3b32e8) in this order: the tutorial's photo steps (the manager [0x134fa7c]: +8 on, +0xc 0x1b or 0x1d: A, R2 or L2
//    ends the step: 0x347a40, 0x347b3c); with L2 held the quick items (widget 65, the port's left stick click); the ten HUD
//    buttons (game_events.h hud_a_buttons); the button +0x38 of HUD widget 55 (0x1eeb5c, the tutorial's cards: 0x34f9fc makes
//    it, the whole screen, for a boss coming (kind 0x1000, +0x34) and for Tutorial_4 (0x8000), and deletes the boss's as it
//    hides); +0x114 of widget 24 (0x1ee9f4, the shoot bar: qte.h kTapShoot, not read here) while it is shown (+0x2c); +0x78
//    of widget 53 (0x1eeb44, the evidence) likewise (a button is up with its +0x10 and +0x11 set); then the clips: "Photo1"
//    (the photo mode: A presses its "Photo1.btnPhotography", the shutter, as it is let go: 0x3b356c, 0x3f3098), "Tips"
//    (0x1e4910 and a made-up touch at (400,200): it goes on to "Tutorial_2" and away, 0x1e3af0),
//    "Tutorial.Tutorial_bosscoming1" (the same touch). Last "X_icon_TapFast" (the finisher's fast taps, which X answers,
//    0x3b2fac): A is the touch at (400,200) whenever that clip exists and is NOT visible (0x3b3a90), so outside all of these
//    the game's A is a tap at the middle of the screen, not nothing: the port sends A in play only where something waits
//    for it.
//    "Tips" is what people say (the quests' dialogs, StartQuestDialog: a line stays until A, or a touch
//    of its button, the whole screen (0x56efbc: nothing else moves it on); the menu button ends them all, 0x3b2d10) and some cards. It is up
//    while widget 1 (list +4, made at 0x1ee7b4; its clip at +4 is "Tips", 0x5627b8) is shown (+0x38: where its queue of lines
//    stands, 0x566634; +0x68: not over yet, IsQuestDialogOver 0x5669f4), or the tutorial manager is on at step 0x14 (0x4868f4 shows the clip itself, 0x51880c; step 0x15, 0x489e98, hides it).
//  - the photo mode: the player's byte +0x498 (0x2e7968 sets it, 0x280a58 clears it, 0x280ae8 reads it). In it the game's
//    world is still (game state +0x80: the hold gate holds), B goes back (0x3b7ba4, 0x3b7b84), R2 zooms in and L2 out while
//    held (0x3b2628, 0x3b2424: 0x41c0f4), the right stick turns its camera (0x3b298c, HUD button 19); the shot (0x2a6928) is
//    rated from the scene's active camera, his eyes in first person. Into it: Y let go while L2 is held and widget 47
//    ("PhotoBtn", 0x1eeaf0) is shown (0x3b31a8: L2's flag is the controller's +0x714 + 10), or a tap on that button.
//  - the D-pad's left (0x3e70f8) presses the button +0x30 of widget 37 (0x1eea78) while the widget is shown (+0x2c; byte
//    0x1350bb4 keeps that it did, its release lets go); let go without that, it opens the game's menu page 13. The widget
//    (vtable 0x1303a20, its step 0x552154) sets +0x34 on the button's press (+0xe; +0xf with no pad) and opens the skill's
//    page: what condition 196 IsSkillButtonPress reads (0x303ce4). QuestSkillButton (pushed by dragCar, ForPullCar,
//    QuestNearLight(082) while the skill is too low) leaves only then.
//  - R1 and L1 (0x3d328c): the controller's object [0x1350bb8] has what is up as a short at +0x248 (0x3b4320, 0x3b4604): 2 a
//    web point on a car ("Mutual_1"), then the short at +0x24a is 1 on the left half of the game's screen, where only L1 takes
//    it, and 2 on the right half, where only R1 does (0x3d328c, the point's sign 0x571930 -> 0x3b4320); 11 a still point
//    ("Sight"), R1; 1 a quick-time event's (the QTE widgets: qte.h). A boss's target ("Sight_L", widget 19), R1, before a
//    point: its sign for the pad is up while the byte 0x1350631 is set (0x3b47e4, from 0x56442c).
//  - only a moving thing is ever such a point (MCHasAbility 0x280250 says no to still ones, CAN_GOTO_DOCKPOINT 0x20, always),
//    made by a quest (AddDockPoint 0x31b130) or a scene's own object with a stand zone (0x2385f8). Two quests ask for a car: SideMission030 (the van he must get onto, his jump
//    and webs as ever) and MainMission001's chase, from car to car over the street, on the ground is lost. The chase sets the
//    player's bytes +0x3f5 and +0x3f6 for as long as it lasts (SetEnableMUltiDockPoint, 0x31a734) and takes the jump and the
//    blows away (SetQuestDisableAbility 1064 = 8 + 32 + 1024), so a trigger is neither a swing nor a web there. CanGoToDock
//    (0x281ce0) then wants the touch (0x2801f4: down at the player's +0x40c, +0x410) inside the car's own place on the
//    screen: L1 or R1 make that touch on the point's sign. What is offered goes by the scene's active camera (0x2e60f8,
//    0x33d2a4), his eyes in first person: the car he looks at.
//  - the point itself: its id at the player's +0x3e4 (-1 none; 0x280054), the object by that id in the map [[0x134f9f4]]
//    (0x331f54: the header +4, the root +8, minimap.h's nodes), its place at +0x20 (0x571930).
//  - what the running quests take away and give: [0x134fa94] (0x280250): how many run at +0x78, their abilities' bits together
//    at +0x15c (taken, 0x45eff8) and +0x158 (given, 0x45ef94; both made afresh as a quest comes, goes or changes them), 8 the
//    jump, 0x40 the web to a moving point: given only by the four quests in which someone or a bag falls in slow motion
//    (RandomQuest_CityFire, SideMission017, 029, 040), where widget 17 shows HUD button 3 for it, A's (0x571930).
//  - 0.6.7 (session 41, tuto41) the tutorial's steps that wait for the pad's buttons. The manager [0x134fa7c] (+8 on, +0xc the
//    step; Do(step) 0x48a150, each step sets both) holds the game's play for most of them (the level's +0x1d: steps 2, 4, 6, 8,
//    10, 0xc, 0x10; the gate 0x400b00 then skips the gameplay and the port's step hook 0x331168, the graphs and the pad go on).
//    What ends each (the graph's condition, IsBtnActive 0x3029dc / IsBtnReleased, on the HUD button of a pad slot, 0x282f00
//    -> 0x1e43f8, its +0xd; and the card widget 55's own step 0x349568 by the card's kind):
//      8 (Tutorial_Fly on the roof, card 0x10) and 10 (in the fall, ReadySwing, card 0x20): IsBtnActive(11), the Jump button R2
//        presses (0x3b2628);
//      2 (Tutorial_Move, card 2, "Start battle"): Combat (10) let go (the card: its vfunc +0x44; the graph: IsBtnReleased(10)), B
//        (0x3b7ba4: Combat while it is up, else Ranged 13);
//      4 (card 4): Ranged (13) or Melee (12) active, B or X (0x3b2fac: Melee); 0xc (Tutorial_Sky_Fight, card 0x20000): Combat
//        (10) active (the card) or Combat or Melee let go (the graph), B or X;
//      6 (card 8) and 0x10 (card 0x40000): Avoid (16), Y (0x3b31a8);
//      0x3f (card 0x10000, not held, from the script action at 0x31538c): Ranged (13) pressed or let go (vfunc +0x40 /
//        +0x44), B in a fight.
//    The others wait for A (a card's button: 0x1f boss coming, 0x3d Tutorial_4, 0x14 Tips; read above), the minimap's touch
//    (0x12, 0x23, 0x33: MiniMap 15, which Menu makes, 0x3b2d10 -> 0x1e46f0), the skill button (0x2b, widget 37 +0x34: A,
//    the D-pad's left), the photo's A, R2 or L2 (0x1b, 0x1d), or nothing of the pad (the shop's, made in its menus).
//
// The pure parts are here for the PC test (tests/pad_asks_test.cpp); game_events.cpp pad_asks() reads the game with them.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "minimap.h"
#include "world_told.h"
#include "xr.h"

namespace tvr {

enum WebPoint : int { kPointNone = 0, kPointStill = 1, kPointCar = 2 };

// 0.6.7 what a tutorial step that is up waits for from the hands (above): the jump (R2), the web (B), a blow (X or B), a dodge
// (Y), a tap of its card or of the skill button (A's press, kTutCard), a tap of the minimap (Menu, kTutMap); none for the
// rest. Each of them stops the game's time (0x330f70(0, ...) -> 0x8171dc(0.0), the time scale) until it is answered, so he
// cannot swing or walk then and the triggers may be what the step asks. (Session 42, tuto42: 0x3f, the stunned enemy's seal,
// is the web too: B held, Ranged 13 (0x349568: its vfunc +0x40 / +0x44), and he may be out of the game's combat states as
// it comes; 0x1f the boss coming and 0x3d Tutorial_4's aim (A presses the card's button +0x38; 0x3d also the left stick's
// push, 0x3b20f4 -> 0x349534, but its card says the right stick) and 0x2b the skill button (A: the D-pad's left) are cards
// a trigger taps; 0x12, 0x33 and the shop's 0x23 wait for the minimap, MiniMap 15, which Menu presses (0x3b2d10 ->
// 0x1e46f0).) The rest: 0x19 the photo card (its own way in: the left stick's click and Y), 0x21 the walk (the left stick
// drags the V-pad, HUD button 8: 0x3b20f4, 0x349568 -> 0x33d9f0), the steps in the game's menus (0x14-0x17, 0x25-0x2a,
// 0x2d-0x32, 0x35-0x3c, 0x41: the menu's pointer) and the steps the game takes on by itself (3, 5, 7, 9, 0xb, 0xd, 0x11 ...).
enum TutorialWants : int { kTutNone = 0, kTutJump = 1, kTutWeb = 2, kTutBlow = 3, kTutDodge = 4, kTutCard = 5, kTutMap = 6 };
inline int tutorial_wants(std::uint32_t step) {
    switch (step) {
        case 8: case 10: return kTutJump;
        case 2: case 0x3f: return kTutWeb;
        case 4: case 0xc: return kTutBlow;
        case 6: case 0x10: return kTutDodge;
        case 0x1f: case 0x2b: case 0x3d: return kTutCard;
        case 0x12: case 0x23: case 0x33: return kTutMap;
        default: return kTutNone;
    }
}
// Whether a step holds the game's play (the level's +0x1d, the gameplay gate 0x400b00: Do(step) sets it, the next step clears
// it); and the kind of HUD card it shows (widget 55's +0x34 while it is up, 0x34f9fc; -1 when it is hidden). A step is
// believed only with its hold set, or (the others) its card up: a step left on in the manager is no wait.
inline bool tutorial_holds(std::uint32_t step) {
    return step == 2 || step == 4 || step == 6 || step == 8 || step == 10 || step == 0xc || step == 0x10 || step == 0x23;
}
inline std::uint32_t tutorial_card_kind(std::uint32_t step) {
    switch (step) {
        case 2: return 2;
        case 4: return 4;
        case 6: return 8;
        case 8: return 0x10;
        case 10: return 0x20;
        case 0xc: return 0x20000;
        case 0x10: return 0x40000;
        case 0x12: return 0x100;
        case 0x19: return 0x800;
        case 0x1f: return 0x1000;
        case 0x21: return 0x2000;
        case 0x23: return 0x4000;
        case 0x2b: return 0x40;
        case 0x33: return 0x80;
        case 0x3d: return 0x8000;
        case 0x3f: return 0x10000;
        default: return 0;
    }
}
inline const char* tutorial_wants_name(int wants) {
    return wants == kTutJump ? "the jump or the swing (R2): a trigger, or A"
           : wants == kTutWeb ? "the web (B): an open hand's trigger, or B"
           : wants == kTutBlow ? "a blow (X or B): a punch, an open hand's trigger, X or B"
           : wants == kTutDodge ? "a dodge (Y): a lean or duck, a palm pushed out, or Y"
           : wants == kTutCard ? "a tap of its card (A): a trigger, or A"
           : wants == kTutMap ? "the minimap (a tap of Menu): a trigger, or Menu"
                                : "nothing of the hands";
}

struct PadAsks {
    bool card = false;        // a card or a clip only A answers (above)
    std::uint32_t card_id = 0;  // ... which line of a dialog (another: the last press was taken)
    bool dialog = false;      // ... it is a dialog: the pointer taps it on too
    bool photo = false;       // the photo mode
    bool photo_wanted = false;  // a quest waits for a photo (the player's +0x48c: of what) and the way into it shows (widget 47)
    bool skill = false;       // the quest's skill button (the D-pad's left)
    int point = kPointNone;   // a web point the game offers
    bool point_left = false;  // ... which only L1 takes
    bool chase = false;       // the chase from car to car: no jump, no web there, a trigger has nothing else to do
    bool falling = false;     // a quest has someone (a bag) fall and lets him web to them: their button (HUD 3, up now) is A's
    bool at_known = false;    // the point's place in the game's world
    float at[3] = {0, 0, 0};
    bool boss_target = false; // a boss's target
    int boss_fight = 0;       // 1.0.1 (item 60): the boss whose own fight he is in (the player's +0x4ac): 0 none, 1 Electro
    bool boss_live = true;    // ... the game would take the sign's press now (Electro's: his special state 512); not: a sign left standing
    std::int32_t boss_id = -1;  // ... whom the sign is on (its object's id)
    int boss_bar = 0;         // ... whose blood bar is up (kBossNames; 0 none)
    int control = 0;          // ... the player's control type (20 Electro's finish: ObjControlType)
    std::uint32_t taken = 0;  // ... what the running quests take away (8 the jump, 16 the swing, 1024 the blows)
    bool tied = false;        // ... Venom's web holds him (special state 1024): the left stick's moves tear it
    bool items = false;       // L2 is held and a quick item shows: A takes it
    int tutorial_step = -1;   // 0.6.7 the tutorial's step that is up (-1: none)
    int tutorial = kTutNone;  // ... what it waits for from the hands (TutorialWants): the HUD pointer leaves the triggers alone

    bool for_a() const { return card || photo || items; }  // A is the game's: never the jump, never a flip
};

// Session 62 (item T): one of the game's own tutorial cards is up (it shows the Quest prompts and the VR words now,
// tools/touch_glyphs.py, tools/vr_data.py): a card only A answers that is not a dialog's line, a tutorial step's card
// waiting for the hands, the quest's skill card. No port hint pops up over it (vr_menu.h card_up).
inline bool game_card_up(const PadAsks& a) { return (a.card && !a.dialog) || a.tutorial != kTutNone || a.skill; }

// r32(address, out) and r8(address, out): a word and a byte of the game's memory, false where there is none. `bias` is what
// the guest adds to a file address.
template <class R32, class R8>
inline PadAsks read_pad_asks(R32&& r32, R8&& r8, std::uint32_t bias) {
    PadAsks a;
    const auto word = [&](std::uint32_t at) {
        std::uint32_t v = 0;
        return at != 0 && r32(at, v) ? v : 0u;
    };
    const auto byte = [&](std::uint32_t at) {
        std::uint8_t v = 0;
        return at != 0 && r8(at, v) ? v : std::uint8_t{0};
    };
    const auto button_up = [&](std::uint32_t b) { return b != 0 && byte(b + 0x10) != 0 && byte(b + 0x11) != 0; };
    const std::uint32_t mgr = word(0x134fa98 + bias);
    const std::uint32_t list = mgr != 0 ? word(mgr) : 0;
    if (list != 0) {
        const std::uint32_t w1 = word(list + 1 * 4), w55 = word(list + 55 * 4), w53 = word(list + 53 * 4);
        const std::uint32_t b55 = w55 != 0 ? word(w55 + 0x38) : 0;
        a.card = (b55 != 0 && (button_up(b55) || word(w55 + 0x34) == 0x1000u)) ||
                 (w53 != 0 && byte(w53 + 0x2c) != 0 && button_up(word(w53 + 0x78))) ||
                 (w1 != 0 && byte(w1 + 0x2c) != 0);
        a.card_id = w1 != 0 && byte(w1 + 0x2c) != 0 ? word(w1 + 0x38) : 0;
        a.dialog = w1 != 0 && byte(w1 + 0x2c) != 0 && byte(w1 + 0x68) != 0;
        const std::uint32_t w37 = word(list + 37 * 4);
        a.skill = w37 != 0 && byte(w37 + 0x2c) != 0 && word(w37 + 0x30) != 0;
        const std::uint32_t w65 = word(list + 65 * 4), l2 = word(0x1350bb8 + bias);
        a.items = w65 != 0 && byte(w65 + 0x2c) != 0 && l2 != 0 && byte(l2 + 0x71e) != 0;
    }
    const std::uint32_t tutorial = word(0x134fa7c + bias);
    if (tutorial != 0 && byte(tutorial + 8) != 0) {
        const std::uint32_t step = word(tutorial + 0xc);
        a.card = a.card || step == 0x14 || step == 0x1b || step == 0x1d;
        if (step < 0x100) a.tutorial_step = static_cast<int>(step);
        // (session 42: believed with its hold, the level's +0x1d (0x134f4bc, engine_camera.cpp's), or its card up)
        const std::uint32_t level = word(0x134f4bc + bias);
        const std::uint32_t w55 = list != 0 ? word(list + 55 * 4) : 0;
        const bool waits = tutorial_holds(step) ? level != 0 && byte(level + 0x1d) != 0
                                                : w55 != 0 && tutorial_card_kind(step) != 0 &&
                                                      word(w55 + 0x34) == tutorial_card_kind(step);
        a.tutorial = waits ? tutorial_wants(step) : kTutNone;
    }
    const std::uint32_t player = word(0x134f4b0 + bias);
    // 1.0.1 (item 60): which boss's own fight he is in (IsInBossFight 409, 0x306aa8: the player's +0x4ac): 1 Electro's, where his
    // moves are MC_BossFight_Electri's alone; set as that boss comes (0x27c3cc), 0 again as the level starts over (0x32b970)
    const std::uint32_t boss = player != 0 ? word(player + 0x4ac) : 0;
    a.boss_fight = boss <= 9 ? static_cast<int>(boss) : 0;
    // ... and in it whether the sign on him is a live one: the script that shows it (0x320b14) puts his special state 512
    // (+0x30c) up, the boss's own step takes both away 0.8 s before he breaks free (0x314444), and the attack asks for both. A fight
    // lost while the boss hangs bound clears the state alone (0x281c14): the sign stood on, and up to 1.0.0 no trigger was a web under it
    a.boss_live = a.boss_fight != 1 || (word(player + 0x30c) & 0x200u) != 0;
    // ... who it is, by the bar of his health (widget 56, its kind +0x78: 0x35578c), and what is told of it (log lines, cards)
    const std::uint32_t bar = list != 0 ? word(list + 56 * 4) : 0;
    const std::uint32_t who = bar != 0 && byte(bar + 0x2c) != 0 ? word(bar + 0x78) : 0;
    a.boss_bar = who <= 8 ? static_cast<int>(who) : 0;
    a.control = player != 0 ? static_cast<int>(word(player + 0x228)) : 0;
    a.tied = player != 0 && (word(player + 0x30c) & 0x400u) != 0;
    a.photo = player != 0 && byte(player + 0x498) != 0;
    const std::uint32_t w47 = list != 0 ? word(list + 47 * 4) : 0;
    a.photo_wanted = player != 0 && !a.photo && w47 != 0 && byte(w47 + 0x2c) != 0 && word(player + 0x48c) != 0 &&
                     word(player + 0x48c) != 0xffffffffu;
    // (both: the player's byte alone could outlive a chase that was left, the quests' bits go with the quest)
    // 1.0.1: the jump and the blows (0x400) both taken away, as only the chase's step has them (1064). A chase that failed
    // never gives the byte back (its script's failed way leaves SetEnableMUltiDockPoint(0) out), and MainMission001's fights
    // take the jump away too (248): up to 1.0.0 every fight after a failed chase was "the chase", and not one pull of a
    // trigger was a web in it (a player's log: 36 pulls "the screen's" in the fight on the street)
    const std::uint32_t quests = word(0x134fa94 + bias);
    a.taken = quests != 0 && static_cast<std::int32_t>(word(quests + 0x78)) > 0 ? word(quests + 0x15c) : 0;
    a.chase = player != 0 && byte(player + 0x3f6) != 0 && quests != 0 &&
              static_cast<std::int32_t>(word(quests + 0x78)) > 0 && (word(quests + 0x15c) & 0x408u) == 0x408u;
    // 1.0.1 (item 60): the gift of the web to a moving point (0x40) says nothing alone: every player's log has it set from his
    // first frame in the city to the last (a quest that gave it never takes it back), and any A button near him (the Survey sign, a
    // talk) was then "someone falls": an open hand's trigger was A there, and no web came out of it. Someone falls for him while
    // the game offers them: its own sign for it (widget 17, 0x571930) shows HUD button 3 for the point it has found (his +0x3e4)
    const std::uint32_t states = word(0x134edb8 + bias);
    const std::uint32_t at_state = states != 0 ? word(states + 0x64) : 0;
    const std::uint32_t state = states != 0 && at_state <= 64 ? word(states + (at_state + 0xc) * 4) : 0;
    const std::uint32_t hud = state != 0 ? word(state + 0x24) : 0;
    const std::uint32_t hud_list = hud != 0 ? word(hud + 0xc) : 0;
    const std::uint32_t dock = player != 0 ? word(player + 0x3e4) : 0xffffffffu;
    // ... and that button is that point's own (world_told.h: it is the game's Manual button too, up for a thing to lift, pull or disarm
    // beside such a point: an open hand's trigger is a web there)
    a.falling = quests != 0 && static_cast<std::int32_t>(word(quests + 0x78)) > 0 && (word(quests + 0x158) & 0x40u) != 0 &&
                dock != 0 && dock != 0xffffffffu && hud_list != 0 && button_up(word(hud_list + 3 * 4)) &&
                fall_point(r32, bias) != 0;  // (unreadable: as the button says)
    const std::uint32_t pad = word(0x1350bb8 + bias);
    if (pad != 0) {
        const std::uint32_t kind_side = word(pad + 0x248);  // two shorts: what is up, its side
        const int kind = static_cast<std::int16_t>(kind_side & 0xffffu);
        a.point = kind == 2 ? kPointCar : kind == 11 ? kPointStill : kPointNone;
        a.boss_target = byte(0x1350631 + bias) != 0;
        // 1.0.1 (item 60): the sign (widget 19) hangs on a boss by his id (+0x98); with him gone its step (0x571854) makes that -1
        // and leaves the pad's flag as it was, for good: no sign then
        const std::uint32_t sign = a.boss_target && list != 0 ? word(list + 19 * 4) : 0;
        std::uint32_t whose = 0;
        if (sign != 0 && r32(sign + 0x98, whose)) {
            a.boss_id = static_cast<std::int32_t>(whose);
            if (whose == 0xffffffffu) a.boss_target = false;
        }
        a.point_left = a.point == kPointCar && static_cast<std::int16_t>(kind_side >> 16) == 1 && !a.boss_target;
    }
    // (1.0.1 item 48: a still point's place too, the helicopter's "Sight": CanGoToDock 0x281ce0 finds every point by this id)
    if (a.point != kPointNone && player != 0) {
        std::uint32_t id = 0, object = 0;
        const std::uint32_t map = word(word(0x134f9f4 + bias));
        if (r32(player + 0x3e4, id) && static_cast<std::int32_t>(id) != -1 && map != 0 &&
            minimap::map_find([&](std::uint32_t at, std::uint32_t& v) { return r32(at, v); }, map + minimap::kMapHeader,
                              word(map + minimap::kMapRoot), static_cast<std::int32_t>(id), object) == 1) {
            a.at_known = true;
            for (int i = 0; i < 3; i++) {
                std::uint32_t bits = 0;
                a.at_known = a.at_known && r32(object + 0x20 + 4u * static_cast<std::uint32_t>(i), bits);
                static_assert(sizeof a.at[i] == sizeof bits);
                std::memcpy(&a.at[i], &bits, sizeof bits);
                a.at_known = a.at_known && std::isfinite(a.at[i]) && std::fabs(a.at[i]) < 1e7f;
            }
        }
    }
    return a;
}

// Whether one of the game's "no gameplay now" flags means so (engine_camera.cpp read_gate). Up to 0.6.5 the first frame in
// which he moved with the flag up threw the flag out for the whole run: but the frame that raises it has moved him already,
// and it stays up a moment after a card is gone (0.1 to 0.3 s in every one of the owner's logs), so after the first tutorial
// card nothing on the HUD could be pointed at again. Now a frame in which he moves is no hold, and a flag that is up over
// kHoldMoves such frames says nothing until it has been down.
inline constexpr int kHoldMoves = 4;
struct HoldTrust {
    int moving = 0;
    bool told = false;
    // Whether the flag is a hold in this frame.
    bool step(bool set, bool moved) {
        if (!set) {
            moving = 0;
            return false;
        }
        if (moved && moving < kHoldMoves) moving++;
        return !moved && moving < kHoldMoves;
    }
};

// 1.0.1 (item 60): the bosses by the kind of their blood bar (BossBloodBudType).
inline const char* boss_name(int bar) {
    constexpr const char* kBossNames[] = {"no boss", "Electro", "Venom", "Aleksei", "the Green Goblin", "Kraven", "the Green Goblin (second fight)",
                                          "Electro (second fight)", "Rhino"};
    return bar >= 0 && bar <= 8 ? kBossNames[bar] : "a boss";
}

// A thing that waits for a press and takes none of them: after kAskTries presses with it still up the port believes it no
// longer (a sign left standing must not cost him the jump or the webs), until it has been down or is another one (`id`: the
// next line of a dialog).
inline constexpr int kAskTries = 4;
struct AskTrust {
    int presses = 0;
    std::uint32_t last = 0;
    bool step(bool up, std::uint32_t id = 0) {  // each frame: whether it is to be believed
        if (!up || id != last) presses = 0;
        last = id;
        return up && presses < kAskTries;
    }
};

// An open hand's line at a point: within 10 degrees of it (the hand's place to the point, both tracking).
inline constexpr float kPointCone = 0.9848f;  // cos 10
inline bool aims_at(const quest::Vec3& line, const quest::Vec3& to_point) {
    const float a = quest::length(line), b = quest::length(to_point);
    if (!(a > 0.5f) || !(b > 0.5f)) return false;
    return (line.x * to_point.x + line.y * to_point.y + line.z * to_point.z) / (a * b) >= kPointCone;
}

}  // namespace tvr
