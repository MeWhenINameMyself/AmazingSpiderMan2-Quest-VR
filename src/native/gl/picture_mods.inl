// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 68): gl/picture_mods.h's pictures put up, inside gl_layer.cpp (it knows every picture the game hands over).
//
// Level 0 of a picture comes in: its number is made (or read from Revived's pack, when its HD picture came instead). In one of
// the player's packs: the pack's levels go to the chip and the game's own further levels are held back; the game's are kept as
// long as the picture lives, so a mod switched off or on in the VR menu shows at once. A picture the chip refuses, or more than
// mods::most_alive(): the game's own, never none. No pack and no names wanted: one look at an atomic, nothing else.
struct ModTex {
    struct Level {
        GLint level;
        GLenum ifmt, fmt, type;
        GLsizei w, h, bytes;
        const void* at;  // (inside Revived's pack: it stays mapped) else null
        std::vector<std::uint8_t> own;
    };
    std::uint64_t key = 0;
    const mods::Picture* shown = nullptr;
    std::vector<Level> game;
    std::size_t kept = 0;
    bool made_mips = false;  // the game had the smaller levels made
    bool stale = false;      // the game's own are not all known: off counts from its next load on
    bool cut = false;        // it has fewer levels than its size asks for: said to the chip
};
struct ModState {
    std::mutex lock;  // (a loading thread may hand pictures over)
    mods::Packs packs;
    mods::HdPlace hd;
    bool hd_looked = false;
    std::unordered_map<GLuint, ModTex> tex;
    std::unordered_set<const mods::Picture*> bad;  // the chip refused them
    std::size_t alive = 0, kept = 0;
    PictureSeen seen = nullptr;
    long full = 0, put = 0;
} g_mods;
std::atomic<bool> g_mods_any{false}, g_mods_again{false};
int g_mods_format_astc = -1;

// Revived's pack where it is mapped. Its own code maps it at the first picture, before the driver (and this layer) is called.
void mods_find_hd() {
    g_mods.hd_looked = true;
#if defined(__ANDROID__)
    std::FILE* f = std::fopen("/proc/self/maps", "r");
    if (f == nullptr) return;
    char line[512];
    unsigned long long lo = 0, hi = 0, from = 0, to = 0, at = 0;
    while (std::fgets(line, sizeof line, f) != nullptr) {
        if (std::strstr(line, "/hd_textures.pak") == nullptr || std::sscanf(line, "%llx-%llx %*s %llx", &from, &to, &at) != 3) continue;
        if (at == 0) lo = from, hi = to;
        else if (hi == from) hi = to;
    }
    std::fclose(f);
    if (hi > lo) {
        const bool ok = g_mods.hd.set(reinterpret_cast<const unsigned char*>(static_cast<std::uintptr_t>(lo)), static_cast<std::size_t>(hi - lo));
        LOGI("gl: 1.0.1 mods: Revived's HD pictures are at %llx (%llu MB)%s", lo, (hi - lo) >> 20, ok ? "" : ": not read");
    }
#endif
}

void mods_told(GLuint tex, const std::vector<TexLevel>& levels) {
    if (!on_gl() || g_replaying || levels.empty()) return;
    Tex& t = g_tex_of[tex];
    t.target = GL_TEXTURE_2D;
    t.levels[0] = levels;
    g_tex_size[tex] = {levels[0].w, levels[0].h};
    g_blank_tex.erase(tex);
    g_scaled_tex.erase(tex);
}

