// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 57): gl/mask_tap.h's reading, inside gl_layer.cpp (it needs the layer's copy of the game's state).
struct MaskTapState {
    bool on = false;
    MaskTap out;
    skin::MeshKey key, no[6];
    int no_n = 0;
    bool keyed = false;
    GLuint prog = 0, lens_prog = 0;
    GLint loc[20] = {}, lens_loc[4] = {};
    float head[2][16] = {};    // the game's own matrix of his head joint: this frame's, the one before's
    int heads = 0;
    long head_frame = -1;
    std::vector<float> ring;   // the eye holes' edges, bind space
    long lens_tries = 0;
} g_mt;

const float* mask_uniform(const Program& p, GLint loc, size_t floats) {
    if (loc < 0 || static_cast<size_t>(loc) >= p.uniforms.size()) return nullptr;
    const UniformRec& u = p.uniforms[static_cast<size_t>(loc)];
    if (u.fn > kU4f && u.fn < kM2) return nullptr;
    return u.data.size() >= floats && u.count > 0 ? reinterpret_cast<const float*>(u.data.data()) : nullptr;
}
GLuint mask_bound(const Program& p, GLint loc) {
    if (loc < 0) return 0;
    GLint unit = 0;
    if (static_cast<size_t>(loc) < p.uniforms.size() && !p.uniforms[static_cast<size_t>(loc)].data.empty()) {
        unit = static_cast<GLint>(p.uniforms[static_cast<size_t>(loc)].data[0]);
    }
    return unit >= 0 && unit < kUnits ? g_state.tex2d[unit] : 0;
}
bool mask_indices(GLsizei count, GLenum type, const void* indices, std::vector<GLuint>& idx) {
    if (count <= 0 || count > 200000) return false;
    const size_t size = type_size(type);
    idx.resize(static_cast<size_t>(count));
    const unsigned char* src = static_cast<const unsigned char*>(indices);
    bool mapped = false;
    if (g_state.element_buffer != 0) {
        src = static_cast<const unsigned char*>(glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLintptr>(reinterpret_cast<std::uintptr_t>(indices)),
                                                                 static_cast<GLsizeiptr>(size * idx.size()), GL_MAP_READ_BIT));
        mapped = src != nullptr;
    }
    if (src == nullptr) {
        while (glGetError() != GL_NO_ERROR) {
        }
        return false;
    }
    for (size_t k = 0; k < idx.size(); k++) {
        idx[k] = 0;
        std::memcpy(&idx[k], src + k * size, size);  // (little endian)
    }
    if (mapped) glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER);
    return true;
}
// the listed attributes of the vertices `idx` names, into `m` (its idx made anew)
bool mask_read(GLint pos, GLint nrm, GLint uv, const std::vector<GLuint>& idx, MaskMesh& m, const std::vector<GLuint>& verts) {
    const GLuint lo = verts.front(), hi = verts.back();
    if (pos < 0 || uv < 0 || pos >= kAttribs || uv >= kAttribs || nrm >= kAttribs) return false;
    bool ok = read_attrib(pos, verts, lo, hi, 3, m.pos) && read_attrib(uv, verts, lo, hi, 2, m.uv);
    if (ok && nrm >= 0) ok = read_attrib(nrm, verts, lo, hi, 3, m.nrm);
    else m.nrm.assign(m.pos.size(), 0.0f);
    m.idx.clear();
    for (const GLuint i : idx) m.idx.push_back(static_cast<std::uint32_t>(std::lower_bound(verts.begin(), verts.end(), i) - verts.begin()));
    while (glGetError() != GL_NO_ERROR) {
    }
    return ok;
}

