// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 62): another character drawn in his body's place, inside gl_layer.cpp (it draws through the layer's own hooks, so
// the right eye's replay, the draw for both eyes at once, the sun's map, the outline, the near fade, the selfie lens and the
// motion image take it as they take his suit). gl/roster.h: the files and which draw becomes the character. The game's program,
// light, palette and state stay: only the vertices, the triangles and the pictures are the character's, and all of it is put
// back after. No character (or one not whole on the graphics chip yet): not one call here, his own suit.
struct RoMesh {
    struct Part {
        GLuint picture = 0;
        int borrowed = -1;  // (item 84: his collar under a bare face: this picture of the body's own model instead)
        GLsizei corners[roster::kLevels] = {};
        std::uintptr_t first[roster::kLevels] = {};  // in the index buffer, bytes
        GLsizei head[roster::kLevels][roster::kHeadKinds] = {};  // the last of those corners (item 84: gl/roster.h)
    };
    std::shared_ptr<const CharacterFiles> files;  // what it was made of (character_head)
    int id = -1;
    GLuint points = 0, corners = 0;
    std::vector<Part> parts;
    std::vector<GLuint> pictures;
    GLsizei all[roster::kLevels] = {};
    std::uintptr_t all_first[roster::kLevels] = {};
    int mask_part = -1;  // the part his mask is of (item 57); -1: a bare face
    GLuint shine = 0;    // a plain picture: how much light its surface throws back
};
struct RoLoad {
    std::shared_ptr<const CharacterFiles> files;
    std::size_t step = 0;
    RoMesh mesh;
    double began = 0, longest = 0;  // seconds, for the log
};
enum { kRoBody, kRoExtra, kRoFace, kRoMeshes };  // (kRoFace, item 84: the model whose head is under his mask)
struct Roster {
    std::mutex mutex;  // of the next three lines (any thread)
    int want[kRoMeshes] = {-1, -1, -1};
    bool want_bare = false;  // his mask is off his head
    std::shared_ptr<const CharacterFiles> given[kRoMeshes];
    float extra_pose[16] = {};
    int after_most = 0;  // 1.0.1 (item 101): after-images asked for, how strong, when
    float after_strong = 0;
    double after_asked = -10;
    bool extra_shown = false, menu = false, player_known = false;
    float player[3] = {};
    // the GL thread's
    RoMesh now[kRoMeshes];
    RoLoad load[kRoMeshes];
    int failed[kRoMeshes] = {-1, -1, -1};  // could not be made in this context: not tried every frame
    GLuint flat = 0, black = 0;        // a normal picture with no bumps; no effect
    bool live = false, extra_live = false;
    bool bare = false;  // in this frame his mask is off and there is a face to show: his own model without it, that head in its place
    float extra_now[16] = {};
    roster::Pieces<skin::MeshKey> pieces;
    bool far_now = false, far_next = false;
    long vao_frame = -1, drawn_frame = -10;
    bool vao_bound = false;
    float head_before[3] = {}, head_last[3] = {};  // his head in the two bodies before: where his mask's lenses are looked for
    long head_frame = -10;
    float scale = 1;
    bool menu_now = false, stood_known = false;  // the game's own menu is up, and where he is
    float stood[3] = {};
    CharacterStatus status;
} g_ro;

#include "gl/cape_draw.inl"  // (item 104)

void roster_make_plain(GLuint& name, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    const std::uint8_t px[4] = {r, g, b, 255};
    glGenTextures(1, &name);
    h_glBindTexture(GL_TEXTURE_2D, name);
    h_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}
