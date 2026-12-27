// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: what the port draws over the game's picture in each eye, after it is copied there:
//  - no hands of its own (0.5.0: the hands are Spider-Man's own, on his skeleton: gl/skin_ik): the touch, which keeps
//    them out of what the game drew (Half-Life: Alyx's way; SH3 Quest VR's sh3vr_body.cpp "the surfaces at each hand"):
//    a ring of depth points round each hand, the points on his own body left out, is fitted with a plane (an edge or a
//    corner as two); his palm rests on them 4 mm off, never in them (a hand pushed into a wall slides along it), each
//    finger is stopped on them or curls on over them, and the controller ticks on the first touch;
//  - the comfort vignette (the view narrowed while the camera moves or turns fast; off unless chosen) and the snap
//    turn's blink.
// The touch reads the left eye's depth the game drew (gl_layer's target_depth: a copy at half the game's size, as the
// scene's framebuffer has it), a frame or two behind through a pixel buffer, so the game's frame never waits for it.
// What it moves: touch_adjust's hand comes back with its grip moved out of the surfaces and its curls changed; tasm2vr
// puts Spider-Man's own hand there (glove_frame -> gl/skin_ik's wrist, fingers, back and curls: arm_targets).
// Robust: no depth, no answer, a bad fit or a value that is not finite leaves the hand as tracked (eased back to it).
#pragma once

#include "core/mat.h"
#include "vr/combat_marks.h"  // 1.0.1 (item 51)
#include "vr/touch_ease.h"
#include "vr/web_strand.h"
#include "vr/web_swing.h"
#include "xr.h"

