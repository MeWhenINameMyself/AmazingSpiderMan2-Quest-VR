// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: Spider-Man's whole body following the player's (first person), on the game's own skeleton, in
// every suit.
//
// The game skins its characters on the GPU (character_vp.glsl, Shader_Android_GPUSkinning: 54 bone matrices a draw,
// each taking the mesh's bind pose straight to the world). The GL layer hands each skinned draw's palette here before
// the draw. 0.6.0: no learning and no mesh reading. His skeleton is a table (notes/swarm/session13/
// spiderman_skeleton.json, the same in all 10 of his meshes): 84 joints by name with their parents and bind poses,
// and the 54 skin slots with their inverse binds. So each joint's place this frame is palette[slot] * bind(joint),
// and a joint moved to N gives palette[slot] = N * inverse_bind[slot] (done as a change of the game's matrix:
// (N * G^-1) * palette[slot], so whatever scale the game draws him at stays).
//  - His palette is known by its head slot at his head node (vr/player.cpp) and his bones' lengths (another
//    character's palette fails it). Once a model, the palette is checked read-only against his engine nodes
//    (every "Bip001_*" under player+0x178: node+0x10 * inverse bind) and the result logged.
//  - Each frame, in the world: the whole body turned about the vertical through his head toward the player's chest
//    (standing: all of it; running: the legs the game's, the spine twisted up to 50 degrees; in the air or a swing:
//    part of it, the spine the rest; on a wall: none, the spine twisted about his own long axis); the pelvis lowered
//    and moved with the player's crouch and lean and the spine bent so his head is where the player's is (the thighs
//    hang from Spine: kept; in the air the whole of him moved instead); the legs two-bone to the game's own feet
//    (standing and running; the game's legs in the air or on a wall); the clavicles toward far hands; the arms two-bone
//    to the player's wrists, as long as the player's (0.6.1: stretched along the bones, at most 1.45 times his), the
//    elbows down, out and back and behind the hand, the hands turned as the controllers, the forearm's twist on
//    ForeTwist and ForeTwist1 (Forearm has no slot); the fingers curled as the player's; his head not drawn (first
//    person).
//  - Every part eases in and out over 0.15 s (no snaps); a lost hand eases out from where it was. Two poses blended
//    keep each joint's way round from frame to frame (the short way flips side when they come half a turn apart).
// The new matrices are drawn and recorded (the other eye's replay draws the same); other draws that frame with the
// same matrices (other parts of him, the silhouette pass) get the same.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace tvr::glx::skin {

struct Hand {
    bool valid = false;
    float wrist[3] = {};    // world (game units)
    float fingers[3] = {};  // world, unit: the way the fingers point
    float back[3] = {};     // world, unit: out of the back of the hand
    // thumb, first, middle, ring, little: 0 straight (the fingers flat in the palm's plane, the thumb straight and
    // level with the palm: an open hand laid flat) .. 1 a fist (the thumb across the palm, as his bind holds it below
    // the palm); below 0 bent back, down to kCurlLeast; past 1 drawn as 1, not finite as 0
    // (vr/overlay.cpp's touch hand is this hand: tools/test_ik.py checks the two agree at every curl)
    float curl[5] = {};
    // 0.6.5: held by the world (a hold on a wall, vr/climb.h): its place is the world's, never moved along with his head
    // when the targets are an earlier step's (pose's targets_along)
    bool fixed = false;
};

// The least curl drawn (a finger bent back past straight: vr/overlay.cpp's set_back_bend floor is the same).
constexpr float kCurlLeast = -0.2f;