// A camera draw of his posed body: `bones` the game's own palette for it.
void mask_tap_body(const Program& p, GLsizei count, GLenum type, const void* indices, const skin::MeshKey& key, const float* bones, GLsizei n, bool suit) {
    MaskTapState& s = g_mt;
    if (n < 26) return;
    if (suit && (!s.keyed || !(s.key == key))) {  // (`suit` false: a character's own body is drawn, his mask is made of his files)
        for (int i = 0; i < s.no_n; i++) {
            if (s.no[i] == key) return;
        }
        // another piece, or another suit: read it once
        std::vector<GLuint> idx, verts;
        std::vector<float> slot, weight;
        MaskMesh m;
        bool ok = mask_indices(count, type, indices, idx);
        if (ok) {
            verts = idx;
            std::sort(verts.begin(), verts.end());
            verts.erase(std::unique(verts.begin(), verts.end()), verts.end());
            ok = p.pos_attr >= 0 && p.slot_attr >= 0 && p.weight_attr >= 0 && verts.back() - verts.front() <= 0xFFFFu &&
                 mask_read(p.pos_attr, glGetAttribLocation(p.name, "normal"), glGetAttribLocation(p.name, "texcoord0"), idx, m, verts) &&
                 read_attrib(p.slot_attr, verts, verts.front(), verts.back(), 4, slot) && read_attrib(p.weight_attr, verts, verts.front(), verts.back(), 4, weight);
        }
        s.out.reads++;
        size_t kept = 0;
        if (ok) {
            const auto head = [&](std::uint32_t v) {
                float w = 0;
                for (size_t b = 0; b < 4; b++) {
                    const long j = std::lround(slot[v * 4 + b]);
                    if (j == 0 || j == 25) w += weight[v * 4 + b];  // (his head's joint and his neck's)
                }
                return w > 0.5f;
            };
            std::vector<std::uint32_t> keep;
            for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
                if (head(m.idx[t]) && head(m.idx[t + 1]) && head(m.idx[t + 2])) keep.insert(keep.end(), {m.idx[t], m.idx[t + 1], m.idx[t + 2]});
            }
            kept = keep.size() / 3;
            // the vertices left, packed
            std::vector<int> at(m.verts(), -1);
            MaskMesh c;
            for (const std::uint32_t v : keep) {
                if (at[v] < 0) {
                    at[v] = static_cast<int>(c.verts());
                    for (size_t i = 0; i < 3; i++) c.pos.push_back(m.pos[v * 3 + i]), c.nrm.push_back(m.nrm[v * 3 + i]);
                    for (size_t i = 0; i < 2; i++) c.uv.push_back(m.uv[v * 2 + i]);
                }
                c.idx.push_back(static_cast<std::uint32_t>(at[v]));
            }
            m = std::move(c);
        }
        if (!ok || kept < 150) {
            if (!ok) s.out.failed++;
            s.no[s.no_n < 6 ? s.no_n++ : static_cast<int>(s.out.reads % 6)] = key;
            return;
        }
        s.key = key, s.keyed = true, s.no_n = 0;
        s.out.cloth = std::move(m);
        s.out.lens.clear();
        s.out.lens_of = -1, s.out.lens_count = 0, s.out.lens_gap = 1e9f, s.out.lens_frame = -1;
        s.out.suit++;
        s.out.frames = 0;
        s.lens_tries = 0;
        s.ring = mask_ring_places(s.out.cloth);
    }
    if (s.prog != p.name) {
        s.prog = p.name;
        static const char* const kNames[20] = {"LightDir", "CharDiffuseColor", "CharBackDiffuseColor", "AmbientCube_TopColor", "AmbientCube_SideColor",
                                               "AmbientCube_BottomColor", "SpecularColor", "SpecularIntensity", "Shininess", "SunOcclusion", "DiffuseMapSampler",
                                               "DiffuseMapSampler_alpha", "NormalMapSampler", "SpecularMapSampler", "CharAmbColor", "LightColor"};
        for (int i = 0; i < 16; i++) s.loc[i] = glGetUniformLocation(p.name, kNames[i]);
        std::string what;
        for (int i = 0; i < 16; i++) {
            if (s.loc[i] >= 0) what += std::string(what.empty() ? "" : " ") + kNames[i];
        }
        TVR_LOG_LIMITED(6, kInfo, "gl: 1.0.1 mask light: his body's program %u gives %s", p.name, what.empty() ? "nothing (the port's own daylight)" : what.c_str());
    }
    if (s.loc[10] < 0) return;  // (a pass of his without the suit's picture: its textures and light are not the suit's)
    if (s.head_frame != g_frame) {
        std::memcpy(s.head[1], s.head[0], 64);
        s.heads = std::min(2, s.heads + 1);
        s.head_frame = g_frame;
        s.out.frames++;
    }
    std::memcpy(s.head[0], bones, 64);  // (slot 0: his head)
    s.out.body_frame = g_frame;
    MaskLight& l = s.out.light;
    const auto take = [&](int i, float* to, size_t c) {
        const float* v = mask_uniform(p, s.loc[i], c);
        for (size_t k = 0; v != nullptr && k < c; k++) {
            if (!std::isfinite(v[k])) return false;
        }
        if (v != nullptr) std::copy(v, v + c, to);
        return v != nullptr;
    };
    l.ok = take(0, l.dir, 3);
    l.ok = take(1, l.diffuse, 3) && l.ok;
    take(2, l.back, 3), take(3, l.top, 3), take(4, l.side, 3), take(5, l.bottom, 3), take(6, l.shine_colour, 3), take(7, &l.shine, 1);
    take(8, &l.shininess, 1), take(9, &l.occlusion, 1);
    s.out.tex.colour = mask_bound(p, s.loc[10]);
    s.out.tex.alpha = mask_bound(p, s.loc[11]);
    s.out.tex.bump = mask_bound(p, s.loc[12]);
    s.out.tex.shine = mask_bound(p, s.loc[13]);
}

