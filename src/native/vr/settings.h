// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the player's options, as the launcher saved them (files/vr_settings.txt, key=value lines; the
// launcher's Options page writes it, LauncherActivity.java). Read once as the game starts.
#pragma once

#include <algorithm>
#include <string>

namespace tvr {

struct Settings {
    // Characters and suits
    // 1.0.1 (item 69, vr/suits.h): the suit chosen in the VR menu, by its key in assets/suits.txt ("" the game's shop's). Live.
    std::string suit;
    // City
    // 1.0.1 (item 72, vr/city_clock.h, gl/day_look.h), live: the hour's light in the city: 0 the game's own, 1 morning, 2 noon,
    // 3 sunset, 4 night, 5 the hour chosen, 6 a day in 24 minutes from that hour on; the hour, and the day of the week (0 Monday)
    int city_time = 0;
    int city_hour = 12;
    int city_day = 0;
    // ... and by night of that hour (gl/night_city.h), live: rooms with their light on; the painted sun and its shadows gone
    bool night_windows = true;
    bool night_no_sun = true;
    // Mods (1.0.1, item 68, vr/mods.h): the ones switched off, their keys between commas (",a,b,"; from the lines "mod.<key>=0"),
    // live; and the list of the game's pictures' names written as they come (picture_names.txt), from the next start
    std::string mods_off;
    bool picture_names = false;
    // View
    int view = 0;                  // 0 3D (the game around you), 1 big screen (the game on a screen in a room)
    int camera = 1;                // 3D: 0 third person (the game's camera), 1 first person (Spider-Man's eyes; third
                                   // person by itself where his head is not found)
    float world_scale = 100.0f;    // the game's units in a metre (it builds in centimetres)
    // 1.0.1 (item 76, vr/view_place.h; VR menu > Height and view), centimetres, live: first person's eyes higher or lower and
    // farther ahead of his head; third person's camera farther back and higher than the game's
    float eye_raise = 0.0f;
    float view_forward = 0.0f;
    float cam_back = 0.0f;
    float cam_up = 0.0f;
    int sprint = 1;                // 1.0.1 (item 98, sprint.h): the stick all the way for a moment = he sprints; 0 the game's own rule
    int ear_sound = 1;             // 1.0.1 (item 97): the game's 3D sound is heard from his real head; 0 from the game's camera
    int steady_view = 2;           // 1.0.1 (item 96, steady_view.h): the view held still: 0 off, 1 in fights, 2 in fights and on his feet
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
    // 1.0.1 (item 38, the owner: the pointer on his right hand while an NPC talks, "lets get rid of that ... for immersion"):
    // the HUD pointer's ray and dot drawn in a quest's talk too (A and Menu carry the talk; the touch works either way). Live.
    bool talk_pointer = false;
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
    int minimap = 1;               // 1.0.1 (the owner): the wrist by default
    // Performance
    int resolution = 120;          // 0.6.6: per cent; 100: the eyes' pictures the size the headset asks for, dot for dot (gl/scene_size.h eyes_scene_size); 0.6.7 (the owner): up to 200, changed at once in the VR menu; 0.6.8: 110 the default (150 cost 33 ms of GPU a frame, over the smoother frames' 27.78); 0.6.9: 120 (the anti-aliasing on the chip and the scene's foveation pay for it)
    float refresh = 72.0f;         // the headset's refresh rate (Hz)
    int foveation = 3;             // 0 off .. 4 highest (with dynamic foveation: the most it goes to)
    // 1.0.1 (items 49, 50): "auto" in the file (the default): Resolution, Foveation, Texture detail far away and the
    // game's graphics profile chosen by the headset model (vr/clarity.h clarity_auto; settings.cpp puts the model's value
    // in the field above/below, so everything that reads it runs as before); false: the player's own value.
    bool resolution_auto = true;
    bool foveation_auto = true;
    // 1.0.1 (items 49, 50): the textures' mip level bias on the game's mipmapped textures (gl_layer set_lod_bias:
    // GL_QCOM_texture_lod_bias, where the driver offers it; the log says): negative = sharper far away. 0 the game's own.
    float lod_bias = 0.0f;
    bool lod_bias_auto = true;
    // 1.0.1 (item 49): the game's graphics profile (Options.java GAME_PROFILE; the launcher writes the runtime's
    // _userpreferedprofile.dat before the game starts): 1 Sharp (the Quest 3's), 0 the game's own for this chip.
    int game_profile = 1;
    bool game_profile_auto = true;
    std::string headset_device, headset_model;  // 1.0.1: Android's ro.product.device / ro.product.model (the log)
    bool foveation_dynamic = true; // foveation raised only while frames run late, lowered again when they are on time
    // 1.0.1 (item 54): with it, foveation off while the GPU has room (vr/clarity.h fov_step_room); "auto" (the default) by the
    // headset model: On on a Quest 3 / 3S, Off elsewhere
    bool fov_room = false;
    bool fov_room_auto = true;
    bool boost = true;             // (0.3.0's key, read when cpu_level/gpu_level are not saved)
    int cpu_level = 3;             // 0 power saving, 1 sustained low, 2 sustained high, 3 boost (XR_EXT_performance_settings)
    int gpu_level = 3;
    int sharpen = 2;               // 0 off, 1 normal, 2 strong (0.6.5: the default)
    // 0.6.8 (perf44; the owner: crisp, never blurry): anisotropic filtering on the game's mipmapped textures (1 off, 2,
    // 4, 8, 16; gl_layer set_anisotropy), and the headset picks the eyes' layer's filter (XR_META_automatic_layer_filter:
    // the sharpening and quality super-sampling only where they help, none while the GPU is short). Both at once.
    int anisotropy = 4;
    bool anisotropy_auto = true;   // 1.0.1 (item 54): "auto" (the default): by the headset model (vr/clarity.h: 8 on a Quest 3 / 3S)
    // 1.0.1: off by default: with the chip 85 to 91% busy the headset's own pick leaves the sharpening out in play
    bool layer_filter = false;
    // 1.0.1 (item 54): Headset smoothing: the compositor's super-sampling (0 off, 1 normal, 2 quality); "auto" (the default)
    // by the headset model (vr/clarity.h: Quality on a Quest 3S, Normal on a Quest 3, Off elsewhere)
    int super_sampling = 0;
    bool super_sampling_auto = true;
    bool turn_sharp = true;        // 1.0.1: the picture as sharp while the head turns as while it is still (gl/scene_size.h SpareView)
    int warp_detail = 0;           // 1.0.1 (item 54): Smoother motion's motion images at the runtime's size x 1 / 1.5 / 2 (0 / 1 / 2), next start
    int edge_margin = 1;           // 1.0.1 (item 54): 1 Auto (4.5 degrees to spare while the head is really still), 0 always 6 (1.0.0's)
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
    // 1.0.1 (item 59 B; gl/twin_look.h; both with multiview): the edges of cut-out textures and his body's near fade by the
    // dot's four samples (false: by whole dots, 1.0.0's), and reflections and highlights from each eye's own place (false:
    // the eyes' middle in both, 1.0.0's). At once.
    bool smooth_cuts = true;
    bool eye_reflections = true;
    bool shared_shadows = true;    // the shadow map drawn once for both eyes (the right eye's replay skips it)
    // 0.6.0: smoother motion (Application SpaceWarp): 0 off (not set up at all), 1 on, 2 by itself (on while the game's
    // frames are late for the display, off when they fit). Read as the game starts.
    int space_warp = 2;
    // 0.6.9 (warp_objects; the owner: "cars, people and his webs judder"): with smoother motion on, the game's people and cars
    // move as themselves in the headset's made frames (gl_layer set_warp_objects, SpaceWarp's pass of them); false: 0.6.8's
    // way (they move as the world behind them). At once.
    bool warp_objects = true;
    // 1.0.1 (item 107, warp_edges "Clean edges in motion"): with smoother motion on, thin things and edges move as themselves in
    // the made frames (space_warp.h kWarpEdgeNearer: the nearest of five looks at the depth); false: 1.0.0's way. At once.
    bool warp_edges = true;
    // 0.6.10 (opt65, game_code_fast "Faster game code"): parts of the game's own code done by the port with the same result
    // and the same memory (vr/ui_search.h: its UI's tree search, proven against the game's own code; checked live); false:
    // the game's own code, 0.6.9's way. At once.
    bool game_code_fast = true;
    // 1.0.1 (perf76, gl_layer set_program_cache; sweep row 11: steps of up to 840 ms as programs are made after cutscenes):
    // each program the game links kept as the driver's binary in the app's cache folder and linked from it next time (a
    // refused one from its source). false: every program from its source, 1.0.0's way. At once (from the next link).
    bool program_cache = true;
    // 1.0.1 (perf87, gl_layer set_lean_gl "Fewer graphics calls"): what the graphics driver need not be told is not sent (each
    // uniform went to it two or three times a frame): the same pictures, less of the game thread's time. false: 1.0.0's way. At once.
    bool lean_gl = true;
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
    // 1.0.1 (item 19; the owner: far people "at a low frame rate"): how often far people's animation steps (far_people.h):
    // 0 thinned (1.0.0's Light), 1 the game's own, 2 smooth (every frame to 80 m); live (game_options far_people_step)
    int far_people = 2;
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
    bool fight_long_web = true;    // 1.0.1 (session 93): a trigger held past the enemies is a long web, out of the fight (web_hold.h)
    bool web_taps = true;          // 0.6.9: in a fight every quick tap of a trigger is a web shot of that hand (web_taps.h)
    // 1.0.1 (item 51, VR-first combat; combat_contact.h, combat_moves.h, combat_marks.h), each On by default, Off = 1.0.0's:
    bool combat_contact = true;    // his fist meets the enemy's body: the contact (the hit's place for the effects), and a short blow that meets him counts
    bool counter_strike = true;    // a blow or a block toward the attacker the Spider-Sense warns of counters (Y); both forearms up then blocks
    bool finisher_motion = true;   // the finisher prompt takes a fitting motion: both fists slammed down, a heavy blow, an uppercut, a hammer blow
    bool combat_prompts = true;    // in the world, on the enemies: the next blow's arrow, the counter cue on the attacker
    bool test_recorder = true;     // 1.0.1 (item 88, recorder.h): every frame's head, hands, buttons and state beside the log
    bool fight_colours = true;     // 1.0.1 (item 83, combat_colours.h): the arrows and circles in the character's colours; off: the next two
    int arrow_colour = 1;          // 0 white 1 cyan 2 blue 3 green 4 yellow 5 orange 6 red 7 pink 8 purple 9 black
    int circle_colour = 6;
    bool web_paint = true;         // 1.0.1 (item 87, gl/web_paint.h): the webs the game itself draws take that colour too
    int web_tint = 0;              // 1.0.1 (item 87, character_web.h): 0 the character's own (Venom's black), 1..10 a colour he picks
    int fight_buttons = 1;         // 1.0.1 (item 99, fight_signs.h): the button beside a sign: 0 off, 1 as needed, 2 always
    bool target_ring = true;       // 1.0.1 (item 99): a thin ring at the feet of the one the next blow or web goes to
    bool arm_lights = true;        // 1.0.1 (item 99, fight_arm.h): small lights on the backs of his web shooters: which of his moves are ready
    bool arm_combo = true;         // ... the game's combo as a small number on the back of his left hand, in a fight
    bool heavy_punch = true;       // 1.0.1 (item 99, fight_moves.inl): a fist held back 0.4 s at the shoulder and thrown: worth two punches, he goes down
    bool air_attack = true;        // 1.0.1 (item 99, fight_dive.inl): out of the air a fist thrown at an enemy within 9 m takes him there and strikes
    bool ground_blow = true;       // 1.0.1 (item 99): a fist (or both) brought down on an enemy who lies hurts him
    bool hints_again = false;      // 1.0.1 (item 99): every hint, and those buttons, shown as to a new player again (once each time it is put on)
    bool strike_circles = true;    // a weak point lit after three blows the arrow's way (or a counter): a blow on it deals more damage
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
    // 1.0.1 (item 56, the owner: "maintains momentum as naturally as possible"; swing_physics.h Kept momentum): speed past the
    // top speed (a zip, a dive) goes on through the next web, and how much the air takes of it (0 none, 1 natural)
    bool swing_keep = true;
    float swing_drag = 1.0f;
    // 1.0.1 (item 67; the owner: "adding gliding is another option, off by default"): glide_play.inl, glide_flight.h
    bool glide = false;
    // 1.0.1 (COVERAGE M2 to M6), each Off by default: they change how the swinging of 1.0.0 feels
    bool quick_webs = false;      // a shorter pull starts a swing (9 cm) and a zip (16 cm)
    bool wrist_swing = false;     // a flick of the wrist shoots and holds a web (vr/wrist_web.h)
    // 1.0.1 (item 62d, vr/cheats.h), page Cheats, all Off, live: his health never goes down; his blows beat a common enemy at once; enemies
    // stand still till something happens to them; swings 1.6 times as fast and web zips twice as strong; six tenths of his weight in the air
    // 1.0.1 (item 62c, vr/spawn.h), page Spawn: who comes (a key of its table, "mixed" one of each), how many at a press
    std::string spawn_type = "fists";
    int spawn_count = 1;
    bool cheat_health = false;
    bool cheat_one_hit = false;
    bool cheat_still = false;
    bool cheat_swing = false;
    bool cheat_light = false;
    bool cheat_infinite = false;  // 1.0.1 (item 89h): Infinite Spidey: endless health, the super swing, powers that never rest, the camouflage as long as he likes
    bool health_now() const { return cheat_health || cheat_infinite; }
    bool super_now() const { return cheat_swing || cheat_infinite; }
    float weight_now() const { return swing_weight * (cheat_light ? 0.6f : 1.0f); }
    float speed_now() const { return swing_speed * (super_now() ? 1.6f : 1.0f); }
    float zip_now() const { return super_now() ? std::max(zip_strength, std::min(3.0f, zip_strength * 2.0f)) : zip_strength; }
    int glider_steer = 0;         // 1.0.1 (item 80): the glider flies where he looks (0) or where the hand of the flying stick points (1)
    bool glider_lean = true;      // 1.0.1 (item 80): on the glider a lean of his body steers a little, a crouch is a bit faster
    // 1.0.1 (item 101, vr/ability.h): a character with an ability of his own (characters.txt) has it on the Spider-Sense's press; who has no webs
    // gets some all the same; an open hand's trigger throws a pumpkin bomb (who has bombs and no webs)
    bool ability_press = true;
    bool webs_for_all = false;
    bool bomb_trigger = true;
    bool flash_time = true;       // the Flash: a short click of the turning stick slows the world, not him (vr/flash_time.h)
    int flash_time_speed = 16;    // ... to this much of its speed, percent (16, 33, 51)
    int flash_time_length = 10;   // ... for these seconds, 0 until he ends it
    float flash_time_rest = 15.0f;  // ... and these from empty to full again
    int flash_fx = 1;             // what his speed looks like (vr/speed_fx.h): 0 Off, 1 Light, 2 Full
    bool hand_flips = false;      // both hands swept down or up before him in the air: a front or a back flip
    bool loose_shoulders = false; // gl/skin_ik.cpp solve_arm: his shoulders go with the reach sooner and farther
    bool web_straight = false;    // webs fly out straight and faster
    bool glide_lean = false;      // the view leans into a glide's turns (vr/glide_play.inl glide_lean_frame)
    int web_wings = 1;            // gl/web_wings.h: 0 never, 1 while he glides, 2 always
    bool cape_cloth = true;       // 1.0.1 (item 104, gl/cape.h): a character's cape moves as cloth; off: as his model has it
    bool cape_glide = true;       // 1.0.1 (item 104, claims.h CapeStart): falling, arms wide, fists shut: he glides on his cape
    // 0.6.5 Physics, first person (climb.h; the owner: "when gripping at a wall the hand properly latches on and you can
    // climb", "if swinging and you hit a wall, you wall run on it and keep momentum"): climbing with the hands, wall runs,
    // how hard a throw off a wall launches him
    bool climbing = true;
    bool wall_run = true;
    float climb_launch = 1.0f;
    // 1.0.1 (item 55 b; the owner: on a wall "looking behind you ... the body can look weird"): first person, on a wall his
    // chest follows your turn only a little (20 degrees; your head turns on his neck) and his trunk never goes into the
    // wall (gl/skin_ik.h Targets::wall_natural); 0: 1.0.0's (his chest turned up to 50 degrees, a lean bent him into it)
    bool wall_body_natural = true;
    // 1.0.1 (item 57): the world through his mask's eyes, and the mask in his hands (vr/mask_play.inl). Off by default.
    bool immersive_mask = false;
    bool realistic_lenses = false;  // its lenses a see-through mesh instead of the glossy film; does nothing without it
    // 1.0.1 (items 65, 73; people_play.h): somebody webbed is yanked, swung round and thrown; Venom takes people in his hand and bites
    bool people_yank = true;
    int people_react = 2;          // 1.0.1 (item 91): people run from what is dreadful: 0 never, 1 a little, 2 as they would (react.h)
    bool people_pick = true;
    bool pistol = true;            // 1.0.1 (item 78, pistol.h): an officer has his pistol on his thigh
    bool pistol_help = true;       // ... and its shots bend a little (2 degrees at most) onto an enemy just beside their line
    int power_mix[27] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};  // 1.0.1 (item 89b, powers_mix.h kMix): -1 the character's own, 0 Off, 1 On
    int power_left = -1;  // ... which one each hand sends out: -1 automatic, -2 none, else powers_mix.h Attack
    int power_right = -1;
    bool powers = true;            // 1.0.1 (item 79, powers.h): the characters' powers and the new moves
    int comic_effects = 1;         // ... flat tones and ink, bursts, streaks: 0 off, 1 whoever's row has the word `comic`, 2 everyone
    int hand_swipes = 1;           // 1.0.1 (item 89c): an open hand's sideways swipe is a blow: 0 never, 1 where it meets an enemy, 2 any (motion.h)
    bool punch_touch = false;      // ... a punch that meets nobody is no attack (motion.h touch_only)
    bool blood = true;             // ... the bite's splash (the bitten piece is gone either way)
    bool mask_view = true;  // 1.0.1 (item 61): the view through it while it is worn; 0: nothing of it at the eyes, his hands' part as ever
    // 1.0.1 (item 55 a; the owner: "a native animation for getting onto a wall ... interrupts the flow of climbing"): from your
    // feet a hand's hold on a wall drawn down takes you straight onto the wall (no game jump, no half-second wait; climb.h
    // ClimbAsk.feet_direct); 0: 1.0.0's (the game's jump first, then the wall)
    bool climb_from_feet_direct = true;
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
    // 1.0.1 (item 51 d, e, h; combat_feel.h, game_events.cpp combat_fx_*), each On by default, Off = 1.0.0's:
    bool combat_reactions = true;  // the hurt enemy turned along his fist (at most 60 degrees; uppercuts, hammer blows: the game's)
    bool combat_vfx = true;        // the game's hit spark at the side his fist met, the game's own flash on a hard or heavy blow
    bool combat_impact = true;     // hit-stop and haptics by the blow's weight, a knock as his fist meets the body
    bool fist_stop = true;         // the drawn fist stops on the body it meets, kicks back a little, eases back to his hand
    bool air_flip = true;          // 0.6.1: hold A in the air to flip (never on the ground)
    bool phone_shadow = true;
    bool phone_menus = true;       // 0.6.2: the phone behind the hip (the grip there takes it out: the game's menu)
    bool phone_swap = true;         // 1.0.1 (item 89f, vr/phone_play.inl): the free hand's palm on the phone and its grip: it changes hands
    bool phone_stick = true;        // ... the holding hand's stick clicked alone: it walks or turns again
    bool phone_double_grip = false; // ... two squeezes and a hold take it out, wherever the hand is
    bool phone_waist = false;       // ... so does a grip at the belt before him
    bool glide_records = true;      // ... the glide's metres kept, 25 / 75 / 150 m said
    float phone_width = 0.18f;     // metres: the phone's length (0.6.4; 0.6.3: the flat menu's, 0.30)
    // 0.6.9 the Camera's selfie lens live: Spider-Man drawn into its picture every frame, the eyes' own frames (gl_layer
    // set_lens), the world behind him from a frame drawn without him now and then. Off: 0.6.8's (a whole frame from the
    // lens now and then, only standing still). Live.
    bool selfie_live = true;
    // 1.0.1 (item 23) the phone's crime alerts: a crime the game starts near him on the phone (the Map's badge, a card on
    // Home and the lock screen: tapped, the Map on its place) and a soft buzz in the phone hand (never in a fight). Live.
    bool phone_alerts = true;
    // 1.0.1 (item 102, trophies_play.inl): a card for each new achievement, after the fight or the scene. Off: none at all. Live.
    bool phone_trophies = true;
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
    bool health_beat = true;  // 1.0.1 (item 22, health_beat.h): his heartbeat in both hands while his health is low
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
    // 1.0.1 (item 66) how far his hands are turned back from square to the controllers' handles (degrees, overlay.h
    // hand_lean): 0 is 1.0.0's, the owner's choice
    float hand_angle = 0.0f;
    bool vignette = false;         // the view narrows while the camera turns or moves fast
    float vignette_strength = 0.5f;
    bool snap_blink = true;        // a snap turn blinks

    // 1.0.1 (items 62, 82; vr/characters.h): whom he plays and what that one wears, by the keys of assets/roster/characters.txt: ""
    // Spider-Man; "" his own clothes, "suit" his own suit, or the key of anybody's whose suit all can wear. Live.
    std::string character, outfit;
    std::string folder;            // the external files folder (the log)
    std::string data_folder;       // the internal files folder (this file, the hints already shown)
};

extern Settings g_settings;

void settings_load();
// A one-time note (hints): whether `key` was told in this run or an earlier one; told now (remembered across runs).
bool hint_seen(const char* key);
void hint_told(const char* key);
int hints_forgotten();  // 1.0.1 (item 99): how often Show hints again was put on in this run

}  // namespace tvr
