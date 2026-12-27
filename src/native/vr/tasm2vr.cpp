// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/sound_feel.h"
#include "vr/tasm2vr.h"
#include "vr/react.h"

#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>
#if defined(__ANDROID__)
#include <android/asset_manager_jni.h>  // 1.0.1 (item 62)
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "core/crash.h"
#include "core/host.h"
#include "core/log.h"
#include "core/mat.h"
#include "core/profile.h"
#include "gl/gl_layer.h"
#include "gl/gl_told.h"  // 1.0.1 (item 88)
#include "gl/head_cut.h"
#include "gl/scene_size.h"
#include "xr/fallbacks.h"  // 1.0.1 (item 25)
#include "vr/eye_guard.h"
#include "vr/dark_cover.h"     // 0.6.10 (vis67)
#include "vr/combat_colours.h"  // 1.0.1 (item 83)
#include "vr/fight_signs.h"     // 1.0.1 (item 99)
#include "vr/fight_arm.h"       // 1.0.1 (item 99)
#include "vr/fight_tale.h"      // 1.0.2: a fight told in the log
#include "vr/web_colour.h"     // 0.6.11 (v68)
#include "vr/character_web.h"  // 1.0.1 (item 87)
#include "vr/web_line_life.h"  // 1.0.1 (item 35)
#include "vr/hud_follow.h"     // 1.0.0 (hud74)
#include "vr/hud_ray.h"        // 0.6.11 (v68)
#include "vr/skip_button.h"    // 1.0.0 (hud74)
#include "vr/dark_cover_gl.h"  // 0.6.10 (vis67)
#include "vr/view_edge.h"      // 0.6.10 (vis67)
#include "vr/white_triangle.h" // 1.0.1
#include "vr/still_picture.h"  // 1.0.1
#include "vr/still_screen.h"   // 1.0.3
#include "vr/load_card.h"      // 1.0.1 (item 59 D)
#include "vr/world_told.h"     // 1.0.1 (item 59 D)
#include "vr/crime_places.h"
#include "vr/crime_waypoint.h"   // 1.0.1 (item 59 D)
#include "gl/skin_ik.h"
#include "gl/twin_look.h"  // 1.0.1 (item 59 B)
#include "game/guest.h"
#include "vr/boss_cards.h"  // 1.0.1 (item 60)
#include "vr/civilians.h"
#include "vr/claims.h"  // 1.0.1 (item 86)
#include "vr/enemy_hurt.h"   // 1.0.1 (item 85)
#include "vr/people_blood.h"
#include "vr/people_play.h"  // 1.0.1 (items 65, 73)
#include "vr/pistol.h"        // 1.0.1 (item 78)
#include "vr/pistol_model.h"
#include "vr/grapple_parts.h"
#include "vr/grapple_pull.h"  // 1.0.1 (item 104)
#include "vr/powers.h"        // 1.0.1 (item 79)
#include "vr/powers_model.h"
#include "vr/powers_mix.h"    // 1.0.1 (item 89b)
#include "vr/mix_model.h"
#include "vr/props.h"
#include "vr/characters.h"  // 1.0.1 (items 62, 82)
#include "vr/climb.h"
#include "vr/climb_physics.h"
#include "vr/cutscene.h"
#include "vr/engage.h"  // 1.0.1 (item 40)
#include "vr/combat_cue.h"  // 1.0.1 (item 51: the shared cue)
#include "vr/cfx_glue.h"  // 1.0.1 (item 51: cin's contacts and answers handed to cfx's feedback, each once)
#include "vr/engine_camera.h"
#include "vr/eye_frustum.h"
#include "vr/game_events.h"
#include "vr/health_beat.h"
#include "vr/game_options.h"
#include "vr/menu_guard.h"
#include "vr/input_guard.h"
#include "vr/minimap.h"
#include "vr/motion.h"
#include "vr/motion_meter.h"
#include "vr/overlay.h"
#include "vr/phone.h"
#include "vr/phone_map.h"  // 1.0.1 (item 23)
#include "vr/player.h"
#include "vr/render_distance.h"
#include "vr/resolution_start.h"
#include "vr/settings.h"
#include "vr/ears.h"
#include "vr/flash_time.h"  // 1.0.1 (item 101)
#include "vr/speed_fx_model.h"  // 1.0.1 (item 101)
#include "vr/speed_fx.h"
#include "vr/speed_punch.h"
#include "vr/own_time.h"  // 1.0.1 (item 101)
#include "vr/speed.h"
#include "vr/sprint.h"
#include "vr/steady_view.h"
#include "vr/clarity.h"        // 1.0.1 (items 49, 50): dynamic foveation's step
#include "vr/mask_gesture.h"  // 1.0.1 (item 57)
#include "gl/roster_head.h"  // 1.0.1 (item 84)
#include "vr/mask_fov.h"
#include "vr/mask_keep.h"  // 1.0.1 (item 84)
#include "vr/mask_told.h"  // 1.0.1 (item 88)
#include "vr/mask_view.h"
#include "vr/space_warp.h"
#include "vr/warp_jump.h"      // 1.0.1 (item 107)
#include "vr/combat_feel.h"  // 1.0.1 (item 51, cfx)
#include "vr/combat_blow.h"  // 1.0.1 (session 87: whose blow lands)
#include "vr/spidey_sense.h"
#include "vr/ability.h"  // 1.0.1 (item 101)
#include "vr/glide_flight.h"
#include "vr/phone_moves.h"  // 1.0.1 (item 89f)
#include "vr/recorder.h"  // 1.0.1 (item 88)
#include "vr/play_log.h"
#include "vr/wrist_web.h"  // 1.0.1 (item 67)
#include "vr/swing_drive.h"
#include "vr/bomb_model.h"
#include "vr/cheats.h"
#include "vr/trophies.h"  // 1.0.1 (item 102)
#include "vr/house_count.h"  // 1.0.1 (item 107)
#include "vr/spawn.h"
#include "vr/glider_arms.h"
#include "vr/swing_physics.h"
#include "vr/suits.h"      // 1.0.1 (item 69)
#include "vr/menu_link.h"  // 1.0.1 (item 70)
#include "vr/threat_feel.h"
#include "vr/city_clock.h"  // 1.0.1 (item 72)
#include "vr/mods.h"  // 1.0.1 (item 68)
#include "vr/view_place.h"  // 1.0.1 (item 76)
#include "vr/vr_menu.h"
#include "vr/web_climb.h"  // 1.0.1 (item 11)
#include "vr/web_lift.h"
#include "vr/web_sound.h"  // 0.6.10 (the owner's point 6)
#include "vr/picture_log.h"  // 1.0.1 (item 54)
#include "xr.h"
#include "stage.h"  // 0.6.9 (menus G): the backdrop, the curved screen
#include "vr/body_calib.h"  // 0.6.9 (menus F)

namespace tvr::vr {
namespace {

using quest::Pose;
using quest::Quat;
using quest::Vec3;

// ---------------------------------------------------------------------------------------------------------------
// The game's natives (the runtime's own, which ours call)

struct Natives {
    void (*step)(JNIEnv*, jclass) = nullptr;
    void (*resize)(JNIEnv*, jclass, jint, jint) = nullptr;
    void (*init)(JNIEnv*, jclass) = nullptr;
    void (*init_gl)(JNIEnv*, jclass) = nullptr;
    void (*touch)(JNIEnv*, jclass, jint, jint, jint, jint) = nullptr;
    void (*key_down)(JNIEnv*, jclass, jint) = nullptr;
    void (*key_up)(JNIEnv*, jclass, jint) = nullptr;
    void (*hid_event)(JNIEnv*, jclass, jint, jdouble) = nullptr;
    void (*hid_connected)(JNIEnv*, jclass, jstring) = nullptr;
    void (*hid_disconnected)(JNIEnv*, jclass) = nullptr;
};
Natives g_nat;

JavaVM* g_vm = nullptr;
jclass g_gl_lib = nullptr;       // com/gameloft/glf/GL2JNILib
jclass g_gl_activity = nullptr;  // com/gameloft/glf/GL2JNIActivity
jclass g_hid_bridge = nullptr;   // ...GLUtils/controller/NativeBridgeHIDControllers
jclass g_std_hid = nullptr;      // ...GLUtils/controller/StandardHIDController
jclass g_revived = nullptr;      // com/redmemories/asm2/Revived
jfieldID g_fid_action = nullptr;     // GL2JNIActivity.C: true in play, false in menus
jfieldID g_fid_listening = nullptr;  // StandardHIDController.e: the game listens for a controller
jfieldID g_fid_game = nullptr;       // Revived.game: the game's activity
// The port's VR options in the headset and its notes' pictures (InGameOptions.java, ours, in the game's process)
jclass g_opts = nullptr;
jmethodID g_opts_open = nullptr, g_opts_close = nullptr, g_opts_input = nullptr, g_opts_render = nullptr,
          g_opts_note = nullptr;
jmethodID g_opts_setup = nullptr, g_opts_calib = nullptr;  // 0.6.9 (menus K+F): openSetup, calibration (none: no setup)
jmethodID g_opts_say = nullptr, g_opts_table = nullptr, g_opts_keep = nullptr;  // 1.0.1 (items 69, 70, 82): status, table, keep
// 0.6.4 the phone's screen (PhoneUi.java) and the port's own sounds (VrSound.java), ours, in the game's process
jclass g_phone_cls = nullptr, g_sound_cls = nullptr;
jmethodID g_ph_open = nullptr, g_ph_wake = nullptr, g_ph_close = nullptr, g_ph_game_closed = nullptr,
          g_ph_status = nullptr, g_ph_options = nullptr, g_ph_summary = nullptr, g_ph_input = nullptr,
          g_ph_render = nullptr, g_sound_play = nullptr, g_sound_hold = nullptr, g_sound_wind = nullptr, g_sound_jet = nullptr, g_sound_ears = nullptr;
// 0.6.5 the upright phone: the game's menu over it, the Camera's lens and zoom, a photo taken
jmethodID g_ph_game_opened = nullptr, g_ph_selfie = nullptr, g_ph_zoom = nullptr, g_ph_photo = nullptr;
jmethodID g_ph_game_closing = nullptr;  // 1.0.1 (item 44): the card says its Close is closing the menu, or that it stayed
jmethodID g_ph_map_frame = nullptr, g_ph_map_pixels = nullptr, g_ph_crime = nullptr;
jmethodID g_ph_crime_reached = nullptr;  // 1.0.1 (item 53): a crime he reached leaves the phone  // 1.0.1 (item 23): the Map app

// ---------------------------------------------------------------------------------------------------------------
// State

quest::Headset* g_headset = nullptr;
bool g_xr_tried = false;
jobject g_activity = nullptr;
VrMenu g_menu;

bool g_anchored = false;
Vec3 g_anchor_pos;
float g_anchor_yaw = 0;
HudFollow g_hud_follow;  // 1.0.0 (hud74): where the HUD's sheet hangs (vr/hud_follow.h)
// a fight is on until then (a blow given or taken: game_events' hooks): the palm counter counts, the HUD keeps closer
double g_combat_until = -1;
bool in_combat(double now) { return now < g_combat_until; }

// The game's own combat states (0x27..0x35: report_controls) begin a fight; 0.6.9 (inputs O, web_taps.h FightLatch): it goes on
// through the plain states between his blows while the game's own word says so, and ends as that word or he goes (until 0.6.8
// those moments were no fight: the trigger shot a swing web in them). Stepped once a frame (fight_step).
web_taps::FightLatch g_fight;
long g_fight_bridged = 0;  // (its count at the last 10 s line)
bool player_fighting() { return g_fight.on; }
tale::Tale g_tale;  // 1.0.2 (vr/fight_tale.h): his moves, combos and signs, for the log alone
bool fight_step(bool play, double now) {
    web_taps::FightNow n;
    n.play = play;
    n.flag = play ? player_in_fight() : -1;
    n.type = play ? player_move_type() : -1;
    const bool was = g_fight.on;
    const bool in = g_fight.step(n, now);
    if (g_fight.on != was) {
        static LogRoom s_lines;
        if (s_lines.take(200)) {
            if (g_fight.on) LOGI("vr: a fight begins (his state type %d, the game's own word %d)", n.type, n.flag);
            else LOGI("vr: the fight ends after %.1f s: %s (his state type %d, the game's own word %d)", now - g_fight.since,
                      web_taps::fight_end(g_fight.why), n.type, n.flag);
        }
        if (g_fight.on) g_tale.begin(now);
        else if (g_tale.on) {
            LOGI("vr: 1.0.2 the fight told: %s", g_tale.told(now).c_str());
            g_tale.on = false;
        }
    }
    if (g_tale.on) {
        if (const int c = g_tale.count(hud_combo()); c > 0) {
            TVR_LOG_LIMITED(600, kInfo, "vr: 1.0.2 combat: the combo of %d ended, %.2f s after his last move began", c, now - g_tale.moved);
        }
    }
    return in;
}

long g_web_balls_felt[2] = {};  // 0.6.9 (inputs O): web balls of a fight by the hand they left, since the 10 s line
// 0.6.3: where his web comes out: the shooter on the inside of the wrist, just under the heel of the hand.
Vec3 web_shooter(const Vec3& wrist, const Vec3& fingers, const Vec3& back) {
    return wrist + fingers * 0.015f - back * 0.028f;
}

// 0.6.4 Physics swinging (option swing_style 0, first person; web_swing.h): each hand's own web. Its start and its end
// are kept in the game's world (he moves past them) and laid into the room as it is each frame, after the game's step.
struct PhysWeb {
    WebRope rope;
    float from_w[3] = {}, end_w[3] = {};  // the world (game units): where it left the wrist, where it ends
    bool placed = false;
    double lost_at = -1;       // the room not known since (no first person view for a moment)
    // the depth along the shot: asked whole, then between the two points a surface lies between (finer)
    int ask = 0;               // the number of the shot asked now (0: none)
    bool fine = false;
    RayAnswer coarse;
    // the swing on it
    double pulled_at = -10;    // the pull
    bool swung = false;        // the game's Swing state was seen since
    double out_since = -1;     // ... and is over since
    bool anchor_ok = false;    // the game was given its end as the pivot (anchor_for_game), as of this frame
    float to_game = 0;         // the strand's end eased to where the game's own line ends (its own pick), 0..1
    // the hand
    float haul = 0;            // m/s back along the web, smoothed
    Vec3 hand_was;
    bool hand_known = false;
    bool cut = false;          // let go by the port: for the motion's next frame
    bool cut_next = false;     // 1.0.1 (rev104): ... before this frame's phys_webs_pulled, which clears `cut`
    double shot_until = -1;    // a shot whose hand was not tracked: it leaves when the hand is back, up to this time
    web_sound::ShotSound sound;  // 1.0.1 (item 77) its sound, asked for before the game's step
    bool sounded = false;      // 0.6.10 its sound played as it left the hand (web_sound.h: the game's copy left out)
    bool by_grip = false;      // the hand that shot it has let go: this one holds it, by its grip
    bool by_trigger = false;   // 1.0.1 (item 11): ... or by its trigger (by_grip too)
    int hold_id = 0;           // this hold on it (RopeHold.id)
    float pull_was = 0;        // (its jerks: the strand quivers)
    bool stood = false;        // for the motion's next frame: he stands, the web still holds
    // 0.6.5 what is known along the shot (web_swing.h ShotHeard): the world's rays (swing_drive_web_ray: the game's own
    // collision, the aim's help round the shot) and the depth's answers; a launch off a web that sticks to something
    ShotHeard heard;
    int ray_id = 0;            // the world's rays asked for this shot (0: not yet)
    Launch launch;
};
PhysWeb g_phys[2];
// 1.0.1 (item 88, vr/play_told.inl): when his trigger was pulled, a shot's sound last heard; each arm against its controller as drawn
double g_trigger_at[2] = {-1, -1}, g_web_sound_at = -10;
struct HandOff {
    float cm = 0, deg = 0;
    int unset = 0;  // frames in a row this arm was not posed
};
HandOff g_hand_off[2];
void shot_told(int h, const char* sound, double now);
void phone_touch_told(bool down, float u, float v, int finger, bool on, int nav, int answer, double now);
// 0.6.4 (the owner: "you can grab the web to pull yourself up with either hand"): the other hand's web taken hold of by
// this one, its grip closed round it. Nearer to where it sticks, it bears him; the other lets go or holds on below.
struct WebTake {
    bool on = false;
    bool near_it = false;
    int id = 0;
    bool by_trigger = false;  // 1.0.1 (item 11, web_climb.h): taken by its trigger, not its grip
    bool may = false;         // ... whether its trigger would take it now (for the motion's next frame)
};
WebTake g_take[2];
web_climb::Climb g_web_climb;  // 1.0.1 (item 11)
float g_grip_now[2] = {0, 0}, g_trig_now[2] = {0, 0};
int g_hold_ids = 0;
Yank g_yank[2];
float g_yank_way[2] = {0, 0};  // m/s of that hand back along its web, hardly smoothed
// 0.6.8 (swing_physics.h YankMove): its whole motion, and its own back along the web in the room; the 0.6.7 yank for the
// log; a zip in the air as it is felt (swing_physics.h zip_feel: when, how big)
float g_yank_whole[2] = {0, 0}, g_yank_own[2] = {0, 0};
YankBefore g_yank_before[2];
double g_zip_felt_at[2] = {-10, -10};
double g_zip_fresh_at[2] = {-10, -10};  // 1.0.1 (item 56): each hand's last fresh zip in the air (not its growth): two together
ZipGrow g_zip_grow[2];       // 0.6.9 (inputs J): a zip in the air growing with the pull still going on
Vec3 g_zip_grow_way[2];      // ... its way (the world's, unit)
long g_zip_grown = 0;
float g_zip_grown_most = 0;
float g_zip_felt_k[2] = {0, 0};
// 0.6.11 the web zip where he looks (swing_physics.h look_throw, phys_look_zip): his hands on trigger and grip and their yank,
// no pull begun before this is one (a pull off his feet), the two lines shot ahead (world, as PhysWeb's), and the last one
// given, looked at kLookSeen later (how fast he goes, how far off his look)
LookGrip g_look_grip[2];
LookYank g_look_yank;
double g_look_from = -10, g_look_refused_at = -10;
struct LookLine {
    WebRope rope;
    float from_w[3] = {0, 0, 0}, end_w[3] = {0, 0, 0};
};
LookLine g_look_line[2];
constexpr float kLookLineFar = 32.0f;       // metres ahead they reach
constexpr double kLookLineSeconds = 0.32;   // let go this long after they were shot
constexpr double kLookSeen = 0.20;
struct LookGiven {
    bool on = false;
    double at = -10;
    Vec3 way;               // the world's, unit
    float before = 0, thrown = 0, off_aim = 0;
};
LookGiven g_look_given;
DriveAsk g_drive;              // what the swing is asked for (swing_drive.h), as the last frame left it
bool g_physics_on = false;     // this frame: Physics in first person
int g_phys_shots = 0;
float g_ground_up = NAN;       // the ground he last stood on (metres up), and when
double g_ground_at = -100;
struct PhysStats {             // the 10 s log
    long shots[2] = {}, caught[2] = {}, surface[2] = {}, missed[2] = {}, pulled[2] = {}, let_go[2] = {}, passed = 0;
    long answers = 0, unseen = 0, fine = 0, anchor_frames = 0, anchor_no = 0, cut_out = 0, cut_land = 0, stood = 0, taken[2] = {0, 0}, handed = 0, zips = 0;
    long enters = 0, pivots = 0, lines = 0, refused = 0, strand_frames[2] = {};
    double caught_sum = 0;     // metres
    float rope = 0, haul_most = 0, zip_most = 0;
    // 0.6.5: what decided each shot (the world's own line, its aim's help, the depth, nothing, the world unable), the
    // launches off webs stuck to something (and their let-go as he passed it), the fastest one
    long by_world = 0, by_help = 0, by_depth = 0, by_nothing = 0, world_cannot = 0, launches = 0, launch_let_go = 0;
    float launch_most = 0;
    // 0.6.6 the game's Web Lift skill (web_lift.h): yanks in the air, those its level pulled up faster (the fastest up after),
    // reads of the skill that failed, and the level as last read
    long air_yanks = 0, lifted = 0, lift_unread = 0;
    float lift_most = 0;
    int lift_level = 0;
    // 0.6.8 zips in the air along his swing, those whose way could not be known; pulls the 0.6.7 yank would have zipped
    long boosts = 0, zip_unknown = 0, yanks_067 = 0;
    // 0.6.10 zips 0.6.9 would have cut or given later (in a web's first 0.25 s) or refused (a new web within 0.8 s of that
    // hand's last zip); air zips' first step (m/s given at once, swing_physics.h kZipKick)
    long yank_early = 0, yank_chain = 0;
    // 1.0.1 (item 56) zips by both hands together (kZipTogether), their second hands only the two-hand thresholds caught,
    // zips where he looks by both hands as one; the second hand's lag (seconds, summed)
    long zip_two = 0, zip_two_soft = 0, look_two = 0;
    float zip_two_lag = 0;
    // 0.6.11 zips where he looks: yanks with trigger and grip, given, why not (kLookNo), the grip closed before the trigger;
    // his speed before and after, and how far off his look he flew (degrees; looked at kLookSeen after)
    long look_asked = 0, look_given = 0, look_no[4] = {0, 0, 0, 0}, look_fist = 0, look_seen = 0;
    float look_before = 0, look_after = 0, look_off = 0, look_off_most = 0;
    // 0.6.8 the reach (web_swing.h kWebReach 100): webs held past the 0.6.7 reach (50 m), the farthest held
    long held_far = 0;
    float held_farthest = 0;
    // 0.6.9 (fix15, web_swing.h web_left_behind): webs let go as left far behind (held, not swung on), each hand
    long left_behind[2] = {0, 0};
    // 0.6.8 the webs' looks (web_strand.h web_look): shots of each set (twirl, straight, wide, whip), the splats drawn
    long looks[kWebSets] = {0, 0, 0, 0};
    // 0.6.10 (web_sound.h): shots whose web sound played as they left the hand; the game's copies at its swing start left out
    long sounded = 0, sound_left_out = 0;
};
PhysStats g_ps;

bool g_big_screen = false;  // the player's choice (the view option, live from the VR menu since 0.6.2)
// 0.6.1: the game's cutscenes, in its own camera on the big screen, placed where he faced as one began (cutscene.h)
Cutscene g_cutscene;
Pose g_cutscene_pose;
bool g_cutscene_placed = false;
constexpr bool kCutsceneWide = false;  // the game's picture holds 16:9 content whatever its own shape
long g_cutscenes = 0;
double g_cutscene_seconds = 0;  // on the screen or around him in all (the log)
long g_action_shot_frames = 0;
// 0.6.2 cutscenes around him in 3D (option "cutscenes" 0, the default; the owner: "fully immersive, not first person,
// not a screen"): the engine's camera hung at the cutscene's own (CamPlan.at_game_camera), the head free to look round,
// both eyes exact (the owned path), his body the game's. The head's turn and place count from where he faced and stood
// as the cutscene began (again after a recentre), so its camera is ahead of him whichever way he stood.
bool g_cine_3d = false;            // this frame: the cutscene around him
bool g_cine_fell_back = false;     // this cutscene on the screen after all (the eyes' matrices never came: kCineWait)
double g_cine_wait_since = -1;     // a cutscene around him waiting for the eyes' matrices (black meanwhile) since
constexpr double kCineWait = 2.0;  // ... at most this long
bool g_cine_origin_set = false;
float g_cine_yaw0 = 0;             // the head's yaw against the anchor as it began
Vec3 g_cine_pos0;                  // the eyes' centre against the anchor as it began
double g_cine_last_at = -100;      // the last frame planned around him
constexpr float kCineReach = 0.5f; // the head moves the view 1:1 this far from there (metres), no further
// camera cuts (the game camera's place or forward jumping in a frame: a cut for smoother motion too)
CineDolly g_cine_dolly;
bool g_cine_last_valid = false;
float g_cine_last_pos[3] = {}, g_cine_last_fwd[3] = {};
long g_cine_cuts = 0;              // this cutscene's, and all
long g_cine_cuts_all = 0;
long g_cine_3d_count = 0, g_cine_screen_count = 0;  // cutscenes shown each way
long g_cine_frames = 0, g_cine_owned = 0;           // frames around him, and of those drawn from the hook's camera
bool g_cine_this_3d = false;       // the one playing was shown around him (its end: no recentre, a fade)
// 0.6.5: 3D play drawn from the game's own camera, hung there as a cutscene is (the eyes' field of view given to the
// engine, so nothing beside its own narrow picture is missing): third person, always; first person while the game's
// camera is a far shot (it flies back to him for two seconds after a cutscene) or his head cannot be read.
bool g_at_game_cam = false;        // the frame just drawn
long g_far_last = -1000;           // the last frame first person was hung there
long g_far_shots = 0, g_far_frames = 0;
long g_last_cam_frame = -1;
int g_frames_since_camera = 1000;
int g_replay_error_frames = 0;
bool g_was_3d = false;

// The world's up (0.5.2): the game camera's own up, its code's input to the engine's lookAt (engine_camera.h), which
// is up in every picture the game shows. 0.5.1 read it from the shaders' view (gl_layer decompose: the view row 1
// times the sign of the projection's y), got -Z from a projection that flips y, and drew first person upside down.
// 0.6.1: the game's world is +Z up, PROVEN (his skeleton and the game's data: notes/swarm/session13/report_skeleton.md;
// 0.5.2's log, 288 of 320 frames), so it is known from the start. 0.6.0 learned it from the game camera's up DURING THE
// LOADING, where the engine's default camera has Irrlicht's up (0, 1, 0): "+Y up, 40 of 40 frames", and the whole room
// was turned 90 degrees (rolled views, the head's direction wrong, "on a wall" all the time: session 17's test). The
// votes now count in play only (his head found) and are a check: a disagreement is logged, never followed.
int g_up_votes[3][2] = {};
int g_up_vote_total = 0;
bool g_up_known = true;
int g_up_axis = 2;
float g_up_sign = 1;
// The game's projection's y (+1 as GL's, -1 flipped): the shaders' view row 1 against the camera's true up. The eyes'
// matrices (eye_correction) keep it.
int g_projy_votes[2] = {};
bool g_projy_known = false;
float g_proj_y = 1;
// 0.6.0 smoother motion (space_warp.h): the frames' views, and the recentres (a recentre is a cut)
SpaceWarp g_warp;
bool g_warp_on = false;          // this frame's motion goes to the headset (the scene's depth is copied for both eyes)
long g_anchor_serial = 0;
long g_profile_frames = 0;       // 3D frames drawn while the profiler ran (its report's frames)
double g_profile_since = -1;     // when it started

bool g_announced = false;
// The game's own steps run so far. Nothing is sent to the game's input (its touch, keys, the controller and its
// buttons) before it has run a while: its input code is built by its first frames, and a call into it before that can
// crash it (0.2.0 announced the controller in the very first frame, before the game had run once).
long g_game_steps = 0;
constexpr long kStepsBeforeInput = 90;
bool game_ready() { return g_game_steps >= kStepsBeforeInput; }

// The game's step (counted).
void game_step(JNIEnv* env, jclass cls);
double g_sent[22];
bool g_sent_valid[22];
bool g_back_down = false;
bool g_touch_down = false;
int g_touch_x = 0, g_touch_y = 0;
bool g_trigger_down[2] = {false, false};
// 0.6.8 (move44, menu_guard.h): the HUD pointer in 3D play: a trigger held as it came (a swing, a web) is no touch until let
// go; the pointer is on the HUD in 3D play now (no touch begins on the minimap's disc there: the pause)
bool g_ptr_stale[2] = {false, false};
bool g_ptr_hud_3d = false, g_ptr_hud_3d_was = false;
HudRayGate g_hud_ray;  // 0.6.11 (v68): no flash of the HUD pointer's ray at a card's end (vr/hud_ray.h)
long g_hud_ray_held = 0;
long g_talk_ray_hidden = 0;  // 1.0.1 (item 38): frames the ray and dot were hidden in a talk
long g_ptr_stale_kept = 0, g_ptr_minimap_kept = 0;
// 0.6.8 (move44): what the port last pressed that opens a menu (the one log line as one opens in play)
MenuCause g_menu_cause;
// 0.6.9 (inputs A, B; input_guard.h): the cutscene's Skip by the pointer; the scene the inputs are for (a menu, a cutscene) and
// the game's buttons spent across a change of it; BACK only from a B pressed in a menu; the last presses the port sent (named
// as the game's pause opens by itself); the pointer in a menu or on a screen last frame (a trigger held as it comes is no
// touch); each pointer press (its line, no cap) and where it was
CineSkip g_cine_skip;
// 1.0.0 (hud74, vr/skip_button.h): the cutscene's Skip button that comes and goes; this frame's input and answer; `rules`: its
// rules hold (a cutscene whose Skip the game shows: the pointer's ray, touch and Start are the button's alone), `known` the
// game's word for it is in; the film's picture on the screen was seen lit (a count of its dots)
SkipButton g_skip_button;
SkipButtonIn g_skip_in;
SkipButtonOut g_skip_out;
bool g_skip_rules = false, g_skip_known = false, g_skip_lit = false;
SkipOutside g_skip_outside;  // 1.0.1 (item 4): the game's Skip where the port sees no cutscene
long g_skip_outside_told = 0;
double g_skip_dots_next = 0;
long g_skip_lines = 0;
SceneKey g_scene_key;
PadSpent g_pad_spent;
BackEdge g_back_edge;
PressLog g_presses;
bool g_pad_down[22] = {};
bool g_ptr_menu_was = false;
bool g_ptr_press_was = false;
float g_ptr_u = 0, g_ptr_v = 0;
bool g_skip_spent[2] = {false, false};  // 1.0.1: this pull of the trigger began away from the cutscene's Skip: it never skips
long g_spent_logged = 0, g_ptr_presses = 0;
bool g_menu_fight = false;  // the Menu button's press in a fight (menu_guard.h: a hold or two taps)
int g_pointer_hand = 1;
bool g_on_screen = false;
GLuint g_blit_fbo = 0;
long g_frames = 0;
double g_last_stats = 0;

// ---------------------------------------------------------------------------------------------------------------
// Java

bool static_bool(JNIEnv* env, jclass cls, jfieldID fid, bool fallback) {
    if (cls == nullptr || fid == nullptr) {
        return fallback;
    }
    const bool v = env->GetStaticBooleanField(cls, fid) != JNI_FALSE;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return fallback;
    }
    return v;
}

jclass global_class(JNIEnv* env, const char* name) {
    jclass local = env->FindClass(name);
    if (local == nullptr) {
        env->ExceptionClear();
        LOGW("vr: class %s not found", name);
        return nullptr;
    }
    auto global = static_cast<jclass>(env->NewGlobalRef(local));
    env->DeleteLocalRef(local);
    return global;
}

jfieldID static_field(JNIEnv* env, jclass cls, const char* name, const char* sig) {
    if (cls == nullptr) {
        return nullptr;
    }
    jfieldID f = env->GetStaticFieldID(cls, name, sig);
    if (f == nullptr) {
        env->ExceptionClear();
        LOGW("vr: field %s not found", name);
    }
    return f;
}

// ---------------------------------------------------------------------------------------------------------------
// The game's input

void hid(JNIEnv* env, int code, double value) {
    if (code < 1 || code > 21 || g_nat.hid_event == nullptr || !g_announced || !game_ready()) {
        return;
    }
    if (g_sent_valid[code] && g_sent[code] == value) {
        return;
    }
    g_sent[code] = value;
    g_sent_valid[code] = true;
    EngineGuard lock;  // Revived 1.10's lock: never while the game pauses or resumes (core/host.h)
    g_nat.hid_event(env, g_hid_bridge, code, value);
}

void touch(JNIEnv* env, int action, int x, int y) {
    if (g_nat.touch != nullptr && game_ready()) {
        EngineGuard lock;
        g_nat.touch(env, g_gl_lib, action, x, y, 0);
    }
}

void touch_release(JNIEnv* env) {
    if (g_touch_down) {
        touch(env, 0, g_touch_x, g_touch_y);
        touch(env, 0, -2000, -2000);
        g_touch_down = false;
    }
}

void key(JNIEnv* env, bool down, int code) {
    auto fn = down ? g_nat.key_down : g_nat.key_up;
    if (fn != nullptr && game_ready()) {
        EngineGuard lock;
        fn(env, g_gl_lib, code);
    }
}

void release_all(JNIEnv* env) {
    for (int code = 1; code <= 21; code++) {
        hid(env, code, 0.0);
    }
    touch_release(env);
    if (g_back_down) {
        key(env, false, 4);
        g_back_down = false;
    }
}

// The controller is told to the game once it listens for one (its controller system up).
void announce(JNIEnv* env) {
    if (!game_ready() || g_fid_listening == nullptr) return;  // its controller code not up yet (or not found: never)
    const bool listening = static_bool(env, g_std_hid, g_fid_listening, false);
    if (!g_announced && listening && g_nat.hid_connected != nullptr) {
        crash::Phase phase("vr: telling the game a controller is connected (its NativeControllerConnected)");
        LOGI("vr: the game listens for a controller (after %ld of its frames): telling it the Touch controllers are one",
             g_game_steps);
        jstring name = env->NewStringUTF("Xbox Wireless Controller");
        {
            EngineGuard lock;
            g_nat.hid_connected(env, g_hid_bridge, name);
        }
        env->DeleteLocalRef(name);
        g_announced = true;
        std::fill(std::begin(g_sent_valid), std::end(g_sent_valid), false);
        LOGI("vr: the Touch controllers are the game's controller");
    } else if (g_announced && !listening) {
        release_all(env);
        if (g_nat.hid_disconnected != nullptr) {
            EngineGuard lock;
            g_nat.hid_disconnected(env, g_hid_bridge);
        }
        g_announced = false;
        LOGI("vr: the game stopped listening for a controller");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The port's own state beyond the game's input

Motion g_motion;
Overlay g_overlay;
PhoneRenderer g_phone_gl;         // 0.6.4: Spider-Man's phone in his hand, drawn in each eye (vr/phone.h)
bool g_played = false;            // 3D play was seen this run (the phone is for menus after it)
bool g_told_waits = false;        // 1.0.1 (item 53): a film, the pause or the VR options are up: play's hints and the crime's buzz wait
OnceSo g_hint_once[4];            // 1.0.1 (item 53): he did what a hint teaches: his web climbed, the wrist map, the phone, the sense
int g_view_choice = 0;            // 0 the setting's 3D camera, 1 the other 3D camera, 2 the big screen (both sticks)
bool g_first_person = false;      // this frame's 3D is first person
bool g_third_play = false;        // 1.0.1 (item 76): ... is play, with the view chosen third person
bool g_fp_told_lost = false;
bool g_own_yaw_set = false;
bool g_yaw_sign_known = false;
float g_yaw_sign = 1;
// the frame's views, for the matrices made from the frame's own camera (corr_from_camera)
Pose g_frame_rel[2];
Pose g_frame_centre;              // first person: the eyes' centre against the anchor (the view the engine is given)
Pose g_frame_rel_c[2];            // ... and each eye against it
bool g_frame_owned = false;       // the frame's camera is the one the hook gave the engine
// the log: his movement against the stick (does the game take the stick against its own camera?)
float g_move_last[3] = {};
bool g_move_last_valid = false;
double g_move_err_own = 0, g_move_err_game = 0;
int g_move_samples = 0;
float g_frame_fov[2][4];
bool g_frame_3d = false;
// the frame's hands (fingers, and held back where they touched last frame), for Spider-Man's own arms (skin_ik)
HandInput g_frame_hand[2];
bool g_frame_hands_valid = false;
// 0.5.3: the body's gestures counted for the 10 s log (what fired, what the hands did)
struct GestureCount {
    long punches = 0, thwips = 0, counters = 0, dodges = 0, swings = 0, frames = 0, fist_frames = 0;
    double peak_sum = 0, peak_least = 0, peak_most = 0;  // 0.6.0: the punches' stroke speeds (m/s): the threshold's data
    long leans_back = 0, leans_blow = 0;  // 1.0.1 (move87): leans that were no dodge because of a blow (MotionEvents.lean_kept)
    long peaks = 0;  // 0.6.5: strokes whose peak is in them (taken as each fist stops: a punch may go to the game sooner)
};
GestureCount g_gest;
// 0.6.0: what the game did over the 10 s log's window (game_events: its hooks), and how the gestures turned out: a punch
// or thwip followed by a blow of his landing within 1 s (the time between, ms), the game's pick aimed by each hand
struct GameCount {
    long given = 0, taken = 0, sense = 0, landings = 0, swing_webs = 0, shots[2] = {}, heavy = 0, counters = 0,
         steps = 0, aimed[2] = {}, strikes = 0, strikes_landed = 0;
    long sided = 0, behind = 0;  // 0.6.5 (haptic_direction): warnings and blows felt on a side or ahead, behind
    double land_ms_sum = 0, land_ms_most = 0;
};
GameCount g_gc;
// The punches and thwips not yet followed by a landed blow, oldest first (0.6.5: each its own time; until then a second
// strike put its time over the first's, and quick punches were undercounted)
struct StrikeTimes {
    double at[8] = {};
    int n = 0;
    void push(double t) {
        if (n == 8) {
            std::copy(at + 1, at + 8, at);
            n--;
        }
        at[n++] = t;
    }
    void drop_before(double t) {
        int k = 0;
        while (k < n && at[k] < t) k++;
        std::copy(at + k, at + n, at);
        n -= k;
    }
    double pop() {
        const double t = at[0];
        std::copy(at + 1, at + n, at);
        n--;
        return t;
    }
};
StrikeTimes g_gc_strikes;
long g_ik_posed_frames[2] = {0, 0}, g_ik_head_hidden = 0, g_ik_frames = 0;
// 0.6.0: his whole body over the 10 s log's window (skin_ik Status: body, turned, head_off)
long g_ik_body_frames = 0;
// 0.6.0: how near his drawn hands came to the controllers (the IK's accuracy): his posed wrist against the hand's target
// wrist (cm) and his hand's line (wrist to the middle finger) against the target's fingers (degrees), each hand, over the
// 10 s log's window, in frames that arm followed
glx::skin::Targets g_last_targets;
// 0.6.5 the phone's selfie lens (the Camera app's lens over the glass): now and then a frame is drawn from it instead of
// the eyes (plan_camera, corr_from_camera; glx::hold_eyes: the eyes keep the last frame's pictures, the left one put back
// from g_selfie_keep). First person only; the viewfinder only while he stands still (a held frame is a frame shown twice),
// the shutter at once.
bool g_selfie_next = false, g_selfie_now = false;
Pose g_selfie_lens;  // tracking: the lens (phone_front_lens) this frame
double g_selfie_at = -10;
GLuint g_selfie_keep_tex = 0, g_selfie_keep_fbo = 0;
int g_selfie_keep_w = 0, g_selfie_keep_h = 0;
bool selfie_possible();
// 0.6.9 (selfie_live; the owner's 0.6.8: the selfie view "starts running at like a low choppy frame rate ... make sure they
// both run equally"): the selfie lens LIVE. Each frame of the eyes his own draws go once more into the lens's picture (the
// GL layer's set_lens, after the right eye's replay: no frame of the eyes is taken); the Camera's picture is that over the
// world behind him (PhoneRenderer::compose_selfie). That world comes from a held frame drawn from the lens WITHOUT him, wide
// (a seed: glx::hold_without_him), when the lens opens, then while he stands still every 3 s, or 1 s after the lens has
// turned off the seed's middle or he has moved 1.5 m from it. Off (option selfie_live), its picture missing 30 frames
// running (0.6.8's way for 3 s, then tried again), or the layer's lens picture or the phone's shader failed: 0.6.8's way.
bool g_selfie_live = false;                              // this frame: his draws into the lens's picture
bool g_selfie_seed = false, g_selfie_seed_next = false;  // this (next) held frame: a seed of the backdrop, without him
bool g_back_fresh = false;   // the backdrop is of this opening of the lens (closed: the next opening seeds at once)
double g_seed_asked = -100;  // when the last seed was asked for
double g_seed_k_new[9] = {}, g_back_k[9] = {};  // a seed's camera: world directions to its clip x, y, w (row-major)
float g_seed_at_new[3] = {}, g_back_at[3] = {};  // and its place (world)
bool g_seed_k_new_ok = false, g_back_k_ok = false;
float g_selfie_h[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // this frame: the lens's clip x, y, 1 to the backdrop's (column-major)
bool g_selfie_stale = true;  // the lens looks off the backdrop's middle, or he is 1.5 m from where it was taken
int g_selfie_misses = 0, g_selfie_misses_streak = 0;  // (the streak: fallbacks with no live picture between)
double g_selfie_old_until = 0;  // 0.6.8's way until then
bool g_selfie_live_told = false, g_selfie_fail_told = false;
long g_selfie_live_frames = 0, g_selfie_seeds = 0, g_selfie_fallbacks = 0;
bool selfie_live_way(double now);
bool g_gl_frame_open = false;  // between glx::begin_frame and end_frame (the camera seen in it is the frame's own)
double g_hand_err_sum[2] = {}, g_hand_err_most[2] = {}, g_hand_turn_sum[2] = {}, g_hand_turn_most[2] = {};
long g_hand_err_n[2] = {};
float g_ik_turned_most = 0, g_ik_head_off_most = 0;
// 0.6.1: his arm's reach as stretched (game units, shoulder to wrist; his own is 44.1 cm), and the bend between his
// forearm and hand in the settled frames (degrees), each hand, for the 10 s log
float g_ik_reach = 0;
long g_ik_bend_n[2] = {};
double g_ik_bend_sum[2] = {};
float g_ik_bend_most[2] = {};
// the comfort
float g_vignette = 0;
float g_blink = 0;
bool g_cam_motion_valid = false;
float g_cam_last_pos[3] = {};
float g_cam_last_yaw = 0;
// the phone
bool g_poke_down = false;
int g_pointer_lock = -1;          // the hand the pointer must be (the phone's other hand), -1 either
// the last 3D picture of each eye, small, behind the phone
GLuint g_snap_tex[2] = {0, 0};
GLuint g_snap_fbo[2] = {0, 0};
int g_snap_w = 0, g_snap_h = 0;
bool g_snap_valid = false;
long g_snap_serial = 0;      // 1.0.1 (vr/still_picture.h): a new one each snapshot
StillPicture g_still;
long g_still_kept = 0;
long g_snap_tick = 0;
// 0.6.4 the game held while the Quest menu is up (hold_frame): since when (-1 not held), its frames; the last frame
// showed the eyes (3D)
double g_held_since = -1;
long g_held_frames = 0, g_holds = 0;
bool g_eyes_last = false;
// 0.6.4 the stall watchdog (GameHooks.java's): the game's thread's last time in the port's frame, for the Java side
jclass g_hooks = nullptr;
jfieldID g_fid_hooks_frame = nullptr;
// CPU time of the frame's parts (ms, summed since the last 10 s line): the game's step (its update and draw calls,
// recorded), the replay (the right eye) and the port's work after it, the frame to the headset
double g_t_step = 0, g_t_end = 0, g_t_finish = 0;
std::vector<float> g_t_ms;  // 0.6.9 (multiview R2): each 3D or flat frame's step and the port's work (ms), for p50 / p90 / p99
// 0.6.0: the game's step alone (its update and draw calls), for the log: the longest in 10 s, how many over 20 and 50 ms,
// the steps before the first 3D frame (the loading: the recompiled engine's sign), every step over 250 ms (at most 60)
double g_step_most = 0, g_steps_ms_total = 0, g_first_3d_at = -1;
LogRoom g_steps_slow_room;
long g_steps_over20 = 0, g_steps_over50 = 0, g_steps_slow_told = 0;
// 1.0.1 (item 59, perf87): what the steps over 40 ms were made of, and which core the game's thread ran on, how fast
struct LongSteps {
    long n = 0, made[3] = {};
    double ms = 0, own = 0, part[3] = {};
    long on_core[8] = {}, steps = 0, clocks = 0;
    double ghz = 0, ghz_most = 0, read_at = -1;
    void step(double took, const glx::StepCost& c, double now, double worked) {
        steps++;
        if (took > 40.0) {
            n++, ms += took, own += worked;
            for (int k = 0; k < 3; k++) part[k] += c.ms[k], made[k] += c.n[k];
        }
        const int core = sched_getcpu();
        if (core >= 0 && core < 8) on_core[core]++;
        if (core < 0 || now - read_at < 0.5) return;
        read_at = now;  // (twice a second: a small file read)
        char path[96];
        std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", core);
        if (FILE* f = std::fopen(path, "r")) {
            long khz = 0;
            if (std::fscanf(f, "%ld", &khz) == 1 && khz > 0) clocks++, ghz += khz * 1e-6, ghz_most = std::max(ghz_most, khz * 1e-6);
            std::fclose(f);
        }
    }
    void tell() {
        char cores[160] = "";
        for (int i = 0; i < 8; i++) {
            const size_t at = std::strlen(cores);
            if (on_core[i] > 0) std::snprintf(cores + at, sizeof cores - at, "%s%d: %.0f%%", at > 0 ? ", " : "", i, 100.0 * static_cast<double>(on_core[i]) / static_cast<double>(std::max(1L, steps)));
        }
        LOGI("1.0.1 the long steps over 10 s: %ld of %ld over 40 ms, %.0f ms in all (the thread worked %.0f of them and waited the rest): %.0f ms "
             "making shaders (%ld), %.0f textures (%ld), %.0f buffers (%ld), the rest the game's own code and its draws; the game's thread on core %s; "
             "that core at %.2f GHz on average (%.2f at most; 0: not told here)", n, steps, ms, own, part[0], made[0], part[1], made[1], part[2], made[2],
             cores, clocks > 0 ? ghz / static_cast<double>(clocks) : 0.0, ghz_most);
        const double keep = read_at;
        *this = LongSteps{};
        read_at = keep;
    }
} g_long_steps;

// 1.0.1 (item 59, keep91): the processor time this thread has used (ms): a step's own beside its length tells working from waiting
double thread_cpu_ms() {
    timespec t{};
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) == 0 ? static_cast<double>(t.tv_sec) * 1000.0 + static_cast<double>(t.tv_nsec) * 1e-6 : 0.0;
}
long g_t_frames = 0;             // the snapshot is kept every 8th 3D frame (two half-size blits a frame saved)
// the HUD panel in 3D: where it hung last frame (tracking space; the markers' plane) and how many drawn frames the
// game drew nothing on it (hidden after 10: no copy, no layer)
Pose g_hud_last;
bool g_hud_last_valid = false;
float g_hud_last_w = 0, g_hud_last_h = 0;
int g_hud_empty_frames = 0;
Pose g_snap_pose[2];
float g_snap_fov[2][4];
// the views the eyes' targets were last drawn from
Pose g_drawn_pose[2];
float g_drawn_fov[2][4];
Quat g_drawn_turn[2];  // 1.0.1 (the review, session 88): that view's turn against eye e's own (the camera is pitched to the middle of the rows)
int g_drawn_dots[2][2] = {};  // 0.6.5: the columns of the eyes' targets that view is of (first, one past the last)
bool g_drawn_valid = false;
// 0.6.4: how the frame's camera draws were made for the eyes (corr_from_camera's last call of the frame; vr/eye_frustum.h):
// the views the headset is given follow it
enum EyesWay {
    kWayNone = 0,
    kWayGameFrustum,  // the game's own frustum from each eye's place (stereo; the camera the hook gave the engine)
    kWayEyeFrustum,   // each eye's own frustum and turn (0.6.3's: a camera the hook left as the game had it, Eye test 5)
    kWayGameOwn,      // the game's own picture, nothing done to it (Eye test 4)
};
struct EyesFrame {
    int way = kWayNone;
    bool owned = false;      // the camera the hook gave the engine (its frame: g_frame_centre)
    bool mono = false;       // the game's frustum with no offset: the projection's y sign not known yet
    float fov[4] = {};       // the camera's own frustum (game_frustum_fov)
    Quat to_cam[2];          // each eye's turn against the camera (g_frame_rel_c): the camera's = the eye's * conj
    float offset_cm = 0;     // half the eyes' distance the pictures were drawn apart
    bool flip_x = false, flip_y = false;  // the scene's framebuffer against the picture (the projection's sx, sy < 0)
    // 0.6.5: the columns of the one frustum's picture each eye sees (gl/scene_size.h eye_dots): what the headset is given
    // (0.6.6: the game draws all of it all the same). `part` false: the whole picture.
    bool part = false;
    int dots[2][2] = {};
    // 0.6.9 (multiview R3, option eye_frustum): each eye drawn with its own off-axis frustum, its columns alone (`dots`, of
    // the one frustum's picture `crop` dots wide, as it would have been drawn): the scene's pictures are as wide as an
    // eye's columns, the eye's matrix maps them onto the whole of it (crop_map). 0: not this frame.
    int crop = 0;
};
EyesFrame g_eyes_frame;
// 0.6.5 the eyes' pictures' sizes (the Resolution option): the scene's, and the columns of it an eye is handed, made as the
// game starts from the eyes' pictures' size and the headset's fields of view (the last run's, kept in a file: they are not
// known before its first frame; a Quest 3's the first time).
glx::SceneSize g_scene_px;
int g_res_want = 0;    // 0.6.7: the Resolution chosen in the headset's VR menu, waiting to be made (0: none; apply_resolution)
double g_res_due = 0;  // when (a few clicks in a row make it once)
// 0.6.7 (res42): the last live change, for the first count of the eyes' drawn dots after it (eyes_dots): the frame it was
// made before, the Resolution and each eye's picture before and after (-1: none waiting)
long g_res_changed_frame = -1;
int g_res_changed[2][3] = {};  // {percent, eye width, eye height}: before, after
int g_hand_w = 0;
// 0.6.9 (multiview R3, option eye_frustum): the scene's pictures are made only as wide as the columns an eye is handed
// (g_hand_w of g_scene_px.w, the one frustum's picture as 0.6.8 drew it): each eye drawn with its own off-axis frustum
// (corr_from_camera: crop_map). Made again between two frames when it changes (apply_eye_frustum): the option, the eye
// guard KEEPING an older way (its level 1 or 2: 0.6.8's way exactly), the Resolution.
bool g_crop_sized = false;
long g_crop_frames = 0, g_crop_whole = 0;  // 3D frames of the 10 s: each eye's own frustum; the whole picture instead
bool g_crop_told = false;
float g_sized_fov[2][4] = {{-0.9425f, 0.6981f, 0.7679f, -0.9599f}, {-0.6981f, 0.9425f, 0.7679f, -0.9599f}};
bool g_fov_kept = false;
glx::EyeCorners g_eye_corners;  // plan_eyes' of this frame
glx::EyesFrustum g_eyes_frustum;
// 0.6.6: what the pictures have to spare this frame, by the head's turn (gl/scene_size.h SpareView), and the watch over
// them (vr/eye_guard.h; what it has proven is kept for this version: files/vr_eye_guard.txt)
glx::SpareView g_spare;
quest::Quat g_spare_head;
std::int64_t g_spare_at = 0;
long g_spare_frames = 0, g_spare_wide = 0;  // 1.0.1: 3D frames since the last 10 s line, those drawn wide (softer)
// 1.0.1 (item 54, vr/picture_log.h): the "1.0.1 picture ..." lines: the window of the headset's counters last told, the
// chain told once, the 3D frames of this window at the tight margin / at 6 / wider, short frames at the tight margin
long g_pic_seq = 0;
bool g_pic_chain_told = false;
long g_pic_at[3] = {};
long g_pic_short_tight = 0;
MarginGuard g_margin_guard;  // 1.0.1 (item 54): Edge margin Auto back to 6 degrees should the lens see past it
bool g_scene_tight = false;  // 1.0.1 (item 54): the scene's pictures were sized for the tight view (size_scene)
EyeGuard g_eye_guard;
// 0.6.10 (vis67, vr/dark_cover.h, option dark_stage): the menus' calm place under a black picture of the game's (its first
// cutscene opens with ~5 s of black; a fade), and under the first frames of 3D after the calm place alone
DarkCover g_dark;
WebColourHold g_web_colour;  // 0.6.11 (v68): the suit's web colour from the first web (vr/web_colour.h)
DarkCoverGl g_dark_gl;
float g_dark_yaw = 0;             // the calm place's turn while it covers: the head's as it began (it stays still)
// (0.6.10 rev67b: the turn the menus' calm place was shown at last (non-3D frames); a cover assumed as 3D begins after the
// calm place alone keeps it, so the calm place does not jump round at that change)
float g_stage_yaw = 0;
bool g_prev_stage_only = false;   // the last frame drawn showed the calm place alone (no eyes' pictures): loading, a wait
bool g_prev_3d = false;
long g_dark_from = 0;             // counts of frames before this one say nothing to the cover (3D begun after the calm place)
long g_dark_lines = 0;
// 0.6.10 (vis67, vr/view_edge.h; the owner's 0.6.9 point 7, a black box at the bottom): how far each lens's view at the
// frame reached past the picture given to it (out of it is black), counted for the 10 s line
EdgeCount g_edge;
long g_eye_guard_since = 0;  // the frame its level changed
double g_dots_next = 0, g_dots_told = -100;
bool g_dots_scene = false;
// the eyes over 10 s (the line "vr: the eyes over 10 s")
long g_eyes_frames[4] = {};
long g_eyes_mono = 0;
// 0.6.10 (vis67): of the game's-frustum frames, those whose eyes drew their own columns of it (option eye_frustum: each eye
// its own off-axis frustum, crop_eyes), and those handed columns of the one picture (0.6.6's way)
long g_eyes_cropped = 0, g_eyes_columns = 0;
long g_eyes_corrected = 0, g_eyes_plain = 0, g_eyes_plain_depth = 0, g_eyes_drawn = 0;
long g_eyes_own_rewrites = 0;  // 0.6.5: the game's writes over the layer's own uniforms (gl_layer on_uniform)
long g_eyes_early = 0;         // 0.6.6: camera draws before the frame's camera was seen (gl_layer.h early_draws)
int g_eyes_cameras = 0;        // ... the most cameras a frame's matrices were made from
float g_eyes_fov_h = 0, g_eyes_fov_v = 0;
// 0.6.6 (eyes_dots): the frame, size and columns of the count of the eyes' drawn dots that was begun
long g_dots_frame = 0;
int g_dots_size[2] = {}, g_dots_cols[2][2] = {};

enum Feel { kFeelCombat, kFeelSwing, kFeelTouch, kFeelMenu, kFeelSound };

// the hand that last punched or thwipped, and when: a blow that lands is felt in it
int g_strike_hand = -1;
double g_strike_time = 0;

// Whether that kind of feel is on (the haptics, their strength above 0, and the kind's own option).
bool feel_on(Feel kind) {
    if (!g_settings.haptics || g_settings.haptic_strength <= 0) return false;
    return kind == kFeelCombat  ? g_settings.haptic_combat
           : kind == kFeelSwing ? g_settings.haptic_swing
           : kind == kFeelTouch ? g_settings.haptic_touch
           : kind == kFeelSound ? g_settings.haptic_sound
                                : g_settings.haptic_menu;
}

playlog::Feels g_feels;  // 1.0.1 (item 88, play_log.h): what each hand was given, for the log
void haptic(int hand, float strength, float seconds, Feel kind = kFeelMenu) {
    if (g_headset == nullptr) return;
    if (!feel_on(kind)) return strength > 0.01f ? g_feels.refused(kind) : void();
    const float s = std::clamp(strength * g_settings.haptic_strength, 0.0f, 1.0f);
    if (s > 0) g_feels.given(hand == 0 ? 0 : 1, kind, s);  // 1.0.1 (item 88)
    g_headset->haptic(hand == 0 ? quest::kLeft : quest::kRight, s, seconds, 0);
}

// A felt clip, as Arkham Shadow's motion combat plays them (the owner's Arkham Knight VR: akvr_combat_tuning.json): full
// strength for `hold` seconds, then fading to nothing over `fade`, sent a frame at a time. A stronger clip takes the
// hand from a weaker one still playing; a weaker one never cuts a stronger short.
struct Clip {
    double start = -1;
    float amp = 0, hold = 0, fade = 0;
    Feel kind = kFeelCombat;
    float at(double now) const {
        if (start < 0) return 0;
        const float t = static_cast<float>(now - start);
        if (t < hold) return amp;
        if (fade > 0 && t < hold + fade) return amp * (1.0f - (t - hold) / fade);
        return 0;
    }
};
Clip g_clip[2];
// 0.6.1: under the clips, what a hand feels steadily this frame (set before clips_frame, 0 when nothing): [0] the touch
// (the hand pushed into a surface: stronger the further, body_state.h touch_strength), [1] the web's pull while the game
// swings him (pulsed, stronger the faster he swings). The strongest of them and the clip playing whose options are on
// is sent: one haptic a hand a frame (a second one would replace the first).
struct Floor {
    float amp = 0;
    Feel kind = kFeelTouch;
};
Floor g_floor[2][6];  // ([5] 1.0.1, item 65: who hangs on his web or in his hand) ([2] 0.6.3: the wind of a dive; [3] 0.6.4: the Spider-Sense; [4] 0.6.5: a hold on a wall)
// 0.6.3 the 10 s log: the webs (each hand's lines seen flying, holding, frames a strand was drawn), what was felt
long g_web_shot_n[2] = {}, g_web_held_n[2] = {}, g_strand_frames[2] = {}, g_tugs = 0, g_sound_blows = 0, g_wind_frames = 0;
float g_weights_most = 0;
// the 10 s log: the touch's strength felt (frames above 0, its sum and most), each hand
long g_touch_n[2] = {};
double g_touch_sum[2] = {};
float g_touch_most[2] = {};
long g_tension_frames = 0;
float g_tension_most = 0;
// 0.6.5 the game's own events felt (event_feel.h, option haptic_events), in time; and the 10 s log's numbers of them
EventFeelPlayer g_ev_player;
long g_ev_seen[kEvKinds] = {}, g_ev_placed = 0, g_ev_felt = 0, g_ev_runs = 0;

combat_feel::Accents g_accents;  // 1.0.1 (session 87): a prompt's tick, the Spider-Sense's side, felt after a landing's clip
void clip(int hand, double now, float amp, float hold, float fade, Feel kind = kFeelCombat) {
    if (hand < 0 || hand > 1) return;
    Clip& c = g_clip[hand];
    if (c.at(now) > amp) return;
    c.start = now;
    c.amp = amp;
    c.hold = hold;
    c.fade = fade;
    c.kind = kind;
}

// Foveated rendering (0.4.0: the GL layer puts it on the game's scene). Dynamic (the option, on by default): from the
// most the option allows, one level down after each 3 s with no frame missed, one level up (never past the option's)
// as soon as frames are missed while the frame's CPU work is within its time (the graphics chip is what is late, and
// foveation is what helps it). Never below low while dynamic.
// 1.0.1 (items 49, 50): "the frame's CPU work is within its time" was against ONE display period, so under SpaceWarp
// (two) it never was and the level never came back up in play (pass82 A4): now the graphics chip's own time a game frame
// (the headset's counter, its mean over the 0.5 s) against the frame's real budget (vr/clarity.h fov_step).
int g_fov_level = -1;
double g_fov_window = -1, g_fov_calm_since = 0;
double g_fov_room_since = 0;  // 1.0.1 (item 54, fov_room): since when the GPU has had room (vr/clarity.h fov_step_room)
long g_fov_missed_mark = 0;
double g_fov_gpu_sum = 0;  // 1.0.1: the GPU counter's readings this window (their mean: fov_step's gpu_ms)
long g_fov_gpu_n = 0;
bool g_fov_told = false;   // 1.0.1: the way it decides, logged once (the counter's first reading, or 20 windows without)
int g_fov_windows = 0;

void update_foveation(const quest::FrameInfo& fi, double now) {
    const int most = std::clamp(g_settings.foveation, 0, 4);
    if (g_fov_level < 0 || !g_settings.foveation_dynamic || most == 0) {
        g_fov_level = most;
        g_fov_window = -1;
    } else if (g_fov_window < 0) {
        g_fov_window = now;
        g_fov_calm_since = now;
        g_fov_room_since = now;
        g_fov_missed_mark = g_headset->displays_missed();
    } else if (now - g_fov_window >= 0.5) {
        const long missed = g_headset->displays_missed() - g_fov_missed_mark;
        const double period = 1.0 / std::max(60.0f, g_headset->display_refresh());
        const double gpu_ms = g_fov_gpu_n > 0 ? g_fov_gpu_sum / static_cast<double>(g_fov_gpu_n) : 0.0;
        const int periods = g_headset->frame_periods();
        const int was = g_fov_level;
        // (1.0.1 item 54: fov_step itself, or with the option fov_room off while the GPU has room)
        const FovStep st = fov_step_room(g_fov_level, most, now, g_fov_calm_since, g_fov_room_since, g_settings.fov_room,
                                         missed, gpu_ms, g_headset->last_work_seconds(), period, periods);
        g_fov_level = st.level;
        if (!g_fov_told && (gpu_ms > 0.0 || ++g_fov_windows >= 20)) {
            g_fov_told = true;
            LOGI("vr: 1.0.1 dynamic foveation: %s (at most %d, the option%s; %s)",
                 gpu_ms > 0.0 ? "by the graphics chip's own time a frame against the frame's budget (up over 80% with "
                                "displays missed or over 95%, down after 3 s under 69% or on time)"
                              : "the headset gives no GPU counter: by the frame's work against its budget",
                 most, g_settings.foveation_auto ? " Auto by headset" : "",
                 g_settings.fov_room ? "off while the GPU is under 65% of the frame for 3 s (fov_room)" : "never under Low");
        }
        if ((g_fov_level == 0) != (was == 0)) {  // 1.0.1 (item 54): each switch of foveation off / back, said
            TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 picture: foveation %s (the graphics chip %.1f ms of the frame's %.1f; "
                            "option fov_room%s)", g_fov_level == 0 ? "OFF, every dot whole: the chip has room"
                                                                   : "back on at Low: the chip is busy",
                            gpu_ms, st.budget_ms, g_settings.fov_room_auto ? " Auto by headset" : "");
        }
        if (g_fov_level != was) {
            TVR_LOG_LIMITED(40, kInfo, "vr: dynamic foveation %d -> %d (%ld frames missed in 0.5 s; 1.0.1: the graphics "
                            "chip %.1f ms of the frame's %.1f: %s)", was, g_fov_level, missed, gpu_ms, st.budget_ms,
                            st.late ? "late" : "time to spare");
        }
        g_fov_window = now;
        g_fov_missed_mark = g_headset->displays_missed();
        g_fov_gpu_sum = 0;
        g_fov_gpu_n = 0;
    }
    if (g_settings.foveation_dynamic) {  // 1.0.1: this window's GPU readings (0: none)
        const double g = g_headset->last_gpu_ms();
        const double budget = 1000.0 / std::max(60.0f, g_headset->display_refresh()) * std::max(1, g_headset->frame_periods());
        if (fov_reading(g, budget)) {  // (1.0.1 item 107: a load's hitch is no frame)
            g_fov_gpu_sum += g;
            g_fov_gpu_n++;
        }
    }
    // each eye's straight-ahead point in its picture (its fields of view are not even about it)
    float focal[2][2] = {};
    const EyesFrame& ef = g_eyes_frame;
    const bool game_frustum = (ef.way == kWayGameFrustum || ef.way == kWayGameOwn) && ef.fov[1] > ef.fov[0] &&
                              ef.fov[2] > ef.fov[3];
    for (int e = 0; e < 2 && game_frustum; e++) {
        // 0.6.4 the game's frustum: the eye's own straight ahead in it (the eye turned against the camera), in the scene
        // framebuffer's orientation (upside down where the projection flips y, mirrored where it flips x)
        const Vec3 d = quest::rotate(ef.to_cam[e], Vec3{0, 0, -1});
        const float l = std::tan(ef.fov[0]), r = std::tan(ef.fov[1]), u = std::tan(ef.fov[2]), dn = std::tan(ef.fov[3]);
        if (!(d.z < -1e-3f)) continue;
        float fx = (2.0f * (d.x / -d.z) - (r + l)) / (r - l);
        const float fy = (2.0f * (d.y / -d.z) - (u + dn)) / (u - dn);
        // 0.6.9 (R3, each eye its own frustum): the point where the eye's own picture has it (its columns of the one
        // frustum's picture over the whole of the scene's: never mirrored then)
        float a = 1, b = 0;
        if (ef.crop > 0 && glx::crop_map(ef.dots[e][0], ef.dots[e][1], ef.crop, a, b)) fx = a * fx + b;
        focal[e][0] = std::clamp(ef.flip_x ? -fx : fx, -1.0f, 1.0f);
        focal[e][1] = std::clamp(ef.flip_y ? -fy : fy, -1.0f, 1.0f);
    }
    for (int e = 0; e < 2 && !game_frustum; e++) {
        const float l = std::tan(fi.fov[e][0]), r = std::tan(fi.fov[e][1]);
        const float u = std::tan(fi.fov[e][2]), d = std::tan(fi.fov[e][3]);
        focal[e][0] = r - l > 0.0f ? -(r + l) / (r - l) : 0.0f;
        focal[e][1] = u - d > 0.0f ? -(u + d) / (u - d) : 0.0f;
    }
    glx::set_foveation(g_eye_guard.level >= 2 ? 0 : g_fov_level, focal);
}
// 1.0.1 (perf87): where a direction of eye `e` (its own frame) is in the scene's own picture, -1..1 across and up: the way
// update_foveation finds its straight ahead. false: behind it, or the picture is not known to be this eye's own (the game's
// frustum only, the projection's signs known, no eye test).
bool scene_place(int e, const Vec3& dir, float& x, float& y) {
    const EyesFrame& ef = g_eyes_frame;
    if (ef.way != kWayGameFrustum || ef.mono || g_settings.eye_test != 0) return false;
    const Vec3 d = quest::rotate(ef.to_cam[e], dir);
    const float l = std::tan(ef.fov[0]), r = std::tan(ef.fov[1]), u = std::tan(ef.fov[2]), dn = std::tan(ef.fov[3]);
    if (!(d.z < -1e-4f) || !(r - l > 0.0f) || !(u - dn > 0.0f)) return false;
    x = (2.0f * (d.x / -d.z) - (r + l)) / (r - l);
    y = (2.0f * (d.y / -d.z) - (u + dn)) / (u - dn);
    float a = 1, b = 0;
    if (ef.crop > 0 && glx::crop_map(ef.dots[e][0], ef.dots[e][1], ef.crop, a, b)) x = a * x + b;
    x = ef.flip_x ? -x : x, y = ef.flip_y ? -y : y;
    return true;
}

void clips_frame(double now, double frame_seconds) {
    for (int h = 0; h < 2; h++) {
        Clip& c = g_clip[h];
        if (combat_feel::Buzz b; g_accents.take(h, now, c.at(now), b)) clip(h, now, b.amp, b.hold, b.fade);
        float a = c.at(now);
        if (a <= 0.02f) {
            c.start = -1;
            a = 0;
        }
        Feel kind = c.kind;
        if (a > 0 && !feel_on(kind)) a = 0;  // its option off: a floor may still be felt
        for (const Floor& f : g_floor[h]) {
            if (f.amp > a && feel_on(f.kind)) a = f.amp, kind = f.kind;
        }
        if (a <= 0.02f) continue;
        // a little over a frame, so the next frame's update follows on without a gap
        haptic(h, a, static_cast<float>(std::max(0.02, frame_seconds * 1.6)), kind);
    }
}

// 0.6.3 the webs felt, after the owner's GameCube Spider-Man 2 VR (its web-swing.lua): the line's snap out of the
// wrist, the thump as it catches, the tug as it goes taut, its pull in the hand that holds it (what hangs on it in his
// weights: most at the bottom of the arc and in a fast turn; more when the player hauls on it), the snap of letting go.
WebTension g_tension[2];
void web_haptics(const quest::FrameInfo& fi, const MotionEvents& mev, bool play, double now, float dt);
void move_haptics(const MotionEvents& mev, bool play, double now);

void configure_motion() {
    MotionSettings m;
    m.gestures = g_settings.gestures;
    m.head_dodge = g_settings.head_dodge;
    m.palm_counter = g_settings.palm_counter;
    m.reach_prompts = g_settings.reach_prompts;
    m.slingshot = g_settings.slingshot;
    m.swing_steer = g_settings.swing_steer;
    m.swing_style = g_physics_on ? 0 : 1;  // (set again each frame: first person only)
    m.punch_speed = g_settings.punch_speed;
    m.punch_early = g_settings.combat_speed > 0;  // 0.6.5: a punch goes to the game as it counts (combat_speed.h)
    m.short_pulls = g_settings.quick_webs;  // 1.0.1 (M2)
    m.web_taps = g_settings.web_taps;  // 0.6.9 (inputs O)
    m.fight_long_web = g_settings.fight_long_web;  // 1.0.1 (session 93, web_hold.h)
    m.fist_contact = g_settings.combat_contact;  // 1.0.1 (item 51): each its own option, Off = 1.0.0's
    m.touch_only = g_settings.punch_touch;  // 1.0.1 (item 79)
    m.hand_swipes = g_settings.hand_swipes;  // 1.0.1 (item 89c)
    m.counter_strike = g_settings.counter_strike;
    m.finisher_motion = g_settings.finisher_motion;
    m.air_flip = g_settings.air_flip;
    m.turn = g_settings.turn;
    m.snap_degrees = g_settings.snap_degrees;
    m.turn_speed = g_settings.turn_speed;
    m.left_handed = g_settings.left_handed;
    m.deadzone = g_settings.deadzone;
    g_motion.configure(m);
}

// The controllers and the body to the game (motion.cpp); in a menu B is Android's back key, which its menus listen for.
MotionEvents gamepad(JNIEnv* env, const quest::FrameInfo& fi, const MotionInput& in) {
    PadOut out;
    const MotionEvents ev = g_motion.update(in, out);
    // 0.6.9 (inputs B, input_guard.h PadSpent): every button held down across a change of the scene (a menu opened or closed, a
    // cutscene began or ended, the VR options closed, focus back) is sent up and kept up until the port lets it go
    const int spent = g_pad_spent.filter(out.value, in.scene_changed);
    if (spent > 0 && ++g_spent_logged <= 80) {
        char names[96] = {};
        int used = 0;
        for (int code = 1; code <= 21; code++) {
            if (!pad_button(code) || !g_pad_spent.spent(code) || !g_pad_down[code]) continue;
            const int w = std::snprintf(names + used, sizeof(names) - used, "%s%s", used > 0 ? ", " : "", pad_name(code));
            if (w < 0 || used + w >= static_cast<int>(sizeof(names))) break;
            used += w;
        }
        LOGI("vr: the scene changed (%s) with %d of the game's buttons held (%s): each spent until let go", in.menus ? "a menu up"
             : in.play ? "play" : "a cutscene or a screen", spent, used > 0 ? names : "pressed this frame");
    }
    for (int code = 1; code <= 21; code++) {
        const bool down = pad_button(code) && out.value[code] > 0.5;
        if (down && !g_pad_down[code]) g_presses.add(in.now, pad_name(code));
        g_pad_down[code] = down;
        hid(env, code, out.value[code]);
    }
    // in a menu B is Android's BACK, but only a B pressed while the menu is up (0.6.9: logs 17 250.483, a B held from play
    // became BACK on the pause menu's first frame, its "go back to the Main Menu?")
    const bool b = (g_settings.left_handed ? fi.controls.y : fi.controls.b) && game_ready();
    const bool back = g_back_edge.update(b, in.menus, in.scene_changed);
    if (back && !g_back_down) {
        key(env, true, 4);
        g_back_down = true;
        g_presses.add(in.now, "BACK");
    } else if (!back && g_back_down) {
        key(env, false, 4);
        g_back_down = false;
    }
    return ev;
}

// ---------------------------------------------------------------------------------------------------------------
// Poses and matrices

Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 normalize(Vec3 a) {
    const float l = quest::length(a);
    return l > 1e-6f ? a * (1.0f / l) : Vec3{0, 0, 0};
}

// The rotation whose columns are the axes x, y, z (orthonormal).
Quat quat_from_axes(Vec3 x, Vec3 y, Vec3 z) {
    const float m00 = x.x, m11 = y.y, m22 = z.z;
    const float trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (y.z - z.y) / s;
        q.y = (z.x - x.z) / s;
        q.z = (x.y - y.x) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q.w = (y.z - z.y) / s;
        q.x = 0.25f * s;
        q.y = (y.x + x.y) / s;
        q.z = (z.x + x.z) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q.w = (z.x - x.z) / s;
        q.x = (y.x + x.y) / s;
        q.y = 0.25f * s;
        q.z = (z.y + y.z) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q.w = (x.y - y.x) / s;
        q.x = (z.x + x.z) / s;
        q.y = (z.y + y.z) / s;
        q.z = 0.25f * s;
    }
    return q;
}

void rotation_of(const Quat& q, float r[3][3]) {
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    r[0][0] = 1 - 2 * (y * y + z * z);
    r[0][1] = 2 * (x * y - z * w);
    r[0][2] = 2 * (x * z + y * w);
    r[1][0] = 2 * (x * y + z * w);
    r[1][1] = 1 - 2 * (x * x + z * z);
    r[1][2] = 2 * (y * z - x * w);
    r[2][0] = 2 * (x * z - y * w);
    r[2][1] = 2 * (y * z + x * w);
    r[2][2] = 1 - 2 * (x * x + y * y);
}

// The eye's pose against the anchor (the head at the recentre, its yaw), tracking's axes.
Pose relative_to_anchor(const Pose& p) {
    const Quat inv = quest::conjugate(quest::yaw_quat(g_anchor_yaw));
    return Pose{quest::rotate(inv, p.position - g_anchor_pos), inv * p.orientation};
}

// The world's up from the game camera's own up (each frame the hook saw it; a camera tipped more than 30 degrees off
// an axis, as in a cinematic's roll, does not vote): one axis and sign in 40 frames and in 90% of all votes.
void learn_world_up() {
    if (!player_head_seen() || g_up_vote_total >= 2000) return;  // in play only, and a check: enough after 2000
    const GameCam gc = engine_camera_game();
    static long s_voted = -1;
    if (!gc.valid || gc.frame < g_frames - 2 || gc.frame == s_voted) return;
    s_voted = gc.frame;
    const float len = std::sqrt(gc.up[0] * gc.up[0] + gc.up[1] * gc.up[1] + gc.up[2] * gc.up[2]);
    if (!(len > 1e-6f) || !std::isfinite(len)) return;
    int a = 0;
    for (int i = 1; i < 3; i++) {
        if (std::fabs(gc.up[i]) > std::fabs(gc.up[a])) a = i;
    }
    if (std::fabs(gc.up[a]) < 0.866f * len) return;
    g_up_votes[a][gc.up[a] > 0 ? 1 : 0]++;
    g_up_vote_total++;
    int best_a = 0, best_s = 0;
    for (int i = 0; i < 3; i++) {
        for (int s = 0; s < 2; s++) {
            if (g_up_votes[i][s] > g_up_votes[best_a][best_s]) {
                best_a = i;
                best_s = s;
            }
        }
    }
    const int v = g_up_votes[best_a][best_s];
    static bool s_told = false;
    if (!s_told && g_up_vote_total >= 120) {
        s_told = true;
        const bool same = best_a == g_up_axis && (best_s == 1) == (g_up_sign > 0);
        if (same) {
            LOGI("vr: the game's world is +Z up, as known (its camera's own up agrees in %d of %d frames of play)", v,
                 g_up_vote_total);
        } else {
            LOGW("vr: the game camera's own up says %c%c up in %d of %d frames of play, against the known +Z: kept +Z "
                 "(its up now %.2f %.2f %.2f)", best_s == 1 ? '+' : '-', "XYZ"[best_a], v, g_up_vote_total,
                 gc.up[0] / len, gc.up[1] / len, gc.up[2] / len);
        }
    }
}

// The matrix that takes a camera draw's clip position to eye `rel`'s (the eye against the anchor, metres, tracking's
// axes; `fov` left, right, up, down in radians): C = P_eye * H^-1 * L * P^-1 (gl_layer.h).
// The game camera's yaw about the world's up (radians, any zero), a turn to the left as the player sees it positive.
bool camera_yaw(const glx::Camera& cam, float& yaw) {
    if (!cam.valid || !g_up_known) return false;
    const int e1 = (g_up_axis + 1) % 3, e2 = (g_up_axis + 2) % 3;
    const float f = cam.forward;
    const float fx = f * cam.view.at(2, e1), fy = f * cam.view.at(2, e2);  // its forward, flat
    if (fx * fx + fy * fy < 0.01f) return false;                         // straight up or down
    if (!g_yaw_sign_known && g_projy_known) {
        // The engine's lookAt (0x7b7ae8) makes the picture's right = forward x up, so a turn to the left raises the
        // angle about the up as the up's sign. The shaders' view says the same: its row 0 times the projection's x
        // sign (decompose took P(0,0) positive; the sign is -forward * the y's) is that right. 0.5.1 took row 0 alone.
        g_yaw_sign = g_up_sign;
        g_yaw_sign_known = true;
        const float sx = -f * g_proj_y;
        const float rx = sx * cam.view.at(0, e1), ry = sx * cam.view.at(0, e2);
        const float seen = (rx * fy - ry * fx) > 0 ? 1.0f : -1.0f;
        LOGI("vr: a turn to the left %s the world's angle about its up (the shaders' view %s)",
             g_yaw_sign > 0 ? "raises" : "lowers", seen == g_yaw_sign ? "agrees" : "DISAGREES: a camera rolled over?");
    }
    if (!g_yaw_sign_known) return false;
    yaw = g_yaw_sign * std::atan2(fy, fx);
    return true;
}

// The game's own camera's yaw: its code's camera. In first person the engine is given the headset's view (the hook,
// engine_camera.h) and the game's own camera is the one the hook kept; otherwise the frame's camera is the game's.
bool game_yaw(const glx::Camera& cam, float& yaw) {
    const OwnedView ov = engine_camera_owned();
    if (!(ov.valid && ov.frame >= g_frames - 2)) return camera_yaw(cam, yaw);
    const GameCam gc = engine_camera_game();
    if (!gc.valid || !g_yaw_sign_known || !g_up_known) return false;
    const int e1 = (g_up_axis + 1) % 3, e2 = (g_up_axis + 2) % 3;
    const float fx = gc.target[e1] - gc.pos[e1], fy = gc.target[e2] - gc.pos[e2];
    const float fu = gc.target[g_up_axis] - gc.pos[g_up_axis];
    const float flat = fx * fx + fy * fy;
    if (!(flat > 0.01f * (flat + fu * fu))) return false;  // straight up or down
    yaw = g_yaw_sign * std::atan2(fy, fx);
    return true;
}

// The room in the game's world in first person: the anchor's forward is the view's own yaw, its up the world's up,
// its right the game camera's right for that forward (camera_yaw learned it: right = sign * (fy, -fx)). The engine
// builds its view from a target and an up made with it, so the view turns as the head does and is never mirrored,
// whichever hand the game's axes are.
struct WorldMap {
    float f[3] = {}, r[3] = {}, u[3] = {};
    bool mirrored = false;  // the world's axes a mirror of the room's (cross products flip)
};

// 0.6.1 the flip (the owner: "hold A to flip, only in the air", as SpidyVR's flips): the room's map to the world turns
// once round about the view's level right (a front or back flip) or its level forward (a roll), about his head, over
// kFlipSeconds, eased in and out. The camera, his arms, the touch and the motion all go through world_map, so the whole
// picture turns as one. Landing or a wall mid-flip finishes it three times as fast.
constexpr double kFlipSeconds = 0.8;
struct Flip {
    int kind = 0;          // 0 none, 1 front, 2 back, 3 roll left, 4 roll right
    double start = 0, speed = 1;
    Vec3 axis_room;        // the turn's axis in the room (anchor) frame, level
    float angle = 0;       // this frame's angle, radians (set once a frame by flip_frame)
    long count = 0;        // flips begun (the log)
} g_flip;

struct ControlCount {      // 0.6.1, the 10 s log
    long a_jumps = 0, finisher_punches = 0, a_prompt_frames = 0, finisher_frames = 0, air_frames = 0;
    bool a_was = false;
    bool tap_a_was = false;  // 0.6.6 (qte.h): A down for the game's shoot bar last frame (the log line)
    long pull_gestures = 0, fight_frames = 0;
    // 0.6.5 (reach_prompts.h): A pressed by a reach of one hand, of both, by the slingshot, the slingshot taken hold of and
    // drawn; frames a button they answer was there (one hand's, both hands', the launch's); hand-frames out ahead that did
    // not count, by ReachWhy
    long reach_one = 0, reach_two = 0, slung = 0, sling_aimed = 0, sling_drawn = 0, reach_frames[3] = {}, reach_why[6] = {};
    // 0.6.9 (fix15, motion.cpp MotionEvents.a_kept_off): presses of A kept from the game in play (nothing took A: the pause)
    long a_kept_off = 0;
} g_ctl;
long g_a_kept_off_total = 0;  // 0.6.9 (fix15): ... since the start
// 0.6.9 (fix15, gl_layer set_lens_ball): his mask's lenses' black frames left out round the game's head joint (the owner's
// black shards while swinging, logs_16): frames given the ball and how far the game's head joint stood from the eyes
// (game units), over 10 s; the outline's draws so given at the last line (glx::lens_ball_draws counts since the start)
long g_lens_frames = 0, g_lens_draws_seen = 0;
double g_lens_off_sum = 0, g_lens_off_most = 0;
bool g_lens_told = false;
// 0.6.9 (fix15, item 6; gl/head_cut.h low_fade_matrices): frames his legs' fade was on, off for want of his legs (not
// drawn through skin_ik this frame or the last 3), over 10 s
long g_low_frames = 0, g_low_none = 0;
bool g_low_told = false;
// 0.6.10 (body64, option near_fade): frames the near-eye dither fade was on, with each eye's own place (not the middle), the
// legs' part fade (eased 0..1, the time of its last step and of the last ask, frames it was on), its `gone` (cm)
long g_near_frames = 0, g_near_eyes = 0, g_legs_faded = 0;
// 1.0.1 (item 59 B, option eye_reflections): the eyes' matrices made with each eye's own place for the reflections, without,
// and the eyes' distance apart in it (cm), for the 10 s line
long g_eye_places = 0, g_eye_places_none = 0;
float g_eye_places_apart = 0;
// 1.0.0 (r73): first-person frames with his collar closed (neck_closed: the lid posed, the head's ball off) and those it was
// asked for but not posed yet (his head not drawn closed yet), over 10 s
long g_lid_frames = 0, g_lid_waits = 0, g_lid_frame = -1;
bool g_near_told = false;
float g_near_gone_cm = 0, g_legs_fade = 0;
double g_legs_fade_at = -1, g_legs_asked = -1;
long g_legs_fade_frame = -1, g_near_frame = -1;
float g_low_legs[6][3] = {};
long g_low_legs_frame = -1000;

void flip_begin(int kind, double now);
void flip_frame(double now, bool in_air);

// 0.6.5: what he has met by now and is still to be told of (the hints come in play, never in a fight)
struct Teach {
    int swings = 0;      // webs he swung on
    bool sided = false;  // a warning or a blow was felt on its side
    bool web_taken = false;  // 1.0.1 (item 53): he took hold of his web himself (the hint to climb it then needless)
} g_teach;

float g_glide_lean = 0;               // 1.0.1 (item 67): radians to his right, 0 but in a glide's turn with the option on
Vec3 g_glide_lean_axis{0, 0, -1};     // ... about this (the room's, level)

WorldMap world_map(float own_yaw) {
    WorldMap m;
    const int e1 = (g_up_axis + 1) % 3, e2 = (g_up_axis + 2) % 3;
    const float c = std::cos(own_yaw), sn = std::sin(own_yaw);
    m.f[e1] = c;
    m.f[e2] = g_yaw_sign * sn;
    m.r[e1] = sn;
    m.r[e2] = -g_yaw_sign * c;
    m.u[g_up_axis] = g_up_sign;
    m.mirrored = g_up_sign * g_yaw_sign < 0;  // r = sign(up) * sign(yaw) * (f x u) in the world's own axes
    // 1.0.1 (item 67, option glide_lean): a glide's turn leans it too, about his level forward
    const auto turned = [&m](const Vec3& a, float angle) {
        // the axis in the world, then each of the map's directions turned about it (Rodrigues). A mirrored map turns
        // the other way in the room, so the angle's sign follows it.
        float k[3];
        for (int i = 0; i < 3; i++) k[i] = a.x * m.r[i] + a.y * m.u[i] - a.z * m.f[i];
        const float kl = std::sqrt(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]);
        if (kl > 1e-6f) {
            for (float& v : k) v /= kl;
            const float th = m.mirrored ? -angle : angle;
            const float cs = std::cos(th), s = std::sin(th);
            const auto turn = [&](float v[3]) {
                const float kv = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
                const float x[3] = {k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0]};
                for (int i = 0; i < 3; i++) v[i] = v[i] * cs + x[i] * s + k[i] * kv * (1.0f - cs);
            };
            turn(m.f);
            turn(m.r);
            turn(m.u);
        }
    };
    if (g_glide_lean != 0.0f) turned(g_glide_lean_axis, g_glide_lean);
    if (g_flip.kind != 0 && g_flip.angle != 0.0f) turned(g_flip.axis_room, g_flip.angle);
    return m;
}

void flip_begin(int kind, double now) {
    if (g_flip.kind != 0 || !g_first_person) return;  // one at a time; first person only (the view is his)
    // the axis: the head's level right (a front or back flip) or its level forward (a roll), in the room
    const Quat q = g_frame_rel[0].orientation;
    Vec3 f = quest::rotate(q, Vec3{0, 0, -1});
    f.y = 0;
    const float l = quest::length(f);
    if (l < 1e-3f) return;  // looking straight up or down: no level direction to turn about
    f = f * (1.0f / l);
    const Vec3 right{-f.z, 0.0f, f.x};
    g_flip.kind = kind;
    // front/back: about the level right; side flips: about the level forward (a cartwheel); twirls: about the room's
    // up (a full spin round)
    g_flip.axis_room = kind >= 5 ? Vec3{0.0f, 1.0f, 0.0f} : kind >= 3 ? f : right;
    g_flip.start = now;
    g_flip.speed = 0;  // (the progress, 0..1: flip_frame)
    g_flip.angle = 0;
    g_flip.count++;
    LOGI("vr: a %s (A held in the air)", kind == 1 ? "front flip" : kind == 2 ? "back flip" : kind == 3 ? "side flip to the left"
                                         : kind == 4 ? "side flip to the right" : kind == 5 ? "twirl to the left"
                                         : "twirl to the right");
}

void flip_frame(double now, bool in_air) {
    if (g_flip.kind == 0) return;
    static double s_last = 0;
    const double dt = std::clamp(now - s_last, 0.0, 0.05);
    s_last = now;
    if (now - g_flip.start < 1e-6) return;  // (the frame it began: s_last only)
    g_flip.speed += dt / kFlipSeconds * (in_air ? 1.0 : 3.0);  // the progress; landed or on a wall: three times as fast
    if (g_flip.speed >= 1.0) {
        g_flip.kind = 0;
        g_flip.angle = 0;
        return;
    }
    const double p = g_flip.speed, eased = p * p * (3.0 - 2.0 * p);
    // back flip and roll right turn the view's forward (or up) toward its up (or right): positive; the others negative
    // (a positive turn about the up axis turns the view to the left: a twirl to the left)
    const float sign = g_flip.kind == 2 || g_flip.kind == 4 || g_flip.kind == 5 ? 1.0f : -1.0f;
    g_flip.angle = sign * static_cast<float>(2.0 * quest::kPi * eased);
}

// A room direction (tracking's axes: x right, y up, -z forward, against the anchor) in the world.
void map_dir(const WorldMap& m, Vec3 v, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = v.x * m.r[i] + v.y * m.u[i] - v.z * m.f[i];
}

// ---- 0.6.5 climbing by hand and wall runs (climb.h drives the game, climb_physics.h has the rules). Each hand's hold is
// kept in the game's world: where the controller held as it took hold (the anchor, which his body is moved by) and his
// own hand as it rests on the surface there (arm_targets draws it from here each time it makes his targets).
struct ClimbHand {
    LatchState latch;
    int id = 0;                        // this hold (ClimbAskHold.id)
    double since = -10;                // taken
    double lost_since = -1;            // the controller not tracked since (a moment is kept)
    float anchor[3] = {};              // world (game units): the controller's grip as it took hold
    float hand[3] = {};                // ... the controller's grip now, from his place (game units)
    float n[3] = {0, 0, 1};            // the surface (world, unit)
    float palm[3] = {};                // where his palm rests on it (world, game units)
    float f_to[3] = {};                // his fingers' way on it (world, unit)
    float f_was[3] = {};               // the controller's fingers' way as it took hold (world): how far the hand turned
    float from[3] = {}, f_from[3] = {}, b_from[3] = {};  // his hand as it was drawn as it took hold (world)
    float curl[5] = {};
    float on = 0;                      // 0..1 from where it was drawn to the hold, over a tenth of a second
    float off = 0;                     // let go: 1..0 of what it was drawn off the controller, let go over as long
    float off_at[3] = {}, f_shown[3] = {}, b_shown[3] = {};  // (world: the drawn wrist less the controller's, the ways)
    Vec3 anchor_pos;                   // the recentre it was taken under (another one lets it go)
    float anchor_yaw = 0;
    ThrowMeter meter;                  // the hand against his head (the room): the throw as the last hold lets go
    Vec3 rel_was;                      // the hand against his head last frame, and how fast it moved (m/s)
    bool rel_known = false;
    float speed = 0;
    // the surface it was last right on (the room, tracking): a press a moment after it said so still takes it
    Vec3 seen_at, seen_n, seen_palm;
    bool seen_convex_edge = false;
    double seen_at_t = -10;
    // 0.6.8 (move46, move47) the palm on or near a wall (climb_near) then; its thrust (PushHand: offered once it ended with
    // the hand still open), and the arm's speed of it as it would move him (the world) for a push off the wall (climb.cpp
    // PushOff)
    double wall_at_t = -10;
    NearGrip near_grip;                // (move47: its grip closed as it was thrown, a punch: no hold near a wall)
    float raw_speed = 0;               // (move47: m/s this frame, unsmoothed: a fist closing as the hand flies)
    float palm_off = -1;               // 1.0.1 (item 86): m from the palm to a wall it could hold now (0: right on it; -1: none)
    PushHand push;
    bool push_ok = false;
    float push_v[3] = {0, 0, 0};
};
ClimbHand g_climb[2];
int g_climb_ids = 0;
bool g_climb_on = false;           // this frame: holds may be taken (option, Physics, his own view, in play, the touch on)
bool g_climb_has = false;          // ... a hand or a wall run has him (climb.h's state as the last step left it, or a hold)
bool g_climb_holding = false;      // ... a hand holds (the view's head filter off: the eyes exactly at his joint)
double g_climb_ease_until = -10;   // the view's jumps are eased until then (CamPlan.ease_jumps) ...
bool g_climb_ease = false;         // ... this frame
float g_climb_dt = 1.0f / 72.0f;   // this frame's seconds (CamPlan.frame_dt)
double g_climb_touch_at[2] = {-10, -10};  // the hand touch last said that hand is at a surface (Overlay::prepare)
// 0.6.10 (collide67; the owner's 0.6.9: "I can't climb walls anymore"): 3D play frames with the touch On, and of them those
// the scene's depth was handed to it (the 10 s touch line); in a row without (a line of its own at 2 s, once a minute)
long g_touch_depth_frames[2] = {0, 0};
int g_touch_dry = 0;
double g_touch_dry_told = -1e9;
const char* g_touch_dry_why = "";  // (the last frame's without it: why)
WebOff g_climb_web;                // a web pulled while the wall had him: it lets him go (ClimbAsk.web)
int g_climb_throw_id = 0, g_climb_jump_id = 0;
float g_climb_throw_v[3] = {0, 0, 0};
ClimbDriveState g_climb_st;        // climb.h's state after the last step, and its counts as last looked at
ClimbDriveState g_climb_seen;
bool g_climb_seen_known = false;
struct ClimbLog {                  // the 10 s log
    long ready[2] = {}, taken[2] = {}, late[2] = {}, let_go[2] = {}, throws = 0, lost[2] = {}, slips[2] = {}, nothing[2] = {};
    long taken_near[2] = {};  // 0.6.8 holds taken with the hand near the wall (not right on it)
    long no_fight = 0, no_web = 0, no_phone = 0, no_floor = 0, no_touch = 0, no_off = 0;
    long a_off = 0, webs_off = 0, held_frames = 0, onwall_in = 0, onwall_in_ours = 0, run_steps = 0, wall_hits = 0;
    long dropped_place = 0, dropped_state = 0, dropped_recentre = 0, dropped_play = 0;
    float arm_most = 0, held_most = 0;
} g_cl;
MaskGesture g_mask;  // 1.0.1 (item 57): his mask, on or in a hand (vr/mask_play.inl)
unsigned g_silk_now = 0xffffff;        // 1.0.1 (item 67): the colour of his webs, as last drawn
float g_glide_feel[2] = {0, 0};        // 1.0.1 (item 67, vr/glide_play.inl): the wind under his palms this frame
double g_web_flew_at = -100;           // 1.0.1 (item 87): when the game last let a web of his fly
bool g_hand_full[2] = {false, false};  // 1.0.1 (item 86, vr/claims_play.inl): a move to come has this hand by its grip
bool g_bomb_near[2] = {false, false};  // 1.0.1 (item 80, vr/glider_fight.inl): a hand at the bag
bool g_flies = false;   // 1.0.1 (item 89b, vr/mix_body.inl): he flies by himself
float g_fly_lies = 0;   // ... and lies this far forward (rad)
bool g_glider_has = false, g_glider_here = false, g_glider_rides = false;  // 1.0.1 (item 80, vr/glider_play.inl): the one he plays has a glider; it is about; he rides it
bool g_webless = false;  // 1.0.1 (item 101, vr/ability_play.inl): the one he plays shoots no webs of his own
bool g_grapple = false, g_grapple_in[2] = {false, false};  // 1.0.1 (item 104, vr/grapple_play.inl): his line is a grapple gun's cable; the hand that has it
long g_lent_shot = 0;  // 1.0.1 (item 104): webs the game shot for one with a grapple gun, lent by a mission: his hook flies out for each (vr/grapple_play.inl)
bool g_cape_glides = false, g_cape_fist[2] = {false, false};  // ... (vr/glide_play.inl) his fists hold his cape, he glides; that fist's trigger shoots the gun (till it is let go)
bool bombs_by_trigger();  // (vr/glider_fight.inl)
bool speed_on();          // (vr/speed_play.inl) his super speed runs
float speed_wind(double now);  // (vr/speed_fx_play.inl) ... and the air he hears at it, m/s (below 0: none)
void glider_targets(glx::skin::Targets& t);
bool glider_third(glx::skin::Targets& t);
static_assert(sizeof(Settings::power_mix) / sizeof(int) == powers::kMixN);
bool g_mix_has[2] = {false, false};  // 1.0.1 (item 89b, vr/mix_play.inl): that hand has a power it sends out
float mix_opens(int h);
bool g_pistol_near[2] = {false, false}, g_pistol_in[2] = {false, false};  // 1.0.1 (item 78, vr/pistol_play.inl): a hand at the holster, one that has it
void props_reset();
float g_people_near[2] = {1e9f, 1e9f};  // 1.0.1 (item 73, vr/people_play.inl): m from each palm to somebody it may take
bool g_people_bite[2] = {false, false};  // ... that hand has somebody at his mouth in this frame
void mask_reset();
// A hand held by the world: no fist, the hand touch leaves it alone, its place is the hold's.
bool climb_held(int h) { return h >= 0 && h < 2 && g_climb[h].latch.latched; }
// ... or still drawn coming off its hold
bool climb_shown(int h) { return climb_held(h) || (h >= 0 && h < 2 && g_climb[h].off > 0); }

// Before the game's step: what the camera hook gives the engine this frame (engine_camera.h). In first person:
//  - B (0.6.0, the view locked to his body): the eyes' centre at his head joint as the step leaves it (the hook reads
//    it, only its vertical bob steadied: CamPlan.head_filter 1), plus the view's rotation times (0.07 up, 0.10
//    forward) m, plus the player's neck movement from the anchor (its neck at the recentre (0, -0.07, +0.10) from the
//    head), 0.4 m at most across, -1.2..+0.4 m up and down (the crouch). Unclamped the eyes move 1:1 with the tracked
//    eyes. The neck camera (fp_body 0): (0.07 up, 0.10 forward) in the body's yaw, no lean.
//  - A4 (0.6.0, the culling field of view): the engine's camera pitched to the middle of the eyes' vertical field (the
//    eyes see further down than up), its frustum the eyes' with 3 degrees to spare every side, the across-angle taken
//    from the eyes' corners as the pitched camera sees them. The eyes' matrices stay exact (g_frame_rel_c is taken
//    against the pitched camera; tools/test_camera.py).
// His body's state (update_body_state, after each step; 0.6.1: body_state.h Move from the game's own state machine): 0
// standing, 1 running, 2 in the air, 3 on a wall, 4 swinging; the IK's whole-body turn and legs follow it
int g_body_state = 0;
float g_body_hspeed = 0, g_body_vspeed = 0;  // m/s, smoothed
// 0.6.1: which way the player's chest faces (body_state.h ChestYaw: the tracking's yaw), once a 3D frame from his head
// (its pitch taken out) and his hands (step_chest); g_chest_rel against the anchor, for the IK (arm_targets:
// Targets.forward). 0.6.0's IK turned his body toward the room's forward (the anchor's): the player turning on his own
// feet never turned his chest ("twisted in half").
ChestYaw g_chest;
float g_chest_rel = 0;
bool g_chest_valid = false;
// 0.6.0: the player's lean this frame (plan_camera): the neck's movement from where the view began, world units, as the
// eyes were moved by it (0.4 m across at most, -1.2..+0.4 m up and down); the IK bends and lowers him by it
float g_frame_lean[3] = {};
bool g_frame_lean_valid = false;
// 0.6.9 (menus F, vr/body_calib.h): the floor under the room's origin (head over the floor less the head's y, while the
// headset knows the floor), and this frame's shift of the crouch for the calibrated standing eye height (standing only)
float g_eye_shift = 0;

// A4 for any view the hook gives the engine (first person, 0.6.2 a cutscene around him): the engine's camera at the
// eyes' centre, pitched to the middle of their vertical field (g_frame_centre: cam_q), each eye against it
// (g_frame_rel_c: what makes both eyes exact), its frustum the eyes' with the margin every side (plan.fovy, aspect;
// plan.own when usable).
struct EyesPlan {
    Quat head_q;  // the head's turn against the anchor (the left eye's)
    Quat cam_q;   // the engine's camera's (head_q pitched)
    Vec3 centre;  // the eyes' centre against the anchor
};
// 0.6.6: the frustum and near plane the hook is given for this step (the last plan's): the projection this frame's camera
// will have is known before its draws show it (corr_before_draws). Not ok: the hook is given none (or the phone's selfie
// lens's, which is no eye's). g_lens_seen: the plan of the frame glx::camera() is from (what proves the plan, EarlyLens).
LensPlan g_planned_lens, g_lens_seen;
EarlyLens g_early_lens;
long g_early_ways[3] = {};  // 0.6.6 the log: steps whose first draws had last frame's camera, the plan unchanged, a new plan
void plan_lens(const CamPlan& plan) {
    g_planned_lens.ok = plan.own && g_eyes_frustum.ok && !g_selfie_now;
    g_planned_lens.tan_h = g_eyes_frustum.tan_h;
    g_planned_lens.tan_v = g_eyes_frustum.tan_v;
    g_planned_lens.near_plane = plan.near_m * plan.scale;
}

EyesPlan plan_eyes(CamPlan& plan) {
    EyesPlan ep;
    const Pose& e0 = g_frame_rel[0];
    const Pose& e1 = g_frame_rel[1];
    const Vec3 centre = (e0.position + e1.position) * 0.5f;
    const Quat head_q = e0.orientation;
    // the eyes' frustum corners in the head's frame, the pitch between the highest and lowest of them, and the frustum
    // both eyes are drawn with (gl/scene_size.h: what it has to spare; 0.6.2 to 0.6.4 had 10 degrees every side, which
    // cost half the picture's sharpness)
    const Quat head_inv = quest::conjugate(head_q);
    glx::EyeCorners corners = glx::eye_corners(g_frame_fov);
    for (int e = 0; e < 2; e++) {
        const Quat q = head_inv * g_frame_rel[e].orientation;
        for (int k = 0; k < 4; k++) {
            float* a = corners.at[e][k];
            const Vec3 c = quest::rotate(q, Vec3{a[0], a[1], a[2]});
            a[0] = c.x, a[1] = c.y, a[2] = c.z;
        }
    }
    g_eye_corners = corners;
    g_eyes_frustum = glx::eyes_frustum(corners, g_spare.across, g_spare.down);  // (0.6.6: by the head's turn)
    const float pitch = g_eyes_frustum.pitch;
    const Quat pitch_q{std::sin(0.5f * pitch), 0.0f, 0.0f, std::cos(0.5f * pitch)};  // about the head's x
    const Quat cam_q = head_q * pitch_q;
    g_frame_centre = Pose{centre, cam_q};
    const Quat inv = quest::conjugate(cam_q);
    for (int e = 0; e < 2; e++) {
        g_frame_rel_c[e] = Pose{quest::rotate(inv, g_frame_rel[e].position - g_frame_centre.position),
                                inv * g_frame_rel[e].orientation};
    }
    plan.fovy = 2.0f * std::atan(g_eyes_frustum.tan_v);
    plan.aspect = g_eyes_frustum.ok ? g_eyes_frustum.tan_h / g_eyes_frustum.tan_v : 1.0f;
    plan.own = g_eyes_frustum.ok;
    ep.head_q = head_q;
    ep.cam_q = cam_q;
    ep.centre = centre;
    return ep;
}

// 0.6.6: what this frame's pictures have to spare: the head's turn since the last 3D frame (its own axes), each 3D frame
// before its plan.
void step_spare(const quest::FrameInfo& fi) {
    const double dt = static_cast<double>(fi.display_time - g_spare_at) * 1e-9;
    if (g_spare_at != 0 && dt > 0.001 && dt < 0.2) {
        Quat d = quest::conjugate(g_spare_head) * fi.head.orientation;
        if (d.w < 0) d = Quat{-d.x, -d.y, -d.z, -d.w};
        const float s = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        const float rate = s > 1e-6f ? 2.0f * std::atan2(s, d.w) / s * 57.29578f / static_cast<float>(dt) : 0.0f;
        g_spare.step(d.y * rate, d.x * rate, d.z * rate, static_cast<float>(dt));
    } else if (dt != 0) {
        g_spare = glx::SpareView{};
    }
    // 1.0.1 (option turn_sharp): the view kept sharp through a turn of the head; how long it was wide, for the log
    g_spare.sharp = g_settings.turn_sharp;
    g_spare.tight = g_settings.edge_margin == 1 && g_scene_tight && !g_margin_guard.held;  // 1.0.1 (item 54, edge_margin)
    ++g_spare_frames;
    g_spare_wide += g_spare.across > glx::kSpareStill ? 1 : 0;
    g_pic_at[g_spare.across < glx::kSpareStill - 0.01f ? 0 : g_spare.across > glx::kSpareStill + 0.01f ? 2 : 1]++;  // 1.0.1
    g_spare_head = fi.head.orientation;
    g_spare_at = fi.display_time;
}

// 0.6.5: the view hung at the game's own camera, in the room's axes (CamPlan.at_game_camera, room_*): the head's turn and
// place from `yaw0` and `pos0` (against the anchor), `reach` metres at most; the HUD panel likewise.
void plan_room(CamPlan& plan, const EyesPlan& ep, float yaw0, const Vec3& pos0, float most) {
    const Quat to_start = quest::conjugate(quest::yaw_quat(yaw0));
    const auto put = [](Vec3 v, float out[3]) {
        out[0] = v.x;
        out[1] = v.y;
        out[2] = v.z;
    };
    put(quest::rotate(to_start, quest::rotate(ep.cam_q, Vec3{0, 0, -1})), plan.room_forward);
    put(quest::rotate(to_start, quest::rotate(ep.cam_q, Vec3{0, 1, 0})), plan.room_up);
    Vec3 off = quest::rotate(to_start, ep.centre - pos0);
    const float reach = quest::length(off);
    if (reach > most) off = off * (most / reach);
    put(off, plan.room_offset);
    plan.level = g_settings.level_horizon;
    plan.mirror = g_up_sign * (g_yaw_sign_known ? g_yaw_sign : g_up_sign);  // (as the world map: 1, the engine's own)
    plan.world_up[0] = plan.world_up[1] = plan.world_up[2] = 0;
    plan.world_up[g_up_axis] = g_up_sign;
    plan.room_valid = g_up_known;
    // the HUD panel from the eyes in the same room axes (the game's world markers, if it shows any)
    if (g_hud_last_valid && g_hud_last_w > 0 && g_hud_last_h > 0) {
        const Pose hp = relative_to_anchor(g_hud_last);
        const float sc = plan.scale;
        put(quest::rotate(to_start, hp.position - ep.centre) * sc, plan.hud_room_centre);
        put(quest::rotate(to_start, quest::rotate(hp.orientation, Vec3{1, 0, 0})), plan.hud_room_right);
        put(quest::rotate(to_start, quest::rotate(hp.orientation, Vec3{0, -1, 0})), plan.hud_room_down);
        put(quest::rotate(to_start, quest::rotate(hp.orientation, Vec3{0, 0, -1})), plan.hud_room_normal);
    }
}

// 1.0.1 (item 96; the owner: "the camera moves alot by itself like up and down ... during combat"): the view is held (steady_view.h),
// as of this frame, and he stands and does nothing
bool g_steady_want = false, g_steady_calm = false;

void plan_camera(bool own) {
    CamPlan plan;
    g_frame_lean_valid = false;
    plan.scale = g_settings.world_scale;
    // (on a wall his eyes come within a hand of it; everywhere else the depth's precision is worth more; 8 cm never
    // cuts his own hands: the headset keeps them farther off)
    // 0.6.2 (render): 12 cm in the air and in a swing, where far fronts fill the view and a hand is at the web or out
    // (the depth's step at 300 m: 6.7 cm at 8 cm, 4.5 cm at 12; at 1 km 75 and 50 cm: render report.md task 3)
    // (0.6.5: and while his hands hold a wall or he runs on one, in the air before the game's wall state too)
    plan.near_m = g_body_state == kMoveWall || g_climb_has ? 0.04f
                  : (g_body_state == kMoveAir || g_body_state == kMoveSwinging) ? 0.12f : 0.08f;
    plan.ease_jumps = own && g_climb_ease;  // 0.6.5 (climb_physics.h ViewEase)
    plan.frame_dt = g_climb_dt;
    plan.steady = own && g_steady_want && !g_climb_holding && !g_climb_ease;  // 1.0.1 (item 96)
    plan.steady_calm = own && g_steady_calm;
    // 0.6.2 (render): Detail distance far keeps small things past the clip distance twice as far as the game's camera
    // 0.6.5 the max render distance (option, live): four times as far (render_distance.h)
    plan.far_reach = far_reach_for(g_settings.detail_distance, g_settings.max_distance);
    plan.hide_web_lines = own && g_settings.eye_test != 4;  // 0.6.10: one web, the port's, from the step a web is shot in
    g_frame_owned = false;
    if (own) {
        const EyesPlan ep = plan_eyes(plan);
        const Vec3 centre = ep.centre;
        const Quat head_q = ep.head_q;
        const Quat cam_q = ep.cam_q;
        const WorldMap m = world_map(g_motion.own_yaw());
        map_dir(m, quest::rotate(cam_q, Vec3{0, 0, -1}), plan.forward);
        map_dir(m, quest::rotate(cam_q, Vec3{0, 1, 0}), plan.up);
        std::copy(m.u, m.u + 3, plan.world_up);
        // (0.6.5: none while a hand holds the world: the held hand is where the view puts it, and his body is moved by
        // the controller as the view has it; a lag of the eyes would be a climb of its own)
        plan.head_filter = g_climb_holding ? 0 : 1;
        // B: the eyes from his head joint
        const Vec3 o{0.0f, kEyesUp, -eyes_ahead(g_settings.view_forward)};  // (1.0.1, item 76: the player's choice; 7 cm up, 10 ahead)
        Vec3 eyes = o;
        if (g_settings.fp_body) {
            eyes = quest::rotate(head_q, o);
            Vec3 neck = centre - eyes + o;
            neck.y += g_eye_shift;  // 0.6.9 (menus F): standing, the crouch from the measured eye height, not the recentre's
            const float across = std::sqrt(neck.x * neck.x + neck.z * neck.z);
            if (across > 0.4f) {
                neck.x *= 0.4f / across;
                neck.z *= 0.4f / across;
            }
            neck.y = neck_height(neck.y, g_settings.eye_raise);  // 1.0.1 (item 76): with the height he chose
            eyes = eyes + neck;
            float lw[3];
            map_dir(m, neck, lw);
            for (int i = 0; i < 3; i++) g_frame_lean[i] = lw[i] * plan.scale;
            g_frame_lean_valid = std::isfinite(lw[0]) && std::isfinite(lw[1]) && std::isfinite(lw[2]);
        } else {
            eyes.y += neck_height(0.0f, g_settings.eye_raise);  // 1.0.1 (item 76; Neck camera: the view alone)
        }
        float l[3];
        map_dir(m, eyes, l);
        const float sc = plan.scale;
        for (int i = 0; i < 3; i++) plan.offset[i] = l[i] * sc;
        // (A4: the frustum, plan_eyes)
        // the web leaves the shooter under the wrist of a hand his arm follows (last frame's IK)
        const glx::skin::Status ik = glx::skin::status();
        for (int hd = 0; hd < 2; hd++) {
            const HandInput& hi = g_frame_hand[hd];
            if (!hi.valid || !ik.posed[hd]) continue;
            Vec3 wrist, fingers, back;
            glove_frame(relative_to_anchor(hi.grip), hd == 0, wrist, fingers, back);
            float d[3];
            map_dir(m, web_shooter(wrist, fingers, back) - g_frame_centre.position, d);
            for (int i = 0; i < 3; i++) plan.web_offset[hd][i] = d[i] * sc;
            plan.web[hd] = true;
        }
        // the HUD panel's plane from the eyes (last frame's place), for the game's world markers
        if (g_hud_last_valid && g_hud_last_w > 0 && g_hud_last_h > 0) {
            const Pose hp = relative_to_anchor(g_hud_last);
            float c[3], rx[3], dn[3], nz[3];
            map_dir(m, hp.position - g_frame_centre.position, c);
            map_dir(m, quest::rotate(hp.orientation, Vec3{1, 0, 0}), rx);
            map_dir(m, quest::rotate(hp.orientation, Vec3{0, -1, 0}), dn);
            map_dir(m, quest::rotate(hp.orientation, Vec3{0, 0, -1}), nz);
            for (int i = 0; i < 3; i++) {
                plan.hud.centre[i] = c[i] * sc;
                plan.hud.right[i] = rx[i];
                plan.hud.down[i] = dn[i];
                plan.hud.normal[i] = nz[i];
            }
            plan.hud.half_w = 0.5f * g_hud_last_w * sc;
            plan.hud.half_h = 0.5f * g_hud_last_h * sc;
            plan.hud.screen_w = glx::game_width();
            plan.hud.screen_h = glx::game_height();
            plan.hud.valid = plan.hud.screen_w > 0 && plan.hud.screen_h > 0;
        }
        // 0.6.5: should the game's camera be far off this step (or his head unread): its own shot, drawn around him. The
        // head counts from where it did in the cutscene just over, or from where he faces as the shot begins.
        if (!g_cine_origin_set || (g_frames - g_far_last > 36 && now_seconds() - g_cine_last_at > 1.0)) {
            g_cine_yaw0 = quest::tracking_yaw(head_q);
            g_cine_pos0 = centre;
            g_cine_origin_set = true;
        }
        plan_room(plan, ep, g_cine_yaw0, g_cine_pos0, kCineReach);
        std::copy(m.u, m.u + 3, plan.world_up);
        if (g_selfie_now) {
            // 0.6.5 this frame from the phone's selfie lens: the camera there (from his head joint as the eyes are, plus
            // the lens's place from the eyes), looking out of the glass, its field of view the lens's over the whole
            // left picture's shape (its middle 9:16 is the photo); no web from the hand this frame (the HUD's markers
            // stay placed from the eyes' plane: from the lens they move by its few decimetres only)
            const Pose lens = relative_to_anchor(g_selfie_lens);
            float lw[3];
            map_dir(m, eyes + (lens.position - centre), lw);
            for (int i = 0; i < 3; i++) plan.offset[i] = lw[i] * sc;
            map_dir(m, quest::rotate(lens.orientation, Vec3{0, 0, -1}), plan.forward);
            map_dir(m, quest::rotate(lens.orientation, Vec3{0, 1, 0}), plan.up);
            const int tw = glx::target_width(glx::kLeft), th = glx::target_height(glx::kLeft);
            plan.fovy = g_selfie_seed ? kPhoneSelfieBackFovY : kPhoneSelfieFovY;  // (0.6.9 selfie_live: a seed, wide)
            plan.aspect = tw > 0 && th > 0 ? static_cast<float>(tw) / static_cast<float>(th) : 1.0f;
            plan.near_m = 0.05f;
            plan.web[0] = plan.web[1] = false;
        }
        plan_lens(plan);
    } else if (g_up_known && g_projy_known && g_settings.eye_test != 4 && g_settings.eye_test != 5) {
        // 0.6.5 third person: the engine's camera at its own place, its field of view the eyes' (before, the eyes were
        // drawn wider than the game had culled for). The head counts from the anchor, as it did.
        const EyesPlan ep = plan_eyes(plan);
        plan.near_m = 0.10f;
        plan_room(plan, ep, 0.0f, Vec3{0, 0, 0}, 1.5f);
        plan.at_game_camera = true;
        if (g_third_play) {  // 1.0.1 (item 76, view_place.h): play in third person, never first person's short waits for his head
            plan.cam_back_cm = g_settings.cam_back;
            plan.cam_up_cm = g_settings.cam_up;
        }
        plan_lens(plan);
        if (g_hud_last_valid && g_hud_last_w > 0 && g_hud_last_h > 0) {
            plan.hud.half_w = 0.5f * g_hud_last_w * plan.scale;
            plan.hud.half_h = 0.5f * g_hud_last_h * plan.scale;
            plan.hud.screen_w = glx::game_width();
            plan.hud.screen_h = glx::game_height();
            plan.hud.valid = plan.hud.screen_w > 0 && plan.hud.screen_h > 0;
        }
    }
    engine_camera_plan(plan, g_frames);
}

// 0.6.2 a cutscene around him (option "cutscenes" 0): the engine's camera hung at the cutscene's own (engine_camera.cpp
// maps the room with this step's camera: its levelled basis, or its whole one with Keep the horizon level off), A4's
// frustum and eyes (both exact, the culling where he looks: no black sky), the head's turn and place from where he faced
// and stood as it began (kCineReach at most), the game's own near plane. Nothing of first person: no IK, his head shown,
// no web from the hand, no aims.
void plan_cutscene() {
    CamPlan plan;
    g_frame_lean_valid = false;
    g_frame_owned = false;
    plan.scale = g_settings.world_scale;
    plan.near_m = 0.10f;  // the game's own (CameraNear 10 units): nothing comes up to a cutscene's camera
    const EyesPlan ep = plan_eyes(plan);
    if (!g_cine_origin_set) {
        g_cine_yaw0 = quest::tracking_yaw(ep.head_q);
        g_cine_pos0 = ep.centre;
        g_cine_origin_set = true;
        LOGI("vr: the cutscene around him: its camera ahead of where he faces now (%.0f deg from the recentred forward)",
             g_cine_yaw0 * 57.29578f);
    }
    g_cine_last_at = now_seconds();
    plan_room(plan, ep, g_cine_yaw0, g_cine_pos0, kCineReach);
    plan.at_game_camera = true;
    plan_lens(plan);
    if (g_hud_last_valid && g_hud_last_w > 0 && g_hud_last_h > 0) {
        const float sc = plan.scale;
        plan.hud.half_w = 0.5f * g_hud_last_w * sc;
        plan.hud.half_h = 0.5f * g_hud_last_h * sc;
        plan.hud.screen_w = glx::game_width();
        plan.hud.screen_h = glx::game_height();
        plan.hud.valid = plan.hud.screen_w > 0 && plan.hud.screen_h > 0;
    }
    engine_camera_plan(plan, g_frames);
}

// 0.6.0 motion combat: each hand's line (motion.cpp MotionEvents.aim, absolute tracking space) to the game's target
// pick (game_events.h combat_aim): the start from the eyes' centre and the direction, in the world, as web_offset is.
void plan_aim(const MotionEvents& mev, bool own) {
    CombatAim aim[2];
    if (own) {
        const WorldMap m = world_map(g_motion.own_yaw());
        const float sc = g_settings.world_scale;
        const Quat inv = quest::conjugate(quest::yaw_quat(g_anchor_yaw));
        for (int h = 0; h < 2; h++) {
            const AimLine& a = mev.aim[h];
            if (a.kind == kAimNone) continue;
            float o[3], d[3];
            map_dir(m, quest::rotate(inv, a.origin - g_anchor_pos) - g_frame_centre.position, o);
            map_dir(m, quest::rotate(inv, a.dir), d);
            aim[h].kind = a.kind;
            aim[h].at = a.at;
            aim[h].enemy = a.enemy;
            for (int i = 0; i < 3; i++) {
                aim[h].from_eye[i] = o[i] * sc;
                aim[h].dir[i] = d[i];
            }
        }
    }
    combat_aim(aim, g_frames);
}
int g_web_pull_hand = -1;       // 0.6.3: the hand that yanked itself up on a web, and until when it pulls
double g_web_pull_until = -1;
int g_last_swing_hand = -1;

// The camera's leveled frame (its yaw kept, its pitch and roll taken out) against its own: rows are the leveled axes
// in the camera's view axes. Identity until the world's up is known, or with level_horizon off.
Mat4 leveling(const glx::Camera& cam, bool force) {
    Mat4 l = Mat4::identity();
    if (!(g_settings.level_horizon || force) || !g_up_known) return l;
    Vec3 axes[3];
    for (int i = 0; i < 3; i++) {
        axes[i] = {cam.view.at(i, 0), cam.view.at(i, 1), cam.view.at(i, 2)};
    }
    Vec3 up{0, 0, 0};
    (g_up_axis == 0 ? up.x : g_up_axis == 1 ? up.y : up.z) = g_up_sign;
    const Vec3 rx = normalize(axes[0] - up * dot(axes[0], up));
    if (quest::length(rx) < 0.5f) return l;
    const Vec3 ry = dot(axes[1], up) >= 0 ? up : up * -1.0f;
    // z as the camera's own z is to x and y (its view may be either handed)
    const float hand = dot(cross(axes[0], axes[1]), axes[2]) >= 0 ? 1.0f : -1.0f;
    const Vec3 rz = cross(rx, ry) * hand;
    const Vec3 ref[3] = {rx, ry, rz};
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            l.at(i, j) = dot(ref[i], axes[j]);
        }
    }
    return l;
}

// The matrix that takes a camera draw's clip position to eye `rel`'s (`fov` left, right, up, down in radians):
// C = P_eye * H^-1 * L * P^-1 (gl_layer.h). H is the eye in the camera's view (metres, tracking's axes): against the
// anchor in third person, where L levels the game's camera (the Level horizon option); against the eyes' centre in
// first person, where the camera IS the eyes' centre (owned: no L).
// 0.6.0: P_eye * H^-1 alone, the camera's (levelled) view space to eye `rel`'s clip space (smoother motion's base).
Mat4 eye_from_base(const glx::Camera& cam, const Pose& rel, const float fov[4]) {
    const Mat4& p = cam.projection;
    const float f = cam.forward;
    // H: in the view axes decompose split off (x = sx * right, y = sy * up, z = sx * sy * back: a rotation, with the
    // projection's x and y signs sx, sy taken out of P; sx * sy = -forward). sy is the game's projection's y
    // (learn_projection_y); 0.5.1 took (1, 1, -forward) always, which mirrors the eyes' offsets and turns up and down
    // when the game's projection flips y.
    const float sy = g_proj_y, sx = -f * g_proj_y;
    float r[3][3];
    rotation_of(rel.orientation, r);
    const float d[3] = {sx, sy, -f};
    const float scale = g_settings.world_scale;
    const float t[3] = {d[0] * rel.position.x * scale, d[1] * rel.position.y * scale, d[2] * rel.position.z * scale};
    float rv[3][3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            rv[i][j] = d[i] * r[i][j] * d[j];
        }
    }
    Mat4 h_inv = Mat4::identity();
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            h_inv.at(i, j) = rv[j][i];
        }
        h_inv.at(i, 3) = -(rv[0][i] * t[0] + rv[1][i] * t[1] + rv[2][i] * t[2]);
    }
    // P_eye: the game's depth rows, the eye's field of view for x and y, in the game's clip convention (its x and y
    // signs): x_clip = 2/(tr-tl) x' + sy (tr+tl)/(tr-tl) z', y_clip = 2/(tu-td) y' + sx (tu+td)/(tu-td) z', times |w|
    Mat4 pe = p;
    const float sw = std::fabs(p.at(3, 2));
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    pe.at(0, 0) = sw * 2.0f / (tr - tl);
    pe.at(0, 1) = 0;
    pe.at(0, 2) = sy * sw * (tr + tl) / (tr - tl);
    pe.at(0, 3) = 0;
    pe.at(1, 0) = 0;
    pe.at(1, 1) = sw * 2.0f / (tu - td);
    pe.at(1, 2) = sx * sw * (tu + td) / (tu - td);
    pe.at(1, 3) = 0;
    return pe * h_inv;
}

Mat4 eye_correction(const glx::Camera& cam, const Pose& rel, const float fov[4], bool owned) {
    Mat4 p_inv;
    if (!invert(cam.projection, p_inv)) {
        return Mat4::identity();
    }
    if (owned) return eye_from_base(cam, rel, fov) * p_inv;
    return eye_from_base(cam, rel, fov) * leveling(cam, false) * p_inv;
}

// The camera's place in the world (its view's inverse).
void camera_position(const glx::Camera& cam, float out[3]) {
    for (int i = 0; i < 3; i++) {
        out[i] = -(cam.view.at(0, i) * cam.view.at(0, 3) + cam.view.at(1, i) * cam.view.at(1, 3) +
                   cam.view.at(2, i) * cam.view.at(2, 3));
    }
}

// The game's projection's y sign (g_proj_y) from a camera the shaders showed and the hook knows: the one it gave the
// engine (first person) or the game's own, the same place (5 cm) and forward (within 8 degrees). decompose made
// P(1,1) positive, so the view's row 1 is the camera's up times the sign. 30 frames, 90% of the votes.
void learn_projection_y(const glx::Camera& cam) {
    if (g_projy_known || !cam.valid) return;
    float at[3];
    camera_position(cam, at);
    const float tol = 0.05f * g_settings.world_scale;
    float fwd[3], up[3];
    bool have = false;
    const OwnedView ov = engine_camera_owned();
    const GameCam gc = engine_camera_game();
    if (ov.valid && ov.frame >= g_frames - 2 && std::fabs(at[0] - ov.eye[0]) < tol &&
        std::fabs(at[1] - ov.eye[1]) < tol && std::fabs(at[2] - ov.eye[2]) < tol) {
        std::copy(ov.forward, ov.forward + 3, fwd);
        std::copy(ov.up, ov.up + 3, up);
        have = true;
    } else if (gc.valid && gc.frame >= g_frames - 2 && std::fabs(at[0] - gc.pos[0]) < tol &&
               std::fabs(at[1] - gc.pos[1]) < tol && std::fabs(at[2] - gc.pos[2]) < tol) {
        for (int i = 0; i < 3; i++) {
            fwd[i] = gc.target[i] - gc.pos[i];
            up[i] = gc.up[i];
        }
        have = true;
    }
    if (!have) return;
    const auto unit = [](float v[3]) {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (!(l > 1e-6f) || !std::isfinite(l)) return false;
        for (int i = 0; i < 3; i++) v[i] /= l;
        return true;
    };
    if (!unit(fwd)) return;
    const float k = up[0] * fwd[0] + up[1] * fwd[1] + up[2] * fwd[2];
    for (int i = 0; i < 3; i++) up[i] -= k * fwd[i];  // the lookAt's own up: square to the forward
    if (!unit(up)) return;
    float seen_f = 0, seen_u = 0;
    for (int i = 0; i < 3; i++) {
        seen_f += cam.forward * cam.view.at(2, i) * fwd[i];
        seen_u += cam.view.at(1, i) * up[i];
    }
    if (seen_f < 0.99f || std::fabs(seen_u) < 0.95f) return;  // not that camera, or caught mid-change
    g_projy_votes[seen_u > 0 ? 1 : 0]++;
    const int yes = g_projy_votes[0], no = g_projy_votes[1], total = yes + no;
    const int best = std::max(yes, no);
    if (best >= 30 && best * 10 >= total * 9) {
        g_proj_y = no >= yes ? 1.0f : -1.0f;
        g_projy_known = true;
        const float sx = -cam.forward * g_proj_y;
        LOGI("vr: the game's projection %s y (its view looks along %cZ; %d of %d frames)%s",
             g_proj_y < 0 ? "flips" : "keeps", cam.forward > 0 ? '+' : '-', best, total,
             sx < 0 ? "; it flips x too (the eyes' matrices keep it)" : "");
    }
}

// Spider-Man's own arms (gl/skin_ik): the player's hands in the game's world, first person only. A point of the room
// p (metres against the anchor, tracking's axes) is the eyes' centre the engine was given plus the room's offset from
// the tracked eyes' centre, turned into the world (world_map): what the player sees of his hands is where theirs are.
// 0.6.0: how arm_targets put the room into the world this frame (its inverse takes his posed limbs back into the room,
// for the hand touch: overlay_body)
struct ArmSpace {
    bool valid = false;
    float eye[3] = {};
    WorldMap m;
    float scale = 100;
    Vec3 centre;
    Vec3 anchor_pos;
    float anchor_yaw = 0;
    long frame = -1;  // the frame it was taken in (g_frames)
    float player[3] = {};  // 0.6.5: his place (player+0x20) as that view's step left it (climbing: the hand from it)
    bool player_ok = false;
};
ArmSpace g_arm_space;
long g_arm_ov_frame = -1;  // 0.6.5: the frame whose own step gave the view the targets were last made from
BodyMeter g_meter;         // 0.6.5: how smoothly he is drawn (motion_meter.h; the 10 s log)

// 0.6.5 climbing: a point and a way of the room (tracking, as the controllers and the hand touch have them) in the world
// as arm space `a` put the room there (before the game's step: as the last step left it, his place with it).
bool arm_world(const ArmSpace& a, const Vec3& p, float out[3]) {
    if (!a.valid || !(a.scale > 1e-3f)) return false;
    float d[3];
    map_dir(a.m, quest::rotate(quest::conjugate(quest::yaw_quat(a.anchor_yaw)), p - a.anchor_pos) - a.centre, d);
    for (int i = 0; i < 3; i++) out[i] = a.eye[i] + d[i] * a.scale;
    return std::isfinite(out[0] + out[1] + out[2]);
}
bool arm_world_way(const ArmSpace& a, const Vec3& v, float out[3], bool unit = true) {
    if (!a.valid) return false;
    map_dir(a.m, quest::rotate(quest::conjugate(quest::yaw_quat(a.anchor_yaw)), v), out);
    const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
    if (!std::isfinite(l) || (unit && l < 1e-6f)) return false;
    if (unit) for (int i = 0; i < 3; i++) out[i] /= l;
    return true;
}

// His palm on a hold (the touch's hand, overlay.cpp palm_middle: 5.6 cm from the wrist toward the fingers, 1.7 cm toward
// the palm's face, at his hand's size) and the gap the touch keeps it off a surface.
constexpr float kClimbPalmAlong = 0.05596f, kClimbPalmFace = 0.01715f, kClimbPalmGap = 0.004f;
float climb_hand_size() {
    const float s = g_settings.world_scale;
    return s > 1e-3f && std::isfinite(s) ? std::clamp(100.0f / s, 0.5f, 2.0f) : 1.0f;
}

// His hand `h` as it is drawn: `wrist` (game units), `fingers`, `back` (unit), in the world, come as the controller has them
// and go as the hold has them: eased onto it as it takes hold, turned on it as the player's hand turns (about the
// surface's normal, climb_physics.h hold_turn), eased off it as it lets go.
void climb_draw(int h, float wrist[3], float fingers[3], float back[3]) {
    ClimbHand& c = g_climb[h];
    const auto v3 = [](const float a[3]) { return Vec3{a[0], a[1], a[2]}; };
    const auto put = [](const Vec3& v, float to[3]) { to[0] = v.x, to[1] = v.y, to[2] = v.z; };
    const auto ease = [](float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    const auto mix = [](const Vec3& a, const Vec3& b, float k) { return a + (b - a) * k; };
    if (climb_held(h)) {
        const Vec3 n = v3(c.n);
        const float turn = hold_turn(v3(c.f_was), v3(fingers), n);
        const Vec3 f0 = v3(c.f_to);
        const Vec3 f = climb_detail::unit(f0 * std::cos(turn) + climb_detail::cross(n, f0) * std::sin(turn) +
                                          n * (climb_detail::dot(n, f0) * (1.0f - std::cos(turn))));
        const float units = climb_hand_size() * g_settings.world_scale;
        const Vec3 rest = v3(c.palm) - f * (kClimbPalmAlong * units) + n * (kClimbPalmFace * units);
        const float k = ease(c.on);
        const Vec3 w = mix(v3(c.from), rest, k);
        const Vec3 ff = climb_detail::unit(mix(v3(c.f_from), f, k)), bb = climb_detail::unit(mix(v3(c.b_from), n, k));
        if (!climb_detail::finite(w) || quest::length(ff) < 0.5f || quest::length(bb) < 0.5f) return;
        put(w - v3(wrist), c.off_at);
        put(ff, c.f_shown);
        put(bb, c.b_shown);
        put(w, wrist);
        put(ff, fingers);
        put(bb, back);
    } else if (c.off > 0) {
        const float k = ease(c.off);
        for (int i = 0; i < 3; i++) wrist[i] += c.off_at[i] * k;
        const Vec3 f = climb_detail::unit(mix(v3(fingers), v3(c.f_shown), k));
        const Vec3 b = climb_detail::unit(mix(v3(back), v3(c.b_shown), k));
        if (quest::length(f) > 0.5f) put(f, fingers);
        if (quest::length(b) > 0.5f) put(b, back);
    }
}

Pose g_phone_cast_pose{};
PhoneSpec g_phone_cast_spec{};
bool g_phone_cast_on=false;
Vec3 fist_stop_offset(int h, const Vec3& real);  // 1.0.1 (item 51 h; below, with combat_feel_arm)
void arm_targets(const OwnedView* ov) {
    glx::skin::Targets t;
    glx::phone_corners(nullptr);
    g_arm_space.valid = false;
    if (ov == nullptr) {
        if (glider_third(t)) {  // 1.0.1 (item 80): third person, on his glider
            glx::skin::set_targets(t);
            g_last_targets = glx::skin::Targets{};
            return;
        }
        t = glx::skin::Targets{};
        glx::skin::set_targets(t);
        g_last_targets = t;
        return;
    }
    const WorldMap m = world_map(g_motion.own_yaw());
    const float scale = g_settings.world_scale;
    const Vec3 c = g_frame_centre.position;
    g_arm_space.valid = scale > 1e-3f;
    std::copy(ov->eye, ov->eye + 3, g_arm_space.eye);
    g_arm_space.m = m;
    g_arm_space.scale = scale;
    g_arm_space.centre = c;
    g_arm_space.anchor_pos = g_anchor_pos;
    g_arm_space.anchor_yaw = g_anchor_yaw;
    g_arm_space.frame = g_frames;
    std::copy(ov->player, ov->player + 3, g_arm_space.player);
    g_arm_space.player_ok = std::isfinite(ov->player[0] + ov->player[1] + ov->player[2]);
    g_arm_ov_frame = ov->frame;
    const auto point = [&](Vec3 p, float out[3]) {
        float d[3];
        map_dir(m, p - c, d);
        for (int i = 0; i < 3; i++) out[i] = ov->eye[i] + d[i] * scale;
    };
    const auto direction = [&](Vec3 d, float out[3]) {
        map_dir(m, d, out);
        const float len = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        for (int i = 0; i < 3; i++) out[i] = len > 1e-9f ? out[i] / len : 0.0f;
    };
    if (g_phone_cast_on && ov->frame == g_frames && !ov->at_game_camera && g_settings.fp_body) {
        float corners[8][3];
        const auto& a=g_phone_cast_pose;
        const auto& s=g_phone_cast_spec;
        for (int i=0;i<8;i++) {
            const Vec3 q{(i&1 ? .5f : -.5f)*s.width,(i&2 ? .5f : -.5f)*s.length,(i&4 ? .5f : -.5f)*s.thickness};
            point(a.position+quest::rotate(a.orientation,q),corners[i]);
        }
        glx::phone_corners(corners);
    }
    t.on = true;
    t.scale = scale;
    std::copy(ov->raw_head, ov->raw_head + 3, t.head);  // 0.6.5: the joint itself (his palette's), the eyes' ease beside it
    for (int i = 0; i < 3; i++) t.bob[i] = ov->head[i] - ov->raw_head[i];
    t.steady = ov->steady;  // 1.0.1 (item 96)
    std::copy(m.u, m.u + 3, t.up);
    std::copy(m.r, m.r + 3, t.right);
    // 0.6.1: his body turns toward the player's chest (step_chest), not toward the room's forward
    if (g_chest_valid) {
        direction(Vec3{-std::sin(g_chest_rel), 0.0f, -std::cos(g_chest_rel)}, t.forward);
        direction(Vec3{std::cos(g_chest_rel), 0.0f, -std::sin(g_chest_rel)}, t.side);  // his right: he faces the chest's
    } else {
        std::copy(m.f, m.f + 3, t.forward);
        std::copy(m.r, m.r + 3, t.side);
    }
    t.mirrored = m.mirrored;
    // the player's neck: 7 cm under the eyes and 8 cm behind them
    point(Vec3{c.x, c.y - 0.07f, c.z + 0.08f}, t.neck);
    t.neck_valid = true;
    // 0.6.8 the player's look (the head's turn against the anchor, as the left eye's: both turn as one): his head follows
    // it wherever it is drawn (the selfie lens's frame; skin_ik turn_head), never in the eyes' own draws
    direction(quest::rotate(g_frame_rel[0].orientation, Vec3{0.0f, 0.0f, -1.0f}), t.look);
    direction(quest::rotate(g_frame_rel[0].orientation, Vec3{0.0f, 1.0f, 0.0f}), t.look_up);
    t.look_valid = true;
    // 0.5.3: his own skeleton's arms (they name the mesh's elbows and shoulders) and his head hidden
    for (int s = 0; s < 2; s++) {
        ArmJoints j;
        t.joints_valid[s] = player_arm_joints(s, j);
        if (!t.joints_valid[s]) continue;
        std::copy(j.shoulder, j.shoulder + 3, t.shoulder[s]);
        std::copy(j.elbow, j.elbow + 3, t.elbow[s]);
        std::copy(j.wrist, j.wrist + 3, t.wrist[s]);
    }
    t.hide_head = true;
    t.neck_lid = g_settings.neck_closed && g_settings.near_fade && g_settings.body_fade;
    t.parts = g_settings.body_parts;
    t.trunk_behind = !player_fighting();
    // the whole body: what he is doing (0.6.1: the game's own state, body_state.h Move; the turn toward the chest, the
    // legs) and the player's lean and crouch
    t.body_state = g_body_state;
    t.body_follow = g_settings.fp_body != 0;  // the neck camera: his body the game's, only his head hidden
    // 1.0.1 (item 55 b, option wall_body_natural): on a wall his chest follows a little and his trunk stays out of the wall
    // (the game's wall normal, player+0x428)
    t.wall_natural = g_settings.wall_body_natural;
    t.loose_shoulders = g_settings.loose_shoulders;  // 1.0.1 (M5)
    t.wall_valid = g_body_state == kMoveWall && player_wall_normal(t.wall_n);
    t.lean_valid = g_frame_lean_valid && g_settings.fp_body != 0;
    std::copy(g_frame_lean, g_frame_lean + 3, t.lean);
    t.span_m = g_settings.body_span;  // 0.6.9 (menus F): his arms as long as the player's measured ones
    t.arms_always = g_settings.arms_always;  // 0.6.10 (body64): his arms the player's in every frame (skin_ik.h)
    for (int h = 0; h < 2; h++) {
        const HandInput& hi = g_frame_hand[h];
        glx::skin::Hand& out = t.hand[h];
        // the neck camera (option fp_body 0): his arms stay the game's
        out.valid = g_frame_hands_valid && hi.valid && g_settings.fp_body != 0;
        if (!hi.valid) {
            // 0.6.5: a hold kept through a moment the controller is not tracked: the hand stays on it as it lay
            if (climb_held(h) && g_frame_hands_valid && g_settings.fp_body != 0) {
                out.valid = true;
                std::copy(g_climb[h].from, g_climb[h].from + 3, out.wrist);
                std::copy(g_climb[h].f_was, g_climb[h].f_was + 3, out.fingers);
                std::copy(g_climb[h].n, g_climb[h].n + 3, out.back);
                climb_draw(h, out.wrist, out.fingers, out.back);
                out.fixed = true;
                std::copy(hi.curl, hi.curl + 5, out.curl);
            }
            continue;
        }
        Vec3 wrist, fingers, back;
        glove_frame(relative_to_anchor(hi.grip), h == 0, wrist, fingers, back);
        wrist = wrist + fist_stop_offset(h, hi.grip.position);  // 1.0.1 (item 51 h, fist_stop): on the body it met, easing back
        // (a hand held by the world, a hold on a wall: its world place goes into out.wrist, fingers and back HERE, where
        // this step's eye is known; through the room it would shake by a step of his own way. Its touch_adjust: `held`)
        point(wrist, out.wrist);
        direction(fingers, out.fingers);
        direction(back, out.back);
        if (climb_shown(h)) climb_draw(h, out.wrist, out.fingers, out.back);  // 0.6.5: on its hold, or coming off it
        out.fixed = climb_held(h);  // (skin_ik moves no held hand along with his head)
        std::copy(hi.curl, hi.curl + 5, out.curl);
    }
    t.fly = g_fly_lies;  // 1.0.1 (item 89b)
    glider_targets(t);  // 1.0.1 (item 80)
    glx::skin::set_targets(t);
    g_last_targets = t;
}

// 0.6.5 his first draw of a frame is in the sun's shadow map, before any camera's: his pose was made there for the eye of
// the step BEFORE (arm_targets ahead of the game's step), his hands a step of his way behind the controllers: 11 cm on
// average and 49 at most in the owner's fights, nothing standing still. skin_ik asks here at that draw: the view this step
// gave the engine is known by then.
glx::skin::Fresh targets_for_pose() {
    if (!g_frame_3d || !g_first_person || g_selfie_now) return glx::skin::Fresh::kStale;
    if (g_arm_space.valid && g_arm_ov_frame == g_frames) return glx::skin::Fresh::kSeen;
    const OwnedView ov = engine_camera_owned();
    if (!ov.valid || ov.frame != g_frames || ov.at_game_camera) return glx::skin::Fresh::kStale;
    float by = 0;
    for (int i = 0; i < 3; i++) by += (ov.eye[i] - g_arm_space.eye[i]) * (ov.eye[i] - g_arm_space.eye[i]);
    by = g_arm_space.valid && g_settings.world_scale > 1e-3f ? std::sqrt(by) / g_settings.world_scale : 0.0f;
    g_meter.made++;
    if (std::isfinite(by)) {
        g_meter.made_sum += by;
        g_meter.made_most = std::max(g_meter.made_most, by);
    }
    arm_targets(&ov);
    return glx::skin::Fresh::kMade;
}

// 0.6.0 the city's people (civilians.h): the view and the player's hands in the game's world, as arm_targets puts his
// arms there (the palm 7 cm on from the wrist toward the fingers, the web's own point). Inactive unless this frame's
// view is the one the hook gave the engine and the game is not holding its play.
CivInput civ_input(double now) {
    CivInput in;
    const OwnedView ov = engine_camera_owned();
    if (!g_frame_3d || !g_first_person || !g_frame_owned || !ov.valid || ov.frame != g_frames ||
        engine_camera_play_held()) {
        return in;
    }
    const WorldMap m = world_map(g_motion.own_yaw());
    const float scale = g_settings.world_scale;
    const Vec3 c = g_frame_centre.position;
    const auto direction = [&](Vec3 d, float out[3]) {
        map_dir(m, d, out);
        const float len = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        for (int i = 0; i < 3; i++) out[i] = len > 1e-9f ? out[i] / len : 0.0f;
    };
    in.active = true;
    in.now = now;
    in.scale = scale;
    std::copy(ov.eye, ov.eye + 3, in.eye);
    std::copy(ov.forward, ov.forward + 3, in.forward);
    std::copy(m.u, m.u + 3, in.up);
    std::copy(ov.player, ov.player + 3, in.player);
    for (int h = 0; h < 2; h++) {
        const HandInput& hi = g_frame_hand[h];
        CivHand& out = in.hand[h];
        if (!g_frame_hands_valid || !hi.valid) continue;
        Vec3 wrist, fingers, back;
        glove_frame(relative_to_anchor(hi.grip), h == 0, wrist, fingers, back);
        float d[3];
        map_dir(m, wrist + fingers * 0.07f - c, d);
        for (int i = 0; i < 3; i++) out.palm[i] = ov.eye[i] + d[i] * scale;
        direction(fingers, out.fingers);
        direction(back, out.back);
        std::copy(hi.curl, hi.curl + 5, out.curl);
        out.valid = true;
    }
    return in;
}

// Is `cam` the view the hook gave the engine (this frame's or, before the step, the last one's)? `matched`: that view,
// its eye the place `cam` was built at.
bool camera_owned(const glx::Camera& cam, OwnedView& matched) {
    const OwnedView ov = engine_camera_owned();
    matched = ov;
    // (0.6.2: a cutscene around him too: the view hung at the cutscene's camera)
    // (0.6.5: third person too, its view hung at the game's camera)
    if (!(ov.valid && ov.frame >= g_frames - 1 && (g_first_person || g_cine_3d || ov.at_game_camera))) return false;
    float at[3];
    camera_position(cam, at);
    const auto near = [&](const float e[3]) {
        const float dx = at[0] - e[0], dy = at[1] - e[1], dz = at[2] - e[2];
        return std::sqrt(dx * dx + dy * dy + dz * dz) < 0.05f * g_settings.world_scale;
    };
    if (near(ov.eye)) return true;
    // a pass drawn from an earlier build of this frame (the head a step older): the same view, another place
    for (int i = 0; i < ov.eye_count; i++) {
        if (near(ov.eyes[i])) {
            std::copy(ov.eyes[i], ov.eyes[i] + 3, matched.eye);
            return true;
        }
    }
    return false;
}

// 0.6.0 smoother motion: what this frame's scene was drawn from (space_warp.h WarpView): the camera's view space (first
// person: the eyes' centre; third person: the anchor, the view levelled as the eyes see it), each eye's clip space
// from it, and the depth range.
// 0.6.0: his posed limbs this frame (gl/skin_ik body_limbs: world capsules, the same parts in the same order every
// frame) for SpaceWarp: the pixels of his arms and legs move as they do, not as the world behind them. Empty when his
// body was not posed (third person, the neck camera, a cutscene): the warp then moves him with the world.
// 0.6.0: his posed limbs (gl/skin_ik body_limbs) back in the room (tracking, metres), for the hand touch: what the
// depth shows there is his own arm, trunk or leg, not a wall. Arm_targets' mapping undone: a world point w is
// eye + map_dir(m, p - centre) * scale for the room point p (against the anchor). His hands are left out: the touch
// has its own, as it left them.
int overlay_body(BodyCapsule* out, int max) {
    const ArmSpace& a = g_arm_space;
    if (!a.valid || !g_first_person) return 0;
    float pa[kWarpLimbs][3], pb[kWarpLimbs][3], r[kWarpLimbs];
    const int n = glx::skin::body_limbs(pa, pb, r, kWarpLimbs);
    const Quat yaw = quest::yaw_quat(a.anchor_yaw);
    const auto room = [&](const float w[3]) {
        float d[3];
        for (int i = 0; i < 3; i++) d[i] = (w[i] - a.eye[i]) / a.scale;
        const Vec3 v{d[0] * a.m.r[0] + d[1] * a.m.r[1] + d[2] * a.m.r[2],
                     d[0] * a.m.u[0] + d[1] * a.m.u[1] + d[2] * a.m.u[2],
                     -(d[0] * a.m.f[0] + d[1] * a.m.f[1] + d[2] * a.m.f[2])};
        return a.anchor_pos + quest::rotate(yaw, a.centre + v);
    };
    int k = 0;
    for (int i = 0; i < n && i < kWarpLimbs && k < max; i++) {
        if (i == 4 || i == 5) continue;  // his hands (skin_ik.h: upper arms, forearms, hands, thighs, shins, torso)
        const Vec3 A = room(pa[i]), B = room(pb[i]);
        const float rad = r[i] / a.scale;
        if (!(std::isfinite(A.x + A.y + A.z + B.x + B.y + B.z + rad) && rad > 0 && rad < 0.5f)) continue;
        out[k].a = A;
        out[k].b = B;
        out[k].r = rad;
        k++;
    }
    return k;
}

// 0.6.5 after the frame's draws: his drawn wrists in the room against the controllers, his elbows and knees against his
// head (motion_meter.h; told in the 10 s log, nothing is changed by it).
void meter_body(const quest::FrameInfo& fi, const glx::skin::Status& ik, float dt) {
    const ArmSpace& a = g_arm_space;
    if (!g_last_targets.on || !a.valid || !(a.scale > 1e-3f)) {
        g_meter.gap();
        return;
    }
    g_meter.frames++;
    if (!ik.body && !ik.posed[0] && !ik.posed[1]) {
        g_meter.missed++;
        g_meter.gap();
        return;
    }
    if (ik.moved > 0) {
        g_meter.moved++;
        g_meter.moved_most = std::max(g_meter.moved_most, ik.moved / a.scale);
    }
    const Quat yaw = quest::yaw_quat(a.anchor_yaw);
    for (int h = 0; h < 2; h++) {
        // (0.6.5: a hand on a hold, or eased off one, is the world's, not the controller's: not measured against it)
        if (!ik.settled[h] || !fi.hand_valid[h] || climb_shown(h)) {
            g_meter.hand[h].gap();
            continue;
        }
        float d[3];
        for (int i = 0; i < 3; i++) d[i] = (ik.wrist[h][i] - a.eye[i]) / a.scale;
        const Vec3 v{d[0] * a.m.r[0] + d[1] * a.m.r[1] + d[2] * a.m.r[2], d[0] * a.m.u[0] + d[1] * a.m.u[1] + d[2] * a.m.u[2],
                     -(d[0] * a.m.f[0] + d[1] * a.m.f[1] + d[2] * a.m.f[2])};
        Vec3 wrist, fingers, back;
        glove_frame(fi.hand_grip[h], h == 0, wrist, fingers, back);
        g_meter.hand[h].add(wrist, a.anchor_pos + quest::rotate(yaw, a.centre + v), dt,
                            quest::length(g_overlay.push_of(h)) > 0.001f);
    }
    float pa[kWarpLimbs][3], pb[kWarpLimbs][3], r[kWarpLimbs];
    const int n = glx::skin::body_limbs(pa, pb, r, kWarpLimbs);
    const auto add = [&](PopCounter& c, int part) {  // (skin_ik.h: upper arms, forearms, hands, thighs, shins, torso)
        if (part >= n || !(dt < 0.1f)) return c.gap();
        const float* p = pa[part];
        c.add(Vec3{(p[0] - g_last_targets.head[0]) / a.scale, (p[1] - g_last_targets.head[1]) / a.scale,
                   (p[2] - g_last_targets.head[2]) / a.scale});
    };
    for (int s = 0; s < 2; s++) add(g_meter.elbow[s], 2 + s), add(g_meter.knee[s], 8 + s);
}

// 0.6.0: the room in the game's world this frame, for the hand touch (overlay.h WorldFromRoom): arm_targets' own map,
// world = eye + scale * M * (R_yaw^T (p - anchor) - centre), M's columns the world's right, up and back (map_dir). Only
// in first person and for this frame's arm space (overlay_body undoes the same map).
WorldFromRoom overlay_world() {
    WorldFromRoom w;
    const ArmSpace& a = g_arm_space;
    if (!a.valid || !g_first_person || a.frame != g_frames || !(a.scale > 1e-3f)) return w;
    float M[3][3];
    for (int i = 0; i < 3; i++) {
        M[i][0] = a.m.r[i];
        M[i][1] = a.m.u[i];
        M[i][2] = -a.m.f[i];
    }
    const Quat yaw = quest::yaw_quat(a.anchor_yaw);
    float R[3][3];
    for (int j = 0; j < 3; j++) {
        const Vec3 e = quest::rotate(yaw, Vec3{j == 0 ? 1.0f : 0.0f, j == 1 ? 1.0f : 0.0f, j == 2 ? 1.0f : 0.0f});
        R[0][j] = e.x, R[1][j] = e.y, R[2][j] = e.z;
    }
    const float A[3] = {a.anchor_pos.x, a.anchor_pos.y, a.anchor_pos.z};
    const float C[3] = {a.centre.x, a.centre.y, a.centre.z};
    for (int i = 0; i < 3; i++) {
        float mc = 0, la = 0;
        for (int k = 0; k < 3; k++) {
            float v = 0;
            for (int j = 0; j < 3; j++) v += M[i][j] * R[k][j];  // (M R^T)[i][k]
            w.lin[3 * i + k] = a.scale * v;
            mc += M[i][k] * C[k];
        }
        for (int k = 0; k < 3; k++) la += w.lin[3 * i + k] * A[k];
        w.t[i] = a.eye[i] - a.scale * mc - la;
    }
    w.scale = a.scale;
    bool ok = std::isfinite(w.scale);
    for (float v : w.lin) ok = ok && std::isfinite(v);
    for (float v : w.t) ok = ok && std::isfinite(v);
    w.valid = ok;
    return w;
}

// ---- 1.0.1 (item 51 d, e, h; "cfx"; options combat_reactions, combat_vfx, combat_impact, fist_stop; vr/combat_feel.h): his blows
// felt and seen where his fist meets an enemy. Each frame before the game's step (combat_feel_arm): the blow on its way for the
// game's side (game_events.cpp combat_fx_*: the game's spark at the side met, its flash on a hard or heavy blow, the hurt along
// the fist), the knock as his fist meets a body and the drawn fist's stop there (arm_targets); after the step
// (combat_feel_landed): the heavy blow's haptics and the log (the hit-stop's length: the frame's hit-stop block). Never in a
// cutscene, a QTE, a menu, the game's own shot, with the phone out or in third person (the gate); each cue once and bounded
// (at most 5 knocks a second a hand), gone the moment it no longer applies (the gate shut: the fist back on his hand).
// JOIN (cin): g_cfx_touch / g_cfx_cue stand for cin's g_combat_contact[2] (combat_contact.h, set right after the pad's frame)
// and its prompt answer (combat_cue.h): the join points combat_feel_arm at them (cfx report, "JOIN").
combat_feel::StrokeWay g_cfx_ways;
combat_feel::FistStop g_cfx_stop[2];
combat_feel::Flurry g_cfx_flurry;
combat_feel::Blow g_cfx_blow;           // this frame's (before the step)
CombatContact g_cfx_touch[2];           // JOIN: cin's contacts (one a hand a frame, room space)
CombatCue g_cfx_cue;                    // JOIN: cin's prompt answered this frame
cfx_glue::Handed g_cfx_handed;          // the join (cfx_glue.h): what of cin's this frame was handed already
bool g_cfx_gate = false;                // this frame's gate, with any of the four options on
long g_cfx_id = 0;                      // the blows armed so far (each a new id: its flash once)
// Session 87 (combat_blow.h): his throws and the game's attacks they became (combat_blows_frame, before the step); the throw whose
// blow landed in this step (none: no blow, or none of his hands'), and whether it is that throw's first landing
blows::Ledger g_blows;
blows::Throw* g_blow_now = nullptr;
bool g_blow_first = false;
struct CfxCount {
    long blows = 0, knocks = 0, merged = 0, stops = 0, heavy = 0, cues = 0;
    long tier[4] = {};
};
CfxCount g_cfx_count;

void cfx_buzz(int hand, double now, const combat_feel::Buzz& b) {
    if (b.amp <= 0) return;
    for (int h = 0; h < 2; h++) {
        if (hand == h || hand < 0) clip(h, now, b.amp, b.hold, b.fade);
    }
}

// The drawn fist's place against the real one (anchor space, added to his wrist in arm_targets): zero but for a moment after
// his fist met a body (fist_stop).
Vec3 fist_stop_offset(int h, const Vec3& real) {
    if (h < 0 || h > 1 || !g_settings.fist_stop || !g_cfx_gate) return Vec3{0, 0, 0};
    const Vec3 off = g_cfx_stop[h].offset(real, now_seconds());
    return quest::rotate(quest::conjugate(quest::yaw_quat(g_anchor_yaw)), off);
}

bool c51_going_to(const blows::Throw& t, double now, CombatContact& k);         // (below, with the combat's input side)
int c51_arrow_answer(const blows::Throw& t, double now);

void combat_feel_arm(bool gate, double now) {
    using namespace combat_feel;
    const bool any = g_settings.combat_reactions || g_settings.combat_vfx || g_settings.combat_impact || g_settings.fist_stop;
    if (g_cfx_gate && !(gate && any)) g_accents.clear();  // (the gate shuts: no tick after it)
    g_cfx_gate = gate && any;
    for (int h = 0; h < 2; h++) {
        const HandInput& hi = g_frame_hand[h];
        g_cfx_ways.frame(h, hi.grip.position, g_frame_hands_valid && hi.valid, now);
        // (each throw keeps its own stroke's way: the history is 0.4 s at 120 Hz, a throw may wait longer than that to land)
        if (blows::Throw* t = g_blows.stroke_of(h, now); t != nullptr && now - t->at <= 0.15)
            t->way_known = g_cfx_ways.way(h, now, 0.35, t->way);
    }
    const bool impact = g_settings.combat_impact && g_settings.haptics;
    if (!g_cfx_gate) {
        for (FistStop& s : g_cfx_stop) s.clear();
        g_cfx_blow = Blow{};
        combat_fx_arm(CombatFxArm{});
        for (CombatContact& c : g_cfx_touch) c = CombatContact{};
        g_cfx_cue = CombatCue{};
        return;
    }
    // his fist meeting a body (JOIN: cin's contacts): the knock in that hand, the drawn fist's stop
    for (int h = 0; h < 2; h++) {
        const CombatContact& c = g_cfx_touch[h];
        if (!c.on || c.hand != h || c.by != kByTouch) continue;
        if (impact) {
            if (g_cfx_flurry.take(h, now)) {
                cfx_buzz(h, now, contact_buzz(c.speed));
                g_cfx_count.knocks++;
            } else {
                g_cfx_count.merged++;
            }
        }
        if (g_settings.fist_stop) {
            g_cfx_stop[h].begin(c.point, c.normal, c.speed, now);
            g_cfx_count.stops++;
        }
    }
    // a prompt answered (JOIN: cin's): right, a crisp tick then a firmer one; wrong, one dull tap (each once the landing's own clip
    // has ebbed: Accents; its flash goes with the blow itself, below)
    if (g_cfx_cue.on) {
        g_cfx_count.cues++;
        for (int h = 0; h < 2 && impact; h++) {
            if (g_cfx_cue.hand >= 0 && g_cfx_cue.hand != h) continue;
            g_accents.add(h, cue_buzz(g_cfx_cue.ok, false), now, kAccentFor);
            g_accents.add(h, cue_buzz(g_cfx_cue.ok, true), now, kAccentFor + kCueGap, kCueGap);
        }
    }
    // the blow on its way: the throw whose attack of the game's runs now (combat_blow.h), with its own stroke's touch, way and
    // weight; a blow that met no body: where it was going; and the arrow it answers
    BlowIn in;
    in.allowed = true;
    if (const blows::Throw* t = g_blows.landing(now); t != nullptr && t->hand >= 0 && t->kind != blows::kWeb) {
        in.mine = true;
        in.hand = t->hand;
        in.thrown = t->at;
        in.peak = t->peak;
        in.heavy = t->kind != blows::kPunch;  // a counter, the finisher
        in.way_known = t->way_known;
        in.way = t->way;
        in.touch = t->touch;
        in.touch_at = t->touch_at;
        if (!in.touch.on && c51_going_to(*t, now, in.touch)) in.touch_at = now;
        const bool counter = t->kind == blows::kCounter;
        const int answer = in.heavy ? -1 : c51_arrow_answer(*t, now);
        if (counter || answer >= 0) {
            in.cue = CombatCue{true, counter ? kCueCounter : kCueArrow, answer != 0, t->hand, in.touch.on ? in.touch.enemy : -1};
            in.cue_at = now;
        }
    }
    Vec3 right = quest::rotate(quest::yaw_quat(g_anchor_yaw), quest::rotate(g_frame_rel[0].orientation, Vec3{1, 0, 0}));
    right.y = 0;
    in.right = quest::length(right) > 1e-3f ? right * (1.0f / quest::length(right)) : Vec3{1, 0, 0};
    in.now = now;
    const Blow was = g_cfx_blow;
    g_cfx_blow = arm_blow(in);
    if (g_cfx_blow.on && (!was.on || was.thrown != g_cfx_blow.thrown || was.hand != g_cfx_blow.hand)) {
        g_cfx_id++;
        g_cfx_count.blows++;
    }
    CombatFxArm a;
    a.vfx = g_settings.combat_vfx;
    a.reactions = g_settings.combat_reactions;
    a.blow = g_cfx_blow.on;
    a.id = g_cfx_id;
    a.dummy = g_cfx_blow.dummy;
    a.burst = g_cfx_blow.burst;
    a.up = g_up_axis;
    // the fist's way in the game's world: arm_targets' own map of the room (made in the step's draw, so the last step's here:
    // a turn of a frame at most)
    const ArmSpace& s = g_arm_space;
    if (g_cfx_blow.on && g_cfx_blow.way_known && s.valid && g_frames - s.frame <= 2) {
        map_dir(s.m, quest::rotate(quest::conjugate(quest::yaw_quat(s.anchor_yaw)), g_cfx_blow.way), a.way);
        const float l = std::sqrt(a.way[0] * a.way[0] + a.way[1] * a.way[1] + a.way[2] * a.way[2]);
        a.way_ok = l > 1e-6f && std::isfinite(l);
        for (float& v : a.way) v = a.way_ok ? v / l : 0.0f;
        // a mirrored map (the world's up and turn of opposite signs): the room's right is the world's left
        if (s.m.mirrored && (a.dummy == kDummyLeft || a.dummy == kDummyRight)) a.dummy = a.dummy == kDummyLeft ? kDummyRight : kDummyLeft;
    }
    combat_fx_arm(a);
    for (CombatContact& c : g_cfx_touch) c = CombatContact{};  // (each frame's own)
    g_cfx_cue = CombatCue{};
}

// After the step: a heavy blow (a strike circle met, a counter's) landing, felt in the hand that struck and faintly in the other;
// the log ("1.0.1 combat feel": each first, then every 10 s while anything happened).
// (session 87: the weight is the landed blow's: g_cfx_blow was armed for that very throw just before the step)
void combat_feel_landed(int hits_given, double now) {
    using namespace combat_feel;
    static double s_heavy_at = -1;
    const bool impact = g_settings.combat_impact && g_settings.haptics && g_cfx_gate;
    if (hits_given > 0 && g_cfx_blow.on && now - s_heavy_at > 0.09) {
        g_cfx_count.tier[std::clamp(g_cfx_blow.tier, 0, 3)]++;
        if (g_cfx_blow.heavy && impact && g_cfx_blow.hand >= 0) {
            s_heavy_at = now;
            g_cfx_count.heavy++;
            cfx_buzz(g_cfx_blow.hand, now, landing_buzz(kHeavy));
            cfx_buzz(1 - g_cfx_blow.hand, now, echo_buzz(kHeavy));
        }
    } else if (hits_given > 0 && g_blow_now != nullptr && g_blow_now->hand < 0 && impact && now - s_heavy_at > 0.09) {
        s_heavy_at = now;  // (session 87) a counter by the guard or a dodge, the finisher's slam: both his hands did it
        g_cfx_count.heavy++;
        cfx_buzz(-1, now, landing_buzz(kHeavy));
    }
    static double s_log_at = -1;
    static CombatFxStats s_fx;
    static bool s_told_spark = false, s_told_flash = false, s_told_turn = false;
    const CombatFxStats f = take_combat_fx_stats();
    s_fx.landed += f.landed, s_fx.redirected += f.redirected, s_fx.sparks_kept += f.sparks_kept, s_fx.bursts += f.bursts;
    s_fx.faced += f.faced, s_fx.face_kept += f.face_kept, s_fx.face_not_his += f.face_not_his, s_fx.blocked += f.blocked;
    s_fx.turn_most = std::max(s_fx.turn_most, f.turn_most);
    s_fx.calls_effect += f.calls_effect, s_fx.calls_face += f.calls_face;
    if (f.redirected > 0 && !s_told_spark) {
        s_told_spark = true;
        LOGI("vr: 1.0.1 combat: his blow's hit spark moved to the side his fist met (the hit effect hook works)");
    }
    if (f.bursts > 0 && !s_told_flash) {
        s_told_flash = true;
        LOGI("vr: 1.0.1 combat: the game's own impact flash played on a %s blow", g_cfx_blow.heavy ? "heavy" : "hard");
    }
    if (f.faced > 0 && !s_told_turn) {
        s_told_turn = true;
        LOGI("vr: 1.0.1 combat: an enemy's hurt turned along his fist (%.0f degrees; the hurt turn hook works)",
             static_cast<double>(f.turn_most));
    }
    if (s_log_at < 0) s_log_at = now;
    if (now - s_log_at < 10.0) return;
    s_log_at = now;
    const CfxCount& c = g_cfx_count;
    if (c.blows + c.knocks + c.cues + s_fx.landed > 0) {
        LOGI("vr: 1.0.1 combat feel (reactions %s, effects %s, impact %s, fist stop %s): blows %ld (landed light %ld, medium %ld, "
             "hard %ld, heavy %ld), knocks %ld (merged %ld), fist stops %ld, heavy felt %ld, prompts answered %ld; the game's: hit "
             "effects %ld (sparks moved %ld, kept %ld), flashes %ld, hurts turned %ld (kept %ld, not his blow's %ld; the largest "
             "%.0f degrees), calls refused %ld; the two hooked functions called %ld and %ld times (all callers)",
             g_settings.combat_reactions ? "on" : "off", g_settings.combat_vfx ? "on" : "off",
             g_settings.combat_impact ? "on" : "off", g_settings.fist_stop ? "on" : "off", c.blows, c.tier[0], c.tier[1],
             c.tier[2], c.tier[3], c.knocks, c.merged, c.stops, c.heavy, c.cues, s_fx.landed, s_fx.redirected,
             s_fx.sparks_kept, s_fx.bursts, s_fx.faced, s_fx.face_kept, s_fx.face_not_his,
             static_cast<double>(s_fx.turn_most), s_fx.blocked, s_fx.calls_effect, s_fx.calls_face);
    }
    g_cfx_count = CfxCount{};
    s_fx = CombatFxStats{};
}

WarpBody warp_body() {
    WarpBody b;
    float a[kWarpLimbs][3], e[kWarpLimbs][3], r[kWarpLimbs];
    int n = glx::skin::warp_limbs(a, e, r, kWarpLimbs - glx::kCapeLimbs);  // (0.6.5: sized to his mesh, his feet and shoulders too)
    if (n <= 0 || n > kWarpLimbs - glx::kCapeLimbs) return b;
    n += glx::cape_limbs(a + n, e + n, r + n, kWarpLimbs - n);  // 1.0.1 (item 104)
    for (int i = 0; i < n; i++) {
        WarpLimb& l = b.limb[i];
        for (int k = 0; k < 3; k++) {
            l.a[k] = a[i][k];
            l.b[k] = e[i][k];
        }
        l.radius = r[i];
        if (!(std::isfinite(l.a[0] + l.a[1] + l.a[2] + l.b[0] + l.b[1] + l.b[2] + l.radius) && l.radius >= 0)) return WarpBody{};
    }
    b.count = n;
    b.valid = true;
    return b;
}

WarpView warp_view(const glx::Camera& cam) {
    WarpView v;
    if (!cam.valid) return v;
    OwnedView matched;
    const bool owned = camera_owned(cam, matched);
    const Mat4& p = cam.projection;
    // the distances window depth 0 and 1 stand for (the game's units along the view, to metres)
    const float f = cam.forward, sc = g_settings.world_scale;
    const float dn = p.at(2, 2) + p.at(3, 2), df = p.at(2, 2) - p.at(3, 2);
    if (std::fabs(dn) < 1e-9f || std::fabs(df) < 1e-9f || !(sc > 0)) return v;
    const float zn = -(p.at(2, 3) + p.at(3, 3)) / dn, zf = (p.at(3, 3) - p.at(2, 3)) / df;
    v.near_m = zn / (f * sc);
    v.far_m = zf / (f * sc);
    if (!(v.near_m > 0) || !(v.far_m > v.near_m) || !std::isfinite(v.far_m)) return v;
    v.world_to_base = owned ? cam.view : leveling(cam, false) * cam.view;
    // (0.6.4: as corr_from_camera drew the eyes: the game's own frustum from each eye's place, or each eye's own)
    float game_fov[4];
    const bool game_way = owned && g_settings.eye_test != 5 && g_eyes_frame.way == kWayGameFrustum &&
                          game_frustum_fov(p, f, g_proj_y, game_fov);
    for (int e = 0; e < 2; e++) {
        if (game_way) {
            const Vec3 o = g_eyes_frame.mono ? Vec3{0, 0, 0} : g_frame_rel_c[e].position;
            const float off[3] = {o.x, o.y, o.z};
            v.base_to_clip[e] = game_frustum_eye(p, f, g_proj_y, off, sc);
            continue;
        }
        v.base_to_clip[e] = owned ? eye_from_base(cam, g_frame_rel_c[e], g_frame_fov[e])
                                  : eye_from_base(cam, g_frame_rel[e], g_frame_fov[e]);
    }
    if (game_way) {
        v.lens_valid = true;
        v.lens[0] = v.lens[1] = p;
    }
    if (g_eyes_frame.part && game_way) {
        // 0.6.5: the headset is given the eye's columns of the picture, and the depth's copy is of them: the same in NDC
        // (space_warp_math.cpp warp_columns, tests/space_warp_test.cpp)
        // (0.6.9 R3: each eye its own frustum: the columns of the one frustum's picture as wide as it would have been; the
        // scene's pictures and the depth's copies are those columns alone, the same NDC)
        const int sw = g_eyes_frame.crop > 0 ? g_eyes_frame.crop : glx::target_width(glx::kLeft);
        for (int e = 0; e < 2; e++) {
            v.base_to_clip[e] = warp_columns(v.base_to_clip[e], g_eyes_frame.dots[e][0], g_eyes_frame.dots[e][1], sw);
            v.lens[e] = warp_columns(p, g_eyes_frame.dots[e][0], g_eyes_frame.dots[e][1], sw);
        }
    }
    const float sy = g_proj_y, sx = -f * g_proj_y;
    v.axis[0] = sx;
    v.axis[1] = sy;
    v.axis[2] = -f;
    v.base = owned ? g_frame_centre : Pose{};
    v.scale = sc;
    v.flipped = g_proj_y < 0;
    v.kind = owned ? (matched.at_game_camera ? 2 : 1) : 0;  // (0.6.2: a cutscene around him is its own kind)
    v.anchor = g_anchor_serial;
    v.anchor_pose = Pose{g_anchor_pos, quest::yaw_quat(g_anchor_yaw)};
    v.frame = g_frames;
    v.valid = true;
    return v;
}

// 0.6.9 (selfie_live) the eyes' frame's camera seen: the lens's matrix (set_lens: the camera's clip space to the lens's, as an
// eye's: its place and turn against the eyes' centre the camera is at, its field of view the glass's 9:16), and the
// backdrop's seed turned into the lens (g_selfie_h; g_selfie_stale: a seed is due). None: the lens not live this frame.
void selfie_lens_matrix(const glx::Camera& cam, const OwnedView& matched, bool his_eyes) {
    const float nowhere[3] = {0, 0, 0};
    if (!g_selfie_live || !his_eyes || !g_projy_known || !matched.valid) {
        glx::set_lens(false, Mat4::identity(), 0, 0, nowhere, 0);
        return;
    }
    const Pose lens = relative_to_anchor(g_selfie_lens);
    const Quat inv = quest::conjugate(g_frame_centre.orientation);
    const Pose rel{quest::rotate(inv, lens.position - g_frame_centre.position), inv * lens.orientation};
    const float tv = std::tan(0.5f * kPhoneSelfieFovY);
    const float th = tv * static_cast<float>(kPhoneCamTexW) / static_cast<float>(kPhoneCamTexH);
    const float fov[4] = {-std::atan(th), std::atan(th), std::atan(tv), -std::atan(tv)};
    const Mat4 c = eye_correction(cam, rel, fov, true);
    glx::set_lens(true, c, kPhoneSelfieLiveW, kPhoneSelfieLiveH, matched.raw_head, 0.32f * g_settings.world_scale);
    g_selfie_stale = true;
    if (!g_back_k_ok) return;
    double kl[9];
    phone_direction_rows(c * cam.projection, cam.view, kl);
    float mid[2] = {0, 0};
    bool in_front = false;
    if (!phone_backdrop_turn(kl, g_back_k, g_selfie_h, mid, in_front)) return;
    // the lens's middle in the seed's picture (its middle 55% each way: the lens's edges still in it), and how far he is
    // from where it was taken
    const bool middle = in_front && std::fabs(mid[0]) < 0.55f && std::fabs(mid[1]) < 0.55f;
    float at[3];
    camera_position(cam, at);
    const float dx = at[0] - g_back_at[0], dy = at[1] - g_back_at[1], dz = at[2] - g_back_at[2];
    g_selfie_stale = !middle || std::sqrt(dx * dx + dy * dy + dz * dz) > 1.5f * g_settings.world_scale;
}

// 0.6.9 (multiview R3): the width of the one frustum's picture as 0.6.8 drew it (the eyes' columns are counted in it): the
// scene's pictures' own, or with each eye's own frustum (g_crop_sized) the width they would have had.
int union_width() { return g_crop_sized && g_scene_px.w > 0 ? g_scene_px.w : glx::target_width(glx::kLeft); }
// The scene's pictures' real width (whatever the frame's mode: the layer's target_width is the game's in a flat one).
int scene_real_w() { return g_crop_sized ? g_hand_w : g_scene_px.w; }

// 0.6.6: the columns of the one frustum's picture (`union_w` wide) each eye is handed, for a camera whose frustum's
// tangents are `fov` (left, right, ...): what each eye sees with the spare the head's turn asks (gl/scene_size.h). False:
// the whole picture for both (the eye guard's level, mirrored, no frustum of the port's, nothing to leave out).
bool eye_parts(const float fov[4], bool flip_x, int union_w, int dots[2][2]) {
    if (g_eye_guard.level != 0 || flip_x || !g_eyes_frustum.ok || g_hand_w <= 0 || g_hand_w >= union_w) return false;
    for (int e = 0; e < 2; e++) {
        const int as = g_settings.eye_test == 1 || g_settings.eye_test == 2 ? 0 : g_settings.eye_test == 3 ? 1 : e;
        float x0 = -1, x1 = 1;
        glx::eye_columns(g_eye_corners, g_eyes_frustum.pitch, as, g_spare.across, std::tan(fov[0]), std::tan(fov[1]), x0, x1);
        glx::eye_dots(x0, x1, union_w, g_hand_w, dots[e]);
    }
    return true;
}

// 0.6.9 (multiview R3): each eye's matrix made to draw its own columns `dots` (of the one frustum's picture, `union_w` wide)
// over the whole of the scene's pictures: its own off-axis frustum (gl/scene_size.h crop_map, in front of the eye's
// matrix: x' = a x + b w), and the GL layer told the same map for the screen places the game works out itself (the god
// rays' centre). False: no map (`corr` unchanged).
bool crop_eyes(const int dots[2][2], int union_w, Mat4 corr[2]) {
    float a[2], b[2];
    for (int e = 0; e < 2; e++) {
        if (!glx::crop_map(dots[e][0], dots[e][1], union_w, a[e], b[e])) return false;
    }
    for (int e = 0; e < 2; e++) {
        for (int j = 0; j < 4; j++) corr[e].at(0, j) = a[e] * corr[e].at(0, j) + b[e] * corr[e].at(3, j);
    }
    glx::set_eye_crop(true, a, b);
    if (!g_crop_told) {
        g_crop_told = true;
        LOGI("vr: each eye its own frustum (option eye_frustum): the left eye columns %d-%d, the right %d-%d of the one "
             "frustum's %d, each drawn over the whole of the scene's pictures (%d wide): nothing drawn that no eye sees",
             dots[0][0], dots[0][1], dots[1][0], dots[1][1], union_w, scene_real_w());
    }
    return true;
}

// The matrices again from the frame's own camera, the moment the GL layer sees it (gl_layer.h set_corr_source).
// First person when it is the view the hook gave the engine (this frame's or, before the step, the last one's);
// a camera the hook left as the game had it (a cutscene's) is shown as third person.
bool corr_from_camera(const glx::Camera& cam, Mat4 corr[2]) {
    if (!g_frame_3d) {
        glx::skin::set_targets(glx::skin::Targets{});
        g_last_targets = glx::skin::Targets{};
        glx::set_eye_crop(false, nullptr, nullptr);  // 0.6.9 (R3)
        return false;
    }
    if (g_selfie_now) {
        // 0.6.5 a frame from the phone's selfie lens: the game's own picture from the camera the hook put there (no eye's
        // matrix, no eye's columns, no fade at the eyes; his head and his mask's lenses shown), his arms as the last
        // frame posed them. The eyes' frame (g_eyes_frame, g_last_targets) stays the last frame's.
        OwnedView matched;
        const bool owned = camera_owned(cam, matched);
        g_frame_owned = owned;
        g_at_game_cam = owned && matched.at_game_camera;
        glx::skin::Targets t = g_last_targets;
        t.hide_head = false;
        glx::skin::set_targets(t);
        corr[0] = corr[1] = Mat4::identity();
        const int none[2] = {0, 0};
        glx::set_eye_area(false, none, none);
        glx::set_eye_crop(false, nullptr, nullptr);  // 0.6.9 (R3: the lens's picture is the whole of the scene's)
        glx::set_fade(false, nullptr);
        glx::set_lens_ball(false, nullptr);  // 0.6.9 (fix15)
        glx::set_low_fade(false, nullptr, nullptr);
        const float nowhere[3] = {0, 0, 0};
        glx::set_hide_sphere(false, nowhere, 0);
        // 0.6.8 his mask's lenses (the game puts them at its own head) drawn where his head is drawn: turned to the
        // player's look (skin_ik), leaned, turned with his body
        glx::set_head_follow(true, 0.32f * g_settings.world_scale);
        glx::set_lens(false, Mat4::identity(), 0, 0, nowhere, 0);
        if (g_selfie_seed && matched.valid) {
            // 0.6.9 (selfie_live) a seed of the backdrop: the layer leaves out his own draws (hold_without_him), his mask's
            // lenses and their outline go as in the eyes' frames (the hide sphere, the lens ball round his head joint);
            // this camera kept for the backdrop (its picture's, if it is taken: selfie_frame_end)
            const float r = 0.32f * g_settings.world_scale;
            glx::set_head_follow(false, 0);
            glx::set_hide_sphere(true, matched.raw_head, r);
            Mat4 ball{};
            const bool ball_on = glx::head_cut_matrix(cam.projection, cam.view, matched.raw_head, r, ball);
            glx::set_lens_ball(ball_on, ball.m);
            // (the frame's own camera only: the call before the frame has the last frame's, no lens's)
            if (g_gl_frame_open) {
                phone_direction_rows(cam.projection, cam.view, g_seed_k_new);
                camera_position(cam, g_seed_at_new);
                g_seed_k_new_ok = true;
            }
        }
        return true;
    }
    OwnedView matched;
    const bool owned = camera_owned(cam, matched);
    g_frame_owned = owned;
    g_at_game_cam = owned && matched.at_game_camera;
    // his own arms and his head hidden in first person only; 0.6.2 a cutscene around him has his body as the game
    // animates it (no IK, his head seen: the eyes are not in his head), no fade at the eyes
    const bool his_eyes = owned && g_first_person && !matched.at_game_camera;
    arm_targets(his_eyes ? &matched : nullptr);
    // 0.6.4: the camera the hook gave the engine: each eye the game's own frustum from the eye's place (vr/eye_frustum.h;
    // the headset turns the pictures to the eyes, drawn_views). A camera the hook left as the game had it (third person,
    // a far shot), or Eye test 5: each eye's own frustum and turn (0.6.3's way).
    EyesFrame ef;
    ef.owned = owned;
    const bool fov_ok = owned && game_frustum_fov(cam.projection, cam.forward, g_proj_y, ef.fov);
    bool game_way = fov_ok && g_settings.eye_test != 5;
    for (int e = 0; e < 2 && game_way; e++) {
        // (until the projection's y sign is known, no offset: the eyes would be swapped, the picture is the game's)
        const Vec3 o = g_projy_known ? g_frame_rel_c[e].position : Vec3{0, 0, 0};
        const float off[3] = {o.x, o.y, o.z};
        game_way = game_frustum_correction(cam.projection, cam.forward, g_proj_y, off, g_settings.world_scale, corr[e]);
    }
    if (!game_way) {
        for (int e = 0; e < 2; e++) {
            corr[e] = owned ? eye_correction(cam, g_frame_rel_c[e], g_frame_fov[e], true)
                            : eye_correction(cam, g_frame_rel[e], g_frame_fov[e], false);
        }
    }
    for (int e = 0; e < 2; e++) ef.to_cam[e] = g_frame_rel_c[e].orientation;
    ef.flip_x = -cam.forward * g_proj_y < 0;
    ef.flip_y = g_proj_y < 0;
    ef.way = g_settings.eye_test == 4 ? kWayGameOwn : game_way ? kWayGameFrustum : kWayEyeFrustum;
    ef.mono = game_way && !g_projy_known;
    ef.offset_cm = ef.mono ? 0.0f
                           : 50.0f * quest::length((owned ? g_frame_rel_c[1].position - g_frame_rel_c[0].position
                                                          : g_frame_rel[1].position - g_frame_rel[0].position));
    if (!fov_ok) ef.fov[0] = ef.fov[1] = ef.fov[2] = ef.fov[3] = 0;
    // 0.6.6: the columns of the picture each eye is handed, by the frustum the game really drew with this frame (not
    // mirrored; not where the watch over the pictures has proven it bad: the whole picture then, as in 0.6.4). The game
    // draws the whole picture for each eye: nothing of its drawing is cut (0.6.5 did: gl_layer.h kEyeColumns).
    // 0.6.9 (multiview R3, option eye_frustum): with the scene's pictures made as wide as the columns (g_crop_sized), each
    // eye's matrix takes its columns onto the whole of them (crop_map: its own off-axis frustum); a frame that cannot
    // (not the game's frustum, an eye test, the eye guard's level, mirrored) is given the whole picture, never black.
    const int scene_w = union_width();
    if (ef.way == kWayGameFrustum && eye_parts(ef.fov, ef.flip_x, scene_w, ef.dots) &&
        (!g_crop_sized || g_settings.eye_test == 0)) {
        ef.part = true;
        if (g_crop_sized) ef.crop = crop_eyes(ef.dots, scene_w, corr) ? scene_w : 0;
        if (g_crop_sized && ef.crop == 0) ef.part = false;  // (no map: the whole picture)
    }
    if (g_crop_sized) (ef.crop > 0 ? g_crop_frames : g_crop_whole)++;
    if (ef.crop == 0) glx::set_eye_crop(false, nullptr, nullptr);
    glx::set_hand_columns(ef.part && ef.crop == 0, ef.dots[0], ef.dots[1]);
    g_eyes_frame = ef;
    // 0.6.3 the eyes' test (Support): one view for both eyes, or the game's own picture with nothing done to it
    if (g_settings.eye_test == 1 || g_settings.eye_test == 2) corr[1] = corr[0];
    if (g_settings.eye_test == 3) corr[0] = corr[1];
    if (g_settings.eye_test == 4) corr[0] = corr[1] = Mat4::identity();
    // 1.0.1 (item 59 B, option eye_reflections; gl/twin_look.h): where each eye stands off the camera, read from its own
    // matrix, for what is mirrored in windows, cars and suits (both eyes had the camera's: the reflection lay on the surface)
    {
        float place[6] = {};
        bool known = g_settings.eye_reflections;
        for (int e = 0; e < 2 && known; e++) {
            known = glx::eye_place(corr[e] * cam.projection, cam.view, 0.1f * g_settings.world_scale, place + 3 * e);
        }
        glx::set_eye_places(known ? place : nullptr);
        (known ? g_eye_places : g_eye_places_none)++;
        if (known) {
            float d = 0;
            for (int i = 0; i < 3; i++) d += (place[i] - place[3 + i]) * (place[i] - place[3 + i]);
            g_eye_places_apart = 100.0f * std::sqrt(d) / g_settings.world_scale;
        }
    }
    // 0.6.8 (the owner's "film grain" on his hands): his own head and neck at the eyes left out whole, no dither: a ball
    // round the joint his collapsed head is drawn at (gl/head_cut.h). His hands, arms and chest are never in it.
    {
        Mat4 cut{};
        float off[3] = {0, 0, 0};
        const bool collapsed = glx::skin::head_drawn(off);
        float core[3];
        const bool lid = collapsed && g_settings.neck_closed && g_settings.body_fade && g_settings.near_fade &&
                         glx::skin::body_core(core);
        // 1.0.0 (r73): counted once a frame for the 10 s line (the one line at the eyes' first frame comes before his head was
        // ever drawn closed, so it says 0 there)
        if (his_eyes && g_settings.neck_closed && g_settings.body_fade && g_settings.near_fade && g_lid_frame != g_frames) {
            g_lid_frame = g_frames;
            (lid ? g_lid_frames : g_lid_waits)++;
        }
        const float at[3] = {matched.raw_head[0] + off[0], matched.raw_head[1] + off[1], matched.raw_head[2] + off[2]};
        const float r = (collapsed ? glx::kHeadCutM : glx::kHeadCutWholeM) * g_settings.world_scale;
        // 0.6.10 (body64, option near_fade; gl/head_cut.h near_fade_*): all of him (and any character) fades out near each
        // eye by one ordered dither, the Jak and Daxter port's, his head cut's edge soft; no hard cut 12 cm from the eyes
        // (0.6.9's eye_clearance: the torn rings of his limbs). Made with body_fade off too (then no head cut in it).
        const bool near = his_eyes && g_settings.near_fade;
        const bool on = his_eyes && (g_settings.body_fade || near) && glx::head_cut_matrix(cam.projection, cam.view, at, r, cut);
        bool near_on = false, legs_on = false;
        float near_h = 0, gone = 0, full = 0;
        if (on && near) {
            float t[2][3] = {};
            glx::near_fade_reach(cam.projection, g_settings.world_scale, gone, full);
            if (game_way && g_projy_known) {
                for (int e = 0; e < 2; e++) {
                    const Vec3 o = g_frame_rel_c[e].position;
                    const float off_m[3] = {o.x, o.y, o.z};
                    eye_offset_view(cam.forward, g_proj_y, off_m, g_settings.world_scale, t[e]);
                }
                near_h = glx::near_fade_half(corr, t);
            }
            near_on = glx::near_fade_params(cut, gone, full, near_h, g_settings.body_fade && !lid);
            if (near_on && g_near_frame != g_frames) {  // (once a frame: corr_from_camera can run more than once in it)
                g_near_frame = g_frames;
                g_near_frames++;
                g_near_gone_cm = 100.0f * gone / g_settings.world_scale;
                if (near_h != 0) g_near_eyes++;
            }
        }
        // 1.0.0 (gl/skin_ik.h TVR_ARM_RINGS): the two eyes' places in the world for his arms' fade by rings (the camera's, which
        // is the eyes' middle, and half their distance along the view's x)
        if (his_eyes) {
            float eyes[2][3];
            for (int e = 0; e < 2; e++) {
                for (int i = 0; i < 3; i++) {
                    float mid = 0;
                    for (int k = 0; k < 3; k++) mid -= cam.view.at(k, i) * cam.view.at(k, 3);
                    eyes[e][i] = mid + (e == 0 ? near_h : -near_h) * cam.view.at(0, i);
                }
            }
            glx::skin::set_fade_eyes(near_on ? eyes : nullptr, gone, full);
        }
        if (on && !near_on) glx::eye_clearance(cut, cam.projection, g_settings.world_scale);
        glx::set_fade(on && (g_settings.body_fade || near_on), cut.m);
        // 0.6.9 (fix15, item 6): his hips and legs fade out softly near the eyes (the owner: "weird lower body clipping into
        // the face ... more smoother for the lower torso", his legs still seen): round the same centre, by his legs' bones
        // as drawn (skin_ik body_limbs 6-9: thighs hip to knee, shins knee to ankle; this frame's or one of the last 3
        // frames'). Off: 0.6.8's way.
        bool low_on = false;
        if (on && (g_settings.low_fade || near_on)) {
            float a[16][3], b[16][3], rad[16];
            if (glx::skin::body_limbs(a, b, rad, 16) > 9) {
                for (int s = 0; s < 2; s++) {
                    std::copy(a[6 + s], a[6 + s] + 3, g_low_legs[3 * s]);      // hip
                    std::copy(b[6 + s], b[6 + s] + 3, g_low_legs[3 * s + 1]);  // knee
                    std::copy(b[8 + s], b[8 + s] + 3, g_low_legs[3 * s + 2]);  // ankle
                }
                g_low_legs_frame = g_frames;
            }
            Mat4 low{}, low2{};
            const bool have_legs = (g_settings.low_fade || lid) && g_frames - g_low_legs_frame <= 3 &&
                     glx::low_fade_matrices(cam.view, at, g_low_legs, g_settings.world_scale, low, low2);
            low_on = have_legs && g_settings.low_fade;
            if (g_settings.low_fade) (low_on ? g_low_frames : g_low_none)++;
            legs_on = low_on;
            if (near_on) {
                // 0.6.10: vr_low2's column 3 the eyes' middle (the camera) against the head cut's centre (view space), the
                // legs' part fade (a leg's bone at his head joint: a flip, a kick), eased, and the near plane's depth
                // (gl/head_cut.h near_fade_camera); the legs not known: no legs' fade in vr_low (all zero), vr_low2 sent
                if (!have_legs) low = Mat4{}, low2 = Mat4{};
                bool ask = false;
                if (low_on) {
                    for (int s2 = 0; s2 < 2 && !ask; s2++) {
                        for (int k = 0; k < 2 && !ask; k++) {
                            ask = glx::low_fade_seg(at, g_low_legs[3 * s2 + k], g_low_legs[3 * s2 + k + 1]) <
                                  glx::kLegsAskM * g_settings.world_scale;
                        }
                    }
                }
                const double now = now_seconds();
                if (g_legs_fade_frame != g_frames) {  // (once a frame: corr_from_camera can run more than once in it)
                    g_legs_fade_frame = g_frames;
                    const float dt = g_legs_fade_at < 0 ? 0.0f : static_cast<float>(std::clamp(now - g_legs_fade_at, 0.0, 0.1));
                    g_legs_fade_at = now;
                    glx::legs_part_fade(g_legs_fade, ask, g_legs_asked, now, dt);
                    if (g_legs_fade > 0) g_legs_faded++;
                }
                low_on = glx::near_fade_camera(cam.view, cam.projection, at, g_legs_fade, low2);
                if (low_on && lid && have_legs) {
                    // (the core only where his trunk is drawn: body_parts 0, 1, 5, 6)
                    glx::body_view_params(cam.view, at, core, g_settings.world_scale,
                                          glx::skin::parts_show_trunk(g_settings.body_parts), low, low2);
                    if (!legs_on) low.at(3, 3) = 0;  // keep the hips for the core, disable the leg fade
                }
                if (!low_on) low = Mat4{}, low2 = Mat4{};
            }
            glx::set_low_fade(low_on, low.m, low2.m);
        } else {
            glx::set_low_fade(false, nullptr, nullptr);
        }
        if (his_eyes && !g_near_told) {
            g_near_told = true;
            LOGI("vr: 1.0.0 body_parts %d (%s), neck_closed %d, collar posed this frame %d (0 in this first frame: it closes "
                 "once his head is drawn; the 10 s line \"his body shown\" counts it)", g_settings.body_parts,
                 glx::skin::parts_name(g_settings.body_parts), g_settings.neck_closed, lid);
            LOGI("vr: 0.6.10 his body near the eyes: %s (gone nearer than %.1f cm to %s, whole from %.1f cm)",
                 !g_settings.near_fade
                 ? "0.6.9's hard cuts (option near_fade off: his head's ball and 12 cm from the eyes)"
                 : near_on ? "a dither fade (the Jak and Daxter port's: one 4x4 ordered dither; the near plane's edge never "
                             "seen; his head cut's edge soft; his legs' fade on the same dither; 1.0.0: his arms by "
                             "straight rings; option near_fade on)"
                           : "0.6.9's this frame (no matrix for this camera: tried each frame)",
                 static_cast<double>(100.0f * gone / g_settings.world_scale),
                 near_h != 0 ? "each eye (its own place)" : "the eyes' middle (the eyes' places not told apart yet)",
                 static_cast<double>(100.0f * full / g_settings.world_scale));
        }
        if (on && !g_low_told) {
            g_low_told = true;
            LOGI("vr: 0.6.9 his lower body near the eyes: %s", !g_settings.low_fade
                 ? "drawn as in 0.6.8 (option low_fade off)"
                 : legs_on ? (near_on ? "his hips and legs fade out on the near fade's dither from 40 cm to 17 cm round his "
                                        "head joint (option low_fade on)"
                                      : "his hips and legs fade out by a fine noise from 40 cm to 17 cm round his head joint "
                                        "(his hands, arms, chest never; option low_fade on)")
                          : "as in 0.6.8 this frame (his legs not known yet: tried each frame)");
        }
    }
    // 0.6.5: his mask's lenses are not for his own eyes (they hang at his head joint, wherever the player leans)
    glx::set_hide_sphere(his_eyes, matched.raw_head, 0.32f * g_settings.world_scale);
    // 0.6.9 (fix15): and their black frames (the lenses' outline pass), in the same ball, instead of the head cut round where
    // HIS head is drawn: the game's head stands off that (room scale, his lean, a swing) and the frames hung before the eyes,
    // seen from behind a band of solid black (the owner's 0.6.8 video 25.5-32.2 s). Off (lens_outline 0) or no ball made:
    // 0.6.8's way.
    {
        Mat4 ball{};
        const float r = 0.32f * g_settings.world_scale;
        const bool lens_on = his_eyes && g_settings.lens_outline &&
                             glx::head_cut_matrix(cam.projection, cam.view, matched.raw_head, r, ball);
        glx::set_lens_ball(lens_on, ball.m);
        if (lens_on) {
            double off = 0;  // the game's head joint from the eye (the view's own place: -R^T t)
            for (int i = 0; i < 3; i++) {
                double eye = 0;
                for (int j = 0; j < 3; j++) eye -= static_cast<double>(cam.view.at(j, i)) * cam.view.at(j, 3);
                off += (matched.raw_head[i] - eye) * (matched.raw_head[i] - eye);
            }
            off = std::sqrt(off);
            g_lens_frames++;
            g_lens_off_sum += off;
            g_lens_off_most = std::max(g_lens_off_most, off);
        }
        if (his_eyes && !g_lens_told) {
            g_lens_told = true;
            LOGI("vr: 0.6.9 his mask's lens frames (their outline pass) at the eyes: %s", !g_settings.lens_outline
                 ? "drawn as in 0.6.8 (option lens_outline off: only the head cut round his drawn head)"
                 : lens_on ? "left out within 32 cm of the game's head joint, as the lenses are (option lens_outline on)"
                           : "as in 0.6.8 this frame (no ball for this camera: tried again each frame)");
        }
    }
    glx::set_head_follow(false, 0);  // (0.6.8: the selfie lens's frame alone)
    selfie_lens_matrix(cam, matched, his_eyes);  // 0.6.9 (selfie_live)
    return true;
}

// 0.6.6: the eyes' matrices for the draws that come before any that shows the frame's camera (many of the game's materials
// have a world-view-projection alone: the layer cannot split a camera off those). Made from last frame's camera
// (corr_from_camera before the step) they put such a draw's things at near_now / near_then of their right distance between
// the eyes in the frame the near plane changes (a jump off the ground: 1.5 times), off by the frusta's shares as the spare
// changes, and wholly elsewhere after a frame from the phone's lens or a menu (that camera is no eye's). The projection the
// hook will give the camera is known: theirs is made from it (vr/eye_frustum.h EarlyLens), while the engine is proven to
// make its camera as planned (else last frame's camera's, as until 0.6.5). True: `corr` are this frame's.
bool corr_before_draws(const glx::Camera& cam, Mat4 corr[2]) {
    const int test = g_settings.eye_test;
    Mat4 p;
    const bool planned = cam.valid && g_early_lens.step(cam.projection, cam.forward, g_lens_seen, g_planned_lens, p);
    if (!planned || g_selfie_now || !g_projy_known || test == 4 || test == 5) {
        g_early_ways[0]++;
        return false;
    }
    Mat4 made[2];
    for (int e = 0; e < 2; e++) {
        const int as = test == 1 || test == 2 ? 0 : test == 3 ? 1 : e;
        const Vec3 o = g_frame_rel_c[as].position;
        const float off[3] = {o.x, o.y, o.z};
        if (!game_frustum_correction(p, cam.forward, g_proj_y, off, g_settings.world_scale, made[e])) {
            g_early_ways[0]++;
            return false;
        }
    }
    // 0.6.9 (multiview R3): each eye its own frustum for these too, as corr_from_camera will make it from the same plan
    if (g_crop_sized && test == 0) {
        float fov[4];
        int dots[2][2] = {};
        const bool flip_x = -cam.forward * g_proj_y < 0;
        const int union_w = union_width();
        if (!game_frustum_fov(p, cam.forward, g_proj_y, fov) || !eye_parts(fov, flip_x, union_w, dots) ||
            !crop_eyes(dots, union_w, made)) {
            g_early_ways[0]++;  // (last frame's way for them: the frame may be given the whole picture)
            return false;
        }
    }
    corr[0] = made[0];
    corr[1] = made[1];
    g_early_ways[same_plan(g_lens_seen, g_planned_lens) ? 1 : 2]++;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Placing the screens

// 1.0.3: the screens stand still; `by`: who had them placed (his sticks, the menu's Recentre, the run's first place ...).
FirstPlace g_first_place;
bool g_screens_flat = true;   // the last frame showed the game's 2D (no 3D play or cutscene round him) or the VR menu
// (these four stood further down: recentre and carry_screens place them)
bool g_opts_shown = false;
Pose g_opts_pose;
quest::PanelLayer g_load_panel;   // the loading's card as it was shown last (a menu's frame)
bool g_menu_placed = false;
float g_menu_yaw = 0;
Vec3 g_menu_head;
// The VR menu's place: ahead of the eyes, level, facing them, held still in the room while open.
Pose options_place(const Pose& head) {
    const Quat q = quest::yaw_quat(quest::tracking_yaw(head.orientation));
    return Pose{head.position + quest::rotate(q, Vec3{0, -0.06f, -1.3f}), q};
}
void recentre(const Pose& head, const char* by) {
    g_anchor_serial++;
    g_anchor_pos = head.position;
    g_anchor_yaw = quest::tracking_yaw(head.orientation);
    g_hud_follow.centre(g_anchor_yaw);
    g_anchored = true;
    g_cutscene_placed = false;
    g_cine_origin_set = false;  // 0.6.2: a cutscene around him counts again from here
    g_menu_placed = false;  // 1.0.3: the pause too, before him anew
    if (g_opts_shown) g_opts_pose = options_place(head);
    LOGI("vr: recentred (by %s)", by);
}

// 1.0.3 (still_screen.h): the headset counts the room from a new origin: every standing screen stays where it stands.
void carry_screens(const Pose& origin) {
    g_anchor_serial++;
    const Pose a = carried(origin, Pose{g_anchor_pos, quest::yaw_quat(g_anchor_yaw)});
    g_anchor_pos = a.position;
    g_anchor_yaw = quest::tracking_yaw(a.orientation);
    g_hud_follow.centre(g_anchor_yaw);
    g_cutscene_pose = carried(origin, g_cutscene_pose);
    g_opts_pose = carried(origin, g_opts_pose);
    g_load_panel.pose = carried(origin, g_load_panel.pose);
    const Pose m = carried(origin, Pose{g_menu_head, quest::yaw_quat(g_menu_yaw)});
    g_menu_head = m.position;
    g_menu_yaw = quest::tracking_yaw(m.orientation);
    LOGI("vr: the headset counts the room from a new place (%.2f m, %.0f deg off): the screens stay where they stand",
         static_cast<double>(quest::length(origin.position)), static_cast<double>(quest::tracking_yaw(origin.orientation) * 57.2958f));
}

Pose screen_pose() {
    const Quat q = quest::yaw_quat(g_anchor_yaw);
    return Pose{g_anchor_pos + quest::rotate(q, Vec3{0, -0.05f, -g_settings.screen_distance}), q};
}

// The cutscene's screen: the big screen's distance, level, before the head as it was when the cutscene began.
Pose cutscene_pose(const Pose& head) {
    if (!g_cutscene_placed) {
        const Quat q = quest::yaw_quat(quest::tracking_yaw(head.orientation));
        g_cutscene_pose = Pose{head.position + quest::rotate(q, Vec3{0, 0, -g_settings.screen_distance}), q};
        g_cutscene_placed = true;
    }
    return g_cutscene_pose;
}

Pose hud_pose(const Pose& head, double dt, bool fight) {
    // The HUD follows the head lazily: still for small looks, along when the head turns away, left and right and (0.4.0)
    // up and down too (looking up a building or down from a roof no longer leaves it behind; never more than 35 degrees
    // up or 45 down, where a neck stays). In a fight it keeps closer and quicker (the counter's flash and the QTE
    // prompts follow the turn to face an enemy). 1.0.0 (hud74, vr/hud_follow.h): till it is centred before him again, not
    // dragged along at the dead zone's edge; a cutscene's at one calm place.
    const Vec3 fwd = quest::rotate(head.orientation, Vec3{0, 0, -1});
    const float look_pitch = std::asin(std::clamp(fwd.y, -1.0f, 1.0f));
    g_hud_follow.update(quest::tracking_yaw(head.orientation), look_pitch, static_cast<float>(dt),
                        g_cine_3d ? HudFollow::kCutscene : fight ? HudFollow::kFight : HudFollow::kPlay);
    // yaw, then the pitch about the sheet's own x axis: it stays square to the eyes
    const float hp = g_hud_follow.pitch * 0.5f;
    const Quat q = quest::yaw_quat(g_hud_follow.yaw) * Quat{std::sin(hp), 0, 0, std::cos(hp)};
    return Pose{head.position + quest::rotate(q, Vec3{0, -0.10f, -g_settings.hud_distance}), q};
}

// The phone: over the holding hand, its face to the eyes, turned with the wrist.
Pose phone_pose(const quest::FrameInfo& fi, int hand) {
    const Pose& g = fi.hand_grip[hand];
    const Vec3 up_g = quest::rotate(g.orientation, Vec3{0, 1, 0});
    const Vec3 fwd_g = quest::rotate(g.orientation, Vec3{0, 0, -1});
    const Vec3 pos = g.position + up_g * 0.085f + fwd_g * 0.02f;
    const Vec3 z = normalize(fi.head.position - pos);
    Vec3 xr = quest::rotate(g.orientation, Vec3{1, 0, 0});
    xr = normalize(xr - z * dot(xr, z));
    if (quest::length(xr) < 0.5f) xr = normalize(cross(Vec3{0, 1, 0}, z));
    // the wrist's roll, but never past a quarter turn from level (a phone read sideways is no use)
    const Vec3 level = normalize(cross(Vec3{0, 1, 0}, z));
    if (quest::length(level) > 0.5f && dot(xr, level) < 0.3f) {
        xr = normalize(level * 0.7f + xr * 0.3f);
    }
    const Vec3 ya = cross(z, xr);
    return Pose{pos, quat_from_axes(xr, ya, z)};
}

// ---------------------------------------------------------------------------------------------------------------
// The pointer

struct PointerHit {
    bool hit = false;
    bool plane = false;  // 0.6.9: the ray meets the panel's plane (u, v are where; else they are nothing)
    Vec3 origin, dir, point;
    float distance = 0;
    float u = 0, v = 0;
    bool curved = false;  // 0.6.9 (menus G): met on the curved screen (`inward` its way toward the eyes there)
    Vec3 inward;
};

// 0.6.9 (menus G, xr/stage.h): the screen the game's 2D is on this frame, curved about the eyes (not on: flat), as the
// headset is given it (the panel's curve): the pointer meets the picture where it is drawn
quest::CurvedScreen g_curve_now;
MenuCard g_menu_card;  // 0.6.10 (menu_guard.h): no picture without a menu on the menu's card
long g_card_hidden = 0, g_card_kept = 0, g_card_lines = 0;
// 1.0.1 (item 59 D, vr/load_card.h): a loading's last picture kept on its card until the game's first drawn picture in 3D
LoadCard g_load_card;
long g_load_frames[3] = {0, 0, 0};  // its frames: the game's black "Loading...", a wait, under the 3D's cover
char g_load_menu[48] = {};  // the menu's screen named last since 3D play ("" none yet, "-" play since)
long g_stage_frames = 0, g_stage_curved = 0, g_stage_snap = 0;  // the 10 s line: frames with the backdrop, curved, the
                                                                // pause snapshot faded into it

PointerHit point_at_curved(const quest::FrameInfo& fi, int hand, const quest::CurvedScreen& c) {
    PointerHit out;
    if (!fi.hand_valid[hand]) return out;
    const Pose& aim = fi.hand_aim[hand];
    out.origin = aim.position;
    out.dir = normalize(quest::rotate(aim.orientation, Vec3{0, 0, -1}));
    const quest::CurvedHit h = quest::curved_hit(c, out.origin, out.dir);
    out.plane = h.plane;
    out.hit = h.hit;
    out.point = h.point;
    out.distance = h.distance;
    out.u = h.u;
    out.v = h.v;
    out.curved = true;
    out.inward = h.inward;
    return out;
}

PointerHit point_at(const quest::FrameInfo& fi, int hand, const Pose& screen, float width, float height) {
    PointerHit out;
    if (!fi.hand_valid[hand]) {
        return out;
    }
    const Pose& aim = fi.hand_aim[hand];
    out.origin = aim.position;
    out.dir = normalize(quest::rotate(aim.orientation, Vec3{0, 0, -1}));
    const Vec3 n = quest::rotate(screen.orientation, Vec3{0, 0, 1});
    const float denom = dot(out.dir, n);
    if (denom > -1e-4f) {
        return out;
    }
    const float t = dot(screen.position - out.origin, n) / denom;
    if (t <= 0 || t > 20.0f) {
        return out;
    }
    out.point = out.origin + out.dir * t;
    out.plane = true;
    const Vec3 local = quest::rotate(quest::conjugate(screen.orientation), out.point - screen.position);
    out.u = local.x / width + 0.5f;
    out.v = 0.5f - local.y / height;
    out.distance = t;
    out.hit = out.u >= 0 && out.u <= 1 && out.v >= 0 && out.v <= 1;
    return out;
}

void touch_at(JNIEnv* env, bool down, float u, float v, int hand) {
    if (!game_ready()) return;  // (a trigger still held from the launcher's Play: not a tap on the game)
    const int gw = glx::game_width(), gh = glx::game_height();
    const int x = static_cast<int>(std::clamp(u, 0.0f, 1.0f) * static_cast<float>(gw - 1));
    const int y = static_cast<int>(std::clamp(v, 0.0f, 1.0f) * static_cast<float>(gh - 1));
    if (down && !g_touch_down && g_ptr_hud_3d && hud_on_minimap(u, v)) {
        // 0.6.8 (move44): the HUD's minimap is the game's pause: in 3D play the pointer never begins a touch there (the
        // press is spent: let go first)
        g_ptr_stale[hand] = true;
        if (++g_ptr_minimap_kept <= 30) {
            LOGI("vr: a touch on the HUD's minimap (the game's pause) not made: in play the pause is the Menu button's "
                 "(the %s hand at %.2f, %.2f)", hand == 0 ? "left" : "right", u, v);
        }
        return;
    }
    if (down && !g_touch_down) {
        if (g_ptr_hud_3d) {
            static char s_what[96];
            std::snprintf(s_what, sizeof(s_what), "the pointer's touch on the HUD (the %s trigger at %.2f, %.2f)",
                          hand == 0 ? "left" : "right", u, v);
            g_menu_cause.set(s_what, now_seconds());
        }
        {
            char what[40];
            std::snprintf(what, sizeof(what), "a touch at %.2f, %.2f", u, v);
            g_presses.add(now_seconds(), what);  // 0.6.9 (inputs B)
        }
        touch(env, 1, x, y);
        g_touch_down = true;
        g_touch_x = x;
        g_touch_y = y;
        haptic(hand, 0.3f, 0.02f, kFeelMenu);
    } else if (down && g_touch_down && (x != g_touch_x || y != g_touch_y)) {
        touch(env, 2, x, y);
        g_touch_x = x;
        g_touch_y = y;
    } else if (!down && g_touch_down) {
        touch_release(env);
    }
}

// The pointer over a screen: the hand's trigger is a finger on the game's touchscreen.
bool pointer(JNIEnv* env, const quest::FrameInfo& fi, const Pose& screen, float width, float height,
             quest::PointerLayers& layers) {
    const quest::Controls& c = fi.controls;
    const float trig[2] = {c.left_trigger, c.right_trigger};
    for (int h = 0; h < 2; h++) {
        const bool was = g_trigger_down[h];
        g_trigger_down[h] = was ? trig[h] > 0.35f : trig[h] > 0.55f;
        if (!(trig[h] > 0.35f)) g_skip_spent[h] = false, g_ptr_stale[h] = false;  // 0.6.8: let go: its next pull is a touch
        // 1.0.1: only a pull made at the Skip, with it there, skips: one made elsewhere (or before the button came) and held
        // skipped the film as the hand swept over it, or as the button came up under it (a hand not seen this frame: where it
        // points as it is found says)
        if (g_skip_rules && g_trigger_down[h] && fi.hand_valid[h] && !g_skip_button.takes(h, g_skip_in)) g_skip_spent[h] = true;
        if (g_pointer_lock < 0 && g_trigger_down[h] && !was && h != g_pointer_hand && !g_touch_down) {
            g_pointer_hand = h;  // the hand that pulls its trigger points
        }
    }
    const int hand = g_pointer_lock >= 0 ? g_pointer_lock : g_pointer_hand;
    // (0.6.9, menus G: on the curved screen where it is curved; the HUD in 3D is never)
    const PointerHit hit = g_curve_now.on && !g_ptr_hud_3d ? point_at_curved(fi, hand, g_curve_now)
                                                           : point_at(fi, hand, screen, width, height);
    if (hit.hit != g_on_screen) {
        g_on_screen = hit.hit;
        if (hit.hit && !g_skip_rules) haptic(hand, 0.12f, 0.012f, kFeelMenu);  // (1.0.0: in a cutscene the button's ticks)
    }
    // (1.0.0, hud74: in a cutscene with a Skip only a pull at the button is a press: skip_button.h)
    const bool down = g_trigger_down[hand] && !g_ptr_stale[hand] &&
                      (!g_skip_rules || (!g_skip_spent[hand] && g_skip_button.takes(hand, g_skip_in)));
    // 0.6.9 (inputs A, B): each press logged where it was (no cap: a press is a human's); the pointing controller lost or its
    // ray off the panel's plane lets the touch go where it was (until 0.6.8 it was dragged to the corner, 0, 0, held there)
    if (down && !g_ptr_press_was) {
        g_ptr_presses++;
        LOGI("vr: the pointer's press (the %s trigger) at %.2f, %.2f %s (%s)", hand == 0 ? "left" : "right", hit.u, hit.v,
             hit.hit ? "on the panel" : "off the panel", g_ptr_hud_3d ? "the HUD in 3D" : "a menu or a screen");
    }
    g_ptr_press_was = down;
    g_ptr_u = hit.u;
    g_ptr_v = hit.v;
    const bool lost = !fi.hand_valid[hand] || !hit.plane;
    if (lost && g_touch_down) g_ptr_stale[hand] = true;  // 1.0.1: found again with the trigger still held: no second tap
    touch_at(env, down && !lost && (hit.hit || g_touch_down), hit.u, hit.v, hand);
    if (fi.hand_valid[hand]) {
        const float len = hit.hit ? hit.distance : 1.5f;
        const Vec3 center = hit.origin + hit.dir * (len * 0.5f);
        const Vec3 xa = hit.dir;
        const Vec3 to_head = normalize(fi.head.position - center);
        Vec3 za = normalize(to_head - xa * dot(to_head, xa));
        if (quest::length(za) < 0.5f) za = normalize(cross(xa, Vec3{0, 1, 0}));
        const Vec3 ya = cross(za, xa);
        layers.beam = true;
        layers.beam_pose = Pose{center, quat_from_axes(xa, ya, za)};
        layers.beam_length = len;
        if (hit.hit) {
            layers.dot = true;
            const Vec3 n = hit.curved ? hit.inward : quest::rotate(screen.orientation, Vec3{0, 0, 1});
            layers.dot_pose = Pose{hit.point + n * 0.004f, hit.curved ? quest::looking_along(n * -1.0f) : screen.orientation};
            layers.dot_scale = down ? 0.8f : 1.0f;
        }
        layers.look = 1;
    }
    return down;
}

// 1.0.0 (hud74, vr/skip_button.h): the cutscene's Skip button this frame: where it is (on the HUD's sheet around him, or on the
// screen), how far each hand points from it, and what it does: its alpha to the game's clip, its ticks, a log line each change.
void skip_button_frame(const quest::FrameInfo& fi, bool around, bool on_screen, const Pose& panel, float w, float h, double now,
                       float dt, bool any_cutscene) {
    static bool s_cut = false, s_offered = false, s_had = false;
    static double s_began = 0;
    const bool cut = around || on_screen;
    SkipButtonIn& in = g_skip_in;
    in.offered = hud_skip_offered(g_skip_known);
    // 1.0.1: a second film right after the first (the screen stays up between them): the game's Skip gone and there again is a
    // new film's: its own opening black, its own first moment (the first one's lit picture counted for it)
    const bool next_film = cut && s_cut && s_had && in.offered && !s_offered;
    if ((cut && !s_cut) || next_film) s_began = now, g_skip_lit = false, g_skip_dots_next = 0, s_had = false;
    if (!cut) g_skip_lit = false;  // 1.0.1: (it stayed true after a film: item 5's "no ray before the calm place alone" was off)
    s_cut = cut;
    s_offered = in.offered;
    s_had = s_had || in.offered;
    in.now = now;
    in.dt = dt;
    in.cutscene = cut;
    // the film's picture: around him by the counts of the eyes' pictures (dark_cover.h); on the screen by one of its own
    // (the first cutscene opens with 5 s of black). No count in 8 s: taken as there.
    const bool counted = around ? g_settings.dark_stage && g_headset->backdrop_ready() : true;
    in.picture = around ? !g_dark.covering && g_dark.black_run == 0 && (g_dark.seen || (!counted && now - s_began > 0.8))
                        : g_skip_lit;
    if (now - s_began > 8.0 && !(around && (g_dark.covering || g_dark.black_run > 0))) in.picture = true;
    Vec3 at{};
    if (cut) {
        at = on_screen && g_curve_now.on
                 ? quest::curved_point(g_curve_now, kSkipU, kSkipV)
                 : panel.position + quest::rotate(panel.orientation, Vec3{(kSkipU - 0.5f) * w, (0.5f - kSkipV) * h, 0});
    }
    for (int hand = 0; hand < 2; hand++) {
        in.off[hand] = 9;
        if (!cut || !fi.hand_valid[hand] || w <= 0) continue;
        const Vec3 way = normalize(at - fi.hand_aim[hand].position);
        const Vec3 dir = normalize(quest::rotate(fi.hand_aim[hand].orientation, Vec3{0, 0, -1}));
        in.off[hand] = std::acos(std::clamp(dot(way, dir), -1.0f, 1.0f));
    }
    g_skip_rules = cut && g_skip_known && in.offered;
    g_skip_out = g_skip_button.update(in);
    // (no word from the game's HUD: the button stays as the game draws it, 0.6.10's way)
    // 1.0.1 (item 4, vr/skip_button.h SkipOutside): offered where the port sees no cutscene at all: as the game draws it after 1 s
    const float outside = g_skip_outside.alpha(cut || any_cutscene, g_skip_known && in.offered, now);
    if (outside > 0.0f && ++g_skip_outside_told == 1) {
        LOGI("1.0.1 the game's Skip shown where the port sees no cutscene: drawn as the game draws it (its touch as before)");
    }
    set_hud_clips(g_settings.subtitles, g_skip_known ? (cut ? g_skip_out.alpha : outside) : 1.0f);
    if (g_skip_out.tick >= 0) haptic(g_skip_out.tick, 0.16f, 0.015f, kFeelMenu);
    if (g_skip_out.event != SkipButtonOut::kNone && ++g_skip_lines <= 120) {
        const char* by = g_skip_out.near_hand == 0 ? "the left pointer" : "the right pointer";
        LOGI("1.0.0 the cutscene's Skip button %s%s (%.1f s into it, %s)",
             g_skip_out.event == SkipButtonOut::kShown ? "shown for a moment" : g_skip_out.event == SkipButtonOut::kHidden
             ? "hidden" : "brought back by ", g_skip_out.event == SkipButtonOut::kBack ? by : "", cut ? now - s_began : 0.0,
             !cut ? "the cutscene is over" : around ? "around him" : "on the screen");
    }
}

// 1.0.1 (item 8, vr/world_told.h FightLines): what drew a white line in a fight, one line as the fight ends
bool g_fight_ray_kept = false;  // the HUD pointer's ray left out this frame (hud_ray.h fight_hides_ray)
void fight_lines_told(const OverlayFrame& ov, const quest::PointerLayers& layers, bool webs, bool hud_ray, bool fight, double now) {
    static FightLines s_lines;
    static double s_from = 0;
    const bool kept = g_fight_ray_kept;
    g_fight_ray_kept = false;
    if (fight) {
        if (s_lines.frames == 0) s_from = now;
        bool drawn[FightLines::kKinds] = {};
        for (int h = 0; h < 2 && webs; h++) {
            if (!ov.web[h].on) continue;
            const bool own = (g_phys[h].rope.state != RopeState::kNone && g_phys[h].placed) || g_take[h].on;
            drawn[own ? FightLines::kOwnWeb : FightLines::kGameWeb] = true;
        }
        drawn[layers.beam && hud_ray ? FightLines::kHudRay : FightLines::kOtherRay] = layers.beam;
        drawn[FightLines::kGameShot] = g_at_game_cam;
        s_lines.frame(drawn, kept);
    } else if (s_lines.frames > 0) {
        if (s_lines.any()) {
            char text[400];
            s_lines.text(text, sizeof text);
            TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 the white lines of this fight (%.1f s): %s", now - s_from, text);
        }
        s_lines = FightLines{};
    }
}

// 1.0.1 (item 59 D, vr/load_card.h): the loading's picture gone from its card: one line a loading (what was shown, how long)
void load_card_told(const char* in, double now) {
    TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.1 the loading's picture gone in %s after %.2f s: kept over the game's own 2D %ld frames, "
                    "in a wait %ld, under the 3D's cover %ld", in, now - g_load_card.since, g_load_frames[0], g_load_frames[1],
                    g_load_frames[2]);
}

// On the screen: is the film's picture lit yet (counted without waiting, four times a second, until it is).
void skip_button_lit(double now) {
    static bool s_ours = false;  // (a count begun in 3D, ready only now, is not this picture's)
    glx::DotCount c[2];
    if (glx::dots_ready(c)) {
        if (s_ours && c[0].lit * 100 >= c[0].total * 3) g_skip_lit = true;
        s_ours = false;
    }
    if (g_skip_lit || now < g_skip_dots_next) return;
    const unsigned t = glx::target_texture(glx::kLeft);
    const unsigned tex[2] = {t, t};
    if (glx::dots_begin(tex, glx::game_width(), glx::game_height())) s_ours = true, g_skip_dots_next = now + 0.25;
}

// The phone's screen poked with the other hand's first finger: a touch while the fingertip is on the glass. True while
// the finger is near enough to own the screen (the pointer then waits).
bool poke(JNIEnv* env, const quest::FrameInfo& fi, int hand, const Pose& phone, float width, float height,
          quest::PointerLayers& layers) {
    if (!fi.hand_valid[hand]) return false;
    const float curl = hand == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
    const float hand_size = std::clamp(100.0f / std::max(1e-3f, g_settings.world_scale), 0.5f, 2.0f);  // overlay's m_size
    const Vec3 tip = index_tip(fi.hand_grip[hand], hand == 0, curl, hand_size);
    const Vec3 local = quest::rotate(quest::conjugate(phone.orientation), tip - phone.position);
    const float u = local.x / width + 0.5f, v = 0.5f - local.y / height;
    const bool over = u > -0.05f && u < 1.05f && v > -0.05f && v < 1.05f;
    const bool near = over && local.z < 0.05f && local.z > -0.06f;
    // 0.6.9 (inputs I): a touch begins only with the finger pointing (a curled finger is the pointer's trigger)
    const bool on = over && (g_poke_down ? local.z < kPhoneTouchOff : local.z < kPhoneTouchOn && curl <= kPhoneFingerCurl);
    if (on != g_poke_down) {
        g_poke_down = on;
        if (on) haptic(hand, 0.2f, 0.018f, kFeelMenu);
    }
    if (near || g_poke_down) touch_at(env, on, u, v, hand);
    (void)layers;  // 0.6.9 (inputs I): no dot under the finger (the owner: "just remove that")
    return near || g_poke_down;
}

// ---------------------------------------------------------------------------------------------------------------
// The VR options in the headset (InGameOptions.java: the launcher's pages and keys, saved as the launcher saves them).
// Menu held 1 s opens and closes them; a tap of Menu is the game's Start, sent as it is let go. While they are open
// the game gets no input (it keeps running: a tap of Menu first pauses it).

constexpr int kNavUp = 1, kNavDown = 2, kNavLeft = 4, kNavRight = 8, kNavActivate = 16, kNavBack = 32,
              kNavPagePrev = 64, kNavPageNext = 128;
constexpr int kOptRedraw = 1, kOptChanged = 2, kOptClose = 4, kOptClick = 8;
constexpr int kOptMeasure = 16;  // 0.6.9 (menus F): the VR setup's Body step measures this frame
constexpr float kOptionsWidth = 1.15f;  // metres

bool g_opts_broken = false;
std::vector<std::uint8_t> g_opts_java;  // Java's picture (top row first), its direct buffer's memory
std::vector<std::uint8_t> g_opts_gl;    // the same, first row the bottom (GL's)
jobject g_opts_buffer = nullptr;
long long g_opts_serial = 0;
bool g_opts_trigger[2] = {false, false};
int g_opts_hand = 1;
int g_opts_nav_held = 0;
double g_opts_nav_next = 0;
bool g_opts_prev_a = false, g_opts_prev_b = false, g_opts_prev_grip[2] = {false, false};
bool g_opts_on_panel = false;
// the Menu button: down (0.6.8: its press judged by menu_guard.h), the game's Start until
bool g_menu_button = false;
double g_start_until = 0;
// 0.6.8 (move44, menu_guard.h): the Menu button's guard, each controller's speed in the room, what he is doing (the
// refusal's line), the refusals (g_menu_cause is above, with the pointer's)
MenuGuard g_menu_guard;
HandSpeed g_hand_speed[2];
const char* g_busy_what = "plays";
long g_menu_refused = 0;
std::vector<std::uint8_t> g_note_java, g_note_gl;
jobject g_note_buffer = nullptr;
bool g_note_broken = false;

bool java_ok(JNIEnv* env, const char* what, bool& broken) {
    if (!env->ExceptionCheck()) return true;
    env->ExceptionDescribe();
    env->ExceptionClear();
    broken = true;
    LOGE("vr: %s failed in Java: off for this run", what);
    return false;
}

// 0.6.4 one of the port's own sounds (SfxSynth.java: "tap", "phone_out", "phone_away", "spidey_sense", ...), made in code.
bool port_sound(JNIEnv* env, const char* name, float gain) {
    static bool s_broken = false;
    if (s_broken || g_sound_cls == nullptr || g_sound_play == nullptr || env == nullptr) return false;
    jstring n = env->NewStringUTF(name);
    if (n == nullptr) {
        env->ExceptionClear();
        return false;
    }
    env->CallStaticVoidMethod(g_sound_cls, g_sound_play, n, static_cast<jfloat>(gain));
    env->DeleteLocalRef(n);
    const bool played = java_ok(env, "a sound of the port's", s_broken);
    TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 the port's own sound %s (%.2f): %s", name, gain, played ? "asked" : "FAILED");  // (item 88)
    return played;
}

// 1.0.1 (item 97, ears.h): ... heard from where it is in the world (`near_m` > 0: full that near, half at twice as far)
bool ears_now(const float at[3], float gain, float near_m, EarGains& out) {
    const OwnedView ov = engine_camera_owned();
    if (!ears_fresh(ov.valid, ov.frame, g_frames) || g_settings.ear_sound == 0) return false;
    out = ears_at(ov.eye, ov.forward, ov.up, at, std::max(1.0f, g_settings.world_scale), gain, near_m);
    return true;
}
bool port_sound_at(JNIEnv* env, const char* name, float gain, const float at[3], float near_m = 0) {
    static bool s_broken = false;
    EarGains g;
    if (s_broken || env == nullptr || g_sound_cls == nullptr || g_sound_ears == nullptr || !ears_now(at, gain, near_m, g)) return port_sound(env, name, gain);
    jstring n = env->NewStringUTF(name);
    if (n == nullptr) {
        env->ExceptionClear();
        return false;
    }
    env->CallStaticVoidMethod(g_sound_cls, g_sound_ears, n, static_cast<jfloat>(g.left), static_cast<jfloat>(g.right));
    env->DeleteLocalRef(n);
    const bool played = java_ok(env, "a placed sound of the port's", s_broken);
    TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 the port's own sound %s, placed: left %.2f, right %.2f: %s", name, static_cast<double>(g.left), static_cast<double>(g.right), played ? "asked" : "FAILED");
    return played;
}

// 1.0.2 (web_sound.h voice_of; WebSound.java): his web's sound at the trigger: the game's own recordings, by Android's quick way.
// Asked by game_sound for every sound of the game's (nullptr: could it?); no: the game's own way, hundreds of milliseconds later.
jclass g_web_sound_cls = nullptr;
jmethodID g_web_sound_play = nullptr;
long g_voiced[2] = {0, 0}, g_unvoiced = 0;  // the 10 s log
bool web_voice(const char* event) {
    static bool s_broken = false;
    const int voice = web_sound::voice_of(event);
    if (s_broken || g_vm == nullptr || g_web_sound_play == nullptr || g_webless || (event != nullptr && voice == web_sound::kVoiceNone)) return false;
    JNIEnv* env = nullptr;
    if (g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || env == nullptr) return false;
    const float gain = web_sound::voice_gain(voice, game_effects_volume());
    const bool plays = env->CallStaticBooleanMethod(g_web_sound_cls, g_web_sound_play, static_cast<jint>(voice), static_cast<jfloat>(gain)) == JNI_TRUE;
    if (!java_ok(env, "his web's sound", s_broken)) return false;
    if (event == nullptr) return plays;
    if (plays) g_voiced[voice]++;
    else g_unvoiced++;
    TVR_LOG_LIMITED(6, kInfo, "vr: 1.0.2 his web's sound: %s, at %.2f: %s", event, static_cast<double>(gain),
                    plays ? "the game's own recording, played by the port as he pulls" : "not ready: the game's own way is asked (heard later)");
    return plays;
}

// 1.0.3: a web's sound he really hears: true only when the port plays the recording itself. What the port asks of the game's engine is
// not heard (his 1.0.1 video: 0 of 50 shots at the trigger): counted as heard, it would silence the game's own copy, and the web with it.
bool web_heard(const char* event) { return web_voice(nullptr) && game_sound(event); }

jobject direct_buffer(JNIEnv* env, std::vector<std::uint8_t>& memory, size_t size) {
    memory.assign(size, 0);
    jobject local = env->NewDirectByteBuffer(memory.data(), static_cast<jlong>(size));
    if (local == nullptr) {
        env->ExceptionClear();
        return nullptr;
    }
    jobject global = env->NewGlobalRef(local);
    env->DeleteLocalRef(local);
    return global;
}

void flip_rows(const std::vector<std::uint8_t>& from, std::vector<std::uint8_t>& to, int width, int height) {
    const size_t row = static_cast<size_t>(width) * 4;
    to.resize(row * static_cast<size_t>(height));
    for (int y = 0; y < height; y++) {
        std::memcpy(to.data() + static_cast<size_t>(height - 1 - y) * row, from.data() + static_cast<size_t>(y) * row, row);
    }
}

// The note's words as a picture (VrMenu::set_card): null where Java cannot draw it (the headset's letters then).
const std::uint8_t* note_card(void* ctx, const char* text) {
    auto* env = static_cast<JNIEnv*>(ctx);
    if (env == nullptr || g_note_broken || g_opts == nullptr || g_opts_note == nullptr || text == nullptr) return nullptr;
    crash::Phase phase("vr: a note's picture (InGameOptions.renderNote)");
    if (g_note_buffer == nullptr) {
        g_note_buffer = direct_buffer(env, g_note_java, static_cast<size_t>(quest::kCardWidth) * quest::kCardHeight * 4);
        if (g_note_buffer == nullptr) {
            g_note_broken = true;
            LOGW("vr: no buffer for the notes' pictures: the headset's letters instead");
            return nullptr;
        }
    }
    jstring words = env->NewStringUTF(text);
    if (words == nullptr) {
        env->ExceptionClear();
        return nullptr;
    }
    const jboolean ok = env->CallStaticBooleanMethod(g_opts, g_opts_note, words, g_note_buffer);
    env->DeleteLocalRef(words);
    if (!java_ok(env, "a note's picture", g_note_broken) || !ok) return nullptr;
    flip_rows(g_note_java, g_note_gl, quest::kCardWidth, quest::kCardHeight);
    return g_note_gl.data();
}

// After a change in the headset: the options read again. What the game's start set up (its screen, the headset's rate,
// CPU and GPU levels, the game's own profile values) stays as it is until the next start; foveation, the shared shadows,
// (0.6.2, the owner) the view itself (first or third person, 3D or the big screen) and (0.6.7, the owner) the Resolution
// and the sharpening apply at once.
void reload_settings() {
    const Settings keep = g_settings;
    settings_load();
    mods_options();  // 1.0.1 (item 68): a mod switched on or off shows at once
    {  // 1.0.1 (item 54, vr/picture_log.h): a mark in the log where the windows of a new picture setting begin
        const auto mark = [](const char* option, const std::string& was, const std::string& now) {
            if (was != now) LOGI("vr: %s", picture_change_line(option, was, now).c_str());
        };
        const auto num = [](double v) {
            char t[24];
            std::snprintf(t, sizeof t, "%g", v);
            return std::string(t);
        };
        mark("Resolution", num(keep.resolution) + "%", num(g_settings.resolution) + "%");
        mark("Foveation", level_words(keep.foveation), level_words(g_settings.foveation));
        mark("Dynamic foveation", keep.foveation_dynamic ? "on" : "off", g_settings.foveation_dynamic ? "on" : "off");
        mark("Foveation off when there is room", keep.fov_room ? "on" : "off", g_settings.fov_room ? "on" : "off");
        mark("Texture sharpness", num(keep.anisotropy) + "x", num(g_settings.anisotropy) + "x");
        mark("Texture detail far away", num(keep.lod_bias), num(g_settings.lod_bias));
        mark("Sharpening", smoothing_words(keep.sharpen), smoothing_words(g_settings.sharpen));
        mark("Headset picks the filter", keep.layer_filter ? "on" : "off", g_settings.layer_filter ? "on" : "off");
        mark("Headset smoothing", smoothing_words(keep.super_sampling), smoothing_words(g_settings.super_sampling));
        mark("Edge margin", keep.edge_margin == 1 ? "Auto" : "6 degrees", g_settings.edge_margin == 1 ? "Auto" : "6 degrees");
        if (g_settings.edge_margin == 1 && keep.edge_margin != 1) {
            g_margin_guard.again();  // (chosen again: tries again)
            if (!g_scene_tight) {
                LOGI("vr: 1.0.1 picture: Edge margin Auto from the next start (the scene's pictures are sized for it as the "
                     "game starts; until then 6 degrees, never scaled)");
            }
        }
    }
    // 0.6.7: the Resolution at once (made between frames once the clicks stop: apply_resolution), the sharpening at once
    if (g_settings.resolution != keep.resolution || g_res_want > 0) {  // (back to the one in force: nothing to make)
        if (g_settings.resolution != g_res_want && g_settings.resolution != keep.resolution) {
            LOGI("vr: the Resolution %d%% chosen in the headset: made in a moment", g_settings.resolution);
        }
        g_res_want = g_settings.resolution;
        g_res_due = now_seconds() + 0.6;
    }
    g_settings.resolution = keep.resolution;
    if (g_settings.sharpen != keep.sharpen && g_headset != nullptr) {
        const bool has = g_headset->set_sharpen(g_settings.sharpen);
        LOGI("vr: sharpening %s, at once%s", g_settings.sharpen >= 2 ? "quality" : g_settings.sharpen == 1 ? "normal" : "off",
             has ? "" : " (the headset has none)");
    }
    // 0.6.8 (perf44): the headset picks the filter, and the Texture sharpness, at once
    if (g_settings.layer_filter != keep.layer_filter && g_headset != nullptr) {
        const bool has = g_headset->set_layer_filter(g_settings.layer_filter);
        LOGI("vr: the headset picks the filter: %s, at once%s", g_settings.layer_filter ? "on" : "off",
             has ? "" : " (the runtime has no automatic filter)");
    }
    if (g_settings.super_sampling != keep.super_sampling && g_headset != nullptr) {  // 1.0.1 (item 54)
        const bool has = g_headset->set_super_sampling(g_settings.super_sampling);
        LOGI("vr: 1.0.1 headset smoothing %s, at once%s", smoothing_words(g_settings.super_sampling),
             has ? (g_settings.layer_filter ? " (while Headset picks the filter is on, the headset decides)" : "")
                 : g_headset->super_sampling_refused() ? " (the headset refused it this run: off)" : " (the headset has none)");
    }
    if (g_settings.anisotropy != keep.anisotropy) {
        glx::set_anisotropy(g_settings.anisotropy);
        LOGI("vr: texture sharpness %dx, from the next frame", g_settings.anisotropy);
    }
    if (g_settings.lod_bias != keep.lod_bias) {  // 1.0.1 (items 49, 50): Texture detail far away, at once
        glx::set_lod_bias(g_settings.lod_bias);
        LOGI("vr: 1.0.1 texture detail far away: mip bias %.2f (%s), from the next frame", g_settings.lod_bias,
             g_settings.lod_bias_auto ? "Auto by headset" : "the option");
    }
    // 0.6.9 (msaa): the scene's anti-aliasing on the chip, at once (from the next frame's start; the gl: line says what ran)
    if (g_settings.left_handed != keep.left_handed) {  // 0.6.9 (item L): the Quest Touch prompts swap with the controls
        glx::set_left_handed_prompts(g_settings.left_handed);
        LOGI("vr: the Quest Touch prompts %s, from the next frame", g_settings.left_handed ? "left-handed" : "right-handed");
    }
    if (g_settings.scene_msaa != keep.scene_msaa) {
        glx::set_scene_msaa(g_settings.scene_msaa);
        LOGI("vr: anti-aliasing on the chip %s, from the next frame", g_settings.scene_msaa ? "on" : "off (0.6.8's way)");
    }
    if (g_settings.selfie_live != keep.selfie_live) {  // 0.6.9 (selfie_live)
        LOGI("vr: the phone's selfie lens %s, at once", g_settings.selfie_live ? "live" : "as in 0.6.8 (selfie_live off)");
    }
    if (g_settings.scene_fov != keep.scene_fov) {
        glx::set_scene_fov(g_settings.scene_fov);
        LOGI("vr: foveation on the 3D scene %s, from the next frame", g_settings.scene_fov ? "on" : "off (0.6.8's way)");
    }
    // 0.6.9 (warpobj): cars and people in the smoother motion, at once (the frame's start hands it to the GL layer)
    if (g_settings.warp_objects != keep.warp_objects) {
        LOGI("vr: smoother motion: cars and people %s, from the next frame",
             g_settings.warp_objects ? "move as themselves" : "move as the world (0.6.8's way)");
    }
    if (g_settings.warp_edges != keep.warp_edges) {  // 1.0.1 (item 107)
        LOGI("vr: 1.0.1 smoother motion: thin things and edges %s, from the next frame", g_settings.warp_edges
             ? "clean: by the nearest of five looks at the depth" : "by one look, 1.0.0's way (option warp_edges off)");
    }
    // 0.6.10 (opt65): Faster game code, from the next game step (the frame hands it to the hook before each step)
    if (g_settings.game_code_fast != keep.game_code_fast) {
        LOGI("vr: Faster game code %s, from the next step", g_settings.game_code_fast ? "on (the UI's search by the port)"
                                                                                     : "off (the game's own code, 0.6.9's way)");
    }
    chars::mix(g_settings.power_mix, powers::kMixN);  // 1.0.1 (item 89b)
    if (g_settings.character != keep.character || g_settings.outfit != keep.outfit) chars::choose(g_settings.character, g_settings.outfit);  // 1.0.1 (item 82)
    if (g_settings.lean_gl != keep.lean_gl) {  // 1.0.1 (perf87)
        glx::set_lean_gl(g_settings.lean_gl);
        LOGI("vr: 1.0.1 fewer graphics calls %s, from the next frame", g_settings.lean_gl ? "on" : "off (1.0.0's way)");
    }
    if (g_settings.turn_sharp != keep.turn_sharp) {  // 1.0.1 (step_spare reads it each 3D frame)
        LOGI("vr: 1.0.1 sharp while the head turns %s, at once", g_settings.turn_sharp ? "on" : "off (1.0.0's way)");
    }
    // 0.6.9 (multiview R3): each eye its own frustum, between the next two frames (apply_eye_frustum says what ran)
    if (g_settings.eye_frustum != keep.eye_frustum) {
        LOGI("vr: each eye its own frustum %s, between the next two frames", g_settings.eye_frustum ? "on" : "off (0.6.8's way)");
    }
    // 0.6.9 (multiview R2): both eyes at once, from the next frame's start (the gl: multiview lines say what ran)
    if (g_settings.multiview != keep.multiview || g_settings.multiview_depth != keep.multiview_depth) {
        glx::set_multiview(g_settings.multiview, g_settings.multiview_depth);
        LOGI("vr: both eyes at once %s (its anti-aliasing: %s), from the next frame", g_settings.multiview ? "on" : "off (0.6.8's "
             "way: the right eye after the left)", g_settings.multiview_depth == 1 ? "exact" : "on the chip");
    }
    // 1.0.1 (item 59 B; gl/twin_look.h)
    if (g_settings.smooth_cuts != keep.smooth_cuts) {
        glx::set_smooth_cuts(g_settings.smooth_cuts);
        LOGI("vr: 1.0.1 smooth cut edges %s, from the next frame", g_settings.smooth_cuts ? "on" : "off (1.0.0's way)");
    }
    if (g_settings.eye_reflections != keep.eye_reflections) {
        LOGI("vr: 1.0.1 reflections from each eye's own place %s, at once", g_settings.eye_reflections ? "on" : "off (1.0.0's way)");
    }
    g_settings.refresh = keep.refresh;
    g_settings.boost = keep.boost;
    g_settings.cpu_level = keep.cpu_level;
    g_settings.gpu_level = keep.gpu_level;
    g_settings.shadows = keep.shadows;
    g_settings.people_shadows = keep.people_shadows;
    g_settings.detail_distance = keep.detail_distance;
    g_settings.view_distance = keep.view_distance;
    g_settings.game_fov = keep.game_fov;
    g_settings.crowds = keep.crowds;
    g_settings.effects = keep.effects;
    configure_motion();
    g_view_choice = g_settings.view == 1 ? 2 : 0;  // 0.6.2: the view chosen, now (no restart)
    g_big_screen = g_view_choice == 2;
    if (keep.camera != g_settings.camera || keep.view != g_settings.view) {
        g_fp_told_lost = false;
        LOGI("vr: the view changed in the VR menu, at once: %s", g_big_screen ? "the big screen"
                                                                : g_settings.camera == 1 ? "first person" : "third person");
    }
    LOGI("vr: options changed in the headset: camera %s, world scale %.0f, touch %d, haptics %d (x%.2f), turn %s, "
         "hints %d",
         g_settings.camera == 1 ? "first person" : "third person", g_settings.world_scale,
         g_settings.hand_touch ? 1 : 0, g_settings.haptics ? 1 : 0,
         g_settings.haptic_strength, g_settings.turn == 1 ? "snap" : "smooth", g_settings.hints ? 1 : 0);
}

// The VR options changed: the phone's music volume and size with them.
void phone_options(JNIEnv* env) {
    static bool s_broken = false;
    if (s_broken || g_phone_cls == nullptr || g_ph_options == nullptr) return;
    env->CallStaticVoidMethod(g_phone_cls, g_ph_options);
    java_ok(env, "the phone's settings", s_broken);
}

// 1.0.1 (item 82): a table of the port's (assets/NAME, which the menus read too), whole; "" none.
std::string port_table(JNIEnv* env, const char* name) {
    std::string out;
    if (g_opts == nullptr || g_opts_table == nullptr) return out;
    static bool s_broken = false;
    jstring n = env->NewStringUTF(name);
    if (n == nullptr) return env->ExceptionClear(), out;
    jstring t = static_cast<jstring>(env->CallStaticObjectMethod(g_opts, g_opts_table, n));
    if (java_ok(env, "a table of the port's", s_broken) && t != nullptr) {
        if (const char* c = env->GetStringUTFChars(t, nullptr)) {
            out = c;
            env->ReleaseStringUTFChars(t, c);
        }
    }
    if (t != nullptr) env->DeleteLocalRef(t);
    env->DeleteLocalRef(n);
    return out;
}

// 1.0.1: an option changed by the game's side, kept as the menu keeps it (the launcher and the menu show it so)
void keep_option(JNIEnv* env, const char* key, const char* value) {
    static bool s_broken = false;
    if (g_opts == nullptr || g_opts_keep == nullptr || s_broken) return;
    jstring k = env->NewStringUTF(key), v = env->NewStringUTF(value);
    if (k != nullptr && v != nullptr) env->CallStaticBooleanMethod(g_opts, g_opts_keep, k, v);
    java_ok(env, "keeping an option", s_broken);
    if (k != nullptr) env->DeleteLocalRef(k);
    if (v != nullptr) env->DeleteLocalRef(v);
}

// 1.0.1 (item 70, vr/menu_link.h): what the parts of the port said, to the menu while it is open
void menu_say(JNIEnv* env) {
    static bool s_broken = false;
    if (g_opts_say == nullptr || s_broken || g_opts_broken) return;
    for (const auto& [key, words] : menu::link().take()) {
        jstring k = env->NewStringUTF(key.c_str()), w = env->NewStringUTF(words.c_str());
        if (k != nullptr && w != nullptr) env->CallStaticVoidMethod(g_opts, g_opts_say, k, w);
        java_ok(env, "the menu's live lines", s_broken);
        if (k != nullptr) env->DeleteLocalRef(k);
        if (w != nullptr) env->DeleteLocalRef(w);
    }
}

// 1.0.1 (item 69, vr/suits.h): the suit chosen in the VR menu, each frame before the game's step. `wait` why it cannot be put on
// now, in the player's words (null: now), `feet` he stands or runs.
void suit_frame(JNIEnv* env, const char* wait, bool feet, double now) {
    static int s_tries = 0;
    static double s_next = 0;
    static bool s_read = false;
    if (!s_read) {  // the table, once the game's activity is there (InGameOptions' context)
        if (now < s_next || s_tries >= 20) return;
        s_next = now + 1.0;
        s_tries++;
        const std::string text = port_table(env, "suits.txt");
        if (text.empty() && s_tries < 20) return;
        suits_table(text);
        s_read = true;
    }
    if (suits_take_shop() && !g_settings.suit.empty()) {
        LOGI("vr: 1.0.1 suits: the game's shop's suit from now on (the one chosen in the VR menu, %s, given up)", g_settings.suit.c_str());
        g_settings.suit.clear();
        keep_option(env, "suit", "");
    }
    const SuitTable& t = suits_known();
    const Suit* want = g_settings.suit.empty() ? nullptr : t.with_key(g_settings.suit);
    if (want == nullptr && !g_settings.suit.empty()) {
        static std::string s_told;
        if (s_told != g_settings.suit) {
            s_told = g_settings.suit;
            LOGW("vr: 1.0.1 suits: \"%s\" is no suit of assets/suits.txt: the game's shop's", s_told.c_str());
        }
    }
    suits_frame({want != nullptr ? want->id : -1, wait, feet, now});
    // what the menu says of it
    const int worn = suits_worn();
    std::string say = worn < 0 ? std::string("Yours from the game's shop, once you play") : std::string(t.name(worn));
    if (want != nullptr && want->id != worn) {
        if (suits_refused()) {
            say += ". " + want->name + " could not be put on";
        } else {
            say += ". " + want->name + " goes on " + (wait != nullptr ? wait : "when you stand still for a moment");
        }
    }
    menu::say("suit", say);
    menu::say("list.suit", "You wear: " + say);
    static int s_worn = -1;
    if (worn != s_worn) {
        if (s_worn >= 0 && worn >= 0 && want != nullptr && want->id == worn) menu::note(want->name + ": put on.");
        s_worn = worn;
    }
}

// 1.0.1 (item 72): Time of day: the hour's light to the game's materials, its line in the menu, and what ran in the log
CityTime g_city_time;
void city_time_frame(bool in_city, float dt) {
    float tone[3];
    const bool known = glx::day_near_tone(tone);
    const CityTime::Out o = g_city_time.step(g_settings.city_time, g_settings.city_hour, g_settings.city_day, in_city, known ? tone : nullptr, dt);
    glx::set_day(o.look, o.part);
    // (item 72's rest, gl/night_city.h: rooms with their light on, no sun's shadows in the dark)
    const float rooms = g_settings.night_windows ? o.night.rooms : 0.0f, no_sun = g_settings.night_no_sun ? o.night.no_sun : 0.0f;
    glx::set_night(rooms, no_sun, rooms > 0 ? glx::night::kRoomLight : 0.0f);
    static int s_dark = 0;
    const int dark = (rooms > 0 ? 1 : 0) + (no_sun > 0 ? 2 : 0);
    if (dark != s_dark) {
        s_dark = dark;
        LOGI("vr: 1.0.1 night city: %s, %s (lit windows %s, no sun shadows %s)", rooms > 0 ? "rooms are lit" : "no room is lit",
             no_sun > 0 ? "the sun goes out of the painted light" : "the painted light is the game's", g_settings.night_windows ? "on" : "off",
             g_settings.night_no_sun ? "on" : "off");
    }
    char t[96];
    static int s_choice = 0;
    static bool s_waits = false;
    if (g_settings.city_time != s_choice || (in_city && o.waits != s_waits)) {
        city_time_words(g_settings.city_time, g_city_time.clock, o.waits, t, sizeof t);
        LOGI("vr: 1.0.1 time of day: %s (choice %d)", t, g_settings.city_time);
        s_choice = g_settings.city_time;
        if (in_city) s_waits = o.waits;
    }
    static double s_next = 0;
    const double now = now_seconds();
    if (!g_opts_shown || now < s_next) return;
    s_next = now + 0.5;
    city_time_words(g_settings.city_time, g_city_time.clock, s_waits, t, sizeof t);
    menu::say("daytime", t);
}

// 1.0.1 (item 76): Height and view: its buttons, and the line that says how high his eyes are now
bool g_recentre_asked = false, g_height_asked = false;
bool g_mark_asked = false;  // 1.0.1 (item 88)
void mark_moment(double now, const char* how);
void height_frame(JNIEnv* env, const quest::FrameInfo& fi, bool floor_known, double now) {
    static bool s_taken = false;
    if (!s_taken) {
        s_taken = true;
        menu::link().on_action(menu::kMarkMoment, menu::kMarkMoment, [](int) { g_mark_asked = true; });  // 1.0.1 (item 88)
        menu::link().on_action(menu::kRecentreNow, menu::kMyHeightNow, [](int id) {
            (id == menu::kRecentreNow ? g_recentre_asked : g_height_asked) = true;
        });
    }
    const float eye = floor_known ? fi.head_above_floor : -1.0f;
    char t[96];
    if (g_mark_asked) g_mark_asked = false, mark_moment(now, "the VR menu's button");
    if (g_height_asked) {
        g_height_asked = false;
        if (g_settings.play_stance == 1) {
            menu::note("You play seated: your eyes at a recentre are his full height.");
        } else if (!(eye >= calib::kEyeLeast && eye <= calib::kEyeMost)) {
            menu::note(eye < 0 ? "The headset does not know your floor: set it in the Quest's Boundary settings."
                               : "Stand up straight first, then press it again.");
        } else {
            std::snprintf(t, sizeof t, "%.2f", static_cast<double>(eye));
            g_settings.body_eye = eye;
            keep_option(env, "body_eye", t);
            std::snprintf(t, sizeof t, "Your eyes at %.2f m: this is his full height now.", static_cast<double>(eye));
            menu::note(t);
            LOGI("vr: 1.0.1 height: the eyes at %.2f m over the floor kept as his standing height (from the VR menu)", static_cast<double>(eye));
        }
    }
    static double s_next = 0;
    if (!g_opts_shown || now < s_next) return;
    s_next = now + 0.5;
    if (eye < 0) {
        std::snprintf(t, sizeof t, "the headset does not know your floor");
    } else if (g_settings.play_stance == 0 && g_settings.body_eye > 0) {
        std::snprintf(t, sizeof t, "%.2f m above the floor (standing: %.2f m)", static_cast<double>(eye), static_cast<double>(g_settings.body_eye));
    } else {
        std::snprintf(t, sizeof t, "%.2f m above the floor", static_cast<double>(eye));
    }
    menu::say("height", t);
}

void options_close(JNIEnv* env) {
    if (!g_opts_shown) return;
    g_opts_shown = false;
    menu::link().forget_note();  // 1.0.1 (item 70)
    g_opts_on_panel = false;
    if (!g_opts_broken) {
        env->CallStaticVoidMethod(g_opts, g_opts_close);
        java_ok(env, "closing the VR options", g_opts_broken);
    }
    if (g_headset != nullptr) g_headset->show_menu(quest::MenuLayer{});
    LOGI("vr: the VR options closed");
}

bool options_open(JNIEnv* env, const quest::FrameInfo& fi, const char* by) {
    if (g_opts_broken || g_opts == nullptr || g_opts_open == nullptr || g_opts_input == nullptr ||
        g_opts_render == nullptr || g_opts_close == nullptr) {
        return false;
    }
    crash::Phase phase("vr: opening the VR options (InGameOptions.java)");
    const jboolean ok = env->CallStaticBooleanMethod(g_opts, g_opts_open);
    if (!java_ok(env, "opening the VR options", g_opts_broken) || !ok) return false;
    if (g_opts_buffer == nullptr) {
        g_opts_buffer = direct_buffer(env, g_opts_java, static_cast<size_t>(quest::kMenuWidth) * quest::kMenuHeight * 4);
        if (g_opts_buffer == nullptr) {
            g_opts_broken = true;
            LOGE("vr: no buffer for the VR options' picture");
            return false;
        }
    }
    // ahead of the eyes, level, facing them, held still in the room while open
    g_opts_pose = options_place(fi.head);
    g_opts_shown = true;
    g_opts_trigger[0] = g_opts_trigger[1] = true;  // (a trigger held now is not a click)
    g_opts_nav_held = -1;
    const quest::Controls& c = fi.controls;
    g_opts_prev_a = c.a || c.x;
    g_opts_prev_b = c.b || c.y;
    g_opts_prev_grip[0] = c.left_grip > 0.7f;
    g_opts_prev_grip[1] = c.right_grip > 0.7f;
    release_all(env);
    g_poke_down = false;
    LOGI("vr: the VR options opened: by %s", by);  // 0.6.8 (move46): what opened them, the one line
    return true;
}

// 0.6.9 (menus F, vr/body_calib.h): a frame of the VR setup's Body step: the player standing tall, arms out (a T), measured
// (the eyes over the floor, the wrists' span: their medians over a second held still), told to InGameOptions.calibration.
tvr::calib::Calibrator g_calib;
bool g_calib_on = false, g_calib_broken = false;
double g_calib_last = 0;
const char* g_calib_why_sent = nullptr;
void calibration_frame(JNIEnv* env, const quest::FrameInfo& fi, double now) {
    if (g_calib_broken) return;
    if (!g_calib_on) {
        g_calib.reset();
        g_calib_on = true;
        g_calib_last = now;
        g_calib_why_sent = nullptr;
        LOGI("vr: the VR setup measures the body (stand tall, arms straight out, a second)");
    }
    const double dt = now - g_calib_last;
    g_calib_last = now;
    Vec3 wrist[2];
    for (int h = 0; h < 2; h++) {
        Vec3 fingers, back;
        glove_frame(fi.hand_grip[h], h == 0, wrist[h], fingers, back);
    }
    const Vec3 right = quest::rotate(quest::yaw_quat(quest::tracking_yaw(fi.head.orientation)), Vec3{1, 0, 0});
    const auto v3 = [](const Vec3& v) { return tvr::calib::V3{v.x, v.y, v.z}; };
    const bool tracked = fi.views_valid && fi.hand_valid[0] && fi.hand_valid[1];
    const tvr::calib::State was = g_calib.state();
    const tvr::calib::State st = g_calib.feed(dt, tracked, v3(fi.head.position), v3(right), fi.head_above_floor,
                                              v3(wrist[0]), v3(wrist[1]));
    jstring why = nullptr;
    if (g_calib.why() != g_calib_why_sent) {
        g_calib_why_sent = g_calib.why();
        why = env->NewStringUTF(g_calib.why());
        if (why == nullptr) env->ExceptionClear();
    }
    env->CallStaticVoidMethod(g_opts, g_opts_calib, static_cast<jint>(st), static_cast<jfloat>(g_calib.progress()),
                              static_cast<jfloat>(g_calib.eye()), static_cast<jfloat>(g_calib.span()), why);
    if (why != nullptr) env->DeleteLocalRef(why);
    if (!java_ok(env, "the VR setup's measuring", g_calib_broken)) return;
    if (st == tvr::calib::kMeasuring && was == tvr::calib::kWaiting) {
        haptic(0, 0.15f, 0.015f, kFeelMenu);
        haptic(1, 0.15f, 0.015f, kFeelMenu);
    }
    if (st == tvr::calib::kDone && was != tvr::calib::kDone) {
        haptic(0, 0.45f, 0.06f, kFeelMenu);
        haptic(1, 0.45f, 0.06f, kFeelMenu);
        LOGI("vr: the body measured: the eyes %.2f m over the floor%s, the wrists %.2f m apart (%d readings left out as jumps)",
             g_calib.eye(), g_calib.eye() > 0 ? "" : " (no floor known: not measured)", g_calib.span(), g_calib.rejected());
    }
}

// 0.6.9 (menus K): the VR setup opens by itself the first time (setup_done 0), at the game's own menus (its intro, title,
// main menu; never in play), 3 s after they first come, never over the phone or the VR options; tried again every 2 s
// (until the Java side can open: its context), 20 times at most. Once a run: closed, it is done (InGameOptions).
extern bool g_phone_held;  // (the phone, further down)
double g_setup_first_menu = -1, g_setup_next_try = 0;
int g_setup_tries = 0;
bool g_setup_opened = false;
bool options_open(JNIEnv* env, const quest::FrameInfo& fi, const char* by);
void options_close(JNIEnv* env);
void setup_auto_open(JNIEnv* env, const quest::FrameInfo& fi, double now, bool at_menus) {
    if (g_settings.setup_done || g_setup_opened || g_opts_setup == nullptr || g_opts_broken || g_setup_tries >= 20) return;
    if (!at_menus || g_opts_shown || g_phone_held || !fi.focused || !fi.views_valid) return;
    if (g_setup_first_menu < 0) g_setup_first_menu = now;
    if (now - g_setup_first_menu < 3.0 || now < g_setup_next_try) return;
    g_setup_tries++;
    g_setup_next_try = now + 2.0;
    if (!options_open(env, fi, "the VR setup (the first run: setup_done 0)")) return;
    const jboolean ok = env->CallStaticBooleanMethod(g_opts, g_opts_setup);
    if (!java_ok(env, "opening the VR setup", g_opts_broken) || !ok) {
        options_close(env);
        return;
    }
    g_setup_opened = true;
    LOGI("vr: the VR setup opened by itself (the first run); VR options > Comfort > Run the VR setup opens it again");
}

// A frame with the options open: the pointer and the sticks to them, their picture to the headset.
void options_frame(JNIEnv* env, const quest::FrameInfo& fi, double now, quest::PointerLayers& layers) {
    crash::Phase phase("vr: the VR options (InGameOptions.java)");
    const float w = kOptionsWidth;
    const float h = w * static_cast<float>(quest::kMenuHeight) / static_cast<float>(quest::kMenuWidth);
    const quest::Controls& c = fi.controls;
    // the pointer: the hand that pulled its trigger last (or the one that points at the options)
    const float trig[2] = {c.left_trigger, c.right_trigger};
    bool between = false;  // 1.0.1: the other hand pulled with this one's trigger still down: let go for a frame, so it is a click
    for (int hd = 0; hd < 2; hd++) {
        const bool was = g_opts_trigger[hd];
        g_opts_trigger[hd] = was ? trig[hd] > 0.35f : trig[hd] > 0.55f;
        if (g_opts_trigger[hd] && !was) {
            between = g_opts_hand != hd && g_opts_trigger[1 - hd];
            g_opts_hand = hd;
        }
    }
    PointerHit hit = point_at(fi, g_opts_hand, g_opts_pose, w, h);
    if (options_can_transfer(hit.hit, g_opts_trigger[g_opts_hand], g_opts_trigger[1 - g_opts_hand])) {
        const PointerHit other = point_at(fi, 1 - g_opts_hand, g_opts_pose, w, h);
        if (other.hit) {
            g_opts_hand = 1 - g_opts_hand;
            hit = other;
        }
    }
    const bool press = g_opts_trigger[g_opts_hand] && !between;
    if (hit.hit != g_opts_on_panel) {
        g_opts_on_panel = hit.hit;
        if (hit.hit) haptic(g_opts_hand, 0.12f, 0.012f, kFeelMenu);
    }
    if (fi.hand_valid[g_opts_hand]) {
        const float len = hit.hit ? hit.distance : 1.5f;
        const Vec3 center = hit.origin + hit.dir * (len * 0.5f);
        const Vec3 xa = hit.dir;
        const Vec3 to_head = normalize(fi.head.position - center);
        Vec3 za = normalize(to_head - xa * dot(to_head, xa));
        if (quest::length(za) < 0.5f) za = normalize(cross(xa, Vec3{0, 1, 0}));
        const Vec3 ya = cross(za, xa);
        layers.beam = true;
        layers.beam_pose = Pose{center, quat_from_axes(xa, ya, za)};
        layers.beam_length = len;
        if (hit.hit) {
            layers.dot = true;
            const Vec3 n = quest::rotate(g_opts_pose.orientation, Vec3{0, 0, 1});
            layers.dot_pose = Pose{hit.point + n * 0.004f, g_opts_pose.orientation};
            layers.dot_scale = press ? 0.8f : 1.0f;
        }
        layers.look = 1;
    }
    // the sticks (either), held: again after 0.45 s, then every 0.12 s; A or X changes, B or Y closes, the grips turn
    // the pages
    int nav = 0;
    const float sx = std::fabs(c.left_x) > std::fabs(c.right_x) ? c.left_x : c.right_x;
    const float sy = std::fabs(c.left_y) > std::fabs(c.right_y) ? c.left_y : c.right_y;
    int dir = 0;
    const float on = g_opts_nav_held > 0 ? 0.4f : 0.6f;
    if (std::fabs(sy) >= std::fabs(sx)) {
        if (sy > on) dir = kNavUp;
        else if (sy < -on) dir = kNavDown;
    } else {
        if (sx > on) dir = kNavRight;
        else if (sx < -on) dir = kNavLeft;
    }
    if (g_opts_nav_held < 0) {
        if (dir == 0) g_opts_nav_held = 0;  // (a stick held as they opened: nothing until it is let go)
    } else if (dir != g_opts_nav_held) {
        g_opts_nav_held = dir;
        if (dir != 0) {
            nav |= dir;
            g_opts_nav_next = now + 0.45;
        }
    } else if (dir != 0 && now >= g_opts_nav_next) {
        nav |= dir;
        g_opts_nav_next = now + 0.12;
    }
    const bool a = c.a || c.x, b = c.b || c.y;
    if (a && !g_opts_prev_a) nav |= kNavActivate;
    if (b && !g_opts_prev_b) nav |= kNavBack;
    g_opts_prev_a = a;
    g_opts_prev_b = b;
    for (int hd = 0; hd < 2; hd++) {
        const float grip = hd == 0 ? c.left_grip : c.right_grip;
        const bool down = g_opts_prev_grip[hd] ? grip > 0.5f : grip > 0.7f;
        if (down && !g_opts_prev_grip[hd]) nav |= hd == 0 ? kNavPagePrev : kNavPageNext;
        g_opts_prev_grip[hd] = down;
    }
    menu_say(env);  // 1.0.1 (item 70)
    const jint r = env->CallStaticIntMethod(g_opts, g_opts_input, static_cast<jfloat>(hit.u), static_cast<jfloat>(hit.v),
                                            static_cast<jboolean>(hit.hit), static_cast<jboolean>(press),
                                            static_cast<jint>(nav));
    if (!java_ok(env, "the VR options' input", g_opts_broken)) {
        options_close(env);
        return;
    }
    if (const int id = static_cast<int>(r) >> 8; id > 0) {  // 1.0.1 (item 70): a button for the game's side
        LOGI("vr: 1.0.1 menu: button %d", id);
        if (!menu::link().act(id)) {
            menu::note("That is not in this version.");
            LOGW("vr: 1.0.1 menu: nothing takes button %d", id);
        }
    }
    if ((r & kOptClick) != 0) haptic(nav != 0 ? 1 : g_opts_hand, 0.18f, 0.012f, kFeelMenu);
    if ((r & kOptMeasure) != 0 && g_opts_calib != nullptr) {
        calibration_frame(env, fi, now);
    } else {
        g_calib_on = false;
    }
    if ((r & kOptChanged) != 0) {
        reload_settings();
        phone_options(env);
    }
    if ((r & kOptClose) != 0) {
        options_close(env);
        return;
    }
    if ((r & kOptRedraw) != 0 || g_opts_gl.empty()) {
        const jboolean drawn = env->CallStaticBooleanMethod(g_opts, g_opts_render, g_opts_buffer);
        if (!java_ok(env, "drawing the VR options", g_opts_broken)) {
            options_close(env);
            return;
        }
        if (drawn) {
            flip_rows(g_opts_java, g_opts_gl, quest::kMenuWidth, quest::kMenuHeight);
            g_opts_serial++;
        }
    }
    if (g_opts_gl.empty()) return;
    quest::MenuLayer m;
    m.shown = true;
    m.pose = g_opts_pose;
    m.width = w;
    m.height = h;
    m.pixels = g_opts_gl.data();
    m.serial = g_opts_serial;
    g_headset->show_menu(m);
}

// The Menu button, each frame before the controllers go to the game: held 1 s the options (open or closed), a tap the
// game's Start (0.1 s of it once let go), or with the options open their closing. fi.controls.menu is then the game's.
// ---------------------------------------------------------------------------------------------------------------
// 0.6.2 (the owner): menus. Every menu that comes up in play comes BEFORE him: level, where he looks as it opens,
// gliding in over a quarter second, the world as it was dimmed behind it; still in the room while open (it follows
// only when he turns more than 50 degrees from it). The one menu in a hand is the PHONE, and only when he takes it: the
// grip pressed with a controller behind his hip (behind his back's plane, below the waist, near either hip; his
// body's yaw from the chest) takes it out. The game's own menu (its phone) opens in that hand, the hand round it; the
// other hand's finger taps it, the holding hand's stick scrolls it (a finger drawn across its glass), the grip let go
// puts it away and closes the game's menu (Start, then B while it stays). (The wrist keeps only the map, its option.)

double g_menu_since = 0;
long g_menus_placed = 0;

Pose menu_pose(const Pose& head, double now) {  // 1.0.3: it stands where it opened; his sticks alone place it anew
    const float look = quest::tracking_yaw(head.orientation);
    if (!g_menu_placed) {
        g_menu_placed = true;
        g_menu_since = now;
        g_menu_yaw = look;
        g_menu_head = head.position;
        if (++g_menus_placed <= 50) LOGI("vr: a menu in play: before him, where he looks (%.0f deg)", look * 57.2958f);
    }
    const float t = std::clamp(static_cast<float>((now - g_menu_since) / 0.25), 0.0f, 1.0f);
    const float s = t * t * (3.0f - 2.0f * t);
    const Quat q = quest::yaw_quat(g_menu_yaw);
    const float d = g_settings.screen_distance * (1.12f - 0.12f * s);
    return Pose{g_menu_head + quest::rotate(q, Vec3{0, -0.05f - 0.10f * (1.0f - s), -d}), q};
}

// 0.6.4 (the owner: "it doesn't pull out an actual phone", "basically identical to our SM2 phone"): the grip behind the hip
// takes out a real phone (vr/phone.h), rigid in his hand while he plays on. LOCKED: the lock screen, until it is raised
// and looked at for a quarter second, or tapped. UI: the port's phone screen (PhoneUi.java: Home and its apps), the other
// hand's finger (or its pointer and trigger) on the glass, the holding hand's stick, A/X or trigger, and B/Y. GAME: the
// game's own menu on the same glass (its world not drawn meanwhile: the last picture of it behind, turned to the eyes).
// Away: the grip let go, back behind the hip, B on Home, a fight, or play stopping. While it is out the game gets
// nothing of the holding hand and no trigger or button of the other; once away, nothing pressed counts until let go.
enum PhoneState : int { kPhoneAway = 0, kPhoneLocked = 1, kPhoneUi = 2, kPhoneGame = 3 };
int g_phone_state = kPhoneAway;
bool g_phone_held = false;     // (out: any state but away)
// 1.0.1 (item 60, session 91): Electro's sign that counts is up (pad_asks.h boss_target, boss_live): the phone goes and stays behind his
// hip, as in a fight: it comes up while he only runs, no fight yet, and the hand with the phone could not answer it. His alone: of the
// other bosses' signs nothing says that one was left standing, and the phone would stay away for good (their fights put it away).
bool g_boss_sign = false;
int g_phone_hand = 0;
double g_phone_look_since = -1, g_phone_off_hip_since = -1, g_phone_no_play_since = -1;
bool g_phone_off_hip = false;  // the hand has left the hip since it took the phone: back there puts it away
bool g_phone_linger = false, g_phone_linger_fists = true;
bool g_phone_finger = false, g_phone_ptr = false, g_phone_ptr_was = true;
bool g_phone_prev_a = true, g_phone_prev_b = true, g_phone_prev_trig = true;
bool g_phone_camera = false, g_phone_redraw = false, g_phone_upload = false;
double g_phone_drawn_at = -10;
StickNav g_phone_nav;
PhoneStick g_phone_stick;      // 1.0.1 (item 89f): whose the holding hand's stick is: the phone's pages or his legs
double g_phone_glass_at = -10;  // ... the free finger last at the glass
long g_phone_new[4] = {0, 0, 0, 0};  // ... taken by two squeezes, at the belt, handed over; the stick's clicks
Records g_records;             // ... his bests (vr_records.txt)
// vr/phone_play.inl
int phone_asked(const quest::FrameInfo& fi, int h, bool closes, double now);
void phone_hand_over(JNIEnv* env, int h, double now);
void phone_stick_frame(JNIEnv* env, const quest::Controls& c, bool on, double now);
const Records& records_now();
std::vector<std::uint8_t> g_phone_java;  // its screen (Java's picture, the top row first), the direct buffer's memory
jobject g_phone_buffer = nullptr;
bool g_phone_broken = false;
long g_phone_woke_look = 0, g_phone_woke_tap = 0, g_phone_woke_menu = 0, g_phone_games = 0, g_phone_touches = 0;
long g_phone_away_grip = 0, g_phone_away_hip = 0, g_phone_away_b = 0, g_phone_away_fight = 0, g_phone_away_other = 0;
long g_phone_no_depth = 0;  // 0.6.10: an eye's picture of it drawn with no depth of that frame: over his fingers
long g_phone_live_frames = 0, g_phone_menu_frames = 0, g_phone_flat_frames = 0;
constexpr int kPhonePicW = kPhoneScreenW, kPhonePicH = kPhoneScreenH;  // PhoneUi.WIDTH, HEIGHT (0.6.5: upright)
constexpr int kPhRedraw = 1, kPhClick = 2, kPhClose = 4, kPhGame = 8, kPhVrMenu = 16, kPhSettings = 32, kPhCamera = 64,
              kPhShutter = 128, kPhFlip = 256, kPhGameClose = 512;
constexpr int kPhMap = 1024;  // 1.0.1 (item 23): the Map app is up (PhoneUi.MAP)
constexpr int kPhTrophies = 2048;  // 1.0.1 (item 102): the Achievements app is (PhoneUi.TROPHIES)
extern bool g_phone_trophies;      // (trophies_play.inl)
// 1.0.1 (item 23, phone_map.h) the Map app this frame: its view (PhoneUi.mapFrame), the city map's pixels (PhoneUi.mapPixels:
// a direct buffer Java keeps; set_map takes them once, again after a new context), the world rect used (the game's own
// frame while it reads as the city map's, else phone_map.h's), the way he looks (the frame's camera, flat), the alerts
bool g_phone_map = false;
float g_phone_map_view[10] = {0, 0, 1, 0, 0, 0, -1, 0, 0, 0};
CrimeWaypoint g_crime_waypoint;  // 1.0.1 (item 23d, crime_waypoint.h)
float g_crime_waypoint_at[3] = {};  // ... its place
int g_crime_choices = 0;
jfloatArray g_phone_map_out = nullptr;
jobject g_phone_map_buf = nullptr;
float g_map_rect[4] = {kMapWorld[0], kMapWorld[1], kMapWorld[2], kMapWorld[3]};
bool g_map_rect_live = false, g_map_rect_read = false;
float g_map_way[2] = {};
double g_map_way_at = -10;
CrimeAlerts g_crimes;
CrimeBook g_crime_book;  // 1.0.1 (item 59 D, crime_places.h): the crimes the phone tells of, by the game's own list
long g_phone_map_frames = 0, g_phone_map_sets = 0, g_phone_map_me = 0;

// The phone as the option makes it (its length), upright: its picture PhoneUi's (0.6.5).
PhoneSpec phone_spec_now() { return phone_spec(g_settings.phone_width); }
// The game's own menu (its picture's shape, the game's screen) stands over the phone.
float phone_game_aspect() {
    const int gw = glx::game_width(), gh = glx::game_height();
    return gw > 0 && gh > 0 ? static_cast<float>(gw) / static_cast<float>(gh) : 16.0f / 9.0f;
}
// The phone's own screen works (its Java found and not failed, its drawing not failed): else the 0.6.3 way, the game's
// menu flat in the hand.
bool phone_screen_works() {
    return !g_phone_broken && g_phone_cls != nullptr && g_ph_open != nullptr && g_ph_wake != nullptr &&
           g_ph_close != nullptr && g_ph_game_closed != nullptr && g_ph_input != nullptr && g_ph_render != nullptr &&
           g_phone_gl.usable();
}
void phone_call(JNIEnv* env, jmethodID m, const char* what) {
    if (g_phone_broken || g_phone_cls == nullptr || m == nullptr) return;
    env->CallStaticVoidMethod(g_phone_cls, m);
    java_ok(env, what, g_phone_broken);
}
void phone_game_closed(JNIEnv* env, bool opened) {
    if (g_phone_broken || g_phone_cls == nullptr || g_ph_game_closed == nullptr) return;
    env->CallStaticVoidMethod(g_phone_cls, g_ph_game_closed, static_cast<jboolean>(opened));
    java_ok(env, "the phone's Home", g_phone_broken);
}
bool g_phone_grip[2] = {false, false};
bool g_phone_seen_menus = false;
double g_phone_since = 0;
double g_phone_game_at = 0;    // the game's menu asked for on its glass
PhoneMenuCloser g_phone_closer;  // 1.0.1 (item 44): the phone closing the game's menu it opened (phone.h)
bool g_phone_close_asked = false;  // its card's Close tapped (the card says it closes; Home after it)
long g_phone_closes = 0, g_phone_close_stayed = 0, g_phone_close_late = 0;
double g_b_until = 0;          // the game's B pressed until (closing its menu)
long g_phone_grabs = 0, g_phone_grips_elsewhere = 0;
bool g_phone_drag = false;
int g_phone_drag_axis = 1;
float g_phone_drag_dir = 1, g_phone_drag_u = 0.5f, g_phone_drag_v = 0.5f, g_phone_drag_moved = 0;
// 0.6.5 (the owner: "the phone can be pulled out while swinging"): putting it away needs the hand behind the hip a moment
// (an arm hanging past it in a swing does not); the free hand's trigger is the game's (his web) unless it was pulled on
// the glass; the Camera's lens, its zoom, a photo asked for, and what its app was last told of the lens
double g_phone_at_hip_since = -1;
bool g_phone_card_ready = false;  // the finger off the glass once since the card came (the tap that opened it is no Close)
bool g_phone_free_trig_game = false;
bool g_phone_selfie = false, g_phone_shot = false;
int g_phone_zoom = 1;
std::string g_phone_cam_said;
long g_phone_refused = 0, g_phone_photos = 0, g_phone_photo_fails = 0, g_selfie_frames = 0, g_selfie_photos = 0;

// The controller behind his hip: behind the back's plane, below the waist, within reach of either hip.
bool behind_hip(const quest::FrameInfo& fi, int h) {
    if (!fi.hand_valid[h] || !fi.views_valid) return false;
    const float yaw = g_chest_valid && g_first_person ? g_chest.yaw : quest::tracking_yaw(fi.head.orientation);
    const Vec3 f{-std::sin(yaw), 0, -std::cos(yaw)}, r{std::cos(yaw), 0, -std::sin(yaw)};
    const Vec3 d = fi.hand_grip[h].position - fi.head.position;
    const float back = -(d.x * f.x + d.z * f.z), side = d.x * r.x + d.z * r.z, down = -d.y;
    return back > 0.05f && down > 0.40f && down < 1.20f && std::fabs(side) < 0.45f;
}

void phone_away(JNIEnv* env, double now, const char* why, long& count, bool fight = false) {
    if (!g_phone_held) return;
    const bool game = g_phone_state == kPhoneGame;
    g_phone_held = false;
    g_phone_state = kPhoneAway;
    g_phone_camera = false;
    g_phone_shot = false;
    g_phone_linger = true;
    g_phone_linger_fists = !fight;  // (a fist closed as a fight starts is a fist at once)
    count++;
    if (game) {  // 1.0.1 (item 44): a menu not come yet is waited for (as long as the card waits) and closed as it comes
        g_phone_closer.arm(now, g_phone_seen_menus ? 0.0 : PhoneMenuCloser::kSettle,
                           g_phone_seen_menus ? now : g_phone_game_at + 1.5);
    }
    phone_call(env, g_ph_close, "putting the phone away");
    port_sound(env, "phone_away", 0.6f);
    haptic(g_phone_hand, 0.3f, 0.03f, kFeelMenu);
    LOGI("vr: the phone put away (%s, %.1f s out)%s", why, now - g_phone_since, game ? ": the game's menu closes" : "");
}

// 0.6.9 (inputs I): the fingertip of the last frame on the glass's own axes (the phone moves with its hand: what counts is
// the finger's move against the glass), for the swept touch; the touches only the sweep caught (a quick poke) and the
// touches refused to a curled finger, for the log
Vec3 g_phone_tip_local{0, 0, 1}, g_phone_tip_prev_local{0, 0, 1};
long g_phone_tip_frame = -10;
bool g_phone_tip_prev_ok = false;
PhoneSlop g_phone_slop;
PhoneFingerStop g_phone_finger_stop;
long g_phone_swept = 0, g_phone_curled = 0, g_phone_stopped_frames = 0;
bool g_phone_curled_was = false;

// The other hand's first fingertip, and what it does on the phone's glass. 0.6.9 (inputs I): swept (a quick poke that went
// through the glass between two frames is a tap where it crossed) and only by a pointing finger (no curled finger, fist or
// palm); the phone's own hand never taps.
PhoneTouch phone_finger(const quest::FrameInfo& fi, const PhoneSpec& spec, const Pose& glass, bool was, Vec3& tip) {
    const int o = 1 - g_phone_hand;
    if (!fi.hand_valid[o] || !fi.hand_valid[g_phone_hand]) {
        g_phone_tip_frame = -10;
        return PhoneTouch{};
    }
    const float curl = o == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
    const float size = std::clamp(100.0f / std::max(1e-3f, g_settings.world_scale), 0.5f, 2.0f);
    tip = index_tip(fi.hand_grip[o], o == 0, curl, size);
    if (g_frames != g_phone_tip_frame) {
        g_phone_tip_prev_ok = g_phone_tip_frame == g_frames - 1;
        g_phone_tip_prev_local = g_phone_tip_local;
        g_phone_tip_frame = g_frames;
    }
    g_phone_tip_local = quest::rotate(quest::conjugate(glass.orientation), tip - glass.position);
    const Vec3 prev = glass.position + quest::rotate(glass.orientation, g_phone_tip_prev_local);
    const PhoneTouch t = phone_touch(glass, spec, tip, was, g_phone_tip_prev_ok ? &prev : nullptr, curl);
    if (!was) {
        const PhoneTouch plain = phone_touch(glass, spec, tip, false);
        if (t.down && !plain.down) g_phone_swept++;
        const bool curled = plain.down && !t.down;
        if (curled && !g_phone_curled_was) g_phone_curled++;
        g_phone_curled_was = curled;
    }
    return t;
}

void phone_game_open(double now) {
    g_phone_state = kPhoneGame;
    g_phone_card_ready = false;
    g_phone_seen_menus = false;
    g_phone_game_at = now;
    g_phone_games++;
    g_phone_camera = false;
    g_phone_close_asked = false;
    g_phone_closer.cancel();  // (1.0.1: a close still running from before is no close of this one)
    g_start_until = now + 0.1;  // the game's own menu, as a tap of Menu opens it
    g_menu_cause.set("the phone (its game app)", now);  // 0.6.8 (move44): the one log line as it opens
}

// 0.6.5 the card's Close (under the game's menu, on the glass): the game's menu closed as putting the phone away closes it
// (Start, then B while it stays); the phone's Home when it has gone (phone_frame). 1.0.1 (item 44): not up yet (the Start
// that opens it already sent: 0.6.5 went Home and that Start opened the menu over Home): the card says it closes, the menu
// is closed as it comes, Home when it has gone or never came.
void phone_game_close(JNIEnv* env, double now) {
    if (g_phone_state != kPhoneGame) {  // (nothing of the game's up: the phone's Home)
        phone_game_closed(env, true);
        return;
    }
    g_phone_close_asked = true;
    if (g_phone_seen_menus) {
        g_phone_closer.arm(now, 0.0, now);
        LOGI("vr: the phone's Close: the game's menu closes (the phone's Home after it)");
        return;
    }
    if (g_start_until > now && now - g_phone_game_at < 0.2) g_start_until = 0;  // (its Start not held on)
    g_phone_closer.arm(now, PhoneMenuCloser::kSettle, g_phone_game_at + 1.5);
    LOGI("1.0.1 vr: the phone's Close before the game's menu came: it is closed as it comes (the phone's Home after it)");
}

// The game's menu closed again after the phone asked for it to go (put away, or its card's Close): Start first, then B
// while it stays (PhoneMenuCloser). Not under the VR menu: the Start would be swallowed there and the B that follows close
// the VR menu itself. 1.0.1 (item 44): every end said (0.6.5 gave up after three presses without a word).
void phone_closing(JNIEnv* env, bool menus, double now) {
    const PhoneMenuCloser::Press p = g_phone_closer.step(menus, g_opts_shown, now);
    if (p == PhoneMenuCloser::kStart) {
        g_start_until = now + 0.1;
        g_menu_cause.set("the phone closing the game's menu (its Start)", now);  // 0.6.8 (move44)
    } else if (p == PhoneMenuCloser::kB) {
        g_b_until = now + 0.1;
    }
    if (g_phone_closer.end == PhoneMenuCloser::kClosed) {
        g_phone_closes++;
        LOGI("1.0.1 vr: the phone closed the game's menu (the game plays on)");
    } else if (g_phone_closer.end == PhoneMenuCloser::kNeverCame) {
        LOGI("1.0.1 vr: the game's menu the phone asked for never came: nothing to close");
    } else if (g_phone_closer.end == PhoneMenuCloser::kStayed) {
        g_phone_close_stayed++;
        LOGW("1.0.1 vr: the phone pressed the game's Start and B %d times, but its menu stayed open: said (tap Close "
             "again, or its own Back)", PhoneMenuCloser::kMaxB);
        if (g_phone_held && g_phone_state == kPhoneGame && !g_phone_broken && g_ph_game_closing != nullptr) {
            env->CallStaticVoidMethod(g_phone_cls, g_ph_game_closing, static_cast<jboolean>(true));
            java_ok(env, "the phone's card (the menu stayed)", g_phone_broken);
        } else {
            g_menu.note("The game's menu stayed open: B goes back.", 3.0, now);
        }
        g_phone_close_asked = false;
    }
}

void phone_frame(JNIEnv* env, const quest::FrameInfo& fi, bool three_d, bool menus, double now) {
    const quest::Controls& c = fi.controls;
    phone_closing(env, menus, now);
    for (int h = 0; h < 2; h++) {
        const float grip = h == 0 ? c.left_grip : c.right_grip;
        const bool down = g_phone_grip[h] ? grip > 0.35f : grip > 0.7f;
        const bool edge = down && !g_phone_grip[h];
        g_phone_grip[h] = down;
        // 1.0.1 (item 89f): from the other hand by a palm on it; by two squeezes and a hold, or at the belt (their options)
        const int asked = g_settings.phone_menus && three_d && !menus && !g_opts_shown && g_played && !in_combat(now) && !player_fighting() && !g_boss_sign
                              ? phone_asked(fi, h, edge, now) : claims::kNobody;
        if (asked == claims::kGripPhoneSwap) {
            phone_hand_over(env, h, now);
            continue;
        }
        const bool new_way = asked != claims::kNobody;
        if ((!edge && !new_way) || g_phone_held || !g_settings.phone_menus || !three_d || menus || g_opts_shown || !g_played) continue;
        if (in_combat(now) || player_fighting() || g_boss_sign || (!new_way && !behind_hip(fi, h))) {  // (0.6.3: a fist in a fight is a fist)
            g_phone_grips_elsewhere++;
            continue;
        }
        // 0.6.8 (move44, menu_guard.h): in the air, swinging or on a wall, an arm swung back past the hip with a fist is no
        // reach for the phone: the hand must have slowed there as it grips
        const bool busy_phone = g_body_state == kMoveAir || g_body_state == kMoveSwinging || g_body_state == kMoveWall;
        if (busy_phone && g_hand_speed[h].speed() > kPhoneReachMax) {
            g_phone_refused++;
            static int s_swung = 0;
            if (++s_swung <= 30) {
                LOGI("vr: the phone not taken: the %s hand passed the hip at %.1f m/s while he %s (a reach for it slows "
                     "there)", h == 0 ? "left" : "right", g_hand_speed[h].speed(),
                     g_body_state == kMoveWall ? "is on a wall" : g_body_state == kMoveSwinging ? "swings" : "is in the air");
            }
            continue;
        }
        // 0.6.5: never by the hand that holds a web (his own, or the other hand's taken) or pulls its trigger: that grip
        // is the web's. The other hand takes it, in a swing too, and the web stays.
        // (1.0.1, item 86: nor by one that lies on the other hand's web: which of the two it took hung on how fast the grip closed)
        if (g_phys[h].rope.live() || g_take[h].on || g_take[h].near_it || g_hand_full[h] || (h == 0 ? c.left_trigger : c.right_trigger) > 0.35f) {
            g_phone_refused++;
            continue;
        }
        g_phone_held = true;
        g_phone_hand = h;
        g_phone_since = now;
        g_phone_seen_menus = false;
        g_phone_closer.cancel();
        g_phone_close_asked = false;
        g_phone_drag = false;
        g_phone_look_since = g_phone_off_hip_since = g_phone_no_play_since = -1;
        g_phone_off_hip = false;
        g_phone_finger = g_phone_ptr = false;
        g_phone_ptr_was = g_phone_prev_a = g_phone_prev_b = g_phone_prev_trig = true;  // (what is down now is no press)
        g_phone_camera = false;
        g_phone_redraw = true;
        g_phone_drawn_at = -10;
        g_phone_nav.reset();
        g_phone_stick.begin(h);
        if (new_way) g_phone_new[asked == claims::kGripPhoneTwice ? 0 : 1]++;
        g_phone_linger = false;
        g_phone_grabs++;
        g_phone_at_hip_since = -1;
        g_phone_shot = false;
        // (a trigger the free hand holds as it comes out is the game's: a web it swings on, kept)
        g_phone_free_trig_game = (h == 0 ? c.right_trigger : c.left_trigger) > 0.35f;
        g_phone_gl.forget_camera();
        if (g_phys[1 - h].rope.live()) {
            g_menu.hint("hint_phone_swing_065", "Your phone works while you swing: the web you hold stays, and its trigger "
                        "is still the web's. Use the stick and A of the hand that holds the phone.", now, true);
        }
        haptic(h, 0.5f, 0.05f, kFeelMenu);
        bool screen = phone_screen_works();
        if (screen && g_phone_buffer == nullptr) {
            g_phone_buffer = direct_buffer(env, g_phone_java, static_cast<size_t>(kPhonePicW) * kPhonePicH * 4);
            if (g_phone_buffer == nullptr) {
                g_phone_broken = true;
                screen = false;
                LOGE("vr: no buffer for the phone's screen");
            }
        }
        if (screen) {
            const jboolean ok = env->CallStaticBooleanMethod(g_phone_cls, g_ph_open);
            screen = java_ok(env, "taking out the phone", g_phone_broken) && ok;
        }
        port_sound(env, "phone_out", 0.7f);
        if (screen) {
            g_phone_state = kPhoneLocked;
            LOGI("vr: the phone taken %s the %s h%s: in his hand (raise it and look at it, or tap it)",
                 !new_way ? "from behind" : asked == claims::kGripPhoneTwice ? "by two squeezes of" : "at his belt by", h == 0 ? "left" : "right", new_way ? "and" : "ip");
        } else {
            phone_game_open(now);
            LOGI("vr: the phone taken from behind the %s hip: the game's menu opens in that hand (the phone's own screen "
                 "does not work here)", h == 0 ? "left" : "right");
        }
    }
    if (g_phone_held) {
        const float grip = g_phone_hand == 0 ? c.left_grip : c.right_grip;
        // put back behind the hip: the hand there again after it has been out of it for 0.3 s
        const bool at_hip = behind_hip(fi, g_phone_hand);
        if (!at_hip) {
            if (g_phone_off_hip_since < 0) g_phone_off_hip_since = now;
            if (now - g_phone_off_hip_since > 0.3) g_phone_off_hip = true;
        } else {
            g_phone_off_hip_since = -1;
        }
        // (0.6.5: held there a quarter second: an arm swinging past his hip in a swing does not put it away)
        if (!at_hip) g_phone_at_hip_since = -1;
        else if (g_phone_at_hip_since < 0) g_phone_at_hip_since = now;
        if (grip < 0.35f) return phone_away(env, now, "the grip let go", g_phone_away_grip);
        if (g_phone_off_hip && at_hip && now - g_phone_at_hip_since >= 0.25) {
            return phone_away(env, now, "put back behind the hip", g_phone_away_hip);
        }
        if (g_opts_shown) return phone_away(env, now, "the VR menu opened", g_phone_away_other);
        if (g_phone_state == kPhoneGame) {
            // (0.6.5: the glass is the card under the game's menu, its Close)
            if (menus && !g_phone_seen_menus) phone_call(env, g_ph_game_opened, "the game's menu over the phone");
            if (menus && !g_phone_seen_menus && g_phone_close_asked) {  // 1.0.1 (item 44): it came after the Close
                g_phone_close_late++;
                LOGI("1.0.1 vr: the game's menu came after the phone's Close: closed as it came");
            }
            if (menus) g_phone_seen_menus = true;
            if (g_phone_seen_menus && !menus) {  // the game closed its menu: Home again (the flat fallback: away)
                g_phone_state = kPhoneUi;  // (nothing of the game's left to close)
                if (!phone_screen_works()) return phone_away(env, now, "the game closed its menu", g_phone_away_other);
                g_phone_no_play_since = -1;
                g_phone_redraw = true;
                g_phone_nav.reset();
                g_phone_prev_a = g_phone_prev_b = g_phone_prev_trig = g_phone_ptr_was = true;
                phone_game_closed(env, true);
                LOGI("vr: the game closed its menu: the phone's Home");
            } else if (!g_phone_seen_menus && g_phone_close_asked && !g_phone_closer.armed()) {
                g_phone_state = kPhoneUi;  // 1.0.1 (item 44): closed before it came, and it never did: Home
                g_phone_close_asked = false;
                if (!phone_screen_works()) return phone_away(env, now, "the game's menu closed", g_phone_away_other);
                g_phone_redraw = true;
                g_phone_nav.reset();
                g_phone_prev_a = g_phone_prev_b = g_phone_prev_trig = g_phone_ptr_was = true;
                phone_game_closed(env, true);
                LOGI("1.0.1 vr: the phone's Close before the game's menu came: the phone's Home");
            } else if (!g_phone_seen_menus && now - g_phone_game_at > 1.5) {
                LOGI("vr: the phone: the game's menu did not open in 1.5 s (a scene that keeps it shut)");
                g_phone_state = kPhoneUi;
                if (!phone_screen_works()) {
                    g_menu.note("The phone cannot come out here.", 2.5, now);
                    return phone_away(env, now, "no menu here", g_phone_away_other);
                }
                g_phone_redraw = true;
                phone_game_closed(env, false);
            }
            return;
        }
        // in his hand while he plays on
        if (menus) {  // the game's menu came up by itself, or Menu was tapped: on the phone's glass
            if (g_phone_state == kPhoneLocked) phone_call(env, g_ph_wake, "waking the phone");
            g_phone_state = kPhoneGame;
            g_phone_seen_menus = true;
            g_phone_game_at = now;
            g_phone_woke_menu++;
            g_phone_camera = false;
            g_phone_card_ready = false;
            phone_call(env, g_ph_game_opened, "the game's menu over the phone");
            LOGI("vr: the game's menu came up with the phone in his hand: on its glass");
            return;
        }
        if (in_combat(now) || player_fighting()) return phone_away(env, now, "a fight", g_phone_away_fight, true);
        if (g_boss_sign) return phone_away(env, now, "a boss's sign", g_phone_away_fight, true);  // 1.0.1 (item 60)
        if (!three_d) {
            if (g_phone_no_play_since < 0) g_phone_no_play_since = now;
            if (now - g_phone_no_play_since > 1.0) return phone_away(env, now, "play stopped", g_phone_away_other);
        } else {
            g_phone_no_play_since = -1;
        }
        if (!phone_screen_works()) return phone_away(env, now, "its screen failed", g_phone_away_other);
        if (g_phone_state == kPhoneLocked) {
            const PhoneSpec spec = phone_spec_now();
            const Pose body = phone_hold_pose(fi.hand_grip[g_phone_hand], g_phone_hand == 0, spec);
            const bool looked = fi.views_valid && fi.hand_valid[g_phone_hand] && phone_looked_at(body, fi.head);
            if (!looked) g_phone_look_since = -1;
            else if (g_phone_look_since < 0) g_phone_look_since = now;
            Vec3 tip;
            const bool tapped = phone_finger(fi, spec, phone_glass_pose(body, spec), false, tip).down;
            if (tapped || (looked && now - g_phone_look_since >= 0.25 && now - g_phone_since >= 0.3)) {
                g_phone_state = kPhoneUi;
                g_phone_finger = tapped;  // (that tap woke it: it is no tap on an app)
                g_phone_redraw = true;
                (tapped ? g_phone_woke_tap : g_phone_woke_look)++;
                phone_call(env, g_ph_wake, "waking the phone");
                haptic(g_phone_hand, 0.25f, 0.03f, kFeelMenu);
                LOGI("vr: the phone woke (%s, %.1f s after it came out)", tapped ? "tapped" : "raised and looked at",
                     now - g_phone_since);
            }
        }
        return;
    }
}

// The hand that holds the phone: its stick scrolls it, as a finger drawn across its glass from the middle (stick down:
// further down the list; right: the next page). At least an eighth of the glass each time (never a tap).
void phone_stick(JNIEnv* env, const quest::FrameInfo& fi, double dt) {
    const float sx = g_phone_hand == 0 ? fi.controls.left_x : fi.controls.right_x;
    const float sy = g_phone_hand == 0 ? fi.controls.left_y : fi.controls.right_y;
    if (!g_phone_drag) {
        if (std::max(std::fabs(sx), std::fabs(sy)) < 0.5f || g_poke_down || g_touch_down) return;
        g_phone_drag = true;
        g_phone_drag_axis = std::fabs(sx) > std::fabs(sy) ? 0 : 1;
        g_phone_drag_dir = (g_phone_drag_axis == 0 ? sx : sy) > 0 ? 1.0f : -1.0f;
        g_phone_drag_u = g_phone_drag_v = 0.5f;
        g_phone_drag_moved = 0;
        touch_at(env, true, 0.5f, 0.5f, g_phone_hand);
        return;
    }
    const float push = (g_phone_drag_axis == 0 ? sx : sy) * g_phone_drag_dir;
    float step = 0;
    if (push > 0.2f) {
        step = push * 1.1f * static_cast<float>(dt);
    } else if (g_phone_drag_moved < 0.125f) {
        step = 1.1f * static_cast<float>(dt);
    }
    if (step <= 0) {
        touch_at(env, false, g_phone_drag_u, g_phone_drag_v, g_phone_hand);
        g_phone_drag = false;
        return;
    }
    if (g_phone_drag_axis == 0) {
        g_phone_drag_u -= g_phone_drag_dir * step;
    } else {
        g_phone_drag_v += g_phone_drag_dir * step;
    }
    g_phone_drag_moved += step;
    const bool edge = g_phone_drag_u < 0.15f || g_phone_drag_u > 0.85f || g_phone_drag_v < 0.15f || g_phone_drag_v > 0.85f;
    touch_at(env, !edge, g_phone_drag_u, g_phone_drag_v, g_phone_hand);
    if (edge) g_phone_drag = false;  // (again from the middle while the stick stays pushed)
}

// 1.0.1 (item 23) a world place (the game's units) in the city map's px, through the game's own frame (read now and then:
// used while it reads as the city map's) or phone_map.h's. The game's up is its third axis (g_up_axis 2: every log).
bool map_px_of(const float w[3], float& x, float& y) {
    static double s_at = -10;
    const double now = now_seconds();
    if (now - s_at > 2.0) {
        s_at = now;
        float f[9];
        const bool live = minimap::read_map_frame(f) && map_frame_usable(f);
        if (live) std::copy(f, f + 4, g_map_rect);
        if (live != g_map_rect_live || !g_map_rect_read) {
            LOGI("1.0.1 vr: the phone's map: the world rect %s: %.0f %.0f %.0f %.0f", live ? "the game's own frame"
                 : "phone_map.h's (the game's frame not read now)", g_map_rect[0], g_map_rect[1], g_map_rect[2], g_map_rect[3]);
        }
        g_map_rect_live = live;
        g_map_rect_read = true;
    }
    return g_up_known && g_up_axis == 2 && map_px(g_map_rect, w[0], w[1], x, y);
}

// 1.0.1 (item 23) a frame of the Map app: his place and way to Java, its view back (drawn under the picture after the game's
// step: phone_draw), the city map's pixels asked for until Java has them.
void phone_map_frame(JNIEnv* env, double now) {
    if (g_ph_map_frame == nullptr || g_phone_cls == nullptr) return;
    if (g_phone_map_out == nullptr) {
        jfloatArray a = env->NewFloatArray(10);
        if (a == nullptr) {
            env->ExceptionClear();
            return;
        }
        g_phone_map_out = static_cast<jfloatArray>(env->NewGlobalRef(a));
        env->DeleteLocalRef(a);
        if (g_phone_map_out == nullptr) return;
    }
    float pos[3] = {}, mx = NAN, my = NAN;
    const bool me = player_position(pos) && map_px_of(pos, mx, my);
    if (me) g_phone_map_me++;
    const jboolean up = env->CallStaticBooleanMethod(g_phone_cls, g_ph_map_frame, static_cast<jfloat>(mx),
                                                     static_cast<jfloat>(my), g_phone_map_out);
    if (!java_ok(env, "the phone's map", g_phone_broken)) return;
    g_phone_map = up != JNI_FALSE;
    if (!g_phone_map) return;
    env->GetFloatArrayRegion(g_phone_map_out, 0, 10, g_phone_map_view);
    g_phone_map_frames++;
    if (static_cast<int>(g_phone_map_view[9]) != g_crime_choices) {  // 1.0.1 (item 23d): he chose a crime (its tap, or A)
        g_crime_choices = static_cast<int>(g_phone_map_view[9]);
        const int place = static_cast<int>(g_phone_map_view[7]) * 4096 + static_cast<int>(g_phone_map_view[8]);
        g_crime_waypoint.chosen(place);
        LOGI("1.0.1 crime waypoint: he chose the crime at place %d on the phone", place);
    }
    g_menu.hint("hint_phone_map_101", "The phone's Map: drag it with your other hand's finger; the slider on its right "
                "side zooms (up is closer; the holding hand's stick too). Me centres it on you. A crime alert's card opens it "
                "on the crime; a red mark on your wrist map is the way.", now, true);

    if (g_phone_map_buf == nullptr && g_ph_map_pixels != nullptr && g_phone_map_frames % 10 == 1) {
        jobject b = env->CallStaticObjectMethod(g_phone_cls, g_ph_map_pixels);
        if (!java_ok(env, "the phone's city map", g_phone_broken)) return;
        if (b != nullptr) {
            if (env->GetDirectBufferAddress(b) != nullptr &&
                env->GetDirectBufferCapacity(b) >= static_cast<jlong>(kMapTexW) * kMapTexH * 3) {
                g_phone_map_buf = env->NewGlobalRef(b);
            }
            env->DeleteLocalRef(b);
        }
    }
    static bool s_told = false;
    if (!s_told && g_phone_map_buf != nullptr) {
        s_told = true;
        LOGI("1.0.1 vr: the phone's Map: the city map drawn under its glass every frame; him %s (map %.0f, %.0f)",
             me ? "placed" : "not placed yet", mx, my);
    }
}

// A frame of the phone's own screen (LOCKED or UI): the finger or the pointer on its glass and the holding hand's stick
// and buttons to PhoneUi, its picture to the glass.
void phone_screen_frame(JNIEnv* env, const quest::FrameInfo& fi, const PhoneSpec& spec, const Pose& glass, double now,
                        quest::PointerLayers& layers) {
    crash::Phase phase("vr: the phone's screen (PhoneUi.java)");
    const quest::Controls& c = fi.controls;
    const int o = 1 - g_phone_hand;
    const bool on = g_phone_state == kPhoneUi;
    float u = 0.5f, v = 0.5f;
    bool hover = false, press = false;
    Vec3 tip;
    PhoneTouch t = phone_finger(fi, spec, glass, g_phone_finger, tip);
    if (t.down && !g_phone_finger && on) {
        haptic(o, 0.2f, 0.018f, kFeelMenu);  // 0.6.9 (inputs I): a short light tick, the glass met
        g_phone_touches++;
    }
    g_phone_finger = t.down;
    g_phone_slop.apply(t.down, t.u, t.v, spec.screen_w, spec.screen_h);  // 0.6.9: one touch is one tap, a slide a drag
    const Vec3 n = quest::rotate(glass.orientation, Vec3{0, 0, 1});
    const float trig = o == 0 ? c.left_trigger : c.right_trigger;
    const bool trig_down = g_phone_ptr_was ? trig > 0.35f : trig > 0.55f;
    if (t.over || t.down) {
        u = t.u, v = t.v;
        hover = true;
        press = t.down;
        g_phone_ptr = false;
        // 0.6.9 (inputs I; the owner: "theres currently a little circle that changes size as you move the finger/tap ... just
        // remove that"): no dot under the finger: his own fingertip, stopped on the glass (PhoneFingerStop), is the touch
    } else if (on) {
        const PointerHit hit = point_at(fi, o, glass, spec.screen_w, spec.screen_h);
        if (trig_down && !g_phone_ptr_was && hit.hit && !g_phone_free_trig_game) {
            g_phone_ptr = true;
            haptic(o, 0.25f, 0.015f, kFeelMenu);
        }
        if (!trig_down) g_phone_ptr = false;
        if (hit.hit) u = hit.u, v = hit.v;
        hover = hit.hit;
        press = g_phone_ptr;
        if (hit.hit && hit.distance > 0.02f) {
            const Vec3 center = hit.origin + hit.dir * (hit.distance * 0.5f);
            const Vec3 to_head = normalize(fi.head.position - center);
            Vec3 za = normalize(to_head - hit.dir * dot(to_head, hit.dir));
            if (quest::length(za) < 0.5f) za = normalize(cross(hit.dir, Vec3{0, 1, 0}));
            layers.beam = true;
            layers.beam_pose = Pose{center, quat_from_axes(hit.dir, cross(za, hit.dir), za)};
            layers.beam_length = hit.distance;
            layers.dot = true;
            layers.dot_pose = Pose{hit.point + n * 0.003f, glass.orientation};
            layers.dot_scale = press ? 0.3f : 0.4f;
            layers.look = 1;
        }
    }
    // 0.6.5: a press of the free hand's trigger that is no press on the glass (its finger and its pointer off it) is the
    // game's (his web, in a swing too) until let go
    if (trig_down && !g_phone_ptr_was && !g_phone_ptr && !t.over && !t.down) g_phone_free_trig_game = true;
    if (!trig_down) g_phone_free_trig_game = false;
    g_phone_ptr_was = trig_down;
    // the holding hand: its stick chooses, its trigger or A/X opens, B/Y goes back (either hand's: the glass says "A" and
    // "B", and the game hears none of them while the phone is out)
    const bool left = g_phone_hand == 0;
    int nav = 0;
    phone_stick_frame(env, c, on, now);  // 1.0.1 (item 89f)
    if (g_phone_broken) return;
    if (t.over || t.down) g_phone_glass_at = now;
    const bool a = c.a || c.x, b = c.b || c.y;
    const bool tr = (left ? c.left_trigger : c.right_trigger) > (g_phone_prev_trig ? 0.35f : 0.6f);
    const bool back = b && !g_phone_prev_b;
    // (0.6.5: the Camera's lens has its own flip button on the glass; both sticks clicked are the recentre alone. 1.0.1, item 89f: a
    // click of the holding hand's stick alone says whose that stick is: phone_stick_frame)
    if (on) {
        if (g_phone_stick.pages()) nav |= g_phone_nav.step(left ? c.left_x : c.right_x, left ? c.left_y : c.right_y, now);
        else g_phone_nav.reset();  // 1.0.1 (item 89f): his legs' now
        if ((a && !g_phone_prev_a) || (tr && !g_phone_prev_trig)) nav |= kNavActivate;
        if (back) nav |= kNavBack;
    }
    g_phone_prev_a = a;
    g_phone_prev_b = b;
    g_phone_prev_trig = tr;
    if (!on && back) return phone_away(env, now, "B on the lock screen", g_phone_away_b);
    // what the Status app shows, once a second
    {
        static double s_at = -10;
        static long s_frames = 0;
        if (now - s_at >= 1.0 && g_ph_status != nullptr) {
            const double fps = s_at > 0 && now - s_at < 3.0 ? static_cast<double>(g_frames - s_frames) / (now - s_at) : 0;
            s_at = now;
            s_frames = g_frames;
            float pos[3] = {};
            const bool at = player_position(pos);
            char text[400];
            int len = std::snprintf(text, sizeof text, "glide\t%.0f\nview\t%s\ndoing\t%s\nspeed\t%.2f\ngame\tplaying\nplayed\t%.0f\n",
                                    static_cast<double>(records_now().get("glide")), g_first_person ? "First person" : "Third person",
                                    g_body_state == kMoveRunning ? "Running" : g_body_state == kMoveAir ? "In the air"
                                    : g_body_state == kMoveWall ? "On a wall" : g_body_state == kMoveSwinging ? "Swinging"
                                                                                                               : "Standing",
                                    std::sqrt(g_body_hspeed * g_body_hspeed + g_body_vspeed * g_body_vspeed),
                                    g_first_3d_at >= 0 ? now - g_first_3d_at : 0.0);
            if (at && len > 0 && len < static_cast<int>(sizeof text) - 64) {
                len += std::snprintf(text + len, sizeof text - static_cast<size_t>(len), "height\t%.1f\n",
                                     pos[g_up_axis] * g_up_sign / std::max(1.0f, g_settings.world_scale));
            }
            if (fps > 1 && len > 0 && len < static_cast<int>(sizeof text) - 32) {
                std::snprintf(text + len, sizeof text - static_cast<size_t>(len), "fps\t%.0f\n", fps);
            }
            jstring s = env->NewStringUTF(text);
            if (s != nullptr) {
                env->CallStaticVoidMethod(g_phone_cls, g_ph_status, s);
                env->DeleteLocalRef(s);
            }
            if (!java_ok(env, "the phone's status", g_phone_broken)) return;
        }
    }
    const jint r = env->CallStaticIntMethod(g_phone_cls, g_ph_input, static_cast<jfloat>(u), static_cast<jfloat>(v),
                                            static_cast<jboolean>(hover), static_cast<jboolean>(press && on),
                                            static_cast<jint>(nav));
    if (!java_ok(env, "the phone's input", g_phone_broken)) return;
    phone_touch_told(press && on, u, v, o, t.down, nav, r, now);  // 1.0.1 (item 88)
    if ((r & kPhClick) != 0) haptic(nav != 0 ? g_phone_hand : o, 0.18f, 0.012f, kFeelMenu);
    if ((r & kPhShutter) != 0) {
        haptic(g_phone_hand, 0.5f, 0.03f, kFeelMenu);
        haptic(o, 0.3f, 0.02f, kFeelMenu);
    }
    if ((r & kPhSettings) != 0) reload_settings();
    g_phone_map = false;  // 1.0.1 (item 23): the Map app's view (phone_map_frame)
    if (on && (r & kPhMap) != 0) phone_map_frame(env, now);
    g_phone_trophies = on && (r & kPhTrophies) != 0;
    if (g_phone_broken) return;
    g_phone_camera = on && (r & kPhCamera) != 0;
    if (g_phone_camera) {
        // 0.6.5 the Camera's lens and zoom; the shutter's photo after this frame's picture (or the selfie lens's own)
        bool selfie = false;
        jint zoom = 1;
        if (g_ph_selfie != nullptr) selfie = env->CallStaticBooleanMethod(g_phone_cls, g_ph_selfie) != JNI_FALSE;
        if (!java_ok(env, "the phone's lens", g_phone_broken)) return;
        if (g_ph_zoom != nullptr) zoom = env->CallStaticIntMethod(g_phone_cls, g_ph_zoom);
        if (!java_ok(env, "the phone's zoom", g_phone_broken)) return;
        if (selfie != g_phone_selfie) g_phone_gl.forget_camera();  // (the other lens's picture is no longer of now)
        g_phone_selfie = selfie;
        g_phone_zoom = std::clamp(static_cast<int>(zoom), 1, 4);
        if ((r & kPhShutter) != 0) g_phone_shot = true;
        g_menu.hint("hint_phone_camera_065", "The phone's Camera: the round button takes a photo for the headset's gallery "
                    "(Pictures/TASM2 VR), and Photos shows them. Tap the flip button beside it (two arrows) for the "
                    "selfie lens: you see yourself live.", now, true);
        // what the Camera says over its picture
        // (the selfie lens's picture comes while he stands still: said when it has not for a second)
        // (0.6.9 selfie_live: live, nothing to say)
        const char* say = !selfie ? ""
                          : !selfie_possible() ? "The selfie lens works in first person."
                          : selfie_live_way(now) ? ""
                          : now - g_selfie_at > 1.0 ? "Stand still to see yourself. The shutter works anyway."
                          : "";
        if (g_phone_cam_said != say && g_ph_status != nullptr) {
            g_phone_cam_said = say;
            const std::string line = std::string("camera\t") + say + "\n";
            jstring s = env->NewStringUTF(line.c_str());
            if (s != nullptr) {
                env->CallStaticVoidMethod(g_phone_cls, g_ph_status, s);
                env->DeleteLocalRef(s);
            }
            if (!java_ok(env, "the phone's camera words", g_phone_broken)) return;
            g_phone_redraw = true;
        }
    } else {
        g_phone_shot = false;
        g_phone_gl.forget_camera();  // (its last picture is not shown again when the Camera opens)
    }
    if ((r & kPhFlip) != 0) haptic(g_phone_hand, 0.25f, 0.02f, kFeelMenu);
    g_phone_redraw = g_phone_redraw || (r & kPhRedraw) != 0;
    if ((r & kPhClose) != 0) return phone_away(env, now, "B on its Home", g_phone_away_b);
    if ((r & kPhVrMenu) != 0) {
        phone_away(env, now, "the VR menu chosen on it", g_phone_away_other);
        if (!options_open(env, fi, "the phone's VR menu")) {
            g_menu.note("The VR options could not open here: they are in the launcher's Options.", 4.0, now);
        }
        return;
    }
    if ((r & kPhGame) != 0) phone_game_open(now);
    if ((r & kPhGameClose) != 0) phone_game_close(env, now);  // (its "opening" picture below, until the menu comes)
    // its picture: at most about twenty a second (Java draws it in the processor)
    if (g_phone_redraw && now - g_phone_drawn_at >= 0.045) {
        const jboolean drawn = env->CallStaticBooleanMethod(g_phone_cls, g_ph_render, g_phone_buffer);
        if (!java_ok(env, "drawing the phone's screen", g_phone_broken)) return;
        if (drawn) {
            g_phone_upload = true;  // (to the glass after the game's step: its GL state is put back after that only)
            g_phone_redraw = false;
            g_phone_drawn_at = now;
        }
    }
}

// 0.6.5 a frame of the card under the game's menu (the menu itself stands over the phone, phone_game_pose): the other
// hand's finger on the glass; its Close closes the game's menu (phone_game_close). The pointer and the stick are the
// menu's.
void phone_card_frame(JNIEnv* env, const quest::FrameInfo& fi, const PhoneSpec& spec, const Pose& glass, double now) {
    if (g_phone_broken || g_phone_cls == nullptr || g_ph_input == nullptr || g_ph_render == nullptr ||
        g_phone_buffer == nullptr) {
        return;
    }
    crash::Phase phase("vr: the phone's card under the game's menu (PhoneUi.java)");
    const int o = 1 - g_phone_hand;
    Vec3 tip;
    PhoneTouch t = phone_finger(fi, spec, glass, g_phone_finger, tip);
    if (t.down && !g_phone_finger) {
        haptic(o, 0.2f, 0.018f, kFeelMenu);  // 0.6.9 (inputs I)
        g_phone_touches++;
    }
    g_phone_finger = t.down;
    g_phone_slop.apply(t.down, t.u, t.v, spec.screen_w, spec.screen_h);  // 0.6.9 (inputs I)
    if (!t.down) g_phone_card_ready = true;
    const jint r = env->CallStaticIntMethod(g_phone_cls, g_ph_input, static_cast<jfloat>(t.u), static_cast<jfloat>(t.v),
                                            static_cast<jboolean>(t.over || t.down),
                                            static_cast<jboolean>(t.down && g_phone_card_ready), static_cast<jint>(0));
    if (!java_ok(env, "the phone's card", g_phone_broken)) return;
    if ((r & kPhClick) != 0) haptic(o, 0.18f, 0.012f, kFeelMenu);
    g_phone_redraw = g_phone_redraw || (r & kPhRedraw) != 0;
    if ((r & kPhGameClose) != 0) phone_game_close(env, now);
    if (g_phone_redraw && now - g_phone_drawn_at >= 0.045) {
        const jboolean drawn = env->CallStaticBooleanMethod(g_phone_cls, g_ph_render, g_phone_buffer);
        if (!java_ok(env, "drawing the phone's card", g_phone_broken)) return;
        if (drawn) {
            g_phone_upload = true;
            g_phone_redraw = false;
            g_phone_drawn_at = now;
        }
    }
}

// What the game gets of the controllers while the phone is out in play (nothing of the hand that holds it, no trigger
// or button of the other: its stick and grip stay), and after it is put away, until everything is let go.
void phone_mute(quest::Controls& k) {
    const auto hand = [&](int h, bool all) {
        (h == 0 ? k.left_trigger : k.right_trigger) = 0;
        (h == 0 ? k.x : k.a) = (h == 0 ? k.y : k.b) = false;
        (h == 0 ? k.left_click : k.right_click) = false;
        if (!all) return;
        (h == 0 ? k.left_grip : k.right_grip) = 0;
        if (g_phone_held && g_phone_state == kPhoneUi && g_phone_stick.legs()) return;  // 1.0.1 (item 89f): he walks or turns with it
        (h == 0 ? k.left_x : k.right_x) = (h == 0 ? k.left_y : k.right_y) = 0;
    };
    if (g_phone_held) {
        hand(g_phone_hand, true);
        // 0.6.5: the free hand's trigger stays the game's while its web is out (a swing on it goes on) or while it was
        // pulled off the glass (phone_screen_frame); its buttons and stick click are the phone's
        const int o = 1 - g_phone_hand;
        const float keep = o == 0 ? k.left_trigger : k.right_trigger;
        hand(o, false);
        if (g_phys[o].rope.live() || g_phone_free_trig_game) (o == 0 ? k.left_trigger : k.right_trigger) = keep;
        return;
    }
    if (!g_phone_linger) return;
    const bool any = k.left_trigger > 0.3f || k.right_trigger > 0.3f || k.a || k.b || k.x || k.y || k.left_click ||
                     k.right_click || (g_phone_linger_fists && (k.left_grip > 0.35f || k.right_grip > 0.35f));
    if (!any) {
        g_phone_linger = false;
        return;
    }
    hand(0, false);
    hand(1, false);
    if (g_phone_linger_fists) k.left_grip = k.right_grip = 0;
}

// 0.6.8 (move44, menu_guard.h): `busy` = 3D play and he swings, is in the air, on a wall or holds one, holds a web or fights:
// the tap (the game's pause) and the hold (the VR options) then count only from a still, open left hand.
int moment(bool his, const char* why, double now);  // 1.0.1 (item 88, vr/recorder_play.inl)
void moment_pictures(int n);
void mark_moment(double now, const char* how) {
    moment_pictures(moment(true, how, now));
    for (int h = 0; h < 2; h++) clip(h, now, 0.45f, 0.03f, 0.06f, kFeelMenu), clip(h, now + 0.12, 0.45f, 0.03f, 0.06f, kFeelMenu);
    if (!g_menu_fight) g_menu.note("Moment marked: the log keeps it.", 2.0, now);  // (nothing pops up in a fight: the two ticks say it)
}

void menu_button(JNIEnv* env, quest::FrameInfo& fi, double now, bool busy) {
    // 1.0.1 (item 88): Menu held and A pressed marks this moment for the log; neither means anything else until both are let go
    static bool s_marking = false, s_a = false;
    const bool a_now = fi.controls.a;
    if (g_settings.test_recorder && fi.controls.menu && a_now && !s_a && !s_marking && !g_opts_shown) {
        s_marking = true;
        mark_moment(now, "Menu and A");
    }
    s_a = a_now;
    if (s_marking) {
        s_marking = fi.controls.menu || a_now;
        g_menu_guard = {};
        g_menu_button = false;
        fi.controls.menu = fi.controls.a = false;
        return;
    }
    const bool m = fi.controls.menu;
    if (m && !g_menu_guard.down()) g_presses.add(now, "the Menu button");  // 0.6.9 (inputs B)
    MenuGuardIn gin;
    gin.now = now;
    gin.button = m;
    gin.busy = busy && !g_opts_shown;  // (the VR options open: Menu closes them, always)
    gin.fight = g_menu_fight && !g_opts_shown;  // 0.6.9 (inputs B): in a fight a hold or two taps
    gin.grip = fi.controls.left_grip;
    gin.speed = g_hand_speed[0].speed();
    const MenuGuardOut g = g_menu_guard.update(gin);
    g_menu_button = g_menu_guard.down();
    if (g.press == kMenuRefused) {
        g_menu_refused++;
        clip(0, now, 0.25f, 0.02f, 0.08f, kFeelMenu);  // (a soft tick: no menu)
        if (g.why == kMenuWhyQuick) g_menu.hint("hint_menu_fight_069", "In a fight a quick tap of Menu does not pause (a brush of it mid-fight): hold Menu a moment, or tap it twice.", now);
        else g_menu.hint("hint_menu_busy_068", "The pause did not open: while you swing, climb, fly or fight, tap Menu with an open left hand, held still (a squeezed grip or a moving hand is no tap).", now);
        static LogRoom s_refused;
        if (s_refused.take(60)) {
            LOGI("vr: the Menu button %s while he %s: not taken (%s; the grip %.2f at most, %.1f m/s at most): a still, "
                 "open left hand presses it%s", g.held >= kMenuHold ? "held 1 s" : "tapped", g_busy_what,
                 menu_why_name(g.why), g.clench, g.most, g.why == kMenuWhyQuick ? "; in a fight, held a moment or tapped twice" : "");
        }
    }
    if (g.press == kMenuOptions) {
        if (g_opts_shown) {
            options_close(env);
        } else if (options_open(env, fi, "the Menu button held 1 s")) {
            haptic(0, 0.35f, 0.03f, kFeelMenu);
            haptic(1, 0.35f, 0.03f, kFeelMenu);
        } else {
            g_menu.note("The VR options could not open here: they are in the launcher's Options.", 4.0, now);
        }
    }
    if (g.press == kMenuPause) {
        if (g_opts_shown) {
            options_close(env);
        } else {
            g_start_until = now + 0.1;
            g_menu_cause.set(busy ? "the Menu button's tap (a still, open left hand while he was busy)"
                                  : "the Menu button's tap", now);
        }
    }
    fi.controls.menu = !g_opts_shown && now < g_start_until;
}

// ---------------------------------------------------------------------------------------------------------------
// Pictures to the headset

void blit_to(GLuint src_fbo, int sx0, int sx1, int sh, GLuint dst_tex, int dw, int dh) {
    if (dst_tex == 0 || src_fbo == 0) {
        return;
    }
    if (g_blit_fbo == 0) {
        glGenFramebuffers(1, &g_blit_fbo);
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_blit_fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst_tex, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, src_fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(sx0, 0, sx1, sh, 0, 0, dw, dh, GL_COLOR_BUFFER_BIT,
                      (sx1 - sx0 == dw && sh == dh) ? GL_NEAREST : GL_LINEAR);
}
void blit_to(GLuint src_fbo, int sw, int sh, GLuint dst_tex, int dw, int dh) { blit_to(src_fbo, 0, sw, sh, dst_tex, dw, dh); }

// 0.6.9 (menus G, xr/stage.h snapshot_fade): the pause snapshot in an eye's picture `tex` (w x h, drawn over all of it)
// faded to nothing over its outer edges, colour and coverage alike (premultiplied: rgb *= f, a = f), so the layer laid over
// the backdrop by its alpha ends in the calm place all round, not in black. False: not drawn (the shader would not
// build): the picture stays opaque, as 0.6.8's.
GLuint g_snapfade_prog = 0, g_snapfade_vao = 0;
bool g_snapfade_failed = false;
bool snapshot_fade_pass(GLuint tex, int w, int h) {
    if (tex == 0 || w <= 0 || h <= 0 || g_snapfade_failed) return false;
    if (g_snapfade_prog == 0) {
        static const char* kVs = R"(#version 300 es
out vec2 v_uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
        // (snapshot_fade's own formula, its margin 0.12)
        static const char* kFs = R"(#version 300 es
precision highp float;
in vec2 v_uv;
out vec4 o_color;
float ramp(float x) { float t = clamp(x / 0.12, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }
void main() {
    float f = ramp(v_uv.x) * ramp(1.0 - v_uv.x) * ramp(v_uv.y) * ramp(1.0 - v_uv.y);
    o_color = vec4(f);
}
)";
        const auto one = [](GLenum type, const char* src) {
            GLuint s = glCreateShader(type);
            glShaderSource(s, 1, &src, nullptr);
            glCompileShader(s);
            GLint ok = 0;
            glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                glDeleteShader(s);
                return 0u;
            }
            return s;
        };
        const GLuint v = one(GL_VERTEX_SHADER, kVs), f = one(GL_FRAGMENT_SHADER, kFs);
        GLint linked = 0;
        if (v != 0 && f != 0) {
            g_snapfade_prog = glCreateProgram();
            glAttachShader(g_snapfade_prog, v);
            glAttachShader(g_snapfade_prog, f);
            glLinkProgram(g_snapfade_prog);
            glGetProgramiv(g_snapfade_prog, GL_LINK_STATUS, &linked);
        }
        if (v != 0) glDeleteShader(v);
        if (f != 0) glDeleteShader(f);
        if (!linked) {
            if (g_snapfade_prog != 0) glDeleteProgram(g_snapfade_prog);
            g_snapfade_prog = 0;
            g_snapfade_failed = true;
            LOGW("vr: the pause snapshot's fading edges could not be built: it stays opaque (0.6.8's way)");
            return false;
        }
        glGenVertexArrays(1, &g_snapfade_vao);
    }
    if (g_blit_fbo == 0) glGenFramebuffers(1, &g_blit_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g_blit_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ONE, GL_ZERO);  // rgb *= f, a = f
    glUseProgram(g_snapfade_prog);
    glBindVertexArray(g_snapfade_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    return true;
}

// 0.6.5 the Camera's photo: `crop` of `fbo` (720 x 1280, the top row first) to PhoneUi.photo, which saves it.
std::vector<std::uint8_t> g_photo_java;
jobject g_photo_buffer = nullptr;
void phone_photo(JNIEnv* env, GLuint fbo, const PhoneCrop& crop, bool selfie) {
    if (g_phone_broken || g_phone_cls == nullptr || g_ph_photo == nullptr) return;
    if (g_photo_buffer == nullptr) {
        g_photo_buffer = direct_buffer(env, g_photo_java, static_cast<size_t>(kPhonePhotoW) * kPhonePhotoH * 4);
        if (g_photo_buffer == nullptr) {
            g_phone_photo_fails++;
            LOGE("vr: no buffer for the phone's photos");
            return;
        }
    }
    if (!g_phone_gl.read_photo(fbo, crop, false, false, g_photo_java)) {
        g_phone_photo_fails++;
        TVR_LOG_LIMITED(10, kWarn, "vr: the phone's photo could not be read (%d x %d at %d, %d)", crop.w, crop.h, crop.x,
                        crop.y);
        return;
    }
    env->CallStaticVoidMethod(g_phone_cls, g_ph_photo, g_photo_buffer, static_cast<jint>(kPhonePhotoW),
                              static_cast<jint>(kPhonePhotoH), static_cast<jboolean>(selfie));
    if (!java_ok(env, "the phone's photo", g_phone_broken)) return;
    g_phone_photos++;
    if (selfie) g_selfie_photos++;
    trophies::photo();  // 1.0.1 (item 102): "Take 20 pictures" counts it
    LOGI("vr: a photo with the phone's %s (%d x %d of the picture)", selfie ? "selfie lens" : "back lens", crop.w, crop.h);
}

// 0.6.5 a frame from the selfie lens can be drawn now: first person in play, the eyes' own frames, 3D working.
bool selfie_possible() {
    return g_first_person && g_own_yaw_set && !g_cine_3d && !g_at_game_cam && g_settings.eye_test == 0 &&
           !glx::stereo_disabled();
}

// The left eye's picture kept (this frame's, as the eyes show it) for the selfie frame that follows.
bool selfie_keep_left() {
    const GLuint left = glx::target_framebuffer(glx::kLeft);
    const int w = glx::target_width(glx::kLeft), h = glx::target_height(glx::kLeft);
    if (left == 0 || w <= 0 || h <= 0) return false;
    if (g_selfie_keep_tex == 0 || w != g_selfie_keep_w || h != g_selfie_keep_h) {
        if (g_selfie_keep_tex != 0) glDeleteTextures(1, &g_selfie_keep_tex);
        if (g_selfie_keep_fbo == 0) glGenFramebuffers(1, &g_selfie_keep_fbo);
        glGenTextures(1, &g_selfie_keep_tex);
        glBindTexture(GL_TEXTURE_2D, g_selfie_keep_tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_selfie_keep_fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_selfie_keep_tex, 0);
        g_selfie_keep_w = w;
        g_selfie_keep_h = h;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, left);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_selfie_keep_fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return glGetError() == GL_NO_ERROR;
}

// After a selfie frame: the lens's picture (its middle 9:16) to the phone's glass and, for the shutter, a photo; then the
// left eye's picture put back (the eyes show the last frame's again: glx::hold_eyes kept the right one).
void selfie_frame_end(JNIEnv* env) {
    const GLuint left = glx::target_framebuffer(glx::kLeft);
    const int w = glx::target_width(glx::kLeft), h = glx::target_height(glx::kLeft);
    if (left == 0) return;
    const PhoneCrop crop = phone_middle_crop(w, h);
    if (glx::eyes_held() && g_selfie_seed) {
        // 0.6.9 (selfie_live) a seed: its whole picture (the world behind him, wide) the backdrop, its camera with it (a
        // shutter pressed meanwhile waits for its own frame)
        if (g_seed_k_new_ok && g_phone_gl.set_backdrop(left, w, h)) {
            std::copy(g_seed_k_new, g_seed_k_new + 9, g_back_k);
            std::copy(g_seed_at_new, g_seed_at_new + 3, g_back_at);
            g_back_k_ok = true;
            g_back_fresh = true;
            g_selfie_stale = false;
            g_selfie_seeds++;
        }
    } else {
        if (glx::eyes_held()) {
            if (g_phone_gl.set_camera(left, crop)) g_selfie_frames++;
            if (g_phone_shot) phone_photo(env, left, crop, true);
        }
        g_phone_shot = false;
    }
    g_seed_k_new_ok = false;
    if (g_selfie_keep_fbo != 0 && g_selfie_keep_w > 0 && g_selfie_keep_h > 0) {
        // (0.6.7 res42: kept at another size, the Resolution changed between: scaled to it, never the lens's view left)
        const bool same = w == g_selfie_keep_w && h == g_selfie_keep_h;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g_selfie_keep_fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, left);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glBlitFramebuffer(0, 0, g_selfie_keep_w, g_selfie_keep_h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, same ? GL_NEAREST : GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

// 0.6.9 (selfie_live) the live way may run now: the option on, the layer's lens picture and the phone's shader working, not
// in 0.6.8's way for a while (the lens's picture did not come)
bool selfie_live_way(double now) {
    return g_settings.selfie_live && !glx::lens_picture().failed && g_phone_gl.usable() && g_phone_gl.compose_usable() &&
           now >= g_selfie_old_until;
}

// 0.6.9 (selfie_live) after an eyes' frame the lens was live in: its picture (his draws, drawn by the layer after the right
// eye's) over the backdrop into the Camera's picture. 30 frames running with none: 0.6.8's way for 3 s (then tried again;
// 30 s after three in a row with no picture between).
void selfie_live_end(double now) {
    if (!g_selfie_live) return;
    const glx::LensPicture pic = glx::lens_picture();
    const bool shown = pic.made && g_phone_gl.compose_selfie(pic.color, pic.depth, pic.w, pic.h, pic.clear_depth,
                                                             g_selfie_h, g_eyes_frame.flip_x, g_eyes_frame.flip_y);
    if (shown) {
        g_selfie_live_frames++;
        g_selfie_misses = g_selfie_misses_streak = 0;
        g_selfie_at = now;
        if (!g_selfie_live_told) {
            g_selfie_live_told = true;
            LOGI("vr: 0.6.9 the selfie lens LIVE (option selfie_live on): %d of his draws and %d of his mask's pieces drawn "
                 "into its own picture after the eyes' (%d x %d), over the world behind him (%s)", pic.draws, pic.pieces,
                 pic.w, pic.h, g_phone_gl.has_backdrop() ? "a seed taken" : "no seed yet: a plain sky colour");
        }
        return;
    }
    if (pic.failed || !g_phone_gl.compose_usable()) {
        if (!g_selfie_fail_told) {
            g_selfie_fail_told = true;
            LOGW("vr: 0.6.9 the live selfie cannot run (%s): the selfie lens as in 0.6.8 from now on",
                 pic.failed ? "the layer's lens picture failed" : "its shader failed");
        }
        return;
    }
    if (++g_selfie_misses >= 30) {
        g_selfie_misses = 0;
        const double wait = ++g_selfie_misses_streak >= 3 ? 30.0 : 3.0;  // (three in a row with none between: 30 s)
        g_selfie_old_until = now + wait;
        g_selfie_fallbacks++;
        LOGI("vr: 0.6.9 the live selfie: no picture of him in 30 frames (the layer kept %ld of his draws, %ld could not be "
             "kept, %ld lens frames made): 0.6.8's way for %.0f s", pic.kept, pic.skipped, pic.frames, wait);
    }
}

// The phone in his hand this frame (after the eyes' pictures): the next frame drawn from the selfie lens? The shutter
// at once; the viewfinder at most every quarter second while he and his head stay still.
void selfie_schedule(const quest::FrameInfo& fi, const Pose& phone_at, const PhoneSpec& spec, double now) {
    static Pose s_head;
    static bool s_known = false;
    const Vec3 moved = fi.head.position - s_head.position;
    const Quat turn = fi.head.orientation * quest::conjugate(s_head.orientation);
    const float turned = 2.0f * std::acos(std::clamp(std::fabs(turn.w), 0.0f, 1.0f));
    const bool head_still = s_known && quest::length(moved) < 0.004f && turned < 0.012f;  // (0.3 m/s, 50 deg/s at 72 Hz)
    s_head = fi.head;
    s_known = true;
    g_selfie_next = false;
    g_selfie_seed_next = false;
    if (!g_phone_camera || !g_phone_selfie || g_phone_state != kPhoneUi) {
        g_back_fresh = false;  // (0.6.9 selfie_live: the next opening seeds at once)
        return;
    }
    if (!selfie_possible()) {
        g_phone_shot = false;  // (the Camera says why: phone_screen_frame)
        return;
    }
    const bool still = head_still && g_body_state == kMoveStanding && g_body_hspeed < 0.3f;
    // 0.6.9 (selfie_live): live, a held frame only for the shutter (0.6.8's whole frame: the photo) and the backdrop's seeds
    // (when the lens opens, still or not; then while he stands still every 3 s, or after 1 s once it is stale); at most one
    // seed a second
    if (selfie_live_way(now)) {
        const double since = now - g_seed_asked;
        const bool seed = !g_phone_shot && since >= 1.0 &&
                          (!g_back_fresh || (still && (since >= 3.0 || g_selfie_stale)));
        if (!(g_phone_shot || seed) || !selfie_keep_left()) return;
        g_selfie_next = true;
        g_selfie_seed_next = seed;
        if (seed) g_seed_asked = now;
        g_selfie_lens = phone_front_lens(phone_at, spec);
        return;
    }
    const bool due = g_phone_shot || (still && now - g_selfie_at >= 0.25);
    if (!due || !selfie_keep_left()) return;
    g_selfie_next = true;
    g_selfie_at = now;
    g_selfie_lens = phone_front_lens(phone_at, spec);
}

// Each 3D frame: the eyes' pictures kept small (half the game's size), for the world behind the phone.
// The views the eyes' targets were drawn from: the headset turns each picture to its eye from it, the webs and the hands'
// touch read the pictures by it (a frame the game drew nothing: the last frame's, kept). 0.6.4, the game's frustum
// (corr_from_camera): each eye's place, the camera's turn, the camera's own field of view; Eye test 4 the eyes' centre.
void eyes_drawn_views(const quest::FrameInfo& fi, const glx::Camera& cam) {
    const EyesFrame& ef = g_eyes_frame;
    const bool game_frustum = ef.owned && (ef.way == kWayGameFrustum || ef.way == kWayGameOwn) && ef.fov[1] > ef.fov[0] &&
                              ef.fov[2] > ef.fov[3];
    for (int e = 0; e < 2; e++) {
        const int as = g_settings.eye_test == 1 || g_settings.eye_test == 2 ? 0 : g_settings.eye_test == 3 ? 1 : e;
        if (game_frustum) {
            // the camera's turn in tracking's space: the eye's own less its turn against the camera
            Quat q = fi.eye[as].orientation * quest::conjugate(ef.to_cam[as]);
            const float ql = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
            if (ql > 1e-6f && std::isfinite(ql)) q = Quat{q.x / ql, q.y / ql, q.z / ql, q.w / ql};
            const bool centre = ef.way == kWayGameOwn || ef.mono;  // (drawn from the camera itself)
            const Vec3 at = centre ? (fi.eye[0].position + fi.eye[1].position) * 0.5f : fi.eye[as].position;
            g_drawn_pose[e] = Pose{at, q};
            std::copy(ef.fov, ef.fov + 4, g_drawn_fov[e]);
            g_drawn_dots[e][0] = 0;
            g_drawn_dots[e][1] = glx::target_width(glx::kLeft);
            if (ef.part) {  // 0.6.5: the eye's columns of it, and the field of view they cover
                // (0.6.9 R3: each eye its own frustum: its columns of the one frustum's picture, `crop` wide, are the
                // whole of the scene's pictures now)
                const float sw = static_cast<float>(ef.crop > 0 ? ef.crop : g_drawn_dots[e][1]);
                const float l = std::tan(ef.fov[0]), r = std::tan(ef.fov[1]);
                for (int k = 0; k < 2; k++) {
                    if (ef.crop == 0) g_drawn_dots[e][k] = ef.dots[e][k];
                    g_drawn_fov[e][k] = std::atan(l + (r - l) * static_cast<float>(ef.dots[e][k]) / sw);
                }
            }
            continue;
        }
        g_drawn_dots[e][0] = 0;
        g_drawn_dots[e][1] = glx::target_width(glx::kLeft);
        g_drawn_pose[e] = fi.eye[as];
        std::copy(fi.fov[as], fi.fov[as] + 4, g_drawn_fov[e]);
        if (g_settings.eye_test == 4 && cam.valid) {  // the game's own picture: its own field of view
            const float ax = std::atan(1.0f / std::max(0.05f, std::fabs(cam.projection.at(0, 0))));
            const float ay = std::atan(1.0f / std::max(0.05f, std::fabs(cam.projection.at(1, 1))));
            g_drawn_pose[e] = fi.head;
            g_drawn_fov[e][0] = -ax, g_drawn_fov[e][1] = ax, g_drawn_fov[e][2] = ay, g_drawn_fov[e][3] = -ay;
        }
    }
    for (int e = 0; e < 2; e++) g_drawn_turn[e] = quest::conjugate(fi.eye[e].orientation) * g_drawn_pose[e].orientation;
    g_drawn_valid = true;
}

// 0.6.4: the eyes over 10 s, the proof of the way they are drawn (see vr/eye_frustum.h): frames of each way, the camera
// draws given an eye's matrix, the draws on the scene's screen-sized pictures left as the game drew them (its passes,
// and with depth on: anything it placed by the screen), the pictures' field of view and how far apart they were drawn.
void eyes_count(const glx::FrameResult& res) {
    const EyesFrame& ef = g_eyes_frame;
    g_eyes_frames[std::clamp(ef.way, 0, 3)]++;
    if (ef.mono) g_eyes_mono++;
    if (ef.way == kWayGameFrustum && ef.part) (ef.crop > 0 ? g_eyes_cropped : g_eyes_columns)++;  // (0.6.10 vis67)
    g_eyes_drawn++;
    g_eyes_corrected += res.corrected_draws;
    g_eyes_plain += res.plain_draws;
    g_eyes_plain_depth += res.plain_depth_draws;
    g_eyes_own_rewrites += res.own_rewrites;
    g_eyes_early += res.early_draws;
    g_eyes_cameras = std::max(g_eyes_cameras, res.cameras);
    g_eyes_fov_h = (g_drawn_fov[0][1] - g_drawn_fov[0][0]) * 180.0f / quest::kPi;
    g_eyes_fov_v = (g_drawn_fov[0][2] - g_drawn_fov[0][3]) * 180.0f / quest::kPi;
}
void eyes_report() {
    if (g_eyes_drawn <= 0) return;
    const double n = static_cast<double>(g_eyes_drawn);
    // (0.6.10 vis67: the owner's 0.6.9 log said "0 each eye's own frustum" beside "EACH EYE ITS OWN FRUSTUM": the first is
    // 0.6.3's way (each eye's own turn), the second the option eye_frustum, counted inside the game's frustum's frames now)
    LOGI("vr: the eyes over 10 s (eye test %d): %ld frames the game's own frustum from each eye's place (%ld of them with "
         "no offset: the projection's y sign not known yet; %ld of them each eye drawing only its own columns of it, its "
         "own off-axis frustum: option eye_frustum; %ld handed columns of the one picture; the rest each eye the whole "
         "picture), %ld each eye's own frustum and turn (0.6.3's way: a camera the hook left as the "
         "game had it, or eye test 5), %ld the game's own picture, %ld other; a frame: %.0f camera draws given the eye's "
         "matrix, %.1f on the scene's pictures left as the game drew them (%.1f of them with depth on); the pictures "
         "%.0f x %.0f deg, drawn %.2f cm either side of the eyes' centre; the game wrote over the eyes' own matrix "
         "%.1f times a frame (set again each time); %.1f draws a frame came before its camera was seen (their matrices: "
         "the planned camera's in %ld frames, %ld of them a new plan; last frame's camera in %ld, the plan %s), %d "
         "cameras in a frame at most",
         g_settings.eye_test, g_eyes_frames[kWayGameFrustum], g_eyes_mono, g_eyes_cropped, g_eyes_columns,
         g_eyes_frames[kWayEyeFrustum],
         g_eyes_frames[kWayGameOwn], g_eyes_frames[kWayNone], g_eyes_corrected / n, g_eyes_plain / n,
         g_eyes_plain_depth / n, g_eyes_fov_h, g_eyes_fov_v, g_eyes_frame.offset_cm, g_eyes_own_rewrites / n,
         g_eyes_early / n, g_early_ways[1] + g_early_ways[2], g_early_ways[2], g_early_ways[0],
         g_early_lens.proven ? "proven: the engine's camera is as planned" : "NOT proven by the last camera",
         g_eyes_cameras);
    g_eyes_early = g_eyes_cameras = 0;
    g_early_ways[0] = g_early_ways[1] = g_early_ways[2] = 0;
    for (long& v : g_eyes_frames) v = 0;
    g_eyes_mono = g_eyes_corrected = g_eyes_plain = g_eyes_plain_depth = g_eyes_drawn = g_eyes_own_rewrites = 0;
    g_eyes_cropped = g_eyes_columns = 0;
}

// 0.6.6: what the watch over the eyes' pictures has proven, kept for this version.
std::string eye_guard_file() { return g_settings.data_folder + "/vr_eye_guard.txt"; }
void eye_guard_load() {
    FILE* f = std::fopen(eye_guard_file().c_str(), "r");
    if (f == nullptr) return;
    char version[32] = {};
    int level = 0;
    const bool ok = std::fscanf(f, "%31s %d", version, &level) == 2 && std::strcmp(version, TASM2VR_VERSION) == 0;
    std::fclose(f);
    if (!ok || level <= 0) return;
    g_eye_guard.level = g_eye_guard.kept = std::min(level, EyeGuard::kLevels);
    LOGW("vr: the eyes' pictures were black the newer way on this headset: drawn the older way from the start (level %d)",
         g_eye_guard.kept);
}
void eye_guard_save() {
    FILE* f = std::fopen(eye_guard_file().c_str(), "w");
    if (f == nullptr) return;
    std::fprintf(f, "%s %d\n", TASM2VR_VERSION, g_eye_guard.kept);
    std::fclose(f);
}

// 0.6.6 (the owner's 0.6.5: a black world in both eyes, nothing in the log said so): how much of each eye's picture is
// drawn as it is handed to the headset (before the port's own webs, phone and fades are drawn on it): the dots of a 64 x
// 64 grid of it that are not black, read back without waiting (gl_layer.h dots_begin: a copy and a read into a buffer, a
// fence; the counts a frame or two later), once a second, told every 10 s, and watched (vr/eye_guard.h). `tex`: the eyes'
// images this frame, w x h each; `draws`: the game's camera draws in this frame (0: it drew none).
// 0.6.10 (vis67): the counts' pace: four a second with the calm place under the game's black pictures (option dark_stage:
// a black picture found within half a second, wherever it comes), else the watch's (four a second in doubt, else one).
// The watch is given only the counts begun at its own pace (g_dots_guard), so it judges as it did before.
double g_guard_next = 0;
bool g_dots_guard = false;  // the count under way was begun at the watch's pace
double dots_every() {
    return g_settings.dark_stage && g_headset->backdrop_ready() ? std::min(g_eye_guard.count_every(), DarkCover::kEvery)
                                                                : g_eye_guard.count_every();
}
// 1.0.1 (vr/white_triangle.h; the owner's white triangle): while he looks up in play, what small thing goes along with him
TriangleWatch g_triangle;
void white_triangle(bool play, Quat head, double now) {
    const Vec3 ahead = quest::rotate(head, Vec3{0, 0, -1});
    const float pitch = std::asin(std::clamp(ahead.y, -1.0f, 1.0f)) * 57.29578f;
    const glx::SmallDraws& s = glx::small_draws();
    bool first = false;
    const std::vector<glx::SmallDraw> tell = g_triangle.judge(s, first);
    if (!tell.empty()) {
        LOGI("vr: 1.0.1 the white triangle: %s (frame %ld, looking up %.0f deg, yaw %.0f; look %d of %d at most; the camera's "
             "%d draws: %d small ones read, %d not read, %d drawn by bones): %d",
             first ? "the small things before the eyes, above the gaze, the nearest first"
                   : "A SMALL THING THAT GOES ALONG WITH HIM", s.frame, static_cast<double>(pitch),
             static_cast<double>(quest::tracking_yaw(head) * 57.29578f), g_triangle.asked, TriangleWatch::kAsks, s.draws, s.read,
             s.unread, s.skinned, static_cast<int>(tell.size()));
        int n = 0;
        for (const glx::SmallDraw& d : tell) {
            if (++n > 8) break;
            LOGI("vr: 1.0.1 the white triangle: %d: program %u, %d of mode 0x%x (draw %d), %.0f units ahead, %.1f across, %.0f "
                 "from his head joint, in the view %.2f %.2f (%.3f x %.3f), in the world %.0f %.0f %.0f; textures %u %dx%d, %u "
                 "%dx%d, %u %dx%d;%s%s blend %d (0x%x 0x%x), depth test %d (0x%x) write %d, cull %d, framebuffer %u", n, d.program,
                 d.count, d.mode, d.order, static_cast<double>(d.ahead), static_cast<double>(d.size), static_cast<double>(d.head),
                 static_cast<double>(d.x), static_cast<double>(d.y), static_cast<double>(d.wide), static_cast<double>(d.high),
                 static_cast<double>(d.at[0]), static_cast<double>(d.at[1]), static_cast<double>(d.at[2]), d.tex[0], d.tex_w[0],
                 d.tex_h[0], d.tex[1], d.tex_w[1], d.tex_h[1], d.tex[2], d.tex_w[2], d.tex_h[2],
                 d.reflective ? " reflective (as his lenses);" : "", d.outline ? " an outline;" : "", d.blend ? 1 : 0, d.src, d.dst,
                 d.depth_test ? 1 : 0, d.depth_func, d.depth_write ? 1 : 0, d.cull ? 1 : 0, d.framebuffer);
        }
    }
    if (g_triangle.ask(play, pitch, now)) glx::small_draws_next();
}

void eyes_dots(const unsigned tex[2], const int w[2], const int h[2], int draws, double now) {
    glx::DotCount c[2];
    if (glx::dots_ready(c)) {
        const bool black = c[0].lit * 100 < c[0].total || c[1].lit * 100 < c[1].total;
        if (now - g_dots_told >= 10.0 || (black && g_dots_scene && g_eye_guard.black_run == 0 && now - g_dots_told >= 1.0)) {
            g_dots_told = now;
            LOGI("vr: the eyes' pictures as the headset gets them (frame %ld, %dx%d each, a %d x %d grid of each read back "
                 "without waiting): left %d of %d dots drawn (brightness %.3f), right %d (%.3f); the scene's columns %d..%d "
                 "and %d..%d, %.0f x %.0f deg, %.1f and %.1f to spare%s", g_dots_frame, g_dots_size[0], g_dots_size[1],
                 glx::kDotGrid, glx::kDotGrid, c[0].lit, c[0].total, c[0].mean, c[1].lit, c[1].mean, g_dots_cols[0][0],
                 g_dots_cols[0][1], g_dots_cols[1][0], g_dots_cols[1][1], g_eyes_fov_h, g_eyes_fov_v, g_spare.across,
                 g_spare.down, black ? ": AN EYE'S PICTURE IS BLACK" : "");
        }
        // 0.6.10 (vis67): the calm place under a black picture (vr/dark_cover.h), told as it comes and goes
        // (a count begun before the menus: not this picture; 0.6.10 rev67b: none while the calm place is not made, so the log
        // never says it was shown when it could not be)
        if (g_settings.dark_stage && g_headset->backdrop_ready() && g_dots_frame >= g_dark_from) {
            const bool assumed = g_dark.assumed;
            const DarkCover::Event dv = g_dark.count(black, now);
            if (dv == DarkCover::Event::kCovered && ++g_dark_lines <= 80) {
                LOGI("vr: the eyes' pictures are black (frame %ld: left %d of %d dots drawn, right %d; whose dark, the game's "
                     "or a way of the port's, the watch says, at level %d now): the menus' calm place shown behind them, the "
                     "picture cross-faded to it (option dark_stage)", g_dots_frame, c[0].lit, c[0].total, c[1].lit,
                     g_eye_guard.level);
            } else if (dv == DarkCover::Event::kUncovered && ++g_dark_lines <= 80) {
                LOGI("vr: the game's picture is drawn (frame %ld: left %d of %d dots, right %d) after %.2f s %s: faded in over "
                     "the calm place in %.1f s (option dark_stage)", g_dots_frame, c[0].lit, c[0].total, c[1].lit,
                     now - g_dark.since, assumed ? "of the calm place as 3D began (not counted yet)" : "of black",
                     static_cast<double>(DarkCover::kFade));
            }
        }
        const int was = g_eye_guard.level;
        // (0.6.10 vis67: a count begun only for the calm place's pace not given to the watch: its pace as before)
        const EyeGuard::Event ev = g_dots_guard ? g_eye_guard.count(black, g_dots_scene, now) : EyeGuard::Event::kNone;
        if (ev != EyeGuard::Event::kNone) {
            LOGW("vr: the watch over the eyes' pictures: %s (level %d)",
                 ev == EyeGuard::Event::kTrying  ? "black for a second while the game draws its scene: an older way tried"
                 : ev == EyeGuard::Event::kFixed ? "black the newer way, drawn the older way, twice: the older way stays"
                 : ev == EyeGuard::Event::kChance ? "dark or drawn whatever the way: a dark moment of the game's"
                                                  : "black either way: not the port's newer ways (a dark scene?)",
                 g_eye_guard.level);
            if (ev == EyeGuard::Event::kFixed) {
                eye_guard_save();
                // (1.0.1 item 59 E: never quietly: this version draws the older way from now on)
                g_menu.tell("The picture was black in this headset with the newer way of drawing, so the older way is used from "
                            "now on. It is tried again after the next update.");
            }
        }
        if (g_eye_guard.level != was) g_eye_guard_since = g_frames, glx::set_plain_way(g_eye_guard.level >= 2);
        if (g_dots_guard) g_guard_next = std::min(g_guard_next, now + g_eye_guard.count_every());
        g_dots_next = std::min(g_dots_next, now + dots_every());
        if (g_res_changed_frame >= 0 && g_dots_frame > g_res_changed_frame) {
            // 0.6.7 (res42): the first count after a live change of the Resolution: each eye drawn at the new size
            LOGI("vr: after the Resolution's change %d%% -> %d%% (each eye's picture %dx%d -> %dx%d): frame %ld, %dx%d each, "
                 "left %d of %d dots drawn, right %d%s", g_res_changed[0][0], g_res_changed[1][0], g_res_changed[0][1],
                 g_res_changed[0][2], g_res_changed[1][1], g_res_changed[1][2], g_dots_frame, g_dots_size[0], g_dots_size[1],
                 c[0].lit, c[0].total, c[1].lit, black ? ": AN EYE'S PICTURE IS BLACK" : ": both eyes drawn");
            g_res_changed_frame = -1;
            // (the change made and its first frame counted: the Resolution before it is no longer kept, vr/resolution_start.h)
            resolution_note_forget(resolution_note_path(g_settings.data_folder));
        }
    }
    // (a count only of a frame the game drew, some frames after the way was changed)
    if (draws < 0 || now < g_dots_next || g_frames < g_eye_guard_since + 4 || w[0] != w[1] || h[0] != h[1] ||
        !glx::dots_begin(tex, w[0], h[0])) {
        return;
    }
    g_dots_next = now + dots_every();
    g_dots_guard = now >= g_guard_next;
    if (g_dots_guard) g_guard_next = now + g_eye_guard.count_every();
    g_dots_frame = g_frames;
    g_dots_scene = draws >= 30;
    g_dots_size[0] = w[0], g_dots_size[1] = h[0];
    for (int e = 0; e < 2; e++) g_dots_cols[e][0] = g_drawn_dots[e][0], g_dots_cols[e][1] = g_drawn_dots[e][1];
}

// An eye's picture for the headset (or the snapshot): its columns of target `src`'s (g_drawn_dots), dot for dot where the
// sizes are the same.
void blit_eye(int src, int e, GLuint dst_tex, int dw, int dh) {
    const GLuint from = glx::target_framebuffer(src == 0 ? glx::kLeft : glx::kRight);
    const int sw = glx::target_width(glx::kLeft), sh = glx::target_height(glx::kLeft);
    int x0 = g_drawn_dots[e][0], x1 = g_drawn_dots[e][1];
    if (!g_drawn_valid || x1 <= x0 || x1 > sw) x0 = 0, x1 = sw;
    blit_to(from, x0, x1, sh, dst_tex, dw, dh);
}

void keep_snapshot(const quest::FrameInfo& fi) {
    const int gw = std::max(2, g_drawn_valid ? g_drawn_dots[0][1] - g_drawn_dots[0][0] : glx::target_width(glx::kLeft));
    const int gh = glx::target_height(glx::kLeft);
    const int w = std::max(2, gw / 2), h = std::max(2, gh / 2);
    if (w != g_snap_w || h != g_snap_h) {
        for (int e = 0; e < 2; e++) {
            if (g_snap_tex[e] != 0) {
                glDeleteTextures(1, &g_snap_tex[e]);
                glDeleteFramebuffers(1, &g_snap_fbo[e]);
            }
            glGenTextures(1, &g_snap_tex[e]);
            glBindTexture(GL_TEXTURE_2D, g_snap_tex[e]);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
            glGenFramebuffers(1, &g_snap_fbo[e]);
            glBindFramebuffer(GL_FRAMEBUFFER, g_snap_fbo[e]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_snap_tex[e], 0);
        }
        g_snap_w = w;
        g_snap_h = h;
        g_snap_valid = false;
    }
    for (int e = 0; e < 2; e++) {
        blit_eye(e, e, g_snap_tex[e], w, h);
        g_snap_pose[e] = g_drawn_valid ? g_drawn_pose[e] : fi.eye[e];  // (0.6.4: the view it was drawn from)
        std::copy(g_drawn_valid ? g_drawn_fov[e] : fi.fov[e], (g_drawn_valid ? g_drawn_fov[e] : fi.fov[e]) + 4,
                  g_snap_fov[e]);
    }
    g_snap_valid = true;
    g_snap_serial++;
}

// 0.6.5 the eyes' fields of view, kept from run to run (data folder, vr_eyes.txt: eight angles).
void load_eye_fov() {
    FILE* f = std::fopen((g_settings.data_folder + "/vr_eyes.txt").c_str(), "r");
    if (f == nullptr) return;
    float v[8] = {};
    int n = 0;
    while (n < 8 && std::fscanf(f, "%f", &v[n]) == 1) n++;
    std::fclose(f);
    bool ok = n == 8;
    for (int e = 0; e < 2 && ok; e++) {
        ok = v[4 * e] < -0.2f && v[4 * e] > -1.4f && v[4 * e + 1] > 0.2f && v[4 * e + 1] < 1.4f && v[4 * e + 2] > 0.2f &&
             v[4 * e + 2] < 1.4f && v[4 * e + 3] < -0.2f && v[4 * e + 3] > -1.4f;
    }
    if (ok) std::copy(v, v + 8, &g_sized_fov[0][0]);
}
void keep_eye_fov(const quest::FrameInfo& fi) {  // once a run, when the headset's are not the ones the sizes are made from
    if (g_fov_kept || !(fi.fov[0][1] > fi.fov[0][0])) return;
    g_fov_kept = true;
    float off = 0;
    for (int e = 0; e < 2; e++) {
        for (int k = 0; k < 4; k++) off = std::max(off, std::fabs(fi.fov[e][k] - g_sized_fov[e][k]));
    }
    LOGI("vr: the eyes' fields of view (left right up down, degrees): %.1f %.1f %.1f %.1f, %.1f %.1f %.1f %.1f%s",
         fi.fov[0][0] * 57.29578f, fi.fov[0][1] * 57.29578f, fi.fov[0][2] * 57.29578f, fi.fov[0][3] * 57.29578f,
         fi.fov[1][0] * 57.29578f, fi.fov[1][1] * 57.29578f, fi.fov[1][2] * 57.29578f, fi.fov[1][3] * 57.29578f,
         off > 0.002f ? ": not the ones the pictures were sized for, kept for the next start" : "");
    if (off <= 0.002f) return;
    FILE* f = std::fopen((g_settings.data_folder + "/vr_eyes.txt").c_str(), "w");
    if (f == nullptr) return;
    for (int e = 0; e < 2; e++) {
        for (int k = 0; k < 4; k++) std::fprintf(f, "%.5f ", fi.fov[e][k]);
    }
    std::fclose(f);
}
// 0.6.7: the scene's pictures for the eyes' pictures as they are now (gl/scene_size.h), told to the GL layer: at the start,
// and again when the Resolution changes in the headset's VR menu (between frames: the layer makes its surfaces again).
// False: the layer refused (in a frame, off its thread).
// 0.6.9 (multiview R3): each eye its own frustum is wanted (the option on, the eye guard not keeping an older way)
bool crop_wanted() { return g_settings.eye_frustum && g_eye_guard.kept == 0; }
bool size_scene() {
    int eye_w = 0, eye_h = 0, hand = 0;
    g_headset->target_size(quest::kTargetLeftEye, eye_w, eye_h);
    // 1.0.1 (item 54, option edge_margin): Auto: sized from the tight view's 4.5 degrees (never scaled there); 6 degrees:
    // exactly 1.0.0's size
    const bool tight = g_settings.edge_margin == 1;
    glx::SceneSize px = glx::eyes_scene_size(eye_w, eye_h, std::min(1.0, g_settings.resolution / 100.0), g_sized_fov, hand,
                                             tight ? glx::kSpareTight : glx::kSpareStill);
    g_scene_tight = tight && px.w > 0;
    if (px.w <= 0) {  // (no fields of view to go by: 0.6.4's size, the whole of it each eye's)
        px = glx::scene_size(glx::game_height() * g_settings.resolution / 100, eye_w, eye_h);
        hand = 0;
    }
    // 0.6.9 (multiview R3, option eye_frustum): the scene's pictures only as wide as the columns an eye is handed, each eye
    // drawn with its own frustum (corr_from_camera); px stays the one frustum's size (what the columns are counted in)
    const bool crop = crop_wanted() && hand > 0 && hand < px.w;
    if (!glx::set_scene_size(crop ? hand : px.w, px.h)) return false;
    g_scene_px = px;
    g_hand_w = hand;
    g_crop_sized = crop;
    return true;
}

// 0.6.9 (multiview R3): the option between two frames (a live change, the eye guard keeping an older way: 0.6.8's way
// exactly then): the scene's pictures made again at the width it asks for, the eyes' targets holding their last pictures
// (the columns each eye is handed of them scaled with them, as for a Resolution change). Refused (the layer: in a frame,
// no memory): tried again a few times, then left as it is for the run.
void apply_eye_frustum(double now) {
    static int s_fails = 0;
    static double s_next = 0;
    const bool want = crop_wanted() && g_hand_w > 0 && g_hand_w < g_scene_px.w;
    if (want == g_crop_sized || g_headset == nullptr || g_scene_px.w <= 0 || g_selfie_next || g_res_want > 0 ||
        s_fails >= 3 || now < s_next) {
        return;
    }
    const int was_w = scene_real_w();
    const double t0 = now_seconds();
    if (!size_scene()) {
        s_fails++;
        s_next = now + 2.0;
        LOGW("vr: each eye its own frustum %s could not be made now (the GL layer refused: in a frame, or no memory)%s",
             want ? "on" : "off", s_fails >= 3 ? ": left as it is for this run" : ": tried again in 2 s");
        return;
    }
    const int now_w = scene_real_w();
    if (was_w > 0 && now_w > 0) {
        for (int e = 0; e < 2; e++) {
            for (int k = 0; k < 2; k++) {
                const long x = std::lround(static_cast<double>(g_drawn_dots[e][k]) * now_w / was_w);
                g_drawn_dots[e][k] = static_cast<int>(std::clamp(x, 0L, static_cast<long>(now_w)));
            }
        }
    }
    g_warp.none();  // (the motion from the last frame's pictures says nothing about these)
    g_crop_told = false;
    LOGI("vr: each eye its own frustum (option eye_frustum) %s between two frames (%.1f ms): the scene's pictures %dx%d -> "
         "%dx%d%s", g_crop_sized ? "ON" : "OFF", (now_seconds() - t0) * 1000.0, was_w, g_scene_px.h, now_w,
         g_scene_px.h,
         g_crop_sized ? " (only the columns an eye is handed: each eye drawn with its own off-axis frustum)"
         : !g_settings.eye_frustum ? " (0.6.8's way: one frustum for both eyes, the option off)"
                                   : " (0.6.8's way: the eye guard keeps the whole picture)");
}

// 0.6.7: the whole way from the game's drawing to the headset in one line (at the start, and each time the Resolution
// changes): what is drawn, what each eye is handed of it and whether dot for dot, how sharp that is in the middle of the
// view, the sharpening. The owner's log then proves what the headset was given.
void log_picture_way(const char* when) {
    int eye_w = 0, eye_h = 0, rec_w = 0, rec_h = 0, max_w = 0, max_h = 0;
    g_headset->target_size(quest::kTargetLeftEye, eye_w, eye_h);
    g_headset->eye_limits(rec_w, rec_h, max_w, max_h);
    const int hand = g_hand_w > 0 ? g_hand_w : g_scene_px.w;
    const bool dot = hand == eye_w && g_scene_px.h == eye_h;
    const glx::PictureChain pc = glx::picture_chain(rec_w, rec_h, max_w, max_h, g_settings.resolution, g_sized_fov,
                                                    g_scene_tight ? glx::kSpareTight : glx::kSpareStill);  // (1.0.1)
    const bool same = pc.ok && pc.scene_w == g_scene_px.w && pc.scene_h == g_scene_px.h && pc.eye_w == eye_w;
    // (0.6.7, the owner's up to 200%: over the most the headset takes, the eyes' pictures are made at its most)
    const int ask_w = rec_w * std::max(100, g_settings.resolution) / 100, ask_h = rec_h * std::max(100, g_settings.resolution) / 100;
    char most[160] = "";
    if (rec_w > 0 && (eye_w + 2 < ask_w || eye_h + 2 < ask_h)) {
        std::snprintf(most, sizeof most, " - the Resolution asks %dx%d, OVER the most the headset takes: made at its most",
                      ask_w & ~1, ask_h & ~1);
    }
    LOGI("vr: the picture's way (%s): Resolution %d%%; the game's screen %dx%d drawn as the scene's pictures of %dx%d for each "
         "eye (its anti-aliasing and full-screen passes at that size too); %d x %d of them handed to each eye's picture of "
         "%dx%d (the headset recommends %dx%d, takes at most %dx%d%s), %s; %.1f dots a degree in the middle while the head is "
         "still, %.1f while it turns (an eye's own frustum would give %.1f); sharpening %s; the GPU's time at this size: "
         "the next [vr-perf] lines (a frame's budget there: the period)",
         when, g_settings.resolution, glx::game_width(), glx::game_height(), g_scene_px.w, g_scene_px.h, hand, g_scene_px.h,
         eye_w, eye_h, rec_w, rec_h, max_w, max_h, most, dot ? "dot for dot (nothing scaled)" : "SCALED (not dot for dot)",
         same ? pc.still_dpd : 0.0f, same ? pc.turning_dpd : 0.0f, same ? pc.own_dpd : 0.0f,
         g_settings.sharpen >= 2 ? "quality" : g_settings.sharpen == 1 ? "normal" : "OFF (Performance > Sharpening)");
}

// 0.6.8 (perf44; the owner: crisp, no grain, smooth): what the picture is made with, in one line at the start and every
// 10 s, so the headset's log proves it: the Resolution and the sizes, the scene's anti-aliasing and how (the game's
// multisampled renderbuffers resolved by its blit, which cannot be foveated), the textures' anisotropic filtering, the
// eyes' layer's filter flags as given in the last frame, the Sharpening, the foveation now.
void log_picture_now(const char* when) {
    const glx::PictureStatus ps = glx::picture_status();
    int eye_w = 0, eye_h = 0;
    if (g_headset != nullptr) g_headset->target_size(quest::kTargetLeftEye, eye_w, eye_h);
    char msaa[640], aniso[420];  // 1.0.1: and the mip bias
    if (ps.msaa_on_chip) {
        // 0.6.9 (msaa): Performance > Anti-aliasing on the chip, and Foveation on the 3D scene
        std::snprintf(msaa, sizeof msaa, "the game's %dx MSAA RESOLVED ON THE CHIP (its colour drawn straight into the "
                      "scene's texture, no colour blit: %ld left out so far); the 3D scene foveated: %s", ps.msaa_samples,
                      ps.colour_blits_saved, ps.scene_foveated != 0 ? "yes" :
                      ps.scene_fov_option ? ps.scene_fov_why : "off (Performance > Foveation on the 3D scene)");
    } else if (ps.msaa_samples > 1) {
        std::snprintf(msaa, sizeof msaa, "the game's %dx MSAA in multisampled renderbuffers, resolved by its blit (that "
                      "scene not foveated; on the chip: %s)%s", ps.msaa_samples,
                      ps.msaa_chip_option ? ps.msaa_chip_why : "off (Performance > Anti-aliasing on the chip)",
                      // 1.0.1 (pass82 A5: this line read as "no AA on the chip" while 3D play ran it through multiview)
                      glx::multiview_way_now() == 1 || glx::multiview_way_now() == 2
                          ? "; 1.0.1: in 3D play the multiview layers resolve it ON THE CHIP, foveated (the multiview line)"
                          : "");
    } else {
        // 1.0.1 (item 25, xr/fallbacks.h): no anti-aliased scene at all (the game's option, or its own lighter graphics profile
        // for this chip): Anti-aliasing on the chip has nothing to work on, and the line says so
        std::snprintf(msaa, sizeof msaa, "%s", quest::aa_none_words(g_frames > 0, ps.msaa_chip_option, ps.fov_offered).c_str());
    }
    if (ps.aniso_most < 0) {
        std::snprintf(aniso, sizeof aniso, "not offered by the driver");
    } else if (ps.aniso_now <= 1 && ps.aniso_want <= 1) {
        std::snprintf(aniso, sizeof aniso, "off (Performance > Texture sharpness)%s",
                      ps.aniso_game_sets > 0 ? "; the game set its own on some" : "");
    } else {
        std::snprintf(aniso, sizeof aniso, "%dx (at most %dx here) on %d mipmapped textures of the game's, %d of them "
                      "above 1x now%s%s", ps.aniso_now, ps.aniso_most, ps.aniso_textures, ps.aniso_on,
                      ps.aniso_want != ps.aniso_now ? " (a change due at the next frame)" : "",
                      ps.aniso_game_sets > 0 ? "; the game set its own on some" : "");
    }
    {
        // 1.0.1 (items 49, 50): Texture detail far away (the mip bias), what really runs
        const size_t used = std::strlen(aniso);
        if (ps.lod_offered < 0) {
            std::snprintf(aniso + used, sizeof aniso - used, "; texture detail far away %.2f asked: the driver offers no "
                          "GL_QCOM_texture_lod_bias (the game's own mip levels)", ps.lod_want);
        } else if (ps.lod_now == 0.0f && ps.lod_want == 0.0f) {
            std::snprintf(aniso + used, sizeof aniso - used, "; texture detail far away: the game's own (option Off)");
        } else {
            std::snprintf(aniso + used, sizeof aniso - used, "; texture detail far away: mip bias %.2f (%s) on %d textures%s",
                          ps.lod_now, g_settings.lod_bias_auto ? "Auto by headset" : "the option", ps.lod_on,
                          ps.lod_offered == 0 ? " (the driver not asked yet)" : ps.lod_want != ps.lod_now
                                                ? " (a change due at the next frame)" : "");
        }
    }
    const std::uint32_t flags = g_headset != nullptr ? g_headset->eye_layer_flags_given() : 0;
    // 0.6.9 (multiview R3): each eye its own frustum, and how many 3D frames of the last 10 s had it
    char crop[320];
    if (g_crop_sized) {
        std::snprintf(crop, sizeof crop, "EACH EYE ITS OWN FRUSTUM: the scene %dx%d, only the columns an eye is handed (the one "
                      "frustum's would be %dx%d: %.0f%% of its dots drawn); %ld 3D frames so, %ld given the whole picture "
                      "instead (not the game's camera, an eye test, the eye guard)", scene_real_w(),
                      g_scene_px.h, g_scene_px.w, g_scene_px.h,
                      g_scene_px.w > 0 ? 100.0 * scene_real_w() / g_scene_px.w : 100.0, g_crop_frames,
                      g_crop_whole);
    } else {
        std::snprintf(crop, sizeof crop, "one frustum for both eyes (0.6.8's way: %s)",
                      !g_settings.eye_frustum ? "Performance > Each eye its own frustum off"
                      : g_eye_guard.kept > 0 ? "the eye guard keeps the whole picture"
                      : g_hand_w <= 0 || g_hand_w >= g_scene_px.w ? "each eye sees all of the picture" : "not made yet");
    }
    g_crop_frames = g_crop_whole = 0;
    LOGI("vr: the picture now (%s): Resolution %d%% (the scene %dx%d for each eye, %d x %d of it handed to its picture of "
         "%dx%d; %s); anti-aliasing: %s; anisotropic filtering: %s; the eyes' layer: %s (the headset picks: %s); sharpening "
         "%s; %s",
         when, g_settings.resolution, g_scene_px.w, g_scene_px.h, g_hand_w > 0 ? g_hand_w : g_scene_px.w, g_scene_px.h,
         eye_w, eye_h, crop, msaa, aniso, g_frames > 0 ? quest::layer_flag_words(flags).c_str() : "given from the first frame",
         g_settings.layer_filter ? "on" : "off",
         g_settings.sharpen >= 2 ? "quality" : g_settings.sharpen == 1 ? "normal" : "OFF (Performance > Sharpening)",
         quest::foveation_words(g_fov_level, g_settings.foveation, g_settings.foveation_dynamic, ps.fov_offered).c_str());
}

// 1.0.1 (item 54, vr/picture_log.h): each frame: the picture chain once at the first 3D frame with a scene, and a
// "1.0.1 picture cost" line for each window of the headset's counters (every 10 s) with all the picture ran with
void picture_log_step(bool three_d) {
    if (g_headset == nullptr) return;
    int eye_w = 0, eye_h = 0;
    g_headset->target_size(quest::kTargetLeftEye, eye_w, eye_h);
    if (three_d && !g_pic_chain_told && g_scene_px.w > 0) {
        g_pic_chain_told = true;
        const glx::PictureStatus ps = glx::picture_status();
        ChainFacts c;
        c.headset = headset_name(g_settings.headset_device.c_str(), g_settings.headset_model.c_str());
        int max_w = 0, max_h = 0;
        g_headset->eye_limits(c.rec_w, c.rec_h, max_w, max_h);
        c.eye_w = eye_w;
        c.eye_h = eye_h;
        c.scene_w = g_scene_px.w;
        c.scene_h = g_scene_px.h;
        c.hand_w = g_hand_w > 0 ? g_hand_w : g_scene_px.w;
        c.resolution = g_settings.resolution;
        c.max_samples = glx::max_samples();
        c.msaa = ps.msaa_samples;
        c.fov_most = g_settings.foveation;
        c.fov_room = g_settings.fov_room && g_settings.foveation_dynamic;
        c.fov_tex = ps.fov_offered > 0;
        c.aniso = g_settings.anisotropy;
        c.aniso_most = ps.aniso_most;
        c.lod_bias = g_settings.lod_bias;
        c.lod_offered = ps.lod_offered;
        c.sharpen = g_settings.sharpen;
        c.layer_filter = g_settings.layer_filter;
        c.smoothing = g_settings.super_sampling;
        c.margin = g_spare.across;
        c.margin_auto = g_settings.edge_margin == 1;
        c.headset_words = g_headset->picture_chain_words();
        LOGI("vr: %s", picture_chain_line(c).c_str());
    }
    const quest::PerfWindow w = g_headset->perf_window();
    if (w.seq == g_pic_seq) return;
    g_pic_seq = w.seq;
    PictureNow p;
    p.resolution = g_settings.resolution;
    p.eye_w = eye_w;
    p.eye_h = eye_h;
    p.fov_now = g_fov_level < 0 ? g_settings.foveation : g_fov_level;
    p.fov_most = g_settings.foveation;
    p.fov_dynamic = g_settings.foveation_dynamic;
    p.fov_room = g_settings.fov_room && g_settings.foveation_dynamic;
    p.aniso = g_settings.anisotropy;
    p.lod_bias = g_settings.lod_bias;
    p.sharpen = g_settings.sharpen;
    p.layer_filter = g_settings.layer_filter;
    p.smoothing = g_headset->super_sampling_refused() ? 0 : g_settings.super_sampling;
    if (g_headset->super_sampling_refused()) {  // 1.0.1 (item 54): never a quiet off: a hint once (held in fights)
        g_menu.hint("hint_smoothing_refused_101", "The headset refused its smoothing of the picture: Headset smoothing is off "
                    "for this run (Performance > Headset smoothing).", now_seconds());
    }
    p.margin = g_spare.across;
    p.margin_auto = g_settings.edge_margin == 1;
    p.margin_held = g_margin_guard.held;
    p.at_tight = g_pic_at[0];
    p.at_still = g_pic_at[1];
    p.at_wide = g_pic_at[2];
    g_headset->motion_size(p.motion_w, p.motion_h);
    p.play = three_d;
    const double budget = 1000.0 / std::max(60.0f, g_headset->display_refresh()) * std::max(1, g_headset->frame_periods());
    LOGI("vr: %s", picture_cost_line(p, w, budget).c_str());
    g_pic_at[0] = g_pic_at[1] = g_pic_at[2] = 0;
}

// 0.6.9 (multiview R2, option multiview "Draw both eyes at once"): what ran, at the start and every 10 s: the way, the 3D
// frames whose scene was drawn once for both eyes, those ended in two passes (and why the last was), the draws each way.
void log_multiview_now(const char* when) {
    const glx::MultiviewStatus ms = glx::multiview_status();
    static const char* const kWay[4] = {"plain layers", "its anti-aliasing resolved ON THE CHIP",
                                        "its anti-aliasing resolved ON THE CHIP, its depth read from its samples",
                                        "exact (multisampled layers)"};
    char way[480];  // (0.6.10 collide67: the depth's words longer)
    if (ms.way >= 0 && ms.way < 4) {
        std::snprintf(way, sizeof way, "%s, 2 layers of %dx%d, %dx; the scene's depth checked in play so far: %ld this "
                      "frame's, %ld an old one%s; these 10 s the hands/phone/webs/motion given no depth while it was not "
                      "proven yet: %ld left-eye asks, %ld right", kWay[ms.way], ms.width, ms.height, std::max(1, ms.samples),
                      ms.depth_right, ms.depth_wrong, ms.depth_unchecked ? " (it CANNOT be checked: given unchecked)" : "",
                      ms.depth_withheld[0], ms.depth_withheld[1]);
    } else {
        std::snprintf(way, sizeof way, "no layers now");
    }
    const long frames = ms.frames_one + ms.frames_split + ms.frames_two, draws = ms.draws_one + ms.draws_two;
    LOGI("vr: BOTH EYES AT ONCE (%s; option multiview %s, its depth %s): %s (%s); 3D frames: %ld at once whole, %ld begun at "
         "once and ended in two passes, %ld in two passes (%.0f%% at once); the scene's draws in them: %ld drawn ONCE for both "
         "eyes, %ld twice (%.0f%% once); programs with a twin %d, without %d%s%s",
         when, ms.option ? "On" : "Off", ms.depth_option == 1 ? "exact" : "on the chip", ms.why, way, ms.frames_one,
         ms.frames_split, ms.frames_two, frames > 0 ? 100.0 * static_cast<double>(ms.frames_one) / static_cast<double>(frames) : 0.0,
         ms.draws_one, ms.draws_two, draws > 0 ? 100.0 * static_cast<double>(ms.draws_one) / static_cast<double>(draws) : 0.0,
         ms.twins, ms.twins_failed, ms.last_split[0] != 0 ? "; the last frame ended in two passes: " : "", ms.last_split);
    LOGI("vr: 1.0.1 picture edges and reflections (%s): smooth cut edges %s (%d programs; %ld draws of cut-out textures); "
         "reflections from each eye's own place %s: %ld frames with (the eyes %.1f cm apart), %ld without (%d programs)",
         when, ms.cuts == 1 ? "ON" : ms.cuts == 2 ? "off (option smooth_cuts)" : "not in use (see \"smooth cut edges\" above)",
         ms.twins_cut, ms.draws_cut, g_settings.eye_reflections ? "ON" : "off (option eye_reflections)", g_eye_places,
         static_cast<double>(g_eye_places_apart), g_eye_places_none, ms.twins_eye);
    g_eye_places = g_eye_places_none = 0;
    // 1.0.1 (item 54): the shadows' size in use, beside the 10 s performance line's GPU ms (what a finer one costs)
    int sun_dots = 0, sun_own = 0;
    glx::sun_map_now(sun_dots, sun_own);
    LOGI("vr: 1.0.1 picture shadows (%s): the sun's shadow map %d x %d dots, the game's own %d x %d (option shadow_quality %d%s)",
         when, sun_dots, sun_dots, sun_own, sun_own, g_settings.shadow_quality,
         sun_dots == 0 ? "; none drawn yet, or the quality never asked for a finer one" : "");
}

// 0.6.7 (the review's P3): the Resolution this run starts at (vr/resolution_start.h). The one chosen as a rule; after a crash
// while a Resolution chosen in the headset's VR menu was made (crash::kPhaseResolution), once: the one in force before that
// change (kept by apply_resolution before its risky work), 100% if it is not known. vr_settings.txt is not written (the
// choice stays, the launcher shows it, the start after this one uses it); live changes stay refused this run
// (apply_resolution, as before).
void start_resolution() {
    const std::string path = resolution_note_path(g_settings.data_folder);
    std::string text;
    const bool has = resolution_note_read(path, text);
    const int chosen = g_settings.resolution;
    const ResolutionStart s = resolution_at_start(chosen, crash::last_crash_in(crash::kPhaseResolution),
                                                  has ? text.c_str() : nullptr, TASM2VR_VERSION);
    if (s.forget) resolution_note_forget(path);
    if (!s.note_used) return;
    const bool noted = resolution_note_write(path, resolution_note_text(TASM2VR_VERSION, true, s.percent, chosen));
    g_settings.resolution = s.percent;
    char why[200];
    if (s.why == ResolutionWhy::kBefore) {
        std::snprintf(why, sizeof why, "the one in force before the last run crashed making %d%% in the headset's VR menu",
                      s.asked);
    } else if (s.why == ResolutionWhy::kChosenAnew) {
        std::snprintf(why, sizeof why, "the one chosen; the last run crashed making %d%% (from %d%%) in the headset's VR menu, "
                      "%d%% was chosen since", s.asked, s.before, chosen);
    } else {
        std::snprintf(why, sizeof why, "the safe one; the last run crashed making a Resolution in the headset's VR menu and the "
                      "one before it is not known (%s)", has ? "its note is bad" : "no note of it");
    }
    LOGW("vr: the Resolution %d%% chosen, this run starts at %d%%: %s; the choice stays (the launcher shows it, the next start "
         "uses it), and this run a Resolution chosen in the VR menu counts from the next start%s", chosen, s.percent, why,
         noted ? "" : " (vr_resolution_before.txt not written: the next start does this again)");
}

quest::Headset* make_vr_headset() {
    return quest::make_headset([](int level, const char* text) {
        logf(level >= 2 ? kError : level == 1 ? kWarn : kInfo, "%s", text);
    });
}
// 1.0.1 (items 62, 82; vr/characters.h): the characters' files are read out of the APK (assets/vr/roster), by a thread of their own
void characters_start(JNIEnv* env) {
#if defined(__ANDROID__)
    static jobject s_keep = nullptr;  // (as long as it is held, its AAssetManager may be used, from any thread)
    if (s_keep != nullptr || g_activity == nullptr) return;
    jclass cls = env->GetObjectClass(g_activity);
    const jmethodID get = env->GetMethodID(cls, "getAssets", "()Landroid/content/res/AssetManager;");
    jobject assets = get != nullptr ? env->CallObjectMethod(g_activity, get) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        assets = nullptr;
    }
    env->DeleteLocalRef(cls);
    chars::Source source;
    if (assets != nullptr) {
        s_keep = env->NewGlobalRef(assets);
        env->DeleteLocalRef(assets);
        AAssetManager* const m = AAssetManager_fromJava(env, s_keep);
        if (AAssetDir* d = AAssetManager_openDir(m, "vr/roster")) {
            while (const char* n = AAssetDir_getNextFileName(d)) source.names.emplace_back(n);
            AAssetDir_close(d);
        }
        source.read = [m](const std::string& name) {
            std::vector<std::uint8_t> out;
            if (AAsset* a = AAssetManager_open(m, ("vr/roster/" + name).c_str(), AASSET_MODE_BUFFER)) {
                const off64_t size = AAsset_getLength64(a);
                if (size > 0 && size < (64 << 20)) {
                    out.resize(static_cast<std::size_t>(size));
                    std::size_t had = 0;
                    for (int n = 1; n > 0 && had < out.size(); had += static_cast<std::size_t>(std::max(n, 0))) n = AAsset_read(a, out.data() + had, out.size() - had);
                    if (had != out.size()) out.clear();
                }
                AAsset_close(a);
            }
            return out;
        };
    }
    chars::start(std::move(source));
    chars::mix(g_settings.power_mix, powers::kMixN);  // 1.0.1 (item 89b)
    chars::choose(g_settings.character, g_settings.outfit);
#else
    (void)env;
#endif
}
std::string g_no_headset;  // 1.0.1 (item 59 E): why the headset did not start, for the launcher ("": it did)

bool start_headset(JNIEnv* env) {
    g_xr_tried = true;
    jobject activity = g_revived != nullptr && g_fid_game != nullptr ? env->GetStaticObjectField(g_revived, g_fid_game)
                                                                      : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        activity = nullptr;
    }
    if (activity == nullptr) {
        LOGE("vr: the game's activity is not known: no headset");
        return false;
    }
    g_activity = env->NewGlobalRef(activity);
    env->DeleteLocalRef(activity);
    quest::set_android_context(g_vm, g_activity);
    characters_start(env);  // 1.0.1 (items 62, 82)
    g_headset = make_vr_headset();
    quest::XrSettings xs;
    xs.refresh_hz = g_settings.refresh;
    load_eye_fov();
    start_resolution();  // 0.6.7 (after a crash in a live change: the Resolution before it, once)
    // 0.6.6: the eyes' pictures the size the headset asks for, as in 0.6.4; a Resolution over 100% makes them, and the
    // scene with them, that much bigger (under 100%: the scene alone smaller)
    xs.resolution = std::max(1.0f, static_cast<float>(g_settings.resolution) / 100.0f);
    xs.resolution_percent = g_settings.resolution;  // (0.6.7: named in the [vr-perf] counters' line)
    eye_guard_load();
    glx::set_plain_way(g_eye_guard.level >= 2);
    xs.panel_width = glx::game_width();
    xs.panel_height = glx::game_height();
    xs.space_warp = g_settings.space_warp != 0;  // off: the extension is not even set up
    xs.cpu_level = g_settings.cpu_level;
    xs.gpu_level = g_settings.gpu_level;
    xs.foveation = g_settings.foveation;
    xs.sharpen = g_settings.sharpen;
    xs.layer_filter = g_settings.layer_filter;  // 0.6.8 (perf44): the headset picks the filter
    xs.super_sampling = g_settings.super_sampling;  // 1.0.1 (item 54): Headset smoothing
    xs.motion_scale = g_settings.warp_detail == 2 ? 2.0f : g_settings.warp_detail == 1 ? 1.5f : 1.0f;  // 1.0.1 (item 54)
    glx::set_anisotropy(g_settings.anisotropy);  // 0.6.8 (perf44): Texture sharpness (from the game's first frame)
    glx::set_lod_bias(g_settings.lod_bias);      // 1.0.1 (items 49, 50): Texture detail far away (the same)
    glx::set_scene_msaa(g_settings.scene_msaa);  // 0.6.9 (msaa): the scene's anti-aliasing resolved on the chip
    glx::set_left_handed_prompts(g_settings.left_handed);  // 0.6.9 (item L): the Quest Touch prompts' set
    LOGI("vr: 0.6.9 the phone's selfie lens: %s", g_settings.selfie_live
         ? "live (option selfie_live on: Spider-Man drawn into its picture in every frame of the eyes, after theirs)"
         : "as in 0.6.8 (option selfie_live off: a whole frame drawn from it now and then, standing still)");
    glx::set_scene_fov(g_settings.scene_fov);    // 0.6.9 (msaa): and the 3D scene foveated itself
    // 0.6.9 (warpobj): cars and people in the smoother motion (handed to the GL layer at each frame's start)
    LOGI("vr: smoother motion: cars and people %s (Performance > Smooth cars and people)",
         g_settings.space_warp == 0 ? "not in it (smoother motion off)"
         : g_settings.warp_objects ? "move as themselves in the made frames" : "move as the world (0.6.8's way)");
    LOGI("vr: 1.0.1 smoother motion: thin things and edges %s (Performance > Clean edges in motion)",
         g_settings.space_warp == 0 ? "not in it (smoother motion off)"
         : g_settings.warp_edges ? "clean: by the nearest of five looks at the depth" : "by one look, 1.0.0's way");
    glx::set_multiview(g_settings.multiview, g_settings.multiview_depth);  // 0.6.9 (multiview R2): both eyes at once
    glx::set_smooth_cuts(g_settings.smooth_cuts);  // 1.0.1 (item 59 B)
    glx::set_lean_gl(g_settings.lean_gl);  // 1.0.1 (perf87)
    mods_start();                          // 1.0.1 (item 68): the player's pictures, before the game's first one
    std::string why;
    bool started = g_headset != nullptr && g_headset->start(xs, why);
    for (int again = 0; !started && g_headset != nullptr && again < 2; again++) {  // 1.0.1 (item 59 E): a runtime not ready yet
        LOGW("vr: 1.0.1 the headset could not start (%s): tried again in a second", why.c_str());
        g_headset->stop();
        delete g_headset;
        usleep(1000000);
        why.clear();
        g_headset = make_vr_headset();
        started = g_headset != nullptr && g_headset->start(xs, why);
    }
    if (!started) {
        LOGE("vr: the headset could not start: %s", why.c_str());
        if (g_headset != nullptr) g_headset->stop();
        delete g_headset;
        g_headset = nullptr;
        g_no_headset = "the headset could not start: " + why;
        return false;
    }
    configure_motion();
    glx::set_corr_source(&corr_from_camera);
    glx::skin::set_targets_source(&targets_for_pose);
    // the scene in the eye's own shape (gl/scene_size.h): before the game makes its first surfaces
    size_scene();
    int eye_w = 0, eye_h = 0;
    g_headset->target_size(quest::kTargetLeftEye, eye_w, eye_h);
    LOGI("vr: the headset started (resolution %d%%: the scene drawn at %dx%d, all of it for each eye; %d of its columns handed "
         "to an eye's picture of %dx%d; the game's screen %dx%d; %s)", g_settings.resolution, scene_real_w(), g_scene_px.h,
         g_hand_w > 0 ? g_hand_w : g_scene_px.w, eye_w, eye_h, glx::game_width(), glx::game_height(),
         g_crop_sized ? "EACH EYE ITS OWN FRUSTUM: only the columns it is handed are drawn (option eye_frustum)"
                      : "one frustum for both eyes, 0.6.8's way");
    log_picture_way("as the game starts");
    log_picture_now("as the game starts");  // 0.6.8 (perf44)
    log_multiview_now("as the game starts");  // 0.6.9 (multiview R2)
    return true;
}

// 0.6.7 (the owner's 0.6.6 test: "I switched it to 150%. I didn't really see any noticeable difference"): the Resolution
// chosen in the headset's VR menu, made real between two frames once it has stood still for a moment (j_step, before the
// next frame begins): the eyes' pictures made again at the new size and the scene's with them. Refused (the headset's
// no, the GL layer's): kept as it was, and it counts from the next start (the file has it).
// res42: the GL layer makes the eyes' targets again at once holding their last pictures (gl_layer.cpp
// remake_targets_keeping), and the columns each eye is handed of them (g_drawn_dots) are scaled with them: a frame that
// shows the last pictures again before the game draws new ones (the Quest menu up: hold_frame; a frame the game drew
// nothing in) shows them whole, never a black or half-made eye. Not while the phone's selfie lens has the next frame
// (selfie_frame_end puts the left eye's kept picture back at its size): the frame after it.
void apply_resolution(double now) {
    if (g_res_want <= 0 || now < g_res_due) return;
    if (g_selfie_next) return;  // (res42: after the selfie lens's frame)
    const int want = g_res_want, was = g_settings.resolution;
    g_res_want = 0;
    if (want == was || g_headset == nullptr) return;
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseResolution);
    if (s_blocked) {
        LOGW("vr: the Resolution %d%% counts from the next start (the last run crashed making the pictures again)", want);
        return;
    }
    // (the review's P3: the one in force kept first; a crash in the change makes the next start use it, start_resolution)
    resolution_note_write(resolution_note_path(g_settings.data_folder), resolution_note_text(TASM2VR_VERSION, false, was, want));
    crash::Phase phase(crash::kPhaseResolution);
    const double t0 = now_seconds();
    int eye_was[2] = {0, 0};
    g_headset->target_size(quest::kTargetLeftEye, eye_was[0], eye_was[1]);
    const glx::SceneSize scene_was = g_scene_px;
    const int real_was = scene_real_w();  // 0.6.9 (R3: the scene's own width, the handed columns' with each eye's frustum)
    std::string why;
    if (!g_headset->resize_eyes(want, why)) {
        LOGW("vr: the Resolution %d%% could not be made now (%s): it counts from the next start", want, why.c_str());
        return;
    }
    g_settings.resolution = want;
    if (!size_scene()) {  // (the layer refused: the eyes back to the size the scene still has)
        g_settings.resolution = was;
        g_headset->resize_eyes(was, why);
        LOGW("vr: the Resolution %d%% could not be made now (the GL layer: no memory for it, or in a frame): it counts from "
             "the next start", want);
        return;
    }
    // the columns each eye is handed of the targets, as the targets' last pictures were scaled (the next frame the game
    // draws sets them anew)
    if (scene_was.w > 0 && g_scene_px.w > 0 && real_was > 0) {
        const int real_now = scene_real_w();
        for (int e = 0; e < 2; e++) {
            for (int k = 0; k < 2; k++) {
                const long x = std::lround(static_cast<double>(g_drawn_dots[e][k]) * real_now / real_was);
                g_drawn_dots[e][k] = static_cast<int>(std::clamp(x, 0L, static_cast<long>(real_now)));
            }
        }
    }
    g_warp.none();  // (the motion from the last frame's pictures says nothing about these: a cut)
    int eye_now[2] = {0, 0};
    g_headset->target_size(quest::kTargetLeftEye, eye_now[0], eye_now[1]);
    g_res_changed_frame = g_frames;
    g_res_changed[0][0] = was, g_res_changed[0][1] = eye_was[0], g_res_changed[0][2] = eye_was[1];
    g_res_changed[1][0] = want, g_res_changed[1][1] = eye_now[0], g_res_changed[1][2] = eye_now[1];
    g_dots_next = 0;  // (the eyes' drawn dots counted at the next frame the game draws: eyes_dots tells it)
    LOGI("vr: the Resolution %d%% -> %d%% at once, between two frames (%.1f ms): each eye's picture %dx%d -> %dx%d, the scene's "
         "%dx%d -> %dx%d, the eyes' targets made again holding their last pictures; the eyes' drawn dots are counted at the "
         "next frame the game draws", was, want, (now_seconds() - t0) * 1000.0, eye_was[0], eye_was[1], eye_now[0], eye_now[1],
         scene_was.w, scene_was.h, g_scene_px.w, g_scene_px.h);
    log_picture_way(want > was ? "the Resolution raised in the headset, at once" : "the Resolution lowered in the headset, at once");
}

// 1.0.1 (item 59 E): the game's GL context was lost and made anew (the graphics chip was reset): nothing in the game makes its
// pictures again (its own initGL and stateChanged are empty) and the headset's session is the old context's
bool g_context_lost = false;

// `why`: not the player's own leaving: kept for the launcher (vr_game_left.txt, CrashReport.java), which says it as it opens
void leave(JNIEnv* env, const char* why) {
    static bool s_told = false;
    if (!s_told) {
        s_told = true;
        if (why == nullptr || why[0] == 0) {
            LOGI("vr: the headset session ended: leaving");
        } else {
            const char* folder = log_folder();
            FILE* f = folder != nullptr ? std::fopen((std::string(folder) + "/vr_game_left.txt").c_str(), "w") : nullptr;
            const bool noted = f != nullptr && std::fprintf(f, "%s\n", why) > 0 && std::fflush(f) == 0 && fsync(fileno(f)) == 0;
            if (f != nullptr) std::fclose(f);
            LOGE("vr: 1.0.1 the game leaves by itself: %s (%s)", why, noted ? "the launcher says so as it opens" : "the launcher could not be told");
        }
    }
    if (g_activity != nullptr) {
        jclass cls = env->GetObjectClass(g_activity);
        jmethodID finish = env->GetMethodID(cls, "finishAndRemoveTask", "()V");
        if (finish != nullptr) {
            env->CallVoidMethod(g_activity, finish);
        }
        env->ExceptionClear();
        env->DeleteLocalRef(cls);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The natives

void j_init(JNIEnv* env, jclass cls) {
    glx::enter_gl_thread();
    EngineGuard lock;  // (core/host.h)
    if (g_nat.init != nullptr) g_nat.init(env, cls);
}

void j_init_gl(JNIEnv* env, jclass cls) {
    glx::enter_gl_thread();
    if (g_headset != nullptr) g_context_lost = true;  // 1.0.1: only a new context asks again (a pause keeps the old one)
    // a new GL context: the port's own GL objects of the old one are gone with it
    g_overlay.reset();
    g_phone_gl.reset();
    mask_reset();  // 1.0.1 (item 57)
    props_reset();  // 1.0.1 (item 78)
    g_back_k_ok = g_back_fresh = g_seed_k_new_ok = false;  // 0.6.9 (selfie_live: the backdrop went with the context)
    g_selfie_misses = 0;
    g_phone_redraw = true;
    g_phone_drawn_at = -10;
    g_warp.reset();
    minimap::gl_reset();
    g_snap_tex[0] = g_snap_tex[1] = g_snap_fbo[0] = g_snap_fbo[1] = 0;
    g_snap_w = g_snap_h = 0;
    g_snap_valid = false;
    g_blit_fbo = 0;
    glx::dots_reset();  // 0.6.6 (the eyes' drawn dots' grid)
    // 0.6.10 (rev67b): the calm place's pass (vr/dark_cover_gl.h) and the pause snapshot's fading edges (0.6.9): their
    // framebuffer, program and vertex array were the old context's (in this one those names may be the game's own)
    g_dark_gl = DarkCoverGl{};
    g_snapfade_prog = g_snapfade_vao = 0;
    g_snapfade_failed = false;
    EngineGuard lock;
    if (g_nat.init_gl != nullptr) g_nat.init_gl(env, cls);
}

void j_resize(JNIEnv* env, jclass cls, jint width, jint height) {
    glx::enter_gl_thread();
    // the screen the game believes in: its menus and HUD (0.6.5: always 1440 rows, what they are sharp at; the world's own
    // size is the Resolution option's, gl/scene_size.h)
    const int h = 1440;
    const int w = ((h * 16 / 9) / 2) * 2;
    glx::set_game_size(w, h);
    LOGI("vr: the window is %dx%d; the game draws at %dx%d", width, height, w, h);
    EngineGuard lock;
    if (g_nat.resize != nullptr) g_nat.resize(env, cls, w, h);
}

// The static fields, looked up at the first frame: a lookup initializes its class, which is not done while the library
// loads (the game's activity has made them by now).
void find_fields(JNIEnv* env) {
    g_fid_action = static_field(env, g_gl_activity, "C", "Z");
    g_fid_listening = static_field(env, g_std_hid, "e", "Z");
    g_fid_game = static_field(env, g_revived, "game", "Landroid/app/Activity;");
}

// 0.6.3 the web hand (web_strand.h WebHand): the thwip as the trigger shoots, the fist round the line once it holds.
struct HandPose {
    WebHand web = WebHand::kNone;
    double since = -10, shot_until = -10;
    float curl[5] = {0.1f, 0.05f, 0.05f, 0.05f, 0.05f};
    bool made = false;
    // 0.6.5 the thwip shown over whatever else the hand does (step_hand_poses): until when, and how much of it now (0..1)
    double thwip_until = -10;
    float thwip = 0;
    bool line_flying = false;  // the game's web line of this hand was flying out last frame
};
HandPose g_hand_pose[2];
OpenHand g_open_hand[2];      // 1.0.0: an open hand at rest, or held out flat (touch_ease.h)
OwnFingers g_own_fingers[2];  // 0.6.5: from the wall's fingers to the hand's own and back, eased (touch_ease.h)

// 0.6.5 (the owner: "the web finger gesture (thwip) on the hands for a fight's rapid web shots, web balls, any web
// shooting"): a web left this hand (the game's own shot or web ball, a swing's web, the port's shot): the thwip on it for
// about 0.3 s, eased in over 50 ms and out over 120 ms, over the fist too, but never over the grip alone (the grip alone
// is always a fist), the hand holding the phone, or a hand closed round its web.
constexpr double kThwipHold = 0.30;
void thwip_shown(int h, double now) {
    if (h >= 0 && h < 2) g_hand_pose[h].thwip_until = std::max(g_hand_pose[h].thwip_until, now + kThwipHold);
}

// The fingers the hand is to have now (thumb, first, middle, ring, little; 0 open, 1 a fist).
void wanted_curls(const quest::FrameInfo& fi, int h, float curl[5]) {
    const quest::Controls& c = fi.controls;
    const float trig = h == 0 ? c.left_trigger : c.right_trigger;
    const float grip = h == 0 ? c.left_grip : c.right_grip;
    const bool finger = h == 0 ? c.left_first_touch : c.right_first_touch;
    const bool thumb = h == 0 ? c.left_thumb_touch : c.right_thumb_touch;
    const bool pressed = h == 0 ? (c.x || c.y || c.left_click) : (c.a || c.b || c.right_click);
    if (g_phone_held && h == g_phone_hand) {  // 0.6.2: the hand that holds the phone, round it
        phone_hold_curls(phone_spec_now(), curl);  // (0.6.5: his fingers closed on this phone till they rest on it)
        return;
    }
    if (g_mask.hand_busy(h) && g_mask.has[h]) {  // 1.0.1 (item 57): closed on his mask's cloth
        curl[0] = 0.60f, curl[1] = 0.72f, curl[2] = 0.78f, curl[3] = curl[4] = 0.84f;
        return;
    }
    if (g_pistol_in[h] || g_grapple_in[h]) {  // 1.0.1 (items 78, 104): round its grip, the first finger on the trigger
        curl[0] = 0.58f, curl[1] = 0.46f + 0.26f * std::clamp(trig, 0.0f, 1.0f), curl[2] = 0.84f, curl[3] = 0.88f, curl[4] = 0.90f;
        return;
    }
    if (const float open = g_mix_has[h] ? mix_opens(h) : 0.0f; open > 0) {  // 1.0.1 (item 89b): the palm its power comes from
        curl[0] = 0.10f + 0.45f * (1 - open), curl[1] = 0.06f + 0.80f * (1 - open), curl[2] = 0.05f + 0.85f * (1 - open), curl[3] = 0.07f + 0.85f * (1 - open), curl[4] = 0.10f + 0.85f * (1 - open);
        return;
    }
    if (climb_held(h)) {  // 0.6.5: a hand on a hold: its fingers on the surface, or curled over the edge it holds
        std::copy(g_climb[h].curl, g_climb[h].curl + 5, curl);
        return;
    }
    // (0.6.5: not a hand that holds a web: it keeps its web pose, the swing goes on)
    if (g_phone_held && fi.hand_valid[h] && fi.hand_valid[g_phone_hand] && !g_motion.fist(h) &&
        g_hand_pose[h].web == WebHand::kNone && !g_phys[h].rope.live() &&
        quest::length(fi.hand_grip[h].position - fi.hand_grip[g_phone_hand].position) < 0.45f) {
        // 0.6.4: the other hand near the phone: its first finger out to tap it, the rest folded
        curl[0] = 0.50f, curl[1] = std::clamp(trig, 0.0f, 1.0f) * 0.5f;
        curl[2] = curl[3] = curl[4] = 0.85f;
        return;
    }
    // 0.6.3 (the owner, standing): the grip alone is ALWAYS a full fist, whatever the finger does on the trigger
    if (g_motion.fist(h)) {
        curl[0] = 0.85f;
        curl[1] = curl[2] = curl[3] = curl[4] = 1.0f;
        return;
    }
    if (g_hand_pose[h].web != WebHand::kNone) {
        web_hand_curls(g_hand_pose[h].web, curl);
        return;
    }
    const float closed = std::clamp(grip / 0.5f, 0.0f, 1.0f);  // on the way to the fist, all the fingers together
    // 1.0.0: an open hand at rest has its fingers a little bent, flat as it pushes its palm out or reaches (touch_ease.h)
    open_curls(closed, trig, finger, thumb, pressed, g_open_hand[h].flat, curl);
}

// Each frame, after the controllers went to the game: what each hand does with its web, and its fingers eased there.
void step_hand_poses(const quest::FrameInfo& fi, const MotionEvents& mev, bool play, double now, float dt) {
    for (int h = 0; h < 2; h++) {
        HandPose& p = g_hand_pose[h];
        const float trig = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        if (mev.thwipped[h]) p.shot_until = now + 0.30;
        WebHand want = WebHand::kNone;
        if (play && !(g_phone_held && h == g_phone_hand) && !climb_held(h)) {  // (0.6.5: nor a hand on a hold)
            WebLine line;
            const bool seen = engine_camera_web_line(h, line);
            if (g_phys[h].rope.live()) {  // 0.6.4: his own web: the web pose as it flies, then the hand closes on it
                want = g_phys[h].rope.holding() ? WebHand::kHold : WebHand::kShoot;
            } else if (g_take[h].on) {  // ... or the other hand's, taken hold of
                want = WebHand::kHold;
            } else if (mev.swing_hand == h) {
                // the web holds: the game's line says so; no line read: he has swung on it for a moment
                const bool holds = (seen && line.state == 2) || (!seen && g_body_state == kMoveSwinging);
                want = holds ? WebHand::kHold : WebHand::kShoot;
            } else if (now < p.shot_until || trig > 0.15f) {
                want = WebHand::kShoot;
            }
        }
        // the thwip is seen before the hand closes, however fast the web catches
        if (want == WebHand::kHold && p.web != WebHand::kHold && (p.web != WebHand::kShoot || now - p.since < 0.14)) {
            want = WebHand::kShoot;
        }
        if (want != p.web) {
            p.web = want;
            p.since = now;
        }
        {  // 1.0.0 an open hand: at rest, or its palm pushed out, or reaching (the player's reach as the IK has it)
            Vec3 wrist, fingers, back;
            glove_frame(fi.hand_grip[h], h == 0, wrist, fingers, back);
            const Vec3 neck = quest::neck_of(fi.head);
            const Vec3 shoulder = quest::rotate(quest::yaw_quat(quest::tracking_yaw(fi.head.orientation)),
                                                Vec3{h == 0 ? -0.18f : 0.18f, -0.11f, -0.06f});
            const float arm = glx::skin::status().reach / std::max(1e-3f, g_settings.world_scale);
            g_open_hand[h].step(fi.hand_valid[h], wrist - neck, shoulder, back * -1.0f,
                                std::isfinite(arm) && arm > 0.4f ? std::min(arm, 0.75f) : 0.56f, mev.countered[h], dt);
        }
        float to[5];
        wanted_curls(fi, h, to);
        // 0.6.5 the thwip (thwip_shown): a shot of the port's, a web line of the game's flying out of this hand
        {
            WebLine line;
            const bool flying = play && engine_camera_web_line(h, line) && line.state == 1;
            if (mev.thwipped[h] || mev.web_shot[h] || (flying && !p.line_flying)) thwip_shown(h, now);
            p.line_flying = flying;
            const bool face = h == 0 ? (fi.controls.x || fi.controls.y) : (fi.controls.a || fi.controls.b);
            const bool grip_alone = g_motion.fist(h) && trig <= 0.15f && !face;
            const bool show = play && now < p.thwip_until && !grip_alone && !(g_phone_held && h == g_phone_hand) &&
                              p.web != WebHand::kHold && !climb_held(h) && !g_grapple_in[h];
            p.thwip = std::clamp(p.thwip + (show ? dt / 0.05f : -dt / 0.12f), 0.0f, 1.0f);
            if (p.thwip > 0.0f) {
                float shoot[5];
                web_hand_curls(WebHand::kShoot, shoot);
                const float w = p.thwip * p.thwip * (3.0f - 2.0f * p.thwip);
                for (int i = 0; i < 5; i++) to[i] += (shoot[i] - to[i]) * w;
            }
        }
        const float k = p.made ? std::min(1.0f, dt / 0.045f) : 1.0f;
        for (int i = 0; i < 5; i++) p.curl[i] += (to[i] - p.curl[i]) * k;
        p.made = true;
    }
}

HandInput hand_input(const quest::FrameInfo& fi, int h) {
    HandInput hi;
    hi.valid = fi.hand_valid[h];
    hi.grip = fi.hand_grip[h];
    if (g_hand_pose[h].made) std::copy(g_hand_pose[h].curl, g_hand_pose[h].curl + 5, hi.curl);
    else wanted_curls(fi, h, hi.curl);
    hi.point = false;  // (0.6.3: no point while gripped, ever)
    return hi;
}

// Where the frame is: for a crash's record, and in the log for the first frames.
void mark(const char* where) {
    crash::set_phase(where);
    if (g_frames <= 2) LOGI("vr: frame %ld: %s", g_frames, where);
}

// 0.6.1: what he is doing (body_state.h Move: the IK's Targets.body_state, the near plane), after each step: the game's
// own state machine (player_move_step: its innermost state's type). Where the machine says nothing for longer than a
// passing state, or cannot be read, 0.6.0's guess: his speed from his position (player+0x20), his lean from the head
// over his model's root against the world's up (+Z: 19.1), a swing held is a swing. His height feeds the fall meter
// (a landing is felt by how fast he fell).
float g_body_prev[3] = {};
bool g_body_prev_valid = false;
double g_body_prev_t = 0;
bool g_body_swinging = false;                // a web swing held (the motion's)
long g_body_counts[6] = {};                  // steps in each Move (unknown first), for the 10 s log
long g_body_from_game = 0;                   // ... the game's own word (not the guess)
FallMeter g_fall;
double g_fall_at = -100;                     // its last height (the meter is current within 0.5 s of it)
float g_fall_most = 0;                       // the 10 s log: the fastest fall seen (m/s)
long g_landings_felt = 0;                    // ... landings felt, the fastest fall among them (m/s, -1 not known)
float g_landing_fell_most = -1;
// the 10 s log: his model's own up (its root node's) off the world's, on a wall [1] and elsewhere [0] (degrees): does
// it tell a wall? (body_state's guess could use it; unproven until a test)
long g_model_up_n[2] = {};
double g_model_up_sum[2] = {};

// 0.6.3: his speed and its change over the last few steps (world axes, metres), for the web's pull (body_motion of the
// owner's GameCube port).
struct BodyMotion {
    struct At { double t; float p[3], v[3]; };
    At ring[8] = {};
    long n = 0;
    float vel[3] = {}, acc[3] = {};
    bool known = false;
    void step(const float pos[3], float per_metre, double now) {
        const At* last = n > 0 ? &ring[(n - 1) % 8] : nullptr;
        if (last != nullptr && now - last->t < 1e-3) return;
        At a{now, {pos[0] / per_metre, pos[1] / per_metre, pos[2] / per_metre}, {0, 0, 0}};
        known = false;
        const At* old = n >= 3 ? &ring[(n - 3) % 8] : nullptr;
        if (old != nullptr && now - old->t < 0.4) {
            const float span = static_cast<float>(now - old->t);
            float fast = 0;
            for (int i = 0; i < 3; i++) {
                a.v[i] = (a.p[i] - old->p[i]) / span;
                fast += a.v[i] * a.v[i];
            }
            if (fast > 120.0f * 120.0f) {  // a teleport or a respawn
                n = 0;
                return;
            }
            std::copy(a.v, a.v + 3, vel);
            if (n >= 6) {
                for (int i = 0; i < 3; i++) acc[i] = (a.v[i] - old->v[i]) / span;
                known = true;
            }
        }
        ring[n++ % 8] = a;
    }
};
BodyMotion g_body_motion;

void update_body_state() {
    const double now = now_seconds();
    const float sc = std::max(1.0f, g_settings.world_scale);
    float pos[3];
    const bool have_pos = g_up_known && player_position(pos);
    if (have_pos) {
        if (g_body_prev_valid && now - g_body_prev_t > 1e-3 && now - g_body_prev_t < 0.5) {
            const float dt = static_cast<float>(now - g_body_prev_t);
            float h2 = 0, v = 0;
            for (int i = 0; i < 3; i++) {
                const float d = (pos[i] - g_body_prev[i]) / sc / dt;
                if (i == g_up_axis) v = d * g_up_sign;
                else h2 += d * d;
            }
            // a teleport (a cutscene's cut, a respawn) is no speed
            if (std::sqrt(h2) < 60.0f && std::fabs(v) < 60.0f) {
                const float k = std::min(1.0f, dt / 0.12f);
                g_body_hspeed += (std::sqrt(h2) - g_body_hspeed) * k;
                g_body_vspeed += (v - g_body_vspeed) * k;
            }
        }
        g_body_motion.step(pos, sc, now);
        std::copy(pos, pos + 3, g_body_prev);
        g_body_prev_t = now;
        g_body_prev_valid = true;
        g_fall.step(pos[g_up_axis] * g_up_sign / sc, now);
        g_fall_at = now;
        g_fall_most = std::max(g_fall_most, g_fall.peak);
    } else {
        g_body_prev_valid = false;
        g_body_motion.n = 0;
    }
    // the guess: the lean needs the view the hook gave this step (its head joint and his model's root)
    Move guess = kMoveUnknown;
    const OwnedView ov = engine_camera_owned();
    if (have_pos && ov.valid && ov.frame >= g_frames - 2 && !ov.at_game_camera) {  // (a cutscene's: no head read)
        float axis[3], len = 0;
        for (int i = 0; i < 3; i++) {
            axis[i] = ov.raw_head[i] - ov.root[i];
            len += axis[i] * axis[i];
        }
        len = std::sqrt(len);
        const bool tilt_known = len > 0.3f * sc;
        const float tilt =
            tilt_known ? std::acos(std::clamp(axis[g_up_axis] * g_up_sign / len, -1.0f, 1.0f)) * 57.2958f : 0.0f;
        guess = move_guess(g_body_hspeed, g_body_vspeed, tilt, g_body_swinging, tilt_known);
    }
    const Move m = player_move_step(guess, now);
    g_body_state = m == kMoveUnknown ? kMoveStanding : m;
    g_body_counts[std::clamp(m + 1, 0, 5)]++;
    if (m != kMoveUnknown && player_move_from_game()) g_body_from_game++;
    float mu[3];
    if (m != kMoveUnknown && player_model_up(mu)) {
        const int k = m == kMoveWall ? 1 : 0;
        g_model_up_n[k]++;
        g_model_up_sum[k] += std::acos(std::clamp(mu[g_up_axis] * g_up_sign, -1.0f, 1.0f)) * 57.2958;
    }
}

void web_haptics(const quest::FrameInfo& fi, const MotionEvents& mev, bool play, double now, float dt) {
    static int s_state[2] = {0, 0};
    static Vec3 s_hand[2];
    static float s_hand_speed[2] = {0, 0};
    const int hold = mev.swing_hand;
    const DriveState drive = swing_drive_state();
    for (int h = 0; h < 2; h++) {
        WebLine line;
        const WebRope& rope = g_phys[h].rope;  // (0.6.4 Physics: the port's own web before the game's line)
        // (0.6.5 review: in Physics his webs are the port's alone. Up to 0.6.4 a web let go fell back to the game's own
        // line's state: its late twirl, still in state 1 then 2 after the port's web had held and gone, gave a second
        // "leaves the wrist" and "catches" after the let-go)
        const int state = !play                 ? 0
                          : rope.holding()      ? 2
                          : rope.live()         ? 1
                          : g_physics_on        ? 0
                          : engine_camera_web_line(h, line) ? line.state : 0;
        if (state == 1 && s_state[h] != 1) {  // the line leaves the wrist
            clip(h, now, 0.60f, 0.02f, 0.05f, kFeelSwing);
            g_web_shot_n[h]++;
        }
        if (state == 2 && s_state[h] != 2) {  // it catches
            clip(h, now, 0.90f, 0.05f, 0.08f, kFeelSwing);
            g_web_held_n[h]++;
        }
        const bool was_held = s_state[h] == 2;
        s_state[h] = state;
        // how fast the player draws that hand in toward their body (the line hauled on), m/s
        const Vec3 at = fi.hand_grip[h].position - fi.head.position;
        const float v = fi.hand_valid[h] && dt > 1e-3f ? quest::length(at - s_hand[h]) / dt : 0.0f;
        s_hand[h] = at;
        s_hand_speed[h] += (std::min(v, 6.0f) - s_hand_speed[h]) * std::min(1.0f, dt / 0.06f);
        Floor& f = g_floor[h][1];
        f = Floor{0.0f, kFeelSwing};
        WebTension& t = g_tension[h];
        const bool holds_it = rope.state == RopeState::kSwinging || g_take[h].on;  // (Physics: either hand, or both)
        const bool on_web =
            play && (holds_it || (hold == h && (state == 2 || (state == 0 && g_body_state == kMoveSwinging))));
        if (on_web) {
            float w = 1.0f, speed = 0;
            if (g_body_motion.known) {
                float a2 = 0, s2 = 0;
                for (int i = 0; i < 3; i++) {
                    const float a = g_body_motion.acc[i] + (i == g_up_axis ? 9.81f * g_up_sign : 0.0f);
                    a2 += a * a;
                    s2 += g_body_motion.vel[i] * g_body_motion.vel[i];
                }
                w = std::min(std::sqrt(a2) / 9.81f, 6.0f);
                speed = std::sqrt(s2);
                if (holds_it && drive.riding && drive.pull[h] < 1.0f) w = std::min(w, 0.4f);  // the other hand bears him
                g_weights_most = std::max(g_weights_most, w);
            }
            if (t.step(w, speed, std::max(0.0f, s_hand_speed[h] - 0.4f))) {
                clip(h, now, 0.95f, 0.06f, 0.06f, kFeelSwing);  // the tug: the web went taut
                g_tugs++;
            }
            f.amp = t.amp * web_grain(now);
            g_tension_most = std::max(g_tension_most, t.amp);
            g_tension_frames++;
        } else {
            if (t.frames > 0 || was_held) {  // let go: the line snaps away
                clip(h, now, t.taut ? 0.60f : 0.40f, 0.025f, 0.04f, kFeelSwing);
                clip(1 - h, now, 0.15f, 0.02f, 0.02f, kFeelSwing);
            }
            t.clear();
        }
        // hauling himself up on a web: the line strains in that hand, then gives
        if (play && h == g_web_pull_hand && now < g_web_pull_until) {
            const float left = static_cast<float>((g_web_pull_until - now) / 0.8);
            f.amp = std::max(f.amp, (0.35f + 0.55f * left) * web_grain(now));
        }
        // 0.6.8 a web zip in the air (swing_physics.h zip_feel): the line snaps taut, the speed rushes on, then it is the
        // swing's own pull again; the other hand a lighter echo
        if (play) {
            const float mine = zip_feel(static_cast<float>(now - g_zip_felt_at[h]), g_zip_felt_k[h]);
            const float theirs = kZipFeelOther * zip_feel(static_cast<float>(now - g_zip_felt_at[1 - h]), g_zip_felt_k[1 - h]);
            const float z = std::max(mine, theirs);
            if (z > 0) f.amp = std::max(f.amp, z * (z >= 1.0f ? 1.0f : web_grain(now)));
        }
    }
}

// 0.6.3 his moves felt: the jump off the ground, a wall caught, a flip, the wind of a dive (landings, steps, webs and
// blows have their own).
void move_haptics(const MotionEvents& mev, bool play, double now) {
    static int s_was = kMoveStanding;
    static double s_jumped = -10, s_walled = -10;
    const int is = play ? static_cast<int>(g_body_state) : static_cast<int>(kMoveStanding);
    const bool from_ground = s_was == kMoveStanding || s_was == kMoveRunning || s_was == kMoveWall;
    if (play && is == kMoveAir && from_ground && g_body_vspeed > 1.5f && now - s_jumped > 0.5) {
        s_jumped = now;  // his legs push off
        clip(0, now, 0.35f, 0.02f, 0.06f, kFeelSwing);
        clip(1, now, 0.35f, 0.02f, 0.06f, kFeelSwing);
    }
    if (play && is == kMoveWall && s_was != kMoveWall && now - s_walled > 0.5) {
        s_walled = now;  // both hands slap the wall
        clip(0, now, 0.65f, 0.04f, 0.10f, kFeelSwing);
        clip(1, now, 0.65f, 0.04f, 0.10f, kFeelSwing);
    }
    s_was = is;
    if (mev.flip != 0) {
        clip(0, now, 0.30f, 0.05f, 0.20f, kFeelSwing);
        clip(1, now, 0.30f, 0.05f, 0.20f, kFeelSwing);
    }
    const float wind = play && is == kMoveAir ? wind_feel(std::max(0.0f, -g_body_vspeed), g_body_hspeed, now) : 0.0f;
    for (int h = 0; h < 2; h++) g_floor[h][2] = Floor{std::max(wind, g_glide_feel[h]), kFeelSwing}, g_glide_feel[h] = 0;  // (item 67)
    g_wind_frames += wind > 0.02f ? 1 : 0;
}

// 1.0.1 MainMission001's chase from car to car: some 2 s for each car, and the first is lost before a hint behind another card
// has come (two players' logs: 24 tries lost, 20 with no pull taken). So it says what to do itself, at once, in every try until
// two cars in one were his; a car in reach buzzes in both hands until it is asked for; a line for each car.
void chase_told(const PadAsks& a, const PadAsks& was, const MotionEvents& mev, double now) {
    static double s_from = -10, s_car = -10, s_gone = -10, s_buzz = -10;
    static int s_ridden = 0, s_asks = 0;
    static LogRoom s_lines;
    static bool s_known = false, s_asked = false, s_at_car = false;
    static long s_moved = 0;
    if (a.chase && !was.chase) {
        s_from = now;
        s_ridden = 0, s_asked = false, s_at_car = false;
        if (g_settings.hints && !s_known) {
            g_menu.note("Car chase! Look at the next car and pull a trigger: your web takes you there. Stay off the street.", 4.0, now);
        }
    }
    const bool in_reach = a.chase && a.point == kPointCar;
    if (in_reach && !s_at_car) {
        if (s_gone < s_car || now - s_gone > 0.35) {  // (the next one; not the same one lost for a moment)
            s_ridden += s_asked && s_gone > s_from ? 1 : 0;
            s_known = s_known || s_ridden >= 2;
            s_car = now, s_asks = 0, s_asked = false, s_buzz = -10;
            s_moved = engine_camera_dock_moved();
        }
        s_at_car = true;
    }
    if (in_reach) {
        s_asks += mev.point_taken[0] || mev.point_taken[1] ? 1 : 0;
        s_asked = s_asked || mev.chase_ask;
        if (!mev.chase_ask && now - s_buzz > 0.45) {
            s_buzz = now;
            for (int h = 0; h < 2; h++) clip(h, now, 0.55f, 0.06f, 0.06f, kFeelSwing);
        }
    } else if (s_at_car) {
        s_at_car = false;
        s_gone = now;
        if (s_lines.take(120)) {
            LOGI("vr: 1.0.1 the car chase: a car out of reach %.2f s after it came in (%.1f s into the chase): %s; its sign past the "
                 "panel's edge for the touch in %ld updates",
                 now - s_car, now - s_from, !s_asked ? "not asked for" : mev.chase_ask ? "asked for, he flies to it or it went by" : "asked for",
                 engine_camera_dock_moved() - s_moved);
        }
    }
    if (was.chase && !a.chase && s_lines.take(120)) {
        LOGI("vr: 1.0.1 the car chase is over after %.1f s: %d cars asked for and followed by the next", now - s_from, s_ridden);
    }
}

// 1.0.1 (item 60): how long each of the game's quick-time events has his hands, triggers and sticks alone (qte.h QteAlone), with a line
// as one that is over or stands still gives them back (up to 1.0.0 it kept them until the game hid it, however long).
bool qte_let_go(QteAlone& gate, int kind, std::uint32_t seen, bool over, double limit, double now) {
    const bool was = gate.let_go();
    const bool alone = gate.step(kind, seen, over, limit, now);
    if (gate.let_go() && !was) {
        TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 qte: widget %d %s and the game still shows it: his hands, triggers and sticks are his again "
                        "(a trigger still answers it)", kind, over ? "is over (answered or failed)" : "stands still");
    }
    return alone;
}
TapSeen qte_alone_taps(TapSeen s, double now) {
    static QteAlone s_gate;
    s.alone = qte_let_go(s_gate, s.kind, taps_seen(s), s.done || s.failed, taps_still(s.kind), now);
    return s;
}
QteSeen qte_alone_arrow(QteSeen s, double now) {
    static QteAlone s_gate;
    const int widget = s.swipe == kQteSwipe ? 27 : s.swipe == kQteSwipes ? 33 : 0;
    s.alone = qte_let_go(s_gate, widget, arrow_seen(s), s.over, kQteStillArrow, now);
    return s;
}
bool qte_alone_mash(int widget, int gauge, double now) {
    static QteAlone s_gate;
    return qte_let_go(s_gate, widget, static_cast<std::uint32_t>(gauge), gauge > 99, kQteStillTaps, now);
}
// What of a boss's his pull answers, wherever the hands point (the HUD pointer leaves the triggers to it).
bool boss_asks(const PadAsks& a) { return (a.boss_target && a.boss_live && a.boss_fight == 1) || a.tutorial_step == 0x21; }

// 1.0.1 (item 60) a boss's fight told: a line as it begins and ends and at each change of what the game takes from him in it. Nothing
// pops up in the fight (the owner's rule): what works in it is told on the retry screen after it was lost (boss_cards.h).
void boss_told(const MotionInput& in, const MotionEvents& mev, double now) {
    static PadAsks s_was;
    static double s_from = -1, s_gone = -1;
    static int s_who = 0;
    static LogRoom s_lines;
    static long s_asked = 0, s_pulls = 0, s_blows = 0;
    static bool s_fight_was = false;
    const PadAsks& a = in.asks;
    // (his own fight's number stays set until the level loads again, 0x32b970: through the chase after it too. 3: MainMission003's alone)
    const int who = a.boss_bar != 0 ? a.boss_bar : (a.boss_fight == 1 && (in.fighting || a.boss_target)) || a.control == 20 ? 1 : a.boss_target ? 3 : 0;
    const auto line = [&](const char* what) {
        if (!s_lines.take(300)) return;
        LOGI("vr: 1.0.1 boss: %s, %s (%.1f s in; own fight %d, control type %d, sign %d%s%s, moves the quest takes away 0x%x, fighting %d; "
             "asked for his sign %ld times, webs %ld, blows %ld)", boss_name(s_who), what, s_from >= 0 ? now - s_from : 0.0, a.boss_fight,
             a.control, a.boss_target ? 1 : 0, a.boss_target && !a.boss_live ? " left standing" : "",
             a.boss_target && a.boss_fight != 1 && g_first_person && quest::length(in.boss_way[0]) < 0.5f ? " (his place not found: the stick's click alone)" : "", a.taken, in.fighting ? 1 : 0, s_asked,
             s_pulls, s_blows);
    };
    s_asked += mev.point_taken[0] || mev.point_taken[1] ? 1 : 0;
    s_pulls += mev.thwipped[0] + mev.thwipped[1];
    s_blows += mev.punched[0] + mev.punched[1];
    if (who != 0) s_gone = -1;
    else if (s_who != 0 && s_gone < 0) s_gone = now;
    if (who != 0 && who != s_who) {
        s_who = who, s_from = now;
        s_asked = s_pulls = s_blows = 0;
        line("his fight begins");
    } else if (s_who != 0 && who == 0 && now - s_gone > 3.0) {
        line("his fight is over, or lost");
        s_who = 0, s_from = -1;
    } else if (s_who != 0) {
        if (a.boss_target != s_was.boss_target) line(a.boss_target ? "the sign on him is up" : mev.point_taken[0] || mev.point_taken[1] ? "the sign taken" : "the sign gone");
        else if (a.boss_target && a.boss_live != s_was.boss_live) line(a.boss_live ? "the sign counts" : "the sign no longer counts: his webs are his");
        if (a.control != s_was.control) line("another control type");
        if (a.taken != s_was.taken) line("other moves taken away");
        if (a.tied != s_was.tied) line(a.tied ? "his web holds him" : "free of his web");
        if (in.fighting != s_fight_was) line(in.fighting ? "in the fight" : "out of the fight");
    }
    s_was = a;
    s_fight_was = in.fighting;
}

// ... and the card on the retry screen (Hints on), gone as he plays on.
void boss_card(const PadAsks& a, bool play, bool menus, double now) {
    static BossCards s_cards;
    char screen[48];
    const bool retry = menus && !play && game_screen(screen) && retry_screen(screen);
    const int card = s_cards.step(a, play, in_combat(now) || (play && player_fighting()), retry, g_first_person, now);
    if (card != kCardNone) {
        LOGI("vr: 1.0.1 boss: his fight was lost (%s): card %d of what works in it%s", screen, card, g_settings.hints ? "" : " not shown: Hints are off");
        if (g_settings.hints) g_menu.note(boss_card_text(card, s_cards.first_person()), BossCards::kSeconds, now, "boss_card");
    }
    if (!s_cards.up() || g_opts_shown) g_menu.moment_over("boss_card");
}

// 1.0.1 (item 60): what of the port's own keeps his hands, triggers or sticks from the game, told once it has for 5 s, and as it ends.
void held_back_told(const MotionInput& in, bool phone, bool hold, double now) {
    static double s_since[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    static bool s_told[10] = {};
    static LogRoom s_lines;
    const bool on[10] = {in.pointer_trigger, in.taps.kind != kTapNone && in.taps.alone, in.qte.swipe != 0 && in.qte.alone,
                         in.tap_fast && in.tap_fast_alone, in.asks.photo, in.asks.chase, in.asks.boss_target && in.asks.boss_live && in.asks.boss_fight == 1,
                         in.asks.falling && in.a_prompt, phone, hold};
    static const char* const kWhat[10] = {"the pointer (the triggers)", "the circles, the bars (hands, triggers)", "a swipe arrow (the right stick)",
                                          "the tap-fast mash (the triggers)", "the photo mode", "the car chase (the triggers)", "a boss's sign (the triggers)",
                                          "someone falling (the triggers)", "his phone (its hand, the triggers, the buttons)", "the game holds its play (a card, a scene)"};
    for (int i = 0; i < 10; i++) {
        if (!on[i] || !in.play) {
            if (s_told[i] && s_lines.take(200)) LOGI("vr: 1.0.1 held back: over after %.1f s: %s", now - s_since[i], kWhat[i]);
            s_since[i] = -1, s_told[i] = false;
            continue;
        }
        if (s_since[i] < 0) s_since[i] = now;
        if (!s_told[i] && now - s_since[i] > 5.0) {
            s_told[i] = true;
            if (s_lines.take(200)) {
                LOGI("vr: 1.0.1 held back for 5 s: %s (fighting %d, boss %s, tap widget %d, arrow %d, tutorial step 0x%x)", kWhat[i],
                     in.fighting ? 1 : 0, boss_name(in.asks.boss_bar), in.taps.kind, in.qte.swipe, in.asks.tutorial_step < 0 ? 0 : in.asks.tutorial_step);
            }
        }
    }
}

// 0.6.6 what the game waits for from its pad in play (pad_asks.h), as it comes up and as it is answered: felt, how the first
// time, and a line in the log for each change (the whole game is proven from its code; these lines show it on the headset).
void pad_asks_told(const MotionInput& in, const MotionEvents& mev, double now) {
    static PadAsks s_was;
    static std::uint32_t s_buttons = 0;
    static LogRoom s_lines;
    const PadAsks& a = in.asks;
    for (int h = 0; h < 2; h++) {
        if (mev.point_taken[h] || mev.shutter[h]) clip(h, now, 0.60f, 0.03f, 0.06f, kFeelSwing);
        if (mev.point_taken[h]) thwip_shown(h, now);
        if (mev.skill_pressed) clip(h, now, 0.35f, 0.02f, 0.03f, kFeelSwing);
        if (a.point == kPointCar && s_was.point != kPointCar) clip(h, now, 0.20f, 0.02f, 0.03f, kFeelSwing);
    }
    chase_told(a, s_was, mev, now);
    // 1.0.1 (item 59 D, rev_world): a hint of these is asked for as long as its sign is up, not in its first frame alone: with
    // another up in that very frame it never came for this car, this fall, this QTE (VrMenu shows it once)
    if (a.point == kPointCar && !a.chase) {
        g_menu.hint("hint_chase_101", "A car to ride: look at it, point an open hand at it and pull that trigger, your web takes "
                    "you there. Your hands tick when one is in reach. In a car chase any pull does it, a fist's, a punch or A too. "
                    "In third person: click the right stick.", now, true);
    }
    if (a.point == kPointStill && !in.fighting) {  // 1.0.1 (item 48)
        g_menu.hint("hint_dock_101", "The sign on a helicopter: point an open hand at it and pull that trigger, your web zips you "
                    "onto it. The right stick's click does it too (in third person the click).", now, true);
    }
    // 1.0.1 (item 59 D, world_told.h): only while their own sign is up (HUD button 3), gone as it goes: the quests' bit alone stays
    // set for good, and any A button near him (the Survey sign) then said "Falling!"
    const bool fall_sign = someone_falls(a.falling, hud_a_buttons()) &&
                           fall_point([](std::uint32_t at, std::uint32_t& v) { return guest_read(at, &v, 4); }, kGameLoadBias) != 0;
    if (fall_sign) {
        g_menu.hint("hint_fall_066", "Falling! Look at them and pull a trigger with that hand open: your web takes you there in "
                    "time. A does the same.", now, true);
    }
    // 1.0.1 (item 53, review86): each of those three is about a prompt up now: it goes as the prompt goes (vr_menu.h moment)
    if (a.point != kPointCar) g_menu.moment_over("hint_chase_101");
    if (a.point != kPointStill) g_menu.moment_over("hint_dock_101");
    if (!fall_sign) g_menu.moment_over("hint_fall_066");
    static bool s_falling = false;  // (the log line's own edge)
    if (a.falling && in.a_prompt && !s_falling) {  // 1.0.1 (item 60): by its own sign alone (button 3, 0x8)
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 someone falls: an open hand's trigger is A until they are caught (buttons of A 0x%05x)", hud_a_buttons());
    }
    s_falling = a.falling && in.a_prompt;
    if (a.dialog && !s_was.dialog) {
        g_menu.hint("hint_dialog_066", "They go on talking when you press A, or point at the screen and pull the trigger. A tap of "
                    "Menu skips it all.", now);
    }
    static double s_photo_hint = -10;  // (asked again: SideMission086 wants it beside a fight, where no hint shows)
    if (a.photo_wanted && now - s_photo_hint > 1.0) {
        s_photo_hint = now;
        g_menu.hint("hint_photo_066", "A photo: hold the left stick clicked and press Y, look at what belongs in the picture, and "
                    "pull a trigger. B puts the camera away.", now);
    }
    if (a.skill && !s_was.skill) {
        g_menu.hint("hint_skill_066", "This takes a skill you do not have yet. Press A here to open your skills.", now);
    }
    const std::uint32_t buttons = hud_a_buttons();
    const bool taken = mev.point_taken[0] || mev.point_taken[1];
    const bool changed = a.card != s_was.card || a.dialog != s_was.dialog || a.photo != s_was.photo || a.photo_wanted != s_was.photo_wanted ||
                         a.skill != s_was.skill || a.point != s_was.point || a.point_left != s_was.point_left ||
                         a.chase != s_was.chase || a.boss_target != s_was.boss_target || a.items != s_was.items || a.falling != s_was.falling ||
                         buttons != s_buttons;
    if ((changed || taken || mev.shutter[0] || mev.shutter[1] || mev.skill_pressed) && s_lines.take(400)) {
        LOGI("vr: the game waits for: buttons of A 0x%05x%s%s%s%s%s%s%s%s%s%s%s", buttons, a.falling ? ", someone falls" : "", a.dialog ? ", the next line (A)" : a.card ? ", a card (A)" : "",
             a.photo ? ", the photo mode" : "", a.photo_wanted ? ", a photo" : "", a.items ? ", a quick item" : "",
             a.skill ? ", the quest's skill button" : "", a.chase ? ", the chase from car to car" : "",
             a.point == kPointCar ? (a.point_left ? ", a car (left, L1)" : ", a car (right, R1)")
                                  : a.point == kPointStill ? ", a still point (R1)" : "",
             a.boss_target ? ", a boss's target (R1)" : "",
             taken ? "; taken" : mev.shutter[0] || mev.shutter[1] ? "; the shutter" : "", mev.skill_pressed ? "; A opens the skills" : "");
    }
    // 0.6.7 (tuto41, pad_asks.h TutorialWants): a tutorial step up and what it waits for from the hands; a trigger or A that a
    // step waiting for the jump took as R2 (a tick in that hand)
    if (a.tutorial_step != s_was.tutorial_step && s_lines.take(400)) {
        if (a.tutorial_step >= 0) {
            LOGI("vr: the tutorial's step 0x%x is up: it waits for %s%s", a.tutorial_step, tutorial_wants_name(a.tutorial),
                 a.tutorial != kTutNone ? " (the HUD pointer leaves the triggers to it)" : "");
        } else {
            LOGI("vr: the tutorial's step 0x%x is over", s_was.tutorial_step);
        }
    }
    // 0.6.7: taught in play, once each (never in a fight: the menu holds hints then): the tutorial's cards a trigger answers now
    // (the cards' own texts name the pad's button, which works too)
    if (a.tutorial != s_was.tutorial) {
        // 1.0.1 (item 53): the step before is answered: its hint waits no more
        if (s_was.tutorial == kTutJump) g_menu.done("hint_tut_jump_067");
        if (s_was.tutorial == kTutCard) g_menu.done("hint_tut_card_067");
        if (s_was.tutorial == kTutMap) g_menu.done("hint_tut_map_067");
        if (a.tutorial == kTutJump) {
            g_menu.hint("hint_tut_jump_067", "The tutorial waits for the jump or the swing: pull either trigger, aimed anywhere, "
                        "or press A.", now);
        } else if (a.tutorial == kTutCard) {
            g_menu.hint("hint_tut_card_067", "A tutorial card waits for its button: pull a trigger to answer it, or press A.", now);
        } else if (a.tutorial == kTutMap) {
            g_menu.hint("hint_tut_map_067", "The map's card waits: pull a trigger to open the map, or press Menu.", now);
            LOGI("vr: the tutorial's map card is up: the map is %s", g_settings.minimap == 1 ? "on the wrist only" : "on the HUD, by the option");
        }
    }
    if (mev.tutorial_r2_by >= 0) {
        static int s_r2_lines = 0;
        if (s_r2_lines < 40) {
            s_r2_lines++;
            LOGI("vr: the tutorial's step 0x%x took %s as R2 (the jump, the swing)", a.tutorial_step,
                 mev.tutorial_r2_by == 2 ? "A" : mev.tutorial_r2_by == 0 ? "the left trigger" : "the right trigger");
        }
        for (int h = 0; h < 2; h++) {
            if (mev.tutorial_r2_by == h || mev.tutorial_r2_by == 2) clip(h, now, 0.35f, 0.02f, 0.03f, kFeelSwing);
        }
    }
    if (mev.skill_pressed) g_menu_cause.set("A on the quest's skill button (its skills page)", now);  // 0.6.8 (move46)
    // 0.6.7 (session 42): a card's tap by a trigger (or Tutorial_4's right stick): A's press or a tap of Menu (a tick)
    if (mev.tutorial_tap_by >= 0) {
        if (a.tutorial == kTutMap) g_menu_cause.set("the tutorial's minimap card (a trigger: Menu)", now);  // 0.6.8 (move44)
        static int s_tap_lines = 0;
        if (s_tap_lines < 40) {
            s_tap_lines++;
            LOGI("vr: the tutorial's step 0x%x took %s as its tap (%s)", a.tutorial_step,
                 mev.tutorial_tap_by == 2 ? "the right stick" : mev.tutorial_tap_by == 0 ? "the left trigger" : "the right trigger",
                 a.tutorial == kTutMap ? "Menu: the minimap" : "A");
        }
        for (int h = 0; h < 2; h++) {
            if (mev.tutorial_tap_by == h) clip(h, now, 0.35f, 0.02f, 0.03f, kFeelSwing);
        }
    }
    s_was = a;
    s_buttons = buttons;
}

// The game's screen, when it changes (the log): what came up, in play and out of it. Whether it is the mail.
bool game_screen_told() {
    static char s_name[48] = {};
    static LogRoom s_lines;
    static bool s_mail = false;
    char name[48];
    if (!game_screen(name) || std::strcmp(name, s_name) == 0) return s_mail;
    std::memcpy(s_name, name, sizeof s_name);
    s_mail = std::strstr(name, "SideMissionMail") != nullptr;
    if (s_lines.take(300)) {
        LOGI("vr: the game's screen: %s", name);
    }
    return s_mail;
}

// The room's point of a world one (lin is a turn times the scale: its inverse is its transpose over the scale squared),
// and the world's of a room one.
Vec3 room_of(const WorldFromRoom& w, const float p[3]) {
    const float s2 = std::max(1e-6f, w.scale * w.scale);
    const float d[3] = {p[0] - w.t[0], p[1] - w.t[1], p[2] - w.t[2]};
    return Vec3{(w.lin[0] * d[0] + w.lin[3] * d[1] + w.lin[6] * d[2]) / s2,
                (w.lin[1] * d[0] + w.lin[4] * d[1] + w.lin[7] * d[2]) / s2,
                (w.lin[2] * d[0] + w.lin[5] * d[1] + w.lin[8] * d[2]) / s2};
}
void world_of(const WorldFromRoom& w, const Vec3& p, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = w.lin[3 * i] * p.x + w.lin[3 * i + 1] * p.y + w.lin[3 * i + 2] * p.z + w.t[i];
}

// 1.0.1 (item 40, vr/engage.h) the game's engage prompt ("B": enemies near, the fight not begun) for the motion: up, and whether
// each hand's line goes toward those enemies (their places not read: level and ahead). Not while the phone is in his hand, the
// game holds its play or shows the shot from its own camera; a web of his own needs first person, a punch does not.
int g_engage_known = 0;  // (how many of them were placed, for the log)
// (review98: both ask BEFORE the game's step, so the room's map is the last step's: overlay_world() is not there yet. With it no enemy was
// ever placed: the engage sign took any level hand, and in a fight a held trigger was never a long web)
WorldFromRoom room_before_step(const quest::FrameInfo& fi, const glx::Camera& cam);  // (people_play.inl)
void engage_asks(MotionInput& in, const quest::FrameInfo& fi, const glx::Camera& cam) {
    in.engage = !g_phone_held && !g_phone_linger && !engine_camera_play_held() && !g_at_game_cam && hud_engage_prompt();
    if (!in.engage || !g_first_person) return;
    constexpr int kMost = 16;
    float at[kMost][3];
    Vec3 who[kMost];
    const WorldFromRoom w = room_before_step(fi, cam);
    const int n = w.valid ? near_enemies(at, kMost) : 0;
    for (int i = 0; i < n; i++) who[i] = room_of(w, at[i]);
    g_engage_known = std::max(0, n);
    const float yaw = quest::tracking_yaw(fi.head.orientation);
    for (int h = 0; h < 2; h++) {
        if (!fi.hand_valid[h]) continue;
        const Vec3 fwd = quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1});
        in.engage_at[h] = n > 0 ? engage::toward(fi.hand_aim[h].position, fwd, who, n)
                                : engage::level_ahead(fwd, Vec3{-std::sin(yaw), 0, -std::cos(yaw)});
    }
}

// 1.0.1 (session 93, vr/web_hold.h) the long web out of a fight: his enemies' places in the room, whether the world has something a
// web can hold along each hand's line past them (asked of the game's step, kept a moment), whether he may leave this fight.
Vec3 g_foes[16];
web_hold::Seen g_probe_seen[2];
long g_probe_id[2] = {0, 0}, g_probe_asked = 0;
long g_long_webs[4] = {};  // since the 10 s line: at the pull, held, let go at once (a tap), A's way out
void fight_long_asks(MotionInput& in, const quest::FrameInfo& fi, const glx::Camera& cam, double now) {
    const bool on = in.fighting && g_settings.fight_long_web && g_settings.web_taps && g_settings.gestures && g_first_person &&
                    !g_opts_shown && in.asks.tutorial == kTutNone && !engine_camera_play_held() && !g_at_game_cam;
    in.fight_exit = on && combat_leave_state().may;
    const WorldFromRoom w = on ? room_before_step(fi, cam) : WorldFromRoom{};
    float at[16][3], me[3];
    const int n = on && w.valid ? near_enemies(at, 16) : -1;
    for (int i = 0; i < n; i++) g_foes[i] = room_of(w, at[i]);
    in.foes = g_foes;
    in.foe_n = n;
    const bool ask = in.fight_exit && n >= 0 && g_up_known && player_position(me);
    const float none[3] = {0, 0, 0};
    for (int h = 0; h < 2; h++) {
        const Vec3 fwd = quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1});
        const bool past = ask && fi.hand_valid[h] && web_hold::aim_of(fi.hand_aim[h].position, fwd, g_foes, n, false) >= web_hold::kPast;
        if (!past) {
            web_probe_ask(h, false, none, none, none, 0, 1);
            continue;
        }
        if (g_settings.web_attach != 1 && g_physics_on) {  // (Webs attach: Anywhere: it holds in the air too)
            in.web_there[h] = true;
            continue;
        }
        float from[3], tip[3], way[3], up[3] = {0, 0, 0}, heard[3];
        world_of(w, fi.hand_aim[h].position, from);
        world_of(w, fi.hand_aim[h].position + fwd, tip);
        const float sc = std::max(1.0f, g_settings.world_scale);
        const float len = std::sqrt((tip[0] - from[0]) * (tip[0] - from[0]) + (tip[1] - from[1]) * (tip[1] - from[1]) +
                                    (tip[2] - from[2]) * (tip[2] - from[2]));
        for (int i = 0; i < 3; i++) way[i] = (tip[i] - from[i]) / std::max(len, 1e-3f);
        up[g_up_axis] = g_up_sign;
        bool there = false;
        long id = 0;
        if (web_probe_heard(h, heard, there, id) && id != g_probe_id[h]) {
            g_probe_id[h] = id;
            g_probe_seen[h].heard(now, Vec3{heard[0], heard[1], heard[2]}, there);
        }
        in.web_there[h] = g_probe_seen[h].ask(now, Vec3{way[0], way[1], way[2]});
        web_probe_ask(h, true, from, way, up, me[g_up_axis] * g_up_sign, sc);
        g_probe_asked++;
    }
}

// ... after the motion: the game asked to let him go, and the log.
void fight_long_told(const MotionEvents& mev, const MotionInput& in) {
    combat_leave_frame(mev.fight_leave, in.fighting && g_settings.fight_long_web);
    static LogRoom s_lines;
    static bool s_a = false;
    for (int h = 0; h < 2; h++) {
        if (mev.tap_late[h]) g_long_webs[2]++;
        if (mev.web_long[h] == 0) continue;
        g_long_webs[mev.web_long[h] - 1]++;
        if (s_lines.take(100)) {
            LOGI("vr: 1.0.1 hands: the long web over the web shot (the %s hand %s; %d enemies near)", h == 0 ? "left" : "right",
                 mev.web_long[h] == 1 ? "points clear of them all" : "held, past them all", in.foe_n);
        }
    }
    const bool a = mev.fight_leave && !g_motion.fight_web(0) && !g_motion.fight_web(1);
    if (a && !s_a) g_long_webs[3]++;
    s_a = a;
}

// ... the first time told, and what started a fight and how soon it was on, in the log.
void engage_told(const MotionEvents& mev, const MotionInput& in, double now) {
    static double s_asked = -1;
    static LogRoom s_lines;
    if (in.engage && in.asks.tutorial == kTutNone) {
        g_menu.hint("hint_engage_101", "Enemies near (the game's B prompt): throw a punch, or point an open hand at them and pull "
                    "its trigger, and the fight begins. B does it too.", now, true);
    }
    if (!in.engage) g_menu.moment_over("hint_engage_101");  // (1.0.1 item 53: the prompt gone, its hint too)
    for (int h = 0; h < 2; h++) {
        if (mev.engaged[h] == 0) continue;
        if (s_asked < 0) s_asked = now;
        if (s_lines.take(60)) {
            LOGI("vr: 1.0.1 the engage prompt is up: %s of the %s hand starts the fight (B; %d enemies placed near)",
                 mev.engaged[h] == 1 ? "a punch" : "a web toward them", h == 0 ? "left" : "right", g_engage_known);
        }
    }
    if (s_asked < 0 || (!in.fighting && now - s_asked <= 1.5)) return;
    if (s_lines.take(120)) {
        if (in.fighting) LOGI("vr: 1.0.1 ... the fight is on %.2f s after", now - s_asked);
        else LOGI("vr: 1.0.1 ... no fight %.1f s after (the prompt is %s)", now - s_asked, in.engage ? "still up" : "gone");
    }
    s_asked = -1;
}

// ---- 1.0.1 (item 51; vr/combat_contact.h, combat_moves.h, combat_marks.h; the owner: "proper physics based/gesture based combat
// mapped to every possible move the game has ... directional arrows ... circle hit points on enemies ... fists actually make impact
// with body"): the input side's frame. Before the pad's frame (combat51_inputs): the near enemies' bodies (read after the last
// step, in the room: overlay_world() is a step's map only once the game has drawn it) and the live spider-sense warnings go to
// the motion; the prompts' gate. After it (combat51_after_pad): his fists' contacts (g_combat_contact), a strike circle met, the
// warnings answered. After the game's step (combat51_after_step): the enemies his blows landed on (the next arrow, a clean run's
// circle, a blow that landed with no touch: the contact by the game), the new warnings, the bodies, the circle's more damage.
// Drawn (combat51_marks): the arrows, circles and counter cues on them. Each part its own option; all off, or no fight near:
// nothing read, nothing drawn (1.0.0's).
CombatContact g_combat_contact[2];  // SHARED (combat_contact.h): each hand's contact this frame, for the feedback side
CombatCue g_combat_cue;             // SHARED (combat_cue.h): a prompt answered this frame, for the feedback side
struct Combat51 {
    static constexpr int kBodies = 4;
    bool danger_gate = false;  // 1.0.1 (item 99): the game's own dodge arrow is up and nothing else: the danger's sign alone may show
    int qte_side = -1;         // ... and the way it points (WarnSide), -1: none up
    bool dive_gate = false;    // ... an air attack may begin (in the air, on a web: the other gate is shut there)
    EnemyBody bodies[kBodies];
    int body_count = 0;
    long input_frame = -1;  // the frame combat51_inputs last ran in (none: the VR options up, unfocused: all off)
    bool active = false;    // first person, play, a fight near (or the engage prompt), one of the options on
    bool gate = false;      // the prompts may show (combat_moves.h prompt_gate)
    moves::FlowPlan flow;
    moves::FlowIn fin;
    moves::Circles circles;
    moves::Warnings warns;
    double fin_since = -1;                  // the finisher prompt up since
    // session 87: a circle the blow on its way goes to, though his fist stops short of him (the game's lunge carries it): his
    // enemy's health before the step it may land in; and the log's: the blows whose throw was not the newest, how far short of the
    // body the fists stopped, circles met so
    int aim_enemy = -1;
    float aim_health = -1;
    Vec3 eye, neck;
    long not_newest = 0, short_n = 0, aim_circles = 0;
    double short_sum = 0;
    float short_most = 0;
    bool gate_was = false, active_was = false;
    double line_at = 0;
    long frames = 0, contacts = 0, by_game = 0, landed = 0, clean = 0, counters = 0, blocks = 0, guards = 0, slams = 0, finishers = 0,
         fin_wait = 0, warns_seen = 0, warns_answered = 0, warns_hit = 0, from_joints = 0, from_place = 0, circles_met = 0;
    double cost_ms = 0, cost_most = 0;
    // the hints, only for what he has not done yet (item 53)
    bool used_counter = false, used_finisher = false;
    long missed_warns = 0, eaten_jabs = 0, arrow_blows = 0, arrow_clean = 0;  // (blows landed while an arrow showed)
};
Combat51 g_c51;

bool fight_signs_on();  // (vr/fight_play.inl)
bool fight_downed();
bool fight_dives();
bool fight_dive_takes(double now);
void fight_dive_fists(double now);
bool fight_mashes();
void fight_mash(int gauge, double now);
bool c51_options() {
    return g_settings.combat_contact || g_settings.counter_strike || g_settings.combat_prompts || g_settings.strike_circles || fight_signs_on();
}
const EnemyBody* c51_body(int id) {
    for (int i = 0; i < g_c51.body_count && id >= 0; i++) {
        if (g_c51.bodies[i].id == id) return &g_c51.bodies[i];
    }
    return nullptr;
}
void c51_cue(int kind, bool ok, int hand, int enemy) {  // (one a frame: a counter over a circle over an arrow)
    if (g_combat_cue.on && g_combat_cue.kind >= kind) return;
    g_combat_cue = CombatCue{true, kind, ok, hand, enemy};
}

// 1.0.1 (item 99, vr/fight_play.inl)
void fight_signs_step(bool on, const WorldFromRoom& w, const quest::FrameInfo& fi, double now);
void fight_signs_pad(const MotionEvents& mev, const quest::FrameInfo& fi, double now);
void fight_began(int skill, double now);
int fight_signs_marks(CombatMark* m, int n, const marks::MarkIn& in, const quest::FrameInfo& fi, bool gate, bool danger, double now);
void fight_hit(int id, const blows::Throw* t, double now);
void fight_sounds(JNIEnv* env);
void fight_signs_line(double now);

void combat51_inputs(MotionInput& in, const moves::GateIn& g, bool near_fight, double now) {
    for (auto& c : g_combat_contact) c = CombatContact{};
    g_combat_cue = CombatCue{};
    Combat51& s = g_c51;
    s.input_frame = g_frames;
    s.active = c51_options() && g.first_person && g.play && near_fight && !g.menus && !g.cutscene && !g.game_cam && !g.phone;
    s.gate = s.active && moves::prompt_gate(g);
    s.danger_gate = s.active && !s.gate && moves::danger_gate(g);  // (item 99)
    s.qte_side = s.danger_gate ? in.qte.side : -1;
    if (!s.danger_gate) hide_blow_arrow(false);
    // the hooks note the warnings during the coming step (the counter by a blow toward him, the cue on him)
    sense_warn_watch(s.active && (g_settings.counter_strike || g_settings.combat_prompts));
    s.warns.expire(now);
    if (!s.active) {
        s.body_count = 0;
        s.warns.n = 0;
    }
    s.fin_since = in.finisher_prompt ? (s.fin_since < 0 ? now : s.fin_since) : -1.0;
    s.fin = moves::FlowIn{};
    s.fin.shown = s.gate && g_settings.combat_prompts;
    s.fin.target = s.active ? combat_target_id() : -1;
    if (const EnemyBody* t = c51_body(s.fin.target)) {
        s.fin.target_down = t->down;
        s.fin.target_air = t->air;
    }
    s.fin.finisher = in.finisher_prompt && g_settings.finisher_motion;  // (off: any punch does it, no slam shown)
    s.fin.mash = in.tap_fast && in.tap_fast_alone;  // (1.0.1, item 60: not one that stands still)
    s.flow.look(s.fin, now);
    s.circles.step(now, s.gate && g_settings.strike_circles);
    if (s.active && g_settings.combat_contact) {
        in.bodies = s.bodies;
        in.body_count = s.body_count;
    }
    if (s.active && g_settings.counter_strike) in.warns = s.warns;
    in.downed = s.active && fight_downed();  // 1.0.1 (item 99)
    s.dive_gate = s.active && !g.qte && !g.mash && !g.card && !g.tutorial && !g.photo && !g.chase && !g.climbing && !g.boss_target && !in.finisher_prompt;
    in.dives = s.dive_gate && fight_dive_takes(now);
    fight_mash(s.active && !s.gate && moves::mash_gate(g) ? g.mash_gauge : -1, now);
    if (s.gate != s.gate_was) {
        static LogRoom s_lines;
        if (s_lines.take(80)) {
            LOGI("vr: 1.0.1 combat: the prompts on the enemies %s", s.gate ? "may show (a fight in first person, nothing of the "
                 "game's own up)" : "are off (no fight, or a cutscene, menu, the phone, a QTE, a card, a swing or a climb)");
        }
        s.gate_was = s.gate;
    }
}

// 1.0.1 (item 88): a strike circle that ran out: how near a fist of his came to it
void told_circle(const Combat51& s, const quest::FrameInfo& fi, double now) {
    static playlog::Cap s_cap{20};
    static double s_since = -1;
    static float s_near = 9;
    static long s_met = 0;
    const moves::Circle& c = s.circles.c;
    if (c.on) {
        if (c.since != s_since) s_since = c.since, s_near = 9, s_met = s.circles_met;
        if (const EnemyBody* b = c51_body(c.enemy)) {
            const Vec3 mid = marks::part_point(*b, c.part, fi.head.position);
            for (int h = 0; h < 2; h++) {
                if (fi.hand_valid[h]) s_near = std::min(s_near, quest::length(fi.hand_grip[h].position - mid));
            }
        }
    } else if (s_since >= 0) {
        if (s.circles_met == s_met && s_cap.take(now)) {
            LOGI("vr: 1.0.1 combat: the strike circle on enemy %d ran out after %.1f s: the nearest fist %.0f cm off", c.enemy, now - s_since, static_cast<double>(s_near) * 100.0);
        }
        s_since = -1;
    }
}

void combat51_after_pad(const MotionEvents& mev, const quest::FrameInfo& fi, double now) {
    Combat51& s = g_c51;
    if (mev.finisher_by != 0) {
        s.finishers++;
        s.used_finisher = s.used_finisher || mev.finisher_by != moves::kFinPunch;
        TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 combat: the finisher (the game's A prompt, up %.2f s) by %s",
                        s.fin_since >= 0 ? now - s.fin_since : 0.0, moves::finisher_name(mev.finisher_by));
    }
    if (mev.finisher_wait) {
        s.fin_wait++;
        s.eaten_jabs++;
        for (int h = 0; h < 2; h++) {  // (session 87: a dull tap in that hand: not this one; it was no sign at all)
            if (mev.stroke[h] != moves::kStrokeNone && s.active && g_settings.combat_prompts) c51_cue(kCueArrow, false, h, s.fin.target);
        }
        TVR_LOG_LIMITED(30, kInfo, "vr: 1.0.1 combat: a light jab at the finisher prompt (up %.2f s): not yet (both fists slammed "
                        "down, a hard blow, an uppercut or a hammer blow does it; any punch once it has been up 1 s)",
                        s.fin_since >= 0 ? now - s.fin_since : 0.0);
    }
    if (mev.slam) s.slams++;
    told_circle(s, fi, now);
    if (!s.active) return;
    fight_signs_pad(mev, fi, now);  // 1.0.1 (item 99): before the warnings below are marked answered
    for (int h = 0; h < 2; h++) {
        const CombatContact& k = mev.contact[h];
        if (!k.on) continue;
        g_combat_contact[h] = k;
        s.contacts++;
        const EnemyBody* b = c51_body(k.enemy);
        static const char* const kParts[8] = {"body", "head", "chest", "stomach", "left arm", "right arm", "left leg", "right leg"};
        const char* part = kParts[k.part >= 0 && k.part < 8 ? k.part : 0];
        if (g_settings.strike_circles && s.gate && b != nullptr && s.circles.c.on &&
            s.circles.meet(k.enemy, k.point, marks::part_point(*b, s.circles.c.part, fi.head.position))) {
            g_combat_contact[h].is_circle = true;
            s.circles_met++;
            circle_bonus_ask(k.enemy, moves::kCircleShare, now);
            c51_cue(kCueCircle, true, h, k.enemy);
            TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 combat: a strike circle met (the %s fist on enemy %d's %s)", h == 0 ? "left" : "right",
                            k.enemy, part);
        }
        TVR_LOG_LIMITED(600, kInfo, "vr: 1.0.1 combat: the %s fist met enemy %d's %s at %.1f m/s, %.0f cm in (a %s; his body from %s)%s",
                        h == 0 ? "left" : "right", k.enemy, part, k.speed, k.depth * 100.0f, moves::stroke_name(k.stroke),
                        k.joints ? "his joints" : "his place", mev.contact_punch[h] ? ": the punch, at once" : "");
    }
    // the warnings answered: a counter by a blow or a block toward him (his), or a palm push, a dodge, the guard (all live ones)
    const bool aimed = mev.counter_enemy >= 0;
    if (aimed || mev.guard || mev.dodged || mev.countered[0] || mev.countered[1]) {
        const int hand = mev.countered[0] ? 0 : mev.countered[1] ? 1 : -1;
        for (int i = 0; i < s.warns.n; i++) {
            moves::Warn& w = s.warns.w[i];
            if (w.answered || now - w.at > moves::kWarnLive || (aimed && w.enemy != mev.counter_enemy)) continue;
            w.answered = true;
            s.warns_answered++;
            c51_cue(kCueCounter, true, hand, w.enemy);
        }
    }
    if (aimed) {
        const bool block = mev.blocked[0] || mev.blocked[1];
        s.counters++;
        s.blocks += block ? 1 : 0;
        s.used_counter = true;
        if (g_settings.strike_circles && s.gate && !combat_enemy_boss(mev.counter_enemy)) s.circles.open(mev.counter_enemy, now, 2);
        TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 combat: countered enemy %d by %s toward him (Y)", mev.counter_enemy,
                        block ? "a block" : "a blow");
    }
    if (mev.guard) {
        s.guards++;
        s.used_counter = true;
        TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.1 combat: both forearms up while warned: the block (Y)");
    }
}

// Session 87 (combat_blow.h): his throws of this frame into the ledger, with the arrow that stood, their strokes going on (the
// peak, the kind, the touch, how far the fist got) and the game's attacks as they began. Every frame, whatever the options are:
// the haptics, the hit-stop, the sparks and the arrows all ask it whose blow lands. After combat51_after_pad, before the step.
void combat_blows_frame(const MotionEvents& mev, const quest::FrameInfo& fi, double now) {
    Combat51& s = g_c51;
    s.eye = fi.head.position;
    const int arrow = s.input_frame == g_frames ? s.flow.want(s.fin, now) : moves::kArrowNone;
    const Vec3 neck = s.neck = fi.views_valid ? quest::neck_of(fi.head) : fi.head.position;
    for (int h = 0; h < 2; h++) {
        if (mev.punched[h]) g_blows.thrown(h, blows::kPunch, now, mev.stroke[h], mev.punch_peak[h], arrow);
        else if (mev.countered[h]) g_blows.thrown(h, blows::kCounter, now, mev.stroke[h], mev.punch_peak[h]);
        if (mev.thwipped[h]) g_blows.thrown(h, blows::kWeb, now);
        if (blows::Throw* t = g_blows.stroke_of(h, now)) {
            t->peak = std::max(t->peak, mev.stroke_peak[h]);
            if (mev.stroke_kind[h] != moves::kStrokeNone) t->stroke = mev.stroke_kind[h];
            if (fi.hand_valid[h]) {
                const Vec3 p = fi.hand_grip[h].position;
                const float out = quest::length(p - neck);
                if (contact::finite(p) && (!t->placed || out > t->out)) t->placed = true, t->fist = p, t->out = out;
            }
        }
        const CombatContact& k = g_combat_contact[h].on ? g_combat_contact[h] : mev.contact[h];
        if (k.on && k.by == kByTouch) g_blows.touched(h, k, now);
    }
    if (mev.guard || mev.dodged) g_blows.thrown(-1, blows::kCounter, now);
    if (mev.finisher_by != 0) {
        const int h = mev.finisher_by == moves::kFinSlam ? -1 : mev.stroke[1] != moves::kStrokeNone ? 1 : 0;
        g_blows.thrown(h, blows::kFinisher, now, h >= 0 ? mev.stroke[h] : 0, h >= 0 ? mev.punch_peak[h] : 0);
    }
}

// The game's attacks as they began since the last call: into the ledger (whose blow lands), and the attack button's logged.
void combat_begins_frame() {
    combat_speed::Began begun[8];
    const int nt = take_combat_begins(begun, 8);
    static long s_took_lines = 0;
    for (int i = 0; i < nt; i++) {
        fight_began(begun[i].skill, now_seconds());  // (item 99)
        g_tale.move(begun[i].skill, now_seconds());
        g_blows.begun(begun[i].skill, begun[i].from, begun[i].waited, begun[i].at, g_settings.combat_speed <= 0 || !g_first_person);
        if (begun[i].other) {
            if (blows::counter_skill(begun[i].skill) || blows::finisher_skill(begun[i].skill))
                TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 combat: the game's %s begins (skill %d)",
                                blows::counter_skill(begun[i].skill) ? "counter" : "finisher", begun[i].skill);
            TVR_LOG_LIMITED(1000, kInfo, "vr: 1.0.2 combat: %s begins (skill %d; combo %d)", tale::move_name(begun[i].skill), begun[i].skill, g_tale.combo);
            continue;
        }
        if (s_took_lines >= 1500) continue;
        s_took_lines++;
        if (begun[i].waited >= 0) {
            LOGI("vr: a punch became an attack (skill %d, %s; combo %d) %.0f ms after the throw (%.0f ms of it the game busy), by %s",
                 begun[i].skill, tale::move_name(begun[i].skill), g_tale.combo, begun[i].waited * 1000.0, std::max(0.0, begun[i].waited - begun[i].ready) * 1000.0,
                 combat_speed::from_text(begun[i].from));
        } else {
            LOGI("vr: an attack began with no throw of his (skill %d, %s; combo %d): the game's own (his state type %d)", begun[i].skill,
                 tale::move_name(begun[i].skill), g_tale.combo,
                 player_move_type());
        }
    }
}

// Whose blow the step's landing was (the throw whose attack ran), right after the step. The attack known before the step first (it
// may land and the next begin in one step); one that began in this very step only when that one had nothing left to land.
void combat_blow_landed(int hits_given, double now) {
    g_blow_now = hits_given > 0 ? g_blows.landing(now) : nullptr;
    if (hits_given > 0 && (g_blow_now == nullptr || g_blow_now->landed_at > 0)) {
        combat_begins_frame();
        if (blows::Throw* t = g_blows.landing(now_seconds()); t != nullptr) g_blow_now = t;
    }
    g_blow_first = g_blow_now != nullptr && g_blow_now->landed_at < 0;
    if (g_blow_now == nullptr) return;
    const blows::Throw& t = *g_blow_now;
    const blows::Throw* newest = g_blows.newest();
    const bool other = newest != nullptr && newest->at != t.at;
    g_blows.landed(g_blow_now, now);
    if (!g_blow_first || t.kind == blows::kWeb) return;
    g_c51.not_newest += other ? 1 : 0;
    static const char* const kKinds[4] = {"blow", "web", "counter", "finisher"};
    TVR_LOG_LIMITED(1000, kInfo, "vr: 1.0.1 combat: the %s's %s (a %s, %.1f m/s) landed %.0f ms after the throw%s", t.hand == 0
                    ? "left hand" : t.hand == 1 ? "right hand" : "two hands", kKinds[t.kind], moves::stroke_name(t.stroke), t.peak,
                    (now - t.at) * 1000.0, other ? " (another was thrown since: until 1.0.1 it was felt as that one's)" : "");
}

// Where a punch that touched nobody was going: the line on from where the fist got to, along the blow, on the game's target (a
// swing past him: the point of him nearest the fist). False: no such punch, or his body not known. `k.is_circle`: he aimed it at the
// strike circle of his (combat_contact.h aimed_on_body), lit before he threw.
bool c51_going_to(const blows::Throw& t, double now, CombatContact& k) {
    Combat51& s = g_c51;
    s.aim_enemy = -1;
    if (!g_settings.combat_contact || !s.active || t.kind != blows::kPunch || t.landed_at > 0 || !t.placed || !t.way_known) return false;
    const EnemyBody* b = c51_body(s.fin.target);
    if (b == nullptr) return false;
    contact::Hit hit = contact::line_on_body(t.fist, t.way, 1.3f, contact::kFist, *b);
    if (!hit.on) hit = contact::nearest_on_body(t.fist, *b);
    if (!hit.on) return false;
    k = CombatContact{};
    k.on = true;
    k.hand = t.hand;
    k.point = hit.point;
    k.normal = hit.normal;
    k.dir = t.way;
    k.speed = t.peak;
    k.enemy = b->id;
    k.part = hit.part;
    k.by = kByGame;
    k.stroke = t.stroke;
    k.joints = b->joints;
    const moves::Circle& c = s.circles.c;
    if (g_settings.strike_circles && s.gate && c.on && c.enemy == b->id && t.at >= c.since) {
        const contact::Hit aimed = contact::aimed_on_body(s.neck, t.fist, t.way, 1.3f, contact::kFist, *b);
        if (aimed.on && quest::length(aimed.point - marks::part_point(*b, c.part, s.eye)) <= moves::kCircleAimed) {
            k.is_circle = true;
            s.aim_enemy = b->id;
            if (!combat_enemy_health(b->id, s.aim_health)) s.aim_health = -1;
        }
    }
    return true;
}

// The arrow the blow answers: 1 its way, 0 another, -1 none stood (as he threw it, nor now).
int c51_arrow_answer(const blows::Throw& t, double now) {
    const Combat51& s = g_c51;
    if (!s.active || !s.fin.shown || t.kind != blows::kPunch || t.landed_at > 0) return -1;
    const int shown = t.arrow != moves::kArrowNone ? t.arrow : s.flow.want(s.fin, now);
    if (shown < moves::kArrowStraight || shown > moves::kArrowDown) return -1;
    return s.flow.answers(t.stroke, s.fin, now, t.arrow) ? 1 : 0;
}

void combat51_after_step(const GameEvents& ev, const quest::FrameInfo& fi, double now) {
    Combat51& s = g_c51;
    int ids[8];
    const int hits = take_hit_enemies(ids, 8);  // (taken every frame: nothing from outside a fight is kept)
    SenseWarn sw[8];
    const int nw = take_sense_warns(sw, 8);
    if (s.input_frame != g_frames) {  // (the VR options up, or unfocused: none of it)
        s.active = s.gate = false;
        for (auto& c : g_combat_contact) c = CombatContact{};
        g_combat_cue = CombatCue{};
        sense_warn_watch(false);
        hide_blow_arrow(false);  // (item 99)
    }
    // the hints, each once, and only while he has not done it himself (item 53); they wait for the fight's end
    if (g_settings.counter_strike && !s.used_counter && s.missed_warns >= 3) {
        g_menu.hint("hint_counter_strike_101", "A ring of short lines over an attacker: punch toward him, or raise both forearms before your face. A broken circle: lean the way its arrow points, or duck.", now);
    }
    if (g_settings.finisher_motion && !s.used_finisher && s.eaten_jabs >= 1) {
        g_menu.hint("hint_finisher_motion_101", "A finisher: raise both fists and slam them down, or throw a hard punch, an uppercut or a hammer blow. A light jab does it once the prompt has waited a second.", now);
    }
    if (g_settings.combat_prompts && s.arrow_blows >= 8 && s.arrow_clean == 0) {
        g_menu.hint("hint_combat_arrows_101", "In a fight the arrow on your target shows the next blow: a hook from the left or right, straight in, an uppercut. Three its way light a circle: hit it for more damage.", now);
    }
    if (s.active != s.active_was) {
        static LogRoom s_lines;
        if (s_lines.take(80)) {
            LOGI("vr: 1.0.1 combat: VR combat %s (fists hit bodies %d, counter by striking %d, finishers by motion %d, arrows %d, "
                 "strike circles %d)", s.active ? "on (a fight near, first person)" : "off", g_settings.combat_contact,
                 g_settings.counter_strike, g_settings.finisher_motion, g_settings.combat_prompts, g_settings.strike_circles);
        }
        s.active_was = s.active;
    }
    if (!s.active) {
        fight_signs_step(false, WorldFromRoom{}, fi, now);  // (item 99: nobody kept from this fight)
        circle_bonus_step(now);
        return;
    }
    const auto t0 = std::chrono::steady_clock::now();
    s.frames++;
    const WorldFromRoom w = overlay_world();
    const Vec3 neck = fi.views_valid ? quest::neck_of(fi.head) : fi.head.position;
    for (int i = 0; i < nw; i++) {
        moves::Warn a;
        a.enemy = sw[i].id;
        a.side = sw[i].side;
        a.at = now;
        if (sw[i].placed && w.valid) {
            Vec3 d = room_of(w, sw[i].from) - neck;
            d.y = 0;
            a.dist = quest::length(d);
            a.way = moves::flat_unit(d);
        }
        const int was = s.warns.n;
        s.warns.add(a);
        s.warns_seen++;
        if (s.warns.n != was) {
            TVR_LOG_LIMITED(400, kInfo, "vr: 1.0.1 combat: the Spider-Sense warns of enemy %d (its side %d; %s)", a.enemy, a.side,
                            quest::length(a.way) > 0.5f ? "placed" : "not placed: no counter by a blow toward him");
        }
    }
    // a blow taken: the warnings' moment is over (their cues go)
    if (ev.hits_taken > 0) {
        for (int i = 0; i < s.warns.n; i++) {
            moves::Warn& w2 = s.warns.w[i];
            if (w2.answered || now - w2.at > moves::kWarnLive) continue;
            w2.answered = true;
            s.warns_hit++;
            s.missed_warns++;
            c51_cue(kCueCounter, false, -1, w2.enemy);
        }
    }
    // the bodies (the next frame's contacts, this frame's marks)
    s.body_count = 0;
    if (w.valid && w.scale > 1e-3f) {
        EnemyJoints sk[Combat51::kBodies];
        const int n = enemy_skeletons(sk, Combat51::kBodies, 4.5f * w.scale);
        for (int i = 0; i < n; i++) {
            EnemyBody& b = s.bodies[s.body_count];
            b = EnemyBody{};
            const Vec3 feet = room_of(w, sk[i].feet);
            if (!contact::finite(feet)) continue;
            bool made = false;
            if (sk[i].from_joints) {
                Vec3 j[kJoints];
                for (int k = 0; k < kJoints; k++) j[k] = sk[i].ok[k] ? room_of(w, sk[i].joint[k]) : feet;
                made = contact::body_from_joints(j, sk[i].ok, feet, b);
            }
            if (!made) {
                contact::body_from_place(feet, sk[i].air, b);
                const float k = 100.0f / w.scale;  // (a man's size in this world's scale: World scale)
                if (std::fabs(k - 1.0f) > 0.02f) {
                    const auto sc = [&](Vec3& p) { p = feet + (p - feet) * k; };
                    for (int c = 0; c < b.count; c++) sc(b.cap[c].a), sc(b.cap[c].b);
                    sc(b.head), sc(b.chest), sc(b.stomach);
                    b.height *= k;
                }
            }
            b.id = sk[i].id;
            b.type = sk[i].type;
            b.air = sk[i].air;
            b.target = sk[i].target;
            (made ? s.from_joints : s.from_place)++;
            s.body_count++;
        }
    }
    fight_signs_step(fight_signs_on(), w, fi, now);  // 1.0.1 (item 99)
    // his blows landed (0x2be7fc's enemy): the next arrow; three its way: a circle; a blow with no touch: the contact by the game
    if (hits > 0) {
        int id = ids[0];
        for (int k = 0; k < hits; k++) id = ids[k] == s.fin.target ? ids[k] : id;
        const blows::Throw* const t = g_blow_first ? g_blow_now : nullptr;  // (session 87: the throw that landed, once)
        fight_hit(id, t, now);  // (item 99)
        const int h = t != nullptr ? t->hand : -1;
        const bool fist = h >= 0 && t->kind == blows::kPunch;
        if (fist) {
            const int shown = t->arrow != moves::kArrowNone ? t->arrow : s.flow.want(s.fin, now);
            const bool clean = s.flow.landed(t->stroke, s.fin, now, t->arrow);
            s.landed++;
            s.clean += clean ? 1 : 0;
            if (s.fin.shown && shown >= moves::kArrowStraight && shown <= moves::kArrowDown) {
                c51_cue(kCueArrow, clean, h, id);
                s.arrow_blows++;
                s.arrow_clean += clean ? 1 : 0;
            }
            if (s.flow.run_done() && g_settings.strike_circles && s.gate && !combat_enemy_boss(id)) {  // (a boss: the game's own)
                s.circles.open(id, now, 1);
                TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 combat: three blows the arrows' way: a strike circle on enemy %d", id);
            }
        }
        // the blow landed with no touch (his fist short of the body: the lunge carried it): where it was going, as it was armed before
        // the step; on the strike circle of his: met
        if (fist && !t->touch.on && !g_combat_contact[h].on) {
            const int aimed = s.aim_enemy;
            const float health = s.aim_health;
            blows::Throw as = *t;
            as.landed_at = -100;
            CombatContact k;
            if (c51_going_to(as, now, k) && k.enemy == id) {
                g_combat_contact[h] = k;
                s.by_game++;
                const float gap = quest::length(k.point - t->fist) - contact::kFist;
                s.short_n++;
                s.short_sum += gap;
                s.short_most = std::max(s.short_most, gap);
                if (aimed == id && s.circles.c.on && s.circles.c.enemy == id) {
                    s.circles.spend();
                    s.circles_met++;
                    s.aim_circles++;
                    circle_bonus_ask(id, moves::kCircleShare, now, health);
                    c51_cue(kCueCircle, true, h, id);
                    TVR_LOG_LIMITED(300, kInfo, "vr: 1.0.1 combat: a strike circle met by the blow's line (the %s fist stopped %.0f cm "
                                    "short of enemy %d; the lunge carried it)", h == 0 ? "left" : "right", gap * 100.0f, id);
                }
            }
        }
    }
    s.aim_enemy = -1;
    circle_bonus_step(now);
    fight_signs_line(now);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    s.cost_ms += ms;
    s.cost_most = std::max(s.cost_most, ms);
    if (now - s.line_at >= 10.0) {
        const SkeletonStats st = take_skeleton_stats();
        const CircleBonusStats cb = take_circle_bonus_stats();
        LOGI("vr: 1.0.1 combat over 10 s: %ld frames; bodies %ld from joints, %ld from places (skeleton searches %ld, found %ld, "
             "failed %ld); fist contacts %ld + %ld by the game's blow; blows landed %ld (%ld the arrow's way); strike circles so far "
             "opened %ld, met %ld, gone %ld (more damage %ld of %ld, health unread %ld, no blow %ld); warnings %ld (answered %ld, a "
             "blow taken %ld); counters by a blow or block %ld (%ld blocks), guards %ld, slams %ld, finishers %ld (%ld light jabs "
             "waited); cost %.3f ms a frame (most %.3f)",
             s.frames, s.from_joints, s.from_place, st.searches, st.found, st.failed, s.contacts, s.by_game, s.landed, s.clean,
             s.circles.opened, s.circles.met, s.circles.missed, cb.given, cb.asked, cb.unread, cb.no_blow, s.warns_seen,
             s.warns_answered, s.warns_hit, s.counters, s.blocks, s.guards, s.slams, s.finishers, s.fin_wait,
             s.cost_ms / static_cast<double>(std::max(1L, s.frames)), s.cost_most);
        LOGI("vr: 1.0.1 combat over 10 s, whose blow: %ld landed after another was thrown (felt as their own throw's); %ld landed with "
             "the fist short of him, %.0f cm on average (most %.0f), %ld circles met so; prompts' ticks felt after a landing's %ld "
             "(too late %ld)", s.not_newest, s.short_n, 100.0 * s.short_sum / static_cast<double>(std::max(1L, s.short_n)),
             s.short_most * 100.0f, s.aim_circles, g_accents.played(), g_accents.dropped());
        s.not_newest = s.short_n = s.aim_circles = 0;
        s.short_sum = 0;
        s.short_most = 0;
        s.frames = s.contacts = s.by_game = s.landed = s.clean = s.counters = s.blocks = s.guards = s.slams = s.finishers = s.fin_wait = 0;
        s.warns_seen = s.warns_answered = s.warns_hit = s.from_joints = s.from_place = s.circles_met = 0;
        s.cost_ms = s.cost_most = 0;
        s.line_at = now;
    }
}

// 1.0.1 (item 83, combat_colours.h): whose colours the fight's arrows and circles wear
const fight_colours::Colours* g_fight_character = nullptr;  // the character played (the characters' table); null: his suit's
bool g_fight_suit_known = false;
unsigned g_fight_suit_web = 0xffffff;
// ... the prompts on the enemies this frame (combat_marks.h), drawn by the overlay in both eyes: none while the gate is shut.
void combat51_marks(OverlayFrame& ov, const quest::FrameInfo& fi, bool drawn, double now) {
    ov.mark_count = 0;
    const Combat51& s = g_c51;
    const bool may = drawn && fi.views_valid, gate = may && s.gate, danger = may && s.danger_gate, mash = may && fight_mashes(), dive = may && s.dive_gate && fight_dives();
    if (!gate && !danger && !mash && !dive) {
        fight_signs_marks(ov.marks, 0, marks::MarkIn{}, fi, false, false, now);
        return;
    }
    marks::MarkIn m;
    m.gate = true;
    m.arrows = gate && g_settings.combat_prompts;
    m.circles = gate && g_settings.strike_circles;
    m.cues = g_settings.combat_prompts;
    m.eye = fi.head.position;
    m.neck = quest::neck_of(fi.head);
    const float yaw = quest::tracking_yaw(fi.head.orientation);
    m.fwd = Vec3{-std::sin(yaw), 0, -std::cos(yaw)};
    m.right = Vec3{std::cos(yaw), 0, -std::sin(yaw)};
    m.bodies = s.bodies;
    m.body_count = s.body_count;
    m.arrow = s.flow.want(s.fin, now);
    m.arrow_for = m.arrow == moves::kArrowSlam && s.fin_since >= 0 ? now - s.fin_since : now - s.flow.since;
    m.arrow_left = moves::FlowPlan::kShow - (now - s.flow.since);
    m.circle = &s.circles.c;
    m.warns = &s.warns;
    m.now = now;
    ov.mark_count = marks::plan(m, ov.marks, kCombatMarksMax);
    ov.mark_count = fight_signs_marks(ov.marks, ov.mark_count, m, fi, gate, danger, now);  // 1.0.1 (item 99)
    const fight_colours::Colours c = fight_colours::choose(g_settings.fight_colours, g_fight_character, g_fight_suit_known,
                                                           g_fight_suit_web, g_settings.arrow_colour, g_settings.circle_colour);
    fight_colours::paint(ov.marks, ov.mark_count, c);
    static fight_colours::Colours s_told{};
    if (ov.mark_count > 0 && !(c == s_told)) {
        s_told = c;
        TVR_LOG_LIMITED(12, kInfo, "vr: 1.0.1 fight colours (%s): arrows #%06x round #%06x, circles #%06x round #%06x",
                        !g_settings.fight_colours ? "his own choice" : g_fight_character != nullptr ? "the character's" : "his suit's",
                        c.arrow, c.arrow_line, c.circle, c.circle_line);
    }
}

void phys_web_drop(PhysWeb& p) {
    p.rope.state = RopeState::kNone;
    p.placed = false;
    p.ask = 0;
}

// 0.6.8 a shot's own look (web_strand.h web_look): shot number `shot` of hand `h` along `dir` (the room, unit), `last`
// the set that hand shot last; by his speed through the world (on a web or flying off one; else none) and how the shot
// lies to where he goes and how steeply up it goes
WebLook shot_look(int shot, int h, const Vec3& dir, int last, const WorldFromRoom& w) {
    const DriveState ds = swing_drive_state();
    float speed = 0, along = 0;
    if ((ds.riding || ds.flying) && w.valid && w.scale > 1e-3f) {
        // (his speed in the room's axes: lin is a turn times the scale, the speed in metres a second along the world's)
        const Vec3 v{(w.lin[0] * ds.v[0] + w.lin[3] * ds.v[1] + w.lin[6] * ds.v[2]) / w.scale,
                     (w.lin[1] * ds.v[0] + w.lin[4] * ds.v[1] + w.lin[7] * ds.v[2]) / w.scale,
                     (w.lin[2] * ds.v[0] + w.lin[5] * ds.v[1] + w.lin[8] * ds.v[2]) / w.scale};
        speed = quest::length(v);
        if (std::isfinite(speed) && speed > 0.5f) along = (v.x * dir.x + v.y * dir.y + v.z * dir.z) / speed;
    }
    WebLook look = web_look(static_cast<std::uint32_t>(shot) * 2u + static_cast<std::uint32_t>(h & 1), speed, along,
                                  dir.y, last);
    g_ps.looks[look.set]++;
    if (g_settings.web_straight) web_straighten(look);  // 1.0.1 (M6)
    return look;
}

// 0.6.4 Physics swinging, before the game's step (after the controllers): the webs that bear him from now on and the ones
// let go, and what his swing hangs from: swing_drive.h moves him on every web a hand holds, and the game's own swing (his
// animation, the turn of his body) has the end of one of them as its pivot (game_events.h set_swing_anchor).
// 0.6.5 a launch off hand `h`'s web stuck at `end_w` (world, game units; swing_physics.h launch_throw): `z` his speed (world
// axes, m/s). From the hand (from his middle if the drive has no hand for it). False: no launch (not far enough, unknown).
bool launch_from(int h, const float end_w[3], float pull, float z[3], float& speed) {
    const float sc = std::max(1.0f, g_settings.world_scale);
    float at[3];
    if (!g_up_known || !player_position(at)) return false;
    Vec3 hand_m{at[0], at[1], at[2]};
    if (g_drive.hold[h].on) hand_m = hand_m + Vec3{g_drive.hold[h].hand[0], g_drive.hold[h].hand[1], g_drive.hold[h].hand[2]};
    hand_m = hand_m * (1.0f / sc);
    const Vec3 anchor_m = Vec3{end_w[0], end_w[1], end_w[2]} * (1.0f / sc);
    if (!(quest::length(anchor_m - hand_m) > 5.0f)) return false;  // (nearer: a zip, a swing)
    Vec3 up{0, 0, 0};
    (g_up_axis == 0 ? up.x : g_up_axis == 1 ? up.y : up.z) = g_up_sign;
    const LaunchThrow t = launch_throw(hand_m, anchor_m, up, pull, g_settings.zip_now(), g_settings.weight_now());
    if (!(t.speed > 0) || !std::isfinite(t.speed)) return false;
    z[0] = t.way.x * t.speed, z[1] = t.way.y * t.speed, z[2] = t.way.z * t.speed;
    speed = t.speed;
    return true;
}

// 0.6.8 the web zip in the air (swing_physics.h zip_boost): `z` the speed it adds (world axes, m/s), `size` long, along his
// swing round hand `h`'s web stuck at `end_w` (world, game units); `v` his speed (world, m/s: the drive's), `ahead` the way
// the head looks (the room's). False: not known.
bool zip_along(int h, const float end_w[3], const Vec3& ahead, const Vec3& v, const WorldFromRoom& w, float size, float z[3]) {
    const float sc = std::max(1.0f, g_settings.world_scale);
    float at[3];
    if (!g_up_known || !w.valid || !player_position(at)) return false;
    const Vec3 hand_m = Vec3{at[0] + g_drive.hold[h].hand[0], at[1] + g_drive.hold[h].hand[1], at[2] + g_drive.hold[h].hand[2]} *
                        (1.0f / sc);
    const Vec3 anchor_m = Vec3{end_w[0], end_w[1], end_w[2]} * (1.0f / sc);
    Vec3 up{0, 0, 0};
    (g_up_axis == 0 ? up.x : g_up_axis == 1 ? up.y : up.z) = g_up_sign;
    const float k = 1.0f / std::max(1e-3f, w.scale);
    const Vec3 look{(w.lin[0] * ahead.x + w.lin[1] * ahead.y + w.lin[2] * ahead.z) * k,
                    (w.lin[3] * ahead.x + w.lin[4] * ahead.y + w.lin[5] * ahead.z) * k,
                    (w.lin[6] * ahead.x + w.lin[7] * ahead.y + w.lin[8] * ahead.z) * k};
    const Vec3 b = zip_boost(v, hand_m, anchor_m, up, look, size);
    if (!(quest::length(b) > 0.1f) || !std::isfinite(b.x + b.y + b.z)) return false;
    z[0] = b.x, z[1] = b.y, z[2] = b.z;
    return true;
}

// 1.0.1 (item 99, vr/fight_dive.inl): the air attack throws him at an enemy: every web let go, as the zip where he looks does it (a rope
// still on would keep him on its circle: an enemy farther from its end than it is long was never reached). Before phys_webs_pulled.
void phys_webs_off(double now) {
    for (int h = 0; h < 2; h++) {
        PhysWeb& p = g_phys[h];
        if (p.rope.live()) {
            p.rope.let_go(now, g_frame_hands_valid && g_frame_hand[h].valid ? &g_frame_hand[h].grip.position : nullptr);
            p.cut_next = true;
            p.by_grip = p.launch.on = false;
        }
        g_take[h] = WebTake{};
        g_yank[h].clear();
        g_zip_grow[h].stop();
    }
}

void phys_webs_pulled(const MotionEvents& mev, bool play, double now) {
    const float sc = std::max(1.0f, g_settings.world_scale);
    const bool quiet = !g_physics_on || !play || player_fighting();  // no webs in the game's fights, as the motion has it
    const auto hand_over = [quiet](int h) {  // the other hand has it: the web is that hand's now
        const int o = 1 - h;
        PhysWeb& p = g_phys[h];
        if (!g_take[o].on || !p.rope.holding() || quiet) return false;
        g_phys[o] = p;
        g_phys[o].by_grip = true;
        g_phys[o].by_trigger = g_take[o].by_trigger;
        g_phys[o].hold_id = g_take[o].id;
        g_phys[o].hand_known = false;
        g_phys[o].haul = 0;
        g_take[o] = WebTake{};
        p = PhysWeb{};
        g_ps.handed++;
        return true;
    };
    for (int h = 0; h < 2; h++) {
        PhysWeb& p = g_phys[h];
        p.cut = p.cut_next, p.cut_next = false;
        // 1.0.1 (item 77, web_sound.h ShotSound): the shot sounds in the step of the frame its web is first seen in
        if (mev.web_shot[h] && play && g_first_person && g_physics_on && !g_at_game_cam && g_frame_hands_valid &&
            g_frame_hand[h].valid) {
            p.sound.trigger(now, web_heard(web_sound::kShot));
        }
        if (mev.web_let_go[h]) {
            if (!hand_over(h)) {
                const bool known = g_frame_hands_valid && g_frame_hand[h].valid;
                p.rope.let_go(now, known ? &g_frame_hand[h].grip.position : nullptr);  // (that end falls from his hand)
                p.launch.on = false;
                g_ps.let_go[h]++;
            }
        }
        if (mev.web_pulled[h]) {
            p.rope.swing();
            p.pulled_at = now;
            p.swung = false;
            p.out_since = -1;
            p.to_game = 0;
            p.hold_id = ++g_hold_ids;
            g_ps.pulled[h]++;
            // off the ground: the pull throws him to the web, as a zip does (a swing from the street needs a start)
            const bool feet = g_body_state == kMoveStanding || g_body_state == kMoveRunning || g_body_state == kMoveWall;
            float at[3];
            if (g_physics_on && feet && p.placed && player_position(at)) {
                float z[3], l = 0;
                for (int i = 0; i < 3; i++) z[i] = p.end_w[i] - at[i] - g_drive.hold[h].hand[i], l += z[i] * z[i];
                l = std::sqrt(l);
                // 0.6.5 (the owner: "a web stuck to a wall + a pull launches him good and far"): a strong pull on a web
                // that sticks to something throws him at it hard, aimed over it, and lets go as he passes it (Launch)
                float speed = std::min(std::clamp(5.0f + 3.0f * mev.pull_speed[h], 8.0f, kZipMost) *
                                           zip_strength_ok(g_settings.zip_now()), launch_cap(g_settings.zip_now()));
                float throw_v[3];
                const bool launch = p.rope.surface && mev.pull_speed[h] >= kLaunchPull &&
                                    launch_from(h, p.end_w, mev.pull_speed[h], throw_v, speed);
                if (launch) {
                    swing_drive_launch(throw_v);
                    p.launch.begin(now);
                    g_ps.launches++;
                    g_ps.launch_most = std::max(g_ps.launch_most, speed);
                } else {
                    for (float& v : z) v *= speed / std::max(l, 1.0f);
                    if (l > sc) swing_drive_zip(z);
                }
                if (launch || l > sc) web_sound_zip(now, in_combat(now) || player_fighting());  // 1.0.4 (no sound of its own: his web was heard at the trigger)
                g_yank[h].clear();
                g_yank[h].last = now;  // (this pull is spent)
                g_look_from = now + kYankWithin + kYankBrace;  // 0.6.11 (nor is it the zip where he looks, once he is up)
                clip(h, now, 1.00f, launch ? 0.10f : 0.07f, launch ? 0.22f : 0.12f, kFeelSwing);
                if (launch) clip(1 - h, now, 0.45f, 0.04f, 0.10f, kFeelSwing);
            }
        }
        // (1.0.1, item 11: let go with the other hand on it, it is that hand's, as the shooter's is above: hand over hand goes
        // on and on; until 1.0.0 the second hand that let go dropped the web)
        if (p.by_grip && p.rope.live() && (quiet || !web_climb::keeps(p.by_trigger, g_grip_now[h], g_trig_now[h])) &&
            !hand_over(h)) {
            p.rope.let_go(now, g_frame_hands_valid && g_frame_hand[h].valid ? &g_frame_hand[h].grip.position : nullptr);
            p.by_grip = false;
            g_ps.let_go[h]++;
            clip(h, now, 0.40f, 0.02f, 0.03f, kFeelSwing);
        }
        if (quiet) g_take[h] = WebTake{};
        // 1.0.1 (item 35, web_line_life.h his_web_orphaned): a web of his lasts while its trigger holds it (motion.cpp lets
        // it go as the trigger is let go, in a fight, out of play, in a menu) or the other hand's grip took it; one live
        // with neither would stay on his wrist till he left it 65 m behind: it lets go
        if (web_line_life::his_web_orphaned(p.rope.live(), p.by_grip, g_motion.web_out(h))) {
            p.rope.let_go(now, g_frame_hands_valid && g_frame_hand[h].valid ? &g_frame_hand[h].grip.position : nullptr);
            p.launch.on = false;
            g_ps.let_go[h]++;
            TVR_LOG_LIMITED(20, kWarn, "vr: 1.0.1 a web of his was still held with no trigger on it (the %s hand): let go",
                            h == 0 ? "left" : "right");
        }
    }
    bool on = false;
    int bears = -1;
    for (int h = 0; h < 2; h++) {
        PhysWeb& p = g_phys[h];
        DriveHold& d = g_drive.hold[h];
        const PhysWeb& q = g_phys[1 - h];
        const bool own = p.rope.state == RopeState::kSwinging && p.placed;
        const bool taken = !own && g_take[h].on && q.rope.state == RopeState::kSwinging && q.placed;
        d.on = g_physics_on && (own || taken);
        if (!d.on) continue;
        d.id = own ? p.hold_id : g_take[h].id;
        const float* end = own ? p.end_w : q.end_w;
        std::copy(end, end + 3, d.anchor);
        if (own && (bears < 0 || h == mev.swing_hand)) bears = h;
    }
    g_drive.physics = g_physics_on;
    g_drive.boosted = g_settings.swing_boost;
    g_drive.weight = g_settings.weight_now();  // 0.6.5
    g_drive.speed = g_settings.speed_now();
    g_drive.zip_strength = g_settings.zip_now();  // 1.0.1 (item 64)
    g_drive.keep = g_settings.swing_keep;  // 1.0.1 (item 56)
    g_drive.drag = g_settings.swing_drag;
    g_drive.per_metre = sc;
    g_drive.up_axis = g_up_axis;
    g_drive.up_sign = g_up_sign;
    swing_drive_set(g_drive);
    if (bears >= 0 && g_physics_on) {
        PhysWeb& p = g_phys[bears];
        float at[3];
        on = g_up_known && player_position(at) && anchor_for_game(p.end_w, at, g_up_axis, g_up_sign, sc);
        // (once he swings on it the pivot stays it, wherever he is under it)
        if (!on && p.anchor_ok && p.swung) on = true;
        p.anchor_ok = on;
        (on ? g_ps.anchor_frames : g_ps.anchor_no)++;
        if (on) set_swing_anchor(true, p.end_w);
    }
    if (!on) set_swing_anchor(false, nullptr);
}

// ... and after the step (the room and the world as they lie now): a web shot leaves the wrist, flies, catches or falls
// away; the swing's end. `seen`: the view is his own this frame.
void phys_webs_frame(const quest::FrameInfo& fi, const MotionEvents& mev, bool seen, double now, float dt) {
    const SwingAnchorStats sa = swing_anchor_stats();
    g_ps.enters += sa.enters, g_ps.pivots += sa.pivots, g_ps.lines += sa.lines, g_ps.refused += sa.refused;
    if (sa.pivots > 0) g_ps.rope = sa.rope_units / std::max(1.0f, g_settings.world_scale);
    if (g_up_known && (g_body_state == kMoveStanding || g_body_state == kMoveRunning) && g_body_prev_valid) {
        g_ground_up = g_body_prev[g_up_axis] * g_up_sign / std::max(1.0f, g_settings.world_scale);
        g_ground_at = now;
    }
    const WorldFromRoom w = seen ? overlay_world() : WorldFromRoom{};
    const int type = player_move_type();
    const DriveState drive = swing_drive_state();
    if (w.valid) {
        // the stick as a way in the world (where the head looks is ahead), or, left alone, the way the web hand points
        const auto level = [](Vec3 v) {
            v.y = 0;
            const float l = quest::length(v);
            return l > 0.2f ? v * (1.0f / l) : Vec3{0, 0, 0};
        };
        const auto to_world = [&w](const Vec3& v, int i) {
            return w.lin[3 * i] * v.x + w.lin[3 * i + 1] * v.y + w.lin[3 * i + 2] * v.z;
        };
        const Vec3 ahead = level(quest::rotate(fi.head.orientation, Vec3{0, 0, -1}));
        const Vec3 right = level(quest::rotate(fi.head.orientation, Vec3{1, 0, 0}));
        // 1.0.1 (move87): the move stick as Motion::update and climb_ask have it: the other one for the left-handed, none
        // from the hand that holds the phone (up to 1.0.0 always the left one: a left-hander's turn stick steered his swing)
        float sx = 0, sy = 0;
        swing_stick(fi.controls, g_settings.left_handed, g_phone_held && !(g_phone_state == kPhoneUi && g_phone_stick.legs()) ? g_phone_hand : -1, sx, sy);  // (item 89f)
        const float push = std::sqrt(sx * sx + sy * sy);
        Vec3 way{0, 0, 0};
        if (push > 0.2f) {
            way = (right * sx + ahead * sy) * (1.0f / std::max(1.0f, push));
        } else if (g_settings.swing_steer && mev.swing_hand >= 0 && fi.hand_valid[mev.swing_hand]) {
            way = level(quest::rotate(fi.hand_aim[mev.swing_hand].orientation, Vec3{0, 0, -1})) * 0.5f;
        }
        for (int i = 0; i < 3; i++) g_drive.steer[i] = to_world(way, i) / std::max(1e-3f, w.scale);
        // each hand from his point: as it is to the head, the head standing over it (his animation does not pull on ropes)
        // 1.0.1 (rev_move): a snap turn, a recentre (over 0.2 rad in one frame) or a flip carries it round his head: that is
        // no pull of his arm (swing_physics.h RopeHold.turned). Smooth turning: as ever
        static float s_lin[9];
        static Vec3 s_from_head[2];
        static bool s_from_known[2] = {false, false}, s_flipped = false;
        static long s_map_frame = -10;
        float same = 0;
        for (int i = 0; i < 9; i++) same += w.lin[i] * s_lin[i];
        const bool next = g_frames - s_map_frame == 1;  // (the map was known the frame before)
        const bool carried = next && (g_flip.kind != 0 || s_flipped || same < 2.960f * w.scale * w.scale);  // (1 + 2 cos 0.2)
        for (int h = 0; h < 2; h++) {
            if (!g_frame_hands_valid || !g_frame_hand[h].valid) {
                s_from_known[h] = false;
                continue;
            }
            const Vec3 d = g_frame_hand[h].grip.position - fi.head.position, o = s_from_head[h];
            for (int i = 0; i < 3; i++) {
                g_drive.hold[h].hand[i] = to_world(d, i) + (i == g_up_axis ? 1.65f * g_up_sign * w.scale : 0.0f);
                if (carried && s_from_known[h]) {
                    g_drive.hold[h].turned[i] += to_world(o, i) - (s_lin[3 * i] * o.x + s_lin[3 * i + 1] * o.y + s_lin[3 * i + 2] * o.z);
                }
            }
            s_from_head[h] = d;
            s_from_known[h] = std::isfinite(d.x + d.y + d.z);
        }
        std::copy(w.lin, w.lin + 9, s_lin);
        s_flipped = g_flip.kind != 0;
        s_map_frame = g_frames;
    }
    for (int h = 0; h < 2; h++) {
        PhysWeb& p = g_phys[h];
        if (!w.valid) {  // no view of his own (a menu, a shot of the game's): the webs wait a moment, then are gone
            if (p.lost_at < 0) p.lost_at = now;
            if (now - p.lost_at > 0.3 || !g_physics_on) {
                if (p.rope.live()) p.cut = true;  // (R2 lets go too: no web, no swing of the game's own)
                phys_web_drop(p);
            }
            p.hand_known = false;
            continue;
        }
        p.lost_at = -1;
        const HandInput& hi = g_frame_hand[h];
        const bool hand = g_frame_hands_valid && hi.valid;
        Vec3 wrist, fingers, back, shooter;
        if (hand) {
            glove_frame(hi.grip, h == 0, wrist, fingers, back);
            shooter = web_shooter(wrist, fingers, back);
        }
        if (mev.web_shot[h]) p.shot_until = now + 0.3;
        if (mev.web_let_go[h] || !g_physics_on) p.shot_until = -1;
        if (p.shot_until >= now && hand) {
            p.shot_until = -1;
            const Vec3 dir = mev.web_shot[h] ? mev.shot_line[h].dir
                                             : normalize(quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}));
            const int set_was = p.rope.look.set;  // 0.6.8
            p.rope.shoot(shooter, dir, g_settings.web_attach, now, h == 0 ? -1.0f : 1.0f);  // (h 0: his left)
            p.rope.quick = g_settings.web_straight ? kWebQuick : 1.0f;  // 1.0.1 (M6)
            p.heard = ShotHeard{};
            p.ray_id = 0;
            p.launch = Launch{};
            p.placed = false;
            p.ask = ++g_phys_shots;
            p.rope.look = shot_look(p.ask, h, p.rope.dir, set_was, w);  // 0.6.8 this shot's own look
            p.fine = false;
            p.swung = p.anchor_ok = p.by_grip = p.by_trigger = p.stood = false;
            p.hold_id = 0;
            p.pull_was = 0;
            p.to_game = 0;
            g_take[h] = WebTake{};  // (that hand has its own web now)
            g_yank[h].clear();
            g_ps.shots[h]++;
            // 0.6.10 (web_sound.h, the owner's point 6): the swing's own web sound as it leaves the hand (a miss too); the
            // game's copy as its swing starts on it is left out while it is out (if it could play: else the game's stays)
            p.sounded = p.sound.leaves(now, 0.35) || (web_heard(web_sound::kShot));
            p.sound.left(now, p.sounded);
            g_ps.sounded += p.sounded ? 1 : 0;
            g_web_sound_at = p.sounded ? now : g_web_sound_at;
            shot_told(h, p.sounded ? "heard as it left" : "NOT heard as it left (asked again)", now);  // 1.0.1 (item 88)
        }
        if (!p.sounded && p.sound.retry(now) && web_heard(web_sound::kShot)) {  // 1.0.1 (item 77)
            p.sounded = true;
            p.sound.left(now, true);
            g_ps.sounded++;
            g_web_sound_at = now;
            shot_told(h, "heard late, at the second asking", now);  // 1.0.1 (item 88)
        }
        if (p.rope.state == RopeState::kNone) {
            p.haul = 0;
            p.hand_known = false;
            p.placed = false;
            continue;
        }
        if (p.placed) {
            const Vec3 from = room_of(w, p.from_w), end = room_of(w, p.end_w);
            p.rope.place(from, end - from);
        }
        // where it meets the world: the depth's answer, asked again between the two points it lies between
        int id = 0;
        RayAnswer a;
        if (g_overlay.web_answer(h, id, a) && id == p.ask && p.ask != 0) {
            g_ps.answers++;
            if (p.fine) {
                p.heard.depth = Heard::kHit;
                p.heard.d = a.hit ? a : p.coarse;
                p.ask = 0;
            } else if (a.hit) {
                p.fine = true;
                p.coarse = a;
                p.ask = ++g_phys_shots;
                g_ps.fine++;
            } else if (depth_heard(a) == Heard::kNothing) {  // (0.6.5: most of its reach seen free, web_swing.h)
                p.heard.depth = Heard::kNothing;
                p.heard.d = a;
                p.ask = 0;
            } else {
                g_ps.unseen++;  // hardly any of it in the picture: asked on, till it has flown its reach
            }
        }
        // 0.6.5 the world's own rays along it (asked below the frame it was shot): the buildings as the game has them
        WebRayHeard wr;
        if (p.ray_id > 0 && p.placed && swing_drive_web_heard(h, wr) && wr.id == p.ray_id) {
            if (wr.state == 1) {
                RayAnswer got;
                got.hit = true;
                got.way = room_of(w, wr.at) - room_of(w, p.from_w);
                got.dist = quest::length(got.way);
                got.seen = wr.rays;
                got.ring = wr.ring;  // 0.6.9: -1 the shot's own line (web_swing.h shot_decided)
                p.heard.world = Heard::kHit;
                p.heard.w = got;
            } else {
                p.heard.world = wr.state == 2 ? Heard::kNothing : Heard::kCannot;
                g_ps.world_cannot += wr.state == 3 ? 1 : 0;
            }
            p.heard.w.seen = wr.rays;
            p.ray_id = -wr.ring - 2;  // (answered: -1 its own line, -2.. a ring; never asked again for this shot)
        }
        RayAnswer decided;
        // 0.6.9 (inputs N, web_swing.h shot_decided): the attach follows the drawn web: a surface on its own line holds it
        // where the tip meets it (the game's collision or the picture, the nearer); nothing only once neither can show one
        const float nothing_by = p.rope.attach == 1 ? kWebReach : kAirReach - 0.5f;
        if (p.rope.state == RopeState::kFlying && !p.rope.decided &&
            shot_decided(p.heard, decided, p.rope.heard_by(now, nothing_by), nothing_by)) {
            p.rope.answer(decided);
            if (decided.hit) {
                const bool by_world = p.heard.world == Heard::kHit && decided.ring == p.heard.w.ring &&
                                      decided.dist == p.heard.w.dist;
                (by_world ? (decided.ring < 0 ? g_ps.by_world : g_ps.by_help) : g_ps.by_depth)++;
                if (!by_world && p.heard.world != Heard::kCannot) {
                    // the picture's wall where the game's collision had none (or had it farther): held on what is seen
                    TVR_LOG_LIMITED(100, kInfo, "vr: a web held on the wall in the picture at %.0f m (the %s hand): the game's "
                                    "collision %s", decided.dist, h == 0 ? "left" : "right",
                                    p.heard.world == Heard::kHit ? "had one farther or off its line" : "had none on its line");
                }
            } else {
                g_ps.by_nothing++;
                // why a web met nothing (0.6.9: each one, its reason): where he aimed it, what the world's rays and the picture said
                TVR_LOG_LIMITED(300, kInfo, "vr: a web met nothing within %.0f m (the %s hand): %s; aimed %.0f deg up, the "
                                "world %s (%d rays), the picture %s (clear to %.0f m, %d points), the tip out %.0f m", kWebReach,
                                h == 0 ? "left" : "right", shot_nothing_why(p.heard),
                                std::asin(std::clamp(p.rope.dir.y, -1.0f, 1.0f)) * 57.29578f,
                                p.heard.world == Heard::kNothing ? "met nothing" : p.heard.world == Heard::kCannot ? "unable" : "not yet",
                                p.heard.w.seen,
                                p.heard.depth == Heard::kNothing ? "saw nothing" : p.heard.depth == Heard::kWaiting ? "not yet" : "unable",
                                p.heard.d.clear_to, p.heard.d.seen, p.rope.flown(now));
            }
        }
        if (p.rope.decided || p.rope.state != RopeState::kFlying) p.ask = 0;
        if (!hand) shooter = p.rope.origin;  // (its hand not tracked for now)
        const RopeEvents ev = p.rope.step(shooter, now);
        if (ev.caught) {
            g_ps.caught[h]++;
            g_ps.surface[h] += p.rope.surface ? 1 : 0;
            g_ps.caught_sum += p.rope.span_at_catch;
            g_ps.held_far += p.rope.span_at_catch > 50.0f ? 1 : 0;  // 0.6.8
            g_ps.held_farthest = std::max(g_ps.held_farthest, p.rope.span_at_catch);
            // 0.6.5 it takes hold: the game's own sound as its line does (its state 2: "ev_mc_web_tension"), and a firmer
            // thump on a building than in the air
            game_sound(web_sound::kTension);
            if (p.rope.surface) {
                clip(h, now, 1.00f, 0.05f, 0.11f, kFeelSwing);
                // (0.6.8: a yank in the air is the zip along the swing now; the launch is from his feet or a wall)
                g_menu.hint("hint_web_building_068", "Your web holds on the building. On your feet, pull that hand gently "
                            "to swing on it, or fast to launch yourself up and over. In the air, just hold on and swing.", now);
            }
        }
        if (ev.missed) {
            g_ps.missed[h]++;
            clip(h, now, 0.30f, 0.02f, 0.16f, kFeelSwing);  // it meets nothing and goes slack, slipping away
            // (0.6.8: the reach is 100 m)
            g_menu.hint("hint_web_missed_068", "That web met nothing to hold: aim at a building within 100 m. Webs attach "
                        "(VR options, Swinging) on Anywhere holds in the air too.", now);
        }
        world_of(w, p.rope.origin, p.from_w);
        world_of(w, p.rope.end(), p.end_w);
        p.placed = true;
        // 0.6.5 a web just shot: the world's own rays along it, from the game's next step
        if (p.ray_id == 0 && p.rope.state == RopeState::kFlying && !p.rope.decided) {
            float tip[3], way[3];
            world_of(w, p.rope.origin + p.rope.dir, tip);
            for (int i = 0; i < 3; i++) way[i] = tip[i] - p.from_w[i];
            p.ray_id = ++g_phys_shots;
            swing_drive_web_ray(h, p.ray_id, p.from_w, way, kWebReach);
        }
        // how fast the hand hauls on it: against the body (the head), back along the web
        if (hand) {
            const Vec3 rel = hi.grip.position - fi.head.position;
            if (p.hand_known && dt > 1e-3f && p.rope.holding()) {
                const float v = -dot(rel - p.hand_was, normalize(p.rope.end() - shooter)) / dt;
                p.haul += (std::clamp(v, -4.0f, 4.0f) - p.haul) * std::min(1.0f, dt / 0.05f);
                g_ps.haul_most = std::max(g_ps.haul_most, p.haul);
            } else {
                p.haul = 0;
            }
            p.hand_was = rel;
            p.hand_known = true;
        } else {
            p.hand_known = false;
            p.haul = 0;
        }
        // a web taken over from the hand that shot it bears him as any other: at once in the air
        // (0.6.5: not while a hand or a wall run has him: the web stood down for it, it bears him once he is off)
        if (p.by_grip && p.rope.state == RopeState::kHeld && !drive.stood && now - p.pulled_at > 0.4 && !g_climb_has &&
            (g_body_state == kMoveAir || g_body_state == kMoveSwinging)) {
            p.rope.swing();
            p.pulled_at = now;
            p.swung = false;
            p.out_since = -1;
        }
        p.rope.loose = p.rope.state == RopeState::kSwinging ? drive.loose[h] : 0.0f;
        if (drive.pull[h] > p.pull_was + 14.0f) {  // a jerk on it
            p.rope.tug_at = now;
            p.rope.tug = std::min(1.0f, (drive.pull[h] - p.pull_was) / 60.0f);
        }
        p.pull_was += (drive.pull[h] - p.pull_was) * std::min(1.0f, dt / 0.08f);
        if (drive.stood && p.rope.state == RopeState::kSwinging && now - p.pulled_at > 0.5) {
            p.rope.stand();  // down on something, the web still in hand
            p.stood = true;
            p.pulled_at = now;
            g_ps.stood++;
        }
        // he left it far behind (0.6.9 fix15, web_swing.h web_left_behind: 0.6.8's 65 m let every web that caught past 65 m
        // go on the frame it caught)
        if (p.rope.state == RopeState::kHeld && web_left_behind(p.rope.length, p.rope.span_at_catch)) {
            p.rope.let_go(now, hand ? &shooter : nullptr);
            p.cut = true;
            g_ps.left_behind[h]++;
        }
        // 0.6.5 a launch off a web that sticks to something lets go as he passes it (swing_physics.h Launch): the speed is
        // his to fly on
        if (p.launch.on) {
            if (!p.rope.holding()) {
                p.launch.on = false;
            } else if (p.launch.step(quest::length(p.rope.end() - shooter), now)) {
                p.rope.let_go(now, hand ? &shooter : nullptr);
                p.cut = true;
                g_ps.launch_let_go++;
                clip(h, now, 0.60f, 0.02f, 0.06f, kFeelSwing);
                continue;
            }
        }
        if (p.rope.state != RopeState::kSwinging) continue;
        if (drive.riding) {  // (his swing is over when the player says so)
            p.swung = true;
            p.out_since = -1;
            continue;
        }
        if (g_physics_on && p.swung && now - p.pulled_at > 0.5 &&
            (g_body_state == kMoveStanding || g_body_state == kMoveRunning)) {
            p.rope.stand();  // he has landed: the web stays in his hand, and bears him again once he leaps or falls
            p.stood = true;
            p.pulled_at = now;
            g_ps.stood++;
            continue;
        }
        // the swing's end: thrown out of it with the web behind him, or back on his feet or a wall, the web lets go (the
        // game would shoot itself a new one, or jump, for as long as the trigger is held: the next web is the player's)
        const bool feet = g_body_state == kMoveStanding || g_body_state == kMoveRunning || g_body_state == kMoveWall;
        if (type == 17 || type == 19) {
            // (past the 0.08 s without R2 of a swing passed to this hand: until then it is the other web's swing)
            p.swung = p.swung || (type == 19 && now - p.pulled_at > 0.12);
            p.out_since = -1;
        } else if (p.swung && (g_body_state != kMoveSwinging || type == 20 || type == 21)) {  // (20, 21: a swing-out)
            if (p.out_since < 0) p.out_since = now;
            float ahead = 0;
            float at[3];
            if (player_position(at) && g_body_motion.known) {
                for (int i = 0; i < 3; i++) {
                    if (i != g_up_axis) ahead += (p.end_w[i] - at[i]) * g_body_motion.vel[i];
                }
            }
            const bool thrown = (type == 20 || type == 21) && ahead <= 0;  // (at once: before the game shoots another)
            if (thrown || (now - p.out_since > 0.12 && (feet || ahead <= 0))) {
                p.rope.let_go(now, hand ? &shooter : nullptr);
                p.cut = true;
                (feet ? g_ps.cut_land : g_ps.cut_out)++;
            }
        } else if (!p.swung && feet && now - p.pulled_at > 2.0 && !p.launch.on) {  // the game gave no swing here
            p.rope.let_go(now, hand ? &shooter : nullptr);
            p.cut = true;
            g_ps.cut_land++;
        }
    }
}

// 0.6.6 the game's Web Lift level as it stands (web_lift.h; read on the game's thread, as the frame is), for a yank in the
// air: 0 with no skill, or where it cannot be read
int web_lift_now() {
    const WebLiftRead r = web_lift_read([](std::uint32_t a) { return guest::read_u32(a); }, kGameLoadBias);
    if (!r.read) g_ps.lift_unread++;
    g_ps.lift_level = r.level;
    return r.level;
}

// 0.6.11 the zip where he looks (swing_physics.h look_throw): why a yank with trigger and grip was none
enum LookNo : int { kLookNoAir = 0, kLookNoHold = 1, kLookNoWall = 2, kLookNoWorld = 3 };

// ... given: `y` the yank's peak. Thrown the way the head looks, every web let go (R2 up; their triggers spent until they are
// pulled anew: MotionInput.web_cut), two lines shot ahead from his wrists, felt in both hands. False: none (the yank is what
// it is without the grip), the reason counted. 1.0.1 (the owner: "if u zip using just one hand, then just one web zips"):
// the lines fly from the hands of `lines` only (the hand that yanked, or both as one; swing_physics.h LookYank.by).
bool look_zip(const quest::FrameInfo& fi, const WorldFromRoom& w, float y, double now, const bool lines[2]) {
    if (now - g_look_refused_at < kYankWithin) return false;  // (the same yank, refused a moment ago)
    g_ps.look_asked++;
    const DriveState drv = swing_drive_state();
    int no = -1;
    if (g_climb_has) no = kLookNoHold;
    else if (!(g_body_state == kMoveAir || g_body_state == kMoveSwinging) || drv.stood ||
             (std::isfinite(drv.height) && drv.height < 0.3f)) no = kLookNoAir;
    else if (!w.valid || !g_up_known) no = kLookNoWorld;
    const Vec3 ahead = normalize(quest::rotate(fi.head.orientation, Vec3{0, 0, -1}));
    const Vec3 v{drv.v[0], drv.v[1], drv.v[2]};
    const float k = 1.0f / std::max(1e-3f, w.scale);
    const Vec3 look{(w.lin[0] * ahead.x + w.lin[1] * ahead.y + w.lin[2] * ahead.z) * k,
                    (w.lin[3] * ahead.x + w.lin[4] * ahead.y + w.lin[5] * ahead.z) * k,
                    (w.lin[6] * ahead.x + w.lin[7] * ahead.y + w.lin[8] * ahead.z) * k};
    Vec3 to{0, 0, 0};
    const bool both = lines[0] && lines[1];  // 1.0.1 (item 56): both hands as one: the bigger throw (look_throw `both`)
    if (no < 0) {
        Vec3 up{0, 0, 0};
        (g_up_axis == 0 ? up.x : g_up_axis == 1 ? up.y : up.z) = g_up_sign;
        to = look_throw(v, look, up, y, g_settings.zip_now(),
                        swing_tuning(g_settings.swing_boost, g_settings.weight_now(), g_settings.speed_now()).most, drv.height,
                        drv.wall, Vec3{drv.wall_normal[0], drv.wall_normal[1], drv.wall_normal[2]}, both, g_settings.swing_keep);
        if (!(quest::length(to) > 1.0f)) no = kLookNoWall;
    }
    if (no >= 0) {
        g_look_refused_at = now;
        g_ps.look_no[no]++;
        return false;
    }
    const float speed = quest::length(to);
    const float z[3] = {to.x, to.y, to.z};
    swing_drive_look(z);
    const Vec3 way = to * (1.0f / speed);
    const Vec3 way_room = normalize(Vec3{w.lin[0] * way.x + w.lin[3] * way.y + w.lin[6] * way.z,
                                         w.lin[1] * way.x + w.lin[4] * way.y + w.lin[7] * way.z,
                                         w.lin[2] * way.x + w.lin[5] * way.y + w.lin[8] * way.z});
    for (int h = 0; h < 2; h++) {
        PhysWeb& p = g_phys[h];
        const bool hand = g_frame_hands_valid && g_frame_hand[h].valid;
        Vec3 wrist, fingers, back, shooter;
        if (hand) {
            glove_frame(g_frame_hand[h].grip, h == 0, wrist, fingers, back);
            shooter = web_shooter(wrist, fingers, back);
        }
        const int last_set = p.rope.look.set;
        if (p.rope.live()) {
            p.rope.let_go(now, hand ? &shooter : nullptr);
            p.cut = true;
            p.by_grip = false;
            p.launch.on = false;
        }
        g_take[h] = WebTake{};
        g_yank[h].clear();
        g_zip_grow[h].stop();
        LookLine& l = g_look_line[h];
        l.rope = WebRope{};
        if (hand && (lines[h] || !(lines[0] || lines[1]))) {  // 1.0.1 (a one-hand zip: one line, from that hand)
            const Vec3 end = fi.head.position + (shooter - fi.head.position) * 0.5f + way_room * kLookLineFar;
            l.rope.shoot(shooter, end - shooter, 0, now, h == 0 ? -1.0f : 1.0f);
            l.rope.decided = l.rope.holds = true;  // (it reaches there; nothing of his hangs on it)
            l.rope.target = quest::length(end - shooter);
            l.rope.look = shot_look(++g_phys_shots, h, l.rope.dir, last_set, w);
            world_of(w, shooter, l.from_w);
            world_of(w, end, l.end_w);
        }
        // felt in both hands alike: the lines snap taut, the speed rushes on (zip_feel, web_haptics)
        g_zip_felt_at[h] = now;
        g_zip_felt_k[h] = 1;
        clip(h, now, 1.00f, kZipCrack, 0.05f, kFeelSwing);
    }
    g_look_yank.clear();
    g_look_from = now + kYankBrace;
    web_sound_zip(now, in_combat(now) || player_fighting());  // 1.0.4 (silent, as every pull)
    if (both) {
        g_ps.look_two++;
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 zip: two hands as one where he looks (%.1f m/s at the peak): thrown at %.1f m/s (he went "
                        "%.1f; the boost x%.1f, past his top speed by %.0f m/s at most, one hand %.0f)", y, speed,
                        quest::length(v), kLookBothMore, kZipOverTogether, kZipOverMost);
    }
    g_ps.look_given++;
    g_ps.zips++;
    g_ps.zip_most = std::max(g_ps.zip_most, speed);
    g_look_given = LookGiven{true, now, way, quest::length(v), speed,
                             std::acos(std::clamp(dot(way, normalize(look)), -1.0f, 1.0f)) * 57.29578f};
    return true;
}

// ... each frame, before phys_web_hands' own yanks: whether each hand has trigger and then grip on a web of its own (`with`;
// phys_web_hands asks look_zip for such a hand's yank along its web too, so one yank is never both zips), and the pull in to
// him. `was`, `at`: each hand from the head and in the room a frame ago.
void phys_look_zip(const quest::FrameInfo& fi, const WorldFromRoom& w, bool with[2], double now, float dt) {
    static Vec3 s_was[2], s_at[2];
    static bool s_known[2] = {false, false};
    static YankMove s_move[2];
    const float grip[2] = {fi.controls.left_grip, fi.controls.right_grip};
    const Vec3 look = normalize(quest::rotate(fi.head.orientation, Vec3{0, 0, -1}));
    const Vec3 chest = fi.head.position - Vec3{0, 0.35f, 0};
    const bool shared = g_take[0].on || g_take[1].on;
    double from[2] = {g_look_from, g_look_from};
    bool ready = w.valid && g_settings.look_zip;
    for (int h = 0; h < 2; h++) {
        const PhysWeb& p = g_phys[h];
        const bool web = w.valid && p.rope.holding() && p.placed && !p.by_grip;
        with[h] = g_look_grip[h].step(grip[h], (g_phone_held && h == g_phone_hand) || climb_held(h), web, p.rope.shot_at, now) &&
                  g_settings.look_zip;
        const PhysWeb& held = p.rope.holding() ? p : g_phys[1 - h];
        if (held.rope.holding()) {
            from[h] = std::max(from[h], yank_from(held.rope.held_at));
            if (held.launch.on) ready = false;  // (a launch off a building under way)
        }
        const bool hand = g_frame_hands_valid && g_frame_hand[h].valid;
        const Vec3 at = hand ? g_frame_hand[h].grip.position : Vec3{0, 0, 0};
        const Vec3 rel = at - fi.head.position;
        if (!hand || !s_known[h] || !(dt > 1e-3f)) {
            s_move[h] = YankMove{};
        } else {
            // back along the web it holds, or in to him against his look: whichever is more
            const Vec3 moved = rel - s_was[h], mine = at - s_at[h];
            const Vec3 ways[2] = {look_pull_way(at, chest, look),
                                  held.rope.holding() && held.placed ? normalize(at - held.rope.end()) : Vec3{0, 0, 0}};
            const int i = dot(moved, ways[1]) > dot(moved, ways[0]) ? 1 : 0;
            const float ease = std::min(1.0f, dt / 0.02f);
            s_move[h].back += (std::clamp(dot(moved, ways[i]) / dt, -10.0f, 10.0f) - s_move[h].back) * ease;
            s_move[h].whole += (std::min(quest::length(moved) / dt, 12.0f) - s_move[h].whole) * ease;
            s_move[h].own += (std::clamp(dot(mine, ways[i]) / dt, -10.0f, 10.0f) - s_move[h].own) * ease;
        }
        s_was[h] = rel, s_at[h] = at, s_known[h] = hand;
    }
    if (!ready || !(with[0] || with[1])) {
        g_look_yank.clear();
        with[0] = with[1] = false;
    } else {
        const float y = g_look_yank.step(s_move, with, shared, from, now, dt);
        const bool by[2] = {g_look_yank.by[0], g_look_yank.by[1]};  // 1.0.1 (the hands it came from)
        if (y > 0) look_zip(fi, w, y, now, by);  // (its webs are let go: no other zip from this yank)
    }
    LookGiven& g = g_look_given;
    if (g.on && now - g.at >= kLookSeen) {
        g.on = false;
        const DriveState drv = swing_drive_state();
        const Vec3 v{drv.v[0], drv.v[1], drv.v[2]};
        const float s = quest::length(v);
        const float off = s > 0.5f ? std::acos(std::clamp(dot(v, g.way) / s, -1.0f, 1.0f)) * 57.29578f : 180.0f;
        g_ps.look_seen++;
        g_ps.look_before += g.before, g_ps.look_after += s, g_ps.look_off += off;
        g_ps.look_off_most = std::max(g_ps.look_off_most, off);
        TVR_LOG_LIMITED(80, kInfo, "vr: 0.6.11 a web zip where he looks: he went %.1f m/s, thrown at %.1f (%.0f deg off his look: the "
                        "street, a wall); %.2f s on he goes %.1f m/s, %.0f deg off it%s", g.before, g.thrown, g.off_aim, now - g.at, s,
                        off, drv.riding ? ", on his next web" : drv.flying ? "" : " (not flying: the game has him)");
    }
}

// 0.6.4 the hands on the webs, after phys_webs_frame: a free hand's grip closed round the other hand's web takes hold of it;
// a strong yank back along a web that holds is a web zip: thrown to where it sticks, the stronger the faster.
// 0.6.8 in the air the zip is a burst of speed along his swing, the web still held (the owner: "This is not a grapple
// shot"), on a strong deliberate yank only (swing_physics.h Yank); the launch over a building is from his feet or a wall.
void phys_web_hands(const quest::FrameInfo& fi, const MotionEvents& mev, bool seen, double now, float dt) {
    static WebGrip s_grip[2];
    static Vec3 s_was[2];
    static Vec3 s_at[2];  // 0.6.8 the hand in the room (its own motion, YankMove.own)
    static bool s_known[2] = {false, false};
    static web_climb::Lie s_lie[2];  // 1.0.1 (item 11: as the frame before had it, which the motion's pull went by)
    const WorldFromRoom w = seen && g_physics_on ? overlay_world() : WorldFromRoom{};
    const float grip[2] = {fi.controls.left_grip, fi.controls.right_grip};
    const float trigger[2] = {fi.controls.left_trigger, fi.controls.right_trigger};
    bool look_hand[2] = {false, false};
    phys_look_zip(fi, w, look_hand, now, dt);  // 0.6.11
    {  // 1.0.1 (item 11, web_climb.h): whether he is calm enough for a trigger on the web to be a climb's
        const DriveState drv = swing_drive_state();
        const bool feet = g_body_state == kMoveStanding || g_body_state == kMoveRunning || drv.stood;
        g_web_climb.step(g_phys[0].rope.holding() || g_phys[1].rope.holding(), feet,
                         std::sqrt(drv.v[0] * drv.v[0] + drv.v[1] * drv.v[1] + drv.v[2] * drv.v[2]),
                         g_take[0].on || g_take[1].on, now);
    }
    for (int h = 0; h < 2; h++) {
        // 0.6.5 (a hand that holds the phone or a wall: its grip is that one's, never a web's)
        const bool other = (g_phone_held && h == g_phone_hand) || g_hand_full[h] || climb_held(h);
        g_grip_now[h] = other ? 0.0f : grip[h];
        g_trig_now[h] = other ? 0.0f : trigger[h];
        s_grip[h].step(grip[h], other);
        const bool closed = s_grip[h].closed, pressed = s_grip[h].pressed;
        const int o = 1 - h;
        PhysWeb& theirs = g_phys[o];
        const bool hands = g_frame_hands_valid && g_frame_hand[h].valid && g_frame_hand[o].valid;
        WebTake& t = g_take[h];
        const bool can = w.valid && theirs.rope.holding() && theirs.placed && !g_phys[h].rope.live();
        if (!can || !(t.by_trigger ? web_climb::keeps(true, g_grip_now[h], g_trig_now[h]) : closed)) {
            if (t.on) clip(h, now, 0.35f, 0.02f, 0.03f, kFeelSwing);
            t.on = t.by_trigger = false;
        }
        const bool near_it = can && hands && !t.on &&
                             rope_at_hand(g_frame_hand[h].grip.position, g_frame_hand[o].grip.position, theirs.rope.end()) >= 0;
        if (near_it && !t.near_it) clip(h, now, 0.25f, 0.012f, 0.015f, kFeelSwing);  // it is there to take
        t.near_it = near_it;
        // 1.0.1 (item 11, web_climb.h): how this hand lies to it: whether its trigger takes it (the motion's next frame) or shoots
        web_climb::Lie lie;
        if (near_it && !other && !closed) {
            const quest::Pose& a = g_frame_hand[h].grip;
            lie = web_climb::lie(a.position, quest::rotate(fi.hand_aim[h].orientation, Vec3{0, 0, -1}),
                                 quest::rotate(a.orientation, Vec3{0, 0, -1}), g_frame_hand[o].grip.position, theirs.rope.end());
        }
        const bool by_trigger = mev.web_take[h] && can && hands && !t.on && !other;
        if (by_trigger || (mev.web_shot[h] && s_lie[h].known)) {
            TVR_LOG_LIMITED(80, kInfo, "vr: 1.0.1 the %s hand's trigger on his web: %s (%.0f cm from it, aimed %.0f degrees off it, its "
                            "handle %.0f; %s)", h == 0 ? "left" : "right", by_trigger ? "takes hold of it" : "a shot of its own",
                            100.0f * s_lie[h].dist, 57.3f * s_lie[h].aim, 57.3f * s_lie[h].handle,
                            g_web_climb.climbing ? "climbing" : g_web_climb.calm ? "calm" : "in a swing");
        }
        s_lie[h] = lie;
        if ((near_it && pressed) || by_trigger) {
            t.on = true;
            t.by_trigger = by_trigger;
            t.id = ++g_hold_ids;
            g_yank[h].clear();
            g_ps.taken[h]++;
            g_teach.web_taken = true;
            clip(h, now, 0.80f, 0.035f, 0.05f, kFeelSwing);
            game_sound(web_sound::kTension);  // 1.0.1 (item 77: his other hand taking the web was silent)
        }
        const bool may = g_web_climb.takes(h, lie, now) && !t.on;
        if (may && !t.may && g_web_climb.calm) clip(h, now, 0.35f, 0.015f, 0.02f, kFeelSwing);  // (its trigger takes it now)
        t.may = may;
        // the yank (0.6.8: swing_physics.h Yank, YankMove: the hand itself straight back along its web, fast and far; one
        // zip a web; never with both hands on one web, that is a climb; not in the first moment of its hold, nor in a launch)
        const bool own = g_phys[h].rope.holding();
        PhysWeb& web = own ? g_phys[h] : theirs;
        // 1.0.1 (move87): the yank of his own web asks for this hand alone (up to 1.0.0 also for the other one tracked)
        const bool mine_seen = g_frame_hands_valid && g_frame_hand[h].valid;
        const bool holds = w.valid && (own ? mine_seen : hands) && web.placed && (own || t.on);
        const bool shared = t.on || (own && g_take[o].on);
        const Vec3 rel = mine_seen ? g_frame_hand[h].grip.position - fi.head.position : Vec3{0, 0, 0};
        const Vec3 at_room = mine_seen ? g_frame_hand[h].grip.position : Vec3{0, 0, 0};
        if (!holds || !s_known[h] || !(dt > 1e-3f)) {
            g_yank[h].clear();
            g_yank_way[h] = g_yank_whole[h] = g_yank_own[h] = 0;
        } else {
            const Vec3 way = normalize(web.rope.end() - g_frame_hand[h].grip.position);
            const Vec3 moved = rel - s_was[h];
            const float back = std::clamp(-dot(moved, way) / dt, -10.0f, 10.0f);
            const float whole = std::min(quest::length(moved) / dt, 12.0f);
            const float mine = std::clamp(-dot(at_room - s_at[h], way) / dt, -10.0f, 10.0f);
            const float ease = std::min(1.0f, dt / 0.02f);
            g_yank_way[h] += (back - g_yank_way[h]) * ease;
            g_yank_whole[h] += (whole - g_yank_whole[h]) * ease;
            g_yank_own[h] += (mine - g_yank_own[h]) * ease;
            // 0.6.10 (swing_physics.h kYankBrace): a pull begun as the web catches is the brace, never a yank; one begun
            // after it counts from its own start (0.6.9 counted nothing in the first 0.25 s: the air's shoot-and-yank cut)
            const bool ready = !shared && !web.launch.on;
            if (now - web.rope.held_at > 0.06 && g_yank_before[h].step(g_yank_way[h], now, dt)) g_ps.yanks_067++;
            float y = 0;
            if (ready) {
                const double was_last = g_yank[h].last;
                // 1.0.1 (item 56, swing_physics.h kZipTogether): the other hand zipped a moment ago: this hand's yank with it
                // counts at the two-hand thresholds (kYankTogether*); alone, the yank's own
                const bool second = now - g_zip_fresh_at[o] <= kZipTogether;
                Yank alone = g_yank[h];  // (for the log: whether the yank's own thresholds would have caught it too)
                const float strict = second ? alone.step(YankMove{g_yank_way[h], g_yank_whole[h], g_yank_own[h]}, now, dt,
                                                         web.rope.shot_at, yank_from(web.rope.held_at)) : 0.0f;
                y = g_yank[h].step(YankMove{g_yank_way[h], g_yank_whole[h], g_yank_own[h]}, now, dt, web.rope.shot_at,
                                   yank_from(web.rope.held_at), g_settings.quick_webs ? kYankShort : second ? kYankTogetherTravel : kYankTravel,
                                   second ? kYankTogetherSpeed : kYankSpeed);
                if (second && y > 0 && !(strict > 0)) g_ps.zip_two_soft++;
                if (y > 0 && now - web.rope.held_at <= 0.25) g_ps.yank_early++;  // (0.6.9's gate: cut or later)
                if (y > 0 && now - was_last < kYankRest) g_ps.yank_chain++;      // (0.6.9's rest: refused)
            } else {
                g_yank[h].clear();
            }
            // 0.6.11 trigger and grip on this web: its yank is the zip where he looks (none: on his feet, a wall ahead: as before)
            const bool this_hand[2] = {h == 0, h == 1};  // 1.0.1 (its yank: its line alone)
            if (y > 0 && own && look_hand[h] && look_zip(fi, w, y, now, this_hand)) y = 0;
            else if (y > 0 && own && closed && g_settings.look_zip && !look_hand[h]) g_ps.look_fist++;
            // 0.6.9 (inputs J, swing_physics.h ZipGrow): the zip just given grows as the pull goes on harder
            if (y <= 0 && g_settings.swing_zip) {
                const float more = g_zip_grow[h].step(now, g_yank_own[h] >= kYankOwn * g_yank_way[h] ? g_yank_way[h] : 0.0f);
                if (more > 0) {
                    const float z[3] = {g_zip_grow_way[h].x * more, g_zip_grow_way[h].y * more, g_zip_grow_way[h].z * more};
                    swing_drive_boost(z);
                    g_zip_grown++;
                    g_zip_grown_most = std::max(g_zip_grown_most, g_zip_grow[h].given);
                    g_ps.zip_most = std::max(g_ps.zip_most, g_zip_grow[h].given);
                    TVR_LOG_LIMITED(60, kInfo, "vr: 0.6.9 the web zip grew with the pull (the %s hand: %.1f m/s now): +%.1f m/s, "
                                    "%.1f in all", h == 0 ? "left" : "right", g_zip_grow[h].peak, more, g_zip_grow[h].given);
                }
            }
            if (y > 0 && g_settings.swing_zip) {
                // 0.6.5: times the option zip_strength; a web stuck to something launches him over it and lets go as he
                // passes it (swing_physics.h Launch); a web in the air zips him to it as 0.6.4
                // 0.6.8: the launch and that zip on his feet or a wall only; in the air the zip is along his swing
                // 0.6.6 the game's Web Lift skill (web_lift.h): in the air or on the web (never from his feet, never on a
                // wall), each level he bought throws him up faster, as the game's own pull up; with none, as before
                bool air = (g_body_state == kMoveAir || g_body_state == kMoveSwinging) && !g_climb_has && g_up_known;
                if (air) {  // (a web held on his feet: the drive stands him on the ground)
                    const DriveState drv = swing_drive_state();
                    air = !drv.stood && !(std::isfinite(drv.height) && drv.height < 0.3f);
                }
                float speed = air ? boost_speed(y, g_settings.zip_now()) : zip_speed(y, g_settings.zip_now());
                float throw_v[3];
                const bool launch = !air && web.rope.surface && launch_from(own ? h : o, web.end_w, y, throw_v, speed);
                const int lift_level = air ? web_lift_now() : 0;
                float up_w[3] = {0, 0, 0};
                up_w[g_up_axis == 0 ? 0 : g_up_axis == 1 ? 1 : 2] = g_up_sign;
                bool lifted = false;
                bool zipped = true;
                bool together = false;  // 1.0.1 (item 56)
                if (air) g_ps.air_yanks++;
                if (launch) {
                    swing_drive_launch(throw_v);
                    web.launch.begin(now);
                    g_ps.launches++;
                    g_ps.launch_most = std::max(g_ps.launch_most, speed);
                } else if (air) {
                    // 0.6.8 the web zip of a swinging game: a burst of speed along his swing round where this web sticks
                    // (the way he looks if he hardly swings), the web still held: he swings on with it
                    const Vec3 ahead = normalize(quest::rotate(fi.head.orientation, Vec3{0, 0, -1}));
                    const DriveState drv = swing_drive_state();
                    const Vec3 v{drv.v[0], drv.v[1], drv.v[2]};
                    float z[3];
                    zipped = zip_along(own ? h : o, web.end_w, ahead, v, w, speed, z);
                    if (zipped) {
                        lifted = web_lift_throw(z, up_w, lift_level, kLaunchCap);
                        if (lifted) g_ps.lift_most = std::max(g_ps.lift_most, z[0] * up_w[0] + z[1] * up_w[1] + z[2] * up_w[2]);
                        // 1.0.1 (item 56): the other hand's fresh zip a moment ago: both hands together, the bigger zip
                        // (swing_physics.h zip_begin `together`); alone, as before
                        together = now - g_zip_fresh_at[o] <= kZipTogether;
                        swing_drive_boost(z, together);
                        if (together) {
                            g_ps.zip_two++;
                            g_ps.zip_two_lag += static_cast<float>(now - g_zip_fresh_at[o]);
                            TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 zip: two hands together (the %s hand %.2f s after the other, %.1f "
                                            "m/s at its peak): +%.1f m/s more, past his top speed by %.0f m/s at most (one hand "
                                            "%.0f; he went %.1f m/s)", h == 0 ? "left" : "right", now - g_zip_fresh_at[o], y,
                                            speed, kZipOverTogether, kZipOverMost, quest::length(v));
                        }
                        g_zip_fresh_at[h] = now;
                        g_ps.boosts++;
                        // 0.6.9 (inputs J): the pull still going on adds to it (not with Web Lift's throw: that is its own)
                        const float zl = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
                        if (!lifted && zl > 0.1f) {
                            g_zip_grow[h].begin(now, y, speed, g_settings.zip_now());
                            g_zip_grow_way[h] = Vec3{z[0] / zl, z[1] / zl, z[2] / zl};
                        } else {
                            g_zip_grow[h].stop();
                        }
                        TVR_LOG_LIMITED(60, kInfo, "vr: 0.6.8 web zip (the %s hand: %.1f m/s at its peak, %.2f s after the web "
                                        "held): +%.1f m/s along his swing (he went %.1f m/s)%s", h == 0 ? "left" : "right", y,
                                        now - web.rope.held_at, speed, quest::length(v),
                                        lifted ? ", Web Lift took it up faster" : "");
                    } else {
                        g_ps.zip_unknown++;
                    }
                    // 0.6.11 (the other zip told once he has the first)
                    static int s_air_zips = 0;
                    if (zipped && g_settings.look_zip && ++s_air_zips == 3) {
                        g_menu.hint("hint_look_zip_0611", "A web zip where you look: in the air, hold the trigger "
                                    "(your web), then squeeze that hand's grip too, and yank it toward you. The "
                                    "trigger alone and a yank zips along your swing, as before.", now);
                    }
                    // 1.0.1 (item 56): the two-hand zip told once, after a few zips by one hand and none yet by two
                    static int s_one_zips = 0;
                    static bool s_two_seen = false;
                    s_two_seen = s_two_seen || together;
                    if (zipped && !s_two_seen && ++s_one_zips == 6) {
                        g_menu.hint("hint_zip_two_101", "A bigger web zip: with a web in each hand, yank both hands back "
                                    "together. Two hands zip you clearly faster than one.", now);
                    }
                } else {  // (his feet or a wall, a web in the air or within 5 m: to where it sticks, as 0.6.4)
                    float z[3];
                    for (int i = 0; i < 3; i++) {
                        z[i] = (w.lin[3 * i] * way.x + w.lin[3 * i + 1] * way.y + w.lin[3 * i + 2] * way.z) * speed /
                               std::max(1e-3f, w.scale);
                    }
                    swing_drive_zip(z);
                }
                if (lifted) {
                    g_ps.lifted++;
                    g_menu.hint("hint_lift_066", "Your Web Fluid Upgrade (the game's Web Lift skill): a web above you pulls "
                                "you up faster when you yank it in the air, more with each level.", now);
                }
                if (zipped && air && !launch) {
                    // 0.6.8 felt as a zip: the line snaps taut, then the speed rushes on (swing_physics.h zip_feel, played
                    // in web_haptics), the other hand a lighter echo
                    g_zip_felt_at[h] = now;
                    const float size = speed / zip_strength_ok(g_settings.zip_now());
                    g_zip_felt_k[h] = std::clamp((size - kBoostLeast) / (kBoostMost - kBoostLeast), 0.0f, 1.0f);
                    clip(h, now, 1.00f, kZipCrack, 0.05f, kFeelSwing);
                    if (together) {  // 1.0.1 (item 56): both hands crack as one, both rushes at their fullest
                        g_zip_felt_k[h] = g_zip_felt_k[o] = 1.0f;
                        clip(o, now, 1.00f, kZipCrack, 0.05f, kFeelSwing);
                    } else {
                        clip(o, now, kZipFeelOther, kZipCrack, 0.10f, kFeelSwing);
                    }
                } else if (zipped) {
                    clip(h, now, 1.00f, launch ? 0.12f : 0.09f, launch ? 0.22f : 0.16f, kFeelSwing);
                    clip(o, now, 0.45f, 0.04f, 0.08f, kFeelSwing);
                }
                if (zipped) {
                    web.rope.tug_at = now;
                    web.rope.tug = 1;
                    web_sound_zip(now, in_combat(now) || player_fighting());  // 1.0.4 (silent: "web sound should just play when you click trigger to shoot the web")
                    g_ps.zips++;
                    g_ps.zip_most = std::max(g_ps.zip_most, speed);
                }
            }
        }
        s_was[h] = rel;
        s_at[h] = at_room;
        s_known[h] = mine_seen;  // 1.0.1 (move87; was both hands: the yank above was cleared with the other one lost)
    }
}

// The webs to draw this frame (over the game's own lines, web_strands) and the shots the depth is to look along.
void phys_web_strands(OverlayFrame& ov, double now, float dt) {
    for (int h = 0; h < 2; h++) {
        PhysWeb& p = g_phys[h];
        if (p.rope.state == RopeState::kNone || !p.placed || p.lost_at >= 0) continue;
        const HandInput& hi = g_frame_hand[h];
        if (!g_frame_hands_valid || !hi.valid) {
            ov.web[h] = WebStrand{};
            continue;
        }
        Vec3 wrist, fingers, back;
        glove_frame(hi.grip, h == 0, wrist, fingers, back);
        const Vec3 shooter = p.by_grip ? hi.grip.position : web_shooter(wrist, fingers, back);
        const WebStrand game = ov.web[h];
        WebStrand s = p.rope.strand(shooter, now);
        // a web the game could not hang him from (below him, too near): he swings on its own pick, and the strand goes there
        const bool theirs = p.rope.state == RopeState::kSwinging && !p.anchor_ok && game.on && !swing_drive_state().riding;
        p.to_game = std::clamp(p.to_game + (theirs ? dt : -dt) / 0.25f, 0.0f, 1.0f);
        if (game.on && p.to_game > 0) s.to = s.to + (game.to - s.to) * p.to_game;
        ov.web[h] = s;
        g_ps.strand_frames[h] += s.on ? 1 : 0;
        if (p.ask != 0 && p.rope.state == RopeState::kFlying) {
            ov.web_ray[h].on = true;
            ov.web_ray[h].id = p.ask;
            ov.web_ray[h].from = p.rope.origin;
            ov.web_ray[h].dir = p.rope.dir;
            if (p.fine) ov.web_ray[h].lo = p.coarse.lo, ov.web_ray[h].range = p.coarse.hi;
        }
    }
    // a web in both hands: from the lower hand to the upper one, hanging a little, and on from there
    for (int h = 0; h < 2; h++) {
        WebStrand& low = ov.web[1 - h];
        if (!g_take[h].on || !low.on || !g_frame_hands_valid || !g_frame_hand[h].valid) continue;
        const Vec3 at = g_frame_hand[h].grip.position;
        const bool upper = quest::length(low.to - at) < quest::length(low.to - low.from);
        ov.web[h] = low;
        ov.web[h].from = at;
        // (0.6.8: the piece between his hands has no twirl, ripple or splat: those are the line's to where it sticks)
        WebStrand& between = upper ? low : ov.web[h];
        if (upper) {
            low.to = at;
        } else {
            ov.web[h].to = low.from;
        }
        between.slack = 0.04f;
        between.bow = between.ripple = between.splat = 0;
        g_ps.strand_frames[h]++;
    }
    // 0.6.11 a zip where he looks: the two lines shot ahead, that pull him there and let go; gone the moment he shoots a web
    for (int h = 0; h < 2; h++) {
        LookLine& l = g_look_line[h];
        if (l.rope.state == RopeState::kNone) continue;
        const WorldFromRoom w = overlay_world();
        if (!w.valid || g_phys[h].rope.live() || g_take[h].on || !g_frame_hands_valid || !g_frame_hand[h].valid) {
            l.rope = WebRope{};
            continue;
        }
        Vec3 wrist, fingers, back;
        glove_frame(g_frame_hand[h].grip, h == 0, wrist, fingers, back);
        const Vec3 shooter = web_shooter(wrist, fingers, back);
        const Vec3 from = room_of(w, l.from_w);
        l.rope.place(from, room_of(w, l.end_w) - from);
        l.rope.step(shooter, now);
        l.rope.swing();  // (taut: it pulls him)
        if (l.rope.live() && now - l.rope.shot_at > kLookLineSeconds) l.rope.let_go(now, &shooter);
        world_of(w, l.rope.origin, l.from_w);
        world_of(w, l.rope.end(), l.end_w);
        ov.web[h] = l.rope.strand(shooter, now);
        g_ps.strand_frames[h] += ov.web[h].on ? 1 : 0;
    }
}

// 0.6.3 his webs for the eyes (web_strand.h): from each wrist's shooter to where the game's line ends, both in the room.
// (`other`, item 104: the world's place in the room for the grapple's cable in third person, where the port draws no web)
long g_lone_lines[2] = {0, 0};  // 1.0.2: pictures a line of the game's was at that hand and no web of his: not drawn (the 10 s log)
void web_strands(WebStrand out[2], bool own, double now, const WorldFromRoom* other = nullptr) {
    static int s_state[2] = {0, 0};
    static double s_shot[2] = {-10, -10}, s_gone[2] = {-10, -10}, s_held[2] = {-10, -10};
    static Vec3 s_end[2];
    static WebLook s_look[2];  // 0.6.8 each shot its own look (web_strand.h web_look; the game's swing: his speed unknown)
    static std::uint32_t s_looks = 0;
    const WorldFromRoom w = own ? overlay_world() : other != nullptr ? *other : WorldFromRoom{};
    for (int h = 0; h < 2; h++) {
        out[h] = WebStrand{};
        WebLine line;
        const bool there = w.valid && engine_camera_web_line(h, line) && line.state <= 2;
        const bool seen = there && web_line_life::game_line_drawn(own && g_physics_on, g_phys[h].rope.state != RopeState::kNone);  // 1.0.2
        if (there && !seen) {
            g_lone_lines[h]++;
            if (s_state[h] != 0) s_state[h] = 0;
            s_gone[h] = -10;  // (nor does it fade out from there)
            continue;
        }
        if (!w.valid) {
            s_state[h] = 0;
            s_gone[h] = -10;
            continue;
        }
        if (seen) {
            s_end[h] = room_of(w, line.end);
            if (s_state[h] == 0) {
                s_shot[h] = now;
                s_look[h] = web_look(++s_looks * 2u + static_cast<std::uint32_t>(h), 0, 0, 0, s_look[h].set);
                if (g_settings.web_straight) web_straighten(s_look[h]);  // 1.0.1 (M6)
            }
            if (line.state == 2 && s_state[h] != 2) s_held[h] = now;
            s_state[h] = line.state;
        } else if (s_state[h] != 0) {
            s_state[h] = 0;
            s_gone[h] = now;
        }
        const float going = seen ? 0.0f : static_cast<float>((now - s_gone[h]) / 0.22);
        const HandInput& hi = g_frame_hand[h];
        if (going >= 1.0f || !g_frame_hands_valid || !hi.valid) continue;
        Vec3 wrist, fingers, back;
        glove_frame(hi.grip, h == 0, wrist, fingers, back);
        WebStrand& s = out[h];
        s.from = web_shooter(wrist, fingers, back);
        s.to = s_end[h];
        const float len = quest::length(s.to - s.from);
        s.on = std::isfinite(len) && len > 0.05f;
        s.out = std::clamp(static_cast<float>((now - s_shot[h]) * kWebSpeed * (g_settings.web_straight ? kWebQuick : 1.0f)) / std::max(len, 0.1f), 0.0f, 1.0f);
        s.alpha = 1.0f - going;
        s.slack = seen ? (s_state[h] == 2 ? 0.0f : 0.02f * len) : 0.05f * len * going;
        // 0.6.5 the game's twirl on the way out, then straight (its own line is not drawn in first person: one web)
        if (seen && s_state[h] == 1) {
            s.to = s.from + (s.to - s.from) * s.out;
            web_fly(s, s_look[h], s.out, len * s.out, static_cast<float>(now - s_shot[h]), h == 0 ? -1.0f : 1.0f);
            s.out = 1;
        } else if (seen && s_state[h] == 2) {
            // (0.6.8: no splat: where the game's line holds may be the air)
            web_catch(s, s_look[h], static_cast<float>(now - s_held[h]), len, h == 0 ? -1.0f : 1.0f, false);
        }
        g_strand_frames[h] += s.on ? 1 : 0;
    }
}

// (0.6.1: the player's chest, g_chest: step_chest, near arm_targets' g_body_state)
// the 10 s log: the chest off the head's yaw, and off the room's forward (0.6.0's target), degrees
long g_chest_n = 0;
double g_chest_head_sum = 0, g_chest_room_sum = 0;
float g_chest_head_most = 0, g_chest_room_most = 0;

void step_chest(const quest::FrameInfo& fi, float dt) {
    const Quat q = fi.head.orientation;
    const Vec3 f = quest::rotate(q, Vec3{0, 0, -1}), u = quest::rotate(q, Vec3{0, 1, 0});
    const float fa[3] = {f.x, f.y, f.z}, ua[3] = {u.x, u.y, u.z};
    const float head_yaw = level_yaw(fa, ua);
    float hx = 0, hz = 0;  // the middle of both hands from the head, on the floor (both tracked, else none)
    if (g_frame_hands_valid && g_frame_hand[0].valid && g_frame_hand[1].valid) {
        const Vec3 mid = (g_frame_hand[0].grip.position + g_frame_hand[1].grip.position) * 0.5f - fi.head.position;
        hx = mid.x;
        hz = mid.z;
    }
    g_chest.step(head_yaw, hx, hz, dt);
    g_chest_rel = quest::wrap_angle(g_chest.yaw - g_anchor_yaw);
    g_chest_valid = g_chest.known && std::isfinite(g_chest_rel);
    if (g_chest_valid) {
        const float off_head = std::fabs(quest::wrap_angle(head_yaw - g_chest.yaw)) * 57.2958f;
        const float off_room = std::fabs(g_chest_rel) * 57.2958f;
        g_chest_n++;
        g_chest_head_sum += off_head;
        g_chest_room_sum += off_room;
        g_chest_head_most = std::max(g_chest_head_most, off_head);
        g_chest_room_most = std::max(g_chest_room_most, off_room);
    }
}

// ---- 0.6.1 the game's minimap (option "minimap", vr/minimap.h): 0 on the HUD near an objective, 1 on the wrist, 2
// always on the HUD
minimap::NearObjective g_mm_near;
minimap::WristGlance g_mm_glance;
minimap::Objective g_mm_obj;
minimap::WristDisc g_mm_disc[2];
float g_mm_hud_alpha = 1.0f;  // the HUD's disc this frame (1 as the game draws it)
long g_mm_reads = 0, g_mm_known = 0, g_mm_none = 0, g_mm_unread = 0, g_mm_hidden_frames = 0, g_mm_frames = 0;
long g_mm_wrist_frames = 0;
float g_mm_nearest = -1, g_mm_farthest = -1;

// 1.0.1 (item 23) the Map app's part of the phone's draw (the GL thread, after the game's step): the city map taken once
// (again after a new context), the view (Java's, this frame), him (his place, the way he looks), the game's target (the
// minimap's reading: the arrow's, or the nearest mission in free roam) and the crime the map shows.
void phone_map_draw(JNIEnv* env, PhoneRenderer::Draw& pd, double now) {
    if (!g_phone_map || g_phone_state != kPhoneUi) return;
    if (g_phone_map_buf != nullptr && !g_phone_gl.has_map()) {
        const auto* px = static_cast<const unsigned char*>(env->GetDirectBufferAddress(g_phone_map_buf));
        if (px != nullptr && g_phone_gl.set_map(px, kMapTexW, kMapTexH)) {
            g_phone_map_sets++;
            LOGI("1.0.1 vr: the phone's city map taken (%d x %d, its mips)%s", kMapTexW, kMapTexH,
                 g_phone_map_sets > 1 ? ": again, a new GL context" : "");
        }
    }
    pd.map = true;
    std::copy(g_phone_map_view, g_phone_map_view + 4, pd.map_view);
    float pos[3] = {}, mx = 0, my = 0;
    pd.map_me = player_position(pos) && map_px_of(pos, mx, my);
    if (pd.map_me) {
        float ux = 0, uy = 0;
        const bool way = now - g_map_way_at < 0.5 && map_way(g_map_rect, g_map_way[0], g_map_way[1], ux, uy);
        pd.map_me_at[0] = mx;
        pd.map_me_at[1] = my;
        pd.map_me_at[2] = way ? ux : 0.0f;
        pd.map_me_at[3] = way ? uy : 0.0f;
    }
    float tx = 0, ty = 0;
    pd.map_target = g_mm_obj.seen == minimap::Seen::kKnown && map_px_of(g_mm_obj.pos, tx, ty);
    pd.map_target_at[0] = tx;
    pd.map_target_at[1] = ty;
    pd.map_crime[0] = g_phone_map_view[4];
    pd.map_crime[1] = g_phone_map_view[5];
    pd.map_crime[2] = g_phone_map_view[6];
}

// 1.0.1 (item 59 D): a crime off the phone (its place's id; CrimeAlerts::kNoTarget: the one told by the arrow alone)
void crime_off_the_phone(JNIEnv* env, int place_id) {
    if (g_ph_crime_reached == nullptr || g_phone_cls == nullptr || g_phone_broken) return;
    env->CallStaticVoidMethod(g_phone_cls, g_ph_crime_reached, static_cast<jint>(place_id));
    java_ok(env, "the phone's crime reached", g_phone_broken);
}

void crime_to_the_phone(JNIEnv* env, bool placed, float x, float y, float metres, int place_id) {
    if (g_ph_crime == nullptr || g_phone_cls == nullptr || g_phone_broken) return;
    env->CallStaticVoidMethod(g_phone_cls, g_ph_crime, static_cast<jboolean>(placed), static_cast<jfloat>(x),
                              static_cast<jfloat>(y), static_cast<jfloat>(metres), static_cast<jint>(place_id));
    java_ok(env, "the phone's crime alert", g_phone_broken);
}

// 1.0.1 (item 59 D, crime_places.h): by the game's own list of its running crimes: the one told is the nearest that just
// started, at its own place; it leaves the phone as he begins it, is at it or fights there, or as the game ends it (he
// swung away, a mission began, another save). False: the list was not there (`sounds` then go by the arrow, as before).
bool crimes_by_the_game(JNIEnv* env, int sounds, bool fight, double now) {
    if (sounds == 0 && g_frames % 4 != 0) return true;
    const Crimes list = read_crimes();
    float me[3] = {};
    if (!list.read || !player_position(me)) return false;
    for (int i = g_crime_book.told() - 1; i >= 0; i--) {
        const int id = g_crime_book.told_at(i);
        const CrimeBook::Over o = CrimeBook::over(list, id, me, fight);
        if (o == CrimeBook::kStays) continue;
        g_crime_book.take(id);
        g_crimes.over(id);
        LOGI("1.0.1 vr: a crime off the phone (%s): place %d, %d of the game's crimes run", CrimeBook::why(o), id, list.n);
        crime_off_the_phone(env, id);
    }
    if (sounds == 0) {
        g_crime_book.seen(list);
        return true;
    }
    const Crime* c = g_crime_book.started(list, me);
    g_crime_book.seen(list);
    if (list.n == 0) return false;  // (a sound and no crime: not the list this reads)
    float x = 0, y = 0;
    if (c == nullptr || !map_px_of(c->pos, x, y)) {
        LOGI("1.0.1 vr: the game started crimes (its sound): %d run, none new to tell of", list.n);
        return true;
    }
    const float metres = CrimeBook::metres(*c, me);
    const CrimeBook::Over o = CrimeBook::over(list, c->place_id, me, fight);
    LOGI("1.0.1 vr: the game started crimes (its sound): %d run, the nearest new one at place %d, %.0f m away, map %.0f, %.0f%s%s",
         list.n, c->place_id, metres, x, y, o == CrimeBook::kStays ? "" : ": not told: ", CrimeBook::why(o));
    if (o != CrimeBook::kStays) return true;
    g_crime_book.tell(c->place_id);
    g_crimes.tell(now, c->place_id);
    crime_to_the_phone(env, true, x, y, metres, c->place_id);
    return true;
}

// 1.0.1 (item 23d, crime_waypoint.h) the waypoint toward the crime he chose on the phone: the wrist map's mark, and where the
// game's arrow shows (third person) that arrow, until it is reached, begun or over. After the step, on the game's thread.
// Nothing is read while there is none.
void crime_waypoint_frame(double now, bool fight) {
    if (g_crime_waypoint.any() && g_frames % 4 == 0) {
        float me[3] = {};
        const bool here = player_position(me);
        const Crimes list = here ? read_crimes() : Crimes{};
        const GameTarget game = here ? read_target() : GameTarget{};
        const int was = g_crime_waypoint.on();
        const CrimeWaypoint::Out o = g_crime_waypoint.step(now, list, game, [](int id) { return g_crime_book.told_of(id); }, me, fight);
        if (o.why != nullptr) {
            LOGI("1.0.1 crime waypoint: %s at place %d: %s (the game's arrow led there %ld times)", o.stands ? "off," : "not set,",
                 o.place, o.why, engine_camera_arrow_turned());
        }
        const int on = g_crime_waypoint.on();
        const Crime* c = on != minimap::kNoId ? list.find(on) : nullptr;
        if (c != nullptr) std::copy(c->pos, c->pos + 3, g_crime_waypoint_at);
        if (on != was && c != nullptr) {
            LOGI("1.0.1 crime waypoint: on, place %d, %.0f m away (the game's own target: %s %d)", on, CrimeBook::metres(*c, me),
                 game.set ? "place" : "its map's circle,", game.id);
        }
    }
    engine_camera_arrow_to(fight ? minimap::kNoId : g_crime_waypoint.on(), g_frames);
}

// 1.0.1 (item 23d) the way to it on the wrist map's rim (x right, y up; the disc's top the way he looks). False: none, or a
// fight is on.
bool crime_waypoint_way(double now, float out[2]) {
    float me[3] = {}, mx = 0, my = 0, x = 0, y = 0, ux = 0, uy = 0;
    return g_crime_waypoint.on() != minimap::kNoId && now - g_map_way_at < 0.5 && !in_combat(now) && !player_fighting() &&
           player_position(me) && map_px_of(me, mx, my) && map_px_of(g_crime_waypoint_at, x, y) &&
           map_way(g_map_rect, g_map_way[0], g_map_way[1], ux, uy) && way_on_disc(mx, my, x, y, ux, uy, out);
}

// 1.0.1 (item 23, phone_map.h CrimeAlerts) each play frame: the game's "a crime started" sound (counted by the sound hook
// while the option is on), its place (the game's own, crimes_by_the_game; else its target as it changes right after), told
// to the phone (PhoneUi.crimeAlert), and its soft buzz in the phone hand once no fight is on.
void crime_alerts_frame(JNIEnv* env, double now) {
    const bool on = g_settings.phone_alerts && g_settings.phone_menus;
    crime_watch(on);  // (the hook counts from the next step)
    int n = take_crimes();
    if (!on) {
        while (g_crime_book.told() > 0) {  // 1.0.1 (item 59 D): switched off: what it told leaves the phone too
            const int id = g_crime_book.told_at(0);
            g_crime_book.take(id);
            crime_off_the_phone(env, id);
        }
        g_crimes.clear();
        crime_waypoint_frame(now, false);
        return;
    }
    if (crimes_by_the_game(env, n, in_combat(now) || player_fighting(), now)) n = 0;
    crime_waypoint_frame(now, in_combat(now) || player_fighting());
    const bool known = g_mm_obj.seen == minimap::Seen::kKnown;
    const int id = known ? static_cast<int>(g_mm_obj.id) : CrimeAlerts::kNoTarget;
    if (n > 0) {
        g_crimes.sound(now, id);
        LOGI("1.0.1 vr: the game started a crime (its sound); the game's target before it: %d", id);
    }
    float x = 0, y = 0, mx = NAN, my = NAN;
    if (known) map_px_of(g_mm_obj.pos, mx, my);
    const int told = g_crimes.step(now, known, id, mx, my, x, y);
    const bool fight = in_combat(now) || player_fighting();
    // 1.0.1 (item 53): a crime he is at, or begins to fight at: no alert (told this frame) or the alert leaves the phone
    const bool reached = g_crimes.reached(now, id, known ? g_mm_obj.metres : -1.0f, fight);
    if (reached) {
        LOGI("1.0.1 vr: a crime reached (%s, %.0f m from its place%s): %s", fight ? "a fight began" : "he is at it",
             known ? g_mm_obj.metres : -1.0f, known ? "" : ", unknown", told != CrimeAlerts::kNothing
             ? "its alert not told" : "its alert taken off the phone, its buzz dropped");
        if (told == CrimeAlerts::kNothing) crime_off_the_phone(env, CrimeAlerts::kNoTarget);
    }
    if (told != CrimeAlerts::kNothing && !reached) {
        const bool placed = told == CrimeAlerts::kPlaced;
        const float metres = placed ? g_mm_obj.metres : -1.0f;
        LOGI("1.0.1 vr: a crime alert to the phone: %s", placed ? "at the game's new target" : "no new target came: without a place");
        if (placed) LOGI("1.0.1 vr: ... the target %d, %.0f m away, map %.0f, %.0f", id, metres, x, y);
        crime_to_the_phone(env, placed, x, y, metres, CrimeAlerts::kNoTarget);
    }
    if (g_crimes.buzz(now, fight || g_told_waits)) {  // (a soft double tick: the phone's; 1.0.1, item 53: nor in a film or the pause)
        clip(g_phone_hand, now, 0.30f, 0.03f, 0.05f, kFeelMenu);
    }

}

// Each 3D frame, after the HUD's place: the objective read (every 4th frame: guest reads only), the HUD's disc's fade
// and the wrist's glance. The headset's poses (tracking space): the glance is in the room, not the game's world.
void minimap_frame(const quest::FrameInfo& fi, double now) {
    const int mode = std::clamp(g_settings.minimap, 0, 2);
    if (g_frames % 4 == 0 || g_mm_reads == 0) {
        g_mm_obj = minimap::read_objective();
        g_mm_reads++;
        if (g_mm_obj.seen == minimap::Seen::kKnown) {
            g_mm_known++;
            if (g_mm_nearest < 0 || g_mm_obj.metres < g_mm_nearest) g_mm_nearest = g_mm_obj.metres;
            g_mm_farthest = std::max(g_mm_farthest, g_mm_obj.metres);
        } else if (g_mm_obj.seen == minimap::Seen::kNone) {
            g_mm_none++;
        } else {
            g_mm_unread++;
        }
    }
    // the time since the last 3D frame (not the display's period: with smoother motion the game steps every other one)
    static double s_last = -1;
    const float dt = s_last < 0 ? 0.0f : static_cast<float>(now - s_last);
    s_last = now;
    if (mode == 0) {
        g_mm_hud_alpha = g_mm_near.update(dt, g_mm_obj.seen, g_mm_obj.metres, in_combat(now));
    } else {
        // 1.0.1 on the wrist (the default now): only there, never in his view (the owner, session 110), not even while the
        // game's tutorial card speaks of the map (it says only: press Menu)
        g_mm_hud_alpha = mode == 2 ? 1.0f : 0.0f;
    }
    g_mm_frames++;
    if (g_mm_hud_alpha < 0.01f) g_mm_hidden_frames++;
    if (mode == 1) {
        for (int h = 0; h < 2; h++) {
            g_mm_disc[h] = minimap::WristDisc{};
            if (!fi.hand_valid[h]) continue;
            Vec3 wrist, fingers, back;
            glove_frame(fi.hand_grip[h], h == 0, wrist, fingers, back);
            g_mm_disc[h] = minimap::wrist_disc(wrist, fingers, back);
        }
        const Vec3 forward = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
        // 1.0.1 (item 59 D): in a fight the counter block's pose brings no map up (one arm raised to look at still does)
        bool guard = false;
        if ((in_combat(now) || player_fighting()) && fi.hand_valid[0] && fi.hand_valid[1]) {
            const float yaw = quest::tracking_yaw(fi.head.orientation);
            const Vec3 hands[2] = {fi.hand_grip[0].position, fi.hand_grip[1].position};
            guard = moves::guard_place(hands, quest::neck_of(fi.head), Vec3{-std::sin(yaw), 0, -std::cos(yaw)});
        }
        g_mm_glance.update(dt, g_mm_disc, fi.head.position, forward, guard);
    } else {
        g_mm_glance = minimap::WristGlance{};
    }
}

// ---- 0.6.5 climbing by hand and wall runs (the owner: "When near a wall / gripping at a wall (make sure the hand
// detects when it's right on a wall before it allows you to grip it to climb) you can click grip and the hand properly
// latches on to the wall and you can climb, using both hands of course. You can launch yourself off a wall using one hand
// as needed, and when near a ledge you auto climb / clamber." and "if swinging, and you hit a wall, you wall run on it
// and keep momentum"). Physics swinging in first person only (climb.h moves him as swing_drive.h does); third person
// keeps the game's own wall.

// Hand `h`'s hold let go of: drawn off it (`count`: why, for the log).
void climb_release(int h, long* count = nullptr) {
    ClimbHand& c = g_climb[h];
    if (!c.latch.latched) return;
    c.latch.drop();
    c.off = 1;
    if (count != nullptr) (*count)++;
}
bool climb_release_both(long* count = nullptr) {
    const bool any = climb_held(0) || climb_held(1);
    climb_release(0);
    climb_release(1);
    if (any && count != nullptr) (*count)++;
    return any;
}

// The webs that bear him stood down (the web stays in the hand): a hold or a wall run bears him now; in the air again,
// a web still held bears him as ever.
void climb_stand_webs(double now) {
    for (PhysWeb& p : g_phys) {
        if (p.rope.state != RopeState::kSwinging) continue;
        p.rope.stand();
        p.stood = true;
        p.pulled_at = now;
        g_ps.stood++;
    }
}

// The hold hand `h` takes on the surface it is right on (ClimbHand.seen_*, the room): where it holds in the world, and
// his hand at rest on it (the palm 4 mm off it, laid flat, the fingers along it as the player's point).
bool climb_take(int h, const quest::FrameInfo& fi, const ArmSpace& a, double now) {
    using namespace climb_detail;
    ClimbHand& c = g_climb[h];
    if (!fi.hand_valid[h] || now - c.seen_at_t > 0.12) return false;
    const float size = climb_hand_size();
    Vec3 wrist, fingers, back;
    glove_frame(fi.hand_grip[h], h == 0, wrist, fingers, back);
    const Vec3 n = unit(c.seen_n);
    const Vec3 palm = wrist + (fingers * kClimbPalmAlong - back * kClimbPalmFace) * size;
    const Vec3 on_it = palm - n * dot(palm - c.seen_at, n);
    const Vec3 ahead = quest::rotate(fi.head.orientation, Vec3{0, 0, -1});
    Vec3 f{0, 0, 0};
    for (const Vec3& w : {fingers, Vec3{0, 1, 0}, ahead}) {  // the fingers laid on it (into it: up it, or ahead)
        f = flat(w, n);
        if (quest::length(f) > 0.3f) break;
    }
    if (!(quest::length(f) > 0.3f)) return false;
    f = unit(f);
    float palm_w[3], n_w[3], f_w[3], was_w[3], anchor_w[3];
    if (!arm_world(a, on_it, palm_w) || !arm_world_way(a, n, n_w) || !arm_world_way(a, f, f_w) ||
        !arm_world_way(a, fingers, was_w) || !arm_world(a, fi.hand_grip[h].position, anchor_w) || !a.player_ok) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        c.palm[i] = palm_w[i] + n_w[i] * kClimbPalmGap * a.scale;
        c.n[i] = n_w[i];
        c.f_to[i] = f_w[i];
        c.f_was[i] = was_w[i];
        c.anchor[i] = anchor_w[i];
        c.hand[i] = anchor_w[i] - a.player[i];
    }
    // his hand as it was drawn (the controller's, or what the touch made of it) eases onto the hold from there
    const glx::skin::Hand& shown = g_last_targets.hand[h];
    if (g_last_targets.on && shown.valid && std::isfinite(shown.wrist[0] + shown.wrist[1] + shown.wrist[2])) {
        std::copy(shown.wrist, shown.wrist + 3, c.from);
        std::copy(shown.fingers, shown.fingers + 3, c.f_from);
        std::copy(shown.back, shown.back + 3, c.b_from);
    } else if (!arm_world(a, wrist, c.from) || !arm_world_way(a, back, c.b_from)) {
        return false;
    } else {
        std::copy(was_w, was_w + 3, c.f_from);
    }
    // the fingers: pressed on a wall or a top, curled over the edge of one (a ledge's, a corner's)
    static const float kOnWall[5] = {0.22f, 0.14f, 0.12f, 0.14f, 0.18f};
    static const float kOnTop[5] = {0.20f, 0.06f, 0.06f, 0.06f, 0.08f};
    static const float kOverEdge[5] = {0.45f, 0.55f, 0.60f, 0.60f, 0.60f};
    const float* curl = c.seen_convex_edge ? kOverEdge : n.y > kClimbFloor ? kOnTop : kOnWall;
    std::copy(curl, curl + 5, c.curl);
    c.on = 0;
    c.off = 0;
    c.id = ++g_climb_ids;
    c.since = now;
    c.anchor_pos = g_anchor_pos;
    c.anchor_yaw = g_anchor_yaw;
    return true;
}

// Before the controllers go to the game: each hand's latch (climb_physics.h latch_step): the tick as it comes right onto
// a surface it may hold, the hold as its grip is pressed there afresh, let go as it opens (the last hold let go with the
// arm moving: a throw). The world's map is the last step's (g_arm_space), his place with it: what the step moves him by.
void climb_hands(const quest::FrameInfo& fi, bool play, bool menus, double now, float dt) {
    using namespace climb_detail;
    g_climb_dt = dt;
    const ArmSpace& a = g_arm_space;
    const bool view = a.valid && a.player_ok && g_frames - a.frame <= 3 && g_first_person && !g_cine_3d;
    // the game's own state: one the port knows nothing of (a quick-time event, a scripted moment, his death) for a
    // moment, or a jump of his place (a respawn, a mission's move): every hold lets go, nothing is kept of it
    static double s_odd_since = -1;
    const int type = player_move_type();
    if (type == 18 || (type >= 0 && move_of_type(type) != kMoveUnknown)) s_odd_since = -1;
    else if (s_odd_since < 0) s_odd_since = now;
    const bool odd = play && s_odd_since >= 0 && now - s_odd_since > 0.25;
    static float s_place[3] = {0, 0, 0};
    static bool s_place_ok = false;
    bool moved = false;
    if (a.player_ok && view) {
        float d = 0;
        for (int i = 0; i < 3; i++) d += (a.player[i] - s_place[i]) * (a.player[i] - s_place[i]);
        moved = s_place_ok && std::sqrt(d) > 3.0f * std::max(1.0f, g_settings.world_scale);
        std::copy(a.player, a.player + 3, s_place);
        s_place_ok = true;
    } else if (!view) {
        s_place_ok = false;
    }
    const bool fight = climb_fight(player_fighting(), in_combat(now), g_body_state == kMoveStanding || g_body_state == kMoveRunning);
    if (in_combat(now) && !fight && (climb_held(0) || climb_held(1))) {
        static double s_told = -100;
        if (now - s_told > 8.0) {
            TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 a blow or a warning while his hands hold a wall: it alone does not loosen them (no "
                            "fight of the game's; his state type %d)", type);
        }
        s_told = now;
    }
    g_climb_on = g_settings.climbing && g_physics_on && play && !menus && !g_opts_shown && view && g_settings.hand_touch &&
                 g_flip.kind == 0 && !engine_camera_play_held();
    if (moved) climb_release_both(&g_cl.dropped_place);
    else if (odd) climb_release_both(&g_cl.dropped_state);
    else if (!g_climb_on && !fight) climb_release_both(&g_cl.dropped_play);
    const float size = climb_hand_size();
    const bool standing = g_body_state == kMoveStanding || g_body_state == kMoveRunning;
    for (int h = 0; h < 2; h++) {
        ClimbHand& c = g_climb[h];
        c.palm_off = -1;
        c.off = std::max(0.0f, c.off - dt / 0.12f);
        if (c.latch.latched) c.on = std::min(1.0f, c.on + dt / 0.10f);
        if (c.latch.latched && (quest::length(g_anchor_pos - c.anchor_pos) > 1e-4f ||
                                std::fabs(g_anchor_yaw - c.anchor_yaw) > 1e-4f)) {
            climb_release(h, &g_cl.dropped_recentre);  // (recentred: the room it held in is not the room now)
        }
        const bool tracked = fi.hand_valid[h] && fi.views_valid;
        if (tracked) c.lost_since = -1;
        else if (c.lost_since < 0) c.lost_since = now;
        const bool kept = !tracked && c.lost_since >= 0 && now - c.lost_since < 0.25;  // (a moment untracked: it holds)
        // the hand against his head: how fast it moves (a hand thrown at the wall is a fist), the throw's meter
        c.raw_speed = 0;  // (0.6.8: this frame's own, unsmoothed)
        if (tracked) {
            const Vec3 rel = fi.hand_grip[h].position - fi.head.position;
            if (c.rel_known && dt > 1e-3f) {
                const float v = quest::length(rel - c.rel_was) / dt;
                if (std::isfinite(v)) c.speed += (std::min(v, 10.0f) - c.speed) * std::min(1.0f, dt / 0.03f);
                if (std::isfinite(v)) c.raw_speed = std::min(v, 10.0f);
            }
            c.rel_was = rel;
            c.rel_known = true;
            c.meter.step(rel, now, dt);
        } else {
            c.rel_known = false;
            if (!kept) c.meter.clear();
        }
        // right on a surface: the palm within reach of one the hand touch fitted there, facing it, where it was seen,
        // and the touch at it a moment ago (its own word that the hand is at the wall)
        bool near = false, on = false;
        bool near_only = false;  // (0.6.8: on it by climb_near alone, not right on it)
        float near_d = -1;       // (0.6.8: the palm's distance off a wall near it that it may hold; negative: none)
        Vec3 near_at{0, 0, 0}, near_n{0, 0, 0};
        Vec3 n{0, 0, 0};
        if (tracked) {
            Vec3 wrist, fingers, back;
            glove_frame(fi.hand_grip[h], h == 0, wrist, fingers, back);
            const Vec3 palm = wrist + (fingers * kClimbPalmAlong - back * kClimbPalmFace) * size;
            const Overlay::Solids& so = g_overlay.solids_at(h);
            float pushed = quest::length(g_overlay.push_of(h));
            if (!std::isfinite(pushed)) pushed = 0;
            float best = 1e9f;
            int bi = -1;
            for (int k = 0; k < so.n && k < 2; k++) {
                const Overlay::Plane& p = so.p[k];
                const float d = climb_contact(palm, back * -1.0f, p.at, p.n, p.sup, p.nsup, pushed);
                if (d >= 0 && d < best) best = d, bi = k;
            }
            if (bi >= 0) {
                near = true;
                n = unit(so.p[bi].n);
                on = now - g_climb_touch_at[h] <= 0.25 && climb_latchable(n, Vec3{0, 1, 0}, standing);
                if (on) {
                    c.seen_at = so.p[bi].at;
                    c.seen_n = n;
                    c.seen_at_t = now;
                    c.seen_convex_edge = false;
                    if (so.convex && so.n == 2) {
                        const Overlay::Plane& o = so.p[1 - bi];
                        c.seen_convex_edge = std::fabs(dot(palm - o.at, unit(o.n))) < 0.09f * size;
                    }
                }
                if (climb_near_wall(n, Vec3{0, 1, 0})) c.wall_at_t = now;  // (0.6.8: at a wall, for a push off it)
            }
            // 0.6.8 (move46; the owner: "grip alone = fist except a hand on or near a wall"; logs_13/14: no press ever came
            // within the 6 cm of right on): not right on one, a WALL near the palm (climb_physics.h climb_near, 30 cm;
            // climb_near_wall, move47: never the ground he lands on, a top or a ceiling): the grip takes it too (below),
            // where the hand is, and his drawn palm goes onto it (climb_take)
            if (!on) {
                float nb = 1e9f;
                int ni = -1;
                for (int k = 0; k < so.n && k < 2; k++) {
                    const Overlay::Plane& p = so.p[k];
                    if (!climb_near_wall(p.n, Vec3{0, 1, 0})) continue;
                    const float d = climb_near(palm, back * -1.0f, p.at, p.n, p.sup, p.nsup);
                    if (d >= 0 && d < nb) nb = d, ni = k;
                }
                if (ni >= 0) {
                    c.wall_at_t = now;
                    const Vec3 nn = unit(so.p[ni].n);
                    if (climb_latchable(nn, Vec3{0, 1, 0}, standing)) near_d = nb, near_at = so.p[ni].at, near_n = nn;
                }
            }
        }
        // 0.6.8 (move47, climb_physics.h near_grip_step) what the latch is told: right on it, or near a wall with the hand
        // calm, never with a grip closed as the hand was thrown (a punch: a fist, even as it comes to rest by the wall)
        const float grip = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
        const float peak = std::max(c.raw_speed, quest::length(c.meter.take(now)));  // (its most this tenth of a second)
        c.palm_off = on ? 0.0f : near_d;
        if (g_mask.waits[h]) near_d = -1;  // (1.0.1, item 86: a hand at his chin takes the mask, also with a wall near it; on the wall the wall)
        if (near_grip_step(c.near_grip, c.latch, on, near_d, c.speed, peak, grip, now) && !on) {
            on = near_only = true;
            c.seen_at = near_at;
            c.seen_n = near_n;
            c.seen_at_t = now;
            c.seen_convex_edge = false;
        }
        // (the phone in this hand; a new grip at the hip is the phone's, a hold pulled down past the hip is kept)
        const bool phone = climb_phone_bars(g_phone_held && g_phone_hand == h, g_settings.phone_menus,
                                            tracked && behind_hip(fi, h), c.latch.latched);
        const bool web = g_phys[h].rope.live() || g_take[h].on || g_take[h].near_it;
        LatchIn li;
        li.may = g_climb_on && (tracked || kept) && !phone && !g_hand_full[h];
        li.fight = fight;
        li.web = web;
        li.on = on;
        li.grip = grip;
        li.speed = c.speed;
        li.now = now;
        const bool was_closed = c.latch.closed;
        const LatchEvent ev = latch_step(c.latch, li);
        const bool pressed = c.latch.closed && !was_closed;
        if (ev == LatchEvent::kReady) {
            g_cl.ready[h]++;
            clip(h, now, near_only ? 0.18f : 0.30f, 0.015f, 0.03f, kFeelTouch);  // the tick: this hand can take hold here
            g_menu.hint("hint_climb_068", "Your hand is on a wall or near it: close its grip and it takes hold of the wall. "
                        "Pull it down to climb, hand over hand; open the grip to let go.", now);
        } else if (ev == LatchEvent::kTaken) {
            if (climb_take(h, fi, a, now)) {
                g_cl.taken[h]++;
                g_cl.late[h] += pressed ? 0 : 1;
                g_cl.taken_near[h] += near_only ? 1 : 0;
                clip(h, now, 0.85f, 0.03f, 0.06f, kFeelTouch);  // the hold
                climb_stand_webs(now);
                g_climb_web.taken();  // (a web pulled off the wall a moment ago: this hold has him now, not it)
            } else {
                c.latch.drop();  // (nothing to hold after all: a fist)
                g_cl.no_touch++;
            }
        } else if (ev == LatchEvent::kLetGo) {
            c.off = 1;
            g_cl.let_go[h]++;
            clip(h, now, 0.30f, 0.015f, 0.04f, kFeelTouch);
            // the last hold let go of: the arm's speed as it would move him, into the world (the map turns, it does not
            // scale: m/s stay m/s), for climb.h's throw (climb_throw: slower than kThrowLeast is a plain let-go)
            const Vec3 arm = c.meter.take(now);
            float v[3];
            if (!climb_held(1 - h) && finite(arm) && arm_world_way(a, arm, v, false)) {
                std::copy(v, v + 3, g_climb_throw_v);
                g_climb_throw_id++;
                const float speed = quest::length(arm);
                if (speed >= kThrowLeast) g_cl.throws++;
                g_cl.arm_most = std::max(g_cl.arm_most, speed);
            }
        } else if (ev == LatchEvent::kLost) {
            c.off = 1;
            g_cl.lost[h]++;
        }
        // a fresh press at a surface that took no hold: why (the 10 s log)
        if (pressed && !c.latch.latched && near) {
            if (fight) g_cl.no_fight++;
            else if (web) g_cl.no_web++;
            else if (phone) g_cl.no_phone++;
            else if (!g_climb_on) g_cl.no_off++;
            else if (!climb_latchable(n, Vec3{0, 1, 0}, standing)) g_cl.no_floor++;
            else if (!on) g_cl.no_touch++;
        }
        // 0.6.8 (move46, move47) a push off the wall: this hand open (its grip and trigger let go), free (no hold, phone or
        // fight; no web out on either hand, not swinging) and at a wall as its thrust ENDS with the hand still open
        // (climb_physics.h PushHand: a reach whose grip closes at the wall is a hold, a fist is a punch); the thrust's best
        // arm speed as it would move him (the throw's meter), into the world
        {
            const float trig = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
            const bool webs = g_phys[0].rope.live() || g_phys[1].rope.live() || g_take[0].on || g_take[1].on;
            const bool open = g_climb_on && tracked && !fight && !web && !webs && !phone && g_body_state != kMoveSwinging &&
                              !c.latch.latched && !c.latch.closed && li.grip < kLatchOff && trig < 0.35f;
            Vec3 arm{0, 0, 0};
            c.push_ok = c.push.step(open, now - c.wall_at_t <= 0.3, c.meter.v, now, arm) && finite(arm) &&
                        arm_world_way(a, arm, c.push_v, false);
        }
        // the hand from his place, as the step will move him by it (untracked for a moment: as it was)
        float w[3];
        if (c.latch.latched && tracked && a.player_ok && arm_world(a, fi.hand_grip[h].position, w)) {
            for (int i = 0; i < 3; i++) c.hand[i] = w[i] - a.player[i];
        }
    }
    g_climb_holding = climb_held(0) || climb_held(1);
    g_climb_has = g_climb_holding || g_climb_st.climbing || g_climb_st.running || g_climb_st.clambering;
    // 0.6.8 (move46) on the game's own wall (26) without a hold for a moment: how to push off it, and that a grip holds
    // (`fight`, `type`: this step's, above)
    {
        static double s_wall_since = -1;
        if (g_climb_on && !g_climb_holding && !fight && type == 26) {
            if (s_wall_since < 0) s_wall_since = now;
        } else {
            s_wall_since = -1;
        }
        if (s_wall_since >= 0 && now - s_wall_since > 1.5) {
            g_menu.hint("hint_wall_push_068", "On a wall: thrust your open hands at it and you push off and fly. Close a grip "
                        "with a hand on it or near it and you hold on and climb.", now);
        }
    }
    if (g_climb_has) g_climb_ease_until = now + 0.4;
    g_climb_ease = g_first_person && now < g_climb_ease_until;
    if (g_climb_holding) {
        g_cl.held_frames++;
        const double since = std::min(climb_held(0) ? g_climb[0].since : now, climb_held(1) ? g_climb[1].since : now);
        if (now - since > 1.5) {
            g_menu.hint("hint_climb_more_065", "Climbing: fling your arm as you let go and you throw yourself off the wall, "
                        "or press A to jump off. At the top you clamber over on your own.", now);
        }
    }
}

// After the motion (its A and its webs pulled): what climb.h is asked for this step.
void climb_ask(const quest::FrameInfo& fi, const MotionEvents& mev, bool play, double now) {
    const ArmSpace& a = g_arm_space;
    const bool own = g_physics_on && g_first_person && play && !g_opts_shown && !g_cine_3d;
    const bool any = own && (g_settings.climbing || g_settings.wall_run);
    // A off a hold or a run (motion.h climb_jump): the hands let go, the jump is the wall's
    if (mev.climb_jump && any) {
        g_climb_jump_id++;
        g_cl.a_off++;
        climb_release_both();
    }
    // a web pulled while the wall or a hand has him: he lets go of it, the web bears him
    if ((mev.web_pulled[0] || mev.web_pulled[1]) && any && (g_climb_has || g_body_state == kMoveWall)) {
        g_climb_web.pulled(now);
        g_cl.webs_off++;
        climb_release_both();
    }
    ClimbAsk ask;
    ask.climbing = g_climb_on;
    ask.wall_run = own && g_settings.wall_run;
    ask.super = speed_on() ? speed::kFast : 0.0f;  // 1.0.1 (item 101)
    for (int h = 0; h < 2; h++) {
        const ClimbHand& c = g_climb[h];
        ClimbAskHold& k = ask.hold[h];
        k.on = climb_held(h);
        if (!k.on) continue;
        k.id = c.id;
        std::copy(c.anchor, c.anchor + 3, k.anchor);
        std::copy(c.n, c.n + 3, k.n);
        std::copy(c.hand, c.hand + 3, k.hand);
    }
    ask.eye_valid = a.valid && a.player_ok && g_frames - a.frame <= 3;
    for (int i = 0; i < 3 && ask.eye_valid; i++) ask.eye[i] = a.eye[i] - a.player[i];
    // the stick as a level way in the world (the way the head faces is its forward): a run's steering, a jump's way
    {
        const float sx = g_settings.left_handed ? fi.controls.right_x : fi.controls.left_x;
        const float sy = g_settings.left_handed ? fi.controls.right_y : fi.controls.left_y;
        const float mag = std::sqrt(sx * sx + sy * sy);
        const float dz = std::clamp(g_settings.deadzone, 0.0f, 0.6f);
        if (mag > dz && mag > 1e-3f && std::isfinite(mag) && a.valid && fi.views_valid) {
            const float k = std::min(1.0f, (mag - dz) / std::max(1e-3f, 1.0f - dz)) / mag;
            const float yaw = quest::tracking_yaw(fi.head.orientation);
            const Vec3 f{-std::sin(yaw), 0, -std::cos(yaw)}, r{std::cos(yaw), 0, -std::sin(yaw)};
            arm_world_way(a, (r * sx + f * sy) * k, ask.steer, false);
        }
    }
    ask.throw_id = g_climb_throw_id;
    std::copy(g_climb_throw_v, g_climb_throw_v + 3, ask.throw_v);
    for (int h = 0; h < 2; h++) {  // 0.6.8 a push off the wall (climb_hands)
        ask.push_open[h] = g_climb[h].push_ok;
        std::copy(g_climb[h].push_v, g_climb[h].push_v + 3, ask.push_v[h]);
    }
    ask.jump_id = g_climb_jump_id;
    const int type = player_move_type();
    ask.web = g_climb_web.step(now, type >= 26 && type <= 31);
    ask.launch = g_settings.climb_launch;
    ask.feet_direct = g_settings.climb_from_feet_direct;  // 1.0.1 (item 55 a)
    {  // 1.0.1 (move87) a snap turn (never a smooth one: 0.2 rad in one frame) while a hand holds: no slip of it
        static float s_yaw = 0;
        static double s_turned = -10;
        const float yaw = g_motion.own_yaw();
        if (std::fabs(quest::wrap_angle(yaw - s_yaw)) > 0.2f) s_turned = now;
        s_yaw = yaw;
        ask.turned = now - s_turned < kClimbTurned;
    }
    ask.per_metre = std::max(1.0f, g_settings.world_scale);
    ask.up_axis = g_up_axis;
    ask.up_sign = g_up_sign;
    climb_drive_set(ask);
}

// After the game's step: what climb.h did (its counts against the last frame's): the holds it let go (a hand stretched
// too far, nothing in the world where it held, a clamber), the webs stood down for a wall run, and all of it felt.
void climb_after_step(bool play, double now) {
    const ClimbDriveState st = climb_drive_state();
    g_climb_st = st;
    if (!g_climb_seen_known) {
        g_climb_seen = st;
        g_climb_seen_known = true;
    }
    ClimbDriveState& was = g_climb_seen;
    for (int h = 0; h < 2; h++) {
        if (st.slips[h] != was.slips[h] && climb_held(h)) {
            TVR_LOG_LIMITED(60, kInfo, "vr: 1.0.1 the %s hand slipped off its hold after %.1f s: %s (%.0f cm from it; his state type %d, "
                            "the other hand %s)", h == 0 ? "left" : "right", now - g_climb[h].since,
                            st.slip_far[h] > 0 ? "his body could not follow it" : "the game took him from the wall",
                            st.slip_far[h] * 100.0f, player_move_type(), climb_held(1 - h) ? "holds" : "free");
            climb_release(h, &g_cl.slips[h]);
            clip(h, now, 0.50f, 0.05f, 0.12f, kFeelTouch);  // it slips off
        }
        if (st.refused[h] != was.refused[h] && climb_held(h)) {
            climb_release(h, &g_cl.nothing[h]);
            clip(h, now, 0.25f, 0.02f, 0.05f, kFeelTouch);
        }
    }
    const auto both = [&](float amp, float hold, float fade) {
        clip(0, now, amp, hold, fade, kFeelSwing);
        clip(1, now, amp, hold, fade, kFeelSwing);
    };
    if (st.clambers != was.clambers) {  // over the top: the hands let go, his arms push him up
        climb_release_both();
        both(0.55f, 0.05f, 0.15f);
    }
    if (st.clambered != was.clambered) both(0.40f, 0.03f, 0.10f);
    if (st.launches != was.launches || st.jumps != was.jumps) both(1.0f, 0.08f, 0.16f);  // thrown or jumped off
    if (st.pushes != was.pushes) both(0.9f, 0.06f, 0.16f);  // 0.6.8 pushed off the wall
    if (st.runs != was.runs) {  // a wall run: it bears him, not the webs
        climb_stand_webs(now);
        both(0.70f, 0.04f, 0.12f);
        if (!speed_on()) g_menu.hint("hint_wall_run_065", "Wall run: you keep your speed along the wall, and the stick steers it. A jumps off, "
                    "a web pulled takes you off; slow down and you cling to the wall.", now);
        if (!speed_on() && g_webless) g_menu.hint("hint_wall_run_103", "Wall run: you keep your speed along the wall, and the stick steers it. A jumps off; slow down and you cling to the wall.", now);  // (item 103)
    }
    if (st.run_steps != was.run_steps) {  // his footsteps on it, one hand and the other
        clip(static_cast<int>(st.run_steps & 1), now, 0.25f, 0.02f, 0.05f, kFeelSwing);
        g_cl.run_steps++;
    }
    if (st.wall_hits != was.wall_hits) {  // he met the wall: as hard as he came
        const float k = wall_hit_feel(st.hit_speed);
        both(k, 0.03f + 0.04f * k, 0.08f + 0.10f * k);
        g_cl.wall_hits++;
    }
    was = st;
    // the game's own wall state entered (the log: with the hands or a run, or the game's own way)
    {
        static bool s_on = false;
        const bool on = play && player_move_type() == 26;
        if (on && !s_on) {
            g_cl.onwall_in++;
            g_cl.onwall_in_ours += g_climb_has ? 1 : 0;
        }
        s_on = on;
    }
    // 1.0.1 (item 55 a): each way onto the wall told (climb_physics.h OntoWallWatch): the way he came, and whether through the
    // game's AirToWall (its own get-onto-the-wall clip: kept, it times the praised catch) or straight into OnWall
    {
        static OntoWallWatch s_onto;
        static int s_told = 0;
        const bool ground = g_body_state == kMoveStanding || g_body_state == kMoveRunning;
        const OntoWallEvent e = s_onto.step(play ? player_move_type() : -1, now, st.climbing, st.running, st.want_jump && ground,
                                            st.feet_lift);
        if (e.on && s_told <= 60) {
            if (s_told++ < 60) {
                LOGI("vr: 1.0.1 climb: onto the wall by %s (from the game's state %d): %s %.0f ms%s", onto_by_name(e.by), e.from,
                     e.air_to_wall ? "through the game's AirToWall in" : "straight into OnWall (the game's own ground-to-wall) in",
                     e.took * 1000.0f, e.air_to_wall ? ", its own get-onto-the-wall clip played (kept: it times the catch)" : "");
            } else {
                LOGI("vr: 1.0.1 climb: onto the wall: more ways onto it this run, no longer told");
            }
        }
        // 1.0.1 (item 55 a, option climb_from_feet_direct): a lift straight off his feet that the game did not take (it kept
        // him on his feet kFeetLiftWait): its jump as before, told
        static long s_feet_jumps = 0;
        static int s_feet_told = 0;
        if (st.feet_jumps != s_feet_jumps && s_feet_told++ < 30) {
            LOGI("vr: 1.0.1 climb: from his feet by a hand (climb_from_feet_direct on): the game kept him on his feet %.0f ms: "
                 "its jump as before (lifts straight off his feet %ld, of them this way %ld)", kFeetLiftWait * 1000.0,
                 st.feet_lifts, st.feet_jumps);
        }
        s_feet_jumps = st.feet_jumps;
    }
    // the hold felt: softly while a hand holds, more as his body lags behind it (the arm's strain)
    for (int h = 0; h < 2; h++) {
        float amp = 0;
        if (play && climb_held(h)) {
            const float s = std::isfinite(st.stretch[h]) ? std::clamp(st.stretch[h] / kClimbSlip, 0.0f, 1.0f) : 0.0f;
            amp = 0.06f + 0.30f * s * s;
            g_cl.held_most = std::max(g_cl.held_most, st.stretch[h]);
        }
        g_floor[h][4] = Floor{amp, kFeelTouch};
    }
}

// The options or the game unfocused: every hold let go, nothing asked.
void climb_off() {
    sprint_say(SprintSay{});  // (rev101: a sprint, the super speed at 27 m/s, went on behind the VR menu)
    climb_release_both(&g_cl.dropped_play);
    g_climb_on = g_climb_holding = false;
    climb_drive_set(ClimbAsk{});
}

// The HUD's copy on the panel: the disc faded (after blit_to). The wrist's picture and layer (drawn into its own image).
void minimap_draw(unsigned panel_tex, int pw, int ph, quest::MinimapLayer& wrist_layer) {
    const unsigned hud = glx::target_texture(glx::kHud);
    if (g_mm_hud_alpha < 0.999f) minimap::fade_panel_disc(panel_tex, pw, ph, hud, g_mm_hud_alpha);
    const int h = g_mm_glance.hand;
    if (std::clamp(g_settings.minimap, 0, 2) != 1 || h < 0 || h > 1 || g_mm_glance.alpha <= 0.0f ||
        !g_mm_disc[h].valid) {
        return;
    }
    const unsigned tex = g_headset->acquire(quest::kTargetMinimap);
    int w = 0, ht = 0;
    g_headset->target_size(quest::kTargetMinimap, w, ht);
    if (tex == 0 || w <= 0 || ht <= 0) return;
    float way[2] = {};
    const bool marked = crime_waypoint_way(now_seconds(), way);  // 1.0.1 (item 23d)
    minimap::draw_wrist_disc(tex, w, ht, hud, g_mm_glance.alpha, marked ? way : nullptr);
    wrist_layer.shown = true;
    wrist_layer.pose = g_mm_disc[h].pose();
    wrist_layer.size = minimap::kWristDiameter;
    g_mm_wrist_frames++;
}

void game_step(JNIEnv* env, jclass cls) {
    crash::set_phase(g_game_steps < kStepsBeforeInput ? "the game's step (one of its first frames)" : "the game's step");
    if (g_game_steps < 3) LOGI("vr: the game's step %ld begins", g_game_steps + 1);
    // Revived 1.10's lock (core/host.h) over the step and what the port writes into the game after it; the step's own
    // lock nests inside it
    EngineGuard lock;
    const double t0 = now_seconds(), cpu0 = thread_cpu_ms();
    g_nat.step(env, cls);
    const double ms = (now_seconds() - t0) * 1000.0, worked = thread_cpu_ms() - cpu0;
    const glx::StepCost cost = glx::take_step_cost();
    g_steps_ms_total += ms;
    g_step_most = std::max(g_step_most, ms);
    if (ms > 20.0) g_steps_over20++;
    if (ms > 50.0) g_steps_over50++;
    g_long_steps.step(ms, cost, t0, worked);  // 1.0.1 (perf87)
    if (g_game_steps < 5) {
        LOGI("vr: the game's step %ld took %.1f ms", g_game_steps + 1, ms);
    } else if (ms > 250.0 && g_steps_slow_room.take(60)) {
        g_steps_slow_told++;
        LOGI("vr: the game's step %ld took %.0f ms (%s); 1.0.1 the thread worked %.0f ms of it and waited the rest; %.0f ms making shaders, %.0f "
             "textures, %.0f buffers%s", g_game_steps + 1, ms,
             g_first_3d_at < 0 ? "loading, before the first 3D frame" : "a load or a hitch in play", worked, cost.ms[0], cost.ms[1], cost.ms[2],
             g_steps_slow_told == 60 ? " (the last such line)" : "");
    }
    engine_camera_after_step();          // the game's own camera inputs back (the hook gave the engine the view)
    // 0.6.5 the max render distance, live (game_options.h): between the game's steps, inside the lock
    render_distance_step(t0 + ms / 1000.0, g_frame_owned && engine_camera_scene_fix_ready(), ms);
    far_people_step(t0 + ms / 1000.0, ms);  // 1.0.1 far people's animation, live (game_options.h)
    engine_camera_plan(CamPlan{}, g_frames);  // the next step leaves the camera alone unless its frame plans it
    combat_aim(nullptr, g_frames);  // a line is for the step its frame planned, never a later one
    update_body_state();
    g_game_steps++;
    if (g_game_steps <= 3) LOGI("vr: the game's step %ld is done", g_game_steps);
    if (g_game_steps == kStepsBeforeInput) LOGI("vr: the game has run %ld frames: the controllers reach it now", g_game_steps);
}

// 0.6.4 (the owner: "Meta's screen recording must never freeze or crash the game; pausing, the Quest menu, recording
// and quitting must all work and resume"). Until 0.6.3 the game paused itself when the Android window lost its focus,
// which Meta's recorder, the Quest menu and the keyboard take: it froze under the recorder (build.py now keeps the
// window's focus "had"). The pause the Quest menu wants is the port's now: while the headset does not give the game the
// controllers, in 3D play, the game is HELD: no step (its time stands still), its sound hushed, its last pictures shown
// from the views they were drawn from (the world still under the head). Focus back: it goes on where it was. True: this
// frame was the held one (finished here).
void music_hold(JNIEnv* env, bool on) {  // the phone's music waits with the game (VrSound.hold)
    if (env == nullptr || g_sound_cls == nullptr || g_sound_hold == nullptr) return;
    env->CallStaticVoidMethod(g_sound_cls, g_sound_hold, static_cast<jboolean>(on));
    if (env->ExceptionCheck()) env->ExceptionClear();
}

bool hold_frame(JNIEnv* env, const quest::FrameInfo& fi) {
    const double now = now_seconds();
    const bool hold = !fi.focused && g_eyes_last && g_drawn_valid;
    if (!hold) {
        if (g_held_since >= 0) {
            LOGI("vr: the headset gives the controllers back: the game goes on after %.1f s held (%ld frames)",
                 now - g_held_since, g_held_frames);
            g_held_since = -1;
            sound_feel_hush(false);
            music_hold(env, false);
        }
        return false;
    }
    if (g_held_since < 0) {
        g_held_since = now;
        g_held_frames = 0;
        g_holds++;
        sound_feel_hush(true);
        music_hold(env, true);
        LOGI("vr: the headset took the controllers (the Quest menu, the recorder, a system dialog): the game is held "
             "(no step, its sound hushed, its last pictures kept still) until they come back");
    }
    g_held_frames++;
    crash::set_phase("vr: the game held (the Quest menu)");
    int dark_eyes = 0;
    if (fi.should_render) {
        for (int e = 0; e < 2; e++) {
            const quest::Target t = e == 0 ? quest::kTargetLeftEye : quest::kTargetRightEye;
            int w = 0, h = 0;
            g_headset->target_size(t, w, h);
            const unsigned tex = g_headset->acquire(t);
            const int src = g_settings.eye_test == 1 ? 0 : g_settings.eye_test == 3 ? 1 : e;
            if (tex != 0) blit_eye(src, e, tex, w, h);
            // 0.6.10 (vis67): held while the calm place covered a black picture: still over it (vr/dark_cover.h)
            if (tex != 0 && g_dark.on && g_dark_gl.pass(tex, w, h, g_dark.alpha)) dark_eyes++;
        }
        if (g_dark.on && g_headset->backdrop_ready()) {
            quest::BackdropLayer bd;
            bd.shown = true;
            bd.yaw = g_dark_yaw;
            g_headset->show_backdrop(bd, dark_eyes == 2);
        }
    }
    g_warp.none();
    g_still.whole = false;  // 1.0.1: (the eyes' images show this frame's now, not the paused world's)
    g_headset->finish_frame(fi.should_render, true, g_load_card.on ? g_load_panel : quest::PanelLayer{});
    glx::restore_game_state();
    return true;
}

// 0.6.4 the stall watchdog's clock: GameHooks.lastFrame (ms of the uptime clock) each frame the game's thread is in the
// port's; GameHooks's own thread tells the log, with that thread's Java stack, when it stays away over 4 s.
void tell_hooks_frame(JNIEnv* env) {
    if (g_hooks == nullptr || g_fid_hooks_frame == nullptr) return;
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    env->SetStaticLongField(g_hooks, g_fid_hooks_frame,
                            static_cast<jlong>(ts.tv_sec) * 1000 + static_cast<jlong>(ts.tv_nsec / 1000000));
}

// GameHooks.note(String): a line from the game's Java side into this log (any thread)
void j_hooks_note(JNIEnv* env, jclass, jstring text) {
    if (text == nullptr) return;
    const char* s = env->GetStringUTFChars(text, nullptr);
    if (s == nullptr) {
        env->ExceptionClear();
        return;
    }
    LOGI("%s", s);
    env->ReleaseStringUTFChars(text, s);
}

#include "vr/mask_play.inl"  // 1.0.1 (item 57)
#include "vr/claims_play.inl"  // 1.0.1 (item 86)
WorldFromRoom room_before_step(const quest::FrameInfo& fi, const glx::Camera& cam);  // (people_play.inl)
extern GlideRecord g_glide_record;  // (phone_play.inl)
void glide_told(float metres, bool fight, double now);
#include "vr/glide_play.inl"   // 1.0.1 (item 67)
#include "vr/phone_play.inl"   // 1.0.1 (item 89f)
#include "vr/ability_play.inl"  // 1.0.1 (item 101)
#include "vr/glider_play.inl"  // 1.0.1 (item 80)
#include "vr/speed_play.inl"   // 1.0.1 (item 101)
#include "vr/flash_time_play.inl"  // 1.0.1 (item 101)
#include "vr/sprint_play.inl"  // 1.0.1 (items 97, 98)
#include "vr/people_play.inl"  // 1.0.1 (items 65, 73)
#include "vr/no_webs_play.inl"  // 1.0.1 (item 103)
#include "vr/props_play.inl"   // 1.0.1 (item 78)
#include "vr/pistol_play.inl"  // 1.0.1 (item 78)
#include "vr/grapple_play.inl"  // 1.0.1 (item 104)

#include "vr/powers_play.inl"  // 1.0.1 (item 79)
#include "vr/speed_fx_play.inl"  // 1.0.1 (item 101)
#include "vr/speed_punch_play.inl"  // 1.0.1 (items 101, 103)
#include "vr/spawn_play.inl"  // 1.0.1 (item 62c)
#include "vr/trophies_play.inl"  // 1.0.1 (item 102)
#include "vr/house_play.inl"     // 1.0.1 (item 107)
#include "vr/glider_fight.inl"  // 1.0.1 (item 80)
#include "vr/mix_play.inl"  // 1.0.1 (item 89b)
#include "vr/mix_body.inl"  // 1.0.1 (item 89b)
#include "vr/fight_play.inl"  // 1.0.1 (item 99)
#include "vr/fight_arm.inl"   // 1.0.1 (item 99)
#include "vr/recorder_play.inl"  // 1.0.1 (item 88)
#include "vr/play_told.inl"      // 1.0.1 (item 88)

void j_step(JNIEnv* env, jclass cls) {
    glx::enter_gl_thread();
    tell_hooks_frame(env);
    if (!g_xr_tried) {
        crash::thread_init();
        crash::set_phase("vr: starting the headset (OpenXR)");
        find_fields(env);
        // the window is not seen in the headset: its swaps must not wait for the phone screen's refresh
        eglSwapInterval(eglGetCurrentDisplay(), 0);
        start_headset(env);
    }
    if (g_headset == nullptr) {
        // 1.0.1 (item 59 E): nobody sees that window in a headset: the player sat before black. The game leaves, the launcher says why
        if (!g_no_headset.empty()) leave(env, g_no_headset.c_str());
        game_step(env, cls);  // no headset: the game as it is, on the window
        return;
    }
    if (g_context_lost) {  // 1.0.1 (item 59 E): black for good otherwise; no step either (its pictures are gone)
        leave(env, "the headset's graphics were reset and the game's pictures were lost with them");
        usleep(10000);
        return;
    }
    if (static int s_ask = 0; s_ask < 100000 && s_ask++ % 60 == 0 && web_voice(nullptr)) s_ask = 100000;  // 1.0.2: the web's sounds read before his first
    if (g_headset->wants_exit()) {
        leave(env, g_headset->exit_why());
        game_step(env, cls);
        return;
    }
    apply_resolution(now_seconds());  // 0.6.7 (between frames: none begun)
    apply_eye_frustum(now_seconds());  // 0.6.9 (multiview R3)
    quest::FrameInfo fi;
    crash::set_phase("vr: waiting for the headset's frame (OpenXR)");
    if (!g_headset->begin_frame(fi)) {
        return;  // the session is not running: the game waits (begin_frame slept)
    }
    if (hold_frame(env, fi)) return;  // 0.6.4 the Quest menu up in play: the game held
    const double now = now_seconds();
    const float dt = static_cast<float>(std::clamp(fi.frame_seconds, 1.0 / 144.0, 1.0 / 30.0));
    g_frames++;
    crash::set_frame(g_frames);
    mark("vr: the frame's views and input");
    // 1.0.3 (still_screen.h): the run's one first place; the headset's own new origin moves no screen (3D play: as before)
    static Pose s_head_before;
    static bool s_head_known = false;
    if (fi.views_valid) {
        if (!g_anchored) recentre(fi.head, "the run's first head pose, nothing shown yet");
        if (g_first_place.step(fi.should_render, true, fi.head, now)) {
            recentre(fi.head, "the run's first place: the headset shows the game, his head is still");
        } else if (fi.recentred && g_screens_flat) {
            carry_screens(fi.origin_known ? fi.origin : s_head_known ? origin_from_heads(s_head_before, fi.head) : Pose{});
        } else if (fi.recentred) {
            recentre(fi.head, "the headset's own recentre, in 3D play");
        }
        s_head_before = fi.head;
        s_head_known = true;
    }
    const bool menus = !static_bool(env, g_gl_activity, g_fid_action, false);
    mark("vr: the Menu button (the VR options)");
    // 0.6.8 (move44, menu_guard.h): each controller's speed in the room, and whether he is busy (last frame's 3D play: he
    // swings, is in the air, on a wall or holds one, holds a web, fights): then no menu opens from a clench or a moving hand
    for (int h = 0; h < 2; h++) g_hand_speed[h].update(fi.hand_valid[h], fi.hand_grip[h].position, now);
    {  // 1.0.1 (item 66) the hands' lean on the controllers, before anything of this frame is laid on them
        static float s_lean[2] = {NAN, NAN}, s_told = NAN;
        static double s_at = now;
        const float dt = static_cast<float>(now - s_at);
        s_at = now;
        for (int h = 0; h < 2; h++) {
            const float want = g_phone_held && g_phone_hand == h ? 0.0f : g_settings.hand_angle;
            s_lean[h] = std::isfinite(s_lean[h]) ? hand_lean_toward(s_lean[h], want, dt) : want;
            hand_lean(h == 0, s_lean[h]);
        }
        if (!(s_told == g_settings.hand_angle)) {
            s_told = g_settings.hand_angle;
            LOGI("vr: 1.0.1 hands: turned back %.0f degrees from square to the controllers (hand_angle; the phone's hand 0)", s_told);
        }
    }
    {
        const bool fight = in_combat(now) || player_fighting();
        const bool wall = g_body_state == kMoveWall || climb_held(0) || climb_held(1);
        const bool webs = g_phys[0].rope.live() || g_phys[1].rope.live() || g_take[0].on || g_take[1].on;
        g_busy_what = fight ? "fights" : wall ? "is on a wall" : g_body_state == kMoveSwinging ? "swings"
                      : webs ? "holds a web" : g_body_state == kMoveAir ? "is in the air" : "plays";
        {  // 1.0.1 (item 96): in a fight whatever he does (a blow, a dodge, a leap at an enemy), else on his feet; never on a web, a wall,
           // his wings or the glider, where he goes with his whole body
            const bool own_way = wall || webs || g_body_state == kMoveSwinging || g_gliding || g_glider_rides || g_flies;
            static SteadyFeet s_feet;  // (review98: a kerb, a hop, a jump: held on)
            const bool feet = s_feet.step(g_body_state == kMoveStanding || g_body_state == kMoveRunning, g_body_state == kMoveAir, own_way, now);
            // (review98: not with the Neck camera (fp_body 0): there his body stays where the game has it, and held eyes looked into his chest)
            g_steady_want = !own_way && g_settings.fp_body != 0 && ((fight && g_settings.steady_view >= 1) || (feet && g_settings.steady_view >= 2));
            g_steady_calm = !own_way && !fight && g_body_state == kMoveStanding && g_body_hspeed < 0.15f && player_move_type() == 13;
        }
        const bool busy = !menus && g_was_3d && !engine_camera_play_held() &&
                          (fight || wall || webs || g_body_state == kMoveSwinging || g_body_state == kMoveAir);
        g_menu_fight = !menus && g_was_3d && !engine_camera_play_held() && fight;  // 0.6.9 (inputs B)
        trace_begin(fi, now);  // 1.0.1 (item 88): the frame as the headset gave it, before anything takes from it
        ears_frame();          // 1.0.1 (item 97; review98: every frame, in the menus too)
        if (fi.focused) menu_button(env, fi, now, busy);
        setup_auto_open(env, fi, now, menus && !busy);  // 0.6.9 (menus K)
    }
    // 0.6.9 (menus F): the floor, and the crouch's shift for the measured standing eye height
    const bool floor_known = fi.views_valid && fi.head_above_floor >= 0;
    const float floor_off = fi.head_above_floor - fi.head.position.y;
    g_eye_shift = g_settings.play_stance == 0 && floor_known && g_anchored
                      ? tvr::calib::eye_height_shift(g_anchor_pos.y + floor_off, g_settings.body_eye)
                      : 0.0f;
    {
        static int s_body_told = -1;
        const int key = (g_settings.body_span > 0 ? 1 : 0) + (g_settings.body_eye > 0 ? 2 : 0) + g_settings.play_stance * 4;
        if (key != s_body_told) {
            s_body_told = key;
            LOGI("vr: your body: %s, eyes %s, arms %s (setup %s)", g_settings.play_stance == 1 ? "seated" : "standing",
                 g_settings.body_eye > 0 ? "measured" : "not measured (the crouch from the recentre)",
                 g_settings.body_span > 0 ? "measured (his arms as long, 7% more for a far hand)" : "not measured (the reach learned)",
                 g_settings.setup_done ? "done" : "not done yet");
        }
    }
    const QuickActions qa = g_menu.update(fi.controls, now);
    height_frame(env, fi, floor_known, now);  // 1.0.1 (item 76)
    if (g_recentre_asked && fi.views_valid) {
        g_recentre_asked = false;
        recentre(fi.head, "the VR menu's Recentre");
        menu::note("Recentred: this is straight ahead.");
        haptic(0, 0.4f, 0.04f, kFeelMenu);
        haptic(1, 0.4f, 0.04f, kFeelMenu);
    }
    if (qa.recentre && fi.views_valid) {
        recentre(fi.head, "both sticks clicked");
        g_menu.note("View recentred", 2.0, now);
        haptic(0, 0.4f, 0.04f, kFeelMenu);
        haptic(1, 0.4f, 0.04f, kFeelMenu);
    }
    // 0.6.2 (the owner): the view changes only in the VR menu (reload_settings, at once); both sticks only recentre
    g_big_screen = g_view_choice == 2;
    // 3D needs the game's camera, seen in the last frames
    const glx::Camera cam = glx::camera();
    learn_world_up();
    if (cam.valid && cam.frame != g_last_cam_frame) {
        g_last_cam_frame = cam.frame;
        g_frames_since_camera = 0;
        learn_projection_y(cam);
    } else if (g_frames_since_camera < 100000) {
        g_frames_since_camera++;
    }
    // The game's cutscenes. 0.6.2 (option "cutscenes" 0, the default): around him in 3D, the game's own cutscene camera
    // seen in stereo with the head free (plan_cutscene), never from his head; from where he faces as it begins, black a
    // moment in and out (no frame of the chase camera between), no recentre at its end (first person begins the way the
    // game's camera looks). Option 1 (0.6.1's): the game's own picture on a screen fixed in the room, back to play
    // recentred. The big screen view keeps everything on the big screen.
    const CutsceneRead cine_read = engine_camera_cutscene();
    if (!g_cutscene.on()) {
        g_cine_fell_back = false;  // (each one tries 3D again)
        g_cine_wait_since = -1;
    }
    const bool around_wanted = g_settings.cutscenes == 0 && !g_big_screen;
    const CutsceneView cine = g_cutscene.update(cine_read, now, around_wanted && !g_cine_fell_back);
    if (cine_read.action_shot) g_action_shot_frames++;
    // around him needs the eyes' exact matrices (the game's projection's y, learned from its first frames: the intro
    // plays straight after the loading, 0.6.1's log 7): black until then, the screen if it takes longer than kCineWait
    bool cine_wait = false;
    if (cine.around && !(g_up_known && g_projy_known)) {
        if (g_cine_wait_since < 0) {
            g_cine_wait_since = now;
            // (0.6.10 vis67: since 0.6.9 the wait shows the menus' calm place when it is made, not black: the log says which)
            LOGI("vr: the cutscene waits for the game's projection (%s) before it is shown around him",
                 g_settings.menu_room && g_headset->backdrop_ready() ? "the menus' calm place all round, never black"
                                                                    : "black: the menus' place off or not made");
        }
        if (now - g_cine_wait_since > kCineWait) {
            g_cine_fell_back = true;
            LOGW("vr: the game's projection is still not known after %.1f s: this cutscene goes on the screen", kCineWait);
        }
        cine_wait = true;
    }
    if (cine.entered) {
        g_cutscenes++;
        g_cutscene_placed = false;
        g_cine_origin_set = false;
        g_cine_cuts = 0;
        g_cine_last_valid = false;
        g_cine_this_3d = cine.around;
        if (cine.around) g_cine_3d_count++;
        else g_cine_screen_count++;
        g_blink = 1.0f + dt / 0.12f;  // (black on this frame, then the snap turn's fade)
        LOGI("vr: a cutscene begins (%s): %s", g_settings.cutscenes == 0 ? "option: around you in 3D" : "option: on a screen",
             cine.around ? "around him in 3D, the game's own camera in stereo, the head free"
                         : "on the screen fixed in the room, before where he faces now");
    } else if (cine.screen && g_cine_this_3d) {
        g_cine_this_3d = false;  // (the option changed, or it fell back)
        g_cine_screen_count++;
        LOGI("vr: the cutscene goes on the screen fixed in the room (%s)",
             g_cine_fell_back ? "the eyes' matrices never came" : "the option changed");
    } else if (cine.around && !g_cine_this_3d) {
        g_cine_this_3d = true;
        g_cine_origin_set = false;
        g_cine_3d_count++;
        LOGI("vr: the cutscene goes around him in 3D (the option changed)");
    }
    if (cine.left) {
        g_cutscene_seconds += cine.seconds;
        LOGI("vr: the cutscene is over (%.1f s %s, %ld camera cuts): play again", cine.seconds,
             g_cine_this_3d ? "around him in 3D" : "on the screen", g_cine_cuts);
        if (!g_cine_this_3d && fi.views_valid) recentre(fi.head, "the end of a cutscene on the screen: play");  // (the screen's way: play from where he faces)
        g_blink = 1.0f + dt / 0.12f;  // (black on this frame, then the snap turn's fade)
        g_cine_this_3d = false;
    }
    if (cine.around && (cine.gap || cine_wait)) g_blink = 1.0f + dt / 0.12f;  // black: not yet, or its end
    const bool three_d = !g_big_screen && !cine.screen && !cine_wait && !menus && cam.valid &&
                         g_frames_since_camera < 30 && !glx::stereo_disabled() && fi.views_valid;
    g_cine_3d = three_d && cine.around;
    const bool play_3d = three_d && !g_cine_3d;  // 3D play (not a cutscene around him: no gestures, jump, touch)
    // 1.0.1 (item 59 D, vr_menu.h wait_on): play's hints wait for a cutscene's end and for the pause's (the VR options' too)
    g_told_waits = cine.around || cine.screen || cine.gap || cine_wait || g_opts_shown || (menus && g_played);
    g_menu.wait_on(g_told_waits);
    if (!g_cine_3d) g_menu.moment_over("hint_cine_3d_069");
    if (g_cine_3d) {
        g_cine_frames++;
        // (1.0.0, hud74: the Skip that comes and goes)
        g_menu.hint("hint_cine_3d_069", "A cutscene, all around you: look anywhere. Its Skip goes by itself: point at its place "
                    "(lower right) and it comes back; pull the trigger on it to skip (or tap Menu).", now, true);
    }
    // 0.6.1 (the UI audit): each change of what the picture is, so the next log tells which of the game's screens (the
    // pause phone, the map, the shop, a tutorial, a result) come as the phone/big screen and which in 3D play
    {
        static int s_mode = -1;
        const int mode = g_cine_3d ? 5 : three_d ? 0 : cine.screen ? 1 : cine_wait ? 6 : g_big_screen ? 2 : menus ? 3 : 4;
        if (mode != s_mode) {
            static long s_changes = 0;
            if (++s_changes <= 400) {
                LOGI("vr: the picture is now %s (%.2f s; the game's play flag %s, its camera %s)",
                     mode == 0 ? "3D play" : mode == 1 ? "the cutscene screen" : mode == 2 ? "the big screen"
                     : mode == 3 ? "the game's menus (the phone)" : mode == 5 ? "a cutscene around him in 3D"
                     : mode == 6 ? (g_settings.menu_room && g_headset->backdrop_ready()
                                        ? "the menus' calm place (a cutscene waiting for the game's projection)"
                                        : "black (a cutscene waiting for the game's projection; the menus' place off or not made)")
                     : "2D (no camera from the game yet)",
                     now, menus ? "off" : "on", cam.valid && g_frames_since_camera < 30 ? "fresh" : "stale");
            }
            s_mode = mode;
        }
    }
    // 0.6.8 (move44, move46; menu_guard.h): a menu of the game's that comes up while he plays (its play flag goes off: the
    // pause, the map, the skills, the shop, a result): ONE line naming what opened it, the port's last press that opens one
    // (MenuCause) or the game itself
    {
        static bool s_menus_was = true;
        if (menus && !s_menus_was && g_first_3d_at >= 0) {
            char screen[48] = {};
            const bool named = game_screen(screen);
            const char* by = g_menu_cause.recent(now);
            static long s_opened = 0;
            if (++s_opened <= 200) {
                LOGI("vr: the game's %s opened: by %s (its screen %s)",
                     named && std::strstr(screen, "_Igm") != nullptr ? "pause menu" : "menu",
                     by != nullptr ? by : "the game itself (no Menu tap, phone, minimap card, HUD touch or skill button of the "
                                          "port's in the last 1.5 s)",
                     named ? screen : "not known yet");
                char last[400];
                LOGI("vr: ... the port's presses in the last 2 s before it: %s", g_presses.recent(now, 2.0, last, sizeof(last)));
            }
            g_menu_cause = MenuCause{};
        }
        s_menus_was = menus;
    }
    if (three_d && g_first_3d_at < 0) {
        g_first_3d_at = now;
        LOGI("vr: the first 3D frame (frame %ld, after %ld game steps that took %.1f s in all: the loading; 0.5.1 on the "
             "recompiled engine took about 2.5 s for its first step)", g_frames, g_game_steps, g_steps_ms_total / 1000.0);
    }
    const bool want_fp = g_view_choice == 0 ? g_settings.camera == 1 : (g_view_choice == 1 && g_settings.camera == 0);
    g_first_person =
        play_3d && want_fp && !player_head_lost() && g_up_known && g_projy_known && g_yaw_sign_known;
    g_third_play = play_3d && !want_fp;
    if (want_fp && player_head_lost() && !g_fp_told_lost && play_3d) {
        g_fp_told_lost = true;
        g_menu.note("First person is off: Spider-Man's head was not found. Third person instead.", 6.0, now);
    }
    if (!g_first_person) {
        g_own_yaw_set = false;
    }
    // 0.6.10 (body64, option body_always): the game never culls his model in first person (its own box is not where his
    // body is drawn: he vanished as the eyes stood ahead of its head joint); given back as soon as first person ends
    player_model_culling(g_first_person && g_settings.body_always, g_frames);
    // 0.6.4: Physics swinging where there are hands a web leaves: first person chosen and his head found (a menu or a
    // cutscene does not change it); third person swings the game's own way
    g_physics_on = g_settings.swing_style == 0 && want_fp && !player_head_lost() && g_up_known && g_projy_known &&
                   g_yaw_sign_known;
    g_motion.set_swing_style(g_physics_on ? 0 : 1);
    // Hints come with what they teach (0.5.0; 0.4.0 showed them all on the first frame of play): getting about when
    // the player first moves on their own, fighting when the first fight starts (below, with the hit hooks), the
    // options after a minute and a half of play.
    static double s_moving_for = 0, s_play_for = 0;
    if (play_3d) g_played = true;  // (0.6.2: not a cutscene around him: the intro plays before any play)
    // 0.6.3: no note ever comes up in a fight (1.0.1, item 53: on the big screen neither, where play is not 3D)
    g_menu.quiet(hints_quiet(play_3d, g_big_screen && !menus && !cine.around && !cine.screen, in_combat(now), player_fighting(),
                             web_taps::combat_type(player_move_type())));
    if (play_3d) {
        s_play_for += fi.frame_seconds;
        const float stick = std::max(std::fabs(fi.controls.left_x), std::fabs(fi.controls.left_y));
        if (stick > 0.4f || fi.controls.left_trigger > 0.5f || fi.controls.right_trigger > 0.5f) {
            s_moving_for += fi.frame_seconds;
        }
        if (g_grapple) {  // 1.0.1 (item 104)
            if (s_moving_for > 1.0) {
                g_menu.hint("hint_grapple_104", "Your grapple gun: pull a trigger with that hand open and it is in that hand; the hook flies where the hand points. In the air it bears you at once; on your feet pull that "
                            "hand toward you to swing on it. Let go of the trigger and the hook runs home.", now);
            }
        } else if (g_webless) {  // 1.0.1 (item 101: he shoots none: his own tip and cards say what his triggers are)
        } else if (s_moving_for > 1.0 && g_physics_on) {
            g_menu.hint("hint_travel_064", "Pull a trigger with that hand open to shoot a web. Once it holds, pull that hand "
                        "toward you to swing on it. A jumps.", now);
        } else if (s_moving_for > 1.0) {
            g_menu.hint("hint_travel", "Swing: hold a trigger with that hand open (the web comes from it) and point the "
                        "hand the way to go. Tap a trigger to jump.", now);
        }
        {  // 1.0.1 (item 63): what the character he plays has of their own, once they are out in the city a moment
            static const chars::Character* s_who = nullptr;
            static double s_as_for = 0;
            const chars::Character* who = chars::now();
            s_as_for = who == s_who ? s_as_for + fi.frame_seconds : 0;
            s_who = who;
            if (who != nullptr && !who->tip.empty() && g_settings.powers && s_as_for > 4.0) g_menu.tip(who->tip, now);
            if (who != nullptr && g_webless && s_as_for > 6.0) {  // 1.0.1 (item 103)
                if (g_ab.has == ability::kNone && !g_grapple) {
                    g_menu.hint("hint_on_foot_103", "Whoever you are now has no webs: run, climb the walls by hand and fight hand to hand. Webs for those without (VR options, Powers) gives them some.", now);
                }
                if (g_fight.ends > 0 && g_settings.gestures && !bombs_by_trigger()) {  // (after a fight)
                    g_menu.hint("hint_hand_to_hand_103", "Without webs you fight hand to hand: punch, or tap a trigger with that hand open and you strike the one you point at; far off, you go there. Keep it held "
                                "and that hand takes hold of whoever it reaches: swing him and let go to throw him. B strikes too.", now);
                }
            }
        }
        // 1.0.1 (item 59 E): what the last run's crash turned off for this one start, told as he comes into play
        if (static bool s_off_told = false; !s_off_told && s_play_for > 2.0) {
            s_off_told = true;
            g_menu.tell(crash::off_note());
        }
        if (s_play_for > 90.0) {
            g_menu.hint("hint_options_play", "Hold the Menu button for the VR options; tap it to pause the game.", now);
        }
        // 0.6.0: the hands' controls from the start of play (the owner's 0.5.2 test: "no VR motion controls"), not only
        // once a fight begins; a new key, so it shows on an install that saw the old hints
        if (g_first_person && g_settings.gestures && s_play_for > 8.0) {
            g_menu.hint("hint_hands_063", "Your hands are his. Grip is a fist: just punch, at who you want to hit (outside "
                        "a fight, a hand on or near a wall holds on instead). In a fight, tap a trigger with that hand open to "
                        "web who you point at.", now);  // (0.6.8, move47: on or near a wall)
            if (g_webless) g_menu.hint("hint_hands_103", "Your hands are his. Grip is a fist: just punch, at who you want to hit (outside a fight, a hand on or near a wall holds on instead).", now);
        }
        if (g_settings.gestures && g_settings.web_taps && g_fight.ends > 0) {  // 0.6.9 (inputs O): after his first fight
            g_menu.hint("hint_web_taps_069", "In a fight, tap a trigger with that hand open, as fast as you like: each tap is a web "
                        "at the one you point at. Right after a punch lands it is a web combo. Held: a stunned one is webbed up; at "
                        "a roof or wall well past them all, you swing out of the fight.", now);
        }
        // 0.6.5: the rest of what he can do, each once he has done what comes before it (a fight's, after the fight)
        static double s_air_for = 0;
        if (g_body_state == kMoveAir || g_body_state == kMoveSwinging) s_air_for += fi.frame_seconds;
        if (g_settings.air_flip && s_air_for > 25.0) {
            g_menu.hint("hint_flip_065", "In the air, hold A and flick the stick: forward a front flip, back a back flip, left "
                        "or right a side flip, a diagonal a twirl. Keep A held and flick again to chain them.", now);
        }
        if (g_physics_on && g_teach.swings >= 5 && !g_teach.web_taken) {
            g_menu.hint("hint_web_climb_101", "Climb your web: put your other hand on it, take hold with its grip, or its "
                        "trigger once you feel the tick, and pull, hand over "
                        "hand. Either hand keeps hold when the other lets go.", now);
        }
        if (g_hint_once[0].now(g_teach.web_taken)) g_menu.done("hint_web_climb_101");  // 1.0.1 (item 53): he did it
        if (g_teach.sided) {
            g_menu.hint("hint_side_065", "Feel where it comes from (VR options, Hands and haptics): a buzz in one hand is a "
                        "blow coming from that side; two quick pulses in both, from behind.", now);
        }
        if (hit_stop_froze()) {  // (the game did it: it may refuse, in another slow motion)
            g_menu.hint("hint_hit_stop_065", "Hit-stop (VR options, Controls): punch hard and the world freezes for a split "
                        "second as the blow lands.", now);
        }
    }
    if (g_first_person) {
        g_menu.hint("hint_fp", "First person: the right stick turns. Click both sticks to recentre; the view is in the menu.", now);
        if (g_settings.minimap == 1 && play_3d && g_mm_obj.seen == minimap::Seen::kKnown && g_mm_glance.glances == 0) {
            g_menu.hint("hint_wrist_map_101", "Your map is on your wrist: turn your palm up and look at the underside of your "
                        "forearm, either arm. (VR options, View: Minimap)", now);
        }
        if (g_hint_once[1].now(g_mm_glance.glances > 0)) g_menu.done("hint_wrist_map_101");  // 1.0.1 (item 53): he did it
    }
    if (!three_d && menus && !g_played) {
        g_menu.hint("hint_pointer", "Point and pull the trigger to tap. B goes back.", now);
        g_menu.hint("hint_options", "Hold the Menu button for the VR options (the launcher's, here in the headset). A tap "
                    "of Menu is the game's own pause.", now);
    }
    g_was_3d = three_d;
    // 0.6.2: the phone only when taken from behind the hip (phone_frame); every other menu in play before him
    // 1.0.1 (item 86): the moves to come that begin with a GRIP: HERE, before the phone, the mask and the walls look at it (g_claims still
    // says whose a grip there was a frame ago): ask, and where it is mine: g_hand_full[h] = true, false as he lets go
    ability_who(now);  // 1.0.1 (item 101): what the Spider-Sense's press is for him, webs or none
    glider_fight_frame(env, fi, cam, play_3d, menus, now, dt);  // 1.0.1 (item 80): his bombs, the glider's guns and nose
    pistol_frame(env, fi, cam, play_3d, menus, now, dt);  // 1.0.1 (item 78): the officers' pistol at the thigh
    spawn_frame(fi, cam, play_3d, now);  // 1.0.1 (item 62c)
    powers::g_no_rest = g_settings.cheat_infinite;  // 1.0.1 (item 89h)
    cheats::frame({g_settings.health_now(), g_settings.cheat_one_hit, g_settings.cheat_still, play_3d && !engine_camera_play_held()});  // 1.0.1 (item 62d)
    trophies_frame(env, play_3d, menus, now);  // 1.0.1 (item 102)
    houses_frame(env, now);  // 1.0.1 (item 107): counted only
    people_frame(env, fi, cam, play_3d, menus, now, dt);  // 1.0.1 (items 65, 73): somebody on his web, in his hand
    phone_frame(env, fi, play_3d, menus, now);  // (never in a cutscene around him)
    mask_frame(env, fi, play_3d && !menus && !g_opts_shown && !g_cine_3d, engine_camera_play_held(), now, dt);  // 1.0.1 (item 57)
    if (now < g_b_until) fi.controls.b = true;  // (closing the game's menu as the phone is put away)
    const int phone_hand = g_phone_hand;
    const int poke_hand = 1 - phone_hand;
    const bool phone = g_phone_held && g_phone_state == kPhoneGame && menus && !g_big_screen && fi.views_valid &&
                       fi.hand_valid[phone_hand];
    // 0.6.4: the phone itself, drawn in each eye in his hand: while he plays on, and under the game's menu on its glass
    const bool phone_body = g_phone_held && g_phone_gl.usable() && fi.views_valid && fi.hand_valid[phone_hand];
    const bool phone_live = phone_body && play_3d && !menus;
    const PhoneSpec phone_spec_here = phone_spec_now();
    const Pose phone_at = phone_body ? phone_hold_pose(fi.hand_grip[phone_hand], phone_hand == 0, phone_spec_here) : Pose{};
    const Pose phone_glass = phone_glass_pose(phone_at, phone_spec_here);
    // 0.6.5: the game's menu over the upright phone, its own shape (the glass shows its card, phone_card_frame)
    const Pose phone_menu_at = phone_game_pose(phone_at, phone_spec_here, kPhoneGameWidth, phone_game_aspect());
    const bool play_menu = menus && g_played && !g_big_screen && !phone && fi.views_valid;
    if (!play_menu) g_menu_placed = false;
    if (!phone && g_phone_drag) {
        touch_release(env);
        g_phone_drag = false;
    }
    // 1.0.1 (item 59 D): what is told of a thing up now (the phone in his hand, a mail, a marked button, a QTE) never waits behind
    // another hint: it came up to half a minute late, the thing long gone; and the phone's goes with the phone
    if (!phone_live) {
        for (const char* k : {"hint_phone_064", "hint_phone_map_101", "hint_phone_camera_065", "hint_phone_swing_065"}) g_menu.moment_over(k);
    }
    if (phone_live && g_phone_state == kPhoneLocked) {
        g_menu.hint("hint_phone_064", "Your phone: raise it and look at it, or tap it. Tap its apps with your other hand's "
                    "finger. Let go of the grip to put it away.", now, true);
    }
    if (play_3d && g_settings.phone_menus) {
        static double s_play_since = -1;
        if (s_play_since < 0) s_play_since = now;
        if (now - s_play_since > 60 && g_phone_grabs == 0) {  // (1.0.1: not once he took it)
            g_menu.hint("hint_phone_take_064", "Your phone is behind your hip: reach back and hold the grip to take it out. "
                        "The game's menu, your music and more are on it.", now);
        }
        if (g_hint_once[2].now(g_phone_grabs > 0)) g_menu.done("hint_phone_take_064");  // 1.0.1 (item 53): he did it
    }
    // the controllers to the game
    mark("vr: the controllers to the game");
    announce(env);
    const bool cine_screen = cine.screen && !phone && fi.views_valid;
    // (0.6.4: the game's menu on the phone's glass, its own layer there: sharp; the flat 0.6.3 picture in the hand only if
    // the phone's drawing failed)
    const Pose screen = phone ? (phone_body ? phone_menu_at : phone_pose(fi, phone_hand))
                        : cine_screen ? cutscene_pose(fi.head)
                        : play_menu && !cine.screen ? menu_pose(fi.head, now)
                        : screen_pose();  // 1.0.3: it stands still
    g_screens_flat = !three_d || g_opts_shown;
    const float screen_w = phone ? (phone_body ? kPhoneGameWidth : g_settings.phone_width) : g_settings.screen_width;
    const float screen_h = cutscene_screen_height(screen_w, glx::game_width(), glx::game_height(),
                                                  cine_screen && kCutsceneWide);
    // 0.6.9 (menus G, xr/stage.h): where the game's 2D is on the screen (not the phone's glass), the screen curved about
    // the eyes (the Big screen distance its radius), as the headset will be given it (panel.curve below)
    g_curve_now = !three_d && !phone && g_settings.screen_curve && g_headset->curves_screen()
                      ? quest::curved_screen(screen, screen_w, screen_h, g_settings.screen_distance)
                      : quest::CurvedScreen{};
    quest::PointerLayers layers;
    bool pointer_trigger = false;
    MotionEvents mev;
    float cam_y = 0;
    const bool cam_y_known = game_yaw(cam, cam_y);
    // 1.0.1 (item 23): the way he looks, flat in the world (the frame's camera: his head's in first person), for the Map
    if (cam.valid && g_up_known && g_up_axis == 2) {
        g_map_way[0] = cam.forward * cam.view.at(2, 0);
        g_map_way[1] = cam.forward * cam.view.at(2, 1);
        g_map_way_at = now;
    }

    if (g_first_person && !g_own_yaw_set && cam_y_known) {
        // first person begins looking the way the game's camera did (the view's yaw is own yaw + the head's from the
        // anchor)
        g_motion.set_own_yaw(quest::wrap_angle(
            cam_y - quest::wrap_angle(quest::tracking_yaw(fi.head.orientation) - g_anchor_yaw)));
        g_own_yaw_set = true;
    }
    for (int h = 0; h < 2; h++) g_floor[h][3] = Floor{};  // (the Spider-Sense's buzz: set again below while it lasts)
    // 0.6.6 (qte.h): the game's tap circles, pull bars and shoot bar up now (read alone, game_events.h hud_taps). While one is
    // up the hands and triggers answer it (L1, R1, A: motion.cpp), so the pointer touches nothing then: a trigger pulled at
    // the panel would touch a circle before its time, which the game counts as a fail
    // 1.0.1 (item 60, qte.h QteAlone): while it lives; one over or standing still leaves him his hands, triggers and sticks
    const TapSeen taps_now = qte_alone_taps(menus || g_opts_shown ? TapSeen{} : hud_taps(), now);
    const bool taps_up = taps_now.kind != kTapNone && taps_now.alone;
    const QteSeen qte_now = qte_alone_arrow(menus || g_opts_shown ? QteSeen{} : hud_qte(), now);
    // 0.6.6 what else the game waits for from its pad in play (pad_asks.h). In its photo mode a trigger is the shutter: the
    // pointer touches nothing then either
    const PadAsks asks_now = play_3d && !g_opts_shown ? pad_asks() : PadAsks{};
    static double s_no_sign_at = 0;  // the last frame without it
    const bool sign_up = asks_now.boss_fight == 1 && asks_now.boss_target && asks_now.boss_live;
    if (!sign_up) s_no_sign_at = now;
    // 1.0.1 (item 60): the phone's hands (phone_frame); one that stands for 20 s holds the phone no longer: never away for good
    g_boss_sign = sign_up && now - s_no_sign_at < 20.0;
    // session 62 (item T): no hint pops up over one of the game's own cards; 1.0.1 (item 59 B): nor over a talk's words (it
    // waits for the talk's end)
    g_menu.card_up(game_card_up(asks_now) || asks_now.dialog);
    boss_card(asks_now, play_3d, menus, now);  // 1.0.1 (item 60): on the retry screen alone
    const bool mail_up = game_screen_told();
    if (!mail_up) g_menu.moment_over("hint_mail_066");  // 1.0.1 (item 59 D)
    if (mail_up) g_menu.hint("hint_mail_066", "Mail: push the right stick left or right for the one before and the next, or point at the arrows.", now, true);  // 0.6.6 (motion.cpp: the flick)
    const bool hud_ptr_was = g_ptr_hud_3d_was;  // 0.6.8 (move44): the HUD pointer in 3D play last frame
    g_ptr_hud_3d_was = false;                   // (set again below while it is)
    const bool ptr_menu_was = g_ptr_menu_was;   // 0.6.9 (inputs B): the pointer in a menu or on a screen last frame
    g_ptr_menu_was = false;                     // (set again below while it is)
    bool ptr_now = false;                       // 0.6.9 (inputs A): pointer() ran this frame (its dot and press are now)
    // 1.0.0 (hud74): the cutscene's Skip button, before the pointer (its ray and presses in a cutscene are the button's)
    const bool any_cine = cine.around || cine.screen || cine.gap || cine_wait;  // 1.0.1 (item 4): a cutscene in any state
    // 1.0.1 (item 4b): the run's very first 3D frame may be a cutscene's: the HUD's place known before its Skip is asked for (it was
    // set further down: that one frame counted as no cutscene, its Skip and its trigger not there)
    if (g_cine_3d && !g_hud_last_valid) {
        g_hud_last = hud_pose(fi.head, 0.0, false);
        g_hud_last_w = g_settings.hud_width;
        g_hud_last_h = g_settings.hud_width * static_cast<float>(glx::game_height()) /
                       static_cast<float>(std::max(1, glx::game_width()));
        g_hud_last_valid = true;
    }
    if (!g_cine_3d) skip_button_frame(fi, false, cine.screen, screen, screen_w, screen_h, now, dt, any_cine);
    else skip_button_frame(fi, g_hud_last_valid, false, g_hud_last, g_hud_last_w, g_hud_last_h, now, dt, any_cine);
    if (fi.focused && g_opts_shown) {
        g_scene_key.step(true, 0);  // 0.6.9 (inputs B): nothing goes to the game: the first frame back is a change
        options_frame(env, fi, now, layers);  // the game gets nothing (release_all as they opened)
        combat_speed_frame(0, false, false);
        combat_web_frame(false, false, false, false); combat_leave_frame(false, false);  // 0.6.9 (inputs O)
        set_swing_anchor(false, nullptr);
        swing_drive_set(DriveAsk{});
        climb_off();  // 0.6.5
    } else if (fi.focused) {
        if (!three_d && !cine_wait && fi.views_valid && !taps_up) {
            const int pointed = g_pointer_lock;
            g_pointer_lock = phone ? poke_hand : -1;
            // 1.0.1: the phone let go and the menu stays: its own hand did not point, so a trigger closed in it is no touch (pointer()
            // clears this at once if it is open)
            if (pointed >= 0 && g_pointer_lock != pointed) g_ptr_stale[1 - pointed] = true;
            // 0.6.9 (inputs B): a trigger held as the pointer comes (a menu the game opened while he swung, a cutscene on the
            // screen, the VR options just closed) is no touch until let go, as the HUD pointer's in play (0.6.8)
            if (!ptr_menu_was) {
                for (int h = 0; h < 2; h++) {
                    g_ptr_stale[h] = (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) > 0.35f;
                    if (g_ptr_stale[h] && ++g_ptr_stale_kept <= 30) {
                        LOGI("vr: the pointer came on a menu or a screen with the %s trigger held: no touch until it is let go",
                             h == 0 ? "left" : "right");
                    }
                }
            }
            g_ptr_menu_was = true;
            const bool poking = phone && poke(env, fi, poke_hand, screen, screen_w, screen_h, layers);
            if (phone && !poking) phone_stick(env, fi, dt);
            if (!poking) {
                pointer_trigger = pointer(env, fi, screen, screen_w, screen_h, layers);
                ptr_now = true;
            } else {
                pointer_trigger = true;
            }
        } else if (three_d && fi.views_valid && (engine_camera_play_held() || g_cine_3d || (asks_now.dialog && !player_fighting())) &&
                   g_hud_last_valid && g_hud_last_w > 0 && g_hud_last_h > 0 &&
                   HudRayGate::allow_held(player_fighting(), g_cine_3d, game_card_up(asks_now)) &&
                   asks_now.tutorial == kTutNone && !asks_now.photo && !taps_up &&
                   (g_cine_3d || !boss_asks(asks_now) || game_card_up(asks_now))) {
            // 1.0.1 (item 60): nor while a boss's sign waits for his pull, nor on the card that waits for the left stick (Electro's)
            // 0.6.7 (tuto41): not while a tutorial step waits for the hands (pad_asks.h TutorialWants: Tutorial_Fly's jump and
            // swing, Tutorial_Move's and the sky fight's blows, web and dodge): its HUD buttons are the pad's, a tap there is
            // nothing, and the trigger is what the step asks (motion.cpp). Session 41: the pointer took his every trigger in
            // Tutorial_Fly's fall and the card stayed.
            // 0.6.6: and while someone in a quest talks (a line goes on only as it is touched, or A)
            // (0.6.9, inputs O: not in a fight: there the triggers are his webs, and A goes on with the line)
            // 0.6.2: and through a cutscene around him: its Skip and the game's taps on the HUD panel
            // 0.6.1 (session 19): the game holds its play for a pop-up of its HUD (a tutorial's card, a prompt, a
            // confirm box) and waits for a tap: the pointer works on the HUD panel then (the game stands still, so its
            // trigger is no jump or web). 0.6.0 had no pointer in play: such a card could not be tapped.
            g_pointer_lock = -1;
            // 0.6.8 (move44, menu_guard.h): a trigger held as the pointer comes (his swing, a web, the tutorial's R2) is no
            // touch until let go (logs_14 66.768: the tutorial's R2 still held became 8 touches of the HUD), and it stays
            // the game's meanwhile; no touch begins on the minimap (the pause)
            if (!hud_ptr_was) {
                for (int h = 0; h < 2; h++) {
                    g_ptr_stale[h] = (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) > 0.35f;
                    if (g_ptr_stale[h] && ++g_ptr_stale_kept <= 30) {
                        LOGI("vr: the HUD pointer came in play with the %s trigger held: no touch until it is let go",
                             h == 0 ? "left" : "right");
                    }
                }
            }
            g_ptr_hud_3d_was = true;
            g_ptr_hud_3d = true;
            pointer_trigger = pointer(env, fi, g_hud_last, g_hud_last_w, g_hud_last_h, layers);
            // 0.6.11 (v68): its ray and dot only once it has been in play a moment, never from a hand whose trigger was held
            // as it came (a card's end: the game holds its play a moment more while he already shoots a web)
            if (!g_hud_ray.shown(!hud_ptr_was, g_ptr_stale[g_pointer_lock >= 0 ? g_pointer_lock : g_pointer_hand], now)) {
                layers.beam = layers.dot = false;
                if (++g_hud_ray_held == 1) {
                    LOGI("vr: 0.6.11 the HUD pointer's ray not drawn in its first %.2f s in play, nor from a hand whose trigger "
                         "was held as it came (its touch as before)", HudRayGate::kSettle);
                }
            }
            // 1.0.1 (item 8): no thin white ray from his hand in a fight (a card up in it: its dot alone)
            if (HudRayGate::fight_hides_ray(in_combat(now) || player_fighting(), g_cine_3d) && layers.beam) {
                layers.beam = false;
                g_fight_ray_kept = true;
            }
            // 1.0.1 (item 38): no ray or dot from his hand while someone talks (A and Menu carry the talk; the touch stays)
            if (HudRayGate::talk_hidden(asks_now.dialog, game_card_up(asks_now), g_cine_3d, g_settings.talk_pointer) &&
                (layers.beam || layers.dot)) {
                layers.beam = layers.dot = false;
                if (++g_talk_ray_hidden == 1) {
                    LOGI("vr: 1.0.1 the pointer's ray and dot hidden while someone talks (A: the next line, Menu: skip; option "
                         "talk_pointer shows them)");
                }
            }
            ptr_now = true;
            g_ptr_hud_3d = false;
            g_poke_down = false;
        } else {
            touch_release(env);
            g_poke_down = false;
        }
        // 0.6.9 (inputs A, input_guard.h CineSkip): the cutscene's Skip is the game's pad Start prompt, which a touch does not
        // take (logs 17 43.253-46.094: 7 pulls on it, the cutscene played on): in a cutscene (around him or on the screen) a
        // fresh pull with the dot on the panel is the game's Start too (kSkipStart, a Menu tap's way), the touch as ever. One
        // pull one Start; one held as the cutscene began is none until let go. Each logged, and 0.5 s on whether it ended.
        {
            SkipIn si;
            si.now = now;
            si.cutscene = (g_cine_3d || cine.screen) && !taps_up;
            // (1.0.0, hud74: only at the button, and only where the game has one; no word of it: anywhere on the panel)
            si.on_panel = ptr_now && (g_skip_known ? g_skip_rules && g_skip_button.takes(g_pointer_hand, g_skip_in)
                                                   : g_on_screen);
            si.press = ptr_now && pointer_trigger;
            si.u = g_ptr_u;
            si.v = g_ptr_v;
            const SkipOut so = g_cine_skip.update(si);
            if (so.start) {
                g_start_until = now + kSkipStart;
                fi.controls.menu = true;  // (this frame too: menu_button ran before)
                g_menu_cause.set("the trigger on the cutscene's screen (its Skip: the game's Start)", now);
                g_presses.add(now, "Skip (Start)");
                haptic(g_pointer_hand, 0.35f, 0.03f, kFeelMenu);
                LOGI("1.0.0 the cutscene's Skip button: skipped (the %s trigger at it)", g_pointer_hand == 0 ? "left" : "right");
            }
            if (g_skip_rules && g_skip_out.alpha < 0.5f) layers.beam = layers.dot = false;  // (gone with the button)
            if (so.pressed) {
                LOGI("vr: a trigger in a cutscene %s at %.2f, %.2f: %s", g_cine_3d ? "around him" : "on the screen", g_ptr_u,
                     g_ptr_v, so.start ? "the game's Start sent (its Skip)" : so.held ? "held as the cutscene began: nothing"
                     : so.soon ? "a Start just sent: nothing" : "the dot off the panel: nothing");
            }
            if (so.check) {
                LOGI("vr: 0.5 s after the Skip's Start the cutscene %s", so.ended ? "is over (skipped)"
                     : "goes on (the game did not take Start here: not skippable, or not yet)");
            }
        }
        if (phone_live && g_phone_state != kPhoneGame) {
            phone_screen_frame(env, fi, phone_spec_here, phone_glass, now, layers);
        } else if (phone && phone_body && g_phone_state == kPhoneGame && phone_screen_works()) {
            phone_card_frame(env, fi, phone_spec_here, phone_glass, now);
        }
        // 0.6.4: what the phone keeps from the game
        quest::FrameInfo fi_play;
        const quest::FrameInfo* fg = &fi;
        if (!menus && (g_phone_held || g_phone_linger)) {
            fi_play = fi;
            phone_mute(fi_play.controls);
            fg = &fi_play;
        }
        // 0.6.5 each hand's hold on a wall, before the motion (a hand that holds is no fist; A leaves the wall)
        climb_hands(fi, play_3d, menus, now, dt);
        // 0.6.6 the Spider-Sense's bindings (spidey_sense.h): the sticks and the thumb rest, and what refuses them: a quick-
        // time event up, the phone, a hand on a wall or round a web to climb it, the game holding its play (a card). With the
        // thumb rest chosen, a push of the turn stick up or down turns nothing (RestTurnHold)
        SpideyHow sense;
        bool ability_blocked = false;  // 1.0.1 (item 101): a hand on a wall or round a web does not keep his ability from him
        {
            const bool swipe_up = qte_now.swipe != 0 && qte_now.alone;
            bool blocked = taps_up || swipe_up || g_phone_held || g_phone_linger || engine_camera_play_held();
            ability_blocked = blocked;
            for (int h = 0; h < 2; h++) {
                blocked = blocked || climb_held(h) || g_take[h].on || (g_phys[h].by_grip && g_phys[h].rope.live());
            }
            sense.with = g_settings.spidey_sense_with;
            sense.length = g_settings.spidey_sense_length;
            sense.buttons = sense_buttons(fg->controls, g_settings.left_handed, blocked);
            sense.world = play_3d;
            sense.scene = g_cine_3d || cine.screen || cine_wait;
            static RestTurnHold s_turn;
            if (s_turn.update(sense.buttons, g_settings.spidey_sense && !g_ab.his && sense.with == kSenseRestStick && play_3d)) {
                if (fg == &fi) fi_play = fi;
                (g_settings.left_handed ? fi_play.controls.left_x : fi_play.controls.right_x) = 0;
                fg = &fi_play;
            }
        }
        MotionInput in;
        in.fi = fg;
        in.now = now;
        in.dt = dt;
        in.play = play_3d;  // (0.6.2: a cutscene around him takes the pad as the 0.6.1 screen did: no gestures, A jump)
        {
            // the real time between the hands' poses (a frame missed makes it longer than the display's period)
            static long long s_pose_at = 0;
            const long long at = static_cast<long long>(fi.display_time);
            const double gap = s_pose_at != 0 ? static_cast<double>(at - s_pose_at) * 1e-9 : 0.0;
            in.pose_dt = gap > 1e-3 && gap < 0.25 ? static_cast<float>(gap) : dt;
            s_pose_at = at;
        }
        in.swinging = play_3d && g_body_state == kMoveSwinging;
        in.on_wall = play_3d && g_body_state == kMoveWall;
        in.menus = menus;
        // 0.6.9 (inputs B, input_guard.h SceneKey): what the game shows changed (a menu, a cutscene; focus or the VR options
        // back): every press held across it is spent until let go (motion.cpp, gamepad's PadSpent and BACK)
        in.scene_changed = g_scene_key.step(false, (menus ? 1 : 0) | (g_cine_3d || cine.screen || cine_wait ? 2 : 0));
        in.pointer_trigger = pointer_trigger || ((!three_d || g_cine_3d) && g_on_screen);
        in.pointer_touch = g_touch_down ? g_pointer_hand : -1;
        in.chord = qa.chord_held;
        in.combat = in_combat(now);
        in.anchor_yaw = g_anchor_yaw;
        in.camera_yaw_known = cam_y_known;
        in.camera_yaw = cam_y;
        in.own_turn = g_first_person;
        in.move_by_head = g_first_person && g_settings.move_by_head;
        in.own_minus_camera = g_first_person && cam_y_known ? quest::wrap_angle(g_motion.own_yaw() - cam_y) : 0.0f;
        // 0.6.1: in the air (the body's state: the game's own machine once the body merge reads it), and the game's own
        // A prompts on its HUD (a finisher, a quick-time event, interact)
        in.in_air = play_3d && (g_body_state == kMoveAir || g_body_state == kMoveSwinging);
        // 0.6.2: the game's own combat states (0x27..0x35: report_controls; the owner's 0.6.1 fight logged types 39, 45,
        // 46): the triggers are his fists then, never the jump or the swing
        {
            in.fighting = fight_step(play_3d, now);  // 0.6.9 (inputs O): steady through the whole fight
            g_ctl.fight_frames += in.fighting ? 1 : 0;
        }
        // 0.6.6 the game's swipe arrow (qte.h), wherever it shows one: in play, in a scene around him, on the flat screen
        in.qte = qte_now;
        // 0.6.6 its tap circles, pull bars and shoot bar (qte.h TapQte): L1 and R1 by the hand on that side, the same wherever
        in.taps = taps_now;
        in.asks = asks_now;
        if (asks_now.at_known && g_first_person) {
            const WorldFromRoom w = room_before_step(fi, cam);
            for (int h = 0; h < 2; h++) {
                if (w.valid && fi.hand_valid[h]) in.point_way[h] = room_of(w, asks_now.at) - fi.hand_aim[h].position;
            }
        }
        // 1.0.1 (item 60): where he stands whose sign is up through a whole fight (Aleksei's)
        float boss_at[3];
        if (asks_now.boss_target && asks_now.boss_fight != 1 && g_first_person && boss_sign_at(asks_now.boss_id, boss_at)) {
            const WorldFromRoom w = room_before_step(fi, cam);
            for (int h = 0; h < 2; h++) {
                if (w.valid && fi.hand_valid[h]) in.boss_way[h] = room_of(w, boss_at) - fi.hand_aim[h].position;
            }
        }
        in.mail = mail_up;
        if (play_3d) {
            const std::uint32_t shown = no_webs_buttons(hud_a_buttons(), now);  // (item 103)
            in.a_prompt = shown != 0;
            in.finisher_prompt = ((shown >> 18) & 1u) != 0;
            // 0.6.5 for the reach and the slingshot (reach_prompts.h): in first person, not while the phone is in his hand
            // or its buttons are still being let go, the game holds its play (a card, a scripted scene) or shows the shot from
            // its own camera
            in.a_buttons = g_first_person && !g_phone_held && !g_phone_linger && !engine_camera_play_held() && !g_at_game_cam
                               ? shown : 0;
            engage_asks(in, fi, cam);  // 1.0.1 (item 40)
            fight_long_asks(in, fi, cam, now);  // 1.0.1 (session 93)
        }
        in.haul = grapple_haul(fi, play_3d, now);  // 1.0.1 (item 104)
        g_drive.haul = in.haul;
        for (int h = 0; h < 2; h++) {  // 0.6.4 Physics: the webs as the last frame left them
            const PhysWeb& p = g_phys[h];
            in.web_held[h] = p.rope.state == RopeState::kHeld;
            in.web_cut[h] = p.cut;
            in.web_at[h] = g_take[h].may;  // 1.0.1 (item 11)
            in.web_down[h] = p.stood;
            in.web_wait[h] = combat_web_waits(h);  // 0.6.9 (inputs O)
            g_phys[h].stood = false;
            if (p.by_grip && p.rope.state == RopeState::kSwinging) in.web_grip_hand = h;
            if (p.rope.holding() && fi.hand_valid[h]) in.web_dir[h] = normalize(p.rope.end() - fi.hand_grip[h].position);
        }
        // 0.6.5 climbing (climb.h): a hand that holds a wall is no fist and shoots nothing; while a hand or a wall run has
        // him he is on the wall for the motion (no gestures, no web of his own bears him by itself, A leaves the wall),
        // and R2 is down while climb.h asks for the game's jump (a hold drawn down from his feet, off the wall)
        {
            const bool has = play_3d && (g_climb_has || g_climb_st.hanging);
            for (int h = 0; h < 2; h++) in.climb_hand[h] = climb_held(h) || g_mask.hand_busy(h);  // (1.0.1: nor one with his mask)
            for (int h = 0; h < 2; h++) in.climb_hand[h] = in.climb_hand[h] || g_hand_full[h];  // (item 86)
            in.climbing = has;  // (A in a clamber: nothing)
            in.climb_r2 = play_3d && g_climb_st.want_jump;
            if (has) {
                in.on_wall = true;
                in.in_air = false;
            }
        }
        // 1.0.1 (item 39): the game's tap-fast mash (a takedown's FINISHMOVETAP, qte.h tap_fast_widget): the fists' strokes and
        // the triggers' pulls are its taps of X then, each press held until the game has stepped on it (its steps so far)
        int mash_gauge = 0;
        const int mash_widget = play_3d && !menus && !g_opts_shown ? hud_tap_fast(mash_gauge) : 0;
        in.tap_fast = mash_widget != 0;
        in.tap_fast_alone = qte_alone_mash(mash_widget, mash_gauge, now);  // 1.0.1 (item 60)
        in.game_steps = g_game_steps;
        {  // 1.0.1 (item 51): VR-first combat's input side: the bodies, the warnings, the prompts' gate (combat51_inputs)
            moves::GateIn g;
            g.first_person = g_first_person;
            g.play = play_3d;
            g.fight = in.fighting;
            g.engage = in.engage;
            g.menus = menus || g_opts_shown;
            g.cutscene = g_cine_3d || cine.screen || cine_wait;
            g.game_cam = g_at_game_cam || engine_camera_play_held();
            g.phone = g_phone_held || g_phone_linger;
            g.tutorial = in.asks.tutorial != kTutNone;
            g.card = game_card_up(in.asks) || in.asks.card;
            g.qte = taps_up || (in.qte.swipe != 0 && in.qte.alone) || (in.tap_fast && in.tap_fast_alone);
            g.qte_blow = in.qte.swipe == kQteSwipe && !taps_up && !(in.tap_fast && in.tap_fast_alone);  // (item 99: a blow's own arrow)
            g.mash = in.tap_fast && in.tap_fast_alone && !taps_up, g.mash_gauge = mash_gauge;  // (item 99)
            g.photo = in.asks.photo;
            g.chase = in.asks.chase;
            g.swinging = in.swinging;
            g.climbing = in.climbing || in.on_wall;
            g.boss_target = in.asks.boss_target;
            combat51_inputs(in, g, in.fighting || in.combat || in.engage, now);
        }
        claims_frame(in, fi);  // 1.0.1 (item 86, claims.h): who has each input now, by today's moves
        // the moves to come (all but a grip's: before phone_frame): HERE. A start says so: g_claims.ask(who, move, g_claims_here); then, where g_claims.mine(move, who): a
        // hand that is full: in.climb_hand[who] = true; a trigger, grip, stick, button: 0 until it is let go, in a copy of the frame
        // (if (fg == &fi) fi_play = fi; fi_play.controls... = 0; in.fi = fg = &fi_play;)
        claims_body(in, fi, now, dt);  // his hands and himself, for the starts of the moves to come
        glide_frame(in, fi, cam, now, dt);  // 1.0.1 (item 67)
        for (int h = 0; h < 2; h++) in.fist_shoots[h] = g_cape_fist[h];  // 1.0.1 (item 104)
        web_wings_frame(in, dt);
        cape_play(in, now);  // 1.0.1 (item 104)
        hand_flips_frame(in, now);  // 1.0.1 (M4)
        if (const float* pull = wrist_webs_frame(in, fi, now); pull[0] > 0 || pull[1] > 0) {  // 1.0.1 (M3): a web the wrist holds is a trigger held
            if (fg == &fi) fi_play = fi;
            fi_play.controls.left_trigger = std::max(fi_play.controls.left_trigger, pull[0]);
            fi_play.controls.right_trigger = std::max(fi_play.controls.right_trigger, pull[1]);
            in.fi = fg = &fi_play;
        }
        if (g_c51.dive_gate) fight_dive_fists(now);  // 1.0.1 (item 99)
        if (const float* pull = powers_frame(env, in, fi, cam, now, dt); pull[0] >= 0 || pull[1] >= 0 || pull[2] > 0) {  // 1.0.1 (item 79): a splat's two pulls are no two taps
            if (fg == &fi) fi_play = fi;
            if (pull[0] >= 0) fi_play.controls.left_trigger = pull[0];
            if (pull[1] >= 0) fi_play.controls.right_trigger = pull[1];
            if (pull[2] > 0) (g_settings.left_handed ? fi_play.controls.x : fi_play.controls.a) = true;  // (a super jump: the game's jump under it)
            in.fi = fg = &fi_play;
        }
        mix_frame(env, in, fi, now, dt);  // 1.0.1 (item 89b): the powers his hands send out
        mix_body_frame(env, in, fi, fi_play, fg, now, dt);  // ... and those of his whole body
        ability_frame(in, fi_play, fg, sense, ability_blocked, g_phone_held || g_opts_shown, now);  // 1.0.1 (item 101): his own ability, by the press he set for the Spider-Sense
        no_webs_frame(in, fi, now);  // 1.0.1 (item 103)
        glider_frame(in, fi, fi_play, fg, cam, now, dt);  // 1.0.1 (item 80)
        speed_frame(env, in, now, dt);  // 1.0.1 (item 101)
        flash_time_frame(env, in, now, dt);
        sprint_frame(in, fi, fi_play, fg, now, dt);  // 1.0.1 (item 98)

        glide_wind(env, now, dt);
        glider_sound(env, now, dt);
        mev = gamepad(env, *fg, in);
        powers_heard(env, mev, fi, now);  // 1.0.1 (item 79)
        mix_body_heard(env, mev, now);    // 1.0.1 (item 89b): a punch that stretches
        claims_told(mev, in, now);
        people_heard(mev, taps_up || (in.qte.swipe != 0 && in.qte.alone) || mash_widget != 0 || in.asks.tutorial != kTutNone || in.asks.card || in.asks.photo);
        trace_note(in, mev);  // 1.0.1 (item 88)
        play_told(in, mev, fi, now);
        combat51_after_pad(mev, fi, now);  // 1.0.1 (item 51)
        combat_blows_frame(mev, fi, now);  // 1.0.1 (session 87)
        engage_told(mev, in, now);  // 1.0.1 (item 40)
        fight_long_told(mev, in);  // 1.0.1 (session 93)
        {  // (its log: as it comes and as it goes, what the hands gave it)
            static int s_widget = 0;
            static double s_since = 0;
            static long s_taps[2] = {0, 0}, s_presses = 0;
            static bool s_x_was = false;
            if (mash_widget != 0 && s_widget == 0) {
                s_since = now;
                s_taps[0] = s_taps[1] = s_presses = 0;
                LOGI("vr: 1.0.1 the game's tap-fast mash is up (a takedown: its FINISHMOVETAP widget %d): the fists' strokes "
                     "and the triggers' pulls are its taps of X", mash_widget);
            }
            if (mash_widget != 0) {
                for (int h = 0; h < 2; h++) s_taps[h] += mev.mash_tap[h] ? 1 : 0;
                s_presses += mev.x_down && !s_x_was ? 1 : 0;
            } else if (s_widget != 0) {
                LOGI("vr: 1.0.1 the game's tap-fast mash over after %.2f s: taps given %ld (left hand %ld, right %ld), presses of "
                     "X %ld (4 fill its gauge)", now - s_since, s_taps[0] + s_taps[1], s_taps[0], s_taps[1], s_presses);
            }
            s_widget = mash_widget;
            s_x_was = mev.x_down;
        }
        // the phone opened the VR menu this very frame: what gamepad() has just sent must not stay pushed under it
        if (g_opts_shown) release_all(env);
        // 0.6.5 how fast his blows land (game_events.h): before the game's step, the mode (first person in play only), X and
        // whether a tutorial step waits for a blow; then each throw, one attack each (0.6.10): a punch (not one that answers the
        // finisher prompt: A), the X button as it goes down
        combat_speed_frame(play_3d && g_first_person && !g_opts_shown ? g_settings.combat_speed : 0, mev.x_down,
                           asks_now.tutorial == kTutWeb || asks_now.tutorial == kTutBlow || asks_now.tutorial == kTutDodge);
        for (int h = 0; h < 2; h++) {
            if (mev.punched[h] && !mev.finisher_by_punch && !in.finisher_prompt) combat_punch_thrown(h);
        }
        if (mev.x_button) combat_punch_thrown(combat_speed::kFromButton);
        // 0.6.9 (inputs O, web_taps.h): the triggers' webs in a fight: each tap for the game's step below, a hold, a pull that
        // is none. Not while a tutorial step waits for the hands: it watches the pad's B itself
        {
            combat_web_frame(in.fighting && g_settings.web_taps && g_settings.gestures && !g_opts_shown &&
                                 asks_now.tutorial != kTutWeb && asks_now.tutorial != kTutBlow && asks_now.tutorial != kTutDodge,
                             mev.b_by_gesture, mev.b_button, g_up_sign * g_yaw_sign < 0);
            for (int h = 0; h < 2; h++) {
                // (1.0.1, item 77: a long web let go at once: the shot it becomes is not heard a second time)
                const bool heard = mev.tap_late[h] &&
                                   g_phys[h].sound.let_go_as_tap(now, g_phys[h].shot_until >= 0, g_phys[h].sounded) && g_physics_on;
                if (mev.web_tap[h]) combat_web_tap(h, heard);
                if (mev.tap_held[h]) combat_web_held(h);
                if (mev.web_no[h] != 0) combat_web_refused(h, mev.web_no[h]);
            }
            web_taps::Taps::Drop drops[8];
            const int nd = take_web_drops(drops, 8);
            static LogRoom s_tap_lines;
            for (int i = 0; i < nd; i++) {
                if (drops[i].why == web_taps::kFist || drops[i].why == web_taps::kHeld || !s_tap_lines.take(200)) continue;
                LOGI("vr: a web tap of the %s trigger was no web: %s (tapped %.0f ms before; his state type %d)",
                     drops[i].hand == 0 ? "left" : "right", web_taps::why_text(drops[i].why), drops[i].waited * 1000.0,
                     player_move_type());
            }
        }
        // 0.6.9 (inputs C/H): each punch the game never took, and why (the next log tells which blows were lost)
        {
            combat_speed::Waiting::Drop drops[8];
            const int nd = take_combat_drops(drops, 8);
            static LogRoom s_drop_lines;
            for (int i = 0; i < nd; i++) {
                if (!s_drop_lines.take(300)) continue;
                LOGI("vr: a punch never became an attack: %s (thrown %.0f ms before, the game free to take it %.0f ms of that; "
                     "his state type %d)", combat_speed::drop_why(drops[i].why), drops[i].waited * 1000.0, drops[i].ready * 1000.0,
                     player_move_type());
            }
        }
        // 0.6.9 (inputs S): each attack of the attack button's as it begins: the throw that began it and how long that waited
        // (the time the game was busy: his own clip after a miss or before the window, a hit taken, a dodge); 0.6.10: or none
        combat_begins_frame();  // (1.0.1, session 87: a function: whose blow lands asks it too)
        // 0.6.1: the web of the trigger that holds the swing leaves that hand (game_events.h set_swing_hand)
        set_swing_hand(mev.swing_hand);
        // 0.6.1 the web pull (the owner: "pull myself off the ground with a web"): a trigger pulled with the hand open
        // (no fist: a punch is no pull) and that hand yanked DOWN within 0.6 s, 15 cm or more at 1.5 m/s or more, gives
        // the game's own StraightUp move for 0.8 s (game_events.h set_web_pull): the held trigger's jump and swing
        // become the pull up out of it.
        {
            static double s_trig_at[2] = {-10, -10}, s_pull_until = 0, s_last_t = 0;
            static float s_trig_y[2] = {}, s_last_y[2] = {};
            static bool s_was[2] = {};
            const float trig[2] = {fg->controls.left_trigger, fg->controls.right_trigger};
            const float grip[2] = {fg->controls.left_grip, fg->controls.right_grip};
            const double gap = now - s_last_t;
            for (int h = 0; h < 2; h++) {
                const bool down = trig[h] > 0.55f && (grip[h] < 0.5f || s_was[h]) && fi.hand_valid[h];
                const float y = fi.hand_grip[h].position.y;
                if (down && !s_was[h]) {
                    s_trig_at[h] = now;
                    s_trig_y[h] = y;
                }
                // (0.6.4: not with Physics: there a yank on a web that holds is the web zip, phys_web_hands)
                if (down && s_was[h] && play_3d && now - s_trig_at[h] < 0.6 && gap > 1e-4 && gap < 0.1 && !g_physics_on) {
                    const float speed = static_cast<float>((s_last_y[h] - y) / gap);
                    if (s_trig_y[h] - y > 0.15f && speed > 1.5f) {
                        s_pull_until = now + 0.8;
                        g_web_pull_hand = h;
                        g_web_pull_until = s_pull_until;
                        s_trig_at[h] = -10;
                        g_ctl.pull_gestures++;
                        LOGI("vr: a web pull (the %s hand yanked down %.0f cm at %.1f m/s, its trigger held)",
                             h == 0 ? "left" : "right", (s_trig_y[h] - y) * 100.0f, speed);
                    }
                }
                s_was[h] = down;
                s_last_y[h] = y;
            }
            s_last_t = now;
            set_web_pull(play_3d ? s_pull_until : 0.0, now);
        }
        if (mev.flip != 0) flip_begin(mev.flip, now);
        // 0.6.4 the Spider-Sense (option spidey_sense, on by default since 0.6.5), with the binding chosen (spidey_sense_with)
        {
            const SpideyFrame sf = spidey_sense_frame(*fg, g_settings.spidey_sense && !g_ab.his, g_settings.spidey_sense_cooldown, sense,
                                                      play_3d && !g_phone_held && !g_opts_shown, now);
            for (int h = 0; h < 2; h++) g_floor[h][3] = Floor{sf.amp[h], kFeelCombat};
            if (sf.silent && sf.started) port_sound(env, "spidey_sense", 0.9f);
            if (g_hint_once[3].now(sf.started)) {  // 1.0.1 (item 53): he used it: how is not told any more, for the way he uses
                g_menu.done(sense.with == kSenseTemple ? "hint_sense_064" : sense.with == kSenseRestStick ? "hint_sense_rest_066"
                            : g_settings.left_handed ? "hint_sense_click_left_handed_066" : "hint_sense_click_066");
            }
            if (sf.hint && sense.with == kSenseTemple) {
                g_menu.hint("hint_sense_064", "Spider-Sense: hold an open hand still at your temple for a moment and "
                            "everything slows down.", now);
            } else if (sf.hint && sense.with == kSenseRestStick) {
                g_menu.hint("hint_sense_rest_066", "Spider-Sense: rest your left thumb on its thumb rest, push the right "
                            "stick up and everything slows down (left-handed: the other way round).", now);
            } else if (sf.hint && g_settings.left_handed) {
                g_menu.hint("hint_sense_click_left_handed_066", "Spider-Sense (left-handed): click the right stick, short, "
                            "and everything slows down. It works while you run or swing too.", now);
            } else if (sf.hint) {
                g_menu.hint("hint_sense_click_066", "Spider-Sense: click the left stick, short, and everything slows down. "
                            "It works while you run or swing too.", now);
            }
            // 0.6.8 (move46): it ends at once with its seconds kept (spidey_sense.h), told as one first begins
            if (sf.started) {
                g_menu.hint("hint_sense_end_068", "Spider-Sense: use it again while it runs to end it at once. The seconds "
                            "you did not use are kept for the next time.", now);
            }
        }
        // 0.6.5 the reach for the game's buttons and the slingshot (reach_prompts.h): how, the first time each button comes up
        // (in a fight none is there for them: the hint waits for the next time)
        if (mev.reach.shown == kPromptInteract || mev.reach.shown == kPromptSurvey) {
            g_menu.hint("hint_reach_065", "Where the game shows a button like this, reach an open hand out in front of you and "
                        "hold it there a moment: you talk, help or take a look. A does the same.", now, true);
        } else if (mev.reach.shown == kPromptManual) {
            g_menu.hint("hint_reach_both_065", "This one takes both hands: reach both open hands out in front of you and hold them "
                        "there a moment to lift, pull, carry or disarm. A does the same.", now, true);
        } else if (mev.reach.shown == kPromptAction) {
            g_menu.hint("hint_sling_065", "A launch point: hold both fists out in front of you, close together, pull them back to "
                        "your chest fast and open them, like a slingshot. A does the same.", now, true);
        }
        // 0.6.6 the swipe arrow (qte.h): how, the first time; a tick of the hand that swept, or both; a thump as the game takes it
        if (mev.swipe.up) {
            g_menu.hint("hint_swipe_066", "A big arrow means swipe: sweep a hand the way it points, quickly. Leaning or ducking "
                        "that way works too, and so does pushing the right stick there.", now, true);
        }
        if (mev.swipe.pushed) {
            const bool one = mev.swipe.swept[0] != mev.swipe.swept[1];
            for (int h = 0; h < 2; h++) {
                if (!one || mev.swipe.swept[h]) clip(h, now, 0.45f, 0.02f, 0.02f, kFeelCombat);
            }
        }
        if (mev.swipe.counted) {
            for (int h = 0; h < 2; h++) clip(h, now, 0.80f, 0.04f, 0.08f, kFeelCombat);
        }
        // 0.6.6 the tap circles, pull bars, shoot bar (qte.h TapQte): how, the first time (outside a fight: nothing pops up in
        // one); a tick in the hand whose circle opens its good window (both as the shoot bar's marker comes into the blue), a
        // thump in the hand whose press the game took; a log line of each (the headset's log settles what the PC cannot)
        {
            const TapOut& tq = mev.taps;
            if (tq.up && (tq.kind == kTapGroup || tq.kind == kTapTurns || tq.kind == kTapBoth)) {
                g_menu.hint("hint_taps_066", "Circles to tap: punch toward the circle with the hand on its side, or pull that "
                            "hand's trigger. Your hand buzzes when it is time; a tap a bit early is kept for that moment. Two at "
                            "once: both hands.", now, true);
            } else if (tq.up && tq.kind == kTapPull) {
                g_menu.hint("hint_pull_066", "Two bars to fill: yank each hand back toward you, again and again, or pull its "
                            "trigger again and again. Both bars full and it gives.", now, true);
            } else if (tq.up && tq.kind == kTapShoot) {
                g_menu.hint("hint_shoot_066", "Pull a trigger (or press A) as the marker runs through the blue. Both hands buzz "
                            "as it comes in.", now, true);
            }
            for (int h = 0; h < 2; h++) {
                if (tq.opened[h]) clip(h, now, 0.35f, 0.03f, 0.02f, kFeelCombat);
                if (tq.shoot_in) clip(h, now, 0.35f, 0.03f, 0.02f, kFeelCombat);
                if (tq.took[h]) clip(h, now, 0.80f, 0.04f, 0.08f, kFeelCombat);
            }
            static int s_tap_logs = 0;
            if (s_tap_logs < 400 && (tq.came || tq.pressed[0] || tq.pressed[1] || tq.took[0] || tq.took[1] ||
                                     (tq.a && !g_ctl.tap_a_was))) {
                s_tap_logs++;
                LOGI("qte: widget %d%s%s%s%s%s%s (L1 %d R1 %d A %d; left frame %d of %d-%d, right frame %d of %d-%d)", tq.kind,
                     tq.came ? " up" : "", tq.pressed[0] ? " L1 pressed" : "", tq.pressed[1] ? " R1 pressed" : "",
                     tq.took[0] ? " left taken" : "", tq.took[1] ? " right taken" : "", tq.a && !g_ctl.tap_a_was ? " A pressed" : "",
                     tq.press[0] ? 1 : 0, tq.press[1] ? 1 : 0, tq.a ? 1 : 0, in.taps.side[0].frame, in.taps.side[0].open,
                     in.taps.side[0].close, in.taps.side[1].frame, in.taps.side[1].open, in.taps.side[1].close);
            }
            g_ctl.tap_a_was = tq.a;
        }
        // 1.0.1 (item 53, session 91): each of these is about a prompt up now: gone as it is (0.6 s: a prompt that blinks takes no card)
        {
            static PromptHint s_reach1, s_reach2, s_sling, s_swipe, s_tap, s_pull, s_shoot;
            const int r = mev.reach.shown;
            const TapOut& tq = mev.taps;
            if (s_reach1.over(r == kPromptInteract || r == kPromptSurvey, now)) g_menu.moment_over("hint_reach_065");
            if (s_reach2.over(r == kPromptManual, now)) g_menu.moment_over("hint_reach_both_065");
            if (s_sling.over(r == kPromptAction, now)) g_menu.moment_over("hint_sling_065");
            if (s_swipe.over(mev.swipe.up, now)) g_menu.moment_over("hint_swipe_066");
            if (s_tap.over(tq.up && (tq.kind == kTapGroup || tq.kind == kTapTurns || tq.kind == kTapBoth), now)) g_menu.moment_over("hint_taps_066");
            if (s_pull.over(tq.up && tq.kind == kTapPull, now)) g_menu.moment_over("hint_pull_066");
            if (s_shoot.over(tq.up && tq.kind == kTapShoot, now)) g_menu.moment_over("hint_shoot_066");
        }
        if (play_3d) pad_asks_told(in, mev, now);  // 0.6.6 (never while the VR options are up: this whole branch is not run then)
        if (play_3d) boss_told(in, mev, now);  // 1.0.1 (item 60)
        held_back_told(in, g_phone_held || g_phone_linger, engine_camera_play_held(), now);
        engine_camera_dock_true(play_3d && mev.chase_ask);  // 1.0.1
        phys_webs_pulled(mev, play_3d, now);  // 0.6.4: what bears him from this step on, what is let go
        climb_ask(*fg, mev, play_3d, now);  // 0.6.5: the holds, a throw, a jump, a web pulled off the wall
        g_ctl.a_jumps += mev.a_jumped && !g_ctl.a_was ? 1 : 0;
        g_ctl.a_was = mev.a_jumped;
        if (mev.a_kept_off) {  // 0.6.9 (fix15): an A that would have been the game's pause (motion.cpp)
            g_ctl.a_kept_off++;
            g_a_kept_off_total++;
            TVR_LOG_LIMITED(30, kInfo, "vr: 0.6.9 A held on as he %s with nothing of the game's to take it: kept from the game "
                            "until let go (its A there is a tap on the HUD's minimap: the pause menu by accident)",
                            g_body_state == kMoveWall || in.climbing ? "is on a wall" : "landed or plays on his feet");
        }
        g_ctl.finisher_punches += mev.finisher_by_punch ? 1 : 0;
        g_ctl.a_prompt_frames += in.a_prompt ? 1 : 0;
        g_ctl.finisher_frames += in.finisher_prompt ? 1 : 0;
        g_ctl.air_frames += in.in_air ? 1 : 0;
        {
            const ReachOut& r = mev.reach;
            if (r.reached[0] && r.reached[1]) g_ctl.reach_two++;
            else if (r.reached[0] || r.reached[1]) g_ctl.reach_one++;
            g_ctl.slung += r.slung ? 1 : 0;
            g_ctl.sling_aimed += r.sling_aimed ? 1 : 0;
            g_ctl.sling_drawn += r.sling_drawn ? 1 : 0;
            if (r.shown >= 0) g_ctl.reach_frames[r.shown == kPromptAction ? 2 : r.shown == kPromptManual ? 1 : 0]++;
            for (int i = 0; i < 6; i++) g_ctl.reach_why[i] += ((r.why[0] >> i) & 1) + ((r.why[1] >> i) & 1);
        }
        // 0.5.3: what the body did, for the 10 s log
        for (int h = 0; h < 2; h++) {
            g_gest.punches += mev.punched[h] ? 1 : 0;
            // (0.6.5: as the fist stops, with the stroke's whole peak: a punch_early press goes before its peak)
            if (mev.stroke_done[h] && std::isfinite(mev.stroke_peak[h])) {
                const double pk = mev.stroke_peak[h];
                g_gest.peak_least = g_gest.peaks == 0 ? pk : std::min(g_gest.peak_least, pk);
                g_gest.peak_sum += pk;
                g_gest.peak_most = std::max(g_gest.peak_most, pk);
                g_gest.peaks++;
            }
            g_gest.thwips += mev.thwipped[h] ? 1 : 0;
            g_gest.counters += mev.countered[h] ? 1 : 0;
        }
        g_gest.dodges += mev.dodged ? 1 : 0;
        {  // 1.0.1 (move87) one count a lean (its frames within 0.45 s), by its first frame's reason; none if it dodged after all
            static double s_lean = -10;
            static int s_why = 0;
            if (mev.lean_kept != 0) {
                if (now - s_lean > 0.45) s_why = mev.lean_kept, (s_why == 1 ? g_gest.leans_back : g_gest.leans_blow)++;
                s_lean = now;
            } else if (mev.dodged && s_why != 0 && now - s_lean <= 0.45) {
                long& n = s_why == 1 ? g_gest.leans_back : g_gest.leans_blow;
                n = std::max(0L, n - 1);
                s_why = 0;
            }
        }
        g_gest.swings += mev.swing_started ? 1 : 0;
        g_body_swinging = mev.swing_hand >= 0;
        if (play_3d) {
            g_gest.frames++;
            for (int h = 0; h < 2; h++) g_gest.fist_frames += g_motion.fist(h) ? 1 : 0;
        }
    } else {
        release_all(env);
        g_scene_key.step(true, 0);  // 0.6.9 (inputs B): unfocused: the first frame back is a change
        g_poke_down = false;
        combat_speed_frame(0, false, false);
        combat_web_frame(false, false, false, false); combat_leave_frame(false, false);  // 0.6.9 (inputs O)
        set_swing_anchor(false, nullptr);
        swing_drive_set(DriveAsk{});
        climb_off();  // 0.6.5
    }
    mark("vr: the eyes' matrices");
    // the eyes' matrices: from the last frame's camera now, from this frame's as soon as its draws show it
    Mat4 corr[2] = {Mat4::identity(), Mat4::identity()};
    g_frame_3d = three_d;
    // 0.6.0: a palm pressed flat on a wall may bend his fingers back a little past straight (curl 0 is straight since
    // the IK's table hand; skin_ik takes curls down to -0.2: about 7, 9.5 and 7 degrees a joint at -0.1)
    g_overlay.set_back_bend(-0.1f);
    step_hand_poses(fi, mev, play_3d, now, dt);
    for (int h = 0; h < 2; h++) {
        g_frame_hand[h] = hand_input(fi, h);
        // (0.6.5: a hand on a hold is the world's: the touch asks no surface of it, climb_draw puts it there)
        if (play_3d && g_settings.hand_touch) g_overlay.touch_adjust(h, g_frame_hand[h], dt, climb_held(h));
        // 0.6.9 (inputs I; the owner: "make it so the finger actually touches/collides with the screen"): the poking hand's
        // first finger stops ON the phone's glass, drawn on it and never through it (PhoneFingerStop); its touch is the
        // tracked finger's (phone_finger)
        if (h == poke_hand) {
            if (phone_body && (phone_live || phone) && g_frame_hand[h].valid) {
                const float curl = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
                const float size = std::clamp(100.0f / std::max(1e-3f, g_settings.world_scale), 0.5f, 2.0f);
                const float out = g_phone_finger_stop.step(phone_glass, phone_spec_here,
                                                           index_tip(g_frame_hand[h].grip, h == 0, curl, size));
                if (out > 0.0f) {
                    g_frame_hand[h].grip.position =
                        g_frame_hand[h].grip.position + quest::rotate(phone_glass.orientation, Vec3{0, 0, 1}) * out;
                    g_phone_stopped_frames++;
                }
            } else {
                g_phone_finger_stop.front = false;
            }
        }
        // a fist stays a fist against a wall, a web hand keeps its web (the hand itself still stops there), and (0.6.5) a
        // thwip its thwip, and a hand on a hold its hold
        const bool own = g_motion.fist(h) || g_hand_pose[h].web != WebHand::kNone || g_hand_pose[h].thwip > 0.0f ||
                         climb_held(h) || g_mask.has[h];
        g_own_fingers[h].step(own, g_hand_pose[h].curl, g_frame_hand[h].curl, dt);
    }
    g_phone_cast_on=g_settings.phone_shadow && phone_body && three_d && g_first_person && !g_opts_shown;
    glx::phone_corners(nullptr);
    if (g_phone_cast_on) {
        g_phone_cast_pose=relative_to_anchor(phone_at);
        g_phone_cast_spec=phone_spec_here;
    }
    g_frame_hands_valid = true;
    if (three_d) {
        for (int e = 0; e < 2; e++) {
            g_frame_rel[e] = relative_to_anchor(fi.eye[e]);
            std::copy(fi.fov[e], fi.fov[e] + 4, g_frame_fov[e]);
            if (e == 1) keep_eye_fov(fi);
        }
        step_spare(fi);  // 0.6.6: what the pictures have to spare, before the plan
        step_chest(fi, dt);  // 0.6.1: the player's chest (his body turns toward it), before the plan and the IK's targets
        // the HUD's place this frame, before the plan (the markers on it) and the panel (shown there)
        g_hud_last = hud_pose(fi.head, fi.frame_seconds, in_combat(now));
        g_hud_last_w = g_settings.hud_width;
        g_hud_last_h = g_settings.hud_width * static_cast<float>(glx::game_height()) /
                       static_cast<float>(std::max(1, glx::game_width()));
        g_hud_last_valid = true;
        minimap_frame(fi, now);  // 0.6.1 the minimap: the objective, the HUD disc's fade, the wrist's glance
        flip_frame(now, g_body_state == kMoveAir || g_body_state == kMoveSwinging);
        glide_lean_frame(dt);  // 1.0.1 (item 67)
        // 0.6.5 this frame from the phone's selfie lens (asked for at the end of the last: selfie_schedule)
        g_selfie_now = g_selfie_next && !g_cine_3d && selfie_possible() && phone_live && g_phone_camera &&
                       g_phone_selfie && g_phone_state == kPhoneUi;
        if (g_selfie_now) g_selfie_lens = phone_front_lens(phone_at, phone_spec_here);
        // 0.6.9 (selfie_live): a held frame asked for as a seed is one (without him); else the lens live in the eyes' frame
        g_selfie_seed = g_selfie_now && g_selfie_seed_next;
        g_selfie_live = !g_selfie_now && !g_cine_3d && selfie_possible() && phone_live && g_phone_camera && g_phone_selfie &&
                        g_phone_state == kPhoneUi && selfie_live_way(now);
        if (g_selfie_live) g_selfie_lens = phone_front_lens(phone_at, phone_spec_here);
        g_planned_lens.ok = false;
        if (g_cine_3d) plan_cutscene();  // 0.6.2: the engine's camera hung at the cutscene's
        else plan_camera(g_first_person && g_own_yaw_set);
        plan_aim(mev, g_first_person && g_own_yaw_set);
        corr_from_camera(cam, corr);
        corr_before_draws(cam, corr);  // 0.6.6: for the draws before this frame's camera is seen
    } else {
        engine_camera_plan(CamPlan{}, g_frames);  // the hook leaves the camera as the game has it (its frame current)
        combat_aim(nullptr, g_frames);
        g_chest.reset();  // the chest begins again at the head's yaw
        g_chest_valid = false;
        glx::set_fade(false, nullptr);
        glx::set_lens_ball(false, nullptr);  // 0.6.9 (fix15)
        glx::set_low_fade(false, nullptr, nullptr);
        {
            const float none[3] = {0, 0, 0};
            glx::set_hide_sphere(false, none, 0);
            glx::set_head_follow(false, 0);
        }
        glx::skin::set_targets(glx::skin::Targets{});
        g_last_targets = glx::skin::Targets{};
    }
    // the scene's depth: both eyes' for smoother motion (decided on the last frame's time), the left eye's for the hands
    // (0.6.4: not with the phone out: it is drawn after the game's depth, and would be moved as the world behind it)
    g_warp_on = three_d && !phone_live && !g_mask.loose() && g_settings.eye_test == 0 && g_headset->makes_frames() &&
                g_warp.wanted(g_settings.space_warp, three_d, now, g_headset->last_work_seconds(),
                              g_headset->display_refresh() > 1.0f ? 1.0 / g_headset->display_refresh() : 1.0 / 72.0);
    // 0.6.9 (warpobj): the GL layer keeps this frame's draws of cars and people only when its motion goes to the headset
    // (g_warp.frame below) and the option is on; else it looks at none (0.6.8's way: no work while smoother motion stands by)
    glx::set_warp_objects(g_settings.warp_objects && g_warp_on);
    {
        WebLine line;  // (0.6.3: a web out: hidden behind what is nearer in each eye)
        const bool web = play_3d && (engine_camera_web_line(0, line) || engine_camera_web_line(1, line) ||
                                     g_phys[0].rope.state != RopeState::kNone || g_phys[1].rope.state != RopeState::kNone);
        glx::set_want_depth(!three_d ? 0 : g_warp_on || web || phone_live || g_mask.in_hand() || g_mask.dropped() || g_pistol.p.where != pistol::kNone || powers_shown() || mix_shown(g_claims_body.now) || mix_body_shown(g_claims_body.now) ? 2 : g_settings.hand_touch && play_3d ? 1 : 0);
    }
    glx::set_share_passes(g_settings.shared_shadows);
    glx::set_shadow_quality(g_settings.shadow_quality);  // 1.0.0 (shad74): from this frame on (the "gl: 1.0.0 the sun's" lines)
    {  // 1.0.1 (perf76): the program cache, in the app's cache folder (/data/data/<package>/cache/gl_programs), live
        static const std::string kCache = g_settings.data_folder.substr(0, g_settings.data_folder.rfind('/')) +
                                          "/cache/gl_programs";
        glx::set_program_cache(g_settings.program_cache, kCache);
    }
    if (three_d) update_foveation(fi, now);
    picture_log_step(three_d);  // 1.0.1 (item 54): the "1.0.1 picture chain / cost" lines
    crash::set_phase("gl: the frame's start (the eyes' targets)");
    g_selfie_now = g_selfie_now && three_d;
    g_selfie_next = false;
    g_selfie_seed = g_selfie_seed && g_selfie_now;  // 0.6.9 (selfie_live)
    g_selfie_seed_next = false;
    g_selfie_live = g_selfie_live && three_d;
    glx::hold_without_him(g_selfie_seed);  // 0.6.9 (selfie_live: the backdrop's seed: his own draws left out)
    glx::hold_eyes(g_selfie_now);  // 0.6.5 (the eyes keep the last frame's pictures)
    mask_fov_frame(fi, three_d, now);  // 1.0.1 (item 59, perf87)
    if (mods_wants_names()) mods_names(port_table(env, "pictures.txt"));  // 1.0.1 (item 68)
    mods_frame(now, g_opts_shown);
    {  // 1.0.1 (item 62): the character; the game's suit shop (a menu of its own, no cutscene) shows its suits as they are
        float at[3];
        const bool known = menus && player_position(at);
        chars::frame(now, menus && !any_cine, known ? at : nullptr);
        static fight_colours::Colours his{};  // item 83: whom he looks like gives the arrows and circles their colours
        unsigned four[4];
        const bool named = chars::fight_colours(four);
        if (named) his = {four[0], four[1], four[2], four[3]};
        g_fight_character = named ? &his : nullptr;
    }
    city_time_frame(three_d, dt);  // 1.0.1 (item 72): the hour's light, before the frame's drawing begins
    glx::begin_frame(three_d ? glx::Mode::kStereo : glx::Mode::kFlat, corr[0], corr[1]);
    g_gl_frame_open = true;  // 0.6.9 (selfie_live)
    // 0.6.5 what the hooks do for the two fight options in this step (both on by default): look where a warning or a blow
    // comes from (haptic_direction: first person), freeze the world on a hard punch (hit_stop)
    {  // 1.0.1 (item 69): the suit chosen in the VR menu goes on in the game's step just ahead, when he stands free
        const char* wait = g_cutscene.on() || cine.around || cine.screen || cine.gap ? "after the film"
                           : menus ? "when the game's own menu is closed"
                           : in_combat(now) || player_fighting() ? "after the fight"
                           : hud_qte().swipe != 0 ? "after this move"
                           : g_body_state == kMoveWall || climb_held(0) || climb_held(1) ? "when you are off the wall"
                           : g_phys[0].rope.live() || g_phys[1].rope.live() || g_take[0].on || g_take[1].on ||
                                   g_body_state == kMoveSwinging || g_body_state == kMoveAir
                               ? "when you have landed"
                           : g_selfie_now ? "after the photo" : nullptr;
        suit_frame(env, wait, g_body_state == kMoveStanding || g_body_state == kMoveRunning, now);
    }
    threat_watch(g_settings.haptic_direction && play_3d && g_first_person);
    {  // 0.6.10 (web_sound.h, the owner's point 6): his webs out sounded as they left the hand: the game's swing copy is left out
        static web_sound::Copies s_copies;
        const bool live[2] = {g_phys[0].rope.live(), g_phys[1].rope.live()};
        const bool sounded[2] = {g_phys[0].sounded, g_phys[1].sounded};
        if (mev.tap_late[0] || mev.tap_late[1]) s_copies.none();  // 1.0.1 (session 93)
        const bool copies = s_copies.frame(live, sounded, now);
        static double s_tap_at = -100;  // 1.0.4: a tap is a new web by a new pull of the trigger, also before the fight has begun
        if (mev.web_tap[0] || mev.web_tap[1]) s_tap_at = now;
        const bool fight = in_combat(now) || player_fighting() || now - s_tap_at < web_sound::kTapSounds;
        web_sound_copies(play_3d && g_first_person && g_physics_on && copies, fight);
        if (fight) web_sound_fight();  // 1.0.3 (web_sound.h ZipCopies)
    }
    hit_stop_allow(g_settings.hit_stop && play_3d && !g_opts_shown);
    {  // 1.0.1 (item 51, cfx; combat_feel.h): his blow on its way for this step (first person 3D play; no menu, VR options,
       // game's own shot, phone, QTE)
        const bool open = play_3d && g_first_person && !menus && !g_opts_shown && !g_at_game_cam && !g_phone_held &&
                          !g_phone_linger && !taps_up;
        // the join: cin's pad part of this frame (contacts, circles, counters answered), handed once (cfx_glue.h)
        if (g_c51.input_frame == g_frames) cfx_glue::take(g_combat_contact, g_combat_cue, false, g_cfx_handed, g_cfx_touch, g_cfx_cue);
        combat_feel_arm(open && hud_qte().swipe == 0, now);
    }
    event_feel_watch(g_settings.haptic_events && g_settings.haptics && g_first_person);  // 0.6.5 the game's sounds
    set_game_code_fast(g_settings.game_code_fast);  // 0.6.10 (opt65): the game's UI search by the port (ui_search.h)
    const double t_step0 = now_seconds();
    game_step(env, cls);
    const double t_step1 = now_seconds();
    g_t_step += (t_step1 - t_step0) * 1000.0;
    g_t_frames++;
    // 0.6.5: first person hung at the game's camera this frame (a far shot), or back from it: a fade, not a jump
    {
        static bool s_far = false;
        const bool far_now = play_3d && g_first_person && g_at_game_cam;
        if (far_now) {
            g_far_last = g_frames;
            g_far_frames++;
        }
        if (far_now != s_far) {
            g_blink = 1.0f + dt / 0.12f;  // (black on this frame, then the snap turn's fade)
            if (far_now) g_far_shots++;
            TVR_LOG_LIMITED(20, kInfo, "vr: %s", far_now
                ? "the game's camera is far from him: its shot around you, with the eyes' whole view drawn"
                : "the game's camera is back at him: first person");
        }
        s_far = far_now;
    }
    // 0.6.2 a cutscene around him: its camera this step (the hook kept the game's own): a jump of its place or forward is
    // a camera cut. The view went with it in this same frame (the hook maps with this step's camera); for smoother
    // motion it is a cut (a new anchor serial: no frame made across it). Counted for the log.
    if (g_cine_3d) {
        if (g_frame_owned) g_cine_owned++;
        const GameCam gc = engine_camera_game();
        float fwd[3] = {}, len = 0;
        for (int i = 0; i < 3; i++) {
            fwd[i] = gc.target[i] - gc.pos[i];
            len += fwd[i] * fwd[i];
        }
        len = std::sqrt(len);
        if (gc.valid && gc.frame == g_frames && len > 1e-6f && std::isfinite(len)) {
            for (float& v : fwd) v /= len;
            if (!g_cine_last_valid) {
                g_cine_dolly = {};
            } else {
                float step[3], moved = 0, c = 0;
                for (int i = 0; i < 3; i++) {
                    step[i] = (gc.pos[i] - g_cine_last_pos[i]) / std::max(1e-3f, g_settings.world_scale);
                    moved += step[i]*step[i];
                    c += fwd[i] * g_cine_last_fwd[i];
                }
                if (g_cine_dolly.cut(step, c)) {
                    moved = std::sqrt(moved);
                    g_cine_cuts++;
                    g_cine_cuts_all++;
                    g_anchor_serial++;
                    TVR_LOG_LIMITED(60, kInfo, "vr: the cutscene's camera cut (%.1f m, %.0f deg in a frame; %ld in this one): "
                                               "the view goes with it", moved,
                                    std::acos(std::clamp(c, -1.0f, 1.0f)) * 57.29578f, g_cine_cuts);
                }
            }
            std::copy(gc.pos, gc.pos + 3, g_cine_last_pos);
            std::copy(fwd, fwd + 3, g_cine_last_fwd);
            g_cine_last_valid = true;
        } else {
            g_cine_dolly = {};
        }
        static bool s_told = false;
        if (!s_told && g_frame_owned) {
            s_told = true;
            const CamStats cs = engine_camera_stats();
            LOGI("vr: a cutscene around him: the engine's camera at the cutscene's (its field of view %.0f deg high; the "
                 "eyes' with the margin drawn), %s", cs.cine_fovy_deg,
                 g_settings.level_horizon ? "its yaw only (the horizon level: the head pitches and rolls)"
                                          : "its whole turn (Keep the horizon level off)");
        }
    } else {
        g_cine_last_valid = false;
    }
    {
        // the log: which way he moves for the stick pushed forward, against the view's own yaw and the game camera's
        const OwnedView ov = engine_camera_owned();
        if (g_frame_owned && ov.valid && ov.frame == g_frames && !ov.at_game_camera) {
            const int e1 = (g_up_axis + 1) % 3, e2 = (g_up_axis + 2) % 3;
            if (g_move_last_valid) {
                const float dx = ov.player[e1] - g_move_last[e1], dy = ov.player[e2] - g_move_last[e2];
                const float speed = std::sqrt(dx * dx + dy * dy) / g_settings.world_scale /
                                    static_cast<float>(std::max(fi.frame_seconds, 1e-3));
                float gy = 0;
                if (speed > 2.0f && speed < 40.0f && fi.controls.left_y > 0.8f && std::fabs(fi.controls.left_x) < 0.3f &&
                    game_yaw(cam, gy)) {
                    const float move = g_yaw_sign * std::atan2(dy, dx);
                    g_move_err_own += std::fabs(quest::wrap_angle(move - g_motion.own_yaw()));
                    g_move_err_game += std::fabs(quest::wrap_angle(move - gy));
                    g_move_samples++;
                }
            }
            std::copy(ov.player, ov.player + 3, g_move_last);
            g_move_last_valid = true;
        } else {
            g_move_last_valid = false;
        }
    }
    // 0.6.0 the city's people: the pedestrians as this step left them (the game's thread, between its steps)
    crash::set_phase("vr: the city's people");
    const CivilianEvents cev = civilians_frame(civ_input(now));
    crash::set_phase("gl: the frame's end (the right eye's replay)");
    const glx::FrameResult res = glx::end_frame();
    g_gl_frame_open = false;  // 0.6.9 (selfie_live)
    // 0.6.6: the camera of this frame (the depth copies' and the pictures'), and the plan it was made from (EarlyLens: a
    // frame from the selfie lens leaves the last one, as glx::camera() does; a step with no plan of the hook's: none)
    const glx::Camera seen = glx::camera();
    // 0.6.10 (menu_guard.h MenuCard): is there still a menu of the game's on its picture? (its play flag read again: the
    // step may have ended it; only where that step drew the world too: a loading's picture goes on)
    const bool card_menu = !three_d && !g_big_screen && (phone || play_menu);
    const bool card_play = card_menu && seen.valid && (!cam.valid || seen.frame != cam.frame) &&
                           static_bool(env, g_gl_activity, g_fid_action, false);
    const MenuCardShow card = g_menu_card.step(card_menu, card_play, res.flat_ui_draws, now);
    // 1.0.1 (item 59 D, vr/load_card.h): the loading that ends in this step: its last picture stays on the card, not the game's
    // black "Loading..." (nor no card over the old place), till the 3D's first drawn picture
    bool load_hold = false;
    if (!three_d) {
        const bool was = g_load_card.on;
        if (menus) {
            char name[48];  // (the step that ends it may name play's already)
            if (game_screen(name) && std::strncmp(name, "_Ingame", 7) != 0) std::memcpy(g_load_menu, name, sizeof g_load_menu);
            const bool play = seen.valid && (!cam.valid || seen.frame != cam.frame) &&
                              static_bool(env, g_gl_activity, g_fid_action, false);
            load_hold = g_load_card.menu(LoadCard::main_menu(g_load_menu), play, t_step1 - t_step0, now);
            if (load_hold && !was) {
                for (long& n : g_load_frames) n = 0;
                TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.1 a loading ends (from the game's %s, its last step %.0f ms): its last picture "
                                "stays on the card, not the game's own black one (%d things of its interface on that), until the "
                                "first drawn picture in 3D", g_load_menu[0] != 0 ? g_load_menu : "screen not named yet",
                                (t_step1 - t_step0) * 1000.0, res.flat_ui_draws);
            }
        } else {
            const bool film = cine.screen && g_skip_in.picture;  // (its picture there, or 8 s without a count of it)
            load_hold = g_load_card.flat(cine_wait || (cine.screen && !film), g_big_screen || film, now);
        }
        if (load_hold) g_load_frames[menus ? 0 : 1]++;
        else if (was) load_card_told("2D", now);
    } else {
        std::memcpy(g_load_menu, "-", 2);
    }
    if (seen.valid && (!cam.valid || seen.frame != cam.frame)) g_lens_seen = three_d ? g_planned_lens : LensPlan{};
    // 0.6.5 a frame from the selfie lens: its picture to the phone, the eyes' left picture back
    const bool selfie_frame = g_selfie_now;
    if (selfie_frame) selfie_frame_end(env);
    selfie_live_end(now);  // 0.6.9 (selfie_live: the lens's live picture to the Camera's)
    g_selfie_live = g_selfie_seed = false;
    g_selfie_now = false;
    g_t_end += (now_seconds() - t_step1) * 1000.0;
    if (g_t_ms.size() < 4096) g_t_ms.push_back(static_cast<float>((now_seconds() - t_step0) * 1000.0));  // 0.6.9
    crash::set_phase("vr: haptics and comfort");
    if (res.replayed && res.replay_errors > 0) {
        if (++g_replay_error_frames >= 90) {
            glx::disable_stereo("the right eye's replay keeps making GL errors");
            g_menu.note("3D is off: the game shows on the big screen", 5.0, now);
        }
    } else if (res.replayed) {
        g_replay_error_frames = 0;
    }
    // what is felt (clips as Arkham Shadow's: a hold, then a fade)
    const GameEvents ev = take_game_events();
    combat_blow_landed(ev.hits_given, now);  // 1.0.1 (session 87: whose blow)
    combat51_after_step(ev, fi, now);  // 1.0.1 (item 51)
    fight_sounds(env);  // 1.0.1 (item 99)
    // the join: cin's step part (the game's blow, arrows, warnings missed), handed once: felt by the next frame's combat_feel_arm
    if (g_c51.input_frame == g_frames) cfx_glue::take(g_combat_contact, g_combat_cue, true, g_cfx_handed, g_cfx_touch, g_cfx_cue);
    speed_fx_steps(ev.steps);  // 1.0.1 (item 101)
    if (mev.swing_hand >= 0) g_last_swing_hand = mev.swing_hand;
    {
        g_gc.given += ev.hits_given;
        g_gc.taken += ev.hits_taken;
        g_gc.sense += ev.spider_sense;
        g_gc.landings += ev.landings;
        g_gc.swing_webs += ev.swing_webs;
        g_ps.sound_left_out += ev.web_sounds_left_out;  // 0.6.10
        g_gc.shots[0] += ev.shots[0];
        g_gc.shots[1] += ev.shots[1];
        g_gc.heavy += ev.heavy_punches;
        g_gc.counters += ev.counters;
        g_gc.steps += ev.steps;
        if (ev.aimed_id >= 0 && ev.aimed_hand >= 0 && ev.aimed_hand < 2) g_gc.aimed[ev.aimed_hand]++;
        // (0.6.5: this frame's strikes first: the game's step ran after them, and with combat_speed the blow may land
        // in that very step)
        for (int h = 0; h < 2; h++) {
            if (mev.punched[h] || mev.thwipped[h]) {
                g_gc.strikes++;
                g_gc_strikes.push(now);
            }
        }
        g_gc_strikes.drop_before(now - 1.0);
        if (ev.hits_given > 0 && g_gc_strikes.n > 0) {
            const double ms = (now - g_gc_strikes.pop()) * 1000.0;
            g_gc.strikes_landed++;
            g_gc.land_ms_sum += ms;
            g_gc.land_ms_most = std::max(g_gc.land_ms_most, ms);
        }
    }
    if (ev.shots[0] > 0 || ev.shots[1] > 0 || ev.swing_webs > 0) g_web_flew_at = now;  // 1.0.1 (item 87, gl/web_paint.h: the puffs)
    // his animation events (game_events.cpp 0x2f1f38): felt as they happen in the animation
    // the hand that last thwipped, and when (0.6.1: the game's web shot a moment later is felt in it)
    static int s_thwip_hand = -1;
    static double s_thwip_at = -100;
    for (int h = 0; h < 2; h++) {
        if (mev.thwipped[h]) s_thwip_hand = h, s_thwip_at = now;
    }
    if (play_3d) {
        if (ev.landings > 0) {  // his feet meet the ground: 0.6.1 a hop a tap, a long fall's end a hard shake
            const float fell = now - g_fall_at < 0.5 ? g_fall.peak : -1.0f;
            const Feel3 lf = landing_feel(fell);
            clip(0, now, lf.amp, lf.hold, lf.fade, kFeelSwing);
            clip(1, now, lf.amp, lf.hold, lf.fade, kFeelSwing);
            g_landings_felt++;
            g_landing_fell_most = std::max(g_landing_fell_most, fell);
        }
        if (ev.swing_webs > 0) {  // the swing's web leaves his hand: the hand that holds the swing
            const int h = mev.swing_hand >= 0 ? mev.swing_hand : g_last_swing_hand;
            if (h >= 0) clip(h, now, 0.7f, 0.04f, 0.06f, kFeelSwing);
            thwip_shown(h, now);  // 0.6.5 (seen from the next frame's poses)
        }
        // the web shot leaves his hand: felt in the hand the player thwipped with (within 0.6 s), else the player's hand
        // that is his shooting one (the world's mirror swaps them)
        const bool mirrored = g_up_sign * g_yaw_sign < 0;
        for (int k = 0; k < 2; k++) {
            if (ev.shots[k] <= 0) continue;
            // (0.6.9, inputs O: a fight's web ball leaves the hand that tapped: felt there, a short kick each)
            const int side = mirrored ? 1 - k : k;
            const int h = ev.web_balls[side] > 0 ? side : s_thwip_hand >= 0 && now - s_thwip_at < 0.6 ? s_thwip_hand : side;
            if (ev.web_balls[side] > 0) {
                clip(h, now, 0.6f, 0.02f, 0.05f);
                g_web_balls_felt[h] += ev.web_balls[side];
            } else {
                clip(h, now, 0.5f, 0.03f, 0.05f);
            }
            // 0.6.5 the thwip on the hand the web leaves (his own: engine_camera_web_hook starts it at that palm), from
            // the next frame's poses: a web shot, a web ball (combatshoot*, combatsealballshoot*)
            thwip_shown(mirrored ? 1 - k : k, now);
        }
        if (ev.heavy_punches > 0 && g_strike_hand >= 0 && now - g_strike_time < 1.5)
            clip(g_strike_hand, now, 1.0f, 0.10f, 0.20f);  // a finisher's heavy blow
        if (ev.counters > 0) {  // his counter begins
            clip(0, now, 0.6f, 0.05f, 0.10f);
            clip(1, now, 0.6f, 0.05f, 0.10f);
        }
        if (ev.steps > 0 && g_settings.haptic_swing) {  // a footstep: barely there (off with traversal haptics)
            clip(0, now, 0.08f, 0.01f, 0.02f, kFeelSwing);
            clip(1, now, 0.08f, 0.01f, 0.02f, kFeelSwing);
        }
    }
    for (int h = 0; h < 2; h++) {
        if (mev.punched[h] || mev.thwipped[h]) {
            g_strike_hand = h;
            g_strike_time = now;
        }
    }
    // 1.0.1 (session 87, combat_blow.h): the blow felt is the one that LANDED (its throw's hand and peak), not the newest throw's;
    // for 0.15 s after it, still the one that landed (0.6.5: a punch that went to the game as it counted is still speeding up)
    const blows::Throw* const felt = g_blow_now != nullptr ? g_blow_now : g_blows.landed_just(now, 0.15);
    // 0.6.5 the hit-stop (option hit_stop): a punch felt hard in the hand, as it lands, freezes the world for a split second
    // (hit_stop.h; once a punch; the game's next step does it)
    {
        static HitStopPunches s_stops;
        PunchNow p;
        p.on = g_settings.hit_stop && play_3d && !g_opts_shown;
        p.landed = ev.hits_given > 0;
        p.hand = felt != nullptr ? felt->hand : -1;
        p.thrown = felt != nullptr ? felt->at : -100;
        p.peak = felt != nullptr ? felt->peak : 0.0f;
        p.sure = felt != nullptr;
        // 1.0.1 (item 51, combat_impact; combat_feel.h stop_ms): a firm blow asks too, a heavy one whatever its speed; its length by
        // its weight (hard: 1.0.0's 60 ms). Off: the hardest punches alone, 60 ms, as 1.0.0
        const bool weighed = g_settings.combat_impact && g_cfx_gate && g_cfx_blow.on && g_cfx_blow.thrown == p.thrown;
        if (weighed) {
            p.least = combat_feel::kMediumSpeed;
            p.heavy = g_cfx_blow.heavy;
            p.peak = std::max(p.peak, g_cfx_blow.speed);
        }
        if (s_stops.frame(p, now)) {
            hit_stop_ask(weighed ? combat_feel::stop_ms(combat_feel::tier_of(p.peak, p.heavy)) : kHitStopMs);
        }
    }
    // 1.0.1 (item 22, option health_beat; health_beat.h): his heartbeat in both hands while his health is low (read alone, the
    // game's guarded float), faster as it falls; nothing on the screen. Its log: every 10 s and after each of his first blows
    // taken, what was read
    {
        static health_beat::Beat s_beat;
        static double s_log_at = -1;
        static long s_tries = 0, s_torn = 0, s_beats_was = 0, s_lows_was = 0, s_hurt_told = 0;
        health_beat::BeatIn b;
        b.on = g_settings.health_beat && g_settings.haptics && play_3d && !g_opts_shown;
        b.now = now;
        if (play_3d) {
            s_tries++;
            b.read = player_health(b.health, b.owner);
            s_torn += b.read || b.owner == 0 ? 0 : 1;
        }
        const health_beat::BeatOut o = s_beat.frame(b);
        if (o.amp > 0) {
            clip(0, now, o.amp, 0.05f, 0.08f);
            clip(1, now, o.amp, 0.05f, 0.08f);
        }
        if (ev.hits_taken > 0 && s_hurt_told < 30 && s_beat.reads() > 0) {
            s_hurt_told++;
            LOGI("vr: 1.0.1 his health after a blow taken: %.1f of the most read %.1f (%.0f%%)%s", s_beat.health(), s_beat.most(),
                 o.share * 100.0f, s_hurt_told == 30 ? " (the last such line)" : "");
        }
        if (s_log_at < 0) s_log_at = now;
        if (now - s_log_at >= 10.0) {
            s_log_at = now;
            if (s_tries > 0) {
                LOGI("vr: 1.0.1 his health (the low-health heartbeat %s): %.1f of the most read %.1f (%.0f%%), read %ld of %ld "
                     "frames over 10 s (the guard failed %ld), low now %s, low %ld times so far, beats %ld",
                     g_settings.health_beat ? "on" : "off", s_beat.health(), s_beat.most(), o.share * 100.0f,
                     s_tries - s_torn, s_tries, s_torn, o.low ? "yes" : "no", s_beat.lows() - s_lows_was,
                     s_beat.beats() - s_beats_was);
            }
            s_tries = s_torn = 0;
            s_beats_was = s_beat.beats();
            s_lows_was = s_beat.lows();
        }
    }
    // a fight: from a blow given or taken, or the spider-sense warning, for 8 s after the last
    if (ev.hits_given > 0 || ev.hits_taken > 0 || ev.spider_sense > 0) {
        g_combat_until = now + 8.0;
    }
    // (each at most so often: a hook the game calls many times for one blow, or every frame in a hazard, is one
    // clip, not a buzz)
    static double s_given_at = -1, s_taken_at = -1;
    // 0.6.5 a blow that landed while its fist was still speeding up (punch_early): felt hard once the stroke's peak gets
    // to a hard blow's, within 0.15 s (the stronger clip takes over the one playing)
    // 1.0.1 (session 87): the blow's own clip by its peak (combat_feel.h felt_as); a touch slower than a punch (item 51: it counts as
    // one since 1.0.1) lighter; a stronger one as the peak passes its mark
    static double s_soft_for = -1;  // that throw (its time), and how it was felt so far
    static int s_soft_as = 0;
    const auto felt_now = [](const blows::Throw& t) {
        return combat_feel::felt_as(t.peak, t.kind == blows::kPunch && g_settings.combat_impact ? g_settings.punch_speed : 0.0f);
    };
    const auto land = [&](const blows::Throw& t) {
        s_soft_as = felt_now(t);
        s_soft_for = t.at;
        const combat_feel::Buzz b = combat_feel::felt_buzz(s_soft_as);
        clip(t.hand, now, b.amp, b.hold, b.fade);
    };
    if (s_soft_for >= 0 && (felt == nullptr || felt->at != s_soft_for)) s_soft_for = -1;
    if (s_soft_for >= 0 && g_blow_now == nullptr && felt->hand >= 0 && felt_now(*felt) > s_soft_as) land(*felt);
    if (ev.hits_given > 0 && now - s_given_at > 0.09) {
        if (s_given_at < 0) LOGI("vr: a blow of his landed (the hit hook works)");
        s_given_at = now;
        // the blow landing (game_events: his attack hit something): in the hand that struck it, a moment after the
        // throw; a hard punch (3.2 m/s or more) harder and longer; a blow from the buttons alone in both hands
        if (g_blow_now != nullptr && g_blow_now->hand >= 0) {
            land(*g_blow_now);
        } else {
            clip(0, now, 0.6f, 0.06f, 0.08f);
            clip(1, now, 0.6f, 0.06f, 0.08f);
        }
    }
    combat_feel_landed(ev.hits_given, now);  // 1.0.1 (item 51, cfx): a heavy blow felt, the log
    // 0.6.5 (option haptic_direction; threat_feel.h): in first person the warning and the blows he takes are felt in the
    // hand on the side they come from, against where his head faces now; from behind, two quick pulses in both. Without a
    // direction (the option off, third person, a warning of nobody's): both hands, as below.
    static SecondPulse s_behind;
    const bool ways = g_settings.haptic_direction && g_first_person && g_own_yaw_set && !g_cine_3d && !g_at_game_cam;
    const auto threat = [&](bool known, const float from[3], float base) {
        if (!ways || !known) return ThreatFeel{};
        const WorldMap m = world_map(g_motion.own_yaw());
        ThreatAxes a;
        std::copy(m.f, m.f + 3, a.f);
        std::copy(m.r, m.r + 3, a.r);
        std::copy(m.u, m.u + 3, a.u);
        const Vec3 face = quest::rotate(g_frame_rel[0].orientation, Vec3{0, 0, -1});
        return threat_feel(a, from, face.x, face.z, base);
    };
    const auto threat_clips = [&](const ThreatFeel& t, float hold, float fade) {
        for (int h = 0; h < 2; h++) clip(h, now, t.amp[h], t.behind ? kBehindHold : hold, t.behind ? kBehindFade : fade);
        if (t.behind) g_gc.behind++;
        else g_gc.sided++;
        g_teach.sided = true;
    };
    if (const float second = s_behind.take(now, ways); second > 0) {
        clip(0, now, second, kBehindHold2, kBehindFade2);
        clip(1, now, second, kBehindHold2, kBehindFade2);
    }
    // the spider-sense: a light tingle in both hands as the game flashes it (a blow is coming: counter now)
    static double s_sense_at = -1;
    // (1.0.1, session 87: a blow landing in that hand is stronger and hid it: it comes as soon as that has ebbed: Accents)
    const auto sense_clip = [&](int h, float amp, float hold, float fade) {
        if (amp > 0 && g_clip[h].at(now) > amp) g_accents.add(h, {amp, hold, fade}, now, combat_feel::kSenseFor);
        else clip(h, now, amp, hold, fade);
    };
    if (ev.spider_sense > 0 && now - s_sense_at > 0.25) {
        if (s_sense_at < 0) LOGI("vr: spider-sense (the spider-sense hook works)");
        s_sense_at = now;
        const ThreatFeel from = threat(ev.sense_way, ev.sense_from, 0.55f);
        if (from.valid) {
            for (int h = 0; h < 2; h++) sense_clip(h, from.amp[h], from.behind ? kBehindHold : 0.04f, from.behind ? kBehindFade : 0.18f);
            (from.behind ? g_gc.behind : g_gc.sided)++;
            g_teach.sided = true;
        } else {
            sense_clip(0, 0.55f, 0.04f, 0.18f);
            sense_clip(1, 0.55f, 0.04f, 0.18f);
        }
        s_behind.set(from.behind, now, from.amp[0]);
    }
    if (ev.hits_taken > 0 && now - s_taken_at > 0.30) {
        if (s_taken_at < 0) LOGI("vr: Spider-Man took a blow (the hurt hook works)");
        s_taken_at = now;
        const ThreatFeel from = threat(ev.taken_way, ev.taken_from, 1.0f);
        if (from.valid) {
            threat_clips(from, 0.16f, 0.22f);
        } else {
            clip(0, now, 1.0f, 0.16f, 0.22f);
            clip(1, now, 1.0f, 0.16f, 0.22f);
        }
        s_behind.set(from.behind, now, from.amp[0]);
    }
    for (int h = 0; h < 2; h++) {
        if (mev.punched[h]) clip(h, now, 0.45f, 0.03f, 0.04f);    // the fist stopping (the throw)
        if (mev.thwipped[h]) clip(h, now, 0.4f, 0.02f, 0.04f);    // the web leaving the wrist
        if (mev.countered[h]) clip(h, now, 0.55f, 0.05f, 0.10f);  // the palm's push
        if (mev.mash_tap[h]) clip(h, now, 0.5f, 0.02f, 0.03f);     // 1.0.1 (item 39): a tap of the takedown's mash
    }
    // 0.6.5 (reach_prompts.h): a button a gesture answers comes up (a faint tick in both hands), the reach presses it (a firm
    // one in the hand or hands that did), the slingshot: taken hold of, its tension, let go
    for (int h = 0; h < 2; h++) {
        const ReachOut& r = mev.reach;
        if (r.told >= 0) clip(h, now, 0.15f, 0.02f, 0.03f, kFeelMenu);
        if (r.reached[h]) clip(h, now, 0.50f, 0.04f, 0.08f, kFeelMenu);
        if (r.sling_aimed) clip(h, now, 0.25f, 0.02f, 0.03f, kFeelSwing);
        if (r.sling_pull > 0) clip(h, now, 0.15f + 0.35f * r.sling_pull, 0.03f, 0.04f, kFeelSwing);
        if (r.slung) clip(h, now, 0.80f, 0.05f, 0.12f, kFeelSwing);
    }
    if (mev.dodged) {  // (item 99: a lean is felt on its side, a duck in both hands)
        clip(0, now, mev.dodge_way > 0 ? 0.18f : mev.dodge_way < 0 ? 0.55f : 0.40f, 0.03f, 0.08f);
        clip(1, now, mev.dodge_way < 0 ? 0.18f : mev.dodge_way > 0 ? 0.55f : 0.40f, 0.03f, 0.08f);
    }
    if (play_3d && mev.swing_started && mev.swing_hand >= 0) {
        clip(mev.swing_hand, now, 0.35f, 0.015f, 0.02f, kFeelSwing);  // the shooter pressed
        g_teach.swings++;
        if (g_physics_on) {
            // (0.6.8: the zip is a burst of speed along the swing, on a hard, fast yank only)
            g_menu.hint("hint_swing_068", "Hold on and let the swing carry you, then let go of the trigger on the way up. For a "
                        "web zip, yank the web hand hard and fast toward you: a burst of speed along your swing.", now);
        } else {
            g_menu.hint("hint_swing", "Let go of the trigger to fly off the web. Tap it again to jump.", now);
        }
    }
    phys_webs_frame(fi, mev, play_3d && g_first_person && g_frame_owned && !g_at_game_cam, now, dt);  // 0.6.4
    phys_web_hands(fi, mev, play_3d && g_first_person && g_frame_owned && !g_at_game_cam, now, dt);
    web_haptics(fi, mev, play_3d, now, dt);
    move_haptics(mev, play_3d, now);
    climb_after_step(play_3d, now);  // 0.6.5: what climbing did in the step, felt
    // 0.6.3: the game's big sounds felt in both hands (sound_feel.h): an explosion, a crash, a heavy blow, in play and in
    // a cutscene alike. Music with a beat wears off (each blow within a few seconds makes the next weaker).
    {
        static double s_last = 0;
        static float s_many = 0;
        const float blow = sound_feel_take();
        s_many *= static_cast<float>(std::exp(-std::clamp(now - s_last, 0.0, 10.0) / 3.0));
        s_last = now;
        const bool scene = !play_3d && !g_opts_shown && !phone && !play_menu && g_played && (cine.screen || g_cine_3d);
        const float least = scene ? 0.22f : 0.40f;
        if ((play_3d || scene) && blow > least) {
            const float wear = 1.0f / (1.0f + 0.5f * std::max(0.0f, s_many - 3.0f));
            const float a = std::min(0.95f, (0.25f + 0.75f * blow) * (scene ? 1.0f : 0.8f)) * wear;
            clip(0, now, a, 0.03f + 0.05f * blow, 0.06f + 0.16f * blow, kFeelSound);
            clip(1, now, a, 0.03f + 0.05f * blow, 0.06f + 0.16f * blow, kFeelSound);
            s_many += 1.0f;
            g_sound_blows++;
        }
    }
    // 0.6.5 the game's own events (option haptic_events; event_feel.h), first person: a pay phone ringing for him
    // trills in his phone hand, a quick-time event won is a firm tick and lost a double buzz, an interaction a light
    // tick, the alarm and a mission failed a long low buzz, a super combo a surge, a blast near him a jolt on its side
    // (no side known: both hands). Each kind's own haptics option still rules (Menus and phone; Combat; Explosions).
    {
        crime_alerts_frame(env, now);  // 1.0.1 (item 23)
        const EventFeelSeen es = take_event_feel();  // (every frame: what came while it was off is never felt later)
        const bool on = g_settings.haptic_events && g_settings.haptics && g_first_person;
        g_ev_runs += es.runs;
        g_ev_placed += es.blasts_placed;
        if (!on) g_ev_player.clear();
        if (g_phone_held) g_ev_player.stop_ring();  // his phone out: the ring is answered
        ThreatFeel side;
        if (on && es.blasts_placed > 0 && g_own_yaw_set && !g_cine_3d && !g_at_game_cam) {
            const WorldMap m = world_map(g_motion.own_yaw());
            ThreatAxes a;
            std::copy(m.f, m.f + 3, a.f);
            std::copy(m.r, m.r + 3, a.r);
            std::copy(m.u, m.u + 3, a.u);
            const Vec3 face = quest::rotate(g_frame_rel[0].orientation, Vec3{0, 0, -1});
            side = threat_feel(a, es.blast_way, face.x, face.z, 1.0f);
        }
        for (int i = 0; i < kEventFeelNames; i++) {
            if (es.seen[i] <= 0) continue;
            const EventFeelKind k = kEventFeel[i].kind;
            g_ev_seen[k] += es.seen[i];
            const float dist = k == kEvBlast && es.blasts_placed > 0 ? es.blast_dist : -1.0f;
            if (on && g_ev_player.start(k, g_phone_hand, &side, dist, now) == kEvStarted) {  // (the first one felt)
                g_menu.hint("hint_events_065", "Game events (VR options, Hands and haptics): a trill in the hand you take "
                            "your phone with is a pay phone ringing for you; a quick-time event, the alarm and blasts "
                            "near you are felt too.", now);
            }
        }
        EvClip due[kEvQueueMost];
        const int n = g_ev_player.due(now, due);
        for (int j = 0; j < n; j++) {
            const EventFeelGroup g = due[j].group;
            clip(due[j].hand, now, due[j].amp, due[j].hold, due[j].fade,
                 g == kEvGroupCombat ? kFeelCombat : g == kEvGroupSound ? kFeelSound : kFeelMenu);
            g_ev_felt++;
        }
    }
    // the city's people: a light tick as a raised hand greets someone, another as he greets back, a firm clap for a
    // high five; the first time people are near, how
    for (int h = 0; h < 2; h++) {
        if (cev.greeted[h]) clip(h, now, 0.22f, 0.02f, 0.04f, kFeelTouch);
        if (cev.answered[h]) clip(h, now, 0.30f, 0.03f, 0.06f, kFeelTouch);
        if (cev.high_five[h]) clip(h, now, 1.0f, 0.06f, 0.14f, kFeelTouch);
    }
    if (cev.nearby > 0 && !in_combat(now)) {
        g_menu.hint("hint_civ", "Raise an open hand to people in front of you and they greet you. When one waves, "
                                "touch their raised hand for a high five.", now);
    }
    // 0.6.1: the touch: the hand pushed into a surface (how far the touch keeps his hand out of it, this frame's
    // touch_adjust) felt steadily, stronger the further it goes in (the owner: "pushing into a wall vibrates harder");
    // eased a little (a push read a frame at a time is not smooth): on in 30 ms, off in 60
    for (int h = 0; h < 2; h++) {
        Floor& f = g_floor[h][0];
        float want = 0;
        if (play_3d && g_settings.hand_touch && g_frame_hands_valid && g_frame_hand[h].valid) {
            const float depth = quest::length(g_overlay.push_of(h));
            want = std::isfinite(depth) ? touch_strength(depth) : 0.0f;
        }
        f.kind = kFeelTouch;
        f.amp += (want - f.amp) * std::min(1.0f, dt / (want > f.amp ? 0.03f : 0.06f));
        if (!(f.amp > 0.005f)) f.amp = 0;
        if (f.amp > 0) {
            g_touch_n[h]++;
            g_touch_sum[h] += f.amp;
            g_touch_most[h] = std::max(g_touch_most[h], f.amp);
        }
    }
    people_told(env, now, dt);  // 1.0.1 (items 65, 73)
    clips_frame(now, fi.frame_seconds);  // last: a blow's clip over the touch and the web's pull in the same hand
    // the comfort: the vignette with the camera's speed and turn, the snap turn's blink
    {
        float target = 0;
        if (three_d && cam.valid) {
            float pos[3];
            for (int i = 0; i < 3; i++) {
                pos[i] = -(cam.view.at(0, i) * cam.view.at(0, 3) + cam.view.at(1, i) * cam.view.at(1, 3) +
                           cam.view.at(2, i) * cam.view.at(2, 3));
            }
            const float yaw = g_first_person ? g_motion.own_yaw() : (cam_y_known ? cam_y : g_cam_last_yaw);
            if (g_cam_motion_valid && g_settings.vignette) {
                float moved = 0;
                for (int i = 0; i < 3; i++) moved += (pos[i] - g_cam_last_pos[i]) * (pos[i] - g_cam_last_pos[i]);
                const float speed = std::sqrt(moved) / g_settings.world_scale / dt;
                const float turn = std::fabs(quest::wrap_angle(yaw - g_cam_last_yaw)) / dt;
                target = std::clamp(std::max((turn - 0.6f) / 1.8f, (speed - 6.0f) / 12.0f), 0.0f, 1.0f) *
                         g_settings.vignette_strength;
            }
            std::copy(pos, pos + 3, g_cam_last_pos);
            g_cam_last_yaw = yaw;
            g_cam_motion_valid = true;
        } else {
            g_cam_motion_valid = false;
        }
        g_vignette += (target - g_vignette) * std::min(1.0f, dt * (target > g_vignette ? 10.0f : 4.0f));
        if (g_settings.snap_blink && (mev.snap_turn || g_motion.turning())) g_blink = 1.0f;
        else g_blink = std::max(0.0f, g_blink - dt / 0.12f);
    }
    // the pictures to the headset
    mark("vr: the pictures to the headset");
    const int gw = glx::game_width(), gh = glx::game_height();
    glDisable(0x8DB9);  // GL_FRAMEBUFFER_SRGB_EXT: the game's picture is sRGB already
    while (glGetError() != GL_NO_ERROR) {
    }
    quest::PanelLayer panel;
    bool eyes_still = false;  // 1.0.1: the eyes' last pictures shown again (the paused world, vr/still_picture.h)
    bool eyes = false;
    OverlayFrame ov;
    for (int h = 0; h < 2; h++) ov.hand[h] = hand_input(fi, h);
    {
        // the hands are Spider-Man's own (0.5.0: the port draws none of its own)
        const glx::skin::Status ik = glx::skin::status();
        if (three_d && g_first_person) {
            g_ik_frames++;
            for (int h = 0; h < 2; h++) g_ik_posed_frames[h] += ik.posed[h] ? 1 : 0;
            g_ik_head_hidden += ik.head_hidden ? 1 : 0;
            if (ik.body) {
                g_ik_body_frames++;
                if (std::isfinite(ik.reach)) g_ik_reach = ik.reach;
                for (int h = 0; h < 2; h++) {
                    if (ik.settled[h] && std::isfinite(ik.wrist_bend[h])) {
                        g_ik_bend_n[h]++;
                        g_ik_bend_sum[h] += ik.wrist_bend[h];
                        g_ik_bend_most[h] = std::max(g_ik_bend_most[h], ik.wrist_bend[h]);
                    }
                }
                if (std::isfinite(ik.turned)) g_ik_turned_most = std::max(g_ik_turned_most, std::fabs(ik.turned));
                if (std::isfinite(ik.head_off)) g_ik_head_off_most = std::max(g_ik_head_off_most, ik.head_off);
            }
        }
        // 0.6.1: in the frames each arm is settled on its hand (no ease under way), his drawn wrist and hand's line
        // (skin_ik Status, the player's hand: a mirrored world's swap taken) against the target's
        if (three_d && g_first_person && g_last_targets.on && (ik.settled[0] || ik.settled[1])) {
            const float per_cm = g_last_targets.scale > 1e-3f ? g_last_targets.scale / 100.0f : 1.0f;
            for (int h = 0; h < 2; h++) {
                const glx::skin::Hand& th = g_last_targets.hand[h];
                g_hand_off[h].unset = ik.settled[h] && th.valid ? 0 : g_hand_off[h].unset + 1;  // 1.0.1 (item 88)
                if (!ik.settled[h] || !th.valid) continue;
                const float* w = ik.wrist[h];
                const float d[3] = {w[0] - th.wrist[0], w[1] - th.wrist[1], w[2] - th.wrist[2]};
                const double cm = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / per_cm;
                const float* line = ik.line[h];
                const float ll = std::sqrt(line[0] * line[0] + line[1] * line[1] + line[2] * line[2]);
                const float fl = std::sqrt(th.fingers[0] * th.fingers[0] + th.fingers[1] * th.fingers[1] +
                                           th.fingers[2] * th.fingers[2]);
                if (!std::isfinite(cm) || ll < 1e-4f || fl < 1e-4f) continue;
                const float c = (line[0] * th.fingers[0] + line[1] * th.fingers[1] + line[2] * th.fingers[2]) / (ll * fl);
                const double deg = std::acos(std::clamp(c, -1.0f, 1.0f)) * 57.2958;
                g_hand_off[h].cm = static_cast<float>(cm), g_hand_off[h].deg = static_cast<float>(deg);
                g_hand_err_sum[h] += cm;
                g_hand_err_most[h] = std::max(g_hand_err_most[h], cm);
                g_hand_turn_sum[h] += deg;
                g_hand_turn_most[h] = std::max(g_hand_turn_most[h], deg);
                g_hand_err_n[h]++;
            }
        }
        if (three_d && g_first_person && !selfie_frame) meter_body(fi, ik, dt);  // (g_selfie_now is cleared by now)
        else g_meter.gap();
        static bool s_told = false;
        if (!s_told && three_d && g_first_person && (ik.posed[0] || ik.posed[1])) {
            s_told = true;
            LOGI("vr: Spider-Man's own arms follow the hands");
        }
    }
    ov.touch = g_settings.hand_touch && play_3d;
    if (ov.touch) ov.body_count = overlay_body(ov.body, kBodyCapsuleMax);
    if (ov.touch) ov.world = overlay_world();
    const bool webs_drawn = three_d && g_first_person && g_frame_owned && !g_at_game_cam && g_settings.eye_test != 4;
    const bool cable_out = g_grapple && !g_first_person && three_d && play_3d && !menus && !selfie_frame;  // 1.0.1 (item 104: his cable is the port's there too)
    const WorldFromRoom cable_world = cable_out ? pistol_world(fi, cam) : WorldFromRoom{};
    engine_camera_hide_web_lines((webs_drawn || (cable_out && cable_world.valid)) && play_3d);  // 0.6.5: one web, the port's (the game's line runs unseen)
    ov.silk_rgb = guest::silk_rgb();
    {  // 0.6.11 (v68): until the game tells the suit's web this run (its first web), the last run's colour, never a white flash
        WebColourHold::Event ev;
        WornSuitWeb worn;  // 1.0.0 (session 75b): the suit worn's web read ahead, as Revived will pick it (vr/web_colour.h)
        worn.ok = guest::worn_suit_web(&worn.id, &worn.rgb);
        g_fight_suit_known = worn.ok, g_fight_suit_web = worn.rgb;  // 1.0.1 (item 83)
        ov.silk_rgb = g_web_colour.step(guest::silk_known(), ov.silk_rgb, g_settings.data_folder, &ev, &worn);
        if (g_web_colour.worn_new) {
            LOGI("vr: 1.0.0 the suit's web colour #%06x from the suit worn (0x%x), before the game tells it", ov.silk_rgb,
                 worn.id);
        }
        if (ev == WebColourHold::Event::kHeld) {
            LOGI("vr: 0.6.11 the suit's web colour: the last run's (#%06x) until the game tells this run's at its first web",
                 ov.silk_rgb);
        } else if (ev == WebColourHold::Event::kWritten || ev == WebColourHold::Event::kWriteFailed) {
            LOGI("vr: 0.6.11 the suit's web colour #%06x %s for the next run's first web", ov.silk_rgb,
                 ev == WebColourHold::Event::kWritten ? "kept" : "could NOT be kept (vr_web_colour.txt)");
        }
    }
    {  // 1.0.1 (item 87): the character's own webs (Venom's black), or the colour he picked; Spider-Man himself: his suit's, as above
        const chars::Character* who = chars::drawn();
        const bool other = who != nullptr && !who->himself();
        const SilkLook silk = silk_look(ov.silk_rgb, other, other ? who->web : 0xffffffu, g_settings.web_tint);
        ov.silk_rgb = silk.rgb, ov.silk_sheen = silk.sheen;
        g_silk_now = silk.rgb;  // (the web wings: vr/glide_play.inl)
        {  // ... and in the webs the game itself draws (gl/web_paint.h), whenever they are not simply his suit's
            glx::webs::Paint paint;
            paint.on = g_settings.web_paint && (other || g_settings.web_tint > 0);
            paint.rgb = silk.rgb, paint.sheen = silk.sheen;
            if (g_fight_suit_known) paint.suit = g_fight_suit_web == 0x161640u ? glx::webs::kSymbiote : g_fight_suit_web == 0xff0000u ? glx::webs::kScarlet : 0u;
            paint.flew = now - g_web_flew_at < 1.5;
            glx::set_web_paint(paint);
        }
        static unsigned s_told = 0xff000000u;  // (no colour)
        if (silk.rgb != s_told) {
            s_told = silk.rgb;
            LOGI("vr: 1.0.1 his webs are #%06x (%s%s), shine %.2f", silk.rgb,
                 g_settings.web_tint > 0 ? "his own choice" : other ? "the character's: " : "his suit's",
                 g_settings.web_tint == 0 && other ? who->key.c_str() : "", silk.sheen);
        }
    }
    web_strands(ov.web, webs_drawn, now, cable_out ? &cable_world : nullptr);
    combat51_marks(ov, fi, webs_drawn && play_3d, now);  // 1.0.1 (item 51): the prompts on the enemies
    fight_arm_marks(ov, fi, webs_drawn && play_3d && !selfie_frame, now, dt);  // 1.0.1 (item 99): what his own arms show
    if (webs_drawn) phys_web_strands(ov, now, dt);  // 0.6.4: his own webs over the game's lines
    if (g_grapple) grapple_frame(env, ov, fi, cam, webs_drawn ? overlay_world() : cable_world, play_3d && !menus && !selfie_frame && (webs_drawn || cable_out), now, dt);  // 1.0.1 (item 104)
    people_draw(ov, fi, seen, play_3d && !selfie_frame && (webs_drawn || !g_first_person), now);  // 1.0.1 (items 65, 73)
    powers_lines(env, ov, fi, seen, play_3d && !selfie_frame && (webs_drawn || !g_first_person), now);  // 1.0.1 (item 79)
    ov.vignette = three_d ? g_vignette : 0.0f;
    ov.blink = three_d ? g_blink : 0.0f;
    if (three_d && g_eyes_frustum.ok) {  // 0.6.6: the vignette's ring as wide as 0.6.4's picture, the same in both eyes
        const glx::EyesFrustum ring = glx::eyes_frustum(g_eye_corners, 10.0f, 10.0f);
        if (ring.ok) ov.vignette_reach[0] = ring.tan_h, ov.vignette_reach[1] = ring.tan_v;
    }
    if (three_d && !selfie_frame && (res.drew || !g_drawn_valid)) eyes_drawn_views(fi, seen);  // (0.6.4: before the webs and the touch)
    if (three_d && !selfie_frame && res.drew) eyes_count(res);
    // 0.6.6: the camera the depth copies are of: this frame's (`seen`; a frame the game drew nothing, or the phone's lens:
    // the last one's, as the copies are). `cam` is from before the step: its near plane is last frame's (4, 8 or 12 cm as
    // he climbs, runs or flies), and for the frame it changed in, everything was read up to three times too far or too near.
    if (three_d && seen.valid && g_projy_known) {  // (the flip below is not a guess)
        ov.depth.valid = true;
        ov.depth.flip_y = g_proj_y < 0;
        ov.depth.flip_x = -seen.forward * g_proj_y < 0;
        ov.depth.eye = g_drawn_valid ? g_drawn_pose[0] : fi.eye[0];  // (0.6.4: the left picture's own view)
        std::copy(g_drawn_valid ? g_drawn_fov[0] : fi.fov[0], (g_drawn_valid ? g_drawn_fov[0] : fi.fov[0]) + 4,
                  ov.depth.fov);
        ov.depth.p22 = seen.projection.at(2, 2);
        ov.depth.p23 = seen.projection.at(2, 3);
        ov.depth.p32 = seen.projection.at(3, 2);
        ov.depth.p33 = seen.projection.at(3, 3);
        ov.depth.forward = seen.forward;
        ov.depth.scale = g_settings.world_scale;
        ov.depth.depth_texture = glx::target_depth(glx::kLeft);
        for (int e = 0; e < 2; e++) ov.eye_depth[e] = glx::target_depth(e == 0 ? glx::kLeft : glx::kRight);
    }
    if (play_3d && !selfie_frame && g_settings.hand_touch && fi.should_render) {  // (0.6.10 collide67: the proof in his log)
        const bool given = ov.depth.valid && ov.depth.depth_texture != 0;
        g_touch_depth_frames[0]++;
        g_touch_depth_frames[1] += given ? 1 : 0;
        g_touch_dry = given ? 0 : g_touch_dry + 1;
        if (!given) g_touch_dry_why = !ov.depth.valid ? "the camera not known then" : glx::depth_missing(glx::kLeft);
        if (g_touch_dry == 144 && now - g_touch_dry_told > 60.0) {
            g_touch_dry_told = now;
            LOGW("vr: the hands' touch has had no scene depth for 2 s of play (%s): the hands touch nothing and climbing "
                 "by hand finds no wall until it comes", g_touch_dry_why);
        }
    }
    quest::MinimapLayer minimap_layer;  // 0.6.1 the minimap on his wrist (not shown: none)
    if (fi.should_render) {
        if (three_d) {
            const OverlayTouch tch = g_overlay.prepare(ov, now);
            for (int h = 0; h < 2; h++) {
                if (tch.started[h]) clip(h, now, 0.22f, 0.02f, 0.03f, kFeelTouch);  // the tick as it meets one (next frame)
                if (tch.touching[h]) g_climb_touch_at[h] = now;  // 0.6.5: the touch's word that it is at a surface
            }
            unsigned eye_tex[2] = {0, 0};
            int eye_w[2] = {0, 0}, eye_h[2] = {0, 0};
            for (int e = 0; e < 2; e++) {
                int w = 0, h = 0;
                g_headset->target_size(e == 0 ? quest::kTargetLeftEye : quest::kTargetRightEye, w, h);
                const unsigned tex = g_headset->acquire(e == 0 ? quest::kTargetLeftEye : quest::kTargetRightEye);
                const int src = g_settings.eye_test == 1 ? 0 : g_settings.eye_test == 3 ? 1 : e;
                blit_eye(src, e, tex, w, h);
                eye_tex[e] = tex, eye_w[e] = w, eye_h[e] = h;
            }
            // 0.6.10 (vis67, vr/dark_cover.h): 3D begun after a frame of the calm place alone (the loading, a cutscene's wait):
            // its picture covered until a count says it is drawn (counted at once), never a black first frame
            const bool dark_allowed = g_settings.dark_stage && g_headset->backdrop_ready();
            if (!g_prev_3d) g_dark.opens();  // 0.6.11 (v68): a scene's opening: no picture of it shown yet
            if (dark_allowed && !g_prev_3d && g_prev_stage_only) {
                g_dark.assume(now);
                g_dark_from = g_frames;
                g_dots_next = now;
                // (0.6.10 rev67b: the calm place stays where the frame before showed it; assume() turns the cover on before
                // dark_was is read below, so the head's yaw would never be taken and an old turn would show: a jump round)
                g_dark_yaw = g_stage_yaw;
            }
            // 0.6.6: the eyes' pictures as the headset gets them, counted and watched (before the port draws on them)
            eyes_dots(eye_tex, eye_w, eye_h, res.drew && !selfie_frame ? static_cast<int>(res.corrected_draws) : -1, now);
            white_triangle(g_first_person && !g_cine_3d && res.drew && !selfie_frame, fi.head.orientation, now);  // 1.0.1
            const bool dark_was = g_dark.on;
            DarkCover::Event dark_stale = DarkCover::Event::kNone;
            const float dark_a = g_dark.step(dark_allowed, res.drew && !selfie_frame, now, dt, &dark_stale);
            if (g_dark.on && !dark_was) g_dark_yaw = quest::tracking_yaw(fi.head.orientation);
            if (dark_stale == DarkCover::Event::kStale && ++g_dark_lines <= 80) {
                LOGW("vr: the calm place under the eyes' pictures given back: no count of them for %.1f s (option dark_stage)",
                     DarkCover::kStale);
            }
            const bool mask_drawn = g_settings.immersive_mask && !g_dark.on && mask_draw_frame(fi, ov.touch || !play_3d ? ov.world : overlay_world(), ov.depth, ov.eye_depth, play_3d && !menus);
            ov.mask = mask_drawn ? mask_draw_eye : nullptr;  // 1.0.1 (item 57)
            props_begin();  // 1.0.1 (item 78): the port's own solid things
            const WorldFromRoom props_at = g_first_person ? overlay_world() : pistol_world(fi, cam);
            pistol_draw(fi, cam, props_at, play_3d && !menus && !selfie_frame, now);
            grapple_draw(props_at, play_3d && !menus && !selfie_frame, now);  // 1.0.1 (item 104)
            powers_draw(props_at, play_3d && !menus && !selfie_frame, now);  // 1.0.1 (item 79)
            mix_draw(props_at, play_3d && !menus && !selfie_frame, now);  // 1.0.1 (item 89b)
            mix_body_draw(props_at, play_3d && !menus && !selfie_frame, now);
            comic_draw(props_at, fi, play_3d && !menus, !selfie_frame, now);
            glider_fight_draw(fi, props_at, play_3d && !menus && !selfie_frame, now);  // 1.0.1 (item 80)
            speed_fx_draw(props_at, fi, play_3d && !menus && !selfie_frame, now);  // 1.0.1 (item 101)
            speed_punch_draw(env, props_at, fi, play_3d && !menus && !selfie_frame, now);  // 1.0.1 (items 101, 103)
            glx::light_tap(g_props.n > 0);
            const bool props_drawn = !g_dark.on && props_draw_frame(props_at, ov.depth, ov.eye_depth);
            ov.props = props_drawn ? props_draw_eye : nullptr;
            for (int e = 0; e < 2; e++) {  // (0.6.4: in its picture's view)
                g_overlay.draw_eye(ov, eye_tex[e], eye_w[e], eye_h[e], g_drawn_pose[e], g_drawn_fov[e], e);
            }
            g_overlay.probe(ov);
            // (0.6.2: behind every menu in play; 0.6.4: each frame once the phone asked for the game's menu, till it comes)
            // (0.6.10 vis67: never of a picture counted black or covered: the last good one stays)
            // (0.6.11 v68: nor of a film's cut to black, shown as it is)
            if (!g_dark.on && g_dark.black_run == 0 &&
                (!g_snap_valid || ++g_snap_tick % 8 == 0 || g_phone_state == kPhoneGame)) keep_snapshot(fi);
            // the eyes' pictures are from the views they were drawn with (a frame the game sent none: the last;
            // eyes_drawn_views above)
            g_headset->drawn_views(g_drawn_pose, g_drawn_fov);
            eyes = true;
            {  // 0.6.10 (vis67): the lens's view now past the picture given? (the worse eye, each side)
                EdgeShort worst;
                for (int e = 0; e < 2; e++) {
                    const EdgeShort es = edge_short(fi.eye[e].orientation, fi.fov[e], g_drawn_pose[e].orientation, g_drawn_fov[e]);
                    for (int k = 0; k < 4; k++) worst.side[k] = std::max(worst.side[k], es.side[k]);
                }
                g_edge.add(worst);
                // 1.0.1 (item 54): short at the tight margin (Edge margin Auto)? Three in a window: 6 degrees for the run
                bool short_now = false;
                for (int k = 0; k < 4; k++) short_now = short_now || worst.side[k] > EdgeCount::kSlack;
                const bool at_tight = g_spare.across < glx::kSpareStill - 0.01f;
                if (short_now && at_tight) g_pic_short_tight++;
                if (g_margin_guard.frame(at_tight, short_now)) {
                    LOGW("vr: 1.0.1 picture edge: the lens saw past the picture at 4.5 degrees in %ld frames these 10 s: "
                         "Edge margin Auto back to 6 degrees for this run (1.0.0's; choose Auto again to try again)",
                         g_margin_guard.short_tight);
                    g_menu.hint("hint_edge_margin_101", "An edge of the picture came in late: Edge margin now stays at 6 "
                                "degrees for this run (Performance > Edge margin).", now_seconds());
                }
            }
            if (phone_live && g_phone_held) {
                // 0.6.4: the phone in his hand, seen from the views the eyes' pictures are from; in first person hidden
                // where his own fingers (the game's drawing, by the eye's depth) are nearer
                if (g_phone_camera && !g_phone_selfie) {
                    // 0.6.5 the back lens: the part of the left eye's picture the phone's back points at (9:16, upright,
                    // of that eye's own columns), every other frame; the shutter's photo of it at once
                    const int sw = glx::target_width(glx::kLeft);
                    int x0 = g_drawn_dots[0][0], x1 = g_drawn_dots[0][1];
                    if (x1 <= x0 || x1 > sw || x0 < 0) x0 = 0, x1 = sw;
                    const PhoneCrop crop = phone_camera_crop(
                        g_drawn_pose[0], g_drawn_fov[0], x0, x1, glx::target_height(glx::kLeft),
                        quest::rotate(phone_at.orientation, Vec3{0, 0, -1}), static_cast<float>(std::max(1, g_phone_zoom)));
                    if (g_frames % 2 == 0 || g_phone_shot) g_phone_gl.set_camera(glx::target_framebuffer(glx::kLeft), crop);
                    if (g_phone_shot && crop.valid) phone_photo(env, glx::target_framebuffer(glx::kLeft), crop, false);
                    g_phone_shot = false;
                }
                selfie_schedule(fi, phone_at, phone_spec_here, now);  // (the selfie lens: a frame of its own next)
                if (g_phone_upload && !g_phone_java.empty()) {
                    g_phone_gl.set_screen(g_phone_java.data(), kPhonePicW, kPhonePicH);
                    g_phone_upload = false;
                }
                PhoneRenderer::Draw pd;
                pd.pose = phone_at;
                pd.spec = phone_spec_here;
                pd.screen = 1;
                pd.camera = g_phone_camera;
                phone_map_draw(env, pd, now);  // 1.0.1 (item 23)
                pd.mirror = g_phone_selfie;  // (a selfie shown as in a mirror, as a phone shows it; its photo is not)
                pd.glow = g_phone_state == kPhoneLocked ? 0.8f : 1.0f;
                pd.hide = g_first_person && !g_at_game_cam && ov.depth.valid && (g_settings.eye_test == 0 || g_settings.eye_test == 5);
                pd.rows[0] = ov.depth.p22, pd.rows[1] = ov.depth.p23, pd.rows[2] = ov.depth.p32, pd.rows[3] = ov.depth.p33;
                pd.forward = ov.depth.forward;
                pd.scale = ov.depth.scale;
                pd.flip_x = ov.depth.flip_x;
                pd.flip_y = ov.depth.flip_y;
                int drawn = 0;
                for (int e = 0; e < 2; e++) {
                    int w = 0, h = 0;
                    const quest::Target t = e == 0 ? quest::kTargetLeftEye : quest::kTargetRightEye;
                    g_headset->target_size(t, w, h);
                    pd.depth = ov.eye_depth[e];
                    pd.eye = e;
                    pd.ask = g_frames % 24 == 0;  // 0.6.10: is his hand before it? (counted for the log)
                    if (pd.hide && pd.depth == 0) g_phone_no_depth++;
                    drawn += g_phone_gl.draw_eye(pd, g_headset->acquire(t), w, h, g_drawn_pose[e], g_drawn_fov[e]) ? 1 : 0;
                }
                g_phone_live_frames += drawn == 2 ? 1 : 0;
            }
            // 0.6.10 (vis67, vr/dark_cover_gl.h): the picture weighted over the calm place (rgb and alpha times dark_a), the
            // calm place under it, the eyes' layer laid over it by its alpha; the smoother motion off meanwhile (a black or
            // fading picture: nothing to move)
            if (g_dark.on) {
                int passed = 0;
                for (int e = 0; e < 2; e++) passed += g_dark_gl.pass(eye_tex[e], eye_w[e], eye_h[e], dark_a) ? 1 : 0;
                static bool s_dark_told = false;
                if (!s_dark_told) {
                    s_dark_told = true;
                    LOGI("vr: the calm place under the eyes' pictures (option dark_stage): %s, %d of 2 eyes weighted",
                         g_dark_gl.failed ? "its program not built: the pictures' coverage alone set (a drawn picture adds its "
                                            "light over the calm place while it fades)"
                                          : "the pictures cross-faded (colour and coverage)", passed);
                }
                quest::BackdropLayer bd;
                bd.shown = true;
                bd.yaw = g_dark_yaw;
                g_headset->show_backdrop(bd, passed == 2);
            }
            // smoother motion: both eyes' motion and depth from this frame's camera and the last
            if (g_warp_on && !g_dark.on) {
                const unsigned depth[2] = {glx::target_depth(glx::kLeft), glx::target_depth(glx::kRight)};
                crash::set_phase("vr: smoother motion's images");
                // 0.6.8 his webs in the motion too (space_warp.h WarpWebs): the strands the overlay drew above, from the
                // eyes it drew them from, hidden by its depth rows
                WarpWebs webs;
                webs.valid = g_drawn_valid;
                webs.drawn = g_overlay.draws_webs();
                webs.mask = mask_drawn && g_mask_now.worn ? mask_draw_motion : nullptr;  // 1.0.1 (item 57)
                webs.props = props_drawn ? props_draw_motion : nullptr;  // 1.0.1 (item 78)
                static const OverlayFrame* s_marks = nullptr;  // 1.0.1 (item 59 B; used inside g_warp.frame below only)
                s_marks = &ov;
                if (g_drawn_valid && g_overlay.draws_marks()) {
                    webs.marks = [](int w, int h, int e) {
                        g_overlay.draw_marks_motion(*s_marks, w, h, g_drawn_pose[e], g_drawn_fov[e], e);
                    };
                }
                for (int k = 0; k < 2; k++) {
                    webs.web[k] = ov.web[k];
                    webs.eye[k] = g_drawn_pose[k];
                    std::copy(g_drawn_fov[k], g_drawn_fov[k] + 4, webs.fov[k]);
                }
                webs.depth.valid = ov.depth.valid;
                webs.depth.p22 = ov.depth.p22, webs.depth.p23 = ov.depth.p23;
                webs.depth.p32 = ov.depth.p32, webs.depth.p33 = ov.depth.p33;
                webs.depth.forward = ov.depth.forward;
                webs.depth.scale = ov.depth.scale;
                webs.depth.flip_x = ov.depth.flip_x;
                webs.depth.flip_y = ov.depth.flip_y;
                // 0.6.9 (warpobj): the game's draws of cars and people this frame (gl_layer object_frame); the option off:
                // none (0.6.8's way)
                const ObjFrame objs = glx::object_frame();
                g_warp.set_edges(g_settings.warp_edges);  // 1.0.1 (item 107)
                g_warp.frame(*g_headset, warp_view(glx::camera()), warp_body(), depth, res.drew, &webs,
                             g_settings.warp_objects ? &objs : nullptr);
            } else {
                g_warp.none();
            }
            props_end(props_drawn);
            // the HUD: it follows the gaze lazily even while empty (so it is where expected when the game draws on it
            // again); a game step with nothing on it for 10 drawn frames hides it (no copy, no layer to compose)
            const Pose hp = g_hud_last;
            if (res.drew) g_hud_empty_frames = res.ui_draws > 0 ? 0 : g_hud_empty_frames + 1;
            // 1.0.1 (item 59 D, vr/load_card.h): while the first 3D pictures after a loading are covered, its last picture on its
            // card under them (they fade in over it), not the HUD over the calm place (the HUD comes with the picture)
            const bool load_was = g_load_card.on;
            if (g_load_card.in_3d(g_dark.on, game_card_up(asks_now) || asks_now.dialog, now)) {
                g_load_frames[2]++;
                g_load_panel.under_eyes = true;
                panel = g_load_panel;
            } else if (load_was) {
                load_card_told("3D", now);
            }
            if (!g_load_card.on && g_hud_empty_frames < 10) {
                int pw = 0, ph = 0;
                g_headset->target_size(quest::kTargetPanel, pw, ph);
                const unsigned panel_tex = g_headset->acquire(quest::kTargetPanel);
                blit_to(glx::target_framebuffer(glx::kHud), gw, gh, panel_tex, pw, ph);
                minimap_draw(panel_tex, pw, ph, minimap_layer);  // 0.6.1 the disc faded; the wrist's picture
                panel.visible = true;
                panel.blend = true;
                panel.pose = hp;
                panel.width = g_hud_last_w;
                panel.height = g_hud_last_h;
            }
        } else {
            // 0.6.9 (menus G, xr/stage.h): the calm place all round the game's 2D (never black: the headset draws it at the
            // display's rate, a stall of the game's step included), its front where the screen is
            const bool stage = g_settings.menu_room && g_headset->backdrop_ready();
            int faded = 0;
            if ((phone || play_menu) && g_snap_valid) {
                // the world as it was when the phone came out or the menu came up, dimmed behind it (still in the room)
                OverlayFrame dim;
                dim.touch = false;
                dim.blink = 0.45f;
                // 0.6.4: under the phone the world is turned into this frame's views (as the headset would turn it), so the
                // phone's body drawn on it is where his hand is, the menu's own layer on its glass
                Pose views[2];
                float view_fov[2][4];
                int bodies = 0;
                // 1.0.1 (item 41): the paused world drawn once, then that very image shown on (not under the phone: it moves)
                int still_w = 0, still_h = 0, still_drawn = 0;
                g_headset->target_size(quest::kTargetLeftEye, still_w, still_h);
                eyes_still = !phone && g_headset->eyes_handed_over() && g_still.keep(g_frames, g_snap_serial, still_w, still_h, stage);
                if (eyes_still) {
                    faded = stage ? 2 : 0;
                    if (++g_still_kept == 1) {
                        LOGI("vr: 1.0.1 the paused world: one still picture, drawn once and kept by the headset (%dx%d each eye)",
                             still_w, still_h);
                    }
                }
                for (int e = 0; e < 2 && !eyes_still; e++) {
                    int w = 0, h = 0;
                    g_headset->target_size(e == 0 ? quest::kTargetLeftEye : quest::kTargetRightEye, w, h);
                    const unsigned tex = g_headset->acquire(e == 0 ? quest::kTargetLeftEye : quest::kTargetRightEye);
                    const bool turned = phone && phone_body &&
                                        g_phone_gl.draw_world(g_snap_tex[e], g_snap_pose[e], g_snap_fov[e], tex, w, h,
                                                              fi.eye[e], fi.fov[e]);
                    if (!turned) blit_to(g_snap_fbo[e], g_snap_w, g_snap_h, tex, w, h);
                    still_drawn += tex != 0 ? 1 : 0;
                    views[e] = turned ? fi.eye[e] : g_snap_pose[e];
                    std::copy(turned ? fi.fov[e] : g_snap_fov[e], (turned ? fi.fov[e] : g_snap_fov[e]) + 4, view_fov[e]);
                    g_overlay.draw_eye(dim, tex, w, h, views[e], view_fov[e]);
                    // 0.6.9 (menus G): the snapshot (drawn from its own views) ends in the backdrop at its edges
                    if (!turned && stage && snapshot_fade_pass(tex, w, h)) faded++;
                    if (turned) {
                        if (e == 0 && g_phone_upload && !g_phone_java.empty()) {
                            g_phone_gl.set_screen(g_phone_java.data(), kPhonePicW, kPhonePicH);
                            g_phone_upload = false;
                        }
                        PhoneRenderer::Draw pd;
                        pd.pose = phone_at;
                        pd.spec = phone_spec_here;
                        // (0.6.5: its glass the card under the game's menu, which stands over it as the panel's layer)
                        pd.screen = phone_screen_works() ? 1 : 0;
                        bodies += g_phone_gl.draw_eye(pd, tex, w, h, views[e], view_fov[e]) ? 1 : 0;
                    }
                }
                g_phone_menu_frames += bodies == 2 ? 1 : 0;
                if (!eyes_still) g_headset->drawn_views(views, view_fov);
                if (!eyes_still && !phone) g_still.drawn(g_frames, g_snap_serial, still_w, still_h, stage, still_drawn == 2 && (!stage || faded == 2));
                eyes = true;
            } else if (!phone && !play_menu) {
                g_snap_valid = false;
            }
            if (g_settings.menu_room) {
                quest::BackdropLayer bd;
                bd.shown = true;
                bd.yaw = quest::tracking_yaw(screen.orientation);
                g_stage_yaw = bd.yaw;  // (0.6.10 rev67b: where the cover assumed as 3D begins keeps it)
                g_headset->show_backdrop(bd, faded == 2);  // (asked even before it is ready: its faces are made then)
                if (stage) g_stage_frames++;
                if (faded == 2) g_stage_snap++;
            }
            // 0.6.10: no old view of the game's on the card as its menu goes (kept: the last picture of the menu; hidden: the
            // world behind it or the backdrop stays, else kept: never black)
            const bool card_hide = card == kCardHide && (eyes || stage) && !load_hold;
            const bool card_keep = load_hold || (!card_hide && card != kCardShow);
            if (card == kCardShow && !load_hold) {
                int pw = 0, ph = 0;
                g_headset->target_size(quest::kTargetPanel, pw, ph);
                blit_to(glx::target_framebuffer(glx::kLeft), gw, gh, g_headset->acquire(quest::kTargetPanel), pw, ph);
            }
            panel.keep = card_keep;
            panel.visible = !cine.black && !cine_wait && !card_hide && (g_first_place.done || !fi.should_render || !fi.views_valid);  // (0.6.2: black while a cutscene waits to go round him)
            if (card_hide || load_hold) layers = quest::PointerLayers{};  // (no beam to a card that is gone, or to a loading's)
            if (card_hide) g_card_hidden++;
            if (card_keep) g_card_kept++;
            if (card == kCardHide && ++g_card_lines <= 40) {
                LOGI("vr: the game's menu goes (its interface drew %d things a frame at most, %d now): its card %s, the game's own "
                     "view not shown on it; so far %ld hidden, %ld kept at the menu's last picture", g_menu_card.most(),
                     res.flat_ui_draws, card_hide ? "gone" : "kept at its last picture", g_card_hidden, g_card_kept);
            }
            if (phone && phone_body) {
                // 0.6.4: the menu's layer, not seen through its back (0.6.5: over the phone, phone_game_pose)
                const Vec3 n = quest::rotate(phone_menu_at.orientation, Vec3{0, 0, 1});
                if (dot(n, fi.head.position - phone_menu_at.position) <= 0.0f) panel.visible = false;
            } else if (phone) {
                g_phone_flat_frames++;
            }
            if (cine.screen && !g_skip_lit) skip_button_lit(now);  // 1.0.0 (hud74)
            panel.blend = false;
            panel.pose = screen;
            panel.width = screen_w;
            panel.height = screen_h;
            panel.curve = g_curve_now.on ? g_curve_now.radius : 0.0f;  // 0.6.9 (menus G): as the pointer meets it
            if (g_curve_now.on && panel.visible) g_stage_curved++;
            if (load_hold) {  // 1.0.1 (item 59 D): where the loading's card was; from the phone: before him, the menus' size
                static double s_phone_load = -100;  // 1.0.3: placed once as the loading begins, not on every frame
                const bool placed = now - s_phone_load < 0.5;
                if (menus && phone) s_phone_load = now;
                if (menus && phone && !placed) {
                    const Quat q = quest::yaw_quat(quest::tracking_yaw(fi.head.orientation));
                    g_load_panel.pose = Pose{fi.head.position + quest::rotate(q, Vec3{0, -0.05f, -g_settings.screen_distance}), q};
                    g_load_panel.width = g_settings.screen_width;
                    g_load_panel.height = g_settings.screen_width * screen_h / std::max(1e-3f, screen_w);
                    g_load_panel.curve = g_settings.screen_curve && g_headset->curves_screen() ? g_settings.screen_distance : 0.0f;
                }
                panel = g_load_panel;
            } else if (menus) {
                g_load_panel = panel;
                g_load_panel.keep = g_load_panel.visible = true;
            }
        }
    }
    g_headset->show_minimap(minimap_layer);
    // 1.0.1 (item 5): no ray or dot before the calm place alone (a wait, a black picture): nothing there to point at
    if (!g_opts_shown && !phone && !g_skip_lit && (three_d ? g_dark.on : !panel.visible)) layers = quest::PointerLayers{};
    g_headset->show_pointer(layers);
    fight_lines_told(ov, layers, webs_drawn, three_d && !g_opts_shown && !phone && !phone_live, play_3d && (in_combat(now) || player_fighting()), now);
    g_menu.show(*g_headset, now, env);
    // Show performance (option, off by default): twice a second
    {
        static double s_at = -1;
        static long s_frames = 0, s_missed = 0;
        static bool s_shown = false;
        if (g_settings.show_perf) {
            if (s_at < 0) {
                s_at = now;
                s_frames = g_frames;
                s_missed = g_headset->displays_missed();
            } else if (now - s_at >= 0.5) {
                const double fps = static_cast<double>(g_frames - s_frames) / (now - s_at);
                const long missed = g_headset->displays_missed() - s_missed;
                char line[128];
                std::snprintf(line, sizeof line, "%.0f FPS %.0f HZ %.1f MS MISS %ld FOV %d %s", fps,
                              static_cast<double>(g_headset->display_refresh()),
                              g_headset->last_work_seconds() * 1000.0, missed, three_d ? g_fov_level : 0,
                              three_d ? (g_cine_3d ? "CINE" : g_first_person ? "FIRST" : "THIRD") : "SCREEN");
                g_headset->show_performance(line);
                s_shown = true;
                s_at = now;
                s_frames = g_frames;
                s_missed = g_headset->displays_missed();
            }
        } else if (s_shown) {
            g_headset->show_performance(nullptr);
            s_shown = false;
            s_at = -1;
        }
    }
    if (!eyes) g_warp.none();
    // the profiler (option, 0.6.11: off by default, it costs ~3% of the game's CPU): the game's thread sampled for its first
    // five minutes of 3D play once it is on; turned off, the timer stops at once (what it gathered so far reported)
    if (!g_settings.profile && g_profile_since >= 0) {
        if (profile::running()) profile::report(static_cast<int>(g_profile_frames));
        profile::stop();
        g_profile_since = -1;
        g_profile_frames = 0;
        LOGI("profile: sampling off (Performance > Frame time in the log)");
    }
    if (g_settings.profile && three_d && g_profile_since < 0) {
        g_profile_since = now;
        profile::start();
    }
    if (profile::running()) {
        if (three_d) g_profile_frames++;
        if (now - g_profile_since > 300.0) {
            profile::report(static_cast<int>(g_profile_frames));
            profile::stop();
            LOGI("profile: stopped after five minutes of play");
        }
    }
    mark("vr: the frame to the headset (OpenXR)");
    const double t_fin0 = now_seconds();
    g_headset->finish_frame(eyes, eyes_still, panel);
    g_eyes_last = eyes && three_d;
    if (fi.should_render) {  // 0.6.10 (vis67): what this frame showed, for the next one's calm place (vr/dark_cover.h)
        g_prev_3d = three_d && eyes;
        g_prev_stage_only = !eyes && g_settings.menu_room && g_headset->backdrop_ready();
        // 1.0.1 (item 59 D): a loading over the paused world's picture too: the first 3D picture is covered (0.3 s of black before)
        if (g_load_card.on && !three_d) g_prev_stage_only = g_settings.menu_room && g_headset->backdrop_ready();
    }
    if (!three_d || !fi.should_render) g_dark.step(false, false, now, 0.0f);  // (out of 3D: never left on)
    g_t_finish += (now_seconds() - t_fin0) * 1000.0;
    mark("gl: the game's state back");
    glx::restore_game_state();
    mark("the game's frame done");
    if (now - g_last_stats > 10.0) {
        g_last_stats = now;
        // the game camera's own field of view (its projection: what it draws and culls), for "Drawn around you"
        float cam_h = 0, cam_v = 0;
        if (cam.valid && std::fabs(cam.projection.at(0, 0)) > 1e-6f && std::fabs(cam.projection.at(1, 1)) > 1e-6f) {
            cam_h = 2.0f * std::atan(1.0f / std::fabs(cam.projection.at(0, 0))) * 180.0f / quest::kPi;
            cam_v = 2.0f * std::atan(1.0f / std::fabs(cam.projection.at(1, 1))) * 180.0f / quest::kPi;
        }
        LOGI("vr: frame %ld: %s%s, %d commands, %d camera draws, %d HUD draws, right eye %s (%d draws shared), camera %s "
             "(its FOV %.0f x %.0f deg), foveation %d, head %s", g_frames,
             three_d ? "3D" : (phone ? "phone" : menus ? "menus" : cine.screen ? "a cutscene's screen" : "big screen"),
             g_cine_3d ? " (a cutscene around him)" : g_first_person ? " (first person)" : "",
             res.commands, res.corrected_draws, res.ui_draws, res.replayed ? "drawn" : "not drawn", res.shared_draws,
             cam.valid ? "seen" : "not seen", cam_h, cam_v, three_d ? g_fov_level : 0,
             player_head_seen() ? "found" : "not found yet");
        eyes_report();
        {  // 0.6.10 (vis67, gl/his_shadow.h): his shadow whole? (render64: 0.6.9's vanishing body left the torso out of it)
            const glx::HisShadow hs = glx::his_shadow_take();
            if (hs.frames > 0) {
                LOGI("vr: his shadow these 10 s (option body_always %s, shadows %d): in %ld frames his body was drawn for the "
                     "eyes (%d..%d pieces of him), the light's pass had %d pieces of him at most, %d at least; %ld frames with "
                     "fewer, %ld with none%s", g_settings.body_always ? "on" : "off", g_settings.shadows, hs.frames,
                     hs.eyes_min, hs.eyes_most, hs.light_most, hs.light_least, hs.fewer, hs.none,
                     hs.light_most == 0 ? ": no shadow of his drawn (the game's shadows off, or none of him cast)"
                     : hs.fewer == 0 ? ": his shadow whole in every frame"
                     : g_settings.shadows == 2 ? ": none of him in some frames (0.6.11: Shadows \"Off while swinging\": the "
                                                 "game drops every shadow while he swings)"
                                               : ": SOME OF HIM LEFT OUT OF HIS SHADOW");
            }
        }
        if (g_edge.frames > 0) {  // 0.6.10 (vis67, vr/view_edge.h): the owner's point 7, a black edge or not
            LOGI("vr: the view past the eyes' pictures these 10 s: %ld of %ld 3D frames the lens saw past the picture given "
                 "(black there): left %ld (the most %.1f deg), right %ld (%.1f), top %ld (%.1f), bottom %ld (%.1f); the "
                 "pictures drawn %.1f deg to spare across, %.1f down%s", g_edge.short_frames, g_edge.frames,
                 g_edge.side_frames[0], g_edge.side_most[0], g_edge.side_frames[1], g_edge.side_most[1], g_edge.side_frames[2],
                 g_edge.side_most[2], g_edge.side_frames[3], g_edge.side_most[3], g_spare.across, g_spare.down,
                 g_edge.short_frames == 0 ? ": never short" : "");
            // 1.0.1 (item 54, vr/picture_log.h): the same with the edge margin in use, for the A/B
            LOGI("vr: %s", picture_edge_line(g_edge.short_frames, g_edge.frames, g_pic_short_tight, g_spare.across,
                                             g_settings.edge_margin == 1, g_margin_guard.held).c_str());
            g_pic_short_tight = 0;
            g_margin_guard.window();
            g_edge.told();
        }
        if (g_spare_frames > 0) {  // 1.0.1 (the owner: the picture blurs when the head moves)
            LOGI("vr: 1.0.1 sharp while the head turns (option turn_sharp %s): %ld of %ld 3D frames these 10 s drawn wide, "
                 "softer (%s); the headset's sharpening %s", g_settings.turn_sharp ? "on" : "off: 1.0.0's way", g_spare_wide,
                 g_spare_frames, g_settings.turn_sharp ? "only a whip of the head past 130 degrees a second"
                                                       : "every turn past 25 degrees a second and 0.7 s after it",
                 g_settings.sharpen == 0 ? "off" : g_settings.layer_filter ? "only when the headset picks it" : "in every frame");
            g_spare_frames = g_spare_wide = 0;
        }
        log_picture_now("these 10 s");  // 0.6.8 (perf44)
        log_multiview_now("these 10 s");  // 0.6.9 (multiview R2)
        {  // 1.0.1 (perf87, item 59): the graphics calls not sent
            const glx::LeanStatus l = glx::lean_status();
            const double f = l.frames > 0 ? static_cast<double>(l.frames) : 1.0;
            LOGI("1.0.1 fewer graphics calls (option lean_gl %s) over 10 s, a 3D frame of %ld: %.0f commands recorded, the right eye's "
                 "replay sent %.0f of them and took %.2f ms; live: %.0f uniform calls kept from the game's programs (%.0f sent to them "
                 "after all), %.0f program switches and %.0f colour masks left out", l.option ? "On" : "Off", l.frames,
                 static_cast<double>(l.cmds) / f, static_cast<double>(l.cmds_sent) / f, l.replay_ms / f, static_cast<double>(l.kept) / f,
                 static_cast<double>(l.sent_later) / f, static_cast<double>(l.binds) / f, static_cast<double>(l.masks) / f);
        }
        // 0.6.9 (menus G): the game's 2D in its place (the backdrop's cube layer, the curved screen, the pause snapshot faded)
        if (g_stage_frames > 0 || g_stage_curved > 0 || !three_d) {
            LOGI("vr: the menus' stage these 10 s: the backdrop round the screen in %ld frames (option %s, %s), the screen curved "
                 "in %ld (option %s, %s), the pause's world faded into it in %ld", g_stage_frames,
                 g_settings.menu_room ? "on" : "off", g_headset->backdrop_ready() ? "ready" : "not made (black round it, 0.6.8's)",
                 g_stage_curved, g_settings.screen_curve ? "on" : "off",
                 g_headset->curves_screen() ? "cylinder layers" : "no cylinder layers: flat", g_stage_snap);
            g_stage_frames = g_stage_curved = g_stage_snap = 0;
        }
        // 0.6.10 (vis67): the calm place under the game's black pictures (vr/dark_cover.h, option dark_stage)
        if (g_dark.frames > 0 || g_dark.covers > 0 || g_dark.assumes > 0 || g_dark.stales > 0 || g_dark.cuts > 0) {
            LOGI("vr: the game's black pictures these 10 s (option dark_stage %s): the calm place behind them %ld times counted "
                 "black, %ld as 3D began after it, on in %ld frames (the longest %.1f s), %ld given back for want of counts; "
                 "0.6.11 %ld cuts to black after a picture left as the film's own (under %.2f s); "
                 "%s", g_settings.dark_stage ? "on" : "off", g_dark.covers, g_dark.assumes, g_dark.frames, g_dark.longest,
                 g_dark.stales, g_dark.cuts, static_cast<double>(DarkCover::kFilm), g_dark.on ? "on now" : "off now");
            g_dark.told();
        }
        g_long_steps.tell();  // 1.0.1 (item 59, perf87)
        if (const glx::PassesSeen p = glx::passes_seen(); p.passes > 0) {
            LOGI("1.0.1 the frame's passes (one 3D frame of these 10 s, the left eye's way or both eyes' at once): %d; the tiles read in %.0f MB of colour "
                 "and %.0f of depth, wrote out %.0f and %.0f; depth written out and never looked at again: %d times, %.0f MB: framebuffer %s; "
                 "each: %s", p.passes, p.colour_in, p.depth_in, p.colour_out, p.depth_out, p.idle, p.idle_mb,
                 p.idle_text.empty() ? "none" : p.idle_text.c_str(), p.text.c_str());
        }
        ui_search_report(g_settings.game_code_fast, g_t_frames);  // 0.6.10 (opt65): Faster game code, its gain
        if (g_t_frames > 0) {
            const double n = static_cast<double>(g_t_frames);
            LOGI("vr: CPU a frame: the game's step %.1f ms (the longest %.1f, %ld over 20 ms, %ld over 50), the right eye "
                 "and the port's work %.1f ms, the frame to the headset %.1f ms; the HUD %s", g_t_step / n, g_step_most,
                 g_steps_over20, g_steps_over50, g_t_end / n, g_t_finish / n,
                 g_hud_empty_frames >= 10 ? "hidden (the game draws nothing on it)" : "shown");
            if (!g_t_ms.empty()) {  // 0.6.9 (multiview R2): the frames as they are spread, not only their mean
                std::sort(g_t_ms.begin(), g_t_ms.end());
                const auto at = [&](double q) {
                    return static_cast<double>(g_t_ms[std::min(g_t_ms.size() - 1, static_cast<size_t>(q * static_cast<double>(g_t_ms.size())))]);
                };
                LOGI("vr: CPU a frame, the game's step and both eyes' work (%zu frames, both eyes at once %s): p50 %.1f ms, p90 "
                     "%.1f, p99 %.1f, the longest %.1f (the GPU's: the [vr-perf] line)", g_t_ms.size(),
                     g_settings.multiview ? "On" : "Off", at(0.50), at(0.90), at(0.99), static_cast<double>(g_t_ms.back()));
                g_t_ms.clear();
            }
            g_t_step = g_t_end = g_t_finish = 0;
            g_step_most = 0;
            g_steps_over20 = g_steps_over50 = 0;
            g_t_frames = 0;
        }
        if (profile::running()) {
            profile::report(static_cast<int>(g_profile_frames));
            g_profile_frames = 0;
        }
        {
            const OverlayStats& ts = g_overlay.stats();
            if (ts.answers > 0 || ts.frames[0] + ts.frames[1] > 0) {
                const auto avg_mm = [&](int h) {
                    return ts.touching[h] > 0 ? ts.push_sum[h] / static_cast<double>(ts.touching[h]) * 1000.0 : 0.0;
                };
                LOGI("vr: the hand touch over 10 s: %ld answers (the depth %.0f cm to %.0f m); left: %ld points asked, %ld "
                     "at the hand, %ld nothing drawn, %ld past its reach, %ld his own; %ld fits (%ld edges, %ld implied, "
                     "%ld corners), %ld free; touching %ld of %ld frames, held out %.0f mm on average (%.0f at most); the "
                     "scene's depth handed to it in %ld of %ld frames of play%s%s%s",
                     ts.answers, ts.depth_near * 100.0f, ts.depth_far, ts.asked[0], ts.seen[0], ts.nothing[0], ts.far[0],
                     ts.own[0], ts.fits[0], ts.edges[0], ts.implied[0], ts.corners[0], ts.none[0], ts.touching[0],
                     ts.frames[0], avg_mm(0), ts.push_most[0] * 1000.0f, g_touch_depth_frames[1], g_touch_depth_frames[0],
                     g_touch_depth_frames[1] < g_touch_depth_frames[0] ? " (the last without it: " : "",
                     g_touch_depth_frames[1] < g_touch_depth_frames[0] ? g_touch_dry_why : "",
                     g_touch_depth_frames[1] < g_touch_depth_frames[0] ? ")" : "");
                g_touch_depth_frames[0] = g_touch_depth_frames[1] = 0;
                LOGI("vr: the hand touch over 10 s: right: %ld points asked, %ld at the hand, %ld nothing drawn, %ld past "
                     "its reach, %ld his own; %ld fits (%ld edges, %ld implied, %ld corners), %ld free; touching %ld of %ld "
                     "frames, held out %.0f mm on average (%.0f at most); the surfaces carried with the world in %ld "
                     "frames (%.2f m at most), dropped at %ld jumps; his limbs given: %d",
                     ts.asked[1], ts.seen[1], ts.nothing[1], ts.far[1], ts.own[1], ts.fits[1], ts.edges[1],
                     ts.implied[1], ts.corners[1], ts.none[1], ts.touching[1], ts.frames[1], avg_mm(1),
                     ts.push_most[1] * 1000.0f, ts.carried, ts.carried_most, ts.cuts, ts.body_given);
            }
            if (g_meter.frames > 0) {
                const BodyMeter& bm = g_meter;
                const auto eased_ms = [&](int h) {
                    return ts.eased_done[h] > 0 ? ts.eased_sum[h] / static_cast<double>(ts.eased_done[h]) * 1000.0 : 0.0;
                };
                LOGI("vr: how smoothly he is drawn over 10 s (%ld frames, his body not found in %ld): the hands' jerk left %.0f "
                     "m/s3 (the controller's own %.0f), right %.0f (%.0f); behind the controllers %.1f/%.1f ms (%ld/%ld "
                     "frames on the move); jumps: hands %ld/%ld (%.0f/%.0f cm at most), elbows %ld/%ld (%.0f/%.0f), knees "
                     "%ld/%ld (%.0f/%.0f); his targets made again at his first draw in %ld frames (the eye %.1f cm on since, "
                     "%.1f at most), moved along with his head in %ld (%.1f cm at most)",
                     bm.frames, bm.missed, bm.hand[0].rms(true), bm.hand[0].rms(false), bm.hand[1].rms(true),
                     bm.hand[1].rms(false), bm.hand[0].lag_ms(), bm.hand[1].lag_ms(), bm.hand[0].lag_n, bm.hand[1].lag_n,
                     bm.hand[0].offset.pops, bm.hand[1].offset.pops, bm.hand[0].offset.most * 100.0f,
                     bm.hand[1].offset.most * 100.0f, bm.elbow[0].pops, bm.elbow[1].pops, bm.elbow[0].most * 100.0f,
                     bm.elbow[1].most * 100.0f, bm.knee[0].pops, bm.knee[1].pops, bm.knee[0].most * 100.0f,
                     bm.knee[1].most * 100.0f, bm.made, bm.made > 0 ? bm.made_sum / bm.made * 100.0 : 0.0,
                     bm.made_most * 100.0f, bm.moved, bm.moved_most * 100.0f);
                {  // 1.0.1 (item 37): why his body was not found (skin_ik: frames of first person with no palette of his)
                    static long s_none = 0, s_head = 0, s_bones = 0, s_scale = 0;
                    const glx::skin::Status sk = glx::skin::status();
                    const long none = sk.miss_none - s_none, head = sk.miss_head - s_head, bones = sk.miss_bones - s_bones,
                               scale = sk.miss_scale - s_scale;
                    if (bm.missed > 0 || none + head + bones + scale != 0) {
                        LOGI("vr: 1.0.1 his body not found over 10 s, why: no draw of his at all %ld frames (the game drew "
                             "none of him), the nearest one's head slot off his head %ld (the last %.0f cm off), not his "
                             "bones' lengths %ld, not his scale %ld",
                             none, head, g_settings.world_scale > 1e-3f ? sk.miss_off / g_settings.world_scale * 100.0f : 0.0f,
                             bones, scale);
                    }
                    s_none = sk.miss_none, s_head = sk.miss_head, s_bones = sk.miss_bones, s_scale = sk.miss_scale;
                }
                LOGI("vr: the hand touch without jumps over 10 s: surfaces that changed under a hand %ld/%ld (%.0f/%.0f mm at "
                     "most, let go in %.0f/%.0f ms), deep ones seen once and not taken %ld/%ld, answers without the surface "
                     "ridden out %ld/%ld",
                     ts.eased[0], ts.eased[1], ts.eased_most[0] * 1000.0f, ts.eased_most[1] * 1000.0f, eased_ms(0),
                     eased_ms(1), ts.unsure[0], ts.unsure[1], ts.ridden[0], ts.ridden[1]);
            }
            g_meter.start();
            g_overlay.clear_stats();
        }
        if (g_cutscenes > 0 || g_action_shot_frames > 0) {
            const CamStats ccs = engine_camera_stats();
            LOGI("vr: cutscenes so far: %ld (%ld around him in 3D, %ld on the screen; %.0f s; %s; option %s); around him "
                 "%ld frames, %ld of them from the hook's camera at the cutscene's (%ld engine builds, its basis held "
                 "straight up or down %ld), %ld camera cuts; %ld frames of finishers' and quick-time cameras, kept in play",
                 g_cutscenes, g_cine_3d_count, g_cine_screen_count, g_cutscene_seconds,
                 g_cine_3d ? "one around him now" : cine.screen ? "one on the screen now" : "none now",
                 g_settings.cutscenes == 0 ? "around you in 3D" : "on a screen", g_cine_frames, g_cine_owned,
                 ccs.cine_frames, ccs.cine_basis_held, g_cine_cuts_all, g_action_shot_frames);
            if (g_cine_frames > 30 && g_cine_owned == 0) {
                TVR_LOG_LIMITED(3, kWarn, "vr: a cutscene around him was never drawn from the hook's camera (not the "
                                          "main camera, or not the active one?): shown as the game's camera about the "
                                          "head, as third person");
            }
        }
        {
            float moved_m = 0, moved_deg = 0;
            const long moved = g_warp.moved_frames(moved_m, moved_deg);
            int body_parts = 0;
            long body_eyes = 0;
            const long body_frames = g_warp.body_frames(body_parts, body_eyes);
            const long lens = g_warp.lens_changes();
            long web_moved = 0, web_still = 0;  // (0.6.8)
            const long web_frames = g_warp.web_frames(web_moved, web_still);
            const WarpObjStats os = g_warp.object_stats();  // (0.6.9 warpobj)
            const SpaceWarp::CutsWhy cw = g_warp.cuts_why();  // 1.0.1 (item 107, vr/warp_jump.h)
            if (cw.by[kCutStep] + cw.by[kCutTurn] + cw.by[kCutView] + cw.by[kCutRecentre] + cw.by[kCutLens] + cw.by[kCutFar] + cw.again > 0) {
                LOGI("vr: 1.0.1 smoother motion, pictures the headset was told to make none from (these 10 s): the room jumped "
                     "through the city %ld (a placing, a scene's cut near by), it turned at once %ld (a snap turn, a scene's cut), "
                     "over 4 m or 25 degrees %ld, another view %ld, recentred %ld, a wider or narrower view %ld, the first after a "
                     "pause %ld, the game drew nothing new %ld", cw.by[kCutStep], cw.by[kCutTurn], cw.by[kCutFar], cw.by[kCutView],
                     cw.by[kCutRecentre], cw.by[kCutLens], cw.by[kCutFirst], cw.again);
            }
            long mark_moved = 0, mark_new = 0;  // 1.0.1 (item 59 B)
            g_overlay.marks_motion(mark_moved, mark_new);
            if (mark_moved + mark_new > 0) {
                LOGI("vr: 1.0.1 picture prompts (these 10 s): the arrows, circles and cues of the fight in the smoother motion "
                     "with their own movement: %ld in an eye moved on from the last frame's, %ld new", mark_moved, mark_new);
            }
            LOGI("vr: smoother motion %s: %ld frames given with motion, %ld of them cuts (%ld for the wider or narrower view "
                 "of a turning head); the head's movement in the "
                 "motion, the room's movement through the world given in %ld frames (%.2f m and %.1f deg in a frame at "
                 "most); his body's own motion in %ld frames (%d parts; %ld part-frames moved with the eyes: no last "
                 "frame or a leap); his webs' own motion in %ld frames (%ld strands in an eye moved on from the last "
                 "frame's, %ld new: still in the room); cars and people %s: own motion in %ld frames (draws %ld seen, "
                 "%ld matched to last frame's, %ld moved, %ld drawn again, %ld alike too near, %ld new or leapt, %ld past "
                 "the caps; left out: %ld of buffers written lately, %ld of another camera, %ld past the layer's caps)",
                 g_settings.space_warp == 0 ? "off" : !g_headset->makes_frames() ? "not available"
                 : g_warp_on ? "on now" : phone_live ? "standing by (the phone is out)" : "standing by",
                 g_warp.frames(), g_warp.cuts(), lens, moved, moved_m, moved_deg, body_frames, body_parts, body_eyes,
                 web_frames, web_moved, web_still,
                 os.failed ? "failed (0.6.8's way)" : g_settings.warp_objects ? "on" : "off (0.6.8's way)", os.frames,
                 os.seen, os.matched, os.moved, os.drawn, os.ambiguous, os.unmatched, os.capped, os.left_written,
                 os.left_other, os.left_many);
        }
        const CamStats cs = engine_camera_stats();
        if (three_d) {
            LOGI("vr: controls over 10 s: A as the jump %ld, A kept from the game (with nothing to take it: no pause by "
                 "accident) %ld (%ld so far), finishers by a punch %ld, the game's A prompts shown %ld "
                 "frames (the finisher's %ld), in the air %ld frames, flips %ld so far; swing webs put in the hand that "
                 "holds the trigger %ld; the web from his posed hand: %ld line updates, %ld moved; left alone: not first "
                 "person %ld, not him %ld, unread %ld, no posed hand %ld, its start not his hand joint %ld (0x%08x; his "
                 "joints 0x%08x 0x%08x), the node's box flag %ld",
                 g_ctl.a_jumps, g_ctl.a_kept_off, g_a_kept_off_total, g_ctl.finisher_punches, g_ctl.a_prompt_frames,
                 g_ctl.finisher_frames, g_ctl.air_frames,
                 g_flip.count, swing_hands_set(), cs.web_calls, cs.web_moves, cs.web_skip[0], cs.web_skip[1],
                 cs.web_skip[2], cs.web_skip[3], cs.web_skip[4], cs.web_start_seen, cs.web_hand_node[0],
                 cs.web_hand_node[1], cs.web_skip[5]);
            LOGI("vr: web pulls over 10 s: %ld gestures, %ld pulls up the game gave; in a fight %ld frames "
                 "(the triggers fists only)", g_ctl.pull_gestures, web_pulls_given(), g_ctl.fight_frames);
            if (g_settings.reach_prompts || g_settings.slingshot) {
                LOGI("vr: reaching for the game's buttons over 10 s (option %d): one hand %ld, both %ld (a button for one hand "
                     "there %ld frames, for both %ld); a hand held out that did not count: its height %ld, aside %ld, its aim "
                     "%ld, moving %ld, out before the button %ld, the other hand %ld; the slingshot (option %d): taken hold of "
                     "%ld, drawn %ld, launched %ld (the launch button there %ld frames)",
                     g_settings.reach_prompts ? 1 : 0, g_ctl.reach_one, g_ctl.reach_two, g_ctl.reach_frames[0],
                     g_ctl.reach_frames[1], g_ctl.reach_why[0], g_ctl.reach_why[1], g_ctl.reach_why[2], g_ctl.reach_why[3],
                     g_ctl.reach_why[4], g_ctl.reach_why[5], g_settings.slingshot ? 1 : 0, g_ctl.sling_aimed,
                     g_ctl.sling_drawn, g_ctl.slung, g_ctl.reach_frames[2]);
            }
            LOGI("vr: the phone so far: taken from behind the hip %ld times, grips pressed elsewhere %ld (option %d); "
                 "menus placed before him in play %ld", g_phone_grabs, g_phone_grips_elsewhere,
                 g_settings.phone_menus ? 1 : 0, g_menus_placed);
            if (g_phone_grabs > 0) {
                // 0.6.4: the phone drawn in both eyes, how it woke and went away, and what its screen says of itself
                LOGI("vr: the phone drawn: %ld frames in his hand in play, %ld under the game's menu, %ld flat%s (%.0f cm "
                     "long); woke by a look %ld, a tap %ld, the game's menu %ld; the Game app %ld times, %ld finger taps (0.6.9: %ld caught "
                     "by the sweep, %ld refused to a curled finger, %ld frames the finger stopped on the glass); put "
                     "away by the grip %ld, behind the hip %ld, B %ld, a fight %ld, else %ld; now %s",
                     g_phone_live_frames, g_phone_menu_frames, g_phone_flat_frames,
                     g_phone_gl.usable() ? "" : " (ITS SHADERS FAILED)", g_settings.phone_width * 100.0f, g_phone_woke_look,
                     g_phone_woke_tap, g_phone_woke_menu, g_phone_games, g_phone_touches, g_phone_swept, g_phone_curled,
                     g_phone_stopped_frames, g_phone_away_grip,
                     g_phone_away_hip, g_phone_away_b, g_phone_away_fight, g_phone_away_other,
                     g_phone_state == kPhoneAway ? "away" : g_phone_state == kPhoneLocked ? "locked in his hand"
                     : g_phone_state == kPhoneUi ? "its screen on" : "the game's menu on it");
                {  // 0.6.10 (the owner: "the phone is drawn over my hand")
                    const PhoneRenderer::Hidden& hid = g_phone_gl.hidden();
                    LOGI("vr: his hand before the phone (first person): the left eye: a part of it hidden in %ld of %ld looks (all "
                         "of it in %ld), the right: %ld of %ld (%ld); drawn with no depth of its frame, over his fingers: %ld "
                         "eye pictures", hid.part_hidden[0], hid.looks[0], hid.all_hidden[0], hid.part_hidden[1],
                         hid.looks[1], hid.all_hidden[1], g_phone_no_depth);
                }
                // 0.6.5: the swing kept, the Camera
                LOGI("vr: the phone 0.6.5: refused to the hand on a web %ld times; photos %ld (%ld with the selfie lens, "
                     "%ld could not be read); selfie frames %ld; the Camera's lens now %s, zoom %d",
                     g_phone_refused, g_phone_photos, g_selfie_photos, g_phone_photo_fails, g_selfie_frames,
                     g_phone_selfie ? "the selfie one" : "the back one", g_phone_zoom);
                {  // 0.6.9 (selfie_live)
                    const glx::LensPicture lp = glx::lens_picture();
                    LOGI("vr: 0.6.9 the selfie lens %s: %ld live frames, %ld seeds of the world behind him, 0.6.8's way for a "
                         "while %ld times (no picture of him); since the start the layer's lens picture made in %ld frames, %ld "
                         "of his draws kept, %ld could not be kept%s",
                         !g_settings.selfie_live ? "as in 0.6.8 (option selfie_live off)"
                         : selfie_live_way(now) ? "live (option selfie_live on)" : "in 0.6.8's way now (selfie_live on)",
                         g_selfie_live_frames, g_selfie_seeds, g_selfie_fallbacks, lp.frames, lp.kept, lp.skipped,
                         lp.failed ? " (FAILED: 0.6.8's way)" : g_phone_gl.compose_usable() ? "" : " (ITS SHADER FAILED)");
                    g_selfie_live_frames = g_selfie_seeds = g_selfie_fallbacks = 0;
                }
                if (!g_phone_broken && g_phone_cls != nullptr && g_ph_summary != nullptr) {
                    auto s = static_cast<jstring>(env->CallStaticObjectMethod(g_phone_cls, g_ph_summary));
                    if (java_ok(env, "the phone's summary", g_phone_broken) && s != nullptr) {
                        if (const char* text = env->GetStringUTFChars(s, nullptr)) {
                            LOGI("vr: the phone's screen: %s", text);
                            env->ReleaseStringUTFChars(s, text);
                        }
                        env->DeleteLocalRef(s);
                    }
                }
            }
            {
                // 0.6.1 the minimap: the objective's distance (the arrow's own "%d m"), how the disc was shown
                const minimap::Objective& o = g_mm_obj;
                float mf[9] = {};
                const bool frame_read = minimap::read_map_frame(mf);
                LOGI("vr: minimap (option %d: %s): the objective %s%s, id %d (%s), %.0f m away (nearest %.0f, farthest "
                     "%.0f over 10 s; reads %ld: %ld known, %ld none, %ld unread); the HUD's disc %.2f now, hidden %ld "
                     "of %ld frames, near %s, a fight %s; the wrist: %ld glances so far, on %ld frames, hand %d; the "
                     "map's frame %s %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f",
                     g_settings.minimap,
                     g_settings.minimap == 1 ? "on the wrist" : g_settings.minimap == 2 ? "always" : "near objectives",
                     o.seen == minimap::Seen::kKnown ? "known" : o.seen == minimap::Seen::kNone ? "none: " : "unread: ",
                     o.why, o.id, o.source == 1 ? "the arrow's" : o.source == 2 ? "the map's circle" : "-", o.metres,
                     g_mm_nearest, g_mm_farthest, g_mm_reads, g_mm_known, g_mm_none, g_mm_unread, g_mm_hud_alpha,
                     g_mm_hidden_frames, g_mm_frames, g_mm_near.near ? "yes" : "no", in_combat(now) ? "on" : "off",
                     g_mm_glance.glances, g_mm_wrist_frames, g_mm_glance.hand, frame_read ? "" : "(unread)", mf[0],
                     mf[1], mf[2], mf[3], mf[4], mf[5], mf[6], mf[7], mf[8]);
                g_mm_reads = g_mm_known = g_mm_none = g_mm_unread = g_mm_hidden_frames = g_mm_frames = 0;
                g_mm_wrist_frames = 0;
                g_mm_nearest = g_mm_farthest = -1;
            }
            const bool a_was = g_ctl.a_was;
            g_ctl = ControlCount{};
            g_ctl.a_was = a_was;
        }
        if (three_d && (!g_up_known || !g_projy_known || !g_yaw_sign_known)) {
            LOGI("vr: first person waits to learn: the world's up %s (%d frames seen), the projection's y %s (%d frames), "
                 "the turn's sign %s", g_up_known ? "known" : "not yet", g_up_vote_total,
                 g_projy_known ? "known" : "not yet", g_projy_votes[0] + g_projy_votes[1],
                 g_yaw_sign_known ? "known" : "not yet");
        }
        if (g_first_person || cs.owned_frames > 0) {
            const OwnedView hov = engine_camera_owned();
            float above = 0;  // his head above his model's root along the world's up (game units: ~170 at 100/m)
            if (hov.valid && g_up_known) above = (hov.raw_head[g_up_axis] - hov.root[g_up_axis]) * g_up_sign;
            const SteadyTale sv = engine_camera_steady_tale();  // 1.0.1 (item 96)
            LOGI("vr: 1.0.1 the still view (steady_view %d%s): held %.1f s, begun %ld times; his calm head %.2f m over his place; meanwhile the "
                 "game's own head went %.2f m under the eyes, %.2f over, %.2f aside (none of it seen), the eyes' own fastest rise or fall "
                 "over his place %.2f m/s", g_settings.steady_view, g_settings.fp_body != 0 ? "" : ", not with the Neck camera",
                 static_cast<double>(sv.held_s), sv.begins, static_cast<double>(sv.calm),
                 static_cast<double>(sv.down), static_cast<double>(sv.up), static_cast<double>(sv.level), static_cast<double>(sv.jolt));
            LOGI("vr: first person: the engine's camera given the view in %ld frames (hook calls %ld: %ld another "
                 "camera, %ld not the active one, %ld no head, %ld a far shot, %ld the game holding its play%s); "
                 "his web: %ld line updates, %ld started at the hand; HUD markers: %ld, %ld on the panel; scene draws %ld, "
                 "spider-sense icons kept out of the eyes %ld, objective arrows %ld, builds before the actors left %ld, "
                 "call sites %d; the camera's "
                 "controller 0x%08x (%d deep, %d seen); his head %.2f m from him, %.0f units above his model's root, "
                 "the root %.2f m from him; stick forward: moved %.0f deg off the view's yaw, %.0f off the game camera's "
                 "(%d frames, move by head %s)",
                 cs.owned_frames, cs.calls, cs.not_main, cs.not_active, cs.no_head, cs.far_shot, cs.held,
                 engine_camera_play_held() ? ", held now" : "", cs.web_calls, cs.web_moves, cs.markers,
                 cs.markers_placed, cs.render_calls, cs.icons_hidden, cs.arrows_hidden, cs.pre_actor_skips,
                 cs.call_site_count, cs.controller_vt, cs.controller_depth, cs.controllers_seen, cs.head_to_player,
                 above, cs.root_to_player,
                 g_move_samples > 0 ? g_move_err_own / g_move_samples * 180.0 / quest::kPi : 0.0,
                 g_move_samples > 0 ? g_move_err_game / g_move_samples * 180.0 / quest::kPi : 0.0, g_move_samples,
                 g_settings.move_by_head ? "on" : "off");
            g_move_err_own = g_move_err_game = 0;
            g_move_samples = 0;
            LOGI("vr: first person, culling: %ld culling passes, %ld built from the eyes first, %ld not (the camera "
                 "stood %.2f m from the eyes as the last began, %.2f at most); occluders updated %ld times, %ld with the "
                 "camera off the eyes; far-size threshold %.2f -> %.2f; dynamic occlusion: enable byte %u, %u occluders "
                 "active (0.6.2: both 0 in first person), turned off at run time %ld times; the city's grid culler "
                 "%ld builds, buildings out to %.0f m",
                 cs.scene_draws, cs.scene_builds, cs.scene_misses, cs.cull_was_off, cs.cull_was_off_max,
                 cs.occluder_checks, cs.occluder_off, cs.threshold_game, cs.threshold_fp, cs.occl_enable, cs.occl_count,
                 cs.occl_turned_off, cs.grid_builds, cs.grid_far / 100.0f);
            const glx::skin::Status ik = glx::skin::status();
            LOGI("vr: first person, the body: his arms %s, the left followed the hand %ld and the right %ld of %ld frames, "
                 "his head hidden %ld; gestures: %ld punches, %ld web shots, %ld palm counters, %ld dodges, %ld "
                 "swings begun; a fist held %ld hand-frames of %ld frames; the punches' strokes %.1f m/s on average "
                 "(%.1f to %.1f; the threshold %.1f)",
                 ik.state == glx::skin::kFollowing ? "known" : ik.state == glx::skin::kLearning ? "being learned" :
                 ik.state == glx::skin::kOff ? "off" : "not found yet",
                 g_ik_posed_frames[0], g_ik_posed_frames[1], g_ik_frames, g_ik_head_hidden, g_gest.punches,
                 g_gest.thwips, g_gest.counters, g_gest.dodges, g_gest.swings, g_gest.fist_frames,
                 g_gest.frames, g_gest.peaks > 0 ? g_gest.peak_sum / g_gest.peaks : 0.0, g_gest.peak_least,
                 g_gest.peak_most, static_cast<double>(g_settings.punch_speed));
            {  // 0.6.10 (body64): his arms the player's in every frame; his model never culled by the game
                static long s_fast = 0, s_held = 0, s_restarts = 0, s_mesh = 0;
                LOGI("vr: 0.6.10 his arms %s: his body known only by its speed in a fast move %ld frames, 1.0.1 only by "
                     "his own mesh %ld (a long fast fall or swing, his first draw in the sun's map a step behind), an arm "
                     "held where its hand was lost (past 0.10 s) %ld arm-frames, his body back after frames without it %ld "
                     "times (his arms on the hands at once); his model %s",
                     g_settings.arms_always ? "always the player's (arms_always on)" : "as 0.6.9 (arms_always off)",
                     ik.fast_known - s_fast, ik.mesh_known - s_mesh, ik.held_long - s_held, ik.restarts - s_restarts,
                     player_culling_text());
                s_fast = ik.fast_known, s_held = ik.held_long, s_restarts = ik.restarts, s_mesh = ik.mesh_known;
            }
            {  // 1.0.1 (item 55 b, option wall_body_natural): his body on a wall natural (skin_ik solve_body)
                static long s_wf = 0, s_wn = 0, s_wh = 0;
                const float cm = 100.0f / std::max(1.0f, g_settings.world_scale);
                if (ik.wall_frames != s_wf)
                    LOGI("vr: 1.0.1 on a wall body (wall_body_natural %s): %ld frames on a wall, %ld of them natural, %ld held "
                         "out of the wall; so far his chest twisted %.0f deg at most, a lean into the wall not bent to %.0f cm "
                         "at most, his trunk moved out %.1f cm at most and left deeper than the game's %.1f cm at most; the "
                         "last wall: the game's long axis of him along its normal %.2f (0 upright against it), his chest "
                         "facing it %.2f (-1 into it)", g_settings.wall_body_natural ? "on" : "off", ik.wall_frames - s_wf,
                         ik.wall_natural_frames - s_wn, ik.wall_held - s_wh, ik.wall_twist_most, ik.wall_in_most * cm,
                         ik.wall_out_most * cm, ik.wall_deep_most * cm, ik.wall_axis_n, ik.wall_face_n);
                s_wf = ik.wall_frames, s_wn = ik.wall_natural_frames, s_wh = ik.wall_held;
            }
            {  // 1.0.1 (session 76, feel): in the air his legs held under the eyes' height (skin_ik lower_legs)
                static long s_low = 0;
                if (ik.legs_lowered != s_low)
                    LOGI("vr: 1.0.1 his legs in the air kept out of the eyes (under his shoulders' height, soft): %ld frames, "
                         "turned down %.0f deg at most so far", ik.legs_lowered - s_low, ik.legs_lowered_most);
                s_low = ik.legs_lowered;
            }
            {  // 0.6.9 (fix15): his mask's lens frames (gl_layer set_lens_ball)
                const long draws = glx::lens_ball_draws();
                LOGI("vr: 0.6.9 his mask's lens frames %s: left out round the game's head joint in %ld frames, %ld of their "
                     "outline's draws (the left eye's); the game's head joint %.0f cm from the eyes on average, %.0f at most",
                     g_settings.lens_outline ? "hidden (lens_outline on)" : "as 0.6.8 (lens_outline off)", g_lens_frames,
                     draws - g_lens_draws_seen,
                     g_lens_frames > 0 ? 100.0 * g_lens_off_sum / g_lens_frames / g_settings.world_scale : 0.0,
                     100.0 * g_lens_off_most / g_settings.world_scale);
                g_lens_draws_seen = draws;
                g_lens_frames = 0;
                g_lens_off_sum = g_lens_off_most = 0;
                // 0.6.11 (v68): the white triangle (a piece of his lens past the ball): his lens left out whole
                static glx::LensWholeStats s_lw;
                const glx::LensWholeStats lw = glx::lens_whole_stats();
                LOGI("vr: 0.6.11 his mask's lens in first person: %ld draws left out of the eyes whole (%ld of them with a "
                     "point past the 32 cm ball, a piece the ball alone would have shown: its farthest %.0f cm from the game's "
                     "head joint; %ld nearer the frame before's head joint); %ld of a lens's size not near his head (drawn), %ld "
                     "not read (the ball alone)",
                     lw.out - s_lw.out, lw.past_ball - s_lw.past_ball, 32.0 * lw.farthest, lw.older_head - s_lw.older_head,
                     lw.not_near - s_lw.not_near, lw.unread - s_lw.unread);
                s_lw = lw;
                LOGI("vr: 0.6.9 his legs' fade near the eyes %s: on in %ld frames, off for want of his legs in %ld",
                     g_settings.low_fade ? "(low_fade on)" : "off (low_fade off: 0.6.8's)", g_low_frames, g_low_none);
                g_low_frames = g_low_none = 0;
                LOGI("vr: 0.6.10 his body near the eyes %s: the dither fade on in %ld frames (each eye its own place in %ld; "
                     "gone %.1f cm from an eye), his legs part-faded at his head in %ld frames",
                     g_settings.near_fade ? "(near_fade on)" : "off (near_fade off: 0.6.9's hard cuts)", g_near_frames,
                     g_near_eyes, static_cast<double>(g_near_gone_cm), g_legs_faded);
                g_near_frames = g_near_eyes = g_legs_faded = 0;
                // 1.0.0 (r73): what of him the eyes see now (a change in the VR menu shows here) and his collar
                LOGI("vr: 1.0.0 his body shown: %s (body_parts %d); his collar %s: closed in %ld frames, not posed yet in %ld",
                     glx::skin::parts_name(g_settings.body_parts), g_settings.body_parts,
                     !g_settings.neck_closed ? "open (neck_closed off: 0.6.10's head cut)"
                     : !(g_settings.body_fade && g_settings.near_fade) ? "open (it needs body_fade and near_fade on)"
                                                                       : "closed (neck_closed on)",
                     g_lid_frames, g_lid_waits);
                g_lid_frames = g_lid_waits = 0;
            }
            const CombatStats cbs = combat_stats();
            LOGI("vr: the target by hand: SelectTarget %ld runs, aimed %ld (the setter called %ld; the enemy his fist met %ld), lines with no eye %ld, "
                 "with no enemy on them %ld, enemy set unreadable %ld; %d enemies near at the last line; %ld animation "
                 "events", cbs.select_calls, cbs.aimed, cbs.set_calls, cbs.met, cbs.no_owned_eye, cbs.none_on_line, cbs.bad_set,
                 cbs.last_count, cbs.events);
            LOGI("vr: the game over 10 s: his blows landed %ld, taken %ld, spider-sense %ld; punches and thwips %ld, %ld of "
                 "them followed by a blow landing within 1 s (%.0f ms on average, %.0f at most); the pick aimed by the "
                 "left hand %ld, the right %ld; animation events: landings %ld, swing webs %ld, web shots %ld left %ld "
                 "right, heavy blows %ld, counters %ld, steps %ld", g_gc.given, g_gc.taken, g_gc.sense, g_gc.strikes,
                 g_gc.strikes_landed, g_gc.strikes_landed > 0 ? g_gc.land_ms_sum / g_gc.strikes_landed : 0.0,
                 g_gc.land_ms_most, g_gc.aimed[0], g_gc.aimed[1], g_gc.landings, g_gc.swing_webs, g_gc.shots[0],
                 g_gc.shots[1], g_gc.heavy, g_gc.counters, g_gc.steps);
            {
                // 0.6.5 where the warning and the blows come from, and the hit-stop (nothing while their options are off)
                const ThreatStats th = threat_stats();
                if (g_settings.haptic_direction) {
                    LOGI("vr: felt on their side over 10 s: warnings by an enemy %ld (%ld with his place known), blows taken %ld "
                         "(from the attacker %ld, the blow's own way %ld, the enemy that warned %ld, nobody known %ld; the first "
                         "two both known %ld times, agreeing %ld); felt on a side or ahead %ld, behind %ld",
                         th.warnings, th.warned, th.blows, th.from[kBlowAttacker], th.from[kBlowWay], th.from[kBlowWarned],
                         th.from[kBlowNobody], th.both, th.agree, g_gc.sided, g_gc.behind);
                }
                const HitStopCount hsc = hit_stop_stats();
                if (g_settings.hit_stop) {
                    LOGI("vr: hit-stop over 10 s: hard punches landed %ld, the world frozen %ld times (%ld ended early); left out: "
                         "another slow motion %ld, too soon after the last %ld, too old %ld, no call made %ld",
                         hsc.asked, hsc.frozen, hsc.ended, hsc.busy, hsc.rest, hsc.late, hsc.blocked);
                }
                // 0.6.5 the game's own events felt (haptic_events: first person)
                const EvCount evc = g_ev_player.count;
                if (g_settings.haptic_events) {
                    LOGI("vr: game events over 10 s: the game's sounds looked at %ld; seen: a ring %ld, hung up %ld, "
                         "qte good %ld, bad %ld, interaction %ld, alarm or mission failed %ld, super combo %ld, blasts "
                         "%ld (%ld placed); felt: %ld events, %ld clips; left out: too soon %ld, nothing to feel (a "
                         "blast far off or not placed) %ld, no room %ld, too late %ld; ring trills stopped %ld",
                         g_ev_runs, g_ev_seen[kEvRing], g_ev_seen[kEvRingStop], g_ev_seen[kEvGood], g_ev_seen[kEvBad],
                         g_ev_seen[kEvTick], g_ev_seen[kEvLong], g_ev_seen[kEvSurge], g_ev_seen[kEvBlast], g_ev_placed,
                         evc.started, g_ev_felt, evc.too_soon, evc.nothing, evc.full, evc.late, evc.ring_stopped);
                }
                g_ev_player.count = EvCount{};
                std::fill(g_ev_seen, g_ev_seen + kEvKinds, 0L);
                g_ev_placed = g_ev_felt = g_ev_runs = 0;
            }
            g_gc = GameCount{};
            // 0.6.5 how fast his blows land (combat_speed.h)
            const CombatSpeedStats csp = take_combat_speed_stats();
            LOGI("vr: how fast his blows land (%s): punches thrown %ld, taken by an attack %ld (%.0f ms from the throw on "
                 "average), too old %ld (%ld the game free 0.4 s, %ld busy 0.7 s), a newer one in their place %ld; attacks begun by a throw "
                 "%ld, by none %ld; the attack button answered for a waiting punch %ld, a tap "
                 "of X the game still remembered refused %ld; blows landed %ld (%.0f ms from the attack's start on average); "
                 "steps sped %ld (at most %.1fx the game's), left at the game's own %ld",
                 g_settings.combat_speed == 2 ? "instant" : g_settings.combat_speed == 1 ? "fast" : "the game's own",
                 csp.thrown, csp.taken, csp.taken > 0 ? csp.wait_ms / csp.taken : 0.0, csp.late, csp.late_ready, csp.late_busy, csp.newer, csp.begun, csp.begun_none, csp.answered,
                 csp.echoes, csp.landed, csp.landed > 0 ? csp.to_hit_ms / csp.landed : 0.0, csp.steps,
                 static_cast<double>(csp.speed_most), csp.unknown);
            // 0.6.9 (inputs O) webs from the triggers in a fight (web_taps.h)
            {
                const WebTapStats w = take_web_tap_stats();
                const long took = w.shots + w.combos + w.seconds;
                LOGI("vr: webs in fights over 10 s (%s): %ld taps (left %ld, right %ld): %ld web shots begun, %ld by a shot's second "
                     "ball, %ld web combos; %ld kept for the game (%.0f ms on average, %.0f at most); no web: %ld one waited already, "
                     "%ld held (the seal), %ld no enemy the game would take, %ld he was busy all along, %ld the fight over; not taps: %ld in a "
                     "fist, %ld the screen's; balls out left %ld, right %ld (%ld from the other hand than the game's clip); fights "
                     "begun %ld, ended %ld, now %s; %ld frames between blows kept in them",
                     g_settings.web_taps ? "every tap" : "the game's own", w.taps[0] + w.taps[1], w.taps[0], w.taps[1], w.shots, w.seconds,
                     w.combos, w.kept, took > 0 ? w.wait_ms / took : 0.0, w.wait_most_ms, w.refused[web_taps::kOne],
                     w.refused[web_taps::kHeld], w.refused[web_taps::kUnasked], w.refused[web_taps::kBusy], w.refused[web_taps::kEnded],
                     w.refused[web_taps::kFist], w.refused[web_taps::kScreen], g_web_balls_felt[0], g_web_balls_felt[1], w.swapped,
                     g_fight.begins, g_fight.ends, g_fight.on ? "in one" : "in none", g_fight.bridged - g_fight_bridged);
                const CombatLeave lv = combat_leave_state();
                LOGI("vr: 1.0.1 long webs out of a fight over 10 s (%s): %ld at the pull, %ld held, %ld let go at once (a web shot then), A's "
                     "way out %ld; the world asked %ld times; so far %ld calls of the game's way out, %ld out by them, %ld asked again; now: %s",
                     g_settings.fight_long_web ? "on" : "off", g_long_webs[0], g_long_webs[1], g_long_webs[2], g_long_webs[3], g_probe_asked,
                     lv.asked, lv.left, lv.back, leave_why(lv.why));
                std::fill(g_long_webs, g_long_webs + 4, 0L);
                g_probe_asked = 0;
                g_web_balls_felt[0] = g_web_balls_felt[1] = 0;
                g_fight_bridged = g_fight.bridged;
            }
            LOGI("vr: his body's state over 10 s (the game's own state machine, %ld steps its word): standing %ld, "
                 "running %ld, in the air %ld, on a wall %ld, swinging %ld, not known %ld steps (now %s, type %d; %.1f "
                 "m/s level, %.1f m/s up; the fastest fall %.1f m/s); his model's up off the world's %.0f deg on a wall "
                 "(%ld steps), %.0f elsewhere (%ld); his whole body followed the player's in %ld frames, his chest "
                 "turned toward the player's chest %.0f degrees at most, his head %.1f units at most from the player's",
                 g_body_from_game, g_body_counts[1], g_body_counts[2], g_body_counts[3], g_body_counts[4],
                 g_body_counts[5], g_body_counts[0],
                 player_move() == kMoveStanding ? "standing" : player_move() == kMoveRunning ? "running"
                 : player_move() == kMoveAir ? "in the air" : player_move() == kMoveWall ? "on a wall"
                 : player_move() == kMoveSwinging ? "swinging" : "not known",
                 player_move_type(), g_body_hspeed, g_body_vspeed, g_fall_most,
                 g_model_up_n[1] > 0 ? g_model_up_sum[1] / g_model_up_n[1] : 0.0, g_model_up_n[1],
                 g_model_up_n[0] > 0 ? g_model_up_sum[0] / g_model_up_n[0] : 0.0, g_model_up_n[0], g_ik_body_frames,
                 g_ik_turned_most, g_ik_head_off_most);
            LOGI("vr: the player's chest over 10 s (%ld frames): off his head's yaw %.0f deg on average (%.0f at most), off "
                 "the room's forward (0.6.0's target) %.0f (%.0f); his arm's reach %.1f units (stretched %.2f times his "
                 "44.1 cm); his wrist bent off his forearm left %.0f deg on average (%.0f at most), right %.0f (%.0f)",
                 g_chest_n, g_chest_n > 0 ? g_chest_head_sum / g_chest_n : 0.0, g_chest_head_most,
                 g_chest_n > 0 ? g_chest_room_sum / g_chest_n : 0.0, g_chest_room_most, g_ik_reach,
                 g_ik_reach / (44.08f * std::max(0.01f, g_settings.world_scale / 100.0f)),
                 g_ik_bend_n[0] > 0 ? g_ik_bend_sum[0] / g_ik_bend_n[0] : 0.0, g_ik_bend_most[0],
                 g_ik_bend_n[1] > 0 ? g_ik_bend_sum[1] / g_ik_bend_n[1] : 0.0, g_ik_bend_most[1]);
            LOGI("vr: felt over 10 s: the touch pushed in, left %ld frames at %.2f on average (%.2f at most), right %ld at "
                 "%.2f (%.2f); the web's pull %ld frames (%.2f at most); landings %ld (the fastest fall %.1f m/s); "
                 "haptics %s x%.2f (touch %d, swing %d, combat %d, sound %d)",
                 g_touch_n[0], g_touch_n[0] > 0 ? g_touch_sum[0] / g_touch_n[0] : 0.0, g_touch_most[0], g_touch_n[1],
                 g_touch_n[1] > 0 ? g_touch_sum[1] / g_touch_n[1] : 0.0, g_touch_most[1], g_tension_frames,
                 g_tension_most, g_landings_felt, g_landing_fell_most, g_settings.haptics ? "on" : "off",
                 g_settings.haptic_strength, g_settings.haptic_touch ? 1 : 0, g_settings.haptic_swing ? 1 : 0,
                 g_settings.haptic_combat ? 1 : 0, g_settings.haptic_sound ? 1 : 0);
            const SoundFeelStats sf = sound_feel_stats();
            LOGI("vr: 0.6.3 webs over 10 s: lines shot left %ld right %ld, caught %ld / %ld, strands drawn from the wrist %ld / "
                 "%ld frames, tugs %ld (at most %.1f of his weight on a line); wind %ld frames; the game's sound: %ld "
                 "buffers heard (%d Hz, %d channels), %ld blows (the strongest %.2f), %ld felt; his mask's pieces hidden "
                 "before his body %ld; the eyes' test %d",
                 g_web_shot_n[0], g_web_shot_n[1], g_web_held_n[0], g_web_held_n[1], g_strand_frames[0],
                 g_strand_frames[1], g_tugs, g_weights_most, g_wind_frames, sf.buffers, sf.rate, sf.channels, sf.blows,
                 sf.most, g_sound_blows, glx::skin::status().pieces_hidden, g_settings.eye_test);
            for (int h = 0; h < 2; h++) g_web_shot_n[h] = g_web_held_n[h] = g_strand_frames[h] = 0;
            g_tugs = g_wind_frames = g_sound_blows = 0;
            g_weights_most = 0;
            {
                const PhysStats& q = g_ps;
                const long caught = q.caught[0] + q.caught[1];
                LOGI("vr: 0.6.4 webs over 10 s (%s, %s): shot %ld/%ld, caught %ld/%ld (on a surface %ld/%ld; %.1f m away on "
                     "average), fell away %ld/%ld, pulled %ld/%ld, let go %ld/%ld (handed to the other hand %ld, the game's swing "
                     "over %ld, landed %ld, standing with it %ld); the depth answered %ld times (%ld finer, %ld hardly in the picture); the game's "
                     "swing entered %ld times, %ld hung from his web (rope %.1f m; the hand hauled %.1f m/s at most), %ld "
                     "frames with a pivot, %ld without, %ld refused, its line moved %ld times; strands drawn %ld/%ld frames",
                     g_settings.swing_style == 1 ? "the game's own" : g_physics_on ? "Physics" : "Physics, not in third person",
                     g_settings.web_attach == 1 ? "buildings only" : "anywhere", q.shots[0], q.shots[1], q.caught[0],
                     q.caught[1], q.surface[0], q.surface[1], caught > 0 ? q.caught_sum / caught : 0.0, q.missed[0],
                     q.missed[1], q.pulled[0], q.pulled[1], q.let_go[0], q.let_go[1], q.handed, q.cut_out, q.cut_land, q.stood,
                     q.answers, q.fine, q.unseen, q.enters, q.pivots, q.rope, q.haul_most, q.anchor_frames, q.anchor_no,
                     q.refused, q.lines, q.strand_frames[0], q.strand_frames[1]);
                const DriveStats ds = swing_drive_stats();
                const WebHideStats hs = engine_camera_web_hide_stats();
                LOGI("vr: 0.6.5 webs over 10 s (weight x%.1f, speed x%.1f, zip x%.1f): held by the world's own ray %ld, by "
                     "its aim's help round the shot %ld, by the picture %ld, nothing %ld (the world unable %ld); the world's "
                     "rays: %ld shots asked, %ld rays, %ld met on the line, %ld by a ring, %ld nothing, %ld could not; "
                     "launches off a building %ld (%.1f m/s at most), let go as he passed it %ld; the game's own swing "
                     "line hidden %ld updates (%ld lines%s), left out of %ld pictures (%ld lines from the step they were shot in)",
                     g_settings.weight_now(), g_settings.speed_now(), g_settings.zip_now(), q.by_world, q.by_help,
                     q.by_depth, q.by_nothing, q.world_cannot, ds.web_asks, ds.web_rays, ds.web_hits, ds.web_helped,
                     ds.web_nothing, ds.web_cannot, q.launches, q.launch_most, q.launch_let_go, hs.hidden, hs.lines,
                     hs.blocked ? ", OFF this run: the last run crashed in it" : "", hs.pictures, hs.fresh);
                if (ds.fast_catches > 0) {  // 1.0.1 (item 56)
                    LOGI("vr: 1.0.1 momentum: a web caught him past his top speed %ld times over 10 s (%.1f m/s at most): %s",
                         ds.fast_catches, ds.fast_catch, g_settings.swing_keep ? "kept, the air takes it back" : "cut to it (Keep your momentum: Off)");
                }
                LOGI("vr: 0.6.4 his speed on the webs over 10 s: %ld rides, %ld steps (%ld in the game's Swing), fastest %.1f "
                     "m/s, %.1f m risen at most, %ld zips asked (%.1f m/s at most) and %ld given, the web taken by the other "
                     "hand %ld/%ld, let go %ld (the last at %.1f m/s), flown on %ld, stopped by the world %ld steps, skimmed %ld, "
                     "the ground looked for %ld times and seen %ld",
                     ds.rides, ds.steps, ds.kept, ds.fastest, ds.highest, q.zips, q.zip_most, ds.zips, q.taken[0], q.taken[1],
                     ds.releases, ds.let_go_at, ds.flights, ds.blocked, ds.skims, ds.rays, ds.ray_hits);
                if (q.boosts + q.zip_unknown + q.yanks_067 > 0) {
                    LOGI("vr: 0.6.8 web zips over 10 s: %ld along his swing in the air (%ld with no way known), %ld launches; "
                         "the 0.6.7 yank would have zipped %ld times (all past the zips now: gentle pulls, an arm moved "
                         "across the web, the head, a hold's first moment, a second zip on one web); 0.6.9 grown with the "
                         "pull %ld times (%.1f m/s at most); 0.6.10 zips 0.6.9 would have cut or delayed (in a web's first "
                         "0.25 s) %ld, refused (a new web within 0.8 s) %ld, %.0f%% of each air zip at once",
                         q.boosts, q.zip_unknown, q.launches, q.yanks_067, g_zip_grown, g_zip_grown_most, q.yank_early,
                         q.yank_chain, 100.0f * kZipKick);
                    g_zip_grown = 0;
                    g_zip_grown_most = 0;
                }
                if (q.zip_two + q.look_two > 0) {
                    LOGI("vr: 1.0.1 zip: two hands over 10 s: %ld zips by both hands together (of %ld in the air; the second "
                         "hand %.2f s after the first on average, %ld of them caught at the two-hand thresholds %.1f m/s, %.2f m "
                         "only), past his top speed by %.0f m/s at most (one hand %.0f); %ld zips where he looks by both hands "
                         "as one (x%.1f)", q.zip_two, q.boosts, q.zip_two_lag / static_cast<float>(std::max(1L, q.zip_two)),
                         q.zip_two_soft, kYankTogetherSpeed, kYankTogetherTravel, kZipOverTogether, kZipOverMost, q.look_two,
                         kLookBothMore);
                }
                if (q.look_asked + q.look_fist > 0) {
                    const float n = static_cast<float>(std::max(1L, q.look_seen));
                    LOGI("vr: 0.6.11 web zips where he looks over 10 s (option %d): %ld yanks with trigger and then grip, %ld given; "
                         "none: not in the air %ld, a wall held %ld, looking into the wall he was at %ld, no way known %ld; %ld yanks "
                         "with a grip closed before the trigger (the zip along the swing); on average %.1f m/s before, %.1f m/s %.1f s "
                         "after, %.0f deg off his look (%.0f at most)", g_settings.look_zip ? 1 : 0, q.look_asked, q.look_given,
                         q.look_no[kLookNoAir], q.look_no[kLookNoHold], q.look_no[kLookNoWall], q.look_no[kLookNoWorld], q.look_fist,
                         q.look_before / n, q.look_after / n, kLookSeen, q.look_off / n, q.look_off_most);
                }
                if (q.held_far > 0 || q.left_behind[0] + q.left_behind[1] > 0) {
                    // (0.6.9 fix15: and those let go as left far behind: 0.6.8 let every web caught past 65 m go at once)
                    LOGI("vr: 0.6.8 the webs' reach over 10 s (%.0f m): %ld held past the 0.6.7 reach of 50 m, the farthest "
                         "%.1f m from the hand; 0.6.9 let go as left far behind (%.0f m past the catch, %.0f at least) %ld / %ld",
                         kWebReach, q.held_far, q.held_farthest, kLeftBehindPast, kLeftBehindLeast, q.left_behind[0],
                         q.left_behind[1]);
                }
                if (g_voiced[0] + g_voiced[1] + g_unvoiced + g_lone_lines[0] + g_lone_lines[1] > 0) {
                    LOGI("vr: 1.0.2 webs over 10 s: heard as he pulled (the game's recordings, the port's quick way): %ld shots, %ld zips and webs of a fight; by the "
                         "game's own way instead %ld; lines of the game's at a hand with no web of his: %ld pictures left, %ld right: not drawn",
                         g_voiced[0], g_voiced[1], g_unvoiced, g_lone_lines[0], g_lone_lines[1]);
                    g_voiced[0] = g_voiced[1] = g_unvoiced = g_lone_lines[0] = g_lone_lines[1] = 0;
                }
                if (q.shots[0] + q.shots[1] + q.sound_left_out > 0) {
                    LOGI("vr: 0.6.10 the web sound over 10 s: %ld of %ld shots sounded as the web left his hand, the game's "
                         "copy at its swing start left out %ld times", q.sounded, q.shots[0] + q.shots[1], q.sound_left_out);
                }
                if (q.looks[0] + q.looks[1] + q.looks[2] + q.looks[3] > 0) {
                    LOGI("vr: 0.6.8 the webs' looks over 10 s: twirl %ld, straight %ld, wide %ld, whip %ld",
                         q.looks[kWebSetTwirl], q.looks[kWebSetStraight], q.looks[kWebSetWide], q.looks[kWebSetWhip]);
                }
                if (q.air_yanks > 0) {
                    LOGI("vr: 0.6.6 Web Lift over 10 s (the game's skill, level %d of 3: up x%.3f): %ld yanks in the air, %ld "
                         "thrown up faster (%.1f m/s up at most), the skill not read %ld times",
                         q.lift_level, web_lift_rise(q.lift_level), q.air_yanks, q.lifted, q.lift_most, q.lift_unread);
                }
                g_ps = PhysStats{};
                const SpideyStats ss = spidey_stats();
                LOGI("vr: 0.6.4 Spider-Sense over 10 s (%s, %.0f s between): asked %ld times, began %ld, refused by the game's "
                     "own slow motion %ld, made during its rest %ld; the game's sounds played for the port %ld, its slow-"
                     "motion update ran %ld times; the game's clock at %.0f%%",
                     g_settings.spidey_sense ? "on" : "off", g_settings.spidey_sense_cooldown, ss.asked, ss.started,
                     ss.refused, ss.not_ready, ss.sounds, ss.hook_runs, spidey_game_time_scale() * 100.0f);
                LOGI("vr: 0.6.6 Spider-Sense with %s, lasts %d s (0: until he ends it): the stick clicked %ld times, held (the "
                     "serums) %ld, refused by a guard %ld (0.6.8: the stick pushed %ld, a button %ld, a quick-time event, the phone "
                     "or a hold %ld); begun again after the game's own %ld, ended by him or with play %ld (by his click %ld, "
                     "its seconds kept); 0.6.9 counted that 0.6.8 refused: held 0.2-0.4 s %ld, the stick held out %ld (the "
                     "stick refuses only when driven out with the click)",
                     g_settings.spidey_sense_with == kSenseClick ? "the stick's click"
                     : g_settings.spidey_sense_with == kSenseTemple ? "a hand at the temple" : "the thumb rest layer",
                     g_settings.spidey_sense_length, ss.clicks, ss.click_held, ss.click_guarded, ss.guard_stick, ss.guard_button,
                     ss.guard_blocked, ss.again, ss.ended, ss.ended_by_him, ss.click_slow_ok, ss.click_out_ok);
                // 0.6.5 climbing by hand and wall runs: the lead's side (the holds) and climb.h's (the game moved)
                const ClimbLog& cl = g_cl;
                LOGI("vr: climbing over 10 s (climbing %s, wall runs %s, launch x%.1f%s): the tick %ld/%ld, holds taken "
                     "%ld/%ld (%ld/%ld a moment after the press, %ld/%ld near the wall), let go %ld/%ld (%ld throws, the arm at %.1f m/s at most), "
                     "lost %ld/%ld (slipped %ld/%ld, nothing in the world there %ld/%ld); all let go: his place jumped %ld, "
                     "a state of the game's own %ld, out of play %ld, recentred %ld; presses at a surface that took no "
                     "hold: a fight %ld, a web %ld, the phone %ld, the floor he stands on %ld, before the touch said so "
                     "%ld, climbing off %ld; A off the wall %ld, webs pulled off it %ld; held %ld frames (the arm %.0f cm "
                     "from its hold at most); the game's OnWall entered %ld times (%ld with the hands or a run); run "
                     "steps felt %ld, walls met %ld",
                     g_settings.climbing ? "on" : "off", g_settings.wall_run ? "on" : "off", g_settings.climb_launch,
                     g_physics_on ? "" : ", not here: Physics swinging in first person only", cl.ready[0], cl.ready[1],
                     cl.taken[0], cl.taken[1], cl.late[0], cl.late[1], cl.taken_near[0], cl.taken_near[1], cl.let_go[0],
                     cl.let_go[1], cl.throws,
                     cl.arm_most, cl.lost[0], cl.lost[1], cl.slips[0], cl.slips[1], cl.nothing[0], cl.nothing[1],
                     cl.dropped_place, cl.dropped_state, cl.dropped_play, cl.dropped_recentre, cl.no_fight, cl.no_web,
                     cl.no_phone, cl.no_floor, cl.no_touch, cl.no_off, cl.a_off, cl.webs_off, cl.held_frames,
                     cl.held_most * 100.0f, cl.onwall_in, cl.onwall_in_ours, cl.run_steps, cl.wall_hits);
                g_cl = ClimbLog{};
                const ClimbDriveStats cs = climb_drive_stats();
                const ClimbDriveState cst = climb_drive_state();
                LOGI("vr: climbing in the game over 10 s%s: %ld steps (%ld in the air, %ld on a wall, %ld on his feet), "
                     "its OnWall update wrapped %ld (fed %ld), R2 asked %ld; onto the wall asked %ld (yes %ld, no %ld), his "
                     "height told %ld; climbed %.1f m by hand; throws %ld (%.1f m/s at most), pushes off the wall %ld, jumps %ld, clambers %ld (the "
                     "game's own %ld); wall runs %ld (handed to the game's own %ld, over the top %ld, lost %ld; %.1f m run, %.1f "
                     "m/s at most); holds refused %ld, the world's rays %ld, steps at a wall's open edge %ld",
                     cst.works ? "" : " (OFF this run: the last run crashed in a call of it)", cs.steps, cs.air_steps,
                     cs.wall_steps, cs.ground_steps, cs.wraps, cs.fed, cs.presses, cs.attach_asked, cs.attached,
                     cs.attach_no, cs.distance_told, cs.climbed, cs.launches, cs.launch_most, cs.pushes, cs.jumps,
                     cs.clambers,
                     cs.game_clambers, cs.runs, cs.run_handed, cs.run_over, cs.run_lost, cs.run_metres, cs.run_fastest,
                     cs.refused, cs.rays, cs.edges);
                if (cs.run_lost > 0) {
                    LOGI("vr: 1.0.1 wall runs lost over 10 s: %ld of %ld never came onto the game's wall: no wall touched for 0.2 s "
                         "%ld, not taken by the game in time %ld, too slow %ld; the longest %.1f m; asked %ld (no %ld)",
                         cs.run_lost, cs.runs, cs.run_lost_touch, cs.run_lost_late, cs.run_lost_slow, cs.run_lost_metres,
                         cs.attach_asked, cs.attach_no);
                }
            }
            LOGI("vr: his hands against the controllers (the IK's reach), the frames each arm was settled: left %ld frames, "
                 "the wrist %.1f cm off on average (%.1f at most), its line %.0f deg (%.0f); right %ld frames, %.1f cm "
                 "(%.1f), %.0f deg (%.0f)",
                 g_hand_err_n[0], g_hand_err_n[0] ? g_hand_err_sum[0] / g_hand_err_n[0] : 0.0, g_hand_err_most[0],
                 g_hand_err_n[0] ? g_hand_turn_sum[0] / g_hand_err_n[0] : 0.0, g_hand_turn_most[0], g_hand_err_n[1],
                 g_hand_err_n[1] ? g_hand_err_sum[1] / g_hand_err_n[1] : 0.0, g_hand_err_most[1],
                 g_hand_err_n[1] ? g_hand_turn_sum[1] / g_hand_err_n[1] : 0.0, g_hand_turn_most[1]);
            for (int h = 0; h < 2; h++) {
                g_hand_err_sum[h] = g_hand_err_most[h] = g_hand_turn_sum[h] = g_hand_turn_most[h] = 0;
                g_hand_err_n[h] = 0;
            }
            g_ik_body_frames = 0;
            g_ik_turned_most = g_ik_head_off_most = 0;
            for (long& c : g_body_counts) c = 0;
            g_body_from_game = 0;
            g_fall_most = 0;
            g_landings_felt = 0;
            g_landing_fell_most = -1;
            g_tension_frames = 0;
            g_tension_most = 0;
            g_chest_n = 0;
            g_chest_head_sum = g_chest_room_sum = 0;
            g_chest_head_most = g_chest_room_most = 0;
            for (int h = 0; h < 2; h++) {
                g_model_up_n[h] = 0;
                g_model_up_sum[h] = 0;
                g_touch_n[h] = 0;
                g_touch_sum[h] = 0;
                g_touch_most[h] = 0;
                g_ik_bend_n[h] = 0;
                g_ik_bend_sum[h] = 0;
                g_ik_bend_most[h] = 0;
            }
            if (g_gest.leans_back + g_gest.leans_blow > 0) {
                LOGI("vr: 1.0.1 leans in a fight that were no dodge over 10 s: %ld as the body coming back from a blow, %ld within 0.3 s of a "
                     "blow, a landing or a web (dodges %ld)", g_gest.leans_back, g_gest.leans_blow, g_gest.dodges);
            }
            g_gest = GestureCount{};
            g_ik_posed_frames[0] = g_ik_posed_frames[1] = 0;
            g_ik_head_hidden = g_ik_frames = 0;
        }
        g_gc = GameCount{};  // (counted in third person too: each line covers its own 10 s)
        // 0.6.0: each hook's runs at 2, 5 and 15 minutes after the first 3D frame (one that never ran is not reached)
        {
            static int s_runs_told = 0;
            const double played = g_first_3d_at >= 0 ? now - g_first_3d_at : 0.0;
            static const double kAt[3] = {120.0, 300.0, 900.0};
            static const char* const kWhen[3] = {"after 2 minutes of play", "after 5 minutes of play",
                                                 "after 15 minutes of play"};
            if (s_runs_told < 3 && played >= kAt[s_runs_told]) guest::report_runs(kWhen[s_runs_told++]);
        }
        // 0.6.0: once a minute, the process's memory (resident) and the runtime's lines this log kept
        static int s_ticks = 0;
        if (++s_ticks % 6 == 0) {
            long pages_total = 0, pages_resident = 0;
            if (FILE* f = std::fopen("/proc/self/statm", "r")) {
                if (std::fscanf(f, "%ld %ld", &pages_total, &pages_resident) != 2) pages_total = pages_resident = 0;
                std::fclose(f);
            }
            const double page_mb = static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
            LOGI("vr: memory %.0f MB resident (%.0f MB mapped); the runtime's lines: %ld kept here, %ld left to logcat; "
                 "frame %ld, %.0f s since the first 3D frame", pages_resident * page_mb, pages_total * page_mb, log_foreign_lines(),
                 log_foreign_dropped(), g_frames, g_first_3d_at >= 0 ? now - g_first_3d_at : 0.0);
        }
    }
}

}  // namespace

bool on_load(JavaVM* vm, JNIEnv* env) {
    g_vm = vm;
    g_view_choice = g_settings.view == 1 ? 2 : 0;
    g_big_screen = g_view_choice == 2;
    g_gl_lib = global_class(env, "com/gameloft/glf/GL2JNILib");
    g_gl_activity = global_class(env, "com/gameloft/glf/GL2JNIActivity");
    g_hid_bridge = global_class(env, "com/gameloft/android/ANMP/GloftASHM/GLUtils/controller/NativeBridgeHIDControllers");
    g_std_hid = global_class(env, "com/gameloft/android/ANMP/GloftASHM/GLUtils/controller/StandardHIDController");
    g_revived = global_class(env, "com/redmemories/asm2/Revived");
    g_opts = global_class(env, "io/github/moistman42069/tasm2revr/vr/InGameOptions");
    if (g_opts != nullptr) {
        const auto method = [&](const char* name, const char* sig) {
            jmethodID m = env->GetStaticMethodID(g_opts, name, sig);
            if (m == nullptr) {
                env->ExceptionClear();
                LOGW("vr: InGameOptions.%s%s not found", name, sig);
            }
            return m;
        };
        g_opts_open = method("open", "()Z");
        g_opts_close = method("close", "()V");
        g_opts_input = method("input", "(FFZZI)I");
        g_opts_render = method("render", "(Ljava/nio/ByteBuffer;)Z");
        g_opts_note = method("renderNote", "(Ljava/lang/String;Ljava/nio/ByteBuffer;)Z");
        g_opts_setup = method("openSetup", "()Z");                              // 0.6.9 (menus K)
        g_opts_calib = method("calibration", "(IFFFLjava/lang/String;)V");      // 0.6.9 (menus F)
        g_opts_say = method("status", "(Ljava/lang/String;Ljava/lang/String;)V");  // 1.0.1 (item 70, vr/menu_link.h)
        g_opts_table = method("table", "(Ljava/lang/String;)Ljava/lang/String;");  // 1.0.1 (item 82)
        g_opts_keep = method("keep", "(Ljava/lang/String;Ljava/lang/String;)Z");   // 1.0.1 (item 69)
    }
    // 0.6.4 the phone's screen and the port's own sounds
    g_phone_cls = global_class(env, "io/github/moistman42069/tasm2revr/vr/PhoneUi");
    g_sound_cls = global_class(env, "io/github/moistman42069/tasm2revr/vr/VrSound");
    g_web_sound_cls = global_class(env, "io/github/moistman42069/tasm2revr/vr/WebSound");  // 1.0.2
    g_house_cls = global_class(env, "io/github/moistman42069/tasm2revr/vr/HouseFile");  // 1.0.1 (item 107)
    {
        const auto find = [&](jclass cls, const char* name, const char* sig) -> jmethodID {
            if (cls == nullptr) return nullptr;
            jmethodID m = env->GetStaticMethodID(cls, name, sig);
            if (m == nullptr) {
                env->ExceptionClear();
                LOGW("vr: the phone's %s%s not found", name, sig);
            }
            return m;
        };
        g_ph_open = find(g_phone_cls, "open", "()Z");
        g_ph_wake = find(g_phone_cls, "wake", "()V");
        g_ph_close = find(g_phone_cls, "close", "()V");
        g_ph_game_closed = find(g_phone_cls, "gameClosed", "(Z)V");
        g_ph_status = find(g_phone_cls, "status", "(Ljava/lang/String;)V");
        g_ph_options = find(g_phone_cls, "optionsChanged", "()V");
        g_ph_summary = find(g_phone_cls, "summary", "()Ljava/lang/String;");
        g_ph_input = find(g_phone_cls, "input", "(FFZZI)I");
        g_ph_render = find(g_phone_cls, "render", "(Ljava/nio/ByteBuffer;)Z");
        g_ph_game_opened = find(g_phone_cls, "gameOpened", "()V");
        g_ph_game_closing = find(g_phone_cls, "gameClosing", "(Z)V");
        g_ph_selfie = find(g_phone_cls, "selfie", "()Z");
        g_ph_zoom = find(g_phone_cls, "zoom", "()I");
        g_ph_photo = find(g_phone_cls, "photo", "(Ljava/nio/ByteBuffer;IIZ)V");
        g_ph_map_frame = find(g_phone_cls, "mapFrame", "(FF[F)Z");                    // 1.0.1 (item 23)
        g_ph_map_pixels = find(g_phone_cls, "mapPixels", "()Ljava/nio/ByteBuffer;");
        g_ph_crime = find(g_phone_cls, "crimeAlert", "(ZFFFI)V");
        g_ph_crime_reached = find(g_phone_cls, "crimeReached", "(I)V");  // 1.0.1 (item 53)
        g_ph_trophies = find(g_phone_cls, "trophies", "(Ljava/lang/String;)V");  // 1.0.1 (item 102)
        g_ph_trophy_card = find(g_phone_cls, "trophyCard", "(Ljava/lang/String;III)V");

        g_sound_play = find(g_sound_cls, "play", "(Ljava/lang/String;F)V");
        g_sound_hold = find(g_sound_cls, "hold", "(Z)V");
        g_sound_wind = find(g_sound_cls, "wind", "(FF)V");  // 1.0.1 (item 67)
        g_sound_jet = find(g_sound_cls, "jet", "(FFF)V");   // 1.0.1 (item 80; left, right, rate)
        g_sound_ears = find(g_sound_cls, "play", "(Ljava/lang/String;FF)V");  // 1.0.1 (item 97)
        if (g_web_sound_cls != nullptr) g_web_sound_play = find(g_web_sound_cls, "play", "(IF)Z");  // 1.0.2
        game_sound_voice(&web_voice);
    }
    g_menu.set_card(&note_card);
    // 0.6.4 GameHooks (ours, in the game's process): the stall watchdog's clock, and its lines into this log (the
    // activity's pause/resume/focus and a stalled game thread's Java stack)
    g_hooks = global_class(env, "io/github/moistman42069/tasm2revr/vr/GameHooks");
    if (g_hooks != nullptr) {
        g_fid_hooks_frame = env->GetStaticFieldID(g_hooks, "lastFrame", "J");
        if (g_fid_hooks_frame == nullptr) env->ExceptionClear();
        JNINativeMethod note[] = {{"note", "(Ljava/lang/String;)V", reinterpret_cast<void*>(&j_hooks_note)}};
        if (env->RegisterNatives(g_hooks, note, 1) != JNI_OK) {
            env->ExceptionClear();
            LOGW("vr: GameHooks.note not registered: its lines stay out of this log");
        }
    }

    const char* lib = "com/gameloft/glf/GL2JNILib";
    const char* bridge = "com/gameloft/android/ANMP/GloftASHM/GLUtils/controller/NativeBridgeHIDControllers";
    g_nat.step = reinterpret_cast<decltype(g_nat.step)>(host_native(lib, "step"));
    g_nat.resize = reinterpret_cast<decltype(g_nat.resize)>(host_native(lib, "resize"));
    g_nat.init = reinterpret_cast<decltype(g_nat.init)>(host_native(lib, "init"));
    g_nat.init_gl = reinterpret_cast<decltype(g_nat.init_gl)>(host_native(lib, "initGL"));
    g_nat.touch = reinterpret_cast<decltype(g_nat.touch)>(host_native(lib, "touchEvent"));
    g_nat.key_down = reinterpret_cast<decltype(g_nat.key_down)>(host_native(lib, "OnKeyDown"));
    g_nat.key_up = reinterpret_cast<decltype(g_nat.key_up)>(host_native(lib, "OnKeyUp"));
    g_nat.hid_event = reinterpret_cast<decltype(g_nat.hid_event)>(host_native(bridge, "NativeHandleInputEvents"));
    g_nat.hid_connected = reinterpret_cast<decltype(g_nat.hid_connected)>(host_native(bridge, "NativeControllerConnected"));
    g_nat.hid_disconnected =
        reinterpret_cast<decltype(g_nat.hid_disconnected)>(host_native(bridge, "NativeControllerDisconnected"));
    if (g_nat.step == nullptr || g_nat.resize == nullptr || g_gl_lib == nullptr) {
        LOGE("vr: the game's step or resize is not in the runtime's table: VR is off");
        return false;
    }
    JNINativeMethod methods[] = {
        {"step", "()V", reinterpret_cast<void*>(&j_step)},
        {"resize", "(II)V", reinterpret_cast<void*>(&j_resize)},
        {"init", "()V", reinterpret_cast<void*>(&j_init)},
        {"initGL", "()V", reinterpret_cast<void*>(&j_init_gl)},
    };
    const int count = (g_nat.init != nullptr && g_nat.init_gl != nullptr) ? 4 : 2;
    if (env->RegisterNatives(g_gl_lib, methods, count) != JNI_OK) {
        env->ExceptionClear();
        LOGE("vr: RegisterNatives failed: VR is off");
        return false;
    }
    LOGI("vr: step, resize%s are the port's; touch %s, controller %s", count == 4 ? ", init, initGL" : "",
         g_nat.touch ? "yes" : "no", g_nat.hid_event ? "yes" : "no");
    return true;
}

}  // namespace tvr::vr
