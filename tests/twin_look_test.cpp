// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59 B): gl/twin_look.h. Where an eye stands off the camera, read from its matrix (against the headset's own
// places through vr/eye_frustum.h), and every shader of the game's as its twin with smooth cuts and each eye's reflections,
// each of its cut-out switches on, written out for the reference compiler (tools/test_twin_look.py).
// Usage: twin_look_test <effects dir> <out dir>    (no arguments: its own cases only)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "gl/mv_twin.h"
#include "gl/twin_look.h"
#include "vr/eye_frustum.h"

using namespace tvr;
using namespace tvr::glx;
int bad = 0, cases = 0;
void check(bool ok, const char* what, const std::string& got = "") {
    cases++;
    if (!ok && ++bad < 20) std::printf("FAIL: %s\n%s\n", what, got.c_str());
}
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

Mat4 view_of(float yaw, float pitch, const float at[3]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float r[3][3] = {{cy, 0, -sy}, {sy * sp, cp, cy * sp}, {sy * cp, -sp, cy * cp}};
    Mat4 v = Mat4::identity();
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) v.at(i, k) = r[i][k];
        v.at(i, 3) = -(r[i][0] * at[0] + r[i][1] * at[1] + r[i][2] * at[2]);
    }
    return v;
}

void places() {
    double worst = 0;
    for (int n = 0; n < 200; n++) {
        const float cam[3] = {100.0f * std::sin(n * 1.7f), 30.0f + n, -80.0f * std::cos(n * 0.9f)};
        const Mat4 view = view_of(n * 0.37f, std::sin(n * 0.61f), cam);
        const float x = 0.9f + 0.002f * n, y = 1.1f, near = 0.1f, far = 4000.0f;
        Mat4 proj{};
        proj.at(0, 0) = x, proj.at(1, 1) = y;
        proj.at(0, 2) = 0.02f * (n % 5);
        proj.at(2, 2) = -(far + near) / (far - near), proj.at(2, 3) = -2 * far * near / (far - near), proj.at(3, 2) = -1;
        const float t[3] = {(n % 2 ? 0.32f : -0.32f), 0.05f * std::sin(n * 2.0f), 0.04f * std::cos(n * 3.0f)};
        Mat4 move = Mat4::identity();
        for (int i = 0; i < 3; i++) move.at(i, 3) = -t[i];  // (the eye at t in the camera's view space)
        Mat4 eye_proj = proj;
        eye_proj.at(0, 0) *= 0.8f, eye_proj.at(0, 2) = n % 2 ? 0.21f : -0.21f, eye_proj.at(1, 2) = 0.1f;  // (its own frustum)
        float off[3];
        const bool ok = eye_place(eye_proj * move, view, 1.0f, off);
        // the truth: the eye's view (move * view) stands where its own inverse says
        const Mat4 ev = move * view;
        for (int i = 0; i < 3; i++) {
            double eye = 0;
            for (int k = 0; k < 3; k++) eye -= static_cast<double>(ev.at(k, i)) * ev.at(k, 3);
            worst = std::max(worst, std::fabs(eye - cam[i] - off[i]));
        }
        if (!ok) worst = 1e9;
    }
    check(worst < 2e-3, "each eye's place off the camera, 200 cameras", std::to_string(worst));
    float off[3] = {1, 1, 1};
    check(!eye_place(Mat4{}, Mat4::identity(), 1.0f, off) && off[0] == 0, "no eye in an empty matrix: the game's own middle");
    Mat4 proj{};  // (an eye 2 units off, where 1 is the most an eye can be: no eye's matrix)
    proj.at(0, 0) = proj.at(1, 1) = 1, proj.at(2, 2) = -1, proj.at(2, 3) = -0.2f, proj.at(3, 2) = -1;
    Mat4 move = Mat4::identity();
    move.at(0, 3) = -2;
    const bool near_it = eye_place(proj * move, Mat4::identity(), 3.0f, off) && std::fabs(off[0] - 2) < 1e-4f;
    check(near_it && !eye_place(proj * move, Mat4::identity(), 1.0f, off) && off[0] == 0, "an eye too far off: the game's own middle");
}

std::string read_shader(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string raw = ss.str();
    const auto printable = [](const std::string& s) {
        size_t k = 0, m = std::min<size_t>(64, s.size());
        for (size_t i = 0; i < m; i++) {
            const unsigned char b = static_cast<unsigned char>(s[i]);
            k += (b >= 32 && b < 127) || b == 9 || b == 10 || b == 13;
        }
        return m == 0 || k >= m * 0.9;
    };
    if (!printable(raw)) for (char& c : raw) c = static_cast<char>(c ^ 0xAB);
    for (char& c : raw) if (static_cast<unsigned char>(c) >= 128) c = ' ';
    return raw;
}

