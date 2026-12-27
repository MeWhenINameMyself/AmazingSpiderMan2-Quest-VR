// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 104): the character's own cape as cloth (gl/cape.h), drawn. Inside gl_layer.cpp after the Roster of
// roster_draw.inl, whose roster_draw uses it. His body is drawn without the cape's triangles (a second list of corners, those made to
// nothing: every count stays), then the cape alone with the same program, pictures and palette, its points this frame's: as many as the
// draw's level has, none for a draw that cannot see it (behind his own eyes as he looks ahead). The cloth goes
// one step at his body's first draw of a frame, by the palette that draw has (the player's arms in it), so every pass of the frame has
// the same: both eyes, the selfie's lens, the sun's map. Not asked for, not found, not made yet: his body as it is in the model, whole.
struct CapeMade {
    cape::Cape cape;
    cape::Plans plans;
    std::vector<std::uint16_t> bare;  // his body's corners without it
    int part = 0;                     // the part it is of (its picture)
    const char* why = "";
    double ms = 0;
};
struct CapeDraw {
    std::mutex mutex;  // of the next two (any thread)
    cape::Look next;
    std::shared_ptr<const CapeMade> found;  // of `asked`
    std::atomic<bool> busy{false};
    // the GL thread's
    cape::Look now;
    std::shared_ptr<const CharacterFiles> asked;
    std::shared_ptr<const CapeMade> made;
    GLuint points = 0, rest = 0, corners = 0, bare = 0;  // (rest: what of its points never changes)
    int built = roster::kLevels, asked_most = roster::kNear, asked_now = roster::kLevels;  // the level its points are of this frame; the fullest asked for in the last frame, in this one
    cape::Cloth cloth;
    cape::Body body;
    std::vector<cape::Moving> out;
    std::atomic<bool> live{false};
    long stepped = -10, limbs_frame = -10;
    double at = 0;
    CapeStatus status;
} g_cape;

void cape_new_context() { g_cape.points = g_cape.rest = g_cape.corners = g_cape.bare = 0, g_cape.live = false; }
void cape_free() {
    for (GLuint* b : {&g_cape.points, &g_cape.rest, &g_cape.corners, &g_cape.bare}) {
        if (*b != 0) h_glDeleteBuffers(1, b);
        *b = 0;
    }
}
std::shared_ptr<const CapeMade> cape_find(const CharacterFiles& f) {  // (a thread of its own: some ms)
    const double t0 = now_seconds();
    auto m = std::make_shared<CapeMade>();
    const std::uint8_t* const corners = f.bytes.data() + f.model.corners_at;
    if (cape::make(f.bytes.data() + f.model.points_at, f.model.points, corners, f.model.level_first, f.model.level_corners, m->cape, m->why)) {
        m->bare.resize(f.model.corners);
        std::memcpy(m->bare.data(), corners, m->bare.size() * 2);
        const auto is = [&](std::size_t k) { return m->cape.is[m->bare[k]] && m->cape.is[m->bare[k + 1]] && m->cape.is[m->bare[k + 2]]; };
        long most = 0;
        for (std::size_t i = 0; i < f.model.parts.size(); i++) {
            const roster::Part& p = f.model.parts[i];
            long n = 0;
            for (std::uint32_t k = 0; k + 2 < p.corners[roster::kNear]; k += 3) n += is(p.first[roster::kNear] + k) ? 1 : 0;
            if (n > most) most = n, m->part = static_cast<int>(i);
        }
        for (std::size_t k = 0; k + 2 < m->bare.size(); k += 3) if (is(k)) m->bare[k + 1] = m->bare[k + 2] = m->bare[k];
        m->plans = cape::plans_of(m->cape);
    }
    m->ms = (now_seconds() - t0) * 1000;
    return m;
}

