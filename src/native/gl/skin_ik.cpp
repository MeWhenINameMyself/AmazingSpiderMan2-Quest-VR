// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: Spider-Man's whole body following the player's on the game's own skeleton (skin_ik.h says how).
// 0.6.0: the skeleton is a table (notes/swarm/session13/spiderman_skeleton.json); nothing is learned or guessed.
#include "gl/skin_ik.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/log.h"
#include "vr/body_calib.h"  // 0.6.9 (menus F): the calibrated arm

namespace tvr {
// vr/player.h (not included here: it pulls in the runtime's headers). His skeleton's nodes, read-only.
int player_joint_matrices(const char* const* names, int n, float (*out)[16], bool* ok, unsigned* model);
}  // namespace tvr

namespace tvr::glx::skin {
namespace {

constexpr int kJoints_n = 84;
constexpr int kSlots_n = 54;
constexpr int kMaxPalette = 64;   // a palette's most (gl_layer passes at most 64)
constexpr float kPi = 3.14159265358979f;
constexpr float kDeg = kPi / 180.0f;
constexpr float kEase = 0.15f;    // seconds: every part eases in and out over this

// ---- his skeleton (generated from notes/swarm/session13/spiderman_skeleton.json; tools/test_ik.py checks it)

struct JointRow {
    const char* name;
    int parent;
    int slot;
    float pos[3];
    float quat[4];
};

// 84 joints: name, parent, skin slot, bind pose (absolute, model space: cm, Z up, he faces -Y): position, quaternion xyzw
const JointRow kJoints[kJoints_n] = {
    {"Bip001", -1, -1, {-0.01065f, 3.67868f, 94.3109f}, {0.0f, 0.0f, -0.7071064f, 0.7071072f}},
    {"Bip001_Footsteps", 0, -1, {-0.01065f, 3.67868f, 1.23487f}, {0.0f, 0.0f, 0.0f, 1.0f}},
    {"Bip001_Pelvis", 0, 26, {-0.01065f, 3.67868f, 94.3109f}, {-0.7071063f, -9e-07f, -0.7071073f, 1e-06f}},
    {"Bip001_Spine", 2, 51, {-0.01065f, 1.77464f, 103.626f}, {-0.7071067f, 0.0002821f, -0.7071068f, 0.000281f}},
    {"Bip001_L_Thigh", 3, 22, {9.40874f, 3.67869f, 94.3109f}, {-0.8194018f, -0.0101928f, 0.5729388f, 0.0147613f}},
    {"Bip001_L_Calf", 4, 1, {23.9294f, 5.10077f, 54.6063f}, {-0.8186654f, -0.0361972f, 0.5721815f, 0.0329402f}},
    {"Bip001_L_Foot", 5, 18, {39.3939f, 9.47756f, 12.4254f}, {0.7675404f, 0.0019664f, -0.6408664f, 0.0129694f}},
    {"Bip001_L_Toe0", 6, 23, {41.8133f, -4.3087f, 2.82737f}, {0.5401951f, -0.5375694f, -0.4485513f, 0.4669156f}},
    {"Bip001_L_Toe0Nub", 7, -1, {41.9683f, -12.1979f, 2.9646f}, {-0.5375694f, -0.5401951f, 0.4669156f, 0.4485513f}},
    {"dummy_l_foot", 6, -1, {41.0596f, -1e-05f, 3.88683f}, {0.7071069f, -1e-07f, 1e-07f, 0.7071067f}},
    {"Bip001_R_Thigh", 3, 48, {-9.43004f, 3.67866f, 94.3109f}, {-0.5729387f, -0.0147621f, 0.8194019f, 0.0101917f}},
    {"Bip001_R_Calf", 10, 27, {-23.9507f, 5.10071f, 54.6063f}, {-0.5721815f, -0.0329409f, 0.8186655f, 0.0361962f}},
    {"Bip001_R_Foot", 11, 44, {-39.4152f, 9.47746f, 12.4254f}, {-0.6408571f, 0.0105708f, 0.7675772f, 0.0039674f}},
    {"Bip001_R_Toe0", 12, 49, {-41.8537f, -4.24937f, 2.63588f}, {0.450229f, -0.4652252f, -0.5416504f, 0.5361662f}},
    {"Bip001_R_Toe0Nub", 13, -1, {-42.0087f, -12.1392f, 2.72381f}, {0.450229f, -0.4652252f, -0.5416504f, 0.5361662f}},
    {"dummy_r_foot", 12, -1, {-40.9742f, -0.0f, 3.93693f}, {0.7071068f, -0.0f, -1e-07f, 0.7071067f}},
    {"Bip001_Spine1", 3, 52, {-0.01065f, 1.77729f, 114.622f}, {-0.7071067f, 0.0002821f, -0.7071068f, 0.000281f}},
    {"Bip001_Spine2", 16, 53, {-0.01065f, 1.78125f, 128.938f}, {-0.7071067f, 0.0002821f, -0.7071068f, 0.000281f}},
    {"Bip001_Neck", 17, 25, {-0.01065f, 4.37536f, 152.761f}, {-0.702949f, 0.0765696f, -0.7029488f, 0.0765685f}},
    {"Bip001_Head", 18, 0, {-0.01065f, 2.91762f, 159.373f}, {0.7071061f, -9e-07f, 0.7071075f, 1e-06f}},
    {"Bip001_HeadNub", 19, -1, {-0.0107f, 2.91763f, 184.283f}, {0.7071061f, -9e-07f, 0.7071075f, 1e-06f}},
    {"spiderman_head", 19, -1, {1e-05f, -0.04886f, 188.107f}, {0.0070563f, -1e-06f, 2e-07f, 0.9999751f}},
    {"Bip001_L_Clavicle", 18, 2, {4.87379f, 8.3173f, 144.934f}, {0.0137735f, 0.1519016f, -0.089247f, 0.9842617f}},
    {"Bip001_L_UpperArm", 22, 24, {21.4431f, 5.28758f, 139.608f}, {0.0035247f, 0.3823782f, -0.0053186f, 0.9239839f}},
    {"Bip001_L_ForeTwist", 23, 19, {36.1561f, 5.13925f, 124.913f}, {-0.0681632f, 0.3841296f, -0.0834234f, 0.9169726f}},
    {"Bip001_L_ForeTwist1", 24, 20, {44.1974f, 2.7493f, 116.847f}, {-0.1016234f, 0.3869213f, -0.0693317f, 0.9138696f}},
    {"Bip001_L_Forearm", 23, -1, {36.1561f, 5.13925f, 124.913f}, {-0.0346119f, 0.3808248f, -0.0974036f, 0.9188509f}},
    {"Bip001_L_Hand", 26, 21, {52.2388f, 0.35935f, 108.781f}, {-0.7239241f, 0.3148883f, 0.2713012f, 0.5506133f}},
    {"Bip001_L_Finger0", 27, 3, {53.8916f, -4.10066f, 106.098f}, {-0.1793959f, 0.4975572f, -0.3073707f, 0.7910608f}},
    {"Bip001_L_Finger01", 28, 4, {55.109f, -6.66244f, 103.49f}, {-0.1543512f, 0.5058871f, -0.2675249f, 0.8054094f}},
    {"Bip001_L_Finger02", 29, 6, {56.1798f, -8.48458f, 101.217f}, {-0.1543512f, 0.5058871f, -0.2675249f, 0.8054094f}},
    {"Bip001_L_Finger0Nub", 30, -1, {56.9683f, -9.82639f, 99.5435f}, {-0.1543512f, 0.5058871f, -0.2675249f, 0.8054094f}},
    {"Bip001_L_Finger1", 27, 5, {59.9464f, -5.06225f, 101.346f}, {-0.6629702f, 0.4649557f, 0.2402692f, 0.5353107f}},
    {"Bip001_L_Finger11", 32, 10, {61.1352f, -6.00685f, 99.1996f}, {-0.600011f, 0.5437831f, 0.3049668f, 0.5012804f}},
    {"Bip001_L_Finger12", 33, 11, {61.7451f, -6.95707f, 96.7031f}, {-0.600011f, 0.5437831f, 0.3049668f, 0.5012804f}},
    {"Bip001_L_Finger1Nub", 34, -1, {62.3556f, -7.9082f, 94.2043f}, {-0.600011f, 0.5437831f, 0.3049668f, 0.5012804f}},
    {"Bip001_L_Finger2", 27, 7, {60.2173f, -2.43885f, 100.888f}, {-0.68682f, 0.4354583f, 0.3495545f, 0.4652592f}},
    {"Bip001_L_Finger21", 36, 12, {61.6412f, -3.47127f, 97.5388f}, {-0.664873f, 0.4682835f, 0.3717263f, 0.4477432f}},
    {"Bip001_L_Finger22", 37, 13, {62.4958f, -4.34008f, 94.8f}, {-0.6189245f, 0.5275206f, 0.4113786f, 0.4116091f}},
    {"Bip001_L_Finger2Nub", 38, -1, {62.7666f, -5.15115f, 92.3655f}, {-0.6189245f, 0.5275206f, 0.4113786f, 0.4116091f}},
    {"Bip001_L_Finger3", 27, 8, {59.5512f, -0.32774f, 99.6138f}, {-0.6876961f, 0.3844173f, 0.481719f, 0.3837241f}},
    {"Bip001_L_Finger31", 40, 14, {60.301f, -0.82392f, 96.6262f}, {-0.6348922f, 0.4664916f, 0.5254651f, 0.3212224f}},
    {"Bip001_L_Finger32", 41, 15, {60.3345f, -1.50436f, 94.0436f}, {-0.6348922f, 0.4664916f, 0.5254651f, 0.3212224f}},
    {"Bip001_L_Finger3Nub", 42, -1, {60.3649f, -2.12084f, 91.7038f}, {-0.6348922f, 0.4664916f, 0.5254651f, 0.3212224f}},
    {"Bip001_L_Finger4", 27, 9, {57.7939f, 1.81716f, 99.1795f}, {-0.6732714f, 0.335692f, 0.5934985f, 0.2859652f}},
    {"Bip001_L_Finger41", 44, 16, {57.9928f, 1.49784f, 96.3683f}, {-0.6379175f, 0.3988042f, 0.6182202f, 0.2276409f}},
    {"Bip001_L_Finger42", 45, 17, {57.8372f, 1.06887f, 94.5374f}, {-0.6379175f, 0.3988042f, 0.6182202f, 0.2276409f}},
    {"Bip001_L_Finger4Nub", 46, -1, {57.6487f, 0.54928f, 92.3198f}, {-0.6379175f, 0.3988042f, 0.6182202f, 0.2276409f}},
    {"dummy_l_hand", 27, -1, {54.6611f, -0.47472f, 102.307f}, {-0.7239241f, 0.3148883f, 0.2713012f, 0.5506133f}},
    {"MChurt_BOSS_leftarm", 22, -1, {20.2934f, -1.71567f, 147.464f}, {1e-07f, -0.0f, -1e-07f, 1.0f}},
    {"Bip001_R_Clavicle", 18, 28, {-4.89512f, 8.31729f, 144.934f}, {-0.0892482f, 0.9842616f, 0.0137738f, 0.1519016f}},
    {"Bip001_R_UpperArm", 50, 50, {-21.4644f, 5.28753f, 139.608f}, {-0.0053197f, 0.9239838f, 0.0035253f, 0.3823783f}},
    {"Bip001_R_ForeTwist", 51, 45, {-36.1774f, 5.13916f, 124.913f}, {-0.0834245f, 0.9169725f, -0.0681626f, 0.3841297f}},
    {"Bip001_R_ForeTwist1", 52, 46, {-44.2188f, 2.74919f, 116.847f}, {-0.0693328f, 0.9138695f, -0.1016229f, 0.3869215f}},
    {"Bip001_R_Forearm", 51, -1, {-36.1774f, 5.13916f, 124.913f}, {-0.0974047f, 0.9188508f, -0.0346114f, 0.3808249f}},
    {"Bip001_R_Hand", 54, 47, {-52.2601f, 0.35922f, 108.781f}, {0.2713006f, 0.5506136f, -0.7239236f, 0.3148892f}},
    {"Bip001_R_Finger0", 55, 29, {-53.9129f, -4.10079f, 106.098f}, {-0.3073715f, 0.7910604f, -0.1793954f, 0.4975575f}},
    {"Bip001_R_Finger01", 56, 30, {-55.1303f, -6.66257f, 103.49f}, {-0.2675257f, 0.8054091f, -0.1543507f, 0.5058874f}},
    {"Bip001_R_Finger02", 57, 32, {-56.2011f, -8.48472f, 101.217f}, {-0.2675257f, 0.8054091f, -0.1543507f, 0.5058874f}},
    {"Bip001_R_Finger0Nub", 58, -1, {-56.9896f, -9.82653f, 99.5435f}, {0.8054091f, 0.2675257f, 0.5058874f, 0.1543506f}},
    {"Bip001_R_Finger1", 55, 31, {-59.9677f, -5.0624f, 101.346f}, {0.2402687f, 0.535311f, -0.6629695f, 0.4649565f}},
    {"Bip001_R_Finger11", 60, 36, {-61.1565f, -6.007f, 99.1996f}, {0.3049663f, 0.5012808f, -0.6000102f, 0.5437838f}},
    {"Bip001_R_Finger12", 61, 37, {-61.7664f, -6.95722f, 96.7031f}, {0.3049663f, 0.5012808f, -0.6000102f, 0.5437838f}},
    {"Bip001_R_Finger1Nub", 62, -1, {-62.3769f, -7.90836f, 94.2042f}, {0.5012808f, -0.3049663f, 0.5437839f, 0.6000102f}},
    {"Bip001_R_Finger2", 55, 33, {-60.2386f, -2.439f, 100.888f}, {0.349554f, 0.4652596f, -0.6868194f, 0.4354591f}},
    {"Bip001_R_Finger21", 64, 38, {-61.6625f, -3.47142f, 97.5388f}, {0.3717259f, 0.4477437f, -0.6648724f, 0.4682843f}},
    {"Bip001_R_Finger22", 65, 39, {-62.517f, -4.34023f, 94.7999f}, {0.4113782f, 0.4116096f, -0.6189238f, 0.5275214f}},
    {"Bip001_R_Finger2Nub", 66, -1, {-62.7879f, -5.15129f, 92.3655f}, {0.4116096f, -0.4113783f, 0.5275214f, 0.6189238f}},
    {"Bip001_R_Finger3", 55, 34, {-59.5725f, -0.32788f, 99.6138f}, {0.4817186f, 0.3837248f, -0.6876956f, 0.3844181f}},
    {"Bip001_R_Finger31", 68, 40, {-60.3224f, -0.82405f, 96.6262f}, {0.5254648f, 0.3212231f, -0.6348916f, 0.4664924f}},
    {"Bip001_R_Finger32", 69, 41, {-60.3559f, -1.50449f, 94.0436f}, {0.5254648f, 0.3212231f, -0.6348916f, 0.4664924f}},
    {"Bip001_R_Finger3Nub", 70, -1, {-60.3862f, -2.12098f, 91.7038f}, {0.3212231f, -0.5254648f, 0.4664924f, 0.6348916f}},
    {"Bip001_R_Finger4", 55, 35, {-57.8152f, 1.81702f, 99.1795f}, {0.5934982f, 0.285966f, -0.6732709f, 0.3356927f}},
    {"Bip001_R_Finger41", 72, 42, {-58.0142f, 1.4977f, 96.3682f}, {0.61822f, 0.2276417f, -0.6379169f, 0.3988049f}},
    {"Bip001_R_Finger42", 73, 43, {-57.8585f, 1.06873f, 94.5374f}, {0.61822f, 0.2276417f, -0.6379169f, 0.3988049f}},
    {"Bip001_R_Finger4Nub", 74, -1, {-57.67f, 0.54914f, 92.3197f}, {0.2276416f, -0.61822f, 0.3988049f, 0.6379169f}},
    {"Point_GroundFight_f6", 55, -1, {-67.24f, -13.6645f, 40.2227f}, {0.3325919f, 0.5794841f, -0.6005615f, 0.4392113f}},
    {"dummy_r_hand", 55, -1, {-54.7958f, -2.15018f, 101.219f}, {0.2713006f, 0.5506136f, -0.7239236f, 0.3148892f}},
    {"MChurt_BOSS_rightarm", 50, -1, {-20.3653f, -0.07086f, 145.771f}, {1e-07f, -4e-07f, -1e-07f, 1.0f}},
    {"MChurt_BOSS_chest", 17, -1, {0.18473f, -12.1392f, 134.595f}, {-1e-07f, -0.0f, -1.5e-06f, 1.0f}},
    {"back", 17, -1, {-1e-05f, 19.6073f, 134.397f}, {-1e-07f, -0.0f, -1.5e-06f, 1.0f}},
    {"dummy_chest", 17, -1, {0.47885f, 2.86883f, 134.463f}, {0.7071068f, -1e-06f, -9e-07f, 0.7071068f}},
    {"dummy_rock", 17, -1, {-2.19225f, -17.2646f, 217.749f}, {0.1052891f, 0.3471173f, 0.1435299f, 0.920773f}},
    {"MChurt_BOSS_stomach", 3, -1, {0.18472f, -11.4009f, 112.711f}, {-1e-07f, -0.0f, -1.5e-06f, 1.0f}},
};
// the 54 skin slots' inverse binds (column-major, the last row 0 0 0 1 left out: m[0..2] column 0, .. m[9..11] the translation)
const float kInverseBind[kSlots_n][12] = {
    {-1.88000001e-06f, -2.58999989e-06f, 1.0f, 2.69999987e-07f, -1.0f, -2.58999989e-06f, 1.0f, 2.69999987e-07f, 1.88000001e-06f, -159.373367f, 2.9175806f, 0.0103532402f},  // 0 Bip001_Head
    {0.342596024f, 0.0215713698f, -0.939235091f, 0.0969623104f, -0.995209336f, 0.0125110997f, -0.934465647f, -0.095356673f, -0.343046397f, 42.3350372f, 9.76722336f, 41.1440201f},  // 1 Bip001_L_Calf
    {0.937921822f, 0.179869145f, 0.296563387f, -0.17150028f, 0.983690619f, -0.0542270206f, -0.301480323f, 0.0f, 0.953472376f, 40.5500107f, -9.0582962f, -139.185181f},  // 2 Bip001_L_Clavicle
    {0.315920293f, 0.307777852f, 0.897478282f, -0.664817154f, 0.746680796f, -0.0220424496f, -0.676913857f, -0.589695454f, 0.440507621f, 52.067791f, 49.0409355f, -95.1940765f},  // 3 Bip001_L_Finger0
    {0.345017493f, 0.274764985f, 0.897478342f, -0.587102652f, 0.809212446f, -0.0220424794f, -0.732307017f, -0.519306839f, 0.44050765f, 52.8613281f, 43.9923401f, -95.1940918f},  // 4 Bip001_L_Finger01
    {0.452173918f, -0.873741031f, 0.179208547f, -0.359265983f, 0.00548230018f, 0.933219194f, -0.816374242f, -0.486360967f, -0.311426371f, 53.8114166f, 101.696121f, 25.5431099f},  // 5 Bip001_L_Finger1
    {0.345017493f, 0.274764985f, 0.897478342f, -0.587102652f, 0.809212446f, -0.0220424794f, -0.732307017f, -0.519306839f, 0.44050765f, 49.7576904f, 43.9923325f, -95.1940918f},  // 6 Bip001_L_Finger02
    {0.376375616f, -0.923429906f, -0.074960418f, -0.272895962f, -0.1878203f, 0.943531394f, -0.885364056f, -0.334665805f, -0.322691143f, 65.9929962f, 88.9122772f, 39.3708038f},  // 7 Bip001_L_Finger2
    {0.240340263f, -0.898418963f, -0.367532551f, -0.15903005f, -0.409958571f, 0.898133397f, -0.957572997f, -0.157409027f, -0.241405144f, 81.0228271f, 69.0476761f, 46.2286263f},  // 8 Bip001_L_Finger3
    {0.0701408312f, -0.791463196f, -0.607178926f, -0.112583771f, -0.611069739f, 0.783529341f, -0.991163373f, 0.0134010101f, -0.131966829f, 94.4539719f, 45.5230637f, 46.7558441f},  // 9 Bip001_L_Finger4
    {0.222590402f, -0.958299637f, 0.179208547f, -0.346803844f, 0.0939639434f, 0.933219135f, -0.911142528f, -0.269875914f, -0.311426401f, 74.6936569f, 85.9218903f, 25.5431137f},  // 10 Bip001_L_Finger11
    {0.222590402f, -0.958299637f, 0.179208547f, -0.346803844f, 0.0939639434f, 0.933219135f, -0.911142528f, -0.269875914f, -0.311426401f, 71.9537201f, 85.9218979f, 25.5431137f},  // 11 Bip001_L_Finger12
    {0.285060197f, -0.955574095f, -0.0749604106f, -0.289822221f, -0.160473451f, 0.943531394f, -0.913643241f, -0.24723807f, -0.322691172f, 70.5381699f, 82.4610138f, 39.3708038f},  // 12 Bip001_L_Finger21
    {0.10497918f, -0.991645396f, -0.074960418f, -0.314336568f, -0.104600161f, 0.943531394f, -0.943489313f, -0.0754883513f, -0.322691143f, 81.5177612f, 68.6759415f, 39.3708038f},  // 13 Bip001_L_Finger22
    {0.01254394f, -0.929926217f, -0.367532551f, -0.254761487f, -0.358403653f, 0.898133397f, -0.966922641f, 0.0823668316f, -0.241405189f, 92.4637375f, 47.8214417f, 46.2286301f},  // 14 Bip001_L_Finger31
    {0.01254394f, -0.929926217f, -0.367532551f, -0.254761487f, -0.358403653f, 0.898133397f, -0.966922641f, 0.0823668316f, -0.241405189f, 89.7928391f, 47.8214417f, 46.2286301f},  // 15 Bip001_L_Finger32
    {-0.0824819282f, -0.790272415f, -0.607178986f, -0.227344006f, -0.578269899f, 0.783529341f, -0.970315039f, 0.202665433f, -0.131966829f, 98.6314545f, 27.1657944f, 46.7558441f},  // 16 Bip001_L_Finger41
    {-0.0824819282f, -0.790272415f, -0.607178986f, -0.227344006f, -0.578269899f, 0.783529341f, -0.970315039f, 0.202665433f, -0.131966829f, 96.7445908f, 27.1657963f, 46.7558479f},  // 17 Bip001_L_Finger42
    {0.178572714f, 0.0196419097f, -0.983730733f, -0.0136046996f, -0.999655843f, -0.0224294793f, -0.983832598f, 0.0173886605f, -0.17824401f, 5.31875658f, 8.48447132f, 41.1802902f},  // 18 Bip001_L_Foot
    {0.690970063f, 0.100626729f, 0.715845525f, -0.205360755f, 0.9767887f, 0.0609168485f, -0.693099916f, -0.189098284f, 0.695596397f, 62.6499214f, 14.9626293f, -113.084343f},  // 19 Bip001_L_ForeTwist
    {0.690970123f, 0.0480796397f, 0.72128284f, -0.205360785f, 0.969731688f, 0.132089347f, -0.693099976f, -0.239392936f, 0.679929197f, 51.0121269f, 23.1812553f, -111.689667f},  // 20 Bip001_L_ForeTwist1
    {0.654482186f, -0.754674613f, -0.0460398793f, -0.157146201f, -0.195341021f, 0.968063533f, -0.739566326f, -0.626345277f, -0.246441394f, 46.3177338f, 107.627853f, 28.865284f},  // 21 Bip001_L_Hand
    {0.343274444f, -0.000210579994f, -0.939235151f, 0.0336186588f, -0.999356389f, 0.0125111099f, -0.938633204f, -0.0358705707f, -0.343046367f, 85.1699142f, 7.06128788f, 41.1440125f},  // 22 Bip001_L_Thigh
    {0.0196419097f, -0.161913455f, -0.986609578f, -0.999655783f, 0.0139820101f, -0.0221962407f, 0.0173886605f, 0.98670578f, -0.161583066f, -5.17766809f, 4.04059029f, 41.6146088f},  // 23 Bip001_L_Toe0
    {0.707517266f, 0.0125240497f, 0.706585288f, -0.0071329698f, 0.99991858f, -0.0105809299f, -0.706660211f, 0.00244612992f, 0.707548916f, 83.5220032f, -5.89720964f, -113.875122f},  // 24 Bip001_L_UpperArm
    {2.90000003e-07f, -1.43e-06f, 1.0f, -0.215296432f, -0.976548791f, -1.33000003e-06f, 0.976548731f, -0.215296417f, -5.90000013e-07f, -148.236862f, 37.1617165f, 0.0107451901f},  // 25 Bip001_Neck
    {-1.37999996e-06f, 2.75000002e-06f, 1.0f, 0.0f, -1.0f, 2.75000002e-06f, 1.0f, 0.0f, 1.37999996e-06f, -94.3109283f, 3.67867875f, 0.0105106505f},  // 26 Bip001_Pelvis
    {-0.342596471f, -0.0215686597f, -0.939235032f, 0.0969613716f, -0.995209336f, -0.0125136804f, -0.934465587f, -0.0953566581f, 0.343046516f, 42.3277321f, 9.76676369f, -41.1640282f},  // 27 Bip001_R_Calf
    {-0.937921405f, -0.179871842f, 0.296563238f, -0.171502829f, 0.983690083f, 0.0542278215f, -0.301480353f, 0.0f, -0.953472376f, 40.5300369f, -9.06212521f, 139.191498f},  // 28 Bip001_R_Clavicle
    {-0.315918446f, -0.307779938f, 0.897478282f, -0.664817989f, 0.746679902f, 0.0220448598f, -0.676913917f, -0.589695394f, -0.440507621f, 52.0610695f, 49.0343704f, 95.2132034f},  // 29 Bip001_R_Finger0
    {-0.345015883f, -0.27476725f, 0.897478342f, -0.587103546f, 0.809211731f, 0.0220449008f, -0.732307017f, -0.519306958f, -0.44050765f, 52.8539734f, 43.986496f, 95.2132111f},  // 30 Bip001_R_Finger01
    {-0.452172935f, 0.87374109f, 0.17921111f, -0.359267235f, 0.0054847002f, -0.933218598f, -0.816374242f, -0.486360908f, 0.311426371f, 53.8017845f, 101.714737f, -25.5392914f},  // 31 Bip001_R_Finger1
    {-0.345015883f, -0.27476725f, 0.897478342f, -0.587103546f, 0.809211731f, 0.0220449008f, -0.732307017f, -0.519306958f, -0.44050765f, 49.7503395f, 43.9864922f, 95.2132111f},  // 32 Bip001_R_Finger02
    {-0.37637493f, 0.923430443f, -0.0749578401f, -0.272896945f, -0.187817797f, -0.943531513f, -0.885363996f, -0.334665865f, 0.322691143f, 65.9849625f, 88.9319611f, -39.3724022f},  // 33 Bip001_R_Finger2
    {-0.240339845f, 0.898420155f, -0.367530137f, -0.159030691f, -0.409956127f, -0.898134351f, -0.957573056f, -0.157408997f, 0.241405129f, 81.0177078f, 69.0668106f, -46.2364578f},  // 34 Bip001_R_Finger3
    {-0.0701405331f, 0.791465044f, -0.6071769f, -0.112583973f, -0.611067653f, -0.78353107f, -0.991163492f, 0.0134010697f, 0.131966785f, 94.4524841f, 45.5399284f, -46.7687836f},  // 35 Bip001_R_Finger4
    {-0.222589493f, 0.958299518f, 0.17921114f, -0.3468045f, 0.0939665809f, -0.933218658f, -0.911142647f, -0.269875914f, 0.311426401f, 74.6889267f, 85.9423218f, -25.5392952f},  // 36 Bip001_R_Finger11
    {-0.222589493f, 0.958299518f, 0.17921114f, -0.3468045f, 0.0939665809f, -0.933218658f, -0.911142647f, -0.269875914f, 0.311426401f, 71.9489899f, 85.9423218f, -25.5392952f},  // 37 Bip001_R_Finger12
    {-0.285059422f, 0.955574632f, -0.0749578327f, -0.289822966f, -0.160470858f, -0.943531513f, -0.913643181f, -0.2472381f, 0.322691113f, 70.5320892f, 82.4813843f, -39.3723984f},  // 38 Bip001_R_Finger21
    {-0.10497833f, 0.991645753f, -0.0749578401f, -0.314336836f, -0.104597479f, -0.943531573f, -0.943489373f, -0.0754884109f, 0.322691172f, 81.5155258f, 68.6970749f, -39.372406f},  // 39 Bip001_R_Finger22
    {-0.0125432499f, 0.92992723f, -0.367530137f, -0.254761487f, -0.35840115f, -0.898134351f, -0.966922641f, 0.0823668465f, 0.241405159f, 92.4634705f, 47.8412514f, -46.2364616f},  // 40 Bip001_R_Finger31
    {-0.0125432499f, 0.92992723f, -0.367530137f, -0.254761487f, -0.35840115f, -0.898134351f, -0.966922641f, 0.0823668465f, 0.241405159f, 89.792572f, 47.8412514f, -46.2364578f},  // 41 Bip001_R_Finger32
    {0.0824825913f, 0.790274143f, -0.60717684f, -0.227343783f, -0.578267753f, -0.78353107f, -0.970315099f, 0.202665538f, 0.131966785f, 98.6332245f, 27.1826286f, -46.7687759f},  // 42 Bip001_R_Finger41
    {0.0824825913f, 0.790274143f, -0.60717684f, -0.227343783f, -0.578267753f, -0.78353107f, -0.970315099f, 0.202665538f, 0.131966785f, 96.7463531f, 27.1826248f, -46.7687759f},  // 43 Bip001_R_Finger42
    {-0.178572863f, -0.0196391698f, -0.983730793f, -0.00745820021f, -0.999745131f, 0.0213127397f, -0.983898461f, 0.0111427698f, 0.178380832f, 5.25751019f, 8.56250477f, -41.1923981f},  // 44 Bip001_R_Foot
    {-0.690969527f, -0.100629397f, 0.715845704f, -0.205362648f, 0.976788402f, -0.0609149113f, -0.693099976f, -0.189098313f, -0.695596457f, 62.6352081f, 14.9604902f, 113.099602f},  // 45 Bip001_R_ForeTwist
    {-0.690969586f, -0.0480822809f, 0.721283257f, -0.205362678f, 0.969731569f, -0.132087395f, -0.693100095f, -0.239392966f, -0.679929137f, 50.9974213f, 23.1802349f, 111.705032f},  // 46 Bip001_R_ForeTwist1
    {-0.654481769f, 0.754675269f, -0.0460372195f, -0.157148004f, -0.195338979f, -0.968063772f, -0.739566445f, -0.626345336f, 0.246441424f, 46.3037987f, 107.643944f, -28.8662682f},  // 47 Bip001_R_Hand
    {-0.343274713f, 0.000213320003f, -0.939235032f, 0.03361772f, -0.999356389f, -0.0125136897f, -0.938633144f, -0.0358705707f, 0.343046576f, 85.1625977f, 7.06129265f, -41.164032f},  // 48 Bip001_R_Thigh
    {-0.0196391996f, 0.161913589f, -0.986609697f, -0.99974519f, 0.00781739037f, 0.0211835895f, 0.0111426497f, 0.986774027f, 0.161718786f, -5.0996356f, 4.20890045f, -41.62957f},  // 49 Bip001_R_Toe0
    {-0.707517266f, -0.0125267897f, 0.706585288f, -0.00713491021f, 0.99991858f, 0.0105828699f, -0.706660271f, 0.00244612992f, -0.707548976f, 83.5069504f, -5.8974762f, 113.890167f},  // 50 Bip001_R_UpperArm
    {0.0f, -1.39999997e-06f, 1.00000012f, -0.000796310022f, -0.999999762f, -1.39999997e-06f, 0.999999702f, -0.000796310022f, 0.0f, -103.624496f, 1.85716188f, 0.0106536997f},  // 51 Bip001_Spine
    {0.0f, -1.39999997e-06f, 1.00000012f, -0.000796310022f, -0.999999762f, -1.39999997e-06f, 0.999999702f, -0.000796310022f, 0.0f, -114.620644f, 1.86856151f, 0.0106537296f},  // 52 Bip001_Spine1
    {0.0f, -1.39999997e-06f, 1.00000012f, -0.000796310022f, -0.999999762f, -1.39999997e-06f, 0.999999702f, -0.000796310022f, 0.0f, -128.936768f, 1.88392985f, 0.0106537696f},  // 53 Bip001_Spine2
};

// ---- small math (column vectors; M3 m[row][col], its columns a frame's axes)

struct V {
    float x = 0, y = 0, z = 0;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator-(V a) { return {-a.x, -a.y, -a.z}; }
inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V a) { return std::sqrt(dot(a, a)); }
inline V unit(V a) {
    const float l = len(a);
    return l > 1e-9f ? a * (1.0f / l) : V{0, 0, 0};
}
inline V vec(const float* p) { return {p[0], p[1], p[2]}; }
inline V perp(V a, V axis) { return a - axis * dot(a, axis); }  // axis unit
inline bool finite(V a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline void put(V a, float* o) { o[0] = a.x, o[1] = a.y, o[2] = a.z; }

struct M3 {
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
};
inline V mul(const M3& a, V v) {
    return {a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z, a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z,
            a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z};
}
inline M3 mul(const M3& a, const M3& b) {
    M3 o;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) o.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
    }
    return o;
}
inline M3 tr(const M3& a) {
    M3 o;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) o.m[i][j] = a.m[j][i];
    }
    return o;
}
inline V col(const M3& a, int c) { return {a.m[0][c], a.m[1][c], a.m[2][c]}; }
inline M3 cols(V x, V y, V z) {
    M3 o;
    const V c[3] = {x, y, z};
    for (int j = 0; j < 3; j++) {
        o.m[0][j] = c[j].x;
        o.m[1][j] = c[j].y;
        o.m[2][j] = c[j].z;
    }
    return o;
}
// The right-handed frame with its X along `x` (unit) and its Z as near `z` as a right angle allows.
inline M3 basis(V x, V z) {
    V zz = unit(perp(z, x));
    if (len(zz) < 0.5f) zz = unit(perp(std::fabs(x.z) < 0.9f ? V{0, 0, 1} : V{1, 0, 0}, x));
    return cols(x, cross(zz, x), zz);
}
// A matrix's rotation (its columns made unit and at right angles), and its scale (the first column's length).
inline M3 orthonormal(const M3& a, float* scale = nullptr) {
    const V x0 = col(a, 0), y0 = col(a, 1);
    if (scale != nullptr) *scale = len(x0);
    const V x = unit(x0);
    const V y = unit(perp(y0, x));
    return cols(x, y, cross(x, y));
}
inline M3 axis_angle(V k, float a) {
    const float c = std::cos(a), s = std::sin(a), t = 1 - c;
    M3 r;
    r.m[0][0] = t * k.x * k.x + c, r.m[0][1] = t * k.x * k.y - s * k.z, r.m[0][2] = t * k.x * k.z + s * k.y;
    r.m[1][0] = t * k.x * k.y + s * k.z, r.m[1][1] = t * k.y * k.y + c, r.m[1][2] = t * k.y * k.z - s * k.x;
    r.m[2][0] = t * k.x * k.z - s * k.y, r.m[2][1] = t * k.y * k.z + s * k.x, r.m[2][2] = t * k.z * k.z + c;
    return r;
}

