// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the Touch controllers and the player's body as the game's controller (no D-pad: the game was made
// for a touchscreen, and everything a D-pad did there is in its menus).
//
// Buttons, one for one where the game shows a button (its prompts are an Xbox pad's letters): A, B, X, Y as they are;
// a trigger shoots that hand's web and a pull on it swings (0.6.4 Physics, the default: R2 from the pull; swing_style 1,
// the game's own: either trigger the game's R2, tap: jump, hold: web-swing); Menu its Start (the in-game menu); the left stick moves,
// the right stick turns; the left stick's click held is L2 (the serums the face buttons pick), the right stick's
// click L1/R1 (Special Action).
//
// The body (0.6.3, the owner's rule: the grip alone, on either controller, is ALWAYS a full fist, whatever the finger does
// on the trigger):
//  - a blow thrown with the fist (jab, hook, uppercut, swing)  X, the attack, pressed the moment the fist stops
//  - in a fight, the trigger of an OPEN hand                   B, the web shot, along the hand; held, B held (the seal)
//    (0.6.9, web_taps.h: every quick tap is a web of its own, from that hand, kept until the game can take it)
//  - in a fight, an open palm pushed out                       Y, the counter
//  - in a fight, a quick lean or a duck                        Y, the dodge
//  - 0.6.5 where the game shows one of its A buttons, on his feet and out of a fight: an open hand reached out and held there
//    (Interact, Survey; both hands for Manual), or both fists drawn back like a slingshot and opened (a Web Catapult's
//    launch point)                                             A (reach_prompts.h)
//  - 0.6.6 while the game's swipe arrow is up: a hand swept, or the body thrown, the way it points: the right stick pushed
//    that way for the game (qte.h); the stick itself is the game's then, and turns nothing
//  - 0.6.6 while the game's tap circles are up: a quick jab of a hand toward one (or that hand's trigger) taps the circle on
//    that hand's side (L1 left, R1 right; held until its good window opens); its pull bars: that hand pulled back (or its
//    trigger); its shoot bar: a trigger (A). Nothing else of the hands counts then (qte.h TapQte)
// None of them while he swings, is in the air outside a fight, or is on a wall, nor for a moment after. The two-handed
// "special combos" of 0.5.x are gone: they pressed L2 with a face button, which is the game's quick ITEMS, and with none
// owned its shop card ("purchase a Spider Serum?") opened in the middle of a fight.
// Swinging: the hand whose trigger holds the swing steers it where the stick is left alone (point it the way to go).
// Aiming (0.6.0): while a fist is on its way out, and while a thwip hand points, the hand's line goes to the game's own
// target choice (MotionEvents.aim, mapped to the world and given to game_events.h combat_aim): the blow and the web go
// to the enemy along it. The B button aims too, by the hand that holds it.
// Plain math on the frame's poses (tests can drive it).
#pragma once

#include "vr/combat_contact.h"
#include "vr/combat_moves.h"
#include "vr/pad_asks.h"
#include "vr/qte.h"
#include "vr/reach_prompts.h"
#include "vr/web_hold.h"
#include "vr/web_taps.h"
#include "xr.h"

