// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the layer between RedMemories' runtime and the GPU driver.
//
// The runtime's imports of GL and EGL are pointed at this file's functions (core/got.cpp). With them it:
//  - draws the game's screen (framebuffer 0) into textures of ours: the flat screen, or each eye's picture;
//  - sends the game's 2D interface (its GameSWF programs) to a picture of its own in 3D play, the HUD;
//  - puts a matrix into every vertex shader (vr_eye_corr) that takes each draw of the game's camera from the camera's
//    view to an eye's;
//  - records the frame's GL commands as the game issues them for the left eye, then replays them for the right eye
//    (the game's code runs once a frame; the GPU draws the scene twice);
//  - finds the game's camera in the uniforms it uploads (its view-projection matrix, split into projection and view).
#pragma once

#include "gl/day_look.h"  // 1.0.1 (item 72)
#include "gl/fov_density.h"
#include "gl/picture_mods.h"  // 1.0.1 (item 68)
#include <memory>  // 1.0.1 (item 62)
#include <string>  // 1.0.1 (perf76)
#include <vector>

#include "core/got.h"
#include "core/mat.h"
#include "gl/object_draws.h"
#include "gl/roster.h"  // 1.0.1 (item 62)
#include "gl/cape.h"       // 1.0.1 (item 104)
#include "gl/web_wings.h"  // 1.0.1 (item 67)
#include "gl/web_paint.h"  // 1.0.1 (item 87)
#include "vr/people_bites.h"  // 1.0.1 (item 73)
#include "gl/own_view.h"  // 1.0.1 (rule 88)

