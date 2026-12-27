// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 72, gl/day_look.h): an hour's light in the game's own materials, gl/gl_layer.cpp on a real GLES 3 driver (ANGLE) with
// tests/gl_stereo_test.cpp's fake game round it:
//  1. "frames": a game whose materials have the game's tones and set them seldom (once, or in the middle of a frame): each eye's
//     picture is the one a plain driver draws that was told the hour's tones itself, in two passes and with both eyes at once;
//     off, and off again after an hour was on: the picture drawn from the game's own values;
//  2. "values": random writes with the hour going on, over and off between them: what the driver holds is the game's value mapped,
//     and the game's own to the bit when it is off; every other uniform untouched; which tone most materials have.
// Run by tools/test_city_time.py.
#include <GLES3/gl32.h>

#include <random>
#define main gl_stereo_main
#include "gl_stereo_test.cpp"
#undef main

namespace tvr::glx {
namespace {
int g_failed = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) g_failed++;
}
const char* const kTones[4] = {"global_ToneGain_Near", "global_ToneOffset_Near", "global_ToneGain_Far", "global_ToneOffset_Far"};

// the hour and how much of it, frame by frame
struct At { float hour, part; };
constexpr At kFrames[] = {{18, 0}, {12.5f, 0.5f}, {23, 1}, {23, 1}, {19.5f, 1}, {19.5f, 0}, {19.5f, 0}, {8, 1}, {8, 1}};

struct DayCase : Case {
    Prog mat, sky;
    GLint tone[4], light = -1, up[2];
    float raw[4][3];
    DayCase() { frames = static_cast<int>(std::size(kFrames)); }
    static std::string fs() {
        return Game::head() + "uniform sampler2D Tex; uniform vec4 Tint; uniform vec3 global_ToneGain_Near, global_ToneOffset_Near, global_ToneGain_Far, "
               "global_ToneOffset_Far; uniform vec4 LightColor;\nvoid main() { float d = v_uv.x * 0.5; vec3 c = (texture2D(Tex, v_uv) * v_col * Tint).rgb * LightColor.rgb;\n"
               "  gl_FragColor = vec4(clamp(c * mix(global_ToneGain_Near, global_ToneGain_Far, d) + mix(global_ToneOffset_Near, global_ToneOffset_Far, d), 0.0, 1.0), 1.0); }\n";
    }
    static std::string sky_fs() {
        return Game::head() + "uniform sampler2D Tex; uniform vec4 Tint; uniform vec3 SkyToneGain0, SkyToneOffset0;\nvoid main() { gl_FragColor = "
               "vec4(clamp((texture2D(Tex, v_uv) * v_col * Tint).rgb * SkyToneGain0 + SkyToneOffset0, 0.0, 1.0), 1.0); }\n";
    }
    // As the game gives it (to the layer), or as it must arrive (to the plain driver).
    void give(Game& g, GLint loc, int kind, const float* v, bool as_vector) {
        float m[4] = {v[0], v[1], v[2], 1};
        const At a = kFrames[g.frame];
        if (!g.layer) day::map(day::at_hour(a.hour), a.part, kind, v, m);
        if (kind == day::kSunLight) as_vector ? g.gl.glUniform4fv(loc, 1, m) : g.gl.glUniform4f(loc, m[0], m[1], m[2], 1);
        else if (!g.layer) ::glUniform3fv(loc, 1, m);
        else as_vector ? h_glUniform3fv(loc, 1, m) : h_glUniform3f(loc, m[0], m[1], m[2]);  // (the layer's own, as the game's calls reach it)
    }
    void init(Game& g) override {
        mat = g.program(Game::scene_vs(), fs());
        sky = g.program(Game::scene_vs(), sky_fs());
        for (int i = 0; i < 4; i++) tone[i] = g.gl.glGetUniformLocation(mat.name, kTones[i]);
        light = g.gl.glGetUniformLocation(mat.name, "LightColor");
        up[0] = g.gl.glGetUniformLocation(sky.name, "SkyToneGain0"), up[1] = g.gl.glGetUniformLocation(sky.name, "SkyToneOffset0");
        for (int k = 0; k < 4; k++) std::copy(day::kOwn.c[k], day::kOwn.c[k] + 3, raw[k]);
        g.start_values(sky);
        g.start_values(mat);
    }
    void before(Game& g, Mat4*) override { set_day(day::at_hour(kFrames[g.frame].hour), kFrames[g.frame].part); }
    void frame(Game& g) override {
        static constexpr float kWhite[3] = {1, 1, 1}, kNone[3] = {0, 0, 0}, kSun[3] = {0.9f, 1.0f, 0.8f};
        g.begin_scene();
        // (the game tells a program its tones once; the plain driver has to be told each frame's)
        g.use(sky);
        if (!g.layer || g.frame == 0) give(g, up[0], day::kSkyGain, kWhite, false), give(g, up[1], day::kSkyOffset, kNone, true);
        g.camera_matrix(sky);
        g.draw_batch(cells(0, 12, 7));
        g.use(mat);
        if (!g.layer || g.frame == 0) {
            for (int k = 0; k < 4; k++) give(g, tone[k], k, raw[k], k % 2 != 0);
            give(g, light, day::kSunLight, kSun, true);
        }
        g.camera_matrix(mat);
        g.draw_batch(cells(12, 12, 10));
        if (g.frame == 3 || g.frame == 6) {  // a mission's own tone, between two draws
            raw[0][0] = g.frame == 3 ? 0.7f : 0.98f, raw[0][1] = 0.8f;
            give(g, tone[0], day::kNearGain, raw[0], g.frame == 3);
        }
        g.draw_batch(cells(24, 12, 4));
        g.end_scene();
    }
};