void roster_free(RoMesh& m) {
    for (const GLuint t : m.pictures) if (t != 0) h_glDeleteTextures(1, &t);
    if (m.shine != 0) h_glDeleteTextures(1, &m.shine);
    if (m.points != 0) h_glDeleteBuffers(1, &m.points);
    if (m.corners != 0) h_glDeleteBuffers(1, &m.corners);
    m = RoMesh{};
}
template <class N>
N roster_head_corners(const N (&head)[roster::kHeadKinds]) {
    N n = 0;
    for (const N k : head) n += k;
    return n;
}
// One buffer or one picture of the character to come (a frame each: no hitch). True: it is whole.
bool roster_step(RoLoad& l) {
    const CharacterFiles& f = *l.files;
    RoMesh& m = l.mesh;
    const std::size_t step = l.step++;
    if (step == 0) {
        m.id = f.id, m.mask_part = f.mask_part, m.files = l.files;
        glGenBuffers(1, &m.points);
        h_glBindBuffer(GL_ARRAY_BUFFER, m.points);
        h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(f.model.points * roster::kPointBytes), f.bytes.data() + f.model.points_at, GL_STATIC_DRAW);
        return false;
    }
    if (step == 1) {  // (through the other target: the vertex array's own binding stays)
        glGenBuffers(1, &m.corners);
        h_glBindBuffer(GL_ARRAY_BUFFER, m.corners);
        h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(f.model.corners * 2u), f.bytes.data() + f.model.corners_at, GL_STATIC_DRAW);
        const std::uint8_t s = static_cast<std::uint8_t>(std::clamp(f.shine, 0, 255));
        roster_make_plain(m.shine, s, s, s);
        return false;
    }
    if (step - 2 < f.pictures.size()) {
        const CharacterFiles::Picture& p = f.pictures[step - 2];
        GLuint t = 0;
        glGenTextures(1, &t);
        m.pictures.push_back(t);
        h_glBindTexture(GL_TEXTURE_2D, t);
        for (std::size_t i = 0; i < p.picture.sizes.size(); i++) {
            const roster::Picture::Size& z = p.picture.sizes[i];
            if (p.picture.etc2) h_glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), GL_COMPRESSED_RGB8_ETC2, z.w, z.h, 0, static_cast<GLsizei>(z.bytes), p.bytes.data() + z.at);
            else h_glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), GL_RGBA, z.w, z.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.bytes.data() + z.at);
        }
        h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        h_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        return false;
    }
    for (std::size_t i = 0; i < f.model.parts.size(); i++) {
        const roster::Part& from = f.model.parts[i];
        RoMesh::Part to;
        to.borrowed = i < f.borrowed.size() ? f.borrowed[i] : -1;
        to.picture = f.picture_of[i] < m.pictures.size() ? m.pictures[f.picture_of[i]] : 0;
        for (int k = 0; k < roster::kLevels; k++) to.corners[k] = static_cast<GLsizei>(from.corners[k]), to.first[k] = from.first[k] * std::uintptr_t{2}, std::copy(from.head[k], from.head[k] + roster::kHeadKinds, to.head[k]);
        m.parts.push_back(to);
    }
    for (int k = 0; k < roster::kLevels; k++) m.all[k] = static_cast<GLsizei>(f.model.level_corners[k]), m.all_first[k] = f.model.level_first[k] * std::uintptr_t{2};
    return true;
}
// Before a frame's draws (nothing is recorded; begin_frame puts the game's own GL state back after): what is wanted, a piece of
// it made. Until the last piece is there the one before (or his own suit) stays: never a hole.
void roster_frame() {
    int want[kRoMeshes];
    std::shared_ptr<const CharacterFiles> given[kRoMeshes];
    bool menu = false;
    {
        std::lock_guard<std::mutex> lock(g_ro.mutex);
        for (int k = 0; k < kRoMeshes; k++) want[k] = g_ro.want[k], given[k] = g_ro.given[k];
        g_ro.extra_live = g_ro.extra_shown;
        std::memcpy(g_ro.extra_now, g_ro.extra_pose, sizeof g_ro.extra_now);
        menu = g_ro.menu;
        g_ro.bare = g_ro.want_bare;
        if (menu && g_ro.player_known) std::memcpy(g_ro.stood, g_ro.player, sizeof g_ro.stood), g_ro.stood_known = true;
        else if (menu && !g_ro.menu_now) std::memcpy(g_ro.stood, g_ro.head_last, sizeof g_ro.stood), g_ro.stood_known = g_ro.head_frame >= 0;
    }
    g_ro.menu_now = menu;
    if (g_ro.far_now != g_ro.far_next && g_ro.live) g_ro.status.switches++;
    g_ro.far_now = g_ro.far_next;
    const GLuint buffer = g_state.array_buffer;
    const int u = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
    const GLuint texture = u >= 0 && u < kUnits ? g_state.tex2d[u] : 0;
    bool touched = false, made = false;
    for (int k = 0; k < kRoMeshes; k++) {
        RoMesh& now = g_ro.now[k];
        RoLoad& load = g_ro.load[k];
        if (load.files && (load.files->id != want[k] || load.files != given[k])) touched = true, roster_free(load.mesh), load = RoLoad{};
        if (want[k] < 0 && now.id >= 0) {
            touched = true, roster_free(now);
            LOGI("gl: 1.0.1 the character's %s gone from the graphics chip%s", k == kRoBody ? "model" : k == kRoFace ? "face under the mask" : "own object", k == kRoBody ? ": his own suit again" : "");
        }
        if (want[k] != g_ro.failed[k]) g_ro.failed[k] = -1;
        if (want[k] < 0 || made || now.id == want[k] || g_ro.failed[k] == want[k] || !given[k] || given[k]->id != want[k]) continue;
        if (!load.files) load.files = given[k];
        touched = made = true;
        while (glGetError() != GL_NO_ERROR) {
        }
        if (g_ro.flat == 0) roster_make_plain(g_ro.flat, 128, 128, 255), roster_make_plain(g_ro.black, 0, 0, 0);
        const double t0 = now_seconds();
        if (load.step == 0) load.began = t0, load.longest = 0;
        const bool whole = roster_step(load);
        load.longest = std::max(load.longest, now_seconds() - t0);
        if (const GLenum e = glGetError(); e != GL_NO_ERROR) {
            LOGW("gl: 1.0.1 character %d could not be made (GL error 0x%x at piece %zu): %s", k == kRoFace ? roster::face_of(want[k]) : want[k], e, load.step, k == kRoFace ? "no face under his mask: it stays on his head in every other view" : "his own suit stays");
            roster_free(load.mesh), load = RoLoad{};
            g_ro.failed[k] = want[k], g_ro.status.failed++;
            continue;
        }
        if (!whole) continue;
        roster_free(now);
        now = std::move(load.mesh);
        const double making = (now_seconds() - load.began) * 1000, longest = load.longest * 1000;
        const int pieces = static_cast<int>(load.step);
        load = RoLoad{};
        if (k == kRoBody) g_ro.status.pieces = pieces, g_ro.status.making_ms = making, g_ro.status.longest_ms = longest;
        std::string sizes;
        for (const CharacterFiles::Picture& p : now.files->pictures) {
            if (!p.picture.sizes.empty()) sizes += (sizes.empty() ? "" : ", ") + std::to_string(p.picture.sizes[0].w) + "x" + std::to_string(p.picture.sizes[0].h) + (p.picture.etc2 ? "" : " plain");
        }
        LOGI("gl: 1.0.1 %s %d drawn in %s: %zu parts, %d / %d / %d triangles near / far / in the sun's map; %zu pictures (%s), %.1f MB; made in %d pieces over %.0f ms, the longest %.1f ms",
             k == kRoBody ? "character" : k == kRoFace ? "the face of character" : "the object of character", k == kRoFace ? roster::face_of(now.id) : now.id,
             k == kRoBody ? "his body's place" : k == kRoFace ? "place of the mask while it is off" : "the scene", now.parts.size(), now.all[0] / 3, now.all[1] / 3, now.all[2] / 3,
             now.files->pictures.size(), sizes.c_str(), static_cast<double>(now.files->memory) / 1048576.0, pieces, making, longest);
    }
    if (touched) {
        h_glBindBuffer(GL_ARRAY_BUFFER, buffer);
        if (u >= 0 && u < kUnits) h_glBindTexture(GL_TEXTURE_2D, texture);
    }
    const bool live = g_ro.now[kRoBody].id >= 0;
    if (live != g_ro.live) g_ro.pieces.forget(), g_ro.far_now = g_ro.far_next = false;
    g_ro.live = live;
    // (never a hole: without a face, or with a body that has no mask, the model stays whole)
    g_ro.bare = g_ro.bare && live && g_ro.now[kRoBody].mask_part >= 0 && g_ro.now[kRoFace].id >= 0 && roster::face_on(g_ro.now[kRoFace].id) == g_ro.now[kRoBody].id;  // (made for this body)
    g_ro.status.face = g_ro.now[kRoFace].id >= 0 ? roster::face_of(g_ro.now[kRoFace].id) : -1, g_ro.status.bare = g_ro.bare;
    g_ro.status.shown = live ? g_ro.now[kRoBody].id : -1;
}
// Item 84: whose head his mask is cut from (gl/mask_tap.h). From the files kept: nothing is read back from the graphics chip.
bool roster_head(CharacterHead& out) {
    out = CharacterHead{};
    const RoMesh& m = g_ro.now[kRoBody];
    if (m.id < 0 || !m.files || m.pictures.size() != m.files->pictures.size()) return false;
    out.id = m.id, out.files = m.files, out.shine = m.shine;
    out.pictures.assign(m.pictures.begin(), m.pictures.end());
    return true;
}
void roster_new_context() {  // the old one's names are gone with it; made again from the files kept
    for (int k = 0; k < kRoMeshes; k++) g_ro.now[k] = RoMesh{}, g_ro.load[k] = RoLoad{}, g_ro.failed[k] = -1;
    g_ro.flat = g_ro.black = 0;
    g_ro.live = false;
    g_ro.pieces.forget();
    g_ro.drawn_frame = g_ro.head_frame = -10;
}

