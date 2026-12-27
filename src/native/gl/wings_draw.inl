// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 67): the web wings drawn, inside gl_layer.cpp after roster_draw.inl. Just before the draw of his
// body (the piece of him with the most corners: gl/roster.h Pieces) the net is drawn with the same program and the same palette,
// known as his (g_ro_now), so his arms are the player's in it, and every view that has him has it: both eyes, a selfie, his
// shadow. Not shown: one test a draw, nothing else.
struct WingsDraw {
    std::atomic<bool> live{false};
    std::mutex mutex;
    wings::Look next;            // the VR side's
    wings::Look now;
    wings::Net net[2];
    roster::Pieces<skin::MeshKey> pieces;
    GLuint points = 0, corners = 0, colour = 0, shine = 0, flat = 0, black = 0;
    unsigned coloured = 0xff000000u;
    std::vector<wings::Point> made;
    long frame = -10, drawn = 0;
} g_wings;

void wings_new_context() { g_wings.points = g_wings.corners = g_wings.colour = g_wings.shine = g_wings.flat = g_wings.black = 0, g_wings.coloured = 0xff000000u; }

// Before a frame's draws, as roster_frame (nothing is recorded): the net one step on, its points on the graphics chip.
void wings_frame() {
    {
        std::lock_guard<std::mutex> lock(g_wings.mutex);
        g_wings.now = g_wings.next;
        g_wings.next.dt = 0;
    }
    const bool on = g_wings.now.grown > 0.01f;
    if (!on) {
        if (g_wings.live) g_wings.live = false, g_wings.pieces.forget(), g_wings.net[0] = g_wings.net[1] = wings::Net{};
        return;
    }
    for (int s = 0; s < 2; s++) wings::step(g_wings.net[s], g_wings.now, s);
    wings::build(g_wings.net, g_wings.now, g_wings.made);
    const GLuint buffer = g_state.array_buffer;
    const int u = static_cast<int>(g_state.active_unit - GL_TEXTURE0);
    const GLuint texture = u >= 0 && u < kUnits ? g_state.tex2d[u] : 0;
    if (g_wings.points == 0) {
        const std::vector<std::uint16_t> c = wings::corners();
        glGenBuffers(1, &g_wings.points), glGenBuffers(1, &g_wings.corners);
        h_glBindBuffer(GL_ARRAY_BUFFER, g_wings.corners);  // (through the other target: the vertex array's own binding stays)
        h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.size() * 2), c.data(), GL_STATIC_DRAW);
        roster_make_plain(g_wings.shine, 110, 110, 110), roster_make_plain(g_wings.flat, 128, 128, 255), roster_make_plain(g_wings.black, 0, 0, 0);
    }
    if (g_wings.coloured != g_wings.now.rgb) {
        if (g_wings.colour != 0) h_glDeleteTextures(1, &g_wings.colour);
        const unsigned c = g_wings.now.rgb;
        roster_make_plain(g_wings.colour, static_cast<std::uint8_t>(c >> 16), static_cast<std::uint8_t>(c >> 8), static_cast<std::uint8_t>(c));
        g_wings.coloured = c;
    }
    h_glBindBuffer(GL_ARRAY_BUFFER, g_wings.points);
    h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(g_wings.made.size() * sizeof(wings::Point)), g_wings.made.data(), GL_STREAM_DRAW);
    h_glBindBuffer(GL_ARRAY_BUFFER, buffer);
    if (u >= 0 && u < kUnits) h_glBindTexture(GL_TEXTURE_2D, texture);
    if (!g_wings.live) LOGI("gl: 1.0.1 web wings: %zu points, %d triangles, #%06x", g_wings.made.size(), wings::kCorners / 3, g_wings.now.rgb);
    g_wings.live = true;
}