// Before a frame's draws, after roster_frame (nothing is recorded).
void cape_frame() {
    std::shared_ptr<const CapeMade> found;
    {
        std::lock_guard<std::mutex> lock(g_cape.mutex);
        g_cape.now = g_cape.next;
        found = g_cape.found;
    }
    const RoMesh& his = g_ro.now[kRoBody];
    const bool want = g_cape.now.on && g_ro.live && his.files;
    if (!want) {
        if (g_cape.live) LOGI("gl: 1.0.1 cape: the cloth is off: the cape as his skin has it");
        g_cape.live = false, g_cape.cloth.live = false;
        if (!g_ro.live && g_cape.asked && !g_cape.busy) cape_free(), g_cape.asked.reset(), g_cape.made.reset();
        return;
    }
    if (g_cape.asked != his.files) {
        if (g_cape.busy) return;  // (the last one's search still runs)
        const GLuint buffer = g_state.array_buffer;
        cape_free();
        h_glBindBuffer(GL_ARRAY_BUFFER, buffer);
        g_cape.live = false, g_cape.cloth = cape::Cloth{}, g_cape.asked = his.files, g_cape.made.reset(), g_cape.asked_now = roster::kLevels;
        {
            std::lock_guard<std::mutex> lock(g_cape.mutex);
            g_cape.found.reset();
        }
        g_cape.busy = true;
        std::thread([files = his.files] {
            auto m = cape_find(*files);
            {
                std::lock_guard<std::mutex> lock(g_cape.mutex);
                g_cape.found = std::move(m);
            }
            g_cape.busy = false;
        }).detach();
        return;
    }
    if (!g_cape.made) {
        if (!found) return;
        g_cape.made = found;
        if (!found->cape.ok()) LOGW("gl: 1.0.1 cape: character %d has none that can move (%s): as his skin has it", his.id, found->why);
    }
    const CapeMade& m = *g_cape.made;
    if (!m.cape.ok()) return;
    if (g_cape.points == 0) {  // (through the other target: the vertex array's own binding stays)
        const GLuint buffer = g_state.array_buffer;
        glGenBuffers(1, &g_cape.points), glGenBuffers(1, &g_cape.rest), glGenBuffers(1, &g_cape.corners), glGenBuffers(1, &g_cape.bare);
        h_glBindBuffer(GL_ARRAY_BUFFER, g_cape.rest);
        h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.plans.rest.size() * sizeof(cape::Point)), m.plans.rest.data(), GL_STATIC_DRAW);
        h_glBindBuffer(GL_ARRAY_BUFFER, g_cape.corners);
        h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.cape.corners.size() * 2), m.cape.corners.data(), GL_STATIC_DRAW);
        h_glBindBuffer(GL_ARRAY_BUFFER, g_cape.bare);
        h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.bare.size() * 2), m.bare.data(), GL_STATIC_DRAW);
        h_glBindBuffer(GL_ARRAY_BUFFER, buffer);
        LOGI("gl: 1.0.1 cape: character %d's own, cloth of %d x %d: %zu points at %zu places, %u / %u / %u triangles of %u / %u / %u points near / far / in the sun's map, %.0f cm wide where his fists take it; found in %.1f ms", his.id, cape::kCols, cape::kRows,
             m.cape.own.size(), m.cape.place.size(), m.cape.count[0] / 3, m.cape.count[1] / 3, m.cape.count[2] / 3, m.cape.upto[0], m.cape.upto[1], m.cape.upto[2], static_cast<double>(m.cape.grab_wide), m.ms);
    }
    g_cape.live = true;
}