int day_frames() {
    if (!open_display(false)) return 2;
    {
        Run run;
        if (!run.open()) return 2;
        install(LoadedLib{});
    }
    const Entry e{"day", nullptr, false, nullptr, kAllowed};
    g_mv_on = false;
    check(run_case(e, "day_two_passes", [] { return std::unique_ptr<Case>(std::make_unique<DayCase>()); }), "each eye's own pass: the hour's pictures");
    std::string text;
    const MvCheck m{"day_both_eyes_at_once", [] { return std::unique_ptr<Case>(std::make_unique<DayCase>()); }, "", 0, false, "s11111111", "two layers", false, ""};
    const bool ok = mv_check(m, text);
    check(ok, "both eyes at once: the hour's pictures (" + text + ")");
    return g_failed != 0;
}

GLuint tones_program() {
    const char* vs = "#version 300 es\nin vec4 where;\nuniform mat4 m;\nvoid main() { gl_Position = m * where; }\n";
    const char* fs = "#version 300 es\nprecision highp float;\nuniform vec3 global_ToneGain_Near, global_ToneOffset_Near, global_ToneGain_Far, "
                     "global_ToneOffset_Far, SkyToneGain0, SkyToneGain1, SkyToneOffset0, SkyToneOffset1, other;\nuniform vec4 LightColor, more;\nout vec4 c;\n"
                     "void main() { c = vec4(global_ToneGain_Near + global_ToneOffset_Near * global_ToneGain_Far + global_ToneOffset_Far * SkyToneGain0 + "
                     "SkyToneGain1 * SkyToneOffset0 + SkyToneOffset1 * other, 1.0) + LightColor * more; }\n";
    const GLuint p = h_glCreateProgram();
    const char* t[2] = {vs, fs};
    for (int i = 0; i < 2; i++) {
        const GLuint s = ::glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        ::glShaderSource(s, 1, &t[i], nullptr);
        ::glCompileShader(s);
        ::glAttachShader(p, s);
    }
    h_glLinkProgram(p);
    return p;
}