namespace tvr {

struct HandInput {
    bool valid = false;
    quest::Pose grip;          // tracking
    float curl[5] = {};        // thumb, first, middle, ring, little: 0 open (his skin's rest), 1 a fist; below 0 bent
                               // back (touch_adjust gives that only after set_back_bend)
    bool point = false;        // the thwip's straight first finger (and little finger out: the web-shooter pose)
};

// A part of Spider-Man's own body as the game drew it (tracking, metres): what the depth shows there is him, not a
// wall. The touch adds his hands (as touch_adjust left them) and guesses his forearms, upper arms, trunk and legs from
// the eyes; a frame may add more (OverlayFrame::body).
struct BodyCapsule {
    quest::Vec3 a, b;
    float r = 0;
};
constexpr int kBodyCapsuleMax = 16;

// Where the game's depth (the left eye's target) stands in the room, for the touch.
struct DepthSpace {
    bool valid = false;
    quest::Pose eye;           // the left eye that frame (tracking)
    float fov[4] = {};         // left, right, up, down (radians)
    float p22 = 0, p23 = 0, p32 = 0, p33 = 0;  // the game's depth rows
    float forward = -1;        // the game's view forward axis (gl_layer Camera)
    float scale = 100;         // game units in a metre
    unsigned depth_texture = 0;  // gl_layer's target_depth (any size: it is read by its 0..1 places)
    // 0.6.0: the copy is as the scene's framebuffer has it, in the game's clip space: upside down against the eye's
    // picture where the game's projection flips y (g_proj_y < 0), mirrored where it flips x (-forward * g_proj_y < 0;
    // eye_correction's sx). Probes are read at v = 1 - v, u = 1 - u then.
    bool flip_y = false;
    bool flip_x = false;
};

// 0.6.0: where the room (tracking, metres) lay in the game's world (game units) this frame: world = lin * room + t, lin
// = scale * an orthonormal matrix (row-major; a mirror allowed). First person, his body carries the world past the
// player: the touch keeps the surfaces it found where the world has them (a wall he runs at comes nearer as he does,
// not a frame or two late). Not valid (third person): the surfaces stay where they were found in the room.
struct WorldFromRoom {
    bool valid = false;
    float lin[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    float t[3] = {0, 0, 0};
    float scale = 1;
};

// 0.6.6 (stereo39): the vignette's ring in a picture of field of view `fov` (left, right, up, down; radians): `span` the
// picture's tangents (left, right, down, up: its texture's 0..1 across and up), `ring` the ring's middle (tangents across,
// up) and its reach (tangents). reach 0 (or a field of view that is not one): the picture's own middle and edges.
inline void vignette_ring(const float fov[4], const float reach[2], float span[4], float ring[4]) {
    const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
    const bool fine = std::isfinite(tl) && std::isfinite(tr) && std::isfinite(tu) && std::isfinite(td) && tr - tl > 1e-3f &&
                      tu - td > 1e-3f;
    span[0] = fine ? tl : 0.0f, span[1] = fine ? tr : 1.0f, span[2] = fine ? td : 0.0f, span[3] = fine ? tu : 1.0f;
    ring[0] = 0.5f * (span[0] + span[1]), ring[1] = 0.5f * (span[2] + span[3]);
    ring[2] = 0.5f * (span[1] - span[0]), ring[3] = 0.5f * (span[3] - span[2]);
    if (fine && std::isfinite(reach[0]) && std::isfinite(reach[1]) && reach[0] > 0.01f && reach[1] > 0.01f) {
        ring[0] = ring[1] = 0.0f;
        ring[2] = reach[0], ring[3] = reach[1];
    }
}

struct OverlayFrame {
    HandInput hand[2];         // the hands as tracked
    bool touch = true;         // stop them at what the game drew
    float vignette = 0;        // 0 none .. 1 the edges closed in
    float blink = 0;           // 0 none .. 1 black (the snap turn)
    // 0.6.6 (stereo39): the vignette's ring about the view's forward, its reach as tangents across and up and down: the
    // same ring in both eyes (each eye's picture is only its own columns now: their middles are not one direction). 0:
    // about the picture's own middle, out to its edges (until 0.6.5).
    float vignette_reach[2] = {0, 0};
    DepthSpace depth;
    // more of his body as drawn this frame (tracking; optional: his arms from the IK's joints, say)
    BodyCapsule body[kBodyCapsuleMax];
    int body_count = 0;
    WorldFromRoom world;       // 0.6.0: first person, the room in the game's world this frame
    unsigned silk_rgb = 0xffffff;
    float silk_sheen = 0.0f;   // 1.0.1 (item 87, character_web.h): the wet shine of a black web; 0: none, as before
    bool cable = false;        // 1.0.1 (item 104, vr/grapple.h): the strands are steel cable
    WebStrand web[2];          // 0.6.3: his web from each hand, drawn in both eyes
    // 1.0.1 (item 51, combat_marks.h): the fight's prompts on the enemies (arrows, strike circles, counter cues), both eyes
    CombatMark marks[kCombatMarksMax];
    int mark_count = 0;
    CombatMark blood[kBloodMarksMax];  // 1.0.1 (item 73, people_blood.h): a bite's splash, both eyes
    int blood_count = 0;
    // 1.0.1 (item 57): his mask, over the webs and under the fight's prompts and the vignette (vr/mask_play.inl); null: none
    void (*mask)(unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4], int which) = nullptr;
    // 1.0.1 (item 78, vr/props_play.inl): the port's own solid things (a pistol), over the webs and under his mask; null: none
    void (*props)(unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4], int which) = nullptr;
    unsigned eye_depth[2] = {0, 0};  // the scene's depth of each eye (0: the strand is drawn over everything)
    // 0.6.4 Physics swinging: a web just shot from each hand (tracking, metres; `id` the shot's number): where along it
    // the scene's depth shows a surface (web_swing.h RayAnswer, Overlay::web_answer a frame or two later). Asked while
    // `on`, with or without the touch; its points go before the hands' rings.
    struct WebRay {
        bool on = false;
        int id = 0;
        quest::Vec3 from, dir;
        float lo = 0;             // metres along it: the whole way (0 .. kWebReach), or the stretch a first answer gave
        float range = kWebReach;
    } web_ray[2];
};