// The game's own value of a uniform (`words` of 4 bytes each); false: it never set it, or as something else.
bool roster_value(const Program& p, GLint loc, int fn, void* out, std::size_t words) {
    if (loc < 0 || static_cast<std::size_t>(loc) >= p.uniforms.size()) return false;
    const UniformRec& r = p.uniforms[static_cast<std::size_t>(loc)];
    if (r.fn != fn || r.count < 1 || r.transpose != GL_FALSE || r.data.size() < words) return false;
    std::memcpy(out, r.data.data(), words * 4);
    return true;
}
int roster_unit(const Program& p, GLint loc) {
    if (loc < 0) return -1;
    GLint unit = 0;
    roster_value(p, loc, kU1i, &unit, 1);
    return unit >= 0 && unit < kUnits ? unit : -1;
}
void roster_locations(Program& p) {
    RosterLocations& r = p.ro;
    if (r.known) return;
    r.known = true;
    const auto a = [&](const char* n) { return glGetAttribLocation(p.name, n); };
    const auto u = [&](const char* n) { return glGetUniformLocation(p.name, n); };
    r.normal = a("normal"), r.uv = a("texcoord0");
    r.diffuse = u("DiffuseMapSampler"), r.bumps = u("NormalMapSampler"), r.shine = u("SpecularMapSampler"), r.fx = u("FxMapSampler"), r.alpha = u("DiffuseMapSampler_alpha");
    r.outline = u("SilhouetteColor"), r.eye = u("EyePos");
}

