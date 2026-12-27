// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 68): the player's picture mods (gl/picture_mods.h, .inl) on a real GLES 3 driver (ANGLE), gl/gl_layer.cpp whole: what
// the game hands over, what the chip then shows (looked at level by level), a mod switched off and on, Revived's HD picture under
// one, what the game writes later, refused pictures, too many at once; then what the launcher makes of a PNG, dot by dot. Run by
// tools/test_mods.py: mods_gl_test <a pack of ModsTest's> <what it should show>.
#include <GLES3/gl32.h>

#include <cmath>
#include <fstream>
#include <iterator>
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
using Bytes = std::vector<std::uint8_t>;

// One flat colour in ETC1 (the block's base colour, 4 bits a part, its smallest shade): the levels one after another.
void etc_level(Bytes& out, int w, int h, int r, int g, int b) {
    const std::uint8_t block[8] = {static_cast<std::uint8_t>(r * 17), static_cast<std::uint8_t>(g * 17), static_cast<std::uint8_t>(b * 17), 0, 0, 0, 0, 0};
    for (int i = 0; i < ((w + 3) / 4) * ((h + 3) / 4); i++) out.insert(out.end(), block, block + 8);
}
struct Flat { int w, h, levels, r, g, b; };
Bytes etc_picture(const Flat& f) {
    Bytes out;
    for (int l = 0; l < f.levels; l++) etc_level(out, std::max(1, f.w >> l), std::max(1, f.h >> l), f.r, f.g, f.b);
    return out;
}
struct Of { std::uint64_t key; Flat f; std::uint32_t form = 0x8D64; };
Bytes pack(const std::vector<Of>& of) {
    Bytes d = {'T', 'A', 'S', 'M', '2', 'H', 'D', '1', static_cast<std::uint8_t>(of.size()), 0, 0, 0, 0, 0, 0, 0};
    std::size_t at = 16 + of.size() * 40;
    Bytes body;
    for (const Of& o : of) {
        const Bytes p = etc_picture(o.f);
        const mods::Entry e{o.key, static_cast<std::uint32_t>(o.f.w), static_cast<std::uint32_t>(o.f.h), o.form, static_cast<std::uint16_t>(o.f.levels), 0, at, p.size()};
        d.insert(d.end(), reinterpret_cast<const std::uint8_t*>(&e), reinterpret_cast<const std::uint8_t*>(&e) + 40);
        body.insert(body.end(), p.begin(), p.end());
        at += p.size();
    }
    d.insert(d.end(), body.begin(), body.end());
    return d;
}
mods::Pack packed(const char* key, const Bytes& d) {
    mods::Pack p;
    p.key = p.name = key;
    auto hold = std::make_shared<Bytes>(d);
    p.hold = std::shared_ptr<const void>(hold, hold->data());
    std::string why;
    if (!mods::read_pack(hold->data(), hold->size(), p, why)) check(false, "a test's own pack is read: " + why);
    return p;
}

// What the chip shows of a texture at a level: its middle dot, the parts in sixteenths.
GLuint g_look = 0, g_look_fb = 0;
std::string seen(GLuint tex, float lod) {
    if (g_look == 0) {
        const char* t[2] = {"#version 300 es\nvoid main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(p * 4.0 - 1.0, 0, 1); }\n",
                            "#version 300 es\nprecision highp float; uniform sampler2D t; uniform float l; out vec4 c;\nvoid main() { c = textureLod(t, vec2(0.5), l); }\n"};
        g_look = ::glCreateProgram();
        for (int i = 0; i < 2; i++) {
            const GLuint s = ::glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
            ::glShaderSource(s, 1, &t[i], nullptr), ::glCompileShader(s), ::glAttachShader(g_look, s);
        }
        ::glLinkProgram(g_look);
        GLuint to = 0;
        ::glGenTextures(1, &to), ::glActiveTexture(GL_TEXTURE5), ::glBindTexture(GL_TEXTURE_2D, to), ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 4, 4);
        ::glGenFramebuffers(1, &g_look_fb), ::glBindFramebuffer(GL_FRAMEBUFFER, g_look_fb);
        ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
    }
    GLint unit = 0, was = 0;
    ::glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    ::glActiveTexture(GL_TEXTURE4);
    ::glGetIntegerv(GL_TEXTURE_BINDING_2D, &was);
    ::glBindTexture(GL_TEXTURE_2D, tex);
    ::glBindSampler(4, 0);
    ::glBindFramebuffer(GL_FRAMEBUFFER, g_look_fb);
    ::glViewport(0, 0, 4, 4);
    ::glUseProgram(g_look);
    ::glUniform1i(::glGetUniformLocation(g_look, "t"), 4), ::glUniform1f(::glGetUniformLocation(g_look, "l"), lod);
    ::glDrawArrays(GL_TRIANGLES, 0, 3);
    std::uint8_t c[4] = {};
    ::glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, c);
    ::glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(was));
    ::glActiveTexture(static_cast<GLenum>(unit));
    char t[16];
    std::snprintf(t, sizeof t, "%x%x%x", (c[0] + 8) / 17, (c[1] + 8) / 17, (c[2] + 8) / 17);
    return t;
}
std::string whole(GLuint tex, int levels) {  // every level the same colour: that; else "mixed"
    const std::string a = seen(tex, 0);
    for (int l = 1; l < levels; l++) {
        if (seen(tex, static_cast<float>(l)) != a) return "mixed " + a + "/" + seen(tex, static_cast<float>(l));
    }
    return a;
}