struct Q {
    float x = 0, y = 0, z = 0, w = 1;
};
inline M3 from_quat(Q q) {
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n > 1e-12f) q = {q.x / n, q.y / n, q.z / n, q.w / n};
    M3 r;
    r.m[0][0] = 1 - 2 * (q.y * q.y + q.z * q.z), r.m[0][1] = 2 * (q.x * q.y - q.z * q.w),
    r.m[0][2] = 2 * (q.x * q.z + q.y * q.w);
    r.m[1][0] = 2 * (q.x * q.y + q.z * q.w), r.m[1][1] = 1 - 2 * (q.x * q.x + q.z * q.z),
    r.m[1][2] = 2 * (q.y * q.z - q.x * q.w);
    r.m[2][0] = 2 * (q.x * q.z - q.y * q.w), r.m[2][1] = 2 * (q.y * q.z + q.x * q.w),
    r.m[2][2] = 1 - 2 * (q.x * q.x + q.y * q.y);
    return r;
}
inline Q to_quat(const M3& r) {
    Q q;
    const float t = r.m[0][0] + r.m[1][1] + r.m[2][2];
    if (t > 0) {
        const float s = std::sqrt(t + 1) * 2;
        q = {(r.m[2][1] - r.m[1][2]) / s, (r.m[0][2] - r.m[2][0]) / s, (r.m[1][0] - r.m[0][1]) / s, 0.25f * s};
    } else if (r.m[0][0] > r.m[1][1] && r.m[0][0] > r.m[2][2]) {
        const float s = std::sqrt(1 + r.m[0][0] - r.m[1][1] - r.m[2][2]) * 2;
        q = {0.25f * s, (r.m[0][1] + r.m[1][0]) / s, (r.m[0][2] + r.m[2][0]) / s, (r.m[2][1] - r.m[1][2]) / s};
    } else if (r.m[1][1] > r.m[2][2]) {
        const float s = std::sqrt(1 + r.m[1][1] - r.m[0][0] - r.m[2][2]) * 2;
        q = {(r.m[0][1] + r.m[1][0]) / s, 0.25f * s, (r.m[1][2] + r.m[2][1]) / s, (r.m[0][2] - r.m[2][0]) / s};
    } else {
        const float s = std::sqrt(1 + r.m[2][2] - r.m[0][0] - r.m[1][1]) * 2;
        q = {(r.m[0][2] + r.m[2][0]) / s, (r.m[1][2] + r.m[2][1]) / s, 0.25f * s, (r.m[1][0] - r.m[0][1]) / s};
    }
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return n > 1e-12f ? Q{q.x / n, q.y / n, q.z / n, q.w / n} : Q{};
}
inline Q slerp(Q a, Q b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0) {
        b = {-b.x, -b.y, -b.z, -b.w};
        d = -d;
    }
    float ka = 1 - t, kb = t;
    if (d < 0.9995f) {
        const float th = std::acos(std::min(1.0f, d)), s = std::sin(th);
        ka = std::sin((1 - t) * th) / s;
        kb = std::sin(t * th) / s;
    }
    Q q{ka * a.x + kb * b.x, ka * a.y + kb * b.y, ka * a.z + kb * b.z, ka * a.w + kb * b.w};
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return n > 1e-12f ? Q{q.x / n, q.y / n, q.z / n, q.w / n} : a;
}
// The turn r taken a fraction t of the way.
inline M3 partial(const M3& r, float t) { return from_quat(slerp(Q{}, to_quat(r), t)); }
inline Q qmul(Q a, Q b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Q qconj(Q a) { return {-a.x, -a.y, -a.z, a.w}; }
inline float qdot(Q a, Q b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
// r (unit) taken a fraction t of the way along its own path: the long way round when r.w < 0 (slerp would take the
// short one).
inline Q qpow(Q r, float t) {
    const float half = std::acos(std::clamp(r.w, -1.0f, 1.0f));  // 0 .. pi
    const float s = std::sin(half);
    if (s < 1e-6f) return Q{};  // no turn (or a whole one, its axis unknown: none)
    const float k = std::sin(t * half) / s;
    return {r.x * k, r.y * k, r.z * k, std::cos(t * half)};
}
// A joint's way from one pose's turn to another's, kept from frame to frame. A quaternion and its negative are the
// same turn; slerp takes the short way, and when the two poses come half a turn apart the short way flips to the
// other side in one frame, the joint (and all under it) with it: the 96-unit jump session 16's random test found.
// Here the turn between them keeps the sign nearest last frame's, so the way round only changes when the blend is
// all one pose (w 0 or 1), where the way does not matter.
struct Lift {
    bool on = false;
    Q rel;
};
inline M3 lifted(Lift& l, const M3& a, const M3& b, float w) {
    if (w <= 0 || w >= 1) {
        l.on = false;
        return w <= 0 ? a : b;
    }
    const Q qa = to_quat(a);
    Q rel = qmul(qconj(qa), to_quat(b));
    if ((l.on ? qdot(rel, l.rel) : rel.w) < 0) rel = {-rel.x, -rel.y, -rel.z, -rel.w};
    l.on = true;
    l.rel = rel;
    return from_quat(qmul(qa, qpow(rel, w)));
}
inline float angle_of(const M3& r) {
    const Q q = to_quat(r);
    return 2.0f * std::acos(std::min(1.0f, std::fabs(q.w)));
}
// The least turn taking the direction `a` to `b` (both unit).
inline M3 between(V a, V b) {
    const V k = cross(a, b);
    const float s = len(k), c = dot(a, b);
    if (s < 1e-6f) {
        if (c > 0) return M3{};
        V p = cross(a, V{1, 0, 0});
        if (len(p) < 0.1f) p = cross(a, V{0, 1, 0});
        return axis_angle(unit(p), kPi);
    }
    return axis_angle(k * (1.0f / s), std::atan2(s, c));
}
inline float wrap(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}
// The signed angle from `a` to `b` about `up` (both at right angles to it).
inline float angle_about(V a, V b, V up) { return std::atan2(dot(up, cross(a, b)), dot(a, b)); }

// A rigid frame: world = r * local + p.
struct Fr {
    M3 r;
    V p;
};
inline Fr fmul(const Fr& a, const Fr& b) { return {mul(a.r, b.r), mul(a.r, b.p) + a.p}; }
inline Fr finv(const Fr& a) {
    const M3 t = tr(a.r);
    return {t, -mul(t, a.p)};
}
inline float smooth(float w) {
    w = std::clamp(w, 0.0f, 1.0f);
    return w * w * (3 - 2 * w);
}

// ---- the skeleton, ready to use (built once from the table)

struct Side {
    int clav = -1, upper = -1, fore = -1, ft = -1, ft1 = -1, hand = -1, thigh = -1, calf = -1, foot = -1, toe = -1;
    int finger[5][3] = {};
    M3 c_upper, c_fore, c_thigh, c_calf;  // the IK's frame (along the bone, Z the hinge's) to the joint's own
    M3 rel_ft, rel_ft1, rel_hand;         // ForeTwist, ForeTwist1 and Hand against Forearm (bind)
    V off_ft1;                            // ForeTwist1's place in Forearm's frame (bind, cm)
    float l_upper = 0, l_fore = 0, l_thigh = 0, l_calf = 0;
    V f_l, b_l;                           // the hand's own frame: the fingers' way and the back's (bind)
    float fsign[5] = {};                  // a finger curls toward the palm turning about its own Z this way
    float fbind[5][3] = {};               // each finger joint's curl in the bind past straight (radians)
    V thumb_axis{0, 0, 1};                // the thumb's root turns about this (its own frame) by thumb_flat
    float thumb_flat = 0;                 // at curl 0 to lie level with the palm; less as it curls, none in a fist
};

// Each finger joint's bend from straight to a fist (degrees; thumb, first, middle, ring, little; knuckle, middle, end),
// about the joint's own Z. His fingers are planar chains: Finger*1 and Finger*2 turn against the joint before about
// Z only in the bind (the skeleton report), so all three hinges of a finger are one axis. vr/overlay.cpp's kBend is
// this table (tools/test_ik.py checks the two agree).
constexpr float kCurlMax[5][3] = {{15, 25, 35}, {70, 95, 70}, {75, 95, 70}, {75, 95, 70}, {75, 90, 65}};

struct Rig {
    bool ready = false;
    bool ok = false;
    Fr bind[kJoints_n];   // absolute (model space, cm)
    Fr local[kJoints_n];  // against its parent
    int parent[kJoints_n] = {};
    int slot[kJoints_n] = {};
    int joint_of_slot[kSlots_n] = {};
    bool desc[kJoints_n][kJoints_n] = {};  // desc[a][b]: b is a or under it
    int root = -1, pelvis = -1, spine = -1, spine1 = -1, spine2 = -1, neck = -1, head = -1, head_nub = -1;
    Side side[2];  // 0 his left (L), 1 his right (R)
    V face_pelvis, face_spine2;  // the way he faces (model -Y) in those joints' own frames
    V up_pelvis;                 // and his own up (model +Z) in the pelvis's
    V up_spine2;                 // ... and in Spine2's (0.6.5)
    V face_head, up_head;        // 0.6.8: the way his face looks and his head's own up, in Head's frame
};
Rig g_rig;

int joint(const char* name) {
    for (int j = 0; j < kJoints_n; j++) {
        if (std::strcmp(kJoints[j].name, name) == 0) return j;
    }
    return -1;
}

bool build_rig() {
    Rig& r = g_rig;
    r.ready = true;
    r.ok = false;
    for (int j = 0; j < kJoints_n; j++) {
        const JointRow& row = kJoints[j];
        if (row.parent >= j) return false;  // parents come first (relied on below)
        r.parent[j] = row.parent;
        r.slot[j] = row.slot;
        r.bind[j] = {from_quat(Q{row.quat[0], row.quat[1], row.quat[2], row.quat[3]}),
                     V{row.pos[0], row.pos[1], row.pos[2]}};
        r.local[j] = row.parent >= 0 ? fmul(finv(r.bind[row.parent]), r.bind[j]) : r.bind[j];
        if (row.slot >= 0 && row.slot < kSlots_n) r.joint_of_slot[row.slot] = j;
    }
    for (int a = 0; a < kJoints_n; a++) {
        for (int b = 0; b < kJoints_n; b++) {
            bool under = false;
            for (int t = b; t >= 0; t = r.parent[t]) {
                if (t == a) {
                    under = true;
                    break;
                }
            }
            r.desc[a][b] = under;
        }
    }
    r.root = joint("Bip001");
    r.pelvis = joint("Bip001_Pelvis");
    r.spine = joint("Bip001_Spine");
    r.spine1 = joint("Bip001_Spine1");
    r.spine2 = joint("Bip001_Spine2");
    r.neck = joint("Bip001_Neck");
    r.head = joint("Bip001_Head");
    r.head_nub = joint("Bip001_HeadNub");
    if (r.root < 0 || r.pelvis < 0 || r.spine < 0 || r.spine1 < 0 || r.spine2 < 0 || r.neck < 0 || r.head < 0 ||
        r.head_nub < 0) {
        return false;
    }
    const V model_face{0, -1, 0};
    r.face_pelvis = mul(tr(r.bind[r.pelvis].r), model_face);
    r.face_spine2 = mul(tr(r.bind[r.spine2].r), model_face);
    r.up_pelvis = mul(tr(r.bind[r.pelvis].r), V{0, 0, 1});
    r.up_spine2 = mul(tr(r.bind[r.spine2].r), V{0, 0, 1});
    r.face_head = mul(tr(r.bind[r.head].r), model_face);
    r.up_head = mul(tr(r.bind[r.head].r), V{0, 0, 1});
    for (int k = 0; k < 2; k++) {
        Side& s = r.side[k];
        const char c = k == 0 ? 'L' : 'R';
        char nm[40];
        const auto j = [&](const char* part) {
            std::snprintf(nm, sizeof nm, "Bip001_%c_%s", c, part);
            return joint(nm);
        };
        s.clav = j("Clavicle"), s.upper = j("UpperArm"), s.fore = j("Forearm"), s.ft = j("ForeTwist");
        s.ft1 = j("ForeTwist1"), s.hand = j("Hand"), s.thigh = j("Thigh"), s.calf = j("Calf"), s.foot = j("Foot");
        s.toe = j("Toe0");
        for (int f = 0; f < 5; f++) {
            char part[16];
            std::snprintf(part, sizeof part, "Finger%d", f);
            s.finger[f][0] = j(part);
            std::snprintf(part, sizeof part, "Finger%d1", f);
            s.finger[f][1] = j(part);
            std::snprintf(part, sizeof part, "Finger%d2", f);
            s.finger[f][2] = j(part);
            for (int i = 0; i < 3; i++) {
                if (s.finger[f][i] < 0) return false;
            }
        }
        if (s.clav < 0 || s.upper < 0 || s.fore < 0 || s.ft < 0 || s.ft1 < 0 || s.hand < 0 || s.thigh < 0 ||
            s.calf < 0 || s.foot < 0 || s.toe < 0) {
            return false;
        }
        const Fr* b = r.bind;
        const V S = b[s.upper].p, E = b[s.fore].p, W = b[s.hand].p;
        const V H = b[s.thigh].p, K = b[s.calf].p, F = b[s.foot].p;
        s.l_upper = len(E - S), s.l_fore = len(W - E), s.l_thigh = len(K - H), s.l_calf = len(F - K);
        const V ua = unit(E - S), ul = unit(K - H);
        const V na = unit(cross(ua, unit(W - E))), nl = unit(cross(ul, unit(F - K)));
        s.c_upper = mul(tr(basis(ua, -na)), b[s.upper].r);
        s.c_fore = mul(tr(basis(unit(W - E), -na)), b[s.fore].r);
        s.c_thigh = mul(tr(basis(ul, -nl)), b[s.thigh].r);
        s.c_calf = mul(tr(basis(unit(F - K), -nl)), b[s.calf].r);
        const M3 tf = tr(b[s.fore].r);
        s.rel_ft = mul(tf, b[s.ft].r);
        s.rel_ft1 = mul(tf, b[s.ft1].r);
        s.rel_hand = mul(tf, b[s.hand].r);
        s.off_ft1 = mul(tf, b[s.ft1].p - b[s.fore].p);
        // the hand: the fingers toward the middle finger's root; the back of the hand is the hand joint's -Y (the first
        // and middle fingers' hinges, their own Z, lie in the hand joint's XZ plane to 14 and 6 degrees: that plane is
        // the palm's, and the fingers curl toward +Y). (Session 16's first rewrite took the back as fingers x the
        // thumb's side: 24 degrees rolled from the palm, the thumb's root being below the palm.)
        const V fw = unit(b[s.finger[2][0]].p - W);
        const V back = unit(perp(-col(b[s.hand].r, 1), fw));
        const M3 th = tr(b[s.hand].r);
        s.f_l = mul(th, fw);
        s.b_l = unit(perp(mul(th, back), s.f_l));
        for (int f = 0; f < 5; f++) {
            const int j0 = s.finger[f][0];
            const V x0 = col(b[j0].r, 0), y0 = col(b[j0].r, 1), z0 = col(b[j0].r, 2);
            // the way a curl takes the finger: the fingers toward the palm (-back); the thumb across it, toward the
            // little finger's root. Turning about +Z takes X toward +Y.
            const V way = f == 0 ? unit(b[s.finger[4][0]].p - b[j0].p) : -back;
            s.fsign[f] = dot(y0, way) >= 0 ? 1.0f : -1.0f;
            // how far each joint is curled past straight in the bind: the first fingers' knuckle from the palm's plane
            // (the turn about Z that lays it there: X cos t + Y sin t square to the back), the thumb's knuckle none
            // (its bind is where it rests); the middle and end joints from the joint before
            if (f > 0) {
                const float yb = dot(y0, back);
                const float t = std::fabs(yb) > 1e-4f ? std::atan(-dot(x0, back) / yb) : 0.0f;
                s.fbind[f][0] = -s.fsign[f] * t;
            }
            for (int i = 1; i < 3; i++) {
                const V xp = col(b[s.finger[f][i - 1]].r, 0), xi = col(b[s.finger[f][i]].r, 0);
                s.fbind[f][i] = s.fsign[f] * std::atan2(dot(cross(xp, xi), z0), dot(xp, xi));
            }
        }
        // the thumb laid flat at curl 0: its bind hangs it below the palm (straightened, its tip 3.3 cm under the
        // palm's plane: a hand laid on a wall would stand off it on the thumb). The least turn of its root that lays the
        // straight thumb level with the palm, as the root's own axis; a curl takes it back to its bind's turn by a fist.
        {
            const int* t = s.finger[0];
            const int nub = t[2] + 1;
            const V z0 = col(b[t[0]].r, 2);
            V tip = b[t[0]].p;
            float cum = 0;
            for (int i = 0; i < 3; i++) {
                cum += -s.fsign[0] * s.fbind[0][i];
                const V next = i < 2 ? b[t[i + 1]].p
                                     : (nub < kJoints_n && r.parent[nub] == t[2] ? b[nub].p : b[t[2]].p * 2.0f - b[t[1]].p);
                tip = tip + mul(axis_angle(z0, cum), next - b[t[i]].p);
            }
            const V d = unit(tip - b[t[0]].p), level = unit(perp(d, back));
            const V axis = cross(d, level);
            if (len(axis) > 1e-5f && len(level) > 0.5f) {
                s.thumb_flat = std::atan2(len(axis), dot(d, level));
                s.thumb_axis = mul(tr(b[t[0]].r), unit(axis));
            }
        }
    }
    r.ok = true;
    return true;
}

// ---- the frame's state

Targets g_t;
TargetsSource g_source = nullptr;       // 0.6.5: the VR side's word on them (set_targets_source)
long g_asked_frame = -1;                // ... asked this frame
Status g_status;
long g_frame = 0;
bool g_main = false;                    // his palette was posed this frame (g_src -> g_out)
float g_src[kMaxPalette * 16], g_out[kMaxPalette * 16];
// 0.6.2 the full-body shadow: his palette as posed, before anything was hidden from the eyes (0.6.11: his head, his neck,
// the marks; which of its matrices one is: its mark [11], 1.0.0 its fraction dropped)
int g_posed_n = 0;
float g_posed[kMaxPalette * 16];
// 0.6.8 (head_drawn): where his collapsed head was last drawn against the targets' head joint, and in which frame
float g_head_drawn_off[3] = {0, 0, 0};
long g_head_drawn_frame = -100;
bool g_closed = false;
V g_core;
bool g_for_eyes = true;
// a draw the eyes do not see: what was hidden from the eyes goes back to what was posed, whole
void head_for_shadow(float* out, int count) {
    if (g_for_eyes) return;
    for (int s = 0; s < count; s++) {
        const int k = static_cast<int>(out[s * 16 + 11]) - 1;
        if (k >= 0 && k < g_posed_n) std::memcpy(out + s * 16, g_posed + k * 16, 64);
    }
}
int g_src_count = 0;
// 0.6.8 his head's turn to the player's look (turn_head), eased in and out (0..1 linear, used through smooth())
float g_w_head = 0;
// ... and his head joint's move against the game's as his head is drawn turned (head_move): x -> R (x - from) + to
long g_move_frame = -1;
M3 g_move_r;
V g_move_from, g_move_to;
// 0.6.9 (selfie_live: the phone's selfie lens drawn live, gl_layer set_lens): his palette for the lens (g_src's draw: the
// eyes' palette with his head NOT collapsed, his neck and head where head_move has them: turned to the player's look), and
// the last pose() call's draw's lens palette (lens_palette; 0: that draw is none of his)
float g_out_lens[kMaxPalette * 16];
float g_lens_pal[kMaxPalette * 16];
int g_lens_pal_n = 0;
struct Changed {
    float before[16], after[16];
};
Changed g_map[kMaxPalette];             // this frame's changed matrices, for his other draws
int g_map_n = 0;

// the eases (0..1 linear, used through smooth())
long g_last_frame = -100;
double g_last_time = 0;
float g_w_run = 0, g_w_behind = 0;     // 0.6.11: his steps kept to the way he runs; his hips kept from before the eyes
float g_back = 0;                       // 0.6.11: how far his hips are moved back (units), eased
constexpr float kHipsEase = 0.35f;      // seconds (0.3 and up: no joint jumps in skin_ik_test's random poses; 0.25 had)
float g_w_body = 0, g_w_leg = 0, g_w_arm[2] = {0, 0};
float g_w_air = 0, g_w_wall = 0;        // 0.6.1: in the air or a swing; on a wall
float g_yaw = 0, g_twist = 0;           // radians, eased
float g_yaw_v = 0, g_twist_v = 0;       // their speeds (radians a second)
float g_own = 0, g_own_v = 0;           // 0.6.1: on a wall, the spine's twist about his own long axis, and its speed
// 1.0.1 (item 55 b, Targets::wall_natural): on a wall his chest twists this much at most toward the player's (0.6.1: 50
// degrees), and how much of the natural wall body is on (eased: on a wall with the option on); the wall's normal as last
// told (kept while that ease lasts: off the wall nothing jumps)
constexpr float kWallTwistNatural = 20.0f * kDeg, kWallTwistOld = 50.0f * kDeg;
float g_w_natural = 0;
float g_w_ride = 0;  // 1.0.1 (item 80)
constexpr float kRideEase = 0.22f;  // s
V g_wall_n;
float g_wall_out = 0, g_wall_out_v = 0;  // his trunk moved out of the wall (units) as followed, and its speed
V g_heading;                            // 0.6.1: the way he faced last (level, unit), kept while he is upside down
// 0.6.5: the turn that keeps his trunk near upright in the air, kept from frame to frame (the world's axes), and g_w_air as
// it was last frame. 0.6.2 made it anew each frame, the least way: as a somersault took his trunk through upside down the
// least way changed sides, and his pelvis and legs jumped 50 to 75 cm in a frame.
Q g_upright;
float g_w_air_last = 0;
V g_face_last, g_chest_last;            // 0.6.5: the ways the game had his hips and chest facing last frame (level, unit;
                                        // zero: not known then)
V g_lean;                               // the player's lean as followed (game units): g_lean_t + g_lean_e
V g_lean_t, g_lean_e, g_lean_v;         // the lean asked last frame; what he is off it (a jump's rest) and its speed
int g_lean_src = -1;                    // where the lean came from last frame (-1 none yet; 0 none, 1 lean, 2 neck)
float g_tau[2] = {0, 0};                // his forearms' twist (radians, followed past a half turn; his left, right)
bool g_tau_on[2] = {false, false};      // (and g_elbow's: both kept while his arm follows a hand)
V g_elbow[2];                           // the way his elbows bent last frame (square to shoulder -> wrist)
constexpr float kSwivelSpeed = 9.5f;    // radians a second: the most an elbow swings round, or a forearm twists
// 0.6.8: a forearm's twist past this is taken back a whole turn (the same hand, wound no more): past half a turn and a
// little, so a hand asking for about half a turn does not swap sides at each jitter of the read-out
constexpr float kUnwind = 200.0f * kDeg;
V g_reach[2];                           // the way from shoulder to wrist last frame (kept with g_elbow)
constexpr float kReachTurn = 20.0f;     // radians a second: the most that way turns (a hand at 3 m/s 15 cm out)
constexpr float kFoldLeast = 0.24f;     // the wrist kept this share of the arm's reach from the shoulder at least
// 0.6.1: his arm made as long as the player's. His shoulder to wrist is 44 cm; a grown man's is a third of his height
// (0.332: 55 to 62 cm), so the wrist stopped 8 to 16 cm short of a hand held out (0.6.0's log). The upper arm and the
// forearm are stretched along their own bones (the suit's web pattern with them; their thickness, the hand and the
// shoulder stay his) by g_reach_k of the whole, the upper arm the larger part: his is the short one (20.8 against 23.3;
// a man's is the longer), and the forearm is the one in view. g_reach_k is the player's own reach as seen: each time a
// hand is further out than his arm goes, the arm is that long at once (so the wrist is on the controller) and the rest
// comes on over a third of a second, kept for the run but for a slow ebb back toward kStretchFirst while the hands
// stay within it (kReachEbb: a reach learned from a few wild readings is forgotten within minutes; a player who reaches
// out now and then keeps his). A hand past even kStretchMost (his shoulder not the player's: a wall, a leap) stops at
// kStraight of the reach, the elbow still bent: straightening it in the last 2% would swing the elbow 6 cm in a frame.
constexpr float kStretchFirst = 1.25f;  // 55 cm, before the player's reach is seen (and the least)
constexpr float kStretchLearned = 1.45f;  // 64 cm: the most learned (the arm's length for nearer hands too)
// 1.0.0 (session 74): a hand past that is still reached, as far as it needs and only while it does: his shoulder is not the
// player's (a lean, a swing, a tall player), and the wrist stopped up to 8 cm short of the controller, dragged along by the
// game's shoulder. With a measured span (1.07 times its arm at most: 56 cm from his shoulder for the owner's 1.48 m) it
// stopped short in every far reach.
constexpr float kStretchMost = 1.62f;     // 71 cm
constexpr float kStraight = 0.98f;      // a hand at the arm's full reach: the elbow still bent 23 degrees, never locked
constexpr float kReachEbb = 120.0f;     // seconds (each arm's frames; both arms ebbing: about a minute)
constexpr float kUpperShare = 1.25f;    // the upper arm's part of the stretch (the forearm the rest: 0.78)
// How much the elbow goes behind the hand, against the rule (down, out and back). Over 6000 natural arm poses of players
// 1.6 to 1.9 m tall this bends his wrist as theirs (9 of 10 under 37 degrees; 52 without it, the worst 78) and puts his
// elbow nearest theirs (7.5 cm off in the middle).
// 1.0.0 (session 74): measured again against a model of people's arms within their joints' ranges (players 1.5 to 2 m;
// tests/skin_ik_test.cpp's): the rule knew nothing of which way the palm faces, so an arm held nearly straight with the palm
// down (a reach to the side) had its forearm wound up to 166 degrees where a forearm turns about 90 each way: the skin wrung
// like a sweet's wrapper. The elbow now lies also away from the thumb (kThumbPull: a forearm in the middle of its turn has
// the thumb on the side of the shoulder, and the elbow's own swing takes what is past that, as people do it). Forearms wound
// past 95 degrees: 4.6% of the arms -> 0.4%; the elbow nearer theirs too (99 of 100 within 22 cm, 25 before).
constexpr float kHandPull = 1.5f, kThumbPull = 0.8f;
// 1.0.3 (session 113; his 1.0.1 log: the wrist 10 to 48 cm short of the controller in fast swings, runs and punches, the hand's way right all
// the while): the game's animation has his shoulder where the player's is not, or a punch swings the way to the hand on by more than
// kReachTurn in one of the fight's long frames. What is left over is given at the shoulder: the whole arm goes along by it, so the hand is
// at the controller in every frame (arms_always; off: the arm stops short, as before). His clavicle takes a part, kGiveClav cm at most.
constexpr float kGiveClavShare = 0.35f, kGiveClav = 8.0f;
long g_gave[2] = {0, 0}, g_gave_from = 0;  // (the log: the frames since the last line, how far)
float g_gave_sum[2] = {0, 0}, g_gave_most[2] = {0, 0};
float g_give_k[2] = {1, 1};  // (a hand that lost its tracking: eased out over 0.12 s, and in again)
float g_reach_k = kStretchFirst;
float g_reach_cal = 0;                  // 0.6.9 (menus F): the calibrated stretch this frame (Targets.span_m; 0: learned)
bool g_reach_ok = false;                // his shoulders are where the player's are this frame: the reach may be learned
constexpr int kLayers = 5;              // the blends: the whole body, the legs, his left arm, his right arm, 1.0.1 the glider's stance
Lift g_lift[kLayers][kJoints_n];
double g_clock_override = -1;           // the PC tests: the time to use instead of the clock
struct Held {                           // a hand's last target, kept against the head while it eases out
    bool had = false;
    V wrist_rel, fingers, back;
    float curl[5] = {};
    // 0.6.5: the hand lost for `lost` seconds (0: tracked); come back, it was `off` from where it was held, and comes on to
    // the controller over a tenth of a second (`back_t` seconds so far, below 0: no such ease) from the pose held
    float lost = 0, back_t = -1;
    V off, fingers0, back0;
    float curl0[5] = {};
    // 0.6.10 (arms_always): the turn from the hand as it came back to the way it was held (made once as it comes back,
    // eased out by the same share as `off`: a fixed turn's share never flips, however the hand turns on meanwhile)
    M3 turn0;
    bool turn_ok = false;
    float back_k = 30.0f;  // (0.6.10: kBackEase, less for a hand come back far from where it was held: kBackSpeed)
};
constexpr double kLostKeep = 0.10;      // seconds a lost hand is kept where it was before his arm eases to the game's
constexpr float kBackEase = 30.0f;      // a hand come back: its rest of the way is (1 + x) e^-x of it, x = this * seconds
// 0.6.10 (arms_always: a hand held for as long as it is lost may come back far off): the most it glides back at (metres a
// second at the ease's fastest, (1 + x) e^-x's: x = 1, e^-1 of kBackEase * the way a second); 0.6.9's ease below 22 cm
constexpr float kBackSpeed = 2.5f;
Held g_held[2];

// the limbs for the touch (body_limbs) and, 0.6.5, for SpaceWarp (warp_limbs: more parts, fitted to his meshes)
constexpr int kLimbs = 12;
float g_limb_a[kLimbs][3], g_limb_b[kLimbs][3], g_limb_r[kLimbs];
int g_limb_n = 0;
long g_limb_frame = -1;
constexpr int kWarpParts = 16;
float g_wlimb_a[kWarpParts][3], g_wlimb_b[kWarpParts][3], g_wlimb_r[kWarpParts];
int g_wlimb_n = 0;

// the read-only check against his engine nodes, once a model
unsigned g_checked_model = 0;
long g_check_next = 0;
bool g_check_told_none = false;

// why no draw was his (for the log while he is not found)
long g_look_draws = 0, g_look_since = -1;
float g_look_best_head = 1e30f;
const char* g_look_why = "no skinned draw with 54 bones";

// 1.0.0 (session 74): his body's first frame after frames without it (a cut, a cutscene's end, the view switched, his palette
// not found for a moment): nothing of him was seen just before, so there is nothing to ease from. Every ease below stands at
// its end at once. (It eased in from the game's pose: turned any way and not where the player's lean has him, his trunk
// swung before the eyes for the first 0.3 s.)
bool g_snap = false;

// Every ease back to the game's pose (a new context, or a frame with no body posed before this one).
void clear_eases() {
    g_w_body = g_w_leg = g_w_air = g_w_wall = 0;
    g_w_natural = 0;
    g_w_ride = 0;
    g_wall_n = V{};
    g_wall_out = g_wall_out_v = 0;
    g_w_run = g_w_behind = g_back = 0;
    g_upright = Q{};
    g_w_air_last = 0;
    g_face_last = g_chest_last = V{};
    g_w_arm[0] = g_w_arm[1] = 0;
    g_yaw = g_twist = g_own = 0;
    g_yaw_v = g_twist_v = g_own_v = 0;
    g_heading = V{};
    g_lean = g_lean_t = g_lean_e = g_lean_v = V{};
    g_lean_src = -1;
    g_held[0] = g_held[1] = Held{};
    g_tau_on[0] = g_tau_on[1] = false;
    g_w_head = 0;
    for (auto& layer : g_lift) {
        for (Lift& l : layer) l.on = false;
    }
}

double seconds() {
    if (g_clock_override >= 0) return g_clock_override;
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
float scale() { return std::max(1.0f, g_t.scale); }
V up_dir() {
    const V u = unit(vec(g_t.up));
    return len(u) > 0.5f ? u : V{0, 0, 1};
}

// Each joint's frame as the game's palette puts it (slotted joints: palette * bind; the others from their parent).
// `sc` the scale the game draws him at.
void game_frames(const float* bones, Fr* G, float& sc) {
    const Rig& r = g_rig;
    sc = 1;
    for (int j = 0; j < kJoints_n; j++) {
        const int s = r.slot[j];
        if (s < 0) continue;
        const float* P = bones + s * 16;
        M3 p3;
        for (int i = 0; i < 3; i++) {
            for (int c = 0; c < 3; c++) p3.m[i][c] = P[c * 4 + i];
        }
        const V pt{P[12], P[13], P[14]};
        float js = 1;
        G[j].r = orthonormal(mul(p3, r.bind[j].r), &js);
        G[j].p = mul(p3, r.bind[j].p) + pt;
        if (j == r.pelvis) sc = js;
    }
    // the joints with no slot: the root from the pelvis, Forearm from ForeTwist (its sibling at the elbow, along the
    // same bone: the forearm's frame bent with the elbow, the twist left out), the rest from their parents
    for (int j = 0; j < kJoints_n; j++) {
        if (r.slot[j] >= 0) continue;
        if (j == r.root) {
            Fr l = r.local[r.pelvis];
            l.p = l.p * sc;
            G[j] = fmul(G[r.pelvis], finv(l));
        } else if (j == r.side[0].fore || j == r.side[1].fore) {
            const Side& s = r.side[j == r.side[0].fore ? 0 : 1];
            const M3 r0 = mul(G[s.ft].r, tr(s.rel_ft));
            const V to = unit(G[s.hand].p - G[s.ft].p);
            G[j] = {len(to) > 0.5f ? mul(between(col(r0, 0), to), r0) : r0, G[s.ft].p};  // its X at the hand
        } else if (r.parent[j] >= 0) {
            Fr l = r.local[j];
            l.p = l.p * sc;
            G[j] = fmul(G[r.parent[j]], l);
        }
    }
}

// Two poses of the joints under `root` (B's turns and places against A's) blended `w` of the way into `out`: the
// root's place blended, every joint's turn (each the same way round as last frame: `layer`'s Lift), and the others
// placed from their parents (their offsets blended), so a bone keeps its length all the way.
void fk_blend(const Fr* A, const Fr* B, float w, int root, Fr* out, int layer) {
    const Rig& r = g_rig;
    Lift* lift = g_lift[layer];
    for (int j = 0; j < kJoints_n; j++) {
        if (!r.desc[root][j]) continue;
        if (w <= 0 || w >= 1) {
            lift[j].on = false;
            out[j] = w <= 0 ? A[j] : B[j];
            continue;
        }
        out[j].r = lifted(lift[j], A[j].r, B[j].r, w);
        if (j == root) {
            out[j].p = A[j].p + (B[j].p - A[j].p) * w;
            continue;
        }
        const int p = r.parent[j];
        const V oa = mul(tr(A[p].r), A[j].p - A[p].p), ob = mul(tr(B[p].r), B[j].p - B[p].p);
        out[j].p = out[p].p + mul(out[p].r, oa + (ob - oa) * w);
    }
}

// 0.6.10 (arms_always): where his head slot was in the last frame his palette was known, and its speed (units a frame)
long g_seen_frame = -100;
V g_seen_head, g_seen_vel;
bool g_by_speed = false;  // the palette just checked was known by its speed alone (his_palette)
// 1.0.1 (items 15 and 16; log (12): his body not found in 27-74 frames of a window in long fast falls and swings, 40-54 m/s,
// his collar "not posed yet" and the game's arms there; his first draw of a frame, in the sun's map before any camera's, with
// the targets a step behind: his shadow drawn in the game's pose, 1-5 frames in 10 s): the meshes of his own posed draws (the
// eyes' and the sun's map's), each with the frame it was last posed in. A palette of his bones' lengths in one of them whose
// head slot neither the targets' head nor his head's speed places (but within kMeshKnownM of the targets' head) is his too,
// its targets moved along with his head as by_speed's (arms_always, as by_speed).
constexpr int kKnownMeshes = 8;
constexpr long kMeshKnownFrames = 216;  // (3 s at 72 frames a second without a pose of his in it)
constexpr float kMeshKnownM = 3.0f;     // (two steps of his fastest fall, 54 m/s, at 36 a second)
MeshKey g_mesh_known[kKnownMeshes];
long g_mesh_known_frame[kKnownMeshes] = {-1000, -1000, -1000, -1000, -1000, -1000, -1000, -1000};
bool g_by_mesh = false;  // the palette just checked was known by its mesh (his_palette)
// 1.0.1 (item 37): why his_palette refused the draw just checked; the nearest refused draw of his rig's size this frame
// and its why; begin_frame counts a frame of first person that ended with no palette of his posed by it (the 10 s line)
enum Why { kWhyScale, kWhyHead, kWhyBones };
int g_why = -1;
int g_miss_why = -1;
float g_miss_off = 1e30f;
bool mesh_known(const MeshKey& k) {
    if (k.count <= 0) return false;  // (no draw's)
    for (int i = 0; i < kKnownMeshes; i++) {
        const long age = g_frame - g_mesh_known_frame[i];
        if (g_mesh_known[i] == k && age >= 0 && age <= kMeshKnownFrames) return true;
    }
    return false;
}
void mesh_posed(const MeshKey& k) {
    if (k.count <= 0) return;
    int at = 0;
    for (int i = 0; i < kKnownMeshes; i++) {
        if (g_mesh_known[i] == k) {
            at = i;
            break;
        }
        if (g_mesh_known_frame[i] < g_mesh_known_frame[at]) at = i;
    }
    g_mesh_known[at] = k;
    g_mesh_known_frame[at] = g_frame;
}

// 1.0.1: his bones as long as the table's (upper arms, forearms, thighs, calves), at the scale the palette is drawn at
bool bones_his(const Fr* G, float sc) {
    const Rig& r = g_rig;
    for (const Side& s : r.side) {
        const int pair[4][2] = {{s.upper, s.ft}, {s.ft, s.hand}, {s.thigh, s.calf}, {s.calf, s.foot}};
        const float want[4] = {s.l_upper, s.l_fore, s.l_thigh, s.l_calf};
        for (int i = 0; i < 4; i++) {
            const float l = len(G[pair[i][1]].p - G[pair[i][0]].p), w = want[i] * sc;
            if (!(std::fabs(l - w) < 0.05f * w + 0.5f)) return false;
        }
    }
    return true;
}

// Is this palette his? His head slot at his head node, his bones as long as the table's.
bool his_palette(const Fr* G, float sc, float& head_off, const char*& why, const MeshKey& key) {
    const Rig& r = g_rig;
    head_off = len(G[r.head].p - vec(g_t.head));
    g_by_speed = false;
    g_by_mesh = false;
    g_why = kWhyScale;
    if (!(sc > 0.3f && sc < 3.0f) || !std::isfinite(head_off)) return (why = "a palette not at his scale"), false;
    g_why = kWhyHead;
    if (head_off > 0.4f * scale()) {
        // 0.6.10 (body64: his body and the game's arms in a fast move: the targets a step behind it by more than 40 cm):
        // his head slot where his head was drawn in one of the last 3 frames, moved on by its speed, is his too
        const long gap = g_frame - g_seen_frame;
        const bool by_speed = g_t.arms_always && gap >= 1 && gap <= 3 &&
                              len(G[r.head].p - (g_seen_head + g_seen_vel * static_cast<float>(gap))) < 0.4f * scale();
        // 1.0.1: or by its mesh (his own; his bones' lengths below)
        const bool by_mesh = !by_speed && g_t.arms_always && head_off < kMeshKnownM * scale() && mesh_known(key);
        if (!by_speed && !by_mesh) return (why = "the head slot is not at his head node"), false;
        g_by_speed = by_speed;
        g_by_mesh = by_mesh;
    }
    g_why = kWhyBones;
    if (!bones_his(G, sc)) return (why = "its bones are not his lengths"), false;
    return true;
}

// Once a model: the palette against his engine nodes (node+0x10 * inverse bind), read-only, logged.
void check_palette(const float* bones) {
    if (g_frame < g_check_next) return;
    g_check_next = g_frame + 72;
    static const char* names[kSlots_n];
    for (int s = 0; s < kSlots_n; s++) names[s] = kJoints[g_rig.joint_of_slot[s]].name;
    static float m[kSlots_n][16];
    bool ok[kSlots_n];
    unsigned model = 0;
    const int n = tvr::player_joint_matrices(names, kSlots_n, m, ok, &model);
    if (n == 0) {
        if (!g_check_told_none) {
            g_check_told_none = true;
            LOGW("ik: his skeleton's nodes could not be read: the palette's check waits");
        }
        return;
    }
    if (model == g_checked_model) return;
    g_checked_model = model;
    int match = 0, worst = -1;
    float worst_r = 0, worst_t = 0;
    for (int s = 0; s < kSlots_n; s++) {
        if (!ok[s]) continue;
        const float* N = m[s];
        const float* IB = kInverseBind[s];
        const float* P = bones + s * 16;
        // (node * inverse_bind), column by column: node's 3x3 times IB's column, plus node's translation for the last
        float er = 0, et = 0;
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i < 3; i++) {
                float v = 0;
                for (int k = 0; k < 3; k++) v += N[k * 4 + i] * IB[c * 3 + k];
                if (c == 3) v += N[12 + i];
                const float d = std::fabs(v - P[c * 4 + i]);
                if (c == 3) et = std::max(et, d);
                else er = std::max(er, d);
            }
        }
        if (er < 0.01f && et < 0.5f) match++;
        if (worst < 0 || er + et * 0.01f > worst_r + worst_t * 0.01f) {
            worst = s;
            worst_r = er;
            worst_t = et;
        }
    }
    LOGI("ik: his palette checked against his skeleton's nodes (node+0x10 * inverse bind, read-only): %d of %d slots "
         "match; %d nodes read; the worst slot %d (%s): %.4f in turn, %.2f units",
         match, kSlots_n, n, worst, worst >= 0 ? names[worst] : "-", worst_r, worst_t);
}

// Every joint under `root` (but not under `skip_a` or `skip_b`) turned by `R` about `c`.
void turn(Fr* N, int root, const M3& R, V c, int skip_a = -1, int skip_b = -1) {
    for (int k = 0; k < kJoints_n; k++) {
        if (!g_rig.desc[root][k]) continue;
        if ((skip_a >= 0 && g_rig.desc[skip_a][k]) || (skip_b >= 0 && g_rig.desc[skip_b][k])) continue;
        N[k].r = mul(R, N[k].r);
        N[k].p = c + mul(R, N[k].p - c);
    }
}
void shift(Fr* N, int root, V d) {
    for (int k = 0; k < kJoints_n; k++) {
        if (g_rig.desc[root][k]) N[k].p = N[k].p + d;
    }
}

// The way a joint faces, level (zero when he lies or hangs).
V facing(const Fr& f, V local, V up) {
    const V w = perp(mul(f.r, local), up);
    return len(w) > 0.4f ? unit(w) : V{};
}

// 0.6.1: the way he is headed (level, unit): the front of a joint with its own up taken back to the world's by the
// least turn, so a flip or a dive, which only pitch or roll him, leave it as it was (the front alone points backwards
// half way through a flip). False near upside down, where no turn back is the least one.
bool heading(const Fr& f, V face_local, V up_local, V up, V& out) {
    const V own = unit(mul(f.r, up_local)), front = mul(f.r, face_local);
    if (dot(own, up) < -0.85f) return false;
    const V w = perp(mul(between(own, up), front), up);
    if (len(w) < 0.4f) return false;
    out = unit(w);
    return true;
}

// The way from `a` toward `target` (unit), and the way square to it the middle joint bends toward from `pole`.
inline V reach_way(V a, V target) {
    const V d = target - a;
    return len(d) > 1e-4f ? unit(d) : V{0, 0, -1};
}
inline V bend_way(V pole, V u) {
    V pp = unit(perp(pole, u));
    if (len(pp) < 0.5f) pp = unit(perp(std::fabs(u.z) < 0.9f ? V{0, 0, 1} : V{1, 0, 0}, u));
    return pp;
}

// Two bones from `a` (lengths l1, l2) toward `target`, the middle joint toward `pp` (unit, square to the way to the
// target: bend_way's): the middle joint and the end. `soft` (a share of the reach): over that last part of the reach
// the end comes on toward full reach as 1 - e^-x (never quite straight), so the middle joint moves at most about 1.5
// times as fast as the target near full reach instead of without bound (the square root of the shortfall: an elbow
// dropping 9 units in a frame as a fast hand came back in reach). 0: exact (the legs, planted on the game's feet).
void two_bone(V a, float l1, float l2, V target, V pp, float soft, V& mid, V& end, V& hinge) {
    V d = target - a;
    float dist = len(d);
    const V u = dist > 1e-4f ? d * (1.0f / dist) : V{0, 0, -1};
    if (soft > 0) {
        const float s = soft * (l1 + l2), da = l1 + l2 - s;
        if (dist > da) dist = da + s * (1.0f - std::exp(-(dist - da) / s));
    }
    dist = std::clamp(dist, std::fabs(l1 - l2) + 0.01f * (l1 + l2), 0.9999f * (l1 + l2));
    pp = unit(perp(pp, u));
    if (len(pp) < 0.5f) pp = bend_way(V{0, 0, 1}, u);
    const float x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
    const float h = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
    mid = a + u * x + pp * h;
    end = a + u * dist;
    hinge = unit(cross(pp, u));  // the turn from the first bone to the second is about this
}

// A hand's target this frame (the player's, or the last one kept against his head while it eases out). The player's hand
// is taken as it is, with nothing between, but for a hand whose tracking just came back (0.6.5): that one started where it
// was held, so it comes on from there instead of jumping.
bool hand_target(int h, Hand& out, float dt) {
    Held& k = g_held[h];
    const V head = vec(g_t.head);
    if (g_t.hand[h].valid) {
        out = g_t.hand[h];
        if (k.had && k.lost > 0) {
            k.off = head + k.wrist_rel - vec(out.wrist);
            k.fingers0 = k.fingers, k.back0 = k.back;
            std::copy(k.curl, k.curl + 5, k.curl0);
            {  // (0.6.10)
                const V f = unit(vec(out.fingers)), bp = unit(perp(vec(out.back), f));
                const V hf = unit(k.fingers), hb = unit(perp(k.back, hf));
                k.turn_ok = len(f) > 0.5f && len(bp) > 0.5f && len(hf) > 0.5f && len(hb) > 0.5f;
                if (k.turn_ok) k.turn0 = mul(cols(hf, hb, cross(hf, hb)), tr(cols(f, bp, cross(f, bp))));
            }
            k.back_t = finite(k.off) && len(k.off) < 2.0f * scale() ? 0.0f : -1.0f;
            k.back_k = kBackEase;
            if (g_t.arms_always && k.back_t >= 0 && len(k.off) > 1e-3f) {
                k.back_k = std::min(kBackEase, kBackSpeed * scale() / (0.3679f * len(k.off)));
            }
        }
        k.lost = 0;
        if (k.back_t >= 0) {
            k.back_t += dt;
            const float x = k.back_k * k.back_t, e = (1 + x) * std::exp(-x);
            if (e < 0.01f) {
                k.back_t = -1;
            } else {
                const V f = unit(vec(out.fingers)), b = unit(vec(out.back));
                put(vec(out.wrist) + k.off * e, out.wrist);
                const V fe = f + (k.fingers0 - f) * e, be = b + (k.back0 - b) * e;
                // 0.6.10 (arms_always: a hand held for long, turned far meanwhile): turned by the share e of the turn it
                // came back with (two ways a half turn apart blended straight pass near nothing: the hand flips)
                const V bp = unit(perp(b, f));
                if (g_t.arms_always && k.turn_ok && len(f) > 0.5f && len(bp) > 0.5f) {
                    const M3 R = partial(k.turn0, e);
                    put(unit(mul(R, f)), out.fingers), put(unit(mul(R, bp)), out.back);
                } else if (len(fe) > 0.2f && len(be) > 0.2f) {
                    put(unit(fe), out.fingers), put(unit(be), out.back);
                }
                for (int i = 0; i < 5; i++) out.curl[i] += (k.curl0[i] - out.curl[i]) * e;
            }
        }
        k.had = true;
        k.wrist_rel = vec(out.wrist) - head;
        k.fingers = vec(out.fingers);
        k.back = vec(out.back);
        std::copy(out.curl, out.curl + 5, k.curl);
        return true;
    }
    if (!k.had) return false;
    k.lost += dt;
    out = Hand{};
    put(head + k.wrist_rel, out.wrist);
    put(k.fingers, out.fingers);
    put(k.back, out.back);
    std::copy(k.curl, k.curl + 5, out.curl);
    out.valid = true;
    return true;
}

// How his chest stands for his elbows' way: up, the way it faces, and those of his own body on a wall (`wall` 0..1 of
// the way there).
struct Chest {
    V up, face, own_up, own_face;
    float wall = 0;
};

// 1.0.1 (M5, Targets::loose_shoulders): how far each clavicle is turned, eased (0.12 s): below -1: not known yet
float g_loose[2] = {-2, -2};
// His arm `side` (0 his left) to the hand `hd`: clavicle, upper arm, Forearm, ForeTwist, ForeTwist1, hand, fingers.
void solve_arm(Fr* N, const Fr* G, float sc, float dt, int side, const Hand& hd, const Chest& ch) {
    const Side& s = g_rig.side[side];
    const V tw = vec(hd.wrist);
    if (!finite(tw)) return;
    const float g1 = len(G[s.ft].p - G[s.upper].p), g2 = len(G[s.hand].p - G[s.ft].p);
    const float game_reach = g1 + g2;
    if (!(g1 > 1e-3f && g2 > 1e-3f)) return;
    const float reach_seen = game_reach * g_reach_k;
    // the clavicle toward a far hand (up to 20 degrees). Faded out as the hand comes round behind it (from 100 to 145
    // degrees off the clavicle's way): the least turn's axis flips there, and with it the shoulder, in a frame.
    {
        const V c = N[s.clav].p, sh = N[s.upper].p;
        const bool loose = g_t.loose_shoulders && g_t.body_state != 3;
        const float far = std::clamp((len(tw - sh) / reach_seen - (loose ? 0.35f : 0.6f)) / (loose ? 0.5f : 0.4f), 0.0f, 1.0f);
        const V a = unit(sh - c), b = unit(tw - c);
        if ((far > 0 || g_t.loose_shoulders) && len(a) > 0.5f && len(b) > 0.5f) {
            const float round = smooth((dot(a, b) + 0.82f) / (0.82f - 0.17f));
            const M3 R = between(a, b);
            const float ang = angle_of(R);
            float want = (loose ? std::min(0.5f * ang, 30.0f * kDeg) : std::min(0.3f * ang, 20.0f * kDeg)) * far * round;
            if (g_t.loose_shoulders) {
                if (g_loose[side] < -1 || !std::isfinite(g_loose[side])) g_loose[side] = want;
                want = g_loose[side] += (want - g_loose[side]) * (1.0f - std::exp(-dt / 0.12f));
            } else {
                g_loose[side] = -2;
            }
            if (ang > 1e-4f && want > 1e-5f) turn(N, s.clav, partial(R, want / ang), c);
        }
    }
    const V sh = N[s.upper].p;
    // the arm as long as the player's: what this hand needs, if it is more than the reach seen so far
    const float need = len(tw - sh) / (kStraight * game_reach);
    if (g_reach_cal > 0) {
        g_reach_k = g_reach_cal;  // 0.6.9 (menus F): the player's measured arm, never learned
    } else if (g_reach_ok && hd.valid && std::isfinite(need)) {
        if (need > g_reach_k && need < kStretchLearned + 0.15f) {
            g_reach_k += (std::min(need, kStretchLearned) - g_reach_k) * (1.0f - std::exp(-3.0f * dt));
        } else if (need < g_reach_k) {
            g_reach_k += (kStretchFirst - g_reach_k) * (1.0f - std::exp(-dt / kReachEbb));
        }
        g_reach_k = std::clamp(g_reach_k, kStretchFirst, kStretchLearned);
    }
    const float most_k = g_reach_cal > 0 ? std::max(g_reach_cal * calib::kSoftReach, kStretchMost) : kStretchMost;
    const float stretch = std::clamp(std::max(g_reach_k, need), 1.0f, most_k);
    const float l1 = g1 * (1.0f + (stretch - 1.0f) * kUpperShare);
    const float l2 = game_reach * stretch - l1;
    const float reach = l1 + l2;
    // the elbow down, out and back. Any one rule for the elbow's way flips it round where the hand lies along the
    // rule's own way (here: a hand hanging down, out and back), so the way it bent last frame is carried on (square to
    // the new shoulder-wrist line) and swung toward the rule's at kSwivelSpeed at most: it never jumps.
    // On a wall down, out and back are his own body's: he lies along it.
    const auto hang = [&](V u, V f) {
        const V left = unit(cross(u, f));
        return -u + (side == 0 ? left : -left) * 0.6f - f * 0.3f;
    };
    V pole = hang(ch.up, ch.face);
    if (ch.wall > 0) pole = pole * (1.0f - ch.wall) + hang(ch.own_up, ch.own_face) * ch.wall;
    // 0.6.1: the player's own elbow is behind his hand: a straight wrist has the forearm on the fingers' line
    {
        const V f = unit(vec(hd.fingers));
        if (finite(f)) pole = pole - f * kHandPull;
        const V thumb = cross(f, unit(perp(vec(hd.back), f))) * (side == 0 ? 1.0f : -1.0f);
        if (finite(thumb)) pole = pole - thumb * kThumbPull;
    }
    // the way from the shoulder to the wrist: turned at most kReachTurn a second from last frame's (a hand passing
    // through his shoulder turns it half round in a frame, and the whole arm with it), the wrist kept kFoldLeast of
    // the reach out (no arm folds tighter)
    V u = reach_way(sh, tw);
    if (g_tau_on[side] && len(g_reach[side]) > 0.5f) {
        const V last = g_reach[side];
        const float most = kReachTurn * std::max(dt, 1e-3f);
        const float ang = std::acos(std::clamp(dot(last, u), -1.0f, 1.0f));
        if (ang > most) {
            V k = cross(last, u);
            if (len(k) < 1e-6f) k = cross(last, g_elbow[side]);  // straight back: about the elbow's hinge
            if (len(k) > 1e-6f) u = unit(mul(axis_angle(unit(k), most), last));
        }
    }
    g_reach[side] = u;
    const V tw_arm = sh + u * std::clamp(len(tw - sh), kFoldLeast * reach, kStraight * reach);
    const V rule = perp(unit(pole), u);
    V pp = bend_way(pole, u);
    if (g_tau_on[side]) {
        const V last = unit(perp(g_elbow[side], u));
        if (len(last) > 0.5f) {
            pp = last;
            if (len(rule) > 1e-3f) {
                const float most = kSwivelSpeed * std::max(dt, 1e-3f);
                pp = mul(axis_angle(u, std::clamp(angle_about(last, unit(rule), u), -most, most)), last);
            }
        }
    }
    g_elbow[side] = pp;
    V E, W, hinge;
    two_bone(sh, l1, l2, tw_arm, pp, 0.0f, E, W, hinge);  // (past the longest arm's reach: kept at kStraight, above)
    V give{0, 0, 0};  // 1.0.3: how far the arm goes along with the hand
    const bool seen = g_t.hand[g_t.mirrored ? 1 - side : side].valid;  // (`hd` is the held one while the headset has lost it)
    g_give_k[side] += ((seen ? 1.0f : 0.0f) - g_give_k[side]) * (1.0f - std::exp(-dt / 0.12f));
    if (!(g_give_k[side] >= 0) || (seen && g_give_k[side] > 0.98f)) g_give_k[side] = 1.0f;
    if (g_t.arms_always && finite(W) && finite(tw)) {
        // (none for a fist right at his own shoulder, nearer than an arm folds: that pose is as it was)
        const float out = len(tw - sh) / (kFoldLeast * reach);
        give = (tw - W) * (g_give_k[side] * smooth(std::clamp(out - 1.0f, 0.0f, 1.0f)));
    }
    g_status.give[side] = len(give) / sc;
    if (const float cm = 100.0f * len(give) / scale(); cm > 1.0f) g_gave[side]++, g_gave_sum[side] += cm, g_gave_most[side] = std::max(g_gave_most[side], cm);
    const M3 ru = mul(basis(unit(E - sh), -hinge), s.c_upper);
    const M3 rf = mul(basis(unit(W - E), -hinge), s.c_fore);
    // the hand turned as the controller (kept as his arm carried it when the directions say nothing)
    M3 rh = N[s.hand].r;
    {
        const V f = unit(vec(hd.fingers));
        const V b = unit(perp(vec(hd.back), f));
        if (len(f) > 0.5f && len(b) > 0.5f && finite(f) && finite(b)) {
            rh = mul(cols(f, b, cross(f, b)), tr(cols(s.f_l, s.b_l, cross(s.f_l, s.b_l))));
        }
    }
    // the forearm's twist: the hand's turn about the forearm against the bind's, a third on ForeTwist (at the elbow), two
    // thirds on ForeTwist1 (half way to the wrist), so the skin turns by equal steps from the upper arm to the hand
    // (0.6.1: it was a quarter and three quarters, half of it in one step mid forearm). Followed past half a turn (so it never jumps from
    // one side to the other) at kSwivelSpeed at most (the read-out jumps where the wrist is bent half a turn).
    // 0.6.8 (the owner's selfie, "my wrist looks fucked up": tests/selfie_test.cpp): followed the short way, the twist
    // was never brought back: a hand that went round (rolled a whole turn, or the read-out passed half a turn) and came
    // back the other way left the forearm wound a turn off the hand for the rest of the run, drawn at most 150 degrees
    // while the hand kept its own turn: up to 150 degrees more wrung in the wrist. Now a twist past kUnwind is taken
    // back, along the way at kSwivelSpeed, to the same hand's turn a whole turn nearer none (the forearm untwists,
    // nothing jumps), and it is drawn as it is (the hand has it anyway): a third of it at each step.
    const Q q = to_quat(mul(mul(tr(rf), rh), tr(s.rel_hand)));
    const float raw = wrap(2.0f * std::atan2(q.x, q.w));
    if (g_tau_on[side]) {
        const float most = kSwivelSpeed * std::max(dt, 1e-3f);
        float want = g_tau[side] + wrap(raw - g_tau[side]);
        if (std::fabs(want) > kUnwind) want -= std::copysign(2 * kPi, want);
        g_tau[side] += std::clamp(want - g_tau[side], -most, most);
    } else {
        g_tau[side] = raw;
    }
    if (!std::isfinite(g_tau[side])) g_tau[side] = 0;
    g_tau[side] = std::clamp(g_tau[side], -kUnwind - kPi, kUnwind + kPi);
    g_tau_on[side] = true;
    const float tau = g_tau[side];
    // (the 10 s log: how far the forearm is turned, and the step from its middle to the hand: a wound one shows there)
    g_status.twist[side] = std::fabs(tau) / kDeg;
    g_status.twist_step[side] = std::fabs(wrap(raw - tau * (2.0f / 3.0f))) / kDeg;
    const V xa{1, 0, 0};
    if (const float g = len(give); g > 1e-4f) {
        N[s.clav].p = N[s.clav].p + give * (std::min(kGiveClavShare * g, kGiveClav * sc) / g);
        E = E + give, W = W + give;
    }
    N[s.upper] = {ru, sh + give};
    N[s.fore] = {rf, E};
    N[s.ft] = {mul(mul(rf, axis_angle(xa, tau * (1.0f / 3.0f))), s.rel_ft), E};
    N[s.ft1] = {mul(mul(rf, axis_angle(xa, tau * (2.0f / 3.0f))), s.rel_ft1),
                E + mul(rf, s.off_ft1 * (s.l_fore > 0 ? l2 / s.l_fore : sc))};
    N[s.hand] = {rh, W};
    // the fingers: each joint turned about its own Z from the bind to straight (fbind), then curled as the player's
    // finger (0 straight .. 1 a fist; down to kCurlLeast bent back); the thumb's root first turned level with the palm
    // (all of thumb_flat open, none in a fist)
    for (int f = 0; f < 5; f++) {
        const float c = std::isfinite(hd.curl[f]) ? std::clamp(hd.curl[f], kCurlLeast, 1.0f) : 0.0f;
        int parent = s.hand;
        for (int i = 0; i < 3; i++) {
            const int j = s.finger[f][i];
            Fr l = g_rig.local[j];
            l.p = l.p * sc;
            N[j] = fmul(N[parent], l);
            if (f == 0 && i == 0) N[j].r = mul(N[j].r, axis_angle(s.thumb_axis, (1 - std::max(c, 0.0f)) * s.thumb_flat));
            N[j].r = mul(N[j].r, axis_angle(V{0, 0, 1}, s.fsign[f] * (c * kCurlMax[f][i] * kDeg - s.fbind[f][i])));
            parent = j;
        }
    }
}

// His leg `side` from where the hip is now to the game's own foot (Y: the game's frames as turned). The knee's hinge
// is the game's own thigh's (its frame's Z through the bind's correction), so a straight leg keeps its roll and the
// game's leg comes back exactly when the hip has not moved.
void solve_leg(Fr* N, const Fr* Y, int side) {
    const Side& s = g_rig.side[side];
    const V hip = N[s.thigh].p;
    const float l1 = len(Y[s.calf].p - Y[s.thigh].p), l2 = len(Y[s.foot].p - Y[s.calf].p);
    if (!(l1 > 1e-3f && l2 > 1e-3f)) return;
    const V hinge_game = -col(mul(Y[s.thigh].r, tr(s.c_thigh)), 2);
    const V u = unit(Y[s.foot].p - hip);
    V K, F, hinge;
    const V pole = cross(u, hinge_game);  // square to the hip-foot line: never along it
    two_bone(hip, l1, l2, Y[s.foot].p, bend_way(pole, u), 0.0f, K, F, hinge);
    N[s.thigh] = {mul(basis(unit(K - hip), -hinge), s.c_thigh), hip};
    N[s.calf] = {mul(basis(unit(F - K), -hinge), s.c_calf), K};
    const Fr toe_rel = fmul(finv(Y[s.foot]), Y[s.toe]);
    N[s.foot] = {Y[s.foot].r, F};
    N[s.toe] = fmul(N[s.foot], toe_rel);
}

// The pelvis's move `d` (world), taken back down as far as the legs need to reach the game's own feet (Y) from where
// the hips then are (the knees bend; the feet stay).
V pelvis_move(const Fr* N, const Fr* Y, V d, V up) {
    float drop = 0;
    for (const Side& s : g_rig.side) {
        const float reach = 0.9995f * (len(Y[s.calf].p - Y[s.thigh].p) + len(Y[s.foot].p - Y[s.calf].p));
        const V v = N[s.thigh].p + d - Y[s.foot].p;
        const float vv = dot(v, up), vh2 = dot(perp(v, up), perp(v, up));
        // (0.6.11: a foot out of reach level gives the drop up gradually over the last tenth of the reach; it went from all
        // to none there, and a foot near the edge (a long step back) dropped his hips 37 cm in a frame)
        if (vh2 < reach * reach && vv > 0)
            drop = std::max(drop, (vv - std::sqrt(reach * reach - vh2)) * smooth((reach - std::sqrt(vh2)) / (0.1f * reach)));
    }
    return d - up * drop;
}

// The spine bent (Spine, Spine1 and Spine2 a third each, about their own places; the thighs, which hang from Spine,
// kept) so that his head is toward `target` as seen from Spine: 35 degrees at most in all.
void bend_spine(Fr* N, V target) {
    const Rig& r = g_rig;
    const int thl = r.side[0].thigh, thr = r.side[1].thigh;
    float used = 0;
    const float most = 35.0f * kDeg;
    for (int it = 0; it < 3; it++) {
        const V a = N[r.head].p - N[r.spine].p, b = target - N[r.spine].p;
        if (len(a) < 1 || len(b) < 1) break;
        M3 R = between(unit(a), unit(b));
        float ang = angle_of(R);
        if (ang < 1e-4f) break;
        if (used + ang > most) {
            if (most - used < 1e-4f) break;
            R = partial(R, (most - used) / ang);
            ang = most - used;
        }
        used += ang;
        const M3 third = partial(R, 1.0f / 3.0f);
        const int sp[3] = {r.spine, r.spine1, r.spine2};
        for (int k : sp) turn(N, k, third, N[k].p, thl, thr);
    }
}

// 0.6.11 his steps as he runs another way than he faces (`Y`: the whole of him turned `yaw` about the vertical from the
// game's, `travel` the way the game runs him: level, unit; `w` how much of it). Turned with him his feet would stride the
// way he faces and slide over the ground; so each keeps the game's own stride along the way he runs, the sole's slope and
// the place of its middle there (a step back lands behind him, no foot slides), its side of him and its toes his. The
// higher swing of a foot behind him (his heel to his back as he runs) would be a kick before his eyes turned round: lower
// the more he goes backwards. yaw 0: nothing changed.
void steps_back(Fr* Y, float yaw, float w, V travel, V up, float sc) {
    if (std::fabs(yaw) < 1e-4f || w <= 0 || len(travel) < 0.5f) return;
    const Rig& r = g_rig;
    const M3 turned = axis_angle(up, yaw), back = axis_angle(up, -yaw);
    const V ahead = mul(turned, travel), side = cross(ahead, up);
    const float low = 1.0f - 0.65f * 0.5f * (1.0f - std::cos(yaw));  // the swing's height kept: all forward, a third back
    const V hips = (Y[r.side[0].thigh].p + Y[r.side[1].thigh].p) * 0.5f;
    V at[2], sole[2];
    float h[2];
    for (int k = 0; k < 2; k++) {  // the footprint's middle (bind: 5 cm before the ankle, on the ground) in the foot's frame
        const Side& s = r.side[k];
        const V a = r.bind[s.foot].p;
        at[k] = mul(tr(r.bind[s.foot].r), V{a.x, a.y - 5.0f, 0} - a) * sc;
        sole[k] = Y[s.foot].p + mul(Y[s.foot].r, at[k]) - hips;
        h[k] = dot(sole[k], up);
    }
    const float ground = std::min(h[0], h[1]);
    for (int k = 0; k < 2; k++) {
        const Side& s = r.side[k];
        const float out = std::copysign(1.0f, dot(Y[s.thigh].p - hips, side));  // his own side
        const float stride = dot(sole[k], ahead), own = dot(sole[k], side) * out;
        // (a step across him, his legs never through each other: 4 cm past his middle at most, or as far as the game's own)
        const float over = (own + stride * dot(travel, side) * out);
        V to = ahead * (stride * dot(travel, ahead)) + side * (std::max(over, std::min(own, -4.0f * sc)) * out) +
               up * (ground + (h[k] - ground) * low);
        // the sole's slope: the game's own in the world, less of it as the swing is lower
        const V n = mul(Y[s.foot].r, mul(tr(r.bind[s.foot].r), V{0, 0, 1}));
        const V flat = unit(mul(back, n) * low + up * (1.0f - low));
        const M3 fr = mul(partial(between(unit(n), flat), w), Y[s.foot].r);
        to = sole[k] + (to - sole[k]) * w;
        // (within his leg's reach, his knee with it: solve_leg and pelvis_move take his bones' lengths from Y)
        const V hip = Y[s.thigh].p, want = hips + to - mul(fr, at[k]);
        const float l1 = len(Y[s.calf].p - hip), l2 = len(Y[s.foot].p - Y[s.calf].p);
        const V u = unit(want - hip);
        V knee, ankle, hinge;
        two_bone(hip, l1, l2, want, bend_way(cross(u, -col(mul(Y[s.thigh].r, tr(s.c_thigh)), 2)), u), 0.0f, knee, ankle, hinge);
        if (!finite(ankle) || !finite(knee) || len(flat) < 0.5f) continue;
        const Fr toe = fmul(finv(Y[s.foot]), Y[s.toe]);
        Y[s.calf].p = knee;
        Y[s.foot] = {fr, ankle};
        Y[s.toe] = fmul(Y[s.foot], toe);
    }
}

// 1.0.1 (session 76; GitHub known issue "looking up in a swing, his boots can rise into view": the owner's 0.6.10 video at
// 307 s, both shins rose to the middle of the view for 0.3 s as he looked up in a swing). In the air his trunk is stood up
// (solve_body 1b) but his legs keep the game's pose against it, and the game's swings and flips lie him back with his hips
// bent and his legs raised: stood up, those legs can point up past his head. His legs coming up in a swing (the owner: "I
// love ... the legs coming up") stay exactly the game's: only a knee, ankle or toe in front of his trunk that would rise
// past kLegsFrom of his legs' length under his head joint (the eyes' height; 17 cm: his shoulders, 9 cm or more over his
// chest joint) is held, softly and ever less (continuous: a leg rising goes on rising, ever slower, never past kLegsTop
// under the eyes, 9 cm: his chin), by turning that whole leg down about its hip (its knee's bend kept) by the least that
// does it. Legs that hang, stride or kick back, and all of them on the ground, stay the game's. `w` how much (in the
// air). The most turn (radians).
constexpr float kLegsFrom = 0.20f, kLegsTop = 0.10f;
float lower_legs(Fr* N, float sc, V up, V view, float w) {
    const Rig& r = g_rig;
    V fw = facing(N[r.pelvis], r.face_pelvis, up);
    if (len(fw) < 0.5f) fw = view;
    const V trunk = unit(N[r.neck].p - N[r.pelvis].p);
    if (!(w > 0) || len(fw) < 0.5f || len(trunk) < 0.5f) return 0;
    const V k = unit(cross(up, fw));  // his left to right, level: a turn about it by +a takes what is ahead down
    const V front = unit(cross(k, trunk));  // square to his trunk, ahead
    if (len(k) < 0.5f || len(front) < 0.5f) return 0;
    const V head = N[r.head].p;
    float most = 0;
    for (const Side& s : r.side) {
        const float legs = (s.l_thigh + s.l_calf) * sc;
        const V hip = N[s.thigh].p;
        const float eyes = dot(head - hip, up);  // the eyes' height over this hip
        const float soft = (kLegsFrom - kLegsTop) * legs, y0 = eyes - kLegsFrom * legs, top = eyes - kLegsTop * legs;
        float a = 0;
        const int pts[3] = {s.calf, s.foot, s.toe};
        for (int j : pts) {
            if (j < 0) continue;
            const V d = N[j].p - hip;
            const float x = dot(d, fw), y = dot(d, up), ahead = dot(d, front);
            if (ahead <= 0 || !(y > y0)) continue;
            const float R = std::sqrt(x * x + y * y);
            if (R < 1e-3f) continue;
            const float yt = top - soft * std::exp(-(y - y0) / soft);
            const float need = std::atan2(y, x) - std::asin(std::clamp(yt / R, -1.0f, 1.0f));
            a = std::max(a, need * smooth(ahead / (0.1f * legs)));
        }
        a *= w;
        if (a > 1e-5f && std::isfinite(a)) {
            turn(N, s.thigh, axis_angle(k, a), hip);
            most = std::max(most, a);
        }
    }
    return most;
}

constexpr float kHipsAhead = 0.02f;  // metres (his bind: his hips 1 cm behind his head joint)
constexpr float kSquatLeast = 0.30f;  // 1.0.0: his hips over his standing foot at the least, of his legs' length
constexpr float kSquatBack = 0.20f;   // metres his hips go back in a deep squat (from 15 cm down, all of it from 65)
// 1.0.1 (item 80): how he stands on the glider (Targets::ride): his own rest pose, trunk over the board (half its bank and nose), his
// head joint where the game has it (the view hangs on it), his feet in the wells with the board's own axes, his knees ahead.
constexpr float kWellSide = 0.225f, kWellBack = 0.06f;  // m from the board's middle to his ankle: aside, behind
constexpr float kRideKnees = 0.955f;  // his legs' length as he stands on it, of all of it
void ride_ways(V nose, V bu, V up, M3& board, M3& trunk) {  // (model axes: his left, his back, up)
    bu = unit(bu), nose = unit(perp(nose, bu));
    const V tu = unit(up + bu), tn = unit(perp(nose, tu));
    board = cols(cross(bu, nose), -nose, bu), trunk = cols(cross(tu, tn), -tn, tu);
}
V ride_ankle(const M3& board, int k, float sc) {  // from the middle between the wells
    return mul(board, V{(k == 0 ? kWellSide : -kWellSide) * 100.0f, kWellBack * 100.0f, g_rig.bind[g_rig.side[k].foot].p.z} * sc);
}
float ride_height(V nose, V bu, V up, float sc, float& folds) {  // his head joint over the wells' middle; how far he can go down
    const Rig& r = g_rig;
    M3 board, trunk;
    ride_ways(nose, bu, up, board, trunk);
    float least = 1e9f, hips = -1e9f;
    for (int k = 0; k < 2; k++) {
        const Side& s = r.side[k];
        const float legs = (len(r.bind[s.calf].p - r.bind[s.thigh].p) + len(r.bind[s.foot].p - r.bind[s.calf].p)) * sc, reach = kRideKnees * legs;
        const V v = mul(trunk, (r.bind[s.thigh].p - r.bind[r.head].p) * sc) - ride_ankle(board, k, sc);
        const float aside2 = dot(perp(v, up), perp(v, up));
        least = std::min(least, std::sqrt(std::max(0.0f, reach * reach - aside2)) - dot(v, up));
        hips = std::max(hips, dot(v, up) - kSquatLeast * legs);
    }
    folds = std::max(0.0f, hips + least);
    return least;
}
void ride_stance(const Fr* G, float sc, Fr* R) {
    const Rig& r = g_rig;
    const V up = up_dir();
    M3 board, trunk;
    ride_ways(vec(g_t.ride_nose), vec(g_t.ride_up), up, board, trunk);
    const V nose = -col(board, 1);
    const V at = vec(g_t.ride_at);
    float folds = 0;
    const V H = perp(G[r.head].p, up) + up * (dot(at, up) + ride_height(nose, col(board, 2), up, sc, folds));  // (his height over it)
    for (int j = 0; j < kJoints_n; j++) R[j] = {mul(trunk, r.bind[j].r), H + mul(trunk, (r.bind[j].p - r.bind[r.head].p) * sc)};
    V ankle[2];
    float drop = 0;
    for (int k = 0; k < 2; k++) {
        const Side& s = r.side[k];
        ankle[k] = at + ride_ankle(board, k, sc);
        const float reach = 0.995f * (len(r.bind[s.calf].p - r.bind[s.thigh].p) + len(r.bind[s.foot].p - r.bind[s.calf].p)) * sc;
        const V v = R[s.thigh].p - ankle[k];
        const float vv = dot(v, up), h2 = dot(perp(v, up), perp(v, up));
        if (vv > 0) drop = std::max(drop, vv - std::sqrt(std::max(0.0f, reach * reach - h2)));
    }
    if (drop > 0) for (int j = 0; j < kJoints_n; j++) R[j].p = R[j].p - up * drop;
    for (int k = 0; k < 2; k++) {
        const Side& s = r.side[k];
        const V hip = R[s.thigh].p, u = unit(ankle[k] - hip);
        const float l1 = len(r.bind[s.calf].p - r.bind[s.thigh].p) * sc, l2 = len(r.bind[s.foot].p - r.bind[s.calf].p) * sc;
        V K, F, hinge;
        two_bone(hip, l1, l2, ankle[k], perp(nose + col(board, 0) * (k == 0 ? 0.30f : -0.30f), u), 0.0f, K, F, hinge);
        const M3 foot = mul(board, r.bind[s.foot].r);
        for (int j = 0; j < kJoints_n; j++) {
            if (j != s.foot && r.desc[s.foot][j]) {
                const Fr rel = fmul(finv(r.bind[s.foot]), r.bind[j]);
                R[j] = {mul(foot, rel.r), F + mul(foot, rel.p * sc)};
            }
        }
        R[s.thigh] = {mul(basis(unit(K - hip), -hinge), s.c_thigh), hip};
        R[s.calf] = {mul(basis(unit(F - K), -hinge), s.c_calf), K};
        R[s.foot] = {foot, F};
    }
}

// The whole body for this frame (G the game's frames): the final frames in F.
void solve_body(const Fr* G, float sc, float dt, Fr* F) {
    const Rig& r = g_rig;
    const V up = up_dir();
    V H = G[r.head].p;
    const bool follow = g_t.body_follow;
    const float held = follow && std::isfinite(g_t.steady) ? std::clamp(g_t.steady, 0.0f, 1.0f) : 0.0f;  // 1.0.1 (item 96)
    // ---- the eases (with body_follow off everything eases back to the game's)
    const bool ride = follow && g_t.ride && finite(vec(g_t.ride_at)) && len(vec(g_t.ride_nose)) > 0.5f && len(vec(g_t.ride_up)) > 0.5f;
    const int state = ride ? 1 : g_t.body_state;  // (on the glider as running: his legs as given, his spine turns to his chest)
    const bool snap = g_snap;
    g_snap = false;
    Fr S[kJoints_n];
    g_w_ride = snap ? (ride ? 1.0f : 0.0f) : std::clamp(g_w_ride + (ride ? dt : -dt) / kRideEase, 0.0f, 1.0f);
    if (g_w_ride > 0 && (ride || len(vec(g_t.ride_up)) > 0.5f)) {
        Fr R[kJoints_n];
        ride_stance(G, sc, R);
        fk_blend(G, R, smooth(g_w_ride), r.root, S, 4);
        G = S;
    }

    const auto ramp = [&](float& w, bool on) {
        w = snap ? (on ? 1.0f : 0.0f) : on ? std::min(1.0f, w + dt / kEase) : std::max(0.0f, w - dt / kEase);
    };
    ramp(g_w_body, follow);
    const bool air = state == 2 || state == 4, wall = state == 3;
    ramp(g_w_leg, follow && (state == 0 || state == 1));
    ramp(g_w_run, follow && state == 1);
    ramp(g_w_behind, follow && (state == 0 || state == 1) && g_t.trunk_behind);
    ramp(g_w_air, follow && air);
    ramp(g_w_wall, follow && wall);
    ramp(g_w_natural, follow && wall && g_t.wall_natural);
    {
        const V n = vec(g_t.wall_n);
        if (wall && g_t.wall_valid && finite(n) && len(n) > 0.5f) g_wall_n = unit(n);
        else if (g_w_natural <= 0 && std::fabs(g_wall_out) < 1e-3f) g_wall_n = V{};
    }
    ramp(g_w_head, g_t.look_valid);  // 0.6.8 (turn_head: applied in pose_main where his head is drawn)
    Hand hands[2];
    bool have[2];
    for (int h = 0; h < 2; h++) {
        const bool valid = follow && g_t.hand[h].valid;
        have[h] = hand_target(h, hands[h], dt);
        // (0.6.5: a hand the headset loses for a moment stays where it was; only then his arm eases to the game's)
        // 0.6.10 (arms_always): it stays held for as long as it is lost, and an arm with a hand is his at once (never eased
        // in from the game's arm: a body come back after a frame without it, a hand first seen)
        const bool held = follow && g_held[h].had && (g_t.arms_always || g_held[h].lost < kLostKeep);
        if (g_t.arms_always && (valid || held)) {
            g_w_arm[h] = 1.0f;
            if (!valid && g_held[h].lost >= kLostKeep) g_status.held_long++;
        } else {
            g_w_arm[h] = valid || held ? std::min(1.0f, g_w_arm[h] + dt / kEase) : std::max(0.0f, g_w_arm[h] - dt / kEase);
        }
        if (g_w_arm[h] <= 0 && !valid) g_held[h].had = false;
    }
    // the turn toward the player's chest: standing all of it; running the last 50 degrees as the spine's twist; in the
    // air or a swing part of it (0.6 of the way, 70 degrees at most) with the spine's twist for up to 40 more, so his
    // arms do not cross his chest while his legs still follow the game's flight; on a wall none of it (below)
    {
        V h;
        if (heading(G[r.pelvis], r.face_pelvis, r.up_pelvis, up, h)) g_heading = h;
        else g_face_last = g_chest_last = V{};  // (kept: what it comes back as is no turn of this frame's)
    }
    const V face_game = unit(perp(g_heading, up));
    const V view = unit(perp(vec(g_t.forward), up));
    const bool known = follow && len(face_game) > 0.5f && len(view) > 0.5f;
    // a view nearly behind him: the turn stays on the side it is on (never swung across and back)
    const auto same_side = [](float d, float has) {
        if (std::fabs(d) > 150.0f * kDeg && std::fabs(has) > 1e-3f && d * has < 0) return std::copysign(kPi, has);
        return d;
    };
    // 0.6.5: the game turning him fast (in a fight it faces him at each target in a few frames) is taken out of the turn at
    // once, so his chest and shoulders stay the player's: before, the spring below came after it, and his chest swung up
    // to 90 degrees off and back within 0.2 s. A slow turn (his hips' sway as he stands or runs, a run's curve) is the
    // spring's, as it was; and what only his hips or only his chest turn is the blow's own twist: left to him.
    V chest_game;
    if (!known || !heading(G[r.spine2], r.face_spine2, r.up_spine2, up, chest_game)) chest_game = V{};
    if (known && len(g_face_last) > 0.5f && len(g_chest_last) > 0.5f && len(chest_game) > 0.5f && dt > 1e-4f) {
        const float hips = angle_about(g_face_last, face_game, up), chest = angle_about(g_chest_last, chest_game, up);
        const float by = hips * chest <= 0 ? 0.0f : std::fabs(hips) < std::fabs(chest) ? hips : chest;
        const float most = std::fabs(by) * smooth((std::fabs(by) / dt / kDeg - 90.0f) / 150.0f);
        const float out = std::copysign(most, -by);
        const float was = g_yaw + g_twist;
        if (state == 0) {
            g_yaw = wrap(g_yaw + out);
        } else if (state == 1) {
            // (0.6.11: what the spine's 50 degrees cannot take, the whole of him does: turned round to run back, his chest
            // stayed 50 degrees off it before)
            const float had = g_twist;
            g_twist = std::clamp(g_twist + out, std::min(g_twist, -50.0f * kDeg), std::max(g_twist, 50.0f * kDeg));
            g_yaw = wrap(g_yaw + out - (g_twist - had));
        } else if (air) {
            g_yaw = std::clamp(g_yaw + 0.6f * out, std::min(g_yaw, -70.0f * kDeg), std::max(g_yaw, 70.0f * kDeg));
            g_twist = std::clamp(g_twist + 0.4f * out, std::min(g_twist, -40.0f * kDeg), std::max(g_twist, 40.0f * kDeg));
        }
        g_status.game_turn = std::fabs(wrap(g_yaw + g_twist - was)) / kDeg;
    }
    g_face_last = known ? face_game : V{};
    g_chest_last = chest_game;
    float yaw_t = 0, twist_t = 0;
    if (known) {
        const float delta = angle_about(face_game, view, up);
        if (state == 0) {
            yaw_t = delta;
        } else if (state == 1) {
            // 0.6.11 (the owner: "When I walk backwards ... the body shows backwards ... the body's going to go in your
            // view"): the game turns him the way he runs, so his back was to the player's chest, his hips and legs before
            // the eyes. His chest is the player's whatever way he goes: up to 50 degrees by his spine alone as before, past
            // that the whole of him turns too and the twist lets go, none left at 180 (so nothing jumps where the way round
            // changes sides)
            const float off = std::fabs(delta), most = 50.0f * kDeg;
            twist_t = std::copysign(off <= most ? off : most * (kPi - off) / (kPi - most), delta);
            yaw_t = wrap(delta - twist_t);
            if (ride) yaw_t = 0;  // (his feet stand in the board: it turns under him, glider.h)
        } else if (air) {
            const float d = same_side(delta, g_yaw + g_twist);
            yaw_t = std::clamp(0.6f * d, -70.0f * kDeg, 70.0f * kDeg);
            twist_t = std::clamp(d - yaw_t, -40.0f * kDeg, 40.0f * kDeg);
        }
    }
    // on a wall his own up is his body's (he lies along the wall, out of it or hangs): the whole of him stays as the
    // game has him, and his chest turns toward the player's about his own long axis, 50 degrees at most (less as the
    // view comes to lie along that axis, where there is no such turn)
    // 1.0.1 (item 55 b): with wall_natural 20 degrees at most (his head turns on his neck for the rest)
    float own_t = 0;
    const float wn = smooth(g_w_natural);
    if (follow && wall && len(view) > 0.5f) {
        const V axis = unit(G[r.neck].p - G[r.pelvis].p);
        const V front = unit(perp(mul(G[r.spine2].r, r.face_spine2), axis)), v = perp(view, axis);
        const float own_most = kWallTwistOld + (kWallTwistNatural - kWallTwistOld) * wn;
        if (len(axis) > 0.5f && len(front) > 0.5f && len(v) > 0.3f) {
            own_t = std::clamp(same_side(angle_about(front, unit(v), axis), g_own), -own_most, own_most) *
                    smooth((len(v) - 0.3f) / 0.4f);
        }
    }
    // a critically damped spring (solved exactly: steady at any frame time), settled in about 0.15 s, its speed never
    // jumping; the yaw the short way round from where it is (so a view behind him never swings him back and forth)
    constexpr float kW = 25.0f;
    const float e = std::exp(-kW * dt);
    const auto follow_angle = [&](float& a, float& v, float target) {
        const float x0 = wrap(a - target);
        const float x = (x0 + (v + kW * x0) * dt) * e;
        v = (v - kW * (v + kW * x0) * dt) * e;
        a = wrap(target + x);
    };
    if (snap) {
        g_yaw = yaw_t, g_twist = twist_t, g_own = own_t;
        g_yaw_v = g_twist_v = g_own_v = 0;
    }
    follow_angle(g_yaw, g_yaw_v, yaw_t);
    follow_angle(g_twist, g_twist_v, twist_t);
    follow_angle(g_own, g_own_v, own_t);
    // the player's lean: followed exactly while it moves as a neck does (his head stays under the view), its jumps
    // eased (a recentre that zeroes it, the lean coming or going, a move faster than 3 m/s): he stays where he was
    // and comes on to it on the same spring
    V lean_t, bob = vec(g_t.bob);
    if (!finite(bob)) bob = V{};
    int src = 0;
    if (follow) {
        if (g_t.lean_valid) lean_t = vec(g_t.lean), src = 1;
        else if (g_t.neck_valid) lean_t = vec(g_t.neck) - (vec(g_t.head) + bob) - view * (0.02f * scale()), src = 2;
    }
    if (!finite(lean_t)) lean_t = V{}, src = 0;
    {
        const float lv = std::clamp(dot(lean_t, up), -1.2f * scale(), 0.4f * scale());
        V lh = perp(lean_t, up);
        if (len(lh) > 0.45f * scale()) lh = unit(lh) * (0.45f * scale());
        lean_t = lh + up * lv;
    }
    if (!finite(g_lean_t) || !finite(g_lean_e) || !finite(g_lean_v)) g_lean_src = -1;
    if (g_lean_src < 0) {
        g_lean_e = g_lean_v = V{};  // the first frame: the whole body's own ease in brings it
    } else {
        const V jump = lean_t - g_lean_t;
        if (src != g_lean_src || len(jump) > 3.0f * scale() * std::max(dt, 1.0f / 120)) g_lean_e = g_lean_e - jump;
        const V x0 = g_lean_e;
        g_lean_e = (x0 + (g_lean_v + x0 * kW) * dt) * e;
        g_lean_v = (g_lean_v - (g_lean_v + x0 * kW) * (kW * dt)) * e;
    }
    g_lean_t = lean_t;
    g_lean_src = src;
    g_lean = lean_t + g_lean_e;
    // 0.6.5: and the eyes' own place over his head joint (the bob steadied): no jump to ease, the eyes are there
    // (review98: held, up to 1.6 m: knocked down flat his head is a hand over the ground, and 1.2 m left the eyes 20 cm over his neck)
    if (follow) g_lean = g_lean + up * std::clamp(dot(bob, up), -(0.9f + 0.6f * held) * scale(), (0.4f + 1.2f * held) * scale());
    // ---- 1. the whole body turned about the vertical through his head
    Fr N[kJoints_n];
    for (int j = 0; j < kJoints_n; j++) N[j] = G[j];
    if (held > 0) {  // 1.0.1 (item 96): the eyes held over his place: the whole of him level under them, however he lunges
        V way = perp(bob, up);
        if (len(way) > 2.0f * scale()) way = unit(way) * (2.0f * scale());
        if (finite(way) && len(way) > 1e-4f) shift(N, r.root, way), H = H + way;
    }
    if (std::fabs(g_yaw) > 1e-5f) turn(N, r.root, axis_angle(up, g_yaw), H);
    // ---- 1b. 0.6.2 (the owner's 0.6.1 video: in dives and flips his body tumbled under the eyes and was seen from
    // above, half of it in the fade): in the air his trunk is kept within 30 degrees of upright under his head, the
    // whole of him turned about his head the least way; his limbs move on it as the game moves them.
    // 0.6.5: the turn is kept from frame to frame: last frame's, let go a little toward none (a fifth of a second, 240
    // degrees a second at most), then turned on by only what keeps his trunk inside the 30 degrees. So a somersault
    // slides his trunk along the edge of them instead of swapping sides as he passes upside down.
    const float lies = follow && g_w_ride <= 0 && std::isfinite(g_t.fly) ? std::clamp(g_t.fly, 0.0f, 1.4f) : 0.0f;  // 1.0.1 (item 89b) he flies
    const float w_upright = std::max(g_w_air, smooth(held) * (1.0f - smooth(g_w_wall)));  // 1.0.1 (item 96: a flip or a dodge in a fight)
    if (w_upright > 0) {
        const V axis = unit(N[r.neck].p - N[r.pelvis].p);
        if (len(axis) > 0.5f) {
            const float tilt = std::acos(std::clamp(dot(axis, up), -1.0f, 1.0f));
            // (review98: 42 on the ground, not 55: a flip forward brought his chest 8 cm under the eyes)
            const float kUprightTilt = (g_w_air >= w_upright ? 30.0f : 42.0f - 12.0f * g_w_air) * kDeg * (1.0f - 0.8f * std::min(1.0f, lies));
            Q c = g_upright;
            if (c.w < 0) c = {-c.x, -c.y, -c.z, -c.w};
            if (g_w_air_last > w_upright) c = qpow(c, w_upright / g_w_air_last);  // out of the air: gone as the ease is
            const float has = 2.0f * std::acos(std::clamp(c.w, -1.0f, 1.0f));
            if (has > 1e-4f) c = qpow(c, 1.0f - std::min(1.0f - std::exp(-dt / 0.2f), 240.0f * kDeg * dt / has));
            const V now = mul(from_quat(c), axis);
            const float most = kUprightTilt + std::max(0.0f, tilt - kUprightTilt) * (1.0f - w_upright);
            const float out = std::acos(std::clamp(dot(now, up), -1.0f, 1.0f)) - most;
            if (out > 1e-5f) {
                V about = cross(now, up);
                if (len(about) < 1e-3f) about = perp(vec(g_t.right), up);  // straight upside down from the start
                if (len(about) > 1e-4f) c = qmul(to_quat(axis_angle(unit(about), out)), c);
            }
            const float over = 2.0f * std::acos(std::min(1.0f, std::fabs(c.w)));
            g_upright = c;
            if (over > 1e-4f) {
                turn(N, r.root, from_quat(c), H);
                g_status.upright_deg = std::max(g_status.upright_deg, over / kDeg);
                static int s_told = 0;
                if (s_told < 3 && over > 20.0f * kDeg) {
                    s_told++;
                    const float after = std::acos(std::clamp(dot(unit(N[r.neck].p - N[r.pelvis].p), up), -1.0f, 1.0f));
                    LOGI("ik: in the air his trunk lay %.0f deg off upright: turned back %.0f deg under his head (now "
                         "%.0f)", tilt / kDeg, over / kDeg, after / kDeg);
                }
            }
        }
    } else {
        g_upright = Q{};
    }
    g_w_air_last = w_upright;
    if (lies > 0.005f) {
        const V ahead = unit(perp(vec(g_t.forward), up));  // the whole of him forward about his head, his feet back
        if (len(ahead) > 0.5f) turn(N, r.root, axis_angle(cross(up, ahead), lies), H);
    }
    Fr Y[kJoints_n];  // as turned: the legs' targets (the game's own feet)
    for (int j = 0; j < kJoints_n; j++) Y[j] = N[j];
    if (g_w_run > 0 && g_w_ride <= 0) steps_back(Y, g_yaw, smooth(g_w_run), face_game, up, sc);
    const int thl = r.side[0].thigh, thr = r.side[1].thigh;
    // ---- 2. the running twist on the spine (the thighs hang from Spine: kept)
    if (std::fabs(g_twist) > 1e-5f) {
        const int sp[3] = {r.spine, r.spine1, r.spine2};
        for (int k : sp) turn(N, k, axis_angle(up, g_twist / 3.0f), N[k].p, thl, thr);
    }
    if (std::fabs(g_own) > 1e-5f) {
        const V axis = unit(N[r.neck].p - N[r.pelvis].p);
        const int sp[3] = {r.spine, r.spine1, r.spine2};
        if (len(axis) > 0.5f) {
            for (int k : sp) turn(N, k, axis_angle(axis, g_own / 3.0f), N[k].p, thl, thr);
        }
    }
    // ---- 3. the player's lean and crouch: his head joint to H + lean. Standing, the pelvis moves too (with the
    // crouch, and a third of the lean level, 15 cm at most; the feet planted): its height is found (at full weight)
    // so that after the spine's bend, which lowers the head as it leans, his head is at the player's height, as far
    // as the legs reach (5 cm up at most), past that the whole of him (1.0.0). Then the spine is bent toward the head.
    // (0.6.1: running too, the feet the game's: his legs bend when the player crouches.) In the air nothing holds his feet:
    // the whole of him moves with the player. On a wall the spine bends across his own length only, and the part along it
    // moves him.
    const V target = H + g_lean;
    // 0.6.11: on the ground his hips never before the eyes (kHipsAhead past his head joint along the player's chest; the eyes
    // are 10 cm before it), whatever the game's stop or turn does: his hips moved back level (15 cm at most) with his feet
    // planted, by the lean's own way below (his spine bends his head back over them). Less as he lies level, where there
    // is no under. (A first try tipped the whole of him about his head: his legs' reach then jumped.) Eased over kHipsEase
    // (his hips never start or stop with a jerk, which a hand held at the end of his reach would show)
    float want_back = 0;
    if (g_w_behind > 0 && len(view) > 0.5f) {
        const V v = N[r.pelvis].p - H;
        const float ahead = dot(v, view), down = -dot(v, up), all = std::max(len(v), 1e-3f);
        const float back = std::clamp(ahead - kHipsAhead * scale(), 0.0f, 0.15f * scale());
        want_back = back * smooth((down / all - 0.3f) / 0.4f) * smooth(g_w_behind);
        if (!std::isfinite(want_back)) want_back = 0;
    }
    g_back = snap ? want_back : g_back + (want_back - g_back) * (1.0f - std::exp(-std::max(dt, 0.0f) / kHipsEase));
    const V behind = len(view) > 0.5f ? view * -g_back : V{};
    const float wl = smooth(g_w_leg), wa_body = smooth(g_w_air), ww = smooth(g_w_wall);
    V moved;
    if (wa_body > 0 || ww > 0) {
        const V axis = unit(N[r.head].p - N[r.spine].p);
        // (1.0.0: all of it; at most 25 cm left the eyes in his chest, down to 95 cm, as the player crouched on a wall)
        const float along = dot(g_lean, axis);
        moved = g_lean * wa_body + axis * (along * ww);
        if (finite(moved)) shift(N, r.root, moved), shift(Y, r.root, moved);
        else moved = V{};
    }
    if (wl > 0) {
        // 1.0.0 (session 74): his legs fold as far as a man's in a deep squat (his hips kSquatLeast of his legs' length over
        // his standing foot; half their length was the most: a player who crouched more than 44 cm, knelt or sat down on the
        // floor had his head left up to 75 cm over the eyes: they looked out of his chest), his hips going back as he goes
        // down; what is past that, and a player taller than he stands (seated as the view was centred, then up: his head
        // 40 cm under the eyes; a jump), moves the whole of him, his feet too (under the ground, or off it).
        const float legs = (r.side[0].l_thigh + r.side[0].l_calf) * sc;
        float stand = 0;
        for (const Side& s : r.side) stand = std::max(stand, dot(N[s.thigh].p - Y[s.foot].p, up));
        // (1.0.1, item 96: held over a man in a fighter's crouch: his knees straighten, his feet stay where they are)
        const float lo = std::min(0.0f, kSquatLeast * legs - stand), hi = std::max(0.05f * scale(), held * (0.97f * legs - stand));
        const V left_over = g_lean - moved;  // all of it on the ground
        V hz = perp(left_over, up) * 0.35f;
        if (len(hz) > 0.15f * scale()) hz = unit(hz) * (0.15f * scale());
        hz = hz + behind;
        float pv = dot(left_over, up) + (g_w_ride > 0 ? dot(H - N[r.head].p, up) : 0.0f);  // (on the glider: it came part of the way with him)
        hz = hz - facing(N[r.pelvis], r.face_pelvis, up) *
                      (kSquatBack * scale() * smooth((-pv / scale() - 0.15f) / 0.5f));
        V d = pelvis_move(N, Y, up * std::clamp(pv, lo, hi) + hz, up);
        static Fr T[kJoints_n];
        for (int it = 0; it < 3; it++) {
            for (int j = 0; j < kJoints_n; j++) T[j] = N[j];
            shift(T, r.pelvis, d);
            bend_spine(T, target);
            const float ev = dot(target - T[r.head].p, up);
            if (!std::isfinite(ev) || std::fabs(ev) < 0.02f) break;
            pv += ev;
            d = pelvis_move(N, Y, up * std::clamp(pv, lo, hi) + hz, up);
        }
        // (the whole of him: 1.0.0, above. A few cm of his head's height left alone: a far lean his legs do not reach to)
        float whole = 0, left = 0;
        for (int it = 0; it < 4 && finite(d); it++) {
            for (int j = 0; j < kJoints_n; j++) T[j] = N[j];
            shift(T, r.pelvis, d + up * whole);
            bend_spine(T, target);
            const float ev = dot(target - T[r.head].p, up);
            if (!std::isfinite(ev)) {
                whole = 0;
                break;
            }
            constexpr float kLeave = 0.035f, kLeaveGone = 0.10f;  // metres
            if (it == 0) {
                const float off = std::fabs(ev) / scale();
                left = std::copysign(std::min(off, kLeave * std::clamp(1.0f - (off - kLeave) / kLeaveGone, 0.0f, 1.0f)), ev) * scale();
            }
            if (std::fabs(ev - left) < 0.02f) break;
            whole += ev - left;
        }
        whole *= wl;
        if (std::fabs(whole) > 1e-4f) shift(N, r.root, up * whole), shift(Y, r.root, up * whole);
        if (finite(d) && len(d) > 1e-4f) shift(N, r.pelvis, d * wl);
        // (leaving the ground or coming to it, the two ways above are each a part: what they leave of his head's height, up to
        // a quarter of it, moves the whole of him too, his feet only as far as they are off the ground)
        if (wl < 1 && ww < 1) {
            for (int j = 0; j < kJoints_n; j++) T[j] = N[j];
            bend_spine(T, target);
            const float ev = (dot(target - T[r.head].p, up) - left * wl) * (1.0f - ww);
            if (std::isfinite(ev)) shift(N, r.root, up * ev), shift(Y, r.root, up * (ev * (1.0f - wl)));
        }
    }
    // 1.0.1 (item 55 b, wall_natural): on a wall, how deep into it the game's own pose has his trunk (along the wall's
    // normal: the least of his spine, neck, head and clavicles); and the lean's part into the wall is not bent to
    const bool natural = len(g_wall_n) > 0.5f;  // (kept while its ease and the move out of the wall last)
    const int deep_j[7] = {r.spine, r.spine1, r.spine2, r.neck, r.head, r.side[0].clav, r.side[1].clav};
    const auto deepest = [&](const Fr* B) {
        float d = 1e30f;
        for (int j : deep_j) d = std::min(d, dot(B[j].p, g_wall_n));
        return d;
    };
    const float game_deep = natural ? deepest(G) : 0.0f;
    {
        // off the ground the part of the lean along the spine cannot be bent to (it would fold him over): left out
        V rest = g_lean - moved;
        const V axis = unit(N[r.head].p - N[r.spine].p);
        rest = rest - axis * (dot(rest, axis) * (1.0f - wl));
        if (natural) {
            const float in = std::min(0.0f, dot(rest, g_wall_n)) * wn;
            rest = rest - g_wall_n * in;
            g_status.wall_in = -in;
        }
        bend_spine(N, H + moved + rest);
    }
    if (natural) {
        // ... and what of his trunk is still deeper than the game's (the twist's clavicle, his lean up a tilted trunk, the
        // air's lean as he comes onto the wall) is moved out: the whole of him, as the wall's lean moves him, followed on the
        // same spring as his turns (its speed never jumps)
        float want = std::max(0.0f, game_deep - deepest(N)) * wn;
        if (!std::isfinite(want)) want = 0;
        if (snap) {
            g_wall_out = want, g_wall_out_v = 0;
        } else {
            const float x0 = g_wall_out - want;
            const float x = (x0 + (g_wall_out_v + kW * x0) * dt) * e;
            g_wall_out_v = (g_wall_out_v - kW * (g_wall_out_v + kW * x0) * dt) * e;
            g_wall_out = std::max(0.0f, want + x);
            if (!std::isfinite(g_wall_out) || !std::isfinite(g_wall_out_v)) g_wall_out = want, g_wall_out_v = 0;
        }
        const float out = g_wall_out;
        if (out > 1e-4f) shift(N, r.root, g_wall_n * out), shift(Y, r.root, g_wall_n * out);
        g_status.wall_out = out;
        g_status.wall_deep = std::max(0.0f, game_deep - deepest(N));
        if (wall && g_t.wall_valid) {
            g_status.wall_axis_n = std::fabs(dot(unit(G[r.neck].p - G[r.pelvis].p), g_wall_n));
            g_status.wall_face_n = dot(unit(mul(G[r.spine2].r, r.face_spine2)), g_wall_n);
        }
        if (wall && g_t.wall_natural) {
            g_status.wall_natural_frames++;
            if (g_status.wall_in > 0.01f * scale() || g_status.wall_out > 0.005f * scale()) g_status.wall_held++;
            g_status.wall_twist_most = std::max(g_status.wall_twist_most, std::fabs(g_own) / kDeg);
            g_status.wall_in_most = std::max(g_status.wall_in_most, g_status.wall_in);
            g_status.wall_out_most = std::max(g_status.wall_out_most, g_status.wall_out);
            g_status.wall_deep_most = std::max(g_status.wall_deep_most, g_status.wall_deep);
        }
    } else {
        g_wall_out = g_wall_out_v = 0;
    }
    if (follow && wall) g_status.wall_frames++, g_status.wall_twist = g_own / kDeg;
    // ---- 4. the legs: two bones to the game's own feet, planted when standing, the game's otherwise
    if (wl > 0) {
        Fr L[kJoints_n];
        for (int j = 0; j < kJoints_n; j++) L[j] = N[j];
        for (int k = 0; k < 2; k++) solve_leg(L, Y, k);
        Fr O[kJoints_n];
        for (int k = 0; k < 2; k++) {
            const int th = r.side[k].thigh;
            fk_blend(N, L, wl, th, O, 1);
            for (int j = 0; j < kJoints_n; j++) {
                if (g_rig.desc[th][j]) N[j] = O[j];
            }
        }
    } else {
        for (int k = 0; k < 2; k++) {
            for (int j = 0; j < kJoints_n; j++) {
                if (g_rig.desc[r.side[k].thigh][j]) g_lift[1][j].on = false;
            }
        }
    }
    // ---- 4b. 1.0.1 (session 76) in the air his legs never rise up to the eyes (lower_legs)
    if (wa_body > 0) {
        const float low = lower_legs(N, sc, up, view, wa_body);
        if (low > 1e-3f) {
            g_status.legs_lowered_deg = low / kDeg, g_status.legs_lowered++;
            g_status.legs_lowered_most = std::max(g_status.legs_lowered_most, low / kDeg);
        }
    }
    // ---- 5. the arms to the player's hands (a mirrored world: the player's left hand is his right)
    V chest = facing(N[r.spine2], r.face_spine2, up);
    if (len(chest) < 0.5f) chest = len(view) > 0.5f ? view : V{0, -1, 0};
    Chest ch{up, chest, up, chest, ww};
    {
        const V axis = unit(N[r.neck].p - N[r.pelvis].p);
        const V front = unit(perp(mul(N[r.spine2].r, r.face_spine2), axis));
        if (len(axis) > 0.5f && len(front) > 0.5f) ch.own_up = axis, ch.own_face = front;
        else ch.wall = 0;
    }
    // the player's reach is learned only where his shoulders are the player's (his head on the player's, off a wall)
    g_reach_ok = !wall && g_w_body >= 1 && len(N[r.head].p - target) < 0.04f * scale();
    // 0.6.9 (menus F): the player's measured span: his arm reaches the T's wrists from his own shoulders (the game's pose)
    g_reach_cal = 0;
    if (g_t.span_m > 0) {
        const Side& s0 = r.side[0];
        // (1.0.0: his shoulders' breadth as his skeleton has it: measured off the game's moving pose, his arms grew from 52 to
        // 64 cm and back as the animation drew his shoulders together)
        const float half = 0.5f * len(r.bind[r.side[0].upper].p - r.bind[r.side[1].upper].p) * sc;
        const float arm = len(G[s0.ft].p - G[s0.upper].p) + len(G[s0.hand].p - G[s0.ft].p);
        g_reach_cal = calib::calibrated_reach_k(g_t.span_m, scale(), half, arm, kStraight);
    }
    const auto arms = [&](Fr* B) {
        for (int h = 0; h < 2; h++) {
            const float wa = smooth(g_w_arm[h]);
            const int side = g_t.mirrored ? 1 - h : h;
            if (!have[h] || wa <= 0) {
                g_tau_on[side] = false;
                continue;
            }
            Fr A[kJoints_n];
            for (int j = 0; j < kJoints_n; j++) A[j] = B[j];
            solve_arm(A, G, sc, dt, side, hands[h], ch);
            const int clav = r.side[side].clav;
            Fr O[kJoints_n];
            fk_blend(B, A, wa, clav, O, 2 + side);
            for (int j = 0; j < kJoints_n; j++) {
                if (g_rig.desc[clav][j]) B[j] = O[j];
            }
            g_status.posed[h] = true;
        }
    };
    // ---- 6. eased in and out as a whole
    // 0.6.10 (arms_always): his arms are put on the hands after the whole body's ease (his body come back after a frame
    // without it eases in from the game's, his arms on the player's hands from its first frame); 0.6.9: before it (the arms
    // eased in with the body). Body fully on (every frame but such an ease): the same.
    const float wb = smooth(g_w_body);
    if (!g_t.arms_always) arms(N);
    fk_blend(G, N, wb, r.root, F, 0);
    if (g_t.arms_always) arms(F);
    g_status.body = wb > 0;
    g_status.turned = wb > 0 ? (g_yaw + g_twist) * wb / kDeg : 0.0f;
    g_status.head_off = wb > 0 ? len(F[r.head].p - target) : 0.0f;
    g_status.reach = g_reach_k * (r.side[0].l_upper + r.side[0].l_fore) * sc;
    for (int h = 0; h < 2; h++) {
        const Side& s = r.side[g_t.mirrored ? 1 - h : h];
        g_status.settled[h] =
            g_status.posed[h] && g_t.hand[h].valid && g_held[h].back_t < 0 && g_w_arm[h] >= 1 && g_w_body >= 1;
        const V line = mul(F[s.hand].r, s.f_l), fore = unit(F[s.hand].p - F[s.ft].p);
        put(F[s.hand].p, g_status.wrist[h]);
        put(line, g_status.line[h]);
        g_status.wrist_bend[h] = std::acos(std::clamp(dot(line, fore), -1.0f, 1.0f)) / kDeg;
    }
}

void limbs_from(const Fr* F, float sc) {
    const Rig& r = g_rig;
    const Side& L = r.side[0];
    const Side& R = r.side[1];
    struct Part {
        V a, b;
        float radius;
    };
    Fr nub = r.local[r.head_nub];
    nub.p = nub.p * sc;
    const Part parts[kLimbs] = {
        {F[L.upper].p, F[L.ft].p, 5.5f}, {F[R.upper].p, F[R.ft].p, 5.5f},
        {F[L.ft].p, F[L.hand].p, 4.5f},  {F[R.ft].p, F[R.hand].p, 4.5f},
        {F[L.hand].p, F[L.finger[2][1]].p, 4.5f}, {F[R.hand].p, F[R.finger[2][1]].p, 4.5f},
        {F[L.thigh].p, F[L.calf].p, 8.0f}, {F[R.thigh].p, F[R.calf].p, 8.0f},
        {F[L.calf].p, F[L.foot].p, 6.0f},  {F[R.calf].p, F[R.foot].p, 6.0f},
        {F[r.pelvis].p, F[r.neck].p, 15.0f},
        {F[r.neck].p, fmul(F[r.head], nub).p, 11.0f},
    };
    g_limb_n = g_t.hide_head ? kLimbs - 1 : kLimbs;
    for (int i = 0; i < g_limb_n; i++) {
        put(parts[i].a, g_limb_a[i]);
        put(parts[i].b, g_limb_b[i]);
        g_limb_r[i] = parts[i].radius * sc;
    }
    // 0.6.5 SpaceWarp's (skin_ik.h warp_limbs): radii to cover his meshes, the feet and the shoulders as parts of their own
    // (a local offset in a joint's frame, cm in the bind, is sc times that in the world)
    const auto at = [&](int j, V local) { return F[j].p + mul(F[j].r, local * sc); };
    const auto toe_end = [&](const Side& s) {  // the toe's nub (it has no slot: from the toe's frame and the bind)
        const int nub = s.toe + 1;
        return nub < kJoints_n && r.parent[nub] == s.toe ? at(s.toe, r.local[nub].p) : F[s.toe].p;
    };
    // (4 cm under the ankle in the bind, in the foot's frame: about the heel's middle, so one capsule holds the foot)
    const auto heel = [&](const Side& s) { return at(s.foot, mul(tr(r.bind[s.foot].r), V{0, 0, -4.0f})); };
    const Part warp[kWarpParts] = {
        {F[L.upper].p, F[L.ft].p, 9.0f},  {F[R.upper].p, F[R.ft].p, 9.0f},
        {F[L.ft].p, F[L.hand].p, 6.5f},   {F[R.ft].p, F[R.hand].p, 6.5f},
        {F[L.hand].p, F[L.finger[2][1]].p, 9.0f}, {F[R.hand].p, F[R.finger[2][1]].p, 9.0f},
        {F[L.thigh].p, F[L.calf].p, 12.0f}, {F[R.thigh].p, F[R.calf].p, 12.0f},
        {F[L.calf].p, F[L.foot].p, 11.0f},  {F[R.calf].p, F[R.foot].p, 11.0f},
        {F[r.pelvis].p, F[r.neck].p, 18.0f},
        {heel(L), toe_end(L), 10.5f}, {heel(R), toe_end(R), 10.5f},
        {F[L.clav].p, F[L.upper].p, 11.0f}, {F[R.clav].p, F[R.upper].p, 11.0f},
        {F[r.neck].p, fmul(F[r.head], nub).p, 15.0f},
    };
    g_wlimb_n = g_t.hide_head ? kWarpParts - 1 : kWarpParts;
    for (int i = 0; i < g_wlimb_n; i++) {
        put(warp[i].a, g_wlimb_a[i]);
        put(warp[i].b, g_wlimb_b[i]);
        g_wlimb_r[i] = warp[i].radius * sc;
    }
    g_limb_frame = g_frame;
}

// 0.6.8 his neck and head turned to the player's look (Targets look, look_up) by `w` (0 none .. 1 all), within a neck's
// reach: the look taken in his chest's own frame (Spine2: the way it faces, its own up), held to 75 degrees either way, 55
// down and 45 up, and the head's tilt about the look to 35 either way (a man's neck turns about 80, bends 60 forward and
// 50 back, tilts 45). The neck takes 40% of the turn about its own joint (the clavicles, which hang from it, and so the
// arms, kept where they are), the head the rest, so his face ends looking exactly that way. Degrees turned (0: none).
constexpr float kHeadYawMost = 75.0f * kDeg, kHeadDownMost = 55.0f * kDeg, kHeadUpMost = 45.0f * kDeg;
constexpr float kHeadTiltMost = 35.0f * kDeg, kNeckShare = 0.4f;
float turn_head(Fr* F, float w) {
    const Rig& r = g_rig;
    if (w <= 0 || !g_t.look_valid) return 0;
    const V L = unit(vec(g_t.look)), Lu = vec(g_t.look_up);
    const V cf = unit(mul(F[r.spine2].r, r.face_spine2));
    const V cu = unit(perp(mul(F[r.spine2].r, r.up_spine2), cf));
    const V cr = cross(cf, cu);  // (one side of him: the limits are the same both ways, so a mirrored world is the same)
    if (!finite(L) || !finite(Lu) || len(L) < 0.5f || len(cf) < 0.5f || len(cu) < 0.5f) return 0;
    const float yaw = std::clamp(std::atan2(dot(L, cr), dot(L, cf)), -kHeadYawMost, kHeadYawMost);
    const float pitch = std::clamp(std::asin(std::clamp(dot(L, cu), -1.0f, 1.0f)), -kHeadDownMost, kHeadUpMost);
    const V look = cf * (std::cos(pitch) * std::cos(yaw)) + cr * (std::cos(pitch) * std::sin(yaw)) + cu * std::sin(pitch);
    const V plain = unit(perp(cu, look));  // his up about that look, with no tilt
    const V player = unit(perp(Lu, look));
    const float tilt = len(player) > 0.5f && len(plain) > 0.5f
                           ? std::clamp(angle_about(plain, player, look), -kHeadTiltMost, kHeadTiltMost)
                           : 0.0f;
    const V up = mul(axis_angle(look, tilt), plain);
    const V hf = unit(mul(F[r.head].r, r.face_head)), hu = mul(F[r.head].r, r.up_head);
    if (len(hf) < 0.5f || len(up) < 0.5f) return 0;
    M3 R = mul(basis(look, up), tr(basis(hf, hu)));
    const float all = angle_of(R);
    if (!std::isfinite(all) || all < 1e-5f) return 0;
    if (w < 1) R = partial(R, w);
    const M3 head_to = mul(R, F[r.head].r);
    const int cl = r.side[0].clav, cr2 = r.side[1].clav;
    turn(F, r.neck, partial(R, kNeckShare), F[r.neck].p, cl, cr2);
    turn(F, r.head, mul(head_to, tr(F[r.head].r)), F[r.head].p);
    return angle_of(R) / kDeg;
}

// 0.6.11 (option body_parts) which part of him a joint's skin is
enum BodyPart { kPartTrunk, kPartClav, kPartArm, kPartLeg };
BodyPart part_of(int j, int& side) {
    for (side = 0; side < 2; side++) {
        const Side& s = g_rig.side[side];
        if (g_rig.desc[s.upper][j]) return kPartArm;
        if (g_rig.desc[s.thigh][j]) return kPartLeg;
        if (j == s.clav) return kPartClav;
    }
    side = 0;
    return kPartTrunk;
}
// The marks (skin_ik.h) and the option's choice for the matrix of joint j, in the eyes' palette `b` (F: his joints as posed).
// A part hidden is drawn into one point where it meets what stays (a thigh at its hip, his hips between his legs, a shoulder
// at its joint): nothing of it has any area, and the skin that joins the two closes what stays, no open tube. Between his
// two arms no one point does: there his chest keeps its place and the shader leaves it out by its share of the skin (its
// mark kPartHide, over one: a clean edge at the shoulder).
// 1.0.0 (b73) the rest of the set (skin_ik.h parts_show_*), measured on his skin (the default suit's and the symbiote's
// meshes, the same groups in both): no vertex joins his forearm or hand to his trunk or legs, none an arm to a leg; his upper
// arm shares vertices with his forearm (round the elbow) and with his clavicle and trunk (round the shoulder). So:
//   - 5 torso and legs, 6 torso: an arm drawn into its shoulder joint (as a leg into its hip in 1; 6 so too his legs): the
//     shoulder closes over it, his clavicle stays;
//   - 7 hands: an upper arm drawn into its elbow (his forearm closes there), his clavicles into the elbows too (the skin his
//     shoulder shares with his upper arm goes with it: no stretched sliver from the elbow up), his trunk and legs left out
//     by the shader with a mark ten times kPartHide (kPartHideHands): what his upper arm's skin shares with them is drawn
//     only within 3% of the way from the elbow (a centimetre), where kPartHide's 32% would draw a sliver up his arm;
//   - 8 none: all of him drawn into one point between his hips and left out by the shader as well (only his shadow).
constexpr float kPartHide = 2.0f;
constexpr float kPartHideHands = 20.0f;
void mark_slot(int j, const Fr* F, int choice, float sc, float* b) {
    const Rig& r = g_rig;
    int side = 0;
    const BodyPart part = part_of(j, side);
    const Side& s = r.side[side];
    bool hide = false, gather = false;
    float hidden = kPartHide;
    V to;
    if (choice == 1 && part == kPartLeg) {
        gather = true, to = F[s.thigh].p;
    } else if (choice == 4 && part != kPartLeg) {
        gather = true, to = (F[r.side[0].thigh].p + F[r.side[1].thigh].p) * 0.5f;
    } else if ((choice == 2 || choice == 3) && part != kPartArm && !(choice == 2 && part == kPartLeg)) {
        if (part == kPartClav) {
            // (3 cm from the arm's joint toward his neck)
            gather = true, to = F[s.upper].p + unit(F[s.clav].p - F[s.upper].p) * (3.0f * sc);
        } else if (choice == 2 && (j == r.pelvis || j == r.spine)) {
            gather = true, to = (F[r.side[0].thigh].p + F[r.side[1].thigh].p) * 0.5f;
        } else {
            hide = true;
        }
    } else if ((choice == 5 || choice == 6) && part == kPartArm) {  // (1.0.0, above)
        gather = true, to = F[s.upper].p;
    } else if (choice == 6 && part == kPartLeg) {
        gather = true, to = F[s.thigh].p;
    } else if (choice == 7 && ((part == kPartArm && j == s.upper) || part == kPartClav)) {
        gather = true, to = F[s.fore].p;
    } else if (choice == 7 && part != kPartArm) {
        hide = true, hidden = kPartHideHands;
    } else if (choice == 8) {
        gather = hide = true, to = (F[r.side[0].thigh].p + F[r.side[1].thigh].p) * 0.5f;
    }
    if (gather && finite(to)) {
        for (int i = 0; i < 12; i++) b[i] = 0;
        put(to, b + 12);
        b[15] = 1;
    }
    b[3] = part == kPartArm ? 0.0f : part == kPartClav ? 0.5f : 1.0f;
    b[7] = hide ? hidden : 0.0f;
}
// 1.0.0 (skin_ik.h TVR_ARM_RINGS) the eyes told for this picture, and each slot's q as last posed
float g_fade_eye[2][3], g_fade_gone = 0, g_fade_full = 0;
bool g_fade_eyes = false;
float g_ring[kSlots_n];
long g_ring_frames = 0, g_ring_frame = -1;
// half a limb's radius round its bone (cm, his mesh's: upper arm, forearm by the elbow, by the wrist, the palm's thickness,
// fingers): a piece is all gone while its near side is still 7 cm from the eye, and solid while its axis is 22 cm and more off
constexpr float kRingUpper = 2.75f, kRingFore = 2.5f, kRingFore1 = 1.9f, kRingHand = 1.2f, kRingFinger = 0.5f;
float ring_mark(int j, const Fr* F, float sc) {
    if (!g_fade_eyes || !(sc > 0)) return 0;
    const Rig& r = g_rig;
    const float far = kRingLow + kRingStep * 4;
    V a, b;
    float radius = -1;
    for (const Side& s : r.side) {
        if (j == s.upper) a = F[s.upper].p, b = F[s.ft].p, radius = kRingUpper;
        else if (j == s.fore || j == s.ft) a = F[s.ft].p, b = F[s.ft1].p, radius = kRingFore;
        else if (j == s.ft1) a = F[s.ft1].p, b = F[s.hand].p, radius = kRingFore1;
        else if (j == s.hand) a = F[s.hand].p, b = F[s.finger[2][0]].p, radius = kRingHand;
        else {
            for (const auto& f : s.finger) {
                for (int i = 0; i < 3 && radius < 0; i++) {
                    if (j != f[i]) continue;
                    a = F[f[i]].p;
                    b = i < 2 ? F[f[i + 1]].p : a * 2.0f - F[f[1]].p;  // (the tip about as far on as the joint before)
                    radius = kRingFinger;
                }
            }
        }
        if (radius >= 0) break;
    }
    if (radius < 0) return far;
    if (!finite(a) || !finite(b)) return far;
    float d = 1e9f;
    for (const auto& e : g_fade_eye) {
        const V p = vec(e), ab = b - a;
        const float t = std::clamp(dot(p - a, ab) / std::max(dot(ab, ab), 1e-4f), 0.0f, 1.0f);
        d = std::min(d, len(p - a - ab * t));
    }
    const float x = (d - radius * sc - g_fade_gone) / (g_fade_full - g_fade_gone);
    return kRingLow + kRingStep * (std::clamp(x, -1.0f, 3.0f) + 1);
}
// 0.6.11 (neck_lid) the point his neck closes at: the middle of his collar in his bind (cm; his collar's ring lies at 145 to
// 150, his head joint at 159, the eyes at 166)
constexpr V kLid{0.0f, 4.0f, 147.0f};

// His palette this frame: posed into `out`.
void pose_main(const float* bones, int count, const Fr* G, float sc, float* out) {
    const Rig& r = g_rig;
    const double now = seconds();
    float dt = 0;
    if (g_last_frame >= 0 && g_frame - g_last_frame <= 3) {
        dt = static_cast<float>(std::clamp(now - g_last_time, 0.0, 0.1));
    } else {  // a frame with no body posed before this one: all from the game's again
        // 0.6.10 (arms_always): but his hands: one lost before the gap stays held against his head (solve_body: his arms his
        // at once, never eased in from the game's arm)
        const Held keep[2] = {g_held[0], g_held[1]};
        clear_eases();
        g_snap = true;
        if (g_t.arms_always) {
            g_held[0] = keep[0], g_held[1] = keep[1];
            if (g_last_frame >= 0) g_status.restarts++;
        }
    }
    g_last_frame = g_frame;
    g_last_time = now;
    Fr F[kJoints_n];
    solve_body(G, sc, dt, F);
    // 0.6.8 his head drawn (the selfie lens's own frame): it and his neck turned to the player's look
    const float wh = smooth(g_w_head);
    if (!g_t.hide_head) g_status.head_turn = turn_head(F, wh);
    // (head_move: the head joint's move, for what the game skins itself at its own head. Where his head is hidden, the
    // eyes' frames, the move it would make drawn turned: kept for the next frame, should that be a selfie lens's frame
    // that draws such a piece before his body)
    g_move_frame = -1;
    static Fr T[kJoints_n];
    const Fr* H = F;  // (0.6.9: also the selfie lens's palette's neck and head)
    {
        if (g_t.hide_head) {
            for (int j = 0; j < kJoints_n; j++) T[j] = F[j];
            turn_head(T, wh);
            H = T;
        }
        g_move_r = mul(H[r.head].r, tr(G[r.head].r));
        g_move_from = G[r.head].p;
        g_move_to = H[r.head].p;
        bool fine = finite(g_move_from) && finite(g_move_to);
        for (const auto& row : g_move_r.m) fine = fine && finite(V{row[0], row[1], row[2]});
        if (fine) g_move_frame = g_frame;
    }
    std::memcpy(out, bones, static_cast<size_t>(count) * 64);
    // 0.6.1: how long his upper arms and forearms are drawn against the game's (solve_arm's stretch, as it was eased)
    float longer[kJoints_n];
    std::fill(longer, longer + kJoints_n, 1.0f);
    for (const Side& s : r.side) {
        const float gu = len(G[s.ft].p - G[s.upper].p), gf = len(G[s.hand].p - G[s.ft].p);
        const float ku = gu > 1e-3f ? len(F[s.ft].p - F[s.upper].p) / gu : 1.0f;
        const float kf = gf > 1e-3f ? len(F[s.hand].p - F[s.ft].p) / gf : 1.0f;
        if (std::isfinite(ku)) longer[s.upper] = std::clamp(ku, 0.5f, 2.0f);
        if (std::isfinite(kf)) longer[s.ft] = longer[s.ft1] = std::clamp(kf, 0.5f, 2.0f);
    }
    for (int s = 0; s < kSlots_n && s < count; s++) {
        const int j = r.joint_of_slot[s];
        // out = D * palette, D = F * G^-1 (a rigid change in the world; a stretched bone's made longer along its own X,
        // which runs down the bone)
        M3 fr = F[j].r;
        for (auto& row : fr.m) row[0] *= longer[j];
        const M3 rd = mul(fr, tr(G[j].r));
        const V td = F[j].p - mul(rd, G[j].p);
        const float* P = bones + s * 16;
        float* o = out + s * 16;
        bool fine = finite(td);
        float tmp[16];
        for (int c = 0; c < 4; c++) {
            const V v{P[c * 4], P[c * 4 + 1], P[c * 4 + 2]};
            V w = mul(rd, v);
            if (c == 3) w = w + td;
            tmp[c * 4] = w.x, tmp[c * 4 + 1] = w.y, tmp[c * 4 + 2] = w.z;
            tmp[c * 4 + 3] = P[c * 4 + 3];
            fine = fine && finite(w);
        }
        if (fine) std::memcpy(o, tmp, 64);
    }
    // 0.6.9 (selfie_live) the lens's palette: the eyes' before the collapse below (the eyes' alone), his neck and head from
    // H (the eyes' frames: the copy turned to the look; where his head is drawn: F itself, already turned)
    std::memcpy(g_out_lens, out, static_cast<size_t>(count) * 64);
    if (H != F) {
        for (int s = 0; s < kSlots_n && s < count; s++) {
            const int j = r.joint_of_slot[s];
            if (j != r.neck && !r.desc[r.head][j]) continue;
            const M3 rd = mul(H[j].r, tr(G[j].r));
            const V td = H[j].p - mul(rd, G[j].p);
            const float* P = bones + s * 16;
            bool fine = finite(td);
            float tmp[16];
            for (int c = 0; c < 4; c++) {
                const V v{P[c * 4], P[c * 4 + 1], P[c * 4 + 2]};
                V w = mul(rd, v);
                if (c == 3) w = w + td;
                tmp[c * 4] = w.x, tmp[c * 4 + 1] = w.y, tmp[c * 4 + 2] = w.z;
                tmp[c * 4 + 3] = P[c * 4 + 3];
                fine = fine && finite(w);
            }
            if (fine) std::memcpy(g_out_lens + s * 16, tmp, 64);
        }
    }
    // first person: his head not drawn (its slot pulls its vertices to the top of his neck; 0.6.11 neck_lid: his head's and
    // his neck's to a point at his collar's height in his chest's frame, so his suit closes over it)
    g_posed_n = 0;
    if (g_t.hide_head) {
        std::memcpy(g_posed, out, static_cast<size_t>(count) * 64);
        g_posed_n = count;
        const int hs = r.slot[r.head], ns = r.slot[r.neck];
        if (hs >= 0 && hs < count) {
            const V lid = F[r.spine2].p + mul(mul(F[r.spine2].r, tr(r.bind[r.spine2].r)), kLid - r.bind[r.spine2].p) * sc;
            const bool closed = g_t.neck_lid && ns >= 0 && ns < count && finite(lid);
            g_closed = closed;
            g_core = F[r.spine2].p + mul(mul(F[r.spine2].r, tr(r.bind[r.spine2].r)), V{0, 3, 135} - r.bind[r.spine2].p) * sc;
            for (const int c : {hs, closed ? ns : hs}) {
                float* b = out + c * 16;
                for (int i = 0; i < 12; i++) b[i] = 0;
                put(closed ? lid : F[r.head].p, b + 12);
                b[15] = 1;
            }
            g_status.head_hidden = true;
            const V off = F[r.head].p - vec(g_t.head);
            if (finite(off)) {
                put(off, g_head_drawn_off);
                g_head_drawn_frame = g_frame;
            }
        }
        for (int s = 0; s < kSlots_n && s < count; s++) {  // 0.6.11 the marks (skin_ik.h)
            float* b = out + s * 16;
            mark_slot(r.joint_of_slot[s], F, g_t.parts, sc, b);
            g_ring[s] = ring_mark(r.joint_of_slot[s], F, sc);  // 1.0.0: how near his arm's piece comes to the eyes
            b[11] = static_cast<float>(s + 1) + g_ring[s];
            if (g_ring[s] > 0 && g_ring[s] < kRingLow + kRingStep * 2 && g_ring_frame != g_frame) {
                g_ring_frame = g_frame;
                g_ring_frames++;
            }
        }
    }
    limbs_from(F, sc);
}

}  // namespace

