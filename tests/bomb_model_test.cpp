// 1.0.1 (item 80): vr/bomb_model.h: the pumpkin's size, its faces' sides, its face alight; the jets' flame. BOMB_DUMP=file: triangles for a picture.
#include <cstdio>
#include <cstdlib>

#include "vr/bomb_model.h"
using namespace tvr;
int g_n = 0, g_bad = 0, g_turned = 0;
#define CHECK(c, ...) (g_n++, (c) ? 0 : (g_bad++, std::printf("FAIL "), std::printf(__VA_ARGS__), std::printf("\n")))
static void look(const PropMesh& m, const char* what, FILE* f, float& most, int& out, int& in) {
    std::vector<PropVertex> v;
    for (const auto i : m.idx) v.push_back(m.v[i]);
    const int n = static_cast<int>(v.size());
    most = 0, out = in = 0;
    if (f != nullptr) std::fprintf(f, "%s %d\n", what, n / 3);
    for (int i = 0; i + 2 < n; i += 3) {
        float c[3] = {}, e[2][3], x[3];
        for (int k = 0; k < 3; k++) {
            for (int j = 0; j < 3; j++) c[k] += v[static_cast<size_t>(i + j)].pos[k] / 3, most = std::max(most, std::fabs(v[static_cast<size_t>(i + j)].pos[k]));
            e[0][k] = v[static_cast<size_t>(i + 1)].pos[k] - v[static_cast<size_t>(i)].pos[k], e[1][k] = v[static_cast<size_t>(i + 2)].pos[k] - v[static_cast<size_t>(i)].pos[k];
        }
        x[0] = e[0][1] * e[1][2] - e[0][2] * e[1][1], x[1] = e[0][2] * e[1][0] - e[0][0] * e[1][2], x[2] = e[0][0] * e[1][1] - e[0][1] * e[1][0];
        const auto& w = v[static_cast<size_t>(i)].nrm;  // (the side the light falls on is the side that is drawn)
        g_turned += x[0] * w[0] + x[1] * w[1] + x[2] * w[2] > 0 ? 0 : 1;
        (x[0] * c[0] + x[1] * c[1] + x[2] * c[2] > 0 ? out : in)++;
        if (f != nullptr) {
            for (int j = 0; j < 3; j++) {
                const auto& p = v[static_cast<size_t>(i + j)];
                std::fprintf(f, "%g %g %g %g %g %g %g ", p.pos[0], p.pos[1], p.pos[2], p.rgb[0], p.rgb[1], p.rgb[2], p.glow);
            }
            std::fprintf(f, "\n");
        }
    }
}
int main() {
    const char* to = std::getenv("BOMB_DUMP");
    FILE* f = to != nullptr ? std::fopen(to, "w") : nullptr;
    float most;
    int out, in;
    look(bomb_model::pumpkin(), "pumpkin", f, most, out, in);
    CHECK(most > 0.07f && most < 0.10f, "it fits a hand: %.3f m", static_cast<double>(most));
    CHECK(in < 60 && out > 1800, "its faces look out: %d, in %d (the stalk's bend, the dip round it)", out, in);
    CHECK(g_turned == 0, "%d faces whose light and side disagree", g_turned);
    look(bomb_model::jet(), "jet", f, most, out, in);
    CHECK(most == 1.0f || (most > 1.0f && most < 1.2f), "a flame 1 long: %.2f", static_cast<double>(most));
    for (int i = 1; i < 9; i += 2) CHECK(bomb_model::kJets[i].x == -bomb_model::kJets[i + 1].x && bomb_model::kJets[i].y == bomb_model::kJets[i + 1].y, "the jets are alike on both sides (%d)", i);
    if (f != nullptr) std::fclose(f);
    std::printf("bomb_model_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
