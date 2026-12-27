// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 86; the owner: "just be sure theres no control conflicts in general for all the moves/features"):
// WHO OWNS EACH HAND, BUTTON AND GESTURE. One table (kRows): every input has its moves in the order they win it; the first that
// wants it has it, the others do nothing with it (the row says what). Pure, no allocation, a few dozen compares a frame.
//
// HOW TO ADD A MOVE
//  1. Its name goes into `Move` at its place under its input (higher = wins), its row at the same place into kRows (checked as it builds).
//  2. Is there a start for it below (part 3)? Call that, with your own numbers for places on your model. None: write one there, pure.
//  3. Each frame, in tasm2vr.cpp before `gamepad(...)` (a move that begins with a GRIP: before `phone_frame(...)`; both places are marked): `if (start says so) g_claims.ask(h, kYourMove, here);` (h: the hand; both hands' moves: 2).
//  4. Do it only when `g_claims.mine(kYourMove, h)`: no row above it wants that input now. Never look at the other moves yourself.
//  5. Take the input from those below BEFORE the motion's frame: a hand that is full: `g_hand_full[h] = true` until he lets go (no fist, no
//     blow, no web, no phone, mask or wall); a trigger, stick or button: 0 in the frame's controls until it is let go. `kBeside` takes nothing.
//  6. An option that is Off never asks: test it before the start's step(), so that it costs nothing and takes no part.
//  7. Two moves that can want the same movement at the same moment need a line in kPairs: what tells them apart, or why the one wins.
//  8. No new move starts from a movement that means something there today (kPairs' reason must say how the old one is still had).
//  9. Add your start to tests/claims_test.cpp (its table `kNew`): the test then plays it in every situation, beside all others, by the million.
// 10. python -I tools/test_claims.py: a pair without a line, a move that can never be had, or two owners of one input fail there.
//
// Units: metres, seconds, m/s, radians; triggers and grips 0..1. Places are from the NECK, turned with his chest (Place).
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "rig.h"

