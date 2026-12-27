// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: Spider-Man's phone, a real one in his hand (0.6.4; as the owner's GameCube Spider-Man 2 VR phone:
// a metal frame, black glass and cameras on its back). 0.6.5 (the owner: "upright, like he's holding the phone in his
// hand"): PORTRAIT, held as one holds a phone: its lower half in the palm, the thumb along one edge, the fingers behind
// it and round the other, its glass to the eyes of a relaxed raised hand. The port's own screen (src/java/.../vr/
// PhoneUi.java) is drawn 720 x 1520 (9:19) and fills the glass. The game's own menu is 16:9: it stands before him as a
// large picture over the phone's top edge (phone_game_pose), attached to it. Everything here is original (made in code:
// no logo, no game art).
//  - phone_spec: its size from its long side (the option "Phone size");
//  - build_phone_mesh: the body as triangles in the order they are drawn (the back and what is on it, the metal side and
//    its buttons, the front glass, then the picture, the front camera and the speaker): a convex body drawn with its back
//    faces culled needs no depth buffer of its own;
//  - phone_hold_pose: where it is in the hand (rigid in the grip), phone_hold_curls: the fingers that hold it;
//  - phone_game_pose: the game's menu over it;
//  - phone_looked_at: held up and read (its glass turned to the eyes, near them, in front of them): it unlocks;
//  - phone_touch: the other hand's fingertip on its glass: the picture's pixel;
//  - StickNav: the holding hand's stick as presses (up, down, left, right), repeated while held;
//  - PhoneRenderer: drawn by the port in each eye's picture, lit plainly, hidden behind Spider-Man's own fingers by the
//    eye's depth where the game draws him (first person, in play); its glass shows the phone's screen (Java's picture,
//    the camera's picture under it in the Camera app).
// The pure parts (no GL) are tested on the PC: tests/phone_test.cpp (tools/test_phone.py).
#pragma once

#include <algorithm>
#include <vector>

#include "core/mat.h"
#include "rig.h"