struct Targets {
    bool on = false;        // first person and the setting on, this frame
    // the head node as this step left it (world). 0.6.5: never the steadied head the eyes hang from: his palette is known
    // by it (a hard landing puts the steadied one 60 to 80 cm off the joint for some frames: his body was not found then).
    float head[3] = {};
    float up[3] = {};       // the world's up (unit)
    float right[3] = {};    // the view's right (world, unit)
    float forward[3] = {};  // the way the player's chest faces, level (world, unit): his body turns toward it
    float side[3] = {};     // the game camera's right (world, unit): mostly behind him, so his right
    float scale = 100;      // world units in a metre
    bool mirrored = false;  // the world's axes are a mirror of the room's (a left-handed view): cross products flip
    Hand hand[2];           // 0 left, 1 right (the player's)
    bool neck_valid = false;
    float neck[3] = {};     // 0.5.0: the player's own neck in the world (his leans toward it)
    // 0.5.3: his own skeleton's arm joints (the engine's nodes, world), 0 his left, 1 his right. 0.6.0: not needed
    // (the table names every joint); kept for the caller.
    bool joints_valid[2] = {false, false};
    float shoulder[2][3] = {}, elbow[2][3] = {}, wrist[2][3] = {};
    bool hide_head = false; // 0.5.3: first person: his head is not drawn (the eyes are in it)
    // What he is doing: 0 standing, 1 running, 2 in the air, 3 on a wall, 4 swinging (vr/body_state.h Move). It sets
    // the turn toward the player's chest, how his body follows the lean, and his legs (above).
    int body_state = 0;
    // 0.6.0: the player's lean: exactly the move the view is given on top of his head joint for the player's own neck
    // (the neck's movement from the anchor, in the world, game units; the fixed eye offset from the head joint left
    // out). His head joint is put at head joint + lean: the pelvis moved with the crouch (the feet planted standing),
    // the spine bent for the rest. Taken as up to 0.45 m level and -1.2 .. +0.4 m up (more is cut), and eased (a
    // recentre that zeroes it never jumps him). Not valid: taken from neck - head.
    bool lean_valid = false;
    float lean[3] = {};
    // 0.6.5: how far the eyes are held off his head joint by the view's steadying (world, game units: the steadied head
    // less the joint; vr/engine_camera.cpp steadies its bob). His head goes with the eyes: followed at once, never eased.
    float bob[3] = {};
    // 0.6.0: his body follows the player's (the whole-body turn, the lean and crouch, the legs, the arms). False (the
    // "neck camera", fp_body 0): nothing but the head's hiding; what was posed eases back to the game's.
    bool body_follow = true;
    // 0.6.8 (the owner on 0.6.7's selfie: "the head of my character is not really ... tracking my head"): the player's
    // head, the way it looks and its own up (world, unit). His neck and head turn to it (a neck's reach, eased in and
    // out) wherever his head is drawn: the selfie lens's frame (hide_head false); never in the eyes' own draws (his head
    // is hidden there: they are as without it).
    bool look_valid = false;
    float look[3] = {};
    float look_up[3] = {};
    // 0.6.9 (menus F, vr/body_calib.h): the player's wrists apart in a T, measured in the VR setup (m; 0 not measured):
    // his arms then as long as the player's at once (from his own shoulders to the T's wrists, never learned) with a
    // soft 7% more for a hand past it (1.0.0: as far as the hand is, kStretchMost). Not measured: learned as before
    // (kStretchFirst .. kStretchLearned).
    float span_m = 0;
    // 0.6.10 (body64; the owner: "the arms would be just, your VR arm movement ... never really be taking control of much
    // of any situation", option arms_always): his arms are the player's in every frame his body is drawn: an arm with a
    // hand (tracked, or held where it was lost) is his at once, never eased in from the game's arm (after a frame with no
    // body of his, a new context); a lost hand stays held against his head for as long as it is lost (0.6.9: 0.10 s, then
    // the game's arm); his palette is known through a fast move (its head slot against where his head was drawn last
    // frame moved on by its speed, his bones' lengths checked as always). False: 0.6.9's way.
    bool arms_always = true;
    // 0.6.11 (body68; the owner: "like a black X that shows up"; option neck_closed): for the eyes his neck is closed: his head
    // and neck drawn into one point at his collar's height (a low lid of his own suit where an open hole was, its inside's
    // edges seen through it). False: 0.6.10's way (his head pulled to the top of his neck).
    bool neck_lid = true;
    // 0.6.11 (option body_parts): what of him the eyes see: 0 all, 1 arms and torso, 2 arms and legs, 3 arms, 4 legs;
    // 1.0.0: 5 torso and legs, 6 torso, 7 hands (forearms and hands), 8 none (parts_show_*, below; carried to the shader in
    // the palette: kMark*). His shadow, the selfie lens and third person are always whole; his arms follow the player's
    // hands whether drawn or not.
    int parts = 0;
    // 0.6.11 (the owner: "walk backwards ... the body's going to go in your view"): on the ground his hips are kept from
    // coming before the eyes (false in a fight: the game's own moves)
    bool trunk_behind = true;
};
// 0.6.11 the eyes' palettes carry marks in each matrix's last row, which the game's skinning never reads (it takes .xyz of
// every product; the game leaves 0 0 0 1 there): [3] (column 0) 1 for his trunk, neck, head and legs, 0.5 his clavicles, 0
// his arms; [7] (column 1) over 0 for a part the option hides; [11] (column 2) the matrix's own slot + 1 (its way back for his
// shadow). Anyone else's palette: 0, as the game has it.
#define TVR_SKIN_MARKS 1

