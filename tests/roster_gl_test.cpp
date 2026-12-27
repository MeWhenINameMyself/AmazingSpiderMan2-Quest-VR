// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 62): a character drawn in his body's place (gl/roster_draw.inl in gl/gl_layer.cpp) on a real GLES 3 driver, with the
// harness of tests/gl_stereo_test.cpp round it: a small fake game draws HIS SUIT (its body, a small piece of it, the mask's lenses
// it skins itself, his shadow in the sun's map) and somebody else straight after him with nothing set again; the truth draws the
// character's own files with plain GL calls. Each eye's picture must be the truth's dot by dot: one view, two, two passes, both
// eyes at once. So: his draws swapped, other people's not, the shadow's model in the sun's map, the far one from 3 m on, all GL
// state put back, no hole while it is made, and with no character the very calls of a layer that knows of none.
// Run by tools/test_roster_gl.py.
#define main gl_stereo_main
#include "gl_stereo_test.cpp"
#undef main
#include "gl/skin_ik.cpp"
#include "gl/roster_face.h"

namespace tvr::glx {
namespace {
std::string g_files, g_also;  // (another folder to look in: --also)
std::vector<std::uint8_t> file_of(const std::string& name) {
    std::vector<std::uint8_t> out;
    std::FILE* f = std::fopen((g_files + "/" + name).c_str(), "rb");
    if (f == nullptr && !g_also.empty()) f = std::fopen((g_also + "/" + name).c_str(), "rb");
    if (f != nullptr) {
        std::uint8_t b[65536];
        size_t n;
        while ((n = std::fread(b, 1, sizeof b, f)) > 0) out.insert(out.end(), b, b + n);
        std::fclose(f);
    }
    return out;
}
std::shared_ptr<const CharacterFiles> files_of(int id) {
    static std::map<int, std::shared_ptr<const CharacterFiles>> had;
    auto& f = had[id];
    if (!f) {
        auto n = std::make_shared<CharacterFiles>();
        std::string why;
        if (!roster::gather('c', id, true, 90, file_of, *n, why)) std::printf("FAIL  character %d: %s\n", id, why.c_str()), std::exit(1);
        f = n;
    }
    return f;
}
// item 84: the face of `face` under the mask of `body`, made as vr/characters.cpp makes it
std::shared_ptr<const CharacterFiles> face_of_body(int body, int face) {
    static std::map<int, std::shared_ptr<const CharacterFiles>> had;
    auto& f = had[roster::face_id(body, face)];
    if (!f) {
        auto n = std::make_shared<CharacterFiles>();
        CharacterFiles his;
        std::string why;
        if (!roster::gather('c', face, false, 90, file_of, his, why) || !roster::dress_face(his, *files_of(body), *n, why)) std::printf("FAIL  face %d on %d: %s\n", face, body, why.c_str()), std::exit(1);
        f = n;
    }
    return f;
}
// item 104: his cape as the layer moved it, each frame (the truth is drawn after it, of the same points)
bool g_test_cape = false;
struct CapeSeen { std::shared_ptr<const CapeMade> made; std::vector<cape::Point> points; };
std::map<int, CapeSeen> g_cape_seen;

// a thing of his own: Peter's model, all of it on slot 0
std::shared_ptr<const CharacterFiles> thing() {
    static std::shared_ptr<const CharacterFiles> f;
    if (!f) {
        auto n = std::make_shared<CharacterFiles>(*files_of(0));
        n->id = 77;
        for (std::uint32_t k = 0; k < n->model.points; k++) {
            std::uint8_t* v = n->bytes.data() + n->model.points_at + k * roster::kPointBytes + 24;
            const std::uint8_t s[8] = {0, 0, 0, 0, 255, 0, 0, 0};
            std::memcpy(v, s, 8);
        }
        f = n;
    }
    return f;
}

// ---- his palette: the bind pose bent at the joints, where he stands
Mat4 about(const float at[3], int axis, float a) {
    Mat4 r = Mat4::identity();
    const int i = (axis + 1) % 3, j = (axis + 2) % 3;
    r.at(i, i) = r.at(j, j) = std::cos(a), r.at(i, j) = -std::sin(a), r.at(j, i) = std::sin(a);
    return move(at[0], at[1], at[2]) * r * move(-at[0], -at[1], -at[2]);
}
void u3(Game& g, GLint l, float x, float y, float z) { g.layer ? h_glUniform3f(l, x, y, z) : ::glUniform3f(l, x, y, z); }
struct Bend { const char* joint; int axis; float a; };
// His joints as the older rig has them at rest (gl/old_rig.inl: some cutscenes' actors); a joint with no slot of its own: its sibling's
Mat4 old_rest(int j) {
    const skin::JointRow& row = skin::kJoints[j];
    int s = row.slot;
    for (int k = 0; s < 0 && k < skin::kJoints_n; k++) {
        if (std::strstr(row.name, "Forearm") != nullptr && std::strstr(skin::kJoints[k].name, "ForeTwist") != nullptr && skin::kJoints[k].parent == row.parent) s = skin::kJoints[k].slot;
    }
    Mat4 m = Mat4::identity();
    for (int c = 0; s >= 0 && c < 4; c++) {
        for (int i = 0; i < 3; i++) m.at(i, c) = skin::kOldRig[s][c * 3 + i];
    }
    return m;
}
// `old_rig`: the pose as an actor on that rig has it; `for_his`: then the same pose for a model bound to his
void palette_of(const Mat4& stands, const std::vector<Bend>& bends, bool longer_legs, float out[54 * 16], bool old_rig = false, bool for_his = false) {
    Mat4 a[skin::kJoints_n];
    for (int j = 0; j < skin::kJoints_n; j++) {
        const skin::JointRow& row = skin::kJoints[j];
        a[j] = row.parent >= 0 ? a[row.parent] : stands;
        for (const Bend& b : bends) {
            if (std::strcmp(b.joint, row.name) != 0) continue;
            float at[3] = {row.pos[0], row.pos[1], row.pos[2]};
            if (old_rig) { const Mat4 r = old_rest(j); for (int i = 0; i < 3; i++) at[i] = r.at(i, 0) * row.pos[0] + r.at(i, 1) * row.pos[1] + r.at(i, 2) * row.pos[2] + r.at(i, 3); }
            a[j] = a[j] * about(at, b.axis, b.a);
        }
        if (longer_legs && std::strstr(row.name, "Calf") != nullptr && std::strstr(row.name, "Twist") == nullptr) a[j] = a[j] * move(0, 0, -14);
        if (row.slot >= 0 && row.slot < 54) { const Mat4 m = for_his ? a[j] * old_rest(j) : a[j]; std::memcpy(out + row.slot * 16, m.m, 64); }
    }
}
float g_floor = -31;  // (a case that looks at his head stands him lower and nearer)
Mat4 stand(float x, float z) {  // the game's axes (Z up, he faces -Y) into this fake game's (Y up, he faces the camera), 0.35 a cm
    Mat4 m{};
    m.at(0, 0) = 0.35f, m.at(2, 1) = -0.35f, m.at(1, 2) = 0.35f, m.at(3, 3) = 1;
    return move(x, g_floor, z) * m;
}

// 1.0.1 (item 67): the web wings (gl/wings_draw.inl): the net as it is after so many frames, made here from nothing
bool g_test_wings = false;
wings::Look wings_look(int frame) {
    wings::Look l;
    l.grown = std::min(1.0f, 0.55f + 0.1f * static_cast<float>(frame)), l.rgb = 0x86f59a, l.wind = 30, l.dt = 1.0f / 72;
    l.spread[0] = 0.8f, l.spread[1] = 0.5f, l.push[0] = 1;
    return l;
}
// 1.0.1 (item 101): after-images (gl/after_images.h): he goes 48 cm to the side a frame, a frame is 0.08 s
bool g_test_after = false;
constexpr float kAfterStrong = 0.6f;
struct Who : ShadowMap {
    after::Images kept;  // (the truth's own, by the same rule)
    long after_drawn = 0;
    void draw_after(const float* pal) {
        const double now = 1 + 0.08 * after_frame;
        after::Shown show[after::kMost];
        const int k = kept.show(now, pal, 0.35f, 2, show);
        after_drawn = k;
        const GLint bones = ::glGetUniformLocation(body.name, "BoneMatrices");
        ::glEnable(GL_BLEND), ::glDepthMask(GL_FALSE), ::glBlendFuncSeparate(GL_CONSTANT_COLOR, GL_ONE, GL_ZERO, GL_ONE);
        const GLuint own_shine = std::exchange(plain[0].shine, black);
        for (int i = 0; i < k; i++) {
            const float a = std::min(1.0f, kAfterStrong * show[i].alpha);
            ::glBlendColor(a, 0.72f * a, 0.45f * a, a), ::glUniformMatrix4fv(bones, 54, GL_FALSE, show[i].image->bones);
            draw_plain(body, *f, plain[0], roster::kShadow, true, nullptr);
        }
        plain[0].shine = own_shine;
        ::glDisable(GL_BLEND), ::glDepthMask(GL_TRUE), ::glUniformMatrix4fv(bones, 54, GL_FALSE, pal);
        kept.keep(now, id, pal, 54, 0.35f);
    }
    int after_frame = 0;
    int id;             // the character; -1 his own suit
    float away;         // where he stands
    bool object, lens_first, shop, old_rig;  // shop: the game's menu comes up and shows a body of his elsewhere; old_rig: an actor of a cutscene's
    std::shared_ptr<const CharacterFiles> f, own;
    // item 84: whose face is under his mask (-1 none), made for `made_for`; own_eyes: his head is folded away in this frame's own draws
    struct Bare { int face, made_for; bool own_eyes; } bare;
    std::shared_ptr<const CharacterFiles> ff;
    Prog body, line, caster, receiver, rim;
    GLuint suit_points = 0, suit_bones = 0, suit_corners = 0, suit_picture = 0, bumps = 0, shine = 0, fx = 0;
    GLsizei suit_count = 0;
    struct Plain { GLuint vb = 0, ib = 0, shine = 0; std::vector<GLuint> pic; } plain[3];
    GLuint flat = 0, black = 0;
    CharacterStatus last, begun;
    Who(int character, float z, bool with_object = false, bool lens_before = false, bool in_shop = false, bool old = false, Bare under = Bare{-1, -1, false})
        : id(character), away(z), object(with_object), lens_first(lens_before), shop(in_shop), old_rig(old), bare(under) {
        if (id >= 0) f = files_of(id);
        if (bare.face >= 0) ff = face_of_body(bare.made_for, bare.face);
        own = files_of(27);  // (his suit's stand-in: another model in the game's own layout)
        frames = id >= 0 ? (ff ? face_from() + 4 : from() + 3) : 4;
    }
    // a piece a frame: the points, the triangles, each picture, then whole; one frame more to know his body among his draws. His
    // object follows, a piece a frame too
    int first_seen() const { return 3 + static_cast<int>(f->pictures.size()); }
    int from() const { return object ? first_seen() + 2 + static_cast<int>(thing()->pictures.size()) : first_seen(); }
    int face_from() const { return from() + (object ? 3 : 2) + static_cast<int>(ff->pictures.size()); }  // (his body is whole a frame before it is known, his object the frame it is drawn)
    static bool mask_off(int frame, int from) { return frame < from || frame != from + 1; }  // (asked for from the start; on again for one frame)
    bool face_there(int frame, bool sun) const { return ff && bare.made_for == id && frame >= face_from() && mask_off(frame, face_from()) && (sun || !bare.own_eyes); }
    bool at_shop(int frame) const { return shop && frame > first_seen(); }
    bool swapped(int frame) const { return id >= 0 && !at_shop(frame) && frame >= first_seen(); }
    bool thing_there(int frame) const { return object && frame >= from(); }
    static std::string skin_vs(const std::string& more, const std::string& say) {
        return Game::head() + "attribute vec3 position, normal, tangent, binormal; attribute vec2 texcoord0; attribute vec4 SkinIndices, SkinWeights;\n"
               "uniform mat4 ViewProjection; uniform mat4 BoneMatrices[54]; uniform vec4 WeightMask; uniform vec3 EyePos; uniform float SilhouetteSize;\n" + more +
               "void main() { vec4 w = SkinWeights * WeightMask; vec3 locP = vec3(0.0), n = vec3(0.0), t = vec3(0.0), b = vec3(0.0);\n"
               "  for (int i = 0; i < 4; i++) { mat4 m = BoneMatrices[int(SkinIndices[i])]; locP += w[i] * (m * vec4(position, 1.0)).xyz; n += w[i] * (m * vec4(normal, 0.0)).xyz;\n"
               "    t += w[i] * (m * vec4(tangent, 0.0)).xyz; b += w[i] * (m * vec4(binormal, 0.0)).xyz; }\n" + say + "}\n";
    }
    GLuint pictured(Game& g, std::uint8_t r, std::uint8_t gr, std::uint8_t b) {
        GLuint t = 0;
        g.gl.glGenTextures(1, &t);
        g.gl.glBindTexture(GL_TEXTURE_2D, t);
        const std::uint8_t px[4] = {r, gr, b, 200};
        g.gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        g.gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        return t;
    }
    void make_plain(const CharacterFiles& c, Plain& p) {
        ::glGenBuffers(1, &p.vb), ::glGenBuffers(1, &p.ib);
        ::glBindBuffer(GL_ARRAY_BUFFER, p.vb);
        ::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.model.points * roster::kPointBytes), c.bytes.data() + c.model.points_at, GL_STATIC_DRAW);
        ::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ib);
        ::glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.model.corners * 2u), c.bytes.data() + c.model.corners_at, GL_STATIC_DRAW);
        for (const auto& q : c.pictures) {
            GLuint t = 0;
            ::glGenTextures(1, &t);
            ::glBindTexture(GL_TEXTURE_2D, t);
            GLint level = 0;
            for (const auto& z : q.picture.sizes) {
                if (q.picture.etc2) ::glCompressedTexImage2D(GL_TEXTURE_2D, level++, GL_COMPRESSED_RGB8_ETC2, z.w, z.h, 0, static_cast<GLsizei>(z.bytes), q.bytes.data() + z.at);
                else ::glTexImage2D(GL_TEXTURE_2D, level++, GL_RGBA, z.w, z.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, q.bytes.data() + z.at);
            }
            ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            p.pic.push_back(t);
        }
    }
    void init(Game& g) override {
        ShadowMap::init(g);
        body = g.program(skin_vs("varying vec3 vN, vT, vB, vE;\n", "  gl_Position = ViewProjection * vec4(locP, 1.0); vN = n; vT = t; vB = b; vE = EyePos - locP; v_uv = texcoord0; v_col = vec4(1.0);\n"),
                         Game::head() + "varying vec3 vN, vT, vB, vE; uniform sampler2D DiffuseMapSampler, NormalMapSampler, SpecularMapSampler, FxMapSampler; uniform vec3 CharDiffuseColor;\n"
                         "void main() { vec3 bump = texture2D(NormalMapSampler, v_uv).rgb * 2.0 - 1.0; vec3 n = normalize(vN + vT * bump.x - vB * bump.y);\n"
                         "  vec4 d = texture2D(DiffuseMapSampler, v_uv); d.rgb += texture2D(FxMapSampler, v_uv).rgb * (1.0 - d.a);\n"
                         "  float l = 0.4 + 0.6 * max(dot(n, vec3(0.36, 0.48, 0.8)), 0.0); float s = pow(max(dot(n, normalize(vE)), 0.0), 8.0);\n"
                         "  gl_FragColor = vec4(d.rgb * l * CharDiffuseColor + s * texture2D(SpecularMapSampler, v_uv).rgb * 0.5, 1.0); }\n");
        line = g.program(skin_vs("", "  gl_Position = ViewProjection * vec4(locP + n * SilhouetteSize, 1.0); v_uv = vec2(0.0); v_col = vec4(1.0);\n"),
                         Game::head() + "uniform vec3 SilhouetteColor; void main() { gl_FragColor = vec4(SilhouetteColor, 1.0); }\n");
        caster = g.program(Game::head() + "attribute vec3 position; attribute vec4 SkinWeights, SkinIndices; uniform vec4 WeightMask;\n"
                           "uniform mat4 BoneMatrices[54], wvp; void main() { vec3 locP = vec3(0.0); for (int i = 0; i < 4; i++) { int index = int(SkinIndices[i]);\n"
                           "  locP += SkinWeights[i] * WeightMask[i] * (BoneMatrices[index] * vec4(position.xyz, 1)).xyz; }\n  gl_Position = wvp*vec4(locP, 1.0); }\n",
                           Game::head() + "void main() { gl_FragColor = vec4(1.0); }\n");
        receiver = g.program(Game::head() + "attribute vec3 position; attribute vec4 color; uniform mat4 ViewProjection;\n"
                             "void main() { gl_Position = ViewProjection * vec4(position, 1.0); v_uv = position.xy * vec2(0.009, 0.014) + 0.5; v_col = color; }\n",
                             Game::head() + "uniform sampler2D ShadowMap; void main() { gl_FragColor = v_col * (texture2D(ShadowMap, v_uv).r < 0.9 ? 0.3 : 1.0); }\n");
        rim = g.program(LensRims::vs(), LensRims::fs());
        // his suit as the game has it: 56 bytes a point, slots and weights in a second buffer of 20
        const auto& m = own->model;
        std::vector<float> pts;
        std::vector<std::uint8_t> bones;
        for (std::uint32_t k = 0; k < m.points; k++) {
            const std::uint8_t* v = own->bytes.data() + m.points_at + k * roster::kPointBytes;
            float p[3], uv[2];
            std::memcpy(p, v, 12), std::memcpy(uv, v + 16, 8);
            const auto n = [&](int e) { return static_cast<float>(static_cast<std::int8_t>(v[12 + e])) / 127.0f; };
            pts.insert(pts.end(), {p[0], p[1], p[2], n(0), n(1), n(2), uv[0], uv[1], 1, 0, 0, 0, 1, 0});
            float w[4];
            for (int e = 0; e < 4; e++) w[e] = static_cast<float>(v[28 + e]) / 255.0f;
            bones.insert(bones.end(), v + 24, v + 28);
            const auto* b = reinterpret_cast<const std::uint8_t*>(w);
            bones.insert(bones.end(), b, b + 16);
        }
        suit_count = static_cast<GLsizei>(m.level_corners[0]);
        suit_points = g.buffer(GL_ARRAY_BUFFER, pts.data(), pts.size() * 4);
        suit_bones = g.buffer(GL_ARRAY_BUFFER, bones.data(), bones.size());
        suit_corners = g.buffer(GL_ELEMENT_ARRAY_BUFFER, own->bytes.data() + m.corners_at, m.corners * 2u);
        suit_picture = pictured(g, 220, 40, 60), bumps = pictured(g, 150, 110, 230), shine = pictured(g, 200, 200, 200), fx = pictured(g, 0, 90, 0);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        if (g.layer) {
            last = begun = character_status();
            set_character(id, object ? 77 : -1);
            set_character_menu(false, nullptr);
            if (id >= 0) give_character(f, false);
            if (object) give_character(thing(), true);
            // (asked for as the port asks: for the body he has; a face made for another one is no use to it)
            set_character_face(ff ? ff->id : -1);
            if (ff) give_character_face(ff);
            skin::Targets t;
            t.on = t.hide_head = bare.own_eyes;
            skin::set_targets(t);
            const Mat4 at = thing_at();
            set_extra_place(object ? at.m : nullptr);
        } else if (id >= 0) {
            make_plain(*f, plain[0]);
            if (object) make_plain(*thing(), plain[1]);
            if (ff) make_plain(*ff, plain[2]);
            const auto one = [](GLuint& t, std::uint8_t r, std::uint8_t gr, std::uint8_t b) { ::glGenTextures(1, &t); ::glBindTexture(GL_TEXTURE_2D, t); const std::uint8_t px[4] = {r, gr, b, 255}; ::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); };
            one(flat, 128, 128, 255), one(black, 0, 0, 0);
            for (int k = 0; k < 3; k++) one(plain[k].shine, 90, 90, 90);
            ::glBindTexture(GL_TEXTURE_2D, g.white);
            ::glBindBuffer(GL_ARRAY_BUFFER, 0), ::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        }
        g.check("his suit's start");
    }
    Mat4 thing_at() const { return stand(-34, away - 12) * move(0, 0, 60); }
    void suit_layout(Game& g, const Prog& p) {
        const auto at = [&](const char* n) { return ::glGetAttribLocation(p.name, n); };
        const auto put = [&](GLint a, GLint size, GLenum type, GLsizei stride, size_t offset) {
            if (a < 0) return;
            g.gl.glEnableVertexAttribArray(static_cast<GLuint>(a));
            g.gl.glVertexAttribPointer(static_cast<GLuint>(a), size, type, GL_FALSE, stride, at_byte(offset));
        };
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, suit_points);
        put(at("position"), 3, GL_FLOAT, 56, 0), put(at("normal"), 3, GL_FLOAT, 56, 12), put(at("texcoord0"), 2, GL_FLOAT, 56, 24), put(at("tangent"), 3, GL_FLOAT, 56, 32), put(at("binormal"), 3, GL_FLOAT, 56, 44);
        g.gl.glBindBuffer(GL_ARRAY_BUFFER, suit_bones);
        put(at("SkinIndices"), 4, GL_UNSIGNED_BYTE, 20, 0), put(at("SkinWeights"), 4, GL_FLOAT, 20, 4);
        g.gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, suit_corners);
    }
    void all_off(Game& g) { for (GLuint i = 0; i < 8; i++) g.gl.glDisableVertexAttribArray(i); }
    // the character itself, plain GL, in the program in use
    void draw_plain(const Prog& p, const CharacterFiles& c, const Plain& m, int level, bool shaded, const float* place, bool no_mask = false) {
        GLint was_a[8][7], array = 0, element = 0, unit = 0, tex[4];
        const void* was_p[8];
        ::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array), ::glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &element), ::glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        for (GLuint i = 0; i < 8; i++) {
            const GLenum what[6] = {GL_VERTEX_ATTRIB_ARRAY_ENABLED, GL_VERTEX_ATTRIB_ARRAY_SIZE, GL_VERTEX_ATTRIB_ARRAY_TYPE, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, GL_VERTEX_ATTRIB_ARRAY_STRIDE, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING};
            for (int k = 0; k < 6; k++) ::glGetVertexAttribiv(i, what[k], &was_a[i][k]);
            void* q = nullptr;
            ::glGetVertexAttribPointerv(i, GL_VERTEX_ATTRIB_ARRAY_POINTER, &q);
            was_p[i] = q;
            ::glDisableVertexAttribArray(i);
        }
        for (int k = 0; k < 4; k++) ::glActiveTexture(GL_TEXTURE1 + static_cast<GLenum>(k)), ::glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex[k]);
        const GLint bones = ::glGetUniformLocation(p.name, "BoneMatrices");
        float first[16];
        ::glGetUniformfv(p.name, bones, first);
        if (place != nullptr) ::glUniformMatrix4fv(bones, 1, GL_FALSE, place);
        ::glBindBuffer(GL_ARRAY_BUFFER, m.vb), ::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ib);
        const auto put = [&](const char* n, GLint size, GLenum type, GLboolean norm, size_t offset) {
            const GLint a = ::glGetAttribLocation(p.name, n);
            if (a >= 0) ::glEnableVertexAttribArray(static_cast<GLuint>(a)), ::glVertexAttribPointer(static_cast<GLuint>(a), size, type, norm, 32, at_byte(offset));
        };
        put("position", 3, GL_FLOAT, GL_FALSE, 0), put("normal", 3, GL_BYTE, GL_TRUE, 12), put("texcoord0", 2, GL_FLOAT, GL_FALSE, 16), put("SkinIndices", 4, GL_UNSIGNED_BYTE, GL_FALSE, 24), put("SkinWeights", 4, GL_UNSIGNED_BYTE, GL_TRUE, 28);
        ::glUniform4f(::glGetUniformLocation(p.name, "WeightMask"), 1, 1, 1, 1);
        for (size_t i = 0; i < c.model.parts.size(); i++) {
            if (shaded) {
                const int lent = i < c.borrowed.size() ? c.borrowed[i] : -1;  // (his collar: the body's own picture)
                const GLuint t[4] = {lent >= 0 ? plain[0].pic[static_cast<size_t>(lent)] : m.pic[c.picture_of[i]], flat, m.shine, black};
                for (int k = 0; k < 4; k++) ::glActiveTexture(GL_TEXTURE1 + static_cast<GLenum>(k)), ::glBindTexture(GL_TEXTURE_2D, t[k]);
            }
            const roster::Part& q = c.model.parts[i];
            if (!no_mask) {
                ::glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(q.corners[level]), GL_UNSIGNED_SHORT, at_byte(q.first[level] * size_t{2}));
                continue;
            }
            const std::uint32_t stays = q.head[level][roster::kStays], mask = q.head[level][roster::kCloth] + q.head[level][roster::kRim] + q.head[level][roster::kLens];
            ::glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(q.corners[level] - mask - stays), GL_UNSIGNED_SHORT, at_byte(q.first[level] * size_t{2}));
            ::glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(stays), GL_UNSIGNED_SHORT, at_byte((q.first[level] + q.corners[level] - stays) * size_t{2}));
        }
        if (place != nullptr) ::glUniformMatrix4fv(bones, 1, GL_FALSE, first);
        for (int k = 0; k < 4; k++) ::glActiveTexture(GL_TEXTURE1 + static_cast<GLenum>(k)), ::glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex[k]));
        ::glActiveTexture(static_cast<GLenum>(unit));
        for (GLuint i = 0; i < 8; i++) {
            ::glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(was_a[i][5]));
            if (was_a[i][5] != 0) ::glVertexAttribPointer(i, was_a[i][1], static_cast<GLenum>(was_a[i][2]), static_cast<GLboolean>(was_a[i][3]), was_a[i][4], was_p[i]);
            if (was_a[i][0]) ::glEnableVertexAttribArray(i);
            else ::glDisableVertexAttribArray(i);
        }
        ::glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array)), ::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(element));
    }
    // the net, plain GL: right before his body, in the scene and in the sun's map, not with his outline
    void draw_wings(Game& g, const Prog& p, bool shaded) {
        wings::Net net[2];
        for (int k = 0; k <= g.frame; k++) for (int s = 0; s < 2; s++) wings::step(net[s], wings_look(k), s);
        std::vector<wings::Point> pts;
        wings::build(net, wings_look(g.frame), pts);
        const std::vector<std::uint16_t> c = wings::corners();
        GLint array = 0, tex = 0;
        ::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array), ::glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
        Plain m;
        ::glGenBuffers(1, &m.vb), ::glBindBuffer(GL_ARRAY_BUFFER, m.vb), ::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pts.size() * 32), pts.data(), GL_STATIC_DRAW);
        ::glGenBuffers(1, &m.ib), ::glBindBuffer(GL_ARRAY_BUFFER, m.ib), ::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.size() * 2), c.data(), GL_STATIC_DRAW);
        ::glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array));
        const auto one = [](GLuint& t, std::uint8_t r, std::uint8_t gr, std::uint8_t b) {
            const std::uint8_t px[4] = {r, gr, b, 255};
            ::glGenTextures(1, &t), ::glBindTexture(GL_TEXTURE_2D, t), ::glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            for (GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) ::glTexParameteri(GL_TEXTURE_2D, e, GL_NEAREST);
        };
        m.pic.push_back(0);
        one(m.pic[0], 0x86, 0xf5, 0x9a), one(m.shine, 110, 110, 110);
        if (flat == 0) one(flat, 128, 128, 255), one(black, 0, 0, 0);
        ::glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex));
        CharacterFiles w;
        w.model.parts.resize(1), w.picture_of = {0}, w.model.parts[0].corners[0] = static_cast<std::uint32_t>(wings::kCorners), w.model.parts[0].first[0] = 0;
        draw_plain(p, w, m, 0, shaded, nullptr);
    }
    // him: his body and a small piece of him (the layer: always his suit's; the truth: what must be seen)
    void him(Game& g, const Prog& p, bool shaded, bool sun, const float* pal, const float mask[4]) {
        const GLint bones = g.gl.glGetUniformLocation(p.name, "BoneMatrices"), wm = g.gl.glGetUniformLocation(p.name, "WeightMask");
        g.gl.glUniformMatrix4fv(bones, 54, GL_FALSE, pal);
        g.gl.glUniform4f(wm, mask[0], mask[1], mask[2], mask[3]);
        if (g_test_wings && !g.layer && g.frame > 0 && (shaded || sun)) draw_wings(g, p, shaded), ::glUniform4f(wm, mask[0], mask[1], mask[2], mask[3]);
        if (g.layer || !swapped(g.frame)) {
            State was = g_state;
            g.gl.glDrawElements(GL_TRIANGLES, suit_count - 300, GL_UNSIGNED_SHORT, at_byte(0));
            g.gl.glDrawElements(GL_TRIANGLES, 300, GL_UNSIGNED_SHORT, at_byte(static_cast<size_t>(suit_count - 300) * 2));
            if (g.layer) same_state(g, was, p, pal, mask);
            return;
        }
        const int level = sun ? roster::kShadow : away < -80 && g.frame > first_seen() ? roster::kFar : roster::kNear;
        if (old_rig) ::glUniformMatrix4fv(bones, 54, GL_FALSE, g_fixed);
        const bool face = face_there(g.frame, sun);
        const auto worn = g_test_cape ? g_cape_seen.find(g.frame) : g_cape_seen.end();
        if (worn != g_cape_seen.end()) {  // (himself without it, then it)
            const CapeMade& c = *worn->second.made;
            Plain without = plain[0], it = plain[0];
            GLint array = 0;
            ::glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array);
            const auto buffer = [](GLuint& b, const void* d, size_t n) { ::glGenBuffers(1, &b), ::glBindBuffer(GL_ARRAY_BUFFER, b), ::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(n), d, GL_STATIC_DRAW); };
            buffer(without.ib, c.bare.data(), c.bare.size() * 2), buffer(it.ib, c.cape.corners.data(), c.cape.corners.size() * 2), buffer(it.vb, worn->second.points.data(), worn->second.points.size() * 32);
            ::glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array));
            draw_plain(p, *f, without, level, shaded, nullptr, face);
            CharacterFiles w;
            w.model.parts.resize(1), w.picture_of = {f->picture_of[static_cast<size_t>(c.part)]};
            w.model.parts[0].corners[level] = c.cape.count[level], w.model.parts[0].first[level] = c.cape.first[level];
            draw_plain(p, w, it, level, shaded, nullptr);
        } else {
            draw_plain(p, *f, plain[0], level, shaded, nullptr, face);
        }
        if (face) draw_plain(p, *ff, plain[2], level, shaded, nullptr);
        if (g_test_after && shaded) after_frame = g.frame, draw_after(pal);
        if (thing_there(g.frame)) { const Mat4 at = thing_at(); draw_plain(p, *thing(), plain[1], level, shaded, at.m); }
        ::glUniform4f(wm, mask[0], mask[1], mask[2], mask[3]);
        if (old_rig) ::glUniformMatrix4fv(bones, 54, GL_FALSE, pal);
    }
    const float* g_fixed = nullptr;
    void same_state(Game& g, const State& was, const Prog& prog, const float* pal, const float mask[4]) {
        const State& now = g_state;
        bool same = was.array_buffer == now.array_buffer && was.element_buffer == now.element_buffer && was.active_unit == now.active_unit && was.program == now.program && was.draw_fb == now.draw_fb;
        same = same && was.blend == now.blend && was.depth_mask == now.depth_mask && was.src_rgb == now.src_rgb && was.dst_rgb == now.dst_rgb && was.src_alpha == now.src_alpha && was.dst_alpha == now.dst_alpha && std::equal(was.blend_color, was.blend_color + 4, now.blend_color);
        for (int i = 0; i < kUnits; i++) same = same && was.tex2d[i] == now.tex2d[i];
        for (int i = 0; i < kAttribs; i++) {
            const AttribState &a = was.attrib[i], &b = now.attrib[i];
            same = same && a.enabled == b.enabled && a.size == b.size && a.type == b.type && a.normalized == b.normalized && a.stride == b.stride && a.pointer == b.pointer && a.buffer == b.buffer;
        }
        // the program's own values too, as the layer has them and as the driver has them (what the next draw would be made with)
        float bone[16], w[4], got[16];
        same = same && roster_value(*g_cur_prog, ::glGetUniformLocation(prog.name, "BoneMatrices"), kM4, bone, 16) && std::memcmp(bone, pal, 64) == 0 && std::memcmp(g_cur_prog->uniforms[static_cast<size_t>(::glGetUniformLocation(prog.name, "BoneMatrices"))].data.data(), pal, 54 * 64) == 0;
        same = same && roster_value(*g_cur_prog, ::glGetUniformLocation(prog.name, "WeightMask"), kU4f, w, 4) && std::memcmp(w, mask, 16) == 0;
        if (!g_mv_known && !g_ro_now.in) ::glGetUniformfv(prog.name, ::glGetUniformLocation(prog.name, "WeightMask"), got), same = same && std::memcmp(got, mask, 16) == 0;
        if (!same && g.error.empty()) g.error = "the game's state is not put back after him";
    }
    void lens(Game& g, float x, float y, float z, int cell) {  // 756 indices the game skinned itself: his mask's lenses' outline
        g.use(rim);
        const GLint wvp = g.gl.glGetUniformLocation(rim.name, "wvp"), colour = g.gl.glGetUniformLocation(rim.name, "SilhouetteColor");
        g.matrix(wvp, g.layer ? g.view_projection() : g.corr * g.view_projection());
        g.gl.glUniform4f(colour, 1, 1, 1, 1);
        engine_defaults(g, rim, true);
        std::vector<Vtx> v;
        const Color c = color_of(cell);
        for (int i = 0; i < 126; i++) {
            const float a = static_cast<float>(i % 14) * 0.25f, b = static_cast<float>(i / 14) * 0.35f;
            for (int k = 0; k < 4; k++) v.push_back({x + 4 * (a - 1.7f + ((k == 1 || k == 2) ? 0.2f : 0.0f)), y + 4 * (b - 1.5f + (k >= 2 ? 0.3f : 0.0f)), z, 0, 0, c, 255});
        }
        g.arrays();
        g.draw_batch(v);
    }
    void before(Game& g, Mat4*) override { cape::Look cl; cl.on = g_test_cape, cl.held = g.frame > 6; set_cape(cl); while (g_cape.busy) std::this_thread::sleep_for(std::chrono::milliseconds(1)); set_character_bare(ff && mask_off(g.frame, face_from())); set_web_wings(g_test_wings ? wings_look(g.frame) : wings::Look{}); const float feet[3] = {6, -31, away}; set_character_menu(at_shop(g.frame), g.frame % 2 == 0 ? feet : nullptr); }  // (as the port: before begin_frame)
    void frame(Game& g) override {
        float pal[54 * 16], fixed[54 * 16], other[54 * 16];
        const float t = 0.15f * static_cast<float>(g.frame);
        const std::vector<Bend> bends = {{"Bip001_L_UpperArm", 1, 0.7f - t}, {"Bip001_L_Forearm", 0, 0.8f + t}, {"Bip001_R_UpperArm", 1, -0.4f}, {"Bip001_R_Hand", 2, 0.5f}, {"Bip001_L_Thigh", 0, -0.6f + t}, {"Bip001_L_Calf", 0, 0.7f}, {"Bip001_Head", 2, 0.4f}};
        if (g.layer) g_after.clock = g_test_after ? 1 + 0.08 * g.frame : -1, set_after_images(g_test_after ? 2 : 0, kAfterStrong);
        const float his_x = g_test_after ? -42.0f + 17.0f * static_cast<float>(std::max(0, g.frame - first_seen())) : 6.0f;
        const Mat4 here = at_shop(g.frame) ? stand(-30, away - 110) : stand(his_x, away);  // (the shop's body: 3.3 m from where he stands)
        palette_of(here, bends, false, pal, old_rig);
        palette_of(here, bends, false, fixed, old_rig, old_rig);
        g_fixed = fixed;
        palette_of(stand(36, away - 10), {{"Bip001_R_UpperArm", 1, 0.6f}}, true, other);  // (somebody else: other legs than his)
        const float whole[4] = {1, 1, 1, 1}, three[4] = {1, 0.55f, 1, 1};
        // the sun's map
        g.gl.glBindFramebuffer(GL_FRAMEBUFFER, fb);
        g.gl.glViewport(0, 0, 128, 128);
        g.gl.glEnable(GL_DEPTH_TEST);
        g.gl.glDisable(GL_BLEND);
        g.gl.glDepthMask(GL_TRUE);
        g.gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        g.use(caster);
        Mat4 light = Mat4::identity();
        light.at(0, 0) = 1 / 50.0f, light.at(1, 1) = 1 / 32.0f, light.at(2, 2) = -1 / 200.0f;
        g.matrix(g.gl.glGetUniformLocation(caster.name, "wvp"), light);
        all_off(g);
        suit_layout(g, caster);
        him(g, caster, false, true, pal, whole);
        all_off(g);
        // the scene: a wall that takes his shadow, him, his outline, somebody else straight after with nothing set again
        g.begin_scene();
        g.use(receiver);
        g.camera_matrix(receiver);
        g.gl.glUniform1i(g.gl.glGetUniformLocation(receiver.name, "ShadowMap"), 0);
        g.gl.glBindTexture(GL_TEXTURE_2D, depth);
        std::vector<Vtx> wall = cells(0, 24, 5, -140.0f);
        for (Vtx& v : wall) v.x *= 15, v.y *= 26;
        g.draw_batch(wall);
        g.gl.glBindTexture(GL_TEXTURE_2D, g.white);
        const float head_y = g_floor + 0.35f * 172;
        if (lens_first && (g.layer || !swapped(g.frame))) lens(g, his_x, head_y, away + 16, 4);
        all_off(g);
        g.use(line);
        g.camera_matrix(line);
        u3(g, g.gl.glGetUniformLocation(line.name, "SilhouetteColor"), 0.05f, 0.1f, 0.2f);
        g.gl.glUniform1f(g.gl.glGetUniformLocation(line.name, "SilhouetteSize"), 1.5f);
        suit_layout(g, line);
        g.gl.glEnable(GL_CULL_FACE);
        g.gl.glCullFace(GL_FRONT);
        him(g, line, false, false, pal, whole);
        g.gl.glDisable(GL_CULL_FACE);
        all_off(g);
        g.use(body);
        g.camera_matrix(body);
        const auto loc = [&](const char* n) { return g.gl.glGetUniformLocation(body.name, n); };
        u3(g, loc("EyePos"), 0, 0, 0);
        u3(g, loc("CharDiffuseColor"), 1, 0.95f, 0.9f);
        const char* const names[4] = {"DiffuseMapSampler", "NormalMapSampler", "SpecularMapSampler", "FxMapSampler"};
        const GLuint pics[4] = {suit_picture, bumps, shine, fx};
        for (int k = 0; k < 4; k++) {
            g.gl.glUniform1i(loc(names[k]), 1 + k);
            g.gl.glActiveTexture(GL_TEXTURE1 + static_cast<GLenum>(k));
            g.gl.glBindTexture(GL_TEXTURE_2D, pics[k]);
        }
        suit_layout(g, body);
        him(g, body, true, false, pal, three);
        g.gl.glUniformMatrix4fv(loc("BoneMatrices"), 54, GL_FALSE, other);
        g.gl.glDrawElements(GL_TRIANGLES, suit_count, GL_UNSIGNED_SHORT, at_byte(0));
        for (int k = 3; k >= 0; k--) g.gl.glActiveTexture(GL_TEXTURE1 + static_cast<GLenum>(k)), g.gl.glBindTexture(GL_TEXTURE_2D, 0);
        g.gl.glActiveTexture(GL_TEXTURE0);
        all_off(g);
        // his mask's lenses (gone with his suit), and the same thing of somebody far off (stays)
        if (g.layer || !swapped(g.frame)) lens(g, at_shop(g.frame) ? -30.0f : his_x, head_y, at_shop(g.frame) ? away - 94 : away + 16, 9);  // (on the body it belongs to)
        lens(g, 40, -20, away, 8);
        g.end_scene();
        if (g.layer && g_test_cape) {
            const CapeStatus c = cape_status();
            if (g_cape.live && g_cape.stepped == g_frame) {
                std::vector<cape::Point> points = g_cape.made->plans.rest;
                for (std::size_t i = 0; i < std::min(points.size(), g_cape.out.size()); i++) std::copy(g_cape.out[i].p, g_cape.out[i].p + 3, points[i].p), std::copy(g_cape.out[i].n, g_cape.out[i].n + 4, points[i].n);
                g_cape_seen[g.frame] = {g_cape.made, std::move(points)};
            }
            const bool now = g_cape_seen.count(g.frame) != 0;
            if (g.frame < first_seen() ? now : g.frame >= first_seen() + 2 && !now) g.error = "frame " + std::to_string(g.frame) + ": his cape is " + (now ? "there before him" : "not moved");  // (looked for as soon as he is there)
            // (behind the camera none of it is worked out but for the sun's map; before it, once a frame, as many points as the fullest level drawn)
            const bool behind = away > 0;
            // (in the frame after he came nearer or went far off: still as many as the frame before asked for)
            const long level = away < -80 && g.frame > first_seen() ? c.points[roster::kFar] + (g.frame == first_seen() + 1 ? c.points[roster::kNear] : 0) : c.points[roster::kNear], all = c.points[0] + c.points[1] + c.points[2];
            if (now && g.error.empty() && (c.hidden != (behind ? 2 : 0) || (behind ? c.points[roster::kShadow] != 1 || all != 1 : level != 1 || all > (g.frame > first_seen() + 3 ? 1 : 2))))
                g.error = "frame " + std::to_string(g.frame) + ": his cape's points worked out " + std::to_string(c.points[0]) + " / " + std::to_string(c.points[1]) + " / " + std::to_string(c.points[2]) + " times near / far / in the sun's map, " + std::to_string(c.hidden) + " draws without it";
            if (now && behind) {  // the selfie's lens takes the eyes' draws and may see him: then nothing of him is left out
                const long held = g_hold_frame, without = g_sl.without_frame;
                int asked = 0, wrong = 0;
                for (const auto& one : g_programs) {
                    if (!one || one->bones_loc < 0 || one->vp_loc < 0 || !cape_hidden(*one)) continue;
                    asked++, g_hold_frame = g_sl.without_frame = g_frame, wrong += cape_hidden(*one), g_hold_frame = held, g_sl.without_frame = without;
                }
                cape_status();
                if ((asked == 0 || wrong != 0) && g.error.empty()) g.error = "frame " + std::to_string(g.frame) + ": his cape is left out though the selfie's lens may see it (" + std::to_string(asked) + " asked)";
            }
            if (c.draws != (now && !behind ? 2 : 0) || c.draws_sun != (now ? 1 : 0) || c.frames != (now ? 1 : 0))
                if (g.error.empty()) g.error = "frame " + std::to_string(g.frame) + ": his cape moved " + std::to_string(c.frames) + " times, drawn " + std::to_string(c.draws) + " and " + std::to_string(c.draws_sun) + " in the sun's map";
        }
        if (g.layer && id >= 0) {  // which of his three models, in which pass
            const CharacterStatus s = character_status();
            const long bodies = s.bodies - last.bodies, sun = s.bodies_sun - last.bodies_sun;
            const auto less = [&](int level) {  // his mask's corners, less those of the face in its place
                long n = 0;
                for (const roster::Part& q : f->model.parts) n += q.head[level][roster::kCloth] + q.head[level][roster::kRim] + q.head[level][roster::kLens];
                return face_there(g.frame, level == roster::kShadow) ? n - static_cast<long>(ff->model.level_corners[level]) : 0;
            };
            const auto of = [&](int level) { return (static_cast<long>(f->model.level_corners[level]) - less(level) + (thing_there(g.frame) ? static_cast<long>(thing()->model.level_corners[level]) : 0)) / 3; };
            const bool lighter = away < -80 && g.frame > first_seen();
            const long after = g_test_after ? std::clamp(g.frame - first_seen(), 0, 2) : 0;
            if (s.after_images - last.after_images != after && g.error.empty()) g.error = "frame " + std::to_string(g.frame) + ": " + std::to_string(s.after_images - last.after_images) + " after-images for " + std::to_string(after);
            const long want = swapped(g.frame) ? 2 * of(lighter ? roster::kFar : roster::kNear) + after * of(roster::kShadow) : 0, want_sun = swapped(g.frame) ? of(roster::kShadow) : 0;
            if ((bodies != (swapped(g.frame) ? 2 : 0) || sun != (swapped(g.frame) ? 1 : 0) || s.far - last.far != (swapped(g.frame) && lighter ? 2 : 0) ||
                 s.triangles - last.triangles != want || s.triangles_sun - last.triangles_sun != want_sun) && g.error.empty()) {
                char t[300];
                std::snprintf(t, sizeof t, "frame %d: %ld bodies (%ld far), %ld in the sun's map; %ld triangles for %ld, %ld in the sun's map for %ld", g.frame, bodies, s.far - last.far, sun,
                              s.triangles - last.triangles, want, s.triangles_sun - last.triangles_sun, want_sun);
                g.error = t;
            }
            last = s;
        }
        if (g.layer && ff && g.error.empty()) {  // item 84: what the status says of it (the log goes by it)
            const CharacterStatus s = character_status();
            const bool want = bare.made_for == id && g.frame >= face_from() && mask_off(g.frame, face_from());
            if (s.bare != want || (g.frame >= face_from() && s.face != bare.face)) g.error = "frame " + std::to_string(g.frame) + ": the status says face " + std::to_string(s.face) + (s.bare ? ", bare" : ", his mask on");
        }
        if (CharacterHead h; g.layer && id < 0 && g.frame + 1 == frames && character_head(h) && g.error.empty()) g.error = "a head of nobody";
        if (g.layer && id >= 0 && g.frame + 1 == frames) {
            const CharacterStatus s = character_status();
            CharacterHead h;  // item 84: his head handed to another drawer: his files, and a picture on the graphics chip for each of theirs
            const bool head = character_head(h) && h.id == id && h.files == f && h.pictures.size() == f->pictures.size() && h.shine != 0 && std::find(h.pictures.begin(), h.pictures.end(), 0u) == h.pictures.end();
            if (!head && g.error.empty()) g.error = "his head as handed on: " + std::to_string(h.id) + " with " + std::to_string(h.pictures.size()) + " pictures";
            if ((s.shown != id || s.old_rig - begun.old_rig != (old_rig ? 9 : 0) || (s.shop - begun.shop > 0) != shop) && g.error.empty()) g.error = "the status says character " + std::to_string(s.shown);
        }
    }
};
}  // namespace