float ride_under(const float nose[3], const float up[3], float scale, float rise) {
    if (!build_rig()) return 155.0f;
    float folds = 0;
    const float h = ride_height(vec(nose), vec(up), V{0, 0, 1}, 1.0f, folds);  // (his bones are cm, whatever the player's scale)
    const float gives = (0.995f - kRideKnees) * 87.44f, down = folds - 9.0f;  // (a little before his knees are at their end)
    rise = std::clamp(rise, -1.2f, 0.4f) * scale;  // (solve_body takes no more)
    const float with = std::max(0.0f, rise - gives) + std::min(0.0f, rise + down);
    return std::isfinite(h) && std::isfinite(with) ? h - with : 155.0f;
}
void set_targets(const Targets& t) { g_t = t; }
void set_targets_source(TargetsSource fn) { g_source = fn; }
// 1.0.0 (skin_ik.h TVR_ARM_RINGS)
void set_fade_eyes(const float eyes[2][3], float gone, float full) {
    g_fade_eyes = eyes != nullptr && finite(vec(eyes[0])) && finite(vec(eyes[1])) && gone > 0 && full > gone && std::isfinite(full);
    if (!g_fade_eyes) return;
    std::memcpy(g_fade_eye, eyes, sizeof g_fade_eye);
    g_fade_gone = gone, g_fade_full = full;
}
float arm_ring(int slot) { return slot >= 0 && slot < kSlots_n ? g_ring[slot] : 0.0f; }
long take_ring_frames() {
    const long n = g_ring_frames;
    g_ring_frames = 0;
    return n;
}