// 1.0.0 (the owner: a raised forearm's near-eye fade left a thin dark horn by the elbow: "why would you leave it in if its a
// flaw?"): a limb faded by each dot's own distance is cut by a ball round the eye, a curve whose ends run out in points
// along the limb's edge. Now each of his arms' bones carries how near its whole piece comes to the nearer eye (its axis's
// least distance less half the limb's radius, against the fade's own two distances), in the fraction of its mark [11] (slot + 1 + q; the slot is read back with the
// fraction dropped): the skin's weights change from bone to bone in rings round the arm, so the fade does too (gl/head_cut.h
// near_fade_shown: this in place of the dot's own). The same in both eyes. q: 0 nobody's (another character, no eyes
// told), else kRingLow + kRingStep * (x + 1), x where the piece is in the fade (0 all gone, 1 all shown), held to -1..3 (3:
// far, and all that is no arm of his).
#define TVR_ARM_RINGS 1
constexpr float kRingLow = 0.02f, kRingStep = 0.24f;
// The two eyes in the world (game units) for the frame's first-person picture with the near fade on, and the fade's two
// distances (world units: gl/head_cut.h near_fade_reach); nullptr: none.
void set_fade_eyes(const float eyes[2][3], float gone = 0, float full = 0);
// A slot's q as last posed.
float arm_ring(int slot);
// The frames (since the last call) some part of his arms was faded so.
long take_ring_frames();

// 1.0.0 (b73; the owner: "options to also hide the torso, show arms only, show arms and legs only, etc."): option body_parts
// (Targets::parts) by its stored value (0-4 as 0.6.11 saved them): 0 whole body, 1 arms and torso, 2 arms and legs, 3 arms
// only, 4 legs only, 5 torso and legs, 6 torso only, 7 hands only (his forearms and hands), 8 none (only his shadow). What
// each shows of his four parts: upper arms, forearms and hands, trunk (with his clavicles and collar), legs (with his feet).
// Any other value: all of him.
#define TVR_BODY_PARTS_ALL 1
constexpr int kPartsChoices = 9;
constexpr bool parts_whole(int c) { return c <= 0 || c >= kPartsChoices; }
constexpr bool parts_show_upper_arms(int c) { return parts_whole(c) || c <= 3; }
constexpr bool parts_show_hands(int c) { return parts_whole(c) || c <= 3 || c == 7; }
constexpr bool parts_show_trunk(int c) { return parts_whole(c) || c == 1 || c == 5 || c == 6; }
constexpr bool parts_show_legs(int c) { return parts_whole(c) || c == 2 || c == 4 || c == 5; }
// (for the log)
constexpr const char* parts_name(int c) {
    constexpr const char* kNames[kPartsChoices] = {"whole body", "arms and torso", "arms and legs", "arms only", "legs only",
                                                    "torso and legs", "torso only", "hands only", "none (his shadow only)"};
    return parts_whole(c) ? kNames[0] : kNames[c];
}

// The VR side, each frame before the game's draws that use it (or with on = false).
void set_targets(const Targets& t);
// 0.6.5: asked once a frame, before his palette is posed: are the targets this step's? His first draw of a frame is in the
// sun's shadow map, before any draw of the eyes' camera told the VR side where the eyes are now, so his hands were posed
// from the last frame's eyes: a frame's movement off (the owner's fight: 12 cm on average, 49 at most).
enum class Fresh {
    kStale,  // the targets are an earlier step's: moved along with his head joint (pose())
    kMade,   // made again just now (set_targets), from this step's eyes
    kSeen,   // made from the camera this frame's picture is drawn with: taken as they are
};
using TargetsSource = Fresh (*)();
void set_targets_source(TargetsSource fn);