// The pack's picture into the texture bound. False: the chip refused it (the game's own goes up then).
bool mods_put(GLuint tex, ModTex& m, const mods::Picture& p) {
    const mods::Form* f = mods::form_of(p.form);
    if (f == nullptr || g_mods.bad.count(&p) != 0) return false;
    if (f->astc) {
        if (g_mods_format_astc < 0) g_mods_format_astc = gl_has_extension("GL_KHR_texture_compression_astc_ldr") ? 1 : 0;
        if (g_mods_format_astc == 0) return false;
    }
    static const std::size_t s_most = mods::most_alive();
    if (g_mods.alive + p.bytes > s_most) {
        if (g_mods.full++ == 0) LOGW("gl: 1.0.1 mods: %zu MB of mod pictures are in use: the rest stay the game's own", g_mods.alive >> 20);
        return false;
    }
    // (the mark is one for the whole port: a loading thread that took it back late would leave it on what it is not)
    std::optional<crash::Phase> phase;
    if (on_gl()) phase.emplace(crash::kPhaseMods);
    while (glGetError() != GL_NO_ERROR) {
    }
    std::vector<TexLevel> levels;
    const unsigned char* d = p.data;
    for (int l = 0; l < p.levels; l++) {
        const int w = std::max(1, p.w >> l), h = std::max(1, p.h >> l);
        const auto bytes = static_cast<GLsizei>(mods::level_bytes(*f, w, h));
        glCompressedTexImage2D(GL_TEXTURE_2D, l, p.form, w, h, 0, bytes, d);
        d += bytes;
        levels.push_back({w, h, p.form, 0, 0, bytes});
    }
    const GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        g_mods.bad.insert(&p);
        LOGW("gl: 1.0.1 mods: the headset refused a picture of \"%s\" (%dx%d, form %x, error %x): the game's own stays",
             g_mods.packs.all()[static_cast<std::size_t>(p.pack)].name.c_str(), p.w, p.h, p.form, err);
        return false;
    }
    const bool cut = p.levels < mods::whole_chain(p.w, p.h);
    if (cut || m.cut) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, cut ? p.levels - 1 : 1000);
    m.cut = cut;
    m.shown = &p;
    g_mods.alive += p.bytes;
    mods_told(tex, levels);
    if (g_mods.put++ < 3 || g_mods.put % 25 == 0) {
        LOGI("gl: 1.0.1 mods: picture %016llx is \"%s\"'s now, %dx%d, %d levels (%ld put up)", static_cast<unsigned long long>(m.key),
             g_mods.packs.all()[static_cast<std::size_t>(p.pack)].name.c_str(), p.w, p.h, p.levels, g_mods.put);
    }
    return true;
}
void mods_unshown(ModTex& m) {
    if (m.shown != nullptr) g_mods.alive -= std::min(g_mods.alive, m.shown->bytes);
    m.shown = nullptr;
}
// (nothing of the port's stays on a texture that gets another picture)
void mods_forget(GLuint tex, bool alive) {
    const auto it = g_mods.tex.find(tex);
    if (it == g_mods.tex.end()) return;
    if (alive && it->second.cut) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1000);
    mods_unshown(it->second);
    g_mods.kept -= std::min(g_mods.kept, it->second.kept);
    g_mods.tex.erase(it);
}
void mods_keep(ModTex& m, GLint level, GLenum ifmt, GLenum fmt, GLenum type, GLsizei w, GLsizei h, GLsizei bytes, const void* data) {
    ModTex::Level l{level, ifmt, fmt, type, w, h, bytes, nullptr, {}};
    if (m.stale) return;
    if (data == nullptr) {
        m.stale = true;
        return;
    }
    if (g_mods.hd.inside(data)) {
        l.at = data;
    } else {
        if (g_mods.kept + static_cast<std::size_t>(bytes) > mods::kMostKept) {
            m.stale = true;
            return;
        }
        const auto* d = static_cast<const std::uint8_t*>(data);
        l.own.assign(d, d + bytes);
        m.kept += static_cast<std::size_t>(bytes);
        g_mods.kept += static_cast<std::size_t>(bytes);
    }
    for (ModTex::Level& have : m.game) {
        if (have.level == level) {
            have = std::move(l);
            return;
        }
    }
    m.game.push_back(std::move(l));
}
// The game's own again, from what was kept (the texture bound). False: not all of it is known.
bool mods_back(GLuint tex, ModTex& m) {
    if (m.stale || m.game.empty()) return false;
    std::sort(m.game.begin(), m.game.end(), [](const ModTex::Level& a, const ModTex::Level& b) { return a.level < b.level; });
    std::vector<TexLevel> levels;
    for (const ModTex::Level& l : m.game) {
        const void* d = l.at != nullptr ? l.at : l.own.data();
        if (l.fmt == 0) glCompressedTexImage2D(GL_TEXTURE_2D, l.level, l.ifmt, l.w, l.h, 0, l.bytes, d);
        else glTexImage2D(GL_TEXTURE_2D, l.level, static_cast<GLint>(l.ifmt), l.w, l.h, 0, l.fmt, l.type, d);
        levels.push_back({l.w, l.h, l.ifmt, l.fmt, l.type, l.bytes});
    }
    if (m.made_mips) glGenerateMipmap(GL_TEXTURE_2D);
    if (m.cut) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1000), m.cut = false;
    mods_unshown(m);
    mods_told(tex, levels);
    return true;
}