namespace {
// 0.6.5: the targets stand for a head joint that was elsewhere (an earlier step's eyes, and no newer to be had): all of
// them moved along with it, so his hands keep their place against his head (the eyes'). Only where the gap is a step's
// movement (his palette was known by it already); less than half a centimetre is the filter's and the animation's.
void targets_along(V joint) {
    const V d = joint - vec(g_t.head);
    if (!finite(d) || len(d) < 0.005f * scale()) return;
    const auto move = [&](float p[3]) { put(vec(p) + d, p); };
    move(g_t.head);
    move(g_t.neck);
    for (Hand& h : g_t.hand) {
        if (!h.fixed) move(h.wrist);  // (0.6.5: a hand held by the world stays where it holds)
    }
    g_status.moved = len(d);
}
bool on_his_head(const float* bones, int count) {
    const V at = vec(g_t.head);
    if (!finite(at) || len(at) < 1e-3f) return false;
    for (int s = 0; s < count; s++) {
        const float* P = bones + s * 16;
        M3 p3;
        for (int i = 0; i < 3; i++) {
            for (int c = 0; c < 3; c++) p3.m[i][c] = P[c * 4 + i];
        }
        const V head = mul(p3, g_rig.bind[g_rig.head].p) + V{P[12], P[13], P[14]};
        if (!finite(head) || len(head - at) > 0.012f * scale()) return false;
    }
    return true;
}
// A piece on his head joint moved as his head is drawn (g_move_*: head_move's): each matrix taken from x to R (x - from) +
// to. (0.6.8's selfie frame; 0.6.9 the selfie lens drawn live.) False: not finite.
bool move_by_head(const float* bones, int count, float* out) {
    const M3& R = g_move_r;
    bool fine = true;
    for (int s = 0; s < count; s++) {
        const float* P = bones + s * 16;
        float* O = out + s * 16;
        for (int c = 0; c < 3; c++) {
            const V col = mul(R, V{P[c * 4], P[c * 4 + 1], P[c * 4 + 2]});
            O[c * 4] = col.x, O[c * 4 + 1] = col.y, O[c * 4 + 2] = col.z, O[c * 4 + 3] = P[c * 4 + 3];
            fine = fine && finite(col);
        }
        const V t = mul(R, V{P[12], P[13], P[14]} - g_move_from) + g_move_to;
        put(t, O + 12);
        O[15] = P[15];
        fine = fine && finite(t);
    }
    return fine;
}
}  // namespace

