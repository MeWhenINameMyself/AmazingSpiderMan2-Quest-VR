// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (perf87, item 59; option lean_gl "Fewer graphics calls"): gl/gl_layer.cpp on a real GLES 3 driver (ANGLE) with the whole of
// tests/gl_stereo_test.cpp round it (each eye's picture = the truth's, dot by dot), the driver's calls counted while the layer
// records or replays a frame:
//  1. the same frames with the option off and on: every picture right both ways, and far fewer calls on;
//  2. the option switched again and again between the frames: every picture right;
//  3. a uniform kept from the game's program reads back as if it had been sent (random writes, arrays in part, against a program
//     sent every one).
// Run by tools/test_gl_lean.py.
#include <GLES3/gl32.h>

#include <random>
// (GL_QCOM_texture_foveated, not in ANGLE: its texture parameters answered here, its command recorded: the "foveation" run)
bool g_fov_fake = false;
inline void fov_get(GLenum t, GLenum p, GLint* v) {
    if (g_fov_fake && (p == 0x8BFB || p == 0x8BFD || p == 0x8BFE)) *v = p == 0x8BFE ? 2 : 3;
    else ::glGetTexParameteriv(t, p, v);
}
inline void fov_i(GLenum t, GLenum p, GLint v) { if (!g_fov_fake || p != 0x8BFB) ::glTexParameteri(t, p, v); }
inline void fov_f(GLenum t, GLenum p, GLfloat v) { if (!g_fov_fake || p != 0x8BFC) ::glTexParameterf(t, p, v); }
#define glGetTexParameteriv fov_get
#define glTexParameteri fov_i
#define glTexParameterf fov_f
enum { kSwitch, kUni, kTex, kArr, kPlain, kKinds };
void lean_count(int kind);
#define glUseProgram(...) (lean_count(kSwitch), ::glUseProgram(__VA_ARGS__))
#define glUniform1f(...) (lean_count(kUni), ::glUniform1f(__VA_ARGS__))
#define glUniform2f(...) (lean_count(kUni), ::glUniform2f(__VA_ARGS__))
#define glUniform3f(...) (lean_count(kUni), ::glUniform3f(__VA_ARGS__))
#define glUniform4f(...) (lean_count(kUni), ::glUniform4f(__VA_ARGS__))
#define glUniform1i(...) (lean_count(kUni), ::glUniform1i(__VA_ARGS__))
#define glUniform1fv(...) (lean_count(kUni), ::glUniform1fv(__VA_ARGS__))
#define glUniform2fv(...) (lean_count(kUni), ::glUniform2fv(__VA_ARGS__))
#define glUniform3fv(...) (lean_count(kUni), ::glUniform3fv(__VA_ARGS__))
#define glUniform4fv(...) (lean_count(kUni), ::glUniform4fv(__VA_ARGS__))
#define glUniform1iv(...) (lean_count(kUni), ::glUniform1iv(__VA_ARGS__))
#define glUniformMatrix3fv(...) (lean_count(kUni), ::glUniformMatrix3fv(__VA_ARGS__))
#define glUniformMatrix4fv(...) (lean_count(kUni), ::glUniformMatrix4fv(__VA_ARGS__))
#define glProgramUniform1fv(...) (lean_count(kUni), ::glProgramUniform1fv(__VA_ARGS__))
#define glProgramUniform2fv(...) (lean_count(kUni), ::glProgramUniform2fv(__VA_ARGS__))
#define glProgramUniform3fv(...) (lean_count(kUni), ::glProgramUniform3fv(__VA_ARGS__))
#define glProgramUniform4fv(...) (lean_count(kUni), ::glProgramUniform4fv(__VA_ARGS__))
#define glProgramUniform1iv(...) (lean_count(kUni), ::glProgramUniform1iv(__VA_ARGS__))
#define glProgramUniformMatrix3fv(...) (lean_count(kUni), ::glProgramUniformMatrix3fv(__VA_ARGS__))
#define glProgramUniformMatrix4fv(...) (lean_count(kUni), ::glProgramUniformMatrix4fv(__VA_ARGS__))
#define glActiveTexture(...) (lean_count(kTex), ::glActiveTexture(__VA_ARGS__))
#define glBindTexture(...) (lean_count(kTex), ::glBindTexture(__VA_ARGS__))
#define glBindBuffer(...) (lean_count(kArr), ::glBindBuffer(__VA_ARGS__))
#define glVertexAttribPointer(...) (lean_count(kArr), ::glVertexAttribPointer(__VA_ARGS__))
#define glEnableVertexAttribArray(...) (lean_count(kArr), ::glEnableVertexAttribArray(__VA_ARGS__))
#define glDisableVertexAttribArray(...) (lean_count(kArr), ::glDisableVertexAttribArray(__VA_ARGS__))
#define glEnable(...) (lean_count(kPlain), ::glEnable(__VA_ARGS__))
#define glDisable(...) (lean_count(kPlain), ::glDisable(__VA_ARGS__))
#define glDepthMask(...) (lean_count(kPlain), ::glDepthMask(__VA_ARGS__))
#define glDepthFunc(...) (lean_count(kPlain), ::glDepthFunc(__VA_ARGS__))
#define glColorMask(...) (lean_count(kPlain), ::glColorMask(__VA_ARGS__))
#define glColorMaski(...) (lean_count(kPlain), ::glColorMaski(__VA_ARGS__))
#define glDisablei(...) (lean_count(kPlain), ::glDisablei(__VA_ARGS__))
#define glBlendFuncSeparate(...) (lean_count(kPlain), ::glBlendFuncSeparate(__VA_ARGS__))
#define TVR_GL_SPY_END "gl_lean_spy_end.h"  // (the layer's own calls alone are counted)
#define main gl_stereo_main
#include "gl_stereo_test.cpp"
#undef main

