// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.0: smoother motion (Application SpaceWarp, XR_FB_space_warp). The game runs its own code 20 to 30 ms
// a frame on a Quest 3, so it cannot draw 72 new pictures a second. With this the game draws every other one (36 a
// second, which its step fits in) and the headset makes the ones between from the last picture, its depth and how each
// pixel moved: 72 a second in the eyes, the head's own movement always at the full rate.
//
// What this file gives the headset: an eye's motion image (GL_RGBA16F: each pixel's place in NDC this frame less the
// last frame's, as last frame's eye saw it: the head's own movement IN, as Meta's XrSpaceWarp sample does with its
// prevViewProjection; 0.6.1, session 19: 0.6.0 left the head out, so the headset took every head turn for the world
// moving against it: smearing and judder) and its depth, plus how the room moved through the game's world since the last
// frame (appSpaceDeltaPose = inverse(last frame's room in the world) * this frame's: the running, swinging and turning,
// which 0.6.0 gave as none). The world's motion comes from the two frames' cameras and the scene's depth; Spider-Man's
// own arms, legs and body from where his limbs were last frame (they move with the player, not with the world).
#pragma once

#include "core/mat.h"
#include "gl/object_draws.h"
#include "vr/web_strand.h"
#include "xr.h"

#include <vector>