void set_draw_for_eyes(bool eyes) { g_for_eyes = eyes; }

bool head_move(float r[9], float from[3], float to[3]) {
    // this frame's (his body posed), or while his body is not drawn yet this frame the one before's
    const bool now = g_main && g_move_frame == g_frame, before = !g_main && g_move_frame == g_frame - 1;
    if (g_t.hide_head || !(now || before)) return false;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) r[i * 3 + j] = g_move_r.m[i][j];
    }
    put(g_move_from, from);
    put(g_move_to, to);
    return true;
}

bool lens_head_move(float r[9], float from[3], float to[3]) {
    const bool now = g_main && g_move_frame == g_frame, before = !g_main && g_move_frame == g_frame - 1;
    if (!(now || before)) return false;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) r[i * 3 + j] = g_move_r.m[i][j];
    }
    put(g_move_from, from);
    put(g_move_to, to);
    return true;
}

bool lens_palette(float* out, int count) {
    if (g_lens_pal_n <= 0 || out == nullptr || count != g_lens_pal_n) return false;
    std::memcpy(out, g_lens_pal, static_cast<size_t>(count) * 64);
    return true;
}

Status status() { return g_status; }

void begin_frame(long frame) {
    // 1.0.1 (item 37): the frame before ended in first person (the eyes' targets) with no palette of his posed: why
    if (g_t.on && g_t.hide_head && g_status.state == kFollowing && !g_main && frame != g_frame) {
        // (1.0.3: the nearest one's head metres away is another person's: the game drew none of him)
        if (g_miss_why < 0 || (g_miss_why == kWhyHead && g_miss_off > 10.0f * scale())) g_status.miss_none++;
        else if (g_miss_why == kWhyHead) g_status.miss_head++, g_status.miss_off = g_miss_off;
        else if (g_miss_why == kWhyBones) g_status.miss_bones++;
        else g_status.miss_scale++;
    }
    g_miss_why = -1;
    g_miss_off = 1e30f;
    if (frame - g_gave_from >= 360 || frame < g_gave_from) {  // 1.0.3: what the arms gave at the shoulder (about every 10 s)
        if (g_gave[0] + g_gave[1] > 0) {
            LOGI("ik: his hands kept at the controllers where the arm fell short, over %ld frames: left %ld (%.0f cm on average, %.0f at most), right %ld "
                 "(%.0f, %.0f)", frame - g_gave_from, g_gave[0], static_cast<double>(g_gave_sum[0] / static_cast<float>(std::max(1L, g_gave[0]))),
                 static_cast<double>(g_gave_most[0]), g_gave[1], static_cast<double>(g_gave_sum[1] / static_cast<float>(std::max(1L, g_gave[1]))),
                 static_cast<double>(g_gave_most[1]));
        }
        g_gave_from = frame;
        for (int i = 0; i < 2; i++) g_gave[i] = 0, g_gave_sum[i] = g_gave_most[i] = 0;
    }
    g_frame = frame;
    g_main = false;
    g_map_n = 0;
    g_status.posed[0] = g_status.posed[1] = false;
    g_status.settled[0] = g_status.settled[1] = false;
    g_status.head_hidden = false;
    g_status.body = false;
    g_status.turned = 0;
    g_status.head_off = 0;
    g_status.upright_deg = 0;
    g_status.legs_lowered_deg = 0;
    g_status.fresh = Fresh::kStale;
    g_status.moved = 0;
    g_status.game_turn = 0;
    g_status.twist[0] = g_status.twist[1] = g_status.twist_step[0] = g_status.twist_step[1] = 0;
    g_status.head_turn = 0;
    g_status.wall_twist = g_status.wall_in = g_status.wall_out = g_status.wall_deep = 0;  // 1.0.1 (item 55 b)
    // while he is looked for in first person, now and then: why not
    if (g_status.state == kLooking && g_t.on) {
        if (g_look_since < 0) g_look_since = frame;
        if (frame - g_look_since >= 720) {
            LOGI("ik: his palette not found yet (%ld skinned draws looked at; the nearest head slot %.0f units from his "
                 "head node; %s)",
                 g_look_draws, g_look_best_head < 1e29f ? g_look_best_head : -1.0f, g_look_why);
            g_look_since = frame;
            g_look_draws = 0;
            g_look_best_head = 1e30f;
        }
    }
}

