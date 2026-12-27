// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 104): the grapple gun, modelled here (nobody's product): a raked black grip, a dark steel housing with an open
// reel in its back, a gas cylinder under a thick barrel, a three-clawed hook folded into the muzzle; its edges worn bright. The trigger, the
// reel, the hook and its claws are apart: they move (vr/grapple.h). The frame as the pistol's (pistol_model.h): metres, the middle of the
// palm at 0, the barrel along -z, up y, his right x.
#include <cmath>
#include <vector>

#include "vr/prop_shapes.h"

namespace tvr::grapple_model {

using shapes::P2;
using shapes::P3;
using shapes::Paint;

inline constexpr float kBarrelY = 0.056f, kMuzzleZ = -0.182f;   // the muzzle: the cable comes out here
inline constexpr float kReelY = 0.061f, kReelZ = -0.012f;       // the reel's axle (along x)
inline constexpr float kTriggerBack = 0.0065f;
inline constexpr float kClawAt = 0.0125f;                       // a claw's hinge from the hook's middle line, on its collar ...
inline constexpr float kClawZ = -0.050f;                        // ... and ahead of the hook's eye
inline constexpr float kClawOpen = 1.02f;                       // rad from folded to spread
inline constexpr float kHookIn = 0.036f;                        // m the hook's shaft sits in the muzzle

inline constexpr Paint kGrip{0.088f, 0.090f, 0.096f, 0.14f}, kRib{0.125f, 0.127f, 0.134f, 0.06f}, kSteel{0.200f, 0.208f, 0.225f, 0.70f}, kDark{0.056f, 0.058f, 0.063f, 0.30f},
    kWorn{0.420f, 0.430f, 0.450f, 0.85f}, kGas{0.150f, 0.158f, 0.175f, 0.80f}, kCable{0.300f, 0.315f, 0.340f, 0.70f}, kClaw{0.205f, 0.214f, 0.232f, 0.78f};

inline PropMesh frame() {
    PropMesh m;
    // the grip, its backstrap and the floor of the housing, one outline (forward, up)
    shapes::plate(m, {{-0.046f, -0.066f}, {-0.002f, -0.070f}, {0.013f, -0.022f}, {0.0225f, 0.004f}, {0.0235f, 0.0165f}, {0.034f, 0.0235f}, {0.090f, 0.0235f},
                      {0.104f, 0.0300f}, {0.104f, 0.0400f}, {-0.034f, 0.0400f}, {-0.0445f, 0.0340f}, {-0.0425f, 0.0290f}, {-0.0285f, 0.022f},
                      {-0.0265f, 0.0f}, {-0.0345f, -0.028f}},
                  -0.0142f, 0.0142f, 0.0038f, kGrip);
    for (int s = -1; s <= 1; s += 2) {
        for (int i = 0; i < 6; i++) {  // the ribs his fingers hold
            const float y = -0.0520f + 0.0105f * static_cast<float>(i), z = 0.0045f - 0.336f * (y + 0.0017f);
            shapes::block(m, {s > 0 ? 0.0136f : -0.0157f, y, -0.0135f + z}, {s > 0 ? 0.0157f : -0.0136f, y + 0.0052f, 0.0135f + z}, 0.0009f, kRib);
        }
        // the housing's cheeks: a plate each side of the reel, a worn rim along the top
        shapes::plate(m, {{-0.0430f, 0.0380f}, {0.1040f, 0.0380f}, {0.1040f, 0.0660f}, {0.0600f, 0.0800f}, {0.0420f, 0.0900f}, {-0.0170f, 0.0900f}, {-0.0430f, 0.0720f}},
                      s > 0 ? 0.0125f : -0.0185f, s > 0 ? 0.0185f : -0.0125f, 0.0018f, kSteel);
        shapes::bar(m, {{s * 0.0155f, 0.0722f, 0.0432f}, {s * 0.0155f, 0.0905f, 0.0168f}, {s * 0.0155f, 0.0905f, -0.0422f}, {s * 0.0155f, 0.0803f, -0.0605f}, {s * 0.0155f, 0.0660f, -0.1045f}},
                    0.0030f, 0.0009f, 6, true, kWorn);
        // the axle's cap with its three bolts, the takedown pin
        shapes::bar(m, {{s * 0.0180f, kReelY, kReelZ}, {s * 0.0204f, kReelY, kReelZ}}, 0.0098f, 0.0098f, 20, true, kDark, {0, 0, 1});
        for (int k = 0; k < 3; k++) {
            const float a = 2.0943951f * static_cast<float>(k) + 0.5f, y = kReelY + 0.0062f * std::sin(a), z = kReelZ + 0.0062f * std::cos(a);
            shapes::bar(m, {{s * 0.0202f, y, z}, {s * 0.0213f, y, z}}, 0.0015f, 0.0015f, 8, true, kWorn, {0, 0, 1});
        }
        shapes::bar(m, {{s * 0.0184f, 0.0465f, -0.0800f}, {s * 0.0197f, 0.0465f, -0.0800f}}, 0.0032f, 0.0032f, 12, true, kWorn, {0, 0, 1});
        shapes::block(m, {s > 0 ? 0.0184f : -0.0194f, 0.0600f, -0.0900f}, {s > 0 ? 0.0194f : -0.0184f, 0.0622f, -0.0480f}, 0.0004f, kDark);  // a vent
        shapes::block(m, {s > 0 ? 0.0184f : -0.0194f, 0.0550f, -0.0900f}, {s > 0 ? 0.0194f : -0.0184f, 0.0572f, -0.0480f}, 0.0004f, kDark);
    }
    shapes::block(m, {-0.0128f, 0.0385f, -0.1040f}, {0.0128f, 0.0700f, -0.0480f}, 0.0015f, kDark);   // between the cheeks, ahead of the reel
    shapes::block(m, {-0.0128f, 0.0385f, 0.0330f}, {0.0128f, 0.0700f, 0.0425f}, 0.0015f, kDark);     // ... and behind it
    // the barrel: a thick tube with two collars, its muzzle's bright lip, the bore
    shapes::bar(m, {{0, kBarrelY, -0.100f}, {0, kBarrelY, -0.1700f}}, 0.0150f, 0.0150f, 24, true, kSteel);
    shapes::bar(m, {{0, kBarrelY, -0.103f}, {0, kBarrelY, -0.1130f}}, 0.0176f, 0.0176f, 24, true, kDark);
    shapes::bar(m, {{0, kBarrelY, -0.163f}, {0, kBarrelY, kMuzzleZ}}, 0.0182f, 0.0182f, 24, true, kSteel);
    shapes::bar(m, {{0, kBarrelY, kMuzzleZ + 0.0006f}, {0, kBarrelY, kMuzzleZ - 0.0008f}}, 0.0168f, 0.0168f, 24, true, kWorn);
    shapes::bar(m, {{0, kBarrelY, kMuzzleZ}, {0, kBarrelY, kMuzzleZ - 0.0014f}}, 0.0136f, 0.0136f, 24, true, kDark);
    // the gas cylinder under it, its neck and valve
    shapes::bar(m, {{0, 0.0292f, -0.1020f}, {0, 0.0292f, -0.1050f}, {0, 0.0292f, -0.1520f}, {0, 0.0292f, -0.1590f}, {0, 0.0292f, -0.1620f}}, 0.0098f, 0.0098f, 20, true, kGas);
    shapes::bar(m, {{0, 0.0292f, -0.1210f}, {0, 0.0292f, -0.1250f}}, 0.0104f, 0.0104f, 20, true, kWorn);
    shapes::block(m, {-0.0050f, 0.0280f, -0.1540f}, {0.0050f, 0.0430f, -0.1480f}, 0.0012f, kDark);     // the strut to the barrel
    // the trigger's guard
    shapes::bar(m, {{0, 0.0255f, -0.0870f}, {0, 0.012f, -0.0880f}, {0, 0.000f, -0.0850f}, {0, -0.0060f, -0.076f}, {0, -0.0072f, -0.060f}, {0, -0.0055f, -0.043f},
                    {0, 0.001f, -0.031f}, {0, 0.008f, -0.0235f}}, 0.0056f, 0.0021f, 10, false, kGrip);
    // the lanyard's ring at the heel, a sight's rib on top
    shapes::bar(m, {{0, -0.0680f, 0.0300f}, {0, -0.0745f, 0.0330f}, {0, -0.0790f, 0.0270f}, {0, -0.0760f, 0.0200f}, {0, -0.0690f, 0.0220f}}, 0.0014f, 0.0014f, 8, false, kWorn);
    shapes::block(m, {-0.0030f, 0.0690f, -0.1010f}, {0.0030f, 0.0745f, -0.0720f}, 0.0008f, kDark);
    return m;
}
inline PropMesh trigger() {
    PropMesh m;
    shapes::plate(m, {{0.0445f, 0.026f}, {0.0535f, 0.026f}, {0.0495f, 0.014f}, {0.0510f, 0.003f}, {0.0555f, -0.0020f}, {0.0520f, -0.0040f}, {0.0455f, 0.002f}, {0.0425f, 0.014f}},
                  -0.0040f, 0.0040f, 0.0010f, kSteel);
    return m;
}
// The reel, about its own axle at 0 (along x): two spoked rims and the cable wound between them.
inline PropMesh reel() {
    PropMesh m;
    for (int i = 0; i < 7; i++) {  // the cable's turns
        const float x = -0.0081f + 0.0027f * static_cast<float>(i);
        shapes::bar(m, {{x - 0.0013f, 0, 0}, {x, 0, 0}, {x + 0.0013f, 0, 0}}, 0.0190f + 0.0008f * static_cast<float>(i & 1), 0.0190f + 0.0008f * static_cast<float>(i & 1), 22, false, kCable, {0, 0, 1});
    }
    for (int s = -1; s <= 1; s += 2) {
        shapes::bar(m, {{s * 0.0097f, 0, 0}, {s * 0.0115f, 0, 0}}, 0.0255f, 0.0255f, 26, true, kDark, {0, 0, 1});
        for (int k = 0; k < 6; k++) {  // notches: they show that it turns
            const float a = 1.0471976f * static_cast<float>(k), y = 0.0222f * std::sin(a), z = 0.0222f * std::cos(a);
            shapes::bar(m, {{s * 0.0096f, y, z}, {s * 0.0118f, y, z}}, 0.0026f, 0.0026f, 8, true, kWorn, {0, 0, 1});
        }
    }
    return m;
}
// The hook without its claws, its eye (where the cable is made fast) at 0, pointing along -z.
inline PropMesh hook() {
    PropMesh m;
    shapes::bar(m, {{0, 0, 0.0030f}, {0, 0.0040f, 0.0005f}, {0, 0, -0.0060f}, {0, -0.0040f, 0.0005f}, {0, 0, 0.0030f}}, 0.0012f, 0.0012f, 8, false, kWorn);  // the eye
    shapes::bar(m, {{0, 0, -0.0050f}, {0, 0, -0.0440f}}, 0.0066f, 0.0066f, 16, true, kClaw);                 // the shaft
    shapes::bar(m, {{0, 0, -0.0150f}, {0, 0, -0.0180f}}, 0.0076f, 0.0076f, 16, true, kWorn);
    shapes::bar(m, {{0, 0, -0.0400f}, {0, 0, -0.0430f}, {0, 0, -0.0550f}, {0, 0, -0.0580f}}, 0.0122f, 0.0122f, 18, true, kDark);  // the collar the claws hang on
    shapes::bar(m, {{0, 0, -0.0570f}, {0, 0, -0.0680f}, {0, 0, -0.0790f}}, 0.0056f, 0.0056f, 12, true, kClaw);  // the spike
    return m;
}
// One claw, its hinge at 0, folded along -z beside the spike; its point turns outward as it opens (about x). Up is y: outward.
inline PropMesh claw() {
    PropMesh m;
    shapes::plate(m, {{-0.0045f, -0.0040f}, {0.0200f, -0.0010f}, {0.0420f, -0.0060f}, {0.0560f, -0.0145f}, {0.0480f, -0.0010f}, {0.0350f, 0.0052f}, {0.0150f, 0.0062f}, {-0.0045f, 0.0040f}},
                  -0.0034f, 0.0034f, 0.0011f, kClaw);
    shapes::plate(m, {{0.0350f, 0.0046f}, {0.0478f, -0.0014f}, {0.0557f, -0.0142f}, {0.0548f, -0.0108f}, {0.0470f, 0.0006f}, {0.0352f, 0.0062f}}, -0.0022f, 0.0022f, 0.0005f, kWorn);  // the ground edge
    shapes::bar(m, {{-0.0046f, 0, 0}, {0.0046f, 0, 0}}, 0.0030f, 0.0030f, 10, true, kWorn, {0, 0, 1});  // the hinge's pin
    return m;
}
// Grit where it bites: a few chips of stone, thrown outward (scaled by the glue).
inline PropMesh grit() {
    PropMesh m;
    for (int k = 0; k < 12; k++) {
        const float a = 2.39996f * static_cast<float>(k), u = 0.25f + 0.75f * static_cast<float>((k * 5) % 12) / 12.0f, r = std::sqrt(std::fmax(0.0f, 1 - u * u)), w = 0.045f + 0.012f * static_cast<float>(k % 4);
        const P3 d{r * std::cos(a), r * std::sin(a), u};
        const float g = 0.30f + 0.05f * static_cast<float>(k % 5);
        const Paint p{g, g * 0.97f, g * 0.92f, 0.03f};
        const P3 s = shapes::unit(shapes::cross(d, {0.31f, 0.95f, 0.1f})), t = shapes::cross(d, s);
        const auto at = [&](float i, float j, float l) { return P3{d.x + (s.x * i + t.x * j + d.x * l) * w, d.y + (s.y * i + t.y * j + d.y * l) * w, d.z + (s.z * i + t.z * j + d.z * l) * w}; };
        const P3 c0 = at(1, 0, 0), c1 = at(-0.5f, 0.87f, 0.1f), c2 = at(-0.5f, -0.87f, -0.2f), c3 = at(0.1f, 0, 1.1f);
        shapes::face(m, {c0, c1, c3}, p), shapes::face(m, {c1, c2, c3}, p), shapes::face(m, {c2, c0, c3}, p), shapes::face(m, {c0, c2, c1}, p);
    }
    return m;
}

}  // namespace tvr::grapple_model