namespace tvr::glx {

enum Target { kLeft = 0, kRight = 1, kHud = 2, kTargetCount = 3 };

enum class Mode {
    kFlat,    // the game's screen as it is (kLeft), its interface in it
    kStereo,  // kLeft and kRight each eye's, the interface in kHud
};

// The game's main camera as the frame's draws had it (column-major, column vectors, GL's clip space).
struct Camera {
    bool valid = false;
    Mat4 projection;  // view space to clip space
    Mat4 view;        // world to view space (rigid)
    bool transposed = false;  // the game uploads its matrices transposed (its shaders multiply vector * matrix)
    float forward = -1;       // the view space axis the camera looks along: -1 -Z (GL's), +1 +Z (Direct3D's)
    long frame = -1;
};

struct FrameResult {
    bool drew = false;          // the game drew its screen this frame
    bool replayed = false;      // the right eye was drawn
    int replay_errors = 0;      // GL errors seen after the replay
    int commands = 0;
    int corrected_draws = 0;
    int ui_draws = 0;
    int flat_ui_draws = 0;      // 0.6.10: kFlat: the interface's draws on the game's screen (none: no menu on it)
    int shared_draws = 0;       // draws the right eye's replay left out (a pass drawn once for both eyes)
    int corr_versions = 0;      // how many pairs of eye matrices its camera draws had (two cameras: more than 1)
    int hud_sheets = 0;         // interface draws over the whole screen left out of the HUD
    int plain_draws = 0;        // 0.6.4: draws on the scene's screen-sized pictures left as the game drew them (no eye
    int own_rewrites = 0;       // 0.6.5: times the game wrote over the eye's own uniforms in the frame
    int plain_depth_draws = 0;  // matrix: its passes; with depth on: what it placed by the screen)
    int early_draws = 0;        // 0.6.6: camera draws before any that showed the frame's camera: begin_frame's matrices
    int cameras = 0;            // 0.6.6: the frame's cameras the matrices were made from (a second: told apart in the log)
};

// Points the runtime's imports at this layer; before the runtime's JNI_OnLoad.
bool install(const LoadedLib& runtime);

// The size the game draws its screen at (what its resize() is told).
void set_game_size(int width, int height);
int game_width();
int game_height();
// The real size of the eyes' pictures and of the game's own screen-sized surfaces (gl/scene_size.h), from the game's
// first surfaces on: told before its first frame. 0: the game's size. 0.6.7 (the Resolution changed in the headset's VR
// menu): told again between two frames on the game's GL thread, every surface made at the old size is made again at the
// new one (the eyes' targets at the next begin_frame); in a frame or off that thread it is refused (false), and when the
// driver has no memory for the new size (false: the old size made again).
bool set_scene_size(int width, int height);

// Each native the game's GL thread calls (init, resize, step) says so first.
void enter_gl_thread();
bool context_changed();  // the GL context is not the one the targets were made in (then remade)

// One frame of the game: begin_frame before its step, end_frame after it.
// `corr[eye]`: the matrix for each eye's camera draws (stereo only).
void begin_frame(Mode mode, const Mat4& corr_left, const Mat4& corr_right);
// 1.0.1 (item 72, gl/day_look.h): the light of an hour in the game's own materials, from the next frame on; `part` 0: the game's
// own, to the bit. And the near tone the game itself gives most of what it draws (another than the city's: a mission has a look
// of its own); false: not known, or no hour is on.
// 1.0.1 (item 72, gl/night_city.h): the share of the city's rooms with their light on, how much of the sun is out of its painted
// light, how bright a lit room is; all 0: the game's own picture, nothing sent
void set_night(float rooms, float no_sun, float bright);
// 1.0.1 (item 67, gl/web_wings.h): the net of web between his arms and his sides, each frame; grown 0: none
void set_web_wings(const wings::Look& look);
// 1.0.1 (item 104, gl/cape.h): the character's own cape as cloth, each frame; `on` false: as his skin has it
void set_cape(const cape::Look& look);
struct CapeStatus {  // since the last call (the GL thread)
    long frames = 0, held = 0, easy = 0, far = 0, bad = 0, no_body = 0, draws = 0, draws_sun = 0;
    long points[3] = {0, 0, 0}, hidden = 0;  // its points worked out for near, far, the sun's map; draws that could not see it (none of it drawn, or worked out for them)
    double cloth_ms = 0, points_ms = 0, points_most = 0;
    float stretch = 0, near_eyes = 1e9f, fist = 0;  // times; cm from his head's middle of what is before his back's line; cm from fist to cloth
};
CapeStatus cape_status();
// ... for SpaceWarp (the GL thread): kCapeLimbs capsules of it in the world as drawn this frame, as skin::warp_limbs; 0: none
constexpr int kCapeLimbs = 6;
int cape_limbs(float a[][3], float b[][3], float radius[], int max);
// 1.0.1 (item 87, gl/web_paint.h): the webs the game itself draws, in this colour from now on (the GL thread); on false: its own
void set_web_paint(const webs::Paint& paint);
void set_day(const day::Look& look, float part);
bool day_near_tone(float out[3]);
// 1.0.1 (item 68, gl/picture_mods.h): the player's own pictures. The packs once, before the game's first picture; which of them
// are off (their keys between commas, ",a,b,") at any time: shown from the next frames on. `seen`: told of every picture the game
// hands over (its number, size and form; hd: Revived's came for it), on the thread that does it; null: nobody.
using PictureSeen = void (*)(std::uint64_t key, int w, int h, unsigned form, bool hd);
struct ModsStatus {
    int packs = 0, on = 0;    // the packs there are, the ones on
    int shown = 0, waits = 0;  // pictures in use; ones that change when the game loads them again
    int refused = 0;          // the headset would not have them
    long full = 0;            // left out: too much in use at once
    std::size_t bytes = 0;
};
void set_mods(mods::Packs packs);
void switch_mods(const std::string& off);
void set_picture_seen(PictureSeen seen);
ModsStatus mods_status();
FrameResult end_frame();

// The game's own GL state back, after the port's GL work between frames (swapchain copies, the headset's layers).
void restore_game_state();

unsigned target_texture(Target t);
unsigned target_framebuffer(Target t);
// A target's size this frame: the eyes' the scene's size, the HUD's and a flat frame's (asked for as kLeft) the game's.
int target_width(Target t);
int target_height(Target t);
// An eye's copy of the scene's depth this frame, half the game's size (0: none this frame). It is as the scene's own
// framebuffer has it: the camera's clip space, so upside down against the eye's picture where the game's projection
// flips y.
unsigned target_depth(Target t);
// 0.6.10 (collide67): why target_depth(t) gave none the last time it was asked (for the log): "" when it gave one.
const char* depth_missing(Target t);
// The VR side reads the scene's depth: 0 no, 1 the left eye's (the hands' touch), 2 both eyes' (the motion for the
// headset's made frames too).
void set_want_depth(int eyes);
// 0.6.8 first person: what of the characters' draws (character_fp, silhouette_pass_fp) lies within a ball round his head
// joint is left out whole, no dither (gl/head_cut.h: `cut` from head_cut_matrix, 16 floats; the camera's draws only).
// 0.6.7 and before: a dithered fade by window depth, a dot grid on his hands. Off: false (or cut null).
#define TVR_HEAD_CUT 1
void phone_corners(const float (*world)[3]);
void set_fade(bool on, const float* cut);
// 0.6.5 first person: the reflective material's draws (his mask's lenses, every suit's) within `radius` of `centre`
// (the world's units; his head joint) are left out of the eyes' pictures. Set with set_fade, before the frame's draws
// or in the camera's callback. Off: false.
void set_hide_sphere(bool on, const float centre[3], float radius);
// 0.6.9 (fix15) first person: his mask's lenses' OUTLINE (the reflective material's "Silhouette" pass, drawn black from the
// game's own vertices: the lenses' frames) left out within a ball (`ball` from head_cut_matrix round the same place and
// reach as set_hide_sphere's), instead of the head cut. Set with set_fade. Off: false (0.6.8's way). lens_ball_draws: the
// outline's draws given it so far (the left eye's).
#define TVR_LENS_BALL 1
// 0.6.9 (fix15, item 6) first person: his hips and legs fade out by a fine noise as they come near his head joint at the eyes,
// with the head cut (`low`, `low2` from gl/head_cut.h low_fade_matrices round the head cut's own centre). Set with set_fade.
// Off: false (0.6.8's way exactly: nothing of the fade).
void set_low_fade(bool on, const float* low, const float* low2);
void set_lens_ball(bool on, const float* ball);
long lens_ball_draws();
// 0.6.11 (v68; the owner's small white triangle before walls, swinging and standing): first person, his mask's lens (the
// reflective material, a draw of one of his suits' lens sizes, its middle near the game's head joint this frame or the one
// before) is left out of both eyes WHOLE, and its outline so too with set_lens_ball on: never a piece of it cut by the ball.
// The ball stays for the rest; the selfie lens, third person and cutscenes keep the lenses. Counts since the start; farthest:
// the farthest vertex of a lens so left out from the game's head joint, in the ball's radii (since the last call).
#define TVR_LENS_WHOLE 1
struct LensWholeStats {
    long out = 0, past_ball = 0, older_head = 0, not_near = 0, unread = 0;
    float farthest = 0;
};
LensWholeStats lens_whole_stats();
// 1.0.1 (item 2, the owner's small white triangle that travels with him before buildings as he looks up): the next stereo
// frame's small things right before the eyes, for the log: every camera draw of few indices whose place by its own vertices
// and matrix is small and near the middle column of the view, above its middle. Only looked at (its vertices read on the
// CPU): nothing is drawn, set or left out. The frame not asked for: one comparison a draw.
#define TVR_SMALL_DRAWS 1
struct SmallDraw {
    unsigned program = 0, mode = 0;
    int count = 0, order = 0;                    // its vertices or indices; the camera's draws before it in the frame
    float x = 0, y = 0, wide = 0, high = 0;      // its box in the view: the middle (-1..1, y up) and the size (of 2)
    float ahead = 0, size = 0, head = -1;        // game units (cm): before the eyes; across; from the game's head joint (-1: ?)
    float at[3] = {0, 0, 0};                     // its middle in the world
    bool reflective = false, outline = false, blend = false, depth_test = false, depth_write = false, cull = false;
    unsigned src = 0, dst = 0, depth_func = 0, framebuffer = 0;
    unsigned tex[3] = {0, 0, 0};                 // the textures it reads, with their sizes
    int tex_w[3] = {0, 0, 0}, tex_h[3] = {0, 0, 0};
};
struct SmallDraws {
    long frame = -1;                             // the frame they are of (a new one each time)
    int draws = 0, read = 0, unread = 0, skinned = 0;  // the camera's draws; of few indices and read; not read; by bones
    std::vector<SmallDraw> found;                // the nearest first
};
void small_draws_next();
const SmallDraws& small_draws();
// 0.6.8 the phone's selfie lens's own frame (held: hold_eyes; drawn with no eye's matrix), where his head is drawn and
// skin_ik moved it (skin::head_move: the body's turn, the lean, his head turned to the player's look): the reflective
// material's draws within `radius` of his head joint as the game has it (his mask's lenses: the game skins them itself,
// at its own head) are drawn moved as his head was, the rest of them where they are. Nothing in any other frame.
// Stays until set again. Off: false.
void set_head_follow(bool on, float radius);
// 1.0.1 (item 73): the bitten bodies as they are put in this step (vr/people_bites.h; world units, `per_metre` of them a metre): the
// skin of a piece bitten off is drawn onto its stump, dark red, in every picture. None: 0. On the game's thread.
void set_bites(const bites::Drawn* bodies, int n, float per_metre);
int take_bitten_draws();
// 1.0.1 (item 79, the camouflage): how see-through his own body is drawn for the eyes: 0 as ever .. 1 gone (`t`: seconds, a wave runs over
// him). On the game's thread, until set again. take_veil_draws: his draws that had it since the last call.
void set_veil(float share, double t);
int take_veil_draws();
// ... the comic look (vr/comic_play.inl): his body in a few flat tones, ink in its shadows; nothing while he is see-through.
void set_comic(bool on);
int take_comic_draws();
// (above: how many draws carried a mark since the last call; 0 with somebody bitten: not found) How many shader builds of the game's can (rule 88):
int bite_programs();
// 0.6.9 (selfie_live; the owner's 0.6.8: the selfie view "starts running at like a low choppy frame rate ... make sure they
// both run equally"): the phone's selfie lens drawn LIVE in the eyes' own frames. While on (stereo, a frame not held), each of
// HIS camera draws (skin_ik lens_palette: his head drawn and turned to the player's look) and the reflective material's and
// its outline's draws placed near his head (his mask's lenses: `head`, within `radius` of it kept, moved with his head) are
// kept as they were drawn for the left eye (program, uniforms, textures, buffers, state: nothing is drawn then), and drawn
// ONCE more after the right eye's replay into the lens's own picture (`w` x `h` colour and depth textures, lens_picture):
// through `corr` (the frame's camera's clip space to the lens's, as an eye's matrix), no head cut, no leg fade. The eyes'
// pictures are exactly as without it (no framebuffer of theirs is touched in their passes); the GL state and the programs'
// uniforms are put back as the game has them. For this frame only (set from the camera's callback, CorrSource, each frame:
// the latest wins for the draws after it). Off: false (0.6.8's way: nothing kept, nothing drawn).
#define TVR_SELFIE_LIVE 1
void set_lens(bool on, const Mat4& corr, int w, int h, const float head[3], float radius);
struct LensPicture {
    unsigned color = 0, depth = 0;  // GL_TEXTURE_2D: RGBA8, DEPTH_COMPONENT24 (as the game's clip space has it: flipped as
                                    // its scene is, target_depth's way)
    int w = 0, h = 0;
    float clear_depth = 1;          // the depth where nothing of his was drawn
    bool made = false;              // drawn this frame (the last end_frame's)
    int draws = 0, pieces = 0;      // his draws, and his mask's pieces, drawn into it this frame
    bool failed = false;            // it cannot be made (no framebuffer, a GL error): the VR side's 0.6.8 way
    long frames = 0, kept = 0;      // frames it was made in, draws kept, since the start
    long skipped = 0;               // his draws that could not be kept (client arrays or indices)
};
LensPicture lens_picture();
// 0.6.9 (selfie_live) the next frame is held (hold_eyes) for the selfie's backdrop: his own camera draws (lens_palette's)
// are left out of it, so it shows the world behind him. Set before begin_frame with hold_eyes; one call, one frame.
void hold_without_him(bool on);

// 0.6.5: the columns (first, one past the last; the scene's dots) of the scene's pictures that each eye can see: nothing is
// drawn into the others, in any surface of the scene's size. For the rest of this frame, from the camera's callback
// (CorrSource) where the frame's camera is known; each frame starts without. Off: false.
// 0.6.6 (kEyeColumns false): refused, always off. 0.6.5's own columns for each eye showed the owner a black world on the
// headset (menus fine) and could not be proven right off it (S37 eyes report): each eye is given the whole picture again
// as in 0.6.4, the driver the game's own scissor alone (tests/gl_stereo_test.cpp "eyes_whole"). The columns' code stays
// for a build that proves them on the headset (vr: the eyes' pictures' 10 s line).
constexpr bool kEyeColumns = false;
void set_eye_area(bool on, const int left[2], const int right[2]);
// 0.6.6: the columns of the scene's pictures each eye is HANDED (tasm2vr.cpp blit_eye): the game draws all of them as ever
// (nothing of it is cut), only the layer's own copies of the scene's depth (target_depth) are of them alone, so a depth
// copy is of the same view as the eye's picture. For the rest of this frame; each frame starts without: the whole.
void set_hand_columns(bool on, const int left[2], const int right[2]);
// 0.6.9 (multiview R3, option eye_frustum): each eye drawn with its own off-axis frustum, its columns of the one frustum's
// picture over the whole of the scene's pictures (the VR side puts x' = a[e] x + b[e] w in front of each eye's matrix,
// gl/scene_size.h crop_map; the scene's pictures are made as wide as the columns). The layer maps the screen places the
// game works out from its camera the same way for each eye: the god rays' centre (its radial blur's `center`). Until set
// again; 3D frames only, never in the selfie lens's held frame. Off: false.
void set_eye_crop(bool on, const float a[2], const float b[2]);
// 0.6.6 (vr/eye_guard.h, level 2): without 0.6.5's changes to how the game's programs are drawn: one named as the
// interface's gets no eye matrix in the scene, nothing is hidden by set_hide_sphere.
void set_plain_way(bool on);

// 0.6.6: how much of each eye's picture as the headset gets it was drawn: a kDotGrid x kDotGrid grid of each (its dots
// taken at even steps, no filtering) copied and read back WITHOUT waiting (a copy and a read into a buffer on the GPU, a
// fence after; the counts once the GPU is past it, a frame or two later). The port's 10 s line (vr: the eyes' pictures).
constexpr int kDotGrid = 64;
struct DotCount {
    int lit = 0, total = 0;  // the grid's dots that are not black (0, 0, 0), of all
    float mean = 0;          // their brightness (r, g and b), 0..1
};
// Begins a count of colour textures `tex[2]` (GL_TEXTURE_2D, w x h each); false while one is still under way. The GL
// state is as it was after.
bool dots_begin(const unsigned tex[2], int w, int h);
// The counts once they are in (true once for each begun); false before.
bool dots_ready(DotCount out[2]);
// A new GL context: the old one's objects are gone with it.
void dots_reset();

// 0.6.5 the phone's selfie lens: the next frame (stereo) draws the left eye's target from a view that is no eye's (the
// game's camera at the phone), and the eyes keep the last frame's pictures: no right eye's replay (its target keeps the
// last frame's), no depth copies (target_depth gives the last frame's for this one), and camera() stays the last frame's.
// Set before begin_frame; every frame starts without (one call holds one frame).
void hold_eyes(bool on);
bool eyes_held();  // this frame (begin_frame .. the next begin_frame) is held

// The main camera of the last frame that showed one.
Camera camera();

// The VR side's matrices made again from the frame's own camera the moment its draws show it (stereo only): `corr`
// holds the frame's matrices, changed in place; false leaves them. Without it the matrices are begin_frame's alone (the
// last frame's camera).
using CorrSource = bool (*)(const Camera& cam, Mat4 corr[2]);
void set_corr_source(CorrSource fn);
// Foveated rendering of the game's scene (0.4.0): level 0 off .. 4 highest; each eye's straight-ahead point in its
// picture (NDC x, y). Put on the framebuffer the frame's camera draws go to, from the next frame.
void set_foveation(int level, const float focal[2][2]);
// 1.0.1 (perf87, vr/mask_fov.h): the worn mask's openings, `n` for each eye: x, y, gain x, gain y, area (nullptr: none, the
// level's own foveation). The scene's own pictures take them in place of the level's where they ask for fewer dots, never the
// eyes' targets. From the next eye's pass; on the GL thread, after set_foveation.
MaskFoveation set_mask_foveation(const float (*open)[2][5], const int* n);
// 1.0.1 (item 59, perf87): for the log. The driver's time in a step's calls that make shaders (0), textures (1), buffers (2), since
// the last call; on the GL thread.
struct StepCost {
    double ms[3] = {};
    long n[3] = {};
};
StepCost take_step_cost();
// One 3D frame's passes (gl/frame_passes.h), looked at after the last call: MB read in and written out by the tiles, the depths
// written out that nobody looks at again.
struct PassesSeen {
    int passes = 0, idle = 0;
    double colour_in = 0, depth_in = 0, colour_out = 0, depth_out = 0, idle_mb = 0;
    std::string text, idle_text;
};
PassesSeen passes_seen();
// A pass that is the same for both eyes (the shadow map) drawn once: the right eye's replay leaves it out (0.4.0).
void set_share_passes(bool on);
// 1.0.0 (shad74; gl/sun_shadow.h): the sun's shadows on the city: 0 the game's own (a 1024 map, hard squares at their
// edges), 1 its edges smooth, 2 sharper too (a map of 2048), 3 the finest (4096). From any thread; from the next frame.
void set_shadow_quality(int quality);
// 1.0.1 (item 54, the picture lines): the sun's shadow map as it is now, dots a side (0: none seen yet), and the game's own
void sun_map_now(int& dots, int& own);
// 1.0.1 (perf76, option program_cache): the game's programs kept as the driver's binaries in folder (made if missing) and
// linked from them next time, a refused one from its source. From any thread; from the next link.
void set_program_cache(bool on, const std::string& folder);

// 0.6.8 (perf44; the owner: "not as crisp as I would prefer"): anisotropic filtering on the game's own mipmapped
// textures (1 off .. 16, capped at the driver's most; a value the game sets itself kept where higher). From any thread;
// in force from the next frame's start, on every such texture.
#define TVR_ANISOTROPY 1
void set_anisotropy(int level);
// 1.0.1 (items 49, 50): the mip level bias on the game's mipmapped textures (Performance > Texture detail far away; 0 the
// game's own; negative sharper), from any thread; at the next frame's start (GL_QCOM_texture_lod_bias where offered).
void set_lod_bias(float bias);
// 0.6.9 (item L): the Quest Touch prompts (tools/touch_glyphs.py) left-handed: A<->X, B<->Y, the sticks (as the controls
// swap, motion.cpp). The signed prompt atlases are uploaded so and patched at once when it changes. From any thread.
void set_left_handed_prompts(bool on);
// 0.6.9 (msaa; the owner's 0.6.8 "still too blurry ... grainy"): RedMemories' 4x anti-aliased scene resolved ON THE CHIP
// (option scene_msaa): its colour drawn straight into the game's scene texture through EXT_multisampled_render_to_texture
// (no 4x colour stored to memory, no colour blit) and foveated with it; its depth a multisampled renderbuffer resolved by
// the game's own blit as before. Proven on the driver once, checked at every change; anything off (or false) is 0.6.8's
// way (the game's renderbuffers and blit). From any thread; in force from the next frame's start.
#define TVR_SCENE_MSAA 1
void set_scene_msaa(bool on);
// 0.6.9 (scene_fov): with the scene's anti-aliasing on the chip, the scene's texture takes the foveation itself (the 3D
// scene drawn with fewer dots towards the lenses' edges, GL_QCOM_texture_foveated): Foveation reaches the whole scene.
// Proven on the driver once, checked the first time; anything off (or false) is 0.6.8's way (the eye's own target
// foveated, at most Low). From any thread; in force from the next eye's pass.
void set_scene_fov(bool on);
// What the picture is made with now, for the port's log line (vr: the picture now).
struct PictureStatus {
    int aniso_want = 1, aniso_now = 1;  // the option; in force
    int aniso_most = 0;                 // the driver's most (-1: not offered; 0: not asked yet)
    int aniso_textures = 0;             // the game's mipmapped textures (they get it)
    int aniso_on = 0;                   // textures filtered above 1x now
    long aniso_game_sets = 0;           // the game's own anisotropy calls
    float lod_want = 0, lod_now = 0;    // 1.0.1: the mip bias: the option; in force
    int lod_offered = 0;                // 1.0.1: GL_QCOM_texture_lod_bias: 1 offered, -1 not, 0 not asked yet
    float lod_most = 0;                 // 1.0.1: the driver's MAX_TEXTURE_LOD_BIAS
    int lod_on = 0;                     // 1.0.1: textures with the bias now
    int msaa_samples = 0;               // the scene's multisampled renderbuffers' samples (0: none made)
    bool msaa_renderbuffers = false;    // anti-aliased in multisampled renderbuffers, resolved by the game's blit
    int scene_foveated = 1;             // 0: the scene is in renderbuffers (not foveated)
    // 0.6.9 (scene_msaa)
    bool msaa_on_chip = false;          // resolved on the chip now (msaa_samples: its samples)
    bool msaa_chip_option = true;       // the option
    char msaa_chip_why[200] = "";       // "on", "off (the option)", "not possible: ...", "back to 0.6.8's way: ..."
    long colour_blits_saved = 0;        // the runtime's colour resolves left out so far
    // 0.6.9 (scene_fov)
    bool scene_fov_option = true;       // the option
    char scene_fov_why[200] = "";       // "on", "off (the option)", "not possible: ...", "the scene not on the chip", ...
    int fov_offered = -1;               // 1.0.1 (item 25): the chip's foveation: -1 not asked yet, 0 none (no GL_QCOM_*_foveated), 1
};
PictureStatus picture_status();

// 0.6.9 (warp_objects; the owner: "cars, people and his webs judder" in SpaceWarp's made frames): the game's draws of things
// that move by themselves, kept as the left eye draws them (gl/object_draws.h): people (skinned: BoneMatrices, model to the
// world, with viewprojection) and rigid things (world with viewprojection, or with a wvp that is the camera's times it)
// drawn opaque through the frame's own camera, never his posed body (first person: SpaceWarp's limbs have him), never a
// draw from the game's memory or from buffers written in this frame or the last (CPU-skinned, streamed: last frame's
// places are gone). Nothing is changed in what the game draws; off (the default): nothing kept, no draw or buffer write
// looked at (0.6.8's way). tasm2vr.cpp sets it before each frame's start: the option on and smoother motion making this
// frame's motion. From any thread; in force from the next frame's start.
#define TVR_WARP_OBJECTS 1
void set_warp_objects(bool on);
// This frame's, after end_frame (until the next begin_frame); not valid: the option off, a flat or held frame, no camera.
ObjFrame object_frame();
// 0.6.10 (vis67, gl/his_shadow.h; render64: no torso in his shadow as his body vanished in 0.6.9): the pieces of his body
// (his posed draws, each mesh once) in the light's pass (the sun's depth) per frame his body was drawn for the eyes, since
// the last call: frames, the light's most and least pieces in a frame, the frames with fewer than its most, with none; the
// eyes' least and most pieces.
struct HisShadow {
    long frames = 0, fewer = 0, none = 0;
    int light_most = 0, light_least = 0, eyes_min = 0, eyes_most = 0;
};
HisShadow his_shadow_take();
// 0.6.9 (multiview R2; the owner's priority: the best performance and picture on the Quest 3): both eyes of the game's
// scene drawn in ONE submission (option multiview). The scene's framebuffer (the most camera draws) gets a two-layer twin
// (GL_OVR_multiview2): each of its draws is drawn once, with its program's GLSL ES 3.00 twin (gl/mv_twin.h), each
// layer with its own eye's matrix (gl_ViewID_OVR); the right eye's replay leaves those draws out and reads layer 1 where
// the left eye read layer 0. Whatever cannot be drawn so (a program with no twin, a picture drawn for each eye earlier in
// the frame sampled, the scene drawn into again after it was read, ...) draws the rest of THAT frame's scene in two passes
// (each eye's own layer, in order): never a wrong picture. `depth_way` (option multiview_depth): 0 "on the chip" (colour
// and depth resolved as each tile is stored: glFramebufferTextureMultisampleMultiviewOVR; the driver's proof shows the
// depth is kept), 1 "exact" (multisampled 2D-array layers resolved by blits, 0.6.8's cost); a way whose proof fails
// tries the other; both failing (or false) is 0.6.8's way (the right eye replayed). From any thread; in force from the
// next frame's start.
#define TVR_MULTIVIEW 1
void set_multiview(bool on, int depth_way);
// 1.0.1 (gl/twin_look.h; the scene drawn for both eyes at once): cut-out textures and his body's near fade by quarters of a
// dot (option smooth_cuts; from the next frame), and each eye's place off the camera in the world (left x y z, right x y z;
// nullptr or 0: the game's own middle) for the reflections and highlights (option eye_reflections; with the eyes' matrices).
void set_smooth_cuts(bool on);
void set_eye_places(const float off[6]);
// 1.0.1 (perf87, option lean_gl "Fewer graphics calls"): what the driver need not be told is not sent: a uniform to a program whose
// twin draws, the switches between the two, and the right eye's replay of state no draw of it uses. The same pictures. false:
// 1.0.0's way. From the next frame.
void set_lean_gl(bool on);
struct LeanStatus {
    bool option = true;
    long frames = 0;      // 3D frames replayed
    long kept = 0, sent_later = 0;   // the game's uniform calls kept from its own programs; those sent to them after all
    long binds = 0, masks = 0;       // program switches, colour masks not sent
    long cmds = 0, cmds_sent = 0;    // the frames' commands, those the replay gave the driver
    double replay_ms = 0;            // the replays' time (the game's thread)
};
LeanStatus lean_status();  // (the counts start again from 0 after each call)
struct MultiviewStatus {
    bool option = true;
    int depth_option = 0;
    int way = -1;               // in use: -1 none, 0 plain layers (no anti-aliasing), 1 on the chip, 2 on the chip with
                                // its depth read from its samples (0.6.10), 3 exact
    int samples = 0;            // the layers' samples
    int width = 0, height = 0;  // the layers' size
    long frames_one = 0;        // since the last call: 3D frames whose scene was drawn at once, whole
    long frames_split = 0;      //   begun at once, the rest of the scene in two passes (last_split: why)
    long frames_two = 0;        //   in two passes (why)
    long draws_one = 0;         //   the scene's draws drawn once for both eyes
    long draws_two = 0;         //   the scene's draws in two passes in frames begun at once
    int twins = 0, twins_failed = 0;  // programs with a multiview twin made, and refused one (the run)
    int cuts = 0;               // 1.0.1 (gl/twin_look.h): cut-outs and fades by a dot's samples: 1 on, 0 not here, 2 off
    int twins_cut = 0, twins_eye = 0;  //   programs with them, programs with each eye's own reflections (the run)
    long draws_cut = 0;         //   since the last call: draws of programs that cut things out of textures
    long depth_right = 0, depth_wrong = 0;  // 0.6.10: the scene's depth checked in play (the run): this frame's, an old one
    // 0.6.10 (collide67): since the last call, the readers' asks for an eye's depth (target_depth) refused because the way in
    // use had not shown this frame's depth in play yet (its layers new, a check failed): no depth, never an old one; and
    // whether its depth cannot be checked at all (then given unchecked)
    long depth_withheld[2] = {0, 0};
    bool depth_unchecked = false;
    char why[200] = "";         // "on", or why not
    char last_split[200] = "";  // the last reason a frame's scene went on in two passes
};
MultiviewStatus multiview_status();  // (the counts start again from 0 after each call)
// 1.0.1 (pass82 A5): the multiview way in use now (MultiviewStatus::way), read only (no counts taken)
int multiview_way_now();
// 1.0.1 (item 54): the driver's most samples (GL_MAX_SAMPLES), on the GL thread, for the "1.0.1 picture chain" line
int max_samples();

// 1.0.1 (item 62, gl/roster_draw.inl): another character in his body's place, in every pass and view. `body`: the model's number
// (roster/cNN.bin), -1 his own suit; `extra` an object of the character's own (roster/xNN.bin, a glider), -1 none. The files come
// from a worker (vr/characters.cpp) by give_character; until all of them are on the graphics chip (one piece a frame) what was
// drawn before stays. Any thread.
#define TVR_ROSTER 1
using CharacterFiles = roster::Files;
void set_character(int body, int extra);
void give_character(std::shared_ptr<const CharacterFiles> files, bool extra);
// Item 84: the face under his mask, dressed for the suit he wears (gl/roster_face.h: its id is roster::face_id), -1 none, and its files; and whether the mask is off his head: then, wherever he is
// seen, his model is drawn without it and that head in its place. Until it is on the graphics chip his mask stays on: never a hole.
void set_character_face(int id);
void give_character_face(std::shared_ptr<const CharacterFiles> files);
void set_character_bare(bool off);
// One of the game's own menus is up (no cutscene) and he is at `player` (world; nullptr: not known, where he was drawn last): a body
// of his more than 3 m from there is the suit shop's, which shows the game's suits as they are.
void set_character_menu(bool on, const float* player);
// Where the object is: its own space (cm) to the world, column-major; nullptr: not there. Used from the next frame on.
void set_extra_place(const float* world);
// 1.0.1 (item 101, gl/after_images.h): so many after-images of him, so strong (0 to 1); asked for again every frame, gone 0.25 s after the last asking.
void set_after_images(int most, float strong);
struct CharacterStatus {
    int shown = -1;  // the model drawn in his place now, -1 his own suit
    int failed = 0;
    long bodies = 0, bodies_sun = 0, draws = 0, left_out = 0, lenses_out = 0;
    long far = 0;                 // of the bodies: the lighter model (from about 3 m)
    long own_eyes = 0, lens = 0;  // of the bodies: with his head folded away (first person), and in a frame the selfie's picture is made; the rest is seen from outside
    long shop = 0, old_rig = 0;   // draws of him left as they are for the shop; made from an older rig's pose (some cutscenes)
    int face = -1;                // item 84: the model of the face under his mask, there; -1 none
    bool bare = false;            //   his mask is off and that face shows
    long faces = 0;               //   bodies drawn so
    long triangles = 0, triangles_sun = 0;  // asked of the graphics chip for one eye, and in the sun's map
    // for the log (vr/characters.cpp): why a body of his was left the game's own, what making and drawing cost, the lighter model
    long vertex_array = 0, unknown_piece = 0;  // drawn with a vertex array object; a draw of his body not seen before
    long switches = 0;                         // from the near model to the far one or back
    float eye_cm = -1;                         // the game's camera to his head at the last body, cm of his size; -1 not known
    long after_images = 0, after_frames = 0, after_asked = 0;  // 1.0.1 (item 101): drawn, in so many frames; frames that asked for some
    double draw_seconds = 0;                   // the processor's time in the draws that became the character
    int pieces = 0;                            // buffers and pictures made for the model shown (one a frame)
    double making_ms = 0, longest_ms = 0;      // from the first of them to the last, and the longest single one
};
CharacterStatus character_status();  // (the game's drawing thread)
own_view::Sum take_own_view();       // what of his head got into his own view since the last call, for the log (any thread)

// Turns the right-eye replay off for good (it failed); flat from then on.
void disable_stereo(const char* why);
bool stereo_disabled();

}  // namespace tvr::glx