static void his_forget();
void reset() {
    his_forget();  // 1.0.1 (item 62)
    g_main = false;
    g_map_n = 0;
    g_last_frame = -100;
    clear_eases();
    g_limb_frame = -1;
    g_limb_n = 0;
    g_wlimb_n = 0;
    g_head_drawn_frame = -100;
    g_lens_pal_n = 0;  // (0.6.9)
    g_seen_frame = -100;  // (0.6.10)
    for (long& f : g_mesh_known_frame) f = -1000;  // (1.0.1: a new context's buffers are new)
}

void forget_buffer(unsigned) {}

// 1.0.1 (item 62) his_draw's own memory: his palettes seen this frame (his body's, and a second where a pass has another), and
// the meshes that were his lately. Apart from the pose's: it must know him with first person, or his body's follow, off.
namespace {
#include "gl/old_rig.inl"
constexpr int kHisPalettes = 2, kHisMeshes = 16;
float g_his_pal[kHisPalettes][kMaxPalette * 16];
int g_his_pal_n[kHisPalettes] = {}, g_his_pals = 0;
bool g_his_pal_old[kHisPalettes] = {};                  // it is of the older rig (gl/old_rig.inl) ...
float g_his_pal_fixed[kHisPalettes][kMaxPalette * 16];  // ... and this is the same pose on his
V g_his_pal_head[kHisPalettes];
const float* g_his_fixed = nullptr;
bool g_his_mesh_old[kHisMeshes] = {};
long g_his_frame = -1;
MeshKey g_his_mesh[kHisMeshes];
long g_his_mesh_frame[kHisMeshes] = {};
int g_his_meshes = 0;
V g_his_head{};
long g_his_head_frame = -1000;
void his_mesh(const MeshKey& k, bool old_rig) {
    int at = 0;
    for (int i = 0; i < g_his_meshes; i++) {
        if (g_his_mesh[i] == k) {
            g_his_mesh_frame[i] = g_frame, g_his_mesh_old[i] = old_rig;
            return;
        }
        if (g_his_mesh_frame[i] < g_his_mesh_frame[at]) at = i;
    }
    if (g_his_meshes < kHisMeshes) at = g_his_meshes++;
    g_his_mesh[at] = k, g_his_mesh_frame[at] = g_frame, g_his_mesh_old[at] = old_rig;
}
// How far this palette's arms and legs are from the lengths they must have, in parts of what is let pass (bones_his): under 1 it
// is of that rig. A bone's ends are carried by two of the palette's matrices, so in any pose but the rest one the wrong rig is off.
float rig_off(const Fr* G, float sc, bool old_rig) {
    const Rig& r = g_rig;
    float most = 0;
    const auto at_rest = [&](int j) {
        const V p = r.bind[j].p;
        if (!old_rig) return p;
        const float* m = kOldRig[r.slot[j]];
        return V{m[0] * p.x + m[3] * p.y + m[6] * p.z + m[9], m[1] * p.x + m[4] * p.y + m[7] * p.z + m[10], m[2] * p.x + m[5] * p.y + m[8] * p.z + m[11]};
    };
    for (const Side& s : r.side) {
        const int pair[4][2] = {{s.upper, s.ft}, {s.ft, s.hand}, {s.thigh, s.calf}, {s.calf, s.foot}};
        for (const auto& p : pair) {
            const float l = len(G[p[1]].p - G[p[0]].p), w = len(at_rest(p[1]) - at_rest(p[0])) * sc;
            const float off = std::fabs(l - w) / (0.05f * w + 0.5f);
            if (!(off <= most)) most = off;  // (not a number: never his)
        }
    }
    return most;
}
void fix_palette(const float* in, float* out, int count) {  // the older rig's pose for his: each matrix times its slot's
    std::memcpy(out, in, static_cast<std::size_t>(count) * 64);
    for (int s = 0; s < std::min(count, 54); s++) {
        const float *P = in + s * 16, *m = kOldRig[s];
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i < 3; i++) out[s * 16 + c * 4 + i] = P[i] * m[c * 3] + P[4 + i] * m[c * 3 + 1] + P[8 + i] * m[c * 3 + 2] + (c == 3 ? P[12 + i] : 0.0f);
        }
    }
}
}  // namespace

