// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: what the game does that the VR side answers (haptics, the camera's field of view), told by hooks in
// the game's code (game/guest.cpp installs game_hook_list()). Hooks run on the game's thread inside its step; the VR
// side reads the events after the step.
//
// EVERY hook must be at an exact entry of a function RedMemories' AOT library compiled (or one of its two hook points):
// a hook anywhere else makes the runtime's aot::init turn the whole recompiled engine off and run the game on the JIT
// (libtasmr.so 0xc0918..0xc0f18; 0.4.0, 0.5.0, 0.5.2 and 0.5.3 ran so). tools/hook_check.py fails such a hook. A hook at
// an entry, returning false, goes on in the AOT copy (rt_call 0xc18d0): a "route" hook on the entry never makes a hook
// inside the function reachable.
#pragma once

#include <vector>

#include "game/guest.h"
#include "vr/combat_contact.h"  // 1.0.1 (item 51)
#include "vr/combat_speed.h"
#include "vr/event_feel.h"
#include "vr/pad_asks.h"
#include "vr/qte.h"
#include "vr/no_webs.h"
#include "vr/web_taps.h"
#include "vr/play_log.h"

namespace tvr {

// 1.0.1 (item 88, play_log.h): the game's sounds by the names its code asks for them, while the recorder is On
playlog::Heard& game_names_heard(bool on);

// The port's hooks in the game's code.
const std::vector<guest::HookSpec>& game_hook_list();

struct GameEvents {
    int hits_given = 0;    // the player's blows that landed this frame
    int hits_taken = 0;    // blows the player took
    int spider_sense = 0;  // the game showed its spider-sense over him (a blow is coming)
    bool web_fired = false;  // (unused; kept for the callers) see swing_webs and shots
    // His animation events (0x2f1f38, the moment the animation reaches them), counted since the last take:
    int landings = 0;       // "landing_sound": his feet meet the ground after a fall or a jump
    int swing_webs = 0;     // "swing_web_shoot": a swing's web leaves his hand
    int shots[2] = {0, 0};  // "combatshootl" / "combatshootr" (and "combatshootboth", the seal's ball shots): the web
                            // shot leaves his left [0] / right [1] hand
    int web_balls[2] = {0, 0};  // 0.6.9: of those, a fight's web balls by the PLAYER's hand they left [0 left, 1 right]
    int heavy_punches = 0;  // "heavypunch": a heavy blow's moment (a finisher)
    int steps = 0;          // "step_sound": a footstep
    int counters = 0;       // "counterstart": his counter begins
    int web_sounds_left_out = 0;  // 0.6.10 the swing start's web sound left out: the port played it at the trigger (web_sound.h)
    // The port aimed the game's target pick (SelectTarget, from the hands' lines): the enemy's id, -1 none this frame.
    int aimed_id = -1;
    int aimed_kind = 0;     // AimKind (motion.h) of the line that picked it
    int aimed_hand = -1;
    // 0.6.5 (threat_watch on): the last warning's enemy, and whoever struck him last, from him (world axes, game units)
    bool sense_way = false, taken_way = false;
    float sense_from[3] = {}, taken_from[3] = {};
};

// 0.6.10 (web_sound.h): each VR frame before the game's step: whether the game's own swing web sound is a copy now (a web of
// the port's is out whose sound played as it left the hand); his animation event of that sound is then left out
void web_sound_copies(bool on, bool fight);
// 1.0.3: he pulls on his web (1.0.4: silent; web_sound.h ZipCopies); `fight`: he fights now (ends it)
void web_sound_zip(double now, bool fight);
void web_sound_fight();
// 1.0.3: every web sound asked of the game's engine, for the log: when, by whom, played or left out
struct WebDoor {
    char name[28] = "";
    double at = 0;
    std::uint32_t from = 0;   // where the game's code asked (its return address)
    std::uint32_t clip = 0;   // asked for by an animation's event: the caller of the clips' sound player, else 0
    bool his = false;         // ... of his own body
    bool ours = false, left_out = false;
};
int web_door(WebDoor* out, int most);

// The events since the last call, cleared.
GameEvents take_game_events();

// 0.6.5 (option haptic_direction; threat_feel.h): whether the hooks look where the warning and the blows come from. Set
// before each game step; off, they read nothing.
void threat_watch(bool on);
struct ThreatStats {
    long warnings = 0, warned = 0;  // warnings by an enemy, and with his place known
    long blows = 0;                 // blows he took ...
    long from[4] = {};              // ... felt from (BlowFrom): nobody, the attacker, the blow's own way, the enemy that warned
    long both = 0, agree = 0;       // the attacker and the blow's way both known, and less than 45 degrees apart
};
ThreatStats threat_stats();  // since the last call

// 0.6.5 (option haptic_events; event_feel.h): whether the hook on the game's sounds reads them (set before each game step:
// the option on, first person; off, it returns at once), and what it saw since the last call: how many of each of
// kEventFeel's, the way to the last blast it could place (from him, game units, the world's axes) and how far.
void event_feel_watch(bool on);
struct EventFeelSeen {
    int seen[kEventFeelNames] = {};
    int blasts_placed = 0;
    float blast_way[3] = {};
    float blast_dist = -1;
    long runs = 0;  // the game's sounds it looked at
};
EventFeelSeen take_event_feel();
// 1.0.1 (item 23, phone_map.h crime_sound): whether the same hook counts the game's "a crime started near him" sound (the
// phone's crime alerts on), and how many came since the last call.
void crime_watch(bool on);
int take_crimes();


// 0.6.1: the hand the next swing's web leaves (the port's: 0 his left, 1 his right; -1 the game's own choice). The
// swing's "swing_web_shoot" event (0x2f1f38) then sets the game's own byte player+0x361 (0 his right, 1 his left),
// which 0x2ef080 reads as it shoots the web (report_controls: the game writes it itself at 0x2d85f8 and 0x2d914c).
void set_swing_hand(int port_hand);
// How many swing webs the port put in a hand since the last call (the log).
long swing_hands_set();
// 0.6.1: the game's HUD buttons (report_controls B2: the state manager [0x134edb8], its current state's HUD +0x24,
// button i at [[hud+0xc]+4i], +0x10 shown, +0x11 enabled; valid in play only). Whether one of the buttons the pad's A
// presses is shown (0x3b32e8's list: 2 Survey, 3 Manual, 18 Punsh (the finisher), 0 Interact, 1 NextCondition,
// 4 AvoidQte, 6 Action, 9 Grapple, 14 Super, 17 Time); `finisher` whether button 18 is. 0.6.5: hud_a_buttons, which of
// them are, bit i for button i (0 none); A presses the first in the list's order (reach_prompts.h a_target).
std::uint32_t hud_a_buttons();
bool hud_a_prompt(bool& finisher);
// 1.0.1 (item 40, engage.h): whether the game's engage prompt is up: its HUD button 10 (Combat, the pad's B), shown and
// enabled: enemies near, he may fight and does not yet. Reads alone.
bool hud_engage_prompt();
// ... and where those enemies are (his own enemy set, the live ones: their chests, world, game units): how many (at most
// `most`), -1 not read.
int near_enemies(float (*pts)[3], int most);
// 1.0.1 (item 51 h, combat_contact.h): the near enemies' skeletons for his fists against their bodies (world, game units, z up):
// the game's target first (within 3 x `reach` units), then the nearest within `reach`; at most `most`. Each: its joints
// (BodyJoint order, `ok` each read; found once by a bounded walk of his model's nodes, one walk a frame at most), his place (the
// feet), id, type, air. -1 not read. Reads alone, on the frame's thread after the step.
struct EnemyJoints {
    int id = -1, type = 0;
    bool air = false, target = false, from_joints = false;
    float feet[3] = {};
    float joint[kJoints][3] = {};
    bool ok[kJoints] = {};
};
int enemy_skeletons(EnemyJoints* out, int most, float reach);
// 1.0.1 (item 99, fight_signs.h): every living enemy of this fight within `reach` units, the lying ones too (read_enemies leaves
// them out), nearest first: his template (+0x1c), the game's state flags (+0x2fc: stunned, to be countered, to be dodged, lying)
// and the way to dodge (+0x3bc), ms until he gets up (+0x3b4, while he lies), his life, his place. -1 not read. Reads alone, after
// the step.
struct FoeSeen {
    int id = -1, type = 0, type2 = 0, avoid = 4, up_in = 0;
    unsigned flags = 0;
    bool air = false, target = false, pickable = false;  // pickable: the game's own aim takes him
    float health = 0, at[3] = {};
    bool weapon = false, guards = false, armed = false;  // (+0x2f4, +0x3d9, +0x344) his guard is up: all three and points left (fight_signs.h guard_up)
    int guard = 0, weapon_ms = 0;                        // (+0x3dc) its points; (+0x2f0) ms an electric baton has had its current, or been without
};
int foe_states(FoeSeen* out, int most, float reach);
struct AimReach { float cone, max_dist, radius; };  // the rule of the pick by his hand's line (pick_along_line), units
AimReach aim_reach(bool web);
struct SkeletonStats { long searches = 0, found = 0, failed = 0, reads = 0; };
SkeletonStats take_skeleton_stats();  // since the last call
int combat_target_id();  // the game's target (his fighter part +0x80): its id, -1 none
bool combat_enemy_boss(int enemy_id);  // ... a boss (his own hurt: no strike circle, no more damage on him; item 51 h)
// ... the spider-sense warnings since the last call (0x27ec70's enemy and its VoidHint side, combat_moves.h WarnSide; his place,
// world), while sense_warn_watch is on (set each frame before the step)
struct SenseWarn {
    int id = -1;
    int side = 5;
    bool placed = false;
    float from[3] = {};
};
void sense_warn_watch(bool on);
int take_sense_warns(SenseWarn* out, int most);
// ... the ids of the enemies his blows landed on since the last call (0x2be7fc's r2), in order
int take_hit_enemies(int* ids, int most);
// 1.0.1 (item 79): the last of them, taken or not, and how many so far.
int hit_enemy_last(long& count);
// ... a strike circle met on `enemy_id` (combat_moves.h circle_bonus): his health now; once the game's own blow has taken some
// (within kBonusWait), `share` of it again (circle_bonus_step each frame after the step); never his last bit
// (session 87: `before` above 0: his health as it was before the step the blow landed in, a circle met by the game's lunge: the
// frame knows it met it only once it landed; combat_enemy_health: that reading, false when his health is not read)
void circle_bonus_ask(int enemy_id, float share, double now, float before = -1);
bool combat_enemy_health(int enemy_id, float& health);
void circle_bonus_step(double now);
struct CircleBonusStats {
    long asked = 0, given = 0, unread = 0, no_blow = 0;
    float share = 0, last_before = 0, last_after = 0, last_new = 0;
};
CircleBonusStats take_circle_bonus_stats();
// 0.6.6: what else the game waits for from its pad in play (pad_asks.h: cards, the photo mode, the quest's skill button, web
// points on cars, a boss's target). Valid in play only, on the game's thread. Reads alone.
PadAsks pad_asks();
// 1.0.1 (item 60): where the one a boss's sign is on stands (his chest, the game's world); false: not found.
bool boss_sign_at(std::int32_t id, float at[3]);
// The name of the game's screen as its pad code knows it (the string at the controller's +0xbc, 0x3e8d08): "_Ingame." in
// play, "_Ingame.Missionfailed", "_Ingame.SideMissionMail", "_Igm.igm", ... False: not known.
bool game_screen(char (&out)[48]);
// 0.6.6: which of the game's swipe arrows is up and where it points (qte.h; notes: session 35 qteaudit). The pad's controller
// [0x1350bb8] +0x234 (a short: 0x0e one swipe, HUD widget 27; 0x12 ten in turn, widget 33; 0 none: 0x3b5330 writes it as
// those widgets show and hide, and the pad's right stick is read against it, 0x3b298c); the arrow's side widget +0x4c
// (0 down, 1 up, 2 right, 3 left), the widget [[0x134fa98]] + 4 * its number; none unless it is shown too (+0x2c). Reads alone.
QteSeen hud_qte();
// 1.0.0 (hud74) two of the game's HUD clips: its spoken lines' (every subtitle: the cutscenes', the radio's, the thugs' and
// the people's; component 18 of [[0x134fa98]], its clip "txt_living") and its cutscene Skip (component 66, clip "Skip").
// set_hud_clips: this frame's wish: `subtitles` the lines shown (else their clip is hidden, their voices stay; the talk boxes
// that wait for A are another clip and stay), `skip_alpha` the Skip's, 0..1 (its _alpha alone: the clip stays visible to the
// game, whose Start is a touch of it). Put on the clips in the lines' own update (0x56a848, each step of the HUD).
// hud_skip_offered: does the game show its Skip now; `known` false: no such step lately (the hook not running).
void set_hud_clips(bool subtitles, float skip_alpha);
bool hud_skip_offered(bool& known);
// 1.0.1 (item 99): the game's own flat swipe arrow (widget 27) unseen (its clip's _alpha alone: it still takes its answer), this frame's wish
void hide_blow_arrow(bool hide);
struct HudClipStats { long steps = 0, hides = 0, shows = 0, alphas = 0; };
HudClipStats take_hud_clip_stats();
// 0.6.6 (session 36, qte): the tap circles, pull bars and shoot bar up now and what a press of L1 or R1 would land on
// (qte.h TapSeen; notes: session 35 qteaudit report, section 5): HUD widgets 31, 30, 25, 15, 24 ([[0x134fa98]] + 4 * its
// number, shown +0x2c), each circle's animation frame (the sprite's int16 +0x140) and labels. Reads alone, no hook.
TapSeen hud_taps();
// 1.0.1 (item 39): the game's tap-fast mash (a takedown's FINISHMOVETAP 1..3, its X_icon_TapFast) up now: 12, 13 or 14 (the
// widget), 0 none (qte.h tap_fast_widget). X answers it, a press a tap. Reads alone, no hook.
int hud_tap_fast(int& gauge);  // (gauge: how full, 100 done)
// 1.0.1 (item 22, health_beat.h): his health now, the game's guarded float of his fighter part read alone (three words, no
// call, no write); false where its guard fails this frame (a torn read) or there is no player. `owner`: his player object.
bool player_health(float& health, std::uint32_t& owner);
// 0.6.1: the web pull up (the owner: "pull myself off the ground with a web"). Until `until_seconds` (the port's clock,
// as set_web_pull_now gives it) the game's own check for its StraightUp move (0x2da5a0, CanMCDoStraightUpJump: Jump
// released within 150 ms, the Web Lift skill, room above) answers yes; the game's graph asks it only from ReadySwing and
// SwingOut (report_controls B6), so the pull comes out of the swing a held trigger starts. Counted for the log.
void set_web_pull(double until_seconds, double now_seconds);
long web_pulls_given();
// 0.6.4 Physics swinging (option swing_style 0): the point the game's next swing hangs from: his web's end (world, game
// units), or `on` false for the game's own pick. The Swing state's enter (0x2ef280, hooked) takes the player's hold
// point player+0x354..+0x35c as its pivot and the rope's length from it: the hook puts this point there first; the
// web line's update puts it at his swing line's end point too (swing_anchor_line). Set before each game step.
void set_swing_anchor(bool on, const float world[3]);
void swing_anchor_line(std::uint32_t web);  // (engine_camera_web_hook: r0 the line)
struct SwingAnchorStats {
    long enters = 0;    // the Swing state entered (the hook ran)
    long pivots = 0;    // ... and hung from the port's anchor
    long lines = 0;     // line updates whose end point was put at it
    long refused = 0;   // an anchor set but the state's player not the player: the game's own pick
    float rope_units = 0;  // the rope's length at the last pivot given (game units)
};
SwingAnchorStats swing_anchor_stats();  // since the last call

// The hands' lines for the game's target pick, set before each game step (the same frame's lines MotionEvents.aim
// gives, mapped to the world as CamPlan.web_offset is). kind 0 (AimKind kAimNone) for a hand with none. Both kinds 0:
// the game picks its own target.
struct CombatAim {
    int kind = 0;            // AimKind: 1 a fist on its way out, 2 a web hand pointing
    float from_eye[3] = {};  // the line's start from the eyes' centre (game units, world axes)
    float dir[3] = {};       // the line's direction (unit, world axes)
    double at = -100;        // 1.0.1 (session 87): when that hand last drew it (s, the frame's clock): of two, the later first
    int enemy = -1;          // ... the enemy (its id) that fist met: the blow is his, whoever else stands on the line
};

void combat_aim(const CombatAim aim[2], long frame);

// For the log.
struct CombatStats {
    long select_calls = 0;   // SelectTarget runs seen
    long aimed = 0;          // ... the port picked the target (the original skipped)
    long set_calls = 0;      // ... and called the game's setter (the target changed)
    long met = 0;            // ... 1.0.1 (session 87): it was the enemy his fist had met
    long no_owned_eye = 0;   // a line was set but first person had no eye this frame: the game picked
    long none_on_line = 0;   // a line was set but no enemy lay along it: the game picked
    long ahead = 0;          // 0.6.9: a web tap's line met no enemy: the nearest ahead taken
    long bad_set = 0;        // the enemy set read wrong (count, a node, a loop): the game picked
    long events = 0;         // animation events seen
    int last_count = 0;      // enemies in his set at the last line
};
CombatStats combat_stats();

// 0.6.5 how fast his blows land (option combat_speed; combat_speed.h, game_events.cpp's combat_step). Each VR frame,
// before the game's step: the mode (0 the game's own, 1 fast, 2 instant; 0 outside first person or play), whether the pad's
// X is down (MotionEvents.x_down), whether a tutorial step waits for a blow; then once for each throw: a punch (not one that
// answers the finisher prompt: that is A) by its hand, the X button as it goes down (combat_speed.h From). 0.6.10: one throw,
// one attack: one the game cannot take yet waits (the newest only, 0.7 s at most) and is all that answers the attack button.
void combat_speed_frame(int mode, bool x_down, bool tutorial);
void combat_punch_thrown(int from);
struct CombatSpeedStats {
    long thrown = 0, taken = 0, late = 0, newer = 0;  // throws: made, taken by an attack, too old, a newer one in their place
    long late_ready = 0, late_busy = 0;  // 0.6.9: of `late`: the game could take it 0.4 s; 0.7 s busy (combat_speed.h)
    long begun = 0, begun_none = 0;  // 0.6.10: the attack button's attacks begun by a throw; by none of his (the game's own)
    long answered = 0;   // the attack button answered yes for a waiting punch
    long echoes = 0;     // ... answered no: taps of X the game still remembered (a second attack each, until 0.6.9)
    long landed = 0;     // attacks of the known clips whose blow landed
    long steps = 0;      // game steps their clip's speed was set
    long unknown = 0;    // steps left at the game's own: the clip not the table's, or the target not on the ground
    double wait_ms = 0;  // sum over `taken`: the punch thrown to its attack's start
    double to_hit_ms = 0;  // sum over `landed`: the attack's start to its blow
    float speed_most = 0;  // the most, times the game's own speed
};
CombatSpeedStats take_combat_speed_stats();  // since the last call
// 0.6.9 (inputs C/H): the punches dropped since the last call, each with its reason (combat_speed.h Waiting::Drop)
int take_combat_drops(combat_speed::Waiting::Drop* out, int most);
// 0.6.10: the attack button's attacks begun since the last call, each with its throw and its wait, or none (combat_speed.h Began)
int take_combat_begins(combat_speed::Began* out, int most);

// 1.0.1 (item 103, no_webs.h): the one he plays has no webs (and no mission's step lends him one): the game begins no web move of his,
// draws and sounds none. Each VR frame before the game's step. And what became of each web move since the last call (no_webs::Became).
void set_no_webs(bool on);
void set_webs_unseen(bool on);  // (item 104)
struct NoWebsTold {
    long became[no_webs::kBecame] = {};
    long wrong = 0;  // web moves that began all the same
    long shot = 0;   // (item 104) webs the game shot for him, unheard
};
NoWebsTold take_no_webs();

// 0.6.9 (inputs O; web_taps.h): webs from the trigger in a fight. Each VR frame before the game's step: whether the taps are
// on (a fight, the option web_taps, no tutorial step that waits for B itself), whether B is down only because a trigger holds
// it, whether his own B button is down (0.6.10), whether the world is the room's mirror; then each tap of a trigger, one that turned out a hold, one refused before it
// got here (web_taps::Why). A tap waits for the game (one a hand, 0.6 s at most): it begins the web shot, leaves as its
// second ball, or begins a web combo after a landed blow. Waits: that hand's line goes on (motion.h web_wait).
void combat_web_frame(bool on, bool gesture_b, bool b_button, bool mirrored);
void combat_web_tap(int hand, bool heard = false);  // 1.0.1 (item 77) heard: its pull has sounded, the shot does not again
void combat_web_held(int hand);
void combat_web_refused(int hand, int why);
bool combat_web_waits(int hand);
bool web_combo_open(web_taps::ComboWindow& told);  // 1.0.1 (item 99): the game would take a web shot as a web combo now
int take_web_drops(web_taps::Taps::Drop* out, int most);  // the taps refused since the last call, each with its reason
struct WebTapStats {
    long taps[2] = {0, 0};  // by hand
    long shots = 0, combos = 0, seconds = 0;  // taken: by a web shot begun, a web combo, a shot's second ball
    long kept = 0;                            // ... that had waited longer than 0.1 s
    long refused[web_taps::kWhys] = {};       // by reason (a fist's and the screen's are no taps above)
    double wait_ms = 0, wait_most_ms = 0;
    long answered = 0, swapped = 0;  // the web button answered yes; balls sent from the other hand than the clip's
};
WebTapStats take_web_tap_stats();  // since the last call
// 1.0.1 (item 99): the game's combo as its HUD shows it (widget 0 of the HUD's list: shown +0x2c, its number +0x144, fight_arm.h kept_number):
// 0 none, -1 not read. Reads alone.
int hud_combo();
// The game's own word that he is in a fight (player+0x30c bit 0, its IsMCInCombat): 1, 0, -1 not read
int player_in_fight();
// 1.0.1 (session 93, web_hold.h): the game's own way out of a fight (0x32bbdc, which its player's update calls as the last enemy is
// gone): a long web that bears him, or A's jump, takes him out of it. Asked for each frame while wanted (`want`); done in the game's
// step, at most kLeaveTries times a fight's leaving; the short clip after it goes fast. `may`: read each step of a fight.
void combat_leave_frame(bool want, bool on);
struct CombatLeave {
    bool may = false;     // he may leave this fight now (not Electro's own, not a scripted one, his swing not taken from him)
    int why = 0;          // ... else why not (leave_why)
    bool failed = false;  // asked, and the game did not let him go (till this fight is over)
    long asked = 0, left = 0, back = 0;  // since the run began: calls made, fights left by them, the game put him back in at once
};
CombatLeave combat_leave_state();
const char* leave_why(int why);
// ... and whether the world has something for a long web along a hand's line (web_hold.h holds; world, game units): asked each frame
// of a fight, answered by the game's step; `there` the last answer with the way it was asked for
void web_probe_ask(int hand, bool on, const float from[3], const float way[3], const float up[3], float feet, float scale);
bool web_probe_heard(int hand, float way[3], bool& there, long& id);
// 1.0.1 (item 51 d, e; options combat_vfx, combat_reactions; vr/combat_feel.h): his blow on its way, set each VR frame before the
// step. The game's hit spark of his blow goes to the side his fist met and a hard or heavy one adds the game's own flash there
// (0x2f4a08 called from 0x2be7fc, return 0x2bec88); the common enemies' hurt turns him along the fist, not straight at him
// (0x2883d0 called from 0x314b40, return 0x316358). Both hooks run the game's own code; Off (or no blow): untouched.
struct CombatFxArm {
    bool vfx = false, reactions = false;  // the options, the gate open (first person 3D play; no cutscene, QTE, menu, phone)
    bool blow = false;                    // a blow of his on its way, or just landed
    long id = 0;                          // which one (a new throw or touch: a new id; its flash once)
    int dummy = -1, burst = 0;            // combat_feel.h Dummy, Burst
    bool way_ok = false;
    float way[3] = {};                    // the fist's way in the game's world (unit)
    int up = 2;                           // the game's up axis (0..2)
};
void combat_fx_arm(const CombatFxArm& a);
struct CombatFxStats {
    long landed = 0, redirected = 0, sparks_kept = 0, bursts = 0, faced = 0, face_kept = 0, face_not_his = 0, blocked = 0;
    float turn_most = 0;  // degrees: the largest turn given
    long calls_effect = 0, calls_face = 0;  // every call of 0x2f4a08 and 0x2883d0 (the hooks' own cost: a compare for the rest)
};
CombatFxStats take_combat_fx_stats();  // since the last call

// 0.6.10 (opt65, option game_code_fast "Faster game code"; vr/ui_search.h): the game's UI search 0xf3d8c4 done by the port
// with the same result and the same memory (Off: the game's own code, 0.6.9's way). Set each VR frame before the step.
void set_game_code_fast(bool on);
// The 10 s log's line: the searches, how many the port answered and their time, the game's own time from the checks (the
// first answered search and every 64th run by the game's own code and compared), what was left to the game and why, the
// paths asked most. `on`: the option now; `steps`: the game's steps in these 10 s (for the time saved a step).
void ui_search_report(bool on, long steps);
// 0.6.11 (p68): the is() answers of the game's display classes learned from its own words (guest.cpp calls it at the end of the
// hooks' install, before the runtime's aot::init writes over the first word of each function it compiled ahead of time)
void ui_search_learn();

}  // namespace tvr
