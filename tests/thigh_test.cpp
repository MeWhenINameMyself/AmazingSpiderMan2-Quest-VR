// SPDX-License-Identifier: GPL-3.0-or-later
// Item 78: the thigh each character with a pistol has in characters.txt, against his own model: thigh_test <assets/roster>. It says the
// line to write when it does not fit. tools/test_pistol_glue.py runs it.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "gl/roster.h"
#include "vr/characters.h"
#include "vr/pistol_model.h"
using namespace tvr;
struct P { float x, y, z; };
static P sub(P a, P b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static float dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static std::vector<std::uint8_t> file(const std::string& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), {});
}
// The near triangles cut by planes across the thigh where the holster hangs. The skeleton at rest: z up, he faces -y, cm.
static bool measure(const std::vector<std::uint8_t>& d, float out[8]) {
    glx::roster::Model m;
    if (!glx::roster::read_model(d.data(), d.size(), m)) return false;
    std::vector<std::uint16_t> ix(m.corners);
    std::memcpy(ix.data(), d.data() + m.corners_at, ix.size() * 2);
    const auto at = [&](std::uint32_t i) { P p; std::memcpy(&p, d.data() + m.points_at + i * glx::roster::kPointBytes, 12); return p; };
    std::fill(out, out + 8, 0.0f);
    for (const float side : {1.0f, -1.0f}) {
        const P hip{9.42f * side, 3.68f, 94.31f}, knee{23.94f * side, 5.10f, 54.61f}, up = sub(hip, knee);
        const float l = std::sqrt(dot(up, up));
        const P z{up.x / l, up.y / l, up.z / l};
        P x{side - z.x * side * z.x, -z.y * side * z.x, -z.z * side * z.x};
        const float n = std::sqrt(dot(x, x));
        x = {x.x / n, x.y / n, x.z / n};
        P y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
        if (y.y > 0) y = {-y.x, -y.y, -y.z};
        for (const float h : {-6.0f, -3.0f, 0.0f, 3.0f, 6.0f}) {
            const P c{hip.x - up.x * 0.46f + z.x * h, hip.y - up.y * 0.46f + z.y * h, hip.z - up.z * 0.46f + z.z * h};
            for (const auto& p : m.parts) for (std::uint32_t t = 0; t + 2 < p.corners[0]; t += 3) {
                P v[3];
                float g[3];
                for (int i = 0; i < 3; i++) v[i] = sub(at(ix[p.first[0] + t + i]), c), g[i] = dot(v[i], z);
                for (int i = 0; i < 3; i++) {
                    const int j = (i + 1) % 3;
                    if ((g[i] < 0) == (g[j] < 0)) continue;
                    const float k = g[i] / (g[i] - g[j]);
                    const P q{v[i].x + (v[j].x - v[i].x) * k, v[i].y + (v[j].y - v[i].y) * k, v[i].z + (v[j].z - v[i].z) * k};
                    const float a = dot(q, x), b = dot(q, y), r = std::sqrt(a * a + b * b);
                    if (r > 25 || (q.x + c.x) * side < 0.5f) continue;  // (the other leg, a hand)
                    const int o = static_cast<int>(std::floor((std::atan2(b, a) * 57.29578f + 382.5f) / 45)) % 8;
                    out[o] = std::max(out[o], r);
                }
            }
        }
    }
    return true;
}
int main(int argc, char** a) {
    const std::string dir = argc > 1 ? a[1] : "assets/roster";
    const auto text = file(dir + "/characters.txt");
    const chars::Table t = chars::read_table(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()));
    int bad = static_cast<int>(t.faults.size()), seen = 0;
    for (const std::string& f : t.faults) std::printf("FAIL %s\n", f.c_str());
    for (const chars::Character& c : t.rows) {
        if (c.weapon != "pistol") continue;
        float is[8];
        if (!measure(file(dir + "/" + c.model + ".bin"), is)) { std::printf("FAIL %s: his model is not read\n", c.key.c_str()); bad++; continue; }
        seen++;
        bool fits = true;
        for (int i = 0; i < 8; i++) fits = fits && c.thigh[i] >= is[i] - 0.4f && c.thigh[i] <= is[i] + 2.5f;
        const float reach = pistol_model::Legging(c.thigh).reach() - pistol_model::kPlateIn;
        std::printf("%s %s: thigh =", fits ? "ok  " : "FAIL", c.key.c_str());
        for (const float v : is) std::printf(" %.1f", v);
        std::printf(" (the plate %.1f cm from the bone, straps of %d corners)\n", reach * 100, static_cast<int>(pistol_model::straps(pistol_model::Legging(c.thigh)).idx.size()));
        bad += !fits;
    }
    std::printf("thigh_test: %d with a pistol, %d faults\n", seen, bad);
    return bad != 0 || seen == 0;
}