// 0.6.0: the touch's work for the log (tasm2vr's 10 s line), since clear_stats; each hand [0] left, [1] right.
struct OverlayStats {
    long answers = 0;                    // probe sets read back
    long asked[2] = {}, seen[2] = {}, nothing[2] = {}, own[2] = {}, far[2] = {};  // probe points: asked; a surface at
                                         // the hand; nothing drawn; his own body; a surface past the hand's reach
    long fits[2] = {}, edges[2] = {}, implied[2] = {}, corners[2] = {}, none[2] = {};  // what each answer found
    long frames[2] = {}, touching[2] = {};  // frames the hand was tracked / touched a surface
    double push_sum[2] = {};             // metres the hand was held out of a surface, over the touching frames
    float push_most[2] = {};
    long carried = 0, cuts = 0;          // frames the kept surfaces moved with the world; dropped at a jump of it
    float carried_most = 0;              // metres the world carried them in one frame (the most)
    // 0.6.5: the surfaces' say changing under a hand (PushEase): how often by over 1 cm, the most, and the seconds each
    // such change took to be nine tenths gone; a deep one shown by one answer only and never taken; answers with no
    // surface ridden out
    long eased[2] = {}, unsure[2] = {}, ridden[2] = {};
    float eased_most[2] = {};
    double eased_sum[2] = {};
    long eased_done[2] = {};
    float depth_near = 0, depth_far = 0; // metres: the game's depth range at the last answer (its precision near)
    int body_given = 0;                  // his limbs the frame gave (the IK's), the last frame
};

// What the hands touched (for haptics).
struct OverlayTouch {
    bool touching[2] = {false, false};
    bool started[2] = {false, false};
};

// The first finger's tip of the hand at `grip` (tracking), its curl as given: the phone's poke.
quest::Vec3 index_tip(const quest::Pose& grip, bool left, float curl, float size = 1.0f);  // size: his hand's (100 / world scale)

// The hand at `grip` (tracking): its wrist, the way its fingers point and out of the back of the hand (unit): where
// Spider-Man's own hand is put (skin_ik's targets).
void glove_frame(const quest::Pose& grip, bool left, quest::Vec3& wrist, quest::Vec3& fingers, quest::Vec3& back);

// 1.0.1 (item 66) How far that hand is turned back from square to the controller's handle (degrees; 0 as 1.0.0, up is more):
// all of the above and the touch go by it from the next call on. hand_lean_toward: eased to what is wanted (the hand that
// holds the phone goes to 0: its grip on it was made square, and is kept).
inline constexpr float kHandLeanMost = 35.0f, kHandLeanTurn = 60.0f;  // degrees; degrees a second
void hand_lean(bool left, float degrees);
float hand_lean_toward(float now_degrees, float wanted, float dt);