GLuint game_texture() {
    GLuint t = 0;
    ::glGenTextures(1, &t);
    h_glBindTexture(GL_TEXTURE_2D, t);
    h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
    return t;
}
// The game's upload: each level by itself from its own memory, gone right after (or from `from`: Revived's pack).
void game_upload(const Flat& f, const std::uint8_t* from = nullptr) {
    const Bytes d = etc_picture(f);
    std::size_t at = 0;
    for (int l = 0; l < f.levels; l++) {
        const int w = std::max(1, f.w >> l), h = std::max(1, f.h >> l);
        const std::size_t n = static_cast<std::size_t>((w + 3) / 4) * static_cast<std::size_t>((h + 3) / 4) * 8;
        Bytes own(d.begin() + static_cast<std::ptrdiff_t>(at), d.begin() + static_cast<std::ptrdiff_t>(at + n));
        h_glCompressedTexImage2D(GL_TEXTURE_2D, l, 0x8D64, w, h, 0, static_cast<GLsizei>(n), from != nullptr ? from + at : own.data());
        std::fill(own.begin(), own.end(), 0xAA);
        at += n;
    }
}
std::uint64_t number(const Flat& f) {
    const Bytes d = etc_picture({f.w, f.h, 1, f.r, f.g, f.b});
    return mods::picture_key(d.data(), d.size());
}
void all_followed() {
    for (int i = 0; i < 50 && g_mods_again.load(); i++) mods_follow();
}
std::vector<std::string> g_seen_list;

void launchers(const char* pack_file, const char* want_file);