// The game skins his mask's lenses itself (no palette): one of his suits' lens sizes, of the reflective material or its outline,
// with its middle at his head, is left out of every view while a character is drawn. True: left out.
bool roster_lens(const Program& p, GLsizei count, GLenum type, const void* indices) {
    if (!(p.hide_loc >= 0 || p.outline_cpu) || !his_lens_count(count) || p.lens_pos_attr < 0 || g_frame - g_ro.drawn_frame > 2) return false;
    GLuint lo = 0, hi = 0;
    bool ok = true;
    if (g_state.element_buffer == 0) {
        ok = indices != nullptr;
        if (ok) client_index_range(indices, type, count, lo, hi);
    } else {
        ok = index_range(g_state.element_buffer, type, count, reinterpret_cast<std::uintptr_t>(indices), lo, hi);
    }
    std::vector<GLuint> verts;
    std::vector<float> pos;
    ok = ok && hi >= lo && hi - lo <= 0xFFFFu;
    if (ok) {
        const GLuint step = std::max<GLuint>(1, (hi - lo + 1) / 64);
        for (GLuint k = lo; k <= hi && k >= lo; k += step) verts.push_back(k);
        ok = read_attrib(p.lens_pos_attr, verts, lo, hi, 3, pos);
    }
    if (ok) {
        float w[16];
        const Mat4 id = Mat4::identity();
        std::memcpy(w, id.m, sizeof w);
        roster_value(p, p.world_loc, kM4, w, 16);
        double mid[3] = {};
        for (std::size_t k = 0; k < verts.size(); k++) {
            const float* q = &pos[k * 3];
            for (int i = 0; i < 3; i++) mid[i] += (w[i] * q[0] + w[4 + i] * q[1] + w[8 + i] * q[2] + w[12 + i]) / static_cast<double>(verts.size());
        }
        double last = 0, next = 0, step = 0;
        for (int i = 0; i < 3; i++) {
            const double a = g_ro.head_last[i], v = a - g_ro.head_before[i];
            last += (mid[i] - a) * (mid[i] - a), next += (mid[i] - a - v) * (mid[i] - a - v), step += v * v;
        }
        const double reach = 70.0 * g_ro.scale + 0.25 * std::sqrt(step);
        if (!(std::sqrt(std::min(last, next)) < reach)) return false;
    }
    g_ro.status.lenses_out++;
    return true;
}