class Overlay {
public:
    // The game's GL thread, once a frame before the eyes are drawn: the touch's answers read (the surfaces at each
    // hand fitted again) and whether each hand touches one (for the haptics). The frame's hands are left as they are.
    OverlayTouch prepare(OverlayFrame& frame, double now);
    // One eye: `texture` the eye's swapchain picture (GL_TEXTURE_2D, w x h), `eye` and `fov` its view.
    void draw_eye(const OverlayFrame& frame, unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4],
                  int which = 0);
    // After both eyes: queue this frame's depth probes.
    void probe(const OverlayFrame& frame);
    // 0.6.8: draw_eye draws his webs (build_strand) when there are some: its program is ready (SpaceWarp's motion of them)
    bool draws_webs() const { return m_ready && m_web_prog != 0; }
    // 1.0.1 (item 59 B): this frame's prompts into eye `which`'s motion image (bound, w x h dots, its depth test always passing),
    // where draw_eye drew them, with their own movement since the last call's and their own depth. Eye 0 first, then eye 1.
    bool draws_marks() const { return m_ready && m_mark_move != 0; }
    void draw_marks_motion(const OverlayFrame& frame, int w, int h, const quest::Pose& eye, const float fov[4], int which);
    void marks_motion(long& moved, long& fresh) {  // (prompts in an eye since the last call: moved on, new)
        moved = m_marks_moved, fresh = m_marks_fresh;
        m_marks_moved = m_marks_fresh = 0;
    }
    // Before the game's frame: hand `h` (as tracked) kept out of the surfaces it is at: its grip moved out of them, its
    // fingers stopped on them or curled over them. Once a frame for each hand; what it gives goes to the IK.
    // `dt` the seconds since the last frame. `held` (0.6.5): the hand's place is the world's already (a hold on a wall):
    // no surface is asked, and what was still drawn of one is let go as ever.
    void touch_adjust(int h, HandInput& hand, float dt = 1.0f / 72.0f, bool held = false);
    // The least curl the skin draws (0, the default: it never bends a finger back; a skin that bends them back: about
    // -0.3 lets his palm lie flat, his fingers being bent about 40 degrees at rest). Clamped to -0.5 .. 0.
    void set_back_bend(float least);
    // The GL context was remade: everything again.
    void reset();

    // ---- the touch's work without GL (prepare and probe run it; tests/overlay_touch_test.cpp drives it with made-up
    // depth). begin: the frame's start, before take (the touch on or off, the kept surfaces a frame older, the report
    // for the haptics). ask: this frame's probes into set `slot` (0..kSets-1): their places in the depth texture (u, v
    // 0..1 as the texture has them, the flips applied); returns how many. take: set `slot`'s answer, the window depths
    // (0..1; 1 nothing drawn) in the order asked.
    static constexpr int kProbeMax = 64;
    static constexpr int kSets = 3;
    static constexpr int kWebProbes = 12;  // 0.6.4: points along a web's shot (each hand's; the rings get the rest)
    OverlayTouch begin(const OverlayFrame& frame);
    int ask(int slot, const OverlayFrame& frame, float uv[][2]);
    void take(int slot, const float* depth);
    // 0.6.4: the last answer along hand h's web shot (OverlayFrame::web_ray): false while none has come for it since
    // the last call; `id` the shot's number as asked.
    bool web_answer(int h, int& id, RayAnswer& out);

    // ---- the touch's own types (public for the unnamed helpers in overlay.cpp and for the tests)
    static constexpr int kSupportMost = 24;
    struct Plane {
        quest::Vec3 at, n;  // a point on it, and its normal out of the surface (toward the eye)
        quest::Vec3 sup[kSupportMost];  // the points it was fitted to (where it was seen)
        int nsup = 0;
        quest::Vec3 mid;
    };
    struct Solids {
        Plane p[2];
        int n = 0;
        bool convex = false;  // two planes at an edge (the solid behind both); else each a surface of its own
        bool implied = false; // 0.6.0 (SH3 session 9): the edge's second face (a table's front, hidden from the eyes)
                              // not seen but told by where the first one ends: rays past it to the floor or nothing
        float rms = 0;
        int points = 0;
    };
    // For the tests and the log: the surfaces kept at hand h (n 0: none), the grip's move and the curls touch_adjust
    // gave last, how many of the last answer's points at h were his own body.
    const Solids& solids_at(int h) const { return m_kept[h < 0 ? 0 : h > 1 ? 1 : h].s; }
    quest::Vec3 push_of(int h) const { return m_push[h < 0 ? 0 : h > 1 ? 1 : h]; }
    int own_points(int h) const { return m_own_hits[h < 0 ? 0 : h > 1 ? 1 : h]; }
    const OverlayStats& stats() const { return m_stats; }
    void clear_stats() { m_stats = OverlayStats{}; }
    static constexpr int kCapsMax = kBodyCapsuleMax + 32;