namespace tvr {

// The phone's screen (PhoneUi.WIDTH, HEIGHT) and, in it, where the Camera app leaves the camera's picture clear
// (PhoneUi.CAM_TOP, CAM_HEIGHT): the whole width, 9:16.
constexpr int kPhoneScreenW = 720, kPhoneScreenH = 1520;
constexpr int kPhoneCamTop = 100, kPhoneCamHeight = 1280;

struct PhoneSpec {
    float length = 0.16f;      // the long side (up, held upright), metres
    float width = 0.0768f;     // the short side
    float thickness = 0.008f;
    float corner = 0.011f;     // the outline's corner radius
    float chamfer = 0.0022f;   // the metal frame's rounding into each face
    float bezel = 0.0015f;     // black glass round the picture
    float screen_w = 0.069f;   // the picture, in the middle of the glass
    float screen_h = 0.146f;
};

// The phone of that long side (clamped 0.10 .. 0.40 m): a modern phone's proportions, the picture (`aspect` its width
// over its height) as large as the glass allows.
PhoneSpec phone_spec(float length,
                     float aspect = static_cast<float>(kPhoneScreenW) / static_cast<float>(kPhoneScreenH));

struct PhoneVertex {
    float pos[3];   // the phone's own space: x to the screen's right, y up the screen, z out of the glass; the middle of
                    // the body at 0
    float nrm[3];
    float col[4];
    float uv[2];    // the picture (u right, v down from its top), for kind 1
    float kind;     // 0 lit paint, 1 the screen's picture, 2 glossy glass, 3 metal
};

// The body as triangles (three vertices each, counter-clockwise seen from outside), in draw order; the same phone in
// either hand. Returns the triangle count.
int build_phone_mesh(const PhoneSpec& s, std::vector<PhoneVertex>& out);

// The phone in the hand (tracking): `grip` the controller's grip pose (OpenXR: the palm's middle; -Z through the fist
// from the little finger to the thumb, +X square to the palm, out of it for the left hand and into it for the right, the
// straight fingers -Y). Its back on the palm and the fingers, the hand at its lower half; its up 32 degrees from the
// thumb's side toward the fingers, its glass rolled 38 degrees about its length toward the wrist and pitched back 24:
// then a forearm raised before the chest with a straight wrist and a comfortable 35 degrees of turn (a palm can turn 80)
// shows it upright to the eyes (the arm worked out for hands 33..46 cm ahead and 19..33 cm under the eyes: the glass
// within 8 degrees of them, its up within 9 of the view's; tests/phone_test.cpp keeps it so).
quest::Pose phone_hold_pose(const quest::Pose& grip, bool left, const PhoneSpec& s);

// The curls of the hand that holds it (thumb, first, middle, ring, little; 0 open .. 1 a fist): each finger closed on
// this phone until it rests on it (his own fingers' lengths, vr/overlay.cpp finger_points), the thumb along the near
// edge, the fingertips round the far one. A phone wider than his hand has the fingers flat behind it.
void phone_hold_curls(const PhoneSpec& s, float curl[5]);

// The middle of its glass (the screen's plane: the picture's pose for the poke and the pointer).
quest::Pose phone_glass_pose(const quest::Pose& phone, const PhoneSpec& s);

// The game's own menu while the phone's Game app is open: a picture `width` metres wide (its shape `aspect`, width over
// height) over the phone, its lower edge 2 cm above the phone's top edge and in the glass's plane, its top leaning 15
// degrees toward the eyes.
constexpr float kPhoneGameWidth = 0.46f, kPhoneGameGap = 0.02f, kPhoneGameLean = 15.0f;
quest::Pose phone_game_pose(const quest::Pose& phone, const PhoneSpec& s, float width, float aspect);

// Held up and read: the glass turned to the eyes within `deg`, its middle within `reach` metres of them and within
// `cone` degrees of where they look.
bool phone_looked_at(const quest::Pose& phone, const quest::Pose& head, float deg = 50.0f, float reach = 0.75f,
                     float cone = 55.0f);

// The other hand's fingertip and the phone's glass (`glass`: phone_glass_pose; the picture screen_w x screen_h in its
// middle). The finger touches when its tip is over the picture and within 6 mm in front of the glass (or pushed up to
// 3 cm through it: the tracked hand does not stop at the glass); once down it stays down until 14 mm off, or 7 cm
// through (a deep poke is one touch, not two). u, v: the picture's place (0..1 from its top left), clamped.
struct PhoneTouch {
    bool over = false;   // over the picture (a 5 % margin), within 5 cm in front of the glass: the finger owns it
    bool down = false;   // touching
    float u = 0.5f, v = 0.5f;
    float depth = 1.0f;  // metres in front of the glass (negative: through it)
};
constexpr float kPhoneTouchOn = 0.006f, kPhoneTouchOff = 0.014f, kPhoneTouchNear = 0.05f, kPhoneTouchThrough = 0.03f,
                kPhoneTouchDeep = 0.07f;
PhoneTouch phone_touch(const quest::Pose& glass, const PhoneSpec& s, quest::Vec3 tip, bool was_down);
// 0.6.9 (inputs I; the owner: "make it so the finger actually touches/collides with the screen ... theres currently a little
// circle that changes size as you move the finger/tap ... just remove that and make it so the pointing finger itself can
// accurately tap the phone"): the finger itself taps. As above, and SWEPT: a fingertip that was in front of the glass last
// frame (`prev`) and is past kPhoneTouchThrough behind it now (a quick poke, more than 3 cm in a frame) crossed it: a touch
// where it crossed (on the picture). A touch begins only with the first finger pointing (its curl, the trigger, at most
// kPhoneFingerCurl: a curled finger, a fist's knuckles or the palm never tap); once down, it is held as ever.
constexpr float kPhoneFingerCurl = 0.45f;
PhoneTouch phone_touch(const quest::Pose& glass, const PhoneSpec& s, quest::Vec3 tip, bool was_down, const quest::Vec3* prev,
                       float curl);
// 0.6.9 (inputs I; Astra's review, taken): one touch is one tap: while the finger stays down the touch stays where it went
// down until the tip has slid kPhoneSlop along the glass (a finger's tremble or the press itself is no drag), then it follows
// the tip (a drag, a scroll). Metres on the glass: w, h the picture's size.
constexpr float kPhoneSlop = 0.006f;
// 0.6.9 (inputs I): the finger stops on the glass. A first finger's tip that came from in front of the glass (over the
// picture, a centimetre round it) and is now behind it, up to kPhoneTouchDeep: the metres the hand is moved out along the
// glass's normal so the drawn fingertip rests ON the glass (the tracked hand does not stop there; his drawn one does). A tip
// that came round from behind the phone, or went deeper, is let be.
struct PhoneFingerStop {
    bool front = false;
    float step(const quest::Pose& glass, const PhoneSpec& s, quest::Vec3 tip);
};
struct PhoneSlop {
    bool down = false, moving = false;
    float u0 = 0, v0 = 0;
    // the place to send for a touch at (u, v), down or not
    void apply(bool now_down, float& u, float& v, float w, float h) {
        if (!now_down) {
            down = moving = false;
            return;
        }
        if (!down) {
            down = true;
            moving = false;
            u0 = u, v0 = v;
        }
        if (!moving) {
            const float du = (u - u0) * w, dv = (v - v0) * h;
            if (du * du + dv * dv > kPhoneSlop * kPhoneSlop) moving = true;
            else u = u0, v = v0;
        }
    }
};
// 1.0.1 (item 44, the owner: the Game app's "close it" must close the game's menu, the phone Home, the game unpaused,
// nothing stuck): the phone closing the game's menu it opened (its card's Close, or put away with it up). Start (the game's
// toggle) once the menu stands, then B while it stays (a sub-screen goes back a level a press). Asked before the menu came
// (the Start that opens it already sent): it waits for it until wait_until and closes it as it comes (0.6.5 went Home and
// left that Start to open the menu over Home). Nothing under the VR menu (the Start would be swallowed and the B close the
// VR menu), and a settle after it. Every end is told: kClosed, kNeverCame, kStayed (open after every press: said, never a
// silent give-up).
struct PhoneMenuCloser {
    enum Press : int { kNone = 0, kStart = 1, kB = 2 };
    enum End : int { kBusy = 0, kClosed = 1, kNeverCame = 2, kStayed = 3 };
    static constexpr double kGap = 0.6, kSettle = 0.3;
    static constexpr int kMaxB = 4;
    int tries = -1;           // -1 idle; 0 Start next; 1.. B next
    double at = 0, wait_until = 0;
    bool waited = false;      // the menu was not up yet when it was asked
    End end = kBusy;          // how the last close ended (read it on the frame it ends)
    bool armed() const { return tries >= 0; }
    void arm(double now, double delay, double wait_till) {
        if (tries >= 0) return;  // (already closing: a second Close is the same close)
        tries = 0;
        at = now + delay;
        wait_until = wait_till;
        waited = false;
        end = kBusy;
    }
    void cancel() { tries = -1; }
    // a frame: what the game gets pressed now (a 0.1 s press). blocked: the VR menu is up.
    Press step(bool menus, bool blocked, double now) {
        end = kBusy;
        if (tries < 0) return kNone;
        if (blocked) {
            at = std::max(at, now + kSettle);
            return kNone;
        }
        if (!menus) {
            if (tries == 0 && now < wait_until) {  // not come yet
                waited = true;
                return kNone;
            }
            end = tries == 0 ? kNeverCame : kClosed;
            tries = -1;
            return kNone;
        }
        if (tries == 0 && waited) {  // it came after the ask: let it stand a moment (an opening menu takes no Start)
            waited = false;
            at = std::max(at, now + kSettle);
        }
        if (now < at) return kNone;
        if (tries > kMaxB) {
            end = kStayed;
            tries = -1;
            return kNone;
        }
        const Press p = tries == 0 ? kStart : kB;
        tries++;
        at = now + kGap;
        return p;
    }
};

// 0.6.5 its two cameras. The back lens looks out of its back (the phone's -z), the front one (the selfie lens) out of
// the top of its glass (+z); both upright with the phone (their up its +y). A lens's pose is a view: it looks along its
// own -Z, its +Y up, its +X to the right of its picture.
quest::Pose phone_back_lens(const quest::Pose& phone, const PhoneSpec& s);
quest::Pose phone_front_lens(const quest::Pose& phone, const PhoneSpec& s);
// The selfie lens's field of view, top to bottom (a phone's front camera filmed upright, 9:16).
constexpr float kPhoneSelfieFovY = 70.0f * 3.14159265f / 180.0f;
// The Camera's pictures: the glass shows 432 x 768 of the lens, a photo is 720 x 1280 (both 9:16).
constexpr int kPhoneCamTexW = 432, kPhoneCamTexH = 768, kPhonePhotoW = 720, kPhonePhotoH = 1280;
// 0.6.9 (selfie_live) the selfie lens drawn live: Spider-Man's own picture (the GL layer's set_lens) twice the glass's in
// each direction (four of its dots to each of the glass's: his outline smooth), and the world behind him from a frame of
// the game drawn from the lens without him, its field of view top to bottom kPhoneSelfieBackFovY (the lens may turn 15
// degrees up or down and 26 to a side in it), kept kPhoneBackSize square with its mips.
constexpr int kPhoneSelfieLiveW = 2 * kPhoneCamTexW, kPhoneSelfieLiveH = 2 * kPhoneCamTexH;
constexpr float kPhoneSelfieBackFovY = 100.0f * 3.14159265f / 180.0f;
constexpr int kPhoneBackSize = 1280;

// 0.6.9 (selfie_live) the world behind him in the live selfie: a picture of it (a frame of the game drawn from the lens
// without him) turned into the lens as the headset turns a picture (directions alone: the city far off).
// phone_direction_rows: where a camera's picture shows a world direction: its clip x, y, w (rows 0, 1, 3 of `clip`, the
// matrix after its view, times the view's turn; a direction has no place), row-major.
// phone_backdrop_turn: the 3 x 3 (column-major, for GL: compose_selfie's `back`) that takes the lens's clip x, y, 1 to the
// backdrop's clip x, y, w, from the two cameras' rows; `middle` the lens's middle in the backdrop's picture (its clip x, y
// over w), `in_front` false where the lens looks away from it. False: none (the lens's rows not invertible, not finite).
#define TVR_PHONE_BACKDROP 1
void phone_direction_rows(const Mat4& clip, const Mat4& view, double out[9]);
bool phone_backdrop_turn(const double lens[9], const double back[9], float out[9], float middle[2], bool& in_front);

// A part of a picture, in its dots (GL's rows: y from the bottom).
struct PhoneCrop {
    int x = 0, y = 0, w = 0, h = 0;
    bool valid = false;
};
// The back lens's picture taken out of an eye's: the eye's picture is its view `eye` (tracking) with the field of view
// `fov` (radians: left, right, up, down, as OpenXR's) over its columns x0..x1 (one past the last) and all its `height`
// rows. The crop is 9:16, six tenths of the height over `zoom` (1 or more: a phone's main lens sees about 70 of the eyes'
// 100 degrees), its middle where `look` (the lens's direction, tracking) meets the picture, kept inside the picture
// (the middle when the lens looks away from the eye's view).
PhoneCrop phone_camera_crop(const quest::Pose& eye, const float fov[4], int x0, int x1, int height, quest::Vec3 look,
                            float zoom);
// The middle 9:16 of a whole picture `width` x `height`, all its rows (the selfie lens's own picture).
PhoneCrop phone_middle_crop(int width, int height);

// The holding hand's stick as presses: the first at 0.6 of a push, again after 0.45 s held, then every 0.12 s (as the
// VR menu's); a stick held as the phone wakes says nothing until it is let go.
constexpr int kPhoneNavUp = 1, kPhoneNavDown = 2, kPhoneNavLeft = 4, kPhoneNavRight = 8;
struct StickNav {
    int held = -1;       // the direction held (-1: wait for the centre first)
    double next = 0;
    // x right, y up (OpenXR); returns at most one kPhoneNav* bit
    int step(float x, float y, double now);
    void reset() { held = -1; }
};

#ifndef TVR_PHONE_NO_GL
class PhoneRenderer {
public:
    struct Draw {
        quest::Pose pose;      // the phone (tracking)
        PhoneSpec spec;
        int screen = 0;        // 0 dark, 1 the phone's screen
        bool camera = false;   // the camera's picture under the screen's (where the Camera app is clear)
        bool mirror = false;   // ... seen as in a mirror (the selfie lens)
        float glow = 1.0f;     // the screen's brightness
        // first person in play: hidden where the game drew something nearer (his fingers round it): as the web strands
        bool hide = false;
        unsigned depth = 0;    // the eye's depth (gl_layer target_depth)
        float rows[4] = {};    // the game's projection rows p22, p23, p32, p33
        float forward = -1, scale = 100;
        bool flip_x = false, flip_y = false;
        int eye = 0;           // 0.6.10: 0 the left, 1 the right (for the count)
        bool ask = false;      // ... whether his hand hides some of it, counted this time (Hidden)
        // 1.0.1 (item 23, phone_map.h) the Map app: the city map under the screen's picture where it is clear (its box),
        // all in map px: the view (the box's centre, picture px a map px, the slider 0..1), him (his place, his way: 0, 0
        // none), the game's target, a crime's place (its age in seconds, < 0 none)
        bool map = false;
        float map_view[4] = {};
        bool map_me = false;
        float map_me_at[4] = {};
        bool map_target = false;
        float map_target_at[2] = {};
        float map_crime[3] = {0, 0, -1};
    };
    // 0.6.10: each eye's looks at the phone in his hand, those with a part of it behind his hand (or whatever the game drew
    // nearer), and those with all of it behind.
    struct Hidden {
        long looks[2] = {}, part_hidden[2] = {}, all_hidden[2] = {};
    };
    const Hidden& hidden() const { return m_hidden; }
    // The phone's screen (Java's picture: RGBA, premultiplied, the top row first). False: not taken (no GL).
    bool set_screen(const unsigned char* rgba, int w, int h);
    // The camera's picture, copied small (kPhoneCamTexW x kPhoneCamTexH, upright as GL keeps it) from `crop` of `fbo`'s
    // colour (upright as GL keeps it; flip_x / flip_y: the source is mirrored that way: turned back as it is copied).
    bool set_camera(unsigned fbo, const PhoneCrop& crop, bool flip_x = false, bool flip_y = false);
    // A photo of `crop` of `fbo`'s colour (flipped back as set_camera), kPhonePhotoW x kPhonePhotoH, RGBA, the TOP row
    // first (as Java's pictures), into `out`. False: not read (no GL, nothing there). The GPU waits for it: a shutter's.
    bool read_photo(unsigned fbo, const PhoneCrop& crop, bool flip_x, bool flip_y, std::vector<unsigned char>& out);
    // The camera's picture is no longer of now (another lens, the Camera app left): until set_camera again, none.
    void forget_camera() { m_cam_valid = false; }
    // 1.0.1 (item 23) the city map (RGB, w x h, the top row first), kept with its mips (made once; again after reset).
    bool set_map(const unsigned char* rgb, int w, int h);
    bool has_map() const { return m_map_tex != 0; }
    // 0.6.9 (selfie_live) the world behind him for the live selfie: all of `fbo`'s colour (`w` x `h`: a frame of the game
    // drawn from the lens without him, upright as GL keeps it) kept kPhoneBackSize square, its mips made (the top one its
    // mean colour). False: not taken (no GL).
    bool set_backdrop(unsigned fbo, int w, int h);
    bool has_backdrop() const { return m_back_valid; }
    void forget_backdrop() { m_back_valid = false; }
    bool compose_usable() const { return !m_compose_failed; }
    // 0.6.9 (selfie_live) the Camera's picture from the selfie lens's live picture: Spider-Man (`him`, `him_depth`: the GL
    // layer's lens_picture, kPhoneSelfieLiveW x kPhoneSelfieLiveH, in the game's clip convention: flip_x / flip_y turn it
    // upright) where he was drawn (his depth not `clear_depth`), four of his dots to each of the picture's; elsewhere the
    // backdrop: `back` (3 x 3, column-major) takes the lens's clip x, y, 1 to the backdrop's clip x, y, w (directions: the
    // world far off; the game's convention, turned upright as the picture is), its mean colour where the lens looks past
    // it; no backdrop yet: a soft grey blue. Never black. False: not drawn (no GL, its shader broken).
    bool compose_selfie(unsigned him, unsigned him_depth, int him_w, int him_h, float clear_depth, const float back[9],
                        bool flip_x, bool flip_y);
    long selfies_composed() const { return m_composes; }
    // The world behind the phone's menu: `snap` (a picture seen from `snap_eye`, its fov) turned into the eye's view
    // (`eye`, `fov`), as the headset would turn it (no parallax): the eye's picture is then from this frame's view, so
    // the phone drawn on it stays in the hand however the head has moved since.
    bool draw_world(unsigned snap, const quest::Pose& snap_eye, const float snap_fov[4], unsigned texture, int w, int h,
                    const quest::Pose& eye, const float fov[4]);
    // One eye: `texture` its swapchain picture (w x h), `eye` and `fov` (left, right, up, down) its view. False: not
    // drawn (no GL, a failed shader).
    bool draw_eye(const Draw& d, unsigned texture, int w, int h, const quest::Pose& eye, const float fov[4]);
    // The GL context was remade.
    void reset();
    bool usable() const { return !m_failed; }  // (true until a first draw finds its shaders broken)
    long eyes_drawn() const { return m_eyes; }
    long worlds_drawn() const { return m_worlds; }
    long screens_taken() const { return m_screens; }
    long camera_copies() const { return m_cameras; }

private:
    bool ensure();
    void hidden_answers(int e);
    unsigned m_ask[2][2] = {};  // each eye's two questions: any of it shown, any of it behind
    bool m_asked[2] = {};
    Hidden m_hidden;
    bool m_ready = false, m_failed = false;
    unsigned m_prog = 0, m_vao = 0, m_vbo = 0, m_fbo = 0;
    unsigned m_world_prog = 0, m_world_vao = 0;
    unsigned m_compose_prog = 0, m_back_tex = 0, m_back_fbo = 0;  // 0.6.9 (selfie_live)
    bool m_back_valid = false, m_compose_failed = false;
    long m_composes = 0;
    unsigned m_screen_tex = 0, m_cam_tex = 0, m_cam_fbo = 0, m_photo_tex = 0, m_photo_fbo = 0;
    unsigned m_map_tex = 0;  // 1.0.1 (item 23)

    int m_screen_w = 0, m_screen_h = 0;
    bool m_cam_valid = false;
    int m_count = 0;           // vertices in the buffer
    float m_built_length = -1, m_built_screen = -1;
    long m_eyes = 0, m_worlds = 0, m_screens = 0, m_cameras = 0;
public:
    long photos_read() const { return m_photos; }
private:
    long m_photos = 0;
};
#endif

}  // namespace tvr