// A picture the game hands over (`bytes`: level's, compressed: fmt 0). True: it is held back (a mod's is up instead).
bool mods_image(GLenum t, GLint level, GLenum ifmt, GLsizei w, GLsizei h, GLenum fmt, GLenum type, GLsizei bytes, const void* data) {
    if (!g_mods_any.load(std::memory_order_acquire) || t != GL_TEXTURE_2D || (on_gl() && g_replaying)) return false;
    const GLuint tex = glyph_bound();
    if (tex == 0) return false;
    std::lock_guard<std::mutex> lock(g_mods.lock);
    if (level != 0) {
        const auto it = g_mods.tex.find(tex);
        if (it == g_mods.tex.end()) return false;
        mods_keep(it->second, level, ifmt, fmt, type, w, h, bytes, data);
        return it->second.shown != nullptr;
    }
    mods_forget(tex, true);
    if (data == nullptr || w < mods::kLeastSide || h < mods::kLeastSide || bytes <= 0 || (fmt != 0 && (fmt != GL_RGBA || type != GL_UNSIGNED_BYTE))) return false;
    if (!g_mods.hd_looked) mods_find_hd();
    std::uint64_t key = 0;
    const bool hd = g_mods.hd.key_at(data, key);
    if (!hd) key = mods::picture_key(data, static_cast<std::size_t>(bytes));
    if (g_mods.seen != nullptr) g_mods.seen(key, w, h, ifmt, hd);
    if (!g_mods.packs.known(key)) return false;
    ModTex& m = g_mods.tex[tex];
    m.key = key;
    mods_keep(m, 0, ifmt, fmt, type, w, h, bytes, data);
    const mods::Picture* p = g_mods.packs.find(key);
    return p != nullptr && mods_put(tex, m, *p);
}
// The game changes a part of the picture bound. True: held back (the mod's stays whole).
bool mods_part(GLenum t) {
    if (!g_mods_any.load(std::memory_order_acquire) || t != GL_TEXTURE_2D || (on_gl() && g_replaying)) return false;
    const GLuint tex = glyph_bound();
    std::lock_guard<std::mutex> lock(g_mods.lock);
    const auto it = g_mods.tex.find(tex);
    if (it == g_mods.tex.end()) return false;
    if (it->second.shown == nullptr) {  // (a picture the game writes in: it is no longer the one the mod knows)
        mods_forget(tex, true);
        return false;
    }
    it->second.stale = true;
    return true;
}
// The last level of a mod's picture that has fewer than its size asks for; -1: nothing to say to the chip.
int mods_most_level(GLuint tex) {
    if (!g_mods_any.load(std::memory_order_acquire)) return -1;
    std::lock_guard<std::mutex> lock(g_mods.lock);
    const auto it = g_mods.tex.find(tex);
    return it != g_mods.tex.end() && it->second.cut && it->second.shown != nullptr ? it->second.shown->levels - 1 : -1;
}
bool mods_mips(GLenum t) {
    if (!g_mods_any.load(std::memory_order_acquire) || t != GL_TEXTURE_2D || (on_gl() && g_replaying)) return false;
    const GLuint tex = glyph_bound();
    std::lock_guard<std::mutex> lock(g_mods.lock);
    const auto it = g_mods.tex.find(tex);
    if (it == g_mods.tex.end()) return false;
    it->second.made_mips = true;
    return it->second.shown != nullptr;
}
void mods_deleted(GLsizei n, const GLuint* names) {
    if (!g_mods_any.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lock(g_mods.lock);
    for (GLsizei i = 0; i < n; i++) mods_forget(names[i], false);
}
void mods_new_context() {
    std::lock_guard<std::mutex> lock(g_mods.lock);
    g_mods.tex.clear();
    g_mods.alive = g_mods.kept = 0;
}

// A mod switched on or off since the last frame: the pictures in the chip's memory changed, some a frame (no hitch).
void mods_follow() {
    if (!g_mods_again.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lock(g_mods.lock);
    g_mods_again = false;
    std::size_t sent = 0;
    int changed = 0;
    for (auto& [tex, m] : g_mods.tex) {
        const mods::Picture* want = g_mods.packs.find(m.key);
        if (want == m.shown || (want != nullptr && g_mods.bad.count(want) != 0) || (want == nullptr && m.stale)) continue;
        if (sent > (8u << 20)) {
            g_mods_again = true;
            break;
        }
        glBindTexture(GL_TEXTURE_2D, tex);
        const mods::Picture* had = m.shown;
        mods_unshown(m);
        bool done = false;
        if (want != nullptr) done = mods_put(tex, m, *want);
        if (!done && had != nullptr) done = mods_back(tex, m);
        if (!done && had != nullptr) m.shown = had, g_mods.alive += had->bytes;  // (it stays till the game loads the picture again)
        sent += want != nullptr ? want->bytes : had != nullptr ? had->bytes : 0;
        changed += done;
    }
    const int u = std::clamp(static_cast<int>(g_state.active_unit - GL_TEXTURE0), 0, kUnits - 1);
    glBindTexture(GL_TEXTURE_2D, g_state.tex2d[u]);
    LOGI("gl: 1.0.1 mods: %d pictures changed at once%s", changed, g_mods_again ? ", more next frame" : "");
}