namespace tvr {

// What a hand's line is for (MotionEvents.aim, game_events.h combat_aim).
enum AimKind : int {
    kAimNone = 0,
    kAimPunch = 1,  // a fist thrown: from the neck through where the fist is going
    kAimWeb = 2,    // a thwip hand pointing: along the hand's aim
};

// A hand's line, tracking space (metres; x right, y up, -z the room's forward).
struct AimLine {
    int kind = kAimNone;
    quest::Vec3 origin;
    quest::Vec3 dir;  // unit
    double at = -100;  // 1.0.1 (session 87): when that hand last drew it (a line is held 0.3 s: of two, the later one is the blow's)
    int enemy = -1;    // ... the enemy the fist met in that stroke (the game's id): the blow is his
};

// The game's target from a hand's line (game_events.cpp's SelectTarget hook): of `count` points (the enemies' chests;
// the game's world, units, z up), the index of the one the line from `origin` along the unit `dir` points at best, or
// -1. A point counts in front of the origin, no farther than `max_dist`, and within `cone` radians of the line, the
// cone widened by `radius` (a body's half width) so that a near one beside the line still counts; up and down count
// half (a fist thrown level at a shorter or a taller enemy). Of those, the least angle off the line wins, with 0.02
// radians added a metre (100 units) of distance.
int pick_along_line(const float origin[3], const float dir[3], const float (*points)[3], int count, float cone,
                    float max_dist, float radius);

struct MotionSettings {
    bool gestures = true;        // punches and web shots
    bool head_dodge = true;      // a quick lean or duck is Y
    bool swing_steer = true;     // the web hand steers a swing the stick leaves alone
    bool palm_counter = true;    // in a fight, an open palm pushed out is Y (the counter)
    float punch_speed = 2.0f;    // m/s at the stroke's peak (Arkham Shadow's)
    // 0.6.5 (option combat_speed above 0): a punch goes to the game as it counts, not when the fist stops (a stroke
    // that is up or down, or a fist low at the hip, still waits for the stop, as before)
    bool punch_early = true;
    // 0.6.10: the fist a throw of the other one only carries along is no second punch (always on in the game; off only for
    // tests/input_review_test.cpp's bit-for-bit comparison with 0.6.5's motion)
    bool one_throw = true;
    int turn = 1;                // 0 smooth, 1 snap
    float snap_degrees = 45.0f;
    float turn_speed = 1.0f;     // smooth turning: the right stick times this
    bool left_handed = false;
    float deadzone = 0.15f;
    // 0.6.5 (reach_prompts.h; MotionInput.a_buttons): the reach for the game's A buttons, the Web Catapult's slingshot
    bool reach_prompts = true;
    bool slingshot = true;
    bool flip_twice = true;      // 1.0.1 (M4): A twice in the air flips him at once (part of air_flip; off only in the test against 0.6.5)
    bool air_flip = true;        // 0.6.1: A held 0.2 s in the air (a fresh press) flips him (the port's flip)
    // 0.6.4 (option swing_style): 0 Physics: outside the game's combat states an open hand's trigger SHOOTS a web (no R2,
    // no jump: MotionEvents.web_shot); once the lead says it holds (MotionInput.web_held) it bears him: in the air at
    // once, on his feet with a pull of that hand toward where it holds (MotionEvents.web_pulled): R2 from then on for as
    // long as the trigger stays held. Both hands may have a web at the same time: both bear him, R2 goes on.
    // 1 The game's own (0.6.3): the trigger is R2 (a tap jumps, held it swings).
    int swing_style = 0;
    // 0.6.9 (inputs B): a hand or the head the tracking lost and found again settles kSettle before a blow, a push, a yank or a
    // dodge (always on in the game; off only for tests/input_review_test.cpp's bit-for-bit comparison with 0.6.5's motion)
    bool settle = true;
    // 0.6.9 (inputs O; option web_taps; web_taps.h): in a fight every quick tap of an open hand's trigger is a web shot of that
    // hand (MotionEvents.web_tap); off: B for as long as either trigger is held, as until 0.6.8
    bool short_pulls = false;    // 1.0.1 (M2, option quick_webs): kWebPullShort starts the swing
    bool web_taps = true;
    // 1.0.1 (session 93; option fight_long_web; web_hold.h): in a fight a trigger held past every enemy toward something a web can
    // hold is the long web of a swing, which takes him out of the fight, and so does A's jump; off: neither, as until then
    bool fight_long_web = true;
    // 1.0.1 (item 51; combat_contact.h, combat_moves.h): each its own option (default On); off, 1.0.0's exactly.
    // fist_contact (option combat_contact): a fist meeting an enemy's body (MotionInput.bodies) is a contact
    // (MotionEvents.contact), and a short blow that meets one counts as a punch, at once
    bool fist_contact = true;
    // touch_only (option punch_touch, with fist_contact): where an enemy's body is known near him, a punch is an attack only once the fist
    // meets one; past them all it is nothing (MotionEvents.missed). Never while a sign, a tutorial, a finisher or a warning asks for a blow
    bool touch_only = false;
    // counter_strike (option counter_strike): a blow or a block toward an attacker whose warning is live (MotionInput.warns)
    // is the counter (Y), not an attack (X); both forearms up before the face while warned: the block (Y)
    bool counter_strike = true;
    // finisher_motion (option finisher_motion): the finisher prompt takes a fitting motion (combat_moves.h finisher_motion:
    // both fists slammed down, a heavy blow, an uppercut, a hammer blow; any punch once it has been up a while); off: any punch
    bool finisher_motion = true;
    // 1.0.1 (session 87): a lean or a duck carries closed fists along: their strokes are measured against the body where they would
    // hold back a dodge or count as a punch; the body coming back from a blow is no dodge; a finisher prompt's blow is weighed until
    // its fist stops (always on in the game; off only for tests/input_review_test.cpp's bit-for-bit comparison)
    // 1.0.1 (item 89c, @jasariisari's idea; option hand_swipes): an open hand swept sideways in a fight is a blow: 0 never, 1 where it meets
    // an enemy's body, 2 any such swipe
    int hand_swipes = 1;
    bool own_strokes = true;
};

// 0.6.4 the pull that starts a swing on a web that holds (Physics): the hand drawn toward where the web holds (or the
// neck, if that is not known), this fast along it, this far within a stroke (a slower hand starts the stroke over).
// SpidyVR's yank is 1.3 m/s over 14 cm; a hand that already holds a line needs less to feel it.
constexpr float kWebPullSpeed = 1.1f;
constexpr float kWebPullTravel = 0.12f;
constexpr float kWebPullShort = 0.09f;  // 1.0.1 (M2) ... with short pulls

// What the game is shown this frame: HID codes 1..21 (the game's NativeHandleInputEvents).
struct PadOut {
    double value[22] = {};
};

// What happened this frame that the player feels (haptics) or is told (hints).
struct MotionEvents {
    bool strike[2] = {false, false};    // 1.0.1 (item 103): ... and it was that open hand's trigger (MotionInput.strike)
    bool punched[2] = {false, false};   // a punch went to the game: X pressed this frame (as the fist stops; 0.6.5
                                        // punch_early: as it counts, when it is plainly a level blow)
    float punch_peak[2] = {0, 0};       // its stroke's peak speed so far, m/s (a hard one, 3.2 or more, is felt harder)
    // 0.6.5 a punch that went to the game, while its fist goes on (punch_early) and on the frame it stops: the stroke's
    // peak so far (m/s; 0 none), and that frame (its final peak then)
    float stroke_peak[2] = {0, 0};
    bool stroke_done[2] = {false, false};
    bool carried[2] = {false, false};   // 0.6.10: this fist's stroke was the other fist's throw (no punch of its own)
    bool x_by_gesture = false;          // 0.6.5: X is down for the game only because a punch pressed it
    bool x_down = false;                // 0.6.10: X is down for the game, whatever pressed it
    bool x_button = false;              // 0.6.10: the X button itself went down this frame, the attack's (not the serum's, with L2):
                                        // a throw as a punch is (game_events.h combat_punch_thrown)
    bool countered[2] = {false, false}; // a palm push (Y)
    bool thwipped[2] = {false, false};
    // 0.6.9 (inputs O): in a fight this hand's trigger was tapped (a web shot for the game: combat_web_tap); it has been held
    // past a tap (the seal's: combat_web_held); a pull that is no web, and why (web_taps::Why: a fist's, the screen's);
    // B is down for the game only because a trigger holds or tapped it
    bool web_tap[2] = {false, false};
    bool tap_held[2] = {false, false};
    int web_no[2] = {0, 0};
    // 1.0.1 (session 93, web_hold.h): in a fight this hand's pull is the long web of a swing from this frame (1: at the pull,
    // clear of every enemy; 2: held, past them; Physics: with web_shot); a clear pull let go at once, a tap after all (with
    // web_tap); he is to leave the fight (the long web bears him, or A's jump): the game's own way out (combat_leave_ask)
    int web_long[2] = {0, 0};
    int hold_no[2] = {0, 0};  // review98, the log: held past a tap and no long web: web_hold.h NoLong (0: a long web, or no hold)
    bool tap_late[2] = {false, false};
    bool taps_over = false;             // 1.0.1 (item 86): the fight's last taps: this frame's pulls are nothing
    bool fight_leave = false;
    bool b_by_gesture = false;
    bool b_button = false;              // 0.6.10: ... his own B button is down
    // 1.0.1 (item 88, play_told.inl): in a fight a fist (nearly) fast enough that is no punch this frame, and why (NearWhy bits);
    // a lean, its share of a dodge's speed
    struct NearPunch {
        bool on = false;
        float speed = 0, travel = 0;
        int why = 0;
    };
    NearPunch near_punch[2];
    bool missed[2] = {false, false};  // 1.0.1 (item 79, touch_only): that fist's blow met nobody: no attack
    float near_dodge = 0;
    bool dodged = false;
    int dodge_way = 0;           // 1.0.1 (item 99): -1 to his left, 1 to his right, 0 a duck
    int lean_kept = 0;           // 1.0.1 (move87) a lean fast enough, no dodge: 1 the body coming back from a blow, 2 within 0.3 s of one
    bool swing_started = false;
    bool swing_ended = false;
    int swing_hand = -1;         // the hand holding a swing (-1: none)
    bool snap_turn = false;      // a snap turn began
    int flip = 0;                // a flip begins: 1 front, 2 back, 3/4 side flip left/right, 5/6 twirl left/right (0.6.4)
    // 0.6.4 Physics swinging (MotionSettings.swing_style 0): a web shot from this hand (its trigger pulled afresh, the
    // hand open, outside the game's combat states): along shot_line (tracking, absolute; the lead flies it and says when
    // it holds); the pull that started the swing on it (R2 from this frame); the trigger let go of a web shot (the lead
    // lets the web go, or it stays with the other hand that has taken hold of it)
    bool web_shot[2] = {false, false};
    // 1.0.1 (item 11, web_climb.h): this hand's trigger, pulled on the web the other hand holds, takes hold of it (no shot)
    bool web_take[2] = {false, false};
    // 1.0.1 (item 40, engage.h): at the game's engage prompt this hand's punch (1) or web toward the enemies (2) pressed B
    int engaged[2] = {0, 0};
    AimLine shot_line[2];
    bool web_pulled[2] = {false, false};
    float pull_speed[2] = {0, 0};  // the pull's speed along the web (m/s), for the log and the tug's strength
    bool web_let_go[2] = {false, false};
    bool a_jumped = false;       // 0.6.1: A is the jump now (no A prompt of the game's was shown as it was pressed)
    // 0.6.9 (fix15): this frame a press of A held in play was kept from the game for good (nothing of its HUD took A: its A
    // there is a made-up tap on the HUD's minimap, the game's pause), e.g. one begun in the air and still held as he landed
    bool a_kept_off = false;
    bool climb_jump = false;     // 0.6.5: A pressed while a hand or a wall run has him (MotionInput.climbing)
    bool finisher_by_punch = false;  // 0.6.1: a punch pressed A for the game's finisher prompt
    bool mash_tap[2] = {false, false};  // 1.0.1 (item 39): this hand's stroke or trigger gave the tap-fast mash a tap of X
    // 1.0.1 (item 51; combat_moves.h, combat_contact.h): the blow's kind (Stroke) on the frame it went to the game (or became a
    // counter); this hand's fist met an enemy's body (one contact a hand a frame); a short blow that met him counted as the punch;
    // a blow or a block toward a warning attacker pressed Y (that attacker's id); both forearms up while warned pressed Y; both
    // fists slammed down together; what pressed A for the finisher prompt (FinisherBy), or a punch it did not take yet
    int stroke[2] = {0, 0};
    // (session 87: ... and while the stroke goes on after it did: a hook goes out before it comes across, and a punch counts after
    // 15 cm: read again until the fist stops, by the way it was fastest; 0 none)
    int stroke_kind[2] = {0, 0};
    CombatContact contact[2];
    bool contact_punch[2] = {false, false};
    bool swiped[2] = {false, false};  // 1.0.1 (item 89c): that blow was an open hand's swipe
    bool counter_strike[2] = {false, false};
    bool blocked[2] = {false, false};
    int counter_enemy = -1;
    bool guard = false;
    bool slam = false;
    bool dive[2] = {false, false};    // 1.0.1 (item 99): that hand's blow at the one he looks at from the air (in.dives): no press of X
    bool ground[2] = {false, false};  // 1.0.1 (item 99): that hand's hammer blow at one who lies (in.downed): no press of X
    int finisher_by = 0;
    bool finisher_wait = false;
    // 0.6.5 (reach_prompts.h): a reach or the slingshot pressed A for the button the game shows; a button they answer came up
    // (`told`: a faint tick); the slingshot taken hold of, drawn, how far (0..1)
    ReachOut reach;
    SwipeOut swipe;  // 0.6.6 (qte.h): the game's swipe arrow: up, what was pushed, which hand did it, whether it counted
    TapOut taps;     // 0.6.6 (qte.h): the game's tap circles, pull bars, shoot bar: L1/R1/A pressed, a window open, taken
    // 0.6.6 (pad_asks.h): a web point on a car or a boss's target taken by this hand's trigger (both: by A); the photo's
    // shutter by this hand's trigger; the quest's skill button pressed by A
    bool point_taken[2] = {false, false};
    // 1.0.1 the chase from car to car: the next car is asked for (its sign then stands at the car's true place, past the
    // panel's edge too: the press is a touch there, engine_camera_dock_true)
    bool chase_ask = false;
    bool shutter[2] = {false, false};
    bool skill_pressed = false;
    // 0.6.7 (pad_asks.h TutorialWants): a tutorial step that waits for the jump took this trigger (or A: -1 none, 2 A) as R2
    int tutorial_r2_by = -1;
    // 0.6.7 (session 42): a tutorial card that waits for a tap (pad_asks.h kTutCard: A's press; kTutMap: a tap of Menu) took
    // this as it (-1 none, 0 / 1 the left / right trigger, 2 the right stick: Tutorial_4's aim)
    int tutorial_tap_by = -1;
    // Each hand's line for the game's target this frame (kind kAimNone: none). A punch's from the moment its stroke is
    // plainly a blow (before X: the game takes its target as the attack begins) until 0.3 s after it lands; a web's
    // while a thwip hand is held out ahead, pointing level or up, and 0.4 s past its thwip; the B button's hand's while
    // B is held and 0.4 s after (the web shot's event takes the target a few steps after B). Tracking space, absolute
    // (not against the anchor): the lead maps origin and dir as relative_to_anchor does, then by map_dir.
    AimLine aim[2];
};

struct MotionInput {
    const quest::FrameInfo* fi = nullptr;
    double now = 0;
    float dt = 1.0f / 72.0f;
    bool play = false;           // in play (not a menu): the body's gestures count
    bool menus = false;          // a game menu: A confirms, the pointer taps, B is Android's back
    bool pointer_trigger = false;  // a trigger is tapping the screen: not the game's R2
    int pointer_touch = -1;      // 1.0.1: ... and the hand whose pull is a touch down on it now (-1 none: pulled past it too)
    bool chord = false;          // both sticks held (the port's view switch): their clicks are not the game's
    double turn_hold = 0.20;     // 1.0.1 (item 101): s the turning stick's click is held before it is the game's special action (longer only for one whose short click is his own: ability_play.inl)
    bool combat = false;         // a fight is on (a blow given or taken in the last seconds): the palm push counts
    // 0.6.1 (the game's state machine and HUD, read by the lead): he is in the air or swinging; one of the game's own
    // A buttons is shown (a finisher, interact, a quick-time event, ...: A is the game's then, not the jump); the
    // finisher's (Punsh, HUD button 18) is: a punch presses A
    bool in_air = false;
    bool a_prompt = false;
    bool finisher_prompt = false;
    bool dives = false;   // 1.0.1 (item 99): he flies, an enemy before him: a blow is the air attack (vr/fight_dive.inl), no attack of the game's
    bool downed = false;  // 1.0.1 (item 99): he looks at an enemy who lies within a blow's reach: a hammer blow is a ground blow, no attack of the game's
    // 0.6.5: which of them, a bit each (game_events.h hud_a_buttons), for the reach and the slingshot: 0 where they may not
    // be (the phone out, the game holding its play, not in first person)
    std::uint32_t a_buttons = 0;
    QteSeen qte;  // 0.6.6: the swipe the game waits for (game_events.h hud_qte): the right stick is the game's alone then
    TapSeen taps;  // 0.6.6: the tap circles, pull bars, shoot bar up (game_events.h hud_taps): L1 and R1 are theirs alone then
    // 1.0.1 (item 39): the game's tap-fast mash is up (a takedown's FINISHMOVETAP widget, its X_icon_TapFast: game_events.h
    // hud_tap_fast): X takes its fast taps; every stroke of a fist and every pull of a trigger is one tap of X then
    bool tap_fast = false;
    bool tap_fast_alone = true;  // 1.0.1 (item 60, qte.h QteAlone): the triggers are its alone; not (it stands still): webs as well
    long game_steps = -1;  // ... the game's steps so far (tasm2vr.cpp g_game_steps; -1 not known): each of the mash's presses and
                           // rests lasts until the game has stepped twice (it has read it), however slow its frame
    PadAsks asks;  // 0.6.6: what else the game waits for from its pad in play (game_events.h pad_asks): cards, photo, chase
    quest::Vec3 boss_way[2];   // 1.0.1 (item 60) ... from each hand's aim to the one a boss's sign is on (the same)
    quest::Vec3 point_way[2];  // ... from each hand's aim to that car, tracking (zero: not known, or not in first person)
    bool mail = false;  // 0.6.6: the game's mail is open: a flick of the right stick is its previous / next (L1, R1)
    bool fighting = false;  // 0.6.2: the game's combat states: the triggers never jump or swing (0.6.9: steady through a
                            // whole fight, web_taps.h FightLatch)
    // 1.0.1 (item 103, no_webs.h): he has no webs: in a fight the web button is a blow; that open hand's trigger was one, this frame
    bool no_webs = false, strike[2] = {false, false};
    // 1.0.1 (item 40, vr/engage.h): the game's engage prompt is up (HUD button 10, "B": enemies near, no fight yet), and each
    // hand's line goes toward those enemies (a web of it starts the fight; a punch does whichever way it goes)
    bool engage = false;
    bool engage_at[2] = {false, false};
    // 1.0.1 (session 93, web_hold.h): in the game's fight: his live enemies' chests in the room (n < 0: not read), whether there is
    // something a web can hold on each hand's line, and whether he may leave this fight (false: a scripted one, or it would not let
    // him go: a long web out then is let go, and the fight goes on)
    const quest::Vec3* foes = nullptr;
    int foe_n = -1;
    bool web_there[2] = {false, false};
    bool fight_exit = false;
    bool web_wait[2] = {false, false};  // 0.6.9: a web tap of this hand waits for the game: its line for the target goes on
    // 0.6.3: the real time since the last frame's hands (not the display's period: with a dropped frame a hand moves
    // twice as far); 0: `dt`. He holds onto a web or a wall (the game's state machine): no gestures.
    float pose_dt = 0;
    bool swinging = false;
    bool on_wall = false;
    // 0.6.4 Physics swinging: each hand's web holds (the lead's rope: it flew and stuck), and the way from that hand to
    // where it holds (tracking, unit; zero: not known, the pull is then measured toward the neck)
    bool web_held[2] = {false, false};
    bool haul = false;                 // 1.0.1 (item 104): his grapple guns' motors pull: no pull of the hand is needed on his feet
    quest::Vec3 web_dir[2];
    bool web_at[2] = {false, false};   // 1.0.1 (item 11): this open hand is on the web the other holds: its trigger takes it
    bool web_cut[2] = {false, false};  // the lead let that hand's web go (the swing is over, he landed): R2 up, and the
                                       // next web needs a fresh pull of the trigger
    bool web_down[2] = {false, false};  // he stands again, the web still in that hand: the swing is over, the web is not
    int web_grip_hand = -1;      // a hand that swings on a web held by its grip (the one that shot it has let go): R2
    // 0.6.5 climbing by hand and wall runs (climb.h): this hand holds a wall (the one grip that is no fist: no fist, no
    // open hand, its trigger spent); a hand or a wall run has him (A leaves it, MotionEvents.climb_jump, and is neither
    // the game's jump nor a flip; a web bears him only once it is pulled, as from his feet); R2 down for the game's own
    // jump (off his feet to a hold, off the wall)
    bool climb_hand[2] = {false, false};
    bool fist_shoots[2] = {false, false};  // 1.0.1 (item 104): that fist holds his cape as he glides: its trigger shoots the grapple as an open hand's does
    bool climbing = false;
    bool climb_r2 = false;
    float anchor_yaw = 0;        // tracking yaw that the game's camera forward stands for
    // Turning: the game's camera yaw (radians, any zero) this frame and whether it is known; first person turns the
    // view itself (own_yaw) and leaves the game's camera alone.
    bool camera_yaw_known = false;
    float camera_yaw = 0;
    bool own_turn = false;       // first person: the right stick turns `own_yaw`, not the game's camera
    bool move_by_head = false;   // the left stick moves where the head looks (first person)
    float own_minus_camera = 0;  // first person: own yaw - camera yaw (the stick is turned by it)
    // 0.6.9 (inputs B, input_guard.h SceneKey): what the game shows changed this frame (a menu opened or closed, a cutscene
    // began or ended, the VR options closed, the game regained focus): a trigger held across it shoots no web, jumps and
    // swings nothing, taps no card; A held across it presses nothing; each until let go
    bool scene_changed = false;
    // 1.0.1 (item 51): the near enemies' bodies this frame (room space; tasm2vr.cpp from game_events.h enemy_skeletons), and the
    // spider-sense warnings still live (their attackers' ways from the neck, level)
    const EnemyBody* bodies = nullptr;
    int body_count = 0;
    moves::Warnings warns;
};

// The grip makes the fist: closed at half its travel, open again below 0.35 (no flicker at the edge).
inline bool grip_closed(bool was, float grip) { return grip > (was ? 0.35f : 0.5f); }

class Motion {
public:
    bool fist(int h) const { return m_hand[h].fist; }
    bool web_out(int h) const { return m_web_out[h]; }  // 1.0.1: Physics: that hand's trigger holds a web of his
    bool trigger_down(int h) const { return m_trig_down[h]; }  // 1.0.1 (item 86): ... it swings him (R2)
    bool fight_web(int h) const { return m_fight_web[h]; }  // 1.0.1 (session 93): ... a fight's long web
    void configure(const MotionSettings& s) { m_s = s; }
    // The swing style in use this frame (0 Physics in first person only: third person has no hand a web leaves).
    void set_swing_style(int style) { m_s.swing_style = style; }
    int swing_style() const { return m_s.swing_style; }
    // One frame: `out` gets every code's value.
    MotionEvents update(const MotionInput& in, PadOut& out);
    // First person: the view's own yaw, turned by the right stick (radians, the camera's zero).
    float own_yaw() const { return m_own_yaw; }
    void set_own_yaw(float y) { m_own_yaw = y; }
    bool turning() const { return m_snap_left > 0; }

private:
    struct HandTrack {
        bool valid = false;
        quest::Vec3 pos, vel;
        bool fist = false;          // the grip is held (and nothing else is asked: grip_closed)
        bool open = false;
        double fist_until = -10;    // the last moment it was a fist
        quest::Vec3 punch_dir;      // the last blow's direction: its way back is no blow
        // the line for the game's target (MotionEvents.aim)
        AimLine aim;
        double aim_until = -10;
        bool armed = true;          // the punch has slowed since the last: another may start
        double last_punch = -10;
        float travel = 0;           // the fist's stroke: metres moved at blow speed, not back towards the body
        float peak = 0;             // ... and its peak speed
        bool pending = false;       // a punch counted, landing when the fist stops
        bool sent = false;          // 0.6.5: ... and it went to the game as it counted (punch_early)
        quest::Vec3 stroke_from;    // 0.6.5: where the stroke began (its travel was 0)
        float stroke_out = 0;       // 0.6.10: ... how far from the neck that was
        double pending_since = 0;
        float push_travel = 0;      // the open hand's push outwards
        bool push_armed = true;
        bool b_held = false;        // this hand's trigger is holding B (the web shot)
        double b_since = 0;
        double found_at = -10;      // 0.6.9: the tracking found it again (or it jumped): no blow, push or yank kSettle after
        quest::Vec3 prev;           // 1.0.1 (item 51): where it was the frame before (the fist's step against a body)
        int touched = -1;           // ... the enemy this stroke met (one contact a stroke), and when
        double touched_at = -10;
        float block_travel = 0;     // ... a block's way toward a warning attacker
        float own_travel = 0;       // session 87: the stroke's travel against the neck (a lean carries a fist along)
        quest::Vec3 stroke_neck;    // ... and where the neck was as it began
        bool swiping = false;       // 1.0.1 (item 89c): the open hand is on its way sideways, fast: it strikes as a fist does
        double trig_at = -10;       // ... the last moment its trigger was not at rest
        bool returning = false;     // ... on the way back from its last blow, until that way ends
        bool unmet = false;         // 1.0.1 (item 79, touch_only): a blow that has met nobody yet, and what it was
        int unmet_stroke = 0;
        bool weighed = false;       // ... a light blow at the finisher prompt, still going on: it may yet be a hard one
    };
    struct Pulse {                  // a button held for a little while
        double until = 0;
        bool on(double now) const { return now < until; }
    };
    MotionSettings m_s;
    HandTrack m_hand[2];
    // the neck the head turns about (quest::neck_of): a dodge is the body moving, never the head turning or nodding
    bool m_head_valid = false;
    double m_head_found = -10;  // 0.6.9: the head tracked again: no dodge kSettle after
    bool m_a_scene = false;     // 0.6.9: A held across a change of the scene: nothing until let go
    quest::Vec3 m_head_pos, m_head_vel;
    quest::Vec3 m_body_vel;     // session 87: ... its fastest of the last moment (kBodyLag), and when
    double m_body_at = -10;
    quest::Vec3 m_blow_neck;    // ... where the neck was as his last blow's stroke began
    double m_last_dodge = -10;
    double m_last_punch = -10;
    bool m_x_was = false;           // 0.6.10: the X button was down last frame
    double m_last_stroke = -10;     // a fist's stroke was building (or a punch landing): no dodge from it
    double m_quiet_until = -10;     // no gestures before this: a swing, a wall, the air (and a moment after)
    Pulse m_x, m_y, m_b_tap;
    Pulse m_fin;                    // 1.0.1 (item 51): A for the finisher prompt, by a fitting motion
    double m_fin_since = -1;        // ... the prompt up since
    double m_fin_at = -10;          // ... its last press
    int m_counter_id = -1;          // ... the attacker last countered, and when (one counter a warning)
    double m_counter_at = -10;
    moves::Guard m_guard;
    moves::Slam m_slam;
    ReachPrompts m_prompts;         // 0.6.5: the reach and the slingshot, and A pressed by them
    Pulse m_reach;
    double m_reach_at = -10;        // ... when
    bool m_sling_on = false;        // ... the launch button was there for the slingshot last frame
    SwipeQte m_swipe;               // 0.6.6: the game's swipe arrow
    bool m_turn_rest = false;       // ... was up with the right stick pushed: it turns nothing until it has been let go
    TapQte m_taps;                  // 0.6.6: the game's tap circles, pull bars, shoot bar
    // 0.6.6 (pad_asks.h): which signs are still believed; L1/R1 for a web point or a boss's target: asked for until (a pull a
    // moment early counts), by which hand (-1: A), its press, which of the two codes it is; the photo's shutter; this press
    // of A is the skill button's; the mail's flick
    AskTrust m_card, m_skill;
    AskTrust m_still;  // 1.0.1 (item 48): a helicopter's sign (up whenever one is in view): four pulls it does not take and his webs are his
    double m_point_ask = -10;
    int m_point_hand = -1;
    // 1.0.1 (item 60) a boss's sign: attacked until (a pull, a blow), by which hand, the last press for it, whether this ask has
    // pressed yet, how long it has been asked in all with the sign still up; each trigger was down (one no longer believed)
    double m_boss_ask = -10, m_boss_press = -10, m_boss_tried = 0;
    int m_boss_hand = -1;
    bool m_boss_pressed = false, m_boss_click = false;  // (... the turn stick's click down last frame)
    bool m_boss_trig[2] = {true, true};
    // ... Electro's own fight: the web button's sources down last frame (B, each hand), taps of it waiting, when it last went up
    // or down, down now; a tutorial card that waits for the left stick answered by a trigger or A
    bool m_ball_was[3] = {false, false, false};
    int m_ball_queue = 0;
    double m_ball_at = -10;
    bool m_ball_on = false;
    Pulse m_tut_walk;
    double m_thrash_until = -10, m_tied_for = 0;
    // (what is asked of a circle or a gauge that was let go: AskTrust's tries; whose a pull that is down is, Aleksei's sign's or not)
    int m_taps_tried = 0, m_mash_tried = 0;
    bool m_taps_a = false, m_boss_pull[2] = {false, false}, m_boss_aim[2] = {false, false};
    bool m_walk_was[3] = {true, true, true}, m_walk_seen = false;
    // 1.0.1 the chase: the next car asked for until, by which hand (-1: A), the last press for it, the last moment a car was
    // in reach, whether this ask has pressed yet
    double m_chase_ask = -10, m_chase_press = -10, m_chase_seen = -10;
    int m_chase_hand = -1;
    bool m_chase_pressed = false;
    Pulse m_point, m_shutter, m_mail;
    bool m_shot_armed[2] = {false, false};  // (phot43) the shutter: this trigger let go since held outside the photo mode
    bool m_shot_pull[2] = {false, false};   // ... this pull began armed in it, untaken (judged on its first frame past 0.3)
    bool m_point_was = false;
    int m_point_code = 12;
    bool m_a_skill = false;
    bool m_mail_flick = false;
    int m_mail_code = 12;
    bool m_x_out = false;           // X as the game was last shown it
    int m_x_queue = 0;              // blows landed while X was still down: pressed after it is let go
    double m_mash_at = -10;         // 1.0.1 (item 39): the tap-fast mash: X last put down or let go then ...
    long m_mash_step = -1;          // ... at this step of the game's
    bool m_mash_was = false;        // ... the mash up last frame
    bool m_mash_trig[2] = {false, false};  // ... this trigger let go since: its next pull is a tap
    double m_x_since = -10;
    bool m_trig_down[2] = {false, false};
    bool m_trig_spent[2] = {false, false};  // pulled as a fist's or a web shot's: never a swing until let go
    bool m_was_fighting = false;
    // 0.6.9 (inputs O, web_taps.h): each trigger's taps; this pull is a fight's web tap, down still; since when; told as a hold;
    // the last tap of either (a fight's end in the middle of them begins no swing)
    web_taps::Trigger m_tap[2];
    bool m_tut_src = false;       // 1.0.1 (item 103): the web button's sources down last frame (a tutorial's step, no webs)
    bool m_tap_web[2] = {false, false};
    double m_tap_since[2] = {-10, -10};
    bool m_tap_told[2] = {false, false};
    // (review98) where that hand was and pointed as it pulled, whether at an enemy, and that it has come back along that line since
    quest::Vec3 m_tap_from[2], m_tap_way[2];
    bool m_tap_at_him[2] = {false, false}, m_tap_drawn[2] = {false, false};
    double m_last_web_tap = -10;
    // 1.0.1 (session 93, web_hold.h): this hand's web (Physics) or R2 (the game's own style) is a fight's long web; since when; shot
    // at the pull (let go at once it is a tap); the game's style: a clear pull waits to be one; his last blow; he is leaving the
    // fight since; A's way out of a fight until; the game's A prompt last seen
    bool m_fight_web[2] = {false, false};
    bool m_long_press[2] = {false, false};
    bool m_long_wait[2] = {false, false};
    double m_long_at[2] = {-10, -10};
    double m_last_blow = -10;
    double m_leave_at = -10;
    double m_a_leave_until = -10;
    double m_a_prompt_at = -10;
    // 0.6.7 a tutorial step that waits for the jump (pad_asks.h kTutJump): the trigger it took as R2 (-1 none), each
    // trigger's pull taken already (until let go), when such a step was last up, and A taken as R2
    int m_tut_hand = -1;
    bool m_tut_spent[2] = {false, false};
    bool m_tut_armed[2] = {false, false};  // (revt43) let go since before such a step came: one held as it came is no R2
    double m_tut_seen = -10;
    bool m_a_tut = false;
    // 0.6.7 (session 42) a tutorial card's tap (motion.cpp, tutorial_tap_by): A's press or a tap of Menu for a moment, each
    // trigger (the right stick) let go since the card came, and whether the minimap's card still takes them (AskTrust)
    Pulse m_tut_a, m_tut_menu;
    bool m_tap_armed[2] = {false, false};
    bool m_tap_pull[2] = {false, false};  // (revt43) this pull began armed and untaken (judged on its first frame past 0.3)
    bool m_stick_armed = false;
    AskTrust m_tut_trust;
    // 0.6.4 Physics: a web out of this hand (its trigger held since the shot), the swing begun on it by a pull, the
    // pull's stroke so far (metres along the web), and R2 let go until then (a swing passed from hand to hand: the game
    // starts a new swing only on a fresh press)
    bool m_web_out[2] = {false, false};
    bool m_web_swing[2] = {false, false};
    float m_pull_travel[2] = {0, 0};
    double m_down_until = -10;   // Physics: he has just come to stand: his web does not bear him again at once
    int m_swing_style = -1;  // the style last frame (a change lets every web go)
    // a stick's click is the game's only once it is held alone this long (recentring clicks both, one a moment before)
    double m_click_at[2] = {-1, -1};
    bool m_click_spent[2] = {false, false};
    // 0.6.9 (fix15): the move stick's click made L2 by a face button pressed while it is held; that button held back until
    // m_face_wait; a face button down last frame
    bool m_click_face = false, m_face_was = false;
    double m_face_wait = -10;
    // 0.6.1: A: pressed when (now), whether this press is the jump, whether its hold already flipped
    bool m_a_was = false;
    double m_a_since = -1;
    double m_a_pressed_at = -10;  // 1.0.1 (M4): the A press before this one, for the flip by two taps
    bool m_a_jump = false, m_a_flipped = false;
    bool m_a_climb = false;  // 0.6.5: this press of A left a wall (MotionEvents.climb_jump): nothing else until it is let go
    bool m_a_same = false;   // 0.6.5: ... came right after a gesture had pressed A: that press again, nothing until it is let go
    // 0.6.9 (fix15): the game's A was down last frame by this press (a_game), and this press is kept from the game until let go
    // (m_a_air: it was the air's, a flip or nothing, at some moment: never the game's then, a prompt or not)
    bool m_a_game = false, m_a_off = false, m_a_air = false;
    // 0.6.4 flips: when the last began, and whether the stick came back to centre since (another flick may follow)
    double m_flip_at = -10;
    bool m_flip_chain = false;
    int m_swing_hand = -1;
    bool m_r2 = false;
    // turning
    float m_own_yaw = 0;
    // First person: the game's camera turned after the view (its culling: the game draws what its camera sees). Which
    // way the game turns its camera for a stick to the right is learned from the camera itself the first time (+1:
    // right turns its yaw down, as the port's own turning).
    float m_follow_sign = 1.0f;
    bool m_follow_known = false;
    float m_follow_score = 0;
    float m_follow_last_yaw = 0;
    bool m_follow_last_valid = false;
    float m_follow_last_push = 0;
    bool m_flick = false;
    float m_snap_left = 0;          // radians still to turn (snap)
    float m_snap_dir = 0;
    float m_last_cam_yaw = 0;
    double m_snap_until = 0;
};

}  // namespace tvr