long g_calls[2][kKinds] = {};
bool g_lean_flip = false;
long g_lean_flips = 0;
void lean_count(int kind) {
    using namespace tvr::glx;
    if (!on_gl() || (!g_recording && !g_replaying)) return;
    g_calls[g_lean ? 1 : 0][kind]++;
    g_passes_due = true;  // (the log's look at a frame's passes, at every frame here)
    static long n = 0;
    if (g_lean_flip && ++n % 97 == 0) {
        g_lean_want = !g_lean_want.load();
        g_lean_flips++;
    }
}

namespace tvr::glx {
namespace {
int g_failed = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) g_failed++;
}

int frames(bool more) {
    std::vector<const char*> names = {"t", "multiview_his_masks_lenses", "multiview_sun_shadow", "multiview_body_parts",
                                      "multiview_his_body_near_fade", "multiview_live_switch",
                                      "multiview_quest_chip_way_first_the_depth_copied", "multiview_kept_pictures", "multiview_mixed"};
    if (more) {
        for (const char* n : {"multiview_drawn_elsewhere", "multiview_twin_draw_fails", "uniforms_kept_and_array_elements", "states",
                              "selfie_lens_live", "programs_made_and_deleted", "phone_shadow", "multiview_mirror", "texture_units",
                              "multiview_smooth_cuts"}) names.push_back(n);  // (the last: the review, session 88)
    }
    return test_main(static_cast<int>(names.size()), const_cast<char**>(names.data()));
}