enum State { kOff = -1, kLooking = 0, kLearning = 1, kFollowing = 2 };
struct Status {
    State state = kLooking;          // kLooking: his palette not seen yet; kFollowing: his body follows
    bool posed[2] = {false, false};  // this frame: the player's left / right arm followed the hand
    bool head_hidden = false;        // this frame: his head was not drawn (first person)
    long pieces_hidden = 0;          // 0.6.3: small pieces on his head (the mask's lenses) hidden before his body came
    float upright_deg = 0;           // 0.6.2 this frame: in the air, his trunk turned back toward upright (degrees)
    bool body = false;               // this frame: his body followed the player's (turn, lean, legs: any of it)
    float turned = 0;                // this frame: degrees his chest was turned toward the view (whole body + twist)
    float head_off = 0;              // this frame: his head joint's distance from head + lean (game units)
    // 0.6.1, each of the player's hands, this frame: all of him and that arm fully posed (no ease under way: only then
    // is his wrist meant to be on the controller), his wrist as drawn, the way his hand points (world), and the bend
    // between his forearm and his hand (degrees).
    bool settled[2] = {false, false};
    float wrist[2][3] = {}, line[2][3] = {}, wrist_bend[2] = {};
    float reach = 0;                 // the player's reach as seen so far, shoulder to wrist (game units)
    // 0.6.5, this frame: how his targets stood at his first draw, and how far they were moved along with his head (units)
    Fresh fresh = Fresh::kStale;
    float moved = 0;
    float game_turn = 0;             // degrees the game turned him this frame that his chest did not take
    // 0.6.8, his left and right forearm this frame (0: not posed): degrees it is turned (a third at the elbow, two at its
    // middle, all at the hand), and the turn between its middle and his hand (more than a third of it: wound up)
    float twist[2] = {0, 0}, twist_step[2] = {0, 0};
    // 0.6.8 this frame: degrees his head was turned to the player's look (where it is drawn: the selfie lens's frame)
    float head_turn = 0;
    // 0.6.10 (arms_always), counted since the context began: frames his palette was known only by his head's speed (a
    // fast move: the targets a step behind by more than 40 cm), frames an arm was held where its hand was lost past
    // 0.10 s (0.6.9: the game's arm then), and frames that began with no body of his just before (his arms his at once)
    long fast_known = 0, held_long = 0, restarts = 0;
};
// After the frame's draws.
Status status();
// Each frame before the game's draws.
void begin_frame(long frame);
// A new GL context.
void reset();
// A buffer deleted or filled again (0.6.0: nothing is read from buffers; kept for the caller).
void forget_buffer(unsigned name);

// A skinned draw's vertices (0.6.0: not read any more; kept for the caller).
struct MeshRead {
    std::vector<float> pos;          // 3 a vertex (bind pose)
    std::vector<std::uint8_t> slot;  // 4 a vertex: palette slots
    std::vector<float> weight;       // 4 a vertex
};
struct MeshKey {
    unsigned pos_buffer = 0;
    std::uintptr_t pos_offset = 0;
    unsigned elem_buffer = 0;
    std::uintptr_t elem_offset = 0;
    int count = 0;
    bool operator==(const MeshKey& o) const {
        return pos_buffer == o.pos_buffer && pos_offset == o.pos_offset && elem_buffer == o.elem_buffer &&
               elem_offset == o.elem_offset && count == o.count;
    }
};
using Reader = bool (*)(void* ctx, MeshRead& out);