private:
    bool ensure();
    bool m_ready = false;
    bool m_failed = false;
    unsigned m_vig_prog = 0, m_probe_prog = 0, m_web_prog = 0, m_web_vao = 0, m_web_vbo = 0;
    unsigned m_mark_prog = 0, m_mark_vao = 0, m_mark_vbo = 0;  // 1.0.1 (item 51, combat_marks.h)
    unsigned m_mark_move = 0;                                  // 1.0.1 (item 59 B): the same shapes into the motion image
    struct MarksWas {
        bool valid = false;
        CombatMark m[kCombatMarksMax];
        int n = 0;
        quest::Pose eye[2];
    } m_marks_was;                                             // the last call's prompts and eyes
    quest::Pose m_marks_eye0;
    long m_marks_moved = 0, m_marks_fresh = 0;
    unsigned m_quad_vao = 0;
    unsigned m_fbo = 0;
    unsigned m_probe_fbo = 0, m_probe_tex = 0;
    unsigned m_pbo[kSets] = {0, 0, 0};
    void* m_fence[kSets] = {nullptr, nullptr, nullptr};
    int m_probe_slot = 0;

    // the probes of each queued frame, to read the answers against
    struct Probe {
        int hand = 0;
        quest::Vec3 ray;  // tracking, from the eye through the texel read: one metre along the view per metre of distance
    };
    struct WebProbe {
        int hand = 0;
        float t = 0;      // metres along the shot
        quest::Vec3 ray;  // as Probe::ray
        float eye_dist = 0;  // the point's own distance along the view (metres)
    };
    struct ProbeSet {
        // 0.6.4: the web shots' points first (uv 0 .. web_n-1), then the hands' (uv web_n ..)
        WebProbe w[kProbeMax];
        int web_n = 0;
        bool web_asked[2] = {false, false};
        int web_id[2] = {0, 0};
        Probe p[kProbeMax];
        int n = 0;
        bool hand_asked[2] = {false, false};
        quest::Vec3 centre[2];  // each hand's palm as the ring was put round it
        DepthSpace space;
        BodyCapsule caps[kCapsMax];
        int ncaps = 0;
        WorldFromRoom world;  // 0.6.0: the room in the world as these were asked
    };
    ProbeSet m_sets[kSets];

    struct Kept {
        Solids s;
        int age = 99;  // frames since it was fitted
        int run = 0;   // 0.6.5: answers in a row that had it, and that had nothing since
        int miss = 0;
        long serial = 0;  // another number each time it changes (0: none)
    };
    Kept m_kept[2];
    // 0.6.5 (touch_ease.h): the surfaces the hand was last kept out of (moved with the world as the kept ones), what they
    // asked of it, and the difference still to let go
    struct Touched {
        Solids s;
        long serial = 0;
        quest::Vec3 push{0, 0, 0};  // what they asked, with no ease
        quest::Pose grip;           // the hand as tracked then
        float time = 0;             // seconds it has been pushed by them without a break
        float still = 0;            // ... and by the same still surface (a wall, not an enemy walking into his hand)
        float off_time = 0;         // seconds since the contact's last sign
        PushEase ease;
        float jump = 0, jump_time = 0;  // the change being let go (metres; 0 none), and for how long
    };
    Touched m_touch[2];
    long m_fit_serial = 0;
    float m_world_step = 0;  // metres the world carried the room at the last begin
    bool m_on = false;          // the touch was on at the last begin
    quest::Pose m_head;         // the left eye at the last begin (his shoulders, trunk)
    bool m_head_valid = false;
    float m_back = 0.0f;        // set_back_bend's
    float m_size = 1.0f;        // his hand's size against the table's (100 / the world's scale)
    long m_serial = 0;          // begin's count
    // the hands as touch_adjust left them (as drawn: the ring's place, his own hands' capsules)
    quest::Pose m_shown[2];
    float m_shown_curl[2][5] = {};
    bool m_shown_valid[2] = {false, false};
    quest::Vec3 m_push[2];          // the grip moved out of the surfaces
    float m_finger_off[2][5] = {};  // each finger off the controls' curl (the world's doing)
    int m_face[2] = {0, 0};         // an edge's face the palm was last moved out of
    bool m_contact[2] = {false, false};
    bool m_told[2] = {false, false};
    int m_own_hits[2] = {0, 0};
    bool m_told_fit[2] = {false, false};
    long m_answers = 0;
    WorldFromRoom m_world;  // 0.6.0: the room in the world at the last begin (the kept surfaces are in that room)
    OverlayStats m_stats;
    // 0.6.4: each hand's last web answer (web_answer) and whether it is new
    RayAnswer m_web_answer[2];
    int m_web_answer_id[2] = {0, 0};
    bool m_web_answer_new[2] = {false, false};
};

}  // namespace tvr