GLuint small_program() {
    const char* vs = "#version 300 es\nin vec4 where;\nuniform mat4 m;\nuniform vec4 a[5];\nvoid main() { gl_Position = m * where + a[0] + a[1] + "
                     "a[2] + a[3] + a[4]; }\n";
    const char* fs = "#version 300 es\nprecision highp float;\nuniform float f;\nuniform vec2 g;\nuniform float h[3];\nout vec4 c;\nvoid main() { c = "
                     "vec4(f, g, h[0] + h[1] * h[2]); }\n";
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

void read_back() {
    Run run;
    if (!run.open()) return check(false, "no context for the uniforms");
    g_gl_tid = gettid();
    const GLuint a = small_program(), b = small_program();
    GLint ok = 0;
    ::glGetProgramiv(a, GL_LINK_STATUS, &ok);
    check(ok != 0, "the uniforms' program links");
    Program* p = program_for(a, false);
    if (p == nullptr) return check(false, "the layer knows the program");
    const char* const name[] = {"m", "a[0]", "a[1]", "a[2]", "a[3]", "a[4]", "f", "g", "h[0]", "h[1]", "h[2]"};
    GLint la[11], lb[11];
    for (int i = 0; i < 11; i++) la[i] = ::glGetUniformLocation(a, name[i]), lb[i] = ::glGetUniformLocation(b, name[i]);
    g_lean = true;
    g_recording = true;
    g_mv_game = 1;
    g_state.draw_fb = 1;
    p->twin_state = 1;
    p->twin_checked = true;
    g_mv.read = g_mv.own_written = g_area_on = g_replaying = g_in_frame = false;
    g_prog_off = false;
    p->waiting.clear();
    while (::glGetError() != GL_NO_ERROR) {
    }
    std::mt19937 rng(20261221u);
    long bad = 0, kept = 0, held = 0;
    g_lean_now = LeanCount{};
    for (int t = 0; t < 4000; t++) {
        g_mv.phase = rng() % 8 != 0 ? 1 : 0;  // (in the scene, or drawn elsewhere: sent)
        h_glUseProgram(a);
        for (int n = static_cast<int>(rng() % 6); n >= 0; n--) {
            float v[80];
            for (float& x : v) x = static_cast<float>(rng() % 1000);
            const int i = static_cast<int>(rng() % 11);
            if (i == 0) h_glUniformMatrix4fv(la[0], 1, GL_FALSE, v), ::glProgramUniformMatrix4fv(b, lb[0], 1, GL_FALSE, v);
            else if (i < 6) {
                const GLsizei c = 1 + static_cast<GLsizei>(rng() % 7);  // (past the array's end too: GL stops there)
                h_glUniform4fv(la[i], c, v), ::glProgramUniform4fv(b, lb[i], c, v);
            } else if (i == 6) h_glUniform1f(la[6], v[0]), ::glProgramUniform1fv(b, lb[6], 1, v);
            else if (i == 7) h_glUniform2f(la[7], v[0], v[1]), ::glProgramUniform2fv(b, lb[7], 1, v);
            else {
                const GLsizei c = 1 + static_cast<GLsizei>(rng() % 3);
                h_glUniform1fv(la[i], c, v), ::glProgramUniform1fv(b, lb[i], c, v);
            }
        }
        held += !p->waiting.empty();
        if (t == 0) check(p->linked && g_cur_prog == p, "the program in use is the one the layer knows");
        if (rng() % 3 != 0) continue;  // (several rounds wait together)
        for (int i = 0; i < 11; i++) {
            GLfloat x[16] = {}, y[16] = {};
            h_glGetUniformfv(a, la[i], x);
            ::glGetUniformfv(b, lb[i], y);
            if (std::memcmp(x, y, sizeof x) != 0) bad++;
        }
    }
    kept = g_lean_now.kept;
    GLint cur = 0;
    h_glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    check(cur == static_cast<GLint>(a), "the game is told its own program is in use");
    lean_bind();
    ::glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    check(cur == static_cast<GLint>(a), "and it is bound where the driver needs it");
    check(bad == 0 && kept > 5000 && held > 1000, "random uniforms read back as sent every one (" + std::to_string(kept) +
          " kept, " + std::to_string(g_lean_now.sent_later) + " sent later, " + std::to_string(bad) + " wrong)");
    check(::glGetError() == GL_NO_ERROR, "no GL error");
    // (the review, session 88: a call of no elements while the driver has another program, or none, in use)
    g_mv.phase = 1;
    h_glUseProgram(a);
    ::glUseProgram(0);
    const float none[4] = {};
    h_glUniform4fv(la[1], 0, none);
    check(lean_defers(p) && g_prog_off && ::glGetError() == GL_NO_ERROR, "a uniform of no elements stays with the layer");
    lean_bind();
    // (what waits when the frame is over is there for the game's own draws between two frames, by the array and by the elements)
    for (int e = 0; e < 2; e++) {
        g_recording = true, g_mv.phase = 1;
        h_glUseProgram(a);
        h_glUniform1f(la[6], 7.0f + static_cast<float>(e));
        const bool waits = !p->waiting.empty() && g_prog_off;
        g_recording = false, g_mv.phase = 0;
        if (e == 0) h_glDrawArrays(GL_POINTS, 0, 0);
        else h_glDrawElements(GL_POINTS, 0, GL_UNSIGNED_SHORT, nullptr);
        GLfloat x = 0;
        ::glGetUniformfv(a, la[6], &x);
        ::glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
        check(waits && x == 7.0f + static_cast<float>(e) && cur == static_cast<GLint>(a) && p->waiting.empty(),
              e == 0 ? "a draw between frames by the array: with what waited" : "... by the elements");
        while (::glGetError() != GL_NO_ERROR) {
        }
    }
    // (his palette posed for a draw at once that is drawn by the game's own program after all)
    {
        const GLint had = p->bones_loc;
        const float* const had_bones = g_posed_bones;
        float pose[16], x[16] = {};
        for (int i = 0; i < 16; i++) pose[i] = 100.0f + static_cast<float>(i);
        p->bones_loc = la[0], g_posed_bones = pose, g_pose_waits = true;
        lean_unmade(p, 1);
        ::glGetUniformfv(a, la[0], x);
        check(std::memcmp(x, pose, sizeof x) == 0 && !g_pose_waits, "his posed palette goes to the game's program when that one draws him");
        p->bones_loc = had, g_posed_bones = had_bones;
    }
    g_recording = true;
    // (and a program linked again: what was said of the twin of its old text is gone with it)
    p->twin_no_look = true;
    p->twin_smooth = p->twin_smooth_cut = p->twin_eye_off = 5;
    p->twin_smooth_now = 1;
    p->twin_eye_key = 7;
    h_glLinkProgram(a);
    check(p->linked && p->twin_state == 0 && !p->twin_no_look && p->twin_smooth < 0 && p->twin_smooth_cut < 0 && p->twin_eye_off < 0 &&
          p->twin_smooth_now == 0 && p->twin_eye_key == -3 && p->waiting.empty(), "linked again: the new look is tried again");
    g_recording = false;
#ifdef TVR_TWIN_DIGITS
    // (the review, session 88) the second colour's state as remembered: whatever is called between two draws, what the next draw
    // asked for is what the driver has (a memory kept too long: his depth's digits not written, or written where they must not be)
    long wrong = 0;
    g_mv.phase = 0;
    g_lean_now = LeanCount{};
    for (int t = 0; t < 6000; t++) {
        switch (rng() % 14) {
            case 0: h_glEnable(GL_BLEND); break;
            case 1: h_glDisable(GL_BLEND); break;
            case 2: h_glBlendFunc(GL_ONE, GL_ONE); break;
            case 3: h_glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ONE, GL_ZERO); break;
            case 4: h_glBlendEquation(GL_MAX); break;
            case 5: h_glColorMask(rng() % 2 != 0, GL_TRUE, GL_TRUE, GL_TRUE); break;
            case 6: apply_state(g_state, false); break;
            case 7: { MvBlitState keep; } break;
            default: break;  // (one draw after another)
        }
        const int how = static_cast<int>(rng() % 3);
        mv_digits_state(how);
        GLboolean m[4] = {};
        ::glGetBooleani_v(GL_COLOR_WRITEMASK, 1, m);
        const bool blend = ::glIsEnabledi(GL_BLEND, 1) != GL_FALSE;
        GLint src = 0, dst = 0, eq = 0;
        ::glGetIntegeri_v(GL_BLEND_SRC_RGB, 1, &src);
        ::glGetIntegeri_v(GL_BLEND_DST_RGB, 1, &dst);
        ::glGetIntegeri_v(GL_BLEND_EQUATION_RGB, 1, &eq);
        const bool all = m[0] && m[1] && m[2] && m[3], none_at_all = !m[0] && !m[1] && !m[2] && !m[3];
        const bool right = how == 0 ? none_at_all : how == 1 ? all && !blend
                         : all && blend && src == GL_SRC_ALPHA && dst == GL_ONE_MINUS_SRC_ALPHA && eq == GL_FUNC_ADD;
        wrong += !right;
    }
    const GLenum err = ::glGetError();
    check(wrong == 0 && g_lean_now.masks > 500 && err == GL_NO_ERROR, "the second colour's state is the one asked for (" + std::to_string(wrong) +
          " of 6000 wrong, " + std::to_string(g_lean_now.masks) + " not sent, error " + std::to_string(err) + ")");
    g_twin_bound = b, g_prog_off = true;  // (and nothing is known of the driver's program after a state is applied)
    apply_state(g_state, false);
    check(g_twin_bound == 0 && !g_prog_off, "a state applied: no twin is taken for bound");
#endif
    g_mv.phase = 0;
    g_mv_game = 0;
    g_cmds.clear();
    g_touched_programs.clear();
}

