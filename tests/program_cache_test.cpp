// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (perf76, option program_cache): the program cache of gl/gl_layer.cpp on a real GLES 3 driver (ANGLE), with the
// whole of tests/gl_stereo_test.cpp round it: the same frames drawn with no cache, with an empty one (every program linked
// from its source and kept), and with a full one (every program and every multiview twin from its binary, no twin's shader
// compiled): each time both eyes the truth's pictures dot by dot. Then what must never harm: a file cut short, one with a
// damaged byte, one of another program under this one's name, one the driver refuses, a driver update, a run that crashed
// as the driver took one, the option off. Run by tools/test_program_cache.py.
#define main gl_stereo_main
#include "gl_stereo_test.cpp"
#undef main

#include <filesystem>
#include <fstream>

namespace tvr::glx {
namespace {
namespace fs = std::filesystem;
int g_failed = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) g_failed++;
}

void new_run() {  // as a new start of the game: the counts and the driver's stamp read again
    for (PcCount& c : g_pc) c = PcCount();
    g_pc_driver = 0;
    g_pc_crashed = false;
}
std::string counts() {
    std::lock_guard<std::mutex> lock(g_pc_mutex);
    return pc_line();
}

// The frames: multiview and two passes, the smooth shadows, body parts, the stereo of a plain scene.
int frames() {
    char a0[] = "t", a1[] = "multiview_his_masks_lenses", a2[] = "multiview_sun_shadow", a3[] = "multiview_body_parts",
         a4[] = "multiview_option_off", a5[] = "programs_made_and_deleted";
    char* args[] = {a0, a1, a2, a3, a4, a5};
    return test_main(6, args);
}

// A small program of its own, its attributes bound where asked; what its one dot draws (0: not linked).
struct Small {
    GLuint name = 0;
    bool linked = false;
    unsigned colour = 0;
    int at = -1;
};
// bind false: its attribute's place only recorded, never bound (as a record left from a dead program would be)
Small small_program(float red, int at, bool bind = true) {
    const std::string vs = "#version 300 es\nin vec4 where;\nvoid main() { gl_Position = where; gl_PointSize = 8.0; }\n";
    const std::string fs = "#version 300 es\nprecision highp float;\nuniform float u;\nout vec4 c;\nvoid main() { c = vec4(" +
                           std::to_string(red) + ", 0.0, 1.0, 1.0) + vec4(u); }\n";
    Small s;
    s.name = h_glCreateProgram();  // (as the game: through the layer)
    GLuint sh[2];
    for (int i = 0; i < 2; i++) {
        sh[i] = ::glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        const char* t = i == 0 ? vs.c_str() : fs.c_str();
        ::glShaderSource(sh[i], 1, &t, nullptr);
        ::glCompileShader(sh[i]);
        ::glAttachShader(s.name, sh[i]);
    }
    if (bind) {
        h_glBindAttribLocation(s.name, static_cast<GLuint>(at), "where");
    } else {
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        g_pc_attribs[s.name] = {{"where", static_cast<GLuint>(at)}};
    }
    h_glLinkProgram(s.name);
    GLint ok = 0;
    ::glGetProgramiv(s.name, GL_LINK_STATUS, &ok);
    s.linked = ok != 0;
    s.at = ::glGetAttribLocation(s.name, "where");
    if (s.linked) {
        GLuint fb = 0, tex = 0;
        ::glGenTextures(1, &tex);
        ::glBindTexture(GL_TEXTURE_2D, tex);
        ::glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 4, 4);
        ::glGenFramebuffers(1, &fb);
        ::glBindFramebuffer(GL_FRAMEBUFFER, fb);
        ::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        ::glViewport(0, 0, 4, 4);
        ::glUseProgram(s.name);
        ::glVertexAttrib4f(static_cast<GLuint>(s.at < 0 ? at : s.at), 0, 0, 0, 1);
        ::glDrawArrays(GL_POINTS, 0, 1);
        unsigned char p[4] = {};
        ::glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        s.colour = p[0] | p[1] << 8 | p[2] << 16 | static_cast<unsigned>(p[3]) << 24;
        ::glUseProgram(0);
        ::glBindFramebuffer(GL_FRAMEBUFFER, 0);
        ::glDeleteFramebuffers(1, &fb);
        ::glDeleteTextures(1, &tex);
    }
    for (const GLuint x : sh) ::glDeleteShader(x);
    h_glDeleteProgram(s.name);
    return s;
}

std::vector<fs::path> kept(const fs::path& dir) {
    std::vector<fs::path> out;
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.path().extension() == ".bin") out.push_back(e.path());
    }
    return out;
}
std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
void write_file(const fs::path& p, const std::string& t) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(t.data(), static_cast<std::streamsize>(t.size()));
}

