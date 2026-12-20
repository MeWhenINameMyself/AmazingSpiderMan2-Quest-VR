// SPDX-License-Identifier: GPL-3.0-or-later
// xr/stage.h (0.6.9, the owner's items G and K: the menus, loading and the game's intro/title/main menu on a curved
// screen in a calm lit place, never black) on the PC: the backdrop's cube faces (never black, continuous across the faces'
// seams, the sky above the floor), the curved screen's pointer (curved_hit is the exact inverse of curved_point, its
// middle the flat screen's middle) and the snapshot's fading edges. Built by tools/test_stage.py.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "xr/stage.h"

using namespace quest;

namespace {

int g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}

bool near(Vec3 a, Vec3 b, float e) { return length(a - b) < e; }

float lum(const std::uint8_t* p) { return (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) / 255.0f; }

}  // namespace

int main() {
    // ---- the cube's directions: each face's middle on its axis, and the faces meet edge to edge
    check(near(cube_dir(0, 0.5f, 0.5f), Vec3{1, 0, 0}, 1e-5f) && near(cube_dir(1, 0.5f, 0.5f), Vec3{-1, 0, 0}, 1e-5f) &&
              near(cube_dir(2, 0.5f, 0.5f), Vec3{0, 1, 0}, 1e-5f) && near(cube_dir(3, 0.5f, 0.5f), Vec3{0, -1, 0}, 1e-5f) &&
              near(cube_dir(4, 0.5f, 0.5f), Vec3{0, 0, 1}, 1e-5f) && near(cube_dir(5, 0.5f, 0.5f), Vec3{0, 0, -1}, 1e-5f),
          "cube_dir: each face's middle looks along its axis (+X -X +Y -Y +Z -Z)");
    bool seams = true;
    for (float t = 0.05f; t < 1.0f; t += 0.1f) {
        seams = seams && near(cube_dir(4, 1, t), cube_dir(0, 0, t), 1e-5f);  // +Z's right edge = +X's left edge
        seams = seams && near(cube_dir(0, 1, t), cube_dir(5, 0, t), 1e-5f);  // +X | -Z
        seams = seams && near(cube_dir(5, 1, t), cube_dir(1, 0, t), 1e-5f);  // -Z | -X
        seams = seams && near(cube_dir(1, 1, t), cube_dir(4, 0, t), 1e-5f);  // -X | +Z
        seams = seams && near(cube_dir(2, t, 1), cube_dir(4, t, 0), 1e-5f);  // +Y's bottom = +Z's top
        seams = seams && near(cube_dir(3, t, 0), cube_dir(4, t, 1), 1e-5f);  // -Y's top = +Z's bottom
    }
    check(seams, "cube_dir: the six faces meet edge to edge (the OpenGL cube map's convention)");
    check(cube_dir(2, 0.3f, 0.7f).y > 0.5f && cube_dir(3, 0.3f, 0.7f).y < -0.5f && cube_dir(4, 0.5f, 0.0f).y > 0.6f,
          "cube_dir: +Y is up, -Y down, the side faces' first rows the upper ones");

    // ---- the backdrop's six faces
    const int n = kBackdropFace;
    std::vector<std::uint8_t> faces[6];
    const auto t0 = std::chrono::steady_clock::now();
    for (int f = 0; f < 6; f++) {
        faces[f].resize(static_cast<size_t>(n) * n * 4);
        backdrop_face(f, n, faces[f].data());
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("      the six %d x %d faces made in %.0f ms on this PC (once a run, as the headset starts)\n", n, n, ms);
    float least = 1, most = 0;
    double sum = 0;
    bool opaque = true;
    for (int f = 0; f < 6; f++) {
        for (size_t i = 0; i < faces[f].size(); i += 4) {
            const float l = lum(&faces[f][i]);
            least = std::min(least, l);
            most = std::max(most, l);
            sum += l;
            opaque = opaque && faces[f][i + 3] == 255;
        }
    }
    const double mean = sum / (6.0 * n * n);
    std::printf("      luminance: least %.3f, mean %.3f, most %.3f\n", least, mean, most);
    check(least > 0.025f, "the backdrop is never black: every texel of every face has light (the owner: never black)");
    check(opaque, "the backdrop is opaque (nothing of the black behind it shows through)");
    check(mean > 0.05 && mean < 0.30, "the backdrop is calm: dim enough that the screen stands out, bright enough to be a place");
    // the floor darker than the horizon, the zenith darker than the horizon's glow
    const auto at = [&](int f, float s, float t) { return lum(&faces[f][(static_cast<size_t>(t * (n - 1)) * n + static_cast<size_t>(s * (n - 1))) * 4]); };
    const float zenith = at(2, 0.5f, 0.5f), nadir = at(3, 0.5f, 0.5f);
    float glow = 0;
    for (int f : {0, 1, 4, 5}) glow = std::max(glow, at(f, 0.37f, 0.47f));  // just above the horizon, between towers
    std::printf("      zenith %.3f, glow above the horizon %.3f, floor below %.3f\n", zenith, glow, nadir);
    check(glow > zenith && glow > nadir, "a city's glow lights the horizon, brighter than the sky above and the floor below");
    // continuous across the seams (texels either side of each vertical seam, away from the skyline band)
    int jumps = 0, compared = 0;
    const int pairs[4][2] = {{4, 0}, {0, 5}, {5, 1}, {1, 4}};
    for (const auto& p : pairs) {
        for (int y = 0; y < n; y += 3) {
            const float ty = (y + 0.5f) / n;
            if (std::fabs(cube_dir(p[0], 1, ty).y) < 0.12f) continue;  // (the skyline's own edges)
            const std::uint8_t* a = &faces[p[0]][(static_cast<size_t>(y) * n + (n - 1)) * 4];
            const std::uint8_t* b = &faces[p[1]][(static_cast<size_t>(y) * n + 0) * 4];
            compared++;
            if (std::fabs(lum(a) - lum(b)) > 0.03f) jumps++;  // (a star on one side may differ)
        }
    }
    check(compared > 100 && jumps * 50 < compared, "no seam: the faces' colours carry on across their edges");

    // ---- the curved screen: the pointer meets the picture where it is drawn
    const Pose head{{0.1f, 1.6f, 0.2f}, yaw_quat(0.4f)};
    const Pose flat{head.position + rotate(head.orientation, Vec3{0, -0.05f, -2.4f}), head.orientation};
    const CurvedScreen c = curved_screen(flat, 2.8f, 1.575f, 2.4f);
    check(c.on && std::fabs(c.width - 2.8f) < 1e-4f && std::fabs(c.angle - 2.8f / 2.4f) < 1e-5f,
          "the curved screen's arc is as long as the flat screen was wide (2.8 m at 2.4 m: 67 degrees)");
    check(near(curved_point(c, 0.5f, 0.5f), flat.position, 1e-4f), "its middle is the flat screen's middle");
    float worst = 0;
    bool all = true;
    for (float u = 0.0005f; u <= 1.0f; u += 0.0499f) {
        for (float v = 0.0005f; v <= 1.0f; v += 0.0499f) {
            const Vec3 p = curved_point(c, u, v);
            for (const Vec3 eye : {head.position, head.position + Vec3{0.3f, -0.2f, 0.25f}}) {
                const CurvedHit h = curved_hit(c, eye, (p - eye) * (1.0f / length(p - eye)));
                all = all && h.plane && h.hit;
                worst = std::max(worst, std::max(std::fabs(h.u - u), std::fabs(h.v - v)));
            }
        }
    }
    std::printf("      the pointer's u, v against the picture's: at most %.6f off\n", worst);
    check(all && worst < 2e-4f, "curved_hit is the inverse of curved_point: a ray at any spot of the picture touches it there");
    {
        const Vec3 dir = rotate(head.orientation, Vec3{0, 0, -1});
        const CurvedHit mid = curved_hit(c, head.position, dir);
        check(mid.hit && std::fabs(mid.u - 0.5f) < 1e-4f && mid.v < 0.5f && mid.v > 0.46f,
              "straight ahead from the eyes is the picture's middle (a little above: it hangs 5 cm low)");
        const CurvedHit back = curved_hit(c, head.position, dir * -1.0f);
        check(!back.hit, "pointing behind never touches the screen");
        const CurvedHit side = curved_hit(c, head.position, rotate(head.orientation, Vec3{1, 0, 0}));
        check(side.plane && !side.hit && side.u > 1.0f, "pointing right past its edge: off the picture (u past 1), no touch");
        check(mid.inward.x * dir.x + mid.inward.y * dir.y + mid.inward.z * dir.z < -0.99f, "the surface faces the eyes where the middle ray meets it");
    }
    check(!curved_screen(flat, 2.8f, 1.5f, 0.0f).on, "a radius of nothing gives no curve (the flat quad, 0.6.8's way)");

    // ---- the snapshot's edges
    check(snapshot_fade(0.5f, 0.5f) > 0.999f && snapshot_fade(0.0f, 0.5f) < 1e-6f && snapshot_fade(0.5f, 1.0f) < 1e-6f &&
              snapshot_fade(0.06f, 0.5f) > 0.3f && snapshot_fade(0.06f, 0.5f) < 0.7f,
          "the pause snapshot is whole inside and fades to nothing over its outer 12% (no black edge)");
    bool mono = true;
    for (float u = 0.0f; u < 0.5f; u += 0.01f) mono = mono && snapshot_fade(u + 0.01f, 0.5f) >= snapshot_fade(u, 0.5f);
    check(mono, "the fade grows smoothly toward the middle");

    std::printf("%s: %d failed\n", g_fail == 0 ? "ALL PASS" : "FAILURES", g_fail);
    return g_fail == 0 ? 0 : 1;
}