namespace claims {

// ================================================================================================ 1. the table
enum Input : int {
    kTrigger = 0,      // one hand's trigger, a fresh pull past half
    kTriggerHeld = 1,  // ... still down kTapFor after it, in a fight (up to then it was a tap)
    kWebLands = 2,     // what a web he shot outside a fight meets first
    kGrip = 3,         // one hand's grip closing
    kHand = 4,         // one hand's movement or place
    kBoth = 5,         // both hands together
    kBody = 6,         // his body leaning, ducking
    kButtonA = 7,
    kButtonB = 8,
    kButtonX = 9,
    kButtonY = 10,
    kMenuButton = 11,
    kMoveClick = 12,   // (the stick that walks: the left one, the right with Left-handed on)
    kTurnClick = 13,
    kMoveStick = 14,
    kTurnStick = 15,
    kInputs = 16,
};

// Where he is as a move starts (a row works in each of these).
enum Where : unsigned {
    kFeet = 1, kAir = 2, kSwing = 4, kWall = 8, kRide = 16,  // on his feet, falling, on a web, on a wall, on the glider
    kFight = 32,                                             // in the game's fight
    kCalm = 64,                                              // ... outside one
    kScene = 128,                                            // a menu, a cutscene
    kPlay = kFeet | kAir | kSwing | kWall | kRide,
    kAnytime = kPlay | kFight | kCalm,
    kEverywhere = kAnytime | kScene,
};

enum Kind : int {
    kOwns = 0,    // it has the input alone
    kBeside = 1,  // it goes with whoever has it, and takes nothing away
    kNothing = 2, // the input does nothing then (a fist's trigger)
};

enum Move : int {
    kNobody = -1,
    // ---- a trigger pulled
    kTrigPhone = 0, kTrigMash, kTrigCircles, kTrigScreen, kTrigHandBusy, kTrigShutter, kTrigFalling, kTrigBoss, kTrigChase, kTrigSign,
    kTrigTutCard, kTrigPistol, kTrigGliderGun, kTrigPower, kTrigFist, kTrigBomb, kTrigStrike, kTrigWebless, kTrigSplat, kTrigLongNow, kTrigTap, kTrigFightB, kTrigTapsOver, kTrigTakeWeb,
    kTrigEngage, kTrigTutJump, kTrigSwing,
    // ---- a trigger held on in a fight
    kHeldTake, kHeldWrap, kHeldTie, kHeldPerson, kHeldLong, kHeldB,
    // ---- what his web meets first
    kLandPerson, kLandHold,
    // ---- a grip closing
    kGripPhone, kGripPhoneSwap, kGripPhoneTwice, kGripPhoneWaist, kGripHolster, kGripBomb, kGripPickUp, kGripWall, kGripOtherWeb,
    kGripYank, kGripOwnWeb, kGripMask, kGripFist,
    // ---- one hand's movement or place
    kHandSwept, kHandPhone, kHandFull, kHandBite, kHandPersonWeb, kHandWeb, kHandZipStrike, kHandDive, kHandQuiet, kHandMash, kHandFinisher, kHandCounter,
    kHandGround, kHandPunch, kHandShock, kHandHeavy, kHandOwnBlow, kHandEngage, kHandBlock, kHandPalm, kHandTemple, kHandReach, kHandWristSwing, kHandWristShot, kHandWave,
    // ---- both hands
    kBothTwoZip, kBothPushOff, kBothSling, kBothReach, kBothSlam, kBothGuard, kBothCape, kBothGlide, kBothFlip, kBothSuperJump, kBothCloak, kBothClap, kBothFly,
    // ---- the body
    kBodySwipe, kBodyDodge, kBodyBoard,
    // ---- buttons
    kAPhone, kASpent, kAGame, kASkill, kAChase, kAGliderOff, kAClimb, kAJump, kATutJump, kAFlipTap, kAFlip,
    kBPhone, kBBack, kBWeb,
    kXPhone, kXAttack,
    kYPhone, kYDodge,
    kMenuMark, kMenuOptions, kMenuSkip, kMenuPause,
    kMoveRecentre, kMoveItems, kMoveAbility, kMoveSense,
    kTurnRecentre, kTurnBoss, kTurnSign, kTurnSpecial, kTurnView, kTurnAbility, kTurnTargets,
    // ---- sticks
    kWalkPhone, kWalkTied, kWalkGlider, kWalkFlip, kWalk,
    kLookPhone, kLookSwipe, kLookMail, kLookSense, kLookPhoto, kLookBoost, kLook,
    kMoves,
};

struct Row {
    Move move;
    Input in;
    Kind kind;
    int next;            // 1: a move to come (its builder makes it; the table and its start stand already)
    unsigned where;
    const char* name;    // the log's and the report's plain words
    const char* option;  // the setting that turns it off (nullptr: none)
    const char* start;   // the movement, and what is up
    const char* others;  // what those below it do with this input then
    const char* from;    // today: file:line; to come: the builder and the row of COVERAGE.md
};

constexpr double kTapFor = 0.30;  // s: a trigger let go within it was a tap (web_taps.h kHold)

constexpr Row kRows[] = {
    // ------------------------------------------------------------------------------------------ a trigger pulled (each hand its own)
    {kTrigPhone, kTrigger, kOwns, 0, kAnytime, "the phone in that hand", "phone_menus", "that hand holds the phone (or its buttons are not let go yet)",
     "muted; the other hand's trigger stays his web's", "tasm2vr.cpp phone_mute"},
    {kTrigMash, kTrigger, kOwns, 0, kAnytime, "the tap-fast mash", nullptr, "the game's tap-fast sign lives: any hand, open or a fist", "nothing until let go",
     "motion.cpp mash_tap"},
    {kTrigCircles, kTrigger, kOwns, 0, kAnytime, "the tap circles or bars", nullptr, "the game's circles, pull bars, shoot bar live", "nothing until let go",
     "motion.cpp tap_up; qte.h TapQte"},
    {kTrigScreen, kTrigger, kOwns, 0, kEverywhere, "a tap on the screen", nullptr, "the pointer works (a menu, a card, a talk)", "nothing; the pull that closed it neither",
     "tasm2vr.cpp in.pointer_trigger"},
    {kTrigHandBusy, kTrigger, kNothing, 0, kAnytime, "the hand's hold", nullptr, "that hand holds a wall or his mask", "nothing until let go",
     "motion.cpp in.climb_hand"},
    {kTrigShutter, kTrigger, kOwns, 0, kAnytime, "the photo", nullptr, "the photo mode: any hand", "nothing until let go", "motion.cpp ev.shutter"},
    {kTrigFalling, kTrigger, kOwns, 0, kAnytime, "catching who falls", nullptr, "someone falls, the button is up, the hand open", "nothing until let go",
     "motion.cpp falling"},
    {kTrigBoss, kTrigger, kOwns, 0, kAnytime, "the boss's sign", nullptr, "his sign is up: Electro's any pull, another's the hand aimed at him",
     "a web past him is a web", "motion.cpp boss_hand"},
    {kTrigChase, kTrigger, kOwns, 0, kAnytime, "the next car", nullptr, "the car chase: any hand", "nothing until let go", "motion.cpp chase"},
    {kTrigSign, kTrigger, kOwns, 0, kAnytime, "the car or helicopter", nullptr, "its sign is up and the open hand aims at it (10 degrees)", "aimed past it: a web",
     "motion.cpp car, still"},
    {kTrigTutCard, kTrigger, kOwns, 0, kAnytime, "the tutorial's card", nullptr, "a card or the map's card waits for its button", "nothing until let go",
     "motion.cpp tutorial_tap_by"},
    {kTrigPistol, kTrigger, kOwns, 0, kAnytime, "the pistol", "pistol", "that hand holds the pistol", "no web from that hand; the other's are his", "powers92 (item 78)"},
    {kTrigGliderGun, kTrigger, kOwns, 0, kRide | kFight | kCalm, "the glider's guns", nullptr, "on the glider: that hand is closed (its grip held)",
     "an open hand's trigger is a bomb", "vr/glider_fight.inl (item 80)"},
    {kTrigPower, kTrigger, kOwns, 0, kAnytime, "that hand's power", "powers", "that hand is closed and has a power it sends out (powers_mix.h: his own, or by the mix); of one without webs or bombs an open hand too (item 101)",
     "an open hand's trigger is his web, as ever", "vr/mix_play.inl (item 89b)"},
    {kTrigFist, kTrigger, kNothing, 0, kAnytime, "a fist", "gestures", "that hand is closed", "nothing: a web needs an open hand", "motion.cpp t.fist"},
    {kTrigBomb, kTrigger, kOwns, 0, kAnytime, "a pumpkin bomb from the hand", "bomb_trigger", "he has bombs and no webs of his own (the Goblin), that hand is open: thrown where it points, one in 1.2 s",
     "no web, no jump: he has none", "vr/glider_fight.inl (item 101)"},
    {kTrigStrike, kTrigger, kOwns, 0, kFeet | kAir | kFight | kCalm, "a quick blow", "webs_for_all", "he has no webs (characters.txt: webs = no): in a fight, or at the engage sign, an open hand: at the one it points at",
     "no web shot", "vr/no_webs_play.inl (item 103)"},
    {kTrigWebless, kTrigger, kNothing, 0, kAnytime, "a hand without webs", "webs_for_all", "he shoots none of his own (characters.txt: webs = no), that hand is open", "no web, no jump", "vr/ability_play.inl (item 101)"},
    {kTrigSplat, kTrigger, kOwns, 0, kFeet | kAir | kFight, "the web splat", "powers", "SplatStart: both wrists together, ahead, both pulled at once",
     "the two taps it is made of; hands apart are taps to the millisecond", "powers92 (G3)"},
    {kTrigLongNow, kTrigger, kOwns, 0, kFeet | kAir | kFight, "the long web", "fight_long_web", "in a fight, an open hand clear of every enemy, something there to hold",
     "let go within a tap's time it was a web shot", "motion.cpp long_web(h, 1)"},
    {kTrigTap, kTrigger, kOwns, 0, kFeet | kAir | kFight, "the web shot", "web_taps", "in a fight, an open hand", "no swing, no jump", "motion.cpp ev.web_tap"},
    {kTrigFightB, kTrigger, kOwns, 0, kFeet | kAir | kFight, "the web button (B)", nullptr, "in a fight with web_taps Off, or a tutorial step that waits for a blow",
     "no swing, no jump", "motion.cpp t.b_held"},
    {kTrigTapsOver, kTrigger, kNothing, 0, kFeet | kCalm, "the fight's last taps", "web_taps", "the last enemy fell while he tapped", "no web, no jump until he rests",
     "motion.cpp kTapsOver"},
    {kTrigTakeWeb, kTrigger, kOwns, 0, kPlay | kCalm, "the other hand's web", nullptr, "Physics: the open hand lies on that web", "no shot", "motion.cpp ev.web_take"},
    {kTrigEngage, kTrigger, kBeside, 0, kFeet | kCalm, "starting the fight", nullptr, "the engage sign is up and the hand points at them", "his web flies as well",
     "motion.cpp ev.engaged"},
    {kTrigTutJump, kTrigger, kBeside, 0, kPlay | kCalm, "the tutorial's jump", nullptr, "a tutorial step waits for the jump or the swing", "his web flies as well",
     "motion.cpp tutorial_r2_by"},
    {kTrigSwing, kTrigger, kOwns, 0, kPlay | kCalm, "his web", nullptr, "an open hand, nothing else up", "", "motion.cpp ev.web_shot / m_trig_down"},
    // ------------------------------------------------------------------------------------------ a trigger held on past a tap, in a fight
    {kHeldTake, kTriggerHeld, kOwns, 0, kFeet | kAir | kFight | kCalm, "taking hold of somebody", "people_pick", "he has no webs: held on after its blow, that hand on somebody",
     "no wrap, no web on him", "vr/no_webs_play.inl, people_play.h (item 103)"},
    {kHeldWrap, kTriggerHeld, kOwns, 0, kFeet | kAir | kFight, "wrapping a stunned enemy", nullptr, "the shot's enemy is stunned: B stays down (the seal)",
     "his web stays on none", "game_events.cpp combat_web_held"},
    {kHeldTie, kTriggerHeld, kOwns, 0, kFeet | kAir | kFight, "the web tie", "powers", "TieStart: both triggers held on the SAME enemy, begun within a second",
     "two webs on one man are no two yanks", "powers92 (G2)"},
    {kHeldPerson, kTriggerHeld, kOwns, 1, kFeet | kAir | kFight, "his web on a person", "people_yank", "held at an enemy (web_hold.h kAtEnemy)",
     "the shot was given at the pull; no long web", "people92 (G1, item 65); motion.cpp ev.tap_held"},
    {kHeldLong, kTriggerHeld, kOwns, 0, kFeet | kAir | kFight, "the long web, held", "fight_long_web", "held, past every enemy (kPast), something there to hold",
     "the shot was given at the pull", "motion.cpp long_web(h, 2)"},
    {kHeldB, kTriggerHeld, kOwns, 0, kFeet | kAir | kFight, "the web button held", nullptr, "anything else held in a fight", "", "motion.cpp b_hold"},
    // ------------------------------------------------------------------------------------------ outside a fight: what his web meets first
    {kLandPerson, kWebLands, kOwns, 1, kPlay | kCalm, "his web on a person", "people_yank", "its line meets a living person before anything else", "it does not hold on the wall behind",
     "people92 (item 65)"},
    {kLandHold, kWebLands, kOwns, 0, kPlay | kCalm, "his web on a building", nullptr, "it meets something that holds", "", "tasm2vr.cpp phys_web_hands"},
    // ------------------------------------------------------------------------------------------ a grip closing
    {kGripPhone, kGrip, kOwns, 0, kPlay | kCalm, "the phone at his hip", "phone_menus", "behind the hip's plane, no fight, no web of that hand, in the air a slow hand",
     "no fist, no hold", "tasm2vr.cpp phone_frame, behind_hip"},
    {kGripPhoneSwap, kGrip, kOwns, 0, kPlay | kCalm, "the phone to the other hand", "phone_swap", "PhoneSwap: the free hand's palm on the phone", "no fist", "vr/phone_play.inl phone_asked (item 89f)"},
    {kGripPhoneTwice, kGrip, kOwns, 0, kFeet | kCalm, "the phone by two squeezes", "phone_double_grip", "Off by default: DoubleGrip", "the first squeeze is a fist", "vr/phone_play.inl phone_asked (item 89f)"},
    {kGripPhoneWaist, kGrip, kOwns, 0, kFeet | kCalm, "the phone at his belt", "phone_waist", "Off by default: WaistGrab", "no fist", "vr/phone_play.inl phone_asked (item 89f)"},
    {kGripHolster, kGrip, kOwns, 0, kFeet | kAir | kFight | kCalm, "the pistol at his thigh", "pistol", "HolsterGrip at the thigh, before the hip's plane", "no fist", "powers92 (item 78)"},
    {kGripBomb, kGrip, kOwns, 0, kFeet | kAir | kRide | kFight | kCalm, "a bomb from the bag", nullptr, "HolsterGrip at the other hip, before its plane", "no fist", "vr/glider_play.inl (item 80)"},
    {kGripPickUp, kGrip, kOwns, 1, kFeet | kFight | kCalm, "picking someone up", nullptr, "PickUp: a grip closed slowly ON a person, nearer than any wall",
     "a fast or a closed hand is a fist: a blow", "people92 (G7, item 73)"},
    {kGripWall, kGrip, kOwns, 0, kPlay | kCalm, "a hold on the wall", "climb_grip", "the hand on a wall or calm within 30 cm, no web of it, no fight", "no fist",
     "climb_physics.h latch_step, near_grip_step"},
    {kGripOtherWeb, kGrip, kOwns, 0, kPlay | kCalm, "the other hand's web", nullptr, "Physics: the hand on that web", "no fist", "tasm2vr.cpp near_it && pressed"},
    {kGripYank, kGrip, kOwns, 1, kFeet | kAir | kFight | kCalm, "holding a person on his web", "people_yank", "closed AFTER his web took hold of a person", "no zip: there is no building on it",
     "people92 (G1)"},
    {kGripOwnWeb, kGrip, kOwns, 0, kPlay | kCalm, "the zip where he looks", "look_zip", "closed after the trigger, his web on a building", "no fist", "swing_physics.h LookGrip"},
    {kGripMask, kGrip, kOwns, 0, kPlay | kCalm, "his mask", "immersive_mask", "a slow hand at the chin, face or crown; no wall, web, phone, fight", "no fist, no web",
     "mask_gesture.h step"},
    {kGripFist, kGrip, kOwns, 0, kAnytime, "a fist", nullptr, "anywhere else: the grip alone is always the fist", "", "motion.h grip_closed"},
    // ------------------------------------------------------------------------------------------ one hand's movement or place
    {kHandSwept, kHand, kOwns, 0, kAnytime, "the swipe arrow", "gestures", "the game's arrow is up and the hand goes its way", "that sweep is no blow and no palm", "motion.cpp m_swipe"},
    {kHandPhone, kHand, kNothing, 0, kAnytime, "the phone in that hand", "phone_menus", "it holds the phone", "no blow, no palm", "tasm2vr.cpp phone_mute"},
    {kHandFull, kHand, kNothing, 0, kAnytime, "what the hand holds", nullptr, "it holds a wall, his mask (to come: a person, a bomb)", "no blow, no palm", "motion.cpp in.climb_hand"},
    {kHandBite, kHand, kOwns, 1, kFeet | kAir | kFight | kCalm, "the bite", nullptr, "BiteStart: a held person brought to the mouth", "the mask is not that hand's", "people92 (item 73)"},
    {kHandPersonWeb, kHand, kOwns, 1, kFeet | kAir | kFight | kCalm, "the person on his web", "people_yank", "PersonPull: a pull brings him, a swing carries him round, let go throws him",
     "no zip, no blow of that hand", "people92 (G1)"},
    {kHandWeb, kHand, kOwns, 0, kPlay | kCalm, "the web in that hand", nullptr, "it holds a web: a pull swings, a yank zips, hand over hand climbs", "no blow of either hand",
     "motion.cpp m_quiet_until; tasm2vr.cpp phys_web_hands"},
    {kHandZipStrike, kHand, kOwns, 0, kAir | kCalm, "the zip strike", "powers", "ZipStrike: a blow within 1.35 s of a zip, an enemy at 3 m", "nothing: a blow in the air outside a fight is none",
     "powers92 (G4)"},
    {kHandDive, kHand, kOwns, 0, kAir | kSwing | kFight, "the air attack", "air_attack", "a fist thrown at the enemy he looks at within 9 m, while he falls or swings in a fight (motion.cpp in.dives)", "the game's own punch: he flies at him", "vr/fight_dive.inl (item 99)"},
    {kHandQuiet, kHand, kNothing, 0, kPlay | kCalm, "the air or the wall", nullptr, "he flies outside a fight, swings, holds a wall, or did 0.35 s ago", "no blow, no palm",
     "motion.cpp m_quiet_until"},
    {kHandMash, kHand, kOwns, 0, kAnytime, "the tap-fast mash", nullptr, "the game's tap-fast sign lives: a fist's stroke", "no blow, no palm, no block, no dodge", "motion.cpp mash_tap"},
    {kHandFinisher, kHand, kOwns, 0, kAnytime, "the finisher", "finisher_motion", "its sign is up: a hard blow, an uppercut, a hammer blow", "a light blow does nothing", "motion.cpp give"},
    {kHandCounter, kHand, kOwns, 0, kFeet | kAir | kFight, "the counter", "counter_strike", "a blow toward him who is about to strike", "no attack: the dodge that strikes back",
     "motion.cpp ev.counter_strike"},
    {kHandGround, kHand, kOwns, 0, kFeet | kFight, "the ground blow", "ground_blow", "a hammer blow down as he looks at one who lies within 1.9 m (motion.cpp in.downed)", "the game's own punch, which would go to one who stands", "motion.cpp ev.ground"},
    {kHandPunch, kHand, kOwns, 0, kFeet | kAir | kFight | kCalm, "a punch", "gestures", "a fist, 15 cm at 2 m/s, or shorter when it meets him; an open hand swept sideways through him (hand_swipes)", "a swipe is no palm push", "motion.cpp ev.punched"},
    {kHandShock, kHand, kBeside, 0, kFeet | kAir | kFight, "the shock", "powers", "ShockCharge: that fist was held back 0.8 s before the blow", "the punch lands as well", "powers92 (G6)"},
    {kHandHeavy, kHand, kBeside, 0, kFeet | kAir | kFight, "the heavy punch", "heavy_punch", "HeavyCharge: that fist was held back 0.4 s before the blow", "the punch lands as well", "vr/fight_moves.inl (item 99)"},
    {kHandOwnBlow, kHand, kBeside, 0, kFeet | kAir | kFight | kCalm, "his own kind of blow", "powers", "a fist or a claw thrown by one who has more in it: a car struck, a slash, a heavier blow", "the punch lands as well", "vr/powers_own.inl (G7, G8)"},
    {kHandEngage, kHand, kBeside, 0, kFeet | kCalm, "starting the fight", nullptr, "the engage sign is up: any punch", "the punch lands as well", "motion.cpp ev.engaged"},
    {kHandBlock, kHand, kOwns, 0, kFeet | kAir | kFight, "the block", "counter_strike", "a hand out toward him who is about to strike", "", "motion.cpp ev.blocked"},
    {kHandPalm, kHand, kOwns, 0, kFeet | kAir | kFight, "the palm push", "palm_counter", "an open hand shoved out ahead", "", "motion.cpp ev.countered"},
    {kHandTemple, kHand, kOwns, 0, kAnytime, "the Spider-Sense", "spidey_sense", "an open hand still at its own side of the head", "", "spidey_sense.h temple_read"},
    {kHandReach, kHand, kOwns, 0, kFeet | kCalm, "the reach for a sign", "reach_prompts", "the game shows its button: an open hand held out", "", "reach_prompts.h"},
    {kHandWristSwing, kHand, kOwns, 0, kFeet | kAir | kSwing | kWall | kCalm, "the wrist's web", "wrist_swing", "Off by default: WristFlick: from level up", "", "vr/wrist_web.h (M3)"},
    {kHandWristShot, kHand, kOwns, 0, kFeet | kAir | kFight, "the wrist's web at an enemy", "wrist_swing", "Off by default: WristFlick step_fight: from hanging down to level", "", "vr/wrist_web.h (M3)"},
    {kHandWave, kHand, kBeside, 0, kFeet | kCalm, "greeting", nullptr, "a raised open palm; a palm on a raised palm; the wrist's map as well", "nothing is lost by it", "civilians.h, minimap.h"},
    // ------------------------------------------------------------------------------------------ both hands
    {kBothTwoZip, kBoth, kOwns, 0, kAir | kSwing | kCalm, "the two-hand zip", "swing_zip", "a web in each hand, both yanked within 0.15 s", "one zip, not two", "swing_physics.h kZipTogether"},
    {kBothPushOff, kBoth, kOwns, 0, kWall | kAir | kCalm, "the push off a wall", "climb_grip", "open hands at a wall, thrust out from it", "", "climb_physics.h PushHand"},
    {kBothSling, kBoth, kOwns, 0, kFeet | kCalm, "the slingshot", "slingshot", "the launch sign is up: both fists out, drawn back, opened", "no blows from it", "reach_prompts.h, motion.cpp fists_together"},
    {kBothReach, kBoth, kOwns, 0, kFeet | kCalm, "lifting with both hands", "reach_prompts", "the game shows its button: both open hands held out", "", "reach_prompts.h"},
    {kBothSlam, kBoth, kOwns, 0, kFeet | kAir | kFight, "the slam", "finisher_motion", "both fists raised and brought down together", "one press, not a blow of each", "combat_moves.h Slam"},
    {kBothGuard, kBoth, kOwns, 0, kFeet | kAir | kFight, "the block", "counter_strike", "both forearms before the face while he is warned", "", "combat_moves.h Guard"},
    {kBothCape, kBoth, kOwns, 0, kAir | kCalm, "the cape's glide", "cape_glide", "CapeStart: in the air, both arms out wide with both fists shut", "closed fists strike nobody from the air; a trigger pulled in one shoots its grapple", "vr/glide_play.inl glide_frame (item 104)"},
    {kBothGlide, kBoth, kOwns, 0, kAir | kCalm, "the glide", "glide", "Off by default: GlideStart: down at his sides, then both wide", "", "vr/glide_play.inl glide_frame (M1, item 67)"},
    {kBothFlip, kBoth, kOwns, 0, kAir | kCalm, "the two-hand flip", "hand_flips", "Off by default: HandFlip: both hands swept down or up, narrow, before him", "", "vr/glide_play.inl hand_flips_frame (M4)"},
    {kBothSuperJump, kBoth, kOwns, 0, kFeet | kCalm, "the super jump", "powers", "SuperJump: bent, open hands low, both thrown up", "", "powers92 (G5)"},
    {kBothCloak, kBoth, kOwns, 0, kFeet | kAir | kFight | kCalm, "the camouflage", "powers", "Cloak: wrists crossed on the chest, open, still", "", "powers92 (G6)"},
    {kBothClap, kBoth, kOwns, 0, kFeet | kAir | kFight | kCalm, "the thunderclap", "powers", "ClapStart: open hands, far apart, clapped together hard before him", "", "vr/mix_body.inl (item 89b)"},
    {kBothFly, kBoth, kOwns, 0, kAir | kFight | kCalm, "the flight", "powers", "FlyStart: in the air, both fists out ahead or up, still for a moment", "the stick flies him; open hands have their webs", "vr/mix_body.inl (item 89b)"},
    // ------------------------------------------------------------------------------------------ the body
    {kBodySwipe, kBody, kOwns, 0, kAnytime, "the swipe arrow", "head_dodge", "the game's arrow is up: a lean its way", "that lean is no dodge", "motion.cpp swipe.leaned"},
    {kBodyDodge, kBody, kOwns, 0, kFeet | kAir | kFight, "the dodge", "head_dodge", "in a fight: a quick lean (1.1 m/s) or duck", "", "motion.cpp ev.dodged"},
    {kBodyBoard, kBody, kBeside, 0, kRide | kFight | kCalm, "leaning on the glider", "glider_lean", "on the glider: a lean banks it", "a quick one in a fight still dodges", "vr/glider_play.inl (item 80)"},
    // ------------------------------------------------------------------------------------------ A
    {kAPhone, kButtonA, kOwns, 0, kAnytime, "the phone's button", "phone_menus", "the phone is out", "muted", "tasm2vr.cpp phone_mute"},
    {kASpent, kButtonA, kNothing, 0, kEverywhere, "a press that is over", nullptr, "held across a change of scene, or his reach has just pressed it", "nothing until let go", "motion.cpp m_a_scene, m_a_same"},
    {kAGame, kButtonA, kOwns, 0, kEverywhere, "the game's own button", nullptr, "the game shows an A button, a card, the photo, the shoot bar, an item", "no jump", "motion.cpp a_prompt"},
    {kASkill, kButtonA, kOwns, 0, kFeet | kCalm, "the skill's button", nullptr, "a quest's skill sign", "no jump", "motion.cpp skill"},
    {kAChase, kButtonA, kOwns, 0, kAnytime, "the next car", nullptr, "the car chase", "no jump", "motion.cpp chase"},
    {kAGliderOff, kButtonA, kOwns, 0, kRide | kFight | kCalm, "off the glider", nullptr, "on the glider", "the jump is the way off", "vr/glider_play.inl (item 80)"},
    {kAClimb, kButtonA, kOwns, 0, kWall | kCalm, "the jump off the wall", nullptr, "a hand or a wall run holds him", "", "motion.cpp ev.climb_jump"},
    {kAJump, kButtonA, kOwns, 0, kFeet | kFight | kCalm, "the jump", nullptr, "on his feet, nothing of the game's up; in a fight it takes him out of it", "", "motion.cpp m_a_jump"},
    {kATutJump, kButtonA, kOwns, 0, kAir | kCalm, "the tutorial's jump", nullptr, "a tutorial step waits for it, in the air", "no flip", "motion.cpp m_a_tut"},
    {kAFlipTap, kButtonA, kOwns, 0, kAir | kCalm | kFight, "the flip by two taps", "air_flip", "DoubleTap: twice within 0.35 s, the second in the air (the first may be the jump)", "a press held on is the flip as before", "motion.cpp ev.flip (M4)"},
    {kAFlip, kButtonA, kOwns, 0, kAir | kCalm | kFight, "the flip", "air_flip", "held 0.15 s with the stick, 0.45 s without", "", "motion.cpp ev.flip"},
    // ------------------------------------------------------------------------------------------ B, X, Y, Menu
    {kBPhone, kButtonB, kOwns, 0, kAnytime, "the phone's button", "phone_menus", "the phone is out", "muted", "tasm2vr.cpp phone_mute"},
    {kBBack, kButtonB, kOwns, 0, kScene, "back", nullptr, "a menu", "", "tasm2vr.cpp gamepad"},
    {kBWeb, kButtonB, kOwns, 0, kAnytime, "the web button", nullptr, "in play", "", "motion.cpp out.value[16]"},
    {kXPhone, kButtonX, kOwns, 0, kAnytime, "the phone's button", "phone_menus", "the phone is out", "muted", "tasm2vr.cpp phone_mute"},
    {kXAttack, kButtonX, kOwns, 0, kAnytime, "the attack button", nullptr, "in play", "", "motion.cpp out.value[15]"},
    {kYPhone, kButtonY, kOwns, 0, kAnytime, "the phone's button", "phone_menus", "the phone is out", "muted", "tasm2vr.cpp phone_mute"},
    {kYDodge, kButtonY, kOwns, 0, kAnytime, "the dodge button", nullptr, "in play", "", "motion.cpp out.value[13]"},
    {kMenuMark, kMenuButton, kOwns, 0, kEverywhere, "marking a moment for the log", "test_recorder", "held, and A pressed", "no pause, no VR options", "tasm2vr.cpp menu_button"},
    {kMenuOptions, kMenuButton, kOwns, 0, kEverywhere, "the VR options", nullptr, "held", "no pause", "menu_guard.h"},
    {kMenuSkip, kMenuButton, kOwns, 0, kScene, "skipping the scene", nullptr, "a cutscene, a talk", "no pause", "tasm2vr.cpp menu_button"},
    {kMenuPause, kMenuButton, kOwns, 0, kAnytime, "the pause", nullptr, "tapped", "", "menu_guard.h"},
    // ------------------------------------------------------------------------------------------ the sticks' clicks
    {kMoveRecentre, kMoveClick, kOwns, 0, kAnytime, "the recentre", nullptr, "both sticks clicked", "nothing until both are let go", "motion.cpp in.chord"},
    {kMoveItems, kMoveClick, kOwns, 0, kAnytime, "the quick items", nullptr, "held 0.40 s, or with a face button", "no Spider-Sense", "motion.cpp click[0]"},
    {kMoveAbility, kMoveClick, kOwns, 0, kAnytime, "his own ability", "ability_press", "he has one (characters.txt: ability): a click let go within 0.40 s", "no Spider-Sense",
     "vr/ability_play.inl (item 101)"},
    {kMoveSense, kMoveClick, kOwns, 0, kAnytime, "the Spider-Sense", "spidey_sense", "chosen in the options: a click let go within 0.40 s", "", "spidey_sense.h"},
    {kTurnRecentre, kTurnClick, kOwns, 0, kAnytime, "the recentre", nullptr, "both sticks clicked", "nothing until both are let go", "motion.cpp in.chord"},
    {kTurnBoss, kTurnClick, kOwns, 0, kAnytime, "the boss's sign", nullptr, "his sign is up", "", "motion.cpp boss_all && click[1]"},
    {kTurnSign, kTurnClick, kOwns, 0, kAnytime, "the car or helicopter", nullptr, "its sign is up", "", "motion.cpp point"},
    {kTurnSpecial, kTurnClick, kOwns, 0, kAnytime, "the special action", nullptr, "held 0.20 s (0.35 s for one whose short click is his own, no sign up)", "no targets, no ability", "motion.cpp click[1]"},
    {kTurnView, kTurnClick, kOwns, 1, kScene, "the cutscene's view", "cutscene_first_person", "ShortClick in a scene around him", "", "city92 (V1)"},
    {kTurnAbility, kTurnClick, kOwns, 0, kAnytime, "his other ability", "flash_time", "ShortClick, let go within 0.35 s, no sign, car, circle, chase up: the Flash slows the world",
     "no targets: the Flash's marks come by themselves", "vr/ability_play.inl (item 101)"},
    {kTurnTargets, kTurnClick, kOwns, 1, kFeet | kAir | kSwing | kWall | kCalm, "the hands' targets", "hand_targets", "ShortClick: let go within 0.20 s, no sign, car, circle, chase up", "", "city92 (M7)"},
    // ------------------------------------------------------------------------------------------ the sticks
    {kWalkPhone, kMoveStick, kOwns, 0, kAnytime, "the phone's pages", "phone_menus", "that hand holds the phone, and that stick was not clicked (phone_stick)", "muted", "tasm2vr.cpp phone_mute"},
    {kWalkTied, kMoveStick, kOwns, 0, kAnytime, "tearing the web round him", nullptr, "Venom's web holds him and his arms thrash", "", "motion.cpp m_thrash_until"},
    {kWalkGlider, kMoveStick, kOwns, 0, kRide | kFight | kCalm, "flying the glider", nullptr, "on the glider: forward is where he looks", "", "vr/glider_play.inl (item 80)"},
    {kWalkFlip, kMoveStick, kBeside, 0, kAir | kCalm | kFight, "the flip's way", "air_flip", "A held in the air", "", "motion.cpp ev.flip"},
    {kWalk, kMoveStick, kOwns, 0, kAnytime, "walking", nullptr, "anything else", "", "motion.cpp out.value[3]"},
    {kLookPhone, kTurnStick, kOwns, 0, kAnytime, "the phone's pages", "phone_menus", "that hand holds the phone, and that stick was not clicked (phone_stick)", "muted", "tasm2vr.cpp phone_mute"},
    {kLookSwipe, kTurnStick, kOwns, 0, kAnytime, "the swipe arrow", nullptr, "the game's arrow is up", "no turn until let go", "motion.cpp m_turn_rest"},
    {kLookMail, kTurnStick, kOwns, 0, kScene, "the mail's pages", nullptr, "the mail is open", "", "motion.cpp m_mail"},
    {kLookSense, kTurnStick, kOwns, 0, kAnytime, "the Spider-Sense", "spidey_sense", "chosen in the options: a thumb on the rest, the stick up", "no turn", "spidey_sense.h RestTurnHold"},
    {kLookPhoto, kTurnStick, kOwns, 0, kAnytime, "the photo's camera", nullptr, "the photo mode in third person", "", "motion.cpp photo_zoom"},
    {kLookBoost, kTurnStick, kBeside, 0, kRide | kFight | kCalm, "the glider's boost", nullptr, "boost_push: pushed up on the glider", "left and right still turn", "vr/glider_play.inl (item 80)"},
    {kLook, kTurnStick, kOwns, 0, kAnytime, "turning", nullptr, "anything else", "", "motion.cpp m_own_yaw"},
};

constexpr bool rows_in_order() {
    int n = 0;
    int in = 0;
    for (const Row& r : kRows) {
        if (r.move != n++ || r.in < in) return false;
        in = r.in;
    }
    return n == kMoves;
}
static_assert(rows_in_order(), "claims.h: a row is missing, or not at its move's place");

inline const Row& row(Move m) { return kRows[m < 0 ? 0 : m]; }

// Two that can want one input at the same moment: the first wins. `why`: what tells them apart, so that both can be had.
struct Pair {
    Move over, under;
    const char* why;
};
constexpr Pair kPairs[] = {
    // ---- today's
    {kTrigPhone, kTrigSwing, "the hand that holds the phone shoots nothing, the other one does"},
    {kTrigMash, kTrigTap, "the game's sign first; the webs are back as it goes"},
    {kTrigCircles, kTrigTap, "the game's sign first; the webs are back as it goes"},
    {kTrigScreen, kTrigSwing, "a card is up: the pointer has the triggers until it closes"},
    {kTrigHandBusy, kTrigSwing, "the hand holds on; the other one shoots"},
    {kTrigTutCard, kTrigSwing, "the card stops the game: one pull closes it"},
    {kTrigShutter, kTrigSwing, "the photo mode: B puts the camera away"},
    {kTrigFalling, kTrigSwing, "they fall: any open hand's pull is the rescue"},
    {kTrigBoss, kTrigTap, "the hand aimed at his sign; aimed past him it is a web shot"},
    {kTrigBoss, kTrigLongNow, "the hand aimed at his sign; aimed past him it is a web"},
    {kTrigChase, kTrigSwing, "the chase goes from car to car: there is nothing to swing on"},
    {kTrigFist, kTrigSwing, "open the hand to shoot"},
    {kTrigFist, kTrigTap, "open the hand to shoot"},
    {kTrigSign, kTrigSwing, "aimed at it within 10 degrees; past it is a web"},
    {kTrigLongNow, kTrigTap, "clear of every enemy; let go at once it is the shot after all"},
    {kTrigTakeWeb, kTrigSwing, "the hand lies on that web; off it, it shoots"},
    {kTrigTapsOver, kTrigSwing, "the fight's last taps; 0.6 s of rest and it shoots"},
    {kHeldWrap, kHeldPerson, "he is stunned: the wrap ends him; awake he is on the web"},
    {kGripPhone, kGripFist, "behind the hip; before it a fist"},
    {kGripPhone, kGripWall, "behind the hip; a hold pulled down past it is kept"},
    {kGripWall, kGripFist, "the hand is at the wall and calm; a hand thrown at it is a fist"},
    {kGripOtherWeb, kGripFist, "the hand is on the web"},
    {kGripOwnWeb, kGripFist, "the trigger was first; a hand closed before the shot is a fist"},
    {kGripMask, kGripFist, "a slow hand at the chin or the crown, never in a fight"},
    {kGripWall, kGripMask, "the hand touches the wall or he climbs; only near a wall, a hand at the chin is the mask's"},
    {kGripOtherWeb, kGripMask, "the web holds him: the mask waits"},
    {kGripOwnWeb, kGripMask, "the web holds him: the mask waits"},
    {kGripWall, kGripOwnWeb, "his web is in that hand: the wall does not take it"},
    {kHandWeb, kHandPunch, "his arms swing him; on his feet again they strike"},
    {kHandQuiet, kHandPunch, "outside a fight there is none to strike from the air"},
    {kHandSwept, kHandPunch, "the arrow's way; any other way is a blow"},
    {kHandMash, kHandPunch, "the game's sign first"},
    {kHandFinisher, kHandPunch, "the sign is up: the blow ends him"},
    {kHandCounter, kHandPunch, "toward him who is about to strike; at another it is a punch"},
    {kHandCounter, kHandGround, "a blow on its way comes first; then the one on the ground"},
    {kHandFinisher, kHandGround, "the sign is up: the blow ends him"},
    {kHandGround, kHandPunch, "straight down, looking at the one who lies; any other blow is a punch"},
    {kHandBlock, kHandPalm, "one push, one counter"},
    {kBothSling, kHandPunch, "both fists together with the launch sign up"},
    {kBothSlam, kHandPunch, "both down together at the sign: one press"},
    {kBodySwipe, kBodyDodge, "the arrow's way; any other is a dodge"},
    {kAGame, kAJump, "the button the game shows; without one it jumps"},
    {kAGame, kAClimb, "the button the game shows"},
    {kAGame, kAFlip, "the button the game shows"},
    {kASkill, kAJump, "the skill's sign is up"},
    {kAChase, kAJump, "the next car"},
    {kATutJump, kAFlip, "the tutorial waits for the jump"},
    {kMoveItems, kMoveSense, "held or with a button; let go quickly it is the Spider-Sense"},
    {kMoveItems, kMoveAbility, "held or with a button; let go quickly it is his ability"},
    {kMoveRecentre, kMoveAbility, "both sticks clicked, near one another: only the recentre"},
    {kMoveRecentre, kMoveSense, "both sticks clicked, near one another: only the recentre"},
    {kMoveAbility, kMoveSense, "he has an ability of his own (ability_press Off: nobody has)"},
    // ---- to come: each settled here (the report has the reasons)
    {kTrigPistol, kTrigFist, "the closed hand holds the pistol"},
    {kTrigPistol, kTrigTap, "that hand holds the pistol; the other shoots webs"},
    {kTrigPistol, kTrigSwing, "that hand holds the pistol; the other shoots webs"},
    {kTrigBoss, kTrigPistol, "the boss's sign first: the mission goes on"},
    {kTrigGliderGun, kTrigFist, "he rides: the closed hand has the guns"},
    {kTrigGliderGun, kTrigPower, "he rides: the closed hand has the guns; off the glider its own power"},
    {kTrigPistol, kTrigPower, "that hand holds the pistol; the other has its power"},
    {kTrigPower, kTrigFist, "the closed hand sends its power out"},
    {kTrigGliderGun, kTrigBomb, "the closed hand has the guns; an open one throws a bomb"},
    {kTrigFist, kTrigBomb, "open the hand to throw"},
    {kTrigBomb, kTrigWebless, "he has bombs; a rest of 1.2 s between two"},
    {kTrigBomb, kTrigStrike, "he has bombs: that hand throws one; his fists strike"},
    {kTrigPower, kTrigStrike, "his open hand's power is what he strikes with"},
    {kTrigStrike, kTrigWebless, "in a fight, or at the engage sign, a pull is a blow; else nothing"},
    {kTrigStrike, kTrigTap, "he has no webs of his own (webs_for_all gives him some)"},
    {kTrigStrike, kTrigSwing, "he has no webs of his own (webs_for_all gives him some)"},
    {kHeldTake, kHeldWrap, "he has no webs: he takes hold of the dazed one by hand"},
    {kHeldTake, kHeldPerson, "he has no webs: by hand"},
    {kTrigBomb, kTrigSwing, "the Goblin has no webs of his own (webs_for_all gives him some)"},
    {kTrigBomb, kTrigTap, "the Goblin has no webs of his own (webs_for_all gives him some)"},
    {kTrigWebless, kTrigSwing, "he has no webs of his own (webs_for_all gives him some)"},
    {kTrigWebless, kTrigTap, "he has no webs of his own (webs_for_all gives him some)"},
    {kTrigPower, kTrigWebless, "his open hand sends his power out too"},
    {kTrigSplat, kTrigTap, "wrists together and both at once; the shot is in it"},
    {kTrigSplat, kTrigLongNow, "wrists together and both at once"},
    {kHeldTie, kHeldPerson, "both hands on the same one within a second; one hand is a yank"},
    {kHeldPerson, kHeldB, "held on an enemy who is awake: the web stays on him"},
    {kHeldPerson, kHeldLong, "at an enemy; past them all it is the long web"},
    {kLandPerson, kLandHold, "whatever the line meets first"},
    {kGripPhoneSwap, kGripFist, "the palm on the phone; a finger on the glass is a tap"},
    {kGripHolster, kGripFist, "slowly at the thigh, before the hip; a fist closes before it swings"},
    {kGripBomb, kGripFist, "slowly at the bag, before the hip; a fist closes before it swings"},
    {kGripPhone, kGripHolster, "behind the hip's plane the phone, before it the pistol"},
    {kGripPhone, kGripBomb, "behind the hip's plane the phone, before it the bag"},
    {kGripPickUp, kGripFist, "closed slowly on him; fast or closed before it is a blow"},
    {kBothFlip, kBothSuperJump, "in the air the flip, on his feet the jump"},
    {kGripPickUp, kGripWall, "the nearer of the two"},
    {kGripPhoneSwap, kGripMask, "the palm on the phone he holds before his chin"},
    {kGripYank, kGripOwnWeb, "a person on the web, not a building"},
    {kGripYank, kGripFist, "his web has a person: closed after the trigger"},
    {kHandShock, kHandHeavy, "held back 0.8 s by one who has the shock: that; sooner let go, or while it rests, the heavy punch"},
    {kHandFull, kHandPunch, "the hand is full; the other one strikes"},
    {kHandBite, kHandPersonWeb, "in the hand, not on a web"},
    {kHandPersonWeb, kHandPunch, "that hand holds the line; the other one strikes"},
    {kHandZipStrike, kHandDive, "just off a zip and he is in reach: there already"},
    {kHandDive, kHandQuiet, "an enemy before him in a fight; else the air is quiet"},
    {kHandDive, kHandPunch, "in the air a blow takes him there; in the fight's own fall it is the game's"},
    {kHandZipStrike, kHandQuiet, "just off a zip with an enemy before him; else the air is quiet"},
    {kBothGlide, kBothFlip, "arms wide; the flip's hands are narrow before him"},
    {kBothCape, kBothGlide, "fists shut hold his cape; open hands down first, then wide, are the other glide (never both: one with a cape has the cape's)"},

    {kBothGuard, kBothCloak, "before the face while warned; crossed on the chest is the camouflage"},
    {kBothReach, kBothCloak, "held out; crossed on the chest is the camouflage"},
    {kBothClap, kHandPalm, "both hands meet; one shoved out ahead is a push"},
    {kBothClap, kHandPunch, "open hands that meet strike nobody by themselves"},
    {kAGliderOff, kAJump, "the jump is the way off it"},
    {kAGame, kAGliderOff, "the button the game shows"},
    {kAFlipTap, kAFlip, "two quick taps; one held on is the flip as before"},
    {kTurnSpecial, kTurnTargets, "held 0.20 s; let go sooner it is the targets"},
    {kTurnRecentre, kTurnAbility, "both sticks clicked, near one another: only the recentre"},
    {kTurnBoss, kTurnAbility, "his sign is up: the game's ask first"},
    {kTurnSign, kTurnAbility, "its sign is up: the game's ask first"},
    {kTurnSpecial, kTurnAbility, "held 0.35 s; let go sooner it is his"},
    {kTurnAbility, kTurnTargets, "the Flash's click is the slowed world: his marks come by themselves"},
    {kWalkGlider, kWalk, "he rides: the stick flies it; off it he walks"},
};

inline const char* why(Move over, Move under) {
    for (const Pair& p : kPairs) {
        if (p.over == over && p.under == under) return p.why;
    }
    return over >= 0 ? row(over).start : "";
}

// A set of moves (a bit each).
struct Set {
    static constexpr int kWords = 3;
    static_assert(kMoves <= kWords * 64, "a move past the last word would be written over what stands behind the set");  // (item 101: 131 moves, two words held 128)
    std::uint64_t bits[kWords] = {};
    void add(Move m) { if (m >= 0 && m < kMoves) bits[m >> 6] |= 1ull << (m & 63); }
    void add_if(bool on, Move m) { if (on) add(m); }
    bool has(Move m) const { return m >= 0 && m < kMoves && ((bits[m >> 6] >> (m & 63)) & 1u) != 0; }
    void join(const Set& o) { for (int i = 0; i < kWords; i++) bits[i] |= o.bits[i]; }
    bool any() const {
        for (const std::uint64_t b : bits) if (b != 0) return true;
        return false;
    }
};

// Who has the input: the first of its rows that wants it and is not only beside another; kNobody: none.
inline Move winner(Input in, const Set& want) {
    for (int m = 0; m < kMoves; m++) {
        if (kRows[m].in == in && kRows[m].kind != kBeside && want.has(static_cast<Move>(m))) return static_cast<Move>(m);
    }
    return kNobody;
}
// ... and the next one down that wanted it (the loser the log names).
inline Move second(Input in, const Set& want) {
    const Move w = winner(in, want);
    for (int m = w + 1; w >= 0 && m < kMoves && kRows[m].in == in; m++) {
        if (kRows[m].kind != kBeside && want.has(static_cast<Move>(m))) return static_cast<Move>(m);
    }
    return kNobody;
}

// ================================================================================================ 2. today's: what wants what
// What is up for one hand's trigger, as motion.cpp has it on the frame of the pull.
struct TriggerFacts {
    // of the moment (both hands)
    bool play = false, menus = false, body = false;  // body: gestures On and his head tracked
    bool gestures = false;
    bool fight = false;       // the game's fight (in.fighting)
    bool tut_fight = false;   // a tutorial step that waits for a blow, the web or a dodge
    bool taps_on = false;     // option web_taps
    bool physics = false;     // Swing style: Physics
    bool pointer = false, circles = false, mash = false, tut_card = false, photo = false, falling = false, chase = false;
    bool sign = false;        // a car's or a helicopter's
    bool taps_over = false;   // the fight's last taps
    bool engage = false, tut_jump = false;
    // of this hand
    bool phone = false, valid = true, busy = false, fist = false;
    bool power = false;       // this hand has a power it sends out (item 89b)
    bool boss = false, at_sign = false;  // it aims at the boss's sign (Electro's: anywhere), at the car or helicopter
    int aim = 0;              // web_hold.h Aim: 0 unknown, 1 at an enemy, 2 past them, 3 clear of them
    bool on_web = false, at_engage = false;
    // to come
    bool pistol = false, riding = false, splat = false;
    bool webless = false;     // he shoots no webs of his own (item 101: g_webless)
    bool line = false;        // ... but his grapple gun does (item 104: characters.txt `line = grapple`): out of a fight an open hand's trigger is that
    bool bomb = false;        // ... and his open hand throws a pumpkin bomb
};

inline Set trigger_wants(const TriggerFacts& f) {
    Set s;
    s.add_if(f.phone, kTrigPhone);
    s.add_if(f.mash, kTrigMash);
    s.add_if(f.circles, kTrigCircles);
    s.add_if(f.pointer || f.menus, kTrigScreen);
    if (!f.play || f.menus) return s;
    s.add_if(f.busy, kTrigHandBusy);
    s.add_if(f.photo, kTrigShutter);
    const bool any_pull = f.boss || f.chase || !(f.gestures && f.fist);  // (with one of those up a fist's pull counts too)
    s.add_if(f.falling && any_pull, kTrigFalling);
    s.add_if(f.boss, kTrigBoss);
    s.add_if(f.chase, kTrigChase);
    s.add_if(f.sign && f.at_sign && !(f.gestures && f.fist), kTrigSign);
    s.add_if(f.tut_card, kTrigTutCard);
    s.add_if(f.pistol, kTrigPistol);
    s.add_if(f.riding && f.fist, kTrigGliderGun);
    // one without webs: a hand that is no fist (gestures Off: any), seen or not, shoots none (a tutorial step that waits for the trigger keeps it)
    // (item 104: with a grapple gun, in a fight, at the engage sign: no line either, melee only; else as one with webs)
    const bool gun = f.line && !f.fight && !(f.engage && f.at_engage);
    const bool none = f.webless && !gun && !(f.body && f.fist) && !f.tut_fight && !f.tut_jump, open = none && f.valid;
    s.add_if(f.power && f.body && f.valid && (f.fist || (open && !f.bomb)), kTrigPower);
    s.add_if(f.body && f.fist, kTrigFist);
    s.add_if(open && f.bomb, kTrigBomb);
    s.add_if(open && f.body && !f.riding && (f.fight || (f.engage && f.at_engage)), kTrigStrike);  // (item 103)
    s.add_if(none, kTrigWebless);
    const bool taps = f.taps_on && f.body && f.fight && !f.tut_fight;  // (motion.cpp web_fight)
    if (taps) {
        s.add_if(f.splat, kTrigSplat);
        s.add_if(f.aim >= 3, kTrigLongNow);
        s.add_if(f.valid, kTrigTap);
        return s;
    }
    if (f.fight || f.tut_fight) {
        s.add_if(f.body && f.valid, kTrigFightB);
        return s;
    }
    s.add_if(f.taps_over, kTrigTapsOver);
    s.add_if(f.physics && f.on_web, kTrigTakeWeb);
    s.add_if(f.engage && f.at_engage, kTrigEngage);
    s.add_if(f.tut_jump, kTrigTutJump);
    s.add(kTrigSwing);
    return s;
}
inline Move trigger_owner(const TriggerFacts& f) { return winner(kTrigger, trigger_wants(f)); }

// A trigger still down kTapFor after a tap in a fight.
struct HeldFacts {
    int aim = 0;           // web_hold.h Aim, now
    bool stunned = false;  // the shot's enemy waits for the seal
    // to come
    bool person = false;   // people_yank On, and the one it points at may be taken
    bool tie = false;      // TieStart
    bool webless = false;  // he has no webs (item 103)
};
inline Set held_wants(const HeldFacts& f) {
    Set s;
    if (f.webless) return s.add(kHeldTake), s;
    s.add_if(f.stunned && f.aim < 2, kHeldWrap);
    s.add_if(f.tie, kHeldTie);
    s.add_if(f.person && f.aim < 2, kHeldPerson);
    s.add_if(f.aim >= 2, kHeldLong);
    s.add(kHeldB);
    return s;
}

// A grip closing: each flag is that move's own test (the file its row names), without a look at the others.
struct GripFacts {
    bool play = false, fight = false;
    bool phone_out = false;      // this hand holds it already
    bool at_phone = false;       // behind the hip and free for it (phone_frame's tests)
    bool at_hip = false;         // behind the hip at all (behind_hip): no new hold on a wall there
    bool wall = false;           // latch_step's: on it or near it, calm
    bool on_wall = false;        // ... the hand touches it, or he climbs: the mask waits (only near it: a hand at the chin is the mask's)
    float wall_far = 1e9f, person_far = 1e9f;  // m from the palm (to come: the nearer of the two)
    bool other_web = false, own_web = false;   // the other hand's within reach; its own holds (trigger first)
    bool mask = false;           // mask_gesture.h's places, slow
    // to come
    bool swap = false, twice = false, waist = false, holster = false, bomb = false, person = false;
    bool web_on_person = false;
};
inline Set grip_wants(const GripFacts& f) {
    Set s;
    if (!f.play) return s;
    const bool mask = !f.fight && f.mask && !f.on_wall && !f.own_web && !f.other_web;
    s.add_if(!f.fight && f.at_phone && !f.own_web && !f.other_web && !f.phone_out, kGripPhone);
    s.add_if(!f.fight && f.swap, kGripPhoneSwap);
    s.add_if(!f.fight && f.twice, kGripPhoneTwice);
    s.add_if(!f.fight && f.waist, kGripPhoneWaist);
    s.add_if(f.holster && !f.own_web, kGripHolster);
    s.add_if(f.bomb && !f.own_web, kGripBomb);
    s.add_if(f.person && f.person_far <= f.wall_far, kGripPickUp);
    s.add_if(!f.fight && f.wall && !f.at_hip && !mask && !f.own_web && !f.other_web, kGripWall);
    s.add_if(!f.fight && f.other_web, kGripOtherWeb);
    s.add_if(f.web_on_person, kGripYank);
    s.add_if(!f.fight && f.own_web, kGripOwnWeb);
    s.add_if(mask, kGripMask);
    s.add(kGripFist);
    return s;
}

// A blow's end, or a push: one hand's movement that motion.cpp has counted.
struct HandFacts {
    bool phone = false, full = false, web = false, quiet = false;
    bool swept = false, mash = false, finisher = false;  // the arrow's way; the mash; its sign is up and the blow fits (or waits)
    bool warned = false;    // toward him who is about to strike
    bool blow = false;      // a fist's stroke that counts
    bool dive = false;      // ... out of the air at the one he looks at
    bool ground = false;    // ... straight down at one who lies before him
    bool push = false;      // an open hand's shove that counts
    bool block = false;     // ... or any hand's toward a warned attacker
    // to come
    bool bite = false, person_web = false, zip_strike = false;
};
inline Set hand_wants(const HandFacts& f) {
    Set s;
    s.add_if(f.swept, kHandSwept);
    s.add_if(f.phone, kHandPhone);
    s.add_if(f.full, kHandFull);
    s.add_if(f.bite, kHandBite);
    s.add_if(f.person_web, kHandPersonWeb);
    s.add_if(f.web && !f.mash, kHandWeb);
    s.add_if(f.zip_strike, kHandZipStrike);
    s.add_if(f.blow && f.dive, kHandDive);
    s.add_if(f.quiet && !f.mash, kHandQuiet);
    s.add_if(f.mash, kHandMash);
    s.add_if(f.finisher && f.blow, kHandFinisher);
    s.add_if(f.warned && f.blow, kHandCounter);
    s.add_if(f.blow && f.ground, kHandGround);
    s.add_if(f.blow, kHandPunch);
    s.add_if(f.block, kHandBlock);
    s.add_if(f.push, kHandPalm);
    return s;
}

// A pressed.
struct AFacts {
    bool play = false, menus = false, air = false, climbing = false;
    bool phone = false, spent = false;  // m_a_scene, m_a_same
    bool prompt = false;                // the game takes A: its buttons, a card, the photo, the shoot bar, an item
    bool skill = false, chase = false, circles = false, tut_jump = false;
    // to come
    bool riding = false, second_tap = false;
};
inline Set a_wants(const AFacts& f) {
    Set s;
    s.add_if(f.phone, kAPhone);
    s.add_if(f.spent, kASpent);
    s.add_if(f.prompt || f.menus || !f.play, kAGame);
    if (!f.play || f.menus) return s;
    s.add_if(f.skill, kASkill);
    s.add_if(f.chase && !f.circles, kAChase);
    s.add_if(f.riding, kAGliderOff);
    s.add_if(f.climbing, kAClimb);
    s.add_if(!f.air, kAJump);
    s.add_if(f.tut_jump, kATutJump);
    s.add_if(f.air && f.second_tap, kAFlipTap);
    s.add_if(f.air, kAFlip);
    return s;
}

// The two sticks' clicks: what is up for each as it goes down. (How long it stays down tells the held one from the short one.)
struct ClickFacts {
    bool play = false, menus = false, both = false;  // both: the other stick's click with it
    bool ability = false;    // he has an ability of his own, ability_press On (vr/ability.h)
    bool sense = false;      // the Spider-Sense with the click
    bool boss = false, sign = false;  // the boss's sign; a car's, a helicopter's
    bool second = false;     // his other ability is on the turning stick (the Flash's time)
    bool targets = false;    // (to come)
};
inline Set click_wants(const ClickFacts& f) {
    Set s;
    s.add_if(f.both, kMoveRecentre), s.add_if(f.both, kTurnRecentre);
    if (!f.play || f.menus) return s;
    s.add_if(f.ability, kMoveAbility);
    s.add_if(f.sense, kMoveSense);
    s.add_if(f.boss, kTurnBoss);
    s.add_if(f.sign, kTurnSign);
    s.add_if(f.second, kTurnAbility);
    s.add_if(f.targets, kTurnTargets);
    return s;
}

// ================================================================================================ 3. the starts of the moves to come
// Each is the whole question "has he begun it?", asked once a frame with his hands as they are. `step` returns true on the frame it
// begins. The options are the caller's (Off: do not call; then nothing of it is in play).

// A point from his neck, turned with his chest: m to his right, up, ahead.
struct Place {
    float side = 0, up = 0, ahead = 0;
};
// `yaw`: his chest's in the room (tasm2vr.cpp g_chest.yaw; the head's where that is not known). `neck`: quest::neck_of(head).
inline Place place_of(const quest::Vec3& p, const quest::Vec3& neck, float yaw) {
    const float dx = p.x - neck.x, dz = p.z - neck.z, sn = std::sin(yaw), cs = std::cos(yaw);
    return Place{dx * cs - dz * sn, p.y - neck.y, -dx * sn - dz * cs};
}
inline float apart(const Place& a, const Place& b) {
    const float x = a.side - b.side, y = a.up - b.up, z = a.ahead - b.ahead;
    return std::sqrt(x * x + y * y + z * z);
}

constexpr float kGripOpen = 0.35f, kGripShut = 0.55f;  // a grip that lies easy; one that closes
constexpr float kTrigEasy = 0.30f, kTrigPull = 0.55f;  // a trigger let be; one pulled

struct HandNow {
    bool valid = false;
    bool free = false;    // nothing in it: no web, wall, mask, phone, person, pistol, bomb (what holds it is the row above)
    Place at;             // its grip pose (place_of)
    Place way;            // its velocity against the neck, the same axes, m/s
    float speed = 0;      // ... how fast
    float grip = 0, trigger = 0;
    float palm_out = 0;   // the palm's way along his chest's forward: 1 away from him, -1 toward him
    float point_up = 0;   // the aim's up part: 1 straight up, -1 straight down
    bool easy() const { return valid && free && grip <= kGripOpen && trigger <= kTrigEasy; }
};

struct BodyNow {
    double now = 0;
    float dt = 0.014f;
    HandNow hand[2];         // 0 left, 1 right (his real ones, whatever Left-handed says)
    bool feet = false;       // the game's: he stands or walks (tasm2vr.cpp g_body_state)
    bool air = false;        // he falls or jumps: no web, no wall, no glider
    bool fight = false;      // the game's fight, or a warning up
    bool sign = false;       // the game shows a button, a card, circles, an arrow (they come first)
    float bent = 0;          // m his neck is below where it is as he stands (0.. ; seated: 0): Knees, set by glide_play.inl claims_body
    bool seated = false;     // no knees to bend: the super jump asks for more of the arms (VR setup: seated, or Knees finds that he sits)
    float wall = 1e9f;       // m from the nearer hand to a wall
};

// How far his knees are bent (item 79): his neck under where it is as he stands. That is learned as he plays, whatever the VR setup
// says: up at once (0.25 s: somebody taller wears it now), down when he has stayed lower for 4 s without moving (somebody smaller, or he
// sat down). He SITS when that is far under his measured standing height, or no standing height at all: then no bend is asked of him.
struct Knees {
    static constexpr double kUpFor = 0.25, kDownFor = 4.0;  // s
    static constexpr float kSame = 0.03f, kStill = 0.07f;   // m: about the same height; as much as he moves while he stays there
    static constexpr float kSits = 0.25f;                   // m under the measured standing height
    static constexpr float kSitsLow = 1.08f;                // m of his neck over the floor, no height measured
    double over_since = -1, under_since = -1;
    float top = NAN, over_low = 0, under_low = 0, under_high = 0;
    bool floor_was = false, sits = false;
    // `neck`: its height, m over the floor (`floor`: known) or in the headset's own space. `stands`: where it is as he stands, by the VR
    // setup (over the floor; NAN: not measured). The answer: m his knees are bent.
    float step(float neck, bool floor, float stands, double now) {
        if (!std::isfinite(neck)) return 0;
        if (floor != floor_was || !std::isfinite(top)) {
            floor_was = floor, over_since = under_since = -1;
            top = floor && std::isfinite(stands) ? stands : neck;
        }
        if (neck > top + kSame) {
            over_low = over_since < 0 ? neck : std::fmin(over_low, neck);
            if (over_since < 0) over_since = now;
            if (now - over_since >= kUpFor) top = over_low, over_since = -1;
        } else {
            over_since = -1;
        }
        if (neck < top - kSame) {
            if (under_since < 0) under_since = now, under_low = under_high = neck;
            under_low = std::fmin(under_low, neck), under_high = std::fmax(under_high, neck);
            if (under_high - under_low > kStill) under_since = now, under_low = under_high = neck;
            if (now - under_since >= kDownFor) top = under_high, under_since = -1;
        } else {
            under_since = -1;
        }
        sits = floor && (std::isfinite(stands) ? top < stands - kSits : top < kSitsLow);
        return std::fmax(0.0f, top - neck);
    }
};

// ---- the super jump (G5): on his feet outside a fight, knees bent a little, open hands low and still for a moment, then both thrown up.
// Fists are uppercuts; a duck alone is nothing outside a fight; arms raised without the bend are nothing; one hand is a greeting.
struct SuperJump {
    static constexpr float kLow = -0.42f;     // m: both hands at least this far under the neck (at the thighs; seated: in the lap)
    static constexpr float kStill = 0.9f;     // m/s: as they wait there
    static constexpr double kLowFor = 0.20;   // s there
    static constexpr float kBent = 0.08f;     // m: the neck this far down (seated: not asked)
    static constexpr float kUp = 2.0f, kUpSeated = 2.6f;  // m/s up, each hand, at its fastest
    static constexpr float kRise = 0.40f;     // m up from the lowest, each hand
    static constexpr float kNotWide = 0.45f;  // m from his middle at most as they get there (arms flung out wide are no jump)
    static constexpr double kWithin = 0.50;   // s from leaving the low place to there
    static constexpr double kTogether = 0.12; // s between the two hands' fastest moments
    double low_since = -1, ready_at = -10, fast_at[2] = {-10, -10};
    float from[2] = {0, 0};
    bool bent = false;
    void clear() { low_since = -1, ready_at = fast_at[0] = fast_at[1] = -10; }
    bool step(const BodyNow& b) {
        if (!b.feet || b.fight || b.sign || !b.hand[0].easy() || !b.hand[1].easy()) return clear(), false;
        const HandNow &l = b.hand[0], &r = b.hand[1];
        if (l.at.up <= kLow && r.at.up <= kLow && std::fabs(l.way.up) <= kStill && std::fabs(r.way.up) <= kStill) {
            if (low_since < 0) low_since = b.now, bent = false;
            bent = bent || b.seated || b.bent >= kBent;
            if (bent && b.now - low_since >= kLowFor) {
                ready_at = b.now;
                from[0] = l.at.up, from[1] = r.at.up;
            }
            return false;
        }
        low_since = -1;
        if (b.now - ready_at > kWithin) return false;
        const float need = b.seated ? kUpSeated : kUp;
        for (int h = 0; h < 2; h++) if (b.hand[h].way.up >= need) fast_at[h] = b.now;
        if (std::fabs(fast_at[0] - fast_at[1]) > kTogether || l.at.up - from[0] < kRise || r.at.up - from[1] < kRise) return false;
        if (fast_at[0] < ready_at || fast_at[1] < ready_at) return false;
        if (std::fabs(l.at.side) > kNotWide || std::fabs(r.at.side) > kNotWide) return false;
        clear();
        return true;
    }
};

// ---- the camouflage (G6): the wrists crossed on the chest, open and still. The block's place (combat_moves.h Guard) ends 20 cm under
// the neck and wants a warning; the reach's begins 42 cm ahead: this one lies between them, and only crossed hands are it.
struct Cloak {
    static constexpr float kCrossed = 0.05f;   // m: the left hand this far to the RIGHT of the right one
    static constexpr float kHigh = -0.22f, kLow = -0.50f;    // m from the neck
    static constexpr float kNear = 0.06f, kFar = 0.40f;      // m ahead of it
    static constexpr float kApart = 0.35f, kMiddle = 0.20f;  // m between them; their middle from his own
    static constexpr float kStill = 0.5f;      // m/s
    static constexpr double kFor = 0.35;       // s
    static constexpr double kAgain = 0.40;     // s uncrossed before it counts again
    double since = -1, gone = -10;
    bool armed = true;
    static bool pose(const BodyNow& b) {
        const HandNow &l = b.hand[0], &r = b.hand[1];
        if (!l.easy() || !r.easy() || l.speed > kStill || r.speed > kStill) return false;
        const auto in = [](const Place& p) { return p.up <= kHigh && p.up >= kLow && p.ahead >= kNear && p.ahead <= kFar; };
        return in(l.at) && in(r.at) && l.at.side - r.at.side >= kCrossed && apart(l.at, r.at) <= kApart &&
               std::fabs(l.at.side + r.at.side) * 0.5f <= kMiddle;
    }
    bool step(const BodyNow& b, bool warned) {  // `warned`: a blow is on its way: the block comes first
        if (warned || b.sign || !pose(b)) {
            if (since >= 0 || gone < 0) gone = b.now;
            since = -1;
            if (b.now - gone >= kAgain) armed = true;
            return false;
        }
        if (since < 0) since = b.now;
        if (!armed || b.now - since < kFor) return false;
        armed = false;
        return true;
    }
};

// ---- the thunderclap (item 89b; what it does: powers_mix.h kClap*): both hands open and empty, well apart, then clapped together hard
// before him. `no` tells what a clap missed that was nearly one, once for each.
struct ClapStart {
    static constexpr float kApart = 0.45f;     // m between them first ...
    static constexpr float kMeets = 0.16f;     // ... and as they meet
    static constexpr double kWithin = 0.35;    // s from the one to the other
    static constexpr float kFast = 2.6f;       // m/s they come together at (the fastest of it)
    static constexpr float kNear = 0.10f, kHigh = 0.30f, kLow = -0.60f;  // m: their middle: this far before his neck at least, not over it, not under his belt
    static constexpr float kNearly = 0.26f, kNearlyFast = 1.6f;          // a clap that was meant: as near, as fast
    static constexpr float kStops = 0.9f;      // m/s: met, they stop (arms that go on across each other are the camouflage, a guard)
    static constexpr double kStopsIn = 0.10;   // s
    double left_at = -10, met_at = -1;         // when they were last that far apart; when they met
    float was = -1, peak = 0, took = 0;
    const char* no = nullptr;
    float by = 0, least = 9;
    bool step(const BodyNow& b) {
        no = nullptr;
        const HandNow &l = b.hand[0], &r = b.hand[1];
        const float gap = apart(l.at, r.at), dt = std::fmax(b.dt, 1e-3f);
        if (b.sign || !l.easy() || !r.easy() || !std::isfinite(gap)) return was = -1, left_at = -10, met_at = -1, false;
        const float closing = was >= 0 ? (was - gap) / dt : 0.0f;
        was = gap;
        if (met_at >= 0) {
            const float x = l.way.side - r.way.side, y = l.way.up - r.way.up, z = l.way.ahead - r.way.ahead;
            const bool across = l.at.side - r.at.side > 0.03f;
            if (!across && gap <= kMeets + 0.05f && std::sqrt(x * x + y * y + z * z) <= kStops) return met_at = -1, true;
            if (across || b.now - met_at > kStopsIn || gap > kMeets + 0.05f) met_at = -1, no = across ? "the arms went on across each other, m" : "the hands did not stop as they met, m apart", by = gap;
            return false;
        }
        if (gap >= kApart) return left_at = b.now, peak = 0, least = gap, false;
        if (left_at < 0) return false;         // (not since they were apart; done with)
        if (closing < 40) peak = std::fmax(peak, closing);
        least = std::fmin(least, gap);
        took = static_cast<float>(b.now - left_at);
        const float ahead = 0.5f * (l.at.ahead + r.at.ahead), up = 0.5f * (l.at.up + r.at.up);
        if (gap <= kMeets) {
            left_at = -10;
            if (took > kWithin || peak < kFast) {
                if (peak >= kNearlyFast) no = took > kWithin ? "the hands took too long, s" : "the hands came too slowly, m/s", by = took > kWithin ? took : peak;
                return false;
            }
            if (ahead < kNear || up > kHigh || up < kLow) return no = "not before his chest, m ahead", by = ahead, false;
            met_at = b.now;
            return false;
        }
        if (took > kWithin + 0.15 || gap > least + 0.06f) {  // (they never met)
            if (least <= kNearly && peak >= kFast) no = "the hands stayed apart, m", by = least;
            left_at = -10;
        }
        return false;
    }
};

// ---- the flight (item 89b; flight.h flies it): in the air, both fists out, ahead or up, still for a moment. Down to his fists alone:
// an open hand has its web, one fist by itself its blow or its power.
struct FlyStart {
    static constexpr float kOut = 0.45f;       // m from the neck, each
    static constexpr float kStill = 1.1f;      // m/s
    static constexpr float kLowest = -0.22f;   // m: not lower than this
    static constexpr double kFor = 0.35;       // s
    static constexpr float kOpenLow = -0.33f;  // m: both open hands under this ...
    static constexpr double kOffFor = 0.50;    // ... s: he lets himself go
    static constexpr float kWallNear = 0.45f;
    double since = -1, broke = -10, low = -1;
    bool armed = true;
    static float far(const Place& p) { return std::sqrt(p.side * p.side + p.up * p.up + p.ahead * p.ahead); }
    static bool fist_out(const HandNow& k, float out) {
        return k.valid && k.free && k.grip >= kGripShut && k.trigger <= kTrigEasy && far(k.at) >= out && k.at.up >= kLowest && (k.at.up > 0.15f || k.at.ahead > 0.25f);
    }
    bool step(const BodyNow& b) {
        const bool out = fist_out(b.hand[0], kOut) && fist_out(b.hand[1], kOut);
        if (!out) {
            if (since >= 0 || broke < 0) broke = b.now;
            since = -1, armed = armed || b.now - broke > 0.2;
            return false;
        }
        if (!b.air || b.sign || b.wall < kWallNear || b.hand[0].speed > kStill || b.hand[1].speed > kStill) return since = -1, false;
        if (since < 0) since = b.now;
        if (!armed || b.now - since < kFor) return false;
        return armed = false, true;
    }
    // Above 0: both fists were held out in the air as long as it takes, not far enough: how far the nearer one was (told once each time).
    bool told = false;
    double short_since = -1;
    float nearly(const BodyNow& b) {
        const HandNow &l = b.hand[0], &r = b.hand[1];
        const float n = std::fmin(far(l.at), far(r.at));
        const bool is = b.air && !b.sign && !b.fight && n < kOut && fist_out(l, kOut - 0.13f) && fist_out(r, kOut - 0.13f) && l.speed <= kStill && r.speed <= kStill;
        if (!is) return short_since = -1, told = false, 0.0f;
        if (short_since < 0) short_since = b.now;
        if (told || b.now - short_since < kFor) return 0;
        return told = true, n;
    }
    bool lets_go(const BodyNow& b) {           // while he flies
        const HandNow &l = b.hand[0], &r = b.hand[1];
        if (!(l.easy() && r.easy() && l.at.up < kOpenLow && r.at.up < kOpenLow)) return low = -1, false;
        if (low < 0) low = b.now;
        return b.now - low >= kOffFor;
    }
};

// ---- the glide (M1, option Off): in the air, open empty hands down at his sides for a moment, then both out wide at the shoulders.
// Hands that were wide as he fell never start it (they were not down first); at a wall it is the push off or a hold.
struct GlideStart {
    static constexpr float kDown = -0.35f;         // m: both at least this far under the neck ...
    static constexpr float kAtSides = 0.45f;       // ... no wider than this from his middle ...
    static constexpr double kDownFor = 0.12;       // ... s
    static constexpr double kWithin = 1.0;         // s from there to wide
    static constexpr float kWide = 0.52f;          // m from his middle, each on its own side (times his reach / 0.70)
    static constexpr float kWideHigh = 0.25f, kWideLow = -0.28f;  // m from the neck: shoulder height
    static constexpr double kWideFor = 0.08;       // s
    static constexpr float kWallNear = 0.50f;      // m: nearer to a wall than this it does not begin
    double down_since = -1, down_at = -10, wide_since = -1;
    void clear() { down_since = wide_since = -1, down_at = -10; }
    static bool wide(const BodyNow& b, float reach) {
        const float w = kWide * std::fmin(1.15f, std::fmax(0.80f, reach / 0.70f));
        const auto high = [](const Place& p) { return p.up <= kWideHigh && p.up >= kWideLow; };
        return b.hand[0].at.side <= -w && b.hand[1].at.side >= w && high(b.hand[0].at) && high(b.hand[1].at);
    }
    bool step(const BodyNow& b, float reach = 0.70f) {  // `reach`: his arm's, from the setup
        if (!b.air || b.fight || b.sign || !b.hand[0].easy() || !b.hand[1].easy()) return clear(), false;
        const Place &l = b.hand[0].at, &r = b.hand[1].at;
        if (l.up <= kDown && r.up <= kDown && std::fabs(l.side) <= kAtSides && std::fabs(r.side) <= kAtSides) {
            if (down_since < 0) down_since = b.now;
            if (b.now - down_since >= kDownFor) down_at = b.now;
            wide_since = -1;
            return false;
        }
        down_since = -1;
        if (!wide(b, reach) || b.now - down_at > kWithin || b.wall < kWallNear) return wide_since = -1, false;
        if (wide_since < 0) wide_since = b.now;
        if (b.now - wide_since < kWideFor) return false;
        clear();
        return true;
    }
    // ... and it goes on while both stay out: narrower than this, a closed grip or a pulled trigger ends it (that web flies at once).
    static bool goes_on(const BodyNow& b) {
        return b.air && b.hand[0].easy() && b.hand[1].easy() && b.hand[1].at.side - b.hand[0].at.side >= 0.60f;
    }
};

// ---- the cape's glide (item 104, one with a cape and a grapple gun): in the air, both arms out wide with both fists shut: they hold its
// edges. Fists first or arms first is the same. It goes on for as long as he holds it so: a fist opened, a trigger (its grapple flies), the
// arms brought in: he lets it go. Held on through a landing or a swing it is there again as he falls.
struct CapeStart {
    static constexpr float kWide = 0.46f;                  // m from his middle, each on its own side (times his reach / 0.70)
    static constexpr float kHigh = 0.34f, kLow = -0.36f;   // m from the neck: about shoulder height
    static constexpr double kFor = 0.07;                   // s held so
    static constexpr double kFalls = 0.18;                 // s off the ground: a jump that only begins is no fall
    static constexpr float kWallNear = 0.45f;              // m: nearer to a wall than this a fist is there to hold it
    static constexpr float kFast = 3.5f;                   // m/s: a fist thrown out sideways holds nothing yet
    static constexpr float kApart = 0.55f;                 // m between the fists: narrower than this his arms are folded
    static constexpr double kLost = 0.60;                  // s a hand may be out of the cameras' sight (arms wide and back: it happens)
    static constexpr double kWallRest = 0.60;              // s after a wall folded it
    enum No : int { kNoFight = 1, kNoSign = 2, kNoWall = 4, kNoFist = 8, kNoTrigger = 16, kNoHigh = 32, kNoWide = 64, kNoFall = 128, kNoHand = 256, kNoFast = 512, kNoRest = 1024 };
    double since = -1, air_since = -1, lost_since[2] = {-1, -1}, rest_until = -1;
    void clear() { since = air_since = -1, lost_since[0] = lost_since[1] = -1; }
    static float width(float reach) { return kWide * std::fmin(1.15f, std::fmax(0.80f, reach / 0.70f)); }
    // What of it is missing now (0: all there). `air_for`: s he falls already.
    static int no(const BodyNow& b, float reach, double air_for) {
        const HandNow &l = b.hand[0], &r = b.hand[1];
        const float w = width(reach);
        int n = (b.fight ? kNoFight : 0) | (b.sign ? kNoSign : 0) | (b.wall < kWallNear ? kNoWall : 0) | (!b.air || air_for < kFalls ? kNoFall : 0);
        if (!l.valid || !r.valid || !l.free || !r.free) n |= kNoHand;
        if (l.grip < kGripShut || r.grip < kGripShut) n |= kNoFist;
        if (l.trigger > kTrigEasy || r.trigger > kTrigEasy) n |= kNoTrigger;
        if (std::fmax(l.at.up, r.at.up) > kHigh || std::fmin(l.at.up, r.at.up) < kLow) n |= kNoHigh;
        if (l.at.side > -w || r.at.side < w) n |= kNoWide;
        if (l.speed > kFast || r.speed > kFast) n |= kNoFast;
        return n;
    }
    bool step(const BodyNow& b, float reach = 0.70f) {
        if (!b.air) air_since = -1;
        else if (air_since < 0) air_since = b.now;
        lost_since[0] = lost_since[1] = -1;
        if (no(b, reach, air_since < 0 ? 0.0 : b.now - air_since) != 0 || b.now < rest_until) return since = -1, false;
        if (since < 0) since = b.now;
        return b.now - since >= kFor;
    }
    // While he glides: 0 it goes on, else why he let go of it: 1, 2 the left, the right fist opened, 3, 4 its trigger, 5 his arms are in,
    // 6 a hand lost from sight for too long, 7 a hand is wanted for something else.
    int lets_go(const BodyNow& b) {
        bool seen = true;
        for (int h = 0; h < 2; h++) {
            const HandNow& k = b.hand[h];
            if (!k.valid) {
                seen = false;
                if (lost_since[h] < 0) lost_since[h] = b.now;
                if (b.now - lost_since[h] > kLost) return 6;
            } else {
                lost_since[h] = -1;
            }
            if (k.trigger > kTrigEasy) return 3 + h;
            if (k.grip < kGripOpen) return 1 + h;
            if (k.valid && !k.free) return 7;
        }
        return seen && b.hand[1].at.side - b.hand[0].at.side < kApart ? 5 : 0;
    }
    static const char* why(int w) {
        constexpr const char* kSaid[] = {"", "his left fist opened", "his right fist opened", "his left trigger: the grapple", "his right trigger: the grapple", "his arms are in", "a hand was lost from sight", "a hand is wanted for something else"};
        return kSaid[w >= 0 && w < 8 ? w : 0];
    }
};

// ---- the two-hand flip (M4, option Off): in the air, open empty hands NARROW before him: swept down from the eyes: front (1); raised
// from the waist: back (2). The glide's are wide, the zip's hold webs.
struct HandFlip {
    static constexpr float kNarrow = 0.27f;                 // m from his middle, each
    static constexpr float kAhead = 0.15f;                  // m ahead of the neck at least, all the way
    static constexpr float kTop = 0.0f, kBottom = -0.35f;   // m from the neck: from the one to the other
    static constexpr float kFast = 1.8f;                    // m/s, each hand, somewhere on the way
    static constexpr double kWithin = 0.45, kRest = 0.8;    // s
    double top_at = -10, bottom_at = -10, last = -10;
    bool fast[2] = {false, false};
    int step(const BodyNow& b) {
        const auto ok = [&](const HandNow& h) { return h.easy() && std::fabs(h.at.side) <= kNarrow && h.at.ahead >= kAhead; };
        if (!b.air || b.fight || b.sign || !ok(b.hand[0]) || !ok(b.hand[1])) return top_at = bottom_at = -10, fast[0] = fast[1] = false, 0;
        const float l = b.hand[0].at.up, r = b.hand[1].at.up;
        for (int h = 0; h < 2; h++) fast[h] = fast[h] || std::fabs(b.hand[h].way.up) >= kFast;
        const bool top = l >= kTop && r >= kTop, bottom = l <= kBottom && r <= kBottom, both = fast[0] && fast[1];
        int flip = 0;
        if (bottom && b.now - top_at <= kWithin && both && b.now - last > kRest) flip = 1;
        if (top && b.now - bottom_at <= kWithin && both && b.now - last > kRest) flip = 2;
        if (top || bottom) {
            (top ? top_at : bottom_at) = b.now;
            fast[0] = fast[1] = false;
        }
        if (flip != 0) last = b.now, top_at = bottom_at = -10;
        return flip;
    }
};

// ---- a splat (G3): in a fight, both open wrists together out ahead, both triggers pulled at once. The first pull of hands held so
// waits kWait for the second (else it is the tap it was, given then); hands apart never wait.
struct SplatStart {
    static constexpr float kTogether = 0.18f;  // m between the hands
    static constexpr float kAhead = 0.35f;     // m ahead of the neck, each
    static constexpr double kWait = 0.10;      // s between the two pulls
    static constexpr double kRest = 0.75;      // s to the next (then two pulls are two taps)
    double first_at = -10, last = -10;
    int first = -1;
    enum Answer : int { kNo = 0, kWaits = 1, kSplat = 2, kWasTap = 3 };  // (kWasTap: hand `first`'s tap is due now)
    static bool pose(const BodyNow& b) {
        return b.hand[0].valid && b.hand[1].valid && b.hand[0].free && b.hand[1].free && b.hand[0].grip <= kGripOpen && b.hand[1].grip <= kGripOpen &&
               b.hand[0].at.ahead >= kAhead && b.hand[1].at.ahead >= kAhead && apart(b.hand[0].at, b.hand[1].at) <= kTogether;
    }
    // `pulled`: that trigger's fresh pull this frame (motion.cpp tapped[h], a web tap otherwise).
    Answer step(const BodyNow& b, const bool pulled[2]) {
        if (first >= 0) {
            if (pulled[1 - first] && b.now - first_at <= kWait) return first = -1, last = b.now, kSplat;
            if (b.now - first_at > kWait || !pose(b)) return kWasTap;  // (the caller gives hand `first`'s tap and calls taken())
            return kWaits;
        }
        if (b.now - last < kRest || !pose(b)) return kNo;
        if (pulled[0] && pulled[1]) return last = b.now, kSplat;
        if (!pulled[0] && !pulled[1]) return kNo;
        first = pulled[0] ? 0 : 1;
        first_at = b.now;
        return kWaits;
    }
    void taken() { first = -1; }
};

// ---- a tie (G2): both triggers HELD past a tap (kTapFor) on the same enemy, the second begun within a second of the first.
struct TieStart {
    static constexpr double kBetween = 1.0;  // s
    // `who[h]`: the enemy that hand's web is on now (held past a tap; 0 none), `since[h]`: when its trigger was pulled.
    static bool now_tied(const std::uintptr_t who[2], const double since[2]) {
        return who[0] != 0 && who[0] == who[1] && std::fabs(since[0] - since[1]) <= kBetween;
    }
};

// ---- a person on his web (G1, item 65). In a fight: held past a tap at an enemy who is awake. Outside one: his web's line meets a
// living person before a building. Then that hand's grip, closed AFTER the web took hold, holds him fast, and a pull brings him.
struct PersonPull {
    static constexpr float kPull = 1.1f, kTravel = 0.12f;  // m/s back along the line, m: as a swing's own pull (motion.h kWebPull*)
    static constexpr double kGripLate = 0.10;              // s: a grip closed this long before the hold still counts (swing_physics.h kLookGripSlack)
    float travel = 0;
    static bool holds(double grip_at, double hold_at, float grip) { return grip >= kGripShut && grip_at >= hold_at - kGripLate; }
    // `back`: the hand's speed back along the line, away from him. True on the frame the pull is made; its speed is the caller's.
    bool step(bool held_fast, float back, float dt) {
        if (!held_fast || back < 0.5f) return travel = 0, false;
        if (back >= kPull) travel += back * dt;
        if (travel < kTravel) return false;
        travel = 0;
        return true;
    }
};

// ---- picking someone up (G7, item 73): an empty hand's grip closing slowly ON him. Thrown or closed before: a fist.
struct PickUp {
    static constexpr float kOn = 0.12f;      // m from the palm to his body
    static constexpr float kSlow = 1.0f;     // m/s of the hand against him
    static bool starts(const HandNow& h, bool closes_now, float to_body, float to_wall, bool behind_hip) {
        return h.valid && h.free && closes_now && h.trigger <= kTrigEasy && h.speed <= kSlow && to_body <= kOn && to_body <= to_wall && !behind_hip;
    }
};
// ... the bite: the hand that holds him at the mouth. Once until it has been away.
struct BiteStart {
    static constexpr float kAt = 0.16f, kAway = 0.24f;  // m from the mouth (6.5 cm under the eyes, 9 cm before them) to the nearest of him
    bool armed = true;
    bool step(bool holds, float to_mouth) {
        if (!holds || to_mouth > kAway) armed = true;
        if (!holds || !armed || to_mouth > kAt) return false;
        armed = false;
        return true;
    }
};

// ---- the pistol at the thigh (item 78), a bomb from the bag (item 80): an empty hand's grip closing slowly there, BEFORE the hip's
// plane (behind it is the phone: tasm2vr.cpp behind_hip, 5 cm; the two never meet). `side`: +1 his right, -1 his left.
struct HolsterGrip {
    static constexpr float kSide = 0.22f, kWide = 0.11f;       // m from his middle; round it
    static constexpr float kTop = -0.46f, kEnd = -0.92f;       // m from the neck: the belt; the fingertips of a hanging arm
    static constexpr float kBack = -0.02f, kFront = 0.36f;     // m ahead of the neck's line (seated the thigh goes forward)
    static constexpr float kSlow = 1.0f;                       // m/s: a fist that swings past is none
    static bool in(const Place& p, float side) {
        return std::fabs(p.side - side * kSide) <= kWide && p.up <= kTop && p.up >= kEnd && p.ahead >= kBack && p.ahead <= kFront;
    }
    // `behind_hip`: tasm2vr.cpp's own answer for that hand, false in a fight (no phone there: the whole thigh is the pistol's). Its plane
    // is 5 cm behind the EYES, that is 10 cm AHEAD of the neck: outside a fight the pistol is drawn from the thigh's front, 0.10 to 0.36 m
    // ahead. Show the holster there.
    static bool starts(const HandNow& h, bool closes_now, float side, bool behind_hip) {
        return h.valid && h.free && closes_now && h.trigger <= kTrigEasy && h.speed <= kSlow && !behind_hip && in(h.at, side);
    }
};

// ---- the glider (item 80; it comes and goes by his ability press, item 101):
// its boost: the turn stick pushed up, clearly more up than aside (turning goes on). In first person up does nothing today.
inline bool boost_push(bool was, float x, float y) { return y > (was ? 0.45f : 0.75f) && std::fabs(x) <= y * 0.8f; }

// ---- the zip strike (G4): in the air outside a fight, within 1.35 s of a zip, that hand's web gone: a fist's stroke as a punch's
// (motion.h kPunchTravel, punch_speed) with an enemy before him. A punch there does nothing today.
struct ZipStrike {
    static constexpr double kAfter = 1.35;                  // s
    static constexpr float kEnemy = 3.0f;                   // m to him
    static constexpr float kSpeed = 2.0f, kTravel = 0.15f;  // m/s, m
    float travel[2] = {0, 0};
    // `out`: the fist's speed away from the neck.
    bool step(int h, const BodyNow& b, double zip_at, float enemy, bool fist, float out) {
        const HandNow& k = b.hand[h];
        if (!b.air || b.fight || b.sign || !k.valid || !k.free || !fist || b.now - zip_at > kAfter || out < kSpeed) return travel[h] = 0, false;
        travel[h] += out * b.dt;
        if (travel[h] < kTravel || enemy > kEnemy) return false;
        travel[h] = -10;  // (once a stroke)
        return true;
    }
};

// ---- the shock (G6): a fist held BACK by the shoulder, still, for 0.8 s is charged; its next blow within a second carries the shock. The heavy
// punch (item 99) is the same pose for 0.4 s.
template <int kMs>
struct FistBack {
    static constexpr float kBack = 0.12f;                   // m ahead of the neck at most
    static constexpr float kHigh = 0.10f, kLow = -0.40f;    // m from the neck
    static constexpr float kStill = 0.6f;                   // m/s
    static constexpr double kFor = kMs / 1000.0, kKeeps = 1.0;  // s
    double since[2] = {-1, -1}, charged_at[2] = {-10, -10};
    // 0..1: how far it is charged (the glow, the buzz).
    float step(int h, const HandNow& k, bool fist, double now) {
        const bool back = k.valid && k.free && fist && k.at.ahead <= kBack && k.at.up <= kHigh && k.at.up >= kLow && k.speed <= kStill;
        if (!back) since[h] = -1;
        else if (since[h] < 0) since[h] = now;
        else if (now - since[h] >= kFor) charged_at[h] = now;
        return charged(h, now) ? 1.0f : since[h] < 0 ? 0.0f : static_cast<float>((now - since[h]) / kFor);
    }
    bool charged(int h, double now) const { return now - charged_at[h] <= kKeeps; }
    void spent(int h) { charged_at[h] = -10, since[h] = -1; }
};
using ShockCharge = FistBack<800>;
using HeavyCharge = FistBack<400>;

// ---- a button's double tap (M4: A in the air): the second press within kGap of the first, both begun in the air, no sign up.
struct DoubleTap {
    static constexpr double kGap = 0.35;
    double first = -10;
    bool was = false;
    bool step(bool down, bool may, double now) {
        const bool press = down && !was;
        was = down;
        if (!may) return first = -10, false;
        if (!press) return false;
        if (now - first <= kGap) return first = -10, true;
        first = now;
        return false;
    }
};

// ---- a short click of the turn stick (M7 the hands' targets; V1 the cutscene's view): let go within 0.20 s (held on it is the special
// action, motion.cpp kClickHold), the other stick's click not near it (both: recentre), nothing of the game's waiting for it.
struct ShortClick {
    static constexpr double kMost = 0.20, kOther = 0.25;  // s
    static constexpr double kLonger = 0.35;  // s: ... of one who has something of his own on it (item 101; a third of the clicks in log 15 lasted over 0.20)
    double at = -10, other_at = -10;
    bool was = false, spoiled = true;
    bool step(bool click, bool other, bool may, double now, double most = kMost) {
        if (other) other_at = now;
        bool made = false;
        if (click && !was) at = now, spoiled = !may || now - other_at < kOther;
        if (click && (other || !may)) spoiled = true;
        if (!click && was) made = may && !spoiled && !other && now - at < most;
        was = click;
        return made;
    }
};

// ---- the phone from hand to hand (F1, On): the free hand's PALM on the phone as its grip closes, no finger on the glass just now (he
// taps it with the grip closed too: then the hand is a finger's length before it).
struct PhoneSwap {
    static constexpr float kOn = 0.075f, kSlow = 1.3f;  // m from the palm to the phone's body, m/s (above the mask's own 0.9)
    static constexpr double kGlass = 0.25;              // s since the finger was within 3 cm of the glass
    static bool starts(const HandNow& free_hand, bool closes_now, float to_phone, double since_glass) {
        return free_hand.valid && free_hand.free && closes_now && free_hand.trigger <= kTrigEasy && to_phone <= kOn && free_hand.speed <= kSlow &&
               since_glass >= kGlass;
    }
};
// ... by two squeezes and a hold (F1, Off: every fist he makes is a squeeze), and at the belt before him (F1, Off).
struct DoubleGrip {
    static constexpr double kSecond = 0.40, kHold = 0.30;  // s
    double shut_at = -10, before = -20;  // (never within kSecond of each other before he has squeezed)
    bool down = false, done = false;
    bool step(const HandNow& h, bool may, double now) {
        const bool was = down;
        down = h.grip > (was ? kGripOpen : kGripShut);
        if (down && !was) before = shut_at, shut_at = now, done = false;
        if (!may || !h.valid || h.speed > 0.6f) return shut_at = -10, before = -20, false;
        if (!down || done || shut_at - before > kSecond || now - shut_at < kHold) return false;
        return done = true;
    }
};
struct WaistGrab {
    static bool starts(const HandNow& h, bool closes_now) {
        return h.valid && h.free && closes_now && h.trigger <= kTrigEasy && h.speed <= 0.7f && std::fabs(h.at.side) <= 0.10f && h.at.up <= -0.42f && h.at.up >= -0.68f &&
               h.at.ahead >= 0.10f && h.at.ahead <= 0.40f;  // (the thigh's own place begins 0.11 m aside)
    }
};

// ---- the wrist's web (M3, Off: a hand that comes up to aim would shoot): an open hand turned up from level by the wrist, quickly, in
// place. `there`: something on its line a web can hold.
struct WristFlick {
    static constexpr float kFrom = 0.15f, kTo = 0.60f;  // the aim's up part
    static constexpr double kWithin = 0.22;             // s
    static constexpr float kStill = 0.8f;               // m/s: the wrist turns, the arm does not
    double level_at = -10;
    bool step(const HandNow& h, bool may, bool there, double now) {
        if (!may || !h.easy() || h.speed > kStill) return level_at = -10, false;
        if (h.point_up <= kFrom && h.point_up >= -0.35f) level_at = now;
        if (h.point_up < kTo || now - level_at > kWithin) return false;
        level_at = -10;
        return there;
    }
    // ... and in a fight: from hanging down up to level: a web at an enemy.
    static constexpr float kHung = -0.50f, kLevel = -0.12f;
    double hung_at = -10;
    bool step_fight(const HandNow& h, bool may, double now) {
        if (!may || !h.easy() || h.speed > kStill || h.point_up > 0.35f) return hung_at = -10, false;
        if (h.point_up <= kHung) hung_at = now;
        if (h.point_up < kLevel || now - hung_at > kWithin) return false;
        hung_at = -10;
        return true;
    }
};

// ================================================================================================ 4. the frame's claims, and the log
// The moves to come ask here, once a frame, before the motion's own frame: whose input is it?
struct Claims {
    Set want[3];  // the left hand's, the right hand's, his whole body's (both hands, buttons, sticks)
    void begin() { want[0] = want[1] = want[2] = Set{}; }
    // `here`: the Where bits of this frame (where he is | kFight or kCalm): a move asks in vain where its row does not have it.
    void ask(int who, Move m, unsigned here) {
        const unsigned at = row(m).where;
        if ((at & here & (kPlay | kScene)) == 0 || (!(here & kScene) && (at & here & (kFight | kCalm)) == 0)) return;
        want[who < 0 || who > 2 ? 2 : who].add(m);
    }
    void today(int who, const Set& s) { want[who < 0 || who > 2 ? 2 : who].join(s); }
    bool mine(Move m, int who) const {
        const Set& s = want[who < 0 || who > 2 ? 2 : who];
        return s.has(m) && (row(m).kind == kBeside || winner(row(m).in, s) == m);
    }
};

// "1.0.1 hands: <winner> over <loser> (<why>)": a few a minute at most, a pair once in kPairAgain s, kLines a session.
struct Teller {
    static constexpr int kPerMinute = 4, kLines = 120, kRemembers = 8;
    static constexpr double kPairAgain = 30.0;
    int lines = 0, in_minute = 0;
    double minute = -100;
    struct Seen { Move over = kNobody, under = kNobody; double at = -100; } seen[kRemembers];
    int next = 0;
    // True: `line` is written and is to be logged.
    bool tell(int hand, Move over, Move under, double now, char* line, int size) {
        if (over < 0 || under < 0 || lines >= kLines) return false;
        if (now - minute >= 60.0 || now < minute) minute = now, in_minute = 0;
        if (in_minute >= kPerMinute) return false;
        for (Seen& s : seen) {
            if (s.over == over && s.under == under && now - s.at < kPairAgain && now >= s.at) return false;
        }
        seen[next] = Seen{over, under, now};
        next = (next + 1) % kRemembers;
        lines++, in_minute++;
        std::snprintf(line, static_cast<std::size_t>(size), "1.0.1 hands: %s%s over %s (%s)", hand == 0 ? "left, " : hand == 1 ? "right, " : "", row(over).name,
                      row(under).name, why(over, under));
        return true;
    }
};

}  // namespace claims