namespace tvr {

// What one frame was drawn from.
struct WarpView {
    bool valid = false;
    long frame = -1;           // the port's frame count
    int kind = 0;              // third person 0, first person 1, a cutscene around him 2 (0.6.2): a change is a cut
    long anchor = 0;           // the recentre it belongs to: a change is a cut
    Mat4 world_to_base;        // the game's world to the base head's camera space (the game's view axes and units)
    Mat4 base_to_clip[2];      // that space to each eye's clip space (as the scene was drawn)
    // 0.6.6: the projection at the end of it (the frustum and the columns handed to the eye): the frustum is not the same
    // every frame any more (gl/scene_size.h SpareView). Not valid: each frame's is the same (each eye's own field of view).
    bool lens_valid = false;
    Mat4 lens[2];
    float axis[3] = {1, 1, -1};  // the view axes against tracking's (x right, y up, z back): signs
    quest::Pose base;          // the base head in the room
    float scale = 100;         // game units in a metre
    float near_m = 0, far_m = 0;  // what depth 0 and 1 stand for
    bool flipped = false;      // the scene is upside down against the eye's picture
    quest::Pose anchor_pose;   // the room's (the recentre's) frame in the headset's space: room = anchor^-1 * space
};

// A part of his body, a capsule in the game's world: drawn pixels inside it move as it does.
struct WarpLimb {
    float a[3] = {}, b[3] = {};
    float radius = 0;
};
constexpr int kWarpLimbs = 22;  // (16 of his body; 1.0.1 item 104: 6 of a cape, gl_layer.h cape_limbs)
struct WarpBody {
    bool valid = false;
    int count = 0;             // the same parts in the same order each frame
    WarpLimb limb[kWarpLimbs];
};

// 0.6.5 (session 26, the owner: "his body warps and stretches now and then"): a pixel within a limb's radius moves as
// the limb; from there out to kWarpReach times it, eased (smoothstep) to the world's motion; past it, the world's. The
// limbs (gl/skin_ik warp_limbs) hold his whole mesh within 1.11 times their radius.
constexpr float kWarpReach = 1.5f;

// The frame's motion, ready for the shader (pure math: tests/space_warp_test.cpp).
struct WarpMotion {
    bool cut = false;          // the motion says nothing: the headset makes no frame from it
    bool lens_cut = false;     // ... for another frustum than last frame's alone (warp_lens_moved)
    Mat4 back[2];              // an eye's clip space now to last frame's eye's clip space of the same still place
    Mat4 to_base[2];           // an eye's clip space to the base space (the shader finds his limbs there)
    Mat4 to_then[2];           // an eye's clip space now to LAST frame's base space (a still place)
    Mat4 clip_then[2];         // last frame's base space to that eye's clip space then
    bool delta_valid = false;  // `delta`: this frame's room (the headset's space) to last frame's, for the same place of
    quest::Pose delta;         // the game's world, metres (appSpaceDeltaPose); identity when the room stood still
    // His limbs (0.6.5: in THIS frame's base space, and each end's own movement against the eyes): a pixel at base place p
    // near limb i was, last frame, at p + mix(da, db, t) in last frame's base space (t its place along the limb). A limb
    // carried by the eyes (his body in first person, whatever the swing does) has no shift at all, so a limb with no last
    // frame (the parts' count changed, the first frame of his body) or one that leapt more than 0.9 m against the eyes
    // in a frame (a snap: a cut for that limb, not a smear) is given none: it moves with the eyes. 0.6.4 used last
    // frame's base space and took a leaping limb as the world.
    int limbs = 0;
    int limbs_with_eyes = 0;   // of them, given no movement of their own (no last frame, or a leap)
    float limb_a[kWarpLimbs][4] = {}, limb_b[kWarpLimbs][4] = {};    // this frame's base space; a.w the radius, b.w 1 / |ab|^2
    float limb_da[kWarpLimbs][4] = {}, limb_db[kWarpLimbs][4] = {};  // where each end was (last frame's base space), less where it is
    float bound[4] = {};       // a ball (this frame's base space) holding every limb out to kWarpReach: past it, the world
    // 0.6.9 cars and people (warp_objects): the game's world to an eye's clip space now (as the scene was drawn: base_to_clip
    // * world_to_base), and to last frame's eye's clip space of the same still place through this frame's field of view
    // (clip_then * last frame's world_to_base = back * obj_now): a thing at p now that was at q is drawn at obj_now p and
    // was at obj_then q. Not valid on a cut.
    bool obj_valid = false;
    Mat4 obj_now[2], obj_then[2];
};
WarpMotion warp_motion(const WarpView& then, const WarpView& now, const WarpBody& body_then, const WarpBody& body_now);

// 0.6.5: the shader's work (space_warp.cpp kFs), the same steps in C++ for the tests. warp_sample: one depth sample of an
// eye at NDC (x, y) (the scene's own, y as its depth copy has it) and depth d (0 near, 1 far): its motion as the motion
// image holds it (x, y in the eye's picture, z the headset's depth way round) and how much it moved as his body (0..1).
struct WarpSample {
    float motion[3] = {};
    float body = 0;
    float depth = 1;           // the depth sample it came from
};
WarpSample warp_sample(const WarpMotion& m, int eye, float x, float y, float d, bool flipped);
// warp_pixel: one pixel of a motion image `w` x `h` (its centre at frag_x, frag_y, as gl_FragCoord), the depth copy read
// by `depth(ctx, u, v)` (texture places 0..1). A pixel not on his body whose corners touch it takes the nearest such
// corner's motion and depth (his limbs' edges are his: the depth copy and the motion image are coarser than the picture).
using WarpDepth = float (*)(void* ctx, float u, float v);
// 1.0.1 (item 107, option warp_edges): `edges` kWarpEdgeNearer: a dot of the still world one of whose corners is that much
// nearer (its nearness, 1 - depth, which goes as one through the distance) takes the nearest corner's motion and depth: thin
// things and edges move as themselves, not with what is behind them; 0: 1.0.0's way (its own look alone).
constexpr float kWarpEdgeNearer = 1.1f;
WarpSample warp_pixel(const WarpMotion& m, int eye, float frag_x, float frag_y, float w, float h, bool flipped,
                      WarpDepth depth, void* ctx, float edges = 0);

// 0.6.5 (session 25's eyes' areas): the scene drawn once for both eyes and each eye handed only its columns x0..x1 (dots,
// one past the last) of a `width` dots wide picture; its depth copy is of the same columns. base_to_clip for the
// whole picture, made to give NDC across those columns (x -1 at column x0, +1 at x1).
Mat4 warp_columns(const Mat4& base_to_clip, int x0, int x1, int width);

// 0.6.6: this frame's frustum (or the columns handed over) is another than last frame's by more than a few dots at an edge
// (gl/scene_size.h SpareView's two steps): a cut. The headset gets a motion image of nothing, no movement of the room and
// the skip flag: it makes no frame from it (it shows the picture itself, turned to the head) and keeps its half rate, which
// giving it nothing at all would end. Under it (rounding): the lens in WarpView takes it out of the motion.
bool warp_lens_moved(const WarpView& then, const WarpView& now);

// 0.6.8 his webs (the owner: "cars, people and his webs judder"): the port's own strands (vr/web_strand.h), which the
// overlay draws over each eye's picture after the scene, are in no depth copy: until 0.6.7 a web's pixels got the motion
// and the depth of whatever lay behind them (far buildings, the sky), so in the headset's made frames the web at his hand
// moved as if far off. Now each strand is drawn into the motion image too, where the overlay drew it (hidden where the
// scene is nearer by the same 3 cm + 1%), with its own depth and its own movement: each step of its line now less the
// same step of last frame's strand, seen from last frame's eye through this frame's field of view (as the world's motion
// is, 0.6.6). The rest of the motion image is left as it was, dot for dot.
// The game's depth rows the overlay hides the webs by (overlay.h DepthSpace: the same values, the same flips).
struct WarpDepthRows {
    bool valid = false;
    float p22 = 0, p23 = 0, p32 = 0, p33 = 0;
    float forward = -1;        // the game's view forward axis
    float scale = 100;         // game units in a metre
    bool flip_x = false, flip_y = false;  // the depth copy lies the other way round in x, y against the eye's picture
};
// What the overlay drew the webs from this frame (tasm2vr.cpp, after the eyes' pictures).
struct WarpWebs {
    bool valid = false;        // the eyes below are the ones the pictures were drawn from
    bool drawn = false;        // the overlay draws strands (its program; false: none in the motion either)
    void (*mask)(int w, int h, int eye) = nullptr;  // 1.0.1 (item 57): his worn mask, still against the head; null: none
    void (*props)(int w, int h, int eye) = nullptr;  // 1.0.1 (item 78): the port's own solid things (vr/props_play.inl); null: none
#define TVR_WARP_MARKS 1
    void (*marks)(int w, int h, int eye) = nullptr;  // 1.0.1 (item 59 B): the fight's prompts (Overlay::draw_marks_motion)
    WebStrand web[2];          // the room (tracking), metres: the strands the overlay drew this frame (OverlayFrame::web)
    quest::Pose eye[2];        // each eye's picture's view, and its field of view (left, right, up, down; radians)
    float fov[2][4] = {};
    WarpDepthRows depth;
};
// One corner of a strand's ribbon in an eye's motion image (a triangle strip of kWarpWebCorners, as build_strand's).
struct WarpWebCorner {
    float clip[4] = {};        // where: this eye's picture (upright), as the overlay drew it (z 0, w metres ahead)
    float motion[3] = {};      // its step's NDC now less then (x, y as the picture is up; z the headset's depth way round)
    float ahead = 0;           // its step's metres ahead of the eye (the overlay's hide rule; its depth)
};
// (0.6.8 rev48, the merge with swing44's web_strand.h: build_strand gives the line, kStrandLine corners, then the splat
// where a web sticks; only the line goes into the motion: the splat lies on the wall it sticks to (0.05 to 0.3 m off
// it), whose own motion and depth the world's pass already gives, and it is drawn only once the web is wholly out)
constexpr int kWarpWebCorners = kStrandLine;
constexpr float kWarpWebSolid = 0.5f;      // fading out under this: the scene behind it shows more than it does: not drawn
constexpr float kWarpWebHandJump = 0.9f;   // the hand's end moved further in a frame (or 25% of the line): another web
constexpr float kWarpWebTurnCos = 0.9397f; // or the line turned by more than 20 degrees
constexpr float kWarpWebShorter = 0.6f;    // or it is shorter than 60% of last frame's (a new shot starts at the wrist)
// Last frame's strand of a hand is this frame's, moved on (not a new shot): both on, the rules above.
bool warp_web_paired(const WebStrand& then, const WebStrand& now);
// The game's window depth (0 near, 1 far) of a place `ahead` metres along the view, by the rows; -1: not known.
float warp_web_depth(const WarpDepthRows& rows, float ahead);
// A strand's corners for one eye (its pose and field of view now, a motion image `height` dots tall: never thinner than
// 1.6 of them): 0 when there is nothing to draw (off, wholly behind the eye, fading out). `then`: last frame's strand of
// that hand when paired, else null (taken as still in the room: this frame's strand from last frame's eye); `eye_then`:
// last frame's view of that eye, null when there was none (no movement in the picture at all).
int warp_web_corners(const WebStrand& now, const WebStrand* then, const quest::Pose& eye_now, const quest::Pose* eye_then,
                     const float fov[4], int height, const WarpDepthRows& rows, WarpWebCorner* out);

// 0.6.9 cars and people (warp_objects; the owner: "cars, people and his webs judder"): until 0.6.8 every pixel but his own
// body's and his webs' moved as the still world in the headset's made frames, so a car driving by or a person walking was
// dragged with the world behind it and stepped back at each real frame: judder. Now the game's draws of things that move
// by themselves (gl/object_draws.h, kept by the GL layer) are matched to last frame's draw of the same thing and drawn
// again into the motion image with their own movement, where the scene's depth shows them.
// The match: last frame's draw with the same key (program, buffers, offsets, count) whose place is the nearest, within
// kWarpObjReach metres, and the next nearest of that key more than kWarpObjApart times as far; and this frame's draw is
// the nearest of its key to that one (both ways). Anything else (new, ambiguous, leapt) is left as now: still in the world.
constexpr float kWarpObjReach = 1.5f;
constexpr float kWarpObjApart = 3.0f;
constexpr float kWarpObjSame = 0.01f;       // metres: two of last frame's draws this near are one thing drawn twice
constexpr int kWarpObjMostDraws = 160;      // drawn again a frame at most, the nearest the eyes first ...
constexpr long kWarpObjMostIndices = 400000;  // ... their vertices at most (each eye)
constexpr int kWarpObjMostSkinned = 96;     // ... of them skinned at most (their palettes go to the GPU each frame)
struct WarpObjPick {
    int now = -1, then = -1;   // this frame's draw and last frame's
    float away = 0;            // from the eyes (game units): the nearest first
};
struct WarpObjCounts {
    int seen = 0;              // this frame's draws
    int matched = 0;           // of them, last frame's draw of the same thing found
    int moved = 0;             // of those, moved since (still ones: the world's motion is theirs already)
    int picked = 0;            // drawn again
    int ambiguous = 0;         // another of the same kind too near to tell them apart (still, as before)
    int unmatched = 0;         // none of its kind last frame, or none near enough (new, or leapt)
    int capped = 0;            // moved but past the caps (still)
};
// Its matrices (its world, or any of its palette's) differ from last frame's: it moved.
bool warp_obj_moved(const ObjDraw& then, const float* then_bones, const ObjDraw& now, const float* now_bones);
// This frame's draws against last frame's (their palettes in *_bones); `eye`: the eyes' place in the world (the nearest
// first), `scale`: game units in a metre. Writes at most kWarpObjMostDraws picks (moved, matched, within the caps) to
// `out`, the nearest first; returns how many.
int warp_match_objects(const ObjDraw* then, int n_then, const float* then_bones, const ObjDraw* now, int n_now,
                       const float* now_bones, float scale, const float eye[3], WarpObjPick* out, WarpObjCounts& counts);
// The motion pass's vertex and pixel (space_warp.cpp kObjVs/kObjFs) in C++ for the tests: a vertex (position, its slots
// and weights) of a matched draw: its clip place now and then in eye `eye`'s clip space (the scene's way up).
void warp_obj_vertex(const WarpMotion& m, int eye, const ObjDraw& now, const float* now_bones, const ObjDraw& then,
                     const float* then_bones, const float pos[3], const float slots[4], const float weights[4],
                     float clip_now[4], float clip_then[4]);
// ... and what the motion image holds there (x, y in the eye's picture's way up, z the headset's way round); false: no
// motion (behind an eye now or then).
bool warp_obj_motion(const float clip_now[4], const float clip_then[4], bool flipped, float motion[3]);

// 0.6.5 SpaceWarp "by itself" (Auto): on when the game's frames take more than 92% of a display's time (their mean over
// about a second) for a second; off only after kAutoHoldOn seconds on AND kAutoLowFor seconds in a row under 70%; not on
// again for 5 s after. 0.6.4 went off after 5 s on as soon as the mean dipped under 70%, and its first sample was not
// capped (the log's "823.9 ms": a load's hitch).
struct WarpAuto {
    static constexpr double kAutoHoldOn = 20.0, kAutoLowFor = 5.0;
    bool on = false;
    double since = -1, mean = 0, low_since = -1;
    // 0 no change, 1 switched on, 2 switched off
    int step(double now, double work_seconds, double period_seconds);
    void reset() { *this = WarpAuto{}; }
};

// 0.6.9 cars and people: what the motion did with them since the last call (the log)
struct WarpObjStats {
    long frames = 0;           // frames given with things' own motion in them
    long seen = 0, matched = 0, moved = 0, drawn = 0, ambiguous = 0, unmatched = 0, capped = 0;  // WarpObjCounts, summed
    long left_written = 0, left_other = 0;  // the GL layer's: buffers written lately, another camera's (shadows, mirrors)
    long left_many = 0;        // the GL layer's: past its own caps (draws or palettes a frame)
    bool on = false;           // the option (the last frame's)
    bool failed = false;       // its pass failed: off for the run (0.6.8's way)
};

// 1.0.1 (item 107): the room's own step through the game's world in a picture, at the head (vr/warp_jump.h).
struct WarpStep {
    bool known = false;
    quest::Vec3 step{0, 0, 0};  // metres, the headset's space
    float deg = 0;
};
struct WarpJump {
    WarpStep last;
    // This picture's motion as warp_motion gave it: kCutStep, kCutTurn, or -1 (none; also where it is a cut already).
    int look(const WarpMotion& m, const WarpView& now);
};

class SpaceWarp {
public:
    // Should the headset make every other frame now? `mode` 0 off, 1 on, 2 by itself: on while the game's frames take
    // longer than a display's time, off again when they would fit. Once a frame, in 3D play.
    bool wanted(int mode, bool play, double now, double work_seconds, double period_seconds);
    // After the eyes' pictures, before finish_frame: both eyes' motion and depth to the headset. `fresh` false: the
    // game drew nothing this frame (the last motion again). `webs` (0.6.8): the port's strands the overlay drew this
    // frame and the eyes it drew them from (null: none).
    // `objects` (0.6.9, warp_objects): the game's draws of things that move by themselves this frame (gl_layer
    // object_frame); null: the option off (none drawn again, nothing kept: 0.6.8's way).
    void frame(quest::Headset& headset, const WarpView& now, const WarpBody& body, const unsigned depth[2], bool fresh,
               const WarpWebs* webs = nullptr, const ObjFrame* objects = nullptr);
    // 1.0.1 (item 107): the option warp_edges, from the next frame's motion on.
    void set_edges(bool on) { m_edges = on; }
    // No motion this frame (menus, the big screen, the option off).
    void none();
    void reset();              // the GL context was remade
    bool given() const { return m_given; }
    long frames() { const long n = m_frames; m_frames = 0; return n; }  // since the last call (the log)
    long cuts() { const long n = m_cuts; m_cuts = 0; return n; }
    long lens_changes() { const long n = m_lens; m_lens = 0; return n; }  // frames marked for another frustum (the log)
    // 1.0.1 (item 107, vr/warp_jump.h): why pictures were marked since the last call (WarpCutWhy), and those the game drew
    // nothing in (the last motion again, marked too) (the log)
    struct CutsWhy {
        long by[7] = {}, again = 0;
    };
    CutsWhy cuts_why() { const CutsWhy c = m_cuts_why; m_cuts_why = CutsWhy{}; return c; }
    // 0.6.1: frames given with the room's movement (appSpaceDeltaPose), and its largest step (metres, degrees), since
    // the last call (the log)
    long moved_frames(float& most_m, float& most_deg) {
        const long n = m_moved;
        most_m = m_moved_most_m;
        most_deg = m_moved_most_deg;
        m_moved = 0;
        m_moved_most_m = m_moved_most_deg = 0;
        return n;
    }
    // 0.6.5: frames given with his body's parts in the motion since the last call, how many parts the last had, and how
    // many part-frames moved with the eyes (no last frame, or a leap) (the log)
    long body_frames(int& parts, long& with_eyes) {
        const long n = m_body_frames;
        parts = m_body_parts;
        with_eyes = m_body_eyes;
        m_body_frames = m_body_eyes = 0;
        m_body_parts = 0;
        return n;
    }
    // 0.6.8: frames given with his webs in the motion since the last call, and of their strands (each eye) how many
    // moved on from last frame's and how many were taken as still in the room (a new shot) (the log)
    long web_frames(long& moved_on, long& still) {
        const long n = m_web_frames;
        moved_on = m_web_moved;
        still = m_web_still;
        m_web_frames = m_web_moved = m_web_still = 0;
        return n;
    }
    // 0.6.9: cars and people since the last call (the log)
    WarpObjStats object_stats() {
        WarpObjStats s = m_obj_stats;
        s.failed = m_obj_failed;
        m_obj_stats = WarpObjStats{};
        m_obj_stats.on = s.on;
        return s;
    }

private:
    bool ensure();
    bool ensure_objects();
    bool draw(const quest::MotionTarget& target, unsigned depth, const WarpMotion& m, int eye, bool flipped,
              const int webs[2], int objects = 0);
    void draw_webs(const quest::MotionTarget& target, int eye, const int webs[2]);
    void draw_objects(const quest::MotionTarget& target, const WarpMotion& m, int eye, bool flipped, int n);
    int pick_objects(const WarpView& now, const WarpMotion& m, const ObjFrame& objects);
    void keep_objects(const ObjFrame* objects);
    float m_obj_range[2] = {0, 0};  // this frame's: what depth 0 and 1 stand for (metres)
    // 0.6.9 cars and people: last frame's draws and palettes, this frame's picks, what draws them (none until asked)
    std::vector<ObjDraw> m_obj_then;
    std::vector<float> m_obj_then_bones;
    long m_obj_then_frame = -10;
    long m_obj_skipped = 0;  // frames the game drew nothing in since (the world's m_then stays: so do they)
    WarpObjPick m_obj_pick[kWarpObjMostDraws];
    int m_obj_slot[kWarpObjMostDraws] = {};  // a skinned pick's palettes' place in this frame's part of the buffer
    unsigned m_obj_prog = 0, m_obj_vao = 0, m_obj_ubo = 0;
    long m_obj_slot_bytes = 0;
    int m_obj_ring = 0;
    bool m_obj_failed = false;
    int m_obj_checks = 0;
    bool m_obj_check_now = false;  // (this frame: their pass looks at its GL errors)
    unsigned m_obj_error = 0;      // (the first it saw)
    long m_obj_draw_frames = 0;
    bool m_obj_told = false;
    int m_u_obj_now = -1, m_u_obj_then = -1, m_u_obj_wnow = -1, m_u_obj_wthen = -1, m_u_obj_mask = -1, m_u_obj_skin = -1,
        m_u_obj_flip = -1, m_u_obj_size = -1, m_u_obj_range = -1;
    const ObjFrame* m_obj_frame = nullptr;  // (inside frame() only: this frame's draws)
    WarpObjStats m_obj_stats;
    WarpView m_then;
    WarpBody m_body_then;
    // 0.6.8 his webs: last frame's (with m_then), this eye's corners now, and what draws them (none until a web)
    WarpWebs m_webs_then;
    WarpWebCorner m_web_corner[2][kWarpWebCorners];
    WarpDepthRows m_web_rows;
    unsigned m_web_prog = 0, m_web_vao = 0, m_web_vbo = 0;
    int m_web_ring = 0;
    bool m_web_failed = false;
    int m_u_web_rows = -1, m_u_web_view = -1, m_u_web_turn = -1;
    void (*m_mask)(int w, int h, int eye) = nullptr;  // 1.0.1 (item 57): this frame's
    void (*m_props)(int w, int h, int eye) = nullptr;  // 1.0.1 (item 78)
    void (*m_marks)(int w, int h, int eye) = nullptr;  // 1.0.1 (item 59 B)
    long m_web_frames = 0, m_web_moved = 0, m_web_still = 0;
    bool m_given = false;
    bool m_failed = false;
    unsigned m_prog = 0, m_vao = 0, m_fbo = 0, m_sampler = 0;
    int m_u_back = -1, m_u_base = -1, m_u_flip = -1, m_u_count = -1, m_u_a = -1, m_u_b = -1, m_u_da = -1, m_u_db = -1,
        m_u_clip = -1, m_u_size = -1, m_u_bound = -1, m_u_edges = -1;
    bool m_edges = false;     // 1.0.1 (item 107)
    Mat4 m_clip[2];
    WarpAuto m_auto;
    long m_body_frames = 0, m_body_eyes = 0;
    int m_body_parts = 0;
    long m_frames = 0, m_cuts = 0, m_lens = 0;
    CutsWhy m_cuts_why;       // 1.0.1 (item 107)
    WarpJump m_jump;          // 1.0.1 (item 107): the room's step one picture before (vr/warp_jump.h)
    long m_moved = 0;
    float m_moved_most_m = 0, m_moved_most_deg = 0;
};

}  // namespace tvr
