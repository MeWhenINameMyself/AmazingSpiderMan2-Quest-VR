// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the player's options, as the launcher saved them (files/vr_settings.txt, key=value lines; the
// launcher's Options page writes it, LauncherActivity.java). Read once as the game starts.
#pragma once

#include <string>

namespace tvr {

struct Settings {
    // View
    int view = 0;                  // 0 3D (the game around you), 1 big screen (the game on a screen in a room)
    int camera = 1;                // 3D: 0 third person (the game's camera), 1 first person (Spider-Man's eyes; third
                                   // person by itself where his head is not found)
    float world_scale = 100.0f;    // the game's units in a metre (it builds in centimetres)
    bool level_horizon = true;     // the camera's tilt left to the head: the horizon stays level
    bool body_fade = true;         // first person: his own head and neck at the eyes left out whole (0.6.8: no dither)
    bool lens_outline = true;      // 0.6.9 first person: his mask's lenses' black frames left out at the eyes (0: 0.6.8's)
    bool low_fade = true;          // 0.6.9 first person: his lower body fades softly near the eyes (0: 0.6.8's, none)
    // 0.6.10 (body64) first person: his arms the player's in every frame his body is drawn (never eased in from the game's
    // arm, a lost hand held as long as it is lost, his body known through a fast move); 0: 0.6.9's (gl/skin_ik.h)
    bool arms_always = true;
    // 0.6.10 (body64) first person: the game never culls his model (its own box, not where his body is drawn: he vanished
    // as the eyes stood ahead of his head joint); 0: the game's culling (vr/player.h player_model_culling)
    bool body_always = true;
    // 0.6.10 (body64) first person: all of his body and every character fade out near each eye by one ordered dither (the
    // Jak and Daxter port's), his head still left out; 0: 0.6.9's hard cuts (gl/head_cut.h near_fade_*)
    bool near_fade = true;
    // 0.6.0 first person: 1 his whole body follows you (full-body IK, the view on his head), 0 the view on his neck,
    // turning with your head only (moving your head does not move it), his body the game's own (no IK)
    int fp_body = 1;
    bool neck_closed = true;
    // 0.6.11 first person, what of his body you see (gl/skin_ik.h parts_show_*): 0 whole body, 1 arms and torso, 2 arms and
    // legs, 3 arms only, 4 legs only; 1.0.0: 5 torso and legs, 6 torso only, 7 hands only, 8 none (his shadow only). Live.
    int body_parts = 0;
    // 0.6.2 the game's cutscenes: 0 around you in 3D (its cutscene cameras in stereo, the head free to look round: the
    // engine's camera hung at the cutscene's, his body the game's), 1 on a screen fixed in the room (0.6.1's). Live.
    int cutscenes = 0;
    // 1.0.0 (hud74, the owner: "add a toggle to disable subtitles ... disable it by default"): the game's spoken lines written
    // on its HUD (cutscenes, the radio, the thugs, the people); off: only heard. The talk boxes that wait for A stay. Live.
    bool subtitles = false;
    float screen_distance = 2.4f;  // the big screen (menus, cutscenes on a screen, and the big-screen view)
    float screen_width = 2.8f;
    // 0.6.9 (menus G, xr/stage.h; the owner: the menus, the intro and the loading as a proper VR presentation that never
    // freezes or goes black): the game's 2D (its intro, title, menus, loading, the pause, a cutscene on the screen, the big
    // screen) in a calm lit place all round (the headset's cube layer, drawn at the display's rate even while the game
    // loads), on a screen curved about the eyes (a cylinder layer; the pointer meets it there). Live; false: 0.6.8's way
    // (black round a flat screen).
    bool menu_room = true;
    bool screen_curve = true;
    // 0.6.10 (vis67, vr/dark_cover.h): the game's own picture black (its first cutscene's ~5 s opening, a fade) laid over the
    // calm place and cross-faded, and 3D begun after the calm place alone faded in over it: never a black world. Live;
    // false: 0.6.9's (the game's black as it is)
    bool dark_stage = true;
    float hud_distance = 1.5f;     // the game's HUD in 3D: a sheet ahead
    float hud_width = 1.25f;
    // 0.6.1 the game's minimap: 0 shown near an objective (hidden while swinging far from one), 1 on the wrist (turn
    // its underside to you and look at it), 2 always on the HUD (the game's own)
    int minimap = 0;
    // Performance
    int resolution = 120;          // 0.6.6: per cent; 100: the eyes' pictures the size the headset asks for, dot for dot (gl/scene_size.h eyes_scene_size); 0.6.7 (the owner): up to 200, changed at once in the VR menu; 0.6.8: 110 the default (150 cost 33 ms of GPU a frame, over the smoother frames' 27.78); 0.6.9: 120 (the anti-aliasing on the chip and the scene's foveation pay for it)
    float refresh = 72.0f;         // the headset's refresh rate (Hz)
    int foveation = 3;             // 0 off .. 4 highest (with dynamic foveation: the most it goes to)
    bool foveation_dynamic = true; // foveation raised only while frames run late, lowered again when they are on time
    bool boost = true;             // (0.3.0's key, read when cpu_level/gpu_level are not saved)
    int cpu_level = 3;             // 0 power saving, 1 sustained low, 2 sustained high, 3 boost (XR_EXT_performance_settings)
    int gpu_level = 3;
    int sharpen = 2;               // 0 off, 1 normal, 2 strong (0.6.5: the default)
    // 0.6.8 (perf44; the owner: crisp, never blurry): anisotropic filtering on the game's mipmapped textures (1 off, 2,
    // 4, 8, 16; gl_layer set_anisotropy), and the headset picks the eyes' layer's filter (XR_META_automatic_layer_filter:
    // the sharpening and quality super-sampling only where they help, none while the GPU is short). Both at once.
    int anisotropy = 4;
    bool layer_filter = true;
    // 0.6.9 (msaa; the owner's 0.6.8: "still too blurry ... grainy"): the game's 4x MSAA resolved on the chip (gl_layer
    // set_scene_msaa), and with it the 3D scene foveated itself (set_scene_fov). Both at once; false: 0.6.8's way.
    bool scene_msaa = true;
    bool scene_fov = true;
    // 0.6.9 (multiview R3; the owner: the best picture and performance on the Quest 3): each eye drawn with its own
    // off-axis frustum, the scene's pictures made only as wide as the columns an eye is handed (no columns drawn that
    // no eye sees: a fifth of the scene's dots). Live (the scene's pictures made again between two frames); false:
    // 0.6.8's way (one frustum for both eyes, drawn wider than handed).
    bool eye_frustum = true;
    // 0.6.9 (multiview R2; the owner: the best performance and picture on the Quest 3): the 3D scene's draws given to the
    // graphics chip ONCE for both eyes (gl_layer set_multiview: GL_OVR_multiview2). At once; what cannot be drawn so is
    // drawn eye after eye, as false (0.6.8's way) draws all of it. multiview_depth: how the anti-aliased scene's two
    // layers are kept, 0 resolved on the chip, 1 exact (multisampled in memory, resolved by the game's own blit: slower);
    // a way the headset does not prove tries the other by itself. 0.6.10: the depth that comes out of the layers is proven
    // and checked in play too (the hands' touch, the phone behind his fingers, SpaceWarp and the game's fog read it).
    bool multiview = true;
    int multiview_depth = 0;
    bool shared_shadows = true;    // the shadow map drawn once for both eyes (the right eye's replay skips it)
    // 0.6.0: smoother motion (Application SpaceWarp): 0 off (not set up at all), 1 on, 2 by itself (on while the game's
    // frames are late for the display, off when they fit). Read as the game starts.
    int space_warp = 2;
    // 0.6.9 (warp_objects; the owner: "cars, people and his webs judder"): with smoother motion on, the game's people and cars
    // move as themselves in the headset's made frames (gl_layer set_warp_objects, SpaceWarp's pass of them); false: 0.6.8's
    // way (they move as the world behind them). At once.
    bool warp_objects = true;
    // 0.6.10 (opt65, game_code_fast "Faster game code"): parts of the game's own code done by the port with the same result
    // and the same memory (vr/ui_search.h: its UI's tree search, proven against the game's own code; checked live); false:
    // the game's own code, 0.6.9's way. At once.
    bool game_code_fast = true;
    bool profile = false;          // 0.6.0: where the game's frame time goes, sampled into the log for its first minutes (0.6.11: off)
    // the game's own profile values (GameOptions_Android.json), handed to it as it reads them (game/game_options.cpp)
    bool unlock_all = false;
    int shadows = 1;               // 0 off, 1 on, 2 on but off while swinging (the game's top phone profiles)
                                   // 0.6.11 (x68): On, his shadow whole while he swings too (run21: none in 258 of 327 swinging frames)
    // 1.0.0 (shad74; gl/sun_shadow.h; the owner's videos: big stair-steps): the sun's shadows on the city: 0 the game's own,
    // 1 smooth edges, 2 and a map twice as fine (2048), 3 four times (4096). At once.
    int shadow_quality = 2;
    bool people_shadows = true;    // pedestrians', enemies' and mission characters' shadows
    int detail_distance = 2;       // 0.6.2 default far (the owner: render distance off). 0 near, 1 the game's own, 2 far (Culler_ClipDistance and the streaming LOD ranges)
    int view_distance = 1;         // 0 the game's own (4 km), 1 far (5 km, its top profiles') (CameraFarValue)
    // 0.6.5 (the owner: people, cars and everything seen from afar, e.g. from a skyscraper; off by default, instant): people
    // and cars kept twice as far, first person keeps small things 4x as far as the game's camera, third person draws all
    // half as far again (render_distance.h; game_options.cpp render_distance_step). LIVE: applied at the next step.
    bool max_distance = false;
    // 0.5.0: the game's camera FOV times this (FovReductionFactorGround/Air; 1 = its own): it draws (culls) a wider
    // view than its camera's, so looking round in the headset does not find buildings and sky missing at the edges.
    float game_fov = 1.5f;
    int crowds = 0;                // 0 light (0.6.0 default: the processor is the limit), 1 the game's own, 2 busy
    int effects = 1;               // 0 reduced, 1 full (particles: SP_Ratio, SP_RemoveLevel)
    bool show_perf = false;        // a small line low in the view: frames a second, the frame's time, frames missed
    // Controls
    bool left_handed = false;      // the pointer and the right-hand actions on the left
    float deadzone = 0.15f;
    int turn = 0;                  // 0 smooth, 1 snap
    float turn_speed = 1.0f;       // smooth turning
    float snap_degrees = 45.0f;
    bool move_by_head = true;      // first person: the stick moves where you look
    bool gestures = true;          // punches and web shots
    bool head_dodge = true;        // a quick lean or duck dodges
    bool palm_counter = true;      // in a fight, an open palm pushed out counters (Y)
    bool web_taps = true;          // 0.6.9: in a fight every quick tap of a trigger is a web shot of that hand (web_taps.h)
    float punch_speed = 2.0f;      // m/s a fist must be thrown at to count (Arkham Shadow's)
    // 0.6.5 how fast his blows land (combat_speed.h; the owner: "a punch or swing gesture must land and register as soon
    // as it is made"): 0 "The game's own", 1 "Fast", 2 "Instant" (the default). First person; above 0 a punch also goes
    // to the game as it counts (MotionSettings.punch_early)
    int combat_speed = 2;
    bool swing_steer = true;       // the web hand steers a swing
    // 0.6.4 swinging (the owner's 0.6.3 test): 0 "Physics" (the default: a trigger shoots the web, it attaches, a pull of
    // that hand toward you swings on it; never a jump), 1 "The game's own" (0.6.3 exactly: the trigger jumps and swings)
    int swing_style = 0;
    // 0.6.4 where a web holds: 0 "Anywhere" (the game's own: in the air, the sky included), 1 "Buildings only" (it must
    // hit something within reach, or it falls away; 0.6.5 the default, the owner: webs attach to the buildings)
    int web_attach = 1;
    bool swing_zip = true;         // 0.6.4 Physics: a strong yank on a web that holds throws him to it
    bool look_zip = true;          // 0.6.11 Physics: trigger, then that hand's grip too, and a yank: thrown where he looks
    bool swing_boost = true;       // 0.6.4 Physics: a swing gains a little each time (off: as high as he came from)
    // 0.6.5 Physics (the owner: "more weight, more speed, and web-zip strength"; swing_physics.h): how heavy he hangs,
    // how much a swing gains and the fastest he goes, how hard a yank (a zip, a launch off a wall) throws him; 1 as 0.6.4
    float swing_weight = 1.0f;
    float swing_speed = 1.0f;
    float zip_strength = 1.0f;
    // 0.6.5 Physics, first person (climb.h; the owner: "when gripping at a wall the hand properly latches on and you can
    // climb", "if swinging and you hit a wall, you wall run on it and keep momentum"): climbing with the hands, wall runs,
    // how hard a throw off a wall launches him
    bool climbing = true;
    bool wall_run = true;
    float climb_launch = 1.0f;
    // 0.6.4 the Spider-Sense (on by default since 0.6.5; spidey_sense.h): the game slowed down for a while
    bool spidey_sense = true;
    // 0.6.6 how he uses it (1 a short click of the left stick, 0 an open hand held at the temple: 0.6.5's way, 2 the left
    // thumb on its rest and the right stick up) and how long it lasts (seconds; 0 until he ends it; 3 was 0.6.5's)
    int spidey_sense_with = 1;
    int spidey_sense_length = 5;
    float spidey_sense_cooldown = 20.0f;  // seconds from its start
    // 0.6.5 (reach_prompts.h; first person): where the game shows a button to talk, help, look or lift, an open hand reached
    // out and held there (both hands to lift) presses it; at a Web Catapult's launch point, both fists pulled back and opened
    bool reach_prompts = true;
    bool slingshot = true;
    bool hit_stop = true;          // 0.6.5 (hit_stop.h): a hard punch freezes the world for a split second as it lands
    bool air_flip = true;          // 0.6.1: hold A in the air to flip (never on the ground)
    bool phone_shadow = true;
    bool phone_menus = true;       // 0.6.2: the phone behind the hip (the grip there takes it out: the game's menu)
    float phone_width = 0.18f;     // metres: the phone's length (0.6.4; 0.6.3: the flat menu's, 0.30)
    // 0.6.9 the Camera's selfie lens live: Spider-Man drawn into its picture every frame, the eyes' own frames (gl_layer
    // set_lens), the world behind him from a frame drawn without him now and then. Off: 0.6.8's (a whole frame from the
    // lens now and then, only standing still). Live.
    bool selfie_live = true;
    // The hands
    bool hand_touch = true;        // they stop at what the game drew and the fingers curl over it
    // Haptics (as the owner's other ports: all of it, its strength, and each kind)
    bool haptics = true;
    float haptic_strength = 1.0f;  // 0..1.5
    bool haptic_combat = true;     // punches landing, blows taken, web shots
    // 0.6.5 (threat_feel.h): first person, the Spider-Sense warning and the blows taken in the hand on their side, two
    // pulses in both for behind (off: both hands the same, whatever the side)
    bool haptic_direction = true;
    bool haptic_swing = true;      // the web catching, its pull while you swing, letting go
    bool haptic_touch = true;      // the hands touching a surface
    bool haptic_menu = true;       // the pointer and the phone's taps
    bool haptic_sound = true;      // 0.6.3: the game's big sounds (blasts, crashes), in play and in cutscenes
    // 0.6.5 (event_feel.h): first person, the game's own events: a pay phone ringing for him (his phone hand), a quick-time
    // event won or lost, an interaction, the alarm, a mission failed, a super combo, a blast near him on its side
    bool haptic_events = true;
    int eye_test = 0;              // 0.6.3: 0 off; 1 the left eye's picture in both; 2 its view drawn twice; 3 the right's
                                   // picture in both; 4 the game's own, nothing done to it; 0.6.4: 5 each eye's own
                                   // frustum (0.6.3's way; 0 is now the game's frustum from each eye's place)
    // Comfort and help
    bool hints = true;             // short notes the first times something is new
    // 0.6.9 (menus K+F; the owner's items K, the Titanfall 2 VR-style first run, and F, body calibration): the VR setup
    // (InGameOptions.java's setup: comfort, standing or seated, the comfort choices, the dominant hand, the body's size,
    // the controls, a short practice) opens by itself in the headset until it is done (or closed); VR menu > Comfort >
    // Run the VR setup reopens it. play_stance 0 standing (the crouch from the measured eye height), 1 seated (the eyes at
    // the recentre are his standing eyes). body_eye: the eyes over the floor standing, body_span: the wrists apart in a
    // T (m; 0 not measured: the arm's reach learned, the crouch from the recentre, as 0.6.8).
    bool setup_done = false;
    int play_stance = 0;
    float body_eye = 0.0f;
    float body_span = 0.0f;
    bool vignette = false;         // the view narrows while the camera turns or moves fast
    float vignette_strength = 0.5f;
    bool snap_blink = true;        // a snap turn blinks

    std::string folder;            // the external files folder (the log)
    std::string data_folder;       // the internal files folder (this file, the hints already shown)
};

extern Settings g_settings;

void settings_load();
// A one-time note (hints): true the first time `key` is asked, then never again (remembered across runs).
bool first_time(const char* key);

}  // namespace tvr
