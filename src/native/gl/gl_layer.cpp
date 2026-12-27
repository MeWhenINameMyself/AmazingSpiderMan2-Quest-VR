// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the GL layer (gl_layer.h says what it does).
//
// The right eye is drawn by replaying the left eye's commands. For the replay to draw what the live run drew, it starts
// from the GL state the frame started from, which the layer keeps itself (a shadow of every setting the game makes):
//  - context state (enables, blending, depth, stencil, bindings, vertex attributes): put back before the replay;
//  - uniform values: a program's values at the frame's start are kept the first time the frame sets one, put back;
//  - framebuffer attachments the frame changes: put back;
//  - buffers written after a draw of the frame used them: their content first copied to a buffer of the layer's, which
//    the replay's draws before the write use instead (copy-on-write);
//  - textures written after a draw of the frame used them: the same; their parameters at the frame's start: put back;
//  - vertex arrays and indices in the game's memory (client arrays): copied at each draw;
//  - objects the frame deletes: deleted after the replay.
// Texture uploads and buffer writes are not replayed: their objects already hold what the frame put in them.
// tests/gl_stereo_test.cpp checks all of it on a real GL driver: both eyes' pictures against plain GL's.

#include "gl/gl_layer.h"
#include "gl/gl_told.h"  // 1.0.1 (item 88)
#include "gl/mask_tap.h"

#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <sys/syscall.h>
#include <unistd.h>
#if defined(_WIN32)
#include <filesystem>  // 1.0.1 (perf76): the program cache's folder (the PC tests)
#else
#include <dirent.h>  // 1.0.1 (perf76): the program cache's folder
#include <sys/stat.h>
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/crash.h"
#include "core/log.h"
#include "gl/mv_twin.h"
#include "gl/obj_writes.h"  // 1.0.1 (item 19)
#include "gl/fov_density.h"
#include "gl/frame_passes.h"  // 1.0.1 (perf87)
#include "gl/scene_size.h"
#include "gl/skin_ik.h"
#include "gl/his_shadow.h"  // 0.6.10 (vis67)
#include "gl/sun_shadow.h"  // 1.0.0 (shad74)
#include "gl/night_city.h"  // 1.0.1 (item 72)
#include "gl/web_paint.h"   // 1.0.1 (item 87)
#include "gl/touch_glyphs.h"
#include "gl/twin_look.h"  // 1.0.1 (item 59 B)
#include "gl/after_images.h"  // 1.0.1 (item 101)
#include "gl/cape_points.h"  // 1.0.1 (item 104)
#include "gl/roster.h"     // 1.0.1 (item 62)
#include "gl/own_view.h"   // 1.0.1 (rule 88)

namespace tvr::glx {
namespace {

// ---------------------------------------------------------------------------------------------------------------
// Constants of extensions (gl2ext.h's values, written out so that header is not needed beside gl32.h)
constexpr GLenum kTexture3D = 0x806F;
constexpr GLenum kTextureBinding3D = 0x806A;
constexpr GLenum kNumProgramBinaryFormats = 0x87FE;
constexpr GLenum kProgramBinaryFormats = 0x87FF;
constexpr GLenum kProgramBinaryLength = 0x8741;
constexpr GLenum kWriteOnly = 0x88B9;

// ---------------------------------------------------------------------------------------------------------------
// Shadow state

struct AttribState {
    bool enabled = false;
    GLint size = 4;
    GLenum type = GL_FLOAT;
    GLboolean normalized = GL_FALSE;
    GLsizei stride = 0;
    const void* pointer = nullptr;
    GLuint buffer = 0;
    float generic[4] = {0, 0, 0, 1};
};

struct StencilFace {
    GLenum func = GL_ALWAYS;
    GLint ref = 0;
    GLuint mask = 0xFFFFFFFFu;
    GLuint writemask = 0xFFFFFFFFu;
    GLenum sfail = GL_KEEP, dpfail = GL_KEEP, dppass = GL_KEEP;
};

constexpr int kUnits = 16;
constexpr int kAttribs = 16;

struct State {
    bool blend = false, cull = false, depth_test = false, dither = true, polygon_offset = false;
    bool alpha_coverage = false, sample_coverage = false, scissor_test = false, stencil_test = false;
    float blend_color[4] = {0, 0, 0, 0};
    GLenum eq_rgb = GL_FUNC_ADD, eq_alpha = GL_FUNC_ADD;
    GLenum src_rgb = GL_ONE, dst_rgb = GL_ZERO, src_alpha = GL_ONE, dst_alpha = GL_ZERO;
    float clear_color[4] = {0, 0, 0, 0};
    float clear_depth = 1;
    GLint clear_stencil = 0;
    GLboolean color_mask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    GLenum cull_face = GL_BACK, front_face = GL_CCW, depth_func = GL_LESS;
    GLboolean depth_mask = GL_TRUE;
    float depth_range[2] = {0, 1};
    float line_width = 1, po_factor = 0, po_units = 0, coverage_value = 1;
    GLboolean coverage_invert = GL_FALSE;
    GLint scissor[4] = {0, 0, 0, 0};
    GLint viewport[4] = {0, 0, 0, 0};
    StencilFace front, back;
    GLenum active_unit = GL_TEXTURE0;
    GLuint tex2d[kUnits] = {}, cube[kUnits] = {}, tex3d[kUnits] = {};
    GLuint array_buffer = 0, element_buffer = 0, program = 0, renderbuffer = 0;
    GLuint draw_fb = 0, read_fb = 0;  // the game's names (0: its screen)
    AttribState attrib[kAttribs];
    GLint pack_alignment = 4, unpack_alignment = 4;
};

State g_state;   // as the game has set it
State g_start;   // at the frame's start (stereo)
int g_units_used = 1;
int g_attribs_used = 0;

// ---------------------------------------------------------------------------------------------------------------
// Programs

struct UniformRec {
    std::uint8_t fn = 0;  // kU1f..kM4
    GLboolean transpose = GL_FALSE;
    GLsizei count = 0;
    std::vector<std::uint32_t> data;
    long serial = 0;  // 0.6.9 (multiview R2): never the same twice (the program's twin is sent what changed)
    GLsizei top = 0;  // (an array's: up to which element its twin has not been sent yet, however few were set last)
};
long g_uniform_serial = 0;

enum UniformFn : std::uint8_t { kU1f, kU2f, kU3f, kU4f, kU1i, kU2i, kU3i, kU4i, kM2, kM3, kM4, kUniformFnCount };
constexpr int kComps[kUniformFnCount] = {1, 2, 3, 4, 1, 2, 3, 4, 4, 9, 16};

// The scene's depth wanted (set_want_depth): 0 none, 1 the left eye's (the hands' touch), 2 both eyes' (the motion the
// headset makes its frames between from). Each eye's is a copy at half the game's size (copy_scene_depth), in the
// scene's own format (a blit of depth needs the same format on both sides). 0.6.0: until 0.5.3 only a blit of colour
// alone was looked for, while RedMemories' anti-aliasing resolves colour and depth in one: no depth was ever copied
// and the hands touched nothing.
int g_want_depth = 0;
// 0.6.5 (hold_eyes): the next frame is the phone's selfie; this one is (its number), or -1
bool g_hold_next = false;
long g_hold_frame = -1;
struct DepthCopy {
    GLuint tex = 0, fbo = 0;
    GLenum format = 0;
    int w = 0, h = 0;
    long frame = -1;
    bool layers = false;  // 0.6.10 (collide67): made from a resolve that read the scene's multiview layers
};
DepthCopy g_depth_of[2];
// 0.6.10 (collide67; the owner's 0.6.9: "I can't climb walls anymore"): the framebuffer the scene's multiview layers' depth
// was blitted into this frame (the game's resolve; [0] the live pass, [1] the replay): its depth copies (at the resolve, or
// as the game leaves it) are of the layers. Such a copy is handed to the readers (target_depth) only once the way in use
// has shown this frame's depth in play (mv_depth_unproven): until then, and after a check that failed, they get none (no
// touch, the phone with no hide, no made frame), never an old frame's.
struct LayersInto {
    long frame = -1;
    GLuint fb = 0;
};
LayersInto g_layers_into[2];
void layers_blitted(int pass, GLuint into, bool from_layers, GLbitfield mask);
long g_depth_withheld[2] = {0, 0};  // the readers' asks refused so (each eye), since the start (multiview_status)
int g_depth_copies = 0, g_depth_fails = 0;
bool g_depth_off = false, g_depth_told = false;
GLuint g_depth_from_fb = 0, g_depth_from_att = 0;  // what the format was read from last
GLenum g_depth_from_format = 0;
std::unordered_map<GLuint, int> g_depth_seen;      // this frame: camera draws in a framebuffer when it was last copied

// 0.6.8 his own head at the eyes, left out whole (set_fade, gl/head_cut.h): the characters' fragment shaders' vr_cut, all
// zero when off (0.6.7 and before: window depths of a dithered fade, which put a dot grid on his hands).
bool g_fade_on = false;
float g_fade[16] = {};
// 0.6.9 (fix15; the owner's "shardy black shapes ... popping in and out" while swinging, logs_16; his 0.6.8 video 25.5-32.2 s:
// a band of pure black, (0,0,0), before the eyes): his mask's lenses (the reflective material chd/refl_fake_ssr_falloff_lit_spec,
// which the game skins on the CPU at ITS head joint) are drawn twice: lit (reflection_vp: vr_hide leaves it out round the
// game's head) and their outline, the "Silhouette" pass (silhouette_pass_vp/fp: gl_FragColor = SilhouetteColor, black): the
// lenses' black frames. The outline had no vr_hide, only the head cut, a ball round where HIS head is drawn (skin_ik, at the
// eyes): wherever the game's head stood off that, the outline stood before the eyes, seen from behind a solid black band.
// set_lens_ball: the outline's programs drawn from the game's own vertices (no BoneMatrices) get this ball (vr_hide's sphere,
// head_cut_matrix) in their vr_cut instead of the head cut. Off: all zero (0.6.8's way: the head cut).
bool g_lens_on = false;
float g_lens[16] = {};
// 0.6.9 (fix15, item 6; gl/head_cut.h low_fade_matrix): his lower body fades out by a fine noise as it comes near his head
// joint at the eyes (vr_low beside vr_cut in the characters' fragment shaders). Off: all zero (0.6.8's way exactly).
bool g_low_on = false;
float g_low[16] = {}, g_low2[16] = {};
std::atomic<long> g_lens_draws{0};  // the outline's draws given the lens ball (the left eye's)
// 0.6.8: the game's own text of each fragment shader given the cut (h_glLinkProgram's way back), by shader name
std::unordered_map<GLuint, std::string> g_cut_sources;
std::mutex g_cut_mutex;
// 0.6.5: what of the reflective material's draws is left out (set_hide_sphere): a place in the world and how far round it.
float g_hide[4] = {0, 0, 0, 0};
// 0.6.11 (lens_left_out): the hide sphere of the frame before the last one it was set in (radius 0: none), and that frame
float g_hide_now[4] = {0, 0, 0, 0}, g_hide_before[4] = {0, 0, 0, 0};
long g_hide_frame = -10;
// 0.6.11 (lens_left_out) counts since the start (the VR side's 10 s line): draws left out whole; of those, a vertex past the
// ball (what the ball alone would have shown: a piece) and their middle nearer the head joint of the frame before; of his
// lenses' size in first person: not near his head (drawn), not read (the ball alone); the farthest vertex (in tenths of the
// ball's radius) at most
std::atomic<long> g_lw_out{0}, g_lw_past{0}, g_lw_older{0}, g_lw_far{0}, g_lw_unread{0}, g_lw_most{0};
// 0.6.8 (set_head_follow): how far round his head the reflective material is moved with it in a held frame (0: off),
// where the move comes from (the PC harness gives its own), the draws so moved and those with no move known
float g_follow_r = 0;
bool (*g_head_move)(float r[9], float from[3], float to[3]) = &skin::head_move;
long g_follow_draws = 0, g_follow_misses = 0;
// 0.6.9 (selfie_live, set_lens): the phone's selfie lens drawn live. His camera draws of the frame are kept as they were
// drawn for the left eye (LensDraw: nothing is drawn then) and drawn ONCE more after the right eye's replay into the lens's
// own picture (lens_pass). His palette for the lens and his head's move come from skin_ik (the PC harness gives its own).
bool (*g_lens_pal_fn)(float* out, int count) = &skin::lens_palette;
bool (*g_lens_move_fn)(float r[9], float from[3], float to[3]) = &skin::lens_head_move;
constexpr size_t kLensMostDraws = 192;
constexpr GLsizei kLensMostClient = 16384;  // 0.6.11 the most indices of a piece copied from the game's memory for it
float g_sl_pal[64 * 16];  // the draw pose_skin saw last: its palette for the lens (g_sl_pal_n matrices; 0: not his)
int g_sl_pal_n = 0;

// 1.0.1 (item 62, gl/roster_draw.inl): what a character's draw needs of the game's program, asked for at its first one
struct RosterLocations {
    bool known = false;
    GLint normal = -1, uv = -1, diffuse = -1, bumps = -1, shine = -1, fx = -1, alpha = -1, outline = -1, eye = -1;
};

struct Program {
    GLuint name = 0;
    RosterLocations ro;  // 1.0.1 (item 62)
    bool linked = false;
    bool ui = false;
    GLint corr_loc = -1;
    GLint fade_loc = -1;   // vr_cut (its fragment shader's, 0.6.8): his head at the eyes left out whole (gl/head_cut.h)
    long fade_state = -2;
    bool outline_cpu = false;  // 0.6.9: SilhouetteColor and no BoneMatrices (his mask's lenses' outline): the lens ball
    GLint low_loc = -1;        // 0.6.9 vr_low, vr_low2 (its fragment shader's): his legs' fade near the eyes
    GLint low2_loc = -1;
    long low_state = -2;
    GLint hide_loc = -1;   // vr_hide (the reflective material's vertex shader's): his mask's lenses, in first person
    long hide_state = -2;
    GLint keep_loc = -1;   // 0.6.9 vr_keep (the reflective material's): the selfie lens's picture keeps it near his head alone
    GLint lens_pos_attr = -1;  // 0.6.11 (lens_left_out) the reflective material's / the lens outline's `position`
    // 0.6.9 its `world` (or `World`; mat4) and its `wvp`: where a draw is placed. One pair for both readers: the selfie
    // lens's pieces (lens_placed: world, or else wvp) and the smoother motion's things (capture_object: obj_kind)
    GLint world_loc = -1;
    GLint wvp_loc = -1;
    bool ui_in_scene = false;  // 0.6.5: named as the interface's, drew in the scene (told once)
    bool plain_told = false;
    std::vector<GLint> proj_locs;  // mat4 uniforms that may place the vertex (a perspective one: the camera's draw)
    GLint vp_loc = -1;             // the camera's view-projection, for the capture
    std::vector<UniformRec> uniforms;          // by location
    std::vector<long> saved_frame;             // by location: the frame its start value was kept in
    // by location: the array it is an element of (its first element's location, its size); size 0: not an array. The
    // game sets an array whole, in part or an element alone: all of it is kept in the first element's record.
    std::vector<std::pair<GLint, GLsizei>> array_of;
    std::vector<std::pair<GLint, UniformRec>> start_values;
    std::vector<GLint> unset_locs;             // set this frame with no value before: back to zeros
    long touched_frame = -1;
    long corr_state = -1;  // -1 identity, else frame * 2 + eye; -2 unknown
    long own_writes = 0;   // 0.6.5: times the game wrote over our own uniforms (the matrix, the fade)
    // a skinned program (character_vp: GPU skinning): its palette and the attributes that say a vertex's bones
    GLint sun_loc = -1;
    GLint night_loc = -1;     // 1.0.1 (item 72) vr_night (the city's fragment shader's): lit rooms, no sun by night (gl/night_city.h)
    GLint paint_loc = -1;     // ... and the picture it is painted with (DiffuseMapSampler)
    GLint web_loc = -1;       // 1.0.1 (item 87) vr_web (the sheets' fragment shader's): a web of the game's in his colour (gl/web_paint.h)
    GLint tint_loc = -1, glow_loc = -1;  // ... and the material's own Color, ColorIntensity
    GLint sun_soft_loc = -1;  // 1.0.0 (shad74) vr_sun (the city's fragment shader's): how it reads the sun's map (gl/sun_shadow.h)
    bool caster_layout = false;
    GLint bones_loc = -1;
    GLint bones_size = 0;
    GLint mask_loc = -1;
    GLint pos_attr = -1, slot_attr = -1, weight_attr = -1;
    // 0.6.2: one of the game's screen-space post effects (quiet_post_effect): its kind and the uniform that sets how much
    GLint ui_pos = -1, ui_mvp = -1;  // an interface program's position attribute and its matrix (hud_sheet)
    int post_kind = 0;  // PostKind
    GLint post_loc = -1;
    // 1.0.1 (item 72, gl/day_look.h): the tones and the light of its materials, and what the game gave them while an hour is on
    struct DaySlot {
        GLint loc;
        int kind;
        bool known;
        float raw[4];
    };
    std::vector<DaySlot> day;
    std::vector<GLint> sampler_locs;  // 0.6.9 (scene_msaa): its 2D samplers (which units a draw reads: chip_feedback)
    // 0.6.9 (warp_objects): how its draws place a thing that may move by itself (ObjKind; with world_loc, wvp_loc), its
    // `position`
    int obj_kind = 0;
    GLint obj_pos_attr = -1;
    // 0.6.9 (multiview R3, set_eye_crop): the radial blur's `center` (the god rays' centre, texture space): written mapped
    // into the eye's own frustum before its draws (crop_centre); the replay's value as its commands set it
    GLint center_loc = -1;
    bool center_mapped = false;  // the program holds a mapped value now (the game's is put back when no crop is on)
    float center_replay[2] = {0, 0};
    bool center_replay_set = false;
    // 0.6.9 (multiview R2): its GLSL ES 3.00 twin (gl/mv_twin.h), both eyes in one draw (mv_draw)
    std::string mv_vs, mv_fs;                         // the texts the driver was given (kept at its link)
    std::vector<std::pair<GLint, GLenum>> mv_samplers;  // every sampler: location, type (the units a draw reads)
    GLuint twin = 0;
    int twin_state = 0;                // 0 not made yet, 1 made, -1 refused
    std::string twin_why;
    std::vector<GLint> twin_loc;       // by the program's location: the twin's
    std::vector<long> twin_synced;     // by the program's location: the value's serial the twin holds
    GLint twin_corr = -1, twin_fade = -1, twin_low = -1, twin_low2 = -1, twin_hide = -1;
    long twin_corr_key = -3, twin_fade_key = -3, twin_low_key = -3, twin_hide_key = -3;
    bool twin_checked = false;         // its first draw looked at (a GL error: not used again)
    bool twin_wanted = false;          // to be made between frames
    int twin_tries = 0;                // asked for before its texts were kept
    // 1.0.1 (gl/twin_look.h): the smooth cuts' switch, each eye's own place for its reflections
    GLint twin_smooth = -1, twin_smooth_cut = -1, twin_eye_off = -1;
    int twin_smooth_now = 0;
    long twin_eye_key = -3;
    bool twin_no_look = false;         // a twin with them was not made: made again without
    bool twin_cuts = false, twin_could_cut = false;  // the smooth cuts are in its text; ... would be with the option on
    bool twin_packs = false;           // 0.6.11: its fragment twin carries its depth as a colour too (kMvPacked)
    // 1.0.1 (perf87, option lean_gl): the game's values this program itself was not sent (its twin draws; `uniforms` has them):
    // the uniform's (or its array's first) location, its kind, the elements from there on
    struct Waiting {
        GLint loc;
        int fn;
        GLsizei n;
    };
    std::vector<Waiting> waiting;
    long replay_frame = -1;            // the frame whose replay draws with it
};

// 0.6.9 (selfie_live) one of his draws kept for the selfie lens's picture, as the game drew it for the left eye: its program,
// uniforms (g_sl.uniforms, the values the layer's shadow had), state, textures and buffers (with the versions they had: the
// copies the right eye's replay draws from, alive until the frame's end), indices, his palette for the lens, and the
// lens's matrix for it.
struct LensUniform {
    GLint loc = -1;
    std::uint8_t fn = 0;
    GLboolean transpose = GL_FALSE;
    GLsizei count = 0;
    size_t at = 0;  // in g_sl.udata
};
struct LensDraw {
    GLuint program = 0;
    int kind = 0;  // 0 his (his palette for the lens), 1 his mask's piece (the reflective material: kept near his head),
                   // 2 its outline (drawn whole)
    GLenum mode = GL_TRIANGLES, type = GL_UNSIGNED_SHORT;
    GLsizei count = 0;
    std::uintptr_t indices = 0;
    State s;
    int buf_v[kAttribs] = {};
    int elem_v = 0;
    int tex_v[kUnits] = {}, cube_v[kUnits] = {};
    size_t u_first = 0, u_n = 0;
    size_t pal = 0;  // in g_sl.floats
    GLsizei pal_n = 0;
    Mat4 corr = Mat4::identity();
    float keep[4] = {0, 0, 0, 0};
    const void* client[kAttribs] = {};    // 0.6.11 the frame's copies of the arrays it reads in the game's memory (his mask's
    const void* client_idx = nullptr;     // pieces, which the game skins there), and of its indices there (g_arena's)
};
struct SelfieLens {
    bool on = false;
    long set_frame = -1;     // the frame set_lens was for
    Mat4 corr = Mat4::identity();
    int w = 0, h = 0;
    float head[3] = {0, 0, 0};
    float radius = 0;
    std::vector<LensDraw> draws;  // (the first n this frame's; kept between frames, so no frame allocates)
    size_t n = 0;
    std::vector<LensUniform> uniforms;
    std::vector<std::uint32_t> udata;
    std::vector<float> floats;
    GLuint fbo = 0, color = 0, depth = 0;
    int made_w = 0, made_h = 0;
    bool failed = false;
    int error_frames = 0;
    bool without_next = false;
    long without_frame = -1;
    long left_out = 0;       // his draws left out of the held frames for the backdrop
    long pieces_unmoved = 0; // his mask's pieces with no move of his head known (not kept)
    float scene_clear = 1;   // the depth the game last cleared its scene's framebuffer to
    bool told = false;
    LensPicture pic;
};
SelfieLens g_sl;

// 0.6.2, the owner's 0.6.1 "the blur when I let go and dive ruins the screen": the game's compositor (gamedata.pak
// Compositor*.xml + CompositorMaterialParams.xml) ends its swing / dive / launch sequence (Compose_MotionBlur, pushed by
// Visual::SetMotionBlur 0x1b42f0) with a full-screen motion blur pass, and has a radial blur pass and screen distortions
// (Compose_RadialBlur, Compose_Twisted*). Each is a picture-space effect: in a headset it is drawn on the eye's view
// whatever the eye does, and the motion blur blurs every head turn. In 3D (both views) each is set to its no-effect value
// as it is drawn, so the pass is an exact copy of the picture it reads (the pass itself must still draw: it is what writes
// the eye's picture). RedMemories' "Motion blur" option cannot do it: the game writes the strength again unscaled right
// after its SetMotionBlur (0x2e0244: str r1, [r0, #0x68] with the same value) - notes in the session 20 render report.
enum PostKind {
    kPostNone = 0,
    kPostMotionBlur,    // pfx_motionblur (CurViewProjInv, PrevViewProj, Strength): Strength 0 = five taps of one texel
    kPostRadialBlur,    // chd_radialblur (center, strength): strength 0 = eight taps of one texel; on the picture only
                        // (its god-ray passes draw 512x512 targets and are left as they are)
    kPostTwist,         // pfx_twisted (TwistIntensity): 0 = mix(scene, twisted, 0) = the scene
    kPostTwistTranslate,  // pfx_twisted, Translation (PreviousSceneSampler): mask = 1 - TwistIntensity: 1 = the scene
    kPostKinds
};
const char* const kPostName[kPostKinds] = {"", "motion blur", "radial blur", "screen distortion",
                                           "screen distortion (a transition)"};
long g_post_quieted[kPostKinds] = {};

std::mutex g_programs_mutex;
std::vector<std::unique_ptr<Program>> g_programs;
Program* g_cur_prog = nullptr;
Program* g_replay_prog = nullptr;
std::vector<Program*> g_touched_programs;

Program* program_for(GLuint name, bool create) {
    std::lock_guard<std::mutex> lock(g_programs_mutex);
    if (name == 0) {
        return nullptr;
    }
    if (name >= g_programs.size()) {
        if (!create) {
            return nullptr;
        }
        g_programs.resize(static_cast<size_t>(name) + 64);
    }
    if (!g_programs[name] && create) {
        g_programs[name] = std::make_unique<Program>();
        g_programs[name]->name = name;
    }
    return g_programs[name].get();
}

// ---------------------------------------------------------------------------------------------------------------
// Buffers, framebuffers, sizes

struct Buffer {
    GLsizeiptr size = 0;
    GLenum usage = GL_STATIC_DRAW;
    long used_frame = -1;   // a replayed draw used its content since its last copy
    long frame = -1;        // the frame `version` and `copies` belong to
    int version = 0;
    std::vector<GLuint> copies;  // copies[v]: its content while it was version v
    // An element buffer that a draw with vertices in the game's memory read (index_range): its content, kept as it is
    // written from then on, and the vertices each draw of it reaches, until it is written again.
    bool cpu_wanted = false, cpu_valid = false;
    std::vector<std::uint8_t> cpu;
    std::unordered_map<std::uint64_t, std::pair<GLuint, GLuint>> ranges;
    void* mapped = nullptr;
    // hud_sheet's: the interface's positions read from it, until it is written again, and how often they were read
    std::unordered_map<std::uint64_t, std::vector<float>> places;
    int place_reads = 0;
    // 0.6.9 (warp_objects): its writes (a serial counted over all buffers: the last one's) and the frame of the last
    long obj_serial = 0;
    long obj_written = -10;
    bool obj_whole = false;     // 0.6.10 (feel64): its last write a whole glBufferData (not a part: sub-data, a map)
    // 1.0.1 (item 19, obj_writes.h): the bytes written in this frame and the last (obj_wr[frame & 1]), so a draw is left
    // out only when the bytes IT reads were written; an index buffer's content as the game wrote it (obj_idx, current
    // while obj_idx_ok; obj_idx_read: the frame of its last read back) and the index ranges of the draws read from it
    ObjWrites obj_wr[2];
    bool obj_idx_ok = false;
    long obj_idx_read = -1000;
    std::vector<std::uint8_t> obj_idx;
    std::vector<ObjSpan> obj_spans;
};
std::unordered_map<GLuint, Buffer> g_buffers;

struct Attach {
    GLenum kind = 0;  // 0 none, GL_TEXTURE, GL_RENDERBUFFER
    GLuint name = 0;
    GLenum textarget = 0;
    GLint level = 0;
    GLsizei samples = 0;
    GLint zoffset = 0;
    bool is3d = false;
};
enum { kAttColor = 0, kAttDepth = 1, kAttStencil = 2, kAttCount = 3 };
struct Fbo {
    Attach att[kAttCount];
    long saved_frame = -1;
    Attach saved[kAttCount];
};
struct ShadowVertex { float xyz[3], indices[4], weights[4]; };
ShadowVertex phone_mesh[36];
float phone_world[8][3];
bool phone_ready = false;
std::vector<ShadowVertex> mask_cast, mask_cast_now;  // 1.0.1 (item 57) the held mask's triangles: the next cast's, the one drawn
GLuint sun_depth = 0;
long sun_frame = -2, phone_cast = -2;
long g_caster_frame = -1;
GLuint g_caster_color = 0, g_caster_depth = 0;
std::unordered_map<GLuint, Fbo> g_fbos;
std::vector<GLuint> g_saved_fbos;
std::unordered_map<GLuint, std::pair<int, int>> g_tex_size;
std::unordered_map<GLuint, std::pair<int, int>> g_rb_size;

// ---------------------------------------------------------------------------------------------------------------
// Frame

std::atomic<pid_t> g_gl_tid{0};
EGLContext g_context = EGL_NO_CONTEXT;
bool g_context_changed = false;
bool g_synced = false;
int g_game_w = 1920, g_game_h = 1080;
// The scene's real size (set_scene_size, gl/scene_size.h): what the eyes' pictures and the game's own screen-sized
// surfaces are made at; 0: the game's size. g_state and everything told to the game stay in the game's own dots.
int g_scene_w = 0, g_scene_h = 0;
struct Blank {
    GLint internal = 0;
    GLenum format = 0, type = 0;
};
std::unordered_map<GLuint, Blank> g_blank_tex;       // textures made empty at the game's size: drawn into or filled?
std::unordered_set<GLuint> g_scaled_tex, g_scaled_rb;  // the surfaces made at the scene's size instead
struct RbMade {
    int ms = -1;  // -1: glRenderbufferStorage; else r_rbms's index
    GLsizei samples = 0;
    GLenum format = 0;
};
std::unordered_map<GLuint, RbMade> g_rb_made;        // renderbuffers of the game's screen size, how each was made
bool g_screen_scaled = false;                        // framebuffer 0 is an eye's picture (not the flat one) now
bool g_draw_scaled = false;                          // the framebuffer drawn into is at the scene's size
// 1.0.0 (shad74, set_shadow_quality; gl/sun_shadow.h): the sun's shadow map made finer by the layer: its texture (the
// game's, known by the city's draws that read it) `now` dots a side where the game's own are `own`. The game draws into it
// in its own dots: viewport and scissor are so many times as large there (g_draw_sun), as the scene's surfaces' are.
struct SunMap {
    GLuint tex = 0;
    int own = 0, now = 0;
    int refused = -1;  // the quality the driver had no map for (the game's own size then; tried again with another)
    int changed = 0;   // times another texture was taken for it (two in turn: left alone)
};
SunMap g_sun;
int g_draw_sun = 1;
std::atomic<int> g_sun_want{kSunOwn};
int g_sun_quality = kSunOwn;  // this frame's
// 0.6.5 (set_eye_area): the columns of the scene's pictures each eye can see (both eyes share the game's one frustum: a
// fifth of it is the other eye's alone). While on, whatever is drawn into them is cut to it: the scissor test is then
// always on for the driver there, and the game's own scissor (g_state) is put together with it.
Rect g_area[2];
bool g_area_on = false;
bool g_replay_area = false;  // the same in the right eye's replay (kScissor's a[4])
Rect g_hand[2];              // 0.6.6 (set_hand_columns): what each eye is handed, the depth copies' own part
bool g_hand_on = false;
bool g_plain_way = false;    // 0.6.6 (set_plain_way)

// (the last: the flat picture, the game's own size, when the eyes' are of another)
constexpr int kFlatTarget = kTargetCount;
GLuint g_tex[kTargetCount + 1] = {}, g_depth[kTargetCount + 1] = {}, g_fbo[kTargetCount + 1] = {};
int g_target_w = 0, g_target_h = 0, g_target_scene_w = 0, g_target_scene_h = 0;
int g_target_dots[kTargetCount + 1][2] = {};  // 0.6.7: each target's size as made (remake_targets_keeping)

bool reshaped() { return g_scene_w > 0 && g_scene_h > 0 && (g_scene_w != g_game_w || g_scene_h != g_game_h); }
int scene_w() { return reshaped() ? g_scene_w : g_game_w; }
int scene_h() { return reshaped() ? g_scene_h : g_game_h; }
Rect to_scene(bool scaled, const Rect& r) {
    return scaled ? scale_rect(r, g_game_w, g_game_h, scene_w(), scene_h()) : r;
}

Mode g_mode = Mode::kFlat;
bool g_in_frame = false;
bool g_recording = false;
bool g_replaying = false;
long g_frame = 0;
Mat4 g_corr[2];
GLuint g_virtual0 = 0;  // the real framebuffer the game's 0 is now
bool g_target_screen_like = true;
bool g_stereo_off = false;
FrameResult g_result;

Camera g_camera;
Camera g_cam_candidate;
// The VR side's matrices from the frame's own camera, as soon as it is seen (set_corr_source).
CorrSource g_corr_source = nullptr;
// The eyes' matrices and the fade as a draw had them. They can change in mid frame (a second camera's draws, g_corr_source):
// each change is a version of its own, kept for the frame, and a recorded draw says which it had, so the right eye's
// replay gives each draw the matrix made with the left one's, not the frame's last for all.
struct CorrVersion {
    Mat4 m[2];
    bool fade_on = false;
    float fade[16] = {};  // 0.6.8 vr_cut (a matrix)
    bool lens_on = false;  // 0.6.9 the lens ball (set_lens_ball)
    float lens[16] = {};
    bool low_on = false;   // 0.6.9 his legs' fade (set_low_fade)
    float low[16] = {}, low2[16] = {};
    float hide[4] = {0, 0, 0, 0};
    float eye_off[6] = {};  // 1.0.1 (set_eye_places): each eye off the camera, in the world
    long serial = 0;  // never the same twice: a program's matrix is set again when it changes
};
std::vector<CorrVersion> g_corr_versions;  // this frame's
bool g_corr_dirty = true;                  // g_corr or the fade changed since the last one
long g_corr_serial = 0;
float g_eye_off[6] = {};                   // 1.0.1 (set_eye_places)
int g_corr_versions_most = 0;              // in a frame, since the last line of counts
Camera g_corr_cam;           // the camera the matrices were last made from, this frame
bool g_corr_cam_valid = false;
long g_cam_area = -1;

int g_programs_logged = 0;

// The deferred deletions.
std::vector<GLuint> g_del_buffers, g_del_textures, g_del_fbos, g_del_rbs, g_del_programs;

// Copies of buffers, for reuse.
std::vector<std::pair<GLsizeiptr, GLuint>> g_copy_pool;
std::vector<std::pair<GLsizeiptr, GLuint>> g_copies_in_use;  // this frame's, each with the size it was made with
long g_copy_count = 0, g_client_copies = 0, g_unknown_ranges = 0;
// 0.6.10 (feel64, the frame rate): a draw drawn for both eyes at once (kFlagMv) is left out of the right eye's replay, so
// the copies of its client arrays and indices for the replay were never read (0.6.9 made them all: 83-105 k a 900 frames,
// log 18): not made now. Counted with their bytes (the 900 frames' line), and the bytes still copied.
long g_client_skipped = 0;
double g_client_bytes = 0, g_client_skipped_bytes = 0;
// 0.6.10 (feel64, SpaceWarp and the people: "low FPS animations of some of the civilians"): the draws of cars and people
// left out of their own motion because a buffer they read was written in this frame or the last, told apart: people
// (skinned) or rigid, that buffer written whole or in part (the 900 frames' line). Whole writes every frame = CPU-skinned
// or rebuilt (last frame's places gone); part writes = a pool written piece by piece (the draw's own piece may be old).
long g_obj_left_skinned = 0, g_obj_left_rigid = 0, g_obj_left_whole = 0, g_obj_left_part = 0;
// 1.0.1 (item 19, obj_writes.h): draws kept though a buffer they read was written in this frame or the last (their own
// bytes untouched: 1.0.0 left them out), those left out by what reached their own bytes (sub-data, a map, a whole
// glBufferData) or whose indices were not known, and the index copies read back from the GPU (the 900 frames' line)
long g_obj_kept_part = 0, g_obj_left_sub = 0, g_obj_left_map = 0, g_obj_left_all = 0, g_obj_left_unknown = 0;
long g_obj_idx_reads = 0, g_obj_read_frame = -1;
constexpr GLsizeiptr kObjMostIndexBytes = 16 << 20;  // an index buffer's copy at most (larger: never kept nor read back)
constexpr long kObjReadAgain = 90;                   // a buffer read back again not within this many frames
long g_hud_sheets = 0, g_index_reads = 0, g_bound_deletes = 0, g_tex_copy_count = 0, g_tex_copy_fails = 0, g_replay_error_count = 0;

// ES 3.1 by name (some drivers' libGLESv3 lack the symbols).
PFNGLPROGRAMUNIFORMMATRIX4FVPROC p_program_uniform_m4 = nullptr;

// Extension functions the runtime asks eglGetProcAddress for.
using PFN_FbTex2DMS = void (*)(GLenum, GLenum, GLenum, GLuint, GLint, GLsizei);
using PFN_RbStorageMS = void (*)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
using PFN_MapBuffer = void* (*)(GLenum, GLenum);
using PFN_UnmapBuffer = GLboolean (*)(GLenum);
using PFN_FbTex3D = void (*)(GLenum, GLenum, GLenum, GLuint, GLint, GLint);
PFN_FbTex2DMS r_fbtex2dms[2] = {};  // EXT, IMG
// [0] EXT (or ES 3.0's, as the runtime asked last), [1] IMG; 0.6.9: [2] the layer's own EXT one (kRbmsOwnExt, the scene's
// anti-aliasing on the chip: chip_convert)
PFN_RbStorageMS r_rbms[3] = {};
constexpr int kRbmsOwnExt = 2;
PFN_MapBuffer r_map = nullptr;
PFN_UnmapBuffer r_unmap = nullptr;
PFN_FbTex3D r_fbtex3d = nullptr;

// ---- 0.6.9 (msaa; the owner's 0.6.8 test: "still too blurry ... grainy ... I know for a fact there's a way to get this
// game to render ... crisper"): RedMemories' 4x anti-aliased scene RESOLVED ON THE CHIP. Its host draws the game's scene
// framebuffer (7: colour texture 45, depth texture 46) in its own framebuffer (19) of two multisampled renderbuffers and
// resolves them with a blit (COLOR|DEPTH) as the game leaves it (re/host.dis ms_resolve). On the Quest's tiled GPU every
// sample of both is stored to memory and read back by the blit, and a renderbuffer cannot be foveated: the 3D scene never
// was. Here (option scene_msaa, on): the colour is drawn straight into texture 45 through
// glFramebufferTexture2DMultisampleEXT (resolved on the chip as each tile is stored: no 4 samples in memory, no colour
// blit) and takes the texture foveation; the depth stays a multisampled RENDERBUFFER (made with
// glRenderbufferStorageMultisampleEXT: the extension's framebuffers take no other) that the game's own blit resolves into
// texture 46 as before, DEPTH only (EXT_multisampled_render_to_texture2 rev. 4: "If the multisample buffer is a
// depth/stencil renderbuffer then it is not discarded"; only a multisample depth TEXTURE is). A probe proves that on the
// driver once (chip_probe), every change is checked (framebuffer status, GL errors) and anything off goes back to 0.6.8's
// way at the next frame's start (chip_revert), said in the log; Off is exactly 0.6.8's way.
struct OnChip {
    std::atomic<bool> want{true};  // the option (set_scene_msaa)
    // the runtime's anti-aliased scene, as its resolve blit showed it (chip_learn)
    bool known = false;
    GLuint ms_fb = 0, resolve_fb = 0, color_rb = 0, depth_rb = 0, tex = 0;
    GLsizei samples = 0;
    bool depth_stencil = false;  // the depth renderbuffer is the stencil's too
    // on the chip now (chip_convert)
    bool on = false;
    int depth_ms_was = -1;     // how its depth renderbuffer was made before (RbMade.ms; -1: not made again)
    bool color_small = false;  // its colour renderbuffer, no longer drawn, made tiny (memory)
    int probe = 0;             // the driver's probe: 0 not run, 1 held, -1 failed
    bool refused = false;      // not tried again this run (a failure; the option still turns it off and on)
    bool due = false;          // back to 0.6.8's way at the next frame's start (a failure seen in a frame)
    unsigned gone = 0;         // the runtime deleted some of its objects (kGone*): forgotten at the next frame's start
    bool host_changed = false; // the runtime attached something else to its framebuffer itself
    int checks = 0;            // the converted blits whose GL errors were looked at
    long colour_blits_saved = 0, feedback = 0;
    // 1.0.1: the scene's picture as last resolved, for a draw in the scene that samples the scene's own texture (chip_feedback)
    GLuint read_tex = 0;
    int read_w = 0, read_h = 0;
    GLint read_param[4] = {-1, -1, -1, -1};  // its filter and wrap: the game's texture's (sampled as that is)
    long read_frame = -1000;     // the last frame such a draw came in: the copy kept at each resolve while they come
    bool read_ready = false;     // a copy is there
    unsigned swapped = 0;        // the units given it for the draw being made (bit a unit), put back after it
    Attach color_was;          // its framebuffer's colour attachment before (the renderbuffer)
    char why[200] = "the game's anti-aliased scene not seen yet";
    // 0.6.9 (scene_fov): the scene on the chip takes the foveation itself (its texture: apply_foveation), else 0.6.8's way
    // (the eye's own target, at most Low)
    std::atomic<bool> fov_want{true};  // the option (set_scene_fov)
    int fov_probe = 0;                 // the driver's probe with a foveated texture: 0 not run, 1 held, -1 failed
    bool fov_refused = false;          // not tried again this run
    bool fov_on = false;               // the scene's texture foveated now
    int fov_told = -1;                 // what the log said last (fov_on)
    char fov_why[200] = "the scene not on the chip yet";
};
OnChip g_chip;
constexpr unsigned kGoneFb = 1, kGoneColorRb = 2, kGoneDepthRb = 4, kGoneTex = 8, kGoneResolveFb = 16;
PFN_FbTex2DMS p_chip_fbtex = nullptr;  // glFramebufferTexture2DMultisampleEXT, the layer's own
void chip_learn(GLuint read_fb, GLuint draw_fb);
GLbitfield chip_blit_mask(GLbitfield mask);
void chip_failed(const char* what);
void chip_changed(const char* what);
void chip_feedback(const Program& p);
void chip_feedback_done();
void chip_keep_read();
struct ChipReads {  // 1.0.1: in a draw's scope: the game's own texture back at its units after it
    ~ChipReads() {
        if (g_chip.swapped != 0) chip_feedback_done();
    }
};
bool chip_fov_ready(int eye);
void chip_fov_first(int eye, float fx, float fy);
void chip_fov_tell(bool on, const char* why);

// ---- 0.6.9 (warp_objects; the owner: "cars, people and his webs judder" in SpaceWarp's made frames): the frame's draws of
// things that move by themselves (gl/object_draws.h; gl_layer.h set_warp_objects), kept as the left eye draws them
// (capture_object), checked at the frame's end (finish_objects: the frame's own camera, buffers unwritten since), for the
// smoother motion (vr/space_warp.cpp) to draw again into the headset's motion images with their own movement.
enum ObjKind {
    kObjNone = 0,
    kObjRigidVp,   // world * position, then viewprojection (textured_vp, lightmap_vp: cars' parts, props, the city)
    kObjRigidWvp,  // wvp * position with world set too (reflection_vp: paint, glass): taken when wvp = the camera's * world
    kObjSkinned,   // the palette (BoneMatrices: model to the world), then viewprojection (character_vp: people)
};
struct ObjCapture {
    ObjDraw d;
    int kind = kObjNone;
    float vp[16] = {};    // its viewprojection as uploaded (its wvp for kObjRigidWvp)
    GLuint buf[4] = {};   // the buffers it reads and each one's write serial then
    long serial[4] = {};
    std::uintptr_t lo[4] = {}, hi[4] = {};  // 1.0.1 (item 19): the bytes [lo, hi) it reads of each
};
std::atomic<bool> g_obj_want{false};  // set_warp_objects: the option on and smoother motion making this frame's motion
bool g_obj_on = false;                // this frame's draws are kept (g_obj_want at its start, 3D, not held)
long g_obj_serial = 0;               // the buffers' writes, counted
std::vector<ObjCapture> g_obj_caps;  // this frame's, as drawn
std::vector<ObjDraw> g_obj_draws;    // this frame's, checked (object_frame)
std::vector<float> g_obj_bones;      // the palettes of both
ObjFrame g_obj_frame;
int g_obj_written_now = 0, g_obj_too_many = 0;
float g_cam_raw_candidate[16] = {};  // the frame's camera's viewprojection as the game uploaded it (g_cam_candidate's)
constexpr size_t kObjMostDraws = 2048, kObjMostPalettes = 384;

// bionic's gettid() returns the thread's cached id (no system call; 0.5.1 made ~6000 a frame here)
inline bool on_gl() { return gettid() == g_gl_tid.load(std::memory_order_relaxed); }

// ---------------------------------------------------------------------------------------------------------------
// Recording

std::unordered_set<GLuint> g_frame_targets;      // textures drawn or copied into this frame

enum Op : std::uint16_t {
    kActiveTexture, kBindTexture, kBindBuffer, kBindFramebuffer, kBindRenderbuffer, kBlendColor, kBlendEquationSep,
    kBlendFuncSep, kClearColor, kClearDepth, kClearStencil, kColorMask, kCullFace, kDepthFunc, kDepthMask,
    kDepthRange, kEnable, kDisable, kFrontFace, kLineWidth, kPolygonOffset, kSampleCoverage, kScissor, kViewport,
    kStencilFuncSep, kStencilMaskSep, kStencilOpSep, kPixelStore, kUseProgram, kUniform, kVertexAttrib4,
    kAttribPointer, kEnableAttrib, kDisableAttrib, kTexParami, kTexParamf, kTexParamiv, kTexParamfv, kClear,
    kDrawArrays, kDrawElements, kCopyTexImage, kCopyTexSubImage, kGenerateMipmap, kBlit, kFbTexture2D,
    kFbRenderbuffer, kFbTexture2DMS, kFbTexture3D, kInvalidate, kSceneDepth,
    kMvStart, kMvStop, kMvUnfold,  // 0.6.9 (multiview R2): the scene's layers (mv_* below)
};

struct Cmd {
    std::uint16_t op;
    std::uint16_t flags;
    std::uint32_t n;
    std::uint64_t a[6];
    const void* p;
};
constexpr std::uint16_t kFlagCorr = 1;
constexpr std::uint16_t kFlagSkip = 2;
constexpr std::uint16_t kFlagMv = 4;  // 0.6.9 (multiview R2): drawn for both eyes at once (the replay leaves it out)

std::vector<Cmd> g_cmds;

class Arena {
public:
    void* alloc(size_t n) {
        n = (n + 15) & ~static_cast<size_t>(15);
        if (m_cur < 0 || m_used + n > m_sizes[static_cast<size_t>(m_cur)]) {
            m_cur++;
            m_used = 0;
            while (static_cast<size_t>(m_cur) < m_blocks.size() && m_sizes[static_cast<size_t>(m_cur)] < n) {
                m_cur++;
            }
            if (static_cast<size_t>(m_cur) >= m_blocks.size()) {
                const size_t size = std::max<size_t>(4u << 20, n);
                m_blocks.emplace_back(new std::uint8_t[size]);
                m_sizes.push_back(size);
                m_cur = static_cast<int>(m_blocks.size()) - 1;
            }
        }
        void* p = m_blocks[static_cast<size_t>(m_cur)].get() + m_used;
        m_used += n;
        return p;
    }
    void reset() {
        m_cur = -1;
        m_used = 0;
    }

private:
    std::vector<std::unique_ptr<std::uint8_t[]>> m_blocks;
    std::vector<size_t> m_sizes;
    int m_cur = -1;
    size_t m_used = 0;
};
Arena g_arena;

inline std::uint64_t fbits(float f) {
    std::uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
inline float bitsf(std::uint64_t v) {
    const auto u = static_cast<std::uint32_t>(v);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

inline Cmd& rec(Op op) {
    g_cmds.push_back(Cmd{op, 0, 0, {0, 0, 0, 0, 0, 0}, nullptr});
    return g_cmds.back();
}
inline void rec2(Op op, std::uint64_t a0, std::uint64_t a1 = 0, std::uint64_t a2 = 0, std::uint64_t a3 = 0) {
    Cmd& c = rec(op);
    c.a[0] = a0;
    c.a[1] = a1;
    c.a[2] = a2;
    c.a[3] = a3;
}
inline const void* copy_blob(const void* data, size_t n) {
    if (data == nullptr || n == 0) {
        return nullptr;
    }
    void* p = g_arena.alloc(n);
    std::memcpy(p, data, n);
    return p;
}

// The buffer's entry, its versions those of this frame.
Buffer& buf_frame(GLuint name) {
    Buffer& b = g_buffers[name];
    if (b.frame != g_frame) {
        b.frame = g_frame;
        b.version = 0;
        b.copies.clear();
        b.used_frame = -1;
    }
    return b;
}

GLuint resolve_buffer(GLuint name, int version) {
    if (name == 0) {
        return 0;
    }
    auto it = g_buffers.find(name);
    if (it == g_buffers.end() || it->second.frame != g_frame) {
        return name;
    }
    const Buffer& b = it->second;
    return version < static_cast<int>(b.copies.size()) ? b.copies[static_cast<size_t>(version)] : name;
}

void rec_bind_buffer(GLenum target, GLuint name) {
    const int version = name != 0 ? buf_frame(name).version : 0;
    rec2(kBindBuffer, target, name, static_cast<std::uint64_t>(version));
}

GLuint copy_from_pool(GLsizeiptr need, GLsizeiptr& size) {
    size = 256;
    while (size < need) size <<= 1;
    for (size_t i = 0; i < g_copy_pool.size(); i++) {
        if (g_copy_pool[i].first == size) {
            const GLuint b = g_copy_pool[i].second;
            g_copy_pool.erase(g_copy_pool.begin() + static_cast<long>(i));
            return b;
        }
    }
    GLuint b = 0;
    glGenBuffers(1, &b);
    glBindBuffer(GL_COPY_WRITE_BUFFER, b);
    glBufferData(GL_COPY_WRITE_BUFFER, size, nullptr, GL_STREAM_DRAW);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
    return b;
}

// ---------------------------------------------------------------------------------------------------------------
// Textures written in mid frame, as the buffers: one that a recorded draw of this frame used is copied (on the GPU) before
// it is written, and the replay's draws from before the write use the copy. A texture new or not used yet this frame (a
// load: nearly all of them) costs nothing. What the GPU draws into is not copied: the replay draws it again.

struct TexLevel {
    GLsizei w = 0, h = 0;
    GLenum internal = 0, format = 0, type = 0;  // (type 0: a compressed one, `bytes` long)
    GLsizei bytes = 0;
};
constexpr int kTexParams = 4;
constexpr GLenum kTexParamName[kTexParams] = {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER, GL_TEXTURE_WRAP_S,
                                              GL_TEXTURE_WRAP_T};
struct Tex {
    GLenum target = GL_TEXTURE_2D;
    std::vector<TexLevel> levels[6];             // (a 2D texture's in the first)
    GLint param[kTexParams] = {-1, -1, -1, -1};  // as the game set them; -1: not known
    long used_frame = -1;                        // a recorded draw of this frame had it bound, since its last copy
    long frame = -1;                             // the frame `copies` belong to
    std::vector<GLuint> copies;                  // copies[v]: its content while it was version v
    long param_frame = -1;                       // the frame param_saved belongs to
    unsigned param_saved = 0;                    // parameters whose value at the frame's start is kept
};
std::unordered_map<GLuint, Tex> g_tex_of;
struct TexParamStart {
    GLuint tex = 0;
    GLenum target = 0, pname = 0;
    GLint value = 0;
};
std::vector<TexParamStart> g_tex_param_starts;  // this frame's
int g_tex_copies_now = 0;                       // this frame's
unsigned g_units_dirty = ~0u;                   // units bound since the last recorded draw

GLuint bound_texture(GLenum target) {
    const int u = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
    if (u < 0 || u >= kUnits) return 0;
    if (target == GL_TEXTURE_2D) return g_state.tex2d[u];
    if (target == GL_TEXTURE_CUBE_MAP || (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z)) {
        return g_state.cube[u];
    }
    return 0;
}

// The texture's version now (0 until it is copied in this frame).
int texture_version(GLuint name) {
    if (g_tex_copies_now == 0 || name == 0) return 0;
    const auto it = g_tex_of.find(name);
    return it != g_tex_of.end() && it->second.frame == g_frame ? static_cast<int>(it->second.copies.size()) : 0;
}
GLuint resolve_texture(GLuint name, int version) {
    if (g_tex_copies_now == 0 || name == 0) return name;
    const auto it = g_tex_of.find(name);
    if (it == g_tex_of.end() || it->second.frame != g_frame) return name;
    const std::vector<GLuint>& c = it->second.copies;
    return version >= 0 && version < static_cast<int>(c.size()) ? c[static_cast<size_t>(version)] : name;
}

// A recorded draw: the textures bound are used by it.
void mark_textures_used() {
    if (g_units_dirty == 0) return;
    for (int u = 0; u < g_units_used && u < kUnits; u++) {
        if ((g_units_dirty & (1u << u)) == 0) continue;
        for (const GLuint t : {g_state.tex2d[u], g_state.cube[u]}) {
            if (t != 0) g_tex_of[t].used_frame = g_frame;
        }
    }
    g_units_dirty = 0;
}

// ---- 0.6.8 (perf44; the owner: "still not as crisp as I would prefer"): anisotropic filtering on the game's own
// mipmapped textures. The game samples its city trilinear: a street or a wall seen at a slant (most of a city around you
// in VR) blurs into its small mip levels. Every texture the game gives a mipmapped minifying filter (2D or cube) also
// gets GL_TEXTURE_MAX_ANISOTROPY_EXT = the option (Performance > Texture sharpness), at most the driver's most; a value
// the game sets itself is kept where it is higher. Textures without mipmaps (the game's render targets) keep the game's
// own value, the port's own surfaces are never touched. Changed at once: every such texture set again at the next
// frame's start (begin_frame), its binding put back. The right eye's copies of a texture get the same (copy_texture).
constexpr GLenum kAnisoParam = 0x84FE;  // GL_TEXTURE_MAX_ANISOTROPY_EXT
constexpr GLenum kAnisoMost = 0x84FF;   // GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
struct AnisoTex {
    GLenum target = GL_TEXTURE_2D;
    bool mip = false;    // the game's minifying filter uses mipmaps
    float game = 1.0f;   // the game's own value (1: it set none)
    float set = 1.0f;    // the driver's now
    float bias = 0.0f;   // 1.0.1 (items 49, 50): its mip level bias now (GL_QCOM_texture_lod_bias; 0: the game's own)
};
std::unordered_map<GLuint, AnisoTex> g_aniso_tex;  // every texture the game set a filter or an anisotropy on
std::atomic<int> g_aniso_want{1};                  // the option (1 off), from any thread
int g_aniso_now = 1;                               // in force (the game's GL thread)
float g_aniso_most = 0.0f;                         // the driver's most; -1: none (no GL_EXT_texture_filter_anisotropic)
long g_aniso_game_sets = 0;                        // the game's own anisotropy calls (the log)

bool mip_filter(GLint f) {
    return f == GL_NEAREST_MIPMAP_NEAREST || f == GL_LINEAR_MIPMAP_NEAREST || f == GL_NEAREST_MIPMAP_LINEAR ||
           f == GL_LINEAR_MIPMAP_LINEAR;
}
float aniso_most() {
    if (g_aniso_most == 0.0f) {
        const auto* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        GLfloat most = 0;
        if (ext != nullptr && std::strstr(ext, "GL_EXT_texture_filter_anisotropic") != nullptr) glGetFloatv(kAnisoMost, &most);
        g_aniso_most = most >= 1.0f ? most : -1.0f;
        LOGI("gl: anisotropic filtering %s", g_aniso_most >= 1.0f ? ("offered, " + std::to_string(static_cast<int>(
                                                                         g_aniso_most)) + "x at most").c_str()
                                                                   : "not offered by the driver");
    }
    return g_aniso_most;
}
// ---- 1.0.1 (items 49, 50; the owner: "as clear and crisp as possible"; a Quest 2 tester: "distant objects appear
// excessively blurry"): the textures' mip level bias on the game's mipmapped textures (Performance > Texture detail far
// away): a negative bias picks their sharper mip levels a little further out (~0 ms). GLES has no per-texture bias of its
// own; GL_QCOM_texture_lod_bias (TEXTURE_LOD_BIAS_QCOM) gives it, clamped to the driver's MAX_TEXTURE_LOD_BIAS. Where the
// driver has no such extension nothing changes and the log says so ("1.0.1 texture detail far away: ... not offered").
// The same walk as the anisotropy (g_aniso_tex: every texture the game gave a filter), live at a frame's start.
constexpr GLenum kLodBiasQcom = 0x8C96;  // GL_TEXTURE_LOD_BIAS_QCOM
constexpr GLenum kLodBiasMost = 0x84FD;  // GL_MAX_TEXTURE_LOD_BIAS
std::atomic<int> g_lod_want{0};          // the option x 1000 (0: the game's own), from any thread
int g_lod_now = 0;                       // in force (the game's GL thread), x 1000
int g_lod_offered = 0;                   // 1 the driver offers it, -1 not, 0 not asked yet
float g_lod_most = 0.0f;                 // the driver's MAX_TEXTURE_LOD_BIAS
bool lod_bias_offered() {
    if (g_lod_offered == 0) {
        const auto* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        if (ext == nullptr) return false;
        g_lod_offered = std::strstr(ext, "GL_QCOM_texture_lod_bias") != nullptr ? 1 : -1;
        if (g_lod_offered > 0) glGetFloatv(kLodBiasMost, &g_lod_most);
        if (g_lod_offered > 0) {
            LOGI("gl: 1.0.1 texture detail far away: GL_QCOM_texture_lod_bias offered (the bias at most %.1f)", g_lod_most);
        } else {
            LOGW("gl: 1.0.1 texture detail far away: the driver offers no GL_QCOM_texture_lod_bias: the game's textures "
                 "keep their own mip levels (Performance > Texture detail far away has nothing to work with here)");
        }
    }
    return g_lod_offered > 0;
}
// A texture's bias to be: the option's on a mipmapped one, 0 on the others; set on the one bound to `target` if it
// differs from what it has (the game's GL thread; the binding is the caller's).
void lod_bias_texture(GLenum target, AnisoTex& a) {
    if (!lod_bias_offered()) return;
    const float want = a.mip ? static_cast<float>(g_lod_now) / 1000.0f : 0.0f;
    if (want == a.bias) return;
    glTexParameterf(target, kLodBiasQcom, want);
    a.bias = want;
}
// What a texture's anisotropy is to be: the option's (or the game's own, if higher) on a mipmapped one, else the game's.
float aniso_value(const AnisoTex& a) {
    const float most = aniso_most();
    if (most < 1.0f) return 1.0f;
    return std::min(most, a.mip ? std::max(a.game, static_cast<float>(g_aniso_now)) : a.game);
}
// After the game's own glTexParameter* on the texture bound to `target` (live, on the game's GL thread). False: the call
// is not to be recorded for the replay (the game's own anisotropy: the texture keeps the value set here, which the
// replay would put back to the game's lower one for the right eye).
bool after_texture_parameter(GLenum target, GLenum pname, float value) {
    if ((pname != GL_TEXTURE_MIN_FILTER && pname != kAnisoParam) ||
        (target != GL_TEXTURE_2D && target != GL_TEXTURE_CUBE_MAP)) {
        return true;
    }
    const GLuint name = bound_texture(target);
    if (name == 0 || (aniso_most() < 1.0f && !lod_bias_offered())) return true;  // 1.0.1: or the mip bias
    AnisoTex& a = g_aniso_tex[name];
    a.target = target;
    if (pname == kAnisoParam) {
        g_aniso_game_sets++;
        a.game = std::max(1.0f, value);
        a.set = a.game;  // (what the driver has now)
    } else {
        a.mip = mip_filter(static_cast<GLint>(value));
    }
    const float want = aniso_value(a);
    if (want != a.set && aniso_most() >= 1.0f) {
        glTexParameterf(target, kAnisoParam, want);
        a.set = want;
    }
    lod_bias_texture(target, a);  // 1.0.1 (items 49, 50)
    return pname != kAnisoParam || aniso_most() < 1.0f;
}
// 1.0.1 (items 49, 50): at a frame's start (begin_frame): the Texture detail far away option's change on every texture it
// concerns, each one's binding put back.
int apply_lod_bias() {
    const int want = std::clamp(g_lod_want.load(), -2000, 0);
    if (want == g_lod_now) return 0;
    g_lod_now = want;
    if (g_aniso_tex.empty() || !lod_bias_offered()) return 0;
    int changed = 0;
    for (auto& [name, a] : g_aniso_tex) {
        const float v = a.mip ? static_cast<float>(want) / 1000.0f : 0.0f;
        if (v == a.bias) continue;
        glBindTexture(a.target, name);
        lod_bias_texture(a.target, a);
        changed++;
    }
    const int u = std::clamp(static_cast<int>(g_state.active_unit - GL_TEXTURE0), 0, kUnits - 1);
    glBindTexture(GL_TEXTURE_2D, g_state.tex2d[u]);
    glBindTexture(GL_TEXTURE_CUBE_MAP, g_state.cube[u]);
    LOGI("gl: 1.0.1 texture detail far away: mip bias %.2f from this frame (%d textures set again)", want / 1000.0, changed);
    return changed;
}
// At a frame's start (begin_frame): the option's change on every texture it concerns, each one's binding put back.
int apply_anisotropy() {
    const int want = std::clamp(g_aniso_want.load(), 1, 16);
    if (want == g_aniso_now) return 0;
    g_aniso_now = want;
    if (g_aniso_tex.empty() || aniso_most() < 1.0f) return 0;
    int changed = 0;
    for (auto& [name, a] : g_aniso_tex) {
        const float v = aniso_value(a);
        if (v == a.set) continue;
        glBindTexture(a.target, name);
        glTexParameterf(a.target, kAnisoParam, v);
        a.set = v;
        changed++;
    }
    const int u = std::clamp(static_cast<int>(g_state.active_unit - GL_TEXTURE0), 0, kUnits - 1);
    glBindTexture(GL_TEXTURE_2D, g_state.tex2d[u]);
    glBindTexture(GL_TEXTURE_CUBE_MAP, g_state.cube[u]);
    LOGI("gl: anisotropic filtering %dx from this frame (%d textures set again)", want, changed);
    return changed;
}

// 0.6.9 (item L, touch_glyphs.h): the Quest Touch prompts' left-handed set. The game's upload of one of the signed prompt
// atlases (tools/touch_glyphs.py) is recognised by its signature, for certain; with the option on, a copy with the
// left-handed cells goes up instead; the cells both ways are kept, so a change of the option re-patches them at the next
// frame's start. Uploads may come from a loading thread (a shared context): the map is behind a mutex.
struct GlyphTex {
    std::vector<glyphs::Cell> cells;
    bool left = false;
    bool mip = false;  // its minifying filter uses mipmaps: made again after a patch
};
std::mutex g_glyph_mu;
std::unordered_map<GLuint, GlyphTex> g_glyph_tex;  // by texture name (names are shared between contexts)
std::atomic<int> g_glyph_known{0};                 // g_glyph_tex's size, read without the lock
std::atomic<int> g_glyph_want{0};                  // the option left_handed, from any thread
std::atomic<bool> g_glyph_told_pbo{false};

GLuint glyph_bound() {
    GLint b = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &b);
    return static_cast<GLuint>(b);
}

void glyph_forget(GLuint tex) {
    if (g_glyph_known.load() == 0 || tex == 0) return;
    std::lock_guard<std::mutex> lock(g_glyph_mu);
    if (g_glyph_tex.erase(tex) != 0) g_glyph_known = static_cast<int>(g_glyph_tex.size());
}

// The game's upload of a whole level 0: one of ours? Returns what to upload (the left-handed copy in `keep`, or data).
const void* glyph_upload(GLenum t, GLint level, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void* data,
                         std::vector<std::uint8_t>& keep) {
    if (t != GL_TEXTURE_2D || level != 0) return data;
    // (the 1024 atlases, and since session 62 the 512 spare pad picture NA_Generic_controller_Pub, signed the same way)
    const bool candidate = ((w == 1024 && h == 1024) || (w == 512 && h == 512)) && fmt == GL_RGBA &&
                           type == GL_UNSIGNED_BYTE && data != nullptr;
    if (!candidate) {
        if (g_glyph_known.load() != 0) glyph_forget(glyph_bound());  // (that name now holds something else)
        return data;
    }
    GLint pbo = 0, row = 0, skip_rows = 0, skip_px = 0;
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &skip_rows);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &skip_px);
    const GLuint tex = glyph_bound();
    if (pbo != 0 || (row != 0 && row != w) || skip_rows != 0 || skip_px != 0) {  // (data is not a picture we can read)
        if (!g_glyph_told_pbo.exchange(true)) LOGI("gl: Quest Touch prompts: a %dx%d upload from a buffer, not read", w, h);
        glyph_forget(tex);
        return data;
    }
    const auto* px = static_cast<const std::uint8_t*>(data);
    std::vector<glyphs::Copy> copies;
    if (!glyphs::read_sign(px, w, h, copies)) {
        glyph_forget(tex);
        return data;
    }
    GlyphTex g;
    g.cells = glyphs::cells(px, w, copies);
    g.left = g_glyph_want.load() != 0;
    GLint minf = 0;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minf);
    g.mip = minf != GL_NEAREST && minf != GL_LINEAR;
    const bool left = g.left;
    {
        std::lock_guard<std::mutex> lock(g_glyph_mu);
        g_glyph_tex[tex] = std::move(g);
        g_glyph_known = static_cast<int>(g_glyph_tex.size());
    }
    LOGI("gl: Quest Touch prompts: texture %u (%dx%d) is a signed prompt atlas (%d left-handed cells), uploaded %s", tex, w,
         h, static_cast<int>(copies.size()), left ? "left-handed" : "right-handed (as drawn)");
    if (!left) return data;
    keep.assign(px, px + static_cast<std::size_t>(w) * h * 4);
    glyphs::apply(px, keep.data(), w, copies);
    return keep.data();
}

// At a frame's start (begin_frame, the GL thread): the option changed -> every known atlas's cells patched, the GL
// state the game left put back as it was.
void glyph_sync() {
    if (g_glyph_known.load() == 0) return;
    const bool left = g_glyph_want.load() != 0;
    std::lock_guard<std::mutex> lock(g_glyph_mu);
    bool any = false;
    for (const auto& [tex, g] : g_glyph_tex) any = any || g.left != left;
    if (!any) return;
    GLint unit = 0, bound = 0, pbo = 0, align = 4, row = 0, skip_rows = 0, skip_px = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &skip_rows);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &skip_px);
    if (pbo != 0) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    int patched = 0;
    for (auto it = g_glyph_tex.begin(); it != g_glyph_tex.end();) {
        GlyphTex& g = it->second;
        if (g.left == left) {
            ++it;
            continue;
        }
        if (glIsTexture(it->first) == GL_FALSE) {
            it = g_glyph_tex.erase(it);
            continue;
        }
        glBindTexture(GL_TEXTURE_2D, it->first);
        for (const glyphs::Cell& c : g.cells) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, c.at.dx, c.at.dy, c.at.w, c.at.h, GL_RGBA, GL_UNSIGNED_BYTE,
                            left ? c.left.data() : c.right.data());
        }
        if (g.mip) glGenerateMipmap(GL_TEXTURE_2D);
        g.left = left;
        patched++;
        ++it;
    }
    g_glyph_known = static_cast<int>(g_glyph_tex.size());
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, row);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, skip_rows);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, skip_px);
    if (pbo != 0) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(pbo));
    (void)unit;  // (only GL_TEXTURE_2D of the active unit was bound: put back above)
    LOGI("gl: Quest Touch prompts: %s set on %d atlas(es) from this frame", left ? "left-handed" : "right-handed", patched);
}

using PFN_CopyImage = void (*)(GLuint, GLenum, GLint, GLint, GLint, GLint, GLuint, GLenum, GLint, GLint, GLint, GLint,
                               GLsizei, GLsizei, GLsizei);

// The texture's copy, made as the game made it; 0: it could not be. It is left bound in the unit in use.
int mods_most_level(GLuint tex);  // 1.0.1 (item 68, gl/picture_mods.inl)
GLuint copy_texture(GLuint name, const Tex& t) {
    static PFN_CopyImage copy_image = nullptr;
    static bool looked = false;
    if (!looked) {
        looked = true;
        for (const char* n : {"glCopyImageSubData", "glCopyImageSubDataEXT", "glCopyImageSubDataOES"}) {
            if (copy_image == nullptr) copy_image = reinterpret_cast<PFN_CopyImage>(eglGetProcAddress(n));
        }
    }
    if (copy_image == nullptr || t.levels[0].empty()) return 0;
    const bool cube = t.target == GL_TEXTURE_CUBE_MAP;
    GLuint copy = 0;
    glGenTextures(1, &copy);
    glBindTexture(t.target, copy);
    static std::vector<std::uint8_t> nothing;
    // (all of it made before any of it is copied, with its parameters: only complete textures can be copied)
    for (const bool fill : {false, true}) {
        for (int face = 0; face < (cube ? 6 : 1); face++) {
            const GLenum at = cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face) : GL_TEXTURE_2D;
            for (size_t l = 0; l < t.levels[face].size(); l++) {
                const TexLevel& v = t.levels[face][l];
                if (v.w <= 0 || v.h <= 0) continue;
                const auto level = static_cast<GLint>(l);
                if (fill) {
                    copy_image(name, t.target, level, 0, 0, face, copy, t.target, level, 0, 0, face, v.w, v.h, 1);
                } else if (v.type == 0) {
                    if (nothing.size() < static_cast<size_t>(v.bytes)) nothing.resize(static_cast<size_t>(v.bytes));
                    glCompressedTexImage2D(at, level, v.internal, v.w, v.h, 0, v.bytes, nothing.data());
                } else {
                    glTexImage2D(at, level, static_cast<GLint>(v.internal), v.w, v.h, 0, v.format, v.type, nullptr);
                }
            }
        }
        if (!fill) {
            for (int k = 0; k < kTexParams; k++) glTexParameteri(t.target, kTexParamName[k], t.param[k]);
            // 0.6.8 (perf44): its anisotropic filtering too, so the right eye samples it as the left
            const auto an = g_aniso_tex.find(name);
            if (an != g_aniso_tex.end() && an->second.set != 1.0f) glTexParameterf(t.target, kAnisoParam, an->second.set);
            // 1.0.1 (items 49, 50): and its mip bias
            if (an != g_aniso_tex.end() && an->second.bias != 0.0f) glTexParameterf(t.target, kLodBiasQcom, an->second.bias);
            // 1.0.1 (item 68): and that a mod's picture has fewer levels than its size asks for (without it: black)
            if (const int most = mods_most_level(name); most >= 0) glTexParameteri(t.target, GL_TEXTURE_MAX_LEVEL, most);
        }
    }
    return copy;
}

// The texture bound to `target` is about to be written: if the frame drew with it, it is copied for the replay.
void before_texture_write(GLenum target) {
    if (!g_recording) return;
    const GLuint name = bound_texture(target);
    if (name == 0) return;
    const auto it = g_tex_of.find(name);
    if (it == g_tex_of.end() || it->second.used_frame != g_frame || g_frame_targets.count(name) != 0) return;
    Tex& t = it->second;
    const GLenum kind = target == GL_TEXTURE_2D ? GL_TEXTURE_2D : GL_TEXTURE_CUBE_MAP;
    t.target = kind;
    // what the copy filters and wraps as: the texture now (what is not known asked for)
    for (int k = 0; k < kTexParams; k++) {
        if (t.param[k] < 0) glGetTexParameteriv(kind, kTexParamName[k], &t.param[k]);
    }
    const GLuint copy = copy_texture(name, t);
    if (copy == 0) {
        if (g_tex_copy_fails++ == 0) LOGW("gl: texture %u is written in mid frame and cannot be copied for the right eye", name);
        glBindTexture(kind, name);
        return;
    }
    glBindTexture(kind, name);
    if (t.frame != g_frame) {
        t.frame = g_frame;
        t.copies.clear();
    }
    t.copies.push_back(copy);
    t.used_frame = -1;
    g_tex_copies_now++;
    g_tex_copy_count++;
    g_del_textures.push_back(copy);  // (after the replay)
    // From here the replay uses the texture itself: in every unit it is bound to, with its parameters as they are now.
    const GLenum unit = g_state.active_unit;
    bool first = true;
    for (int u = 0; u < g_units_used && u < kUnits; u++) {
        if ((kind == GL_TEXTURE_2D ? g_state.tex2d[u] : g_state.cube[u]) != name) continue;
        rec2(kActiveTexture, GL_TEXTURE0 + static_cast<GLenum>(u));
        rec2(kBindTexture, kind, name, static_cast<std::uint64_t>(t.copies.size()));
        for (int k = 0; first && k < kTexParams; k++) {
            rec2(kTexParami, kind, kTexParamName[k], static_cast<std::uint64_t>(t.param[k]));
        }
        first = false;
    }
    rec2(kActiveTexture, unit);
    g_units_dirty = ~0u;
}

// What the game has just made of a level of the texture bound (a copy is made the same).
void note_texture_level(GLenum target, GLint level, const TexLevel& v) {
    const GLuint name = bound_texture(target);
    if (name == 0 || level < 0 || level > 15) return;
    Tex& t = g_tex_of[name];
    const bool flat = target == GL_TEXTURE_2D;
    t.target = flat ? GL_TEXTURE_2D : GL_TEXTURE_CUBE_MAP;
    auto& levels = t.levels[flat ? 0 : target - GL_TEXTURE_CUBE_MAP_POSITIVE_X];
    if (static_cast<size_t>(level) >= levels.size()) levels.resize(static_cast<size_t>(level) + 1);
    levels[static_cast<size_t>(level)] = v;
}

// A parameter of the texture bound is about to be `value`: what it was at the frame's start is kept for the replay. False:
// it is that already (nothing to record).
bool before_texture_parameter(GLenum target, GLenum pname, GLint value) {
    int k = 0;
    while (k < kTexParams && kTexParamName[k] != pname) k++;
    const GLuint name = bound_texture(target);
    if (k == kTexParams || name == 0) return true;
    Tex& t = g_tex_of[name];
    if (t.param[k] == value) return false;
    if (g_recording && t.used_frame == g_frame) {
        if (t.param_frame != g_frame) {
            t.param_frame = g_frame;
            t.param_saved = 0;
        }
        if ((t.param_saved & (1u << k)) == 0) {
            t.param_saved |= 1u << k;
            if (t.param[k] < 0) glGetTexParameteriv(target, pname, &t.param[k]);
            g_tex_param_starts.push_back({name, target, pname, t.param[k]});
        }
    }
    t.param[k] = value;
    return true;
}

// Before the replay (the unit in use and its bindings are left changed: the frame's start state is put back after).
void restore_texture_parameters() {
    for (const TexParamStart& p : g_tex_param_starts) {
        glBindTexture(p.target, resolve_texture(p.tex, 0));
        glTexParameteri(p.target, p.pname, p.value);
    }
}

// The buffer bound to `target` is about to be written: if the frame drew from it, its content is copied for the replay.
void before_buffer_write(GLenum target) {
    if (target == GL_ARRAY_BUFFER && g_state.array_buffer != 0) {
        const auto it = g_buffers.find(g_state.array_buffer);
        if (it != g_buffers.end() && !it->second.places.empty()) it->second.places.clear();
    }
    if (!g_recording) {
        return;
    }
    const GLuint name = target == GL_ARRAY_BUFFER ? g_state.array_buffer
                        : target == GL_ELEMENT_ARRAY_BUFFER ? g_state.element_buffer
                                                              : 0;
    if (name == 0) {
        return;
    }
    Buffer& b = buf_frame(name);
    if (b.used_frame != g_frame) {
        return;
    }
    if (b.size <= 0) {
        GLint size = 0;
        glGetBufferParameteriv(target, GL_BUFFER_SIZE, &size);
        b.size = size;
        if (b.size <= 0) {
            return;
        }
    }
    GLsizeiptr copy_size = 0;
    const GLuint copy = copy_from_pool(b.size, copy_size);
    glBindBuffer(GL_COPY_READ_BUFFER, name);
    glBindBuffer(GL_COPY_WRITE_BUFFER, copy);
    glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, 0, 0, b.size);
    glBindBuffer(GL_COPY_READ_BUFFER, 0);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
    g_copies_in_use.emplace_back(copy_size, copy);
    b.copies.push_back(copy);
    b.version = static_cast<int>(b.copies.size());
    b.used_frame = -1;
    g_copy_count++;
    // From here the replay uses the buffer itself again: where it is bound now, and the attributes reading it.
    if (g_state.element_buffer == name) {
        rec_bind_buffer(GL_ELEMENT_ARRAY_BUFFER, name);
    }
    bool rebound = false;
    for (int i = 0; i < g_attribs_used; i++) {
        const AttribState& a = g_state.attrib[i];
        if (a.buffer == name) {
            rec_bind_buffer(GL_ARRAY_BUFFER, name);
            Cmd& c = rec(kAttribPointer);
            c.a[0] = static_cast<std::uint64_t>(i);
            c.a[1] = static_cast<std::uint64_t>(a.size);
            c.a[2] = a.type;
            c.a[3] = a.normalized;
            c.a[4] = static_cast<std::uint64_t>(a.stride);
            c.a[5] = reinterpret_cast<std::uintptr_t>(a.pointer);
            rebound = true;
        }
    }
    if (rebound || g_state.array_buffer == name) {
        rec_bind_buffer(GL_ARRAY_BUFFER, g_state.array_buffer);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Targets

void make_targets() {
    for (int t = 0; t <= kFlatTarget; t++) {
        if (g_fbo[t] != 0) {
            glDeleteFramebuffers(1, &g_fbo[t]);
            glDeleteTextures(1, &g_tex[t]);
            glDeleteTextures(1, &g_depth[t]);
            g_fbo[t] = g_tex[t] = g_depth[t] = 0;
        }
        if (t == kFlatTarget && !reshaped()) continue;  // the left eye's serves
        const bool eye = t == kLeft || t == kRight;
        const int w = eye ? scene_w() : g_game_w, h = eye ? scene_h() : g_game_h;
        g_target_dots[t][0] = w;
        g_target_dots[t][1] = h;
        glGenTextures(1, &g_tex[t]);
        glBindTexture(GL_TEXTURE_2D, g_tex[t]);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenTextures(1, &g_depth[t]);
        glBindTexture(GL_TEXTURE_2D, g_depth[t]);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH24_STENCIL8, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glGenFramebuffers(1, &g_fbo[t]);
        glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[t]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_tex[t], 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, g_depth[t], 0);
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            LOGE("gl: target %d is incomplete (0x%x)", t, status);
        }
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        glClearColor(0, 0, 0, t == kHud ? 0.0f : 1.0f);
        glClearDepthf(1);
        glClearStencil(0);
        glViewport(0, 0, w, h);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
    g_target_w = g_game_w;
    g_target_h = g_game_h;
    g_target_scene_w = g_scene_w;
    g_target_scene_h = g_scene_h;
    for (DepthCopy& d : g_depth_of) {  // new targets: the depth copies made again
        if (d.fbo != 0) glDeleteFramebuffers(1, &d.fbo);
        if (d.tex != 0) glDeleteTextures(1, &d.tex);
        d = DepthCopy{};
    }
    g_depth_off = false;
    g_depth_fails = 0;
    g_depth_from_fb = g_depth_from_att = 0;
    LOGI("gl: targets made: the eyes' %dx%d, the game's own screen %dx%d", scene_w(), scene_h(), g_game_w, g_game_h);
}

// 0.6.7 (the Resolution changed in the headset's VR menu, between frames): the targets made again at the scene's new size
// at once, each holding its last picture (scaled to it), the old ones gone after. A frame that shows the last pictures
// again before the game draws new ones (a frame it drew nothing in, the phone's selfie lens holding the eyes, the Quest
// menu up) shows them: never an empty, black target. The depth copies are made again with the next frame's (none until
// then: target_depth gives 0, as for a frame the game drew nothing in). False: the driver had no memory for them (the
// old targets kept as they were).
bool remake_targets_keeping() {
    GLuint old_tex[kTargetCount + 1], old_depth[kTargetCount + 1], old_fbo[kTargetCount + 1];
    int old_dots[kTargetCount + 1][2];
    const int old_size[4] = {g_target_w, g_target_h, g_target_scene_w, g_target_scene_h};
    for (int t = 0; t <= kFlatTarget; t++) {
        old_tex[t] = g_tex[t], old_depth[t] = g_depth[t], old_fbo[t] = g_fbo[t];
        old_dots[t][0] = g_target_dots[t][0], old_dots[t][1] = g_target_dots[t][1];
        g_tex[t] = g_depth[t] = g_fbo[t] = 0;  // (make_targets deletes none of them)
    }
    while (glGetError() != GL_NO_ERROR) {
    }
    make_targets();
    bool oom = glGetError() == GL_OUT_OF_MEMORY;
    glDisable(GL_SCISSOR_TEST);
    for (int t = 0; t <= kFlatTarget && !oom; t++) {
        if (old_fbo[t] == 0 || g_fbo[t] == 0) continue;
        const int ow = old_dots[t][0], oh = old_dots[t][1], nw = g_target_dots[t][0], nh = g_target_dots[t][1];
        glBindFramebuffer(GL_READ_FRAMEBUFFER, old_fbo[t]);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_fbo[t]);
        glBlitFramebuffer(0, 0, ow, oh, 0, 0, nw, nh, GL_COLOR_BUFFER_BIT, ow == nw && oh == nh ? GL_NEAREST : GL_LINEAR);
    }
    oom = oom || glGetError() == GL_OUT_OF_MEMORY;
    GLuint* const drop_tex = oom ? g_tex : old_tex;  // (no memory: the new ones go, the old ones stay)
    GLuint* const drop_depth = oom ? g_depth : old_depth;
    GLuint* const drop_fbo = oom ? g_fbo : old_fbo;
    for (int t = 0; t <= kFlatTarget; t++) {
        if (drop_fbo[t] != 0) glDeleteFramebuffers(1, &drop_fbo[t]);
        if (drop_tex[t] != 0) glDeleteTextures(1, &drop_tex[t]);
        if (drop_depth[t] != 0) glDeleteTextures(1, &drop_depth[t]);
    }
    if (oom) {
        for (int t = 0; t <= kFlatTarget; t++) {
            g_tex[t] = old_tex[t], g_depth[t] = old_depth[t], g_fbo[t] = old_fbo[t];
            g_target_dots[t][0] = old_dots[t][0], g_target_dots[t][1] = old_dots[t][1];
        }
        g_target_w = old_size[0], g_target_h = old_size[1], g_target_scene_w = old_size[2], g_target_scene_h = old_size[3];
        LOGW("gl: the eyes' targets at %dx%d: the driver has no memory for them (kept as they were)", scene_w(), scene_h());
        return false;
    }
    return true;
}

// 0.6.9 (multiview R2): the scene's framebuffer while its draws go into its two layers (mv_* below): its name stands for
// them in the live pass (g_mv_live) and in the replay (g_mv_replay)
GLuint g_mv_game = 0;
bool g_mv_live = false, g_mv_replay = false;
GLuint mv_real(bool read);
GLuint mv_real_depth();
void mv_game_blit(const GLint* g, GLbitfield mask, GLenum filter, bool from_layers);
bool mv_replay_reads();
GLuint mv_replay_draw();
void mv_packed_clear(GLbitfield mask, float z, bool depth_written);
void mv_depth_ready(int eye);
void mv_mark_depth();
bool mv_marking();
void mv_check_marks();
void mv_replay_bound(GLenum target, GLuint game);
void mv_replay_cmd(const Cmd& c);
void mv_forget_twin(Program& p);
void mv_drop_twin(Program& p);
void mv_leave();
bool mv_clear(GLbitfield mask);
bool mv_draw(Program* p, std::uint16_t flags, GLsizei posed);
bool mv_drawn(Program* p);
bool mv_first_error(Program* p, GLenum err, const char* step);
// 1.0.1 (perf87, option lean_gl "Fewer graphics calls"): see lean_* below mv_drawn
std::atomic<bool> g_lean_want{true};
bool g_lean = true;            // this frame's
bool g_prog_off = false;       // the driver's program is not the game's (g_state.program): a twin's, or an older one
GLuint g_twin_bound = 0;       // the twin the driver has in use (0: not known)
int g_mask1 = -1;              // the second colour's state as mv_digits_state sent it last (-1: not known)
bool g_uniform_waits = false;  // the uniform call just made was kept from the driver
bool g_pose_waits = false;     // his posed palette is not in the game's program (its twin draws it)
struct LeanCount {
    long frames = 0, kept = 0, sent_later = 0, binds = 0, masks = 0, cmds = 0, cmds_sent = 0;
    double replay_ms = 0;
};
LeanCount g_lean_now, g_lean_sum;  // (the second under g_mv_status_mutex)
bool lean_defers(const Program* p);
void lean_bind();
void lean_flush(Program& p);
void lean_real(Program* p);
bool lean_uniform(int fn, GLint loc, GLsizei n);
bool mods_mips(GLenum t);  // 1.0.1 (item 68, gl/picture_mods.inl)
void mods_new_context();

struct DayState {  // 1.0.1 (item 72, gl/day_look.h): GL's thread alone
    bool on = false;
    float part = 0, next_part = 0;
    day::Look look = day::kOwn, next = day::kOwn;
} g_day;
void lean_unmade(Program* p, GLsizei posed);
void mv_copied(GLuint tex);
void mv_blit();
void mv_attaching(GLenum target);
bool mv_invalidating(GLenum target);
void mv_keep_texts(GLuint program);
void mv_new_context();
void mv_frame_start();
void mv_live_end();
void mv_foveate(int eye);
void mv_elsewhere();
void mv_replay_start();
void mv_frame_end(bool counted);
void mv_replayed(int errors);
inline bool mv_mapped(GLuint game) {
    return game != 0 && game == g_mv_game && (g_replaying ? g_mv_replay : g_mv_live);
}

// The real framebuffer for a game's name (drawn into; real_read_fb: read from).
inline GLuint real_fb(GLuint game) { return mv_mapped(game) ? mv_real(false) : game == 0 ? g_virtual0 : game; }
inline GLuint real_read_fb(GLuint game) { return mv_mapped(game) ? mv_real(true) : real_fb(game); }
// A game's binding, made real (GL_FRAMEBUFFER: the scene's layers are drawn and read through two framebuffers)
void bind_game_fb(GLenum target, GLuint game) {
    if (!mv_mapped(game)) {
        glBindFramebuffer(target, real_fb(game));
        return;
    }
    if (target != GL_READ_FRAMEBUFFER) glBindFramebuffer(GL_DRAW_FRAMEBUFFER, real_fb(game));
    if (target != GL_DRAW_FRAMEBUFFER) glBindFramebuffer(GL_READ_FRAMEBUFFER, real_read_fb(game));
}

bool size_of(const Attach& a, int& w, int& h) {
    if (a.kind == GL_TEXTURE) {
        auto it = g_tex_size.find(a.name);
        if (it == g_tex_size.end()) {
            return false;
        }
        w = it->second.first >> a.level;
        h = it->second.second >> a.level;
        return true;
    }
    if (a.kind == GL_RENDERBUFFER) {
        auto it = g_rb_size.find(a.name);
        if (it == g_rb_size.end()) {
            return false;
        }
        w = it->second.first;
        h = it->second.second;
        return true;
    }
    return false;
}

// The draw framebuffer's size; false: unknown.
bool target_size(GLuint game_fb, int& w, int& h) {
    if (game_fb == 0) {
        w = g_game_w;
        h = g_game_h;
        return true;
    }
    auto it = g_fbos.find(game_fb);
    if (it == g_fbos.end()) {
        return false;
    }
    const Fbo& f = it->second;
    return size_of(f.att[kAttColor], w, h) || size_of(f.att[kAttDepth], w, h);
}

// Is a framebuffer of the game's at the scene's size?
bool fb_scaled(GLuint game_fb) {
    if (!reshaped()) return false;
    if (game_fb == 0) return g_screen_scaled;
    auto it = g_fbos.find(game_fb);
    if (it == g_fbos.end()) return false;
    for (const int k : {kAttColor, kAttDepth}) {
        const Attach& a = it->second.att[k];
        if (a.name == 0) continue;
        if (a.kind == GL_TEXTURE) return a.level == 0 && g_scaled_tex.count(a.name) != 0;
        if (a.kind == GL_RENDERBUFFER) return g_scaled_rb.count(a.name) != 0;
    }
    return false;
}

// 1.0.0 (shad74): how many real dots one of the game's is in a framebuffer of the game's: the sun's map made finer (else 1).
int sun_times(GLuint game_fb) {
    if (g_sun.tex == 0 || g_sun.now <= g_sun.own || game_fb == 0) return 1;
    const auto it = g_fbos.find(game_fb);
    if (it == g_fbos.end()) return 1;
    const Attach& a = it->second.att[kAttDepth];
    return a.kind == GL_TEXTURE && a.name == g_sun.tex && a.level == 0 ? g_sun.now / g_sun.own : 1;
}
// The game's dots in a framebuffer (at the scene's size or not; `sun`: sun_times), in its real ones.
Rect to_real(bool scaled, int sun, const Rect& r) {
    if (sun > 1) return {r.x * sun, r.y * sun, r.w * sun, r.h * sun};
    return to_scene(scaled, r);
}
bool draw_dots_differ() { return g_draw_scaled || g_draw_sun > 1; }

// The game's viewport and scissor on the framebuffer drawn into, in its real dots.
Rect real_viewport() {
    return to_real(g_draw_scaled, g_draw_sun, {g_state.viewport[0], g_state.viewport[1], g_state.viewport[2], g_state.viewport[3]});
}
Rect real_scissor() {
    return to_real(g_draw_scaled, g_draw_sun, {g_state.scissor[0], g_state.scissor[1], g_state.scissor[2], g_state.scissor[3]});
}
// The scissor for the driver: the game's own (`test`, `r` in the framebuffer's real dots), with the eye's area in it.
void set_clip(bool test, Rect r, bool in_area, int eye) {
    if (in_area) {
        const Rect& a = g_area[eye];
        if (test) {
            const int x0 = std::max(r.x, a.x), y0 = std::max(r.y, a.y);
            const int x1 = std::min(r.x + r.w, a.x + a.w), y1 = std::min(r.y + r.h, a.y + a.h);
            r = {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
        } else {
            r = a;
        }
        test = true;
    }
    test ? glEnable(GL_SCISSOR_TEST) : glDisable(GL_SCISSOR_TEST);
    glScissor(r.x, r.y, r.w, r.h);
}
void set_real_view() {
    const Rect v = real_viewport(), c = real_scissor();
    glViewport(v.x, v.y, v.w, v.h);
    if (g_area_on) set_clip(g_state.scissor_test, c, g_draw_scaled, 0);
    else glScissor(c.x, c.y, c.w, c.h);
}
void record_view();

// The framebuffer drawn into, or what it holds, changed: the same viewport and scissor are other dots there.
void update_scale() {
    const bool now = fb_scaled(g_state.draw_fb);
    const int sun = sun_times(g_state.draw_fb);
    if (now == g_draw_scaled && sun == g_draw_sun) return;
    g_draw_scaled = now;
    g_draw_sun = sun;
    set_real_view();
    if (g_recording) record_view();
}

// A texture made empty at the game's screen size and now drawn into: one of the scene's surfaces, made again at the
// scene's size (it holds nothing yet).
void scale_drawn_texture(GLuint tex, GLenum textarget, GLint level) {
    if (!reshaped() || tex == 0 || textarget != GL_TEXTURE_2D || level != 0) return;
    const auto it = g_blank_tex.find(tex);
    if (it == g_blank_tex.end()) return;
    const Blank b = it->second;
    g_blank_tex.erase(it);
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, b.internal, scene_w(), scene_h(), 0, b.format, b.type, nullptr);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
    g_scaled_tex.insert(tex);
    if (const auto of = g_tex_of.find(tex); of != g_tex_of.end() && !of->second.levels[0].empty()) {
        of->second.levels[0][0].w = scene_w();
        of->second.levels[0][0].h = scene_h();
    }
    TVR_LOG_LIMITED(12, kInfo, "gl: texture %u (format 0x%x), drawn into at the game's screen size: made %dx%d", tex,
                    b.internal, scene_w(), scene_h());
}

void update_target_kind() {
    update_scale();
    int w = 0, h = 0;
    if (!target_size(g_state.draw_fb, w, h) || h <= 0) {
        g_target_screen_like = false;
        return;
    }
    const float game = static_cast<float>(g_game_w) / static_cast<float>(g_game_h);
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    g_target_screen_like = std::fabs(aspect - game) < 0.03f * game && w * 4 >= g_game_w;
}

// ---------------------------------------------------------------------------------------------------------------
// Passes the same for both eyes (0.4.0, set_share_passes): a shadow map is drawn from the light, not the eyes, so the
// right eye's replay need not draw it again; its texture still holds the left pass's picture when the right eye's
// scene samples it. A span is the commands from one bind of the draw framebuffer to the next. One is drawn once when
// all of these hold (else it is replayed as before):
//  - its framebuffer is not the screen's shape (a shadow map is square; every pass of the eyes' pictures, the scene,
//    its post-processing and RedMemories' anti-aliasing, is the screen's shape) and has a depth attachment;
//  - it is bound once in the frame (nothing draws there again later, after its picture was used);
//  - 4 draws or more, none of the game's camera, at least half with depth test and depth write on (geometry seen from
//    somewhere else, not a full-screen pass);
//  - none of its draws has a texture bound that was drawn or copied into earlier this frame (a picture each eye has its
//    own), its own attachments aside.
// Its draws and clears are skipped in the replay; everything else of it (state, binds) is replayed as it was.
// 1.0.1 (item 59, perf87): what in a step of the game goes into making its shaders, its textures and its buffers (the driver's
// time in those calls), taken once a step: what the long steps are made of, for the log.
StepCost g_step_cost;
enum { kCostShaders = 0, kCostTextures = 1, kCostBuffers = 2 };
struct CostTimer {
    int kind;
    bool on = on_gl() && !g_replaying;
    std::chrono::steady_clock::time_point from = on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    explicit CostTimer(int k) : kind(k) {}
    ~CostTimer() {
        if (!on) return;
        g_step_cost.ms[kind] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        g_step_cost.n[kind]++;
    }
};

struct Span {
    GLuint fb = 0;
    size_t first = 0, end = 0;
    bool open = false;
    bool screen_like = true;
    int draws = 0, cam_draws = 0, depth_draws = 0;
    bool reads_frame_target = false;
};
std::vector<Span> g_spans;
std::unordered_map<GLuint, int> g_fb_draw_binds;
std::unordered_map<GLuint, int> g_fb_cam_draws;  // the frame's camera draws by framebuffer (the scene's: foveation)
bool g_share_passes = false;
bool g_share_told = false;

void add_fb_targets(GLuint fb) {
    if (fb == 0) return;
    auto it = g_fbos.find(fb);
    if (it == g_fbos.end()) return;
    for (const Attach& a : it->second.att) {
        if (a.kind == GL_TEXTURE && a.name != 0) g_frame_targets.insert(a.name);
    }
}

bool fb_has_attachment(GLuint fb, GLuint tex) {
    auto it = g_fbos.find(fb);
    if (it == g_fbos.end()) return false;
    for (const Attach& a : it->second.att) {
        if (a.kind == GL_TEXTURE && a.name == tex) return true;
    }
    return false;
}

void close_span() {
    if (!g_spans.empty() && g_spans.back().open) {
        g_spans.back().end = g_cmds.size();
        g_spans.back().open = false;
    }
}

// The draw framebuffer is now g_state.draw_fb (recording).
void open_span() {
    close_span();
    if (g_state.draw_fb == 0) return;
    Span s;
    s.fb = g_state.draw_fb;
    s.first = g_cmds.size();
    s.open = true;
    s.screen_like = g_target_screen_like;
    g_spans.push_back(s);
    g_fb_draw_binds[s.fb]++;
    add_fb_targets(s.fb);
}

// A recorded draw (its replay flags).
void note_span_draw(std::uint16_t flags) {
    if (g_spans.empty() || !g_spans.back().open) return;
    Span& s = g_spans.back();
    s.draws++;
    if ((flags & 1) != 0) s.cam_draws++;  // kFlagCorr
    if (g_state.depth_test && g_state.depth_mask) s.depth_draws++;
    if (!s.reads_frame_target && !g_frame_targets.empty()) {
        for (int u = 0; u < g_units_used && u < kUnits; u++) {
            for (GLuint t : {g_state.tex2d[u], g_state.cube[u]}) {
                if (t != 0 && g_frame_targets.count(t) != 0 && !fb_has_attachment(s.fb, t)) {
                    s.reads_frame_target = true;
                }
            }
        }
    }
}

// Before the replay: the spans drawn once, their draws and clears flagged. Returns the draws skipped.
int mark_shared_passes() {
    close_span();
    if (!g_share_passes) return 0;
    int skipped = 0;
    for (const Span& s : g_spans) {
        if (s.fb == 0 || s.screen_like || s.draws < 4 || s.cam_draws != 0 || s.depth_draws * 2 < s.draws ||
            s.reads_frame_target) {
            continue;
        }
        auto binds = g_fb_draw_binds.find(s.fb);
        auto fbo = g_fbos.find(s.fb);
        if (binds == g_fb_draw_binds.end() || binds->second != 1 || fbo == g_fbos.end() ||
            fbo->second.att[kAttDepth].kind == 0) {
            continue;
        }
        // nothing in it that writes elsewhere or changes what it draws into: a blit, a copy, an invalidate, an
        // attachment changed while it is bound
        bool plain = true;
        for (size_t i = s.first; i < s.end && i < g_cmds.size() && plain; i++) {
            switch (g_cmds[i].op) {
                case kBlit: case kCopyTexImage: case kCopyTexSubImage: case kInvalidate: case kFbTexture2D:
                case kFbRenderbuffer: case kFbTexture2DMS: case kFbTexture3D:
                    plain = false;
                    break;
                default:
                    break;
            }
        }
        // and its pictures drawn into by no other framebuffer this frame (one texture attached to two would be
        // drawn again later, after the eye's scene read it)
        for (const Span& o : g_spans) {
            if (!plain) break;
            if (o.fb == s.fb || o.fb == 0) continue;
            auto other = g_fbos.find(o.fb);
            if (other == g_fbos.end()) continue;
            for (const Attach& a : fbo->second.att) {
                if (a.name == 0) continue;
                for (const Attach& b : other->second.att) {
                    if (b.kind == a.kind && b.name == a.name) plain = false;
                }
            }
        }
        if (!plain) continue;
        for (size_t i = s.first; i < s.end && i < g_cmds.size(); i++) {
            Cmd& c = g_cmds[i];
            if (c.op == kDrawArrays || c.op == kDrawElements) {
                if ((c.flags & kFlagSkip) == 0) skipped++;
                c.flags |= kFlagSkip;
            } else if (c.op == kClear) {
                c.flags |= kFlagSkip;
            }
        }
        if (!g_share_told) {
            g_share_told = true;
            int w = 0, h = 0;
            target_size(s.fb, w, h);
            LOGI("gl: a pass drawn once for both eyes: framebuffer %u (%dx%d, %d draws, from a light or such, not the "
                 "eyes): the right eye's replay skips it", s.fb, w, h, s.draws);
        }
    }
    return skipped;
}

// ---------------------------------------------------------------------------------------------------------------
// Foveated rendering (0.4.0, set_foveation): the game's scene drawn at a lower resolution towards the eyes' edges,
// where the lenses blur it anyway. It goes on the framebuffer the frame's camera draws go to (RedMemories' 4x MSAA
// renderbuffers, or the game's own scene texture with anti-aliasing off, or the eye's target itself), found from the
// frame's draws (the most camera draws, the same three frames running): GL_QCOM_framebuffer_foveated on that
// framebuffer (renderbuffers too), else GL_QCOM_texture_foveated on its colour texture. Each eye's pass is told its own
// straight-ahead point before it draws (the left's live, the right's replay). Until 0.4.0 the port's foveation option
// was passed to the headset code but never applied to anything the game draws.
using FbFovConfigFn = void (*)(GLuint, GLuint, GLuint, GLuint, GLuint*);
using FovParamsFn = void (*)(GLuint, GLuint, GLuint, GLfloat, GLfloat, GLfloat, GLfloat, GLfloat);
struct Fov {
    int level = 0;
    // 1.0.1 (perf87, vr/mask_fov.h): the worn mask's openings for each eye: x, y, gain x, gain y, area; the scene's own pictures
    // alone are given them (never the eye's target, the mask itself is drawn into that one)
    bool mask = false;
    int open_n[2] = {};        // 0: this eye's level asks for less: the level's own
    float open[2][2][5] = {};
    int points = 1;            // focal points a picture takes (the driver's word; two are used)
    std::unordered_set<GLuint> two;  // pictures given a second one: from there on it always goes with the first
    long mask_given = 0;       // the eyes' pictures of the scene given them
    float asked[2][3][5] = {}, asks[2] = {1, 1}, level_asks[2] = {1, 1};  // what `open_n` was worked out from, and the shares
    int asked_n[2] = {-1, -1};
    float focal[2][2] = {};
    bool checked = false;
    FbFovConfigFn fb_config = nullptr;
    FovParamsFn fb_params = nullptr;
    FovParamsFn tex_params = nullptr;
    bool fb_failed = false;
    GLuint candidate = 0;
    bool candidate_valid = false;
    int stable = 0;
    GLuint scene = 0;          // the game's name (0: its screen, the eye's target)
    bool scene_valid = false;
    std::unordered_set<GLuint> fb_done, tex_done, tex_refused;
    bool told = false;
    bool told_renderbuffer = false;
};
Fov g_fov;

// gain and fovea area by level (as the headset code's texture levels), the gain held so the density at the picture's
// side edges stays at the level's least (framebuffer foveation has no least of its own)
void fov_level(int level, float& gain, float& area) {
    static constexpr float kGain[] = {0, 1.25f, 1.75f, 2.5f, 3.25f};
    static constexpr float kArea[] = {0, 1.0f, 0.5f, 0.25f, 0.1f};
    static constexpr float kLeast[] = {1, 0.5f, 0.4f, 0.25f, 0.2f};
    const int l = std::clamp(level, 0, 4);
    area = kArea[l];
    gain = l == 0 ? 0.0f : std::min(kGain[l], std::sqrt(1.0f / kLeast[l] + kArea[l]));
}

bool gl_has_extension(const char* name) {
    const auto* s = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (s == nullptr) return false;
    const size_t n = std::strlen(name);
    for (const char* p = std::strstr(s, name); p != nullptr; p = std::strstr(p + 1, name)) {
        if ((p == s || p[-1] == ' ') && (p[n] == ' ' || p[n] == 0)) return true;
    }
    return false;
}

// The scene's own picture of eye `e` told its foveation: the level's, or (1.0.1 perf87) whole in the worn mask's openings and
// at its least under the cloth. A second focal point once given is never left behind: the finest of them all counts.
void fov_scene(GLuint tex, GLuint layer, int e, float gain, float area) {
    const float level[5] = {g_fov.focal[e][0], g_fov.focal[e][1], gain, gain, area};
    const int n = g_fov.mask ? g_fov.open_n[e] : 0;
    const float* a = n > 0 ? g_fov.open[e][0] : level;
    const float* b = n > 1 ? g_fov.open[e][1] : a;
    if (n > 1) g_fov.two.insert(tex);
    g_fov.tex_params(tex, layer, 0, a[0], a[1], a[2], a[3], a[4]);
    if (g_fov.two.count(tex) != 0) g_fov.tex_params(tex, layer, 1, b[0], b[1], b[2], b[3], b[4]);
    if (n > 0) g_fov.mask_given++;
}

// Before an eye's pass draws (0 the left's live run, 1 the right's replay).
void apply_foveation(int eye) {
    if (g_mode != Mode::kStereo || !g_fov.scene_valid) return;
    if (!g_fov.checked) {
        g_fov.checked = true;
        if (gl_has_extension("GL_QCOM_framebuffer_foveated")) {
            g_fov.fb_config = reinterpret_cast<FbFovConfigFn>(eglGetProcAddress("glFramebufferFoveationConfigQCOM"));
            g_fov.fb_params = reinterpret_cast<FovParamsFn>(eglGetProcAddress("glFramebufferFoveationParametersQCOM"));
        }
        if (gl_has_extension("GL_QCOM_texture_foveated")) {
            g_fov.tex_params = reinterpret_cast<FovParamsFn>(eglGetProcAddress("glTextureFoveationParametersQCOM"));
        }
        LOGI("gl: foveated rendering offered: framebuffers %s, textures %s",
             g_fov.fb_config != nullptr && g_fov.fb_params != nullptr ? "yes" : "no",
             g_fov.tex_params != nullptr ? "yes" : "no");
        if (g_fov.tex_params != nullptr) {  // 1.0.1 (perf87)
            while (glGetError() != GL_NO_ERROR) {
            }
            GLint n = 0;
            glGetTexParameteriv(GL_TEXTURE_2D, 0x8BFE /* TEXTURE_FOVEATED_NUM_FOCAL_POINTS_QUERY_QCOM */, &n);
            g_fov.points = glGetError() == GL_NO_ERROR ? std::max(1, static_cast<int>(n)) : 1;
        }
    }
    if (g_fov.level <= 0 && !g_fov.mask && g_fov.fb_done.empty() && g_fov.tex_done.empty()) return;  // never turned on: nothing to do
    float gain = 0, area = 0;
    int level = g_fov.level;
    if (g_fov.scene != 0) {
        // 0.6.5: the scene itself in renderbuffers (its anti-aliasing, RedMemories' default) cannot be foveated, only the
        // last full-screen passes into the eye's picture: next to nothing saved, and level 3 left its sides a quarter of
        // their dots (the owner: "still very blurry"). There only the far corners give way (level 1).
        const auto it = g_fbos.find(g_fov.scene);
        // (0.6.9: the scene on the chip, its texture not foveated (scene_fov Off or refused): the same, 0.6.8's way)
        const bool eye_only = it != g_fbos.end() && (it->second.att[kAttColor].kind == GL_RENDERBUFFER ||
                                                     (g_chip.on && g_fov.scene == g_chip.ms_fb && !chip_fov_ready(eye)));
        if (eye_only && (g_fov.fb_failed || (g_fov.checked && g_fov.fb_config == nullptr))) level = std::min(level, 1);
    }
    fov_level(level, gain, area);
    const float fx = g_fov.focal[eye][0], fy = g_fov.focal[eye][1];
    const GLuint real = g_fov.scene == 0 ? g_fbo[eye] : g_fov.scene;
    if (real == 0) return;
    // the framebuffer itself
    if (!g_fov.fb_failed && g_fov.fb_config != nullptr && g_fov.fb_params != nullptr) {
        if (g_fov.fb_done.count(real) == 0) {
            if (g_fov.level <= 0) return;
            while (glGetError() != GL_NO_ERROR) {
            }
            GLuint provided = 0;
            g_fov.fb_config(real, 1, 1, 0x1u | 0x2u, &provided);  // FOVEATION_ENABLE_BIT, _SCALED_BIN_METHOD_BIT
            const GLenum err = glGetError();
            if (err != GL_NO_ERROR || (provided & 0x1u) == 0) {
                g_fov.fb_failed = true;
                LOGW("gl: the scene's framebuffer %u cannot be foveated (0x%x, offered %u): trying its texture", real, err,
                     provided);
            } else {
                g_fov.fb_done.insert(real);
                LOGI("gl: foveated rendering on the scene's framebuffer %u (%s)", real,
                     g_fov.scene == 0 ? "the eye's own target" : "the game's scene");
            }
        }
        if (!g_fov.fb_failed) {
            g_fov.fb_params(real, 0, 0, fx, fy, gain, gain, area);
            return;
        }
    }
    // its colour texture
    if (g_fov.tex_params == nullptr) return;
    GLuint tex = 0;
    if (g_fov.scene == 0) {
        tex = g_tex[eye];
    } else {
        auto it = g_fbos.find(g_fov.scene);
        if (it != g_fbos.end() && it->second.att[kAttColor].kind == GL_TEXTURE) {
            tex = it->second.att[kAttColor].name;
            if (g_chip.on && g_fov.scene == g_chip.ms_fb && tex == g_chip.tex && !chip_fov_ready(eye)) {
                // 0.6.9 (scene_fov Off, or not possible here): the scene on the chip at its whole density, the eye's own
                // target foveated as in 0.6.8
                if (g_fov.tex_done.count(tex) != 0) g_fov.tex_params(tex, 0, 0, fx, fy, 0.0f, 0.0f, 0.0f);
                g_chip.fov_on = false;
                if (eye == 0) chip_fov_tell(false, nullptr);
                tex = g_tex[eye];
            } else if (tex != g_tex[eye] && g_tex[eye] != 0 && g_fov.tex_done.count(g_tex[eye]) != 0 &&
                       g_fov.tex_refused.count(tex) == 0) {
                // 0.6.9 (scene_msaa, scene_fov): the scene itself is foveated now: the eye's own target, foveated while
                // the scene was in renderbuffers, gets its whole density back (the last passes only copy the scene: no
                // second loss at the edges)
                g_fov.tex_params(g_tex[eye], 0, 0, fx, fy, 0.0f, 0.0f, 0.0f);
            }
        } else if (it != g_fbos.end() && it->second.att[kAttColor].kind == GL_RENDERBUFFER) {
            // RedMemories' anti-aliased scene is in multisampled renderbuffers, which cannot be foveated (0.5.1 said
            // "foveation 3" and foveated nothing): the eye's own target is, where the game's last full-screen passes
            // draw (anti-aliasing off puts the whole scene in a texture, foveated as it is drawn)
            if (!g_fov.told_renderbuffer) {
                g_fov.told_renderbuffer = true;
                LOGW("gl: the scene is in renderbuffers (its anti-aliasing): they cannot be foveated; the eye's own "
                     "target is (the last passes). Anti-aliasing off foveates the whole scene.");
            }
            tex = g_tex[eye];
        }
    }
    if (tex == 0 || g_fov.tex_refused.count(tex) != 0) return;
    if (g_fov.tex_done.count(tex) == 0) {
        if (g_fov.level <= 0 && !(g_fov.mask && tex != g_tex[eye])) return;
        constexpr GLenum kFeatureBits = 0x8BFB, kMinDensity = 0x8BFC, kFeatureQuery = 0x8BFD;
        const int unit = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        GLint bits = 0, offered = 0;
        glGetTexParameteriv(GL_TEXTURE_2D, kFeatureBits, &bits);
        glGetTexParameteriv(GL_TEXTURE_2D, kFeatureQuery, &offered);
        bool ok = (bits & 0x1) != 0;
        if (!ok && (offered & 0x3) == 0x3) {
            glTexParameteri(GL_TEXTURE_2D, kFeatureBits, 0x3);
            glTexParameterf(GL_TEXTURE_2D, kMinDensity, 0.2f);
            ok = true;
        }
        glBindTexture(GL_TEXTURE_2D, unit >= 0 && unit < kUnits ? g_state.tex2d[unit] : 0);
        if (!ok) {
            g_fov.tex_refused.insert(tex);
            LOGW("gl: the scene's texture %u cannot be foveated (offered %d)", tex, offered);
            // 1.0.1 (item 25): both eyes the same: an eye's own target refused, the other eye's is drawn whole too
            const GLuint other = tex == g_tex[eye] ? g_tex[1 - eye] : 0;
            if (other != 0 && other != tex && g_fov.tex_refused.count(other) == 0) {
                if (g_fov.tex_done.count(other) != 0) {
                    g_fov.tex_params(other, 0, 0, g_fov.focal[1 - eye][0], g_fov.focal[1 - eye][1], 0.0f, 0.0f, 0.0f);
                }
                g_fov.tex_refused.insert(other);
                LOGW("gl: 1.0.1 foveated rendering: the other eye's own target (texture %u) is drawn whole too: both eyes the same",
                     other);
            }
            return;
        }
        g_fov.tex_done.insert(tex);
        LOGI("gl: foveated rendering on the scene's texture %u", tex);
    }
    if (tex != g_tex[eye]) fov_scene(tex, 0, eye, gain, area);  // 1.0.1 (perf87)
    else g_fov.tex_params(tex, 0, 0, fx, fy, gain, gain, area);
    // 0.6.9 (scene_fov): the scene on the chip foveated: its framebuffers checked the first time, then said in the log
    if (g_chip.on && tex == g_chip.tex) {
        if (!g_chip.fov_on) chip_fov_first(eye, fx, fy);
        if (eye == 0 && g_chip.fov_on) chip_fov_tell(true, nullptr);
    }
}

// After a frame: which framebuffer the scene is drawn in (the most camera draws, 20 or more, three frames running).
void find_scene_framebuffer() {
    GLuint best = 0;
    int most = 0;
    for (const auto& [fb, n] : g_fb_cam_draws) {
        if (n > most) {
            most = n;
            best = fb;
        }
    }
    if (most < 20) return;
    if (g_fov.candidate_valid && best == g_fov.candidate) {
        g_fov.stable++;
    } else {
        g_fov.candidate = best;
        g_fov.candidate_valid = true;
        g_fov.stable = 1;
    }
    if (g_fov.stable >= 3 && (!g_fov.scene_valid || g_fov.scene != best)) {
        g_fov.scene = best;
        g_fov.scene_valid = true;
        LOGI("gl: the scene is drawn in framebuffer %u (%d camera draws): foveation goes there", best, most);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Applying a state (before the replay, and after the port's own GL work)

void apply_state(const State& s, bool frame_start_buffers) {
    g_prog_off = false;  // 1.0.1 (perf87): (its program is bound below)
    g_twin_bound = 0;
    g_mask1 = -1;
    const auto buf = [&](GLuint name) { return frame_start_buffers ? resolve_buffer(name, 0) : name; };
    const auto cap = [](GLenum c, bool on) { on ? glEnable(c) : glDisable(c); };
    cap(GL_BLEND, s.blend);
    cap(GL_CULL_FACE, s.cull);
    cap(GL_DEPTH_TEST, s.depth_test);
    cap(GL_DITHER, s.dither);
    cap(GL_POLYGON_OFFSET_FILL, s.polygon_offset);
    cap(GL_SAMPLE_ALPHA_TO_COVERAGE, s.alpha_coverage);
    cap(GL_SAMPLE_COVERAGE, s.sample_coverage);
    cap(GL_STENCIL_TEST, s.stencil_test);
    glBlendColor(s.blend_color[0], s.blend_color[1], s.blend_color[2], s.blend_color[3]);
    glBlendEquationSeparate(s.eq_rgb, s.eq_alpha);
    glBlendFuncSeparate(s.src_rgb, s.dst_rgb, s.src_alpha, s.dst_alpha);
    glClearColor(s.clear_color[0], s.clear_color[1], s.clear_color[2], s.clear_color[3]);
    glClearDepthf(s.clear_depth);
    glClearStencil(s.clear_stencil);
    glColorMask(s.color_mask[0], s.color_mask[1], s.color_mask[2], s.color_mask[3]);
    glCullFace(s.cull_face);
    glFrontFace(s.front_face);
    glDepthFunc(s.depth_func);
    glDepthMask(s.depth_mask);
    glDepthRangef(s.depth_range[0], s.depth_range[1]);
    glLineWidth(s.line_width);
    glPolygonOffset(s.po_factor, s.po_units);
    glSampleCoverage(s.coverage_value, s.coverage_invert);
    const bool scaled = fb_scaled(s.draw_fb);
    const int sun = sun_times(s.draw_fb);
    const Rect sc = to_real(scaled, sun, {s.scissor[0], s.scissor[1], s.scissor[2], s.scissor[3]});
    const Rect vp = to_real(scaled, sun, {s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]});
    set_clip(s.scissor_test, sc, g_area_on && scaled && !frame_start_buffers, 0);  // (a frame starts without areas)
    glViewport(vp.x, vp.y, vp.w, vp.h);
    glStencilFuncSeparate(GL_FRONT, s.front.func, s.front.ref, s.front.mask);
    glStencilFuncSeparate(GL_BACK, s.back.func, s.back.ref, s.back.mask);
    glStencilMaskSeparate(GL_FRONT, s.front.writemask);
    glStencilMaskSeparate(GL_BACK, s.back.writemask);
    glStencilOpSeparate(GL_FRONT, s.front.sfail, s.front.dpfail, s.front.dppass);
    glStencilOpSeparate(GL_BACK, s.back.sfail, s.back.dpfail, s.back.dppass);
    glPixelStorei(GL_PACK_ALIGNMENT, s.pack_alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, s.unpack_alignment);
    for (int u = 0; u < g_units_used; u++) {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(u));
        glBindTexture(GL_TEXTURE_2D, frame_start_buffers ? resolve_texture(s.tex2d[u], 0) : s.tex2d[u]);
        glBindTexture(GL_TEXTURE_CUBE_MAP, frame_start_buffers ? resolve_texture(s.cube[u], 0) : s.cube[u]);
        glBindTexture(kTexture3D, s.tex3d[u]);
    }
    glActiveTexture(s.active_unit);
    for (int i = 0; i < g_attribs_used; i++) {
        const AttribState& a = s.attrib[i];
        glBindBuffer(GL_ARRAY_BUFFER, buf(a.buffer));
        glVertexAttribPointer(static_cast<GLuint>(i), a.size, a.type, a.normalized, a.stride, a.pointer);
        a.enabled ? glEnableVertexAttribArray(static_cast<GLuint>(i)) : glDisableVertexAttribArray(static_cast<GLuint>(i));
        glVertexAttrib4fv(static_cast<GLuint>(i), a.generic);
    }
    glBindBuffer(GL_ARRAY_BUFFER, buf(s.array_buffer));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buf(s.element_buffer));
    glUseProgram(s.program);
    glBindRenderbuffer(GL_RENDERBUFFER, s.renderbuffer);
    if (s.draw_fb == s.read_fb) {
        bind_game_fb(GL_FRAMEBUFFER, s.draw_fb);
    } else {
        bind_game_fb(GL_DRAW_FRAMEBUFFER, s.draw_fb);
        bind_game_fb(GL_READ_FRAMEBUFFER, s.read_fb);
    }
}

// The context's state read back (the first frame, and a new context).
void sync_from_gl() {
    State s;
    s.blend = glIsEnabled(GL_BLEND);
    s.cull = glIsEnabled(GL_CULL_FACE);
    s.depth_test = glIsEnabled(GL_DEPTH_TEST);
    s.dither = glIsEnabled(GL_DITHER);
    s.polygon_offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    s.alpha_coverage = glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE);
    s.sample_coverage = glIsEnabled(GL_SAMPLE_COVERAGE);
    s.scissor_test = glIsEnabled(GL_SCISSOR_TEST);
    s.stencil_test = glIsEnabled(GL_STENCIL_TEST);
    glGetFloatv(GL_BLEND_COLOR, s.blend_color);
    GLint v[4] = {};
    glGetIntegerv(GL_BLEND_EQUATION_RGB, v);
    s.eq_rgb = static_cast<GLenum>(v[0]);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, v);
    s.eq_alpha = static_cast<GLenum>(v[0]);
    glGetIntegerv(GL_BLEND_SRC_RGB, v);
    s.src_rgb = static_cast<GLenum>(v[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, v);
    s.dst_rgb = static_cast<GLenum>(v[0]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, v);
    s.src_alpha = static_cast<GLenum>(v[0]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, v);
    s.dst_alpha = static_cast<GLenum>(v[0]);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, s.clear_color);
    glGetFloatv(GL_DEPTH_CLEAR_VALUE, &s.clear_depth);
    glGetIntegerv(GL_STENCIL_CLEAR_VALUE, &s.clear_stencil);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.color_mask);
    glGetIntegerv(GL_CULL_FACE_MODE, v);
    s.cull_face = static_cast<GLenum>(v[0]);
    glGetIntegerv(GL_FRONT_FACE, v);
    s.front_face = static_cast<GLenum>(v[0]);
    glGetIntegerv(GL_DEPTH_FUNC, v);
    s.depth_func = static_cast<GLenum>(v[0]);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &s.depth_mask);
    glGetFloatv(GL_DEPTH_RANGE, s.depth_range);
    glGetFloatv(GL_LINE_WIDTH, &s.line_width);
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &s.po_factor);
    glGetFloatv(GL_POLYGON_OFFSET_UNITS, &s.po_units);
    glGetFloatv(GL_SAMPLE_COVERAGE_VALUE, &s.coverage_value);
    glGetBooleanv(GL_SAMPLE_COVERAGE_INVERT, &s.coverage_invert);
    glGetIntegerv(GL_SCISSOR_BOX, s.scissor);
    glGetIntegerv(GL_VIEWPORT, s.viewport);
    const auto face = [&](StencilFace& f, GLenum func, GLenum ref, GLenum mask, GLenum wmask, GLenum sf, GLenum df,
                          GLenum dp) {
        GLint x = 0;
        glGetIntegerv(func, &x);
        f.func = static_cast<GLenum>(x);
        glGetIntegerv(ref, &f.ref);
        glGetIntegerv(mask, &x);
        f.mask = static_cast<GLuint>(x);
        glGetIntegerv(wmask, &x);
        f.writemask = static_cast<GLuint>(x);
        glGetIntegerv(sf, &x);
        f.sfail = static_cast<GLenum>(x);
        glGetIntegerv(df, &x);
        f.dpfail = static_cast<GLenum>(x);
        glGetIntegerv(dp, &x);
        f.dppass = static_cast<GLenum>(x);
    };
    face(s.front, GL_STENCIL_FUNC, GL_STENCIL_REF, GL_STENCIL_VALUE_MASK, GL_STENCIL_WRITEMASK, GL_STENCIL_FAIL,
         GL_STENCIL_PASS_DEPTH_FAIL, GL_STENCIL_PASS_DEPTH_PASS);
    face(s.back, GL_STENCIL_BACK_FUNC, GL_STENCIL_BACK_REF, GL_STENCIL_BACK_VALUE_MASK, GL_STENCIL_BACK_WRITEMASK,
         GL_STENCIL_BACK_FAIL, GL_STENCIL_BACK_PASS_DEPTH_FAIL, GL_STENCIL_BACK_PASS_DEPTH_PASS);
    glGetIntegerv(GL_ACTIVE_TEXTURE, v);
    s.active_unit = static_cast<GLenum>(v[0]);
    for (int u = 0; u < kUnits; u++) {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(u));
        glGetIntegerv(GL_TEXTURE_BINDING_2D, v);
        s.tex2d[u] = static_cast<GLuint>(v[0]);
        glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, v);
        s.cube[u] = static_cast<GLuint>(v[0]);
        glGetIntegerv(kTextureBinding3D, v);
        s.tex3d[u] = static_cast<GLuint>(v[0]);
        if (s.tex2d[u] != 0 || s.cube[u] != 0 || s.tex3d[u] != 0) {
            g_units_used = std::max(g_units_used, u + 1);
        }
    }
    glActiveTexture(s.active_unit);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, v);
    s.array_buffer = static_cast<GLuint>(v[0]);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, v);
    s.element_buffer = static_cast<GLuint>(v[0]);
    glGetIntegerv(GL_CURRENT_PROGRAM, v);
    s.program = static_cast<GLuint>(v[0]);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, v);
    s.renderbuffer = static_cast<GLuint>(v[0]);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, v);
    s.draw_fb = static_cast<GLuint>(v[0]);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, v);
    s.read_fb = static_cast<GLuint>(v[0]);
    for (int i = 0; i < kAttribs; i++) {
        AttribState& a = s.attrib[i];
        GLint x = 0;
        glGetVertexAttribiv(static_cast<GLuint>(i), GL_VERTEX_ATTRIB_ARRAY_ENABLED, &x);
        a.enabled = x != 0;
        glGetVertexAttribiv(static_cast<GLuint>(i), GL_VERTEX_ATTRIB_ARRAY_SIZE, &a.size);
        glGetVertexAttribiv(static_cast<GLuint>(i), GL_VERTEX_ATTRIB_ARRAY_TYPE, &x);
        a.type = static_cast<GLenum>(x);
        glGetVertexAttribiv(static_cast<GLuint>(i), GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &x);
        a.normalized = x != 0 ? GL_TRUE : GL_FALSE;
        glGetVertexAttribiv(static_cast<GLuint>(i), GL_VERTEX_ATTRIB_ARRAY_STRIDE, &a.stride);
        glGetVertexAttribiv(static_cast<GLuint>(i), GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &x);
        a.buffer = static_cast<GLuint>(x);
        void* p = nullptr;
        glGetVertexAttribPointerv(static_cast<GLuint>(i), GL_VERTEX_ATTRIB_ARRAY_POINTER, &p);
        a.pointer = p;
        glGetVertexAttribfv(static_cast<GLuint>(i), GL_CURRENT_VERTEX_ATTRIB, a.generic);
        if (a.enabled || a.buffer != 0) {
            g_attribs_used = std::max(g_attribs_used, i + 1);
        }
    }
    glGetIntegerv(GL_PACK_ALIGNMENT, &s.pack_alignment);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &s.unpack_alignment);
    g_state = s;
    while (glGetError() != GL_NO_ERROR) {
    }
    LOGI("gl: state read from the context (framebuffer %u, program %u)", s.draw_fb, s.program);
}

// ---------------------------------------------------------------------------------------------------------------
// Uniforms

void call_uniform(GLuint program, int fn, GLint loc, GLsizei count, GLboolean transpose, const void* data) {
    const auto* f = static_cast<const GLfloat*>(data);
    const auto* i = static_cast<const GLint*>(data);
    if (program == 0) {
        switch (fn) {
            case kU1f: glUniform1fv(loc, count, f); break;
            case kU2f: glUniform2fv(loc, count, f); break;
            case kU3f: glUniform3fv(loc, count, f); break;
            case kU4f: glUniform4fv(loc, count, f); break;
            case kU1i: glUniform1iv(loc, count, i); break;
            case kU2i: glUniform2iv(loc, count, i); break;
            case kU3i: glUniform3iv(loc, count, i); break;
            case kU4i: glUniform4iv(loc, count, i); break;
            case kM2: glUniformMatrix2fv(loc, count, transpose, f); break;
            case kM3: glUniformMatrix3fv(loc, count, transpose, f); break;
            case kM4: glUniformMatrix4fv(loc, count, transpose, f); break;
            default: break;
        }
        return;
    }
    switch (fn) {
        case kU1f: glProgramUniform1fv(program, loc, count, f); break;
        case kU2f: glProgramUniform2fv(program, loc, count, f); break;
        case kU3f: glProgramUniform3fv(program, loc, count, f); break;
        case kU4f: glProgramUniform4fv(program, loc, count, f); break;
        case kU1i: glProgramUniform1iv(program, loc, count, i); break;
        case kU2i: glProgramUniform2iv(program, loc, count, i); break;
        case kU3i: glProgramUniform3iv(program, loc, count, i); break;
        case kU4i: glProgramUniform4iv(program, loc, count, i); break;
        case kM2: glProgramUniformMatrix2fv(program, loc, count, transpose, f); break;
        case kM3: glProgramUniformMatrix3fv(program, loc, count, transpose, f); break;
        case kM4: glProgramUniformMatrix4fv(program, loc, count, transpose, f); break;
        default: break;
    }
}

// A value for an array of the program, from the element at `loc` on.
void on_array_uniform(Program& p, int fn, GLint loc, GLsizei count, GLboolean transpose, const void* data) {
    const auto [base, size] = p.array_of[static_cast<size_t>(loc)];
    const auto b = static_cast<size_t>(base);
    if (b >= p.uniforms.size()) {
        p.uniforms.resize(b + 1);
        p.saved_frame.resize(b + 1, -1);
    }
    const auto comps = static_cast<size_t>(kComps[fn]);
    UniformRec& r = p.uniforms[b];
    r.fn = static_cast<std::uint8_t>(fn);
    if (r.data.size() != static_cast<size_t>(size) * comps) r.data.assign(static_cast<size_t>(size) * comps, 0u);  // (GL's start)
    if (g_recording) {
        if (p.touched_frame != g_frame) {
            p.touched_frame = g_frame;
            p.start_values.clear();
            p.unset_locs.clear();
            g_touched_programs.push_back(&p);
        }
        if (p.saved_frame[b] != g_frame) {
            p.saved_frame[b] = g_frame;
            p.start_values.emplace_back(base, r);
            p.start_values.back().second.count = size;
        }
    }
    const GLsizei first = loc - base, n = std::min(count, size - first);
    r.serial = ++g_uniform_serial;  // 0.6.9 (multiview R2)
    r.transpose = transpose;
    r.count = first == 0 ? n : std::max(r.count, first + n);
    r.top = std::max(r.top, first + n);
    if (n > 0) std::memcpy(r.data.data() + static_cast<size_t>(first) * comps, data, static_cast<size_t>(n) * comps * 4u);
}

void on_uniform(int fn, GLint loc, GLsizei count, GLboolean transpose, const void* data) {
    if (loc < 0 || count <= 0 || data == nullptr) {
        return;
    }
    Program* p = g_cur_prog;
    // 0.6.9 (selfie_live): vr_keep is the port's alone (its default, zero, is off; only the lens's pass sets it). The game's
    // engine writes its default into every uniform it has no value for (below), and that write has reached the driver
    // already (h_glUniform*): zero again at once (review: a default not zero would leave every piece of the reflective
    // material, his lenses, the cars' paint and glass, out of both eyes), never recorded
    if (p != nullptr && loc >= 0 && loc == p->keep_loc) {
        static const GLfloat zero[4] = {0, 0, 0, 0};
        if (!g_uniform_waits) glUniform4fv(loc, 1, zero);  // (the program the write went to is the bound one)
        p->own_writes++;
        if (g_in_frame) g_result.own_rewrites++;
        return;
    }
    // 0.6.5: the game's engine reads a program's list of uniforms, our own two in it, and gives every one it has no
    // value for its default (proven, 0x6de3e8 and 0x6dd41c: a matrix without one is uploaded as the identity) as it sets
    // a material. Set after the eye's matrix for this frame, that left the draw without it: Spider-Man's lenses stood an
    // eye's offset beside his mask's holes (0.6.2 to 0.6.4). Ours is set again before the next draw, and never recorded
    // (the right eye's replay sets its own).
    if (p != nullptr && loc >= 0 &&
        (loc == p->corr_loc || loc == p->fade_loc || loc == p->hide_loc || loc == p->low_loc || loc == p->low2_loc)) {
        if (!g_uniform_waits)  // 1.0.1 (perf87): (kept from the driver: ours is still in it)
        (loc == p->corr_loc ? p->corr_state : loc == p->fade_loc ? p->fade_state :
         loc == p->low_loc || loc == p->low2_loc ? p->low_state : p->hide_state) = -2;
        p->own_writes++;
        if (g_in_frame) g_result.own_rewrites++;
        if (p->own_writes == 1) {
            TVR_LOG_LIMITED(24, kInfo, "gl: the game wrote its default over the eye's %s in program %u: set again before "
                            "each draw", loc == p->corr_loc ? "matrix" : loc == p->fade_loc ? "head cut" :
                            loc == p->low_loc || loc == p->low2_loc ? "legs' fade" : "hiding", p->name);
        }
        return;
    }
    const size_t bytes = static_cast<size_t>(count) * static_cast<size_t>(kComps[fn]) * 4u;
    if (p != nullptr && loc == p->center_loc) p->center_mapped = false;  // 0.6.9 (R3): the game's own value in it now
    if (p != nullptr && static_cast<size_t>(loc) < p->array_of.size() && p->array_of[static_cast<size_t>(loc)].second > 0) {
        on_array_uniform(*p, fn, loc, count, transpose, data);
    } else if (p != nullptr) {
        const auto l = static_cast<size_t>(loc);
        if (l >= p->uniforms.size()) {
            p->uniforms.resize(l + 1);
            p->saved_frame.resize(l + 1, -1);
        }
        if (g_recording) {
            if (p->touched_frame != g_frame) {
                p->touched_frame = g_frame;
                p->start_values.clear();
                p->unset_locs.clear();
                g_touched_programs.push_back(p);
            }
            if (p->saved_frame[l] != g_frame) {
                p->saved_frame[l] = g_frame;
                if (p->uniforms[l].count > 0) {
                    p->start_values.emplace_back(loc, p->uniforms[l]);
                } else {
                    p->unset_locs.push_back(loc);
                }
            }
        }
        UniformRec& r = p->uniforms[l];
        r.fn = static_cast<std::uint8_t>(fn);
        r.serial = ++g_uniform_serial;  // 0.6.9 (multiview R2)
        r.transpose = transpose;
        r.count = count;
        r.data.resize(bytes / 4);
        std::memcpy(r.data.data(), data, bytes);
    }
    if (g_recording) {
        Cmd& c = rec(kUniform);
        c.a[0] = static_cast<std::uint64_t>(fn);
        c.a[1] = static_cast<std::uint64_t>(static_cast<std::int64_t>(loc));
        c.a[2] = static_cast<std::uint64_t>(count);
        c.a[3] = transpose;
        c.p = copy_blob(data, bytes);
    }
}

// A matrix as the game's camera would make one (a perspective): its w row is not (0, 0, 0, 1).
bool perspective(const float* m) {
    const auto zero = [](float v) { return std::fabs(v) < 1e-6f; };
    const bool column_affine = zero(m[3]) && zero(m[7]) && zero(m[11]);
    const bool row_affine = zero(m[12]) && zero(m[13]) && zero(m[14]);
    return !column_affine && !row_affine;
}

// The program's draw goes through the game's camera: one of its placing matrices is a perspective.
bool camera_draw(const Program& p) {
    for (GLint loc : p.proj_locs) {
        const auto l = static_cast<size_t>(loc);
        if (l < p.uniforms.size() && p.uniforms[l].fn == kM4 && p.uniforms[l].data.size() >= 16 &&
            perspective(reinterpret_cast<const float*>(p.uniforms[l].data.data()))) {
            return true;
        }
    }
    return false;
}

// A mat4 uniform of a program, whichever program is in use (glProgramUniform where the driver has it).
void set_matrix(GLuint program, GLint loc, const float* m) {
    if (p_program_uniform_m4 != nullptr) {
        p_program_uniform_m4(program, loc, 1, GL_FALSE, m);
        return;
    }
    GLint cur = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    glUseProgram(program);
    glUniformMatrix4fv(loc, 1, GL_FALSE, m);
    glUseProgram(static_cast<GLuint>(cur));
}

void set_vec4(GLuint program, GLint loc, const float* v) {
    if (g_lean && p_program_uniform_m4 != nullptr) {  // 1.0.1 (perf87)
        glProgramUniform4fv(program, loc, 1, v);
        return;
    }
    GLint cur = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    if (static_cast<GLuint>(cur) != program) glUseProgram(program);
    glUniform4fv(loc, 1, v);
    if (static_cast<GLuint>(cur) != program) glUseProgram(static_cast<GLuint>(cur));
}

// The matrices' version now (the last of the frame's).
std::uint32_t corr_version() {
    if (g_corr_dirty || g_corr_versions.empty()) {
        g_corr_dirty = false;
        CorrVersion v;
        v.m[0] = g_corr[0];
        v.m[1] = g_corr[1];
        v.fade_on = g_fade_on;
        std::copy(std::begin(g_fade), std::end(g_fade), std::begin(v.fade));
        v.lens_on = g_lens_on;
        std::copy(std::begin(g_lens), std::end(g_lens), std::begin(v.lens));
        v.low_on = g_low_on;
        std::copy(std::begin(g_low), std::end(g_low), std::begin(v.low));
        std::copy(std::begin(g_low2), std::end(g_low2), std::begin(v.low2));
        std::copy(std::begin(g_hide), std::end(g_hide), std::begin(v.hide));
        std::copy(std::begin(g_eye_off), std::end(g_eye_off), std::begin(v.eye_off));
        v.serial = ++g_corr_serial;
        g_corr_versions.push_back(v);
    }
    return static_cast<std::uint32_t>(g_corr_versions.size() - 1);
}

// `version`: of the frame's matrices (an eye's only).
void set_corr(Program& p, int eye, std::uint32_t version = 0) {
    if (p.corr_loc < 0) {
        return;
    }
    const CorrVersion* v = eye < 0 || version >= g_corr_versions.size() ? nullptr : &g_corr_versions[version];
    const long key = v == nullptr ? -1 : v->serial * 2 + eye;
    if (p.corr_state != key) {
        static const Mat4 identity = Mat4::identity();
        const float* m = v == nullptr ? identity.m : v->m[eye].m;
        set_matrix(p.name, p.corr_loc, m);
        p.corr_state = key;
    }
    // the cut at the eyes goes with the camera's draws alone (never the interface or a full-screen pass)
    if (p.fade_loc >= 0) {
        // 0.6.9: his mask's lenses' outline gets the lens ball instead of the head cut (g_lens)
        const bool lens = p.outline_cpu && v != nullptr && v->lens_on;
        const long fkey = lens ? v->serial * 2 + 1 : (v == nullptr || !v->fade_on) ? -1 : v->serial * 2;
        if (p.fade_state != fkey) {
            static const float off[16] = {};
            set_matrix(p.name, p.fade_loc, fkey < 0 ? off : lens ? v->lens : v->fade);
            p.fade_state = fkey;
        }
        if (lens && eye == 0) g_lens_draws.fetch_add(1, std::memory_order_relaxed);
    }
    // 0.6.9: his lower body's fade goes with the head cut (never with the lens ball: vr_cut is then round the game's head)
    if (p.low_loc >= 0) {
        const bool low = v != nullptr && v->low_on && v->fade_on && !(p.outline_cpu && v->lens_on);
        const long lkey = low ? v->serial : -1;
        if (p.low_state != lkey) {
            static const float off[16] = {};
            set_matrix(p.name, p.low_loc, low ? v->low : off);
            if (p.low2_loc >= 0) set_matrix(p.name, p.low2_loc, low ? v->low2 : off);
            p.low_state = lkey;
        }
    }
    if (p.hide_loc >= 0) {
        const long hkey = (v == nullptr || !(v->hide[3] > 0)) ? -1 : v->serial;
        if (p.hide_state != hkey) {
            const float off[4] = {0, 0, 0, 0};
            set_vec4(p.name, p.hide_loc, hkey < 0 ? off : v->hide);
            p.hide_state = hkey;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The camera, from a view-projection matrix: VP = P * V, V rigid, P a perspective.

struct V4 {
    float x, y, z, w;
};
inline float dot3(const V4& a, const V4& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V4 sub(const V4& a, const V4& b, float k) { return {a.x - b.x * k, a.y - b.y * k, a.z - b.z * k, a.w - b.w * k}; }
inline V4 scale(const V4& a, float k) { return {a.x * k, a.y * k, a.z * k, a.w * k}; }

bool decompose(const float* raw, Camera& out) {
    for (int tr = 0; tr < 2; tr++) {
        Mat4 vp = Mat4::from(raw);
        if (tr == 1) {
            Mat4 t;
            for (int r = 0; r < 4; r++) {
                for (int c = 0; c < 4; c++) {
                    t.at(r, c) = vp.at(c, r);
                }
            }
            vp = t;
        }
        const auto row = [&](int r) { return V4{vp.at(r, 0), vp.at(r, 1), vp.at(r, 2), vp.at(r, 3)}; };
        const V4 w = row(3);
        const float n = std::sqrt(dot3(w, w));
        if (n < 1e-6f) {
            continue;
        }
        for (int sign = 1; sign >= -1; sign -= 2) {
            const float sw = static_cast<float>(sign) * n;
            const V4 r2 = scale(w, 1.0f / sw);
            const V4 row0 = row(0), row1 = row(1), row2 = row(2);
            const float cx = dot3(row0, r2);
            const V4 u0 = sub(row0, r2, cx);
            const float sx = std::sqrt(dot3(u0, u0));
            const float cy = dot3(row1, r2);
            const V4 u1 = sub(row1, r2, cy);
            const float sy = std::sqrt(dot3(u1, u1));
            if (sx < 1e-6f || sy < 1e-6f) {
                continue;
            }
            const V4 r0 = scale(u0, 1.0f / sx);
            const V4 r1 = scale(u1, 1.0f / sy);
            if (std::fabs(dot3(r0, r1)) > 0.02f) {
                continue;
            }
            const float det = r0.x * (r1.y * r2.z - r1.z * r2.y) - r0.y * (r1.x * r2.z - r1.z * r2.x) +
                              r0.z * (r1.x * r2.y - r1.y * r2.x);
            if (det < 0.9f) {
                continue;
            }
            const float a = dot3(row2, r2);
            const V4 resid = sub(row2, r2, a);
            if (dot3(resid, resid) > 1e-4f * (a * a + 1e-6f)) {
                continue;
            }
            const float b = row2.w - a * r2.w;
            Camera c;
            c.valid = true;
            c.transposed = tr == 1;
            c.forward = sign > 0 ? 1.0f : -1.0f;
            Mat4 v = Mat4::identity();
            const V4 rows[3] = {r0, r1, r2};
            for (int r = 0; r < 3; r++) {
                v.at(r, 0) = rows[r].x;
                v.at(r, 1) = rows[r].y;
                v.at(r, 2) = rows[r].z;
                v.at(r, 3) = rows[r].w;
            }
            Mat4 p{};
            p.at(0, 0) = sx;
            p.at(0, 2) = cx;
            p.at(1, 1) = sy;
            p.at(1, 2) = cy;
            p.at(2, 2) = a;
            p.at(2, 3) = b;
            p.at(3, 2) = sw;
            c.projection = p;
            c.view = v;
            out = c;
            return true;
        }
    }
    return false;
}

void maybe_capture(const Program& p) {
    if (p.vp_loc < 0 || !g_target_screen_like) {
        return;
    }
    const auto l = static_cast<size_t>(p.vp_loc);
    if (l >= p.uniforms.size() || p.uniforms[l].fn != kM4 || p.uniforms[l].data.size() < 16) {
        return;
    }
    int w = 0, h = 0;
    target_size(g_state.draw_fb, w, h);
    const long area = static_cast<long>(w) * h;
    if (area < g_cam_area) {
        return;
    }
    // the frame's scene draws share one view-projection: split each distinct one once (0.5.1 split it for every draw)
    static float s_raw[16] = {};
    static bool s_have = false, s_ok = false;
    static Camera s_cam;
    const auto* raw = reinterpret_cast<const float*>(p.uniforms[l].data.data());
    if (!s_have || std::memcmp(raw, s_raw, sizeof s_raw) != 0) {
        std::memcpy(s_raw, raw, sizeof s_raw);
        s_have = true;
        s_ok = decompose(raw, s_cam);
    }
    Camera c = s_cam;
    if (s_ok) {
        c.frame = g_frame;
        g_cam_candidate = c;
        std::memcpy(g_cam_raw_candidate, raw, sizeof g_cam_raw_candidate);  // 0.6.9 (warp_objects): its draws are told by it
        g_cam_area = area;
        if (g_corr_source != nullptr && g_mode == Mode::kStereo &&
            (!g_corr_cam_valid || std::memcmp(g_corr_cam.view.m, c.view.m, sizeof c.view.m) != 0 ||
             std::memcmp(g_corr_cam.projection.m, c.projection.m, sizeof c.projection.m) != 0)) {
            Mat4 corr[2] = {g_corr[0], g_corr[1]};
            if (g_corr_source(c, corr)) {
                g_corr[0] = corr[0];
                g_corr[1] = corr[1];
                g_corr_dirty = true;
            }
            g_corr_cam = c;
            g_corr_cam_valid = true;
            g_result.cameras++;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Draws

size_t type_size(GLenum type) {
    switch (type) {
        case GL_BYTE:
        case GL_UNSIGNED_BYTE: return 1;
        case GL_SHORT:
        case GL_UNSIGNED_SHORT:
        case GL_HALF_FLOAT:
        case 0x8D61: return 2;  // GL_HALF_FLOAT_OES
        default: return 4;
    }
}

// The frame's copy of one client array's vertices first..last: its pointer as the GL takes it (vertex 0's place).
const void* client_copy(const AttribState& a, GLint first, GLint last, size_t& bytes) {
    const size_t elem = static_cast<size_t>(a.size) * type_size(a.type);
    const size_t stride = a.stride != 0 ? static_cast<size_t>(a.stride) : elem;
    bytes = static_cast<size_t>(last - first) * stride + elem;
    const auto* src = static_cast<const std::uint8_t*>(a.pointer) + static_cast<size_t>(first) * stride;
    auto* dst = static_cast<std::uint8_t*>(g_arena.alloc(bytes));
    std::memcpy(dst, src, bytes);
    return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(dst) - static_cast<std::uintptr_t>(first) * stride);
}

// The vertices that indices in the game's memory reach.
void client_index_range(const void* indices, GLenum type, GLsizei count, GLuint& lo, GLuint& hi) {
    lo = 0xFFFFFFFFu, hi = 0;
    for (GLsizei k = 0; k < count; k++) {
        GLuint v = 0;
        if (type == GL_UNSIGNED_BYTE) v = static_cast<const GLubyte*>(indices)[k];
        else if (type == GL_UNSIGNED_SHORT) v = static_cast<const GLushort*>(indices)[k];
        else v = static_cast<const GLuint*>(indices)[k];
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
}

// Copies the client arrays a recorded draw reads (vertices first..last), emitting their pointers for the replay.
void copy_client_arrays(GLint first, GLint last) {
    bool any = false;
    for (int i = 0; i < g_attribs_used; i++) {
        const AttribState& a = g_state.attrib[i];
        if (!a.enabled || a.buffer != 0 || a.pointer == nullptr) {
            continue;
        }
        size_t bytes = 0;
        const void* copy = client_copy(a, first, last, bytes);
        g_client_bytes += static_cast<double>(bytes);  // 0.6.10
        if (!any) {
            rec2(kBindBuffer, GL_ARRAY_BUFFER, 0, 0);
            any = true;
        }
        Cmd& c = rec(kAttribPointer);
        c.a[0] = static_cast<std::uint64_t>(i);
        c.a[1] = static_cast<std::uint64_t>(a.size);
        c.a[2] = a.type;
        c.a[3] = a.normalized;
        c.a[4] = static_cast<std::uint64_t>(a.stride);
        c.a[5] = reinterpret_cast<std::uintptr_t>(copy);
        g_client_copies++;
    }
    if (any) {
        rec_bind_buffer(GL_ARRAY_BUFFER, g_state.array_buffer);
    }
}

// 0.6.10 the bytes copy_client_arrays(first, last) would copy (a draw drawn at once: counted, not copied)
double client_array_bytes(GLint first, GLint last) {
    double all = 0;
    for (int i = 0; i < g_attribs_used; i++) {
        const AttribState& a = g_state.attrib[i];
        if (!a.enabled || a.buffer != 0 || a.pointer == nullptr) continue;
        const size_t elem = static_cast<size_t>(a.size) * type_size(a.type);
        const size_t stride = a.stride != 0 ? static_cast<size_t>(a.stride) : elem;
        all += static_cast<double>(static_cast<size_t>(last - first) * stride + elem);
        g_client_skipped++;
    }
    return all;
}

bool has_client_arrays() {
    for (int i = 0; i < g_attribs_used; i++) {
        const AttribState& a = g_state.attrib[i];
        if (a.enabled && a.buffer == 0 && a.pointer != nullptr) {
            return true;
        }
    }
    return false;
}

// The vertices an element buffer's indices reach, for a draw whose vertices are in the game's memory (they are copied for
// the replay, so how many must be known). The buffer is read back once, the first time; from then on its content is kept
// as the game writes it, and each draw's range until it does. False: not known.
bool index_range(GLuint name, GLenum type, GLsizei count, std::uintptr_t offset, GLuint& lo, GLuint& hi) {
    Buffer& b = g_buffers[name];
    const size_t el = type_size(type);
    const std::uint64_t key = (static_cast<std::uint64_t>(offset) << 34) ^ (static_cast<std::uint64_t>(el) << 31) ^
                              static_cast<std::uint64_t>(count);
    const auto known = b.ranges.find(key);
    if (known != b.ranges.end()) {
        lo = known->second.first;
        hi = known->second.second;
        return true;
    }
    if (!b.cpu_valid) {
        b.cpu_wanted = true;
        if (b.size <= 0) {
            GLint size = 0;
            glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
            b.size = size;
        }
        if (b.size <= 0 || b.mapped != nullptr) return false;
        const void* p = glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER, 0, b.size, GL_MAP_READ_BIT);
        if (p == nullptr) return false;
        const auto* from = static_cast<const std::uint8_t*>(p);
        b.cpu.assign(from, from + b.size);
        glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER);
        b.cpu_valid = true;
        g_index_reads++;
    }
    if (offset + static_cast<size_t>(count) * el > b.cpu.size()) return false;
    const std::uint8_t* at = b.cpu.data() + offset;
    lo = 0xFFFFFFFFu;
    hi = 0;
    for (GLsizei k = 0; k < count; k++) {
        GLuint v = 0;
        std::memcpy(&v, at + static_cast<size_t>(k) * el, el);  // (little-endian, as Android and the PC are)
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    if (b.ranges.size() > 4096) b.ranges.clear();
    b.ranges[key] = {lo, hi};
    return true;
}

void mark_used() {
    mark_textures_used();
    if (g_state.element_buffer != 0) {
        buf_frame(g_state.element_buffer).used_frame = g_frame;
    }
    for (int i = 0; i < g_attribs_used; i++) {
        const AttribState& a = g_state.attrib[i];
        if (a.enabled && a.buffer != 0) {
            buf_frame(a.buffer).used_frame = g_frame;
        }
    }
}

// The interface's draws in 3D play go to the HUD's picture: alpha summed as coverage, colour premultiplied.
template <typename F>
void draw_to_hud(F draw) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_fbo[kHud]);
    if (g_draw_scaled) {  // (the HUD's picture is the game's own size)
        glViewport(g_state.viewport[0], g_state.viewport[1], g_state.viewport[2], g_state.viewport[3]);
        set_clip(g_state.scissor_test, {g_state.scissor[0], g_state.scissor[1], g_state.scissor[2], g_state.scissor[3]},
                 false, 0);
    }
    if (g_state.blend) {
        glBlendFuncSeparate(g_state.src_rgb, g_state.dst_rgb, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
    draw();
    g_result.drew = true;
    if (g_state.blend) {
        glBlendFuncSeparate(g_state.src_rgb, g_state.dst_rgb, g_state.src_alpha, g_state.dst_alpha);
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, real_fb(g_state.draw_fb));
    if (g_draw_scaled) set_real_view();
    g_result.ui_draws++;
}

// 0.6.2: before a live draw of one of the game's screen-space post effects in 3D (PostKind): its amount set to its
// no-effect value (through on_uniform, so the program's record, the frame's start values and the right eye's replay
// all have it), when it is not that already. The game sets its own value again whenever it uploads it.
void quiet_post_effect(Program& p) {
    if (p.post_kind == kPostNone || p.post_loc < 0 || g_mode != Mode::kStereo) return;
    if (p.post_kind == kPostRadialBlur) {
        // the radial blur pass writes the picture; the same program's god-ray passes draw 512x512 targets
        int w = 0, h = 0;
        if (!g_target_screen_like || !target_size(g_state.draw_fb, w, h) || w * 2 < g_game_w) return;
    }
    const auto l = static_cast<size_t>(p.post_loc);
    if (l >= p.uniforms.size()) return;
    const UniformRec& r = p.uniforms[l];
    if ((r.fn != kU1f && r.fn != kU2f) || r.count <= 0 || r.data.empty()) return;  // never set: the shader's 0
    const float want = p.post_kind == kPostTwistTranslate ? 1.0f : 0.0f;
    std::uint32_t want_bits = 0;
    std::memcpy(&want_bits, &want, 4);
    bool already = true;
    for (std::uint32_t v : r.data) {
        if (v != want_bits) already = false;
    }
    if (already) return;
    float was = 0;
    std::memcpy(&was, r.data.data(), 4);
    const int fn = r.fn;
    const GLsizei count = r.count;
    const std::vector<std::uint32_t> quiet(r.data.size(), want_bits);
    if (!lean_uniform(fn, p.post_loc, count))
    call_uniform(0, fn, p.post_loc, count, GL_FALSE, quiet.data());  // the program in use is p
    on_uniform(fn, p.post_loc, count, GL_FALSE, quiet.data());
    const long n = ++g_post_quieted[p.post_kind];
    if (n == 1 || n == 10 || n == 100 || n == 1000 || n == 10000 || n == 100000) {
        LOGI("gl: the game's %s was on in 3D (%ld times so far; program %u, its amount %.3f): drawn as a copy instead",
             kPostName[p.post_kind], n, p.name, static_cast<double>(was));
    }
}

// 0.6.9 (multiview R3, option eye_frustum; set_eye_crop): each eye drawn with its own off-axis frustum, its columns of the one
// frustum's picture over the whole of the scene's (the VR side puts x' = a x + b w in front of each eye's matrix). The screen
// places the game works out on the CPU from its camera follow per eye: the god rays' centre (chd_radialblur `center`, the
// sun's place in texture space; their mask is the sky's alpha in the scene's own picture, already the eye's). Until the
// next set_eye_crop; in 3D frames only, never in the selfie lens's held frame.
bool g_crop_on = false;
float g_crop_a[2] = {1, 1}, g_crop_b[2] = {0, 0};
long g_crop_centres = 0;  // the god rays' draws given a mapped centre (the log, once)

// Before a draw of the radial blur's program (the program in use is p): its centre for `eye` (0 the live left eye, 1 the
// right eye's replay, -1 none): mapped into the eye's own frustum while set_eye_crop is on, the game's own value back
// otherwise. `game`: the game's value as the draw has it (its record live, its own commands in the replay).
void crop_centre(Program& p, int eye, const float* game) {
    if (p.center_loc < 0 || game == nullptr) return;
    const bool on = g_crop_on && eye >= 0 && eye <= 1 && g_mode == Mode::kStereo && g_hold_frame != g_frame;
    if (!on && !p.center_mapped) return;
    float v[2] = {game[0], game[1]};
    if (on) v[0] = crop_u(game[0], g_crop_a[eye], g_crop_b[eye]);
    if (!std::isfinite(v[0])) v[0] = game[0];
    glUniform2fv(p.center_loc, 1, v);
    p.center_mapped = on;
    if (on && ++g_crop_centres == 1) {
        LOGI("gl: the god rays' centre (program %u) drawn in each eye's own frustum: %.3f -> %.3f for the %s eye", p.name,
             static_cast<double>(game[0]), static_cast<double>(v[0]), eye == 0 ? "left" : "right");
    }
}
// The game's own centre in the program's record (live): null when the game never set it (the shader's 0: nothing to map).
const float* centre_record(const Program& p) {
    const auto l = static_cast<size_t>(p.center_loc);
    if (p.center_loc < 0 || l >= p.uniforms.size()) return nullptr;
    const UniformRec& r = p.uniforms[l];
    return r.fn == kU2f && r.data.size() >= 2 ? reinterpret_cast<const float*>(r.data.data()) : nullptr;
}

// 0.6.8 (set_head_follow) his head's move (skin::head_move) as the camera sees it: its clip space taken back to the view,
// moved there (the move seen from the camera: small numbers), and on to its clip space again. False: none known.
bool move_clip(const float r[9], const float from[3], const float to[3], Mat4& out);
bool head_move_clip(Mat4& out) {
    float r[9], from[3], to[3];
    if (g_head_move == nullptr || !g_corr_cam_valid || !g_head_move(r, from, to)) return false;
    return move_clip(r, from, to, out);
}
// (0.6.9: the move given, for the selfie lens's pieces too: lens_keep)
bool move_clip(const float r[9], const float from[3], const float to[3], Mat4& out) {
    if (!g_corr_cam_valid) return false;
    const Mat4& V = g_corr_cam.view;
    Mat4 p_inv;
    if (!invert(g_corr_cam.projection, p_inv)) return false;
    // the camera's place in the world (-Vr^T Vt); in the view: y -> (Vr R Vr^T) y + Vr (R (eye - from) + (to - eye))
    float eye[3], a[3], b[3];
    for (int i = 0; i < 3; i++) eye[i] = -(V.at(0, i) * V.at(0, 3) + V.at(1, i) * V.at(1, 3) + V.at(2, i) * V.at(2, 3));
    for (int i = 0; i < 3; i++) a[i] = eye[i] - from[i];
    for (int i = 0; i < 3; i++) b[i] = r[i * 3 + 0] * a[0] + r[i * 3 + 1] * a[1] + r[i * 3 + 2] * a[2] + (to[i] - eye[i]);
    Mat4 vr = Mat4::identity(), rr = Mat4::identity(), vrt = Mat4::identity();
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            vr.at(i, j) = V.at(i, j);
            vrt.at(i, j) = V.at(j, i);
            rr.at(i, j) = r[i * 3 + j];
        }
    }
    Mat4 d = vr * rr * vrt;
    for (int i = 0; i < 3; i++) d.at(i, 3) = V.at(i, 0) * b[0] + V.at(i, 1) * b[1] + V.at(i, 2) * b[2];
    out = g_corr_cam.projection * d * p_inv;
    for (const float x : out.m) {
        if (!std::isfinite(x)) return false;
    }
    return true;
}

// 0.6.8 (set_head_follow) before a reflective draw in the selfie lens's held frame: what of it is within reach of his
// head joint is drawn where skin_ik drew his head (the eye's matrix, the identity in that frame, made his head's move;
// vr_hide the sphere about the game's head with w < 0). Both are put back before the program's next draw (set_corr).
void follow_head(Program& p) {
    if (g_hold_frame != g_frame || g_plain_way || p.corr_loc < 0 || p.hide_loc < 0 || g_corr_versions.empty()) return;
    const Mat4 id = Mat4::identity();
    if (std::memcmp(g_corr_versions.back().m[0].m, id.m, sizeof id.m) != 0) return;  // (an eye's matrix: not that frame)
    Mat4 m;
    float r[9], from[3], to[3];
    if (!head_move_clip(m) || !g_head_move(r, from, to)) {
        if (++g_follow_misses == 1) {
            LOGI("gl: the selfie lens's frame: a reflective draw with no move of his head known (drawn as the game has "
                 "it; program %u)", p.name);
        }
        return;
    }
    set_matrix(p.name, p.corr_loc, m.m);
    const float h[4] = {from[0], from[1], from[2], -g_follow_r};
    set_vec4(p.name, p.hide_loc, h);
    p.corr_state = -2;
    p.hide_state = -2;
    if (++g_follow_draws == 1) {
        LOGI("gl: the selfie lens's frame: the reflective material at his head (his mask's lenses) drawn moved with his "
             "head (program %u)", p.name);
    }
}

// 1.0.0 (shad74; gl/sun_shadow.h) ---------------------------------------------------------------------------------
// The sun's map given `dots` a side, its storage made again as the game made it and empty (the far plane: nothing casts
// until the game draws it again, this same frame). False: the driver would not. The caller sets the GL state back
// (begin_frame's apply_state), all but the texture bound and what is kept here.
bool sun_make(int dots) {
    const auto of = g_tex_of.find(g_sun.tex);
    if (of == g_tex_of.end() || of->second.levels[0].empty() || of->second.levels[0][0].type == 0) return false;
    TexLevel& lev = of->second.levels[0][0];
    GLint bound = 0, draw = 0;
    GLboolean write = GL_TRUE;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &write);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindTexture(GL_TEXTURE_2D, g_sun.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(lev.internal), dots, dots, 0, lev.format, lev.type, nullptr);
    bool ok = glGetError() == GL_NO_ERROR;
    GLuint fb = 0;
    glGenFramebuffers(1, &fb);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_sun.tex, 0);
    ok = ok && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (ok) {
        const GLfloat far_plane = 1.0f;
        glDisable(GL_SCISSOR_TEST);
        glDepthMask(GL_TRUE);
        glClearBufferfv(GL_DEPTH, 0, &far_plane);
        ok = glGetError() == GL_NO_ERROR;
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
    glDeleteFramebuffers(1, &fb);
    glDepthMask(write);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
    while (glGetError() != GL_NO_ERROR) {
    }
    lev.w = lev.h = dots;
    g_sun.now = dots;
    g_tex_size[g_sun.tex] = {dots, dots};
    return ok;
}

// Between frames (begin_frame): the map the city read last frame made as fine as the option asks.
void sun_follow() {
    g_sun_quality = g_sun_want.load(std::memory_order_relaxed);
    if (sun_depth != 0 && sun_depth != g_sun.tex && g_sun_quality >= kSunSharp && g_sun.changed < 8) {
        // a depth texture of the game's own making, square, drawn into through a framebuffer: the sun's map
        const auto size = g_tex_size.find(sun_depth);
        const auto of = g_tex_of.find(sun_depth);
        bool map = size != g_tex_size.end() && size->second.first == size->second.second && size->second.first >= 64 &&
                   size->second.first <= 2048 && of != g_tex_of.end() && !of->second.levels[0].empty() &&
                   (of->second.levels[0][0].format == GL_DEPTH_COMPONENT || of->second.levels[0][0].format == GL_DEPTH_STENCIL);
        if (map) {
            map = false;
            for (const auto& [fb, f] : g_fbos) {
                map = map || (f.att[kAttDepth].kind == GL_TEXTURE && f.att[kAttDepth].name == sun_depth);
            }
        }
        if (map) {
            if (g_sun.tex != 0 && g_sun.now != g_sun.own) sun_make(g_sun.own);  // (another one now: the last as it was)
            const int changed = g_sun.changed + 1;
            g_sun = SunMap{sun_depth, size->second.first, size->second.first, -1, changed};
        }
    }
    if (g_sun.tex == 0) return;
    if (g_sun.refused >= 0 && g_sun.refused != g_sun_quality) g_sun.refused = -1;
    GLint most = 2048;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
    const int dots = sun_map_dots(g_sun.own, g_sun.refused >= 0 ? kSunOwn : g_sun_quality, most);
    if (dots == g_sun.now) return;
    if (sun_make(dots)) {
        LOGI("gl: 1.0.0 the sun's shadow map (texture %u): %d x %d dots now, the game's own %d x %d (option shadow_quality %d)",
             g_sun.tex, g_sun.now, g_sun.now, g_sun.own, g_sun.own, g_sun_quality);
        return;
    }
    g_sun.refused = g_sun_quality;
    const bool back = sun_make(g_sun.own);
    LOGW("gl: 1.0.0 the sun's shadow map: the driver made none of %d x %d: the game's own %d x %d %s, its edges as the option asks",
         dots, dots, g_sun.own, g_sun.own, back ? "again" : "could not be made again");
}

// 1.0.1 (item 72, gl/night_city.h): before a live draw of the city's: its lit rooms and its night without a sun, as the game's
// own uniforms are set (kept, replayed for the right eye, handed to its twin). Never asked for: nothing is sent at all.
struct NightCity {
    std::atomic<float> want[3] = {};      // rooms lit, the sun out, how bright a room is (the frame's thread)
    std::atomic<GLuint> skyline[6] = {};  // the textures that hold the far city's pictures (a loading thread may bring them)
    bool far_city(GLuint tex) const {
        for (const auto& s : skyline) {
            if (tex != 0 && s.load(std::memory_order_relaxed) == tex) return true;
        }
        return false;
    }
    void forget(GLuint tex) {
        for (auto& s : skyline) {
            GLuint is = tex;
            if (tex != 0) s.compare_exchange_strong(is, 0u);
        }
    }
} g_night;
void night_read(Program& p) {
    GLfloat v[4] = {g_night.want[0].load(std::memory_order_relaxed), g_night.want[1].load(std::memory_order_relaxed),
                    g_night.want[2].load(std::memory_order_relaxed), 0};
    const auto kept = [&p](GLint loc) -> const UniformRec* {
        const auto l = static_cast<size_t>(loc);
        return loc >= 0 && l < p.uniforms.size() && p.uniforms[l].count > 0 ? &p.uniforms[l] : nullptr;
    };
    if (v[0] <= 0 && v[1] <= 0) v[2] = 0;
    else if (v[0] > 0) {
        const UniformRec* const at = kept(p.paint_loc);
        const std::uint32_t unit = at != nullptr && at->fn == kU1i && !at->data.empty() ? at->data[0] : 0u;
        if (unit < kUnits && g_night.far_city(g_state.tex2d[unit])) v[3] = 1;
    }
    const UniformRec* const was = kept(p.night_loc);
    if (was != nullptr && was->data.size() >= 4 ? std::memcmp(was->data.data(), v, sizeof v) == 0 : v[0] <= 0 && v[1] <= 0) return;
    if (!lean_uniform(kU4f, p.night_loc, 1)) glUniform4f(p.night_loc, v[0], v[1], v[2], v[3]);
    on_uniform(kU4f, p.night_loc, 1, GL_FALSE, v);
    g_gl_told.night.fetch_add(1, std::memory_order_relaxed);
    TVR_LOG_LIMITED(3, kInfo, "gl: 1.0.1 the city by night: program %u: %.0f %% of the rooms lit, the sun %.0f %% out%s", p.name, 100.0f * v[0],
                    100.0f * v[1], v[3] > 0 ? " (the far skyline)" : "");
}

// 1.0.1 (item 87, gl/web_paint.h): before a live draw of the game's see-through sheets: is it a web, and then his colour in it, as
// the game's own uniforms are set (kept, replayed for the right eye, handed to its twin). Off: nothing is sent at all.
struct WebPaint {
    webs::Paint now;                                  // the GL thread's
    std::atomic<std::uint64_t> pictures[64] = {};     // the textures that hold a picture with webs: name << 8 | webs::Kind
    std::atomic<int> most = 0;                        // how many of them were ever in use
    webs::Kind of(GLuint tex) const {
        const int n = most.load(std::memory_order_acquire);
        for (int i = 0; tex != 0 && i < n; i++) {
            const std::uint64_t v = pictures[i].load(std::memory_order_relaxed);
            if (v >> 8 == tex) return static_cast<webs::Kind>(v & 255);
        }
        return webs::kNone;
    }
    void forget(GLuint tex) {
        const int n = most.load(std::memory_order_acquire);
        for (int i = 0; tex != 0 && i < n; i++) {
            std::uint64_t v = pictures[i].load(std::memory_order_relaxed);
            if (v >> 8 == tex) pictures[i].compare_exchange_strong(v, 0u);
        }
    }
    bool keep(GLuint tex, webs::Kind kind) {
        for (int i = 0; i < 64; i++) {
            std::uint64_t none = 0;
            if (!pictures[i].compare_exchange_strong(none, static_cast<std::uint64_t>(tex) << 8 | kind)) continue;
            int n = most.load();
            while (n < i + 1 && !most.compare_exchange_weak(n, i + 1)) {}
            return true;
        }
        return false;
    }
} g_webs;
void web_read(Program& p, GLsizei count) {
    const auto kept = [&p](GLint loc) -> const UniformRec* {
        const auto l = static_cast<size_t>(loc);
        return loc >= 0 && l < p.uniforms.size() && p.uniforms[l].count > 0 && !p.uniforms[l].data.empty() ? &p.uniforms[l] : nullptr;
    };
    const UniformRec* const was = kept(p.web_loc);
    GLfloat v[4] = {0, 0, 0, 0};
    webs::Kind kind = webs::kNone;
    if (g_webs.now.on) {
        const UniformRec* const at = kept(p.paint_loc);
        const std::uint32_t unit = at != nullptr && at->fn == kU1i ? at->data[0] : 0u;
        if (unit < kUnits) kind = g_webs.of(g_state.tex2d[unit]);
        if (kind != webs::kNone) {
            float tint[3] = {1, 1, 1}, much = 1;
            const UniformRec *const c = kept(p.tint_loc), *const m = kept(p.glow_loc);
            if (m != nullptr) std::memcpy(&much, m->data.data(), sizeof much);
            if (c != nullptr && c->data.size() >= 3) std::memcpy(tint, c->data.data(), sizeof tint);
            for (float& t : tint) t *= much;
            const int piece = webs::piece(kind, count, tint, g_webs.now);
            if (piece > 0) {
                for (int i = 0; i < 3; i++) v[i] = static_cast<float>((g_webs.now.rgb >> (16 - 8 * i)) & 255) / 255.0f;
                v[3] = static_cast<float>(piece) + 0.49f * g_webs.now.sheen;
            }
        }
    }
    if (was != nullptr && was->data.size() >= 4 ? std::memcmp(was->data.data(), v, sizeof v) == 0 : v[3] <= 0) return;
    if (!lean_uniform(kU4f, p.web_loc, 1)) glUniform4f(p.web_loc, v[0], v[1], v[2], v[3]);
    on_uniform(kU4f, p.web_loc, 1, GL_FALSE, v);
    if (v[3] > 0) {
        g_gl_told.webs.fetch_add(1, std::memory_order_relaxed);
        TVR_LOG_LIMITED(6, kInfo, "gl: 1.0.1 the game's own webs in his colour: program %u, kind %d, piece %.2f, #%06x", p.name, static_cast<int>(kind),
                        v[3], g_webs.now.rgb);
    }
}

// Before a live draw of a program that receives the sun's shadows: how its shader reads the map (vr_sun), as the game's
// own uniforms are set (kept, replayed for the right eye, handed to its twin).
void sun_read(Program& p) {
    if (p.sun_soft_loc < 0) {
        if (g_sun_quality > kSunOwn) {
            TVR_LOG_LIMITED(4, kInfo, "gl: 1.0.0 program %u reads a sun's shadow map, not by the city's shader as known: the "
                            "game's own hard edges there", p.name);
        }
        return;
    }
    const auto kept = [&p](GLint loc) -> const UniformRec* {  // (none: never set yet, the GL's zero)
        const auto l = static_cast<size_t>(loc);
        return l < p.uniforms.size() && p.uniforms[l].count > 0 ? &p.uniforms[l] : nullptr;
    };
    const UniformRec* const at = kept(p.sun_loc);
    const std::uint32_t unit = at != nullptr && at->fn == kU1i && !at->data.empty() ? at->data[0] : 0u;
    const GLuint tex = unit < kUnits ? g_state.tex2d[unit] : 0;
    int dots = 0;
    if (const auto it = g_tex_size.find(tex); tex != 0 && it != g_tex_size.end() && it->second.first == it->second.second) {
        dots = it->second.first;
    }
    GLfloat v[4];
    sun_constants(v, dots, g_sun_quality);
    const UniformRec* const was = kept(p.sun_soft_loc);
    if (was != nullptr && was->data.size() >= 4 ? std::memcmp(was->data.data(), v, sizeof v) == 0 : v[2] == 0.0f) return;
    if (!lean_uniform(kU4f, p.sun_soft_loc, 1)) glUniform4f(p.sun_soft_loc, v[0], v[1], v[2], v[3]);
    on_uniform(kU4f, p.sun_soft_loc, 1, GL_FALSE, v);
    static int told_dots = -1, told_quality = -1;
    if (told_dots != dots || told_quality != g_sun_quality) {
        told_dots = dots;
        told_quality = g_sun_quality;
        TVR_LOG_LIMITED(40, kInfo, "gl: 1.0.0 the sun's shadows on the city (option shadow_quality %d): a map of %d x %d dots, %s",
                        g_sun_quality, dots, dots, v[2] > 0.0f ? "smooth edges (nine of its dots weighed)" : "the game's own hard edges");
    }
}

// Before a live draw: the eye's matrix set, the camera looked for. Returns the replay's flags.
std::uint16_t before_draw(GLsizei count) {
    Program* p = g_cur_prog;
    if (p == nullptr) {
        return 0;
    }
    if (g_state.draw_fb == 0) {
        g_result.drew = true;
    }
    if (g_chip.on && g_state.draw_fb == g_chip.ms_fb && !g_chip.due) chip_feedback(*p);  // 0.6.9 (scene_msaa)
    if (p->night_loc >= 0) night_read(*p);  // 1.0.1 (item 72)
    if (p->web_loc >= 0) web_read(*p, count);  // 1.0.1 (item 87)
    if (p->sun_loc >= 0) sun_read(*p);  // 1.0.0 (shad74): the city's edges of the sun's shadows
    quiet_post_effect(*p);
    crop_centre(*p, 0, centre_record(*p));  // 0.6.9 (multiview R3): the god rays' centre in the eye's own frustum
    maybe_capture(*p);
    // (0.6.5: a program taken for the interface's by its names (the engine's plain textured material: WorldViewProjection-
    // Matrix, Position, Color0, TexCoord0) that draws in the scene's own framebuffer through the game's camera is the
    // scene's: the interface is drawn to the screen, flat)
    if (g_mode == Mode::kStereo && (!p->ui || (g_state.draw_fb != 0 && !g_plain_way)) && g_target_screen_like &&
        camera_draw(*p)) {
        if (p->ui && !p->ui_in_scene) {
            p->ui_in_scene = true;
            TVR_LOG_LIMITED(8, kInfo, "gl: program %u, named as the interface's, draws in the scene through the game's "
                            "camera: each eye's own", p->name);
        }
        set_corr(*p, 0, corr_version());
        if (g_follow_r > 0 && p->hide_loc >= 0) follow_head(*p);  // 0.6.8 (the selfie lens's frame)
        // Remember only the texture the camera actually sampled as its sun map.
        if (p->sun_loc >= 0 && size_t(p->sun_loc) < p->uniforms.size()) {
            const auto& u = p->uniforms[p->sun_loc];
            if (u.fn == kU1i && u.count == 1 && !u.data.empty() && u.data[0] < kUnits && g_state.tex2d[u.data[0]]) {
                sun_depth = g_state.tex2d[u.data[0]];
                sun_frame = g_frame;
            }
        }
        if (g_caster_frame == g_frame) {
            for (GLint loc : p->sampler_locs) {
                if (loc < 0 || size_t(loc) >= p->uniforms.size()) continue;
                const UniformRec& u = p->uniforms[loc];
                if (u.fn != kU1i || u.count != 1 || u.data.empty() || u.data[0] >= kUnits) continue;
                GLuint t = g_state.tex2d[u.data[0]];
                if (t && (t == g_caster_color || t == g_caster_depth)) {
                    LOGI("gl: caster texture %u sampled by camera program %u at %d", t, p->name, loc);
                    g_caster_frame = -1;
                    break;
                }
            }
        }
        g_result.corrected_draws++;
        if (!g_corr_cam_valid) g_result.early_draws++;
        g_fb_cam_draws[g_state.draw_fb]++;
        return kFlagCorr;
    }
    if (g_mode == Mode::kStereo && !p->ui && g_target_screen_like) {  // (0.6.4: counted for the eyes' 10 s line)
        g_result.plain_draws++;
        if (g_state.depth_test) {
            g_result.plain_depth_draws++;
            if (!p->plain_told) {  // 0.6.5: which they are, once each (a scene's draw without the eye's matrix shows here)
                p->plain_told = true;
                TVR_LOG_LIMITED(16, kInfo, "gl: program %u draws with the depth test and no eye matrix (framebuffer %u, %zu "
                                "placing matrices, blend %d)", p->name, g_state.draw_fb, p->proj_locs.size(),
                                g_state.blend ? 1 : 0);
            }
        }
    }
    set_corr(*p, -1);
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Replay

void copy_scene_depth(int eye, GLuint fb);

void replay_one(const Cmd& c) {
    const auto u = [&](int i) { return static_cast<GLuint>(c.a[i]); };
    const auto e = [&](int i) { return static_cast<GLenum>(c.a[i]); };
    const auto s = [&](int i) { return static_cast<GLint>(static_cast<std::int64_t>(c.a[i])); };
    const auto f = [&](int i) { return bitsf(c.a[i]); };
    switch (c.op) {
        case kActiveTexture: glActiveTexture(e(0)); break;
        case kBindTexture: glBindTexture(e(0), resolve_texture(u(1), s(2))); break;
        case kBindBuffer: glBindBuffer(e(0), resolve_buffer(u(1), s(2))); break;
        case kBindFramebuffer:
            bind_game_fb(e(0), u(1));
            mv_replay_bound(e(0), u(1));  // 0.6.9 (multiview R2)
            break;
        case kMvStart:
        case kMvStop:
        case kMvUnfold: mv_replay_cmd(c); break;
        case kBindRenderbuffer: glBindRenderbuffer(e(0), u(1)); break;
        case kBlendColor: glBlendColor(f(0), f(1), f(2), f(3)); break;
        case kBlendEquationSep: glBlendEquationSeparate(e(0), e(1)); break;
        case kBlendFuncSep: glBlendFuncSeparate(e(0), e(1), e(2), e(3)); break;
        case kClearColor: glClearColor(f(0), f(1), f(2), f(3)); break;
        case kClearDepth: glClearDepthf(f(0)); break;
        case kClearStencil: glClearStencil(s(0)); break;
        case kColorMask: glColorMask(c.a[0] != 0, c.a[1] != 0, c.a[2] != 0, c.a[3] != 0); break;
        case kCullFace: glCullFace(e(0)); break;
        case kDepthFunc: glDepthFunc(e(0)); break;
        case kDepthMask: glDepthMask(c.a[0] != 0); break;
        case kDepthRange: glDepthRangef(f(0), f(1)); break;
        case kEnable: glEnable(e(0)); break;
        case kDisable: glDisable(e(0)); break;
        case kFrontFace: glFrontFace(e(0)); break;
        case kLineWidth: glLineWidth(f(0)); break;
        case kPolygonOffset: glPolygonOffset(f(0), f(1)); break;
        case kSampleCoverage: glSampleCoverage(f(0), c.a[1] != 0); break;
        case kScissor:
            if (c.a[4] == 0) glScissor(s(0), s(1), s(2), s(3));
            else set_clip((c.a[4] & 2) != 0, {s(0), s(1), s(2), s(3)}, (c.a[4] & 4) != 0, 1);
            g_replay_area = (c.a[4] & 8) != 0;
            break;
        case kViewport: glViewport(s(0), s(1), s(2), s(3)); break;
        case kStencilFuncSep: glStencilFuncSeparate(e(0), e(1), s(2), u(3)); break;
        case kStencilMaskSep: glStencilMaskSeparate(e(0), u(1)); break;
        case kStencilOpSep: glStencilOpSeparate(e(0), e(1), e(2), e(3)); break;
        case kPixelStore: glPixelStorei(e(0), s(1)); break;
        case kUseProgram:
            glUseProgram(u(0));
            g_replay_prog = program_for(u(0), false);
            break;
        case kUniform:
            call_uniform(0, static_cast<int>(c.a[0]), s(1), static_cast<GLsizei>(c.a[2]), c.a[3] != 0, c.p);
            if (g_replay_prog != nullptr && s(1) == g_replay_prog->center_loc && c.a[0] == kU2f && c.p != nullptr) {
                std::memcpy(g_replay_prog->center_replay, c.p, sizeof g_replay_prog->center_replay);  // 0.6.9 (R3)
                g_replay_prog->center_replay_set = true;
                g_replay_prog->center_mapped = false;
            }
            break;
        case kVertexAttrib4: glVertexAttrib4f(u(0), f(1), f(2), f(3), f(4)); break;
        case kAttribPointer:
            glVertexAttribPointer(u(0), s(1), e(2), c.a[3] != 0, static_cast<GLsizei>(c.a[4]),
                                  reinterpret_cast<const void*>(static_cast<std::uintptr_t>(c.a[5])));
            break;
        case kEnableAttrib: glEnableVertexAttribArray(u(0)); break;
        case kDisableAttrib: glDisableVertexAttribArray(u(0)); break;
        case kTexParami: glTexParameteri(e(0), e(1), s(2)); break;
        case kTexParamf: glTexParameterf(e(0), e(1), f(2)); break;
        case kTexParamiv: glTexParameteriv(e(0), e(1), static_cast<const GLint*>(c.p)); break;
        case kTexParamfv: glTexParameterfv(e(0), e(1), static_cast<const GLfloat*>(c.p)); break;
        case kClear:
            if ((c.flags & (kFlagSkip | kFlagMv)) == 0) glClear(static_cast<GLbitfield>(c.a[0]));
            break;
        case kDrawArrays:
        case kDrawElements: {
            if ((c.flags & (kFlagSkip | kFlagMv)) != 0) {  // (0.6.9 kFlagMv: drawn in both eyes' layers already)
                break;
            }
            if (g_replay_prog != nullptr) {
                set_corr(*g_replay_prog, (c.flags & kFlagCorr) != 0 ? 1 : -1, c.n);
                if (g_replay_prog->center_loc >= 0) {  // 0.6.9 (multiview R3): the right eye's own god rays' centre
                    crop_centre(*g_replay_prog, 1, g_replay_prog->center_replay_set ? g_replay_prog->center_replay : nullptr);
                }
            }
            if (c.op == kDrawArrays) {
                glDrawArrays(e(0), s(1), static_cast<GLsizei>(c.a[2]));
            } else {
                glDrawElements(e(0), static_cast<GLsizei>(c.a[1]), e(2),
                               reinterpret_cast<const void*>(static_cast<std::uintptr_t>(c.a[3])));
            }
            break;
        }
        case kCopyTexImage: {
            const auto* g = static_cast<const GLint*>(c.p);
            glCopyTexImage2D(static_cast<GLenum>(g[0]), g[1], static_cast<GLenum>(g[2]), g[3], g[4], g[5], g[6], g[7]);
            break;
        }
        case kCopyTexSubImage: {
            const auto* g = static_cast<const GLint*>(c.p);
            glCopyTexSubImage2D(static_cast<GLenum>(g[0]), g[1], g[2], g[3], g[4], g[5], g[6], g[7]);
            break;
        }
        case kGenerateMipmap: glGenerateMipmap(e(0)); break;
        case kBlit: {
            const auto* g = static_cast<const GLint*>(c.p);
            const bool reads = mv_replay_reads();
            mv_game_blit(g, static_cast<GLbitfield>(g[8]), static_cast<GLenum>(g[9]), reads);
            layers_blitted(1, mv_replay_draw(), reads, static_cast<GLbitfield>(g[8]));  // (0.6.10 collide67)
            break;
        }
        case kSceneDepth: copy_scene_depth(1, u(0)); break;
        case kFbTexture2D: glFramebufferTexture2D(e(0), e(1), e(2), u(3), s(4)); break;
        case kFbRenderbuffer: glFramebufferRenderbuffer(e(0), e(1), e(2), u(3)); break;
        case kFbTexture2DMS:
            if (r_fbtex2dms[c.n] != nullptr) {
                r_fbtex2dms[c.n](e(0), e(1), e(2), u(3), s(4), static_cast<GLsizei>(c.a[5]));
            }
            break;
        case kFbTexture3D:
            if (r_fbtex3d != nullptr) {
                r_fbtex3d(e(0), e(1), e(2), u(3), s(4), s(5));
            }
            break;
        case kInvalidate:
            glInvalidateFramebuffer(e(0), static_cast<GLsizei>(c.a[1]), static_cast<const GLenum*>(c.p));
            break;
        default: break;
    }
}

void restore_attachments() {
    for (GLuint name : g_saved_fbos) {
        auto it = g_fbos.find(name);
        if (it == g_fbos.end()) {
            continue;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, name);
        static const GLenum points[kAttCount] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT, GL_STENCIL_ATTACHMENT};
        for (int k = 0; k < kAttCount; k++) {
            const Attach& a = it->second.saved[k];
            if (a.kind == GL_RENDERBUFFER) {
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, points[k], GL_RENDERBUFFER, a.name);
            } else if (a.kind == GL_TEXTURE && a.is3d && r_fbtex3d != nullptr) {
                r_fbtex3d(GL_FRAMEBUFFER, points[k], a.textarget, a.name, a.level, a.zoffset);
            } else if (a.kind == GL_TEXTURE && a.samples > 0 && (r_fbtex2dms[0] != nullptr || p_chip_fbtex != nullptr)) {
                // (0.6.9: the layer's own, for the scene's anti-aliasing on the chip, where the runtime asked for none)
                (r_fbtex2dms[0] != nullptr ? r_fbtex2dms[0] : p_chip_fbtex)(GL_FRAMEBUFFER, points[k], a.textarget, a.name,
                                                                           a.level, a.samples);
            } else if (a.kind == GL_TEXTURE) {
                glFramebufferTexture2D(GL_FRAMEBUFFER, points[k], a.textarget, a.name, a.level);
            } else {
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, points[k], GL_RENDERBUFFER, 0);
            }
        }
    }
}

void restore_uniforms() {
    static const std::uint32_t zeros[16 * 64] = {};
    for (Program* p : g_touched_programs) {
        if (g_lean) {  // 1.0.1 (perf87): a program no draw of the replay uses keeps its last values: nothing to go back to
            if (p->replay_frame != g_frame) continue;
            lean_flush(*p);
        }
        for (const auto& [loc, r] : p->start_values) {
            call_uniform(p->name, r.fn, loc, r.count, r.transpose, r.data.data());
            if (loc == p->center_loc) {  // 0.6.9 (R3): the game's own centre the replay starts from
                p->center_mapped = false;
                if (r.fn == kU2f && r.data.size() >= 2) {
                    std::memcpy(p->center_replay, r.data.data(), sizeof p->center_replay);
                    p->center_replay_set = true;
                }
            }
        }
        for (GLint loc : p->unset_locs) {
            const auto l = static_cast<size_t>(loc);
            if (l < p->uniforms.size()) {
                const UniformRec& r = p->uniforms[l];
                const GLsizei n = std::min<GLsizei>(r.count, 64);
                call_uniform(p->name, r.fn, loc, n, GL_FALSE, zeros);
            }
        }
    }
}

void delete_deferred() {
    if (!g_del_buffers.empty()) {
        glDeleteBuffers(static_cast<GLsizei>(g_del_buffers.size()), g_del_buffers.data());
        g_del_buffers.clear();
    }
    if (!g_del_textures.empty()) {
        glDeleteTextures(static_cast<GLsizei>(g_del_textures.size()), g_del_textures.data());
        g_del_textures.clear();
    }
    if (!g_del_fbos.empty()) {
        glDeleteFramebuffers(static_cast<GLsizei>(g_del_fbos.size()), g_del_fbos.data());
        g_del_fbos.clear();
    }
    if (!g_del_rbs.empty()) {
        glDeleteRenderbuffers(static_cast<GLsizei>(g_del_rbs.size()), g_del_rbs.data());
        g_del_rbs.clear();
    }
    for (GLuint p : g_del_programs) {
        glDeleteProgram(p);
    }
    g_del_programs.clear();
}

// ---------------------------------------------------------------------------------------------------------------
// Shaders

// The position of `main` in "void main(" outside comments; npos: none.
size_t find_main(const std::string& s, size_t from = 0) {
    size_t i = from;
    const size_t n = s.size();
    std::string prev;  // the last word
    while (i < n) {
        const char ch = s[i];
        if (ch == '/' && i + 1 < n && s[i + 1] == '/') {
            while (i < n && s[i] != '\n') i++;
            continue;
        }
        if (ch == '/' && i + 1 < n && s[i + 1] == '*') {
            const size_t end = s.find("*/", i + 2);
            i = end == std::string::npos ? n : end + 2;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(ch)) || ch == '_') {
            size_t j = i;
            while (j < n && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '_')) j++;
            const std::string word = s.substr(i, j - i);
            if (word == "main" && prev == "void") {
                size_t k = j;
                while (k < n && std::isspace(static_cast<unsigned char>(s[k]))) k++;
                if (k < n && s[k] == '(') {
                    return i;
                }
            }
            prev = word;
            i = j;
            continue;
        }
        if (!std::isspace(static_cast<unsigned char>(ch))) {
            prev.clear();
        }
        i++;
    }
    return std::string::npos;
}

// 1.0.1 (item 73): vr/people_bites.h `moved`, line for line, for the four shaders that skin by `locP`: a bitten body's palette carries its
// pieces in the matrices' last rows (bites::mark); everybody else's says 1 there and nothing is changed.
std::atomic<int> g_bite_programs{0};
const char* const kBitesVs =
    "#ifdef VR_SKIN\n"
    "highp vec4 vr_row(int k)\n"
    "{\n"
    "    highp mat4 m = BoneMatrices[k];\n"
    "    return vec4(m[0].w, m[1].w, m[2].w, m[3].w);\n"
    "}\n"
    "highp vec3 vr_bitten(highp vec3 p, highp vec4 h)\n"
    "{\n"
    "    highp vec3 q = p - h.xyz;\n"
    "    vr_red = 0.0;\n"
    "    for (int i = 0; i < 5; i++) {\n"
    "        if (float(i) + 100.5 > h.w) break;\n"
    "        highp vec4 a = vr_row(1 + i * 3);\n"
    "        highp vec3 to = vr_row(3 + i * 3).xyz;\n"
    "        if (a.w < 0.0) {\n"
    "            highp vec3 o = q - a.xyz;\n"
    "            highp float c = dot(o, o) - a.w * a.w;\n"
    "            if (c < 0.0) {\n"
    "                highp float s = dot(o, to);\n"
    "                q += to * ((sqrt(s * s - c) - s) * 0.92);\n"
    "                vr_red = 1.0;\n"
    "            }\n"
    "        } else {\n"
    "            highp vec3 ab = vr_row(2 + i * 3).xyz - a.xyz;\n"
    "            highp float t = clamp(dot(q - a.xyz, ab) / max(dot(ab, ab), 0.0001), 0.0, 1.0);\n"
    "            highp vec3 off = q - a.xyz - ab * t;\n"
    "            if (dot(q - a.xyz, ab) > 0.0 && dot(off, off) < a.w * a.w) {\n"
    "                q = to;\n"
    "                vr_red = 1.0;\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    return q + h.xyz;\n"
    "}\n"
    "#endif\n";

// Every `void main(` renamed vr_main_: some of the game's shaders define one in each branch of an #if (colored_vp,
// GL_GenericLighting_VS/FS), and the branch that is compiled must lose its main too. False when there is none.
bool rename_mains(std::string& s) {
    bool any = false;
    size_t from = 0;
    for (;;) {
        const size_t at = find_main(s, from);
        if (at == std::string::npos) break;
        s.replace(at, 4, "vr_main_");
        from = at + 8;
        any = true;
    }
    return any;
}

// 0.6.8: GLSL ES 1.00 (every one of the game's 112 shaders: none names a #version): `varying` is its word.
bool es1_source(const std::string& s) { return s.find("#version 3") == std::string::npos; }
// 0.6.8: a vertex shader that hands on the game's clip x, y, w for the cut of his head at the eyes (gl/head_cut.h): the
// game's that skin by `locP` (character_vp, silhouette_pass_vp: the two the character_* and refl_fake_ssr_* effects draw
// character_fp / silhouette_pass_fp with; colored_vp, reflection_vp).
bool cut_source(const std::string& s) { return es1_source(s) && s.find("locP") != std::string::npos; }

std::string inject(const std::string& src) {
    if (src.find("gl_Position") == std::string::npos || src.find("vr_eye_corr") != std::string::npos) {
        return src;
    }
    std::string out = src;
    if (!rename_mains(out)) {
        return src;
    }
    // 0.6.5: the reflective material (reflection_vp.glsl: chd/refl_fake_ssr_*.bdae), which the lenses of his masks are
    // drawn with: skinned by the game on the CPU, so skin_ik never sees them. vr_hide: in first person nothing of it
    // within that far of his head joint is drawn for the eyes (the lenses floated before them in 0.6.2 to 0.6.4).
    const bool lens = src.find("vFakeSamplePoint") != std::string::npos && src.find("mat4 world;") != std::string::npos &&
                      src.find("vec3 position") != std::string::npos;
    // 0.6.8 (gl/head_cut.h): the characters' vertex shaders (character_vp, silhouette_pass_vp and the two others of the
    // game's that skin by `locP`: colored_vp, reflection_vp) hand on the game's clip x, y, w for the cut of his head at the
    // eyes in character_fp / silhouette_pass_fp. (A program whose fragment shader asks for it and whose vertex shader has
    // none fails to link: h_glLinkProgram links it again with the game's own fragment shader.)
    const bool cut = cut_source(src);
    // 0.6.11 (body68): his marks (gl/skin_ik.h TVR_SKIN_MARKS: his palette's unused last row; everyone else's 0) handed on
    // as vr_sk by these shaders where they skin on the GPU (VR_SKIN only inside the game's own #if round its palette)
    if (cut) {
        const std::string skin = "attribute MEDIUMP vec4 SkinIndices;";
        const size_t at = out.find(skin);
        if (at != std::string::npos) out.insert(at + skin.size(), "\n#define VR_SKIN 1\n");
    }
    out += "\nuniform highp mat4 vr_eye_corr;\n";
    if (lens) out += "uniform highp vec4 vr_hide;\nuniform highp vec4 vr_keep;\n";  // (0.6.9 vr_keep: selfie_live)
    // (0.6.10 body64: a vec4, its w its eye's matrix's [2][0], whose sign tells the eye: gl/head_cut.h near_fade_shown)
    if (cut) out += "varying highp vec4 vr_cp;\n";
    // 1.0.1 (item 73) a bitten body's skin moved (and how red it is, for the fragment shader)
    const bool bite = cut && src.find("HIGHP vec3 locP;") != std::string::npos;
    const char* const by = src.find("viewprojection*vec4(locP") != std::string::npos ? "viewprojection" : "wvp";
    if (cut) out += "varying highp float vr_red;\n";
    if (bite) out += kBitesVs, g_bite_programs.fetch_add(1, std::memory_order_relaxed);
    if (cut) {
        out += "varying highp vec3 vr_sk;\n"
               "#ifdef VR_SKIN\n"
               "highp vec3 vr_mark(highp float vr_i)\n"
               "{\n"
               "    highp mat4 vr_b = BoneMatrices[int(vr_i)];\n"
               "    return vec3(vr_b[0].w, vr_b[1].w, fract(vr_b[2].w));\n"
               "}\n"
               "#endif\n";
    }
    out +=
        "void main()\n"
        "{\n"
        "    vr_main_();\n";
    if (cut) out += "    vr_red = 0.0;\n";
    if (bite) {
        out += "#ifdef VR_SKIN\n"
               "    highp vec4 vr_h = vr_row(0);\n"
               "    if (vr_h.w > 1.5) gl_Position += ";
        out += by;
        out += " * vec4(vr_bitten(locP, vr_h) - locP, 0.0);\n"
               "#endif\n";
    }
    out +=
        "    highp vec4 vr_p = gl_Position;\n"
        "    highp vec4 vr_q = vr_eye_corr * vr_p;\n"
        "    if (vr_p.w > 0.0 && vr_p.z >= vr_p.w * 0.9999) vr_q.z = vr_q.w * (vr_p.z / vr_p.w);\n"
        "    gl_Position = vr_q;\n";
    if (cut) out += "    vr_cp = vec4(vr_p.xyw, vr_eye_corr[2][0]);\n";
    if (cut) {
        out += "#ifdef VR_SKIN\n"
               "    highp vec4 vr_w = SkinWeights * WeightMask;\n"
               "    vr_sk = vr_w.x * vr_mark(SkinIndices.x) + vr_w.y * vr_mark(SkinIndices.y) + vr_w.z * vr_mark(SkinIndices.z) +\n"
               "            vr_w.w * vr_mark(SkinIndices.w);\n";
        if (bite) out += "    if (vr_h.w > 1.5) vr_sk = vec3(0.0);\n";
        out += "#else\n"
               "    vr_sk = vec3(0.0);\n"
               "#endif\n";
    }
    if (lens) {
        out +=
            "#ifndef Shader_Android_GPUSkinning\n"
            "#define Shader_Android_GPUSkinning 0\n"
            "#endif\n"
            "#if Shader_Android_GPUSkinning\n"
            "    highp vec3 vr_at = locP;\n"
            "#else\n"
            "    highp vec3 vr_at = position.xyz;\n"
            "#endif\n"
            "    if (vr_hide.w > 0.0 && distance((world * vec4(vr_at, 1.0)).xyz, vr_hide.xyz) < vr_hide.w)\n"
            "        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);\n"
            // 0.6.8 (set_head_follow, a frame with no eye's matrix: the selfie lens's): vr_eye_corr is his head's move;
            // only what is within -w of his head joint is moved, the rest drawn as the game has it
            "    if (vr_hide.w < 0.0 && distance((world * vec4(vr_at, 1.0)).xyz, vr_hide.xyz) >= -vr_hide.w)\n"
            "        gl_Position = vr_p;\n"
            // 0.6.9 (selfie_live: the selfie lens's own picture, after the eyes'): only what is within w of his head joint
            // is drawn (moved with his head by vr_eye_corr), the rest left out. Zero (always, but there): nothing.
            "    if (vr_keep.w > 0.0 && distance((world * vec4(vr_at, 1.0)).xyz, vr_keep.xyz) >= vr_keep.w)\n"
            "        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);\n";
    }
    out += "}\n";
    return out;
}

// A fragment shader: 0.6.8, what lies within the ball round his head joint is left out whole (gl/head_cut.h: vr_cut, all
// zero when off; vr_cp the game's clip x, y, w from the vertex shader). 0.6.7 and before: a 4x4 ordered dither of all that
// was nearer the eyes than a window depth: his hands' "film grain". The game's own work runs after.
std::string inject_fragment(const std::string& src) {
    if (src.find("vr_cut") != std::string::npos || src.find("gl_FragDepth") != std::string::npos || !es1_source(src)) {
        return src;
    }
    // Only the characters' shaders get it: character_fp (every suit's effect, effects.pak character*.bdae, whose
    // uniforms alone are named Char*) and their outline pass silhouette_pass_fp (SilhouetteColor). A discard in a
    // shader costs the GPU its early depth test, so the city's and the interface's shaders are left as they are.
    if (src.find("CharDiffuseColor") == std::string::npos && src.find("SilhouetteColor") == std::string::npos) {
        return src;
    }
    std::string out = src;
    if (!rename_mains(out)) {
        return src;
    }
    // Every declaration carries its precision: the game's fragment shaders qualify each of theirs (LOWP/MEDIUMP/HIGHP
    // macros) and set no default float precision, without which an unqualified float does not compile in GLSL ES 1.00.
    out +=
        "\n"
        "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
        "#define VR_P highp\n"
        "#else\n"
        "#define VR_P mediump\n"
        "#endif\n"
        "varying VR_P vec4 vr_cp;\n"
        "varying VR_P vec3 vr_sk;\n"
        "varying VR_P float vr_red;\n"
        "uniform VR_P mat4 vr_cut;\n"
        "uniform VR_P mat4 vr_low;\n"
        "uniform VR_P mat4 vr_low2;\n"
        "VR_P float vr_seg(VR_P vec3 p, VR_P vec3 a, VR_P vec3 b)\n"
        "{\n"
        "    VR_P vec3 ab = b - a;\n"
        "    VR_P float t = clamp(dot(p - a, ab) / max(dot(ab, ab), 0.0001), 0.0, 1.0);\n"
        "    return length(p - a - ab * t);\n"
        "}\n"
        // 0.6.11 (body68): the least distance between two segments (gl/head_cut.h seg_seg, line for line)
        "VR_P float vr_segs(VR_P vec3 p, VR_P vec3 q, VR_P vec3 a, VR_P vec3 b)\n"
        "{\n"
        "    VR_P vec3 d1 = q - p;\n"
        "    VR_P vec3 d2 = b - a;\n"
        "    VR_P vec3 r = p - a;\n"
        "    VR_P float aa = max(dot(d1, d1), 0.0001);\n"
        "    VR_P float e = max(dot(d2, d2), 0.0001);\n"
        "    VR_P float bb = dot(d1, d2);\n"
        "    VR_P float c = dot(d1, r);\n"
        "    VR_P float f = dot(d2, r);\n"
        "    VR_P float s = clamp((bb * f - c * e) / max(aa * e - bb * bb, 0.0001), 0.0, 1.0);\n"
        "    VR_P float t = clamp((bb * s + f) / e, 0.0, 1.0);\n"
        "    s = clamp((bb * t - c) / aa, 0.0, 1.0);\n"
        "    return length(r + d1 * s - d2 * t);\n"
        "}\n"
        "void main()\n"
        "{\n"
        "    VR_P vec4 vr_d = vr_cut * vec4(vr_cp.xyz, 1.0);\n"
        // 1.0.1 (item 79): the camouflage: his marks below 0: that share of him is not drawn (the same 4x4 ordered dither)
        "    if (vr_sk.y < -0.01) {\n"
        "        VR_P vec2 vr_vo = mod(floor(gl_FragCoord.xy), 4.0);\n"
        "        VR_P vec2 vr_vl = mod(vr_vo, 2.0);\n"
        "        VR_P vec2 vr_vh = floor(vr_vo * 0.5);\n"
        "        if (1.0 + vr_sk.y < (4.0 * mod(3.0 * vr_vl.y + 2.0 * vr_vl.x, 4.0) + mod(3.0 * vr_vh.y + 2.0 * vr_vh.x, 4.0) + 0.5) / 16.0) "
        "discard;\n"
        "    }\n"
        // 0.6.10 (body64, option near_fade; gl/head_cut.h near_fade_shown, line for line): the near-eye fade, the Jak and
        // Daxter port's: his head cut's soft edge, each eye's own distance, the near plane's edge, his legs' fade, one 4x4
        // ordered dither
        "    if (vr_cut[1].w > 0.0) {\n"
        "        VR_P float vr_r = length(vr_d.xyz);\n"
        "        VR_P float vr_R = sqrt(max(vr_cut[3].w, 0.0));\n"
        "        VR_P float vr_show = clamp((vr_r - vr_R) / max(0.3 * vr_R, 0.001), 0.0, 1.0);\n"
        "        VR_P vec3 vr_e = vr_d.xyz - vr_low2[3].xyz - vec3(sign(vr_cp.w) * vr_cut[2].w, 0.0, 0.0);\n"
        // 0.6.11 (body68; gl/head_cut.h near_fade_shown): his trunk's and legs' own fade reach (vr_sk.x their share of
        // the skin), a part the option body_parts hides (vr_sk.y), what lies behind his trunk's core from this eye;
        // 1.0.0 his arms by rings (vr_sk.z: gl/head_cut.h ring_shown)
        "        VR_P float vr_wide = vr_low2[2].w > 0.0 ? vr_sk.x : 0.0;\n"
        "        VR_P float vr_gone = vr_cut[0].w + (max(vr_cut[0].w, 0.5 * vr_low2[2].w) - vr_cut[0].w) * vr_wide;\n"
        "        VR_P float vr_full = vr_cut[1].w + (vr_low2[2].w - vr_cut[1].w) * vr_wide;\n"
        "        VR_P float vr_near = clamp((length(vr_e) - vr_gone) / max(vr_full - vr_gone, 0.001), 0.0, 1.0);\n"
        "        if (vr_sk.z > 0.01) vr_near = min(1.0 + (vr_near - 1.0) * clamp(2.0 * vr_sk.x, 0.0, 1.0), clamp((vr_sk.z - 0.02) / 0.24 - "
        "1.0, 0.0, 1.0));\n"
        "        vr_show *= vr_near * "
        "clamp((0.65 - vr_sk.y) / 0.3, 0.0, 1.0);\n"
        "        if (vr_sk.x > 0.0 && vr_low2[1].w > 0.0) {\n"
        "            VR_P float vr_k = clamp((vr_segs(vr_d.xyz - vr_e, vr_d.xyz, vec3(vr_low[0].w, vr_low[1].w, vr_low[2].w), "
        "0.5 * (vr_low[0].xyz + vr_low2[0].xyz)) / vr_low2[1].w - 1.0) / 0.5, 0.0, 1.0);\n"
        "            vr_show *= 1.0 + (vr_k - 1.0) * vr_sk.x;\n"
        "        }\n"
        "        vr_show *= clamp((vr_cp.z - vr_low2[0].w) / max(vr_cut[0].w - vr_low2[0].w, 0.001), 0.0, 1.0);\n"
        "        if (vr_low[3].w > 0.0 && vr_r < vr_low[3].y) {\n"
        "            VR_P float vr_g = min(min(vr_seg(vr_d.xyz, vr_low[0].xyz, vr_low[1].xyz), vr_seg(vr_d.xyz, vr_low[1].xyz, "
        "vr_low[2].xyz)), min(vr_seg(vr_d.xyz, vr_low2[0].xyz, vr_low2[1].xyz), vr_seg(vr_d.xyz, vr_low2[1].xyz, vr_low2[2].xyz)));\n"
        "            if (vr_g < vr_low[3].z) {\n"
        "                VR_P float vr_t = clamp((vr_r - vr_low[3].x) / max(vr_low[3].y - vr_low[3].x, 0.001), 0.0, 1.0);\n"
        "                vr_show *= min(vr_t * vr_t * (3.0 - 2.0 * vr_t), 1.0 - vr_low2[3].w);\n"
        "            }\n"
        "        }\n"
        "        if (vr_show < 1.0) {\n"
        "            VR_P vec2 vr_o = mod(floor(gl_FragCoord.xy), 4.0);\n"
        "            VR_P vec2 vr_l = mod(vr_o, 2.0);\n"
        "            VR_P vec2 vr_h = floor(vr_o * 0.5);\n"
        "            if (vr_show < (4.0 * mod(3.0 * vr_l.y + 2.0 * vr_l.x, 4.0) + mod(3.0 * vr_h.y + 2.0 * vr_h.x, 4.0) + 0.5) / "
        "16.0) discard;\n"
        "        }\n"
        "    } else {\n"
        // 0.6.11 (body68): a part the option body_parts hides, with the near fade off: gone past half its share
        // (gl/head_cut.h parts_drawn_hard)
        "    if (vr_sk.y > 0.5) discard;\n"
        "    if (dot(vr_d.xyz, vr_d.xyz) < vr_cut[3].w || abs(vr_cp.z) < vr_cut[2].w) discard;\n"
        // 0.6.9 his legs near the eyes: kept by `keep` against a fine noise of the dot's place (gl/head_cut.h
        // low_fade_keep, line for line; all zero: nothing)
        "    if (vr_low[3].w > 0.0) {\n"
        "        VR_P float vr_r = length(vr_d.xyz);\n"
        "        if (vr_r < vr_low[3].y) {\n"
        "            VR_P float vr_g = min(min(vr_seg(vr_d.xyz, vr_low[0].xyz, vr_low[1].xyz), vr_seg(vr_d.xyz, vr_low[1].xyz, "
        "vr_low[2].xyz)), min(vr_seg(vr_d.xyz, vr_low2[0].xyz, vr_low2[1].xyz), vr_seg(vr_d.xyz, vr_low2[1].xyz, vr_low2[2].xyz)));\n"
        "            if (vr_g < vr_low[3].z) {\n"
        "                VR_P float vr_t = clamp((vr_r - vr_low[3].x) / max(vr_low[3].y - vr_low[3].x, 0.001), 0.0, 1.0);\n"
        "                VR_P float vr_a = 0.06711056 * gl_FragCoord.x + 0.00583715 * gl_FragCoord.y;\n"
        "                if (vr_t * vr_t * (3.0 - 2.0 * vr_t) < fract(52.9829189 * fract(vr_a))) discard;\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    }\n"
        "    vr_main_();\n"
        // 1.0.1 (item 73): the stump of a bitten body: dark red, by its own light
        "    if (vr_red > 0.004) gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(0.42, 0.012, 0.02) * (0.4 + 0.6 * dot(gl_FragColor.rgb, "
        "vec3(0.334))), clamp(vr_red * 1.6, 0.0, 1.0));\n"
        // 1.0.1 (item 79): the comic look: five tones with narrow edges, the darkest near ink, the colours a little fuller
        "    if (vr_sk.y > 0.12 && vr_sk.y < 0.30) {\n"
        "        VR_P float vr_cl = clamp(dot(gl_FragColor.rgb, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);\n"
        "        VR_P float vr_cs = 5.0 * sqrt(vr_cl);\n"
        "        VR_P float vr_cq = 0.2 * (floor(vr_cs) + smoothstep(0.35, 0.65, fract(vr_cs)));\n"
        "        vr_cq = max(vr_cq * vr_cq, 0.4 * vr_cl);\n"
        "        gl_FragColor.rgb = clamp(mix(vec3(vr_cq), gl_FragColor.rgb * (vr_cq / max(vr_cl, 0.004)), 1.25), 0.0, 1.0);\n"
        "    }\n"
        "}\n";
    return out;
}

void classify(GLuint name) {
    Program* p = program_for(name, true);
    GLint linked = 0;
    glGetProgramiv(name, GL_LINK_STATUS, &linked);
    std::lock_guard<std::mutex> lock(g_programs_mutex);
    p->linked = linked != 0;
    p->ro = RosterLocations{};  // 1.0.1 (item 62)
    p->ui = false;
    p->corr_loc = -1;
    p->fade_loc = -1;
    p->fade_state = -2;
    p->outline_cpu = false;
    p->low_loc = -1;
    p->low2_loc = -1;
    p->low_state = -2;
    p->hide_loc = -1;
    p->hide_state = -2;
    p->keep_loc = p->world_loc = p->wvp_loc = -1;  // 0.6.9 (selfie_live; world/wvp: warp_objects too)
    p->lens_pos_attr = -1;  // 0.6.11
    p->vp_loc = -1;
    p->sun_loc = p->sun_soft_loc = -1;
    p->night_loc = p->paint_loc = -1;
    p->web_loc = p->tint_loc = p->glow_loc = -1;
    p->caster_layout = false;
    p->bones_loc = -1;
    p->bones_size = 0;
    p->mask_loc = -1;
    p->pos_attr = p->slot_attr = p->weight_attr = -1;
    p->ui_pos = p->ui_mvp = -1;
    p->post_kind = kPostNone;
    p->post_loc = -1;
    p->obj_kind = kObjNone;  // 0.6.9 (warp_objects)
    p->obj_pos_attr = -1;
    p->center_loc = -1;
    p->center_mapped = p->center_replay_set = false;
    p->proj_locs.clear();
    p->uniforms.clear();
    p->waiting.clear();  // 1.0.1 (perf87)
    p->saved_frame.clear();
    p->array_of.clear();
    p->sampler_locs.clear();
    p->day.clear();
    p->corr_state = -2;
    mv_forget_twin(*p);  // 0.6.9 (multiview R2): linked again: its twin made again when needed
    if (!p->linked) {
        return;
    }
    GLint count = 0;
    glGetProgramiv(name, GL_ACTIVE_UNIFORMS, &count);
    bool wvp_matrix = false, world = false, additive = false;
    bool silhouette = false, bones_named = false;  // 0.6.9 (outline_cpu)
    std::string names;
    // the post effects' marks (PostKind)
    bool prev_vp = false, cur_vp_inv = false, previous_scene = false;
    GLint strength_loc = -1, radial_center = -1, radial_strength = -1, twist_loc = -1;
    for (GLint i = 0; i < count; i++) {
        char buf[128];
        GLsizei len = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(name, static_cast<GLuint>(i), sizeof buf, &len, &size, &type, buf);
        std::string n(buf, static_cast<size_t>(std::max(len, 0)));
        const size_t br = n.find('[');
        if (br != std::string::npos) {
            n.resize(br);
        }
        const GLint loc = glGetUniformLocation(name, n.c_str());
        if (n == "vr_eye_corr") {
            p->corr_loc = loc;
            continue;
        }
        if (n == "vr_cut") {
            p->fade_loc = loc;
            continue;
        }
        if (n == "vr_low" || n == "vr_low2") {  // 0.6.9
            (n == "vr_low" ? p->low_loc : p->low2_loc) = loc;
            continue;
        }
        if (n == "vr_hide") {
            p->hide_loc = loc;
            continue;
        }
        if (n == "vr_keep") {  // 0.6.9 (selfie_live)
            p->keep_loc = loc;
            continue;
        }
        // 0.6.9 the matrices that place a thing in the world (selfie_live: lens_placed; warp_objects: capture_object)
        if ((n == "world" || n == "World") && type == GL_FLOAT_MAT4 && size == 1) p->world_loc = loc;
        if (n == "wvp" && type == GL_FLOAT_MAT4 && size == 1) p->wvp_loc = loc;
        if (size > 1 && loc >= 0) {
            // (an array's elements are numbered on from its first: so they are on every driver seen; checked)
            const std::string last = n + "[" + std::to_string(size - 1) + "]";
            if (glGetUniformLocation(name, last.c_str()) == loc + size - 1) {
                if (p->array_of.size() < static_cast<size_t>(loc + size)) p->array_of.resize(static_cast<size_t>(loc + size), {0, 0});
                for (GLint k = 0; k < size; k++) p->array_of[static_cast<size_t>(loc + k)] = {loc, size};
            }
        }
        if (type == GL_SAMPLER_2D && loc >= 0) p->sampler_locs.push_back(loc);  // 0.6.9 (scene_msaa)
        if ((type == GL_FLOAT_VEC3 || type == GL_FLOAT_VEC4) && size == 1 && loc >= 0) {  // 1.0.1 (item 72)
            const int kind = day::kind_of(n.c_str());
            if (kind >= 0) p->day.push_back({loc, kind, false, {0, 0, 0, 0}});
        }
        if ((type == GL_SAMPLER_2D || type == GL_SAMPLER_CUBE || type == GL_SAMPLER_3D || type == GL_SAMPLER_2D_SHADOW ||
             type == GL_SAMPLER_2D_ARRAY || type == GL_SAMPLER_CUBE_SHADOW || type == GL_SAMPLER_2D_ARRAY_SHADOW) &&
            loc >= 0) {
            p->mv_samplers.emplace_back(loc, type);  // 0.6.9 (multiview R2)
        }
        if ((type == GL_SAMPLER_2D || type == GL_SAMPLER_2D_SHADOW) &&
            (n == "ShadowMap" || n == "CascadedShadowMap" || n == "global_ShadowMapSampler")) p->sun_loc = loc;
        if (n == "vr_night" && type == GL_FLOAT_VEC4) p->night_loc = loc;  // 1.0.1 (item 72)
        if (n == "DiffuseMapSampler" && type == GL_SAMPLER_2D) p->paint_loc = loc;
        if (n == "vr_web" && type == GL_FLOAT_VEC4) p->web_loc = loc;  // 1.0.1 (item 87)
        if (n == "Color" && type == GL_FLOAT_VEC3) p->tint_loc = loc;
        if (n == "ColorIntensity" && type == GL_FLOAT) p->glow_loc = loc;
        if (n == "vr_sun" && type == GL_FLOAT_VEC4) p->sun_soft_loc = loc;  // 1.0.0 (shad74)
        if (n == "SilhouetteColor") silhouette = true;  // 0.6.9
        if (n == "BoneMatrices") bones_named = true;
        if (n == "BoneMatrices" && type == GL_FLOAT_MAT4) {
            p->bones_loc = loc;
            p->bones_size = size;
        }
        if (n == "WeightMask") {
            p->mask_loc = loc;
        }
        if (g_programs_logged < 400) {
            names += n;
            names += ' ';
        }
        if (n == "AdditiveColor" || n == "global_UIColorCorrectMat") {
            additive = true;
        }
        if (n == "WorldViewProjectionMatrix") {
            wvp_matrix = true;
            if (type == GL_FLOAT_MAT4 && size == 1) p->ui_mvp = loc;
        }
        if (n == "World" || n == "world" || n == "WorldMatrix") {
            world = true;
        }
        if (n == "PrevViewProj") prev_vp = true;
        if (n == "CurViewProjInv") cur_vp_inv = true;
        if (n == "PreviousSceneSampler") previous_scene = true;
        if (n == "Strength" && type == GL_FLOAT && size == 1) strength_loc = loc;
        if (n == "center" && type == GL_FLOAT_VEC2) radial_center = loc;
        if (n == "strength" && type == GL_FLOAT_VEC2 && size == 1) radial_strength = loc;
        if (n == "TwistIntensity" && type == GL_FLOAT && size == 1) twist_loc = loc;
        if (type == GL_FLOAT_MAT4 && loc >= 0) {
            std::string lower = n;
            for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            const bool inverse = lower.back() == 'i' || lower.find("inv") != std::string::npos ||
                                 (lower.size() > 2 && lower.compare(lower.size() - 2, 2, "it") == 0);
            // 0.6.2: "prev" too: a past frame's matrix never places this draw's vertices. The motion blur pass's
            // PrevViewProj (a perspective) made its full-screen quad a camera draw: in 3D the eye correction moved and
            // scaled the whole picture, each eye its own way, for as long as the blur was on.
            const bool other = lower.find("light") != std::string::npos || lower.find("shadow") != std::string::npos ||
                               lower.find("bone") != std::string::npos || lower.find("prev") != std::string::npos;
            if (!inverse && !other &&
                (lower.find("proj") != std::string::npos || lower == "wvp" || lower == "mvp")) {
                p->proj_locs.push_back(loc);
            }
            if (lower == "viewprojection" || lower == "viewprojectionmatrix") {
                p->vp_loc = loc;
            }
        }
    }
    GLint attribs = 0;
    glGetProgramiv(name, GL_ACTIVE_ATTRIBUTES, &attribs);
    int ui_attribs = 0;
    GLint place_attr = -1;  // where its vertices are (Position, position, Vertex, ...)
    for (GLint i = 0; i < attribs; i++) {
        char buf[64];
        GLsizei len = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveAttrib(name, static_cast<GLuint>(i), sizeof buf, &len, &size, &type, buf);
        const std::string n(buf, static_cast<size_t>(std::max(len, 0)));
        if (n == "Position" || n == "Color0" || n == "TexCoord0") {
            ui_attribs++;
        }
        std::string lower = n;
        for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (lower.find("pos") != std::string::npos || lower.find("vert") != std::string::npos) {
            place_attr = glGetAttribLocation(name, n.c_str());
        }
    }
    p->ui = additive || (ui_attribs == 3 && wvp_matrix && !world);
    if (p->ui) {
        p->ui_pos = place_attr;
        if (p->ui_pos < 0 || p->ui_mvp < 0) {
            TVR_LOG_LIMITED(3, kWarn, "gl: interface program %u: its sheets over the whole screen cannot be told (position %d, "
                            "matrix %d)", name, p->ui_pos, p->ui_mvp);
        }
    }
    if (prev_vp && cur_vp_inv && strength_loc >= 0) {
        p->post_kind = kPostMotionBlur;
        p->post_loc = strength_loc;
    } else if (radial_center >= 0 && radial_strength >= 0) {
        p->post_kind = kPostRadialBlur;
        p->post_loc = radial_strength;
        p->center_loc = radial_center;  // 0.6.9 (multiview R3: crop_centre)
    } else if (twist_loc >= 0) {
        p->post_kind = previous_scene ? kPostTwistTranslate : kPostTwist;
        p->post_loc = twist_loc;
    }
    if (p->post_kind != kPostNone) {
        LOGI("gl: program %u is the game's %s pass (uniform %d): in 3D it draws as an exact copy", name,
             kPostName[p->post_kind], p->post_loc);
    }
    // 0.6.9: the outline of a material the game skins itself (his mask's lenses): the lens ball, not the head cut
    p->outline_cpu = silhouette && !bones_named && p->fade_loc >= 0;
    // 0.6.11 (lens_left_out): where his mask's lens draws (and their outline's) read their vertices' place
    if (p->hide_loc >= 0 || p->outline_cpu) {
        p->lens_pos_attr = glGetAttribLocation(name, "position");
        if (p->lens_pos_attr >= kAttribs) p->lens_pos_attr = -1;
    }
    p->caster_layout = attribs == 3 && p->wvp_loc >= 0 && p->mask_loc >= 0 && p->mv_samplers.empty();
    if (p->bones_loc >= 0) {
        p->pos_attr = glGetAttribLocation(name, "position");
        p->slot_attr = glGetAttribLocation(name, "SkinIndices");
        p->weight_attr = glGetAttribLocation(name, "SkinWeights");
        if (p->pos_attr < 0 || p->slot_attr < 0 || p->weight_attr < 0 || p->pos_attr >= kAttribs ||
            p->slot_attr >= kAttribs || p->weight_attr >= kAttribs) {
            p->bones_loc = -1;  // its vertices could not be read: no arms on it
        }
    }
    // 0.6.9 (warp_objects): a program whose draws place a thing the motion can place again from the same matrices (an
    // outline is pushed out along its normals, the interface and the post passes are no things: never)
    if (!silhouette && !p->ui && p->post_kind == kPostNone) {
        if (p->bones_loc >= 0 && p->vp_loc >= 0) {
            p->obj_kind = kObjSkinned;
            p->obj_pos_attr = p->pos_attr;
        } else if (!bones_named && p->world_loc >= 0 && (p->vp_loc >= 0 || p->wvp_loc >= 0)) {
            const GLint at = glGetAttribLocation(name, "position");
            if (at >= 0 && at < kAttribs) {
                p->obj_pos_attr = at;
                p->obj_kind = p->vp_loc >= 0 ? kObjRigidVp : kObjRigidWvp;
            }
        }
    }
    if (p->corr_loc >= 0) {
        const Mat4 id = Mat4::identity();
        set_matrix(name, p->corr_loc, id.m);
        p->corr_state = -1;
    }
    if (g_programs_logged < 400) {
        g_programs_logged++;
        LOGI("gl: program %u%s%s, corr %d, %zu placing, vp %d: %s", name, p->ui ? " (interface)" : "",
             p->corr_loc < 0 ? " (no vertex matrix)" : "", p->corr_loc, p->proj_locs.size(), p->vp_loc, names.c_str());
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Spider-Man's arms (skin_ik.h): a skinned draw's vertices read back once, its palette changed for the draw

struct SkinDraw {
    const Program* p = nullptr;
    GLsizei count = 0;
    GLenum type = GL_UNSIGNED_SHORT;
    const void* indices = nullptr;
};

float half_to_float(std::uint16_t h) {
    const std::uint32_t sign = (h & 0x8000u) << 16, exp = (h >> 10) & 0x1Fu, man = h & 0x3FFu;
    std::uint32_t bits;
    if (exp == 0) {
        if (man == 0) {
            bits = sign;
        } else {
            int e = -1;
            std::uint32_t m = man;
            do {
                e++;
                m <<= 1;
            } while ((m & 0x400u) == 0);
            bits = sign | ((127 - 15 - e) << 23) | ((m & 0x3FFu) << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (man << 13);
    } else {
        bits = sign | ((exp + 127 - 15) << 23) | (man << 13);
    }
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

// One attribute of the listed vertices, `want` components each (missing ones 0, 0, 0, 1).
bool read_attrib(int loc, const std::vector<GLuint>& verts, GLuint lo, GLuint hi, int want, std::vector<float>& out) {
    const AttribState& a = g_state.attrib[loc];
    out.assign(verts.size() * static_cast<size_t>(want), 0.0f);
    if (!a.enabled) {
        for (size_t v = 0; v < verts.size(); v++) {
            for (int c = 0; c < want; c++) out[v * want + c] = a.generic[c];
        }
        return true;
    }
    size_t el = 4;
    switch (a.type) {
        case GL_BYTE:
        case GL_UNSIGNED_BYTE: el = 1; break;
        case GL_SHORT:
        case GL_UNSIGNED_SHORT:
        case GL_HALF_FLOAT:
        case 0x8D61: el = 2; break;  // GL_HALF_FLOAT_OES
        case GL_FLOAT:
        case GL_FIXED:
        case GL_INT:
        case GL_UNSIGNED_INT: el = 4; break;
        default: return false;
    }
    const size_t stride = a.stride != 0 ? static_cast<size_t>(a.stride) : el * static_cast<size_t>(a.size);
    const auto base = reinterpret_cast<std::uintptr_t>(a.pointer);
    const std::uintptr_t first = base + static_cast<std::uintptr_t>(lo) * stride;
    const std::uintptr_t last = base + static_cast<std::uintptr_t>(hi) * stride + el * static_cast<size_t>(a.size);
    const unsigned char* window = nullptr;  // the mapped range, from `first`
    bool mapped = false;
    if (a.buffer != 0) {
        auto it = g_buffers.find(a.buffer);
        if (it != g_buffers.end() && it->second.size > 0 && last > static_cast<std::uintptr_t>(it->second.size)) {
            return false;
        }
        glBindBuffer(GL_COPY_READ_BUFFER, a.buffer);
        window = static_cast<const unsigned char*>(glMapBufferRange(GL_COPY_READ_BUFFER, static_cast<GLintptr>(first),
                                                                    static_cast<GLsizeiptr>(last - first), GL_MAP_READ_BIT));
        if (window == nullptr) {
            glBindBuffer(GL_COPY_READ_BUFFER, 0);
            return false;
        }
        mapped = true;
    } else if (a.pointer == nullptr) {
        return false;
    }
    const auto at = [&](GLuint v) -> const unsigned char* {
        const std::uintptr_t addr = base + static_cast<std::uintptr_t>(v) * stride;
        return mapped ? window + (addr - first) : reinterpret_cast<const unsigned char*>(addr);
    };
    const int comps = std::min<int>(a.size, want);
    for (size_t i = 0; i < verts.size(); i++) {
        const unsigned char* src = at(verts[i]);
        for (int c = 0; c < want; c++) {
            float v = c == 3 ? 1.0f : 0.0f;
            if (c < comps) {
                const unsigned char* q = src + c * el;
                switch (a.type) {
                    case GL_FLOAT: std::memcpy(&v, q, 4); break;
                    case GL_HALF_FLOAT:
                    case 0x8D61: {
                        std::uint16_t h;
                        std::memcpy(&h, q, 2);
                        v = half_to_float(h);
                        break;
                    }
                    case GL_UNSIGNED_BYTE: v = a.normalized ? *q / 255.0f : *q; break;
                    case GL_BYTE: {
                        const auto b = static_cast<std::int8_t>(*q);
                        v = a.normalized ? std::max(-1.0f, b / 127.0f) : b;
                        break;
                    }
                    case GL_UNSIGNED_SHORT: {
                        std::uint16_t u;
                        std::memcpy(&u, q, 2);
                        v = a.normalized ? u / 65535.0f : u;
                        break;
                    }
                    case GL_SHORT: {
                        std::int16_t u;
                        std::memcpy(&u, q, 2);
                        v = a.normalized ? std::max(-1.0f, u / 32767.0f) : u;
                        break;
                    }
                    case GL_FIXED: {
                        std::int32_t u;
                        std::memcpy(&u, q, 4);
                        v = u / 65536.0f;
                        break;
                    }
                    case GL_UNSIGNED_INT: {
                        std::uint32_t u;
                        std::memcpy(&u, q, 4);
                        v = static_cast<float>(u);
                        break;
                    }
                    case GL_INT: {
                        std::int32_t u;
                        std::memcpy(&u, q, 4);
                        v = static_cast<float>(u);
                        break;
                    }
                    default: break;
                }
            }
            out[i * want + c] = v;
        }
    }
    if (mapped) {
        glUnmapBuffer(GL_COPY_READ_BUFFER);
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
    }
    return true;
}

bool read_skin(void* ctx, skin::MeshRead& out) {
    const SkinDraw& d = *static_cast<const SkinDraw*>(ctx);
    if (d.count <= 0 || d.count > 600000) return false;
    const size_t tsize = type_size(d.type);
    std::vector<GLuint> idx(static_cast<size_t>(d.count));
    const unsigned char* src = nullptr;
    bool mapped = false;
    if (g_state.element_buffer != 0) {
        src = static_cast<const unsigned char*>(glMapBufferRange(
            GL_ELEMENT_ARRAY_BUFFER, static_cast<GLintptr>(reinterpret_cast<std::uintptr_t>(d.indices)),
            static_cast<GLsizeiptr>(tsize * idx.size()), GL_MAP_READ_BIT));
        mapped = src != nullptr;
    } else {
        src = static_cast<const unsigned char*>(d.indices);
    }
    if (src == nullptr) {
        while (glGetError() != GL_NO_ERROR) {
        }
        return false;
    }
    for (size_t k = 0; k < idx.size(); k++) {
        if (tsize == 1) idx[k] = src[k];
        else if (tsize == 2) {
            std::uint16_t v;
            std::memcpy(&v, src + k * 2, 2);
            idx[k] = v;
        } else {
            std::uint32_t v;
            std::memcpy(&v, src + k * 4, 4);
            idx[k] = v;
        }
    }
    if (mapped) glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER);
    std::sort(idx.begin(), idx.end());
    idx.erase(std::unique(idx.begin(), idx.end()), idx.end());
    if (idx.empty()) return false;
    const GLuint lo = idx.front(), hi = idx.back();
    std::vector<float> pos, slot, weight;
    const bool ok = read_attrib(d.p->pos_attr, idx, lo, hi, 3, pos) && read_attrib(d.p->slot_attr, idx, lo, hi, 4, slot) &&
                    read_attrib(d.p->weight_attr, idx, lo, hi, 4, weight);
    while (glGetError() != GL_NO_ERROR) {
    }
    if (!ok) return false;
    out.pos = std::move(pos);
    out.weight = std::move(weight);
    out.slot.resize(slot.size());
    for (size_t k = 0; k < slot.size(); k++) {
        out.slot[k] = static_cast<std::uint8_t>(std::clamp(std::lround(slot[k]), 0L, 255L));
    }
    return true;
}

const float* g_posed_bones = nullptr;  // 0.6.9 (multiview R2): the last palette pose_skin made

void rec_bones(GLint loc, GLsizei n, const float* data) {
    Cmd& c = rec(kUniform);
    c.a[0] = kM4;
    c.a[1] = static_cast<std::uint64_t>(static_cast<std::int64_t>(loc));
    c.a[2] = static_cast<std::uint64_t>(n);
    c.a[3] = GL_FALSE;
    c.p = copy_blob(data, static_cast<size_t>(n) * 64u);
}

// 0.6.9 (selfie_live) the draws of this frame are looked at for the selfie lens: live (set_lens, the eyes' own frame), or
// a held frame that leaves him out (hold_without_him)
bool lens_wanted() {
    return (g_sl.on && g_sl.set_frame == g_frame && g_hold_frame != g_frame && !g_sl.failed && g_mode == Mode::kStereo) ||
           (g_sl.without_frame == g_frame && g_hold_frame == g_frame);
}

// The phone's shadow: identify a possible caster from the game's actual draw and
// a later camera sampler. No GL queries or writes. Never infer shadow ownership
// from a square framebuffer alone. Limit the probe to four distinct program IDs.
void observe_caster(const Program& p) {
    if (g_mode != Mode::kStereo || !g_state.draw_fb || g_target_screen_like) return;
    static GLuint seen[4] = {};
    static int count = 0;
    if (count >= 4) return;
    for (int i = 0; i < count; ++i) if (seen[i] == p.name) return;
    const auto it = g_fbos.find(g_state.draw_fb);
    if (it == g_fbos.end()) return;
    const auto& a = it->second.att;
    if (a[kAttDepth].kind == 0) return;
    seen[count++] = p.name;
    int w = 0, h = 0;
    target_size(g_state.draw_fb, w, h);
    LOGI("gl: caster candidate program %u fb %u %dx%d color 0x%x/%u depth 0x%x/%u rgb %d%d%d depth write %d "
         "FragCoord %d shadowcolor %d world %d wvp %d vp %d", p.name, g_state.draw_fb, w, h,
         a[kAttColor].kind, a[kAttColor].name, a[kAttDepth].kind, a[kAttDepth].name, g_state.color_mask[0],
         g_state.color_mask[1], g_state.color_mask[2], g_state.depth_mask,
         int(p.mv_fs.find("gl_FragCoord") != std::string::npos), int(p.mv_fs.find("shadowcolor") != std::string::npos),
         p.world_loc, p.wvp_loc, p.vp_loc);
    int logged = 0;
    for (size_t i = 0; i < p.uniforms.size() && logged < 6; ++i) {
        const auto& r = p.uniforms[i];
        if (r.fn != kM4 || r.count != 1 || r.data.size() < 16 || int(i) == p.bones_loc) continue;
        float m[16];
        std::memcpy(m, r.data.data(), sizeof m);
        LOGI("gl: caster %u matrix %d transpose %d [%.5g %.5g %.5g %.5g / %.5g %.5g %.5g %.5g / "
             "%.5g %.5g %.5g %.5g / %.5g %.5g %.5g %.5g]", p.name, int(i), r.transpose,
             m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
        ++logged;
    }
    g_caster_frame = g_frame;
    g_caster_color = a[kAttColor].kind == GL_TEXTURE ? a[kAttColor].name : 0;
    g_caster_depth = a[kAttDepth].kind == GL_TEXTURE ? a[kAttDepth].name : 0;
}

// Before a live skinned draw in 3D: Spider-Man's arms as the player's, if this draw has his bones. Returns the
// palette's count to put back after the draw (0: nothing changed).
// 0.6.10 (vis67): his pieces per frame for the eyes and in the light's pass (the GL thread writes, the frame's 10 s line
// takes them: tasm2vr.cpp "his shadow these 10 s")
HisShadowCount g_his_shadow;
std::mutex g_his_shadow_mutex;
#include "gl/mask_tap.inl"  // 1.0.1 (item 57)
// 1.0.1 (item 73): the bitten bodies (vr/people_bites.h), and a draw of one of them: its palette with his pieces marked (`out`; a short
// palette sent longer, with the game's own numbers after it: a program holds them all). How many matrices; 0: nobody's of these.
bites::Drawn g_bitten[bites::kBodies];
int g_bitten_n = 0, g_bitten_draws = 0;
float g_bitten_scale = 100.0f;
float g_veil = 0, g_veil_t = 0;  // 1.0.1 (item 79)
int g_veil_draws = 0, g_comic_draws = 0;
bool g_comic_look = false;
void comic_marks(float* posed, GLsizei n) {  // (between what a part shown and a part hidden has: neither fade nor cut knows it)
    for (GLsizei b = 0; b < n; b++) if (std::fabs(posed[16 * b + 7]) < 0.01f) posed[16 * b + 7] = 0.2f;
    g_comic_draws++;
}
void veil_marks(float* posed, GLsizei n) {  // (each bone's mark of a hidden part, gl/skin_ik.h TVR_SKIN_MARKS [7]: below 0 is this)
    for (GLsizei b = 0; b < n; b++) {
        float& mark = posed[16 * b + 7];
        if (!(mark > 0)) mark = -std::clamp(g_veil * (0.80f + 0.20f * std::sin(5.0f * g_veil_t + 0.7f * static_cast<float>(b))), 0.0f, 1.0f);
    }
    g_veil_draws++;
}
GLsizei bitten_palette(const UniformRec& r, GLsizei n, float* out) {
    const auto* bones = reinterpret_cast<const float*>(r.data.data());
    for (int i = 0; i < g_bitten_n; i++) {
        if (!bites::his(bones, n, g_bitten[i], g_bitten_scale)) continue;
        const GLsizei has = static_cast<GLsizei>(std::min<size_t>(r.data.size() / 16, 64));
        const GLsizei m = std::max(n, std::min<GLsizei>(has, bites::kMarkBones));
        std::memcpy(out, bones, static_cast<size_t>(m) * 64);
        if (bites::mark(out, m, g_bitten[i]) == 0) return 0;
        g_bitten_draws++;
        return m;
    }
    return 0;
}
// 1.0.1 (item 62) a character's own draw under way (gl/roster_draw.inl): known as his by the game's own mesh it stands for
struct RosterNow {
    bool in = false, mask = false;  // mask: this part is the one with his mask (item 57)
    bool after = false;             // an after-image of him (item 101): posed already, never his arms again, never the lens's
    skin::MeshKey key;
    const float* extra = nullptr;   // his own object's place (a glider): not his body
    const std::shared_ptr<const roster::Files>* files = nullptr;  // the near model's, else none (own_view_ask)
    float scale = 1;                // the game's units in a cm of him
} g_ro_now;
// Rule 88 (gl/own_view.h): what of his own head gets into his own view, looked at every two seconds of first person on a thread of its
// own from copies; one at a time, no frame waits.
struct OwnView {
    std::mutex mutex;
    own_view::Sum sum;
    std::atomic<bool> busy{false};
    double next = 0;
} g_ov;
void own_view_ask(const float* posed, GLsizei n) {
    const double now = now_seconds();
    float off[3];
    if (now < g_ov.next || g_ov.busy.load() || n < roster::kSlots || !g_corr_cam_valid || !*g_ro_now.files || !skin::head_drawn(off)) return;
    g_ov.next = now + 2;
    own_view::Ask a;
    a.files = *g_ro_now.files, a.palette.assign(posed, posed + n * 16);
    a.clip = g_corr_cam.projection * g_corr_cam.view, a.eye[0] = g_corr[0], a.eye[1] = g_corr[1];
    for (int i = 0; i < 3; i++) a.ahead[i] = g_corr_cam.view.at(2, i) * g_corr_cam.forward;
    a.cut_on = g_fade_on;
    std::memcpy(a.cut.m, g_fade, sizeof a.cut.m);
    if (g_low_on) std::memcpy(a.low.m, g_low, sizeof a.low.m), std::memcpy(a.low2.m, g_low2, sizeof a.low2.m);
    GLint face = GL_BACK, front = GL_CCW;
    a.cull = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
    glGetIntegerv(GL_CULL_FACE_MODE, &face), glGetIntegerv(GL_FRONT_FACE, &front);
    a.front_ccw = (front == GL_CCW) == (face == GL_BACK), a.scale = g_ro_now.scale;
    g_ov.busy = true;
    std::thread([ask = std::move(a)] {
        const own_view::Answer seen = own_view::look(ask);
        {
            std::lock_guard<std::mutex> lock(g_ov.mutex);
            g_ov.sum.add(seen);
        }
        g_ov.busy = false;
    }).detach();
}
GLsizei pose_skin(const Program& p, GLsizei count, GLenum type, const void* indices, bool for_eyes) {
    if (p.bones_loc < 0 || static_cast<size_t>(p.bones_loc) >= p.uniforms.size()) return 0;
    skin::set_draw_for_eyes(for_eyes);  // 0.6.2: a draw the eyes do not see (the shadow map) keeps his head
    crash::Phase phase("gl: Spider-Man's arms (skin_ik: his mesh read, his palette posed)");
    const UniformRec& r = p.uniforms[static_cast<size_t>(p.bones_loc)];
    if (r.fn != kM4 || r.count < 2 || r.transpose != GL_FALSE) return 0;
    const GLsizei n = std::min<GLsizei>(r.count, 64);
    float mask[4] = {1, 1, 1, 1};
    if (p.mask_loc >= 0 && static_cast<size_t>(p.mask_loc) < p.uniforms.size()) {
        const UniformRec& m = p.uniforms[static_cast<size_t>(p.mask_loc)];
        if (m.fn == kU4f && m.data.size() >= 4) std::memcpy(mask, m.data.data(), 16);
    }
    skin::MeshKey key;
    const AttribState& pa = g_state.attrib[p.pos_attr];
    key.pos_buffer = pa.buffer;
    key.pos_offset = reinterpret_cast<std::uintptr_t>(pa.pointer);
    key.elem_buffer = g_state.element_buffer;
    key.elem_offset = reinterpret_cast<std::uintptr_t>(indices);
    key.count = count;
    const skin::MeshKey drawn = key;
    if (g_ro_now.in) {  // 1.0.1 (item 62)
        if (g_ro_now.after) return 0;  // 1.0.1 (item 101)
        if (g_ro_now.extra != nullptr) {  // (drawn where it is put; in the selfie lens too)
            if (for_eyes && lens_wanted()) {
                for (GLsizei k = 0; k < n; k++) std::memcpy(g_sl_pal + k * 16, g_ro_now.extra, 64);
                g_sl_pal_n = n;
            }
            return 0;
        }
        key = g_ro_now.key;
    }
    SkinDraw d;
    d.p = &p;
    d.count = count;
    d.type = type;
    d.indices = indices;
    static float posed[64 * 16];
    const auto* bones = reinterpret_cast<const float*>(r.data.data());
    const bool eyes_posed = skin::pose(key, bones, n, mask, &read_skin, &d, posed);
    if (eyes_posed) {  // 0.6.10 (vis67, gl/his_shadow.h): his pieces for the eyes and in the light's pass, counted
        std::lock_guard<std::mutex> lock(g_his_shadow_mutex);
        g_his_shadow.draw(g_frame, key, for_eyes);
    }
    // 0.6.9 (selfie_live): this draw's palette for the selfie lens (or for a held frame that leaves him out), whatever the
    // eyes' pose did with it: none when it is not his
    if (for_eyes && lens_wanted() && g_lens_pal_fn != nullptr && g_lens_pal_fn(g_sl_pal, n)) g_sl_pal_n = n;
    GLsizei sent = n;
    if (!eyes_posed) {
        sent = g_bitten_n > 0 && !g_ro_now.in ? bitten_palette(r, n, posed) : 0;  // 1.0.1 (item 73)
        if (sent == 0) return 0;
    } else {
        if (g_veil > 0 && for_eyes) veil_marks(posed, n);  // 1.0.1 (item 79)
        else if (g_comic_look && for_eyes) comic_marks(posed, n);
        if (for_eyes && g_ro_now.in && g_ro_now.files != nullptr) own_view_ask(posed, n);
        if (g_lt.on && for_eyes) light_tap_body(p);  // 1.0.1 (item 78)
        if (g_mt.on && for_eyes && (!g_ro_now.in || g_ro_now.mask)) mask_tap_body(p, count, type, indices, drawn, bones, n, !g_ro_now.in);  // 1.0.1 (item 57; a character: his light alone, item 84)
        if (!for_eyes) observe_caster(p);
    }
    g_posed_bones = posed;  // 0.6.9 (multiview R2): for the program's twin too
    g_pose_waits = lean_defers(&p);  // 1.0.1 (perf87): (its twin is sent it by mv_sync_twin; lean_unmade where it cannot draw)
    if (!g_pose_waits) call_uniform(p.name, kM4, p.bones_loc, sent, GL_FALSE, posed);
    rec_bones(p.bones_loc, sent, posed);
    return sent;
}

// After it: the game's own palette back (what the game believes is set).
void unpose_skin(const Program& p, GLsizei n) {
    const auto* bones = reinterpret_cast<const float*>(p.uniforms[static_cast<size_t>(p.bones_loc)].data.data());
    if (!g_pose_waits) call_uniform(p.name, kM4, p.bones_loc, n, GL_FALSE, bones);
    g_pose_waits = false;  // 1.0.1 (perf87)
    rec_bones(p.bones_loc, n, bones);
}

// ---------------------------------------------------------------------------------------------------------------
// 0.6.9 (warp_objects): things that move by themselves, for the smoother motion (ObjCapture)

// The game wrote into the buffer bound to `target` (any write: its data, a part, a map). Only while draws are kept
// (g_obj_on): a write in a frame that keeps none cannot fall between two kept draws matched to each other (the motion
// matches a frame's draws only to the frame just before's, and both keep), so nothing at all is done with it off (0.6.8's
// way). A buffer the layer does not know (no glBufferData seen) is never kept (capture_object), so it needs no note.
// 1.0.1 (item 19): `how` kObjWhole (glBufferData), kObjMapped (a map: what it writes is not known), kObjPiece (sub-data
// of [offset, offset + size)): kept by bytes for this frame and the next (obj_writes.h)
void obj_note_write(GLenum target, int how, GLintptr offset = 0, GLsizeiptr size = 0) {
    if (!g_obj_on) return;
    const GLuint name = target == GL_ARRAY_BUFFER ? g_state.array_buffer
                        : target == GL_ELEMENT_ARRAY_BUFFER ? g_state.element_buffer
                                                              : 0;
    if (name == 0) return;
    const auto it = g_buffers.find(name);
    if (it == g_buffers.end()) return;
    it->second.obj_serial = ++g_obj_serial;
    it->second.obj_written = g_frame;
    it->second.obj_whole = how == kObjWhole;  // 0.6.10
    ObjWrites& w = obj_writes_slot(it->second.obj_wr, g_frame);  // 1.0.1
    if (how != kObjPiece || offset < 0 || size < 0) {
        obj_writes_whole(w, how == kObjMapped);
    } else {
        obj_writes_add(w, static_cast<std::uintptr_t>(offset), static_cast<std::uintptr_t>(offset + size));
    }
}

// 1.0.1 (item 19): an index buffer's copy (obj_idx), kept as the game writes it, with draws kept or not (a draw of a
// later frame finds its vertices in it): glBufferData into the element target makes it (its data, or zeros: a pool the
// game fills piece by piece before it draws a piece), sub-data into any target keeps it current (the game's own bytes,
// in its memory: no read of the GPU's), a map makes it unknown (read back later, obj_idx_read_back). The index ranges of
// draws whose bytes a write reaches are forgotten.
void obj_idx_write(GLenum target, int how, GLintptr offset, GLsizeiptr size, const void* data) {
    const GLuint name = target == GL_ARRAY_BUFFER ? g_state.array_buffer
                        : target == GL_ELEMENT_ARRAY_BUFFER ? g_state.element_buffer
                                                              : 0;
    if (name == 0) return;
    const auto it = g_buffers.find(name);
    if (it == g_buffers.end()) return;
    Buffer& b = it->second;
    if (how == kObjPiece && offset >= 0 && size >= 0) {
        obj_spans_forget(b.obj_spans, static_cast<std::uintptr_t>(offset), static_cast<std::uintptr_t>(offset + size));
        if (!b.obj_idx_ok || size == 0) return;
        if (data == nullptr || static_cast<size_t>(offset + size) > b.obj_idx.size()) {
            b.obj_idx_ok = false;
            return;
        }
        std::memcpy(b.obj_idx.data() + offset, data, static_cast<size_t>(size));
        return;
    }
    b.obj_spans.clear();
    b.obj_idx_ok = false;
    if (how != kObjWhole) return;  // (a map)
    if (target != GL_ELEMENT_ARRAY_BUFFER || size <= 0 || size > kObjMostIndexBytes) {
        std::vector<std::uint8_t>().swap(b.obj_idx);
        return;
    }
    const auto* from = static_cast<const std::uint8_t*>(data);
    if (from != nullptr) b.obj_idx.assign(from, from + size);
    else b.obj_idx.assign(static_cast<size_t>(size), 0);
    b.obj_idx_ok = true;
}

// 1.0.1: an index buffer's content read back from the GPU's copy into obj_idx, only where it is not known (mapped since,
// or never made through the element target): at most one a frame, the same buffer not again within kObjReadAgain frames
bool obj_idx_read_back(GLuint name, Buffer& b) {
    if (g_obj_read_frame == g_frame || g_frame - b.obj_idx_read < kObjReadAgain) return false;
    if (b.size <= 0 || b.size > kObjMostIndexBytes || b.mapped != nullptr) return false;
    g_obj_read_frame = g_frame;
    b.obj_idx_read = g_frame;
    glBindBuffer(GL_COPY_READ_BUFFER, name);
    const void* p = glMapBufferRange(GL_COPY_READ_BUFFER, 0, b.size, GL_MAP_READ_BIT);
    if (p != nullptr) {
        const auto* from = static_cast<const std::uint8_t*>(p);
        b.obj_idx.assign(from, from + b.size);
        glUnmapBuffer(GL_COPY_READ_BUFFER);
        b.obj_idx_ok = true;
        b.obj_spans.clear();
        g_obj_idx_reads++;
    }
    glBindBuffer(GL_COPY_READ_BUFFER, 0);
    return p != nullptr;
}

// 1.0.1: the lowest and highest index a draw of `count` indices at byte `offset` of index buffer `name` reads (the
// vertices it reads): from index_range's copy where it keeps one, else from obj_idx (kept per draw until a write reaches
// its bytes); false where they are not known (its draw is left out, as before)
bool obj_draw_indices(GLuint name, Buffer& b, GLenum type, GLsizei count, std::uintptr_t offset, std::uint32_t& lo,
                      std::uint32_t& hi) {
    if (b.cpu_valid) {
        GLuint l = 0, h = 0;
        if (!index_range(name, type, count, offset, l, h)) return false;
        lo = l;
        hi = h;
        return true;
    }
    const size_t el = type_size(type);
    const std::uintptr_t end = offset + static_cast<std::uintptr_t>(count) * el;
    for (const ObjSpan& s : b.obj_spans) {
        if (s.off == offset && s.end == end && s.el == el) {
            lo = s.lo;
            hi = s.hi;
            return true;
        }
    }
    if (!b.obj_idx_ok && !obj_idx_read_back(name, b)) return false;
    if (!obj_scan_indices(b.obj_idx, offset, static_cast<size_t>(count), el, lo, hi)) return false;
    if (b.obj_spans.size() >= kObjMostSpans) b.obj_spans.clear();
    b.obj_spans.push_back({offset, end, static_cast<std::uint32_t>(el), lo, hi});
    return true;
}

// After a live draw of the eyes' camera (the left eye's, recorded; never his posed body): a thing whose draw can be made
// again from its own matrices is kept (its key, its buffers' layout, its matrices). What the scene's depth does not hold
// as it (blended, no depth written, no colour) or what cannot be drawn again the same (vertices or indices in the game's
// memory, buffers written in this frame or the last: CPU-skinned or streamed) is not.
void capture_object(const Program& p, GLenum mode, GLint first, GLsizei count, GLenum type, const void* indices, bool indexed) {
    if (p.obj_kind == kObjNone || count <= 0) return;
    if (mode != GL_TRIANGLES && mode != GL_TRIANGLE_STRIP && mode != GL_TRIANGLE_FAN) return;
    if (!g_state.depth_test || g_state.depth_mask == GL_FALSE || g_state.blend) return;
    if (!g_state.color_mask[0] && !g_state.color_mask[1] && !g_state.color_mask[2]) return;
    if (g_obj_caps.size() >= kObjMostDraws) {
        g_obj_too_many++;
        return;
    }
    if (indexed && g_state.element_buffer == 0) return;
    if (indexed && type != GL_UNSIGNED_SHORT && type != GL_UNSIGNED_INT && type != GL_UNSIGNED_BYTE) return;
    const auto mat = [&](GLint loc) -> const float* {
        const auto l = static_cast<size_t>(loc);
        if (loc < 0 || l >= p.uniforms.size()) return nullptr;
        const UniformRec& r = p.uniforms[l];
        return r.fn == kM4 && r.transpose == GL_FALSE && r.count >= 1 && r.data.size() >= 16
                   ? reinterpret_cast<const float*>(r.data.data())
                   : nullptr;
    };
    const auto attrib = [&](GLint at, ObjAttrib& out) {
        if (at < 0 || at >= kAttribs) return false;
        const AttribState& a = g_state.attrib[at];
        if (!a.enabled || a.buffer == 0) return false;
        out.buffer = a.buffer;
        out.size = a.size;
        out.type = a.type;
        out.normalized = a.normalized != GL_FALSE;
        out.stride = a.stride;
        out.offset = reinterpret_cast<std::uintptr_t>(a.pointer);
        return true;
    };
    ObjCapture c;
    c.kind = p.obj_kind;
    ObjDraw& d = c.d;
    d.program = p.name;
    d.mode = mode;
    d.indexed = indexed;
    d.first = indexed ? 0 : first;
    d.count = count;
    if (indexed) {
        d.index_buffer = g_state.element_buffer;
        d.index_type = type;
        d.index_offset = reinterpret_cast<std::uintptr_t>(indices);
    }
    if (!attrib(p.obj_pos_attr, d.pos) || d.pos.size < 3) return;
    d.skinned = c.kind == kObjSkinned;
    if (d.skinned && (!attrib(p.slot_attr, d.slots) || !attrib(p.weight_attr, d.weights))) return;
    // its buffers: none written in this frame or the last WHERE IT READS THEM (their content then is not the content now).
    // 1.0.1 (item 19, obj_writes.h): by the bytes it reads (until 1.0.0 any write to the buffer): its indices' piece
    // first (no read back for a written one), the vertices they reach (obj_draw_indices) in each vertex buffer.
    const GLuint bufs[4] = {d.pos.buffer, indexed ? d.index_buffer : 0u, d.skinned ? d.slots.buffer : 0u,
                            d.skinned ? d.weights.buffer : 0u};
    Buffer* bb[4] = {};
    bool old_rule = false;  // 1.0.0's rule would leave it out (a write anywhere in a buffer it reads)
    for (int k = 0; k < 4; k++) {
        if (bufs[k] == 0) continue;
        const auto it = g_buffers.find(bufs[k]);
        if (it == g_buffers.end()) return;
        bb[k] = &it->second;
        old_rule = old_rule || it->second.obj_written >= g_frame - 1;
    }
    const auto left_out = [&](int hit) {  // (hit -1: its indices not known)
        g_obj_written_now++;
        (d.skinned ? g_obj_left_skinned : g_obj_left_rigid)++;     // 0.6.10 (feel64)
        (hit == kObjWhole ? g_obj_left_whole : g_obj_left_part)++;
        (hit == kObjPiece ? g_obj_left_sub : hit == kObjMapped ? g_obj_left_map : hit == kObjWhole ? g_obj_left_all
                                                                                                  : g_obj_left_unknown)++;
    };
    // (its vertices found only where a vertex buffer it reads was written lately: else all of each, as untouched)
    constexpr std::uintptr_t kAll = ~static_cast<std::uintptr_t>(0);
    bool v_written = false;
    for (int k : {0, 2, 3}) v_written = v_written || (bb[k] != nullptr && obj_written_at(bb[k]->obj_wr, g_frame, 0, kAll) != 0);
    std::uint32_t v_first = 0, v_last = 0;
    if (indexed) {
        c.lo[1] = d.index_offset;
        c.hi[1] = d.index_offset + static_cast<std::uintptr_t>(count) * type_size(type);
        const int hit = obj_written_at(bb[1]->obj_wr, g_frame, c.lo[1], c.hi[1]);
        if (hit != kObjUntouched) return left_out(hit);
        if (v_written && !obj_draw_indices(bufs[1], *bb[1], type, count, d.index_offset, v_first, v_last)) return left_out(-1);
    } else {
        if (first < 0) return;
        v_first = static_cast<std::uint32_t>(first);
        v_last = static_cast<std::uint32_t>(first + count - 1);
    }
    const ObjAttrib* attrs[4] = {&d.pos, nullptr, &d.slots, &d.weights};
    for (int k = 0; k < 4; k++) {
        if (bufs[k] == 0 || k == 1) continue;
        if (!v_written && indexed) {  // (a write after the draw this frame then leaves it out, as 1.0.0 did)
            c.lo[k] = 0;
            c.hi[k] = kAll;
            continue;
        }
        const ObjAttrib& a = *attrs[k];
        obj_attrib_bytes(static_cast<std::uintptr_t>(a.offset), static_cast<size_t>(a.stride),
                         static_cast<size_t>(a.size) * type_size(a.type), v_first, v_last, c.lo[k], c.hi[k]);
        const int hit = obj_written_at(bb[k]->obj_wr, g_frame, c.lo[k], c.hi[k]);
        if (hit != kObjUntouched) return left_out(hit);
    }
    for (int k = 0; k < 4; k++) {
        if (bufs[k] == 0) continue;
        c.buf[k] = bufs[k];
        c.serial[k] = bb[k]->obj_serial;
    }
    const float* vp = mat(c.kind == kObjRigidWvp ? p.wvp_loc : p.vp_loc);
    if (vp == nullptr) return;
    std::memcpy(c.vp, vp, sizeof c.vp);
    if (d.skinned) {
        const auto l = static_cast<size_t>(p.bones_loc);
        if (p.bones_loc < 0 || l >= p.uniforms.size()) return;
        const UniformRec& r = p.uniforms[l];
        if (r.fn != kM4 || r.transpose != GL_FALSE || r.count < 1 || r.data.size() < static_cast<size_t>(r.count) * 16u) return;
        const int n = std::min<int>(r.count, kObjBones);
        if (g_obj_bones.size() / 16 + static_cast<size_t>(n) > kObjMostPalettes * static_cast<size_t>(kObjBones)) {
            g_obj_too_many++;
            return;
        }
        const auto* b = reinterpret_cast<const float*>(r.data.data());
        double at[3] = {0, 0, 0};
        for (int k = 0; k < n; k++) {
            for (int i = 0; i < 3; i++) at[i] += b[k * 16 + 12 + i];
        }
        for (int i = 0; i < 3; i++) d.root[i] = static_cast<float>(at[i] / n);
        if (!std::isfinite(d.root[0] + d.root[1] + d.root[2])) return;
        if (p.mask_loc >= 0 && static_cast<size_t>(p.mask_loc) < p.uniforms.size()) {
            const UniformRec& m = p.uniforms[static_cast<size_t>(p.mask_loc)];
            if (m.fn == kU4f && m.data.size() >= 4) std::memcpy(d.mask, m.data.data(), sizeof d.mask);
        }
        d.bones = n;
        d.bone_at = static_cast<int>(g_obj_bones.size() / 16);
        g_obj_bones.insert(g_obj_bones.end(), b, b + static_cast<size_t>(n) * 16u);
    } else {
        const float* w = mat(p.world_loc);
        if (w == nullptr) return;
        std::memcpy(d.world, w, sizeof d.world);
        for (int i = 0; i < 3; i++) d.root[i] = w[12 + i];
        if (!std::isfinite(d.root[0] + d.root[1] + d.root[2])) return;
    }
    g_obj_caps.push_back(c);
    if (old_rule) g_obj_kept_part++;  // 1.0.1: 1.0.0 left it out
}

// At the frame's end (its deletions known): what was drawn through the frame's own camera (its viewprojection as uploaded,
// bit for bit; a wvp: the camera's times its world) from buffers unwritten since is this frame's (object_frame).
bool obj_same_wvp(const float* cam, const float* world, const float* wvp) {
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            double v = 0, mag = 0;
            for (int k = 0; k < 4; k++) {
                const double a = cam[k * 4 + r], b = world[c * 4 + k];
                v += a * b;
                mag += std::fabs(a * b);
            }
            const double w = wvp[c * 4 + r];
            if (!std::isfinite(w) || std::fabs(v - w) > 1e-4 * mag + 1e-6) return false;
        }
    }
    return true;
}
void finish_objects(bool stereo, bool held) {
    g_obj_frame = ObjFrame{};
    g_obj_draws.clear();
    if (!g_obj_on || !stereo || held || !g_cam_candidate.valid) {
        g_obj_caps.clear();
        return;
    }
    int other = 0, written = g_obj_written_now;
    for (const ObjCapture& c : g_obj_caps) {
        const bool same = c.kind == kObjRigidWvp ? obj_same_wvp(g_cam_raw_candidate, c.d.world, c.vp)
                                                 : std::memcmp(c.vp, g_cam_raw_candidate, sizeof c.vp) == 0;
        if (!same) {
            other++;
            continue;
        }
        bool fresh = true;
        for (int k = 0; k < 4 && fresh; k++) {
            if (c.buf[k] == 0) continue;
            const auto it = g_buffers.find(c.buf[k]);
            // 1.0.1 (item 19): written since its draw, but not where it reads: still as drawn
            fresh = it != g_buffers.end() &&
                    (it->second.obj_serial == c.serial[k] ||
                     obj_written_at(it->second.obj_wr, g_frame, c.lo[k], c.hi[k]) == kObjUntouched);
        }
        if (!fresh) {
            written++;
            continue;
        }
        g_obj_draws.push_back(c.d);
    }
    g_obj_caps.clear();
    g_obj_frame.valid = true;
    g_obj_frame.frame = g_frame;
    g_obj_frame.draws = g_obj_draws.data();
    g_obj_frame.count = static_cast<int>(g_obj_draws.size());
    g_obj_frame.bones = g_obj_bones.data();
    g_obj_frame.bone_count = static_cast<int>(g_obj_bones.size() / 16);
    g_obj_frame.kept = g_obj_frame.count;
    g_obj_frame.written = written;
    g_obj_frame.other_camera = other;
    g_obj_frame.too_many = g_obj_too_many;
}

// ---------------------------------------------------------------------------------------------------------------
// 0.6.9 (selfie_live; the owner's 0.6.8: the selfie view "starts running at like a low choppy frame rate ... make sure they
// both run equally"). 0.6.5 to 0.6.8 drew a whole frame of the game from the selfie lens instead of the eyes' (a frame the
// eyes did not get), at most 4 a second and only standing still: his logs, 1.5 a second. Now each of HIS camera draws is
// kept as the game drew it for the left eye (nothing is drawn then: the eyes' render passes are never broken) and drawn
// ONCE more after the right eye's replay into the lens's own small picture: the same program, vertices, textures and state,
// through the lens's matrix, his palette for the lens (his head drawn and turned to the player's look), no head cut, no
// leg fade. The programs' uniforms and the GL state are put back after as the game has them. The world behind him is the
// VR side's (a held frame drawn from the lens without him: hold_without_him; vr/phone.cpp lays him over it).

// Its picture (colour and depth, the depth a texture: lens_picture), made at its size once; false: none.
bool lens_ready() {
    if (g_sl.w <= 0 || g_sl.h <= 0 || g_sl.failed) return false;
    if (g_sl.fbo != 0 && g_sl.made_w == g_sl.w && g_sl.made_h == g_sl.h) return true;
    if (g_sl.fbo == 0) glGenFramebuffers(1, &g_sl.fbo);
    if (g_sl.color != 0) glDeleteTextures(1, &g_sl.color);
    if (g_sl.depth != 0) glDeleteTextures(1, &g_sl.depth);
    GLuint t[2] = {0, 0};
    glGenTextures(2, t);
    g_sl.color = t[0];
    g_sl.depth = t[1];
    for (int k = 0; k < 2; k++) {
        glBindTexture(GL_TEXTURE_2D, t[k]);
        glTexStorage2D(GL_TEXTURE_2D, 1, k == 0 ? GL_RGBA8 : GL_DEPTH_COMPONENT24, g_sl.w, g_sl.h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, k == 0 ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, k == 0 ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_sl.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_sl.color, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_sl.depth, 0);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
        LOGW("gl: 0.6.9 the selfie lens's own picture could not be made (0x%x): the selfie as in 0.6.8", status);
        g_sl.failed = true;
        g_sl.pic.failed = true;
        return false;
    }
    g_sl.made_w = g_sl.w;
    g_sl.made_h = g_sl.h;
    LOGI("gl: 0.6.9 the selfie lens's own picture made (%d x %d, colour and depth): Spider-Man drawn into it live",
         g_sl.w, g_sl.h);
    return true;
}

// Where a draw is placed (its `world`'s place, or its `wvp`'s taken back through the frame's camera): within 8 times the
// lens's reach of his head (his mask's lenses hang at his head or his body's root). Only those are kept (the city's glass is
// not, and costs nothing more).
bool lens_placed(const Program& p) {
    const auto mat = [&](GLint loc, float m[16]) {
        if (loc < 0 || static_cast<size_t>(loc) >= p.uniforms.size()) return false;
        const UniformRec& w = p.uniforms[static_cast<size_t>(loc)];
        if (w.fn != kM4 || w.data.size() < 16) return false;
        std::memcpy(m, w.data.data(), 64);
        if (w.transpose) {
            for (int i = 0; i < 4; i++) {
                for (int j = i + 1; j < 4; j++) std::swap(m[i * 4 + j], m[j * 4 + i]);
            }
        }
        return true;
    };
    float m[16], at[3];
    if (mat(p.world_loc, m)) {
        at[0] = m[12], at[1] = m[13], at[2] = m[14];
    } else if (mat(p.wvp_loc, m) && g_corr_cam_valid) {
        Mat4 vp_inv;
        if (!invert(g_corr_cam.projection * g_corr_cam.view, vp_inv)) return false;
        float h[4];
        for (int i = 0; i < 4; i++) {
            h[i] = vp_inv.at(i, 0) * m[12] + vp_inv.at(i, 1) * m[13] + vp_inv.at(i, 2) * m[14] + vp_inv.at(i, 3) * m[15];
        }
        if (!(std::fabs(h[3]) > 1e-9f)) return false;
        for (int i = 0; i < 3; i++) at[i] = h[i] / h[3];
    } else {
        return false;
    }
    float d2 = 0;
    for (int i = 0; i < 3; i++) d2 += (at[i] - g_sl.head[i]) * (at[i] - g_sl.head[i]);
    const float reach = 8.0f * g_sl.radius;
    return std::isfinite(d2) && d2 < reach * reach;
}

// 0.6.11 (v68; the owner's 0.6.10: no suit's eyes in the selfie, his logs 20 to 22 "0 of his mask's pieces"): the game skins his
// lenses on the CPU; vertices that come out in the world leave the draw's own matrix at the world's origin, never near his
// head, so lens_placed turned every one away. They are known by their size as well: each suit's lenses are one primitive of
// the reflective material (meshes.pak spiderman_mesh / mc_special_suit_*_mesh, rigid on his head joint; Bagman has none), of
// these many indices. vr_keep still leaves out of the lens's picture whatever of such a draw is not at his head.
bool his_lens_count(GLsizei count) {
    switch (count) {
        case 756:   // his own suit
        case 366:   // bigtime
        case 204:   // endofearth
        case 402:   // future
        case 438:   // iron
        case 672:   // scarlet
        case 1362:  // superior
        case 798:   // symbiote
        case 1392:  // ultimate
            return true;
        default:
            return false;
    }
}

// 0.6.11 (v68; the owner's small white triangle floating before walls, swinging and standing, his videos 20 and 21: a piece of
// HIS MASK'S LENS, shaded like it, long slivers to the upper right where vr_hide put a corner at clip (2, 2)): vr_hide leaves out
// each VERTEX within the ball round the game's head joint, so a triangle with a corner past it keeps a piece. Before an eye's
// camera draw: in first person (the eyes' hide sphere on), is it his mask's lens (the reflective material, or with the lens
// ball on its outline; one of his suits' lens sizes) with its middle within 2.5 balls of the game's head joint this frame or the
// one before? Then it is left out of both eyes WHOLE. What could not be read is left to the ball (as 0.6.10).
bool lens_left_out(const Program& p, GLsizei count, GLenum type, const void* indices) {
    if (g_plain_way || g_hold_frame == g_frame || p.corr_loc < 0 || p.lens_pos_attr < 0 || count <= 0 ||
        !(p.hide_loc >= 0 || p.outline_cpu) || !his_lens_count(count) || g_corr_versions.empty()) {
        return false;
    }
    const std::uint32_t ver = corr_version();
    if (ver >= g_corr_versions.size()) return false;
    const CorrVersion& v = g_corr_versions[ver];
    if (!(v.hide[3] > 0) || (p.hide_loc < 0 && !v.lens_on)) return false;  // (the outline: only as lens_outline hides it)
    GLuint lo = 0, hi = 0;
    bool ok = true;
    if (g_state.element_buffer == 0) {
        ok = indices != nullptr;
        if (ok) client_index_range(indices, type, count, lo, hi);
    } else {
        ok = index_range(g_state.element_buffer, type, count, reinterpret_cast<std::uintptr_t>(indices), lo, hi);
    }
    std::vector<GLuint> verts;
    std::vector<float> pos;
    if (ok && hi >= lo && hi - lo <= 0xFFFFu) {
        const GLuint n = hi - lo + 1, step = std::max<GLuint>(1, n / 512);
        for (GLuint k = lo; k <= hi && k >= lo; k += step) verts.push_back(k);
        ok = read_attrib(p.lens_pos_attr, verts, lo, hi, 3, pos);
    } else {
        ok = false;
    }
    if (!ok || verts.empty()) {
        g_lw_unread.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    float w[16];  // its `world` (the shader's place: world * position), else the world's own
    Mat4 id = Mat4::identity();
    std::memcpy(w, id.m, 64);
    if (p.world_loc >= 0 && static_cast<size_t>(p.world_loc) < p.uniforms.size()) {
        const UniformRec& u = p.uniforms[static_cast<size_t>(p.world_loc)];
        if (u.fn == kM4 && u.data.size() >= 16) {
            std::memcpy(w, u.data.data(), 64);
            if (u.transpose) {
                for (int i = 0; i < 4; i++) {
                    for (int j = i + 1; j < 4; j++) std::swap(w[i * 4 + j], w[j * 4 + i]);
                }
            }
        }
    }
    double mid[3] = {0, 0, 0};
    std::vector<float> at(verts.size() * 3);
    for (size_t k = 0; k < verts.size(); k++) {
        const float* q = &pos[k * 3];
        for (int i = 0; i < 3; i++) {
            at[k * 3 + i] = w[i] * q[0] + w[4 + i] * q[1] + w[8 + i] * q[2] + w[12 + i];
            mid[i] += at[k * 3 + i];
        }
    }
    const auto dist = [](const double a[3], const float b[4]) {
        double d = 0;
        for (int i = 0; i < 3; i++) d += (a[i] - b[i]) * (a[i] - b[i]);
        return std::sqrt(d);
    };
    for (double& m : mid) m /= static_cast<double>(verts.size());
    const float r = v.hide[3];
    const bool before = g_hide_before[3] > 0;
    const double now_d = dist(mid, v.hide), before_d = before ? dist(mid, g_hide_before) : 1e30;
    if (!std::isfinite(now_d) || !(now_d < 2.5 * r || before_d < 2.5 * g_hide_before[3])) {
        g_lw_far.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    double far = 0;
    for (size_t k = 0; k < verts.size(); k++) {
        const double a[3] = {at[k * 3], at[k * 3 + 1], at[k * 3 + 2]};
        far = std::max(far, dist(a, v.hide));
    }
    const bool past = far >= r;
    g_lw_out.fetch_add(1, std::memory_order_relaxed);
    if (past) g_lw_past.fetch_add(1, std::memory_order_relaxed);
    if (before && before_d < now_d) g_lw_older.fetch_add(1, std::memory_order_relaxed);
    const long tenths = std::isfinite(far / r) ? static_cast<long>(std::min(1e6, 10.0 * far / r)) : 0;
    long most = g_lw_most.load(std::memory_order_relaxed);
    while (tenths > most && !g_lw_most.compare_exchange_weak(most, tenths, std::memory_order_relaxed)) {
    }
    TVR_LOG_LIMITED(1, kInfo, "gl: 0.6.11 his mask's %s left out of both eyes whole in first person (program %u, %d indices; its "
                    "middle %.0f cm from the game's head joint (%.0f from the frame before's), its farthest point %.0f cm: %s "
                    "the 32 cm ball); the ball stays for the rest, the selfie lens keeps it",
                    p.hide_loc >= 0 ? "lens" : "lens's outline", p.name, static_cast<int>(count), 32.0 * now_d / r,
                    before ? 32.0 * before_d / g_hide_before[3] : -1.0, 32.0 * far / r, past ? "past" : "within");
    if (g_mt.on) mask_tap_lens(p, count, type, indices, w);  // 1.0.1 (item 57)
    return true;
}

// After a camera draw for the left eye: kept for the lens's picture, if it is his (his palette for the lens: pose_skin) or
// his mask's piece (the reflective material, or its outline, placed near his head or of his lenses' size).
void lens_keep(const Program& p, GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if (!lens_wanted() || g_hold_frame == g_frame || g_plain_way || !g_corr_cam_valid || p.corr_loc < 0 || p.ui ||
        count <= 0 || !g_fov.scene_valid || g_state.draw_fb != g_fov.scene) {
        return;
    }
    int kind = -1;
    if (g_sl_pal_n > 0 && p.bones_loc >= 0) {
        kind = 0;
    } else if (g_sl.radius > 0 && p.hide_loc >= 0 && p.keep_loc >= 0 && (lens_placed(p) || his_lens_count(count))) {
        kind = 1;
    } else if (g_sl.radius > 0 && p.outline_cpu && (lens_placed(p) || his_lens_count(count))) {
        kind = 2;
    }
    if ((kind == 1 || kind == 2) && his_lens_count(count)) {
        TVR_LOG_LIMITED(4, kInfo, "gl: 0.6.11 the selfie lens: his mask's %s found (program %u, %d indices, %s; its vertices %s)",
                        kind == 1 ? "lenses" : "lenses' outline", p.name, static_cast<int>(count),
                        lens_placed(p) ? "placed at his head" : "already in the world",
                        g_state.element_buffer == 0 || has_client_arrays() ? "in the game's memory: copied" : "in buffers");
    }
    if (kind < 0) return;
    // His mask's pieces in the game's memory (it skins them there): what the draw reads of it copied, as the right eye's
    // replay copies it (the twin's draws leave that out, so it is this draw's own copy). His own body comes from buffers.
    const bool client_idx = g_state.element_buffer == 0, client = client_idx || has_client_arrays();
    GLuint lo = 0, hi = 0;
    bool can = g_sl.n < kLensMostDraws;
    if (can && client) {
        can = kind != 0 && count <= kLensMostClient && (!client_idx || indices != nullptr);
        if (can && client_idx) client_index_range(indices, type, count, lo, hi);
        else if (can) can = index_range(g_state.element_buffer, type, count, reinterpret_cast<std::uintptr_t>(indices), lo, hi);
        can = can && hi >= lo && hi - lo <= 0xFFFFu;
    }
    if (!can) {
        g_sl.pic.skipped++;
        return;
    }
    Mat4 corr = g_sl.corr;
    float keep[4] = {0, 0, 0, 0};
    if (kind != 0) {
        // his mask's piece, which the game skins itself at ITS head joint: moved as skin_ik moved his head for the lens
        float r[9], from[3], to[3];
        Mat4 m;
        if (g_lens_move_fn == nullptr || !g_lens_move_fn(r, from, to) || !move_clip(r, from, to, m)) {
            g_sl.pieces_unmoved++;
            TVR_LOG_LIMITED(3, kWarn, "gl: 0.6.11 the selfie lens: a piece of his mask with no move of his head known: not kept");
            return;
        }
        corr = g_sl.corr * m;
        for (const float x : corr.m) {
            if (!std::isfinite(x)) return;
        }
        if (kind == 1) keep[0] = from[0], keep[1] = from[1], keep[2] = from[2], keep[3] = g_sl.radius;
    }
    if (g_sl.draws.size() <= g_sl.n) g_sl.draws.resize(g_sl.n + 1);
    LensDraw& d = g_sl.draws[g_sl.n++];
    d.program = p.name;
    d.kind = kind;
    d.mode = mode;
    d.count = count;
    d.type = type;
    d.indices = reinterpret_cast<std::uintptr_t>(indices);
    d.s = g_state;
    std::fill(d.client, d.client + kAttribs, nullptr);
    d.client_idx = client_idx ? copy_blob(indices, static_cast<size_t>(count) * type_size(type)) : nullptr;
    for (int i = 0; client && i < g_attribs_used && i < kAttribs; i++) {
        const AttribState& a = g_state.attrib[i];
        size_t bytes = 0;
        if (a.enabled && a.buffer == 0 && a.pointer != nullptr) {
            d.client[i] = client_copy(a, static_cast<GLint>(lo), static_cast<GLint>(hi), bytes);
        }
    }
    // (the versions the draw had, looked up only: buf_frame would make entries the recording has not)
    const auto version_of = [](GLuint name) {
        const auto it = name != 0 ? g_buffers.find(name) : g_buffers.end();
        return it != g_buffers.end() && it->second.frame == g_frame ? it->second.version : 0;
    };
    for (int i = 0; i < g_attribs_used && i < kAttribs; i++) d.buf_v[i] = version_of(g_state.attrib[i].buffer);
    d.elem_v = version_of(g_state.element_buffer);
    for (int u = 0; u < g_units_used && u < kUnits; u++) {
        d.tex_v[u] = texture_version(g_state.tex2d[u]);
        d.cube_v[u] = texture_version(g_state.cube[u]);
    }
    d.corr = corr;
    std::copy(keep, keep + 4, d.keep);
    // its uniforms as the game has them now (not the layer's own; for his, not the palette: the lens's own)
    d.u_first = g_sl.uniforms.size();
    for (size_t loc = 0; loc < p.uniforms.size(); loc++) {
        const auto l = static_cast<GLint>(loc);
        const UniformRec& r = p.uniforms[loc];
        if (r.count <= 0 || r.fn >= kUniformFnCount ||
            r.data.size() < static_cast<size_t>(r.count) * static_cast<size_t>(kComps[r.fn])) {
            continue;
        }
        if (l == p.corr_loc || l == p.fade_loc || l == p.low_loc || l == p.low2_loc || l == p.hide_loc || l == p.keep_loc ||
            (kind == 0 && l == p.bones_loc)) {
            continue;
        }
        LensUniform u;
        u.loc = l;
        u.fn = r.fn;
        u.transpose = r.transpose;
        u.count = r.count;
        u.at = g_sl.udata.size();
        const size_t words = static_cast<size_t>(r.count) * static_cast<size_t>(kComps[r.fn]);
        g_sl.udata.insert(g_sl.udata.end(), r.data.begin(), r.data.begin() + static_cast<std::ptrdiff_t>(words));
        g_sl.uniforms.push_back(u);
    }
    d.u_n = g_sl.uniforms.size() - d.u_first;
    d.pal = g_sl.floats.size();
    d.pal_n = kind == 0 ? static_cast<GLsizei>(g_sl_pal_n) : 0;
    if (kind == 0) g_sl.floats.insert(g_sl.floats.end(), g_sl_pal, g_sl_pal + static_cast<size_t>(g_sl_pal_n) * 16);
    g_sl.pic.kept++;
}

// After the right eye's replay (the buffers' and textures' copies still alive): the kept draws, once, into the lens's
// picture. Then every program drawn with has the game's uniforms again (the layer's own set again before its next draw),
// and the GL state is the game's.
void lens_pass() {
    if (g_sl.n == 0 || !lens_ready()) return;
    crash::Phase phase("gl: the selfie lens (his own draws, once, into its picture)");
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_sl.fbo);
    glBindVertexArray(0);  // (the game's own arrays: it binds none)
    glViewport(0, 0, g_sl.w, g_sl.h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glClearColor(0, 0, 0, 0);
    glClearDepthf(g_sl.scene_clear);  // (the depth the game clears its scene to: its depth test as in the scene)
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    static std::vector<Program*> touched;
    touched.clear();
    static const float zero[16] = {};
    const auto cap = [](GLenum c, bool on) { on ? glEnable(c) : glDisable(c); };
    int his = 0, pieces = 0;
    for (size_t i = 0; i < g_sl.n; i++) {
        const LensDraw& d = g_sl.draws[i];
        Program* p = program_for(d.program, false);
        if (p == nullptr || !p->linked || p->corr_loc < 0) continue;
        glUseProgram(d.program);
        if (std::find(touched.begin(), touched.end(), p) == touched.end()) {
            touched.push_back(p);
            lean_flush(*p);  // 1.0.1 (perf87)
        }
        for (size_t k = d.u_first; k < d.u_first + d.u_n; k++) {
            const LensUniform& u = g_sl.uniforms[k];
            call_uniform(0, u.fn, u.loc, u.count, u.transpose, g_sl.udata.data() + u.at);
        }
        glUniformMatrix4fv(p->corr_loc, 1, GL_FALSE, d.corr.m);
        if (p->fade_loc >= 0) glUniformMatrix4fv(p->fade_loc, 1, GL_FALSE, zero);
        if (p->low_loc >= 0) glUniformMatrix4fv(p->low_loc, 1, GL_FALSE, zero);
        if (p->low2_loc >= 0) glUniformMatrix4fv(p->low2_loc, 1, GL_FALSE, zero);
        if (p->hide_loc >= 0) glUniform4fv(p->hide_loc, 1, zero);
        if (p->keep_loc >= 0) glUniform4fv(p->keep_loc, 1, d.keep);
        if (d.kind == 0 && d.pal_n > 0 && p->bones_loc >= 0) {
            glUniformMatrix4fv(p->bones_loc, d.pal_n, GL_FALSE, g_sl.floats.data() + d.pal);
        }
        const State& s = d.s;
        cap(GL_BLEND, s.blend);
        glBlendColor(s.blend_color[0], s.blend_color[1], s.blend_color[2], s.blend_color[3]);
        glBlendEquationSeparate(s.eq_rgb, s.eq_alpha);
        glBlendFuncSeparate(s.src_rgb, s.dst_rgb, s.src_alpha, s.dst_alpha);
        cap(GL_CULL_FACE, s.cull);
        glCullFace(s.cull_face);
        glFrontFace(s.front_face);
        cap(GL_DEPTH_TEST, s.depth_test);
        glDepthFunc(s.depth_func);
        glDepthMask(s.depth_mask);
        glDepthRangef(s.depth_range[0], s.depth_range[1]);
        glColorMask(s.color_mask[0], s.color_mask[1], s.color_mask[2], s.color_mask[3]);
        cap(GL_POLYGON_OFFSET_FILL, s.polygon_offset);
        glPolygonOffset(s.po_factor, s.po_units);
        cap(GL_SAMPLE_ALPHA_TO_COVERAGE, s.alpha_coverage);
        cap(GL_SAMPLE_COVERAGE, s.sample_coverage);
        glSampleCoverage(s.coverage_value, s.coverage_invert);
        cap(GL_DITHER, s.dither);
        for (int u = 0; u < g_units_used && u < kUnits; u++) {
            glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(u));
            glBindTexture(GL_TEXTURE_2D, resolve_texture(s.tex2d[u], d.tex_v[u]));
            glBindTexture(GL_TEXTURE_CUBE_MAP, resolve_texture(s.cube[u], d.cube_v[u]));
            glBindTexture(kTexture3D, s.tex3d[u]);
        }
        for (int a = 0; a < g_attribs_used && a < kAttribs; a++) {
            const AttribState& at = s.attrib[a];
            glBindBuffer(GL_ARRAY_BUFFER, resolve_buffer(at.buffer, d.buf_v[a]));
            glVertexAttribPointer(static_cast<GLuint>(a), at.size, at.type, at.normalized, at.stride,
                                  d.client[a] != nullptr ? d.client[a] : at.pointer);
            at.enabled ? glEnableVertexAttribArray(static_cast<GLuint>(a)) : glDisableVertexAttribArray(static_cast<GLuint>(a));
            glVertexAttrib4fv(static_cast<GLuint>(a), at.generic);
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, resolve_buffer(s.element_buffer, d.elem_v));
        glDrawElements(d.mode, d.count, d.type,
                       d.client_idx != nullptr ? d.client_idx : reinterpret_cast<const void*>(d.indices));
        (d.kind == 0 ? his : pieces)++;
    }
    // the game's uniforms back (the layer's shadow), the port's own set again before each program's next draw (set_corr)
    for (Program* p : touched) {
        glUseProgram(p->name);
        for (size_t loc = 0; loc < p->uniforms.size(); loc++) {
            const auto l = static_cast<GLint>(loc);
            const UniformRec& r = p->uniforms[loc];
            if (r.count <= 0 || r.fn >= kUniformFnCount ||
                r.data.size() < static_cast<size_t>(r.count) * static_cast<size_t>(kComps[r.fn])) {
                continue;
            }
            if (l == p->corr_loc || l == p->fade_loc || l == p->low_loc || l == p->low2_loc || l == p->hide_loc ||
                l == p->keep_loc) {
                continue;
            }
            call_uniform(0, r.fn, l, r.count, r.transpose, r.data.data());
        }
        if (p->keep_loc >= 0) glUniform4fv(p->keep_loc, 1, zero);
        p->corr_state = -2;
        p->fade_state = -2;
        p->low_state = -2;
        p->hide_state = -2;
    }
    int errors = 0;
    GLenum err;
    while ((err = glGetError()) != GL_NO_ERROR && errors < 16) {
        errors++;
        TVR_LOG_LIMITED(10, kWarn, "gl: 0.6.9 the selfie lens's picture made GL error 0x%x", err);
    }
    apply_state(g_state, false);  // (the port's own GL work after sets its own; restore_game_state before the game's)
    if (errors > 0 && ++g_sl.error_frames >= 3) {
        LOGW("gl: 0.6.9 the selfie lens's picture made GL errors in 3 frames: the selfie as in 0.6.8 from now on");
        g_sl.failed = true;
        g_sl.pic.failed = true;
        return;
    }
    g_sl.pic.made = true;
    g_sl.pic.draws = his;
    g_sl.pic.pieces = pieces;
    g_sl.pic.frames++;
    if (!g_sl.told) {
        g_sl.told = true;
        LOGI("gl: 0.6.9 the selfie lens drawn live: %d of his draws and %d of his mask's pieces drawn once more into its own "
             "picture after the right eye's (no eye's pass touched)", his, pieces);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The interface's sheets over the whole screen (the red of a hit, a dimming): on the HUD's floating panel each is a
// see-through card. In 3D such a draw is left out: blended, at most 64 vertices, its shapes over 92% of the screen's
// width and height and at least half its area (so a batch of icons in the corners is none). What cannot be read cheaply
// is drawn as it is.
bool missing_ui_image(const Program& p, GLsizei count) {
    // A single textured UI quad after its image was deleted (forget_texture unbinds it)
    // samples opaque black. Leave it out, keeping solid-colour UI and multi-image effects.
    if ((count == 4 || count == 6) && p.sampler_locs.size() == 1 && p.mv_samplers.size() == 1) {
        const auto loc = static_cast<size_t>(p.sampler_locs.front());
        if (loc < p.uniforms.size()) {
            const UniformRec& sampler = p.uniforms[loc];
            const auto unit = sampler.data.empty() ? 0u : static_cast<unsigned>(sampler.data[0]);
            if (unit < kUnits && g_state.tex2d[unit] == 0) {
                g_gl_told.quads.fetch_add(1, std::memory_order_relaxed);
                TVR_LOG_LIMITED(3, kInfo, "gl: missing HUD texture on unit %u, program %u, black quad omitted", unit, p.name);
                return true;
            }
        }
    }
    return false;
}

bool hud_sheet(const Program& p, GLenum mode, GLint first, GLsizei count, GLenum type, const void* indices, bool indexed) {
    constexpr int kMostIndices = 192, kMostVerts = 64;
    constexpr float kWhole = 0.92f * 2;
    if (!g_state.blend || count < 3 || count > kMostIndices || p.ui_pos < 0 || p.ui_pos >= kAttribs || p.ui_mvp < 0 ||
        static_cast<size_t>(p.ui_mvp) >= p.uniforms.size() ||
        (mode != GL_TRIANGLES && mode != GL_TRIANGLE_STRIP && mode != GL_TRIANGLE_FAN)) {
        return false;
    }
    const auto whole = [](const GLint* r) { return r[2] * 100 >= g_game_w * 92 && r[3] * 100 >= g_game_h * 92; };
    if (!whole(g_state.viewport) || (g_state.scissor_test && !whole(g_state.scissor))) return false;
    // its matrix: one that moves and scales, whichever way round it is given
    const UniformRec& r = p.uniforms[static_cast<size_t>(p.ui_mvp)];
    if (r.fn != kM4 || r.data.size() < 16) return false;
    Mat4 m = Mat4::from(reinterpret_cast<const float*>(r.data.data()));
    const auto zero = [&](int a, int b, int c) {
        return std::fabs(m.m[a]) < 1e-6f && std::fabs(m.m[b]) < 1e-6f && std::fabs(m.m[c]) < 1e-6f;
    };
    if (std::fabs(m.m[15] - 1) > 1e-4f) return false;
    if (!zero(3, 7, 11)) {
        if (!zero(12, 13, 14)) return false;
        for (int a = 0; a < 4; a++) {
            for (int b = a + 1; b < 4; b++) std::swap(m.at(a, b), m.at(b, a));
        }
    }
    // its vertices
    GLuint idx[kMostIndices];
    if (!indexed) {
        for (GLsizei k = 0; k < count; k++) idx[k] = static_cast<GLuint>(first + k);
    } else {
        const size_t el = type_size(type);
        const std::uint8_t* from = static_cast<const std::uint8_t*>(indices);
        if (g_state.element_buffer != 0) {
            GLuint lo = 0, hi = 0;
            const auto offset = reinterpret_cast<std::uintptr_t>(indices);
            if (!index_range(g_state.element_buffer, type, count, offset, lo, hi) || hi - lo >= kMostVerts) return false;
            const Buffer& b = g_buffers[g_state.element_buffer];
            if (!b.cpu_valid || offset + static_cast<size_t>(count) * el > b.cpu.size()) return false;
            from = b.cpu.data() + offset;
        }
        if (from == nullptr) return false;
        for (GLsizei k = 0; k < count; k++) {
            idx[k] = 0;
            std::memcpy(&idx[k], from + static_cast<size_t>(k) * el, el);
        }
    }
    const GLuint lo = *std::min_element(idx, idx + count), hi = *std::max_element(idx, idx + count);
    if (hi - lo >= kMostVerts) return false;
    const AttribState& a = g_state.attrib[p.ui_pos];
    if (!a.enabled) return false;
    static std::vector<float> read;
    const std::vector<float>* at = &read;
    Buffer* b = a.buffer != 0 ? &g_buffers[a.buffer] : nullptr;
    const std::uint64_t key = (static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(a.pointer)) << 32) ^
                              (static_cast<std::uint64_t>(lo) << 8) ^ (hi - lo) ^ (static_cast<std::uint64_t>(a.stride) << 24);
    const auto known = b != nullptr ? b->places.find(key) : decltype(b->places.find(key)){};
    if (b != nullptr && known != b->places.end()) {
        at = &known->second;
    } else {
        // (a buffer written every frame is not read back every frame: that could make the GPU wait)
        if (b != nullptr && (b->mapped != nullptr || ++b->place_reads > 16)) return false;
        std::vector<GLuint> verts;
        for (GLuint v = lo; v <= hi; v++) verts.push_back(v);
        if (!read_attrib(p.ui_pos, verts, lo, hi, 4, read)) {
            while (glGetError() != GL_NO_ERROR) {
            }
            return false;
        }
        if (b != nullptr) b->places[key] = read;
    }
    float x[kMostVerts], y[kMostVerts], x0 = 1, x1 = -1, y0 = 1, y1 = -1;
    for (GLuint v = 0; v <= hi - lo; v++) {
        const float* q = at->data() + static_cast<size_t>(v) * 4;
        x[v] = std::clamp(m.at(0, 0) * q[0] + m.at(0, 1) * q[1] + m.at(0, 2) * q[2] + m.at(0, 3) * q[3], -1.0f, 1.0f);
        y[v] = std::clamp(m.at(1, 0) * q[0] + m.at(1, 1) * q[1] + m.at(1, 2) * q[2] + m.at(1, 3) * q[3], -1.0f, 1.0f);
    }
    float area = 0;
    const GLsizei step = mode == GL_TRIANGLES ? 3 : 1;
    for (GLsizei k = 0; k + 2 < count; k += step) {
        const GLuint i0 = idx[mode == GL_TRIANGLE_FAN ? 0 : k] - lo, i1 = idx[k + 1] - lo, i2 = idx[k + 2] - lo;
        area += 0.5f * std::fabs((x[i1] - x[i0]) * (y[i2] - y[i0]) - (x[i2] - x[i0]) * (y[i1] - y[i0]));
        for (const GLuint i : {i0, i1, i2}) {
            x0 = std::min(x0, x[i]);
            x1 = std::max(x1, x[i]);
            y0 = std::min(y0, y[i]);
            y1 = std::max(y1, y[i]);
        }
    }
    if (x1 - x0 < kWhole || y1 - y0 < kWhole || area < 2.0f) return false;
    g_result.hud_sheets++;
    g_result.drew = true;
    if (g_hud_sheets++ == 0) {
        TVR_LOG_LIMITED(3, kInfo, "gl: an interface sheet over the whole screen (program %u, %d indices) left out of the HUD",
                        p.name, static_cast<int>(count));
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The hooks

#define GL_THREAD_ONLY(...)          \
    if (!on_gl() || g_replaying) {   \
        return __VA_ARGS__;          \
    }

void h_glActiveTexture(GLenum unit) {
    glActiveTexture(unit);
    GL_THREAD_ONLY();
    g_state.active_unit = unit;
    g_units_used = std::max(g_units_used, std::min(kUnits, static_cast<int>(unit - GL_TEXTURE0) + 1));
    if (g_recording) rec2(kActiveTexture, unit);
}

void h_glBindTexture(GLenum target, GLuint tex) {
    glBindTexture(target, tex);
    GL_THREAD_ONLY();
    const int u = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
    if (u >= 0 && u < kUnits) {
        if (target == GL_TEXTURE_2D) g_state.tex2d[u] = tex;
        else if (target == GL_TEXTURE_CUBE_MAP) g_state.cube[u] = tex;
        else if (target == kTexture3D) g_state.tex3d[u] = tex;
        g_units_dirty |= 1u << u;
    }
    if (g_recording) rec2(kBindTexture, target, tex, static_cast<std::uint64_t>(texture_version(tex)));
}

void h_glBindBuffer(GLenum target, GLuint buffer) {
    glBindBuffer(target, buffer);
    GL_THREAD_ONLY();
    if (target == GL_ARRAY_BUFFER) g_state.array_buffer = buffer;
    else if (target == GL_ELEMENT_ARRAY_BUFFER) g_state.element_buffer = buffer;
    if (g_recording) rec_bind_buffer(target, buffer);
}

void leaving_framebuffer(GLuint fb);

void h_glBindFramebuffer(GLenum target, GLuint fb) {
    if (!on_gl() || g_replaying) {
        glBindFramebuffer(target, fb);
        return;
    }
    if (g_recording && target != GL_READ_FRAMEBUFFER && fb != g_state.draw_fb) {
        if (g_mv_game != 0 && g_state.draw_fb == g_mv_game) mv_leave();  // 0.6.9 (multiview R2): its layer unfolded first
        leaving_framebuffer(g_state.draw_fb);
    }
    bind_game_fb(target, fb);
    if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER) {
        g_state.draw_fb = fb;
        update_target_kind();
        if (g_recording) open_span();
    }
    if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER) g_state.read_fb = fb;
    if (g_recording) rec2(kBindFramebuffer, target, fb);
}

void h_glBindRenderbuffer(GLenum target, GLuint rb) {
    glBindRenderbuffer(target, rb);
    GL_THREAD_ONLY();
    g_state.renderbuffer = rb;
    if (g_recording) rec2(kBindRenderbuffer, target, rb);
}

void h_glBlendColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    glBlendColor(r, g, b, a);
    GL_THREAD_ONLY();
    g_state.blend_color[0] = r;
    g_state.blend_color[1] = g;
    g_state.blend_color[2] = b;
    g_state.blend_color[3] = a;
    if (g_recording) rec2(kBlendColor, fbits(r), fbits(g), fbits(b), fbits(a));
}

void h_glBlendEquationSeparate(GLenum rgb, GLenum alpha) {
    if (g_mask1 == 2 && on_gl()) g_mask1 = -1;  // 1.0.1 (mv_digits_state: the second colour's too now)
    glBlendEquationSeparate(rgb, alpha);
    GL_THREAD_ONLY();
    g_state.eq_rgb = rgb;
    g_state.eq_alpha = alpha;
    if (g_recording) rec2(kBlendEquationSep, rgb, alpha);
}
void h_glBlendEquation(GLenum mode) { h_glBlendEquationSeparate(mode, mode); }

void h_glBlendFuncSeparate(GLenum sr, GLenum dr, GLenum sa, GLenum da) {
    if (g_mask1 == 2 && on_gl()) g_mask1 = -1;  // 1.0.1 (mv_digits_state)
    glBlendFuncSeparate(sr, dr, sa, da);
    GL_THREAD_ONLY();
    g_state.src_rgb = sr;
    g_state.dst_rgb = dr;
    g_state.src_alpha = sa;
    g_state.dst_alpha = da;
    if (g_recording) rec2(kBlendFuncSep, sr, dr, sa, da);
}
void h_glBlendFunc(GLenum s, GLenum d) { h_glBlendFuncSeparate(s, d, s, d); }

void h_glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    glClearColor(r, g, b, a);
    GL_THREAD_ONLY();
    g_state.clear_color[0] = r;
    g_state.clear_color[1] = g;
    g_state.clear_color[2] = b;
    g_state.clear_color[3] = a;
    if (g_recording) rec2(kClearColor, fbits(r), fbits(g), fbits(b), fbits(a));
}

void h_glClearDepthf(GLfloat d) {
    glClearDepthf(d);
    GL_THREAD_ONLY();
    g_state.clear_depth = d;
    if (g_recording) rec2(kClearDepth, fbits(d));
}

void h_glClearStencil(GLint s) {
    glClearStencil(s);
    GL_THREAD_ONLY();
    g_state.clear_stencil = s;
    if (g_recording) rec2(kClearStencil, static_cast<std::uint64_t>(s));
}

void h_glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
    if (on_gl()) g_mask1 = -1;  // 1.0.1 (perf87)
    glColorMask(r, g, b, a);
    GL_THREAD_ONLY();
    g_state.color_mask[0] = r;
    g_state.color_mask[1] = g;
    g_state.color_mask[2] = b;
    g_state.color_mask[3] = a;
    if (g_recording) rec2(kColorMask, r, g, b, a);
}

void h_glCullFace(GLenum m) {
    glCullFace(m);
    GL_THREAD_ONLY();
    g_state.cull_face = m;
    if (g_recording) rec2(kCullFace, m);
}

void h_glDepthFunc(GLenum f) {
    glDepthFunc(f);
    GL_THREAD_ONLY();
    g_state.depth_func = f;
    if (g_recording) rec2(kDepthFunc, f);
}

void h_glDepthMask(GLboolean m) {
    glDepthMask(m);
    GL_THREAD_ONLY();
    g_state.depth_mask = m;
    if (g_recording) rec2(kDepthMask, m);
}

void h_glDepthRangef(GLfloat n, GLfloat f) {
    glDepthRangef(n, f);
    GL_THREAD_ONLY();
    g_state.depth_range[0] = n;
    g_state.depth_range[1] = f;
    if (g_recording) rec2(kDepthRange, fbits(n), fbits(f));
}

bool* cap_flag(GLenum cap) {
    switch (cap) {
        case GL_BLEND: return &g_state.blend;
        case GL_CULL_FACE: return &g_state.cull;
        case GL_DEPTH_TEST: return &g_state.depth_test;
        case GL_DITHER: return &g_state.dither;
        case GL_POLYGON_OFFSET_FILL: return &g_state.polygon_offset;
        case GL_SAMPLE_ALPHA_TO_COVERAGE: return &g_state.alpha_coverage;
        case GL_SAMPLE_COVERAGE: return &g_state.sample_coverage;
        case GL_SCISSOR_TEST: return &g_state.scissor_test;
        case GL_STENCIL_TEST: return &g_state.stencil_test;
        default: return nullptr;
    }
}

// The scissor for the replay: the game's own in real dots; a[4], while the eyes have areas: 1 and 8, with 2 its test on and
// 4 a picture of the scene's is drawn into (0: no areas, the scissor's box alone).
void record_scissor() {
    const Rect r = real_scissor();
    const auto u = [](int i) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(i)); };
    Cmd& c = rec(kScissor);
    c.a[0] = u(r.x), c.a[1] = u(r.y), c.a[2] = u(r.w), c.a[3] = u(r.h);
    c.a[4] = !g_area_on ? 0u : 9u | (g_state.scissor_test ? 2u : 0u) | (g_draw_scaled ? 4u : 0u);
}
void scissor_switched() {  // the game's scissor test on or off while the eyes have areas
    set_clip(g_state.scissor_test, real_scissor(), g_draw_scaled, 0);
    if (g_recording) record_scissor();
}

void h_glEnable(GLenum cap) {
    glEnable(cap);
    GL_THREAD_ONLY();
    if (cap == GL_BLEND) g_mask1 = -1;  // 1.0.1 (perf87)
    if (bool* f = cap_flag(cap)) *f = true;
    if (cap == GL_SCISSOR_TEST && g_area_on) return scissor_switched();
    if (g_recording) rec2(kEnable, cap);
}

void h_glDisable(GLenum cap) {
    glDisable(cap);
    GL_THREAD_ONLY();
    if (cap == GL_BLEND) g_mask1 = -1;  // 1.0.1 (perf87)
    if (bool* f = cap_flag(cap)) *f = false;
    if (cap == GL_SCISSOR_TEST && g_area_on) return scissor_switched();
    if (g_recording) rec2(kDisable, cap);
}

void h_glFrontFace(GLenum m) {
    glFrontFace(m);
    GL_THREAD_ONLY();
    g_state.front_face = m;
    if (g_recording) rec2(kFrontFace, m);
}

void h_glLineWidth(GLfloat w) {
    glLineWidth(w);
    GL_THREAD_ONLY();
    g_state.line_width = w;
    if (g_recording) rec2(kLineWidth, fbits(w));
}

void h_glPolygonOffset(GLfloat f, GLfloat u) {
    glPolygonOffset(f, u);
    GL_THREAD_ONLY();
    g_state.po_factor = f;
    g_state.po_units = u;
    if (g_recording) rec2(kPolygonOffset, fbits(f), fbits(u));
}

void h_glSampleCoverage(GLfloat v, GLboolean inv) {
    glSampleCoverage(v, inv);
    GL_THREAD_ONLY();
    g_state.coverage_value = v;
    g_state.coverage_invert = inv;
    if (g_recording) rec2(kSampleCoverage, fbits(v), inv);
}

void record_view() {
    const Rect v = real_viewport();
    const auto u = [](int i) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(i)); };
    rec2(kViewport, u(v.x), u(v.y), u(v.w), u(v.h));
    record_scissor();
}

void h_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) {
    if (!draw_dots_differ() || !on_gl() || g_replaying) glScissor(x, y, w, h);
    GL_THREAD_ONLY();
    g_state.scissor[0] = x;
    g_state.scissor[1] = y;
    g_state.scissor[2] = w;
    g_state.scissor[3] = h;
    const Rect r = real_scissor();  // (the replay gets the real dots as well)
    if (g_area_on) set_clip(g_state.scissor_test, r, g_draw_scaled, 0);
    else if (draw_dots_differ()) glScissor(r.x, r.y, r.w, r.h);
    if (g_recording) record_scissor();
}

void h_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) {
    if (!draw_dots_differ() || !on_gl() || g_replaying) glViewport(x, y, w, h);
    GL_THREAD_ONLY();
    g_state.viewport[0] = x;
    g_state.viewport[1] = y;
    g_state.viewport[2] = w;
    g_state.viewport[3] = h;
    const Rect r = real_viewport();
    if (draw_dots_differ()) glViewport(r.x, r.y, r.w, r.h);
    if (g_recording) rec2(kViewport, static_cast<std::uint64_t>(r.x), static_cast<std::uint64_t>(r.y), static_cast<std::uint64_t>(r.w), static_cast<std::uint64_t>(r.h));
}

template <typename F>
void stencil_faces(GLenum face, F f) {
    if (face == GL_FRONT || face == GL_FRONT_AND_BACK) f(g_state.front);
    if (face == GL_BACK || face == GL_FRONT_AND_BACK) f(g_state.back);
}

void h_glStencilFuncSeparate(GLenum face, GLenum func, GLint ref, GLuint mask) {
    glStencilFuncSeparate(face, func, ref, mask);
    GL_THREAD_ONLY();
    stencil_faces(face, [&](StencilFace& s) {
        s.func = func;
        s.ref = ref;
        s.mask = mask;
    });
    if (g_recording) rec2(kStencilFuncSep, face, func, static_cast<std::uint64_t>(ref), mask);
}
void h_glStencilFunc(GLenum func, GLint ref, GLuint mask) { h_glStencilFuncSeparate(GL_FRONT_AND_BACK, func, ref, mask); }

void h_glStencilMaskSeparate(GLenum face, GLuint mask) {
    glStencilMaskSeparate(face, mask);
    GL_THREAD_ONLY();
    stencil_faces(face, [&](StencilFace& s) { s.writemask = mask; });
    if (g_recording) rec2(kStencilMaskSep, face, mask);
}
void h_glStencilMask(GLuint mask) { h_glStencilMaskSeparate(GL_FRONT_AND_BACK, mask); }

void h_glStencilOpSeparate(GLenum face, GLenum sf, GLenum df, GLenum dp) {
    glStencilOpSeparate(face, sf, df, dp);
    GL_THREAD_ONLY();
    stencil_faces(face, [&](StencilFace& s) {
        s.sfail = sf;
        s.dpfail = df;
        s.dppass = dp;
    });
    if (g_recording) rec2(kStencilOpSep, face, sf, df, dp);
}
void h_glStencilOp(GLenum sf, GLenum df, GLenum dp) { h_glStencilOpSeparate(GL_FRONT_AND_BACK, sf, df, dp); }

void h_glPixelStorei(GLenum pname, GLint v) {
    glPixelStorei(pname, v);
    GL_THREAD_ONLY();
    if (pname == GL_PACK_ALIGNMENT) g_state.pack_alignment = v;
    if (pname == GL_UNPACK_ALIGNMENT) g_state.unpack_alignment = v;
    if (g_recording) rec2(kPixelStore, pname, static_cast<std::uint64_t>(v));
}

void h_glUseProgram(GLuint program) {
    if (g_lean && g_recording && on_gl() && !g_replaying) {  // 1.0.1 (perf87)
        g_state.program = program;
        g_cur_prog = program_for(program, false);
        g_prog_off = true;
        if (lean_defers(g_cur_prog)) g_lean_now.binds++;
        else lean_bind();
        rec2(kUseProgram, program);
        return;
    }
    glUseProgram(program);
    GL_THREAD_ONLY();
    g_prog_off = false;
    g_twin_bound = 0;
    g_state.program = program;
    g_cur_prog = program_for(program, false);
    if (g_recording) rec2(kUseProgram, program);
}

// 1.0.1 (item 72, gl/day_look.h): an hour's light. A tone the game gives a material is kept and the hour's goes to the driver,
// the records and both eyes' drawing instead: before anything else sees it.
const GLfloat* day_in(GLint loc, GLsizei n, int comps, const GLfloat* v, GLfloat* out) {
    if (!g_day.on || n != 1 || v == nullptr || !on_gl() || g_replaying || g_cur_prog == nullptr) return v;
    for (Program::DaySlot& s : g_cur_prog->day) {
        if (s.loc != loc) continue;
        for (int i = 0; i < comps; i++) s.raw[i] = out[i] = v[i];
        s.known = true;
        day::map(g_day.look, g_day.part, s.kind, s.raw, out);
        return out;
    }
    return v;
}

// Uniforms: every form becomes its vector form.
void h_glUniform1f(GLint l, GLfloat x) { if (!lean_uniform(kU1f, l, 1)) glUniform1f(l, x); GL_THREAD_ONLY(); const GLfloat v[1] = {x}; on_uniform(kU1f, l, 1, GL_FALSE, v); }
void h_glUniform2f(GLint l, GLfloat x, GLfloat y) { if (!lean_uniform(kU2f, l, 1)) glUniform2f(l, x, y); GL_THREAD_ONLY(); const GLfloat v[2] = {x, y}; on_uniform(kU2f, l, 1, GL_FALSE, v); }
void h_glUniform3f(GLint l, GLfloat x, GLfloat y, GLfloat z) { const GLfloat g[3] = {x, y, z}; GLfloat d[4]; const GLfloat* v = day_in(l, 1, 3, g, d); if (!lean_uniform(kU3f, l, 1)) glUniform3f(l, v[0], v[1], v[2]); GL_THREAD_ONLY(); on_uniform(kU3f, l, 1, GL_FALSE, v); }
void h_glUniform4f(GLint l, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { const GLfloat g[4] = {x, y, z, w}; GLfloat d[4]; const GLfloat* v = day_in(l, 1, 4, g, d); if (!lean_uniform(kU4f, l, 1)) glUniform4f(l, v[0], v[1], v[2], v[3]); GL_THREAD_ONLY(); on_uniform(kU4f, l, 1, GL_FALSE, v); }
void h_glUniform1i(GLint l, GLint x) { if (!lean_uniform(kU1i, l, 1)) glUniform1i(l, x); GL_THREAD_ONLY(); const GLint v[1] = {x}; on_uniform(kU1i, l, 1, GL_FALSE, v); }
void h_glUniform2i(GLint l, GLint x, GLint y) { if (!lean_uniform(kU2i, l, 1)) glUniform2i(l, x, y); GL_THREAD_ONLY(); const GLint v[2] = {x, y}; on_uniform(kU2i, l, 1, GL_FALSE, v); }
void h_glUniform3i(GLint l, GLint x, GLint y, GLint z) { if (!lean_uniform(kU3i, l, 1)) glUniform3i(l, x, y, z); GL_THREAD_ONLY(); const GLint v[3] = {x, y, z}; on_uniform(kU3i, l, 1, GL_FALSE, v); }
void h_glUniform4i(GLint l, GLint x, GLint y, GLint z, GLint w) { if (!lean_uniform(kU4i, l, 1)) glUniform4i(l, x, y, z, w); GL_THREAD_ONLY(); const GLint v[4] = {x, y, z, w}; on_uniform(kU4i, l, 1, GL_FALSE, v); }
void h_glUniform1fv(GLint l, GLsizei n, const GLfloat* v) { if (!lean_uniform(kU1f, l, n)) glUniform1fv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU1f, l, n, GL_FALSE, v); }
void h_glUniform2fv(GLint l, GLsizei n, const GLfloat* v) { if (!lean_uniform(kU2f, l, n)) glUniform2fv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU2f, l, n, GL_FALSE, v); }
void h_glUniform3fv(GLint l, GLsizei n, const GLfloat* v) { GLfloat d[4]; v = day_in(l, n, 3, v, d); if (!lean_uniform(kU3f, l, n)) glUniform3fv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU3f, l, n, GL_FALSE, v); }
void h_glUniform4fv(GLint l, GLsizei n, const GLfloat* v) { GLfloat d[4]; v = day_in(l, n, 4, v, d); if (!lean_uniform(kU4f, l, n)) glUniform4fv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU4f, l, n, GL_FALSE, v); }
void h_glUniform1iv(GLint l, GLsizei n, const GLint* v) { if (!lean_uniform(kU1i, l, n)) glUniform1iv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU1i, l, n, GL_FALSE, v); }
void h_glUniform2iv(GLint l, GLsizei n, const GLint* v) { if (!lean_uniform(kU2i, l, n)) glUniform2iv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU2i, l, n, GL_FALSE, v); }
void h_glUniform3iv(GLint l, GLsizei n, const GLint* v) { if (!lean_uniform(kU3i, l, n)) glUniform3iv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU3i, l, n, GL_FALSE, v); }
void h_glUniform4iv(GLint l, GLsizei n, const GLint* v) { if (!lean_uniform(kU4i, l, n)) glUniform4iv(l, n, v); GL_THREAD_ONLY(); on_uniform(kU4i, l, n, GL_FALSE, v); }
void h_glUniformMatrix2fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v) { if (!lean_uniform(kM2, l, n)) glUniformMatrix2fv(l, n, t, v); GL_THREAD_ONLY(); on_uniform(kM2, l, n, t, v); }
void h_glUniformMatrix3fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v) { if (!lean_uniform(kM3, l, n)) glUniformMatrix3fv(l, n, t, v); GL_THREAD_ONLY(); on_uniform(kM3, l, n, t, v); }
void h_glUniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat* v) { if (!lean_uniform(kM4, l, n)) glUniformMatrix4fv(l, n, t, v); GL_THREAD_ONLY(); on_uniform(kM4, l, n, t, v); }

void on_generic(GLuint i, float x, float y, float z, float w) {
    if (i < kAttribs) {
        float* g = g_state.attrib[i].generic;
        g[0] = x;
        g[1] = y;
        g[2] = z;
        g[3] = w;
        g_attribs_used = std::max(g_attribs_used, static_cast<int>(i) + 1);
    }
    if (g_recording) {
        Cmd& c = rec(kVertexAttrib4);
        c.a[0] = i;
        c.a[1] = fbits(x);
        c.a[2] = fbits(y);
        c.a[3] = fbits(z);
        c.a[4] = fbits(w);
    }
}
void h_glVertexAttrib1f(GLuint i, GLfloat x) { glVertexAttrib1f(i, x); GL_THREAD_ONLY(); on_generic(i, x, 0, 0, 1); }
void h_glVertexAttrib2f(GLuint i, GLfloat x, GLfloat y) { glVertexAttrib2f(i, x, y); GL_THREAD_ONLY(); on_generic(i, x, y, 0, 1); }
void h_glVertexAttrib3f(GLuint i, GLfloat x, GLfloat y, GLfloat z) { glVertexAttrib3f(i, x, y, z); GL_THREAD_ONLY(); on_generic(i, x, y, z, 1); }
void h_glVertexAttrib4f(GLuint i, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { glVertexAttrib4f(i, x, y, z, w); GL_THREAD_ONLY(); on_generic(i, x, y, z, w); }
void h_glVertexAttrib1fv(GLuint i, const GLfloat* v) { glVertexAttrib1fv(i, v); GL_THREAD_ONLY(); on_generic(i, v[0], 0, 0, 1); }
void h_glVertexAttrib2fv(GLuint i, const GLfloat* v) { glVertexAttrib2fv(i, v); GL_THREAD_ONLY(); on_generic(i, v[0], v[1], 0, 1); }
void h_glVertexAttrib3fv(GLuint i, const GLfloat* v) { glVertexAttrib3fv(i, v); GL_THREAD_ONLY(); on_generic(i, v[0], v[1], v[2], 1); }
void h_glVertexAttrib4fv(GLuint i, const GLfloat* v) { glVertexAttrib4fv(i, v); GL_THREAD_ONLY(); on_generic(i, v[0], v[1], v[2], v[3]); }

void h_glVertexAttribPointer(GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* ptr) {
    glVertexAttribPointer(i, size, type, norm, stride, ptr);
    GL_THREAD_ONLY();
    if (i < kAttribs) {
        AttribState& a = g_state.attrib[i];
        a.size = size;
        a.type = type;
        a.normalized = norm;
        a.stride = stride;
        a.pointer = ptr;
        a.buffer = g_state.array_buffer;
        g_attribs_used = std::max(g_attribs_used, static_cast<int>(i) + 1);
    }
    if (g_recording) {
        Cmd& c = rec(kAttribPointer);
        c.a[0] = i;
        c.a[1] = static_cast<std::uint64_t>(size);
        c.a[2] = type;
        c.a[3] = norm;
        c.a[4] = static_cast<std::uint64_t>(stride);
        c.a[5] = reinterpret_cast<std::uintptr_t>(ptr);
    }
}

void h_glEnableVertexAttribArray(GLuint i) {
    glEnableVertexAttribArray(i);
    GL_THREAD_ONLY();
    if (i < kAttribs) {
        g_state.attrib[i].enabled = true;
        g_attribs_used = std::max(g_attribs_used, static_cast<int>(i) + 1);
    }
    if (g_recording) rec2(kEnableAttrib, i);
}

void h_glDisableVertexAttribArray(GLuint i) {
    glDisableVertexAttribArray(i);
    GL_THREAD_ONLY();
    if (i < kAttribs) g_state.attrib[i].enabled = false;
    if (g_recording) rec2(kDisableAttrib, i);
}

void h_glTexParameteri(GLenum t, GLenum p, GLint v) {
    const bool changes = !on_gl() || g_replaying || before_texture_parameter(t, p, v);
    glTexParameteri(t, p, v);
    GL_THREAD_ONLY();
    const bool kept = after_texture_parameter(t, p, static_cast<float>(v));  // 0.6.8 (perf44): anisotropic filtering
    if (g_recording && changes && kept) rec2(kTexParami, t, p, static_cast<std::uint64_t>(v));
}
void h_glTexParameterf(GLenum t, GLenum p, GLfloat v) {
    const bool changes = !on_gl() || g_replaying || before_texture_parameter(t, p, static_cast<GLint>(v));
    glTexParameterf(t, p, v);
    GL_THREAD_ONLY();
    const bool kept = after_texture_parameter(t, p, v);  // 0.6.8 (perf44): anisotropic filtering
    if (g_recording && changes && kept) rec2(kTexParamf, t, p, fbits(v));
}
void h_glTexParameteriv(GLenum t, GLenum p, const GLint* v) {
    const bool changes = !on_gl() || g_replaying || before_texture_parameter(t, p, v[0]);
    glTexParameteriv(t, p, v);
    GL_THREAD_ONLY();
    const bool kept = after_texture_parameter(t, p, static_cast<float>(v[0]));  // 0.6.8 (perf44): anisotropic filtering
    if (g_recording && changes && kept) {
        Cmd& c = rec(kTexParamiv);
        c.a[0] = t;
        c.a[1] = p;
        c.p = copy_blob(v, p == 0x1004 ? 16 : 4);
    }
}
void h_glTexParameterfv(GLenum t, GLenum p, const GLfloat* v) {
    const bool changes = !on_gl() || g_replaying || before_texture_parameter(t, p, static_cast<GLint>(v[0]));
    glTexParameterfv(t, p, v);
    GL_THREAD_ONLY();
    const bool kept = after_texture_parameter(t, p, v[0]);  // 0.6.8 (perf44): anisotropic filtering
    if (g_recording && changes && kept) {
        Cmd& c = rec(kTexParamfv);
        c.a[0] = t;
        c.a[1] = p;
        c.p = copy_blob(v, p == 0x1004 ? 16 : 4);
    }
}

void h_glClear(GLbitfield mask) {
    // 0.6.9 (multiview R2): in the scene's layers, both eyes' cleared at once (a whole clear starts them: mv_clear)
    const bool mv = g_mv_game != 0 && g_recording && on_gl() && !g_replaying && mv_clear(mask);
    if (mv) mv_packed_clear(mask, -1.0f, g_state.depth_mask);  // 0.6.11 (kMvPacked): its depth's digits too, never its colour
    glClear(mask);
    GL_THREAD_ONLY();
    if (g_state.draw_fb == 0) {
        g_result.drew = true;
        if (g_mode == Mode::kStereo && (mask & GL_STENCIL_BUFFER_BIT) != 0 && g_fbo[kHud] != 0) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_fbo[kHud]);
            if (g_draw_scaled) {
                set_clip(g_state.scissor_test,
                         {g_state.scissor[0], g_state.scissor[1], g_state.scissor[2], g_state.scissor[3]}, false, 0);
            }
            glClear(GL_STENCIL_BUFFER_BIT);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, real_fb(0));
            if (g_draw_scaled) set_real_view();
        }
    }
    // 0.6.9 (selfie_live): the depth the scene starts from (the selfie lens's picture is cleared to it)
    if ((mask & GL_DEPTH_BUFFER_BIT) != 0 && g_fov.scene_valid && g_state.draw_fb == g_fov.scene) {
        g_sl.scene_clear = g_state.clear_depth;
    }
    if (g_recording) {
        rec2(kClear, mask);
        if (mv) g_cmds.back().flags |= kFlagMv;
    }
}

// 1.0.1 (gl_layer.h small_draws_next; the owner's white triangle): one camera draw of the frame asked for, as the game gave it
SmallDraws g_small;
bool g_small_next = false;
long g_small_frame = -1;
constexpr GLsizei kSmallMostCount = 2400;
std::chrono::steady_clock::duration g_small_spent{};  // the frame's time in note_small
void note_small(const Program& p, GLenum mode, GLint first, GLsizei count, GLenum type, const void* indices, bool indexed) {
    const int order = g_small.draws++;
    if (count < 3 || count > kSmallMostCount || p.ui || !g_corr_cam_valid || g_small.found.size() >= 64) return;
    if (p.bones_loc >= 0) {
        g_small.skinned++;
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (order == 0) g_small_spent = {};
    if (g_small_spent > std::chrono::microseconds(2500)) {  // (never a long frame: the rest of it not read)
        g_small.unread++;
        return;
    }
    struct Spent {
        std::chrono::steady_clock::time_point from;
        ~Spent() { g_small_spent += std::chrono::steady_clock::now() - from; }
    } spent{now};
    const auto mat = [&](GLint at, Mat4& m) {
        if (at < 0 || static_cast<size_t>(at) >= p.uniforms.size()) return false;
        const UniformRec& u = p.uniforms[static_cast<size_t>(at)];
        if (u.fn != kM4 || u.data.size() < 16) return false;
        std::memcpy(m.m, u.data.data(), 64);
        if (u.transpose) {
            for (int i = 0; i < 4; i++) {
                for (int j = i + 1; j < 4; j++) std::swap(m.m[i * 4 + j], m.m[j * 4 + i]);
            }
        }
        return true;
    };
    Mat4 world = Mat4::identity(), clip;
    const bool placed = mat(p.world_loc, world);
    if (placed && (world.m[12] != 0 || world.m[13] != 0 || world.m[14] != 0)) {
        float v[3];  // (its place in the view: further than 25 m, the city's, not read)
        for (int i = 0; i < 3; i++) {
            v[i] = g_corr_cam.view.at(i, 0) * world.m[12] + g_corr_cam.view.at(i, 1) * world.m[13] +
                   g_corr_cam.view.at(i, 2) * world.m[14] + g_corr_cam.view.at(i, 3);
        }
        if (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 2500.0f * 2500.0f) return;
    }
    GLint loc = p.lens_pos_attr >= 0 ? p.lens_pos_attr : p.obj_pos_attr;
    if (loc < 0) loc = glGetAttribLocation(p.name, "position");
    if (loc < 0) loc = glGetAttribLocation(p.name, "Position");
    GLuint lo = static_cast<GLuint>(first), hi = static_cast<GLuint>(first + count - 1);
    bool ok = loc >= 0 && loc < kAttribs;
    if (ok && indexed && g_state.element_buffer == 0) {
        ok = indices != nullptr;
        if (ok) client_index_range(indices, type, count, lo, hi);
    } else if (ok && indexed) {
        ok = index_range(g_state.element_buffer, type, count, reinterpret_cast<std::uintptr_t>(indices), lo, hi);
    }
    std::vector<GLuint> verts;
    std::vector<float> pos;
    if (ok && hi >= lo && hi - lo < 8192u) {
        const GLuint step = std::max<GLuint>(1, (hi - lo + 1) / 96);
        for (GLuint k = lo; k <= hi && k >= lo; k += step) verts.push_back(k);
        ok = read_attrib(loc, verts, lo, hi, 3, pos);
    } else {
        ok = false;
    }
    if (!ok || verts.empty()) {
        g_small.unread++;
        return;
    }
    g_small.read++;
    const Mat4 vp = g_corr_cam.projection * g_corr_cam.view;
    if (placed || !mat(p.wvp_loc, clip)) clip = vp * world;  // (no matrix of its own: its vertices are in the world)
    float least[3] = {1e30f, 1e30f, 1e30f}, most[3] = {-1e30f, -1e30f, -1e30f}, box[4] = {1e30f, 1e30f, -1e30f, -1e30f};
    float near_w = 1e30f;
    for (size_t k = 0; k < verts.size(); k++) {
        const float q[4] = {pos[k * 3], pos[k * 3 + 1], pos[k * 3 + 2], 1.0f};
        float c[4] = {0, 0, 0, 0};
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) c[i] += clip.at(i, j) * q[j];
        }
        for (int i = 0; i < 3; i++) {
            const float w = world.at(i, 0) * q[0] + world.at(i, 1) * q[1] + world.at(i, 2) * q[2] + world.at(i, 3);
            least[i] = std::min(least[i], w), most[i] = std::max(most[i], w);
        }
        if (!(c[3] > 0.01f)) return;  // (a part of it behind the eyes: no small thing before them)
        near_w = std::min(near_w, c[3]);
        box[0] = std::min(box[0], c[0] / c[3]), box[2] = std::max(box[2], c[0] / c[3]);
        box[1] = std::min(box[1], c[1] / c[3]), box[3] = std::max(box[3], c[1] / c[3]);
    }
    SmallDraw d;
    d.x = 0.5f * (box[0] + box[2]), d.y = 0.5f * (box[1] + box[3]);
    d.wide = box[2] - box[0], d.high = box[3] - box[1];
    const float up = g_corr_cam.projection.at(1, 1) < 0 ? -d.y : d.y;  // (a camera whose picture is the other way up)
    if (!std::isfinite(d.x + d.y + d.wide + d.high) || std::fabs(d.x) > 0.4f || up < -0.15f || up > 1.0f || d.wide > 0.2f ||
        d.high > 0.2f) {
        return;
    }
    d.program = p.name, d.mode = mode, d.count = count, d.order = order;
    d.ahead = near_w;
    const float s[3] = {most[0] - least[0], most[1] - least[1], most[2] - least[2]};
    d.size = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    for (int i = 0; i < 3; i++) d.at[i] = 0.5f * (least[i] + most[i]);
    if (g_hide[3] > 0) {
        const float t[3] = {d.at[0] - g_hide[0], d.at[1] - g_hide[1], d.at[2] - g_hide[2]};
        d.head = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    }
    d.reflective = p.hide_loc >= 0, d.outline = p.outline_cpu;
    d.blend = g_state.blend, d.src = g_state.src_rgb, d.dst = g_state.dst_rgb;
    d.depth_test = g_state.depth_test, d.depth_write = g_state.depth_mask != GL_FALSE, d.depth_func = g_state.depth_func;
    d.cull = g_state.cull, d.framebuffer = g_state.draw_fb;
    int n = 0;
    for (const GLint l : p.sampler_locs) {
        if (n >= 3 || l < 0 || static_cast<size_t>(l) >= p.uniforms.size()) continue;
        const UniformRec& u = p.uniforms[static_cast<size_t>(l)];
        const GLuint unit = u.fn == kU1i && !u.data.empty() ? u.data[0] : 0;
        if (unit >= static_cast<GLuint>(kUnits) || g_state.tex2d[unit] == 0) continue;
        d.tex[n] = g_state.tex2d[unit];
        const auto it = g_tex_size.find(d.tex[n]);
        if (it != g_tex_size.end()) d.tex_w[n] = it->second.first, d.tex_h[n] = it->second.second;
        n++;
    }
    g_small.found.push_back(d);
}

void h_glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    if (!on_gl() || g_replaying) {
        glDrawArrays(mode, first, count);
        return;
    }
    if (!lean_defers(g_cur_prog)) lean_real(g_cur_prog);  // 1.0.1 (perf87)
    if (!g_in_frame) {
        if (g_cur_prog != nullptr) set_corr(*g_cur_prog, -1);
        if (g_cur_prog != nullptr) crop_centre(*g_cur_prog, -1, centre_record(*g_cur_prog));  // 0.6.9 (R3)
        glDrawArrays(mode, first, count);
        return;
    }
    Program* p = g_cur_prog;
    if (g_state.draw_fb == 0 && p != nullptr && p->ui && missing_ui_image(*p, count)) return;
    if (g_mode == Mode::kStereo && g_state.draw_fb == 0 && p != nullptr && p->ui) {
        if (hud_sheet(*p, mode, first, count, 0, nullptr, false)) return;
        set_corr(*p, -1);
        draw_to_hud([&] { glDrawArrays(mode, first, count); });
        return;
    }
    if (g_mode == Mode::kFlat && g_state.draw_fb == 0 && p != nullptr && p->ui && count > 0) g_result.flat_ui_draws++;
    const ChipReads chip_reads;  // 1.0.1 (scene_msaa)
    const std::uint16_t flags = before_draw(count);
    if (g_small_frame == g_frame && (flags & kFlagCorr) != 0 && p != nullptr) note_small(*p, mode, first, count, 0, nullptr, false);  // 1.0.1
    // 0.6.9 (multiview R2): both eyes at once (the twin's first draw failing: drawn again for the left eye alone)
    const bool at_once = g_mv_game != 0 && g_recording && count > 0 && mv_draw(p, flags, 0);
    if (!at_once) lean_unmade(p, 0);  // 1.0.1 (perf87)
    glDrawArrays(mode, first, count);
    const bool mv = at_once && mv_drawn(p);
    if (at_once && !mv) lean_unmade(p, 0);
    if (at_once && !mv) glDrawArrays(mode, first, count);
    if (g_recording && count > 0) {
        mark_used();
        if (has_client_arrays()) {
            // 0.6.10: drawn at once, the replay leaves it out: nothing to copy for it
            if (mv) g_client_skipped_bytes += client_array_bytes(first, first + count - 1);
            else copy_client_arrays(first, first + count - 1);
        }
        Cmd& c = rec(kDrawArrays);
        c.flags = flags | (mv ? kFlagMv : 0);
        c.n = (flags & kFlagCorr) != 0 ? corr_version() : 0;
        c.a[0] = mode;
        c.a[1] = static_cast<std::uint64_t>(first);
        c.a[2] = static_cast<std::uint64_t>(count);
        note_span_draw(flags);
        if (g_obj_on && (flags & kFlagCorr) != 0 && p != nullptr) {  // 0.6.9 (warp_objects)
            capture_object(*p, mode, first, count, 0, nullptr, false);
        }
    }
}

// The game's colored_vp.glsl places each vertex with wvp * sum(weights * bones * xyz).
// Reuse that very draw's program, depth encoding, light and culling, with world positions
// on a unit bone. Only the known depth map seen by the camera last frame qualifies.
// This command is inside the original span: replayed if split, skipped if shared.
void draw_shadow_phone(const Program& p) {
    if ((!phone_ready && mask_cast.empty()) || phone_cast == g_frame || !p.caster_layout || !sun_depth ||
        sun_frame + 1 != g_frame || g_target_screen_like || !g_state.depth_test ||
        !g_state.depth_mask || g_state.stencil_test || g_state.blend || !g_state.draw_fb) return;
    auto it = g_fbos.find(g_state.draw_fb);
    if (it == g_fbos.end()) return;
    const auto& depth = it->second.att[kAttDepth];
    if (depth.kind != GL_TEXTURE || depth.name != sun_depth || size_t(p.mask_loc)>=p.uniforms.size()) return;
    const auto& mask=p.uniforms[p.mask_loc];
    float first=0;
    if (mask.fn!=kU4f || mask.data.size()<4 || mask.count!=1) return;
    std::memcpy(&first,mask.data.data(),4);
    if (first!=1 || p.mv_vs.find("BoneMatrices[index] * vec4(position.xyz, 1)") == std::string::npos ||
        p.mv_vs.find("wvp*vec4(locP, 1.0)") == std::string::npos) return;
    const GLint at[]={p.pos_attr,p.slot_attr,p.weight_attr};
    for (GLint index : at) if (index < 0 || index >= kAttribs) return;
    GLint vao=0; glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
    if (vao != 0) return;
    for (int i=0;i<kAttribs;i++) {
        if (g_state.attrib[i].enabled != (i==at[0] || i==at[1] || i==at[2])) return;
    }
    const AttribState saved[]={g_state.attrib[at[0]],g_state.attrib[at[1]],g_state.attrib[at[2]]};
    const GLuint old=g_state.array_buffer;
    constexpr int faces[]={0,2,3,0,3,1,4,5,7,4,7,6,0,4,6,0,6,2,1,3,7,1,7,5,0,1,5,0,5,4,2,6,7,2,7,3};
    for (int i=0;i<36;i++) {
        std::memcpy(phone_mesh[i].xyz,phone_world[faces[i]],12);
        phone_mesh[i].weights[0]=1;
    }
    const ShadowVertex* cast=phone_mesh;  // 1.0.1 (item 57): the held mask too, in the same draw
    GLsizei corners=36;
    if (!mask_cast.empty()) {
        mask_cast_now=mask_cast;
        if (phone_ready) mask_cast_now.insert(mask_cast_now.end(),phone_mesh,phone_mesh+36);
        cast=mask_cast_now.data();
        corners=static_cast<GLsizei>(mask_cast_now.size());
    }
    // Storage stays live until the next frame. The enclosing unpose_skin restores
    // the original palette immediately after these commands, including on replay.
    phone_cast=g_frame;
    const auto id=Mat4::identity();
    glUniformMatrix4fv(p.bones_loc,1,GL_FALSE,id.m);
    rec_bones(p.bones_loc,1,id.m);
    h_glBindBuffer(GL_ARRAY_BUFFER,0);
    h_glVertexAttribPointer(at[0],3,GL_FLOAT,GL_FALSE,sizeof(ShadowVertex),cast->xyz);
    h_glVertexAttribPointer(at[1],4,GL_FLOAT,GL_FALSE,sizeof(ShadowVertex),cast->indices);
    h_glVertexAttribPointer(at[2],4,GL_FLOAT,GL_FALSE,sizeof(ShadowVertex),cast->weights);
    glDrawArrays(GL_TRIANGLES,0,corners);
    Cmd& c=rec(kDrawArrays);
    c.flags=0; c.n=0; c.a[0]=GL_TRIANGLES; c.a[1]=0; c.a[2]=static_cast<std::uint64_t>(corners);
    for(int i=0;i<3;i++) {
        const auto& a=saved[i];
        h_glBindBuffer(GL_ARRAY_BUFFER,a.buffer);
        h_glVertexAttribPointer(at[i],a.size,a.type,a.normalized,a.stride,a.pointer);
    }
    h_glBindBuffer(GL_ARRAY_BUFFER,old);
    TVR_LOG_LIMITED(1,kInfo,"gl: phone in the hand shadow, depth %u program %u",sun_depth,p.name);
}

void h_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices);
void h_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
void h_glTexImage2D(GLenum t, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void* data);
void h_glCompressedTexImage2D(GLenum t, GLint level, GLenum ifmt, GLsizei w, GLsizei h, GLint border, GLsizei bytes, const void* data);
void h_glDeleteBuffers(GLsizei n, const GLuint* names);
void h_glDeleteTextures(GLsizei n, const GLuint* names);
#include "gl/roster_draw.inl"  // 1.0.1 (item 62)
#include "gl/wings_draw.inl"   // 1.0.1 (item 67)

void h_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if (!on_gl() || g_replaying) {
        glDrawElements(mode, count, type, indices);
        return;
    }
    if (!lean_defers(g_cur_prog)) lean_real(g_cur_prog);  // 1.0.1 (perf87)
    if (!g_in_frame) {
        if (g_cur_prog != nullptr) set_corr(*g_cur_prog, -1);
        if (g_cur_prog != nullptr) crop_centre(*g_cur_prog, -1, centre_record(*g_cur_prog));  // 0.6.9 (R3)
        glDrawElements(mode, count, type, indices);
        return;
    }
    Program* p = g_cur_prog;
    if (g_state.draw_fb == 0 && p != nullptr && p->ui && missing_ui_image(*p, count)) return;
    if (g_mode == Mode::kStereo && g_state.draw_fb == 0 && p != nullptr && p->ui) {
        if (hud_sheet(*p, mode, 0, count, type, indices, true)) return;
        set_corr(*p, -1);
        draw_to_hud([&] { glDrawElements(mode, count, type, indices); });
        return;
    }
    if (g_mode == Mode::kFlat && g_state.draw_fb == 0 && p != nullptr && p->ui && count > 0) g_result.flat_ui_draws++;
    if (g_wings.live && !g_ro_now.in && p != nullptr && count > 0) wings_draw(*p, mode, count, type, indices);  // 1.0.1 (item 67)
    if (g_ro.live && !g_ro_now.in && p != nullptr && count > 0 && roster_draw(*p, mode, count, type, indices)) return;  // 1.0.1 (item 62)
    const ChipReads chip_reads;  // 1.0.1 (scene_msaa)
    const std::uint16_t flags = before_draw(count);
    g_sl_pal_n = 0;  // (0.6.9 selfie_live: pose_skin says when this draw is his)
    const GLsizei posed = g_recording && g_mode == Mode::kStereo && p != nullptr && count > 0
                              ? pose_skin(*p, count, type, indices, (flags & kFlagCorr) != 0)
                              : 0;
    // 0.6.9 (selfie_live) a frame held for the selfie's backdrop (hold_without_him): his own camera draws left out (his
    // mask's lenses and their outline: the VR side's hide sphere and lens ball round his head, as in the eyes' frames)
    if (g_sl.without_frame == g_frame && g_hold_frame == g_frame && (flags & kFlagCorr) != 0 && g_sl_pal_n > 0) {
        if (posed > 0) unpose_skin(*p, posed);
        g_sl.left_out++;
        return;
    }
    // 0.6.11 (v68): first person, his mask's lens left out of both eyes WHOLE (never a piece past the ball); the selfie lens's
    // own picture keeps it (lens_keep)
    if ((flags & kFlagCorr) != 0 && p != nullptr && count > 0 && lens_left_out(*p, count, type, indices)) {
        if (posed > 0) unpose_skin(*p, posed);
        if (g_recording) lens_keep(*p, mode, count, type, indices);
        return;
    }
    if (g_small_frame == g_frame && (flags & kFlagCorr) != 0 && p != nullptr) note_small(*p, mode, 0, count, type, indices, true);  // 1.0.1
    // 0.6.9 (multiview R2): both eyes at once (the game's program back before its palette is: unpose_skin)
    const bool at_once = g_mv_game != 0 && g_recording && count > 0 && mv_draw(p, flags, posed);
    if (!at_once) lean_unmade(p, posed);  // 1.0.1 (perf87)
    glDrawElements(mode, count, type, indices);
    const bool mv = at_once && mv_drawn(p);
    if (at_once && !mv) lean_unmade(p, posed);
    if (at_once && !mv) glDrawElements(mode, count, type, indices);  // (the twin failed: the left eye's alone)
    if (!g_recording || count <= 0) {
        return;
    }
    struct Unpose {
        const Program* p;
        GLsizei n;
        ~Unpose() {
            if (n > 0) unpose_skin(*p, n);
        }
    } unpose{p, posed};
    mark_used();
    const void* replay_indices = indices;
    const bool client_indices = g_state.element_buffer == 0 && indices != nullptr;
    if (mv && has_client_arrays()) {
        // 0.6.10: drawn at once, the replay leaves it out (kFlagMv): no copies of its arrays or indices, no index scan
        // (its range counted from the indices only where they are in a buffer of the layer's knowing: not read back)
        g_client_skipped_bytes += static_cast<double>(count) * static_cast<double>(type_size(type));
        g_client_skipped++;
    } else if (mv && client_indices) {
        g_client_skipped_bytes += static_cast<double>(count) * static_cast<double>(type_size(type));
    } else if (client_indices) {
        const size_t bytes = static_cast<size_t>(count) * type_size(type);
        replay_indices = copy_blob(indices, bytes);
        if (has_client_arrays()) {
            GLuint lo = 0, hi = 0;
            client_index_range(indices, type, count, lo, hi);
            copy_client_arrays(static_cast<GLint>(lo), static_cast<GLint>(hi));
        }
    } else if (g_state.element_buffer != 0 && has_client_arrays()) {
        GLuint lo = 0, hi = 0;
        if (index_range(g_state.element_buffer, type, count, reinterpret_cast<std::uintptr_t>(indices), lo, hi)) {
            copy_client_arrays(static_cast<GLint>(lo), static_cast<GLint>(hi));
        } else {
            g_unknown_ranges++;
        }
    }
    Cmd& c = rec(kDrawElements);
    c.flags = flags | (mv ? kFlagMv : 0);
    c.n = (flags & kFlagCorr) != 0 ? corr_version() : 0;
    c.a[0] = mode;
    c.a[1] = static_cast<std::uint64_t>(count);
    c.a[2] = type;
    c.a[3] = reinterpret_cast<std::uintptr_t>(replay_indices);
    note_span_draw(flags);
    if (posed > 0 && !(flags & kFlagCorr) && !at_once) draw_shadow_phone(*p);
    // 0.6.9 (warp_objects): never his posed body (first person: SpaceWarp's limbs move it)
    if (g_obj_on && (flags & kFlagCorr) != 0 && posed == 0 && p != nullptr) capture_object(*p, mode, 0, count, type, indices, true);
    if ((flags & kFlagCorr) != 0 && p != nullptr) lens_keep(*p, mode, count, type, indices);  // 0.6.9 (selfie_live)
}

void h_glCopyTexImage2D(GLenum t, GLint level, GLenum fmt, GLint x, GLint y, GLsizei w, GLsizei h, GLint border) {
    if (!on_gl() || g_replaying) {
        glCopyTexImage2D(t, level, fmt, x, y, w, h, border);
        return;
    }
    if (g_mv_game != 0 && g_recording) mv_copied(bound_texture(t));  // 0.6.9 (multiview R2)
    before_texture_write(t);
    if (g_recording) g_frame_targets.insert(bound_texture(t));
    const int u = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
    if (t == GL_TEXTURE_2D && level == 0 && u >= 0 && u < kUnits) {
        const GLuint tex = g_state.tex2d[u];
        g_tex_size[tex] = {w, h};
        g_blank_tex.erase(tex);
        g_scaled_tex.erase(tex);
        if (fb_scaled(g_state.read_fb)) {  // the same part of the picture, in its real dots
            if (w == g_game_w && h == g_game_h) g_scaled_tex.insert(tex);
            const Rect r = to_scene(true, {x, y, w, h});
            x = r.x;
            y = r.y;
            w = r.w;
            h = r.h;
        }
    }
    glCopyTexImage2D(t, level, fmt, x, y, w, h, border);
    note_texture_level(t, level, {w, h, fmt, fmt, GL_UNSIGNED_BYTE, 0});
    if (g_recording) {
        const GLint g[8] = {static_cast<GLint>(t), level, static_cast<GLint>(fmt), x, y, w, h, border};
        Cmd& c = rec(kCopyTexImage);
        c.p = copy_blob(g, sizeof g);
    }
}

void h_glCopyTexSubImage2D(GLenum t, GLint level, GLint xo, GLint yo, GLint x, GLint y, GLsizei w, GLsizei h) {
    if (!on_gl() || g_replaying) {
        glCopyTexSubImage2D(t, level, xo, yo, x, y, w, h);
        return;
    }
    if (g_mv_game != 0 && g_recording) mv_copied(bound_texture(t));  // 0.6.9 (multiview R2)
    before_texture_write(t);
    if (g_recording) g_frame_targets.insert(bound_texture(t));
    const int u = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
    if (reshaped() && t == GL_TEXTURE_2D && u >= 0 && u < kUnits) {
        const GLuint tex = g_state.tex2d[u];
        const bool from = fb_scaled(g_state.read_fb);
        if (from) scale_drawn_texture(tex, t, level);
        const bool to = g_scaled_tex.count(tex) != 0;
        if (from && to) {
            const Rect a = to_scene(true, {x, y, w, h}), b = to_scene(true, {xo, yo, w, h});
            x = a.x;
            y = a.y;
            xo = b.x;
            yo = b.y;
            w = std::min(a.w, b.w);
            h = std::min(a.h, b.h);
        } else if (from != to) {
            TVR_LOG_LIMITED(3, kWarn, "gl: a copy between a surface at the scene's size and one that is not (%dx%d into "
                            "texture %u): a part of it is off", w, h, tex);
        }
    }
    glCopyTexSubImage2D(t, level, xo, yo, x, y, w, h);
    if (g_recording) {
        const GLint g[8] = {static_cast<GLint>(t), level, xo, yo, x, y, w, h};
        Cmd& c = rec(kCopyTexSubImage);
        c.p = copy_blob(g, sizeof g);
    }
}

void h_glGenerateMipmap(GLenum t) {
    const CostTimer cost(kCostTextures);  // 1.0.1 (perf87)
    if (on_gl() && !g_replaying) before_texture_write(t);
    if (mods_mips(t)) return;  // 1.0.1 (item 68): a mod's picture has its own
    glGenerateMipmap(t);
    GL_THREAD_ONLY();
    if (const auto it = g_tex_of.find(bound_texture(t)); it != g_tex_of.end()) {
        for (auto& levels : it->second.levels) {  // every level down to a dot
            if (levels.empty()) continue;
            TexLevel v = levels[0];
            levels.resize(1);
            while (v.w > 1 || v.h > 1) {
                v.w = std::max(1, v.w / 2);
                v.h = std::max(1, v.h / 2);
                levels.push_back(v);
            }
        }
    }
    if (g_recording) rec2(kGenerateMipmap, t);
}

// The read framebuffer's depth: its format as a sized internal format (0: none, or none GLES can hold), and a line for
// the log.
GLenum read_depth_format(char* why, size_t why_size) {
    GLint type = GL_NONE;
    glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,
                                          &type);
    if (type == GL_NONE) {
        std::snprintf(why, why_size, "the scene's framebuffer has no depth attachment");
        return 0;
    }
    GLint depth = 0, stencil = 0, comp = 0, name = 0;
    glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE,
                                          &depth);
    glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                          GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE, &comp);
    glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,
                                          &name);
    GLint stype = GL_NONE;
    glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_STENCIL_ATTACHMENT,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &stype);
    if (stype != GL_NONE) {
        glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_STENCIL_ATTACHMENT,
                                              GL_FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE, &stencil);
    }
    GLenum format = 0;
    if (type == GL_RENDERBUFFER) {
        // a renderbuffer says its own format
        GLint bound = 0, fmt = 0;
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &bound);
        glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(name));
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &fmt);
        glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(bound));
        format = static_cast<GLenum>(fmt);
    }
    if (format != GL_DEPTH_COMPONENT16 && format != GL_DEPTH_COMPONENT24 && format != GL_DEPTH_COMPONENT32F &&
        format != GL_DEPTH24_STENCIL8 && format != GL_DEPTH32F_STENCIL8) {
        // a texture (or a renderbuffer of an unsized format): from its sizes
        if (comp == GL_FLOAT) format = stencil > 0 ? GL_DEPTH32F_STENCIL8 : GL_DEPTH_COMPONENT32F;
        else if (depth <= 16) format = GL_DEPTH_COMPONENT16;
        else if (depth <= 24) format = stencil > 0 ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24;
        else format = 0;
    }
    std::snprintf(why, why_size, "the scene's depth: a %s, %d bits%s%s, stencil %d (format 0x%x)",
                  type == GL_RENDERBUFFER ? "renderbuffer" : "texture", depth, comp == GL_FLOAT ? " float" : "",
                  "", stencil, format);
    return format;
}

// The depth of the framebuffer bound for drawing (single-sampled: a resolved scene, or one drawn without anti-aliasing)
// copied for eye `eye` at half its size (0.6.5: the eye's own columns of it, where it has an area: the copy is then of what
// the eye's picture for the headset is). The game's bindings are as they were after. `fb`: the game's name for it.
// (0.6.10 collide67) A blit of `mask` into `into` in pass `pass` (0 live, 1 the replay), read from the layers or not.
void layers_blitted(int pass, GLuint into, bool from_layers, GLbitfield mask) {
    if ((mask & GL_DEPTH_BUFFER_BIT) == 0) return;
    LayersInto& l = g_layers_into[pass];
    if (from_layers) l = {g_frame, into};
    else if (l.fb == into) l.frame = -1;  // (its depth from elsewhere now)
}

void copy_scene_depth(int eye, GLuint fb) {
    if (g_depth_off || eye < 0 || eye > 1) return;
    GLint read_bound = 0, draw_bound = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_bound);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_bound);
    if (draw_bound == 0) return;
    // (0.6.9 multiview R2: the scene in its layers: the eye's own layer read; 0.6.11: its depth from its digits first)
    if (mv_mapped(fb)) mv_depth_ready(g_replaying ? 1 : 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, mv_mapped(fb) ? mv_real_depth() : static_cast<GLuint>(draw_bound));
    GLuint att = 0;
    if (auto it = g_fbos.find(fb); it != g_fbos.end()) att = it->second.att[kAttDepth].name;
    char why[200] = "as before";
    if (g_depth_from_format == 0 || g_depth_from_fb != fb || g_depth_from_att != att) {
        g_depth_from_format = read_depth_format(why, sizeof why);
        g_depth_from_fb = fb;
        g_depth_from_att = att;
        if (g_depth_from_format != 0 && !g_depth_told) {
            g_depth_told = true;
            LOGI("gl: the scene's depth is copied from framebuffer %u for the hands' touch and the motion (%s)", fb, why);
        }
    }
    const GLenum format = g_depth_from_format;
    if (format == 0) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_bound));
        if (++g_depth_fails == 3) {
            g_depth_off = true;
            LOGW("gl: the scene has no depth to copy (%s): the hands touch nothing and the headset makes no frames "
                 "between", why);
        }
        return;
    }
    DepthCopy& d = g_depth_of[eye];
    const bool scaled = fb_scaled(fb);
    const int full_w = scaled ? scene_w() : g_game_w, full_h = scaled ? scene_h() : g_game_h;
    const bool part = scaled && g_hand_on;  // (0.6.6: what the eye is handed)
    const int from_x = part ? g_hand[eye].x : 0, from_w = part ? g_hand[eye].w : full_w;
    const int w = std::max(2, from_w / 2), h = std::max(2, full_h / 2);
    if (d.tex == 0 || d.format != format || d.w != w || d.h != h) {
        GLint tex_bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex_bound);
        if (d.fbo != 0) glDeleteFramebuffers(1, &d.fbo);
        if (d.tex != 0) glDeleteTextures(1, &d.tex);
        d = DepthCopy{};
        glGenTextures(1, &d.tex);
        glBindTexture(GL_TEXTURE_2D, d.tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, format, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        glGenFramebuffers(1, &d.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d.fbo);
        const bool has_stencil = format == GL_DEPTH24_STENCIL8 || format == GL_DEPTH32F_STENCIL8;
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, has_stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                               GL_TEXTURE_2D, d.tex, 0);
        const GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
        const GLenum status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex_bound));
        d.format = format;
        d.w = w;
        d.h = h;
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            g_depth_off = true;
            LOGW("gl: the depth's copy is an incomplete framebuffer (0x%x, format 0x%x): off", status, format);
        }
    }
    const bool check = g_depth_copies < 16;
    if (check) {
        while (glGetError() != GL_NO_ERROR) {
        }
    }
    if (!g_depth_off) {
        const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        if (scissor) glDisable(GL_SCISSOR_TEST);  // (it would clip the copy)
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d.fbo);
        glBlitFramebuffer(from_x, 0, from_x + from_w, full_h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        if (scissor) glEnable(GL_SCISSOR_TEST);
        const GLenum err = check ? glGetError() : GL_NO_ERROR;
        g_depth_copies++;
        if (err == GL_NO_ERROR) {
            d.frame = g_frame;
            const LayersInto& li = g_layers_into[eye];  // 0.6.10 (collide67)
            d.layers = li.frame == g_frame && li.fb == fb;
        } else if (++g_depth_fails == 3) {
            g_depth_off = true;
            LOGW("gl: the scene's depth cannot be copied (0x%x, format 0x%x, framebuffer %u): the hands touch nothing "
                 "and the headset makes no frames between", err, format, fb);
        }
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_bound));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_bound));
}

// The scene is whole in the framebuffer now bound for drawing (`fb`, `draws` camera draws in it so far): its depth kept
// for the left eye, and for the right one in the replay. Not twice for the same draws.
void scene_depth_here(GLuint fb, GLuint drawn_in) {
    // (0.6.10: a frame whose depth is to be checked has its copy whoever wants it)
    if ((g_want_depth == 0 && !mv_marking()) || g_depth_off || !g_recording || g_hold_frame == g_frame) return;
    const auto n = g_fb_cam_draws.find(drawn_in);
    if (n == g_fb_cam_draws.end() || n->second < 8) return;  // not the scene
    int& seen = g_depth_seen[drawn_in];
    if (seen == n->second) return;
    seen = n->second;
    copy_scene_depth(0, fb);
    if (g_want_depth > 1) rec2(kSceneDepth, fb);
}

// A framebuffer left for another: the scene drawn without anti-aliasing (in a texture of the game's, no resolve) has
// its depth kept here.
void leaving_framebuffer(GLuint fb) {
    if (g_want_depth == 0 || g_depth_off || fb == 0 || g_hold_frame == g_frame) return;
    const auto n = g_fb_cam_draws.find(fb);
    if (n == g_fb_cam_draws.end() || n->second < 8) return;
    const auto it = g_fbos.find(fb);
    if (it == g_fbos.end()) return;
    const Attach& c = it->second.att[kAttColor];
    if (c.kind != GL_TEXTURE || c.samples > 1 || it->second.att[kAttDepth].kind == 0) return;
    int w = 0, h = 0;
    if (!size_of(c, w, h) || w != g_game_w || h != g_game_h) return;
    scene_depth_here(fb, fb);
}

// ---- 0.6.9 (scene_msaa): the scene's anti-aliasing resolved on the chip (OnChip above says why and how)

bool depth_with_stencil(GLenum format) {
    return format == GL_DEPTH24_STENCIL8 || format == GL_DEPTH32F_STENCIL8 || format == GL_DEPTH_STENCIL;
}

// The runtime's resolve blit (COLOR|DEPTH, the whole of it): which of its framebuffers holds the anti-aliased scene and
// where it goes. Only a pair the chip can take is kept.
void chip_learn(GLuint read_fb, GLuint draw_fb) {
    if (g_chip.known && g_chip.ms_fb == read_fb && g_chip.resolve_fb == draw_fb) return;
    const auto r = g_fbos.find(read_fb), d = g_fbos.find(draw_fb);
    if (r == g_fbos.end() || d == g_fbos.end()) return;
    const Attach& rc = r->second.att[kAttColor];
    const Attach& rd = r->second.att[kAttDepth];
    const Attach& rs = r->second.att[kAttStencil];
    const Attach& dc = d->second.att[kAttColor];
    const auto cm = rc.kind == GL_RENDERBUFFER ? g_rb_made.find(rc.name) : g_rb_made.end();
    const auto dm = rd.kind == GL_RENDERBUFFER ? g_rb_made.find(rd.name) : g_rb_made.end();
    int cw = 0, ch = 0, tw = 0, th = 0;
    const char* no = nullptr;
    if (cm == g_rb_made.end() || cm->second.ms < 0 || cm->second.samples < 2) {
        no = "its colour is no multisampled renderbuffer of the screen's size";
    } else if (dm == g_rb_made.end() || dm->second.ms < 0 || dm->second.samples != cm->second.samples) {
        no = "its depth is no multisampled renderbuffer like its colour";
    } else if (rs.kind != 0 && !(rs.kind == GL_RENDERBUFFER && rs.name == rd.name)) {
        no = "its stencil is apart from its depth";
    } else if (dc.kind != GL_TEXTURE || dc.is3d || dc.level != 0 || dc.samples != 0 || dc.textarget != GL_TEXTURE_2D) {
        no = "it is resolved into no 2D texture";
    } else if (!size_of(rc, cw, ch) || !size_of(dc, tw, th) || cw != tw || ch != th ||
               (g_scaled_rb.count(rc.name) != 0) != (g_scaled_tex.count(dc.name) != 0)) {
        no = "its texture is not its size";
    }
    if (no != nullptr) {
        static const char* told = nullptr;
        if (told != no) {
            told = no;
            LOGI("gl: anti-aliasing on the chip: the resolve from framebuffer %u into %u is left as it is (%s)", read_fb,
                 draw_fb, no);
        }
        return;
    }
    g_chip.known = true;
    g_chip.ms_fb = read_fb;
    g_chip.resolve_fb = draw_fb;
    g_chip.color_rb = rc.name;
    g_chip.depth_rb = rd.name;
    g_chip.tex = dc.name;
    g_chip.samples = cm->second.samples;
    g_chip.depth_stencil = rs.kind != 0 || depth_with_stencil(dm->second.format);
    LOGI("gl: the game's anti-aliased scene: framebuffer %u (%dx renderbuffers: colour %u 0x%x, depth %u 0x%x) resolved "
         "into framebuffer %u (texture %u) by the runtime's blit", read_fb, static_cast<int>(g_chip.samples), rc.name,
         cm->second.format, rd.name, dm->second.format, draw_fb, dc.name);
}

// A failure seen in a frame: 0.6.8's way again from the next frame's start, and not tried again this run.
void chip_failed(const char* what) {
    if (!g_chip.due) {
        LOGW("gl: anti-aliasing on the chip: %s: back to 0.6.8's way (the game's renderbuffers and blit) at the next "
             "frame, for this run", what);
        std::snprintf(g_chip.why, sizeof g_chip.why, "back to 0.6.8's way: %s", what);
    }
    g_chip.due = true;
    g_chip.refused = true;
}

// The runtime changed its anti-aliased scene itself: 0.6.8's way at the next frame's start, learnt again from its next
// resolve (and on the chip again after it).
void chip_changed(const char* what) {
    if (!g_chip.due) LOGI("gl: anti-aliasing on the chip: %s: learnt again", what);
    g_chip.due = true;
    g_chip.host_changed = true;
}

// The converted resolve blit's mask: the colour is in texture 45 already (resolved on the chip as the scene's tiles were
// stored); the depth is blitted as before. Resolved into another texture, the colour is blitted from the texture's samples
// as before (a blit reads a multisampled-render-to-texture framebuffer resolved) and the runtime's pair is learnt again.
GLbitfield chip_blit_mask(GLbitfield mask) {
    if ((mask & GL_COLOR_BUFFER_BIT) == 0) return mask;
    const auto it = g_fbos.find(g_state.draw_fb);
    const Attach* c = it != g_fbos.end() ? &it->second.att[kAttColor] : nullptr;
    if (c != nullptr && c->kind == GL_TEXTURE && c->name == g_chip.tex && c->level == 0 && c->samples == 0 && !c->is3d) {
        g_chip.colour_blits_saved++;
        if (g_chip.read_frame + 2 > g_frame && g_mv_game == 0) chip_keep_read();  // 1.0.1
        return mask & ~static_cast<GLbitfield>(GL_COLOR_BUFFER_BIT);
    }
    chip_changed("the scene was resolved into another framebuffer");
    return mask;
}

// 1.0.1: the scene's picture (its texture read through the game's own framebuffer, which makes the chip resolve it) kept in
// a texture of the port's, recorded like a copy of the game's: each eye's replay keeps its own.
void chip_keep_read() {
    const GLenum unit = g_state.active_unit;
    const int u = static_cast<int>(unit - GL_TEXTURE0);
    if (u < 0 || u >= kUnits) return;
    const GLuint bound = g_state.tex2d[u];
    GLint w = 0, h = 0, param[kTexParams] = {};
    glBindTexture(GL_TEXTURE_2D, g_chip.tex);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    for (int k = 0; k < kTexParams; k++) glGetTexParameteriv(GL_TEXTURE_2D, kTexParamName[k], &param[k]);
    glBindTexture(GL_TEXTURE_2D, bound);
    if (w <= 0 || h <= 0) return;
    if (g_chip.read_tex == 0 || g_chip.read_w != w || g_chip.read_h != h) {
        if (g_chip.read_tex != 0) glDeleteTextures(1, &g_chip.read_tex);
        glGenTextures(1, &g_chip.read_tex);
        glBindTexture(GL_TEXTURE_2D, g_chip.read_tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        glBindTexture(GL_TEXTURE_2D, bound);
        g_chip.read_w = w;
        g_chip.read_h = h;
        for (GLint& p : g_chip.read_param) p = -1;
    }
    // sampled as the game's own texture is (its filter and wrap; one level: a mipmap filter as its own level's, never
    // incomplete): a nearest texture read through a linear copy differed at every edge of its picture
    if (param[0] == GL_NEAREST_MIPMAP_NEAREST || param[0] == GL_NEAREST_MIPMAP_LINEAR) param[0] = GL_NEAREST;
    if (param[0] == GL_LINEAR_MIPMAP_NEAREST || param[0] == GL_LINEAR_MIPMAP_LINEAR) param[0] = GL_LINEAR;
    if (std::memcmp(param, g_chip.read_param, sizeof param) != 0) {
        glBindTexture(GL_TEXTURE_2D, g_chip.read_tex);
        for (int k = 0; k < kTexParams; k++) glTexParameteri(GL_TEXTURE_2D, kTexParamName[k], param[k]);
        glBindTexture(GL_TEXTURE_2D, bound);
        std::memcpy(g_chip.read_param, param, sizeof param);
    }
    const GLuint was = g_state.read_fb;
    h_glBindFramebuffer(GL_READ_FRAMEBUFFER, g_chip.resolve_fb);
    h_glBindTexture(GL_TEXTURE_2D, g_chip.read_tex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    if (g_recording) {
        g_frame_targets.insert(g_chip.read_tex);
        const GLint g[8] = {static_cast<GLint>(GL_TEXTURE_2D), 0, 0, 0, 0, 0, w, h};
        Cmd& c = rec(kCopyTexSubImage);
        c.p = copy_blob(g, sizeof g);
    }
    h_glBindTexture(GL_TEXTURE_2D, bound);
    h_glBindFramebuffer(GL_READ_FRAMEBUFFER, was);
    g_chip.read_ready = true;
}

// After the draw: the game's own texture at its units again (the game remembers what it bound).
void chip_feedback_done() {
    const GLenum unit = g_state.active_unit;
    for (int u = 0; u < kUnits; u++) {
        if ((g_chip.swapped >> u & 1u) == 0) continue;
        h_glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(u));
        h_glBindTexture(GL_TEXTURE_2D, g_chip.tex);
    }
    g_chip.swapped = 0;
    h_glActiveTexture(unit);
}

// Before a draw in the scene while on the chip: a draw that samples the scene's own texture would read what it draws
// (undefined there; the renderbuffers made it the last resolve's). 1.0.0 went back to 0.6.8's way for the run at the first
// one, which every run had at 34.6 s (a lens of his mask, program 347). 1.0.1: that draw is given the picture as it was last
// resolved (chip_keep_read), as the renderbuffers gave it, and the anti-aliasing stays on the chip. Both eyes drawn at once:
// the scene is drawn into the layers, the texture is free to read.
void chip_feedback(const Program& p) {
    if (g_mv_game != 0) return;
    for (const GLint loc : p.sampler_locs) {
        const auto l = static_cast<size_t>(loc);
        GLint unit = 0;
        if (l < p.uniforms.size() && p.uniforms[l].count > 0 && !p.uniforms[l].data.empty()) {
            unit = static_cast<GLint>(p.uniforms[l].data[0]);
        }
        if (unit >= 0 && unit < kUnits && g_state.tex2d[unit] == g_chip.tex) {
            g_chip.feedback++;
            const bool check = g_chip.feedback <= 8;
            if (check) {
                while (glGetError() != GL_NO_ERROR) {
                }
            }
            if (!g_chip.read_ready || g_chip.read_frame + 2 <= g_frame) {  // (the first in a while: the picture so far)
                chip_keep_read();
            }
            g_chip.read_frame = g_frame;
            const GLenum active = g_state.active_unit;
            h_glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
            h_glBindTexture(GL_TEXTURE_2D, g_chip.read_tex);
            h_glActiveTexture(active);
            g_chip.swapped |= 1u << unit;
            const GLenum err = check ? glGetError() : GL_NO_ERROR;
            if (!g_chip.read_ready || err != GL_NO_ERROR) {
                char what[160];
                std::snprintf(what, sizeof what, "a draw in the scene samples the scene's own texture %u (program %u), the "
                              "picture could not be kept for it (GL error 0x%x)", g_chip.tex, p.name, err);
                chip_failed(what);
                return;
            }
            if (g_chip.feedback == 1) {
                LOGI("gl: 1.0.1 anti-aliasing on the chip: a draw in the scene samples the scene's own texture %u (program %u): "
                     "given the picture as last resolved, the anti-aliasing stays on the chip", g_chip.tex, p.name);
            }
        }
    }
}

GLuint chip_probe_program() {
    static const char* const kVs =
        "#version 300 es\n"
        "uniform vec4 r;\n"
        "void main() {\n"
        "    float x = (gl_VertexID & 1) == 0 ? r.x : r.y;\n"
        "    float y = (gl_VertexID & 2) == 0 ? -1.0 : 1.0;\n"
        "    gl_Position = vec4(x, y, r.z, 1.0);\n"
        "}\n";
    static const char* const kFs =
        "#version 300 es\n"
        "precision mediump float;\n"
        "uniform vec4 c;\n"
        "out vec4 o;\n"
        "void main() { o = c; }\n";
    GLuint sh[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    const char* const src[2] = {kVs, kFs};
    bool ok = sh[0] != 0 && sh[1] != 0;
    for (int i = 0; i < 2 && ok; i++) {
        glShaderSource(sh[i], 1, &src[i], nullptr);
        glCompileShader(sh[i]);
        GLint done = 0;
        glGetShaderiv(sh[i], GL_COMPILE_STATUS, &done);
        ok = done != 0;
    }
    GLuint prog = ok ? glCreateProgram() : 0;
    if (prog != 0) {
        glAttachShader(prog, sh[0]);
        glAttachShader(prog, sh[1]);
        glLinkProgram(prog);
        GLint linked = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        if (linked == 0) {
            glDeleteProgram(prog);
            prog = 0;
        }
    }
    for (const GLuint s : sh) {
        if (s != 0) glDeleteShader(s);
    }
    return prog;
}

// The driver's own proof, once, on small surfaces of the scene's formats, drawn and resolved as the scene is: the colour
// through glFramebufferTexture2DMultisampleEXT, the depth a renderbuffer of glRenderbufferStorageMultisampleEXT, the
// runtime's DEPTH-only blit into a depth texture beside the same colour texture, then draws tested against that depth.
// Twice (the second drawn after the texture was drawn elsewhere); then the scene's framebuffer drawn into again with no
// clear after its resolve (the game going back into its scene after a pass elsewhere): its depth must still hide what is
// behind and its colour stay. The colour resolved into the texture AND the depth kept, or false and `why`. With `fov`
// (0.6.9, the scene foveated): the same on a colour texture foveated as the scene's is (GL_QCOM_texture_foveated, High's
// gains), its corners read too. The GL state is the caller's to set back (apply_state), all but what is kept here.
bool chip_probe(GLenum depth_format, FovParamsFn fov, char* why, size_t why_size) {
    constexpr int kS = 128;
    const GLenum point = depth_with_stencil(depth_format) ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
    GLint vao = 0, pack = 0, tex_bound = 0, rb_bound = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex_bound);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb_bound);
    while (glGetError() != GL_NO_ERROR) {
    }
    GLuint ctex = 0, dtex = 0, drb = 0, fb[2] = {}, va = 0;
    const auto make_tex = [](GLuint& t, GLenum format) {
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexStorage2D(GL_TEXTURE_2D, 1, format, kS, kS);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    };
    make_tex(ctex, GL_RGBA8);
    bool fov_ok = true;
    if (fov != nullptr) {  // (as apply_foveation foveates the scene's texture)
        constexpr GLenum kFeatureBits = 0x8BFB, kMinDensity = 0x8BFC, kFeatureQuery = 0x8BFD;
        GLint offered = 0;
        glGetTexParameteriv(GL_TEXTURE_2D, kFeatureQuery, &offered);
        fov_ok = (offered & 0x3) == 0x3;
        if (fov_ok) {
            glTexParameteri(GL_TEXTURE_2D, kFeatureBits, 0x3);
            glTexParameterf(GL_TEXTURE_2D, kMinDensity, 0.2f);
            fov(ctex, 0, 0, 0.0f, 0.0f, 2.5f, 2.5f, 0.25f);
        } else {
            std::snprintf(why, why_size, "a texture's foveation is not offered (0x%x)", offered);
        }
    }
    make_tex(dtex, depth_format);
    glGenRenderbuffers(1, &drb);
    glBindRenderbuffer(GL_RENDERBUFFER, drb);
    r_rbms[kRbmsOwnExt](GL_RENDERBUFFER, g_chip.samples, depth_format, kS, kS);
    glGenFramebuffers(2, fb);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
    p_chip_fbtex(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ctex, 0, g_chip.samples);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, point, GL_RENDERBUFFER, drb);
    const GLenum s0 = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ctex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, point, GL_TEXTURE_2D, dtex, 0);
    const GLenum s1 = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    const GLenum made = glGetError();
    const bool framed = fov_ok && s0 == GL_FRAMEBUFFER_COMPLETE && s1 == GL_FRAMEBUFFER_COMPLETE && made == GL_NO_ERROR;
    const GLuint prog = framed ? chip_probe_program() : 0;
    bool ok = false;
    if (!fov_ok) {
        // (why: said above)
    } else if (!framed) {
        std::snprintf(why, why_size, "its framebuffers: 0x%x and 0x%x (GL error 0x%x)", s0, s1, made);
    } else if (prog == 0) {
        std::snprintf(why, why_size, "its program was not made");
    } else {
        glGenVertexArrays(1, &va);
        glBindVertexArray(va);  // (no arrays: the corners come from the vertex's number; the game's arrays untouched)
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        const GLboolean discard = glIsEnabled(GL_RASTERIZER_DISCARD);  // (apply_state does not know it: kept here)
        for (const GLenum cap : {GL_SCISSOR_TEST, GL_BLEND, GL_CULL_FACE, GL_STENCIL_TEST, GL_POLYGON_OFFSET_FILL,
                                 GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_DITHER, GL_RASTERIZER_DISCARD}) {
            glDisable(cap);
        }
        struct Discard {
            GLboolean was;
            ~Discard() {
                if (was) glEnable(GL_RASTERIZER_DISCARD);
            }
        } keep_discard{discard};
        glEnable(GL_DEPTH_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glDepthRangef(0.0f, 1.0f);
        glViewport(0, 0, kS, kS);
        glUseProgram(prog);
        const GLint at = glGetUniformLocation(prog, "r"), colour = glGetUniformLocation(prog, "c");
        const auto quad = [&](float x0, float x1, float depth, float r, float g, float b) {
            glUniform4f(at, x0, x1, depth * 2.0f - 1.0f, 0.0f);
            glUniform4f(colour, r, g, b, 1.0f);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        };
        const auto pixel = [](int x, int y) {
            GLubyte p[4] = {};
            glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
            return (static_cast<unsigned>(p[0]) << 16) | (static_cast<unsigned>(p[1]) << 8) | p[2];
        };
        const auto close_to = [](unsigned got, unsigned want) {
            for (int sh = 0; sh <= 16; sh += 8) {
                const int a = static_cast<int>((got >> sh) & 0xffu), b = static_cast<int>((want >> sh) & 0xffu);
                if (std::abs(a - b) > 8) return false;
            }
            return true;
        };
        // the depth texture starts at 0 (nearest): a blit that copies nothing leaves the nearer quad hidden
        glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClearDepthf(0.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ok = true;
        const float scene_depth[2] = {0.5f, 0.3f};
        const unsigned scene_colour[2] = {0xff0000u, 0xff00ffu};
        for (int round = 0; round < 2 && ok; round++) {
            const float z = scene_depth[round];
            const unsigned sc = scene_colour[round];
            glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);  // the scene: its colour and depth in the chip's samples
            glClearDepthf(1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glDepthFunc(GL_ALWAYS);
            quad(-1.0f, 1.0f, z, 1.0f, 0.0f, round == 0 ? 0.0f : 1.0f);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[0]);  // the runtime's resolve, its depth alone
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[1]);
            glBlitFramebuffer(0, 0, kS, kS, 0, 0, kS, kS, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
            const GLenum blit = glGetError();
            glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);  // a later pass, tested against the resolved depth
            glDepthFunc(GL_LESS);
            glDepthMask(GL_FALSE);
            quad(-1.0f, 0.0f, z - 0.1f, 0.0f, 1.0f, 0.0f);  // nearer than the scene: drawn
            quad(0.0f, 1.0f, z + 0.1f, 1.0f, 1.0f, 1.0f);   // behind it: hidden
            glDepthMask(GL_TRUE);
            const unsigned left = pixel(kS / 4, kS / 2), right = pixel(3 * kS / 4, kS / 2);
            ok = blit == GL_NO_ERROR && close_to(left, 0x00ff00u) && close_to(right, sc);
            if (!ok) {
                std::snprintf(why, why_size, "round %d: the blit 0x%x; nearer %06x (00ff00 if the depth was kept), behind "
                              "%06x (%06x: the colour resolved into its texture)", round + 1, blit, left, right, sc);
            }
        }
        if (ok) {  // the scene again after its resolve, no clear: its own depth hides what is behind, its colour stays
            glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
            glDepthFunc(GL_LESS);
            quad(0.0f, 1.0f, 0.4f, 1.0f, 1.0f, 0.0f);   // behind the last scene's 0.3: hidden
            quad(-1.0f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f);  // nearer: drawn
            glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
            const unsigned left = pixel(kS / 4, kS / 2), right = pixel(3 * kS / 4, kS / 2);
            const unsigned low = pixel(2, 2), high = pixel(kS - 3, kS - 3);  // (the corners: the least density foveated)
            ok = close_to(left, 0x0000ffu) && close_to(right, 0xff00ffu) && close_to(low, 0x0000ffu) &&
                 close_to(high, 0xff00ffu);
            if (!ok) {
                std::snprintf(why, why_size, "drawn into again: nearer %06x (0000ff), behind %06x (ff00ff if its depth and "
                              "colour were kept), corners %06x %06x", left, right, low, high);
            }
        }
        const GLenum err = glGetError();
        if (ok && err != GL_NO_ERROR) {
            ok = false;
            std::snprintf(why, why_size, "GL error 0x%x", err);
        }
        glBindVertexArray(static_cast<GLuint>(vao));
        glDeleteVertexArrays(1, &va);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
    }
    if (prog != 0) glDeleteProgram(prog);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(2, fb);
    glDeleteRenderbuffers(1, &drb);
    glDeleteTextures(1, &ctex);
    glDeleteTextures(1, &dtex);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex_bound));
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(rb_bound));
    while (glGetError() != GL_NO_ERROR) {
    }
    return ok;
}

// Not on the chip, for this run (the option still turns the rest on and off).
void chip_refuse(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void chip_refuse(const char* fmt, ...) {
    char what[200];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(what, sizeof what, fmt, ap);
    va_end(ap);
    g_chip.refused = true;
    std::snprintf(g_chip.why, sizeof g_chip.why, "not possible: %s", what);
    LOGW("gl: anti-aliasing on the chip is not possible (%s): the scene stays in the game's renderbuffers and blit "
         "(0.6.8's way)", what);
}

// The game's renderbuffer's real size (the scene's, if made at it).
void rb_real_size(GLuint rb, int& w, int& h) {
    w = h = 0;
    if (const auto it = g_rb_size.find(rb); it != g_rb_size.end()) {
        w = it->second.first;
        h = it->second.second;
    }
    if (g_scaled_rb.count(rb) != 0) {
        w = scene_w();
        h = scene_h();
    }
}

// 0.6.11: where the scene's depth renderbuffer is attached to its framebuffer (its stencil's point too where it is that)
GLenum chip_depth_point() {
    const auto it = g_fbos.find(g_chip.ms_fb);
    return it != g_fbos.end() && it->second.att[kAttStencil].kind != 0 ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
}

void rb_store(GLuint rb, int ms, GLsizei samples, GLenum format) {
    int w = 0, h = 0;
    rb_real_size(rb, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    if (ms < 0) glRenderbufferStorage(GL_RENDERBUFFER, format, w, h);
    else if (r_rbms[ms] != nullptr) r_rbms[ms](GL_RENDERBUFFER, samples, format, w, h);
}

// Between frames: the scene's colour drawn straight into its texture (OnChip). False: as it was (0.6.8's way).
bool chip_convert() {
    if (p_chip_fbtex == nullptr || r_rbms[kRbmsOwnExt] == nullptr) {
        if (!gl_has_extension("GL_EXT_multisampled_render_to_texture")) {
            chip_refuse("the driver offers no GL_EXT_multisampled_render_to_texture");
            return false;
        }
        p_chip_fbtex = reinterpret_cast<PFN_FbTex2DMS>(eglGetProcAddress("glFramebufferTexture2DMultisampleEXT"));
        r_rbms[kRbmsOwnExt] = reinterpret_cast<PFN_RbStorageMS>(eglGetProcAddress("glRenderbufferStorageMultisampleEXT"));
        if (p_chip_fbtex == nullptr || r_rbms[kRbmsOwnExt] == nullptr) {
            chip_refuse("the driver gave no glFramebufferTexture2DMultisampleEXT or glRenderbufferStorageMultisampleEXT");
            return false;
        }
        LOGI("gl: GL_EXT_multisampled_render_to_texture offered (2: %s)",
             gl_has_extension("GL_EXT_multisampled_render_to_texture2") ? "yes" : "no");
    }
    const auto cm = g_rb_made.find(g_chip.color_rb), dm = g_rb_made.find(g_chip.depth_rb);
    if (cm == g_rb_made.end() || dm == g_rb_made.end()) {  // (made again in another way since: learnt again)
        g_chip.known = false;
        return false;
    }
    const RbMade colour = cm->second, depth = dm->second;
    GLint most = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
    if (most < g_chip.samples) {
        chip_refuse("the driver's most samples %d, the scene's %d", most, static_cast<int>(g_chip.samples));
        return false;
    }
    if (g_chip.probe == 0) {
        char why[200] = "";
        g_chip.probe = chip_probe(depth.format, nullptr, why, sizeof why) ? 1 : -1;
        if (g_chip.probe > 0) {
            LOGI("gl: anti-aliasing on the chip: the driver's proof held (%dx, depth 0x%x: the colour resolved into its "
                 "texture, the depth kept to the game's blit)", static_cast<int>(g_chip.samples), depth.format);
        } else {
            chip_refuse("the driver's proof failed: %s", why);
            return false;
        }
    }
    if (g_chip.probe < 0) return false;
    GLint draw_bound = 0, read_bound = 0, rb_bound = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_bound);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_bound);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb_bound);
    while (glGetError() != GL_NO_ERROR) {
    }
    // the depth made by the extension (its framebuffers take no other), as before otherwise; then the colour
    // 0.6.11 (run21: "status 0x8d56" = INCOMPLETE_MULTISAMPLE here, while the proof with the same formats held: there the
    // depth is made by the extension BEFORE it is attached; here it was made again where the runtime had attached it with
    // its own multisampled storage): the depth taken off the scene's framebuffer while it is made again, then put back
    const GLenum dpoint = chip_depth_point();
    glBindFramebuffer(GL_FRAMEBUFFER, g_chip.ms_fb);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, dpoint, GL_RENDERBUFFER, 0);
    rb_store(g_chip.depth_rb, kRbmsOwnExt, depth.samples, depth.format);
    g_chip.depth_ms_was = depth.ms;
    g_rb_made[g_chip.depth_rb].ms = kRbmsOwnExt;
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, dpoint, GL_RENDERBUFFER, g_chip.depth_rb);
    p_chip_fbtex(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_chip.tex, 0, g_chip.samples);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    const GLenum err = glGetError();
    bool ok = status == GL_FRAMEBUFFER_COMPLETE && err == GL_NO_ERROR;
    if (!ok) {  // back at once
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_chip.color_rb);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, dpoint, GL_RENDERBUFFER, 0);
        rb_store(g_chip.depth_rb, depth.ms, depth.samples, depth.format);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, dpoint, GL_RENDERBUFFER, g_chip.depth_rb);
        g_rb_made[g_chip.depth_rb].ms = depth.ms;
        g_chip.depth_ms_was = -1;
    } else {
        Fbo& f = g_fbos[g_chip.ms_fb];
        g_chip.color_was = f.att[kAttColor];
        Attach a;
        a.kind = GL_TEXTURE;
        a.name = g_chip.tex;
        a.textarget = GL_TEXTURE_2D;
        a.samples = g_chip.samples;
        f.att[kAttColor] = a;
        // the colour renderbuffer, drawn no more, made tiny: its memory back (a 4x colour at 120% is ~85 MB)
        glBindRenderbuffer(GL_RENDERBUFFER, g_chip.color_rb);
        if (colour.ms < 0) glRenderbufferStorage(GL_RENDERBUFFER, colour.format, 1, 1);
        else r_rbms[colour.ms](GL_RENDERBUFFER, colour.samples, colour.format, 1, 1);
        g_chip.color_small = glGetError() == GL_NO_ERROR;
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_bound));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_bound));
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(rb_bound));
    if (!ok) {
        chip_refuse("framebuffer %u with texture %u's %dx: status 0x%x, GL error 0x%x", g_chip.ms_fb, g_chip.tex,
                    static_cast<int>(g_chip.samples), status, err);
        return false;
    }
    g_chip.on = true;
    g_chip.checks = 0;
    g_chip.due = false;
    g_chip.host_changed = false;
    std::snprintf(g_chip.why, sizeof g_chip.why, "on");
    LOGI("gl: anti-aliasing on the chip: on: the scene's %dx colour is drawn straight into texture %u (framebuffer %u) and "
         "resolved as each tile is stored: no 4x colour in memory, no colour blit; its depth stays a %dx renderbuffer "
         "(%u), resolved into its texture by the game's blit; the scene can take the foveation itself (Foveation on the "
         "3D scene) (Performance > Anti-aliasing on the chip; Off: 0.6.8's way)", static_cast<int>(g_chip.samples), g_chip.tex, g_chip.ms_fb,
         static_cast<int>(g_chip.samples), g_chip.depth_rb);
    return true;
}

// Between frames: 0.6.8's way again (the colour renderbuffer attached and made at its size, the depth made as the runtime
// made it), on what the runtime has not deleted.
void chip_revert(const char* reason) {
    if (!g_chip.on) return;
    g_chip.on = false;
    GLint draw_bound = 0, read_bound = 0, rb_bound = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_bound);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_bound);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb_bound);
    while (glGetError() != GL_NO_ERROR) {
    }
    const auto cm = g_rb_made.find(g_chip.color_rb);
    if ((g_chip.gone & kGoneColorRb) == 0 && g_chip.color_small && cm != g_rb_made.end()) {
        rb_store(g_chip.color_rb, cm->second.ms, cm->second.samples, cm->second.format);
    }
    g_chip.color_small = false;
    const auto dm = g_rb_made.find(g_chip.depth_rb);
    if ((g_chip.gone & kGoneDepthRb) == 0 && dm != g_rb_made.end() && g_chip.depth_ms_was >= 0 &&
        r_rbms[g_chip.depth_ms_was] != nullptr) {
        // (0.6.11: as chip_convert makes it: off the scene's framebuffer while it is made again, then put back where it was)
        const auto fit = (g_chip.gone & kGoneFb) == 0 ? g_fbos.find(g_chip.ms_fb) : g_fbos.end();
        const bool there = fit != g_fbos.end() && fit->second.att[kAttDepth].kind == GL_RENDERBUFFER &&
                           fit->second.att[kAttDepth].name == g_chip.depth_rb;
        const GLenum dpoint = chip_depth_point();
        if (there) {
            glBindFramebuffer(GL_FRAMEBUFFER, g_chip.ms_fb);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, dpoint, GL_RENDERBUFFER, 0);
        }
        rb_store(g_chip.depth_rb, g_chip.depth_ms_was, dm->second.samples, dm->second.format);
        if (there) glFramebufferRenderbuffer(GL_FRAMEBUFFER, dpoint, GL_RENDERBUFFER, g_chip.depth_rb);
        dm->second.ms = g_chip.depth_ms_was;
    }
    g_chip.depth_ms_was = -1;
    GLenum status = GL_FRAMEBUFFER_COMPLETE;
    const auto it = (g_chip.gone & kGoneFb) == 0 ? g_fbos.find(g_chip.ms_fb) : g_fbos.end();
    if (it != g_fbos.end()) {
        Attach& c = it->second.att[kAttColor];
        if (c.kind == GL_TEXTURE && c.name == g_chip.tex && c.samples == g_chip.samples &&
            (g_chip.gone & kGoneColorRb) == 0) {
            glBindFramebuffer(GL_FRAMEBUFFER, g_chip.ms_fb);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_chip.color_rb);
            c = g_chip.color_was;
            status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        }
    }
    // texture 45 is drawn by the blit again: at its whole density (scene_fov: the eye's own target foveated again)
    if (g_fov.tex_params != nullptr && g_fov.tex_done.count(g_chip.tex) != 0) {
        g_fov.tex_params(g_chip.tex, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    g_chip.fov_on = false;
    g_chip.fov_told = -1;
    if (!g_chip.fov_refused) std::snprintf(g_chip.fov_why, sizeof g_chip.fov_why, "the scene not on the chip");
    const GLenum err = glGetError();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_bound));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_bound));
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(rb_bound));
    if (std::strncmp(g_chip.why, "back to", 7) != 0) {
        std::snprintf(g_chip.why, sizeof g_chip.why, "back to 0.6.8's way: %s", reason);
    }
    LOGW("gl: anti-aliasing on the chip off (%s): the scene is in the game's renderbuffers and blit again (0.6.8's way; "
         "framebuffer 0x%x, GL error 0x%x)", reason, status, err);
}

// At a frame's start (between frames, before the frame is recorded): what changed since the last one is done now.
void chip_frame_start() {
    if (g_chip.gone != 0) {
        chip_revert("the runtime deleted its anti-aliased scene's surfaces");
        g_chip.known = false;
        g_chip.gone = 0;
        g_chip.due = false;
        g_chip.host_changed = false;
        std::snprintf(g_chip.why, sizeof g_chip.why, "the game's anti-aliased scene not seen yet (made anew)");
    }
    const bool want = g_chip.want.load();
    if (g_chip.on && (g_chip.due || !want)) {
        chip_revert(!want ? "the option is Off" : g_chip.refused ? "a failure" : "the runtime changed its scene");
        if (!want && !g_chip.refused) std::snprintf(g_chip.why, sizeof g_chip.why, "off (the option)");
    }
    g_chip.due = false;
    if (g_chip.host_changed) {
        g_chip.host_changed = false;
        g_chip.known = false;
    }
    if (!g_chip.on && want && g_chip.known && !g_chip.refused) chip_convert();
    if (!want && !g_chip.on && !g_chip.refused) std::snprintf(g_chip.why, sizeof g_chip.why, "off (the option)");
}

// ---- 0.6.9 (scene_fov): the anti-aliased scene on the chip foveated itself. Its colour is texture 45 now, which takes
// GL_QCOM_texture_foveated (how Meta's own GLES samples foveated an MSAA eye buffer: the texture foveated, the
// multisampled-render-to-texture framebuffer drawn into it), so Foveation reaches the 3D scene, the GPU's most work;
// 0.6.8 could foveate only the eye's own target (the last full-screen passes), held at Low. Proven on the driver once
// (chip_probe with a foveated texture), the scene's two framebuffers checked the first time; anything off (or the option
// Off): 0.6.8's way (the eye's own target foveated, at most Low; the scene's texture at its whole density).

// Says the scene's foveation in the log when it changes (g_chip.fov_why: why off).
void chip_fov_tell(bool on, const char* why) {
    if (why != nullptr) std::snprintf(g_chip.fov_why, sizeof g_chip.fov_why, "%s", why);
    if (on) std::snprintf(g_chip.fov_why, sizeof g_chip.fov_why, "on");
    const int now = on ? 1 : 0;
    if (g_chip.fov_told == now) return;
    g_chip.fov_told = now;
    if (on) {
        LOGI("gl: the scene foveated: on: the anti-aliased scene's texture %u takes the foveation itself (the 3D scene "
             "drawn with fewer dots towards the lenses' edges; the eye's own target at its whole density) (Performance > "
             "Foveation on the 3D scene; Off: 0.6.8's way)", g_chip.tex);
    } else {
        LOGI("gl: the scene foveated: off (%s): the eye's own target is foveated as in 0.6.8 (at most Low)", g_chip.fov_why);
    }
}

void chip_fov_refuse(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void chip_fov_refuse(const char* fmt, ...) {
    char what[200];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(what, sizeof what, fmt, ap);
    va_end(ap);
    g_chip.fov_refused = true;
    std::snprintf(g_chip.fov_why, sizeof g_chip.fov_why, "not possible: %s", what);
    LOGW("gl: the scene foveated is not possible (%s): the eye's own target is foveated as in 0.6.8 (at most Low)", what);
}

// The scene on the chip takes the foveation itself (apply_foveation, before an eye's pass): false is 0.6.8's way. The
// driver's proof runs before the left eye's pass of the first frame that wants it (the GL state is set after it).
bool chip_fov_ready(int eye) {
    if (!g_chip.on || g_fov.tex_params == nullptr) return false;
    if (!g_chip.fov_want.load()) {
        if (!g_chip.fov_refused) std::snprintf(g_chip.fov_why, sizeof g_chip.fov_why, "off (the option)");
        return false;
    }
    if (g_chip.fov_refused) return false;
    if (g_fov.tex_refused.count(g_chip.tex) != 0) {
        chip_fov_refuse("the scene's texture %u cannot be foveated", g_chip.tex);
        return false;
    }
    if (g_chip.fov_probe == 0) {
        if (g_fov.level <= 0 && !g_fov.mask) {
            std::snprintf(g_chip.fov_why, sizeof g_chip.fov_why, "Foveation is Off");
            return false;
        }
        if (eye != 0) return false;
        const auto dm = g_rb_made.find(g_chip.depth_rb);
        char why[200] = "its depth renderbuffer is not known";
        g_chip.fov_probe = dm != g_rb_made.end() && chip_probe(dm->second.format, g_fov.tex_params, why, sizeof why) ? 1 : -1;
        if (g_chip.fov_probe < 0) {
            chip_fov_refuse("the driver's proof failed: %s", why);
            return false;
        }
        LOGI("gl: the scene foveated: the driver's proof held (a foveated texture drawn as the scene's, %dx on the chip: "
             "the colour resolved into it, the depth kept)", static_cast<int>(g_chip.samples));
    }
    return g_chip.fov_probe > 0;
}

// The first pass with the scene's texture foveated: its framebuffers must stay complete (GL_QCOM_texture_foveated: a
// framebuffer can be incomplete for its foveation). Else that texture at its whole density and 0.6.8's way; still
// incomplete: the scene off the chip (at once before the left eye's pass, else at the next frame).
void chip_fov_first(int eye, float fx, float fy) {
    GLint draw = 0, read = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_chip.ms_fb);
    const GLenum scene = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    GLenum resolve = GL_FRAMEBUFFER_COMPLETE;
    if (g_fbos.count(g_chip.resolve_fb) != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, g_chip.resolve_fb);
        resolve = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    }
    const GLenum err = glGetError();
    bool revert = false;
    if (scene == GL_FRAMEBUFFER_COMPLETE && resolve == GL_FRAMEBUFFER_COMPLETE && err == GL_NO_ERROR) {
        g_chip.fov_on = true;
    } else {
        g_fov.tex_params(g_chip.tex, 0, 0, fx, fy, 0.0f, 0.0f, 0.0f);  // (its whole density: as if never foveated)
        chip_fov_refuse("framebuffers %u and %u with the texture foveated: 0x%x and 0x%x (GL error 0x%x)", g_chip.ms_fb,
                        g_chip.resolve_fb, scene, resolve, err);
        glBindFramebuffer(GL_FRAMEBUFFER, g_chip.ms_fb);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            chip_failed("its framebuffer incomplete after the foveation was tried");
            revert = eye == 0;
        }
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
    if (revert) chip_revert("its framebuffer incomplete after the foveation was tried");  // (nothing drawn yet)
}

void h_glBlitFramebuffer(GLint a, GLint b, GLint c0, GLint d, GLint e, GLint f, GLint g, GLint h, GLbitfield mask, GLenum filter) {
    if (!on_gl() || g_replaying) {
        glBlitFramebuffer(a, b, c0, d, e, f, g, h, mask, filter);
        return;
    }
    if (g_mv_game != 0 && g_recording) mv_blit();  // 0.6.9 (multiview R2)
    const bool from = fb_scaled(g_state.read_fb), to = fb_scaled(g_state.draw_fb);
    GLint v[10] = {a, b, c0, d, e, f, g, h, static_cast<GLint>(mask), static_cast<GLint>(filter)};
    const auto corners = [&](GLint* p) {  // (two corners, either way round)
        const Rect r0 = to_scene(true, {p[0], p[1], 0, 0}), r1 = to_scene(true, {p[2], p[3], 0, 0});
        p[0] = r0.x;
        p[1] = r0.y;
        p[2] = r1.x;
        p[3] = r1.y;
    };
    if (from) corners(v);
    if (to) corners(v + 4);
    if (from != to && mask == GL_COLOR_BUFFER_BIT) v[9] = GL_LINEAR;
    // RedMemories' anti-aliased scene resolved into the game's own framebuffer (their ms_resolve: colour and depth, the
    // whole of it)
    constexpr GLbitfield both = GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT;
    const bool resolve = (mask & both) == both && g_state.read_fb != 0 && g_state.draw_fb != 0 && e == 0 && f == 0 &&
                         g == g_game_w && h == g_game_h;
    // 0.6.9 (scene_msaa): its pair learnt; on the chip, the colour is already in its texture: the depth alone is blitted
    if (resolve && !g_chip.on) chip_learn(g_state.read_fb, g_state.draw_fb);
    const GLbitfield m = g_chip.on && g_state.read_fb == g_chip.ms_fb ? chip_blit_mask(mask) : mask;
    v[8] = static_cast<GLint>(m);
    const bool check = m != mask && g_chip.checks < 16;
    if (check) {
        while (glGetError() != GL_NO_ERROR) {
        }
    }
    const bool none = m == 0 && mask != 0;  // (the colour alone, already in its texture)
    if (resolve && g_mv_game != 0 && g_recording) mv_mark_depth();  // 0.6.10: the depth checked in play
    const bool from_layers = mv_mapped(g_state.read_fb);  // (0.6.10 collide67: what its depth copy is made of)
    if (!none) mv_game_blit(v, m, static_cast<GLenum>(v[9]), from_layers);
    if (!none) layers_blitted(0, g_state.draw_fb, from_layers, m);  // (0.6.10 collide67)
    if (check) {
        g_chip.checks++;
        const GLenum err = glGetError();
        if (err != GL_NO_ERROR) {
            char what[96];
            std::snprintf(what, sizeof what, "the depth's resolve blit made GL error 0x%x", err);
            chip_failed(what);
        }
    }
    if (g_state.draw_fb == 0) g_result.drew = true;
    if (g_recording && !none) {
        Cmd& c = rec(kBlit);
        c.p = copy_blob(v, sizeof v);
        add_fb_targets(g_state.draw_fb);
    }
    // the scene's depth is single-sampled in the game's framebuffer now
    if (resolve) scene_depth_here(g_state.draw_fb, g_state.read_fb);
}

int attach_index(GLenum point) {
    switch (point) {
        case GL_COLOR_ATTACHMENT0: return kAttColor;
        case GL_DEPTH_ATTACHMENT: return kAttDepth;
        case GL_STENCIL_ATTACHMENT: return kAttStencil;
        default: return -1;
    }
}

// The bound framebuffer's attachment changes: kept for the replay first.
void on_attach(GLenum target, GLenum point, const Attach& a) {
    const GLuint game = target == GL_READ_FRAMEBUFFER ? g_state.read_fb : g_state.draw_fb;
    if (game == 0) {
        return;
    }
    if (g_chip.on && game == g_chip.ms_fb && !g_chip.host_changed) {  // 0.6.9 (scene_msaa): the runtime's own change
        g_chip.host_changed = true;
        g_chip.due = true;
    }
    Fbo& f = g_fbos[game];
    if (g_recording && f.saved_frame != g_frame) {
        f.saved_frame = g_frame;
        std::copy(std::begin(f.att), std::end(f.att), std::begin(f.saved));
        g_saved_fbos.push_back(game);
    }
    if (point == GL_DEPTH_STENCIL_ATTACHMENT) {
        f.att[kAttDepth] = a;
        f.att[kAttStencil] = a;
    } else {
        const int k = attach_index(point);
        if (k >= 0) f.att[k] = a;
    }
    if (game == g_state.draw_fb) update_target_kind();
    if (g_recording && a.kind == GL_TEXTURE && a.name != 0) g_frame_targets.insert(a.name);
}

void h_glFramebufferTexture2D(GLenum target, GLenum point, GLenum textarget, GLuint tex, GLint level) {
    if (on_gl() && !g_replaying) scale_drawn_texture(tex, textarget, level);
    if (g_mv_game != 0 && on_gl() && !g_replaying) mv_attaching(target);  // 0.6.9 (multiview R2)
    glFramebufferTexture2D(target, point, textarget, tex, level);
    GL_THREAD_ONLY();
    Attach a;
    a.kind = tex != 0 ? GL_TEXTURE : 0;
    a.name = tex;
    a.textarget = textarget;
    a.level = level;
    on_attach(target, point, a);
    if (g_recording) {
        Cmd& c = rec(kFbTexture2D);
        c.a[0] = target;
        c.a[1] = point;
        c.a[2] = textarget;
        c.a[3] = tex;
        c.a[4] = static_cast<std::uint64_t>(level);
    }
}

void h_glFramebufferRenderbuffer(GLenum target, GLenum point, GLenum rbtarget, GLuint rb) {
    if (g_mv_game != 0 && on_gl() && !g_replaying) mv_attaching(target);  // 0.6.9 (multiview R2)
    glFramebufferRenderbuffer(target, point, rbtarget, rb);
    GL_THREAD_ONLY();
    Attach a;
    a.kind = rb != 0 ? GL_RENDERBUFFER : 0;
    a.name = rb;
    on_attach(target, point, a);
    if (g_recording) rec2(kFbRenderbuffer, target, point, rbtarget, rb);
}

template <int K>
void h_fbtex2dms(GLenum target, GLenum point, GLenum textarget, GLuint tex, GLint level, GLsizei samples) {
    if (on_gl() && !g_replaying) scale_drawn_texture(tex, textarget, level);
    if (g_mv_game != 0 && on_gl() && !g_replaying) mv_attaching(target);  // 0.6.9 (multiview R2)
    r_fbtex2dms[K](target, point, textarget, tex, level, samples);
    GL_THREAD_ONLY();
    Attach a;
    a.kind = tex != 0 ? GL_TEXTURE : 0;
    a.name = tex;
    a.textarget = textarget;
    a.level = level;
    a.samples = samples;
    on_attach(target, point, a);
    if (g_recording) {
        Cmd& c = rec(kFbTexture2DMS);
        c.n = K;
        c.a[0] = target;
        c.a[1] = point;
        c.a[2] = textarget;
        c.a[3] = tex;
        c.a[4] = static_cast<std::uint64_t>(level);
        c.a[5] = static_cast<std::uint64_t>(samples);
    }
}

void h_fbtex3d(GLenum target, GLenum point, GLenum textarget, GLuint tex, GLint level, GLint z) {
    if (g_mv_game != 0 && on_gl() && !g_replaying) mv_attaching(target);  // 0.6.9 (multiview R2)
    r_fbtex3d(target, point, textarget, tex, level, z);
    GL_THREAD_ONLY();
    Attach a;
    a.kind = tex != 0 ? GL_TEXTURE : 0;
    a.name = tex;
    a.textarget = textarget;
    a.level = level;
    a.zoffset = z;
    a.is3d = true;
    on_attach(target, point, a);
    if (g_recording) {
        Cmd& c = rec(kFbTexture3D);
        c.a[0] = target;
        c.a[1] = point;
        c.a[2] = textarget;
        c.a[3] = tex;
        c.a[4] = static_cast<std::uint64_t>(level);
        c.a[5] = static_cast<std::uint64_t>(z);
    }
}

// 0.6.9 (multiview R2): the game's word that a framebuffer's content is no longer needed. Not in the scene's layers while
// both eyes are drawn in them: the right eye's layer is read in the replay, after the live pass (mv_invalidating).
void h_glInvalidateFramebuffer(GLenum target, GLsizei n, const GLenum* points) {
    if (g_mv_game != 0 && on_gl() && !g_replaying && mv_invalidating(target)) return;
    glInvalidateFramebuffer(target, n, points);
}
void h_glInvalidateSubFramebuffer(GLenum target, GLsizei n, const GLenum* points, GLint x, GLint y, GLsizei w, GLsizei h) {
    if (g_mv_game != 0 && on_gl() && !g_replaying && mv_invalidating(target)) return;
    glInvalidateSubFramebuffer(target, n, points, x, y, w, h);
}
using PFN_Discard = void (*)(GLenum, GLsizei, const GLenum*);
PFN_Discard r_discard = nullptr;
void h_discard(GLenum target, GLsizei n, const GLenum* points) {
    if (g_mv_game != 0 && on_gl() && !g_replaying && mv_invalidating(target)) return;
    if (r_discard != nullptr) r_discard(target, n, points);
}

// Read back at the game's own size: from a picture at the scene's, through the flat one.
void h_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void* to) {
    if (!on_gl() || g_replaying || !fb_scaled(g_state.read_fb) || g_fbo[kFlatTarget] == 0) {
        glReadPixels(x, y, w, h, fmt, type, to);
        return;
    }
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_fbo[kFlatTarget]);
    glBlitFramebuffer(0, 0, scene_w(), scene_h(), 0, 0, g_game_w, g_game_h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_fbo[kFlatTarget]);
    glReadPixels(x, y, w, h, fmt, type, to);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, real_read_fb(g_state.read_fb));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, real_fb(g_state.draw_fb));
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

#include "gl/picture_mods.inl"  // 1.0.1 (item 68)
// 1.0.1 (item 72, gl/night_city.h): the game hands over a picture (its first level): is it one of the far city's two (its own or
// Revived's HD one in its place)? Only pictures of just their sizes are looked at.
void night_picture(GLsizei w, GLsizei h, GLsizei bytes, const void* data) {
    if (on_gl() && g_replaying) return;
    const bool may = data != nullptr && w == h && (w == 1024 || w == 2048 || w == 4096);
    bool any = false;
    for (const auto& s : g_night.skyline) any = any || s.load(std::memory_order_relaxed) != 0;
    if (!may && !any) return;
    const GLuint tex = glyph_bound();
    g_night.forget(tex);
    if (!may || tex == 0) return;
    std::uint64_t key = 0;
    {
        std::lock_guard<std::mutex> lock(g_mods.lock);
        if (!g_mods.hd_looked) mods_find_hd();
        if (!g_mods.hd.key_at(data, key)) {
            if (bytes != w * h / 2 || w == 4096) return;  // (the game's own are ETC1)
            key = mods::picture_key(data, static_cast<std::size_t>(bytes));
        }
    }
    if (!night::far_city(key)) return;
    for (auto& s : g_night.skyline) {
        GLuint none = 0;
        if (s.compare_exchange_strong(none, tex)) break;
    }
    TVR_LOG_LIMITED(4, kInfo, "gl: 1.0.1 the city by night: the far city's picture %016llx is here (%dx%d, texture %u)",
                    static_cast<unsigned long long>(key), w, h, tex);
}

// 1.0.1 (item 87, gl/web_paint.h): ... or one with webs in it?
void web_picture(GLsizei w, GLsizei h, GLsizei bytes, const void* data) {
    if (on_gl() && g_replaying) return;
    const bool may = data != nullptr && webs::may_be(w, h, bytes);
    if (!may && g_webs.most.load(std::memory_order_acquire) == 0) return;
    const GLuint tex = glyph_bound();
    g_webs.forget(tex);
    if (!may || tex == 0) return;
    const webs::Kind kind = webs::picture(mods::picture_key(data, static_cast<std::size_t>(bytes)));
    if (kind == webs::kNone) return;
    if (!g_webs.keep(tex, kind)) TVR_LOG_LIMITED(2, kWarn, "gl: 1.0.1 web pictures: no room for texture %u (kind %d)", tex, static_cast<int>(kind));
}

void h_glTexImage2D(GLenum t, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void* data) {
    const CostTimer cost(kCostTextures);  // 1.0.1 (perf87)
    if (on_gl() && !g_replaying) before_texture_write(t);
    if (mods_image(t, level, static_cast<GLenum>(ifmt), w, h, fmt, type, w * h * 4, data)) {  // 1.0.1 (item 68)
        if (level == 0 && g_glyph_known.load() != 0) glyph_forget(glyph_bound());
        return;
    }
    std::vector<std::uint8_t> lefty;  // 0.6.9 (item L): a prompt atlas's left-handed copy, when it is one and the option is on
    glTexImage2D(t, level, ifmt, w, h, border, fmt, type, glyph_upload(t, level, w, h, fmt, type, data, lefty));
    GL_THREAD_ONLY();
    note_texture_level(t, level, {w, h, static_cast<GLenum>(ifmt), fmt, type, 0});
    const int u = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
    if (t == GL_TEXTURE_2D && level == 0 && u >= 0 && u < kUnits) {
        const GLuint tex = g_state.tex2d[u];
        g_tex_size[tex] = {w, h};
        if (tex != 0 && tex == g_sun.tex) g_sun.own = g_sun.now = w == h ? w : 0;  // 1.0.0 (shad74): the game made it again
        if (g_sun.own == 0) g_sun.tex = 0;
        const bool was = g_scaled_tex.erase(tex) != 0;
        g_blank_tex.erase(tex);
        if (tex != 0 && data == nullptr && border == 0 && w == g_game_w && h == g_game_h) {
            g_blank_tex[tex] = {ifmt, fmt, type};
            if (was) scale_drawn_texture(tex, GL_TEXTURE_2D, 0);  // (it is drawn into already)
        }
        update_target_kind();
    }
}

void h_glTexSubImage2D(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void* data) {
    const CostTimer cost(kCostTextures);  // 1.0.1 (perf87)
    if (on_gl() && !g_replaying) {
        before_texture_write(t);
        if (t == GL_TEXTURE_2D) g_blank_tex.erase(bound_texture(t));  // (filled by the game, not drawn into)
    }
    if (mods_part(t)) return;  // 1.0.1 (item 68)
    std::vector<std::uint8_t> lefty;  // 0.6.9 (item L): the whole level filled at once is looked at as glTexImage2D's is
    if (x == 0 && y == 0) data = glyph_upload(t, level, w, h, fmt, type, data, lefty);
    glTexSubImage2D(t, level, x, y, w, h, fmt, type, data);
}

void h_glCompressedTexImage2D(GLenum t, GLint level, GLenum ifmt, GLsizei w, GLsizei h, GLint border, GLsizei bytes, const void* data) {
    const CostTimer cost(kCostTextures);  // 1.0.1 (perf87)
    if (on_gl() && !g_replaying) before_texture_write(t);
    if (t == GL_TEXTURE_2D && level == 0 && g_glyph_known.load() != 0) glyph_forget(glyph_bound());  // 0.6.9 (item L)
    if (t == GL_TEXTURE_2D && level == 0) night_picture(w, h, bytes, data);  // 1.0.1 (item 72)
    if (t == GL_TEXTURE_2D && level == 0) web_picture(w, h, bytes, data);  // 1.0.1 (item 87)
    if (mods_image(t, level, ifmt, w, h, 0, 0, bytes, data)) return;  // 1.0.1 (item 68)
    glCompressedTexImage2D(t, level, ifmt, w, h, border, bytes, data);
    GL_THREAD_ONLY();
    note_texture_level(t, level, {w, h, ifmt, 0, 0, bytes});
    if (t == GL_TEXTURE_2D && level == 0) {
        const GLuint tex = bound_texture(t);
        g_tex_size[tex] = {w, h};
        g_blank_tex.erase(tex);
        g_scaled_tex.erase(tex);
    }
}

void h_glCompressedTexSubImage2D(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLsizei bytes, const void* data) {
    const CostTimer cost(kCostTextures);  // 1.0.1 (perf87)
    if (on_gl() && !g_replaying) before_texture_write(t);
    if (mods_part(t)) return;  // 1.0.1 (item 68)
    glCompressedTexSubImage2D(t, level, x, y, w, h, fmt, bytes, data);
}

// A renderbuffer is only ever drawn into: one of the game's screen size is made at the scene's.
bool scale_renderbuffer(const RbMade& how, GLsizei w, GLsizei h) {
    if (!on_gl() || g_replaying || g_state.renderbuffer == 0) return false;
    const bool screen = w == g_game_w && h == g_game_h;
    if (screen) g_rb_made[g_state.renderbuffer] = how;
    else g_rb_made.erase(g_state.renderbuffer);
    if (screen && reshaped()) {
        g_scaled_rb.insert(g_state.renderbuffer);
        return true;
    }
    g_scaled_rb.erase(g_state.renderbuffer);
    return false;
}

// The surfaces the game made at its screen's size before the scene's was known (its resize() comes before the headset
// starts): made again at it. Between frames, and they hold nothing yet that a frame does not draw again.
void scale_made_surfaces() {
    std::vector<std::pair<GLuint, Attach>> drawn;
    for (const auto& [fb, f] : g_fbos) {
        for (const Attach& a : f.att) {
            if (a.kind == GL_TEXTURE && a.name != 0 && !a.is3d) drawn.emplace_back(fb, a);
        }
    }
    for (const auto& [fb, a] : drawn) scale_drawn_texture(a.name, a.textarget, a.level);
    GLint bound = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &bound);
    int made = 0;
    for (const auto& [rb, how] : g_rb_made) {
        if (g_scaled_rb.count(rb) != 0) continue;
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        if (how.ms < 0) glRenderbufferStorage(GL_RENDERBUFFER, how.format, scene_w(), scene_h());
        else r_rbms[how.ms](GL_RENDERBUFFER, how.samples, how.format, scene_w(), scene_h());
        g_scaled_rb.insert(rb);
        made++;
    }
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(bound));
    if (made > 0) LOGI("gl: %d screen-sized renderbuffers made again at %dx%d", made, scene_w(), scene_h());
    update_scale();
}

// 0.6.7 (set_scene_size between frames: the Resolution changed in the headset's VR menu): every surface the layer made at
// the scene's size made again at the new one, as the start made them (empty: a frame draws them again before they are
// shown), level 0 as scale_drawn_texture makes it (a smaller level stays as it was, as there); foveation is looked at
// again on all of them, and the driver's viewport and scissor are the game's own in the new dots (set_scene_size then makes
// the eyes' targets again: remake_targets_keeping). False: the driver had no memory for them (GL_OUT_OF_MEMORY).
// 0.6.7 (res42): each surface's own errors read at once: one the driver refuses for another reason (a copy's sized format)
// is left to the game's next copy into it, as one with nothing known to make it with; no memory fails the whole change.
bool rescale_scene_surfaces() {
    while (glGetError() != GL_NO_ERROR) {
    }
    const auto take_errors = []() {  // (GL_OUT_OF_MEMORY first, whatever came before it)
        GLenum first = GL_NO_ERROR;
        for (GLenum e = glGetError(); e != GL_NO_ERROR; e = glGetError()) {
            if (first == GL_NO_ERROR || e == GL_OUT_OF_MEMORY) first = e;
        }
        return first;
    };
    GLint tex_bound = 0, rb_bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex_bound);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb_bound);
    const int w = scene_w(), h = scene_h();
    int textures = 0, renderbuffers = 0;
    bool oom = false;
    std::vector<GLuint> lost;
    for (const GLuint tex : g_scaled_tex) {
        const auto of = g_tex_of.find(tex);
        if (of == g_tex_of.end() || of->second.levels[0].empty() || of->second.levels[0][0].type == 0) {
            lost.push_back(tex);  // (nothing known to make it with: the game's next copy into it makes it, at the new size)
            continue;
        }
        std::vector<TexLevel>& levels = of->second.levels[0];
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(levels[0].internal), w, h, 0, levels[0].format, levels[0].type,
                     nullptr);
        const GLenum err = take_errors();
        oom = oom || err == GL_OUT_OF_MEMORY;
        g_fov.tex_done.erase(tex);
        g_fov.tex_refused.erase(tex);
        if (err != GL_NO_ERROR) {
            lost.push_back(tex);
            continue;
        }
        levels[0].w = w;
        levels[0].h = h;
        textures++;
    }
    for (const GLuint tex : lost) g_scaled_tex.erase(tex);
    for (const GLuint rb : g_scaled_rb) {
        const auto how = g_rb_made.find(rb);
        if (how == g_rb_made.end()) continue;
        if (g_chip.color_small && rb == g_chip.color_rb) continue;  // 0.6.9 (scene_msaa: reverted first; never drawn)
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        if (how->second.ms < 0) glRenderbufferStorage(GL_RENDERBUFFER, how->second.format, w, h);
        else r_rbms[how->second.ms](GL_RENDERBUFFER, how->second.samples, how->second.format, w, h);
        oom = oom || take_errors() == GL_OUT_OF_MEMORY;
        renderbuffers++;
    }
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex_bound));
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(rb_bound));
    for (int t = 0; t <= kFlatTarget; t++) {  // (made again next: their names may come back for others)
        g_fov.tex_done.erase(g_tex[t]);
        g_fov.tex_refused.erase(g_tex[t]);
        g_fov.fb_done.erase(g_fbo[t]);
    }
    g_draw_scaled = fb_scaled(g_state.draw_fb);
    g_draw_sun = sun_times(g_state.draw_fb);
    set_real_view();
    if (oom) {
        LOGW("gl: the scene's size %dx%d: the driver has no memory for it", w, h);
        return false;
    }
    LOGI("gl: the scene's size is now %dx%d: %d textures and %d renderbuffers of the game's made again at it (%zu left to "
         "its next copy)", w, h, textures, renderbuffers, lost.size());
    return true;
}

// 0.6.9 (scene_msaa): the runtime makes a surface of its anti-aliased scene again while it is on the chip: back to 0.6.8's
// way at the next frame and learnt again; the depth, still beside texture 45's samples until then, made through the
// extension's own (its framebuffer stays complete), as the runtime's own at the revert. -1: as asked.
int chip_restore_as(int asked) {
    if (!g_chip.on || !on_gl() || g_replaying || g_state.renderbuffer == 0) return -1;
    const GLuint rb = g_state.renderbuffer;
    if (rb != g_chip.depth_rb && rb != g_chip.color_rb) return -1;
    chip_changed("the runtime made its scene's renderbuffer again");
    if (rb == g_chip.color_rb) {
        g_chip.color_small = false;  // (at its size again: drawn no more until the revert attaches it)
        return -1;
    }
    g_chip.depth_ms_was = asked;
    return asked >= 0 && r_rbms[kRbmsOwnExt] != nullptr ? kRbmsOwnExt : -1;
}

void h_glRenderbufferStorage(GLenum t, GLenum fmt, GLsizei w, GLsizei h) {
    chip_restore_as(-1);
    const bool scaled = scale_renderbuffer({-1, 0, fmt}, w, h);
    glRenderbufferStorage(t, fmt, scaled ? scene_w() : w, scaled ? scene_h() : h);
    GL_THREAD_ONLY();
    g_rb_size[g_state.renderbuffer] = {w, h};
    update_target_kind();
}

template <int K>
void h_rbms(GLenum t, GLsizei samples, GLenum fmt, GLsizei w, GLsizei h) {
    const int k = chip_restore_as(K);  // 0.6.9 (scene_msaa)
    const bool scaled = scale_renderbuffer({K, samples, fmt}, w, h);
    (k >= 0 ? r_rbms[k] : r_rbms[K])(t, samples, fmt, scaled ? scene_w() : w, scaled ? scene_h() : h);
    GL_THREAD_ONLY();
    g_rb_size[g_state.renderbuffer] = {w, h};
    update_target_kind();
}

void h_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
    const CostTimer cost(kCostBuffers);  // 1.0.1 (perf87)
    if (!on_gl() || g_replaying) {
        glBufferData(target, size, data, usage);
        return;
    }
    before_buffer_write(target);
    glBufferData(target, size, data, usage);
    const GLuint name = target == GL_ARRAY_BUFFER ? g_state.array_buffer
                        : target == GL_ELEMENT_ARRAY_BUFFER ? g_state.element_buffer
                                                              : 0;
    if (name != 0) {
        Buffer& b = g_buffers[name];
        b.size = size;
        b.usage = usage;
        b.mapped = nullptr;
        b.ranges.clear();
        b.cpu_valid = b.cpu_wanted && size > 0;
        if (b.cpu_valid) {
            const auto* from = static_cast<const std::uint8_t*>(data);
            if (from != nullptr) b.cpu.assign(from, from + size);
            else b.cpu.assign(static_cast<size_t>(size), 0);
        }
        skin::forget_buffer(name);
    }
    obj_idx_write(target, kObjWhole, 0, size, data);  // 1.0.1 (item 19)
    obj_note_write(target, kObjWhole);  // 0.6.9 (warp_objects; after the entry above: a new buffer is written too)
}

// The buffer bound for indices, about to be written, if index_range keeps anything of it.
Buffer* written_indices(GLenum target) {
    if (target != GL_ELEMENT_ARRAY_BUFFER || g_state.element_buffer == 0) return nullptr;
    const auto it = g_buffers.find(g_state.element_buffer);
    if (it == g_buffers.end() || !it->second.cpu_wanted) return nullptr;
    it->second.ranges.clear();
    return &it->second;
}

void h_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) {
    const CostTimer cost(kCostBuffers);  // 1.0.1 (perf87)
    if (on_gl() && !g_replaying) {
        before_buffer_write(target);
        obj_idx_write(target, kObjPiece, offset, size, data);  // 1.0.1 (item 19)
        obj_note_write(target, kObjPiece, offset, size);  // 0.6.9 (warp_objects); 1.0.1: its bytes
        if (Buffer* b = written_indices(target)) {
            if (b->cpu_valid && offset >= 0 && size >= 0 && static_cast<size_t>(offset + size) <= b->cpu.size()) {
                std::memcpy(b->cpu.data() + offset, data, static_cast<size_t>(size));
            }
        }
    }
    glBufferSubData(target, offset, size, data);
}

void* h_map(GLenum target, GLenum access) {
    if (on_gl() && !g_replaying && access == kWriteOnly) {
        before_buffer_write(target);
    }
    if (on_gl() && !g_replaying) {  // 0.6.9 (warp_objects): any map may write (1.0.1: the whole buffer, bytes unknown)
        obj_idx_write(target, kObjMapped, 0, 0, nullptr);
        obj_note_write(target, kObjMapped);
    }
    void* p = r_map(target, access);
    if (on_gl() && !g_replaying) {
        if (Buffer* b = written_indices(target)) b->mapped = p;
    }
    return p;
}

GLboolean h_unmap(GLenum target) {
    if (on_gl() && !g_replaying) {
        Buffer* b = written_indices(target);
        if (b != nullptr && b->mapped != nullptr) {  // what the game wrote, taken from where it wrote it: no wait for the GPU
            if (b->cpu_valid) std::memcpy(b->cpu.data(), b->mapped, b->cpu.size());
            b->mapped = nullptr;
        }
    }
    return r_unmap(target);
}

// A buffer the game deletes while it is bound is unbound at once (GL's rule), also from the attributes reading it: the
// game counts on it and gives its next arrays from its own memory without binding 0 first. Keeping the dead name bound
// made those pointers offsets into it, and apply_state's bind of it a new, empty buffer of that name.
void unbind_deleted_buffer(GLuint name) {
    if (name == 0) return;
    bool bound = false;
    if (g_state.array_buffer == name) {
        bound = true;
        g_state.array_buffer = 0;
        if (g_recording) {  // (the real delete waits for the replay)
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            rec_bind_buffer(GL_ARRAY_BUFFER, 0);
        }
    }
    if (g_state.element_buffer == name) {
        bound = true;
        g_state.element_buffer = 0;
        if (g_recording) {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            rec_bind_buffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        }
    }
    for (AttribState& a : g_state.attrib) {
        if (a.buffer != name) continue;
        bound = true;
        a.buffer = 0;
        a.pointer = nullptr;  // (an offset into nothing: no memory of the game's to copy)
    }
    if (bound) g_bound_deletes++;
}

void h_glDeleteBuffers(GLsizei n, const GLuint* names) {
    if (!on_gl() || !g_recording) {
        glDeleteBuffers(n, names);
        if (on_gl()) {
            for (GLsizei i = 0; i < n; i++) {
                unbind_deleted_buffer(names[i]);
                g_buffers.erase(names[i]);
                skin::forget_buffer(names[i]);
            }
        }
        return;
    }
    for (GLsizei i = 0; i < n; i++) {
        unbind_deleted_buffer(names[i]);
        g_del_buffers.push_back(names[i]);
    }
}

void forget_texture(GLuint t) {
    if (sun_depth == t) sun_depth = 0;
    if (t != 0 && g_sun.tex == t) g_sun.tex = 0, g_sun.own = g_sun.now = 0;  // 1.0.0 (shad74)
    g_aniso_tex.erase(t);  // 0.6.8 (perf44)
    g_tex_size.erase(t);
    g_blank_tex.erase(t);
    g_scaled_tex.erase(t);
    if (!g_recording) g_tex_of.erase(t);  // (else after the replay, which may need its copies)
    bool bound = false;
    for (int u = 0; u < kUnits; u++) {
        const auto unbind = [&](GLuint& now, GLenum target) {
            if (now != t || t == 0) return;
            now = 0;
            bound = true;
            if (!g_recording) return;
            // (the real delete waits for the replay: what it would unbind is unbound here)
            glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(u));
            glBindTexture(target, 0);
            rec2(kActiveTexture, GL_TEXTURE0 + static_cast<GLenum>(u));
            rec2(kBindTexture, target, 0);
        };
        unbind(g_state.tex2d[u], GL_TEXTURE_2D);
        unbind(g_state.cube[u], GL_TEXTURE_CUBE_MAP);
        unbind(g_state.tex3d[u], kTexture3D);
    }
    if (!bound) return;
    g_bound_deletes++;
    if (g_recording) {
        glActiveTexture(g_state.active_unit);
        rec2(kActiveTexture, g_state.active_unit);
    }
}

void h_glDeleteTextures(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n && g_glyph_known.load() != 0; i++) glyph_forget(names[i]);  // 0.6.9 (item L)
    mods_deleted(n, names);  // 1.0.1 (item 68)
    for (GLsizei i = 0; i < n; i++) g_night.forget(names[i]), g_webs.forget(names[i]);  // 1.0.1 (items 72, 87)
    if (!on_gl()) {
        glDeleteTextures(n, names);
        return;
    }
    for (GLsizei i = 0; i < n; i++) {
        forget_texture(names[i]);
        if (g_chip.known && names[i] == g_chip.tex && names[i] != 0) g_chip.gone |= kGoneTex;  // 0.6.9 (scene_msaa)
        if (g_recording) g_del_textures.push_back(names[i]);
    }
    if (!g_recording) glDeleteTextures(n, names);
}

void h_glDeleteFramebuffers(GLsizei n, const GLuint* names) {
    if (!on_gl()) {
        glDeleteFramebuffers(n, names);
        return;
    }
    for (GLsizei i = 0; i < n; i++) {
        const GLuint f = names[i];
        if (f == 0) continue;
        if (g_chip.known && f == g_chip.ms_fb) g_chip.gone |= kGoneFb;  // 0.6.9 (scene_msaa)
        if (g_chip.known && f == g_chip.resolve_fb) g_chip.gone |= kGoneResolveFb;
        if (!g_recording) g_fbos.erase(f);  // (else after the replay: its attachments at the frame's start are put back)
        if (g_state.draw_fb == f || g_state.read_fb == f) {
            if (g_state.draw_fb == f) g_state.draw_fb = 0;
            if (g_state.read_fb == f) g_state.read_fb = 0;
            glBindFramebuffer(GL_FRAMEBUFFER, real_fb(0));
            update_target_kind();
            if (g_recording) rec2(kBindFramebuffer, GL_FRAMEBUFFER, 0);
        }
        if (g_recording) g_del_fbos.push_back(f);
    }
    if (!g_recording) glDeleteFramebuffers(n, names);
}

void h_glDeleteRenderbuffers(GLsizei n, const GLuint* names) {
    if (!on_gl()) {
        glDeleteRenderbuffers(n, names);
        return;
    }
    for (GLsizei i = 0; i < n; i++) {
        if (g_chip.known && names[i] != 0 && names[i] == g_chip.color_rb) g_chip.gone |= kGoneColorRb;  // 0.6.9
        if (g_chip.known && names[i] != 0 && names[i] == g_chip.depth_rb) g_chip.gone |= kGoneDepthRb;
        g_rb_size.erase(names[i]);
        g_scaled_rb.erase(names[i]);
        g_rb_made.erase(names[i]);
        if (g_state.renderbuffer == names[i]) g_state.renderbuffer = 0;
        if (g_recording) g_del_rbs.push_back(names[i]);
    }
    if (!g_recording) glDeleteRenderbuffers(n, names);
}

void pc_forget(GLuint program);
void h_glDeleteProgram(GLuint name) {
    pc_forget(name);  // 1.0.1 (perf76): its attributes' places, kept for the program cache, gone with it
    if (on_gl() && g_recording) {
        g_del_programs.push_back(name);
        return;
    }
    glDeleteProgram(name);
}

void h_glShaderSource(GLuint shader, GLsizei count, const GLchar* const* strings, const GLint* lengths) {
    GLint type = 0;
    glGetShaderiv(shader, GL_SHADER_TYPE, &type);
    if ((type != GL_VERTEX_SHADER && type != GL_FRAGMENT_SHADER) || count <= 0 || strings == nullptr) {
        glShaderSource(shader, count, strings, lengths);
        return;
    }
    std::string src;
    for (GLsizei i = 0; i < count; i++) {
        if (strings[i] == nullptr) continue;
        if (lengths != nullptr && lengths[i] >= 0) src.append(strings[i], static_cast<size_t>(lengths[i]));
        else src.append(strings[i]);
    }
    if (type == GL_FRAGMENT_SHADER) {
        const std::string fout = webs::web_fragment(night::night_fragment(sun_filter(inject_fragment(src))));  // 1.0.0 (shad74): the sun's shadows' smooth edges
        const GLchar* fp = fout.c_str();
        glShaderSource(shader, 1, &fp, nullptr);
        // 0.6.8: the game's own text kept, should a program with it fail to link (h_glLinkProgram; at most 256 kept)
        std::lock_guard<std::mutex> lock(g_cut_mutex);
        if (fout.size() != src.size()) {
            if (g_cut_sources.size() >= 256) g_cut_sources.clear();
            g_cut_sources[shader] = src;
        } else {
            g_cut_sources.erase(shader);
        }
        return;
    }
    const std::string out = inject(night::night_vertex(src));  // 1.0.1 (item 72)
    const GLchar* p = out.c_str();
    glShaderSource(shader, 1, &p, nullptr);
    if (out.size() == src.size()) {
        TVR_LOG_LIMITED(20, kWarn, "gl: a vertex shader without a main to wrap (%zu bytes)", src.size());
    }
}

// ---- 1.0.1 (perf76, option program_cache; GitHub's known issue "shader stutters", loads of 4-4.8 s: the game's programs
// made one after another at its start, ~10 ms each in run21, steps of up to 840 ms after cutscenes in sweep row 11, and
// each multiview twin 2-16 ms between frames, log75 l.456-563, ~50 of them in the first 11 s): each program the game links,
// and each twin the layer makes, kept as the driver's binary in the app's cache folder, keyed by the driver (GL_VENDOR,
// GL_RENDERER, GL_VERSION, its shading language's), the FINAL texts of its shaders (every rewrite of the layer in them:
// stereo, the cut, the smooth shadows, the arm fade, the twin's views and its depth digits) and its attributes' places;
// a second sum of the same in the file is checked too. Linked again from the binary next time; a binary the driver refuses
// (a GL error or link status false) or a file not right is deleted and the program linked from its source at once (the
// game's compiled shaders stay attached; a twin's compiled then): never black, never another program's. The
// "gl: 1.0.1 program cache" lines: hits, misses, refusals and the milliseconds each way took.
std::atomic<bool> g_pc_on{false};
std::mutex g_pc_mutex;
std::string g_pc_dir;                                                         // set_program_cache's folder
std::unordered_map<GLuint, std::vector<std::pair<std::string, GLuint>>> g_pc_attribs;  // glBindAttribLocation's, by program
struct PcCount {
    int hits = 0, misses = 0, refused = 0, saved = 0;
    double hit_ms = 0, miss_ms = 0, save_ms = 0;
};
PcCount g_pc[2];             // [0] the game's programs, [1] the multiview twins
double g_pc_last = 0;        // the last program's time while its counts are not yet told (0: all told)
uint64_t g_pc_driver = 0;    // the driver's part of every key (0: not read yet)
bool g_pc_crashed = false;   // the last run crashed as it took a kept binary: not used this start
constexpr uint32_t kPcFormat = 1;  // the files' layout (another: every kept binary thrown away)
constexpr uint32_t kPcMagic = 0x43505654u;  // 'TVPC'

struct PcKey {
    uint64_t name = 0;   // the file's name (0: not kept)
    uint64_t check = 0;  // a second sum of the same, kept in the file and checked
    std::vector<std::pair<std::string, GLuint>> at;  // the attributes' places in it: a binary taken is checked to have them
};
struct PcSum {
    uint64_t a = 1469598103934665603ull, b = 0x9e3779b97f4a7c15ull;
    void mix(const void* data, size_t n) {
        const auto* p = static_cast<const unsigned char*>(data);
        for (size_t i = 0; i < n; i++) {
            a = (a ^ p[i]) * 1099511628211ull;  // FNV-1a
            b = b * 31 + p[i] + 1;              // and another kind of sum
        }
        const uint64_t len = n;  // (a separator: "ab"+"c" is not "a"+"bc")
        for (int i = 0; i < 8; i++) {
            a = (a ^ ((len >> (8 * i)) & 0xff)) * 1099511628211ull;
            b = b * 31 + ((len >> (8 * i)) & 0xff) + 1;
        }
    }
};
struct PcHead {
    uint32_t magic, layout, format, length;
    uint64_t check;  // the key's second sum
    uint64_t body;   // the binary's own sum: a damaged file never reaches the driver
};
uint64_t pc_body_sum(const char* p, size_t n) {
    PcSum s;
    s.mix(p, n);
    return s.a ^ s.b;
}

bool pc_is_kept_file(const std::string& n) {
    return (n.size() > 4 && n.compare(n.size() - 4, 4, ".bin") == 0) || n.find(".bin.tmp") != std::string::npos;
}

std::vector<std::string> pc_list(const std::string& dir) {  // the kept binaries' (and left temporary files') names
    std::vector<std::string> out;
#if defined(_WIN32)
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = it->path().filename().string();
        if (pc_is_kept_file(n)) out.push_back(n);
    }
#else
    if (DIR* d = ::opendir(dir.c_str())) {
        while (const dirent* e = ::readdir(d)) {
            if (pc_is_kept_file(e->d_name)) out.emplace_back(e->d_name);
        }
        ::closedir(d);
    }
#endif
    return out;
}

// The driver's part of the keys (0: none yet: not kept), read once on a GL thread; the folder emptied when its binaries
// were made by another driver or layout (their keys never match again: only their room freed) or it holds too many.
uint64_t pc_driver() {
    std::lock_guard<std::mutex> lock(g_pc_mutex);
    if (g_pc_driver != 0 || g_pc_dir.empty() || g_pc_crashed) return g_pc_driver;
    PcSum s;
    s.mix(&kPcFormat, sizeof kPcFormat);
    for (const GLenum name : {GL_VENDOR, GL_RENDERER, GL_VERSION, GL_SHADING_LANGUAGE_VERSION}) {
        const auto* t = reinterpret_cast<const char*>(glGetString(name));
        if (t == nullptr) return 0;
        s.mix(t, std::strlen(t));
    }
    const uint64_t driver = s.a == 0 ? 1 : s.a;
    const std::string stamp = g_pc_dir + "/driver.txt";
    unsigned long long was = 0;
    if (FILE* f = std::fopen(stamp.c_str(), "r")) {
        if (std::fscanf(f, "%llx", &was) != 1) was = 0;
        std::fclose(f);
    }
    const std::vector<std::string> kept = pc_list(g_pc_dir);
    // (the last run crashed in the driver as it took a kept binary: none is trusted again; as the port's other calls that
    // crashed, off while that is the last crash, and said)
    if (crash::last_crash_in(crash::kPhaseProgramCache)) {
        for (const std::string& n : kept) std::remove((g_pc_dir + "/" + n).c_str());
        g_pc_crashed = true;
        LOGW("gl: 1.0.1 program cache: not used this start: the last run crashed as the driver took a kept binary (%zu thrown "
             "away; every program linked from its source)", kept.size());
        return 0;
    }
    if (was != driver || kept.size() > 4000) {
        for (const std::string& n : kept) std::remove((g_pc_dir + "/" + n).c_str());
        FILE* f = std::fopen(stamp.c_str(), "w");
        const bool written = f != nullptr && std::fprintf(f, "%016llx\n", static_cast<unsigned long long>(driver)) > 0;
        if (f != nullptr && std::fclose(f) != 0) std::remove(stamp.c_str());
        if (!written) {
            LOGW("gl: 1.0.1 program cache: its folder %s cannot be written: every program linked from its source this run",
                 g_pc_dir.c_str());
        } else if (!kept.empty()) {
            LOGI("gl: 1.0.1 program cache: %zu kept binaries of %s thrown away", kept.size(),
                 was != driver ? "another driver or layout" : "too many");
        }
    }
    g_pc_driver = driver;
    return driver;
}

// A program's key from its final texts and attributes' places (kind 0 the game's, 1 a twin); none (0) when the option is
// off, the folder or the driver not known or a text missing.
PcKey pc_key_of(int kind, const std::string& vs, const std::string& fs, std::vector<std::pair<std::string, GLuint>> at) {
    if (!g_pc_on.load(std::memory_order_relaxed) || vs.empty() || fs.empty()) return {};
    const uint64_t driver = pc_driver();
    if (driver == 0) return {};
    PcSum s;
    s.mix(&driver, sizeof driver);
    s.mix(&kind, sizeof kind);
    s.mix(vs.data(), vs.size());
    s.mix(fs.data(), fs.size());
    std::sort(at.begin(), at.end());
    for (const auto& a : at) {
        s.mix(a.first.data(), a.first.size());
        s.mix(&a.second, sizeof a.second);
    }
    return {s.a == 0 ? 1 : s.a, s.b, std::move(at)};
}

// The game's program's key: its attached shaders' texts as the driver compiled them, its attributes as the game bound them.
PcKey pc_key(GLuint program) {
    if (!g_pc_on.load(std::memory_order_relaxed)) return {};
    GLuint shaders[8] = {};
    GLsizei n = 0;
    glGetAttachedShaders(program, 8, &n, shaders);
    if (n <= 0 || n > 8) return {};
    std::string text[2];
    for (GLsizei i = 0; i < n; i++) {
        GLint type = 0, len = 0;
        glGetShaderiv(shaders[i], GL_SHADER_TYPE, &type);
        glGetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &len);
        const int k = type == GL_VERTEX_SHADER ? 0 : type == GL_FRAGMENT_SHADER ? 1 : -1;
        if (k < 0 || len <= 1 || !text[k].empty()) return {};
        text[k].resize(static_cast<size_t>(len));
        GLsizei got = 0;
        glGetShaderSource(shaders[i], len, &got, text[k].data());
        text[k].resize(static_cast<size_t>(std::max(got, 0)));
    }
    std::vector<std::pair<std::string, GLuint>> at;
    {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        const auto it = g_pc_attribs.find(program);
        if (it != g_pc_attribs.end()) at = it->second;
    }
    return pc_key_of(0, text[0], text[1], std::move(at));
}

// A twin's key: its texts and the attributes' places it takes from the game's program (mv_make_twin binds them so).
PcKey pc_twin_key(GLuint game, const char* vs, const char* fs) {
    if (!g_pc_on.load(std::memory_order_relaxed)) return {};
    std::vector<std::pair<std::string, GLuint>> at;
    GLint attribs = 0;
    glGetProgramiv(game, GL_ACTIVE_ATTRIBUTES, &attribs);
    for (GLint i = 0; i < attribs; i++) {
        char buf[64];
        GLsizei len = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveAttrib(game, static_cast<GLuint>(i), sizeof buf, &len, &size, &type, buf);
        const GLint where = glGetAttribLocation(game, buf);
        if (where >= 0) at.emplace_back(buf, static_cast<GLuint>(where));
    }
    return pc_key_of(1, vs, fs, std::move(at));
}

std::string pc_path(uint64_t name) {
    char file[32];
    std::snprintf(file, sizeof file, "/%016llx.bin", static_cast<unsigned long long>(name));
    std::lock_guard<std::mutex> lock(g_pc_mutex);
    return g_pc_dir.empty() ? std::string() : g_pc_dir + file;
}

std::string pc_line() {  // (under g_pc_mutex)
    char line[500];
    std::snprintf(line, sizeof line, "the game's programs: %d from the driver's binary (%.0f ms in all), %d linked from the "
                  "source (%.0f ms in all, %d kept in %.0f ms), %d binaries refused (linked from the source); the multiview "
                  "twins: %d from the binary (%.0f ms), %d made from the source (%.0f ms, %d kept in %.0f ms), %d refused",
                  g_pc[0].hits, g_pc[0].hit_ms, g_pc[0].misses, g_pc[0].miss_ms, g_pc[0].saved, g_pc[0].save_ms,
                  g_pc[0].refused, g_pc[1].hits, g_pc[1].hit_ms, g_pc[1].misses, g_pc[1].miss_ms, g_pc[1].saved,
                  g_pc[1].save_ms, g_pc[1].refused);
    return line;
}

void pc_report(const char* what) {
    std::string line;
    {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        const int all = g_pc[0].hits + g_pc[0].misses + g_pc[0].refused + g_pc[1].hits + g_pc[1].misses + g_pc[1].refused;
        if (all > 3 && all % 50 != 0 && std::strncmp(what, "refused", 7) != 0) return;
        line = pc_line();
    }
    TVR_LOG_LIMITED(40, kInfo, "gl: 1.0.1 program cache (option program_cache On, %s): %s", what, line.c_str());
}

// Each frame: the counts told once no program was made for 5 s (the loads' and the streets' whole sums, in any log).
void pc_settled() {
    std::string line;
    {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        if (g_pc_last == 0 || now_seconds() - g_pc_last < 5.0) return;
        g_pc_last = 0;
        line = pc_line();
    }
    TVR_LOG_LIMITED(60, kInfo, "gl: 1.0.1 program cache (option program_cache On, so far): %s", line.c_str());
}

// True: the program linked from its kept binary. False: not (none kept, the option off, or refused: the file deleted):
// link it from its source.
bool pc_load(GLuint program, const PcKey& key, int kind, double t0) {
    if (key.name == 0) return false;
    const std::string path = pc_path(key.name);
    if (path.empty()) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        { std::lock_guard<std::mutex> lock(g_pc_mutex); g_pc[kind].misses++; g_pc_last = now_seconds(); }
        return false;
    }
    PcHead head = {};
    std::vector<char> data;
    bool ok = std::fread(&head, sizeof head, 1, f) == 1 && head.magic == kPcMagic && head.layout == kPcFormat &&
              head.check == key.check && head.length > 0 && head.length < (64u << 20);
    if (ok) {
        data.resize(head.length);
        ok = std::fread(data.data(), 1, data.size(), f) == data.size() && pc_body_sum(data.data(), data.size()) == head.body;
    }
    std::fclose(f);
    GLint linked = 0;
    const char* why = "refused: its file not whole, of another layout or another program's";
    const bool given = ok;
    if (ok) {
        crash::Phase phase(crash::kPhaseProgramCache);
        while (glGetError() != GL_NO_ERROR) {}  // (only this call's own error looked at)
        glProgramBinary(program, static_cast<GLenum>(head.format), data.data(), static_cast<GLsizei>(data.size()));
        // (a GL error leaves the program as it was, maybe linked before from other shaders: refused too)
        ok = glGetError() == GL_NO_ERROR;
        if (ok) glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!ok || linked == 0) why = "refused by the driver";
    }
    // (each attribute where the game (or the twin's game program) put it: a binary of the same texts linked with them
    // elsewhere is never drawn with; an attribute the driver left out (-1) has no place)
    for (size_t i = 0; ok && linked != 0 && i < key.at.size(); i++) {
        const GLint where = glGetAttribLocation(program, key.at[i].first.c_str());
        if (where >= 0 && where != static_cast<GLint>(key.at[i].second)) {
            ok = false;
            why = "refused: its attributes not where the game put them";
        }
    }
    if (!ok || linked == 0) {
        while (glGetError() != GL_NO_ERROR) {}  // (the refusal's own error not left for the game)
        // (a binary given to the driver: the game's attribute places bound again before its own link, whatever a
        // driver kept of the binary's)
        if (kind == 0 && given) {
            for (const auto& a : key.at) glBindAttribLocation(program, a.second, a.first.c_str());
        }
        std::remove(path.c_str());
        { std::lock_guard<std::mutex> lock(g_pc_mutex); g_pc[kind].refused++; g_pc_last = now_seconds(); }
        pc_report(why);
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        g_pc[kind].hits++;
        g_pc_last = now_seconds();
        g_pc[kind].hit_ms += (g_pc_last - t0) * 1000.0;
    }
    pc_report("a hit");
    return true;
}

// After a link from the source (begun at t0): its time counted and, linked, its binary kept (a temporary file renamed).
void pc_save(GLuint program, const PcKey& key, int kind, double t0) {
    if (key.name == 0) return;
    GLint linked = 0, len = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);  // (the driver may link on its own thread: waited for here)
    const double t1 = now_seconds();
    {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        g_pc[kind].miss_ms += (t1 - t0) * 1000.0;
    }
    if (linked != 0) glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &len);
    const std::string path = pc_path(key.name);
    if (linked == 0 || len <= 0 || path.empty()) {
        pc_report("a miss");
        return;
    }
    std::vector<char> data(static_cast<size_t>(len));
    GLsizei got = 0;
    GLenum format = 0;
    glGetProgramBinary(program, len, &got, &format, data.data());
    if (got <= 0 || got > len) {
        while (glGetError() != GL_NO_ERROR) {}
        pc_report("a miss");
        return;
    }
    char tag[24];  // (two threads may keep the same program at once: each its own temporary file)
    std::snprintf(tag, sizeof tag, ".tmp%zx", std::hash<std::thread::id>()(std::this_thread::get_id()) & 0xffffff);
    const std::string tmp = path + tag;
    FILE* f = std::fopen(tmp.c_str(), "wb");
    bool ok = f != nullptr;
    if (ok) {
        const PcHead head = {kPcMagic, kPcFormat, static_cast<uint32_t>(format), static_cast<uint32_t>(got), key.check,
                             pc_body_sum(data.data(), static_cast<size_t>(got))};
        ok = std::fwrite(&head, sizeof head, 1, f) == 1 &&
             std::fwrite(data.data(), 1, static_cast<size_t>(got), f) == static_cast<size_t>(got);
        ok = std::fclose(f) == 0 && ok;
#if defined(_WIN32)
        std::remove(path.c_str());  // (Windows' rename does not replace an old file; Android's does, at once)
#endif
        ok = ok && std::rename(tmp.c_str(), path.c_str()) == 0;
        if (!ok) std::remove(tmp.c_str());
    }
    if (ok) {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        g_pc[kind].saved++;
        g_pc[kind].save_ms += (now_seconds() - t1) * 1000.0;
    }
    pc_report("a miss");
}

void pc_forget(GLuint program) {
    std::lock_guard<std::mutex> lock(g_pc_mutex);
    g_pc_attribs.erase(program);
}

// A new program has no attribute places: a dead one's of the same name (its context lost, never deleted through the
// layer) never in its key (1.0.1: else that program missed its kept binary at every start).
GLuint h_glCreateProgram() {
    const GLuint name = glCreateProgram();
    if (name != 0) pc_forget(name);
    return name;
}

void h_glBindAttribLocation(GLuint program, GLuint index, const GLchar* name) {
    glBindAttribLocation(program, index, name);
    if (name == nullptr) return;
    std::lock_guard<std::mutex> lock(g_pc_mutex);
    auto& v = g_pc_attribs[program];
    for (auto& a : v) {
        if (a.first == name) {
            a.second = index;
            return;
        }
    }
    if (v.size() < 32) v.emplace_back(name, index);
}

// The game's link: from the cache when the option is on and a binary is kept, else from its source (and kept).
void pc_link(GLuint program) {
    const double t0 = now_seconds();
    const PcKey key = pc_key(program);
    if (pc_load(program, key, 0, t0)) return;
    if (key.name != 0) glProgramParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    glLinkProgram(program);
    pc_save(program, key, 0, t0);
}

// A twin from its kept binary (no shader compiled): its program, or 0 (none kept, refused, the option off).
GLuint pc_twin_load(const PcKey& key) {
    if (key.name == 0) return 0;
    const double t0 = now_seconds();
    const GLuint t = glCreateProgram();
    if (t != 0 && pc_load(t, key, 1, t0)) return t;
    if (t != 0) glDeleteProgram(t);
    return 0;
}

void h_glLinkProgram(GLuint program) {
    const CostTimer cost(kCostShaders);  // 1.0.1 (perf87)
    pc_link(program);  // 1.0.1 (perf76): from the program cache when it has it (else glLinkProgram, as before)
    // 0.6.8: a character fragment shader with the cut of his head (vr_cp) on a vertex shader that hands none on does not
    // link: never seen in the game's effects (character_fp goes with character_vp, silhouette_pass_fp with
    // silhouette_pass_vp, both handing it on), but a body never drawn is worse than one without the cut: linked again
    // with the game's own fragment shader.
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    std::unique_lock<std::mutex> lock(g_cut_mutex);
    if (!linked && !g_cut_sources.empty()) {
        GLuint shaders[8] = {};
        GLsizei n = 0;
        glGetAttachedShaders(program, 8, &n, shaders);
        bool again = false;
        for (GLsizei i = 0; i < n && i < 8; i++) {
            const auto it = g_cut_sources.find(shaders[i]);
            if (it == g_cut_sources.end()) continue;
            const GLchar* s = it->second.c_str();
            glShaderSource(shaders[i], 1, &s, nullptr);
            glCompileShader(shaders[i]);
            g_cut_sources.erase(it);
            again = true;
        }
        lock.unlock();
        if (again) {
            glLinkProgram(program);
            glGetProgramiv(program, GL_LINK_STATUS, &linked);
            TVR_LOG_LIMITED(8, kWarn, "gl: program %u did not link with the layer's part of its fragment shader (the cut of "
                            "his head at the eyes, 1.0.0 the smooth shadows): linked again without it (%s)", program,
                            linked ? "linked" : "still not linked");
        }
    }
    if (lock.owns_lock()) lock.unlock();
    classify(program);
    mv_keep_texts(program);  // 0.6.9 (multiview R2): the texts its twin is made from
}

// 1.0.1 (perf87): the game reads a uniform back: from the program itself (lean_gl may have kept its last values from it)
void h_glGetUniformfv(GLuint program, GLint loc, GLfloat* v) {
    if (Program* p = on_gl() && !g_replaying ? program_for(program, false) : nullptr) lean_flush(*p);
    glGetUniformfv(program, loc, v);
}
void h_glGetUniformiv(GLuint program, GLint loc, GLint* v) {
    if (Program* p = on_gl() && !g_replaying ? program_for(program, false) : nullptr) lean_flush(*p);
    glGetUniformiv(program, loc, v);
}

void h_glGetIntegerv(GLenum pname, GLint* data) {
    if (pname == kNumProgramBinaryFormats) {
        if (data) *data = 0;
        return;
    }
    if (pname == kProgramBinaryFormats) {
        return;
    }
    glGetIntegerv(pname, data);
    if (pname == GL_CURRENT_PROGRAM && data != nullptr && on_gl() && !g_replaying && g_prog_off) *data = static_cast<GLint>(g_state.program);
    if (!on_gl() || data == nullptr || g_virtual0 == 0) return;
    if (pname == GL_FRAMEBUFFER_BINDING) *data = static_cast<GLint>(g_state.draw_fb);
    else if (pname == GL_READ_FRAMEBUFFER_BINDING) *data = static_cast<GLint>(g_state.read_fb);
    else if (pname == GL_VIEWPORT) std::copy(std::begin(g_state.viewport), std::end(g_state.viewport), data);
    else if (pname == GL_SCISSOR_BOX) std::copy(std::begin(g_state.scissor), std::end(g_state.scissor), data);
}

void h_glGetProgramiv(GLuint program, GLenum pname, GLint* params) {
    if (pname == kProgramBinaryLength) {
        if (params) *params = 0;
        return;
    }
    glGetProgramiv(program, pname, params);
}

const GLubyte* h_glGetString(GLenum name) {
    const GLubyte* s = glGetString(name);
    if (name != GL_EXTENSIONS || s == nullptr) return s;
    static std::mutex m;
    static std::string stripped;
    std::lock_guard<std::mutex> lock(m);
    if (stripped.empty()) {
        std::string all(reinterpret_cast<const char*>(s));
        const std::string drop = "GL_OES_get_program_binary";
        size_t at;
        while ((at = all.find(drop)) != std::string::npos) all.erase(at, drop.size());
        stripped = all;
    }
    return reinterpret_cast<const GLubyte*>(stripped.c_str());
}

void h_programbinary(GLuint, GLenum, const void*, GLint) {}  // no cached programs: each is made from its source
void h_getprogrambinary(GLuint, GLsizei, GLsizei* length, GLenum*, void*) {
    if (length) *length = 0;
}

EGLBoolean h_eglQuerySurface(EGLDisplay dpy, EGLSurface surface, EGLint attribute, EGLint* value) {
    const EGLBoolean ok = eglQuerySurface(dpy, surface, attribute, value);
    if (ok && value != nullptr && on_gl() && g_virtual0 != 0 && surface == eglGetCurrentSurface(EGL_DRAW)) {
        if (attribute == EGL_WIDTH) *value = g_game_w;
        if (attribute == EGL_HEIGHT) *value = g_game_h;
    }
    return ok;
}

__eglMustCastToProperFunctionPointerType h_eglGetProcAddress(const char* name);

struct Hook {
    const char* name;
    void* fn;
};

#define H(n) {#n, reinterpret_cast<void*>(&h_##n)}
const Hook kHooks[] = {
    H(glActiveTexture), H(glBindTexture), H(glBindBuffer), H(glBindFramebuffer), H(glBindRenderbuffer),
    H(glBlendColor), H(glBlendEquation), H(glBlendEquationSeparate), H(glBlendFunc), H(glBlendFuncSeparate),
    H(glClearColor), H(glClearDepthf), H(glClearStencil), H(glColorMask), H(glCullFace), H(glDepthFunc),
    H(glDepthMask), H(glDepthRangef), H(glEnable), H(glDisable), H(glFrontFace), H(glLineWidth),
    H(glPolygonOffset), H(glSampleCoverage), H(glScissor), H(glViewport), H(glStencilFunc),
    H(glStencilFuncSeparate), H(glStencilMask), H(glStencilMaskSeparate), H(glStencilOp), H(glStencilOpSeparate),
    H(glPixelStorei), H(glUseProgram), H(glUniform1f), H(glUniform2f), H(glUniform3f), H(glUniform4f),
    H(glUniform1i), H(glUniform2i), H(glUniform3i), H(glUniform4i), H(glUniform1fv), H(glUniform2fv),
    H(glUniform3fv), H(glUniform4fv), H(glUniform1iv), H(glUniform2iv), H(glUniform3iv), H(glUniform4iv),
    H(glUniformMatrix2fv), H(glUniformMatrix3fv), H(glUniformMatrix4fv), H(glVertexAttrib1f),
    H(glVertexAttrib2f), H(glVertexAttrib3f), H(glVertexAttrib4f), H(glVertexAttrib1fv), H(glVertexAttrib2fv),
    H(glVertexAttrib3fv), H(glVertexAttrib4fv), H(glVertexAttribPointer), H(glEnableVertexAttribArray),
    H(glDisableVertexAttribArray), H(glTexParameteri), H(glTexParameterf), H(glTexParameteriv),
    H(glTexParameterfv), H(glClear), H(glDrawArrays), H(glDrawElements), H(glCopyTexImage2D),
    H(glCopyTexSubImage2D), H(glGenerateMipmap), H(glFramebufferTexture2D), H(glFramebufferRenderbuffer),
    H(glTexImage2D), H(glTexSubImage2D), H(glCompressedTexImage2D), H(glCompressedTexSubImage2D), H(glReadPixels), H(glRenderbufferStorage), H(glBufferData), H(glBufferSubData), H(glDeleteBuffers),
    H(glDeleteTextures), H(glDeleteFramebuffers), H(glDeleteRenderbuffers), H(glDeleteProgram),
    H(glShaderSource), H(glLinkProgram), H(glBindAttribLocation), H(glCreateProgram), H(glGetIntegerv), H(glGetUniformfv), H(glGetUniformiv), H(glGetProgramiv), H(glGetString),
    H(glInvalidateFramebuffer), H(glInvalidateSubFramebuffer),  // 0.6.9 (multiview R2)
    H(eglQuerySurface), H(eglGetProcAddress),
};
#undef H

__eglMustCastToProperFunctionPointerType h_eglGetProcAddress(const char* name) {
    auto real = eglGetProcAddress(name);
    if (name == nullptr || real == nullptr) {
        return real;
    }
    using P = __eglMustCastToProperFunctionPointerType;
    const std::string n(name);
    if (n == "glBlitFramebuffer" || n == "glBlitFramebufferNV" || n == "glBlitFramebufferANGLE") {
        return reinterpret_cast<P>(&h_glBlitFramebuffer);
    }
    if (n == "glFramebufferTexture2DMultisampleEXT") {
        r_fbtex2dms[0] = reinterpret_cast<PFN_FbTex2DMS>(real);
        return reinterpret_cast<P>(&h_fbtex2dms<0>);
    }
    if (n == "glFramebufferTexture2DMultisampleIMG") {
        r_fbtex2dms[1] = reinterpret_cast<PFN_FbTex2DMS>(real);
        return reinterpret_cast<P>(&h_fbtex2dms<1>);
    }
    if (n == "glRenderbufferStorageMultisampleEXT" || n == "glRenderbufferStorageMultisample") {
        r_rbms[0] = reinterpret_cast<PFN_RbStorageMS>(real);
        return reinterpret_cast<P>(&h_rbms<0>);
    }
    if (n == "glRenderbufferStorageMultisampleIMG") {
        r_rbms[1] = reinterpret_cast<PFN_RbStorageMS>(real);
        return reinterpret_cast<P>(&h_rbms<1>);
    }
    if (n == "glMapBufferOES") {
        r_map = reinterpret_cast<PFN_MapBuffer>(real);
        return reinterpret_cast<P>(&h_map);
    }
    if (n == "glUnmapBufferOES") {
        r_unmap = reinterpret_cast<PFN_UnmapBuffer>(real);
        return reinterpret_cast<P>(&h_unmap);
    }
    if (n == "glDiscardFramebufferEXT") {  // 0.6.9 (multiview R2): h_glInvalidateFramebuffer
        r_discard = reinterpret_cast<PFN_Discard>(real);
        return reinterpret_cast<P>(&h_discard);
    }
    if (n == "glInvalidateFramebuffer") return reinterpret_cast<P>(&h_glInvalidateFramebuffer);
    if (n == "glFramebufferTexture3DOES") {
        r_fbtex3d = reinterpret_cast<PFN_FbTex3D>(real);
        return reinterpret_cast<P>(&h_fbtex3d);
    }
    if (n == "glProgramBinaryOES" || n == "glProgramBinary") {
        return reinterpret_cast<P>(&h_programbinary);
    }
    if (n == "glGetProgramBinaryOES" || n == "glGetProgramBinary") {
        return reinterpret_cast<P>(&h_getprogrambinary);
    }
    // the rest goes to the driver unseen: a name that draws or changes what the replay stands on is said, once
    static std::mutex m;
    static std::unordered_set<std::string> told;
    for (const char* part : {"Draw", "Buffer", "Tex", "VertexA", "Discard", "Invalidate", "Image", "Uniform"}) {
        if (n.compare(0, 2, "gl") != 0 || n.find(part) == std::string::npos) continue;
        std::lock_guard<std::mutex> lock(m);
        if (told.insert(n).second) LOGW("gl: the game was given %s, which the layer does not see", name);
        break;
    }
    return real;
}

// ---------------------------------------------------------------------------------------------------------------
// 0.6.9 (multiview R2; the owner's priority: the best performance and picture on the Quest 3): both eyes of the game's
// scene drawn in ONE submission (gl_layer.h set_multiview). The scene's framebuffer S (g_fov.scene: the most camera
// draws, g_mv_game in a frame that draws it so) has a two-layer twin:
//  - M draws both layers at once (GL_OVR_multiview2): each of S's draws once, with its program's GLSL ES 3.00 twin
//    (gl/mv_twin.h), whose vr_eye_corr_mv[gl_ViewID_OVR] holds both eyes' matrices of the draw's version;
//  - dd[e] draws layer e alone, dr[e] reads it (one framebuffer but on the chip's way, where dd is multisampled);
//  - the live (left) pass stands S's name for M (phase 1) or dd[0] (phase 2: the rest of the frame in two passes), for
//    reading dr[0]; the right eye's replay stands it for dd[1] / dr[1] from the frame's kMvStart on, and leaves out the
//    draws and clears drawn at once (kFlagMv);
//  - where the game reads S's picture, each eye reads its own layer at the same point: S's texture attachments are given
//    the layer when S is left (kMvUnfold: the replay its own layer, at the same place in the frame), a blit or a copy
//    reading S reads dr[e];
//  - a frame's layers begin with a whole clear of S, in one call or a few (both cleared at once), or, where they still
//    hold each eye's S from the frame before (Mv::holds), with whatever the game does to it first (its picture goes on
//    from there, each eye from its own); drawn into before either, the frame is 0.6.8's;
//  - what cannot be one submission (a program with no twin, a picture drawn for each eye earlier in the frame sampled,
//    S drawn into again after its picture was read, a blit into it, each eye's own area) draws the rest of THAT frame's
//    scene in two passes, each eye in its own layer, in order (mv_split: logged, counted);
//  - what changes S itself (its attachments, a copy into its picture) ends the layers for the frame (kMvStop).
// The ways: S not anti-aliased: plain 2D-array layers (kMvPlain, what the PC proves). Anti-aliased (RedMemories' 4x, on
// the chip or not), option multiview_depth: 0 "on the chip" (kMvChip: glFramebufferTextureMultisampleMultiviewOVR, the
// samples resolved as each tile is stored), 1 "exact" (kMvExact: multisampled 2D arrays, resolved by the game's own blit).
// The driver proves each way once (mv_probe: both layers drawn apart at once, the depth kept across a pass elsewhere,
// one layer drawn alone by a plain program, both read back); a way that fails is not used this run and the next is
// tried; none: 0.6.8's way (the right eye replayed). Off (the option): exactly 0.6.8's way.
// 0.6.10 (the owner's 0.6.9 test: his hands touched nothing, the phone lay over his fingers, a grey Spider-Man from a
// shot long past stood in the fog): on the Quest the chip's depth is there for the next pass into it, but what is read
// OUT of it is an old frame's, and the proof read only colours back. The game's fog and glow, the hands' touch, the phone
// behind his fingers and SpaceWarp all read it. So: the proof now reads the depth that comes out, on surfaces of several
// tiles, twice; a second way on the chip reads the depth from the samples themselves (kMvChipMs); and in play a mark in
// the scene's corner (mv_mark_depth, mv_check_marks) tells every few seconds whether THIS frame's depth came out: a way
// that fails it is dropped for the run and the next one is taken, by itself, with a line in the log.

using PFN_FbTexMv = void (*)(GLenum, GLenum, GLuint, GLint, GLint, GLsizei);              // ...TextureMultiviewOVR
using PFN_FbTexMsMv = void (*)(GLenum, GLenum, GLuint, GLint, GLsizei, GLint, GLsizei);  // ...MultisampleMultiviewOVR
using PFN_TexStorage3DMs = void (*)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei, GLboolean);
constexpr GLenum kTex2DMsArray = 0x9102;         // GL_TEXTURE_2D_MULTISAMPLE_ARRAY (ES 3.2)
constexpr GLenum kTexBinding2DMsArray = 0x9105;
enum MvWay { kMvPlain = 0, kMvChip = 1, kMvChipMs = 2, kMvExact = 3, kMvPacked = 4, kMvWays = 5 };
const char* const kMvWayName[kMvWays] = {"plain layers (the scene not anti-aliased)",
                                         "ON THE CHIP (its anti-aliasing resolved as each tile is stored)",
                                         "ON THE CHIP, its depth read from its samples",
                                         "exact (multisampled layers, resolved by the game's own blit)",
                                         "ON THE CHIP, its depth carried as a second colour (the chip keeps no depth)"};

constexpr bool mv_on_chip(int way) { return way == kMvChip || way == kMvChipMs || way == kMvPacked; }

struct MvAtt {  // one of S's attachments as the driver has it
    GLenum kind = 0;
    GLuint name = 0;
    GLint level = 0;
    GLsizei samples = 0;
    GLenum format = 0;  // sized
};
struct MvShape {  // S as its layers are made for it
    GLuint fb = 0;
    MvAtt col, dep;
    bool stencil = false;  // its depth is the stencil's too
    int w = 0, h = 0;
    GLsizei samples = 0;  // its anti-aliasing (0: none)
};
struct MvKey {  // what is looked at each frame (the driver asked again only when it changes)
    GLuint fb = 0;
    Attach att[kAttCount];
    int sizes[4] = {};
    bool chip = false;
    int depth_want = 0;
    bool fov_want = false;
};
bool same_attach(const Attach& a, const Attach& b) {
    return a.kind == b.kind && a.name == b.name && a.textarget == b.textarget && a.level == b.level &&
           a.samples == b.samples && a.zoffset == b.zoffset && a.is3d == b.is3d;
}
bool same_key(const MvKey& a, const MvKey& b) {
    for (int k = 0; k < kAttCount; k++) {
        if (!same_attach(a.att[k], b.att[k])) return false;
    }
    return a.fb == b.fb && std::equal(std::begin(a.sizes), std::end(a.sizes), std::begin(b.sizes)) && a.chip == b.chip &&
           a.depth_want == b.depth_want && a.fov_want == b.fov_want;
}

struct Mv {
    std::atomic<bool> want{true};  // the option (set_multiview)
    std::atomic<int> depth_want{0};
    // 1.0.1 (gl/twin_look.h) the option smooth_cuts; the driver's proof (0 not asked, 1 held, -1 failed); on this frame
    std::atomic<bool> cuts_want{true};
    int cuts_proof[2] = {0, 0};  // the layers resolved on the chip, the exact way's
    bool cuts_on = false;
    int cuts_made = -1;                // the option as the twins now there were made for (mv_frame_start)
    long draws_cut = 0;                // since the last status: draws of programs with cut-out textures
    int twins_cut = 0, twins_eye = 0;  // (status) twins with smooth cuts, with each eye's own reflections
    // the driver (asked once)
    int offered = 0;  // 0 not asked yet, 1 yes, -1 no
    PFN_FbTexMv fb_mv = nullptr;
    PFN_FbTexMsMv fb_ms_mv = nullptr;
    PFN_TexStorage3DMs storage_ms = nullptr;
    GLenum ms_target = kTex2DMsArray;  // (the PC harness gives its own)
    int probed[kMvWays] = {};  // 0 not yet, 1 held, -1 failed (for the run)
    bool probed_fov[kMvWays] = {};  // held with its colour layers foveated
    int keeps_no_depth = -1;  // 1.0.1 (mv_keeps_no_depth): -1 not asked yet
    char probe_why[kMvWays][200] = {};
    // the layers
    bool made = false, refused = false;  // for `key`; refused: not for multiview while it stays so
    MvKey key;
    MvShape shape;
    int way = -1;
    GLuint col = 0, dep = 0;
    GLuint m = 0, dd[2] = {}, dr[2] = {}, unfold = 0;
    GLbitfield unfold_mask = 0;
    bool unfold_checked = false;
    bool fov = false;  // its colour layers foveated (GL_QCOM_texture_foveated)
    char refused_why[400] = "";
    // this frame
    int phase = 0;   // the live pass: 0 S itself (not begun), 1 both layers at once, 2 two passes, 3 S itself (ended)
    int rphase = 0;  // the replay: 0 S itself, 1 its layer, 3 S itself again
    GLuint rdraw = 0, rread = 0;  // the replay's bindings (the game's names)
    bool started = false, read = false, split = false;
    bool holds = false;    // the layers are S as it was left, each eye its own (the last frame that drew S ended in them)
    bool own_written = false;  // S's own textures drawn into elsewhere since they were given the layer (mv_elsewhere)
    GLbitfield pend = 0;   // cleared whole this frame, the layers not begun yet: with what
    GLfloat pend_colour[4] = {}, pend_depth = 1.0f;
    GLint pend_stencil = 0;
    long frame_one = 0, frame_two = 0;
    std::unordered_set<GLuint> eye_tex, eye_fb;  // drawn for each eye this frame (a draw at once must not sample them)
    std::vector<GLuint> wanted;                  // programs whose twin is made between frames
    size_t ahead = 0;                            // made ahead of the 3D in flat frames: the programs looked at so far
    // the status (g_mv_status_mutex)
    long frames_one = 0, frames_split = 0, frames_two = 0, draws_one = 0, draws_two = 0;
    int twins = 0, twins_failed = 0;
    int bad_replays = 0;  // frames in a row begun at once whose replay made GL errors (mv_replayed)
    // 0.6.11 (kMvPacked; the Quest's chip keeps no depth TEXTURE: EXT_multisampled_render_to_texture2): each twin also
    // writes its depth as three base-255 digits into a second colour of M (packed: resolved on the chip with the picture);
    // a layer's digits are turned back into its depth (zfb[e]: that layer's depth alone, mv_decode) before the depth is read
    // or drawn on plainly, where they are newer than it (zdirty[e])
    GLuint packed = 0, zfb[2] = {}, decode = 0, decode_vao = 0, probe_zprog = 0;
    bool zdirty[2] = {};
    // 0.6.10 the scene's own depth checked in play (mv_mark_depth)
    GLuint probe_prog = 0;  // (the proofs' own, kept)
    GLuint mark_prog = 0, mark_vao = 0, mark_query[4] = {};  // (two questions an eye)
    int mark_eyes = 0;       // the eyes asked about, answers awaited (0: none)
    int mark_wait = 0;       // frames they have been awaited
    long mark_frame = -1;    // the last frame marked
    float mark_depth = 0;    // its mark's depth
    int mark_in = 2;         // frames until the next one
    int mark_good = 0, mark_bad = 0;  // in a row, of the way in use
    long mark_n = 0;         // marks made (each its own depth: an old one is seen)
    bool mark_now = false;   // this frame's scene is to be marked
    // 0.6.10 (collide67): the marked frame's scene was split before its resolve (two passes): the left layer alone marked
    // (the right is drawn in the replay after it); the checks cannot be made (no question, no answer, no program): the
    // readers are given the layers' depth unchecked (as before), said once
    int mark_layers = 2;
    bool mark_unknown = false, mark_unknown_told = false;
    // 0.6.10 (rev67): the frames whose layers' depth the readers were refused (target_depth) since the way's last answered
    // check: past kMarkStarved, with no question awaiting its answer, the depth cannot be checked in play (its frames never
    // marked, its layers made again and again): given unchecked, never refused for good
    int starved = 0;
    long withheld_seen = 0;
    long depth_right = 0, depth_wrong = 0;  // (status)
    char why[200] = "no 3D frame yet";
    char last_split[200] = "";
};
Mv g_mv;
std::mutex g_mv_status_mutex;

void mv_status_why(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void mv_status_why(const char* fmt, ...) {
    char now[200];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(now, sizeof now, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lock(g_mv_status_mutex);
    if (std::strcmp(now, g_mv.why) == 0) return;
    std::snprintf(g_mv.why, sizeof g_mv.why, "%s", now);
    TVR_LOG_LIMITED(60, kInfo, "gl: multiview (both eyes at once): %s", now);
}

// The driver's multiview, asked once (with a current context).
bool mv_offered() {
    if (g_mv.offered != 0) return g_mv.offered > 0;
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (version == nullptr || glGetString(GL_EXTENSIONS) == nullptr) return false;
    const bool mv2 = gl_has_extension("GL_OVR_multiview2") && gl_has_extension("GL_OVR_multiview");
    if (mv2) g_mv.fb_mv = reinterpret_cast<PFN_FbTexMv>(eglGetProcAddress("glFramebufferTextureMultiviewOVR"));
    if (mv2 && gl_has_extension("GL_OVR_multiview_multisampled_render_to_texture")) {
        g_mv.fb_ms_mv = reinterpret_cast<PFN_FbTexMsMv>(eglGetProcAddress("glFramebufferTextureMultisampleMultiviewOVR"));
    }
    if (mv2 && std::strstr(version, "OpenGL ES 3.2") != nullptr) {
        g_mv.storage_ms = reinterpret_cast<PFN_TexStorage3DMs>(eglGetProcAddress("glTexStorage3DMultisample"));
    } else if (mv2 && gl_has_extension("GL_OES_texture_storage_multisample_2d_array")) {
        g_mv.storage_ms = reinterpret_cast<PFN_TexStorage3DMs>(eglGetProcAddress("glTexStorage3DMultisampleOES"));
    }
    g_mv.offered = mv2 && g_mv.fb_mv != nullptr ? 1 : -1;
    LOGI("gl: multiview (both eyes at once) offered by the driver: GL_OVR_multiview2 %s; on the chip "
         "(GL_OVR_multiview_multisampled_render_to_texture) %s; multisampled 2D arrays %s",
         g_mv.offered > 0 ? "yes" : "NO (0.6.8's way: the right eye replayed)", g_mv.fb_ms_mv != nullptr ? "yes" : "no",
         g_mv.storage_ms != nullptr ? "yes" : "no");
    return g_mv.offered > 0;
}

GLuint mv_real(bool read) {
    const int e = g_replaying ? 1 : 0;
    if (read) return g_mv.dr[e];
    return !g_replaying && g_mv.phase == 1 ? g_mv.m : g_mv.dd[e];
}

// The framebuffer an eye's depth is read from (0.6.10: the samples' own where that is the way).
GLuint mv_real_depth() { return g_mv.way == kMvChipMs ? g_mv.dd[g_replaying ? 1 : 0] : mv_real(true); }

// The live pass's phase, S's bindings made again to match.
void mv_set_phase(int phase) {
    g_mv.phase = phase;
    g_mv_live = phase == 1 || phase == 2;
    if (g_state.draw_fb == g_mv_game) bind_game_fb(GL_DRAW_FRAMEBUFFER, g_mv_game);
    if (g_state.read_fb == g_mv_game) bind_game_fb(GL_READ_FRAMEBUFFER, g_mv_game);
}
void mv_set_rphase(int phase) {
    g_mv.rphase = phase;
    g_mv_replay = phase == 1;
    if (g_mv.rdraw == g_mv_game) bind_game_fb(GL_DRAW_FRAMEBUFFER, g_mv_game);
    if (g_mv.rread == g_mv_game) bind_game_fb(GL_READ_FRAMEBUFFER, g_mv_game);
}

void mv_free_layers() {
    GLuint fbs[6] = {g_mv.m, g_mv.dd[0], g_mv.dd[1], g_mv.dr[0] != g_mv.dd[0] ? g_mv.dr[0] : 0u,
                     g_mv.dr[1] != g_mv.dd[1] ? g_mv.dr[1] : 0u, g_mv.unfold};
    for (GLuint& f : fbs) {
        if (f != 0) glDeleteFramebuffers(1, &f);
    }
    for (GLuint& f : g_mv.zfb) {
        if (f != 0) glDeleteFramebuffers(1, &f);
        f = 0;
    }
    if (g_mv.packed != 0) glDeleteTextures(1, &g_mv.packed);
    g_mv.packed = 0;
    g_mv.zdirty[0] = g_mv.zdirty[1] = false;
    if (g_mv.col != 0) glDeleteTextures(1, &g_mv.col);
    if (g_mv.dep != 0) glDeleteTextures(1, &g_mv.dep);
    g_mv.col = g_mv.dep = g_mv.m = g_mv.unfold = 0;
    g_mv.dd[0] = g_mv.dd[1] = g_mv.dr[0] = g_mv.dr[1] = 0;
    g_mv.made = false;
    g_mv.holds = false;
    g_mv.way = -1;
    g_mv.unfold_mask = 0;
    g_mv.fov = false;
}

GLenum mv_sized(GLint f) {
    switch (f) {
        case GL_RGBA: return GL_RGBA8;
        case GL_RGB: return GL_RGB8;
        case GL_DEPTH_COMPONENT: return GL_DEPTH_COMPONENT24;
        case GL_DEPTH_STENCIL: return GL_DEPTH24_STENCIL8;
        default: return static_cast<GLenum>(f);
    }
}

// An attachment's size, format and samples, as the driver has them.
bool mv_query(const Attach& a, MvAtt& out, int& w, int& h) {
    out = MvAtt{};
    out.kind = a.kind;
    out.name = a.name;
    out.level = a.level;
    GLint fmt = 0, gw = 0, gh = 0;
    if (a.kind == GL_TEXTURE) {
        out.samples = a.samples > 1 ? a.samples : 0;  // (on the chip: the samples it was attached with)
        GLint bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
        glBindTexture(GL_TEXTURE_2D, a.name);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, a.level, GL_TEXTURE_WIDTH, &gw);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, a.level, GL_TEXTURE_HEIGHT, &gh);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, a.level, GL_TEXTURE_INTERNAL_FORMAT, &fmt);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
    } else if (a.kind == GL_RENDERBUFFER) {
        GLint bound = 0, samples = 0;
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &bound);
        glBindRenderbuffer(GL_RENDERBUFFER, a.name);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &gw);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &gh);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &fmt);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &samples);
        glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(bound));
        out.samples = samples > 1 ? samples : 0;
    }
    w = gw;
    h = gh;
    out.format = mv_sized(fmt);
    return w > 0 && h > 0 && out.format != 0;
}

// Another framebuffer that draws into one of S's renderbuffers (0: none): it could not be given the layers' picture.
GLuint mv_shares_renderbuffer(GLuint s) {
    const auto it = g_fbos.find(s);
    if (it == g_fbos.end()) return 0;
    for (const Attach& a : it->second.att) {
        if (a.kind != GL_RENDERBUFFER || a.name == 0) continue;
        for (const auto& [fb, f] : g_fbos) {
            if (fb == s) continue;
            for (const Attach& b : f.att) {
                if (b.kind == GL_RENDERBUFFER && b.name == a.name) return fb;
            }
        }
    }
    return 0;
}

bool mv_shape_of(GLuint s, MvShape& sh, char* why, size_t n) {
    const auto it = g_fbos.find(s);
    if (it == g_fbos.end()) {
        std::snprintf(why, n, "framebuffer %u: its attachments were not seen", s);
        return false;
    }
    const Attach& c = it->second.att[kAttColor];
    const Attach& d = it->second.att[kAttDepth];
    const Attach& st = it->second.att[kAttStencil];
    const auto flat = [](const Attach& a) { return !a.is3d && (a.kind != GL_TEXTURE || a.textarget == GL_TEXTURE_2D); };
    if (c.kind == 0 || c.name == 0 || d.kind == 0 || d.name == 0) {
        std::snprintf(why, n, "framebuffer %u has no %s", s, c.kind == 0 || c.name == 0 ? "colour" : "depth");
        return false;
    }
    if (!flat(c) || !flat(d)) {
        std::snprintf(why, n, "framebuffer %u is drawn into a cube's face or a 3D picture", s);
        return false;
    }
    if (st.kind != 0 && st.name != 0 && !(st.kind == d.kind && st.name == d.name)) {
        std::snprintf(why, n, "framebuffer %u has a stencil of its own", s);
        return false;
    }
    if (const GLuint other = mv_shares_renderbuffer(s); other != 0) {
        std::snprintf(why, n, "framebuffer %u shares a renderbuffer with framebuffer %u", s, other);
        return false;
    }
    int cw = 0, ch = 0, dw = 0, dh = 0;
    while (glGetError() != GL_NO_ERROR) {
    }
    const bool read = mv_query(c, sh.col, cw, ch) && mv_query(d, sh.dep, dw, dh);
    if (glGetError() != GL_NO_ERROR || !read) {
        std::snprintf(why, n, "framebuffer %u: its sizes or formats could not be read", s);
        return false;
    }
    if (cw != dw || ch != dh) {
        std::snprintf(why, n, "framebuffer %u: its colour %dx%d, its depth %dx%d", s, cw, ch, dw, dh);
        return false;
    }
    sh.fb = s;
    sh.w = cw;
    sh.h = ch;
    sh.stencil = depth_with_stencil(sh.dep.format) || (st.kind != 0 && st.name != 0);
    sh.samples = std::max(sh.col.samples, sh.dep.samples);
    if (sh.samples <= 1) sh.samples = 0;
    return true;
}

// The arrays' layers `base`.. on `fb` (bound for drawing here): all at once (views 2) or one; `chip`: the chip's samples.
void mv_attach(GLuint fb, GLuint col, GLuint dep, bool stencil, int base, int views, GLsizei chip) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb);
    const auto one = [&](GLenum point, GLuint tex) {
        if (tex == 0) return;
        if (chip > 0) {
            g_mv.fb_ms_mv(GL_DRAW_FRAMEBUFFER, point, tex, 0, chip, base, views);
        } else if (views > 1) {
            g_mv.fb_mv(GL_DRAW_FRAMEBUFFER, point, tex, 0, base, views);
        } else {
            glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, point, tex, 0, base);
        }
    };
    one(GL_COLOR_ATTACHMENT0, col);
    one(stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, dep);
}

// A two-layer array of the way's kind (`samples` > 0: multisampled, the exact way's).
GLuint mv_array(GLenum format, int w, int h, GLsizei samples) {
    GLuint t = 0;
    glGenTextures(1, &t);
    if (samples > 0) {
        glBindTexture(g_mv.ms_target, t);
        g_mv.storage_ms(g_mv.ms_target, samples, format, w, h, 2, GL_TRUE);
    } else {
        glBindTexture(GL_TEXTURE_2D_ARRAY, t);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, format, w, h, 2);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    return t;
}

// The colour layers foveated as the scene's own picture is (GL_QCOM_texture_foveated): false where not offered.
bool mv_fov_array(GLuint t) {
    constexpr GLenum kFeatureBits = 0x8BFB, kMinDensity = 0x8BFC, kFeatureQuery = 0x8BFD;
    glBindTexture(GL_TEXTURE_2D_ARRAY, t);
    GLint offered = 0;
    glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, kFeatureQuery, &offered);
    if ((offered & 0x3) != 0x3) return false;
    glTexParameteri(GL_TEXTURE_2D_ARRAY, kFeatureBits, 0x3);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, kMinDensity, 0.2f);
    return true;
}

GLuint mv_probe_program(bool packed = false) {
    static const char* const kVs =
        "#version 300 es\n"
        "#extension GL_OVR_multiview2 : require\n"
        "layout(num_views = 2) in;\n"
        "uniform vec4 r;\n"
        "uniform vec4 c[2];\n"
        "flat out vec4 v_c;\n"
        "void main() {\n"
        "    float x = (gl_VertexID & 1) == 0 ? r.x : r.y;\n"
        "    float y = (gl_VertexID & 2) == 0 ? -1.0 : 1.0;\n"
        "    gl_Position = vec4(x, y, r.z, 1.0);\n"
        "    v_c = c[int(gl_ViewID_OVR)];\n"
        "}\n";
    static const char* const kFs =
        "#version 300 es\n"
        "precision mediump float;\n"
        "flat in vec4 v_c;\n"
        "out vec4 o;\n"
        "void main() { o = v_c; }\n";
    // 0.6.11 (kMvPacked): the same, its colour named as a twin's, its depth carried as the twins carry it (mv_twin.h)
    static const std::string kFsPacked = twin_pack_depth("#version 300 es\nprecision mediump float;\nflat in vec4 v_c;\n"
                                                         "out mediump vec4 vr_frag;\nvoid main() { vr_frag = v_c; }\n");
    if (packed && kFsPacked.empty()) return 0;
    GLuint sh[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    const char* const src[2] = {kVs, packed ? kFsPacked.c_str() : kFs};
    bool ok = sh[0] != 0 && sh[1] != 0;
    for (int i = 0; i < 2 && ok; i++) {
        glShaderSource(sh[i], 1, &src[i], nullptr);
        glCompileShader(sh[i]);
        GLint done = 0;
        glGetShaderiv(sh[i], GL_COMPILE_STATUS, &done);
        ok = done != 0;
    }
    GLuint prog = ok ? glCreateProgram() : 0;
    if (prog != 0) {
        glAttachShader(prog, sh[0]);
        glAttachShader(prog, sh[1]);
        glLinkProgram(prog);
        GLint linked = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        if (linked == 0) {
            glDeleteProgram(prog);
            prog = 0;
        }
    }
    for (const GLuint s : sh) {
        if (s != 0) glDeleteShader(s);
    }
    return prog;
}

// 0.6.11 (kMvPacked): a layer's digits turned back into its depth: one triangle over the whole layer, the depth the digits
// say (1 - (r + g / 255 + b / 65025): mv_twin.h twin_pack_depth's), written whatever was there
GLuint mv_decode_program() {
    static const char* const kVs =
        "#version 300 es\n"
        "void main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n";
    static const char* const kFs =
        "#version 300 es\n"
        "precision highp float;\n"
        "uniform highp sampler2DArray z;\n"
        "uniform int layer;\n"
        "void main() {\n"
        "    highp vec3 d = texelFetch(z, ivec3(ivec2(gl_FragCoord.xy), layer), 0).rgb;\n"
        "    gl_FragDepth = 1.0 - dot(d, vec3(1.0, 1.0 / 255.0, 1.0 / 65025.0));\n"
        "}\n";
    GLuint sh[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    const char* const src[2] = {kVs, kFs};
    bool ok = sh[0] != 0 && sh[1] != 0;
    for (int i = 0; i < 2 && ok; i++) {
        glShaderSource(sh[i], 1, &src[i], nullptr);
        glCompileShader(sh[i]);
        GLint done = 0;
        glGetShaderiv(sh[i], GL_COMPILE_STATUS, &done);
        ok = done != 0;
    }
    GLuint prog = ok ? glCreateProgram() : 0;
    if (prog != 0) {
        glAttachShader(prog, sh[0]);
        glAttachShader(prog, sh[1]);
        glLinkProgram(prog);
        GLint linked = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        if (linked == 0) {
            glDeleteProgram(prog);
            prog = 0;
        }
    }
    for (const GLuint s : sh) {
        if (s != 0) glDeleteShader(s);
    }
    return prog;
}

// The digits a depth is carried as (twin_pack_depth's, for a clear): 1 - z as three base-255 digits; alpha 1.
void mv_pack_digits(float z, GLfloat v[4]) {
    const double a = 1.0 - std::clamp(static_cast<double>(z), 0.0, 1.0);
    const double d0 = std::floor(a * 255.0), r0 = a * 255.0 - d0;
    const double d1 = std::floor(r0 * 255.0), d2 = std::round((r0 * 255.0 - d1) * 255.0);
    v[0] = static_cast<GLfloat>(d0 / 255.0);
    v[1] = static_cast<GLfloat>(d1 / 255.0);
    v[2] = static_cast<GLfloat>(d2 / 255.0);
    v[3] = 1.0f;
}

// 0.6.11 (kMvPacked): the digits of `layer` of the array `tex` turned back into the depth of `fb` (that layer's depth alone,
// w x h), every dot written (nothing of it loaded first). The GL state as it was.
void mv_decode(GLuint tex, int layer, GLuint fb, int w, int h) {
    GLint prog = 0, vao = 0, draw = 0, active = GL_TEXTURE0, arr = 0, sampler = 0, vp[4] = {}, func = GL_LESS;
    GLfloat range[2] = {0.0f, 1.0f};
    GLboolean depth_mask = GL_TRUE;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &arr);
    glGetIntegerv(GL_SAMPLER_BINDING, &sampler);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetIntegerv(GL_DEPTH_FUNC, &func);
    glGetFloatv(GL_DEPTH_RANGE, range);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
    static const GLenum kCaps[] = {GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_POLYGON_OFFSET_FILL, GL_RASTERIZER_DISCARD,
                                   GL_DEPTH_TEST};
    GLboolean was[std::size(kCaps)] = {};
    for (size_t i = 0; i < std::size(kCaps); i++) {
        was[i] = glIsEnabled(kCaps[i]);
        if (kCaps[i] == GL_DEPTH_TEST) glEnable(kCaps[i]);
        else glDisable(kCaps[i]);
    }
    const auto unit = static_cast<GLuint>(active - GL_TEXTURE0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb);
    const GLenum depth_point = GL_DEPTH_ATTACHMENT;
    glInvalidateFramebuffer(GL_DRAW_FRAMEBUFFER, 1, &depth_point);  // (every dot written: nothing of it loaded)
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glDepthRangef(0.0f, 1.0f);
    glViewport(0, 0, w, h);
    glBindVertexArray(g_mv.decode_vao);
    glUseProgram(g_mv.decode);
    glBindSampler(unit, 0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
    glUniform1i(glGetUniformLocation(g_mv.decode, "z"), static_cast<GLint>(unit));
    glUniform1i(glGetUniformLocation(g_mv.decode, "layer"), layer);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(arr));
    glBindSampler(unit, static_cast<GLuint>(sampler));
    glUseProgram(static_cast<GLuint>(prog));
    glBindVertexArray(static_cast<GLuint>(vao));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glDepthRangef(range[0], range[1]);
    glDepthMask(depth_mask);
    glDepthFunc(static_cast<GLenum>(func));
    for (size_t i = 0; i < std::size(kCaps); i++) {
        if (was[i]) glEnable(kCaps[i]);
        else glDisable(kCaps[i]);
    }
}

// The driver's own proof of a way, once, on small layers of the scene's formats: both layers drawn at once, each its own
// colour; a pass drawn elsewhere (the tiles stored); both again at once, behind the first (hidden: the depth kept) and
// before it on one half (drawn); layer 1 alone by a plain program (as the rest of a frame in two passes is), before and
// behind; each layer resolved into a texture of its own by a blit as the game's (colour and depth) and read back. `fov`:
// the colour layers foveated as the scene's would be (High's gains, the corners read too). The GL state is the
// caller's to set back (apply_state), all but what is kept here.
// 0.6.10: the DEPTH that came out read back too (drawn against: what is just before it is seen, what is just behind it
// hidden), twice, each time other depths (an old frame's is seen), on surfaces of several tiles (64 x 64 never left the
// chip's memory).
bool mv_probe(int way, const MvShape& sh, bool fov, char* why, size_t why_size) {
    constexpr int kS = 512;
    const GLsizei samples = way == kMvPlain ? 0 : std::max<GLsizei>(sh.samples, 2);
    GLint vao = 0, pack = 0, tex2d = 0, tex_arr = 0, tex_ms = 0, rb = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex2d);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &tex_arr);
    if (g_mv.storage_ms != nullptr) glGetIntegerv(kTexBinding2DMsArray, &tex_ms);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb);
    while (glGetError() != GL_NO_ERROR) {
    }
    const GLenum dpoint = sh.stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
    const GLuint col = mv_array(sh.col.format, kS, kS, way == kMvExact ? samples : 0);
    bool fov_ok = true;
    if (fov) fov_ok = mv_fov_array(col);
    if (fov && fov_ok) {
        for (int e = 0; e < 2; e++) g_fov.tex_params(col, static_cast<GLuint>(e), 0, 0.0f, 0.0f, 2.5f, 2.5f, 0.25f);
    }
    const GLuint dep = mv_array(sh.dep.format, kS, kS, way == kMvExact ? samples : 0);
    GLuint fb[5] = {}, out_tex[2] = {}, out_fb = 0, va = 0;
    glGenFramebuffers(5, fb);
    const GLsizei chip = mv_on_chip(way) ? samples : 0;
    // 0.6.11 (kMvPacked): as its layers are made in play (mv_make_layers): the digits a second colour of both at once, each
    // layer alone drawn plain, each layer's depth alone where its digits are turned back into it
    const bool packed = way == kMvPacked;
    GLuint ptex = 0, zf[2] = {};
    mv_attach(fb[0], col, dep, sh.stencil, 0, 2, chip);
    for (int e = 0; e < 2; e++) mv_attach(fb[1 + e], col, dep, sh.stencil, e, 1, packed ? 0 : chip);
    for (int e = 0; e < 2; e++) mv_attach(fb[3 + e], col, dep, sh.stencil, e, 1, 0);
    GLenum zstatus = GL_FRAMEBUFFER_COMPLETE;
    if (packed) {
        ptex = mv_array(GL_RGBA8, kS, kS, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[0]);
        g_mv.fb_ms_mv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, ptex, 0, chip, 0, 2);
        const GLenum both_out[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, both_out);
        glGenFramebuffers(2, zf);
        for (int e = 0; e < 2; e++) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, zf[e]);
            glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, dep, 0, e);
            const GLenum s = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
            if (s != GL_FRAMEBUFFER_COMPLETE) zstatus = s;
        }
    }
    GLenum status[5] = {};
    for (int i = 0; i < 5; i++) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[i]);
        status[i] = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    }
    glGenTextures(2, out_tex);
    glBindTexture(GL_TEXTURE_2D, out_tex[0]);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kS, kS);
    glBindTexture(GL_TEXTURE_2D, out_tex[1]);
    glTexStorage2D(GL_TEXTURE_2D, 1, sh.dep.format, kS, kS);
    glGenFramebuffers(1, &out_fb);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out_fb);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out_tex[0], 0);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, dpoint, GL_TEXTURE_2D, out_tex[1], 0);
    const GLenum out_status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    const GLenum made = glGetError();
    bool framed = fov_ok && made == GL_NO_ERROR && out_status == GL_FRAMEBUFFER_COMPLETE && zstatus == GL_FRAMEBUFFER_COMPLETE;
    for (const GLenum s : status) framed = framed && s == GL_FRAMEBUFFER_COMPLETE;
    // (0.6.10: made once and kept: there can be four proofs in a row, and the marks in play draw with the plain one)
    if (framed && !packed && g_mv.probe_prog == 0) g_mv.probe_prog = mv_probe_program();
    if (framed && packed && g_mv.probe_zprog == 0) g_mv.probe_zprog = mv_probe_program(true);
    if (framed && packed && g_mv.decode == 0) g_mv.decode = mv_decode_program();
    if (framed && packed && g_mv.decode_vao == 0) glGenVertexArrays(1, &g_mv.decode_vao);
    if (framed && g_mv.mark_prog == 0) g_mv.mark_prog = chip_probe_program();
    const GLuint mv_prog = framed ? (packed ? g_mv.probe_zprog : g_mv.probe_prog) : 0;
    const GLuint plain = framed ? g_mv.mark_prog : 0;
    bool ok = false;
    if (!fov_ok) {
        std::snprintf(why, why_size, "its layers' foveation is not offered");
    } else if (!framed) {
        std::snprintf(why, why_size, "its framebuffers: 0x%x 0x%x 0x%x 0x%x 0x%x%s (GL error 0x%x)", status[0], status[1],
                      status[2], status[3], status[4], zstatus != GL_FRAMEBUFFER_COMPLETE ? ", its depth alone not complete" : "",
                      made);
    } else if (mv_prog == 0 || plain == 0 || (packed && g_mv.decode == 0)) {
        std::snprintf(why, why_size, "its %s program was not made", mv_prog == 0 ? "multiview" : plain == 0 ? "plain"
                      : "depth's decoding");
    } else {
        glGenVertexArrays(1, &va);
        glBindVertexArray(va);  // (no arrays: the corners come from the vertex's number; the game's arrays untouched)
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        const GLboolean discard = glIsEnabled(GL_RASTERIZER_DISCARD);
        for (const GLenum cap : {GL_SCISSOR_TEST, GL_BLEND, GL_CULL_FACE, GL_STENCIL_TEST, GL_POLYGON_OFFSET_FILL,
                                 GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_DITHER, GL_RASTERIZER_DISCARD}) {
            glDisable(cap);
        }
        glEnable(GL_DEPTH_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        glDepthRangef(0.0f, 1.0f);
        glViewport(0, 0, kS, kS);
        const GLint mv_at = glGetUniformLocation(mv_prog, "r"), mv_c = glGetUniformLocation(mv_prog, "c");
        const GLint pl_at = glGetUniformLocation(plain, "r"), pl_c = glGetUniformLocation(plain, "c");
        const auto both = [&](float x0, float x1, float depth, const float c0[3], const float c1[3]) {
            glUseProgram(mv_prog);
            glUniform4f(mv_at, x0, x1, depth * 2.0f - 1.0f, 0.0f);
            const float c[8] = {c0[0], c0[1], c0[2], 1.0f, c1[0], c1[1], c1[2], 1.0f};
            glUniform4fv(mv_c, 2, c);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        };
        const auto one = [&](float x0, float x1, float depth, float r, float g, float b) {
            glUseProgram(plain);
            glUniform4f(pl_at, x0, x1, depth * 2.0f - 1.0f, 0.0f);
            glUniform4f(pl_c, r, g, b, 1.0f);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        };
        static const float red[3] = {1, 0, 0}, green[3] = {0, 1, 0}, blue[3] = {0, 0, 1}, yellow[3] = {1, 1, 0},
                           cyan[3] = {0, 1, 1};
        const auto pixel = [](int x, int y) {
            GLubyte p[4] = {};
            glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
            return (static_cast<unsigned>(p[0]) << 16) | (static_cast<unsigned>(p[1]) << 8) | p[2];
        };
        const auto close_to = [](unsigned got, unsigned want) {
            for (int sh8 = 0; sh8 <= 16; sh8 += 8) {
                const int a = static_cast<int>((got >> sh8) & 0xffu), b = static_cast<int>((want >> sh8) & 0xffu);
                if (std::abs(a - b) > 8) return false;
            }
            return true;
        };
        static const unsigned want[2][2] = {{0xffff00u, 0xff0000u}, {0x00ffffu, 0xffffffu}};
        ok = true;
        for (int round = 0; round < 2 && ok; round++) {
            const float dz = 0.06f * static_cast<float>(round);  // (0.6.10: each round its own depths)
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[0]);  // both layers at once
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClearDepthf(1.0f);
            glClearStencil(0);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            if (packed) {  // (its digits cleared as a clear in play clears them: mv_packed_clear)
                GLfloat far[4];
                mv_pack_digits(1.0f, far);
                glClearBufferfv(GL_COLOR, 1, far);
            }
            glDepthFunc(GL_ALWAYS);
            both(-1.0f, 1.0f, 0.5f + dz, red, green);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out_fb);  // a pass elsewhere: the layers' tiles stored
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            one(-1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[0]);  // at once again, no clear
            glDepthFunc(GL_LESS);
            both(-1.0f, 1.0f, 0.75f + dz, blue, blue);   // behind the first: hidden where the depth was kept
            both(-1.0f, 0.0f, 0.25f + dz, yellow, cyan);  // before it: drawn, each layer its own
            if (packed) {  // (the frame split here: both layers' depth from their digits first, as mv_split does)
                for (int e = 0; e < 2; e++) mv_decode(ptex, e, zf[e], kS, kS);
            }
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[2]);  // layer 1 alone, a plain program
            one(0.0f, 1.0f, 0.4f + dz, 1.0f, 1.0f, 1.0f);  // before the first: drawn
            one(0.0f, 1.0f, 0.6f + dz, 1.0f, 0.0f, 1.0f);  // behind it: hidden
            for (int e = 0; e < 2 && ok; e++) {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out_fb);
                glClearDepthf(0.95f);  // (nothing copied: seen)
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[3 + e]);  // as the game's resolve reads it
                if (way == kMvChipMs) {
                    glBlitFramebuffer(0, 0, kS, kS, 0, 0, kS, kS, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                    glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[1 + e]);
                    glBlitFramebuffer(0, 0, kS, kS, 0, 0, kS, kS, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
                } else {
                    glBlitFramebuffer(0, 0, kS, kS, 0, 0, kS, kS, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
                }
                const GLenum blit = glGetError();
                glBindFramebuffer(GL_READ_FRAMEBUFFER, out_fb);
                unsigned left = pixel(kS / 4, kS / 2), right = pixel(3 * kS / 4, kS / 2);
                unsigned low = pixel(1, 1), high = pixel(kS - 2, kS - 2);
                ok = blit == GL_NO_ERROR && close_to(left, want[e][0]) && close_to(right, want[e][1]) &&
                     close_to(low, want[e][0]) && close_to(high, want[e][1]);
                if (!ok) {
                    std::snprintf(why, why_size, "layer %d: the blit 0x%x; %06x %06x (%06x %06x if each layer was drawn its "
                                  "own and its depth kept), corners %06x %06x", e, blit, left, right, want[e][0], want[e][1],
                                  low, high);
                    break;
                }
                // the depth that came out: just before it drawn (green), just behind it drawn where it is nearer (blue)
                glClear(GL_COLOR_BUFFER_BIT);
                glDepthMask(GL_FALSE);
                const float came[2] = {0.25f + dz, (e == 0 ? 0.5f : 0.4f) + dz};
                for (int side = 0; side < 2; side++) {
                    const float x0 = side == 0 ? -1.0f : 0.0f;
                    glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_FALSE);
                    glDepthFunc(GL_LESS);
                    one(x0, x0 + 1.0f, came[side] - 0.02f, 0.0f, 1.0f, 0.0f);
                    glColorMask(GL_FALSE, GL_FALSE, GL_TRUE, GL_FALSE);
                    glDepthFunc(GL_GREATER);
                    one(x0, x0 + 1.0f, came[side] + 0.02f, 0.0f, 0.0f, 1.0f);
                }
                glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                glDepthMask(GL_TRUE);
                left = pixel(kS / 4, kS / 2), right = pixel(3 * kS / 4, kS / 2);
                low = pixel(1, 1), high = pixel(kS - 2, kS - 2);
                ok = close_to(left, 0x00ffffu) && close_to(right, 0x00ffffu) && close_to(low, 0x00ffffu) && close_to(high, 0x00ffffu);
                if (!ok) {
                    std::snprintf(why, why_size, "layer %d, round %d: the depth read out of it is not the one drawn: %06x %06x, "
                                  "corners %06x %06x (00ffff each if it was)", e, round + 1, left, right, low, high);
                }
            }
        }
        const GLenum err = glGetError();
        if (ok && err != GL_NO_ERROR) {
            ok = false;
            std::snprintf(why, why_size, "GL error 0x%x", err);
        }
        if (discard) glEnable(GL_RASTERIZER_DISCARD);
        glBindVertexArray(static_cast<GLuint>(vao));
        glDeleteVertexArrays(1, &va);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
    }
    if (mv_prog != 0 || plain != 0) glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(5, fb);
    glDeleteFramebuffers(1, &out_fb);
    if (packed) {
        glDeleteFramebuffers(2, zf);
        glDeleteTextures(1, &ptex);
    }
    glDeleteTextures(2, out_tex);
    glDeleteTextures(1, &col);
    glDeleteTextures(1, &dep);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex2d));
    glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(tex_arr));
    if (g_mv.storage_ms != nullptr) glBindTexture(kTex2DMsArray, static_cast<GLuint>(tex_ms));
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(rb));
    while (glGetError() != GL_NO_ERROR) {
    }
    return ok;
}

// Blits as the layer's own: not cut by the game's scissor, every buffer written (kept and put back)
struct MvBlitState {
    GLboolean scissor = GL_FALSE;
    GLboolean colour[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    GLboolean depth = GL_TRUE;
    GLint stencil[2] = {-1, -1};
    MvBlitState() {
        scissor = glIsEnabled(GL_SCISSOR_TEST);
        glGetBooleanv(GL_COLOR_WRITEMASK, colour);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depth);
        glGetIntegerv(GL_STENCIL_WRITEMASK, &stencil[0]);
        glGetIntegerv(GL_STENCIL_BACK_WRITEMASK, &stencil[1]);
        if (scissor) glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFFFFFFFFu);
    }
    ~MvBlitState() {
        if (scissor) glEnable(GL_SCISSOR_TEST);
        glColorMask(colour[0], colour[1], colour[2], colour[3]);
        g_mask1 = -1;  // 1.0.1 (perf87)
        glDepthMask(depth);
        glStencilMaskSeparate(GL_FRONT, static_cast<GLuint>(stencil[0]));
        glStencilMaskSeparate(GL_BACK, static_cast<GLuint>(stencil[1]));
    }
};

// The layers for S as it is, of the way (proven): false and `why` where the driver refuses them.
bool mv_make_layers(const MvShape& sh, int way, bool fov, char* why, size_t n) {
    GLint tex2d = 0, tex_arr = 0, tex_ms = 0, draw = 0, read = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex2d);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &tex_arr);
    if (g_mv.storage_ms != nullptr) glGetIntegerv(kTexBinding2DMsArray, &tex_ms);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    while (glGetError() != GL_NO_ERROR) {
    }
    const GLsizei ms = way == kMvExact ? sh.samples : 0, chip = mv_on_chip(way) ? sh.samples : 0;
    g_mv.col = mv_array(sh.col.format, sh.w, sh.h, ms);
    g_mv.fov = fov && ms == 0 && mv_fov_array(g_mv.col);
    g_mv.dep = mv_array(sh.dep.format, sh.w, sh.h, ms);
    glGenFramebuffers(1, &g_mv.m);
    glGenFramebuffers(2, g_mv.dd);
    const bool packed = way == kMvPacked;
    mv_attach(g_mv.m, g_mv.col, g_mv.dep, sh.stencil, 0, 2, chip);
    // (0.6.11 kMvPacked: each layer alone drawn plain: the rest of a split frame is drawn on that layer's depth and keeps it)
    for (int e = 0; e < 2; e++) mv_attach(g_mv.dd[e], g_mv.col, g_mv.dep, sh.stencil, e, 1, packed ? 0 : chip);
    GLenum zstatus = GL_FRAMEBUFFER_COMPLETE;
    if (packed) {  // (the digits a second colour of M, resolved on the chip with the picture; each layer's depth alone)
        if (g_mv.decode == 0) g_mv.decode = mv_decode_program();
        if (g_mv.decode_vao == 0) glGenVertexArrays(1, &g_mv.decode_vao);
        g_mv.packed = mv_array(GL_RGBA8, sh.w, sh.h, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_mv.m);
        g_mv.fb_ms_mv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, g_mv.packed, 0, chip, 0, 2);
        const GLenum both_out[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, both_out);
        glGenFramebuffers(2, g_mv.zfb);
        for (int e = 0; e < 2; e++) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_mv.zfb[e]);
            glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, g_mv.dep, 0, e);
            const GLenum s = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
            if (s != GL_FRAMEBUFFER_COMPLETE) zstatus = s;
        }
        g_mv.zdirty[0] = g_mv.zdirty[1] = false;
    }
    if (chip > 0 && !packed) {  // (reading a layer on the chip's way: its resolved picture, plain)
        glGenFramebuffers(2, g_mv.dr);
        for (int e = 0; e < 2; e++) mv_attach(g_mv.dr[e], g_mv.col, g_mv.dep, sh.stencil, e, 1, 0);
    } else {
        g_mv.dr[0] = g_mv.dd[0];
        g_mv.dr[1] = g_mv.dd[1];
    }
    // (a depth texture the game made unsized: the driver's own sized format for it found by a blit from it, nothing of
    // the game's written; the layers' depth made in it)
    GLenum dep_format = sh.dep.format;
    bool dep_fits = true;
    if (sh.dep.kind == GL_TEXTURE && ms == 0 && chip == 0) {
        const GLbitfield dmask = GL_DEPTH_BUFFER_BIT | (sh.stencil ? GL_STENCIL_BUFFER_BIT : 0u);
        const GLenum tries[] = {sh.dep.format, GL_DEPTH_COMPONENT32F, 0x81A7 /* DEPTH_COMPONENT32_OES */,
                                GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT16, GL_DEPTH24_STENCIL8, GL_DEPTH32F_STENCIL8};
        dep_fits = false;
        for (size_t i = 0; i < std::size(tries) && !dep_fits; i++) {
            if (i > 0 && (tries[i] == sh.dep.format || depth_with_stencil(tries[i]) != sh.stencil)) continue;
            while (glGetError() != GL_NO_ERROR) {
            }
            if (i > 0) {
                glDeleteTextures(1, &g_mv.dep);
                g_mv.dep = mv_array(tries[i], sh.w, sh.h, 0);
                if (glGetError() != GL_NO_ERROR) continue;
                mv_attach(g_mv.m, 0, g_mv.dep, sh.stencil, 0, 2, 0);
                for (int e = 0; e < 2; e++) mv_attach(g_mv.dd[e], 0, g_mv.dep, sh.stencil, e, 1, 0);
            }
            {
                MvBlitState keep;
                glBindFramebuffer(GL_READ_FRAMEBUFFER, sh.fb);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_mv.dd[0]);
                glBlitFramebuffer(0, 0, 1, 1, 0, 0, 1, 1, dmask, GL_NEAREST);
            }
            dep_fits = glGetError() == GL_NO_ERROR;
            if (dep_fits) dep_format = tries[i];
        }
    }
    GLenum status[5] = {};
    const GLuint fbs[5] = {g_mv.m, g_mv.dd[0], g_mv.dd[1], g_mv.dr[0], g_mv.dr[1]};
    for (int i = 0; i < 5; i++) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbs[i]);
        status[i] = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    }
    // where S is left, its own textures are given the layer drawn (its renderbuffers are read by blits alone: from the layer)
    g_mv.unfold_mask = 0;
    const bool col_tex = sh.col.kind == GL_TEXTURE, dep_tex = sh.dep.kind == GL_TEXTURE;
    GLenum unfold_status = GL_FRAMEBUFFER_COMPLETE;
    if (col_tex || dep_tex) {
        glGenFramebuffers(1, &g_mv.unfold);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_mv.unfold);
        if (col_tex) {
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sh.col.name, sh.col.level);
            g_mv.unfold_mask |= GL_COLOR_BUFFER_BIT;
        }
        if (dep_tex) {
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, sh.stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                                   GL_TEXTURE_2D, sh.dep.name, sh.dep.level);
            g_mv.unfold_mask |= GL_DEPTH_BUFFER_BIT | (sh.stencil ? GL_STENCIL_BUFFER_BIT : 0u);
        }
        unfold_status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    }
    const GLenum err = glGetError();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex2d));
    glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(tex_arr));
    if (g_mv.storage_ms != nullptr) glBindTexture(kTex2DMsArray, static_cast<GLuint>(tex_ms));
    bool ok = dep_fits && err == GL_NO_ERROR && unfold_status == GL_FRAMEBUFFER_COMPLETE && zstatus == GL_FRAMEBUFFER_COMPLETE &&
              (!packed || g_mv.decode != 0);
    for (const GLenum s : status) ok = ok && s == GL_FRAMEBUFFER_COMPLETE;
    if (!dep_fits) {
        std::snprintf(why, n, "its depth texture %u (0x%x): no depth format the driver copies it to", sh.dep.name,
                      sh.dep.format);
        mv_free_layers();
        return false;
    }
    if (!ok) {
        std::snprintf(why, n, "its layers %dx%d: framebuffers 0x%x 0x%x 0x%x 0x%x 0x%x, its own textures' 0x%x (GL error "
                      "0x%x)%s", sh.w, sh.h, status[0], status[1], status[2], status[3], status[4], unfold_status, err,
                      !packed ? "" : g_mv.decode == 0 ? "; its depth's decoding program not made"
                      : zstatus != GL_FRAMEBUFFER_COMPLETE ? "; its depth alone not complete" : "");
        mv_free_layers();
        return false;
    }
    g_mv.made = true;
    g_mv.mark_in = 2;  // (0.6.10: the new layers' depth checked in play at once)
    g_mv.mark_good = g_mv.mark_bad = g_mv.mark_eyes = 0;
    g_mv.mark_frame = -1;
    g_mv.way = way;
    g_mv.shape = sh;
    g_mv.shape.dep.format = dep_format;
    g_mv.unfold_checked = false;
    LOGI("gl: multiview (both eyes at once): the scene's framebuffer %u drawn as two layers, %s: %dx%d, colour 0x%x, depth "
         "0x%x%s, %d samples; foveated %s; S's own %s given each eye's layer where the game leaves it", sh.fb,
         kMvWayName[way], sh.w, sh.h, sh.col.format, dep_format, sh.stencil ? " (with its stencil)" : "",
         static_cast<int>(sh.samples), g_mv.fov ? "yes (each layer its eye's own middle)" : "no",
         g_mv.unfold_mask == 0 ? "renderbuffers are read from the layers by the game's blit;"
         : (g_mv.unfold_mask & GL_COLOR_BUFFER_BIT) != 0 && (g_mv.unfold_mask & GL_DEPTH_BUFFER_BIT) != 0
             ? "colour and depth textures are"
         : (g_mv.unfold_mask & GL_COLOR_BUFFER_BIT) != 0 ? "colour texture is" : "depth texture is");
    return true;
}

void mv_key_of(GLuint s, MvKey& k) {
    k.fb = s;
    if (const auto it = g_fbos.find(s); it != g_fbos.end()) std::copy(std::begin(it->second.att), std::end(it->second.att), k.att);
    k.sizes[0] = g_scene_w;
    k.sizes[1] = g_scene_h;
    k.sizes[2] = g_game_w;
    k.sizes[3] = g_game_h;
    k.chip = g_chip.on;
    k.depth_want = g_mv.depth_want.load();
    k.fov_want = g_chip.fov_want.load() && g_fov.tex_params != nullptr;
}

// 1.0.1: the Quest 3's and 3S's chip (Adreno) gives no depth back out of the layers drawn on it and refuses the exact way's
// framebuffers (GL error 0x502): every run of 1.0.0 took two ways that failed in play, 0.9 s of them as the first cutscene
// began, before the one that holds (the owner's logs (12), (30), a player's Quest 3S (23)). There that one comes first; the
// others stay behind it, should its proof or a check in play ever fail.
bool mv_keeps_no_depth() {
    if (g_mv.keeps_no_depth < 0) {
        const char* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        g_mv.keeps_no_depth = r != nullptr && std::strstr(r, "Adreno") != nullptr ? 1 : 0;
        LOGI("gl: 1.0.1 multiview: the graphics chip %s: %s", r != nullptr ? r : "?", g_mv.keeps_no_depth == 1
             ? "its depth carried as a second colour from the start" : "the ways tried in their order");
    }
    return g_mv.keeps_no_depth == 1;
}

// 1.0.1 (gl/twin_look.h, smooth_cuts): the driver's proof, once a context: both layers of a small picture made as the
// scene's are (four samples a dot, resolved on the chip, or by a blit: the exact way) covered by one, two and all of a dot's samples through
// gl_SampleMask must come out a quarter, a half and whole. A driver that leaves the mask out would show whole what should
// be half there (his own body before his eyes): then the cuts stay the game's.
bool mv_prove_cuts(int way) {
    const bool chip = mv_on_chip(way);
    int& proof = g_mv.cuts_proof[chip ? 0 : 1];
    if (proof != 0) return proof > 0;
    proof = -1;
    if ((chip ? g_mv.fb_ms_mv == nullptr : g_mv.storage_ms == nullptr) || !gl_has_extension("GL_OES_sample_variables")) {
        LOGI("gl: 1.0.1 smooth cut edges: not offered by the driver (no GL_OES_sample_variables): cut by whole dots as before");
        return false;
    }
    static const char* const kVs =
        "#version 300 es\n#extension GL_OVR_multiview2 : require\nlayout(num_views = 2) in;\n"
        "void main() {\n"
        "    gl_Position = vec4((gl_VertexID & 1) == 0 ? -1.0 : 1.0, (gl_VertexID & 2) == 0 ? -1.0 : 1.0,\n"
        "                       0.1 * float(gl_ViewID_OVR), 1.0);\n"
        "}\n";
    static const char* const kFs =
        "#version 300 es\n#extension GL_OES_sample_variables : require\nprecision mediump float;\n"
        "out vec4 o;\n"
        "void main() {\n"
        "    o = vec4(1.0);\n"
        "    gl_SampleMask[0] = gl_FragCoord.x < 16.0 ? 1 : gl_FragCoord.x < 32.0 ? 3 : -1;\n"
        "}\n";
    constexpr int kS = 48;
    GLint vao = 0, pack = 0, tex_arr = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &tex_arr);
    while (glGetError() != GL_NO_ERROR) {}
    GLuint sh[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    const GLuint prog = glCreateProgram();
    const char* const src[2] = {kVs, kFs};
    for (int i = 0; i < 2; i++) {
        glShaderSource(sh[i], 1, &src[i], nullptr);
        glCompileShader(sh[i]);
        glAttachShader(prog, sh[i]);
    }
    glLinkProgram(prog);
    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    for (const GLuint s : sh) glDeleteShader(s);
    GLint tex_ms = 0;
    if (!chip) glGetIntegerv(GL_TEXTURE_BINDING_2D_MULTISAMPLE_ARRAY, &tex_ms);
    const GLuint col = mv_array(GL_RGBA8, kS, kS, 0), many = chip ? 0 : mv_array(GL_RGBA8, kS, kS, 4);
    GLuint fb[5] = {}, va = 0;
    glGenFramebuffers(5, fb);
    mv_attach(fb[0], chip ? col : many, 0, false, 0, 2, chip ? 4 : 0);
    const GLenum status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    int got[2][3] = {};
    GLenum err = GL_NO_ERROR;
    if (linked != 0 && status == GL_FRAMEBUFFER_COMPLETE) {
        glGenVertexArrays(1, &va);
        glBindVertexArray(va);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        const GLboolean discard = glIsEnabled(GL_RASTERIZER_DISCARD);
        for (const GLenum cap : {GL_SCISSOR_TEST, GL_BLEND, GL_CULL_FACE, GL_STENCIL_TEST, GL_POLYGON_OFFSET_FILL, GL_DEPTH_TEST,
                                 GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_DITHER, GL_RASTERIZER_DISCARD}) {
            glDisable(cap);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glViewport(0, 0, kS, kS);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(prog);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        for (int e = 0; e < 2; e++) {
            mv_attach(fb[1 + e], col, 0, false, e, 1, 0);
            if (!chip) {
                mv_attach(fb[3 + e], many, 0, false, e, 1, 0);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[3 + e]);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[1 + e]);
                glBlitFramebuffer(0, 0, kS, kS, 0, 0, kS, kS, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            }
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[1 + e]);
            for (int k = 0; k < 3; k++) {
                GLubyte p[4] = {};
                glReadPixels(8 + 16 * k, kS / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
                got[e][k] = p[0];
            }
        }
        err = glGetError();
        if (discard) glEnable(GL_RASTERIZER_DISCARD);
        glBindVertexArray(static_cast<GLuint>(vao));
        glDeleteVertexArrays(1, &va);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
    }
    glUseProgram(0);
    glDeleteProgram(prog);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(5, fb);
    glDeleteTextures(1, &col);
    if (many != 0) glDeleteTextures(1, &many);
    glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(tex_arr));
    if (!chip) glBindTexture(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, static_cast<GLuint>(tex_ms));
    while (glGetError() != GL_NO_ERROR) {}
    bool held = linked != 0 && status == GL_FRAMEBUFFER_COMPLETE && err == GL_NO_ERROR;
    for (const auto& g : got) held = held && std::abs(g[0] - 64) <= 6 && std::abs(g[1] - 128) <= 6 && g[2] >= 250;
    proof = held ? 1 : linked == 0 ? -2 : -1;  // (-2: its compiler does not take the mask: no twin is made with one)
    LOGI("gl: 1.0.1 smooth cut edges: the driver's proof (%s; one, two, all of a dot's samples: 64 128 255 in each eye): %s: %d %d %d, "
         "%d %d %d (linked %d, framebuffer 0x%x, GL error 0x%x)%s", chip ? "on the chip" : "exact", held ? "HELD" : "FAILED", got[0][0], got[0][1], got[0][2],
         got[1][0], got[1][1], got[1][2], linked, status, err, held ? "" : ": cut by whole dots as before");
    return held;
}

// S's layers ready (nullptr) or why not.
const char* mv_ready(GLuint s) {
    MvKey k;
    mv_key_of(s, k);
    if (same_key(k, g_mv.key)) {
        if (g_mv.made) return nullptr;
        if (g_mv.refused) return g_mv.refused_why;
    }
    mv_free_layers();
    g_mv.key = k;
    g_mv.refused = true;  // (until made)
    MvShape sh;
    char why[200] = "";
    if (!mv_shape_of(s, sh, why, sizeof why)) {
        std::snprintf(g_mv.refused_why, sizeof g_mv.refused_why, "%s: 0.6.8's way", why);
        return g_mv.refused_why;
    }
    int ways[4] = {kMvPlain, -1, -1, -1};
    if (sh.samples > 0) {
        ways[3] = kMvPacked;  // (0.6.11: the last: the chip's depth comes out of no read, the exact way refused)
        const int exact_first[3] = {kMvExact, kMvChip, kMvChipMs}, chip_first[3] = {kMvChip, kMvChipMs, kMvExact};
        std::copy_n(k.depth_want == 1 ? exact_first : chip_first, 3, ways);
        if (k.depth_want != 1 && !sh.stencil && mv_keeps_no_depth()) std::rotate(ways, ways + 3, ways + 4);  // 1.0.1
    }
    char tried[600] = "";
    for (const int way : ways) {
        if (way < 0) continue;
        char wwhy[200] = "";
        if (mv_on_chip(way) && g_mv.fb_ms_mv == nullptr) {
            std::snprintf(wwhy, sizeof wwhy, "not offered");
        } else if (way == kMvExact && g_mv.storage_ms == nullptr) {
            std::snprintf(wwhy, sizeof wwhy, "not offered");
        } else if (way == kMvPacked && sh.stencil) {
            std::snprintf(wwhy, sizeof wwhy, "its stencil cannot be carried as a colour");
        } else {
            if (g_mv.probed[way] == 0) {
                // (the scene foveated: the probe with its layers foveated; failing so, without)
                bool held = false;
                char fov_why[200] = "";
                if (k.fov_want && way != kMvExact) held = mv_probe(way, sh, true, fov_why, sizeof fov_why);
                g_mv.probed_fov[way] = held;
                if (!held) held = mv_probe(way, sh, false, g_mv.probe_why[way], sizeof g_mv.probe_why[way]);
                g_mv.probed[way] = held ? 1 : -1;
                LOGI("gl: multiview: the driver's proof of the way %s: %s%s%s%s", kMvWayName[way], held ? "HELD" : "FAILED: ",
                     held ? "" : g_mv.probe_why[way], held && k.fov_want && !g_mv.probed_fov[way] ? "; foveated: failed, "
                     "the layers not foveated: " : "", held && k.fov_want && !g_mv.probed_fov[way] ? fov_why : "");
            }
            const bool fov = k.fov_want && g_mv.probed_fov[way];
            if (g_mv.probed[way] < 0) {
                std::snprintf(wwhy, sizeof wwhy, "its proof failed (%s)", g_mv.probe_why[way]);
            } else if (mv_make_layers(sh, way, fov, wwhy, sizeof wwhy) ||
                       (fov && mv_make_layers(sh, way, false, wwhy, sizeof wwhy))) {
                g_mv.refused = false;
                return nullptr;
            }
        }
        const size_t at = std::strlen(tried);
        std::snprintf(tried + at, sizeof tried - at, "%s%s: %s", at > 0 ? "; " : "", way == kMvPlain ? "plain layers"
                      : way == kMvChip ? "on the chip" : way == kMvChipMs ? "on the chip, its samples' depth"
                      : way == kMvPacked ? "on the chip, its depth as a colour" : "exact", wwhy);
    }
    std::snprintf(g_mv.refused_why, sizeof g_mv.refused_why, "no way for framebuffer %u (%s): 0.6.8's way", s, tried);
    static char last_failure[sizeof g_mv.refused_why] = {};
    if (std::strcmp(last_failure, g_mv.refused_why) != 0) {
        std::snprintf(last_failure, sizeof last_failure, "%s", g_mv.refused_why);
        LOGW("gl: multiview (both eyes at once): %s", g_mv.refused_why);
    }
    return g_mv.refused_why;
}

// The layers' foveation (each its own eye's middle), before an eye's pass (0: the live one draws both layers).
void mv_foveate(int eye) {
    if (g_mv_game == 0 || g_fov.tex_params == nullptr) return;
    // (S's own texture is only given the layer (mv_unfold): at its whole density meanwhile, or the copy would lose dots at
    // the edges a second time; apply_foveation gives it its own back in a frame without the layers)
    if (g_mv.shape.col.kind == GL_TEXTURE && g_fov.tex_done.count(g_mv.shape.col.name) != 0) {
        g_fov.tex_params(g_mv.shape.col.name, 0, 0, g_fov.focal[eye][0], g_fov.focal[eye][1], 0.0f, 0.0f, 0.0f);
    }
    if (!g_mv.fov) return;
    float gain = 0, area = 0;
    fov_level(g_fov.level, gain, area);
    for (int e = eye; e < 2; e++) fov_scene(g_mv.col, static_cast<GLuint>(e), e, gain, area);  // 1.0.1 (perf87)
}

void mv_frame_start() {
    g_mv_game = 0;
    g_mv_live = g_mv_replay = false;
    g_mv.phase = g_mv.rphase = 0;
    g_mv.started = g_mv.read = g_mv.split = g_mv.own_written = false;
    g_mv.pend = 0;
    g_mv.frame_one = g_mv.frame_two = 0;
    g_mv.eye_tex.clear();
    g_mv.eye_fb.clear();
    mv_check_marks();  // 0.6.10: last frame's depth, the layers' way dropped if it was an old one
    if (!g_recording || g_mode != Mode::kStereo) return;
    if (!g_mv.want.load()) {
        if (g_mv.made) mv_free_layers();  // (their memory back)
        g_mv.key = MvKey{};
        mv_status_why("off (Performance > Draw both eyes at once): 0.6.8's way, the right eye replayed");
        return;
    }
    if (g_hold_frame == g_frame) return;  // (the phone's selfie: its own camera, the eyes' pictures kept)
    if (g_plain_way) {
        mv_status_why("not now: the eye guard keeps 0.6.8's way");
        return;
    }
    if (!g_fov.scene_valid || g_fov.scene == 0) {
        mv_status_why("not now: the scene's framebuffer not known yet (0.6.8's way until it is)");
        return;
    }
    if (!mv_offered()) {
        mv_status_why("not offered by the driver (no GL_OVR_multiview2): 0.6.8's way");
        return;
    }
    if (const char* why = mv_ready(g_fov.scene); why != nullptr) {
        mv_status_why("%s", why);
        return;
    }
    // 1.0.1 (gl/twin_look.h): cut-outs and his body's fade by the dot's samples, where the layers have four and the driver
    // takes a mask of them
    const bool cuts = g_mv.cuts_want.load() && g_mv.way != kMvPlain && g_mv.shape.samples == 4 && mv_prove_cuts(g_mv.way);
    static int s_cuts_told = -1;
    const int cuts_now = cuts ? 1 : !g_mv.cuts_want.load() ? 2 : 0;
    if (s_cuts_told != cuts_now) {
        s_cuts_told = cuts_now;
        LOGI("gl: 1.0.1 smooth cut edges (option smooth_cuts): %s", cuts ? "ON: cut-out textures and his body's fade by quarters of a dot"
             : cuts_now == 2 ? "off: cut by whole dots (1.0.0's way)" : "not here (the scene has no four samples a dot, or "
             "the driver's proof failed): cut by whole dots");
    }
    g_mv.cuts_on = cuts;
    // (the review: off is 1.0.0's own shaders, not only its cuts: the twins with cuts made again without, and back; till they
    // are, a moment, their draws go in two passes)
    if (const int want = g_mv.cuts_want.load() ? 1 : 0; want != g_mv.cuts_made) {
        g_mv.cuts_made = want;
        std::lock_guard<std::mutex> lock(g_programs_mutex);
        for (const auto& p : g_programs) {
            if (p && p->twin_state == 1 && p->twin_could_cut && p->twin_cuts != (want != 0)) mv_drop_twin(*p);
        }
        g_mv.ahead = 0;
    }
    g_mv_game = g_fov.scene;
    mv_status_why("ON: framebuffer %u as two layers, %s", g_mv_game, kMvWayName[g_mv.way]);
    mv_foveate(0);
}

// ---- what each eye has its own picture of this frame (a draw at once must not sample it)

void mv_mark_fb(GLuint fb) {
    if (fb == 0 || fb == g_mv_game) return;
    g_mv.eye_fb.insert(fb);
    if (const auto it = g_fbos.find(fb); it != g_fbos.end()) {
        for (const Attach& a : it->second.att) {
            if (a.kind == GL_TEXTURE && a.name != 0) g_mv.eye_tex.insert(a.name);
        }
    }
}
bool mv_fb_per_eye(GLuint fb) { return fb == 0 || fb == g_mv_game || g_mv.eye_fb.count(fb) != 0; }

// The program's samplers read a picture drawn for each eye this frame.
bool mv_samples_per_eye(const Program& p) {
    if (g_mv.eye_tex.empty()) return false;
    for (const auto& [loc, type] : p.mv_samplers) {
        const auto l = static_cast<size_t>(loc);
        GLint unit = 0;
        if (l < p.uniforms.size() && p.uniforms[l].count > 0 && !p.uniforms[l].data.empty()) {
            unit = static_cast<GLint>(p.uniforms[l].data[0]);
        }
        if (unit < 0 || unit >= kUnits) continue;
        const GLuint t = type == GL_SAMPLER_CUBE || type == GL_SAMPLER_CUBE_SHADOW ? g_state.cube[unit]
                         : type == GL_SAMPLER_3D ? g_state.tex3d[unit]
                         : type == GL_SAMPLER_2D || type == GL_SAMPLER_2D_SHADOW ? g_state.tex2d[unit]
                                                                                 : 0u;
        if (t != 0 && g_mv.eye_tex.count(t) != 0) return true;
    }
    return false;
}

// ---- S's picture handed on, the frame's way changed


// Layer e's picture into S's own textures (as they were when the layers were made). `stay`: S's own framebuffer is then
// the one drawn into (it is being left: its depth is read where 0.6.8 read it, leaving_framebuffer); else the binding
// drawn into is kept.
void mv_unfold(int e, bool stay) {
    if (g_mv.unfold == 0 || g_mv.unfold_mask == 0) return;
    if (g_mv.shape.col.samples > 0) stay = false;  // (its colour on the chip: no depth read there; never bound for nothing)
    GLint draw_was = 0, read_was = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_was);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_was);
    const bool check = !g_mv.unfold_checked;
    if (check) {
        while (glGetError() != GL_NO_ERROR) {
        }
    }
    {
        MvBlitState keep;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g_mv.dr[e]);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_mv.unfold);
        const GLint all[8] = {0, 0, g_mv.shape.w, g_mv.shape.h, 0, 0, g_mv.shape.w, g_mv.shape.h};
        mv_game_blit(all, g_mv.unfold_mask, GL_NEAREST, true);
    }
    if (check) {
        g_mv.unfold_checked = true;
        const GLenum err = glGetError();
        if (err != GL_NO_ERROR) {  // (this frame's picture of S lost once; the way not used again this run)
            if (g_mv.way >= 0) {
                g_mv.probed[g_mv.way] = -1;
                std::snprintf(g_mv.probe_why[g_mv.way], sizeof g_mv.probe_why[g_mv.way],
                              "its layers could not be copied into the scene's own textures (GL error 0x%x)", err);
            }
            g_mv.key = MvKey{};  // (made again, another way, at the next frame's start)
            LOGW("gl: multiview: the layer could not be copied into the scene's own textures (GL error 0x%x): this way "
                 "is not used again this run", err);
        }
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_was));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, stay ? g_mv.shape.fb : static_cast<GLuint>(draw_was));
    if ((g_mv.unfold_mask & GL_COLOR_BUFFER_BIT) != 0) g_mv.eye_tex.insert(g_mv.shape.col.name);
    if ((g_mv.unfold_mask & GL_DEPTH_BUFFER_BIT) != 0) g_mv.eye_tex.insert(g_mv.shape.dep.name);
}

// 0.6.11 (kMvPacked): before a clear of M (both layers at once: the game's, or the layer's own): where it clears the depth,
// the digits cleared to that depth too (z < 0: the GL's clear depth now); the colour's clear never reaches them (their
// mask off until the next draw at once sets it)
void mv_packed_clear(GLbitfield mask, float z, bool depth_written) {
    if (g_mv.packed == 0 || g_mv.phase != 1) return;
    if ((mask & GL_DEPTH_BUFFER_BIT) != 0 && depth_written) {
        if (z < 0.0f) glGetFloatv(GL_DEPTH_CLEAR_VALUE, &z);
        GLfloat v[4];
        mv_pack_digits(z, v);
        glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearBufferfv(GL_COLOR, 1, v);
        g_mv.zdirty[0] = g_mv.zdirty[1] = true;
    }
    glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    g_mask1 = -1;  // 1.0.1 (perf87)
}

// 0.6.11 (kMvPacked): layer `eye`'s depth made its digits' where they are newer (before it is read or drawn on plainly).
void mv_depth_ready(int eye) {
    if (g_mv.packed == 0 || eye < 0 || eye > 1 || !g_mv.zdirty[eye]) return;
    g_mv.zdirty[eye] = false;
    mv_decode(g_mv.packed, eye, g_mv.zfb[eye], g_mv.shape.w, g_mv.shape.h);
}

// A blit as the game asks it, from the framebuffer bound for reading: out of S's layers on the chip with the depth in its
// samples (kMvChipMs), the depth and stencil through the framebuffer it was drawn by. (`from_layers`: it reads S.)
void mv_game_blit(const GLint* g, GLbitfield mask, GLenum filter, bool from_layers) {
    constexpr GLbitfield kDepthBits = GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT;
    if (from_layers && (mask & GL_DEPTH_BUFFER_BIT) != 0) mv_depth_ready(g_replaying ? 1 : 0);  // 0.6.11 (kMvPacked)
    const GLbitfield apart = from_layers && g_mv.way == kMvChipMs ? mask & kDepthBits : 0u;
    if ((mask & ~apart) != 0 || mask == 0) {
        glBlitFramebuffer(g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7], mask & ~apart, filter);
    }
    if (apart == 0) return;
    const int e = g_replaying ? 1 : 0;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_mv.dd[e]);
    glBlitFramebuffer(g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7], apart, filter);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_mv.dr[e]);
}

bool mv_replay_reads() { return mv_mapped(g_mv.rread); }
GLuint mv_replay_draw() { return g_mv.rdraw; }  // (0.6.10 collide67: the game's name drawn into in the replay)

// ---- 0.6.10 the scene's own depth checked in play. The driver's proof is made on small surfaces; what counts is that THIS
// frame's depth comes out of the scene's layers. Every few seconds (a few frames apart at first) a small corner of both
// layers, at the foot of each eye's picture, out of the lenses' sight, is given a depth of its own just before the game's
// resolve blit reads them; after the frame the depth copies (the hands' touch's, the motion's) are asked whether it is
// there: two quads drawn against it, one just before and one just behind it, must both be seen (occlusion queries: no
// wait, the answers a few frames later). Three times in a row not there: the way is not used again this run.

constexpr int kMarkDots = 16;       // its side in the scene
constexpr float kMarkNear = 0.004f;  // how near the copy's depth must be to the mark's
constexpr int kMarkStarved = 90;     // (0.6.10 rev67) frames the readers may be refused the layers' depth with no answer
// 0.6.11 (p68): the checks in a row, each mark its own depth, that prove a way: an old depth left in a copy (a way whose depth
// is lost: the copy keeps what was last written into it) can equal ONE mark's depth by chance (they come round every six
// marks), never two marks' in a row (0.6.10: one check, so such a copy was handed on until three checks had failed)
constexpr int kMarkProof = 2;

bool mv_marking() { return g_mv.mark_now; }

// Before the game's resolve blit (live, recording) of S.
void mv_mark_depth() {
    if (!g_mv.mark_now || g_state.read_fb != g_mv_game) return;
    // (0.6.10 collide67: a frame split before its resolve, the live pass in the left layer alone (phase 2): that layer is
    // marked, the right one is drawn by the replay after it; a way whose frames are all split is checked too)
    const bool left_only = g_mv.phase == 2 && !g_replaying;
    if ((g_mv.phase != 1 && !left_only) || g_mv.way == kMvPlain || g_mv.shape.samples == 0) {
        g_mv.mark_now = false;
        g_mv.mark_frame = -1;
        return;
    }
    if (g_mv.mark_frame != g_frame) {
        g_mv.mark_frame = g_frame;
        g_mv.mark_depth = 0.90f + 0.015f * static_cast<float>(g_mv.mark_n++ % 6);  // (a metre or more away)
    }
    g_mv.mark_layers = left_only ? 1 : 2;
    GLint draw = 0, box[4] = {};
    GLfloat was = 1.0f;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_SCISSOR_BOX, box);
    glGetFloatv(GL_DEPTH_CLEAR_VALUE, &was);
    {
        MvBlitState keep;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, left_only ? g_mv.dd[0] : g_mv.m);
        glEnable(GL_SCISSOR_TEST);
        glClearDepthf(g_mv.mark_depth);
        for (int e = 0; e < 2; e++) {
            const int x = g_hand_on ? g_hand[e].x : 0;
            if (e == 1 && (left_only || (g_hand_on && x == g_hand[0].x))) break;
            if (e == 1 && !g_hand_on) break;
            glScissor(x, 0, kMarkDots, kMarkDots);
            if (!left_only) mv_packed_clear(GL_DEPTH_BUFFER_BIT, g_mv.mark_depth, true);  // 0.6.11 (kMvPacked)
            glClear(GL_DEPTH_BUFFER_BIT);
        }
        glDisable(GL_SCISSOR_TEST);
    }
    glScissor(box[0], box[1], box[2], box[3]);
    glClearDepthf(was);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
}

// 0.6.10 (collide67) the depth of the layers cannot be checked in play: the readers are given it unchecked (0.6.10's first
// way), said once.
void mv_mark_unknown(const char* why) {
    g_mv.mark_unknown = true;
    if (g_mv.mark_unknown_told) return;
    g_mv.mark_unknown_told = true;
    LOGW("gl: multiview: the scene's depth could not be checked in play (%s): the hands' touch, the phone, his webs and the "
         "motion are given the layers' depth unchecked", why);
}

// 0.6.10 (collide67) the way in use has not shown this frame's depth in play yet (its layers just made, the first check not
// answered, or the last check failed): its copies are kept from the readers (target_depth). Not where it cannot be checked.
bool mv_depth_unproven() {
    return g_mv.made && g_mv.way != kMvPlain && g_mv.shape.samples > 0 && g_mv.mark_good < kMarkProof && !g_mv.mark_unknown;
}

// The way in use gave an old depth in play: the next one from this frame on.
void mv_drop_way(const char* why) {
    const int way = g_mv.way;
    if (way < 0) return;
    g_mv.probed[way] = -1;
    std::snprintf(g_mv.probe_why[way], sizeof g_mv.probe_why[way], "%s", why);
    g_mv.key = MvKey{};  // (made again, another way)
    LOGW("gl: multiview: %s: %s: this way is not used again this run, the next one is taken", kMvWayName[way], why);
}

// Between frames, the GL state the caller's to set back (but the vertex array): last time's answers, then the last
// frame's mark looked for in its depth copies.
void mv_check_marks() {
    g_mv.mark_now = false;
    {  // (0.6.10 rev67: the last frame's layers' depth refused to the readers: one more frame kept waiting)
        const long withheld = g_depth_withheld[0] + g_depth_withheld[1];
        if (withheld != g_mv.withheld_seen) g_mv.starved++;
        g_mv.withheld_seen = withheld;
    }
    if (!g_mv.made || g_mv.way == kMvPlain) {
        g_mv.mark_eyes = 0;
        g_mv.starved = 0;  // (0.6.10 rev67: none refused now)
        return;
    }
    if (g_mv.mark_eyes > 0) {
        bool all = true, there = true;
        for (int q = 0; q < g_mv.mark_eyes * 2 && all; q++) {
            GLuint done = 0, seen = 0;
            glGetQueryObjectuiv(g_mv.mark_query[q], GL_QUERY_RESULT_AVAILABLE, &done);
            all = done != 0;
            if (all) glGetQueryObjectuiv(g_mv.mark_query[q], GL_QUERY_RESULT, &seen);
            there = there && seen != 0;
        }
        if (all) {
            g_mv.mark_eyes = 0;
            g_mv.mark_unknown = false;  // (0.6.10 collide67: answered)
            g_mv.starved = 0;           // (0.6.10 rev67)
            {
                std::lock_guard<std::mutex> lock(g_mv_status_mutex);
                (there ? g_mv.depth_right : g_mv.depth_wrong)++;
            }
            if (there) {
                g_mv.mark_bad = 0;
                if (++g_mv.mark_good == kMarkProof) {
                    LOGI("gl: multiview: the scene's depth checked in play: this frame's comes out of the layers (%s): the "
                         "hands' touch, the phone behind his fingers, the motion and the game's fog read it", kMvWayName[g_mv.way]);
                }
                g_mv.mark_in = g_mv.mark_good < kMarkProof ? 1 : g_mv.mark_good < 5 ? 12 : 360;  // (0.6.11: the next at once)
            } else {
                g_mv.mark_good = 0;
                g_mv.mark_in = 1;
                if (++g_mv.mark_bad >= 3) {
                    mv_drop_way("the depth read out of its layers is not this frame's (three checks in play)");
                    return;
                }
            }
        } else if (++g_mv.mark_wait > 90) {
            g_mv.mark_eyes = 0;  // (no answer: asked again later)
            g_mv.mark_in = 360;
            mv_mark_unknown("no answer to its questions in 90 frames");
        }
    } else if (g_mv.mark_frame == g_frame - 1) {
        g_mv.mark_frame = -1;
        int eyes = 0;
        for (int e = 0; e < g_mv.mark_layers && e < 2; e++) {  // (0.6.10 collide67: the layers marked)
            const DepthCopy& d = g_depth_of[e];
            if (d.frame != g_frame - 1 || d.fbo == 0 || d.w < kMarkDots || d.h < kMarkDots) break;
            eyes = e + 1;
        }
        GLint vao = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        if (eyes > 0 && g_mv.mark_prog == 0) g_mv.mark_prog = chip_probe_program();
        if (eyes > 0 && g_mv.mark_vao == 0) {
            glGenVertexArrays(1, &g_mv.mark_vao);
            glGenQueries(4, g_mv.mark_query);
        }
        if (g_mv.mark_prog == 0) {
            g_mv.mark_in = 360;
            mv_mark_unknown("its program was not made");
        } else if (eyes == 0) {
            g_mv.mark_in = 12;  // (0.6.10 collide67: that frame copied no depth (held, not the scene): another soon, not in 5 s)
        } else {
            while (glGetError() != GL_NO_ERROR) {
            }
            glBindVertexArray(g_mv.mark_vao);
            const GLboolean discard = glIsEnabled(GL_RASTERIZER_DISCARD);
            for (const GLenum cap : {GL_BLEND, GL_CULL_FACE, GL_STENCIL_TEST, GL_POLYGON_OFFSET_FILL, GL_RASTERIZER_DISCARD}) glDisable(cap);
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_SCISSOR_TEST);
            glDepthMask(GL_FALSE);
            glDepthRangef(0.0f, 1.0f);
            glUseProgram(g_mv.mark_prog);
            const GLint at = glGetUniformLocation(g_mv.mark_prog, "r");
            for (int e = 0; e < eyes; e++) {
                const DepthCopy& d = g_depth_of[e];
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d.fbo);
                glViewport(0, 0, d.w, d.h);
                glScissor(2, 2, kMarkDots / 2 - 4, kMarkDots / 2 - 4);  // (its middle, in the copy at half the size)
                for (int q = 0; q < 2; q++) {
                    glDepthFunc(q == 0 ? GL_LESS : GL_GREATER);
                    glUniform4f(at, -1.0f, 1.0f, (g_mv.mark_depth + (q == 0 ? -kMarkNear : kMarkNear)) * 2.0f - 1.0f, 0.0f);
                    glBeginQuery(GL_ANY_SAMPLES_PASSED, g_mv.mark_query[e * 2 + q]);
                    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                    glEndQuery(GL_ANY_SAMPLES_PASSED);
                }
            }
            glDisable(GL_SCISSOR_TEST);
            if (discard) glEnable(GL_RASTERIZER_DISCARD);
            glBindVertexArray(static_cast<GLuint>(vao));
            const bool asked = glGetError() == GL_NO_ERROR;
            g_mv.mark_eyes = asked ? eyes : 0;
            g_mv.mark_wait = 0;
            if (!asked) g_mv.mark_in = 360;  // (a question that cannot be asked says nothing of the depth)
            if (!asked) mv_mark_unknown("its questions could not be asked (a GL error)");
        }
    } else if (g_mv.mark_in > 0) {
        g_mv.mark_in--;
    }
    // (0.6.10 rev67: the readers refused its depth for kMarkStarved frames with no check answered and none awaited (its
    // frames never marked: a resolve the marks do not see; its layers made again before a check could answer): that depth
    // cannot be checked here, given unchecked from the next frame (as 0.6.9 gave it), said once; an answer later decides)
    if (g_mv.starved > kMarkStarved && g_mv.mark_eyes == 0) {
        g_mv.starved = 0;
        mv_mark_unknown("no check of it answered in 90 frames whose depth was kept from the readers");
    }
    g_mv.mark_now = g_mv.mark_eyes == 0 && g_mv.mark_in <= 0;
}

void mv_note_split(const char* why) {
    std::lock_guard<std::mutex> lock(g_mv_status_mutex);
    std::snprintf(g_mv.last_split, sizeof g_mv.last_split, "%s", why);
}

// The rest of this frame's scene in two passes, each eye in its own layer.
void mv_split(const char* why) {
    if (g_mv.phase != 1) return;
    // 0.6.11 (kMvPacked): each layer's depth from its digits; the rest of the frame drawn on it plainly (dd[e])
    mv_depth_ready(0);
    mv_depth_ready(1);
    g_mv.split = true;
    mv_note_split(why);
    TVR_LOG_LIMITED(24, kInfo, "gl: multiview: frame %ld: the rest of the scene in two passes, each eye its own layer: %s",
                    g_frame, why);
    mv_set_phase(2);
}

// This frame's scene in two passes from the start, as 0.6.8 drew it (the layers not begun).
void mv_not_begun(const char* why) {
    g_mv.phase = 3;
    mv_note_split(why);
    TVR_LOG_LIMITED(16, kInfo, "gl: multiview: frame %ld: the scene in two passes (0.6.8's way): %s", g_frame, why);
}

// The layers end for the frame: each eye's picture into S's own textures (here and in the replay at the same place),
// S itself from here on. Its renderbuffers cannot be given theirs: such an S is not drawn so again this run.
void mv_stop(const char* why) {
    if (g_mv.phase != 1 && g_mv.phase != 2) return;
    if (g_mv.unfold_mask != 0 && !g_mv.own_written) {  // (drawn into elsewhere since: its textures are S already)
        mv_unfold(0, false);
        rec2(kMvUnfold, 0);
    }
    rec(kMvStop);
    g_mv.split = true;
    mv_note_split(why);
    const bool lost = g_mv.shape.col.kind == GL_RENDERBUFFER || g_mv.shape.dep.kind == GL_RENDERBUFFER;
    if (lost) {
        g_mv.made = false;  // (freed at the frame's end; refused while S stays as it is)
        g_mv.refused = true;
        std::snprintf(g_mv.refused_why, sizeof g_mv.refused_why, "framebuffer %u: %s, its renderbuffers not handed back: "
                      "0.6.8's way for it", g_mv.shape.fb, why);
    }
    TVR_LOG_LIMITED(16, kInfo, "gl: multiview: frame %ld: the layers ended: %s%s", g_frame, why,
                    lost ? " (its renderbuffers cannot be given the layers: 0.6.8's way for it from the next frame)" : "");
    mv_set_phase(3);
}

// ---- the hooks' (live, recording)

void mv_leave() {
    if (g_mv.phase != 1 && g_mv.phase != 2) return;
    if (g_mv.unfold_mask == 0) return;  // (its renderbuffers: read by blits alone, from the layers)
    mv_unfold(0, true);
    rec2(kMvUnfold, 1);
    g_mv.read = true;
}

// Something is drawn into (cleared, blitted into) a framebuffer that is not S: where it draws into a texture S draws
// into itself, S goes on from that when it is drawn into again (mv_stop then). Not where S's colour is on the chip
// (scene_msaa): the game's own S is a renderbuffer there, which nothing else draws into.
void mv_elsewhere() {
    if (g_mv.own_written || (g_mv.phase == 0 && !g_mv.holds) || g_mv.phase == 3 || g_mv.unfold_mask == 0) return;
    const auto it = g_fbos.find(g_state.draw_fb);
    if (it == g_fbos.end()) return;
    for (const Attach& a : it->second.att) {
        if (a.kind != GL_TEXTURE || a.name == 0) continue;
        const bool col = g_mv.shape.col.kind == GL_TEXTURE && g_mv.shape.col.samples == 0 && a.name == g_mv.shape.col.name;
        const bool dep = g_mv.shape.dep.kind == GL_TEXTURE && a.name == g_mv.shape.dep.name;
        if (col || dep) {
            if (g_mv.phase == 0) g_mv.holds = false;  // (the frame's layers: from its whole clear, or not)
            else g_mv.own_written = true;
            return;
        }
    }
}

// What of `mask` a clear of S now clears whole: not masked, not cut.
GLbitfield mv_whole_clear(GLbitfield mask) {
    if (g_state.scissor_test) {
        int w = 0, h = 0;
        if (!target_size(g_mv_game, w, h)) return 0;
        const GLint* s = g_state.scissor;
        if (s[0] > 0 || s[1] > 0 || s[0] + s[2] < w || s[1] + s[3] < h) return 0;
    }
    GLbitfield whole = 0;
    if ((mask & GL_COLOR_BUFFER_BIT) != 0 && g_state.color_mask[0] && g_state.color_mask[1] && g_state.color_mask[2] &&
        g_state.color_mask[3]) {
        whole |= GL_COLOR_BUFFER_BIT;
    }
    if ((mask & GL_DEPTH_BUFFER_BIT) != 0 && g_state.depth_mask) whole |= GL_DEPTH_BUFFER_BIT;
    if ((mask & GL_STENCIL_BUFFER_BIT) != 0) {
        GLint m = 0;
        glGetIntegerv(GL_STENCIL_WRITEMASK, &m);
        if ((m & 0xFF) == 0xFF) whole |= GL_STENCIL_BUFFER_BIT;
    }
    return whole;
}

// The layers begin here (the replay: at the same place).
void mv_begin(bool cleared = false) {
    rec(kMvStart);
    g_mv.started = true;
    mv_set_phase(1);
    // 0.6.11 (kMvPacked): M's depth on the chip is the frame before's only where that frame was drawn at once to its end:
    // begun without a whole clear, this frame is drawn in two passes from here, on each layer's own depth
    if (g_mv.packed != 0 && !cleared) mv_split("its depth carried as a colour: begun without a whole clear");
}

// What S was cleared to before the layers began, in both of them (the game's clear values and masks as they are after).
void mv_clear_layers(GLbitfield mask) {
    if (mask == 0) return;
    GLfloat colour[4] = {}, depth = 1.0f;
    GLint stencil = 0;
    glGetFloatv(GL_COLOR_CLEAR_VALUE, colour);
    glGetFloatv(GL_DEPTH_CLEAR_VALUE, &depth);
    glGetIntegerv(GL_STENCIL_CLEAR_VALUE, &stencil);
    {
        MvBlitState keep;
        glClearColor(g_mv.pend_colour[0], g_mv.pend_colour[1], g_mv.pend_colour[2], g_mv.pend_colour[3]);
        mv_packed_clear(mask, g_mv.pend_depth, true);  // 0.6.11 (kMvPacked)
        glClearDepthf(g_mv.pend_depth);
        glClearStencil(g_mv.pend_stencil);
        glClear(mask);
    }
    glClearColor(colour[0], colour[1], colour[2], colour[3]);
    glClearDepthf(depth);
    glClearStencil(stencil);
}

bool mv_clear(GLbitfield mask) {
    if (g_state.draw_fb != g_mv_game) {
        mv_elsewhere();
        return false;
    }
    if (g_mv.phase == 0) {
        if (g_area_on) return false;
        if (g_mv.holds) {
            // (0.6.11: begun by a clear of the whole depth: as cleared (the packed way goes on at once); else the packed
            // way splits at once: this clear is made in each layer)
            mv_begin((mv_whole_clear(mask) & GL_DEPTH_BUFFER_BIT) != 0);
            return g_mv.phase == 1;
        }
        // (S itself until it is cleared whole, in one call or a few)
        const GLbitfield need = GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, whole = mv_whole_clear(mask);
        if (((g_mv.pend | whole) & need) == need) {
            mv_begin(true);
            GLbitfield before = g_mv.pend & ~whole;
            if (g_mv.shape.stencil && ((g_mv.pend | whole) & GL_STENCIL_BUFFER_BIT) == 0) {
                g_mv.pend_stencil = 0;  // (never cleared by the game: both layers' from the same)
                before |= GL_STENCIL_BUFFER_BIT;
            }
            mv_clear_layers(before);
            return true;
        }
        g_mv.pend &= ~mask;  // (cleared in part after whole: no longer what it was cleared to)
        g_mv.pend |= whole;
        if ((whole & GL_COLOR_BUFFER_BIT) != 0) glGetFloatv(GL_COLOR_CLEAR_VALUE, g_mv.pend_colour);
        if ((whole & GL_DEPTH_BUFFER_BIT) != 0) glGetFloatv(GL_DEPTH_CLEAR_VALUE, &g_mv.pend_depth);
        if ((whole & GL_STENCIL_BUFFER_BIT) != 0) glGetIntegerv(GL_STENCIL_CLEAR_VALUE, &g_mv.pend_stencil);
        return false;
    }
    if (g_mv.phase == 2 && g_mv.own_written) mv_stop("its own picture was drawn into elsewhere, then cleared again");
    if (g_mv.phase != 1) return false;
    if (g_mv.own_written) {
        mv_stop("its own picture was drawn into elsewhere, then cleared again");
        return false;
    }
    if (g_mv.read) {
        mv_split("cleared again after its picture was read");
        return false;
    }
    if (g_area_on) {
        mv_split("each eye's own area");
        return false;
    }
    return true;
}

// The twin's uniforms as the game's program has them, and its own: both eyes' matrices of the draw's version (none: the
// identity), the cut at his head, his legs' fade, the hiding.
void mv_sync_twin(Program& p, std::uint16_t flags, GLsizei posed) {
    const GLuint t = p.twin;
    const size_t n = std::min(p.uniforms.size(), p.twin_loc.size());
    for (size_t l = 0; l < n; l++) {
        UniformRec& r = p.uniforms[l];
        if (r.count <= 0 || r.serial <= p.twin_synced[l]) continue;
        p.twin_synced[l] = r.serial;
        const GLsizei n_sent = std::max(r.count, r.top);
        r.top = 0;
        if (p.twin_loc[l] >= 0) call_uniform(t, r.fn, p.twin_loc[l], n_sent, r.transpose, r.data.data());
    }
    if (posed > 0 && g_posed_bones != nullptr && p.bones_loc >= 0 && static_cast<size_t>(p.bones_loc) < p.twin_loc.size() &&
        p.twin_loc[static_cast<size_t>(p.bones_loc)] >= 0) {
        glProgramUniformMatrix4fv(t, p.twin_loc[static_cast<size_t>(p.bones_loc)], posed, GL_FALSE, g_posed_bones);
        p.twin_synced[static_cast<size_t>(p.bones_loc)] = 0;  // (the game's own palette sent again next time)
        if (static_cast<size_t>(p.bones_loc) < n) {
            UniformRec& r = p.uniforms[static_cast<size_t>(p.bones_loc)];
            r.top = std::max(r.top, std::min(posed, p.bones_size > 0 ? p.bones_size : posed));
        }
    }
    const CorrVersion* v = (flags & kFlagCorr) != 0 ? &g_corr_versions[corr_version()] : nullptr;
    const long ck = v == nullptr ? -1 : v->serial;
    if (p.twin_corr >= 0 && p.twin_corr_key != ck) {
        static const Mat4 identity = Mat4::identity();
        float m[32];
        std::memcpy(m, v != nullptr ? v->m[0].m : identity.m, 64);
        std::memcpy(m + 16, v != nullptr ? v->m[1].m : identity.m, 64);
        glProgramUniformMatrix4fv(t, p.twin_corr, 2, GL_FALSE, m);
        p.twin_corr_key = ck;
    }
    static const float off[16] = {};
    if (p.twin_fade >= 0) {
        const bool lens = p.outline_cpu && v != nullptr && v->lens_on;
        const long fk = lens ? v->serial * 2 + 1 : (v == nullptr || !v->fade_on) ? -1 : v->serial * 2;
        if (p.twin_fade_key != fk) {
            glProgramUniformMatrix4fv(t, p.twin_fade, 1, GL_FALSE, fk < 0 ? off : lens ? v->lens : v->fade);
            p.twin_fade_key = fk;
        }
    }
    if (p.twin_low >= 0 || p.twin_low2 >= 0) {
        const bool low = v != nullptr && v->low_on && v->fade_on && !(p.outline_cpu && v->lens_on);
        const long lk = low ? v->serial : -1;
        if (p.twin_low_key != lk) {
            if (p.twin_low >= 0) glProgramUniformMatrix4fv(t, p.twin_low, 1, GL_FALSE, low ? v->low : off);
            if (p.twin_low2 >= 0) glProgramUniformMatrix4fv(t, p.twin_low2, 1, GL_FALSE, low ? v->low2 : off);
            p.twin_low_key = lk;
        }
    }
    if ((p.twin_smooth >= 0 || p.twin_smooth_cut >= 0) && p.twin_smooth_now != (g_mv.cuts_on ? 1 : 0)) {  // 1.0.1 (gl/twin_look.h)
        p.twin_smooth_now = g_mv.cuts_on ? 1 : 0;
        for (const GLint at : {p.twin_smooth, p.twin_smooth_cut}) {
            if (at >= 0) glProgramUniform1f(t, at, g_mv.cuts_on ? 1.0f : 0.0f);
        }
    }
    if (p.twin_eye_off >= 0 && p.twin_eye_key != ck) {
        glProgramUniform3fv(t, p.twin_eye_off, 2, v != nullptr ? v->eye_off : off);
        p.twin_eye_key = ck;
    }
    if (p.twin_hide >= 0) {
        const long hk = (v == nullptr || !(v->hide[3] > 0)) ? -1 : v->serial;
        if (p.twin_hide_key != hk) {
            glProgramUniform4fv(t, p.twin_hide, 1, hk < 0 ? off : v->hide);
            p.twin_hide_key = hk;
        }
    }
}

// 0.6.11 (kMvPacked) the second colour, the depth's digits, for a draw at once: 0 not written, 1 written as they are, 2 (1.0.1,
// the review: his body's fade by a dot's samples, gl/twin_look.h) written where the dot is whole (its alpha 1), what is there
// left where the fade covers it in part (0). Digits resolved between his body and the wall behind it say a surface where none
// is: the hands' touch stopped at it, and in the smoother motion's made frames it flew past as something close.
void mv_digits_state(int how) {
    if (g_lean && g_mask1 == how) {  // 1.0.1 (perf87): the draw before left it so
        g_lean_now.masks++;
        return;
    }
    const GLboolean z = how != 0 ? GL_TRUE : GL_FALSE;
    glColorMaski(1, z, z, z, z);
    if (how == 1) glDisablei(GL_BLEND, 1);
    if (how == 2) {
        glEnablei(GL_BLEND, 1);
        glBlendEquationi(1, GL_FUNC_ADD);
        glBlendFunci(1, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    g_mask1 = how;
}

// Before a live draw (its flags from before_draw; `posed`: his palette posed for it, pose_skin). True: drawn at once,
// the twin in use (mv_drawn after it).
bool mv_draw(Program* p, std::uint16_t flags, GLsizei posed) {
    if (g_state.draw_fb != g_mv_game) {
        mv_elsewhere();
        // (a picture drawn through the eyes' matrices, or from one, is each eye's own)
        if (p != nullptr && g_state.draw_fb != 0 &&
            ((flags & kFlagCorr) != 0 || p->center_loc >= 0 || mv_samples_per_eye(*p))) {
            mv_mark_fb(g_state.draw_fb);
        }
        return false;
    }
    if (g_mv.phase == 0) {
        if (!g_mv.holds) {
            mv_not_begun("drawn into before a whole clear");
            return false;
        }
        mv_begin();  // (the layers are S as the frame before left it)
    }
    if (g_mv.own_written && (g_mv.phase == 1 || g_mv.phase == 2)) {
        mv_stop("its own picture was drawn into elsewhere, then it was drawn into again");
        return false;
    }
    if (g_mv.phase == 2) {
        g_mv.frame_two++;
        if (p != nullptr && p->twin_state == 0 && !p->twin_wanted) {  // (every program a split frame needs, in that frame)
            p->twin_wanted = true;
            g_mv.wanted.push_back(p->name);
        }
    }
    if (g_mv.phase != 1) return false;
    char why[200];
    why[0] = 0;
    if (p == nullptr) {
        std::snprintf(why, sizeof why, "a draw with no program");
    } else if (g_mv.read) {
        std::snprintf(why, sizeof why, "drawn into again after its picture was read");
    } else if (g_area_on) {
        std::snprintf(why, sizeof why, "each eye's own area");
    } else if (g_follow_r > 0 && p->hide_loc >= 0) {
        std::snprintf(why, sizeof why, "his head followed (the selfie lens)");
    } else if (mv_samples_per_eye(*p)) {
        std::snprintf(why, sizeof why, "program %u reads a picture drawn for each eye earlier in the frame", p->name);
    } else if (p->twin_state != 1) {
        if (p->twin_state == 0 && !p->twin_wanted) {
            p->twin_wanted = true;
            g_mv.wanted.push_back(p->name);
        }
        if (p->twin_state == 0) std::snprintf(why, sizeof why, "program %u's twin not made yet (made between frames)", p->name);
        else std::snprintf(why, sizeof why, "program %u has no twin: %s", p->name, p->twin_why.c_str());
    } else if (g_mv.packed != 0 && !p->twin_packs && g_state.depth_mask && g_state.depth_test) {
        std::snprintf(why, sizeof why, "program %u's twin cannot carry its depth as a colour", p->name);
    }
    if (why[0] != 0) {
        mv_split(why);
        g_mv.frame_two++;
        return false;
    }
    if (!p->twin_checked) {
        while (glGetError() != GL_NO_ERROR) {}
    }
    if (g_mv.packed != 0) {  // 0.6.11 (kMvPacked): its depth's digits written where its depth is (M's second colour)
        const bool z = g_state.depth_mask && g_state.depth_test;
        mv_digits_state(!z ? 0 : g_mv.cuts_on && p->twin_smooth >= 0 ? 2 : 1);
        if (z) g_mv.zdirty[0] = g_mv.zdirty[1] = true;
    }
    mv_sync_twin(*p, flags, posed);
    if (!g_lean || g_twin_bound != p->twin) glUseProgram(p->twin);
    else g_lean_now.binds++;
    g_twin_bound = p->twin;
    g_prog_off = true;
    if (!p->twin_checked) {
        const GLenum err = glGetError();
        if (err != GL_NO_ERROR) return mv_first_error(p, err, "setup");
    }
    g_mv.frame_one++;
    if (p->twin_smooth_cut >= 0) g_mv.draws_cut++;  // 1.0.1 (picture line: how much of the scene is cut out of textures)
    return true;
}

// Check setup before emitting any fragments. On either failure let the caller
// draw normally after restoring the original program and splitting the pass.
bool mv_first_error(Program* p, GLenum err, const char* step) {
    while (glGetError() != GL_NO_ERROR) {}
    char why[160];
    std::snprintf(why, sizeof why, "program %u's twin failed its first draw (%s, GL error 0x%x)", p->name, step, err);
    p->twin_state = -1;
    p->twin_why = why;
    {
        std::lock_guard<std::mutex> lock(g_mv_status_mutex);
        g_mv.twins_failed++;
    }
    LOGW("gl: multiview: %s: its draws in two passes from now on", why);
    g_mv.frame_two++;
    glUseProgram(p->name);
    g_twin_bound = 0;  // 1.0.1 (perf87)
    g_prog_off = false;
    mv_split(why);
    return false;
}

bool mv_drawn(Program* p) {
    if (!p->twin_checked) {
        p->twin_checked = true;
        const GLenum err = glGetError();
        if (err != GL_NO_ERROR) {
            g_mv.frame_one--;
            return mv_first_error(p, err, "draw");
        }
    }
    if (g_lean) {  // 1.0.1 (perf87): the twin stays in use (lean_bind before anything needs the game's program)
        g_lean_now.binds++;
        return true;
    }
    glUseProgram(p->name);
    g_twin_bound = 0;
    g_prog_off = false;
    return true;
}

// ---- 1.0.1 (perf87, option lean_gl "Fewer graphics calls"): the driver told once what is drawn once. While the scene is drawn
// at once for both eyes its programs' twins draw; the game's own programs are never drawn with. Yet each of the game's
// uniforms went to the driver twice (to its program, then to the twin) and each draw switched program and back; then the right
// eye's replay sent every uniform, texture, array and state of the frame again, nearly all for draws it leaves out. Now:
//  - live, in the scene: a uniform of a program whose twin draws is kept in the layer's record alone (Program::waiting) and
//    the program itself is not bound; both are made real (lean_real) before anything uses that program itself: a draw not
//    made at once, a uniform outside the scene, the selfie lens, the replay, the game reading a uniform back;
//  - the replay (LeanReplay): a program no draw of it uses is left alone; textures, arrays and plain state are sent just
//    before a command that uses them, the last value alone.
// The same pictures (tools/test_gl_stereo.py runs with it on, tests/gl_lean_test.cpp on against off). Off: 1.0.0's way.
bool lean_defers(const Program* p) {
    return g_lean && p != nullptr && g_recording && !g_replaying && g_mv.phase == 1 && g_mv_game != 0 && g_state.draw_fb == g_mv_game &&
           !g_mv.read && !g_mv.own_written && !g_area_on && p->linked && p->twin_state == 1 && p->twin_checked && p->center_loc < 0;
}

void lean_bind() {
    if (!g_prog_off) return;
    glUseProgram(g_state.program);
    g_prog_off = false;
    g_twin_bound = 0;
}

void lean_flush(Program& p) {
    for (const Program::Waiting& w : p.waiting) {
        const auto l = static_cast<size_t>(w.loc);
        if (l >= p.uniforms.size()) continue;
        const UniformRec& r = p.uniforms[l];
        const GLsizei n = std::min<GLsizei>(w.n, static_cast<GLsizei>(r.data.size() / static_cast<size_t>(kComps[w.fn])));
        if (n <= 0) continue;
        call_uniform(p.name, w.fn, w.loc, n, r.transpose, r.data.data());
        g_lean_now.sent_later++;
    }
    p.waiting.clear();
}

// The game's program itself is about to be used: its values and its binding made real.
void lean_real(Program* p) {
    if (p != nullptr && !p->waiting.empty()) lean_flush(*p);
    lean_bind();
}

// Before a uniform call of the game's (or the port's own, recorded as the game's) on the program in use: true when it is kept from
// the driver (on_uniform records it).
bool lean_uniform(int fn, GLint loc, GLsizei n) {
    if (!on_gl() || g_replaying) return false;
    g_uniform_waits = false;
    Program* p = g_cur_prog;
    if (!lean_defers(p)) {
        lean_real(p);
        return false;
    }
    if (n <= 0 || loc < 0) return true;  // (nothing to set; the driver has another program in use: never sent to that one)
    g_uniform_waits = true;
    g_lean_now.kept++;
    if (loc == p->corr_loc || loc == p->fade_loc || loc == p->hide_loc || loc == p->low_loc || loc == p->low2_loc || loc == p->keep_loc) {
        return true;  // (the port's own: the game's default never reaches the program)
    }
    GLint base = loc;
    GLsizei top = n;
    bool array = false;
    const auto l = static_cast<size_t>(loc);
    if (l < p->array_of.size() && p->array_of[l].second > 0) {
        array = true;
        base = p->array_of[l].first;
        top = std::min<GLsizei>(loc - base + n, p->array_of[l].second);
    }
    for (Program::Waiting& w : p->waiting) {
        if (w.loc != base) continue;
        if (w.fn == fn && (array || w.n <= top)) {
            w.n = std::max(w.n, top);
            return true;
        }
        lean_flush(*p);  // (another kind, or fewer than wait: those first)
        break;
    }
    p->waiting.push_back({base, fn, top});
    return true;
}

// A draw of the game's own program after all, though it looked like one at once: his posed palette with it.
void lean_unmade(Program* p, GLsizei posed) {
    lean_real(p);
    if (g_pose_waits) {
        g_pose_waits = false;
        if (posed > 0 && p != nullptr && g_posed_bones != nullptr) call_uniform(p->name, kM4, p->bones_loc, posed, GL_FALSE, g_posed_bones);
    }
}

// The programs the replay's own draws use (after mark_shared_passes).
void lean_mark() {
    Program* p = program_for(g_start.program, false);
    for (const Cmd& c : g_cmds) {
        if (c.op == kUseProgram) p = program_for(static_cast<GLuint>(c.a[0]), false);
        else if ((c.op == kDrawArrays || c.op == kDrawElements) && (c.flags & (kFlagSkip | kFlagMv)) == 0 && p != nullptr) p->replay_frame = g_frame;
    }
}

// The replay's commands with what each needs sent just before it. The driver starts as apply_state(g_start, true) leaves it.
constexpr int kLeanOps = kMvUnfold + 1;
struct LeanReplay {
    const Cmd* slot[kLeanOps] = {};     // plain state with one value: the last command not sent yet
    const Cmd* cap[16] = {};            // glEnable / glDisable by capability
    GLenum cap_name[16] = {};
    int caps = 0;
    GLenum unit = GL_TEXTURE0, unit_sent = GL_TEXTURE0;
    const Cmd* tex[3][kUnits] = {};     // 2D, cube, 3D
    std::uint32_t tex_new = 0;          // units with one waiting
    const Cmd *array = nullptr, *array_sent = nullptr, *element = nullptr;  // (null: the frame's start)
    struct Attrib {
        const Cmd *ptr = nullptr, *buffer = nullptr, *on = nullptr;
    } attrib[kAttribs];
    std::uint32_t attrib_new = 0;
    bool real = true;                   // the program in use is one the replay draws with (or not the layer's)
    bool bound = true;                  // ... and the driver has it
    GLuint program = 0;
    long sent = 0;

    void send(const Cmd& c) {
        replay_one(c);
        sent++;
    }
    void set_unit(GLenum u) {
        if (u == unit_sent) return;
        glActiveTexture(u);
        unit_sent = u;
        sent++;
    }
    void set_array(const Cmd* b) {
        if (b == array_sent) return;
        if (b != nullptr) replay_one(*b);
        else glBindBuffer(GL_ARRAY_BUFFER, resolve_buffer(g_start.array_buffer, 0));
        array_sent = b;
        sent++;
    }
    void flush() {
        for (const Cmd*& c : slot) {
            if (c != nullptr) send(*c);
            c = nullptr;
        }
        for (int i = 0; i < caps; i++) {
            send(*cap[i]);
        }
        caps = 0;
        for (std::uint32_t m = tex_new; m != 0; m &= m - 1) {
            const int u = __builtin_ctz(m);
            set_unit(GL_TEXTURE0 + static_cast<GLenum>(u));
            for (auto& t : tex) {
                if (t[u] != nullptr) send(*t[u]);
                t[u] = nullptr;
            }
        }
        tex_new = 0;
        set_unit(unit);
        for (std::uint32_t m = attrib_new; m != 0; m &= m - 1) {
            Attrib& a = attrib[__builtin_ctz(m)];
            if (a.ptr != nullptr) {
                set_array(a.buffer);
                send(*a.ptr);
            }
            if (a.on != nullptr) send(*a.on);
            a = Attrib{};
        }
        attrib_new = 0;
        set_array(array);
        if (element != nullptr) send(*element);
        element = nullptr;
    }
    void run() {
        program = g_start.program;
        real = g_replay_prog == nullptr || g_replay_prog->replay_frame == g_frame;
        unit = unit_sent = g_start.active_unit;
        for (const Cmd& c : g_cmds) step(c);
        flush();
        if (!bound) glUseProgram(program);
        bound = true;
    }
    void step(const Cmd& c) {
        const auto e = [&](int i) { return static_cast<GLenum>(c.a[i]); };
        switch (c.op) {
            case kUseProgram:
                program = static_cast<GLuint>(c.a[0]);
                g_replay_prog = program_for(program, false);
                real = g_replay_prog == nullptr || g_replay_prog->replay_frame == g_frame;
                if (real) {
                    glUseProgram(program);
                    sent++;
                }
                bound = real;
                return;
            case kUniform:
                if (real) send(c);
                return;
            case kActiveTexture: unit = e(0); return;
            case kBindTexture: {
                const int u = static_cast<int>(unit - GL_TEXTURE0);
                const int t = e(0) == GL_TEXTURE_2D ? 0 : e(0) == GL_TEXTURE_CUBE_MAP ? 1 : e(0) == kTexture3D ? 2 : -1;
                if (u < 0 || u >= kUnits || t < 0) {
                    set_unit(unit);
                    send(c);
                    return;
                }
                tex[t][u] = &c;
                tex_new |= 1u << u;
                return;
            }
            case kBindBuffer:
                if (e(0) == GL_ARRAY_BUFFER) array = &c;
                else if (e(0) == GL_ELEMENT_ARRAY_BUFFER) element = &c;
                else send(c);
                return;
            case kAttribPointer:
            case kEnableAttrib:
            case kDisableAttrib: {
                const std::uint64_t i = c.a[0];
                if (i >= static_cast<std::uint64_t>(kAttribs)) {
                    if (c.op == kAttribPointer) set_array(array);
                    send(c);
                    return;
                }
                Attrib& a = attrib[i];
                if (c.op == kAttribPointer) {
                    a.ptr = &c;
                    a.buffer = array;
                } else {
                    a.on = &c;
                }
                attrib_new |= 1u << i;
                return;
            }
            case kEnable:
            case kDisable: {
                if (e(0) == GL_SCISSOR_TEST) {  // (the eyes' areas switch it too, in their order: set_clip)
                    send(c);
                    return;
                }
                int k = 0;
                while (k < caps && cap_name[k] != e(0)) k++;
                if (k == static_cast<int>(std::size(cap))) {
                    send(c);
                    return;
                }
                if (k == caps) cap_name[caps++] = e(0);
                cap[k] = &c;
                return;
            }
            case kBlendColor: case kBlendEquationSep: case kBlendFuncSep: case kClearColor: case kClearDepth: case kClearStencil:
            case kColorMask: case kCullFace: case kDepthFunc: case kDepthMask: case kDepthRange: case kFrontFace: case kLineWidth:
            case kPolygonOffset: case kSampleCoverage:
                slot[c.op] = &c;
                return;
            case kScissor: case kViewport: case kStencilFuncSep: case kStencilMaskSep: case kStencilOpSep: case kPixelStore:
            case kVertexAttrib4:
                send(c);
                return;
            case kClear: case kDrawArrays: case kDrawElements:
                if ((c.flags & (kFlagSkip | kFlagMv)) != 0) return;
                break;
            default: break;
        }
        flush();  // (it uses the state: a draw, a clear, a copy, a framebuffer, a texture's parameters ...)
        send(c);
    }
};

void mv_copied(GLuint tex) {
    if (g_mv.phase == 0 && g_mv.holds && g_state.read_fb == g_mv_game) mv_begin();  // (read from the layers it is in)
    if (g_mv.phase == 0 && g_mv.holds && tex != 0 && (tex == g_mv.shape.col.name || tex == g_mv.shape.dep.name)) {
        g_mv.holds = false;
    }
    if (g_mv.phase == 1 || g_mv.phase == 2) {
        if (g_state.read_fb == g_mv_game) g_mv.read = true;
        const bool own = tex != 0 && ((g_mv.shape.col.kind == GL_TEXTURE && tex == g_mv.shape.col.name) ||
                                      (g_mv.shape.dep.kind == GL_TEXTURE && tex == g_mv.shape.dep.name));
        if (own) mv_stop("a copy into its own picture");
    }
    if (tex != 0 && mv_fb_per_eye(g_state.read_fb)) g_mv.eye_tex.insert(tex);
}

void mv_blit() {
    if (g_mv.phase == 0 && g_mv.holds && (g_state.read_fb == g_mv_game || g_state.draw_fb == g_mv_game)) mv_begin();
    if (g_state.draw_fb != g_mv_game) mv_elsewhere();
    if ((g_mv.phase == 1 || g_mv.phase == 2) && g_state.read_fb == g_mv_game) g_mv.read = true;
    if (g_mv.phase == 1 && g_state.draw_fb == g_mv_game) mv_split("a blit into it");
    if (mv_fb_per_eye(g_state.read_fb)) mv_mark_fb(g_state.draw_fb);
}

void mv_attaching(GLenum target) {
    const GLuint game = target == GL_READ_FRAMEBUFFER ? g_state.read_fb : g_state.draw_fb;
    if (game == 0 || game != g_mv_game || !g_recording) return;
    if (g_mv.phase == 0 && g_mv.holds) mv_begin();  // (its picture handed back first: mv_stop)
    if (g_mv.phase == 0) {
        mv_not_begun("its attachments changed before it was cleared");
        return;
    }
    mv_stop("the game changed what it draws into");
}

// The game's word that S's picture is no longer needed: not while it is in the layers (the replay reads layer 1 later).
bool mv_invalidating(GLenum target) {
    const GLuint game = target == GL_READ_FRAMEBUFFER ? g_state.read_fb : g_state.draw_fb;
    return game != 0 && game == g_mv_game && (g_mv.phase == 1 || g_mv.phase == 2);
}

// ---- the replay's

void mv_replay_start() {
    g_mv.rphase = 0;
    g_mv_replay = false;
    g_mv.rdraw = g_start.draw_fb;
    g_mv.rread = g_start.read_fb;
}

void mv_replay_bound(GLenum target, GLuint game) {
    if (target != GL_READ_FRAMEBUFFER) g_mv.rdraw = game;
    if (target != GL_DRAW_FRAMEBUFFER) g_mv.rread = game;
}

void mv_replay_cmd(const Cmd& c) {
    if (g_mv_game == 0) return;
    if (c.op == kMvStart) {
        mv_set_rphase(1);
    } else if (c.op == kMvStop) {
        mv_set_rphase(3);
    } else if (c.op == kMvUnfold && g_mv.rphase == 1) {
        mv_unfold(1, c.a[0] != 0);
    }
}

// The replay's GL errors of a frame begun at once: three such frames in a row, and this way is not used again this run
// (the next one, or 0.6.8's two passes).
void mv_replayed(int errors) {
    if (g_mv_game == 0 || !g_mv.started) return;
    g_mv.bad_replays = errors > 0 ? g_mv.bad_replays + 1 : 0;
    if (g_mv.bad_replays < 3 || g_mv.way < 0) return;
    g_mv.bad_replays = 0;
    g_mv.probed[g_mv.way] = -1;
    std::snprintf(g_mv.probe_why[g_mv.way], sizeof g_mv.probe_why[g_mv.way], "its replays made GL errors in three frames "
                  "in a row");
    g_mv.key = MvKey{};  // (made again, another way, at the next frame's start)
    LOGW("gl: multiview: %s: the replay made GL errors in three frames in a row: this way is not used again this run",
         kMvWayName[g_mv.way]);
}

// ---- the frame's end

void mv_live_end() {
    // (the frame ends in S: each eye's picture into its own textures, the left one's now, the right one's at the replay's end)
    if ((g_mv.phase == 1 || g_mv.phase == 2) && g_state.draw_fb == g_mv_game && g_mv.unfold_mask != 0) {
        mv_unfold(0, true);
        rec2(kMvUnfold, 1);
    }
    g_mv_live = false;  // (the replay starts from S's own name; its kMvStart maps it)
}

// A program's twin made (between frames): false and why where it cannot be.
bool mv_make_twin(Program& p) {
    p.twin_wanted = false;
    p.twin_checked = false;
    const auto refuse = [&](const std::string& why) {
        p.twin_state = -1;
        p.twin_why = why.size() > 150 ? why.substr(0, 150) : why;
        {
            std::lock_guard<std::mutex> lock(g_mv_status_mutex);
            g_mv.twins_failed++;
        }
        TVR_LOG_LIMITED(40, kInfo, "gl: multiview: program %u has no twin (its draws in the scene: two passes): %s", p.name,
                        p.twin_why.c_str());
        return false;
    };
    if (!p.linked) return refuse("not linked");
    std::string vs_text, fs_text;
    {
        std::lock_guard<std::mutex> lock(g_programs_mutex);  // (linked on a loading thread: kept there, mv_keep_texts)
        vs_text = p.mv_vs;
        fs_text = p.mv_fs;
    }
    if (vs_text.empty() || fs_text.empty()) {
        if (++p.twin_tries < 30) return false;  // (its link still going on elsewhere: asked again by its next draw)
        return refuse("its shaders' texts were not kept");
    }
    if (p.center_loc >= 0) return refuse("its screen centre is each eye's own (the god rays)");
    if (p.post_kind != kPostNone) return refuse("a screen effect the layer quiets");
    if (p.corr_loc < 0) return refuse("no eye matrix");
    TwinText vs = multiview_twin(vs_text, true), fs = multiview_twin(fs_text, false);
    if (vs.text.empty()) return refuse("its vertex shader: " + vs.why);
    if (fs.text.empty()) return refuse("its fragment shader: " + fs.why);
    const double t0 = now_seconds();
    // 1.0.1 (gl/twin_look.h): its cut-outs and fade by the dot's samples, its reflections from each eye's own place (both do
    // nothing until told: vr_smooth and vr_eye_off are 0)
    bool cut = false, eyes = false;
    p.twin_could_cut = false;
    if (!p.twin_no_look) {
        if (std::string s = gl_has_extension("GL_OES_sample_variables") && g_mv.cuts_proof[0] != -2 && g_mv.cuts_proof[1] != -2
                                    ? smooth_cut_twin(fs.text) : std::string();
            !s.empty()) {
            p.twin_could_cut = true;
            cut = g_mv.cuts_want.load();
            if (cut) fs.text = std::move(s);
        }
        if (std::string s = eye_place_twin(vs.text); !s.empty()) {
            vs.text = std::move(s);
            eyes = true;
        }
    }
    // 0.6.11 (kMvPacked): the fragment twin also carries its depth as a colour (location 1: drawn only where the packed
    // way's second colour is, nowhere else); where it cannot be made so, the twin as before (its draws that write depth then
    // go in two passes in the packed way)
    const std::string fs_packed = twin_pack_depth(fs.text);
    std::string failed, packed_failed;
    GLuint t = 0;
    for (int pass = fs_packed.empty() ? 1 : 0; pass < 2 && t == 0; pass++) {
        p.twin_packs = pass == 0;
        failed.clear();
        // 1.0.1 (perf76, option program_cache): kept by an earlier run: no shader compiled (else made as before, and kept)
        const double made_at = now_seconds();
        const PcKey key = pc_twin_key(p.name, vs.text.c_str(), pass == 0 ? fs_packed.c_str() : fs.text.c_str());
        t = pc_twin_load(key);
        if (t != 0) break;
        bool fs_fault = false;
        GLuint sh[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
        const char* const src[2] = {vs.text.c_str(), pass == 0 ? fs_packed.c_str() : fs.text.c_str()};
        for (int i = 0; i < 2 && failed.empty(); i++) {
            glShaderSource(sh[i], 1, &src[i], nullptr);
            glCompileShader(sh[i]);
            GLint done = 0;
            glGetShaderiv(sh[i], GL_COMPILE_STATUS, &done);
            if (done == 0) {
                char log[160] = "";
                glGetShaderInfoLog(sh[i], sizeof log, nullptr, log);
                failed = std::string(i == 0 ? "its vertex twin" : "its fragment twin") + " does not compile: " + log;
                fs_fault = i == 1;
            }
        }
        t = failed.empty() ? glCreateProgram() : 0;
        if (t != 0) {
            glAttachShader(t, sh[0]);
            glAttachShader(t, sh[1]);
            // its attributes where the game's are (the game's vertex arrays serve both)
            GLint attribs = 0;
            glGetProgramiv(p.name, GL_ACTIVE_ATTRIBUTES, &attribs);
            for (GLint i = 0; i < attribs; i++) {
                char buf[64];
                GLsizei len = 0;
                GLint size = 0;
                GLenum type = 0;
                glGetActiveAttrib(p.name, static_cast<GLuint>(i), sizeof buf, &len, &size, &type, buf);
                const GLint at = glGetAttribLocation(p.name, buf);
                if (at >= 0) glBindAttribLocation(t, static_cast<GLuint>(at), buf);
            }
            if (key.name != 0) glProgramParameteri(t, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
            glLinkProgram(t);
            pc_save(t, key, 1, made_at);
            GLint linked = 0;
            glGetProgramiv(t, GL_LINK_STATUS, &linked);
            if (linked == 0) {
                char log[160] = "";
                glGetProgramInfoLog(t, sizeof log, nullptr, log);
                failed = std::string("its twin does not link: ") + log;
                fs_fault = true;  // (which of them: not said; tried again without the digits)
                glDeleteProgram(t);
                t = 0;
            }
        }
        for (const GLuint s : sh) {
            if (s != 0) glDeleteShader(s);
        }
        if (t == 0 && pass == 0) {
            packed_failed = failed;
            if (!fs_fault) break;  // (its vertex twin: no other way)
        }
    }
    if (t == 0 && (cut || eyes)) {  // 1.0.1: made as in 1.0.0 then
        TVR_LOG_LIMITED(12, kWarn, "gl: 1.0.1 program %u's twin with smooth cuts / each eye's own reflections was not made (%s): "
                        "made without", p.name, failed.substr(0, 150).c_str());
        p.twin_no_look = true;
        return mv_make_twin(p);
    }
    if (t == 0) return refuse(failed.empty() ? "its twin was not made" : failed);
    if (!packed_failed.empty()) {
        TVR_LOG_LIMITED(12, kInfo, "gl: multiview: program %u's twin cannot carry its depth as a colour (%s): made as before",
                        p.name, packed_failed.substr(0, 150).c_str());
    }
    // its uniforms by the game's locations (an array's: in a row in both, set whole)
    std::vector<GLint> map;
    GLint count = 0;
    glGetProgramiv(p.name, GL_ACTIVE_UNIFORMS, &count);
    std::string bad;
    for (GLint i = 0; i < count && bad.empty(); i++) {
        char buf[128];
        GLsizei len = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(p.name, static_cast<GLuint>(i), sizeof buf, &len, &size, &type, buf);
        std::string n(buf, static_cast<size_t>(std::max(len, 0)));
        if (const size_t br = n.find('['); br != std::string::npos) n.resize(br);
        if (n == "vr_eye_corr" || n == "vr_cut" || n == "vr_low" || n == "vr_low2" || n == "vr_hide") continue;
        const std::string tn = n == "texture" && (vs.renamed_texture || fs.renamed_texture) ? "vr_texture" : n;
        for (GLint k = 0; k < std::max(size, 1); k++) {
            const std::string gname = size > 1 ? n + "[" + std::to_string(k) + "]" : n;
            const std::string tname = size > 1 ? tn + "[" + std::to_string(k) + "]" : tn;
            const GLint gl = glGetUniformLocation(p.name, gname.c_str());
            if (gl < 0) continue;
            const GLint tl = glGetUniformLocation(t, tname.c_str());
            if (map.size() <= static_cast<size_t>(gl)) map.resize(static_cast<size_t>(gl) + 1, -1);
            map[static_cast<size_t>(gl)] = tl;
            // (the game's array in a row, kept whole at its first: the twin's must be in a row too)
            const auto g = static_cast<size_t>(gl);
            if (k > 0 && g < p.array_of.size() && p.array_of[g].second > 0) {
                const GLint first = map[static_cast<size_t>(p.array_of[g].first)];
                if ((first < 0) != (tl < 0) || (first >= 0 && tl != first + k)) bad = n;
            }
        }
    }
    if (!bad.empty()) {
        glDeleteProgram(t);
        return refuse("its array " + bad + " is not in a row in its twin");
    }
    const GLint corr = glGetUniformLocation(t, "vr_eye_corr_mv");
    if (corr < 0 || glGetUniformLocation(t, "vr_eye_corr_mv[1]") != corr + 1) {
        glDeleteProgram(t);
        return refuse("its twin's eye matrices not found");
    }
    p.twin = t;
    p.twin_loc = std::move(map);
    p.twin_synced.assign(p.twin_loc.size(), 0);
    for (size_t l = 0; l < p.uniforms.size() && l < p.array_of.size(); l++) {  // (its arrays whole, the first time)
        if (p.array_of[l].second > 0 && p.uniforms[l].count > 0) p.uniforms[l].top = p.array_of[l].second;
    }
    p.twin_corr = corr;
    p.twin_fade = glGetUniformLocation(t, "vr_cut");
    p.twin_low = glGetUniformLocation(t, "vr_low");
    p.twin_low2 = glGetUniformLocation(t, "vr_low2");
    p.twin_hide = glGetUniformLocation(t, "vr_hide");
    p.twin_corr_key = p.twin_fade_key = p.twin_low_key = p.twin_hide_key = -3;
    p.twin_smooth = cut ? glGetUniformLocation(t, "vr_smooth") : -1;  // 1.0.1
    p.twin_eye_off = eyes ? glGetUniformLocation(t, "vr_eye_off") : -1;
    p.twin_smooth_cut = cut ? glGetUniformLocation(t, "vr_smooth_cut") : -1;
    p.twin_smooth_now = 0;
    p.twin_eye_key = -3;
    p.twin_cuts = cut;
    p.twin_state = 1;
    {
        std::lock_guard<std::mutex> lock(g_mv_status_mutex);
        g_mv.twins_cut += p.twin_smooth >= 0 || p.twin_smooth_cut >= 0 ? 1 : 0;
        g_mv.twins_eye += p.twin_eye_off >= 0 ? 1 : 0;
        g_mv.twins++;
    }
    TVR_LOG_LIMITED(12, kInfo, "gl: multiview: program %u's twin made (%.1f ms): its draws in the scene both eyes at once",
                    p.name, (now_seconds() - t0) * 1000.0);
    return true;
}

void mv_frame_end(bool counted) {
    if (counted) {
        std::lock_guard<std::mutex> lock(g_mv_status_mutex);
        if (g_mv_game != 0 && g_mv.started) {
            (g_mv.split ? g_mv.frames_split : g_mv.frames_one)++;
        } else {
            g_mv.frames_two++;
        }
        g_mv.draws_one += g_mv.frame_one;
        g_mv.draws_two += g_mv.frame_two;
    }
    // (what the layers hold: S as this frame left it, where the frame's S was in them to its end; not touched: as before)
    if (g_mv_game == 0 || g_mv.phase == 3 || g_mv.own_written || !g_mv.made) g_mv.holds = false;
    else if (g_mv.phase == 1 || g_mv.phase == 2) g_mv.holds = true;
    if (g_mv_game != 0) {
        // (the bindings back on the game's own names: the layers are the frame's alone)
        GLint draw = 0, read = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
        const auto mine = [](GLint f) {
            const auto u = static_cast<GLuint>(f);
            return u != 0 && (u == g_mv.m || u == g_mv.dd[0] || u == g_mv.dd[1] || u == g_mv.dr[0] || u == g_mv.dr[1] ||
                              u == g_mv.unfold);
        };
        if (mine(draw)) glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_mv_game);
        if (mine(read)) glBindFramebuffer(GL_READ_FRAMEBUFFER, g_mv_game);
    }
    g_mv_game = 0;
    g_mv_live = g_mv_replay = false;
    g_mv.phase = g_mv.rphase = 0;
    if (!g_mv.made && g_mv.refused && (g_mv.col != 0 || g_mv.m != 0)) mv_free_layers();  // (mv_stop: refused from now)
    // the twins wanted this frame, made between frames (a few at a time: a long first scene has them all in a moment)
    if (!g_mv.wanted.empty()) {
        const double t0 = now_seconds();
        size_t done = 0;
        for (; done < g_mv.wanted.size(); done++) {
            if (done > 0 && now_seconds() - t0 > 0.004) break;
            Program* p = program_for(g_mv.wanted[done], false);
            if (p != nullptr && p->twin_state == 0) mv_make_twin(*p);
        }
        g_mv.wanted.erase(g_mv.wanted.begin(), g_mv.wanted.begin() + static_cast<long>(done));
    } else if (g_mode != Mode::kStereo && g_mv.want.load() && g_mv.offered > 0 && !g_plain_way &&
               !(g_mv.refused && g_mv.key.fb != 0)) {
        // (menus and loading: the twins of the camera's programs made ahead, a few milliseconds a frame, so that the 3D
        // begins with them)
        const double t0 = now_seconds();
        size_t most = 0;
        {
            std::lock_guard<std::mutex> lock(g_programs_mutex);
            most = g_programs.size();
        }
        while (g_mv.ahead < most && now_seconds() - t0 < 0.003) {
            Program* p = program_for(static_cast<GLuint>(g_mv.ahead++), false);
            if (p != nullptr && p->linked && p->twin_state == 0 && !p->ui && p->corr_loc >= 0 && !p->proj_locs.empty() &&
                p->center_loc < 0 && p->post_kind == kPostNone) {
                mv_make_twin(*p);
            }
        }
    }
}

// ---- the programs' texts and twins

void mv_keep_texts(GLuint program) {
    if (!mv_offered()) return;
    Program* p = program_for(program, false);
    if (p == nullptr || !p->linked) return;
    GLuint shaders[4] = {};
    GLsizei n = 0;
    std::string vs, fs;
    glGetAttachedShaders(program, 4, &n, shaders);
    for (GLsizei i = 0; i < n && i < 4; i++) {
        GLint type = 0, len = 0;
        glGetShaderiv(shaders[i], GL_SHADER_TYPE, &type);
        glGetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &len);
        if (len <= 1) continue;
        std::string s(static_cast<size_t>(len), '\0');
        GLsizei got = 0;
        glGetShaderSource(shaders[i], len, &got, s.data());
        s.resize(static_cast<size_t>(std::max(got, 0)));
        if (type == GL_VERTEX_SHADER) vs = std::move(s);
        else if (type == GL_FRAGMENT_SHADER) fs = std::move(s);
    }
    std::lock_guard<std::mutex> lock(g_programs_mutex);
    p->mv_vs = std::move(vs);
    p->mv_fs = std::move(fs);
    g_mv.ahead = std::min(g_mv.ahead, static_cast<size_t>(program));
}

// (its texts kept: made again when it is drawn with next)
void mv_drop_twin(Program& p) {
    if (p.twin != 0 && on_gl()) glDeleteProgram(p.twin);
    if (p.twin_state == 1) {
        std::lock_guard<std::mutex> lock(g_mv_status_mutex);
        g_mv.twins_cut -= p.twin_smooth >= 0 || p.twin_smooth_cut >= 0 ? 1 : 0;
        g_mv.twins_eye -= p.twin_eye_off >= 0 ? 1 : 0;
        g_mv.twins--;
    }
    p.twin = 0;
    p.twin_state = 0;
    p.twin_why.clear();
    p.twin_loc.clear();
    p.twin_synced.clear();
    p.twin_corr = p.twin_fade = p.twin_low = p.twin_low2 = p.twin_hide = -1;
    p.twin_corr_key = p.twin_fade_key = p.twin_low_key = p.twin_hide_key = -3;
    p.twin_smooth = p.twin_smooth_cut = p.twin_eye_off = -1;  // 1.0.1 (gl/twin_look.h; the review: another text may have them)
    p.twin_smooth_now = 0;
    p.twin_eye_key = -3;
    p.twin_checked = false;
    p.twin_wanted = false;
    p.twin_packs = false;
    p.twin_cuts = p.twin_could_cut = false;
}

void mv_forget_twin(Program& p) {
    mv_drop_twin(p);
    p.twin_no_look = false;
    p.twin_tries = 0;
    p.mv_samplers.clear();
    p.mv_vs.clear();
    p.mv_fs.clear();
}

void mv_new_context() {
    g_mv.col = g_mv.dep = g_mv.m = g_mv.unfold = 0;  // (gone with the old context)
    g_mv.dd[0] = g_mv.dd[1] = g_mv.dr[0] = g_mv.dr[1] = 0;
    g_mv.made = g_mv.refused = g_mv.holds = false;
    g_mv.way = -1;
    g_mv.key = MvKey{};
    g_mv.packed = g_mv.decode = g_mv.decode_vao = g_mv.probe_zprog = 0;  // (0.6.11)
    g_mv.zfb[0] = g_mv.zfb[1] = 0;
    g_mv.zdirty[0] = g_mv.zdirty[1] = false;
    g_mv.probe_prog = g_mv.mark_prog = g_mv.mark_vao = 0;  // (0.6.10)
    g_mv.cuts_proof[0] = g_mv.cuts_proof[1] = 0;  // (1.0.1)
    g_mv.cuts_on = false;
    g_prog_off = false;  // 1.0.1 (perf87)
    g_twin_bound = 0;
    g_mask1 = -1;
    std::fill(std::begin(g_mv.mark_query), std::end(g_mv.mark_query), 0u);
    g_mv.mark_eyes = 0;
    g_mv.mark_frame = -1;
    g_mv.mark_now = false;
    // (0.6.10 rev67: the new context's layers are checked afresh: "cannot be checked" was the old context's, said again)
    g_mv.mark_unknown = g_mv.mark_unknown_told = false;
    g_mv.starved = 0;
    g_mv_game = 0;
    g_mv_live = g_mv_replay = false;
    g_mv.phase = g_mv.rphase = 0;
    g_mv.wanted.clear();
    g_mv.ahead = 0;
    g_mv.bad_replays = 0;
    std::lock_guard<std::mutex> lock(g_programs_mutex);
    for (const auto& p : g_programs) {
        if (!p) continue;
        p->twin = 0;
        p->twin_state = 0;
        p->twin_wanted = false;
        p->twin_loc.clear();
        p->twin_synced.clear();
        p->twin_packs = false;
        p->waiting.clear();
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// The API

bool install(const LoadedLib& runtime) {
    p_program_uniform_m4 = reinterpret_cast<PFNGLPROGRAMUNIFORMMATRIX4FVPROC>(eglGetProcAddress("glProgramUniformMatrix4fv"));
    r_fbtex3d = reinterpret_cast<PFN_FbTex3D>(eglGetProcAddress("glFramebufferTexture3DOES"));
    int patched = 0, missing = 0;
    for (const Hook& h : kHooks) {
        void* original = nullptr;
        const int n = patch_import(runtime, h.name, h.fn, &original);
        if (n > 0) {
            patched++;
        } else {
            missing++;
            LOGW("gl: the runtime does not import %s", h.name);
        }
    }
    g_cmds.reserve(1 << 15);
    LOGI("gl: %d imports taken (%d not imported)", patched, missing);
    return patched > 40;
}

void set_game_size(int width, int height) {
    g_game_w = std::max(64, width);
    g_game_h = std::max(64, height);
}
int game_width() { return g_game_w; }
int game_height() { return g_game_h; }
// 0.6.7 (res42): after a change between frames, the eyes' targets made again at once holding their last pictures
// (remake_targets_keeping), and the game's GL state as it was (the frame's begin_frame finds them made).
bool targets_follow() {
    if (g_fbo[0] == 0) return true;  // (none yet: the first frame makes them)
    if (!remake_targets_keeping()) return false;
    for (int t = 0; t <= kFlatTarget; t++) {  // (foveation looked at again on the new ones)
        g_fov.tex_done.erase(g_tex[t]);
        g_fov.tex_refused.erase(g_tex[t]);
        g_fov.fb_done.erase(g_fbo[t]);
    }
    g_screen_scaled = g_mode == Mode::kStereo && reshaped();
    g_virtual0 = g_fbo[g_mode == Mode::kStereo || !reshaped() ? static_cast<int>(kLeft) : kFlatTarget];
    g_draw_scaled = fb_scaled(g_state.draw_fb);
    g_draw_sun = sun_times(g_state.draw_fb);
    apply_state(g_state, false);
    return true;
}

bool set_scene_size(int width, int height) {
    if (width < 64 || height < 64) width = height = 0;
    const bool change = g_scene_w != width || g_scene_h != height;
    // 0.6.7 (res42): between frames, on the game's GL thread, in the context the targets were made in
    const bool between = on_gl() && g_synced && g_context != EGL_NO_CONTEXT && eglGetCurrentContext() == g_context &&
                         !g_in_frame && !g_recording && !g_replaying;
    if (g_scene_w != 0 && change && (!g_scaled_tex.empty() || !g_scaled_rb.empty())) {
        // 0.6.7 (the Resolution changed in the headset): the surfaces made at the scene's size made again at the new one,
        // between frames on the game's GL thread only (0.6.6 kept the first size for the whole run)
        if (!between) return false;
        // 0.6.9 (scene_msaa): 0.6.8's way while the surfaces are made again; on the chip again at the next frame's start
        chip_revert("the Resolution changed: on the chip again at the new size");
        const int was_w = g_scene_w, was_h = g_scene_h;
        g_scene_w = width;
        g_scene_h = height;
        if (rescale_scene_surfaces() && targets_follow()) return true;
        g_scene_w = was_w;  // (no memory for it: back to the size that was, made again at it)
        g_scene_h = was_h;
        rescale_scene_surfaces();
        if (g_target_scene_w != g_scene_w || g_target_scene_h != g_scene_h) targets_follow();
        apply_state(g_state, false);  // (the game's GL state as it was, whatever the tries left)
        return false;
    }
    g_scene_w = width;
    g_scene_h = height;
    if (on_gl() && g_synced && reshaped()) scale_made_surfaces();
    if (change && between) targets_follow();  // (0.6.7: a change before the game made any surface of the scene's)
    return true;
}
int target_width(Target t) { return t != kHud && g_mode == Mode::kStereo ? scene_w() : g_game_w; }
int target_height(Target t) { return t != kHud && g_mode == Mode::kStereo ? scene_h() : g_game_h; }

void enter_gl_thread() {
    const EGLContext ctx = eglGetCurrentContext();
    if (ctx == EGL_NO_CONTEXT) {
        return;
    }
    const pid_t tid = gettid();
    if (g_gl_tid.load() != tid) {
        g_gl_tid.store(tid);
        LOGI("gl: the game draws on thread %d", static_cast<int>(tid));
    }
    if (ctx != g_context) {
        if (g_context != EGL_NO_CONTEXT) {
            sun_depth=0; sun_frame=-2; phone_ready=false;
            g_sun = SunMap{};  // 1.0.0 (shad74): the old context's map
            LOGW("gl: a new GL context: the targets are made again");
            g_fbos.clear();
            g_buffers.clear();
            g_tex_size.clear();
            g_tex_of.clear();
            g_aniso_tex.clear();  // 0.6.8 (perf44): the old context's names
            mods_new_context();  // 1.0.1 (item 68)
            g_rb_size.clear();
            g_blank_tex.clear();
            g_scaled_tex.clear();
            g_scaled_rb.clear();
            g_rb_made.clear();
            // 0.6.9 (scene_msaa): the old context's objects; learnt again (the driver's proof stands)
            g_chip.known = g_chip.on = g_chip.color_small = g_chip.due = g_chip.host_changed = false;
            g_chip.read_tex = 0, g_chip.read_ready = false, g_chip.swapped = 0;  // 1.0.1
            g_chip.gone = 0;
            g_chip.depth_ms_was = -1;
            g_chip.fov_on = false;
            g_chip.fov_told = -1;
            mv_new_context();  // 0.6.9 (multiview R2): the old context's layers and twins are gone with it
            std::fill(std::begin(g_fbo), std::end(g_fbo), 0u);
            for (DepthCopy& d : g_depth_of) d = DepthCopy{};
            g_copy_pool.clear();
            skin::reset();
            roster_new_context();  // 1.0.1 (item 62)
        wings_new_context();   // 1.0.1 (item 67)
        cape_new_context();    // 1.0.1 (item 104)
            // 0.6.9 (selfie_live): the old context's picture; made again (and tried again) in this one
            g_sl.fbo = g_sl.color = g_sl.depth = 0;
            g_sl.made_w = g_sl.made_h = 0;
            g_sl.failed = g_sl.pic.failed = false;
            g_sl.error_frames = 0;
            g_sl.n = 0;
            g_context_changed = true;
        }
        g_context = ctx;
        g_virtual0 = 0;
        g_screen_scaled = g_draw_scaled = false;
        g_draw_sun = 1;
        g_synced = false;
    }
    if (!g_synced) {
        g_synced = true;
        sync_from_gl();
        g_cur_prog = program_for(g_state.program, false);
        update_target_kind();
    }
}

// 1.0.1 (item 62)
void set_character(int body, int extra) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    g_ro.want[kRoBody] = body, g_ro.want[kRoExtra] = extra;
    for (const int k : {kRoBody, kRoExtra}) {
        if (g_ro.given[k] && g_ro.given[k]->id != g_ro.want[k]) g_ro.given[k].reset();
    }
}
void give_character(std::shared_ptr<const CharacterFiles> files, bool extra) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    const int k = extra ? kRoExtra : kRoBody;
    if (files && files->id == g_ro.want[k]) g_ro.given[k] = std::move(files);
}
void set_character_face(int id) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    g_ro.want[kRoFace] = id;
    if (g_ro.given[kRoFace] && g_ro.given[kRoFace]->id != id) g_ro.given[kRoFace].reset();
}
void give_character_face(std::shared_ptr<const CharacterFiles> files) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    if (files && files->id == g_ro.want[kRoFace]) g_ro.given[kRoFace] = std::move(files);
}
void set_character_bare(bool off) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    g_ro.want_bare = off;
}
void set_character_menu(bool on, const float* player) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    g_ro.menu = on, g_ro.player_known = player != nullptr;
    if (player != nullptr) std::memcpy(g_ro.player, player, sizeof g_ro.player);
}
void set_extra_place(const float* world) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    g_ro.extra_shown = world != nullptr;
    if (world != nullptr) std::memcpy(g_ro.extra_pose, world, sizeof g_ro.extra_pose);
}
void set_after_images(int most, float strong) {
    std::lock_guard<std::mutex> lock(g_ro.mutex);
    g_ro.after_most = most, g_ro.after_strong = strong, g_ro.after_asked = now_seconds();
}
CharacterStatus character_status() { return g_ro.status; }
own_view::Sum take_own_view() {
    std::lock_guard<std::mutex> lock(g_ov.mutex);
    return std::exchange(g_ov.sum, own_view::Sum{});
}

bool context_changed() {
    const bool c = g_context_changed;
    g_context_changed = false;
    return c;
}

// 1.0.1 (item 72): the hour asked for since the last frame, given to every program that has tones (the game tells a program only
// when a value of its own changes): what the game gave it, mapped; off: the game's own back, to the bit. Before the frame's
// recording, so both eyes and the twins (which send what the records hold) have it.
static void day_send(GLuint program, GLint loc, int comps, const float* v) {
    if (p_program_uniform_m4 != nullptr) {
        comps == 3 ? glProgramUniform3fv(program, loc, 1, v) : glProgramUniform4fv(program, loc, 1, v);
        return;
    }
    GLint cur = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    glUseProgram(program);
    comps == 3 ? glUniform3fv(loc, 1, v) : glUniform4fv(loc, 1, v);
    glUseProgram(static_cast<GLuint>(cur));
}

static void day_follow() {
    const bool on = g_day.next_part > 0;
    if (!on && !g_day.on) return;
    bool same = on == g_day.on && std::fabs(g_day.next_part - g_day.part) < 1.0f / 512 && (g_day.next_part == g_day.part || g_day.next_part < 1);
    for (int k = 0; same && k < day::kKinds; k++) {
        for (int i = 0; i < 3; i++) same = same && std::fabs(g_day.next.c[k][i] - g_day.look.c[k][i]) < 1.0f / 512;
    }
    if (same) return;
    g_day.look = g_day.next;
    g_day.part = g_day.next_part;
    int programs = 0, values = 0;
    std::lock_guard<std::mutex> lock(g_programs_mutex);
    for (const auto& p : g_programs) {
        if (!p || !p->linked || p->day.empty()) continue;
        programs++;
        for (Program::DaySlot& s : p->day) {
            const auto l = static_cast<size_t>(s.loc);
            if (l >= p->uniforms.size() || p->uniforms[l].count < 1 || (p->uniforms[l].fn != kU3f && p->uniforms[l].fn != kU4f)) continue;
            UniformRec& r = p->uniforms[l];
            const size_t comps = r.fn == kU3f ? 3 : 4;
            if (r.data.size() < comps) continue;
            if (!s.known) {  // (as the game left it before the hour came on)
                std::memcpy(s.raw, r.data.data(), comps * 4);
                s.known = true;
            }
            float v[4] = {s.raw[0], s.raw[1], s.raw[2], s.raw[3]};
            if (on) day::map(g_day.look, g_day.part, s.kind, s.raw, v);
            std::memcpy(r.data.data(), v, comps * 4);
            r.serial = ++g_uniform_serial;
            day_send(p->name, s.loc, static_cast<int>(comps), v);
            values++;
            if (!on) s.known = false;
        }
    }
    if (on != g_day.on) {
        LOGI("gl: 1.0.1 time of day: %s in %d materials (%d values)", on ? "the hour's light" : "the game's own light again", programs, values);
    }
    g_day.on = on;
}

// 1.0.1 (item 68)
void set_mods(mods::Packs packs) {
    std::lock_guard<std::mutex> lock(g_mods.lock);
    g_mods.packs = std::move(packs);
    g_mods_any = !g_mods.packs.empty() || g_mods.seen != nullptr;
}
void switch_mods(const std::string& off) {
    std::lock_guard<std::mutex> lock(g_mods.lock);
    if (g_mods.packs.switch_off(off)) g_mods_again.store(true, std::memory_order_release);
}
void set_picture_seen(PictureSeen seen) {
    std::lock_guard<std::mutex> lock(g_mods.lock);
    g_mods.seen = seen;
    g_mods_any = !g_mods.packs.empty() || seen != nullptr;
}
ModsStatus mods_status() {
    std::lock_guard<std::mutex> lock(g_mods.lock);
    ModsStatus s;
    for (const mods::Pack& p : g_mods.packs.all()) s.packs++, s.on += p.on;
    for (const auto& [tex, m] : g_mods.tex) {
        s.shown += m.shown != nullptr;
        s.waits += m.stale && m.shown != nullptr && g_mods.packs.find(m.key) != m.shown;
    }
    s.bytes = g_mods.alive;
    s.refused = static_cast<int>(g_mods.bad.size());
    s.full = g_mods.full;
    return s;
}

void set_cape(const cape::Look& look) {
    std::lock_guard<std::mutex> lock(g_cape.mutex);
    g_cape.next = look;
}
CapeStatus cape_status() {
    const CapeStatus s = g_cape.status;
    g_cape.status = CapeStatus{};
    return s;
}
int cape_limbs(float a[][3], float b[][3], float radius[], int max) {
    if (max < kCapeLimbs || !g_cape.live || g_cape.stepped != g_frame || !g_cape.cloth.live) return 0;
    const auto at = [](int row, int col) { return g_cape.cloth.x[static_cast<std::size_t>(row * cape::kCols + col)]; };
    const float sc = g_cape.body.scale;
    for (int i = 0; i < kCapeLimbs; i++) {  // three stripes of it, each in two: above and below where his fists take it
        const int col = 2 + 4 * (i % 3), from = i < 3 ? 1 : 5, to = i < 3 ? 5 : cape::kRows - 1;
        const cape::V p = at(from, col) * sc + g_cape.body.hips, q = at(to, col) * sc + g_cape.body.hips;
        const float wide = cape::len(at((from + to) / 2, col + 2) - at((from + to) / 2, col - 2)) * 0.55f;
        a[i][0] = p.x, a[i][1] = p.y, a[i][2] = p.z, b[i][0] = q.x, b[i][1] = q.y, b[i][2] = q.z;
        radius[i] = std::clamp(wide, 8.0f, 32.0f) * sc;
    }
    return kCapeLimbs;
}

void set_web_wings(const wings::Look& look) {
    std::lock_guard<std::mutex> lock(g_wings.mutex);
    const float waited = g_wings.next.dt;  // (a frame the game drew nothing: its time counts with the next)
    g_wings.next = look;
    g_wings.next.dt = std::min(0.05f, waited + look.dt);
}

void set_night(float rooms, float no_sun, float bright) {
    const float v[3] = {rooms, no_sun, bright};
    for (int i = 0; i < 3; i++) g_night.want[i].store(std::isfinite(v[i]) ? std::clamp(v[i], 0.0f, 1.0f) : 0.0f, std::memory_order_relaxed);
}

void set_web_paint(const webs::Paint& paint) { g_webs.now = paint; }

void set_day(const day::Look& look, float part) {
    g_day.next = look;
    g_day.next_part = std::clamp(std::isfinite(part) ? part : 0.0f, 0.0f, 1.0f);
}

// (Of the materials drawn in the last frames, the one most of them have: a single material's own says nothing.)
bool day_near_tone(float out[3]) {
    if (!g_day.on || !on_gl()) return false;
    struct Seen {
        const float* tone;
        int n;
    } seen[8];
    int kinds = 0, best = -1;
    std::lock_guard<std::mutex> lock(g_programs_mutex);
    for (const auto& p : g_programs) {
        if (!p || !p->linked || p->day.empty() || p->touched_frame < g_frame - 1) continue;
        for (const Program::DaySlot& s : p->day) {
            if (s.kind != day::kNearGain || !s.known) continue;
            int k = 0;
            while (k < kinds && !day::usual(seen[k].tone, s.raw)) k++;
            if (k == kinds) {
                if (kinds == 8) continue;
                seen[kinds++] = {s.raw, 0};
            }
            seen[k].n++;
            if (best < 0 || seen[k].n > seen[best].n) best = k;
        }
    }
    if (best < 0) return false;
    std::copy(seen[best].tone, seen[best].tone + 3, out);
    return true;
}

void begin_frame(Mode mode, const Mat4& corr_left, const Mat4& corr_right) {
    if (!on_gl() || !g_synced) {
        return;
    }
    g_frame++;
    skin::begin_frame(g_frame);
    apply_anisotropy();  // 0.6.8 (perf44): Texture sharpness changed: every mipmapped texture of the game's set again
    apply_lod_bias();    // 1.0.1 (items 49, 50): Texture detail far away changed: the same
    glyph_sync();        // 0.6.9 (item L): Left-handed changed: the Quest Touch prompts' cells swapped at once
    chip_frame_start();  // 0.6.9 (scene_msaa): the scene's anti-aliasing on the chip, or 0.6.8's way (the GL state: below)
    mods_follow();       // 1.0.1 (item 68): a mod switched on or off
    day_follow();        // 1.0.1 (item 72): the hour's light changed: every material of the game's told
    sun_follow();        // 1.0.0 (shad74): Shadow quality: the sun's map as fine as it asks (the GL state: below)
    wings_frame();       // 1.0.1 (item 67)
    roster_frame();      // 1.0.1 (item 62): the character wanted, a piece of it made (the GL state: below)
    cape_frame();        // 1.0.1 (item 104): his cape as cloth
    // 0.6.5 the phone's selfie (hold_eyes): this frame only, in stereo
    g_hold_frame = g_hold_next && !g_stereo_off && mode == Mode::kStereo ? g_frame : -1;
    g_hold_next = false;
    // 0.6.9 (selfie_live): the selfie lens's kept draws are this frame's; a held frame for its backdrop leaves him out
    g_sl.without_frame = g_sl.without_next && g_hold_frame == g_frame ? g_frame : -1;
    g_sl.without_next = false;
    g_sl.n = 0;
    g_sl.uniforms.clear();
    g_sl.udata.clear();
    g_sl.floats.clear();
    g_sl.pic.made = false;
    g_sl.pic.draws = g_sl.pic.pieces = 0;
    if (g_fbo[0] == 0 || g_target_w != g_game_w || g_target_h != g_game_h || g_target_scene_w != g_scene_w ||
        g_target_scene_h != g_scene_h) {
        make_targets();
    }
    g_mode = g_stereo_off ? Mode::kFlat : mode;
    if (g_lean != g_lean_want.load(std::memory_order_relaxed)) {  // 1.0.1 (perf87)
        g_lean = !g_lean;
        std::lock_guard<std::mutex> lock(g_programs_mutex);
        for (const auto& p : g_programs) {
            if (p && !p->waiting.empty()) lean_flush(*p);
        }
        LOGI("gl: 1.0.1 fewer graphics calls (option lean_gl) %s from this frame on", g_lean ? "On" : "Off (1.0.0's way)");
    }
    {
        std::lock_guard<std::mutex> lock(g_mv_status_mutex);
        g_lean_sum.frames += g_lean_now.frames;
        g_lean_sum.kept += g_lean_now.kept;
        g_lean_sum.sent_later += g_lean_now.sent_later;
        g_lean_sum.binds += g_lean_now.binds;
        g_lean_sum.masks += g_lean_now.masks;
        g_lean_sum.cmds += g_lean_now.cmds;
        g_lean_sum.cmds_sent += g_lean_now.cmds_sent;
        g_lean_sum.replay_ms += g_lean_now.replay_ms;
        g_lean_now = LeanCount{};
    }
    if (g_small_next && g_mode == Mode::kStereo && g_hold_frame != g_frame) {  // 1.0.1 (small_draws_next)
        g_small_next = false;
        g_small_frame = g_frame;
        g_small = SmallDraws{};
    }
    // 0.6.9 (warp_objects): this frame's things that move by themselves kept (the last frame's gone: the motion took them)
    g_obj_on = g_obj_want.load(std::memory_order_relaxed) && g_mode == Mode::kStereo && g_hold_frame != g_frame;
    g_obj_caps.clear();
    g_obj_draws.clear();
    g_obj_bones.clear();
    g_obj_frame = ObjFrame{};
    g_obj_written_now = g_obj_too_many = 0;
    g_corr[0] = corr_left;
    g_corr[1] = corr_right;
    g_corr_versions.clear();
    g_corr_dirty = true;
    g_corr_cam_valid = false;
    g_result = FrameResult{};
    g_cmds.clear();
    g_arena.reset();
    g_saved_fbos.clear();
    g_touched_programs.clear();
    g_copies_in_use.clear();
    g_cam_area = -1;
    g_area_on = false;  // (the frame's camera sets the eyes' areas: set_eye_area)
    g_hand_on = false;  // (and what each is handed: set_hand_columns)
    g_cam_candidate.valid = false;
    g_screen_scaled = g_mode == Mode::kStereo && reshaped();
    g_virtual0 = g_fbo[g_mode == Mode::kStereo || !reshaped() ? static_cast<int>(kLeft) : kFlatTarget];
    g_draw_scaled = fb_scaled(g_state.draw_fb);  // (apply_state below sets the dots)
    g_draw_sun = sun_times(g_state.draw_fb);
    g_spans.clear();
    g_fb_draw_binds.clear();
    g_frame_targets.clear();
    g_fb_cam_draws.clear();
    g_depth_seen.clear();
    g_tex_param_starts.clear();
    g_tex_copies_now = 0;
    g_units_dirty = ~0u;
    if (g_mode == Mode::kStereo) {
        glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[kHud]);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0xFF);
        glClearColor(0, 0, 0, 0);
        glClearStencil(0);
        glViewport(0, 0, g_game_w, g_game_h);
        glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        g_start = g_state;
        g_recording = true;
        open_span();  // the framebuffer the frame starts in
        apply_foveation(0);
    }
    mv_frame_start();  // 0.6.9 (multiview R2): the scene's two layers this frame, or 0.6.8's way (the GL state: below)
    apply_state(g_state, false);
    g_in_frame = true;
}

// 1.0.1 (item 59, perf87): one 3D frame's passes looked at when the log asks (gl/frame_passes.h): its commands as recorded, the
// left eye's (or both eyes') way through them; the right eye's own are the same again.
bool g_passes_due = false;
FramePasses::Totals g_passes_seen;
void passes_step() {
    if (!g_passes_due) return;
    g_passes_due = false;
    FramePasses f;
    bool scissor = g_start.scissor_test, depth = g_start.depth_test;
    GLuint draw = 0, read = 0;
    const auto picture = [](const Attach& a, int& w, int& h) {
        PassPicture p;
        if (a.kind == 0 || !size_of(a, w, h)) return p;
        p.id = (static_cast<std::uint64_t>(a.kind) << 32) | a.name;
        p.mb = 4e-6 * w * h * std::max<GLsizei>(1, a.kind == GL_RENDERBUFFER ? a.samples : 1);
        return p;
    };
    const auto of = [&](GLuint fb, int k) {
        int w = scene_w(), h = scene_h();
        if (fb == 0) return PassPicture{static_cast<std::uint64_t>(1 + k), 4e-6 * w * h};
        const auto it = g_fbos.find(fb);
        return it == g_fbos.end() ? PassPicture{} : picture(it->second.att[k], w, h);
    };
    const auto go = [&](GLuint fb) {
        draw = fb;
        int w = scene_w(), h = scene_h();
        if (const auto it = g_fbos.find(fb); fb != 0 && it != g_fbos.end()) {
            if (!size_of(it->second.att[kAttColor], w, h)) size_of(it->second.att[kAttDepth], w, h);
        }
        PassPicture c = of(fb, kAttColor), d = of(fb, kAttDepth);
        if (fb != 0 && fb == g_mv.shape.fb && g_mv.made) c.mb *= 2, d.mb *= 2;  // (its two layers)
        f.go(fb, w, h, c, d);
    };
    go(g_start.draw_fb);
    read = g_start.read_fb;
    for (const Cmd& c : g_cmds) {
        switch (c.op) {
            case kBindFramebuffer:
                if (static_cast<GLenum>(c.a[0]) != GL_READ_FRAMEBUFFER && static_cast<GLuint>(c.a[1]) != draw) go(static_cast<GLuint>(c.a[1]));
                if (static_cast<GLenum>(c.a[0]) != GL_DRAW_FRAMEBUFFER) read = static_cast<GLuint>(c.a[1]);
                break;
            case kEnable:
            case kDisable:
                if (static_cast<GLenum>(c.a[0]) == GL_SCISSOR_TEST) scissor = c.op == kEnable;
                if (static_cast<GLenum>(c.a[0]) == GL_DEPTH_TEST) depth = c.op == kEnable;
                break;
            case kBindTexture: f.read((static_cast<std::uint64_t>(GL_TEXTURE) << 32) | static_cast<GLuint>(c.a[1])); break;
            case kClear:
                if (!scissor) f.clear((c.a[0] & GL_COLOR_BUFFER_BIT) != 0, (c.a[0] & GL_DEPTH_BUFFER_BIT) != 0);
                break;
            case kBlit: {
                const auto mask = static_cast<GLbitfield>(static_cast<const GLint*>(c.p)[8]);
                if ((mask & GL_COLOR_BUFFER_BIT) != 0) f.read(of(read, kAttColor).id);
                if ((mask & GL_DEPTH_BUFFER_BIT) != 0) f.read(of(read, kAttDepth).id);
                f.clear((mask & GL_COLOR_BUFFER_BIT) != 0, (mask & GL_DEPTH_BUFFER_BIT) != 0);  // (written over whole)
                break;
            }
            case kSceneDepth: f.read(of(static_cast<GLuint>(c.a[0]), kAttDepth).id); break;
            case kDrawArrays:
            case kDrawElements: f.draw(depth); break;
            default: break;
        }
    }
    g_passes_seen = f.end();
}

FrameResult end_frame() {
    if (!g_in_frame) {
        return FrameResult{};
    }
    g_in_frame = false;
    const bool stereo = g_recording;
    g_recording = false;
    g_area_on = false;  // (the replay's are in its commands; the port's own work and the next frame have none)
    const bool held = g_hold_frame == g_frame;  // (0.6.5: the selfie's camera is no eye's: the eyes' stays)
    if (g_cam_candidate.valid && !held) {
        g_camera = g_cam_candidate;
    }
    lean_bind();  // 1.0.1 (perf87)
    if (stereo && !held) passes_step();
    mv_live_end();  // 0.6.9 (multiview R2): the scene's layer unfolded if the frame ends in it; the live pass's names back
    if (stereo && g_result.drew && !held) {
        while (glGetError() != GL_NO_ERROR) {
        }
        g_result.shared_draws = mark_shared_passes();
        if (g_lean) lean_mark();  // 1.0.1 (perf87)
        const auto lean_t0 = std::chrono::steady_clock::now();
        restore_attachments();
        if (g_crop_on) {  // 0.6.9 (multiview R3): the god rays' centre the replay starts from (restore_uniforms: the frame's own)
            std::lock_guard<std::mutex> lock(g_programs_mutex);
            for (const auto& prog : g_programs) {
                if (!prog || prog->center_loc < 0) continue;
                const float* rec = centre_record(*prog);
                prog->center_replay_set = rec != nullptr;
                if (rec != nullptr) std::memcpy(prog->center_replay, rec, sizeof prog->center_replay);
                const auto l = static_cast<size_t>(prog->center_loc);
                if (prog->touched_frame == g_frame && l < prog->saved_frame.size() && prog->saved_frame[l] == g_frame) {
                    prog->center_replay[0] = prog->center_replay[1] = 0;  // (set this frame from nothing: zeros, or its start)
                }
            }
        }
        restore_uniforms();
        restore_texture_parameters();
        g_virtual0 = g_fbo[kRight];
        apply_foveation(1);
        mv_foveate(1);  // 0.6.9 (multiview R2)
        apply_state(g_start, true);
        mv_replay_start();  // 0.6.9 (multiview R2): the replay's bindings (its layer from the frame's kMvStart on)
        g_replay_area = false;
        g_replaying = true;
        g_replay_prog = program_for(g_start.program, false);
        long sent = static_cast<long>(g_cmds.size());
        if (g_lean) {  // 1.0.1 (perf87)
            LeanReplay lean;
            lean.run();
            sent = lean.sent;
        } else {
        for (const Cmd& c : g_cmds) {
            replay_one(c);
        }
        }
        g_replaying = false;
        g_lean_now.frames++;
        g_lean_now.cmds += static_cast<long>(g_cmds.size());
        g_lean_now.cmds_sent += sent;
        g_lean_now.replay_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - lean_t0).count();
        g_mv_replay = false;
        int errors = 0;
        GLenum err;
        while ((err = glGetError()) != GL_NO_ERROR && errors < 16) {
            errors++;
            g_gl_told.errors.fetch_add(1, std::memory_order_relaxed), g_gl_told.error.store(err, std::memory_order_relaxed);
            TVR_LOG_LIMITED(30, kWarn, "gl: the replay made GL error 0x%x", err);
        }
        g_result.replay_errors = errors;
        mv_replayed(errors);  // 0.6.9 (multiview R2)
        g_replay_error_count += errors;
        g_result.replayed = true;
        g_virtual0 = g_fbo[kLeft];
        for (Program* p : g_touched_programs) {
            p->start_values.clear();
            p->unset_locs.clear();
        }
        lens_pass();  // 0.6.9 (selfie_live): his kept draws, once, into the selfie lens's picture (the copies still alive)
    }
    g_result.commands = static_cast<int>(g_cmds.size());
    if (stereo) find_scene_framebuffer();
    if (g_small_frame == g_frame) {  // 1.0.1: the list is whole: the nearest first
        g_small_frame = -1;
        g_small.frame = g_frame;
        std::sort(g_small.found.begin(), g_small.found.end(), [](const SmallDraw& a, const SmallDraw& b) { return a.ahead < b.ahead; });
    }
    mv_frame_end(stereo && !held);  // 0.6.9 (multiview R2): counted; the next frame's scene framebuffer
    // the copies of buffers back to the pool, the frame's deletions made
    // (each under the size it was made with: the buffer it was of may have another by now)
    if (!g_copies_in_use.empty()) {
        for (auto& [name, b] : g_buffers) {
            if (b.frame == g_frame) {
                b.copies.clear();
                b.version = 0;
            }
        }
        g_copy_pool.insert(g_copy_pool.end(), g_copies_in_use.begin(), g_copies_in_use.end());
        g_copies_in_use.clear();
    }
    if (g_copy_pool.size() > 256) {
        for (size_t i = 256; i < g_copy_pool.size(); i++) glDeleteBuffers(1, &g_copy_pool[i].second);
        g_copy_pool.resize(256);
    }
    for (GLuint b : g_del_buffers) {
        g_buffers.erase(b);
        skin::forget_buffer(b);
    }
    finish_objects(stereo, held);  // 0.6.9 (warp_objects): the frame's things, their buffers' deletions known
    for (GLuint f : g_del_fbos) g_fbos.erase(f);
    for (GLuint t : g_del_textures) g_tex_of.erase(t);
    g_tex_copies_now = 0;
    g_corr_versions_most = std::max(g_corr_versions_most, static_cast<int>(g_corr_versions.size()));
    g_result.corr_versions = static_cast<int>(g_corr_versions.size());
    for (GLuint p : g_del_programs) {
        std::lock_guard<std::mutex> lock(g_programs_mutex);
        if (p < g_programs.size() && g_programs[p] && g_programs[p]->twin != 0) glDeleteProgram(g_programs[p]->twin);
        if (p < g_programs.size()) g_programs[p].reset();
        if (g_state.program == p) g_cur_prog = nullptr;
    }
    delete_deferred();
    if (g_frame % 900 == 1) {
        LOGI("gl: frame %ld: %d commands, %d camera draws, %d interface draws; in the last 900 frames: buffer copies "
             "%ld, client copies %ld, unknown ranges %ld (index buffers read back %ld), deletes while bound %ld, texture "
             "copies %ld (not made %ld), matrix versions in a frame at most %d, replay GL errors %ld, HUD sheets left out %ld; camera "
             "%s", g_frame,
             g_result.commands, g_result.corrected_draws, g_result.ui_draws, g_copy_count, g_client_copies,
             g_unknown_ranges, g_index_reads, g_bound_deletes, g_tex_copy_count, g_tex_copy_fails, g_corr_versions_most,
             g_replay_error_count, g_hud_sheets, g_camera.valid ? "seen" : "not seen");
        // 0.6.10 (feel64): the replay's client copies made and those left out (drawn at once), with their bytes
        LOGI("gl: 0.6.10 client arrays for the right eye's replay in the last 900 frames: %ld copies made (%.1f MB), %ld "
             "left out (%.1f MB at least: drawn for both eyes at once, the replay leaves them out)", g_client_copies,
             g_client_bytes / 1048576.0, g_client_skipped, g_client_skipped_bytes / 1048576.0);
        g_client_skipped = 0;
        g_client_bytes = g_client_skipped_bytes = 0;
        if (g_obj_left_skinned + g_obj_left_rigid > 0) {
            LOGI("gl: 0.6.10 cars and people left out of SpaceWarp's own motion in the last 900 frames (a buffer they read "
                 "written in this frame or the last): %ld people (skinned), %ld rigid; that buffer written whole %ld, in "
                 "part %ld (whole each frame: CPU-skinned or rebuilt, last frame's places gone; in part: a pool written "
                 "piece by piece)", g_obj_left_skinned, g_obj_left_rigid, g_obj_left_whole, g_obj_left_part);
        }
        // 1.0.1 (item 19): by the bytes each draw reads. Kept: 1.0.0 left them out (a pool written elsewhere); by a map:
        // what a map writes is not known (the game streaming that pool by glMapBufferOES: those still step)
        if (g_obj_kept_part + g_obj_left_sub + g_obj_left_map + g_obj_left_all + g_obj_left_unknown > 0) {
            LOGI("gl: 1.0.1 SpaceWarp cars and people from buffers written lately, in the last 900 frames: kept %ld (own "
                 "bytes untouched), left out %ld (own bytes written by sub-data %ld, by a map %ld, whole %ld; indices "
                 "not known %ld), index copies read back %ld", g_obj_kept_part,
                 g_obj_left_sub + g_obj_left_map + g_obj_left_all + g_obj_left_unknown, g_obj_left_sub, g_obj_left_map,
                 g_obj_left_all, g_obj_left_unknown, g_obj_idx_reads);
        }
        g_obj_kept_part = g_obj_left_sub = g_obj_left_map = g_obj_left_all = g_obj_left_unknown = g_obj_idx_reads = 0;
        g_obj_left_skinned = g_obj_left_rigid = g_obj_left_whole = g_obj_left_part = 0;
        g_copy_count = g_client_copies = g_unknown_ranges = g_index_reads = g_bound_deletes = 0;
        g_tex_copy_count = g_tex_copy_fails = g_replay_error_count = g_hud_sheets = 0;
        g_corr_versions_most = 0;
    }
    return g_result;
}

void restore_game_state() {
    if (!on_gl() || !g_synced) {
        return;
    }
    glBindVertexArray(0);
    for (int u = 0; u < g_units_used; u++) {
        glBindSampler(static_cast<GLuint>(u), 0);
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glDisable(GL_RASTERIZER_DISCARD);
    glDisable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
    glDisable(0x8DB9);  // GL_FRAMEBUFFER_SRGB_EXT
    while (glGetError() != GL_NO_ERROR) {
    }
    apply_state(g_state, false);
}

// (a flat frame's picture is asked for as the left eye's)
int made_in(Target t) { return t == kLeft && g_mode != Mode::kStereo && reshaped() ? kFlatTarget : static_cast<int>(t); }
unsigned target_texture(Target t) { return g_tex[made_in(t)]; }
const char* g_depth_why[2] = {"", ""};  // (0.6.10 collide67: depth_missing)
unsigned target_depth(Target t) {
    if (t > kRight) return 0;
    const DepthCopy& d = g_depth_of[t];
    const char*& why = g_depth_why[t];
    // (0.6.5: a held frame copies none: the last frame's, whose pictures the eyes keep)
    const bool fresh = d.frame == g_frame || (g_hold_frame == g_frame && d.frame == g_frame - 1);
    if (g_depth_off || d.tex == 0 || !fresh) {
        why = g_depth_off ? "its copy is off (GL errors: said at the time)"
              : g_want_depth == 0 ? "not asked for"
              : d.tex == 0 ? "never copied yet (the scene's resolve or framebuffer not seen)"
                           : "none copied this frame (the scene's resolve or framebuffer not seen, or a held frame)";
        return 0;
    }
    // (0.6.10 collide67: a copy of layers whose way has not shown this frame's depth in play yet: none, never an old one)
    if (d.layers && mv_depth_unproven()) {
        g_depth_withheld[t]++;
        why = "withheld: both eyes at once, its way's depth not yet shown right in play";
        return 0;
    }
    why = "";
    return d.tex;
}
const char* depth_missing(Target t) { return t > kRight ? "" : g_depth_why[t]; }
void hold_eyes(bool on) { g_hold_next = on; }
bool eyes_held() { return g_hold_frame >= 0 && g_hold_frame == g_frame; }
// 0.6.9 (selfie_live)
void set_lens(bool on, const Mat4& corr, int w, int h, const float head[3], float radius) {
    bool fine = on && w > 0 && h > 0 && w <= 4096 && h <= 4096 && head != nullptr && std::isfinite(radius);
    for (int i = 0; i < 16 && fine; i++) fine = std::isfinite(corr.m[i]);
    for (int i = 0; i < 3 && fine; i++) fine = std::isfinite(head[i]);
    g_sl.on = fine;
    if (!fine) return;
    g_sl.set_frame = g_in_frame ? g_frame : g_frame + 1;  // (before begin_frame: the frame it begins)
    g_sl.corr = corr;
    g_sl.w = w;
    g_sl.h = h;
    std::copy(head, head + 3, g_sl.head);
    g_sl.radius = std::max(radius, 0.0f);
}
LensPicture lens_picture() {
    LensPicture p = g_sl.pic;
    p.color = g_sl.failed ? 0 : g_sl.color;
    p.depth = g_sl.failed ? 0 : g_sl.depth;
    p.w = g_sl.made_w;
    p.h = g_sl.made_h;
    p.clear_depth = g_sl.scene_clear;
    p.failed = g_sl.failed;
    p.made = p.made && !g_sl.failed && p.color != 0;
    return p;
}
void hold_without_him(bool on) { g_sl.without_next = on; }

void set_want_depth(int eyes) { g_want_depth = eyes; }
void set_corr_source(CorrSource fn) { g_corr_source = fn; }
void mask_tap(bool on) {  // 1.0.1 (item 57)
    if (on == g_mt.on) return;
    const long suit = g_mt.out.suit;
    g_mt = MaskTapState{};
    g_mt.on = on;
    g_mt.out.suit = suit;
}
const MaskTap& mask_tapped() { return g_mt.out; }
void light_tap(bool on) {  // 1.0.1 (item 78)
    if (on == g_lt.on) return;
    const MaskLight l = g_lt.l;
    g_lt = LightTap{};
    g_lt.on = on, g_lt.l = l;
}
const MaskLight& light_tapped() { return g_lt.l; }
bool character_head(CharacterHead& out) { return roster_head(out); }  // 1.0.1 (item 84)
void mask_shadow(const float* corners, int n) {
    mask_cast.clear();
    for (int i = 0; corners != nullptr && i < n * 3; i++) {
        ShadowVertex v{};
        std::copy(corners + i * 3, corners + i * 3 + 3, v.xyz);
        if (!std::isfinite(v.xyz[0] + v.xyz[1] + v.xyz[2])) {
            mask_cast.clear();
            return;
        }
        v.weights[0] = 1;
        mask_cast.push_back(v);
    }
}
void phone_corners(const float (*world)[3]) {
    phone_ready = false;
    if (!world) return;
    for (int i=0;i<8;i++) for(int j=0;j<3;j++) {
        if (!std::isfinite(world[i][j])) return;
        phone_world[i][j] = world[i][j];
    }
    phone_ready = true;
}

void set_fade(bool on, const float* cut) {
    g_corr_dirty = true;
    // (0.6.10 body64: the near fade, [1].w = cut[7] > 0, is on with no ball too (body_fade off); the plain way (the eye
    // guard's) has no vr_low2 for the camera's place: 0.6.9's ball alone there, no near fade)
    float c[16] = {};
    if (cut != nullptr) std::copy(cut, cut + 16, c);
    if (g_plain_way && c[7] > 0) c[3] = c[7] = c[11] = 0;
    g_fade_on = on && cut != nullptr && (c[15] > 0 || c[7] > 0);  // (no ball, no near fade: nothing left out)
    for (int i = 0; i < 16 && g_fade_on; i++) g_fade_on = std::isfinite(c[i]);
    for (int i = 0; i < 16; i++) g_fade[i] = g_fade_on ? c[i] : 0.0f;
}
void set_eye_area(bool on, const int left[2], const int right[2]) {
    on = on && kEyeColumns && g_recording && !g_replaying && reshaped();
    if (on) {
        const auto area = [](const int* x) {
            const int x0 = std::clamp(x[0], 0, scene_w()), x1 = std::clamp(x[1], x0, scene_w());
            return Rect{x0, 0, x1 - x0, scene_h()};
        };
        g_area[0] = area(left);
        g_area[1] = area(right);
        if (g_area[0].w < scene_w() / 4 || g_area[1].w < scene_w() / 4) on = false;  // (nothing sensible)
    }
    if (!on && !g_area_on) return;
    g_area_on = on;
    if (g_replaying || !on_gl()) return;
    set_clip(g_state.scissor_test, real_scissor(), on && g_draw_scaled, 0);
    if (g_recording) {
        record_scissor();
        Cmd& c = g_cmds.back();
        if (c.a[4] == 0) c.a[4] = 1u | (g_state.scissor_test ? 2u : 0u);  // off: the game's own test back as well
    }
}
void set_hand_columns(bool on, const int left[2], const int right[2]) {
    on = on && g_recording && !g_replaying && reshaped();
    for (int e = 0; e < 2 && on; e++) {
        const int* x = e == 0 ? left : right;
        const int x0 = std::clamp(x[0], 0, scene_w()), x1 = std::clamp(x[1], x0, scene_w());
        g_hand[e] = Rect{x0, 0, x1 - x0, scene_h()};
        if (g_hand[e].w < scene_w() / 4) on = false;  // (nothing sensible)
    }
    g_hand_on = on;
}
void set_plain_way(bool on) {
    if (on != g_plain_way) g_corr_dirty = true;
    g_plain_way = on;
    if (on && g_fade[7] > 0) {  // (0.6.10 body64: as set_fade would have it now: no near fade in the plain way)
        g_fade[3] = g_fade[7] = g_fade[11] = 0;
        if (!(g_fade[15] > 0)) g_fade_on = false;
    }
}
void set_eye_crop(bool on, const float a[2], const float b[2]) {
    for (int e = 0; e < 2 && on; e++) on = a != nullptr && b != nullptr && std::isfinite(a[e]) && std::isfinite(b[e]) && a[e] >= 1.0f;
    g_crop_on = on;
    for (int e = 0; e < 2; e++) {
        g_crop_a[e] = on ? a[e] : 1.0f;
        g_crop_b[e] = on ? b[e] : 0.0f;
    }
}

// 0.6.6 the eyes' drawn dots (gl_layer.h dots_begin): both grids in one texture, the left eye's rows below the right's.
namespace {
struct Dots {
    GLuint read_fbo = 0, grid_tex = 0, grid_fbo = 0, buffer = 0;
    GLsync fence = nullptr;
};
Dots g_dots;
constexpr int kDotBytes = kDotGrid * 2 * kDotGrid * 4;
}  // namespace

bool dots_begin(const unsigned tex[2], int w, int h) {
    if (g_dots.fence != nullptr || w <= 0 || h <= 0 || tex[0] == 0 || tex[1] == 0) return false;
    constexpr int n = kDotGrid;
    GLint read_fb = 0, draw_fb = 0, pack = 0, tex_bound = 0, pack_align = 4, pack_row = 0, pack_rows = 0, pack_dots = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fb);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fb);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glGetIntegerv(GL_PACK_ALIGNMENT, &pack_align);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &pack_row);
    glGetIntegerv(GL_PACK_SKIP_ROWS, &pack_rows);
    glGetIntegerv(GL_PACK_SKIP_PIXELS, &pack_dots);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean mask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    if (g_dots.grid_tex == 0) {
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex_bound);
        glGenTextures(1, &g_dots.grid_tex);
        glBindTexture(GL_TEXTURE_2D, g_dots.grid_tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, n, 2 * n);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex_bound));
        glGenFramebuffers(1, &g_dots.read_fbo);
        glGenFramebuffers(1, &g_dots.grid_fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_dots.grid_fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_dots.grid_tex, 0);
        glGenBuffers(1, &g_dots.buffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, g_dots.buffer);
        glBufferData(GL_PIXEL_PACK_BUFFER, kDotBytes, nullptr, GL_STREAM_READ);
    }
    if (scissor) glDisable(GL_SCISSOR_TEST);  // (it would clip the copies)
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_dots.grid_fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_dots.read_fbo);
    for (int e = 0; e < 2; e++) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[e], 0);
        glBlitFramebuffer(0, 0, w, h, 0, e * n, n, (e + 1) * n, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);  // (not kept: the headset's)
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_dots.grid_fbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, g_dots.buffer);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glReadPixels(0, 0, n, 2 * n, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);  // (into the buffer: no wait)
    g_dots.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, pack_align);
    glPixelStorei(GL_PACK_ROW_LENGTH, pack_row);
    glPixelStorei(GL_PACK_SKIP_ROWS, pack_rows);
    glPixelStorei(GL_PACK_SKIP_PIXELS, pack_dots);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_fb));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_fb));
    glColorMask(mask[0], mask[1], mask[2], mask[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    return g_dots.fence != nullptr;
}

bool dots_ready(DotCount out[2]) {
    if (g_dots.fence == nullptr) return false;
    const GLenum r = glClientWaitSync(g_dots.fence, GL_SYNC_FLUSH_COMMANDS_BIT, 0);  // (never waits)
    if (r == GL_TIMEOUT_EXPIRED) return false;
    glDeleteSync(g_dots.fence);
    g_dots.fence = nullptr;
    if (r == GL_WAIT_FAILED) return false;
    constexpr int n = kDotGrid;
    GLint pack = 0;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, g_dots.buffer);
    const auto* p = static_cast<const std::uint8_t*>(glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, kDotBytes, GL_MAP_READ_BIT));
    if (p != nullptr) {
        for (int e = 0; e < 2; e++) {
            DotCount& c = out[e];
            c = DotCount{};
            long sum = 0;
            for (int i = e * n * n; i < (e + 1) * n * n; i++) {
                const std::uint8_t* d = p + static_cast<size_t>(i) * 4;
                c.lit += (d[0] | d[1] | d[2]) != 0 ? 1 : 0;
                sum += d[0] + d[1] + d[2];
            }
            c.total = n * n;
            c.mean = static_cast<float>(static_cast<double>(sum) / (3.0 * 255.0 * n * n));
        }
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
    return p != nullptr;
}

void set_bites(const bites::Drawn* bodies, int n, float per_metre) {  // 1.0.1 (item 73)
    g_bitten_n = bodies != nullptr ? std::clamp(n, 0, bites::kBodies) : 0;
    for (int i = 0; i < g_bitten_n; i++) g_bitten[i] = bodies[i];
    g_bitten_scale = per_metre > 0 ? per_metre : 100.0f;
}
void set_veil(float share, double t) {  // 1.0.1 (item 79)
    g_veil = std::isfinite(share) ? std::clamp(share, 0.0f, 1.0f) : 0.0f;
    g_veil_t = static_cast<float>(std::fmod(t, 1000.0));
}
void set_comic(bool on) { g_comic_look = on; }
int take_comic_draws() {
    const int n = g_comic_draws;
    g_comic_draws = 0;
    return n;
}
int take_veil_draws() {
    const int n = g_veil_draws;
    g_veil_draws = 0;
    return n;
}
int bite_programs() { return g_bite_programs.load(std::memory_order_relaxed); }
int take_bitten_draws() {
    const int n = g_bitten_draws;
    g_bitten_draws = 0;
    return n;
}
void dots_reset() { g_dots = Dots{}; }
void set_head_follow(bool on, float radius) {
    g_follow_r = on && std::isfinite(radius) && radius > 0 ? radius : 0.0f;
}
void set_low_fade(bool on, const float* low, const float* low2) {
    g_corr_dirty = true;
    // (0.6.10 body64: with the near fade vr_low2 carries the camera's place and the near plane, his legs known or not)
    g_low_on = on && !g_plain_way && low != nullptr && low2 != nullptr &&
               (low[15] > 0 || low2[3] != 0 || low2[12] != 0 || low2[13] != 0 || low2[14] != 0 || low2[15] != 0);
    for (int i = 0; i < 16 && g_low_on; i++) g_low_on = std::isfinite(low[i]) && std::isfinite(low2[i]);
    for (int i = 0; i < 16; i++) g_low[i] = g_low_on ? low[i] : 0.0f, g_low2[i] = g_low_on ? low2[i] : 0.0f;
}
void set_lens_ball(bool on, const float* ball) {
    g_corr_dirty = true;
    g_lens_on = on && !g_plain_way && ball != nullptr && ball[15] > 0;
    for (int i = 0; i < 16 && g_lens_on; i++) g_lens_on = std::isfinite(ball[i]);
    for (int i = 0; i < 16; i++) g_lens[i] = g_lens_on ? ball[i] : 0.0f;
}
long lens_ball_draws() { return g_lens_draws.load(std::memory_order_relaxed); }
void set_hide_sphere(bool on, const float centre[3], float radius) {
    g_corr_dirty = true;
    for (int i = 0; i < 3; i++) g_hide[i] = on ? centre[i] : 0.0f;
    g_hide[3] = on && !g_plain_way && std::isfinite(centre[0] + centre[1] + centre[2] + radius) ? radius : 0.0f;
    if (g_hide[3] <= 0) g_hide[0] = g_hide[1] = g_hide[2] = g_hide[3] = 0;
    if (g_hide[3] > 0) {  // 0.6.11 (lens_left_out): this frame's and the one's before
        if (g_hide_frame != g_frame) {
            for (int i = 0; i < 4; i++) g_hide_before[i] = g_hide_frame == g_frame - 1 ? g_hide_now[i] : 0.0f;
            g_hide_frame = g_frame;
        }
        for (int i = 0; i < 4; i++) g_hide_now[i] = g_hide[i];
    }
}
void small_draws_next() { g_small_next = true; }
const SmallDraws& small_draws() { return g_small; }
LensWholeStats lens_whole_stats() {
    LensWholeStats s;
    s.out = g_lw_out.load(std::memory_order_relaxed);
    s.past_ball = g_lw_past.load(std::memory_order_relaxed);
    s.older_head = g_lw_older.load(std::memory_order_relaxed);
    s.not_near = g_lw_far.load(std::memory_order_relaxed);
    s.unread = g_lw_unread.load(std::memory_order_relaxed);
    s.farthest = 0.1f * static_cast<float>(g_lw_most.exchange(0, std::memory_order_relaxed));
    return s;
}
unsigned target_framebuffer(Target t) { return g_fbo[made_in(t)]; }
Camera camera() { return g_camera; }

void disable_stereo(const char* why) {
    if (!g_stereo_off) {
        LOGE("gl: 3D is off from here (%s): the game shows on the big screen", why);
    }
    g_stereo_off = true;
}
bool stereo_disabled() { return g_stereo_off; }

void set_foveation(int level, const float focal[2][2]) {
    g_fov.level = std::clamp(level, 0, 4);
    for (int e = 0; e < 2; e++) {
        g_fov.focal[e][0] = std::clamp(focal[e][0], -1.0f, 1.0f);
        g_fov.focal[e][1] = std::clamp(focal[e][1], -1.0f, 1.0f);
    }
}

MaskFoveation set_mask_foveation(const float (*open)[2][5], const int* n) {  // 1.0.1 (perf87)
    MaskFoveation r;
    r.points = g_fov.checked && g_fov.tex_params != nullptr ? g_fov.points : 0;
    r.given = g_fov.mask_given;
    g_fov.mask = open != nullptr && r.points > 0;
    if (!g_fov.mask) return r;
    float gain = 0, area = 0;
    fov_level(g_fov.level, gain, area);
    for (int e = 0; e < 2; e++) {
        const float own[1][5] = {{g_fov.focal[e][0], g_fov.focal[e][1], gain, gain, area}};
        const int count = std::clamp(n[e], 0, std::min(2, g_fov.points));
        const bool same = std::equal(&open[e][0][0], &open[e][0][0] + 10, &g_fov.asked[e][0][0]) &&
                          std::equal(own[0], own[0] + 5, g_fov.asked[e][2]) && count == g_fov.asked_n[e];
        if (!same) {
            std::copy(&open[e][0][0], &open[e][0][0] + 10, &g_fov.asked[e][0][0]);
            std::copy(own[0], own[0] + 5, g_fov.asked[e][2]);
            g_fov.asked_n[e] = count;
            std::copy(&open[e][0][0], &open[e][0][0] + 10, &g_fov.open[e][0][0]);
            const float a = count > 0 ? fov_asks(open[e], count) : 1.0f, b = fov_asks(own, 1);
            g_fov.open_n[e] = a < b ? count : 0;  // (never more than the level itself asks for)
            g_fov.asks[e] = std::min(a, b), g_fov.level_asks[e] = b;
        }
        r.n[e] = g_fov.open_n[e], r.asks[e] = g_fov.asks[e], r.level_asks[e] = g_fov.level_asks[e];
    }
    return r;
}

StepCost take_step_cost() {  // 1.0.1 (perf87)
    const StepCost c = g_step_cost;
    g_step_cost = StepCost{};
    return c;
}
PassesSeen passes_seen() {  // 1.0.1 (perf87)
    const FramePasses::Totals& t = g_passes_seen;
    PassesSeen s{t.passes, t.idle, t.loaded[0], t.loaded[1], t.stored[0], t.stored[1], t.idle_mb, t.text, t.idle_text};
    g_passes_seen = {};
    g_passes_due = true;
    return s;
}

void set_share_passes(bool on) { g_share_passes = on; }
// 1.0.0 (shad74)
void set_shadow_quality(int quality) { g_sun_want = std::clamp(quality, kSunOwn, kSunFinest); }
void sun_map_now(int& dots, int& own) {
    dots = g_sun.tex != 0 ? g_sun.now : 0;
    own = g_sun.tex != 0 ? g_sun.own : 0;
}
void set_program_cache(bool on, const std::string& folder) {  // 1.0.1 (perf76)
    {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        if (on && g_pc_dir != folder) {
            g_pc_dir = folder;
#if defined(_WIN32)
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
#else
            const size_t up = folder.rfind('/');
            if (up != std::string::npos && up > 0) ::mkdir(folder.substr(0, up).c_str(), 0700);  // (the app's cache folder)
            ::mkdir(folder.c_str(), 0700);
#endif
            LOGI("gl: 1.0.1 program cache (option program_cache) On, its folder %s", folder.c_str());
        }
    }
    if (g_pc_on.exchange(on) != on) {
        LOGI("gl: 1.0.1 program cache %s", on ? "On: each program from its kept binary, or kept as it is made"
                                              : "Off: every program linked from its source");
    }
    if (on) pc_settled();
}

// 0.6.8 (perf44)
void set_anisotropy(int level) { g_aniso_want = std::clamp(level, 1, 16); }
void set_lod_bias(float bias) { g_lod_want = static_cast<int>(std::lround(std::clamp(bias, -2.0f, 0.0f) * 1000.0f)); }
int multiview_way_now() { return g_mv.made ? g_mv.way : -1; }  // 1.0.1 (pass82 A5)
int max_samples() {  // 1.0.1 (item 54): the driver's GL_MAX_SAMPLES, for the "1.0.1 picture chain" line
    GLint most = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
    return most;
}
void set_left_handed_prompts(bool on) { g_glyph_want = on ? 1 : 0; }
// 0.6.9 (msaa)
void set_scene_msaa(bool on) { g_chip.want = on; }
// 0.6.9 (multiview R2): both eyes of the scene at once (mv_* above)
void set_multiview(bool on, int depth_way) {
    g_mv.want = on;
    g_mv.depth_want = std::clamp(depth_way, 0, 1);
}
// 1.0.1 (gl/twin_look.h)
void set_smooth_cuts(bool on) { g_mv.cuts_want = on; }
void set_eye_places(const float off[6]) {
    bool fine = off != nullptr;
    for (int i = 0; i < 6 && fine; i++) fine = std::isfinite(off[i]);
    for (int i = 0; i < 6; i++) g_eye_off[i] = fine ? off[i] : 0.0f;
    g_corr_dirty = true;
}
void set_lean_gl(bool on) { g_lean_want.store(on, std::memory_order_relaxed); }  // 1.0.1 (perf87)
LeanStatus lean_status() {
    std::lock_guard<std::mutex> lock(g_mv_status_mutex);
    const LeanCount c = g_lean_sum;
    g_lean_sum = LeanCount{};
    return {g_lean_want.load(std::memory_order_relaxed), c.frames, c.kept, c.sent_later, c.binds, c.masks, c.cmds, c.cmds_sent, c.replay_ms};
}
MultiviewStatus multiview_status() {
    MultiviewStatus s;
    s.option = g_mv.want.load();
    s.depth_option = g_mv.depth_want.load();
    std::lock_guard<std::mutex> lock(g_mv_status_mutex);
    s.way = g_mv.made ? g_mv.way : -1;
    s.samples = g_mv.made ? static_cast<int>(g_mv.shape.samples) : 0;
    s.width = g_mv.made ? g_mv.shape.w : 0;
    s.height = g_mv.made ? g_mv.shape.h : 0;
    s.frames_one = g_mv.frames_one;
    s.frames_split = g_mv.frames_split;
    s.frames_two = g_mv.frames_two;
    s.draws_one = g_mv.draws_one;
    s.draws_two = g_mv.draws_two;
    s.twins = g_mv.twins;
    s.twins_failed = g_mv.twins_failed;
    s.cuts = !g_mv.cuts_want.load() ? 2 : g_mv.cuts_on ? 1 : 0;  // 1.0.1 (gl/twin_look.h)
    s.twins_cut = g_mv.twins_cut;
    s.twins_eye = g_mv.twins_eye;
    s.draws_cut = g_mv.draws_cut;
    g_mv.draws_cut = 0;
    s.depth_right = g_mv.depth_right;  // 0.6.10
    s.depth_wrong = g_mv.depth_wrong;
    {  // (0.6.10 collide67: the GL thread's counts, read here as the other counts are)
        static long s_withheld[2] = {0, 0};
        for (int e = 0; e < 2; e++) {
            s.depth_withheld[e] = g_depth_withheld[e] - s_withheld[e];
            s_withheld[e] = g_depth_withheld[e];
        }
        s.depth_unchecked = g_mv.made && g_mv.mark_unknown;
    }
    std::snprintf(s.why, sizeof s.why, "%s", g_mv.why);
    std::snprintf(s.last_split, sizeof s.last_split, "%s", g_mv.last_split);
    g_mv.frames_one = g_mv.frames_split = g_mv.frames_two = g_mv.draws_one = g_mv.draws_two = 0;
    g_mv.last_split[0] = 0;
    return s;
}
void set_scene_fov(bool on) { g_chip.fov_want = on; }
void set_warp_objects(bool on) { g_obj_want.store(on, std::memory_order_relaxed); }  // 0.6.9 (warp_objects)
ObjFrame object_frame() { return g_obj_frame; }
HisShadow his_shadow_take() {  // 0.6.10 (vis67)
    std::lock_guard<std::mutex> lock(g_his_shadow_mutex);
    const HisShadowCount::Told t = g_his_shadow.take();
    HisShadow h;
    h.frames = t.frames, h.fewer = t.fewer, h.none = t.none;
    h.light_most = t.light_most, h.light_least = t.light_least, h.eyes_min = t.eyes_min, h.eyes_most = t.eyes_most;
    return h;
}
PictureStatus picture_status() {
    PictureStatus s;
    s.aniso_want = g_aniso_want.load();
    s.aniso_now = g_aniso_now;
    s.aniso_most = g_aniso_most > 0.0f ? static_cast<int>(g_aniso_most) : g_aniso_most < 0.0f ? -1 : 0;
    for (const auto& [name, a] : g_aniso_tex) {
        if (a.mip) s.aniso_textures++;
        if (a.set > 1.0f) s.aniso_on++;
    }
    s.aniso_game_sets = g_aniso_game_sets;
    // 1.0.1 (items 49, 50): the mip bias
    s.lod_want = g_lod_want.load() / 1000.0f;
    s.lod_now = g_lod_now / 1000.0f;
    s.lod_offered = g_lod_offered;
    s.lod_most = g_lod_most;
    for (const auto& [name, a] : g_aniso_tex) {
        if (a.bias != 0.0f) s.lod_on++;
    }
    for (const auto& [rb, how] : g_rb_made) {
        if (how.ms >= 0 && how.samples > s.msaa_samples) s.msaa_samples = static_cast<int>(how.samples);
    }
    s.msaa_renderbuffers = s.msaa_samples > 1;
    s.scene_foveated = g_fov.told_renderbuffer ? 0 : 1;
    // 0.6.9 (scene_msaa)
    s.msaa_on_chip = g_chip.on;
    s.msaa_chip_option = g_chip.want.load();
    if (g_chip.on) {
        s.msaa_samples = static_cast<int>(g_chip.samples);
        s.msaa_renderbuffers = false;
        s.scene_foveated = g_chip.fov_on ? 1 : 0;
    }
    std::snprintf(s.msaa_chip_why, sizeof s.msaa_chip_why, "%s", g_chip.why);
    s.colour_blits_saved = g_chip.colour_blits_saved;
    // 0.6.9 (scene_fov)
    s.scene_fov_option = g_chip.fov_want.load();
    std::snprintf(s.scene_fov_why, sizeof s.scene_fov_why, "%s", g_chip.fov_why);
    // 1.0.1 (item 25): whether the graphics chip offers foveation at all (asked as the first eye's pass is foveated)
    s.fov_offered = !g_fov.checked ? -1
                    : (g_fov.fb_config != nullptr && g_fov.fb_params != nullptr) || g_fov.tex_params != nullptr ? 1 : 0;
    return s;
}

}  // namespace tvr::glx