void run(const char* pack_file, const char* want_file) {
    Run r;
    if (!r.open()) return check(false, "no context");
    install(LoadedLib{});
    g_gl_tid = gettid();
    g_replaying = g_recording = false;
    std::uint8_t dummy[4] = {};
    const Flat red{64, 64, 7, 15, 0, 0}, blue{128, 64, 8, 0, 0, 15}, grey{64, 64, 7, 5, 5, 5}, lone{64, 64, 1, 9, 0, 9};
    // --- no mods: nothing is looked at
    {
        const GLuint t = game_texture();
        game_upload(red);
        check(whole(t, 7) == "f00" && g_mods.tex.empty() && !g_mods.hd_looked, "no mods: the game's picture as it is, nothing looked at");
        h_glDeleteTextures(1, &t);
    }
    // --- "a" before "b"
    Bytes shown(64 * 64 * 4, 0);  // (a picture of plain dots: 0 0 240)
    for (std::size_t i = 0; i < shown.size(); i += 4) shown[i + 2] = 238, shown[i + 3] = 255;
    const std::uint64_t plain = mods::picture_key(shown.data(), shown.size());
    mods::Packs packs;
    packs.add(packed("a", pack({{number(red), {256, 256, 9, 0, 15, 0}}, {number(lone), {128, 128, 1, 0, 9, 9}}})));
    packs.add(packed("b", pack({{number(red), {64, 64, 7, 15, 15, 0}}, {number(blue), {128, 64, 8, 0, 15, 15}}, {plain, {128, 128, 8, 15, 15, 15}},
                                {number(grey), {64, 64, 7, 1, 2, 3}, 0x93B0}})));
    check(packs.all()[1].pictures.size() == 3 && packs.all()[1].refused == 1, "a picture whose bytes do not fit its form is left out, the others stay");
    set_mods(std::move(packs));
    GLuint t[6];
    t[0] = game_texture(), game_upload(red);
    t[1] = game_texture(), game_upload(blue);
    t[2] = game_texture(), game_upload(grey);
    t[3] = game_texture(), h_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, shown.data()), h_glGenerateMipmap(GL_TEXTURE_2D);
    check(::glGetError() == GL_NO_ERROR, "the chip is not asked to make the levels of a packed picture");
    t[4] = game_texture(), h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), game_upload(lone);  // (as the game must: it has one level)
    check(whole(t[0], 9) == "0f0", "the first mod in the list wins, all its levels: " + whole(t[0], 9));
    check(whole(t[1], 8) == "0ff", "the second one's own picture: " + whole(t[1], 8));
    check(whole(t[2], 7) == "555", "a picture no mod has: the game's");
    check(whole(t[3], 8) == "fff", "a picture of plain dots, its smaller levels made by the chip: the mod's own levels");
    GLint most = 0;
    ::glBindTexture(GL_TEXTURE_2D, t[4]), ::glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &most);
    check(whole(t[4], 5) == "099" && most == 0, "a mod's picture of one level alone is shown from every distance, never black");
    check(g_tex_size[t[0]] == std::pair<int, int>(256, 256) && g_tex_of[t[0]].levels[0].size() == 9, "the layer knows the size that is up");
    {  // (the game writes into it in mid frame: the right eye draws with a copy of what it was)
        h_glBindTexture(GL_TEXTURE_2D, t[4]);
        Tex& of = g_tex_of[t[4]];
        const GLint how[kTexParams] = {GL_LINEAR_MIPMAP_NEAREST, GL_LINEAR, GL_REPEAT, GL_REPEAT};
        std::copy(how, how + kTexParams, of.param);
        const GLuint copy = copy_texture(t[4], of);
        check(copy != 0 && whole(copy, 5) == "099", "its copy for the right eye too");
        ::glDeleteTextures(1, &copy);
        for (GLint& p : of.param) p = -1;
        h_glBindTexture(GL_TEXTURE_2D, t[4]);
    }
    ModsStatus s = mods_status();
    check(s.packs == 2 && s.on == 2 && s.shown == 4 && s.waits == 0 && s.bytes > 0, "the menu's numbers");
    // --- off and on while they are in use
    h_glBindTexture(GL_TEXTURE_2D, t[2]);
    switch_mods(",a,");
    all_followed();
    GLint bound = 0;
    ::glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    check(whole(t[0], 7) == "ff0" && whole(t[1], 8) == "0ff", "the first switched off: the second's at once");
    check(bound == static_cast<GLint>(t[2]), "the game's own texture is bound again after it");
    switch_mods(",a,b,");
    all_followed();
    ::glBindTexture(GL_TEXTURE_2D, t[4]), ::glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &most);
    check(whole(t[0], 7) == "f00" && whole(t[1], 8) == "00f" && whole(t[3], 7) == "00e" && seen(t[4], 0) == "909" && most == 1000,
          "both off: every level the game's own again: " + whole(t[0], 7) + " " + whole(t[1], 8) + " " + whole(t[3], 7) + " " + seen(t[4], 0));
    check(g_mods.alive == 0, "nothing of theirs in the chip's memory");
    switch_mods("");
    all_followed();
    check(whole(t[0], 9) == "0f0" && whole(t[1], 8) == "0ff" && whole(t[3], 8) == "fff" && whole(t[4], 5) == "099", "both on: theirs again");
    // --- what the game writes into a picture later
    h_glBindTexture(GL_TEXTURE_2D, t[3]);
    h_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, dummy);
    check(whole(t[3], 8) == "fff", "the game writes into a picture a mod has: the mod's stays");
    switch_mods(",a,b,");
    all_followed();
    s = mods_status();
    check(whole(t[3], 8) == "fff" && s.waits == 1 && whole(t[0], 7) == "f00", "that one changes at its next load, and the menu says so");
    h_glBindTexture(GL_TEXTURE_2D, t[3]);
    h_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, shown.data()), h_glGenerateMipmap(GL_TEXTURE_2D);
    check(whole(t[3], 7) == "00e" && mods_status().waits == 0, "loaded again: the game's");
    switch_mods("");
    all_followed();
    // --- another picture into the same texture
    h_glBindTexture(GL_TEXTURE_2D, t[4]);
    game_upload(grey);
    ::glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &most);
    check(whole(t[4], 7) == "555" && most == 1000 && g_mods.tex.count(t[4]) == 0, "the texture gets another picture: nothing of the mod's stays");
    // --- Revived's HD picture came instead of the game's
    const Bytes hd = pack({{number(red), {128, 128, 8, 7, 0, 0}}, {number(grey), {128, 128, 8, 8, 8, 8}}});
    check(g_mods.hd.set(hd.data(), hd.size()), "Revived's pack is read");
    const std::size_t one = etc_picture({128, 128, 8, 7, 0, 0}).size();
    t[5] = game_texture(), game_upload({128, 128, 8, 7, 0, 0}, hd.data() + 96);
    check(whole(t[5], 9) == "0f0" && g_mods.tex[t[5]].kept == 0, "a mod goes before Revived's HD picture, known by its place in the pack; no copy kept of it");
    switch_mods(",a,b,");
    all_followed();
    check(whole(t[5], 8) == "700", "off: Revived's HD picture");
    switch_mods("");
    all_followed();
    h_glBindTexture(GL_TEXTURE_2D, t[5]);
    game_upload({128, 128, 8, 8, 8, 8}, hd.data() + 96 + one);
    check(whole(t[5], 8) == "888", "an HD picture no mod has: Revived's");
    // --- too much at once
    const std::size_t had = g_mods.alive;
    g_mods.alive = mods::kMostAlive;
    h_glBindTexture(GL_TEXTURE_2D, t[5]);
    game_upload(red);
    check(whole(t[5], 7) == "f00" && mods_status().full == 1, "too much in use: the game's own, and it is said");
    g_mods.alive = had;
    // --- a form the headset does not have
    {
        const GLuint u = game_texture();
        g_mods_format_astc = 0;
        Bytes d = pack({{number(grey), {16, 16, 1, 0, 0, 0}, 0x8D64}});
        const std::uint32_t astc = 0x93B1, h20 = 8;  // (5 x 4 blocks of 16 bytes: 20 x 8 is 8 of them, as many bytes as 16 x 16 in ETC1)
        std::memcpy(d.data() + 16 + 8, &h20, 0);
        const std::uint32_t w = 20, h = 8;
        std::memcpy(d.data() + 24, &w, 4), std::memcpy(d.data() + 28, &h, 4), std::memcpy(d.data() + 32, &astc, 4);
        mods::Packs p;
        p.add(packed("c", d));
        for (GLuint x : t) h_glDeleteTextures(1, &x);
        check(g_mods.tex.empty() && g_mods.alive == 0 && g_mods.kept == 0, "textures deleted: nothing is kept");
        set_mods(std::move(p));
        h_glBindTexture(GL_TEXTURE_2D, u);
        game_upload(grey);
        check(whole(u, 7) == "555", "a form this headset does not have: the game's own");
        // (and one the driver itself refuses)
        g_mods_format_astc = 1;
        bool has = gl_has_extension("GL_KHR_texture_compression_astc_ldr");
        h_glBindTexture(GL_TEXTURE_2D, u);
        game_upload(grey);
        check(has || (whole(u, 7) == "555" && mods_status().refused == 1), has ? "(the driver here has ASTC: nothing to refuse)" : "the driver refuses it: the game's own, once and for all");
        h_glDeleteTextures(1, &u);
    }
    // --- the names' list
    set_mods(mods::Packs{});
    set_picture_seen([](std::uint64_t key, int w, int h, unsigned form, bool from_hd) {
        char l[80];
        std::snprintf(l, sizeof l, "%016llx %d %d %x %d", static_cast<unsigned long long>(key), w, h, form, from_hd);
        g_seen_list.push_back(l);
    });
    const GLuint n = game_texture();
    game_upload(red);
    game_upload({128, 128, 8, 7, 0, 0}, hd.data() + 96);
    char want[80], want2[80];
    std::snprintf(want, sizeof want, "%016llx 64 64 8d64 0", static_cast<unsigned long long>(number(red)));
    std::snprintf(want2, sizeof want2, "%016llx 128 128 8d64 1", static_cast<unsigned long long>(number(red)));
    check(g_seen_list.size() == 2 && g_seen_list[0] == want && g_seen_list[1] == want2 && whole(n, 8) == "700", "names wanted, no mods: each picture told once, shown as it is");
    set_picture_seen(nullptr);
    check(!g_mods_any.load(), "and off again");
    if (want_file != nullptr) launchers(pack_file, want_file);
    check(::glGetError() == GL_NO_ERROR, "no GL error");
}

