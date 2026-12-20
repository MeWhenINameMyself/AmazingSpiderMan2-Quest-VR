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

#include "core/got.h"
#include "core/mat.h"
#include "gl/object_draws.h"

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
// 0.6.8 the phone's selfie lens's own frame (held: hold_eyes; drawn with no eye's matrix), where his head is drawn and
// skin_ik moved it (skin::head_move: the body's turn, the lean, his head turned to the player's look): the reflective
// material's draws within `radius` of his head joint as the game has it (his mask's lenses: the game skins them itself,
// at its own head) are drawn moved as his head was, the rest of them where they are. Nothing in any other frame.
// Stays until set again. Off: false.
void set_head_follow(bool on, float radius);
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
// A pass that is the same for both eyes (the shadow map) drawn once: the right eye's replay leaves it out (0.4.0).
void set_share_passes(bool on);
// 1.0.0 (shad74; gl/sun_shadow.h): the sun's shadows on the city: 0 the game's own (a 1024 map, hard squares at their
// edges), 1 its edges smooth, 2 sharper too (a map of 2048), 3 the finest (4096). From any thread; from the next frame.
void set_shadow_quality(int quality);

// 0.6.8 (perf44; the owner: "not as crisp as I would prefer"): anisotropic filtering on the game's own mipmapped
// textures (1 off .. 16, capped at the driver's most; a value the game sets itself kept where higher). From any thread;
// in force from the next frame's start, on every such texture.
#define TVR_ANISOTROPY 1
void set_anisotropy(int level);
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

// Turns the right-eye replay off for good (it failed); flat from then on.
void disable_stereo(const char* why);
bool stereo_disabled();

}  // namespace tvr::glx