// 1.0.1 (item 101): his after-images behind him (gl/after_images.h), once a frame, seen from outside. The game's own program with a palette
// of a moment ago, added to the picture through the constant colour (no shader of ours), the depth read and not written.
struct AfterImages {
    after::Images kept;
    long frame = -1;
    double clock = -1;  // (the test's own time; below 0: the real one)
    float now[64 * 16];
} g_after;
template <class Mesh, class Picture>
void after_images(Program& p, GLsizei n, const float* first_bone, const Mesh& mesh, const Picture& picture) {
    after::Images& s_kept = g_after.kept;
    float* const s_now = g_after.now;
    if (g_after.frame == g_frame) return;
    g_after.frame = g_frame;
    int most = 0;
    float strong = 0;
    double asked = 0;
    {
        std::lock_guard<std::mutex> lock(g_ro.mutex);
        most = g_ro.after_most, strong = g_ro.after_strong, asked = g_ro.after_asked;
    }
    const double real = now_seconds(), now = g_after.clock >= 0 ? g_after.clock : real;
    if (most <= 0 || strong <= 0 || real - asked > 0.25 || skin::head_away()) return s_kept.clear();
    g_ro.status.after_asked++;
    std::memcpy(s_now, p.uniforms[static_cast<std::size_t>(p.bones_loc)].data.data(), static_cast<std::size_t>(n) * 64);
    after::Shown show[after::kMost];
    const int k = s_kept.show(now, first_bone, g_ro.scale, most, show);
    if (k > 0) {
        const bool blend = g_state.blend;
        const GLboolean depth = g_state.depth_mask;
        const GLenum sr = g_state.src_rgb, dr = g_state.dst_rgb, sa = g_state.src_alpha, da = g_state.dst_alpha;
        float colour[4];
        std::copy(g_state.blend_color, g_state.blend_color + 4, colour);
        if (!blend) h_glEnable(GL_BLEND);
        h_glDepthMask(GL_FALSE);
        h_glBlendFuncSeparate(GL_CONSTANT_COLOR, GL_ONE, GL_ZERO, GL_ONE);
        const RoMesh& m = g_ro.now[kRoBody];
        mesh(m);
        picture(p.ro.bumps, g_ro.flat), picture(p.ro.shine, g_ro.black), picture(p.ro.fx, g_ro.black);
        const auto* files = std::exchange(g_ro_now.files, nullptr);
        g_ro_now.after = true;
        for (int i = 0; i < k; i++) {
            const float a = std::min(1.0f, strong * show[i].alpha);
            h_glBlendColor(a, 0.72f * a, 0.45f * a, a);  // (his lightning's colour, not a second red man)
            h_glUniformMatrix4fv(p.bones_loc, n, GL_FALSE, show[i].image->bones);
            for (const RoMesh::Part& q : m.parts) {
                if (q.corners[roster::kShadow] <= 0) continue;
                picture(p.ro.diffuse, q.picture), picture(p.ro.alpha, q.picture);
                h_glDrawElements(GL_TRIANGLES, q.corners[roster::kShadow], GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(q.first[roster::kShadow]));
                g_ro.status.draws++, g_ro.status.triangles += q.corners[roster::kShadow] / 3;
            }
            g_ro.status.after_images++;
        }
        g_ro_now.after = false, g_ro_now.files = files;
        g_ro.status.after_frames++;
        h_glUniformMatrix4fv(p.bones_loc, n, GL_FALSE, s_now);
        h_glBlendColor(colour[0], colour[1], colour[2], colour[3]);
        h_glBlendFuncSeparate(sr, dr, sa, da);
        h_glDepthMask(depth);
        if (!blend) h_glDisable(GL_BLEND);
    }
    s_kept.keep(now, g_ro.now[kRoBody].id, s_now, n, g_ro.scale);
}