// The pictures the launcher made (tests/ModsTest.java: a mod's PNG to a pack), each put up as the layer does it and looked at dot by
// dot beside what it was made from: `want` = number, w, h, w * h of 0xAARRGGBB, all with the high byte first.
void launchers(const char* pack_file, const char* want_file) {
    const auto file = [](const char* p) {
        std::ifstream in(p, std::ios::binary);
        return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const Bytes want = file(want_file);
    mods::Packs packs;
    packs.add(packed("launcher", file(pack_file)));
    const auto word = [&](std::size_t at) { return static_cast<std::uint32_t>(want[at]) << 24 | want[at + 1] << 16 | want[at + 2] << 8 | want[at + 3]; };
    const char* t[2] = {"#version 300 es\nvoid main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(p * 4.0 - 1.0, 0, 1); }\n",
                        "#version 300 es\nprecision highp float; uniform highp sampler2D t; out vec4 c;\nvoid main() { c = texelFetch(t, ivec2(gl_FragCoord.xy), 0); }\n"};
    const GLuint prog = ::glCreateProgram();
    for (int i = 0; i < 2; i++) {
        const GLuint s = ::glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        ::glShaderSource(s, 1, &t[i], nullptr), ::glCompileShader(s), ::glAttachShader(prog, s);
    }
    ::glLinkProgram(prog);
    int seen_n = 0;
    for (std::size_t at = 0; at + 16 <= want.size();) {
        const std::uint64_t key = static_cast<std::uint64_t>(word(at)) << 32 | word(at + 4);
        const int w = static_cast<int>(word(at + 8)), h = static_cast<int>(word(at + 12));
        at += 16;
        const mods::Picture* p = packs.find(key);
        if (p == nullptr || p->w != w || p->h != h) return check(false, "the launcher's pack has the picture asked for");
        const GLuint tex = game_texture();
        ModTex m;
        check(mods_put(tex, m, *p) && ::glGetError() == GL_NO_ERROR, "a picture the launcher made goes up");
        GLuint to = 0, fb = 0;
        ::glGenTextures(1, &to), ::glActiveTexture(GL_TEXTURE5), ::glBindTexture(GL_TEXTURE_2D, to), ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        ::glGenFramebuffers(1, &fb), ::glBindFramebuffer(GL_FRAMEBUFFER, fb), ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
        ::glActiveTexture(GL_TEXTURE4), ::glBindTexture(GL_TEXTURE_2D, tex), ::glBindSampler(4, 0);
        ::glViewport(0, 0, w, h), ::glUseProgram(prog), ::glUniform1i(::glGetUniformLocation(prog, "t"), 4), ::glDrawArrays(GL_TRIANGLES, 0, 3);
        Bytes got(static_cast<std::size_t>(w * h) * 4);
        ::glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, got.data());
        double colour = 0, alpha = 0;
        long n = 0;
        for (int i = 0; i < w * h; i++, at += 4) {  // (0xAARRGGBB: the first row of the file is the first of the picture)
            const std::uint32_t c = word(at);
            const int a = static_cast<int>(c >> 24);
            alpha += std::pow(got[static_cast<std::size_t>(i) * 4 + 3] - a, 2);
            if (a == 0) continue;  // (what is not seen says nothing)
            n++;
            for (int k = 0; k < 3; k++) colour += std::pow(got[static_cast<std::size_t>(i * 4 + k)] - static_cast<int>(c >> (16 - 8 * k) & 255), 2) / 3;
        }
        const double off = std::sqrt(colour / std::max(1L, n)), off_a = std::sqrt(alpha / (w * h));
        char say[160];
        std::snprintf(say, sizeof say, "%dx%d, form %x: the driver shows what the PNG had: off by %.1f of 255 (see-through part %.1f)", w, h, p->form, off, off_a);
        check(off < 9 && off_a < 4 && m.shown == p, say);
        seen_n++;
        ::glDeleteTextures(1, &to), ::glDeleteFramebuffers(1, &fb), ::glDeleteTextures(1, &tex);
    }
    check(seen_n == 4 && ::glGetError() == GL_NO_ERROR, "all four looked at");
}
}  // namespace
}  // namespace tvr::glx

int main(int argc, char** argv) {
    using namespace tvr::glx;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!open_display(false)) return 2;
    run(argc > 2 ? argv[1] : nullptr, argc > 2 ? argv[2] : nullptr);
    return g_failed != 0;
}