int main(int argc, char** argv) {
    places();
    const std::string fs = "varying vec2 v; uniform sampler2D t;\nvoid main() { vec4 diff = texture2D(t, v);\n"
                           "#ifdef USE_ALPHATEST\n\tif (diff.a < 0.5) discard;\n#endif\n gl_FragColor = diff; }\n";
    const std::string s = smooth_cut_twin(multiview_twin(fs, false).text);
    // (the review, session 88) what is left of a text with the game's switches off: no word of the mask, no discard, not even in
    // a function nothing calls (GLSL ES: a mask assigned anywhere and not by a dot is undefined for it: the whole city)
    const auto switched_off = [](std::string t) {
        for (size_t at = t.find("#ifdef USE_ALPHA"); at != std::string::npos; at = t.find("#ifdef USE_ALPHA")) {
            const size_t end = t.find("#endif", at);
            if (end == std::string::npos) return std::string("no #endif");
            t.erase(at, end + 6 - at);
        }
        return t;
    };
    check(s.rfind("#version 300 es\n#extension GL_OES_sample_variables : require\n", 0) == 0 && has(s, "if (vr_cut_edge(diff.a)) discard;") &&
              has(s, "gl_SampleMask") && !has(switched_off(s), "gl_SampleMask") && !has(switched_off(s), "discard"),
          "a cut-out by samples, no mask written where its switch is off", s);
    check(!twin_pack_depth(s).empty(), "it still carries its depth as a second colour", s);
    check(!has(twin_pack_depth(s), "vr_zpack.a"), "a cut-out's digits are written as they are", s);
    check(smooth_cut_twin(s).empty(), "not twice");
    // (the fade stands in an if: GLSL ES has no mask for a dot that never comes there, unless main begins with a whole one)
    const std::string fade = smooth_cut_twin(multiview_twin("void main() { highp float vr_show = 1.0; if (vr_show < 1.0) {\n"
        "            if (vr_show < (vr_o + 0.5) / 16.0) discard;\n } gl_FragColor = vec4(1.0); }\n", false).text);
    const size_t main_at = fade.rfind("void main()"), whole = fade.find("gl_SampleMask[0] = -1;", main_at == std::string::npos ? 0 : main_at);
    check(!fade.empty() && whole != std::string::npos && whole < fade.find("vr_show", main_at), "the fade's mask begins whole in every dot", fade);
    check(smooth_cut_twin(multiview_twin("void main() { gl_FragColor = vec4(1.0); }\n", false).text).empty(),
          "a shader that cuts nothing is left as it is (the chip's early depth test kept)");
    std::printf("twin_look_test: its own cases: %d of %d hold\n", cases - bad, cases);
    if (argc >= 3) {
        const std::filesystem::path in = argv[1], out = argv[2];
        std::filesystem::create_directories(out);
        int cut = 0, eyes = 0;
        for (const auto& e : std::filesystem::directory_iterator(in)) {
            if (e.path().extension() != ".glsl") continue;
            const std::string stem = e.path().stem().string(), src = read_shader(e.path());
            const bool frag = std::regex_search(stem, std::regex("_fp$")), vert = std::regex_search(stem, std::regex("_vp$"));
            const auto put = [&](const std::string& name, const std::string& text) {
                std::ofstream f(out / name, std::ios::binary);
                f << text;
            };
            if (frag) {
                for (const char* sw : {"", "#define USE_ALPHATEST\n#define USE_ALPHA_TEST\n"}) {
                    const std::string plain = multiview_twin(sw + src, false).text, t = smooth_cut_twin(plain);
                    if (t.empty()) continue;
                    const std::string k = *sw ? ".on" : ".as";
                    // (the reference compiler knows gl_SampleMask from GLSL ES 3.10 on, though the extension is written for
                    // 3.00 and ANGLE takes it there, tests/gl_stereo_test.cpp: checked as 3.10)
                    const auto v310 = [](std::string x) { return x.replace(0, 15, "#version 310 es"); };
                    put(stem + k + ".base.frag", v310(plain));
                    put(stem + k + ".cut.frag", v310(t));
                    put(stem + k + ".cutz.frag", v310(twin_pack_depth(t)));
                    cut++;
                }
            } else if (vert) {
                const std::string inj = std::regex_replace(src, std::regex(R"(\bvoid(\s+)main(\s*)\()"), "void$1vr_main_$2(") +
                                        "\nuniform highp mat4 vr_eye_corr;\nvoid main()\n{\n    vr_main_();\n"
                                        "    gl_Position = vr_eye_corr * gl_Position;\n}\n";
                const std::string plain = multiview_twin(inj, true).text, t = eye_place_twin(plain);
                if (t.empty()) continue;
                put(stem + ".as.base.vert", plain);
                put(stem + ".as.eye.vert", t);
                eyes++;
            }
        }
        std::printf("twin_look_test: %d fragment twins with smooth cuts, %d vertex twins with each eye's own place written\n", cut, eyes);
        if (cut < 6 || eyes < 3) bad++;
    }
    return bad != 0;
}