// His body is about to be drawn with these bones (n of them): the cloth this frame's. False: it is not to be moved here (his body whole then).
bool cape_step(const skin::MeshKey& key, const float* bones, GLsizei n, bool sun) {
    if (!g_cape.live || n < roster::kSlots || g_ro.menu_now) return false;
    if (g_cape.stepped == g_frame) return g_cape.body.ok;
    const double t0 = now_seconds();
    g_cape.stepped = g_frame;
    g_cape.built = roster::kLevels, g_cape.asked_most = g_cape.asked_now, g_cape.asked_now = roster::kLevels;
    static float s_pal[64 * 16];
    skin::set_draw_for_eyes(!sun);
    const float plain[4] = {1, 1, 1, 1};
    if (!skin::pose(key, bones, n, plain, nullptr, nullptr, s_pal)) std::memcpy(s_pal, bones, static_cast<std::size_t>(n) * 64);
    g_cape.body = cape::body_of(s_pal);
    if (!g_cape.body.ok) {
        g_cape.cloth.live = false, g_cape.status.no_body++;
        return false;
    }
    g_cape.now.far = g_ro.far_now;
    g_cape.now.dt = g_cape.at > 0 ? static_cast<float>(std::clamp(t0 - g_cape.at, 0.0, 0.05)) : 0.0f;
    g_cape.at = t0;
    const cape::Cape& c = g_cape.made->cape;
    cape::step(c, g_cape.cloth, g_cape.body, g_cape.now);
    CapeStatus& s = g_cape.status;
    const cape::Told& t = g_cape.cloth.told;
    s.frames++, s.held += g_cape.now.held ? 1 : 0, s.easy += t.easy ? 1 : 0, s.far += t.far ? 1 : 0, s.bad += t.bad;
    s.cloth_ms += (now_seconds() - t0) * 1000;
    s.stretch = std::max(s.stretch, t.stretch), s.near_eyes = std::min(s.near_eyes, t.near_eyes);
    if (g_cape.cloth.hold >= 1) s.fist = std::max({s.fist, t.fist[0], t.fist[1]});
    return true;
}
// This frame's points on the graphics chip, as many as `level` has (a fuller one's hold the lighter one's: what the last frame asked for at
// the most is made at once, so a frame makes them once).
void cape_points(int level) {
    g_cape.asked_now = std::min(g_cape.asked_now, level);
    if (g_cape.built <= level) return;
    const double t0 = now_seconds();
    const int made = std::min(level, g_cape.asked_most);
    const cape::Plans& plans = g_cape.made->plans;
    cape::build(plans.level[made], plans.rest.size(), g_cape.cloth, g_cape.body, g_cape.out);
    const GLuint buffer = g_state.array_buffer;
    h_glBindBuffer(GL_ARRAY_BUFFER, g_cape.points);
    h_glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(plans.level[made].points * sizeof(cape::Moving)), g_cape.out.data(), GL_STREAM_DRAW);
    h_glBindBuffer(GL_ARRAY_BUFFER, buffer);
    g_cape.built = made;
    const double ms = (now_seconds() - t0) * 1000;
    CapeStatus& s = g_cape.status;
    s.points[made]++, s.points_ms += ms, s.points_most = std::max(s.points_most, ms);
}
// Can this draw see nothing of it? Told only of a draw through the frame's own camera, for either eye's picture and the game's own; the
// selfie's lens takes the same draw, so not while it is there.
bool cape_hidden(const Program& p) {
    const Camera& cam = g_cam_candidate;
    if (lens_wanted() || !cam.valid || cam.frame != g_frame || p.vp_loc < 0 || static_cast<std::size_t>(p.vp_loc) >= p.uniforms.size()) return false;
    const UniformRec& r = p.uniforms[static_cast<std::size_t>(p.vp_loc)];
    if (r.fn != kM4 || r.data.size() < 16 || std::memcmp(r.data.data(), g_cam_raw_candidate, sizeof g_cam_raw_candidate) != 0) return false;
    const Mat4 vp = cam.projection * cam.view;
    for (int e = g_mode == Mode::kStereo ? 0 : 2; e < 3; e++) {
        cape::Side side[4];
        cape::sides_of(e < 2 ? (g_corr[e] * vp).m : vp.m, side);
        if (!cape::out_of_view(g_cape.made->plans, g_cape.cloth, g_cape.body, side)) return false;
    }
    g_cape.status.hidden++;
    return true;
}