// 1.0.1 (perf87, vr/mask_fov.h): the worn mask's openings given to the scene's own pictures alone, each eye's its own layer
struct Told { GLuint tex, layer, point; float p[5]; bool own, layers; };
std::vector<Told> g_told;
void fov_fake(GLuint tex, GLuint layer, GLuint point, GLfloat x, GLfloat y, GLfloat gx, GLfloat gy, GLfloat area) {
    g_told.push_back({tex, layer, point, {x, y, gx, gy, area}, tex == g_tex[0] || tex == g_tex[1], tex == g_mv.col});
}
int foveation() {
    g_fov_fake = true;
    g_fov.checked = true, g_fov.tex_params = fov_fake, g_fov.points = 2, g_fov.level = 0;
    const float open[2][2][5] = {{{-0.4f, 0.1f, 9, 8, 30}, {-0.5f, 0.7f, 7, 6, 30}}, {{0.4f, 0.1f, 9, 8, 30}, {0.5f, 0.7f, 7, 6, 30}}};
    const int n[2] = {2, 2};
    MaskFoveation m = set_mask_foveation(open, n);
    check(m.points == 2 && m.n[0] == 2 && m.n[1] == 2 && m.asks[0] < 0.9f && m.level_asks[0] == 1.0f, "the level whole: the openings are taken");
    const char* names[] = {"t", "multiview_his_masks_lenses", "multiview_sun_shadow"};
    check(test_main(3, const_cast<char**>(names)) == 0, "frames with the openings given: the truth's pictures");
    int seen[2][2] = {}, wrong = 0, eyes = 0;
    for (const Told& t : g_told) {
        const bool is = t.p[2] == 9 || t.p[2] == 7;
        eyes += is && t.own;
        if (!is) continue;
        if (!t.layers) continue;  // (the scene's one picture, each eye in its turn)
        if (t.layer > 1 || t.point > 1 || !std::equal(t.p, t.p + 5, open[t.layer][t.point])) wrong++;
        else seen[t.layer][t.point]++;
    }
    std::printf("lean fov %zu calls; the openings' %d %d %d %d\n", g_told.size(), seen[0][0], seen[0][1], seen[1][0], seen[1][1]);
    check(seen[0][0] > 0 && seen[0][0] == seen[0][1] && seen[1][0] > 0 && seen[1][0] == seen[1][1] && wrong == 0, "each layer its own eye's, both focal points");
    check(eyes == 0, "never the eyes' own targets (the mask itself is drawn there)");
    // a busy chip's level that asks for less stays; a lighter one gives way
    g_fov.level = 4;
    m = set_mask_foveation(open, n);
    check(m.n[0] == (m.asks[0] < m.level_asks[0] ? 2 : 0) && m.asks[0] <= m.level_asks[0], "never more dots than the level asks for");
    const float wide[2][2][5] = {{{0, 0, 0.1f, 0.1f, 0}, {0, 0, 0.1f, 0.1f, 0}}, {{0, 0, 0.1f, 0.1f, 0}, {0, 0, 0.1f, 0.1f, 0}}};
    m = set_mask_foveation(wide, n);
    check(m.n[0] == 0 && m.n[1] == 0, "openings as wide as the view: the level's own");
    // the mask off: the second focal point goes with the first (the finest of them all counts)
    g_fov.level = 0;
    set_mask_foveation(open, n);
    g_told.clear();
    fov_scene(77, 1, 1, 2, 0.25f);
    set_mask_foveation(nullptr, nullptr);
    fov_scene(77, 1, 1, 2, 0.25f);
    check(g_told.size() == 4 && g_told[2].p[2] == 2 && g_told[3].point == 1 && std::equal(g_told[2].p, g_told[2].p + 5, g_told[3].p), "the mask off: no opening left behind");
    g_told.clear();
    fov_scene(78, 0, 0, 2, 0.25f);
    check(g_told.size() == 1 && g_told[0].point == 0, "a picture never given openings: 1.0.0's one call");
    g_fov.points = 1;
    check(set_mask_foveation(open, n).n[0] <= 1, "a driver of one focal point: one");
    return g_failed != 0;
}
int counted(bool on) {
    set_lean_gl(on);
    check(frames(false) == 0, std::string("the frames with the option ") + (on ? "on" : "off") + ": the truth's pictures");
    const LeanStatus l = lean_status();
    std::printf("lean calls %s", on ? "on" : "off");
    for (long c : g_calls[on ? 1 : 0]) std::printf(" %ld", c);
    std::printf("\nlean log %ld frames, %ld kept, %ld sent later, %ld switches, %ld masks, %ld commands, %ld sent by the replay\n", l.frames,
                l.kept, l.sent_later, l.binds, l.masks, l.cmds, l.cmds_sent);
    check(l.option == on && l.frames > 0 && (on ? l.kept > 0 && l.binds > 0 && l.cmds_sent < l.cmds
                                                : l.kept == 0 && l.binds == 0 && l.masks == 0 && l.cmds_sent == l.cmds), "the log's counts");
    const PassesSeen p = passes_seen();  // (gl/frame_passes.h fed by the layer's own commands)
    std::printf("lean passes %d; in %.1f + %.1f MB, out %.1f + %.1f, idle %d (%.1f MB): %s; %s\n", p.passes, p.colour_in, p.depth_in, p.colour_out,
                p.depth_out, p.idle, p.idle_mb, p.idle_text.c_str(), p.text.c_str());
    check(p.passes > 0 && p.colour_out > 0 && p.idle_mb <= p.depth_out && !p.text.empty(), "a frame's passes, for the log");
    return g_failed != 0;
}
}  // namespace
}  // namespace tvr::glx
// off | on: the frames and the calls counted; switched: the option turned again and again; uniforms: read back
int main(int argc, char** argv) {
    using namespace tvr::glx;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string how = argc > 1 ? argv[1] : "";
    if (how == "off" || how == "on") return counted(how == "on");
    if (how == "foveation") return foveation();
    if (how == "switched") {
        g_lean_flip = true;
        const int bad = frames(true);
        check(bad == 0 && g_lean_flips > 100, "switched " + std::to_string(g_lean_flips) + " times as it ran: the truth's pictures");
        return g_failed != 0;
    }
    if (!open_display(false)) return 2;
    read_back();
    return g_failed != 0;
}