int cache_main(const char* folder) {
    const fs::path dir = fs::path(folder) / "programs";
    fs::remove_all(dir);
    const std::string d = dir.string();

    check(frames() == 0, "the frames with the option off: the truth's pictures");
    check(g_pc[0].hits + g_pc[0].misses + g_pc[1].hits + g_pc[1].misses == 0 && !fs::exists(dir),
          "option off: nothing counted, nothing written");

    set_program_cache(true, d);
    new_run();
    check(frames() == 0, "the first start (nothing kept): the truth's pictures");
    const PcCount first[2] = {g_pc[0], g_pc[1]};
    std::printf("      %s\n", counts().c_str());
    check(first[0].misses > 0 && first[0].saved == first[0].misses && first[0].refused == 0,
          "the first start: every program the game made from its source was kept");
    check(first[1].misses > 0 && first[1].saved == first[1].misses && first[1].refused == 0,
          "the first start: every multiview twin made from its source was kept");

    new_run();
    check(frames() == 0, "the second start: the truth's pictures, dot by dot, from the binaries");
    std::printf("      %s\n", counts().c_str());
    check(g_pc[0].misses == 0 && g_pc[0].refused == 0 && g_pc[0].hits == first[0].hits + first[0].misses,
          "the second start: every program of the game from its binary");
    check(g_pc[1].misses == 0 && g_pc[1].refused == 0 && g_pc[1].hits == first[1].hits + first[1].misses,
          "the second start: every multiview twin from its binary (no twin's shader compiled)");

    // ---- what must never harm, on a small program of its own
    Run run;
    if (!run.open()) return 2;
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto is = [](const Small& s, unsigned red, int at) {
        return s.linked && s.at == at && std::abs(static_cast<int>(s.colour & 0xff) - static_cast<int>(red)) <= 1 &&
               (s.colour >> 8) == 0xffff00;
    };
    const auto one = [&](const char* what, int hits, int misses, int refused, int files) {
        new_run();
        const Small s = small_program(0.5f, 3);
        const bool ok = is(s, 128, 3) && g_pc[0].hits == hits && g_pc[0].misses == misses && g_pc[0].refused == refused &&
                        static_cast<int>(kept(dir).size()) == files && ::glGetError() == GL_NO_ERROR;
        std::string files_now;
        for (const fs::path& p : kept(dir)) files_now += " " + p.filename().string();
        check(ok, std::string(what) + (ok ? "" : ": " + counts() + "; drawn " + (s.linked ? "" : "(not linked) ") +
                                                     std::to_string(s.colour & 0xff) + ", at " + std::to_string(s.at) +
                                                     "; files:" + files_now));
    };
    one("a program made and kept", 0, 1, 0, 1);
    one("again: from its binary, its attribute in its place, no GL error left", 1, 0, 0, 1);
    const fs::path file = kept(dir).empty() ? dir / "none" : kept(dir)[0];
    const std::string good = read_file(file);

    write_file(file, good.substr(0, good.size() / 2));
    one("a file cut short: from the source, kept again", 0, 0, 1, 1);
    one("and from its binary after that", 1, 0, 0, 1);
    write_file(file, "");
    one("an empty file: from the source", 0, 0, 1, 1);
    write_file(file, good.substr(0, 10));
    one("a file cut in its head: from the source", 0, 0, 1, 1);
    std::string bad = good;
    bad[sizeof(PcHead) + (bad.size() - sizeof(PcHead)) / 2] ^= 0x20;
    write_file(file, bad);
    one("one damaged bit in the binary: never given to the driver, from the source", 0, 0, 1, 1);
    {   // whole by its sums, and not one the driver takes (its own format's number or its words)
        PcHead h;
        std::memcpy(&h, good.data(), sizeof h);
        std::string junk(h.length, 'x');
        h.body = pc_body_sum(junk.data(), junk.size());
        write_file(file, std::string(reinterpret_cast<const char*>(&h), sizeof h) + junk);
        one("a binary the driver refuses: from the source at once, no GL error left for the game", 0, 0, 1, 1);
        std::memcpy(&h, good.data(), sizeof h);
        h.format = 0x1234;
        write_file(file, std::string(reinterpret_cast<const char*>(&h), sizeof h) + good.substr(sizeof h));
        one("a binary of a format the driver has not (a GL error): from the source at once", 0, 0, 1, 1);
        std::memcpy(&h, good.data(), sizeof h);
        h.layout = kPcFormat + 1;
        write_file(file, std::string(reinterpret_cast<const char*>(&h), sizeof h) + good.substr(sizeof h));
        one("a file of another layout (another version of the port): from the source, kept again", 0, 0, 1, 1);
        one("and from its binary after that", 1, 0, 0, 1);
    }
    {   // dead programs' attribute records under every name the next ones get (their context lost: never deleted
        // through the layer)
        {
            std::lock_guard<std::mutex> lock(g_pc_mutex);
            for (GLuint n = 1; n < 4000; n++) {
                if (g_pc_attribs.count(n) == 0) g_pc_attribs[n] = {{"elsewhere", 7}};
            }
        }
        new_run();
        const Small s = small_program(0.5f, 3);
        check(s.name < 4000 && is(s, 128, 3) && g_pc[0].hits == 1 && g_pc[0].misses == 0 && g_pc[0].refused == 0,
              "a dead program's attribute record under its name (a lost context): never in the key, from its binary (" +
                  std::to_string(s.name) + ": " + counts() + ")");
        std::lock_guard<std::mutex> lock(g_pc_mutex);
        for (auto it = g_pc_attribs.begin(); it != g_pc_attribs.end();) {
            it = it->second.size() == 1 && it->second[0].first == "elsewhere" ? g_pc_attribs.erase(it) : std::next(it);
        }
    }
    {   // a kept binary of the same texts whose attribute is elsewhere than the game put it: never drawn with
        new_run();
        const Small rec = small_program(0.75f, 3, false);
        check(rec.linked && rec.at != 3 && g_pc[0].misses == 1 && g_pc[0].saved == 1,
              "(a binary kept with its attribute at " + std::to_string(rec.at) + ", recorded at 3)");
        new_run();
        const Small s = small_program(0.75f, 3);
        check(is(s, 191, 3) && g_pc[0].hits == 0 && g_pc[0].refused == 1 && ::glGetError() == GL_NO_ERROR,
              "a binary of the same texts, its attribute elsewhere: refused, from the source, the attribute where the game "
              "put it (" + counts() + ")");
        new_run();
        const Small again = small_program(0.75f, 3);
        check(is(again, 191, 3) && g_pc[0].hits == 1, "and from its own binary after that");
        for (const fs::path& p : kept(dir)) {
            if (p != file) fs::remove(p);
        }
    }
    {   // another program's file under this one's name (the two sums: both must hold)
        new_run();
        small_program(0.25f, 3);
        fs::path other;
        for (const fs::path& p : kept(dir)) {
            if (p != file) other = p;
        }
        check(!other.empty(), "another text: another file");
        if (!other.empty()) {
            write_file(file, read_file(other));
            fs::remove(other);
            one("another program's file under its name: never drawn with, from the source", 0, 0, 1, 1);
        }
        new_run();
        const Small s = small_program(0.5f, 5);
        check(is(s, 128, 5) && g_pc[0].hits == 0 && g_pc[0].misses == 1,
              "the same texts, the attribute elsewhere: a program of its own, its attribute where the game put it");
    }
    {   // a driver update
        const fs::path stamp = dir / "driver.txt";
        check(fs::exists(stamp) && kept(dir).size() == 2, "the driver's stamp is written beside them");
        write_file(stamp, "0123456789abcdef\n");
        one("another driver's binaries (a headset update): all thrown away, from the source, kept again", 0, 1, 0, 1);
        one("and from its binary after that", 1, 0, 0, 1);
    }
    {   // the last run crashed as the driver took one
        g_test_crash = crash::kPhaseProgramCache;
        one("the last run crashed in the driver as it took one: all thrown away, none used or kept this start", 0, 0, 0, 0);
        g_test_crash = "";
        one("the start after: kept again", 0, 1, 0, 1);
    }
    set_program_cache(false, d);
    one("the option turned off in play: from the source, nothing counted", 0, 0, 0, 1);
    set_program_cache(true, d);
    one("turned on again in play: from its binary", 1, 0, 0, 1);
    {   // a program that does not link keeps no file and says so to the game as before
        new_run();
        const GLuint p = ::glCreateProgram();
        h_glLinkProgram(p);
        GLint ok = 1;
        ::glGetProgramiv(p, GL_LINK_STATUS, &ok);
        check(ok == 0 && kept(dir).size() == 1, "a program that does not link: not linked for the game, nothing kept");
        h_glDeleteProgram(p);
    }
    set_program_cache(true, (dir / "driver.txt" / "no").string());  // (a file is no folder)
    new_run();
    check(is(small_program(0.5f, 3), 128, 3) && g_pc[0].saved == 0, "a folder that cannot be written: from the source");
    std::printf("program_cache_test: %d FAILED\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
}  // namespace
}  // namespace tvr::glx

int main(int argc, char** argv) { return tvr::glx::cache_main(argc > 1 ? argv[1] : "."); }