const float* his_fixed() { return g_his_fixed; }

static void his_forget() {  // (a new context's buffers are new)
    g_his_meshes = g_his_pals = 0;
    g_his_frame = -1, g_his_head_frame = -1000;
}

bool his_draw(const MeshKey& key, const float* bones, int count) {
    g_his_fixed = nullptr;
    if (bones == nullptr || count <= 0) return false;
    if (!g_rig.ready) build_rig();
    if (!g_rig.ok) return false;
    count = std::min(count, kMaxPalette);
    if (g_his_frame != g_frame) g_his_frame = g_frame, g_his_pals = 0;
    for (int p = 0; p < g_his_pals; p++) {
        int his = 0;
        for (int s = 0; s < count; s++) {
            for (int k = 0; k < g_his_pal_n[p]; k++) {
                const float *a = g_his_pal[p] + k * 16, *b = bones + s * 16;
                if (a[12] == b[12] && a[13] == b[13] && std::memcmp(a, b, 64) == 0) {
                    his++;
                    break;
                }
            }
        }
        if (2 * his >= count) {
            if (count >= kSlots_n) g_his_head = g_his_pal_head[p], g_his_fixed = g_his_pal_old[p] ? g_his_pal_fixed[p] : nullptr;
            return his_mesh(key, g_his_pal_old[p]), true;
        }
    }
    if (count < kSlots_n) {  // (before his body in this frame)
        for (int i = 0; i < g_his_meshes; i++) {
            if (g_his_mesh[i] == key && g_frame - g_his_mesh_frame[i] <= 2 && g_frame >= g_his_mesh_frame[i]) return true;
        }
        return false;
    }
    static Fr G[kJoints_n], G_old[kJoints_n];
    static float fixed[kMaxPalette * 16];
    float sc = 1, sc_old = 1;
    game_frames(bones, G, sc);
    if (!(sc > 0.3f && sc < 3.0f) || !finite(G[g_rig.head].p)) return false;
    // his rig, or the older one of his actors in some cutscenes: whichever fits; near the rest pose both do: what the mesh was before
    const float off = rig_off(G, sc, false);
    bool old_rig = false;
    if (!(off < 0.1f)) {
        fix_palette(bones, fixed, count);
        game_frames(fixed, G_old, sc_old);
        const float off_old = rig_off(G_old, sc_old, true);
        old_rig = off_old < 1 && off_old < off;
        if (!(off < 1) && !old_rig) return false;
    } else {
        for (int i = 0; i < g_his_meshes; i++) old_rig = old_rig || (g_his_mesh[i] == key && g_his_mesh_old[i] && g_frame - g_his_mesh_frame[i] <= 2 && g_frame >= g_his_mesh_frame[i]);
        if (old_rig) fix_palette(bones, fixed, count);
    }
    const int at = g_his_pals < kHisPalettes ? g_his_pals++ : kHisPalettes - 1;
    std::memcpy(g_his_pal[at], bones, static_cast<std::size_t>(count) * 64);
    if (old_rig) std::memcpy(g_his_pal_fixed[at], fixed, static_cast<std::size_t>(count) * 64);
    g_his_pal_n[at] = count, g_his_pal_old[at] = old_rig, g_his_pal_head[at] = G[g_rig.head].p;
    g_his_fixed = old_rig ? g_his_pal_fixed[at] : nullptr;
    g_his_head = G[g_rig.head].p, g_his_head_frame = g_frame;
    his_mesh(key, old_rig);
    return true;
}