int roster_main(int argc, char** argv) {
    g_files = argv[1];
    std::string only;
    const auto add = [&only](const char* name, int id, float z, bool object, bool lens, bool shop, bool reshaped, bool old = false, Who::Bare under = Who::Bare{-1, -1, false}) {
        if (!only.empty() && std::string(name).find(only) == std::string::npos) return true;
        struct Make { int id; float z; bool object, lens, shop, old; Who::Bare under; };
        static std::vector<std::unique_ptr<Make>> kept;
        kept.push_back(std::make_unique<Make>(Make{id, z, object, lens, shop, old, under}));
        const Make* m = kept.back().get();
        const Entry e{name, nullptr, reshaped, nullptr, kAllowed};
        // (each run is a new GL context: the port forgets the drawn dots' names with the old one, tasm2vr.cpp; here in its place)
        g_before_frame = [](int frame) { if (frame == 0) dots_reset(), g_wings.net[0] = g_wings.net[1] = wings::Net{}, g_wings.now = g_wings.next = wings::Look{}, g_wings.pieces.forget(), cape_new_context(), g_cape.asked.reset(), g_cape.made.reset(), g_cape.found.reset(), g_cape.at = 0, g_cape.stepped = -10, g_cape_seen.clear(), cape_status(); };
        g_floor = std::string(name).find("near") != std::string::npos ? -57.0f : -31.0f;
        g_test_wings = std::string(name).find("wings") != std::string::npos;
        g_test_cape = std::string(name).find("cape") == 0;
        g_test_after = std::string(name).find("after") == 0, g_after.kept.clear(), g_after.frame = -1, g_after.clock = -1;
        const bool ok = run_case(e, name, [m] { return std::make_unique<Who>(m->id, m->z, m->object, m->lens, m->shop, m->old, m->under); });
        // (with both eyes at once: every frame but the first, in which the programs' twins are made, must be drawn so)
        const bool at_once = !g_mv_known || g_mv_run.find_first_not_of('1', 1) == std::string::npos;
        if (!at_once) std::printf("FAIL  %s: not drawn for both eyes at once: frames %s, %s\n", name, g_mv_run.c_str(), g_mv_split_said.substr(0, 200).c_str());
        return ok && at_once;
    };
    bool d3d11 = false, one_eye_each = false;
    for (int i = 2; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--out" && i + 1 < argc) g_out = argv[++i];
        else if (a == "--also" && i + 1 < argc) g_also = argv[++i];
        else if (a == "--say") g_say = true;
        else if (a == "--two-passes") one_eye_each = true;
        else if (a == "--pictures") g_save_last = true;  // (to look at: one way of drawing is enough)
        else if (a == "--only" && i + 1 < argc) only = argv[++i];
    }
    if (!open_display(d3d11)) return std::printf("roster_gl_test: no display\n"), 2;
    { Run run; if (!run.open()) return std::printf("roster_gl_test: no context\n"), 2; install(LoadedLib{}); }
    int bad = 0, n = 0;
    const auto one = [&](bool ok) { n++; bad += ok ? 0 : 1; };
    for (const bool both : {true, false}) {
        if (both && one_eye_each) continue;
        if (!both && g_save_last) continue;
        g_mv_on = g_mv_known = both;  // (known: the scene's framebuffer told from the start, as after a few frames of play)
        for (long& s : g_mv_seen) s = 0;
        std::printf("-- %s\n", both ? "both eyes at once where the driver can" : "each eye its own pass");
        one(add("roster_none", -1, -62, false, false, false, false));
        one(add("roster_peter", 0, -62, false, false, false, false));
        one(add("wings_himself", -1, -62, false, false, false, false));
        one(add("wings_venom", 31, -62, false, false, false, false));
        if (!file_of("c44.bin").empty()) {  // item 104: his cape as cloth, near and far; and the option Off: as his model has it
            one(add("cape_batman", 44, -62, false, false, false, false)), one(add("cape_batman_far", 44, -118, false, false, false, false)), one(add("cape_batman_behind", 44, 62, false, false, false, false)), one(add("roster_batman_cape_cloth_off", 44, -62, false, false, false, false));
        } else {
            std::printf("   (c44 is not here: his cape is not drawn)\n");
        }
        one(add("roster_gwen_eight_parts", 1, -62, false, true, false, false));
        one(add("roster_venom_reshaped", 31, -62, false, false, false, true));
        one(add("after_images_venom", 31, -62, false, false, false, false)), one(add("after_images_far", 33, -118, false, false, false, false));
        // 1.0.1: the Flash himself (c96): whole, far, and his after-images on his own model
        one(add("roster_flash", 96, -62, false, false, false, false)), one(add("roster_flash_far", 96, -118, false, false, false, false)), one(add("after_images_flash", 96, -62, false, false, false, false));
        one(add("roster_far", 33, -118, false, false, false, false));
        one(add("roster_object", 31, -62, true, false, false, false));
        one(add("roster_suit_shop", 36, -62, false, false, true, false));
        one(add("roster_cutscene_old_rig", 30, -62, false, false, false, false, true));
        // item 84: his mask off his head: the face under it, as characters.txt's rows have it
        one(add("bare_near_miles", 38, -16, false, false, false, false, false, {39, 38}));
        one(add("bare_near_hoodie", 32, -16, false, false, false, false, false, {39, 32}));
        one(add("bare_near_gwen", 30, -16, false, false, false, false, false, {1, 30}));
        one(add("bare_near_no_way_home", 33, -16, false, false, false, false, false, {0, 33}));
        one(add("bare_near_black_gold", 34, -16, false, false, false, false, false, {0, 34}));
        one(add("bare_near_symbiote", 35, -16, false, false, false, false, false, {0, 35}));
        one(add("bare_near_2099", 37, -16, false, false, false, false, false, {0, 37}));
        one(add("bare_whole_miles_with_a_thing", 38, -62, true, false, false, false, false, {39, 38}));
        one(add("bare_far_gwen", 30, -118, false, false, false, false, false, {1, 30}));
        one(add("bare_face_of_another_suit", 33, -62, false, false, false, false, false, {0, 34}));
        one(add("bare_in_his_own_eyes", 37, -62, false, false, false, false, false, {0, 37, true}));
        // (what it ran as: with a driver that draws both eyes at once, his character's draws must go that way too)
        std::printf("   frames: %ld both eyes at once, %ld split, %ld in two passes; draws %ld at once, %ld twice\n", g_mv_seen[0], g_mv_seen[1], g_mv_seen[2], g_mv_seen[3], g_mv_seen[4]);
        if (!both && g_mv_seen[0] + g_mv_seen[1] != 0) bad++, std::printf("FAIL  both eyes at once though switched off\n");
    }
    std::printf("roster_gl_test: %d cases, %d FAILED\n", n, bad);
    return bad != 0;
}
}  // namespace tvr::glx
int main(int argc, char** argv) { return tvr::glx::roster_main(argc, argv); }