// One of the game's own draws, a character on: is it his? Then the character's own model instead (true: done, or left out).
bool roster_draw(Program& p, GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if (mode != GL_TRIANGLES) return false;
    if (p.bones_loc < 0) return roster_lens(p, count, type, indices);
    if (static_cast<std::size_t>(p.bones_loc) >= p.uniforms.size()) return false;
    for (const GLint a : {p.pos_attr, p.slot_attr, p.weight_attr}) {
        if (a < 0 || a >= kAttribs) return false;
    }
    float first_bone[16];
    GLsizei n = 0;
    {
        const UniformRec& r = p.uniforms[static_cast<std::size_t>(p.bones_loc)];
        if (r.fn != kM4 || r.count < 2 || r.transpose != GL_FALSE) return false;
        n = std::min<GLsizei>(r.count, 64);
        std::memcpy(first_bone, r.data.data(), sizeof first_bone);
    }
    skin::MeshKey key;
    key.pos_buffer = g_state.attrib[p.pos_attr].buffer;
    key.pos_offset = reinterpret_cast<std::uintptr_t>(g_state.attrib[p.pos_attr].pointer);
    key.elem_buffer = g_state.element_buffer;
    key.elem_offset = reinterpret_cast<std::uintptr_t>(indices);
    key.count = count;
    if (!skin::his_draw(key, reinterpret_cast<const float*>(p.uniforms[static_cast<std::size_t>(p.bones_loc)].data.data()), n)) return false;
    g_ro.scale = std::clamp(std::sqrt(first_bone[0] * first_bone[0] + first_bone[1] * first_bone[1] + first_bone[2] * first_bone[2]), 0.3f, 3.0f);
    float head[3] = {};
    const bool head_known = skin::his_head(head);
    if (g_ro.menu_now && g_ro.stood_known && head_known && std::hypot(head[0] - g_ro.stood[0], head[1] - g_ro.stood[1], head[2] - g_ro.stood[2]) > 300.0f * g_ro.scale) {
        g_ro.status.shop++;
        return false;
    }
    const float* const fixed = skin::his_fixed();
    const roster::Piece what = g_ro.pieces.piece(g_frame, key, count);
    if (what == roster::Piece::kAsIs) {
        g_ro.status.unknown_piece++;
        return false;
    }
    const double cpu_from = now_seconds();
    if (what == roster::Piece::kLeftOut) {
        g_ro.status.left_out++;
        return true;
    }
    if (g_ro.vao_frame != g_frame) {
        GLint vao = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        g_ro.vao_frame = g_frame, g_ro.vao_bound = vao != 0;
    }
    if (g_ro.vao_bound) {
        g_ro.status.vertex_array++;
        TVR_LOG_LIMITED(1, kWarn, "gl: 1.0.1 character: the game draws him with a vertex array object: his own suit stays");
        return false;
    }
    roster_locations(p);
    const RosterLocations& r = p.ro;
    const bool shaded = r.diffuse >= 0, sun = !shaded && r.outline < 0;
    // where his head is (the lenses), and how far the game's camera is from it: the lighter model from about 3 m on, in every pass
    // of the next frame (never two of them in one frame)
    if (head_known) {
        if (g_ro.head_frame != g_frame) {
            std::memcpy(g_ro.head_before, g_ro.head_frame == g_frame - 1 ? g_ro.head_last : head, sizeof head);
            g_ro.head_frame = g_frame;
        }
        std::memcpy(g_ro.head_last, head, sizeof head);
        if (float eye[3]; shaded && roster_value(p, r.eye, kU3f, eye, 3)) {
            const float d = std::hypot(eye[0] - head[0], eye[1] - head[1], eye[2] - head[2]) / g_ro.scale;
            if (std::isfinite(d)) g_ro.far_next = d > (g_ro.far_now ? 260.0f : 300.0f), g_ro.status.eye_cm = d;
        }
    }
    const int level = sun ? roster::kShadow : g_ro.far_now ? roster::kFar : roster::kNear;
    // ---- the character's vertices and pictures, through the hooks (the right eye's replay does the same)
    AttribState was[kAttribs];
    std::copy(g_state.attrib, g_state.attrib + kAttribs, was);
    const GLuint was_array = g_state.array_buffer, was_element = g_state.element_buffer;
    const GLenum was_unit = g_state.active_unit;
    GLuint was_tex[kUnits];
    std::copy(g_state.tex2d, g_state.tex2d + kUnits, was_tex);
    float was_mask[4] = {1, 1, 1, 1};
    bool mask_set = false;
    if (roster_value(p, p.mask_loc, kU4f, was_mask, 4)) {
        for (const float x : was_mask) mask_set = mask_set || x != 1.0f;
        if (mask_set) h_glUniform4f(p.mask_loc, 1, 1, 1, 1);
    }
    // (item 104) his cape as cloth: this frame's, his body then without it
    const bool caped = fixed == nullptr && cape_step(key, reinterpret_cast<const float*>(p.uniforms[static_cast<std::size_t>(p.bones_loc)].data.data()), n, sun);
    const auto bind = [&](GLuint points, GLuint corners, GLuint rest = 0) {  // (rest: its points' place and normal alone are in `points`, one after another, the others in this one)
        std::uint32_t used = 0;
        h_glBindBuffer(GL_ARRAY_BUFFER, points);
        const auto put = [&](GLint at, GLint size, GLenum t, GLboolean norm, std::uintptr_t offset) {
            if (at < 0 || at >= kAttribs) return;
            used |= 1u << at;
            h_glVertexAttribPointer(static_cast<GLuint>(at), size, t, norm, static_cast<GLsizei>(rest != 0 && offset < sizeof(cape::Moving) ? sizeof(cape::Moving) : roster::kPointBytes), reinterpret_cast<const void*>(offset));
            if (!g_state.attrib[at].enabled) h_glEnableVertexAttribArray(static_cast<GLuint>(at));
        };
        put(p.pos_attr, 3, GL_FLOAT, GL_FALSE, 0);
        put(r.normal, 3, GL_BYTE, GL_TRUE, 12);
        if (rest != 0) h_glBindBuffer(GL_ARRAY_BUFFER, rest);
        put(r.uv, 2, GL_FLOAT, GL_FALSE, 16);
        put(p.slot_attr, 4, GL_UNSIGNED_BYTE, GL_FALSE, 24);
        put(p.weight_attr, 4, GL_UNSIGNED_BYTE, GL_TRUE, 28);
        for (int i = 0; i < kAttribs; i++) {
            if (g_state.attrib[i].enabled && (used >> i & 1u) == 0) h_glDisableVertexAttribArray(static_cast<GLuint>(i));
        }
        h_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, corners);
    };
    const auto mesh = [&](const RoMesh& m) { bind(m.points, caped && &m == &g_ro.now[kRoBody] ? g_cape.bare : m.corners); };
    const auto picture = [&](GLint loc, GLuint tex) {
        const int unit = roster_unit(p, loc);
        if (unit < 0 || g_state.tex2d[unit] == tex) return;
        h_glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
        h_glBindTexture(GL_TEXTURE_2D, tex);
    };
    // item 84: `what` of it: all; all but his mask; the face under it (gl/roster_face.h: a head and the collar, that one in the body's pictures)
    enum What { kAll, kNoMask, kFace };
    const auto draw = [&](const RoMesh& m, What what = kAll) {
        mesh(m);
        if (what != kAll) {
            if (shaded) picture(r.bumps, g_ro.flat), picture(r.shine, m.shine), picture(r.fx, g_ro.black);
            bool light = what == kNoMask && level == roster::kNear;  // (his light is read with the first of them)
            for (const RoMesh::Part& q : m.parts) {
                const GLsizei head = roster_head_corners(q.head[level]), stays = q.head[level][roster::kStays], body = q.corners[level] - head;
                const GLsizei from[2] = {0, what == kNoMask ? q.corners[level] - stays : 0}, n[2] = {what == kNoMask ? body : q.corners[level], what == kNoMask ? stays : 0};
                const std::vector<GLuint>& his = g_ro.now[kRoBody].pictures;
                const GLuint pic = q.borrowed >= 0 && static_cast<std::size_t>(q.borrowed) < his.size() ? his[static_cast<std::size_t>(q.borrowed)] : q.picture;
                for (int k = 0; k < 2; k++) {
                    if (n[k] <= 0) continue;
                    if (shaded) picture(r.diffuse, pic), picture(r.alpha, pic);
                    g_ro_now.mask = shaded && light, light = light && !shaded;
                    h_glDrawElements(GL_TRIANGLES, n[k], GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(q.first[level] + static_cast<std::uintptr_t>(from[k]) * 2u));
                    g_ro.status.draws++, (sun ? g_ro.status.triangles_sun : g_ro.status.triangles) += n[k] / 3;
                }
            }
            g_ro_now.mask = false;
            return;
        }
        if (!shaded) {
            h_glDrawElements(GL_TRIANGLES, m.all[level], GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(m.all_first[level]));
            g_ro.status.draws++, (sun ? g_ro.status.triangles_sun : g_ro.status.triangles) += m.all[level] / 3;
            return;
        }
        picture(r.bumps, g_ro.flat), picture(r.shine, m.shine), picture(r.fx, g_ro.black);
        for (std::size_t i = 0; i < m.parts.size(); i++) {
            const RoMesh::Part& q = m.parts[i];
            picture(r.diffuse, q.picture), picture(r.alpha, q.picture);
            g_ro_now.mask = static_cast<int>(i) == m.mask_part && level == roster::kNear;
            h_glDrawElements(GL_TRIANGLES, q.corners[level], GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(q.first[level]));
            g_ro.status.draws++, g_ro.status.triangles += q.corners[level] / 3;
        }
        g_ro_now.mask = false;
    };
    static float s_bones[64 * 16];
    if (fixed != nullptr) {  // (an actor of the game's on the older rig: his pose for the character's)
        std::memcpy(s_bones, p.uniforms[static_cast<std::size_t>(p.bones_loc)].data.data(), static_cast<std::size_t>(n) * 64);
        h_glUniformMatrix4fv(p.bones_loc, n, GL_FALSE, fixed);
        g_ro.status.old_rig++;
    }
    g_ro_now.in = true, g_ro_now.key = key, g_ro_now.scale = g_ro.scale;
    g_ro_now.files = level == roster::kNear ? &g_ro.now[kRoBody].files : nullptr;
    // (in his own eyes his head is folded away, mask or face: drawn as ever, unless the selfie's lens takes this same draw)
    if (g_ro.bare && (sun || !skin::head_away() || lens_wanted())) draw(g_ro.now[kRoBody], kNoMask), draw(g_ro.now[kRoFace], kFace), g_ro.status.faces++;
    else draw(g_ro.now[kRoBody]);
    {  // (its place is made with his body's own, in this frame's first draw: this frame's, not the last one's)
        std::lock_guard<std::mutex> lock(g_ro.mutex);
        g_ro.extra_live = g_ro.extra_shown;
        std::memcpy(g_ro.extra_now, g_ro.extra_pose, sizeof g_ro.extra_now);
    }
    g_ro_now.files = nullptr;
    if (caped && (sun || !cape_hidden(p))) {  // known as his body's own, so every view that has him has it
        const CapeMade& c = *g_cape.made;
        cape_points(level);
        bind(g_cape.points, g_cape.corners, g_cape.rest);
        if (shaded) {
            const RoMesh& m = g_ro.now[kRoBody];
            const GLuint pic = m.parts[static_cast<std::size_t>(c.part)].picture;
            picture(r.bumps, g_ro.flat), picture(r.shine, m.shine), picture(r.fx, g_ro.black), picture(r.diffuse, pic), picture(r.alpha, pic);
        }
        h_glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(c.cape.count[level]), GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(c.cape.first[level] * std::uintptr_t{2}));
        g_ro.status.draws++, (sun ? g_cape.status.draws_sun : g_cape.status.draws)++;
    }
    if (g_ro.extra_live && g_ro.now[kRoExtra].id >= 0) {  // his own object: all of it on slot 0, at a place of its own
        g_ro_now.extra = g_ro.extra_now;
        h_glUniformMatrix4fv(p.bones_loc, 1, GL_FALSE, g_ro.extra_now);
        draw(g_ro.now[kRoExtra]);
        h_glUniformMatrix4fv(p.bones_loc, 1, GL_FALSE, first_bone);
        g_ro_now.extra = nullptr;
    }
    if (shaded && g_recording && g_mode == Mode::kStereo) after_images(p, n, first_bone, mesh, picture);
    g_ro_now.in = false;
    // ---- all of it back
    if (fixed != nullptr) h_glUniformMatrix4fv(p.bones_loc, n, GL_FALSE, s_bones);
    for (int i = 0; i < kAttribs; i++) {
        const AttribState &a = was[i], &b = g_state.attrib[i];
        const GLuint at = static_cast<GLuint>(i);
        if (a.buffer != b.buffer || a.pointer != b.pointer || a.size != b.size || a.type != b.type || a.normalized != b.normalized || a.stride != b.stride) {
            h_glBindBuffer(GL_ARRAY_BUFFER, a.buffer);
            h_glVertexAttribPointer(at, a.size, a.type, a.normalized, a.stride, a.pointer);
        }
        if (a.enabled && !g_state.attrib[i].enabled) h_glEnableVertexAttribArray(at);
        if (!a.enabled && g_state.attrib[i].enabled) h_glDisableVertexAttribArray(at);
    }
    h_glBindBuffer(GL_ARRAY_BUFFER, was_array);
    h_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, was_element);
    for (int i = 0; i < kUnits; i++) {
        if (g_state.tex2d[i] == was_tex[i]) continue;
        h_glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
        h_glBindTexture(GL_TEXTURE_2D, was_tex[i]);
    }
    if (g_state.active_unit != was_unit) h_glActiveTexture(was_unit);
    if (mask_set) h_glUniform4f(p.mask_loc, was_mask[0], was_mask[1], was_mask[2], was_mask[3]);
    g_ro.drawn_frame = g_frame;
    (sun ? g_ro.status.bodies_sun : g_ro.status.bodies)++;
    if (float off[3]; !sun) g_ro.status.own_eyes += skin::head_drawn(off), g_ro.status.lens += lens_wanted();
    if (!sun && level == roster::kFar) g_ro.status.far++;
    g_ro.status.draw_seconds += now_seconds() - cpu_from;
    return true;
}