// A live skinned draw: `bones` its palette (`count` matrices, column-major, bind pose to world), `mask` its
// WeightMask. True when `out` (count matrices) holds the palette to draw with instead. (`key`, `read`, `ctx`: unused
// since 0.6.0.)
bool pose(const MeshKey& key, const float* bones, int count, const float mask[4], Reader read, void* ctx, float* out);
// 0.6.2: the next pose() is for a draw the eyes do not see (the sun's shadow map): his head is kept there, so his
// shadow has a head while the eyes (in it) do not see it. The GL layer says so before each skinned draw.
void set_draw_for_eyes(bool eyes);
// 0.6.8, where his head is drawn (the selfie lens's own frame: Targets hide_head false): how his head joint was moved
// this frame against the game's own (the whole body's turn, the lean, his neck and head turned to the player's look): a
// point the game holds on its own head goes from x to r (x - from) + to (world; r row-major), as his head's vertices do.
// For what the game skins itself at its head (his mask's lenses: gl_layer set_head_follow). Before his body is drawn
// this frame (a piece drawn first, as his mask's lens is in some frames): the frame before's move. False: none known,
// or his head hidden (the eyes' frames).
bool head_move(float r[9], float from[3], float to[3]);
// 0.6.9 (selfie_live: the phone's selfie lens drawn live, gl_layer set_lens): the palette the last pose() call's draw has
// for the lens, `count` matrices into `out`: where the eyes hide his head (first person), his head drawn, it and his neck
// turned to the player's look (as head_move has them), every other matrix exactly the eyes'; a piece on his head drawn
// before his body moved with his head (the frame before's move); a draw with at least half its matrices his, each of his
// from the lens's own. False: that draw is none of his (someone else's, his palette not found), or `count` is not its.
bool lens_palette(float* out, int count);
// 0.6.9 (selfie_live) head_move's move for the lens, his head hidden for the eyes or not: this frame's (his body posed), or
// while his body is not drawn yet this frame the one before's. In the eyes' frames: the move his head makes in the lens's
// palette (turned to the look). False: none known.
bool lens_head_move(float r[9], float from[3], float to[3]);

// 0.6.0, for SpaceWarp and the touch: his limbs this frame as drawn, capsules in the world (game units): a[i] to b[i],
// radius[i]. Always the same parts in the same order, his left before his right: 0-1 upper arms (shoulder to elbow),
// 2-3 forearms (elbow to wrist), 4-5 hands (wrist to the middle finger's middle joint), 6-7 thighs (hip to knee), 8-9
// shins (knee to ankle), 10 the torso (pelvis to neck), then 11 the head (neck to the top of the head) only when it is
// drawn (in first person it is hidden, so 11). Radii (cm at his size, scaled as he is drawn): upper arm 5.5, forearm
// 4.5, hand 4.5, thigh 8, shin 6, torso 15, head 11. Returns how many were written (at most `max`); 0 when his palette
// was not drawn through pose() this frame (third person, not found, a frame with no draw of his).
int body_limbs(float a[][3], float b[][3], float radius[], int max);
// 0.6.5 (session 26), for SpaceWarp only (the touch keeps body_limbs): the same frame's limbs, sized to hold his real
// mesh. body_limbs' capsules held 45 to 56% of the vertices of his ten meshes (spiderman_mesh and the nine
// mc_special_suit_*: his feet had none, his hands, shoulders and calves stuck out up to twice the radius), and SpaceWarp
// moved the rest as the world behind him: metres a frame on a swing, so his body stretched. These hold 96.7 to 99.9% of
// every mesh within the radius and all of it within 1.11 times (SpaceWarp eases out to 1.5; measured in the bind, his head
// left out, by the session 26 warp agent's mesh_cover3.py). Always the same parts in the same
// order: 0-1 upper arms (shoulder to elbow) 9 cm, 2-3 forearms 6.5, 4-5 hands (wrist to the middle finger's middle joint)
// 9, 6-7 thighs 12, 8-9 shins (knee to ankle) 11, 10 the torso (pelvis to neck) 18, 11-12 feet (4 cm under the ankle in
// the bind, in the foot's frame, to the toe's tip) 10.5, 13-14 shoulders (clavicle to the upper arm) 11, then 15 the head
// (neck to its top) 15 only when it is drawn (first person hides it: 15 parts). Scaled as he is drawn; his left before
// his right. Returns how many were written (at most `max`); 0 when body_limbs gives 0. A part body_parts hides from the eyes
// keeps its place in the list with radius 0 (parts_show_*).
// Upper chest point in world space. Valid only for a closed collar in this pose.
bool body_core(float neck[3]);
int warp_limbs(float a[][3], float b[][3], float radius[], int max);
// 0.6.8 (the cut of his head at the eyes, gl/head_cut.h): where his collapsed head was drawn against the targets' head
// joint (`off`, world, game units: his lean and the eyes' bob as the body took them), this frame or one of the last two.
// False: his head was not collapsed lately (third person, his palette not found, the head's hiding off).
bool head_drawn(float off[3]);

}  // namespace tvr::glx::skin