void wings_draw(Program& p, GLenum mode, GLsizei count, GLenum type, const void* indices) {
    (void)type;
    if (mode != GL_TRIANGLES || p.bones_loc < 0 || static_cast<std::size_t>(p.bones_loc) >= p.uniforms.size()) return;
    for (const GLint a : {p.pos_attr, p.slot_attr, p.weight_attr}) {
        if (a < 0 || a >= kAttribs) return;
    }
    const UniformRec& bones = p.uniforms[static_cast<std::size_t>(p.bones_loc)];
    if (bones.fn != kM4 || bones.count < roster::kSlots || bones.transpose != GL_FALSE) return;
    skin::MeshKey key;
    key.pos_buffer = g_state.attrib[p.pos_attr].buffer;
    key.pos_offset = reinterpret_cast<std::uintptr_t>(g_state.attrib[p.pos_attr].pointer);
    key.elem_buffer = g_state.element_buffer;
    key.elem_offset = reinterpret_cast<std::uintptr_t>(indices);
    key.count = count;
    if (!skin::his_draw(key, reinterpret_cast<const float*>(bones.data.data()), std::min<GLsizei>(bones.count, 64))) return;
    if (g_wings.pieces.piece(g_frame, key, count) != roster::Piece::kCharacter || skin::his_fixed() != nullptr || g_ro.menu_now) return;
    if (g_ro.vao_frame != g_frame) {
        GLint vao = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        g_ro.vao_frame = g_frame, g_ro.vao_bound = vao != 0;
    }
    if (g_ro.vao_bound) return;
    roster_locations(p);
    const RosterLocations& r = p.ro;
    if (r.outline >= 0) return;  // (his outline behind a wall is his alone)
    AttribState was[kAttribs];
    std::copy(g_state.attrib, g_state.attrib + kAttribs, was);
    const GLuint was_array = g_state.array_buffer, was_element = g_state.element_buffer;
    const GLenum was_unit = g_state.active_unit;
    GLuint was_tex[kUnits];
    std::copy(g_state.tex2d, g_state.tex2d + kUnits, was_tex);
    float was_mask[4] = {1, 1, 1, 1};  // (his suits hang on three joints a point, the net on four)
    bool mask_set = false;
    if (roster_value(p, p.mask_loc, kU4f, was_mask, 4)) {
        for (const float x : was_mask) mask_set = mask_set || x != 1.0f;
        if (mask_set) h_glUniform4f(p.mask_loc, 1, 1, 1, 1);
    }
    std::uint32_t used = 0;
    h_glBindBuffer(GL_ARRAY_BUFFER, g_wings.points);
    const auto put = [&](GLint at, GLint size, GLenum t, GLboolean norm, std::uintptr_t offset) {
        if (at < 0 || at >= kAttribs) return;
        used |= 1u << at;
        h_glVertexAttribPointer(static_cast<GLuint>(at), size, t, norm, static_cast<GLsizei>(sizeof(wings::Point)), reinterpret_cast<const void*>(offset));
        if (!g_state.attrib[at].enabled) h_glEnableVertexAttribArray(static_cast<GLuint>(at));
    };
    put(p.pos_attr, 3, GL_FLOAT, GL_FALSE, 0);
    put(r.normal, 3, GL_BYTE, GL_TRUE, 12);
    put(r.uv, 2, GL_FLOAT, GL_FALSE, 16);
    put(p.slot_attr, 4, GL_UNSIGNED_BYTE, GL_FALSE, 24);
    put(p.weight_attr, 4, GL_UNSIGNED_BYTE, GL_TRUE, 28);
    for (int i = 0; i < kAttribs; i++) {
        if (g_state.attrib[i].enabled && (used >> i & 1u) == 0) h_glDisableVertexAttribArray(static_cast<GLuint>(i));
    }
    h_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_wings.corners);
    const auto picture = [&](GLint loc, GLuint tex) {
        const int unit = roster_unit(p, loc);
        if (unit < 0 || g_state.tex2d[unit] == tex) return;
        h_glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
        h_glBindTexture(GL_TEXTURE_2D, tex);
    };
    if (r.diffuse >= 0) {
        picture(r.bumps, g_wings.flat), picture(r.shine, g_wings.shine), picture(r.fx, g_wings.black);
        picture(r.diffuse, g_wings.colour), picture(r.alpha, g_wings.colour);
    }
    g_ro_now.in = true, g_ro_now.key = key;
    h_glDrawElements(GL_TRIANGLES, wings::kCorners, GL_UNSIGNED_SHORT, nullptr);
    g_ro_now.in = false;
    g_wings.drawn++;
    for (int i = 0; i < kAttribs; i++) {  // ---- all of it back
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
}