// A draw of his lens piece (or its outline), left out of the eyes in first person: `world` its matrix.
void mask_tap_lens(const Program& p, GLsizei count, GLenum type, const void* indices, const float world[16]) {
    MaskTapState& s = g_mt;
    if (p.outline_cpu && p.hide_loc < 0) {
        if (const float* c = mask_uniform(p, glGetUniformLocation(p.name, "SilhouetteColor"), 3)) std::copy(c, c + 3, s.out.outline);
        if (const float* w = mask_uniform(p, glGetUniformLocation(p.name, "SilhouetteSize"), 1)) s.out.outline_size = *w;
        return;
    }
    if (s.lens_prog != p.name) {
        s.lens_prog = p.name;
        s.lens_loc[0] = glGetUniformLocation(p.name, "DiffuseMapSampler");
        s.lens_loc[1] = glGetUniformLocation(p.name, "DiffuseMapSampler_alpha");
        s.lens_loc[2] = glGetUniformLocation(p.name, "FakeSSRMapSampler");
    }
    s.out.lens_frame = g_frame;
    s.out.tex.lens_colour = mask_bound(p, s.lens_loc[0]);
    s.out.tex.lens_alpha = mask_bound(p, s.lens_loc[1]);
    s.out.tex.sky = mask_bound(p, s.lens_loc[2]);
    // his lenses are skinned by the game a step apart from his body's draw: brought back by his head's matrix, this frame's or
    // the last one's, whichever puts them in their holes; the best of the first looks is kept
    if (!s.keyed || s.heads == 0 || s.ring.empty() || s.out.lens_gap < 0.03f || s.lens_tries > 240) return;
    s.lens_tries++;
    std::vector<GLuint> idx;
    MaskMesh m;
    if (!mask_indices(count, type, indices, idx)) return;
    std::vector<GLuint> verts = idx;
    std::sort(verts.begin(), verts.end());
    verts.erase(std::unique(verts.begin(), verts.end()), verts.end());
    if (verts.back() - verts.front() > 0xFFFFu ||
        !mask_read(p.lens_pos_attr, glGetAttribLocation(p.name, "normal"), glGetAttribLocation(p.name, "texcoord0"), idx, m, verts)) {
        s.out.failed++;
        return;
    }
    for (int k = -1; k < s.heads; k++) {  // (-1: drawn in the bind pose with a matrix of its own)
        std::vector<float> at(m.pos.size()), nr(m.pos.size());
        Mat4 inv = Mat4::identity();
        if (k >= 0) {
            Mat4 h;
            std::memcpy(h.m, s.head[k], 64);
            if (!invert(h, inv)) continue;
        }
        for (size_t v = 0; v < m.pos.size(); v += 3) {
            for (int part = 0; part < 2; part++) {
                const float* q = part == 0 ? &m.pos[v] : &m.nrm[v];
                float w[3], o[3];
                const float one = part == 0 ? 1.0f : 0.0f;
                for (int i = 0; i < 3; i++) w[i] = k < 0 ? q[i] : world[i] * q[0] + world[4 + i] * q[1] + world[8 + i] * q[2] + world[12 + i] * one;
                for (int i = 0; i < 3; i++) o[i] = inv.m[i] * w[0] + inv.m[4 + i] * w[1] + inv.m[8 + i] * w[2] + inv.m[12 + i] * one;
                std::copy(o, o + 3, part == 0 ? &at[v] : &nr[v]);
            }
        }
        const float gap = mask_gap(s.ring, at);
        if (gap < s.out.lens_gap && gap < 1.0f) {
            s.out.lens_gap = gap;
            s.out.lens = m;
            s.out.lens.pos = std::move(at), s.out.lens.nrm = std::move(nr);
            s.out.lens_of = s.out.suit;
            s.out.lens_count = static_cast<int>(count);
        }
    }
}

// 1.0.1 (item 78): the light alone (mask_tap.h light_tap): any draw of his body that has the light's numbers
struct LightTap {
    bool on = false;
    MaskLight l;
    struct Known {
        GLuint prog = 0;
        GLint loc[10] = {};
    } known[8];
    int n = 0;
    long frame = -1;
} g_lt;
void light_tap_body(const Program& p) {
    LightTap& s = g_lt;
    if (s.frame == g_frame) return;  // (one draw of his a frame is enough)
    static const char* const kNames[10] = {"LightDir", "CharDiffuseColor", "CharBackDiffuseColor", "AmbientCube_TopColor", "AmbientCube_SideColor",
                                           "AmbientCube_BottomColor", "SpecularColor", "SpecularIntensity", "Shininess", "SunOcclusion"};
    LightTap::Known* k = nullptr;
    for (LightTap::Known& q : s.known) if (q.prog == p.name) k = &q;
    if (k == nullptr) {
        k = &s.known[s.n++ % 8];
        k->prog = p.name;
        for (int i = 0; i < 10; i++) k->loc[i] = glGetUniformLocation(p.name, kNames[i]);
    }
    if (k->loc[0] < 0 || k->loc[1] < 0) return;
    MaskLight l = s.l;
    float* const to[10] = {l.dir, l.diffuse, l.back, l.top, l.side, l.bottom, l.shine_colour, &l.shine, &l.shininess, &l.occlusion};
    for (int i = 0; i < 10; i++) {
        const size_t c = i < 7 ? 3 : 1;
        const float* v = mask_uniform(p, k->loc[i], c);
        bool ok = v != nullptr;
        for (size_t j = 0; ok && j < c; j++) ok = std::isfinite(v[j]);
        if (ok) std::copy(v, v + c, to[i]);
        else if (i < 2) return;
    }
    l.ok = true;
    s.l = l, s.frame = g_frame;
}