void day_values() {
    Run run;
    if (!run.open()) return check(false, "no context for the values");
    install(LoadedLib{});
    g_gl_tid = gettid();
    const char* const name[11] = {"global_ToneGain_Near", "global_ToneOffset_Near", "global_ToneGain_Far", "global_ToneOffset_Far", "SkyToneGain0",
                                  "SkyToneOffset0", "SkyToneGain1", "SkyToneOffset1", "LightColor", "other", "more"};
    GLuint prog[3];
    GLint loc[3][11];
    float raw[3][11][4] = {};
    bool set[3][11] = {};
    for (int p = 0; p < 3; p++) {
        prog[p] = tones_program();
        for (int i = 0; i < 11; i++) loc[p][i] = ::glGetUniformLocation(prog[p], name[i]);
        const Program* q = program_for(prog[p], false);
        check(q != nullptr && q->day.size() == 9, "the nine values are found in a program");
    }
    std::mt19937 rng(72u);
    long bad = 0, off_bad = 0, compared = 0;
    day::Look look = day::kOwn;
    float part = 0;
    const auto compare = [&](bool off) {
        for (int p = 0; p < 3; p++) {
            for (int i = 0; i < 11; i++) {
                if (!set[p][i]) continue;
                float x[4] = {}, want[4] = {raw[p][i][0], raw[p][i][1], raw[p][i][2], raw[p][i][3]};
                h_glGetUniformfv(prog[p], loc[p][i], x);
                if (i < 9 && part > 0) day::map(look, part, i, raw[p][i], want);
                const int n = i == 8 || i == 10 ? 4 : 3;
                compared++;
                if (std::memcmp(x, want, static_cast<size_t>(n) * 4) != 0) off ? off_bad++ : bad++;
            }
        }
    };
    for (int t = 0; t < 900; t++) {
        if (rng() % 3 == 0) {
            part = rng() % 3 == 0 ? 0.0f : rng() % 2 == 0 ? 1.0f : static_cast<float>(rng() % 63 + 1) / 64.0f;
            look = day::at_hour(static_cast<float>(rng() % 240) / 10.0f);
            set_day(look, part);
            day_follow();
            // (a change too small to see is not sent: the hour the materials have is the last one sent)
            look = g_day.look, part = g_day.on ? g_day.part : 0.0f;
            compare(part == 0);
        }
        g_lean = rng() % 2 == 0;
        for (int n = static_cast<int>(rng() % 5); n >= 0; n--) {
            const int p = static_cast<int>(rng() % 3), i = static_cast<int>(rng() % 11);
            float v[4];
            for (float& x : v) x = static_cast<float>(rng() % 1000) / 999.0f;
            h_glUseProgram(prog[p]);
            const bool four = i == 8 || i == 10;
            if (rng() % 2 == 0) four ? h_glUniform4fv(loc[p][i], 1, v) : h_glUniform3fv(loc[p][i], 1, v);
            else four ? h_glUniform4f(loc[p][i], v[0], v[1], v[2], v[3]) : h_glUniform3f(loc[p][i], v[0], v[1], v[2]);
            std::copy(v, v + 4, raw[p][i]);
            set[p][i] = true;
        }
        compare(part == 0);
    }
    check(bad == 0 && off_bad == 0 && compared > 20000, "random writes: the game's values mapped, and its own to the bit when off (" + std::to_string(compared) +
          " looked at, " + std::to_string(bad) + " and " + std::to_string(off_bad) + " wrong)");
    // which tone most of what is drawn has
    set_day(day::at_hour(23), 0);
    day_follow();
    float out[3] = {};
    check(!day_near_tone(out), "off: the game's tone is not asked for");
    const float usual[3] = {day::kOwn.c[0][0], day::kOwn.c[0][1], day::kOwn.c[0][2]}, own[3] = {0.5f, 0.6f, 0.2f};
    for (int p = 0; p < 3; p++) h_glUseProgram(prog[p]), h_glUniform3fv(loc[p][0], 1, p == 1 ? own : usual), program_for(prog[p], false)->touched_frame = g_frame;
    set_day(day::at_hour(23), 1);
    day_follow();
    check(day_near_tone(out) && std::memcmp(out, usual, 12) == 0, "one material's own tone of three: the city's is told");
    h_glUseProgram(prog[2]);
    h_glUniform3fv(loc[2][0], 1, own);
    check(day_near_tone(out) && std::memcmp(out, own, 12) == 0, "most of them: that one is told, as the game gave it");
    program_for(prog[1], false)->touched_frame = program_for(prog[2], false)->touched_frame = g_frame - 5;
    check(day_near_tone(out) && std::memcmp(out, usual, 12) == 0, "what is not drawn any more does not count");
    set_day(day::kOwn, NAN);
    check(g_day.next_part == 0, "no number: the game's own");
    check(::glGetError() == GL_NO_ERROR, "no GL error");
}
}  // namespace
}  // namespace tvr::glx

int main(int argc, char** argv) {
    using namespace tvr::glx;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 1 && std::string(argv[1]) == "frames") return day_frames();
    if (!open_display(false)) return 2;
    day_values();
    return g_failed != 0;
}