bool his_head(float out[3]) {
    if (g_frame - g_his_head_frame > 3 || g_frame < g_his_head_frame) return false;
    out[0] = g_his_head.x, out[1] = g_his_head.y, out[2] = g_his_head.z;
    return true;
}

bool pose(const MeshKey& key, const float* bones, int count, const float*, Reader, void*, float* out) {
    g_lens_pal_n = 0;  // (0.6.9: lens_palette's, for this draw: none until it is known as his)
    if (!g_t.on || count <= 0 || bones == nullptr || out == nullptr) return false;
    if (g_asked_frame != g_frame) {  // 0.6.5: the frame's first skinned draw (TargetsSource)
        g_asked_frame = g_frame;
        g_status.fresh = g_source != nullptr ? g_source() : Fresh::kStale;
        if (!g_t.on) return false;
    }
    if (!g_rig.ready && !build_rig()) {
        LOGW("ik: his skeleton's table does not hold together: his body stays the game's");
    }
    if (!g_rig.ok) {
        g_status.state = kOff;
        return false;
    }
    count = std::min(count, kMaxPalette);
    // ---- his body already posed this frame: the same palette again, or another draw with some of its matrices
    if (g_main) {
        if (count == g_src_count && std::memcmp(bones, g_src, static_cast<size_t>(count) * 64) == 0) {
            std::memcpy(out, g_out, static_cast<size_t>(count) * 64);
            head_for_shadow(out, count);
            std::memcpy(g_lens_pal, g_out_lens, static_cast<size_t>(count) * 64);  // (0.6.9: lens_palette)
            g_lens_pal_n = count;
            mesh_posed(key);  // (1.0.1)
            return true;
        }
        bool any = false;
        std::memcpy(out, bones, static_cast<size_t>(count) * 64);
        for (int s = 0; s < count; s++) {
            const float* b = bones + s * 16;
            for (int k = 0; k < g_map_n; k++) {
                const Changed& c = g_map[k];
                if (c.before[12] == b[12] && c.before[13] == b[13] && std::memcmp(c.before, b, 64) == 0) {
                    std::memcpy(out + s * 16, c.after, 64);
                    any = true;
                    break;
                }
            }
        }
        // 0.6.9 (selfie_live) the lens: a draw with his body's own matrices (changed for the eyes or not: his legs as the
        // game has them are his too) takes each from his lens palette; one with fewer than half of them is none of his
        {
            int his = 0;
            for (int s = 0; s < count; s++) {
                const float* b = bones + s * 16;
                float* l = g_lens_pal + s * 16;
                std::memcpy(l, out + s * 16, 64);
                for (int k = 0; k < g_src_count; k++) {
                    const float* m = g_src + k * 16;
                    if (m[12] == b[12] && m[13] == b[13] && std::memcmp(m, b, 64) == 0) {
                        std::memcpy(l, g_out_lens + k * 16, 64);
                        his++;
                        break;
                    }
                }
            }
            if (his > 0 && 2 * his >= count) g_lens_pal_n = count;
        }
        if (any) head_for_shadow(out, count);
        if (any) mesh_posed(key);  // (1.0.1)
        return any;
    }
    // 0.6.3 the owner's white leaf floating before the eyes: his mask's lens, a small piece on his head joint alone
    // that some frames draw BEFORE his body (this frame's palette not known yet, so the collapse below missed it).
    // Every one of its matrices puts the head joint where his head is: it goes with the head.
    if (g_for_eyes && g_t.hide_head && count <= 8 && on_his_head(bones, count)) {
        // (0.6.9 selfie_live: for the lens, where his head is drawn, the piece goes with it: the frame before's move)
        if (g_move_frame == g_frame - 1 && move_by_head(bones, count, g_lens_pal)) g_lens_pal_n = count;
        for (int s = 0; s < count; s++) {
            float* b = out + s * 16;
            for (int i = 0; i < 12; i++) b[i] = 0;
            put(vec(g_t.head), b + 12);
            b[15] = 1;
        }
        g_status.pieces_hidden++;
        return true;
    }
    // 0.6.8 the same piece in the selfie lens's frame (his head drawn, turned to the player's look) drawn before his body:
    // moved as his head is (head_move, the frame before's). After his body it is his head's own matrices (g_map above).
    if (!g_t.hide_head && count <= 8 && on_his_head(bones, count)) {
        float mr[9], mf[3], mt[3];
        if (!head_move(mr, mf, mt)) return false;
        move_by_head(bones, count, out);  // (0.6.9: the same maths, shared with the lens's)
        std::memcpy(g_lens_pal, out, static_cast<size_t>(count) * 64);
        g_lens_pal_n = count;
        return true;
    }
    if (count < kSlots_n) return false;
    // ---- is it his?
    static Fr G[kJoints_n];
    float sc = 1, head_off = 1e30f;
    const char* why = "";
    game_frames(bones, G, sc);
    g_look_draws++;
    if (!his_palette(G, sc, head_off, why, key)) {
        if (g_miss_why < 0 || (std::isfinite(head_off) && head_off < g_miss_off)) {  // (1.0.1: the nearest's why)
            g_miss_why = g_why;
            g_miss_off = std::isfinite(head_off) ? head_off : 1e30f;
        }
        if (std::isfinite(head_off) && head_off < g_look_best_head) {
            g_look_best_head = head_off;
            g_look_why = why;
        }
        return false;
    }
    if (g_status.state != kFollowing) {
        LOGI("ik: his palette found (%d bones, drawn at scale %.3f, its head slot %.1f units from his head node): his "
             "whole body follows from the skeleton's table",
             count, sc, head_off);
        g_status.state = kFollowing;
    }
    check_palette(bones);
    {  // 0.6.10 (arms_always): his head slot and its speed, for a fast move's next frames (his_palette)
        const V hp = G[g_rig.head].p;
        const long gap = g_frame - g_seen_frame;
        g_seen_vel = gap >= 1 && gap <= 3 ? (hp - g_seen_head) * (1.0f / static_cast<float>(gap)) : V{};
        if (!finite(g_seen_vel) || len(g_seen_vel) > 3.0f * scale()) g_seen_vel = V{};  // (over 200 m/s: no speed)
        g_seen_head = hp;
        g_seen_frame = g_frame;
        if (g_by_speed) g_status.fast_known++;
        if (g_by_mesh) g_status.mesh_known++;  // (1.0.1)
    }
    if (g_status.fresh != Fresh::kSeen) targets_along(G[g_rig.head].p);
    pose_main(bones, count, G, sc, out);
    g_main = true;
    g_src_count = count;
    std::memcpy(g_src, bones, static_cast<size_t>(count) * 64);
    std::memcpy(g_out, out, static_cast<size_t>(count) * 64);
    std::memcpy(g_lens_pal, g_out_lens, static_cast<size_t>(count) * 64);  // (0.6.9: lens_palette)
    g_lens_pal_n = count;
    // (g_map below is built from the eyes' palette: the shadow's head is put back after, on this draw only)
    struct HeadBack {
        float* out;
        int count;
        ~HeadBack() { head_for_shadow(out, count); }
    } head_back{out, count};
    g_map_n = 0;
    for (int s = 0; s < count && g_map_n < kMaxPalette; s++) {
        if (std::memcmp(bones + s * 16, out + s * 16, 64) == 0) continue;
        bool dup = false;
        for (int k = 0; k < g_map_n && !dup; k++) dup = std::memcmp(g_map[k].before, bones + s * 16, 64) == 0;
        if (dup) continue;
        std::memcpy(g_map[g_map_n].before, bones + s * 16, 64);
        std::memcpy(g_map[g_map_n].after, out + s * 16, 64);
        g_map_n++;
    }
    mesh_posed(key);  // (1.0.1)
    return true;
}

int body_limbs(float a[][3], float b[][3], float radius[], int max) {
    if (g_limb_frame != g_frame || !g_main) return 0;
    const int n = std::min(g_limb_n, max);
    for (int i = 0; i < n; i++) {
        std::memcpy(a[i], g_limb_a[i], 12);
        std::memcpy(b[i], g_limb_b[i], 12);
        radius[i] = g_limb_r[i];
    }
    return n;
}

bool body_core(float neck[3]) {
    // corr_from_camera also runs before this frame's palette. Match head_drawn's age guard.
    float off[3];
    if (!g_closed || !finite(g_core) || !head_drawn(off)) return false;
    put(g_core, neck);
    return true;
}

int warp_limbs(float a[][3], float b[][3], float radius[], int max) {
    if (g_limb_frame != g_frame || !g_main) return 0;
    const int n = std::min(g_wlimb_n, max);
    for (int i = 0; i < n; i++) {
        std::memcpy(a[i], g_wlimb_a[i], 12);
        std::memcpy(b[i], g_wlimb_b[i], 12);
        // Stable indices across live changes. warp_motion skips zero radii.
        const int choice = g_t.hide_head ? g_t.parts : 0;
        const bool leg = (i >= 6 && i <= 9) || i == 11 || i == 12;
        const bool shown = i < 2   ? parts_show_upper_arms(choice)
                           : i < 6 ? parts_show_hands(choice)
                           : leg   ? parts_show_legs(choice)
                                   : parts_show_trunk(choice);
        radius[i] = shown ? g_wlimb_r[i] : 0.0f;
    }
    return n;
}

bool head_away() { return g_t.on && g_t.hide_head; }
bool head_drawn(float off[3]) {
    if (!g_t.on || !g_t.hide_head || g_head_drawn_frame < 0 || g_frame - g_head_drawn_frame > 2 ||
        g_frame < g_head_drawn_frame) {
        return false;
    }
    std::memcpy(off, g_head_drawn_off, 12);
    return true;
}

}  // namespace tvr::glx::skin
