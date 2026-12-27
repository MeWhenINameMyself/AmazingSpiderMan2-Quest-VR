// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57, options immersive_mask, realistic_lenses): his mask in play, inside tasm2vr.cpp. mask_gesture.h
// says what his hands do with it, gl/mask_tap.h what the game draws it with, mask_shape.h its form, mask_physics.h how it
// hangs and falls, mask_view.h draws it. With the option off mask_frame returns at once and nothing here draws.
struct MaskJob {  // a suit's shape worked out beside the game (its texture's alpha read before)
    MaskMesh cloth, lens;
    std::vector<unsigned char> px;
    int n = 0;
    MaskShape shape;
    MaskShell shell;
    float half_ipd = kMaskHalfIpd;  // his own, as the headset says
    MaskCloth body;
    std::string who;                // item 84: a character's own mask (his name); empty: the suit's
    double ms = 0;                  //   how long it took to make
    bool kept = false;              //   taken from the cache folder (mask_keep.h), not cut
    std::shared_ptr<const glx::roster::Files> lent;  // ... cut from another character's model (his row's word "mask"): with that one's pictures
    float tint[3] = {1, 1, 1};
    int worn = -1;                  // his own suit's number in the game's list as it was read (vr/suits.h), -1: not known
    std::vector<float> head;        //   ... and its head's places as they were read
    std::atomic<bool> done{false};
};
// Whether b is another suit's or character's than a. The game reads the same suit anew too (a new place, its model for a scene): that is no change.
bool mask_another(const MaskJob& a, long of_a, const MaskJob& b, long of_b) {
    if (a.who.empty() != b.who.empty()) return true;
    if (!b.who.empty()) return of_a != of_b;
    return a.worn >= 0 && b.worn >= 0 ? a.worn != b.worn : a.head != b.head;
}
struct MaskPlay {
    MaskView view;
    std::shared_ptr<MaskJob> job, ready;  // under way; the suit's in use
    long suit = 0, asked = 0;    // whose is in use / being worked out (mask_wearing)
    std::vector<unsigned> pictures;  // item 84: a character's, by the names its mask was made with
    unsigned shine = 0;
    int lens_count = 0;
    bool with_lens = false, told_none = false;
    float half_ipd = kMaskHalfIpd;
    double none_since = -1;
    MaskLook look;
    // the held mask's own frame: the room's axes as it came off, at a place of the world (never mirrored, near its middle)
    bool frame_ok = false;
    float axes[9] = {}, org[3] = {}, scale = 100;    // columns: that frame's x, y, z in the world (unit)
    float R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, o[3] = {};  // room -> that frame, now (columns)
    bool r_ok = false;
    float vel[3] = {};           // his own way in it, m/s
    bool take_off = false;       // it came off this frame: put in the hand once the room is known
    bool letting[2] = {false, false}, taking[2] = {false, false}, dropped = false;
    bool ground_ok = false;
    float ground = 0;
    Vec3 mid{};                  // the held mask's middle in the room
    bool mid_ok = false;
    bool cast = false;           // in his shadow
    bool lost = false;           // fallen out of sight
    int hand = -1;               // the hand whose place in the room was last known while it held it; -1 none
    Vec3 hand_at{};
    bool unseen = false;         // ... and is not now: it waits where it was
    bool shown = false;          // held or dropped, drawn this frame
    double last = -1, told = -1, said_view = -100;
    float dt = 0;
    long worn_n = 0, held_n = 0, frames = 0;
    double cpu = 0;
    double cpu_held = 0, cpu_most = 0;  // item 84: in the hand or falling: its frames and draws, the longest frame (s)
    int mesh_told = -1;
    int view_told = -1;  // 1.0.1 (item 61): option mask_view as the log has it
    float lift = 0;
    // item 88: what the log says of all this (vr/mask_told.h)
    MaskTold tells;
    bool rel_ok = false;
    Vec3 rel{};                     // its middle from the hand that has it, the picture before
    long wrong[4] = {}, wrong_now = 0;
    int unseen_n = 0;               // pictures in a row it should have been before his eyes and was not drawn
    // 1.0.1 (item 59, perf87): the scene under its cloth drawn with fewer dots (vr/mask_fov.h), and what it all costs
    long drawn = 0, drawn_was = 0;  // the worn view's draws, an eye each
    int drawn_run = 0;              // frames in a row it was drawn for both eyes
    MaskFov open[2];                // each eye's openings in the scene's picture, worked out for `open_for`
    std::vector<float> open_for;
    std::weak_ptr<MaskJob> open_of;  // (weak: a later suit's can never have its address)
    struct Openings {
        std::vector<float> at;
        MaskFov open[2];
    };
    std::vector<Openings> kept;     // the last few worked out: the view's few widths come and go with each turn of the head
    glx::MaskFoveation fov;         // as it was taken
    long given_was = 0;             // the eyes' pictures given them up to the frame before
    long fov_given = 0, gpu_n[3] = {};  // the graphics chip's readings: not worn; worn, the scene whole; worn, fewer dots under it
    double gpu[3] = {}, gpu_mean[3] = {}, fov_told = -1;
} g_mp;

// bind axes in the head's frame (columns): his left (+x) is the head's -x, his front (-y) its -z, up is up
constexpr float kMaskBind[9] = {-1, 0, 0, 0, 0, 1, 0, 1, 0};
void mask_mul(const float a[9], const float b[9], float out[9]) {  // columns
    for (int c = 0; c < 3; c++) {
        for (int i = 0; i < 3; i++) out[c * 3 + i] = a[i] * b[c * 3] + a[3 + i] * b[c * 3 + 1] + a[6 + i] * b[c * 3 + 2];
    }
}
void mask_turn(const float a[9], const float v[3], float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = a[i] * v[0] + a[3 + i] * v[1] + a[6 + i] * v[2];
}
void mask_quat(const Quat& q, float out[9]) {
    for (int c = 0; c < 3; c++) {
        const Vec3 v = quest::rotate(q, Vec3{c == 0 ? 1.0f : 0.0f, c == 1 ? 1.0f : 0.0f, c == 2 ? 1.0f : 0.0f});
        out[c * 3] = v.x, out[c * 3 + 1] = v.y, out[c * 3 + 2] = v.z;
    }
}
Vec3 mask_room(const float q[3]) {  // that frame -> the room
    const float d[3] = {q[0] - g_mp.o[0], q[1] - g_mp.o[1], q[2] - g_mp.o[2]};
    const float* R = g_mp.R;
    return Vec3{R[0] * d[0] + R[1] * d[1] + R[2] * d[2], R[3] * d[0] + R[4] * d[1] + R[5] * d[2], R[6] * d[0] + R[7] * d[1] + R[8] * d[2]};
}

// Where it is in the world, held or fallen: by its own frame, that no step of his moves. False: not known.
bool mask_world(float out[3]) {
    const MaskPlay& m = g_mp;
    if (m.ready == nullptr || !m.frame_ok || !m.mid_ok) return false;
    float p[3];
    m.ready->body.middle(p);
    for (int i = 0; i < 3; i++) out[i] = m.org[i] + (m.axes[i] * p[0] + m.axes[3 + i] * p[1] + m.axes[6 + i] * p[2]) * m.scale;
    return std::isfinite(out[0] + out[1] + out[2]);
}
// Heard from there (item 97); its place not known: in the middle, as ever.
void mask_sound(JNIEnv* env, const char* name, float gain, bool known, const float at[3], float near_m) {
    if (!known || !port_sound_at(env, name, gain, at, near_m)) port_sound(env, name, gain);
}

// Where hand h holds it, and how it is turned (that frame): its fingers' middle, in front of the palm.
MaskCloth::Hold mask_hold(int h) {
    MaskCloth::Hold hold;
    if (!g_mask.has[h] || !g_frame_hands_valid || !g_frame_hand[h].valid || !g_mp.r_ok) return hold;
    Vec3 wrist, fingers, back;
    glove_frame(g_frame_hand[h].grip, h == 0, wrist, fingers, back);
    const float size = std::clamp(100.0f / std::max(1e-3f, g_settings.world_scale), 0.5f, 2.0f);
    const Vec3 at = wrist + fingers * (0.095f * size) - back * (0.035f * size);
    const Vec3 side{fingers.y * back.z - fingers.z * back.y, fingers.z * back.x - fingers.x * back.z, fingers.x * back.y - fingers.y * back.x};
    const float p[3] = {at.x, at.y, at.z}, t[9] = {fingers.x, fingers.y, fingers.z, back.x, back.y, back.z, side.x, side.y, side.z};
    mask_turn(g_mp.R, p, hold.at);
    for (int i = 0; i < 3; i++) hold.at[i] += g_mp.o[i];
    mask_mul(g_mp.R, t, hold.turn);
    hold.on = std::isfinite(hold.at[0] + hold.at[1] + hold.at[2]);
    return hold;
}

// Whose mask he wears: gl/mask_tap.h's number of the suit, or (item 84) the character's drawn in his body's place.
constexpr long kMaskCharacter = 1000000;  // (+ his model's number)
long mask_wearing() {
    const int c = glx::character_status().shown;
    return c >= 0 ? kMaskCharacter + c : glx::mask_tapped().suit;
}
std::string mask_name() { return g_mp.ready == nullptr ? "none" : !g_mp.ready->who.empty() ? g_mp.ready->who : mask_suit_name(g_mp.lens_count); }
// Where the cut masks are kept, beside the game's programs (glx::set_program_cache): Android may empty it, then they are cut again.
std::string mask_folder() { return g_settings.data_folder.substr(0, g_settings.data_folder.rfind('/')) + "/cache/masks"; }
// Under the three options in the headset's menu: why nothing of a mask shows now, in plain words; nothing: it is there, or all is said.
void mask_says() {
    const int shown = glx::character_status().shown;
    const bool on = g_settings.immersive_mask, any = chars::mask_there();
    const bool making = g_mp.job != nullptr && mask_wearing() != g_mp.suit, none = g_mp.ready == nullptr && g_mp.job == nullptr && g_mp.suit != 0 && mask_wearing() == g_mp.suit;
    const bool off = g_mask.state == MaskState::kGone || g_mask.dropped();
    const int now = !on ? 0 : !any ? 1 : making ? 2 : none ? 3 : off ? 4 : 5;
    static int s_now = -1, s_shown = -2;
    static bool s_options[2] = {false, false};
    if (now == s_now && shown == s_shown && s_options[0] == g_settings.realistic_lenses && s_options[1] == g_settings.mask_view) return;
    s_now = now, s_shown = shown, s_options[0] = g_settings.realistic_lenses, s_options[1] = g_settings.mask_view;
    const chars::Character* c = chars::of_model(shown);
    const std::string who = c != nullptr ? c->name : "Spider-Man";
    const std::string why = now == 1 ? who + " has no mask: nothing shows now. It stays On for whoever has one."
                            : now == 2 ? "The mask of " + who + " is being made: your view stays clear for a moment."
                            : now == 3 ? "No mask could be made for " + who + ": your view stays clear."
                            : now == 4 ? "It is off: grip at the top of your head and pull down to have it on again."
                                       : "";
    menu::say("option.immersive_mask", why);
    const std::string needs = "Does nothing while Immersive mask is Off.";
    menu::say("option.realistic_lenses", !g_settings.realistic_lenses ? "" : on ? why : needs);
    menu::say("option.mask_view", !g_settings.mask_view ? "" : on ? why : needs);
}
// The mask of a character, cut out of his own head model and pictures (vr/mask_head.h), on a thread of its own.
void mask_character(long wearing) {
    MaskPlay& m = g_mp;
    const bool fresh = wearing != m.suit, eyes = m.ready != nullptr && std::fabs(m.ready->half_ipd - m.half_ipd) > 0.0007f;
    glx::CharacterHead head;
    if (!glx::character_head(head) || kMaskCharacter + head.id != wearing) return;
    if (!fresh && m.ready != nullptr && m.ready->lent == nullptr && (head.pictures != m.pictures || head.shine != m.shine)) {
        // (he was somebody else meanwhile and his model was made anew: the same mask, its pictures by their new names)
        m.pictures = head.pictures, m.shine = head.shine;
        if (!m.view.set_shape(m.ready->shape, m.ready->shell, m.ready->body, m.pictures, m.shine)) LOGW("1.0.1 mask character: %s's was not taken again: the view stays clear", m.ready->who.c_str());
    }
    if (m.job != nullptr || (!fresh && !eyes) || (!fresh && (g_mask.in_hand() || g_mask.dropped()))) return;
    const auto j = std::make_shared<MaskJob>();
    const chars::Character *c = chars::of_model(head.id), *of = c != nullptr ? chars::mask_of(*c) : nullptr;
    j->who = c != nullptr ? c->name : "model " + std::to_string(head.id);
    j->half_ipd = m.half_ipd;
    m.job = j;
    m.asked = wearing;
    m.with_lens = true, m.lens_count = 0;
    std::thread([j, files = head.files, lender = of != c ? of : nullptr, id = head.id, folder = mask_folder()] {
        const auto from = std::chrono::steady_clock::now();
        const auto took = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); };
        std::shared_ptr<const glx::roster::Files> f = files;
        std::string no;
        if (lender != nullptr) j->lent = f = chars::files_of(*lender, no);
        if (f == nullptr) {
            LOGW("1.0.1 mask character: %s's comes from %s's model, and that could not be read: %s", j->who.c_str(), lender->name.c_str(), no.c_str());
            j->shape.why = "the model it comes from could not be read";
            j->done.store(true, std::memory_order_release);
            return;
        }
        const std::uint64_t print = mask_keep_of(*f, __DATE__ " " __TIME__);
        const std::string path = folder + "/c" + std::to_string(f->id >= 0 ? f->id : id) + ".mask";
        const char* why = "";
        j->kept = mask_kept(path, print, j->shape, j->shell, j->tint, why);
        const bool cut = !j->kept, fit = !j->kept || std::fabs(j->shell.half_ipd - j->half_ipd) > 0.0007f;  // (kept for other eyes: fitted anew)
        if (cut) {
            const MaskHead h = glx::roster::mask_head(f);
            j->shape = mask_of_head(h);
            if (j->shape.ok) mask_head_tint(h, j->shape, j->tint);
        }
        if (j->shape.ok) {
            if (fit) {
                j->shell = mask_shell(j->shape, j->half_ipd);
                mask_layers(j->shape, j->shell);
            }
            j->body.build(j->shape, 0);
        }
        j->ms = took();
        MaskShape s;  // (kept once it is in use: he does not wait for the disk)
        if (fit && j->shape.ok && j->shell.ok) s = j->shape;
        MaskShell h = j->shell;
        float tint[3] = {j->tint[0], j->tint[1], j->tint[2]};
        const std::string who = j->who;
        const double ms = j->ms;
        j->done.store(true, std::memory_order_release);
        if (!s.ok) return;
        const bool good = mask_keep(path, print, s, h, tint);
        LOGI("1.0.1 mask kept: %s's %s (%s) in %.0f ms on a thread of its own; %s", who.c_str(), cut ? "cut from the model" : "fitted to other eyes", cut ? why : "the cut itself was kept", ms,
             good ? "kept for the next time" : "NOT kept (the cache folder took it not): cut again the next time");
    }).detach();
}
// The suit he wears: its shape worked out once, beside the game; in use from the frame it is there.
void mask_suit(double now, bool play) {
    MaskPlay& m = g_mp;
    const glx::MaskTap& tap = glx::mask_tapped();
    if (m.job != nullptr && m.job->done.load(std::memory_order_acquire)) {
        const bool his = m.job->who.empty() || (glx::character_status().shown >= 0 && kMaskCharacter + glx::character_status().shown == m.asked);
        if (his && m.job->lent != nullptr && m.job->shape.ok && !m.view.lend(*m.job->lent)) return;  // (a picture a frame)
        const std::shared_ptr<MaskJob> j = std::move(m.job);
        m.job = nullptr;
        const MaskShape& s = j->shape;
        const bool another = m.ready != nullptr && mask_another(*m.ready, m.suit, *j, m.asked);
        glx::CharacterHead head;  // (a character's: with his pictures as they are on the graphics chip now)
        if (!j->who.empty() && (!glx::character_head(head) || kMaskCharacter + head.id != m.asked)) {  // (he is somebody else by now)
            m.view.unlend();
            return;
        }
        if (j->lent != nullptr) head.pictures = m.view.lent();
        if (s.ok && j->shell.ok && j->body.ready() && m.view.set_shape(s, j->shell, j->body, head.pictures, head.shine)) {
            m.ready = j;
            m.suit = m.asked;
            m.pictures = head.pictures, m.shine = head.shine;
            std::copy(j->tint, j->tint + 3, m.look.tint);
            if (!j->who.empty()) {
                LOGI("1.0.1 mask character: %s's own%s%s, %s in %.0f ms: his lenses found by %s (widest gap closed %.2f cm); his face set straight by %.1f degrees and %.2f cm, layers lifted by "
                     "up to %.2f cm, its hem at %.1f cm of his height, rising %.2f; %d places of cloth%s, %zu pictures", j->who.c_str(), j->lent != nullptr ? ", cut from the model of c" : "", j->lent != nullptr ? std::to_string(j->lent->id).c_str() : "",
                     j->kept ? "taken from the kept ones" : "made", j->ms, mask_how(s.how), s.gap, -s.turned, -s.moved, s.lifted, s.hem,
                     s.hem_rise, static_cast<int>(j->body.net_at().size() / 3), j->body.net() ? " (a net the fine mask hangs on)" : "", head.pictures.size());
            }
            LOGI("1.0.1 mask suit: %s (lens piece of %d, %.2f cm from its hole): %zu cloth and %zu lens triangles; the left lens "
                 "%.1f x %.1f cm, its glass %.1f x %.1f, a frame of %.2f, facing %.0f degrees out; %s; its colour %.2f %.2f %.2f",
                 mask_name().c_str(), m.lens_count, m.with_lens && j->who.empty() ? tap.lens_gap : 0.0f, s.cloth.tris(), s.lens.tris(), s.eye[0].width, s.eye[0].height,
                 s.eye[0].glass_width, s.eye[0].glass_height, s.eye[0].frame, std::acos(std::clamp(-s.eye[0].f[1], -1.0f, 1.0f)) * 57.3f,
                 s.lens.tris() > 0 ? "its own lens" : "open eye holes, no lens", j->tint[0], j->tint[1], j->tint[2]);
            LOGI("1.0.1 mask view: the 3D model round his eyes, each eye from its own place: x%.2f of its size, %.1f cm of the nose "
                 "drawn in a side, the nearest %.1f cm; for eyes %.0f mm apart; straight ahead %.2f inside the lens, seen %.2f outward, %.2f inward, %.2f down, %.2f up; the split "
                 "alpha %s, normal map %s, shine map %s, the game's reflections %s, his light %s",
                 j->shell.scale, j->shell.nose, j->shell.near_cm, j->shell.half_ipd * 2000, j->shell.clear, j->shell.across, j->shell.inward, j->shell.down, j->shell.up, tap.tex.alpha != 0 ? "yes" : "no",
                 tap.tex.bump != 0 ? "yes" : "none bound", tap.tex.shine != 0 ? "yes" : "none bound", tap.tex.sky != 0 ? "yes" : "none (the port's own streaks)",
                 tap.light.ok ? "the game's" : "not given: a plain daylight");
            m.mesh_told = -1;
            // another suit or character chosen with the old one's in his hand, on the ground or gone: that one went with it, the new one's is on
            // his face. The same suit read anew (a new place): in the hand it is put there again, fallen it is gone
            const MaskState was = g_mask.state;
            if (another && g_mask.dressed_anew()) {
                m.take_off = m.dropped = m.lost = m.mid_ok = m.frame_ok = false;
                m.taking[0] = m.taking[1] = m.letting[0] = m.letting[1] = false;
                m.tells.off_at = -1;
                LOGI("1.0.1 mask: %s chosen with the old one's mask %s: that one went with it, the new one's is on his face", j->who.empty() ? "another suit" : j->who.c_str(),
                     was == MaskState::kHeld ? "in his hand" : was == MaskState::kGone ? "taken off before" : "let go");
            } else if (g_mask.in_hand()) {
                m.take_off = true;
            } else if (g_mask.dropped()) {
                m.lost = true;
            }
        } else {
            m.suit = m.asked;
            m.ready = nullptr;
            LOGW("1.0.1 mask view: none for %s (%s): the view stays clear", j->who.empty() ? "this suit" : j->who.c_str(), !s.ok ? s.why : !j->shell.ok ? "its lenses are not before the eyes" : "it was not taken");
        }
    }
    if (const long wearing = mask_wearing(); wearing >= kMaskCharacter) {
        m.none_since = -1;
        mask_character(wearing);
        return;
    }
    if (m.job != nullptr || tap.cloth.idx.empty()) {
        if (!play || m.job != nullptr) m.none_since = -1;
        if (play && m.job == nullptr) {
            if (m.none_since < 0) m.none_since = now;
            if (now - m.none_since > 10 && !m.told_none) {
                m.told_none = true;
                LOGW("1.0.1 mask view: none: his head was not seen among the game's draws for 10 s of play (%ld pieces read, %ld not "
                     "readable): the view stays clear", tap.reads, tap.failed);
            }
        }
        return;
    }
    m.none_since = -1;
    const bool lens = tap.lens_of == tap.suit && tap.lens_gap < 0.08f;
    const bool fresh = tap.suit != m.suit;
    const bool eyes = m.ready != nullptr && std::fabs(m.ready->half_ipd - m.half_ipd) > 0.0007f;  // (he turned the headset's wheel)
    if (!fresh && !eyes && (m.with_lens || !lens)) return;      // (a lens that came late: worked out again with it)
    if (!lens && tap.frames < 90) return;                      // (Bag-Man has none; the others' comes in the first frames)
    if (g_mask.in_hand() || g_mask.dropped()) {
        if (!fresh) return;
    }
    const auto j = std::make_shared<MaskJob>();
    const unsigned tex = lens && tap.tex.lens_colour != 0 ? tap.tex.lens_colour : tap.tex.colour;
    const unsigned al = lens && tap.tex.lens_colour != 0 ? tap.tex.lens_alpha : tap.tex.alpha;
    if (glIsTexture(tex) == GL_FALSE || !m.view.read_alpha(tex, al != 0 && glIsTexture(al) ? al : 0, j->px, j->n)) j->n = 0;
    j->cloth = tap.cloth;
    j->worn = suits_worn(), j->head = tap.cloth.pos;
    if (lens) j->lens = tap.lens;
    j->half_ipd = m.half_ipd;
    m.job = j;
    m.asked = tap.suit;
    m.with_lens = lens;
    m.lens_count = lens ? tap.lens_count : 0;
    std::thread([j] {
        const auto texel = [&](float u, float v) {
            const float n = static_cast<float>(j->n);
            const int x = std::clamp(static_cast<int>((u - std::floor(u)) * n), 0, j->n - 1), y = std::clamp(static_cast<int>((v - std::floor(v)) * n), 0, j->n - 1);
            return &j->px[static_cast<size_t>(y * j->n + x) * 4];
        };
        const float stiff = j->lens.tris() == 0 ? 1.0f : 0.0f;  // (the bag: paper)
        j->shape = mask_shape(std::move(j->cloth), std::move(j->lens));
        if (j->shape.ok) {
            mask_glass(j->shape, [&](float u, float v) { return j->n > 0 ? static_cast<float>(texel(u, v)[3]) / 255.0f : 0.0f; });
            if (j->n > 0) mask_lens_tint(j->shape, texel, j->tint);
            j->shell = mask_shell(j->shape, j->half_ipd);
            j->body.build(j->shape, stiff);
        }
        j->px.clear();
        j->done.store(true, std::memory_order_release);
    }).detach();
}

// Something that must not be: at once with what stood round it, five times a run each, then only counted (item 88).
template <class... A>
void mask_wrong(int which, const char* what, A... a) {
    g_mp.wrong_now++;
    if (++g_mp.wrong[which] > 5) return;
    char t[240];
    std::snprintf(t, sizeof(t), what, a...);
    LOGW("1.0.1 mask WRONG (%ld): %s; %s's, %s, in play %s", g_mp.wrong[which], t, mask_name().c_str(), g_mask.worn() ? "worn" : g_mask.in_hand() ? "in the hand" : g_mask.dropped() ? "let go" : "off", g_mask.seen > 0 ? "yes" : "no");
}
// What else has hand h, that a grip of it is not the mask's; null: nothing.
const char* mask_hand_has(int h, bool held_play, double now) {
    return held_play ? "the game holds him by it" : climb_held(h) || g_climb_has ? "he climbs" : g_body_state == kMoveWall ? "he is on a wall" : now - g_climb_touch_at[h] < 0.1 ? "a wall in its reach"
           : g_phys[h].rope.live() ? "a web of it" : g_take[h].on ? "a thing it takes" : g_take[h].near_it ? "a thing in its reach" : g_hand_full[h] ? "a thing in it" : nullptr;
}
// Before the controllers go to the game (after phone_frame): what his hands do with it. A hand that has it is no fist.
void mask_frame(JNIEnv* env, quest::FrameInfo& fi, bool play, bool held_play, double now, float dt) {
    MaskPlay& m = g_mp;
    const bool on = g_settings.immersive_mask && chars::mask_there();  // (item 84: a character without a mask)
    mask_says();
    static bool s_alone = false;
    if (g_settings.realistic_lenses && !on && !s_alone) {
        s_alone = true;
        LOGI("1.0.1 mask lenses: Realistic lenses is on and Immersive mask off: nothing is drawn (it stays as chosen)");
    }
    if (on) s_alone = false;
    // item 84: his face under it, wherever he himself is seen (from behind, in the selfie, a photo, a cutscene), while it is off his head
    chars::want_face(on);
    glx::set_character_bare(on && m.ready != nullptr && !m.ready->who.empty() && mask_wearing() == m.suit && (g_mask.in_hand() || g_mask.dropped() || g_mask.state == MaskState::kGone));
    if (!on && g_mask.state == MaskState::kOff && !m.shown) {
        if (m.ready != nullptr) {  // (turned off: all of it let go)
            m.ready = nullptr;
            m.suit = 0;
            glx::mask_shadow(nullptr, 0);
            LOGI("1.0.1 mask: off");
        }
        glx::mask_tap(false);
        return;
    }
    glx::mask_tap(on);
    m.dt = dt;
    m.last = now;
    m.shown = false;
    const float apart = quest::length(fi.eye[1].position - fi.eye[0].position);  // (his own eyes', by the headset)
    if (apart > 0.050f && apart < 0.080f) m.half_ipd = apart * 0.5f;
    if (on) mask_suit(now, play && g_first_person && !g_at_game_cam);
    MaskIn in;
    in.on = on && m.ready != nullptr;
    in.play = play && g_first_person && !g_at_game_cam && !g_phone_held && !g_selfie_now;
    in.live = play;
    in.fight = in_combat(now) || player_fighting();
    in.dt = dt;
    const Quat inv = quest::conjugate(fi.head.orientation);
    const auto to_head = [&](const Vec3& p, float out[3]) {
        const Vec3 v = quest::rotate(inv, p - fi.head.position);
        out[0] = v.x, out[1] = v.y, out[2] = v.z;
    };
    const char* busy[2] = {};
    for (int h = 0; h < 2; h++) {
        MaskHandIn& a = in.hand[h];
        a.valid = fi.hand_valid[h];
        if (a.valid) to_head(fi.hand_grip[h].position, a.at);
        a.speed = g_hand_speed[h].speed();
        a.grip = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
        a.trigger = h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger;
        busy[h] = mask_hand_has(h, held_play, now);
        a.taken = busy[h] != nullptr;  // (at his other hand's web, past his face as he hangs: that grip climbs it)
    }
    if (m.mid_ok) to_head(m.mid, in.mask_at);
    in.mask_known = m.mid_ok;
    in.settled = m.ready != nullptr && (m.ready->body.settled() || !m.frame_ok);
    const MaskGesture before = g_mask;
    char numbers[420];
    static int s_not = 0;
    if (mask_not_taken(m.tells, before, in, busy, now, numbers, sizeof(numbers)) && s_not < 300) s_not++, LOGI("1.0.1 mask: %s", numbers);
    const bool had[2] = {g_mask.has[0], g_mask.has[1]};
    const bool was_worn = g_mask.worn();
    const int lead = g_mask.lead;
    const unsigned ev = g_mask.step(in);
    for (int h = 0; h < 2; h++) {
        if (g_mask.in_hand() && !was_worn && !(ev & kMaskOff)) {
            m.taking[h] = m.taking[h] || (g_mask.has[h] && !had[h]);
            m.letting[h] = m.letting[h] || (!g_mask.has[h] && had[h]);
        }
        if (g_mask.hand_busy(h)) (h == 0 ? fi.controls.left_grip : fi.controls.right_grip) = 0, (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) = 0;
    }
    if (ev & kMaskOff) m.take_off = true;
    if (ev & kMaskDrop) {
        m.dropped = true;
        m.ground_ok = now - g_ground_at < 1.5 && std::isfinite(g_ground_up);
        m.ground = m.ground_ok ? g_ground_up : 0;
    }
    if (ev & kMaskOnAny) m.mid_ok = m.frame_ok = false;
    if (ev == 0 && !g_mask.in_hand()) m.taking[0] = m.taking[1] = m.letting[0] = m.letting[1] = false;
    // felt and heard: a hold is a short tick, each step of the pull a lighter one, on and off a soft thump
    const int a = g_mask.lead;
    if (ev & (kMaskGrab | kMaskCrown)) clip(a, now, 0.45f, 0.03f, 0.04f, kFeelTouch);
    if (ev & kMaskTick) {
        for (int h = 0; h < 2; h++) if (g_mask.has[h]) clip(h, now, 0.16f + 0.16f * g_mask.progress, 0.012f, 0.02f, kFeelTouch);
    }
    if (ev & kMaskOff) {
        float at[3] = {};
        const bool known = fi.hand_valid[a] && arm_world(g_arm_space, fi.hand_grip[a].position, at);
        clip(a, now, 0.6f, 0.05f, 0.10f, kFeelTouch), mask_sound(env, "mask_off", 0.6f, known, at, 0);
    }
    if (ev & kMaskTwo) clip(1 - a, now, 0.45f, 0.03f, 0.04f, kFeelTouch);
    if (ev & kMaskSlip) clip(lead, now, 0.2f, 0.02f, 0.03f, kFeelTouch);
    if (ev & kMaskDrop) clip(lead, now, 0.15f, 0.015f, 0.03f, kFeelTouch);
    if (ev & kMaskOnAny) {
        for (int h = 0; h < 2; h++) if (had[h] || h == lead) clip(h, now, 0.6f, 0.05f, 0.12f, kFeelTouch);
        port_sound(env, "mask_on", 0.6f);  // (on his head: in the middle)
    }
    if ((ev & kMaskLand) && m.ground_ok) {
        float at[3] = {};
        const bool known = mask_world(at);
        mask_sound(env, "mask_land", 0.35f, known, at, 3.0f);
    }
    static const struct { unsigned bit; const char* what; } kSaid[] = {
        {kMaskGrab, "a hand took hold at the chin"}, {kMaskOff, "pulled off, in the hand"}, {kMaskSlip, "let go before it was off: it sits again"},
        {kMaskTwo, "in both hands"}, {kMaskOneLess, "in one hand"}, {kMaskFight, "a fight: out of his hands"}, {kMaskDrop, "dropped: it falls"},
        {kMaskLand, "lies on the ground"}, {kMaskFaded, "faded away"}, {kMaskCrown, "a hand at the top of the head, pulling it down"},
        {kMaskOnOne, "on again, by one hand"}, {kMaskOnTwo, "on again, by both hands"}, {kMaskOnCrown, "on again, from the top of the head"}};
    static int s_said = 0;
    if (ev != 0) mask_numbers(m.tells, ev, before, g_mask, in, mask_name().c_str(), m.mid_ok ? quest::length(m.mid - fi.head.position) : 0.0f, now, numbers, sizeof(numbers));
    for (const auto& k : kSaid) {
        if ((ev & k.bit) && s_said < 400) s_said++, LOGI("1.0.1 mask: %s (%s hand); %s", k.what, lead == 0 && !(ev & (kMaskGrab | kMaskCrown)) ? "left" : (a == 0 ? "left" : "right"), numbers);
    }
    if (before.crown && !g_mask.crown && !(ev & kMaskOnCrown) && s_said < 400) {
        s_said++;
        LOGI("1.0.1 mask: let go before it was on: it stays off (%s hand); %.0f%% of the %.0f cm down%s", before.lead == 0 ? "left" : "right", 100 * before.progress, 100 * MaskGesture::kPullCrown, in.fight ? ", a fight began" : !in.play ? ", not in play" : "");
    }
    if (!g_mask.in_hand()) m.rel_ok = false;
    if (in.on && in.play && !in.fight) {
        if (g_mask.state == MaskState::kOn) {
            g_menu.hint("hint_mask_off_101", "Immersive mask: hold the grip at the bottom of your chin and pull up to take the mask off. It stays in that "
                        "hand while you hold the grip.", now);
        } else if (g_mask.in_hand() && !g_mask.donning) {
            g_menu.hint("hint_mask_on_101", "Put the mask back on: bring it to your face and pull down, with one hand or both. Let go and it "
                        "falls and fades.", now);
        } else if (g_mask.state == MaskState::kGone) {
            g_menu.hint("hint_mask_top_101", "No mask in your hand? Hold the grip at the top of your head and pull down: it is on again.", now);
        }
    }
    // the light and the textures of this moment (last frame's draws of him)
    const glx::MaskTap& tap = glx::mask_tapped();
    m.look.tex = tap.tex;
    m.look.light = tap.light;
    m.look.mesh = g_settings.realistic_lenses;
    std::copy(tap.outline, tap.outline + 3, m.look.edge);
    m.look.edge_on = tap.outline_size > 0 && !m.view.of_character() ? 0.35f : 0.0f;  // (a character's frame has its own colours)
    const int mesh = !in.on ? -1 : m.look.mesh ? 1 : 0;
    if (mesh != m.mesh_told && mesh >= 0) {
        m.mesh_told = mesh;
        const float mm = MaskView::kStepX * 10 * m.ready->shell.scale, ahead = [&] {
            float p[3];
            m.ready->shell.place(m.ready->shape.eye[0].c, p);
            return std::max(1.0f, 100 * std::hypot(p[0] + m.half_ipd, p[1], p[2]));
        }();
        int w = 0, hh = 0;
        g_headset->target_size(quest::kTargetLeftEye, w, hh);
        const float dots = static_cast<float>(w) / (std::tan(fi.fov[0][1]) - std::tan(fi.fov[0][0]));
        LOGI("1.0.1 mask lenses: %s, suit %s, pitch %.1f mm (%.0f px at %.0f cm), open %.0f%%", m.ready->shape.lens.tris() == 0 ? "none (open holes: Realistic lenses changes nothing)" : mesh == 1 ? "mesh" : "film",
             mask_name().c_str(), mm, mm * 0.1f / ahead * dots, ahead, 100 * MaskView::kOpen);
    }
    if (const int view = g_settings.mask_view ? 1 : 0; in.on && view != m.view_told) {  // 1.0.1 (item 61)
        m.view_told = view;
        LOGI("1.0.1 mask view: See through the mask %s", view == 1 ? "ON: the world through its eyes while it is worn"
             : "off: worn, nothing of it is drawn at the eyes; taking it off, holding it and putting it on as ever");
    }
    if (m.told < 0) m.told = now;
    if (now - m.told > 10) {
        LOGI("1.0.1 mask: %s; worn view drawn %ld times, in the hand or falling %ld, in %ld frames (%.2f ms a frame of the processor's; in the hand or falling %.2f, %.2f at most); "
             "off %ld, on %ld, dropped %ld; grips not taken: a fight %ld, the hand busy %ld, too fast %ld",
             g_mask.worn() ? "on" : g_mask.in_hand() ? "in his hand" : g_mask.dropped() ? "on its way to the ground" : g_mask.state == MaskState::kGone ? "gone" : "none yet",
             m.worn_n, m.held_n, m.frames, m.frames > 0 ? m.cpu * 1000 / static_cast<double>(m.frames) : 0.0, m.held_n > 0 ? m.cpu_held * 2000 / static_cast<double>(m.held_n) : 0.0,
             m.cpu_most * 1000, g_mask.offs, g_mask.ons, g_mask.drops, g_mask.refused_fight, g_mask.refused_other,
             g_mask.refused_fast);
        char line[700];
        if (mask_summary(m.tells, m.wrong_now, line, sizeof(line))) LOGI("1.0.1 mask in his hands over %.0f s (%s): %s", now - m.told, mask_name().c_str(), line);
        m.wrong_now = 0;
        m.told = now;
        m.worn_n = m.held_n = m.frames = 0;
        m.cpu = m.cpu_held = m.cpu_most = 0;
    }
}

// After the frame's draws, the room and the world as the picture has them: the held mask's step.
void mask_physics_frame(const quest::FrameInfo& fi, const WorldFromRoom& w) {
    MaskPlay& m = g_mp;
    const bool moving = m.ready != nullptr && (g_mask.in_hand() || g_mask.dropped());
    if (!moving || !w.valid) {
        if (!moving) {
            m.take_off = m.dropped = false;
            if (m.cast) glx::mask_shadow(nullptr, 0);
            m.cast = false;
            m.mid_ok = m.r_ok = false;
            m.hand = -1;
        }
        return;
    }
    MaskCloth& c = m.ready->body;
    const float s = std::max(1e-3f, w.scale);
    if (m.take_off || !m.frame_ok) {
        if (!g_mask.in_hand()) return;  // (it never came into a hand: nothing falls)
        for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) m.axes[k * 3 + i] = w.lin[3 * i + k] / s;
        world_of(w, fi.head.position, m.org);
        m.scale = s;
        m.frame_ok = true;
        m.r_ok = false;
    }
    float R[9], o[3];
    const float d[3] = {w.t[0] - m.org[0], w.t[1] - m.org[1], w.t[2] - m.org[2]};
    for (int i = 0; i < 3; i++) {
        const float* ax = &m.axes[i * 3];
        o[i] = (ax[0] * d[0] + ax[1] * d[1] + ax[2] * d[2]) / s;
        for (int k = 0; k < 3; k++) R[k * 3 + i] = (ax[0] * w.lin[k] + ax[1] * w.lin[3 + k] + ax[2] * w.lin[6 + k]) / s;
    }
    const float hp[3] = {fi.head.position.x, fi.head.position.y, fi.head.position.z};
    float up[3], ground = 0;
    for (int i = 0; i < 3; i++) up[i] = g_up_known ? m.axes[i * 3 + g_up_axis] * g_up_sign : (i == 1 ? 1.0f : 0.0f);
    if (g_up_known) ground = m.ground - m.org[g_up_axis] * g_up_sign / s;
    if (m.r_ok) {
        // his own movement since the last frame: what he holds goes with him, and the air blows against it
        float a[3], b[3], v[3];
        mask_turn(m.R, hp, a), mask_turn(R, hp, b);
        float far = 0;
        for (int i = 0; i < 3; i++) v[i] = b[i] + o[i] - a[i] - m.o[i], far += v[i] * v[i];
        const bool jump = far > 4.0f;  // (2 m in a frame: a recentre, a new place)
        for (int i = 0; i < 3; i++) {
            const float now_v = jump ? 0.0f : std::clamp(v[i] / std::max(m.dt, 0.005f), -35.0f, 35.0f);
            m.vel[i] += (now_v - m.vel[i]) * std::min(1.0f, m.dt * 12.0f);
        }
        if (g_mask.in_hand()) {
            c.carry([&](float* p) {
                const Vec3 r = mask_room(p);
                const float q[3] = {r.x, r.y, r.z};
                float n[3];
                mask_turn(R, q, n);
                for (int i = 0; i < 3; i++) p[i] = n[i] + o[i];
            });
        }
    } else {
        m.vel[0] = m.vel[1] = m.vel[2] = 0;
    }
    std::copy(R, R + 9, m.R);
    std::copy(o, o + 3, m.o);
    m.r_ok = true;
    if (m.take_off) {
        // it comes off as it sat: turned as his head is, its chin in the hand that pulled it
        const int by = !mask_hold(g_mask.lead).on && mask_hold(1 - g_mask.lead).on ? 1 - g_mask.lead : g_mask.lead;
        const MaskCloth::Hold h = mask_hold(by);
        if (!h.on) {  // (that hand's place is not known now: in it as soon as it is)
            m.mid_ok = false;
            glx::mask_shadow(nullptr, 0);
            return;
        }
        float head[9], room[9], turn[9];
        const float zero[3] = {0, 0, 0};
        mask_quat(fi.head.orientation, head);
        mask_mul(head, kMaskBind, room);
        mask_mul(m.R, room, turn);
        c.put_on_head(turn, zero);
        const MaskShape& sh = m.ready->shape;
        float front = 1e9f, z = 0;
        for (size_t v = 1; v < sh.place.size(); v += 3) front = std::min(front, sh.place[v]);
        for (const MaskEye& e : sh.eye) z += e.c[2] * 0.5f;
        const float chin[3] = {0, (front + 2.0f) * 0.01f, (z - 12.0f) * 0.01f};
        float want[3], best = 1e9f;
        mask_turn(turn, chin, want);
        size_t at = 0;
        for (size_t v = 0; v < c.at().size(); v += 3) {
            const float x = std::hypot(c.at()[v] - want[0], c.at()[v + 1] - want[1], c.at()[v + 2] - want[2]);
            if (x < best) best = x, at = v;
        }
        float t[3];
        for (size_t i = 0; i < 3; i++) t[i] = h.at[i] - c.at()[at + i];
        c.put_on_head(turn, t);
        c.take_hold(by, h);
        m.take_off = m.lost = m.unseen = false;
        m.taking[by] = m.letting[0] = m.letting[1] = false;
        m.taking[1 - by] = g_mask.has[1 - by];  // (another suit's, in both hands)
        m.hand = -1;
    }
    MaskCloth::Hold hold[2] = {mask_hold(0), mask_hold(1)};
    if (g_mask.in_hand()) {
        // a hand not seen for a time (its controller asleep): it waits. Seen again, or the room set anew under him (a recentre):
        // the whole of it goes where the hand is, it is not dragged there by the few places the fingers hold
        const int by = hold[g_mask.lead].on ? g_mask.lead : hold[1 - g_mask.lead].on ? 1 - g_mask.lead : -1;
        if (by < 0) {
            m.unseen = true;
        } else {
            const Vec3 at = g_frame_hand[by].grip.position, gone = at - m.hand_at;
            if (m.hand == by && (m.unseen || quest::length(gone) > 0.35f)) {
                const float g[3] = {gone.x, gone.y, gone.z};
                float to[3];
                mask_turn(m.R, g, to);
                c.carry([&](float* p) { for (int i = 0; i < 3; i++) p[i] += to[i]; });
            }
            m.hand = by, m.hand_at = at;
            m.unseen = false;
        }
    }
    for (int h = 0; h < 2; h++) {
        if (m.letting[h]) c.let_go(h);
        if (m.taking[h] && hold[h].on) c.take_hold(h, hold[h]), m.taking[h] = false;
        m.letting[h] = false;
    }
    if (m.dropped) {
        c.let_go();
        c.push(m.vel);  // (out of a running or falling man's hand it goes on as he went)
        m.dropped = false;
    }
    float wind[3] = {0, 0, 0};
    if (g_mask.in_hand()) for (int i = 0; i < 3; i++) wind[i] = -m.vel[i];
    if (!g_mask.in_hand() || !m.unseen) c.step(m.dt, up, g_mask.dropped() && m.ground_ok && g_up_known, ground, wind, hold);
    float mid[3];
    c.middle(mid);
    m.mid = mask_room(mid);
    m.mid_ok = std::isfinite(m.mid.x + m.mid.y + m.mid.z);
    if (!m.mid_ok) mask_wrong(0, "its cloth has no place (%.2f %.2f %.2f)", mid[0], mid[1], mid[2]);
    if (const int by = hold[g_mask.lead].on ? g_mask.lead : 1 - g_mask.lead; g_mask.in_hand() && m.mid_ok && hold[by].on && g_mask.has[by]) {  // (item 88)
        float near_ = 1e9f;
        const std::vector<float>& at = c.at();
        for (size_t v = 0; v + 2 < at.size(); v += 3) {
            const float x = at[v] - hold[by].at[0], y = at[v + 1] - hold[by].at[1], z = at[v + 2] - hold[by].at[2];
            near_ = std::min(near_, x * x + y * y + z * z);
        }
        const Vec3 rel = m.mid - g_frame_hand[by].grip.position;
        const float apart = 100 * std::sqrt(near_);
        mask_held_frame(m.tells, apart, m.rel_ok ? 100 * quest::length(rel - m.rel) : 0.0f, m.dt);
        m.rel = rel, m.rel_ok = true;
        if (apart > 15 && m.tells.n > 30) mask_wrong(1, "it hangs %.0f cm from the fingers that hold it", apart);
    }
    if (g_mask.dropped() && (!m.mid_ok || quest::length(m.mid - fi.head.position) > 40.0f)) m.lost = true;  // (out of sight)
    // in his own shadow, from the next frame's cast on
    m.cast = m.mid_ok && g_settings.fp_body && g_mask.fade > 0.5f && !m.lost && mask_wearing() == m.suit;  // (an old suit's: gone with it)
    if (m.cast) {
        static std::vector<float> s_tri;
        s_tri.clear();
        for (const std::uint32_t v : c.faces()) {
            const float* p = &c.net_at()[v * 3];
            for (int i = 0; i < 3; i++) s_tri.push_back(m.org[i] + (m.axes[i] * p[0] + m.axes[3 + i] * p[1] + m.axes[6 + i] * p[2]) * s);
        }
        glx::mask_shadow(s_tri.data(), static_cast<int>(s_tri.size() / 9));
    } else {
        glx::mask_shadow(nullptr, 0);
    }
}

// What both draws need, once a frame. `any`: something of the mask is to be drawn.
struct MaskDrawNow {
    bool worn = false, held = false;
    MaskLook head, room;
    MaskDepth depth;
    unsigned eye_depth[2] = {0, 0};
    Pose eye[2];
    float lin[9] = {}, off[3] = {};
} g_mask_now;
void mask_draw_eye(unsigned texture, int w, int h, const Pose& eye, const float fov[4], int which) {
    const int e = which == 1 ? 1 : 0;
    const MaskDrawNow& n = g_mask_now;
    if (n.held) {
        MaskDepth d = n.depth;
        d.texture = n.eye_depth[e];
        const auto from = std::chrono::steady_clock::now();
        const bool drawn = g_mp.view.draw_held(texture, w, h, eye, fov, n.room, g_mp.ready->body, n.lin, n.off, d, g_mask.fade);
        g_mp.cpu_held += std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
        if (drawn) {
            g_mp.held_n++;
            if (g_mask.in_hand()) mask_held_drawn(g_mp.tells, g_mp.last);
        }
    }
    if (n.worn && g_mp.view.draw_worn(texture, w, h, n.eye[e], fov, n.head, 1.0f - g_mask.cover, g_mask.seen)) g_mp.worn_n++, g_mp.drawn++;
}
void mask_draw_motion(int w, int h, int eye) {
    g_mp.view.draw_worn_motion(w, h, g_mask_now.eye[eye], g_drawn_fov[eye], 1.0f - g_mask.cover, 0.995f);
}
// After the scene's draws, before the eyes' own (OverlayFrame::mask): true when there is a mask to draw.
bool mask_draw_frame(const quest::FrameInfo& fi, const WorldFromRoom& w, const DepthSpace& depth, const unsigned eye_depth[2], bool play) {
    MaskPlay& m = g_mp;
    MaskDrawNow& n = g_mask_now;
    n.worn = n.held = false;
    if (!g_settings.immersive_mask || m.ready == nullptr) return false;
    const auto from = std::chrono::steady_clock::now();
    m.frames++;
    mask_physics_frame(fi, w);
    // (he has another suit on and its mask is not worked out yet: never the old one's form with the new one's picture on it)
    const bool eyes = !g_at_game_cam && g_first_person && mask_wearing() == m.suit;
    n.worn = g_settings.mask_view && g_mask.seen > 0.002f && g_mask.cover > 0.001f && eyes;  // (item 61: the view through it alone)
    n.held = play && eyes && m.mid_ok && !m.lost && m.r_ok && (g_mask.in_hand() || (g_mask.dropped() && g_mask.fade > 0.002f));
    m.shown = n.held;
    if (n.worn || n.held) {
        for (unsigned* t : {&m.look.tex.colour, &m.look.tex.alpha, &m.look.tex.bump, &m.look.tex.shine, &m.look.tex.sky, &m.look.tex.lens_colour, &m.look.tex.lens_alpha}) {
            if (*t != 0 && glIsTexture(*t) == GL_FALSE) *t = 0;  // (the game let it go: never bound again)
        }
        if (m.view.of_character() ? !m.view.pictures_there() : m.look.tex.colour == 0) {  // (never a white mask)
            n.worn = n.held = false;
            if (++m.unseen_n == 90) mask_wrong(2, "%s", "not drawn for 90 pictures: its picture is not on the graphics chip");
        } else {
            m.unseen_n = 0;
        }
    }
    if (n.worn || n.held) {
        // the sun and the world's up in the room, then in the head
        const float s = std::max(1e-3f, w.scale), *L = m.look.light.dir;
        static float sun[3] = {0.3f, 0.8f, -0.5f}, up[3] = {0, 1, 0};  // (kept over a frame the game drew nothing in)
        if (w.valid) {
            for (int k = 0; k < 3; k++) {
                sun[k] = (w.lin[k] * L[0] + w.lin[3 + k] * L[1] + w.lin[6 + k] * L[2]) / s;
                if (g_up_known) up[k] = w.lin[3 * g_up_axis + k] * g_up_sign / s;
            }
            if (!mask_detail::unit(sun)) sun[1] = 1;
        }
        n.room = m.look;
        std::copy(sun, sun + 3, n.room.sun);
        std::copy(up, up + 3, n.room.up);
        n.head = n.room;
        mask_quat(fi.head.orientation, n.head.room);
        const float* H = n.head.room;
        for (int k = 0; k < 3; k++) {
            n.head.sun[k] = H[k * 3] * sun[0] + H[k * 3 + 1] * sun[1] + H[k * 3 + 2] * sun[2];
            n.head.up[k] = H[k * 3] * up[0] + H[k * 3 + 1] * up[1] + H[k * 3 + 2] * up[2];
        }
        const Quat inv = quest::conjugate(fi.head.orientation);
        const Vec3 middle = (fi.eye[0].position + fi.eye[1].position) * 0.5f;
        // (the review, session 88: turned as the eye's picture is, whose field of view it is drawn with; it was the eye's own turn, so
        // the whole mask sat off by the camera's pitch, about 5 degrees)
        for (int e = 0; e < 2; e++) n.eye[e] = Pose{quest::rotate(inv, fi.eye[e].position - middle), inv * fi.eye[e].orientation * g_drawn_turn[e]};
        // the held one: its frame in the room
        for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) n.lin[k * 3 + i] = m.R[i * 3 + k];
        const float zero[3] = {0, 0, 0};
        const Vec3 at = mask_room(zero);
        n.off[0] = at.x, n.off[1] = at.y, n.off[2] = at.z;
        n.depth.on = depth.valid;
        n.depth.rows[0] = depth.p22, n.depth.rows[1] = depth.p23, n.depth.rows[2] = depth.p32, n.depth.rows[3] = depth.p33;
        n.depth.forward = depth.forward, n.depth.scale = depth.scale;
        n.depth.flip_x = depth.flip_x, n.depth.flip_y = depth.flip_y;
        n.eye_depth[0] = eye_depth[0], n.eye_depth[1] = eye_depth[1];
        // the light let in by the lenses: the left eye's picture, small and slow
        int x0 = 0, x1 = 0, hh = 0;
        const int sw = glx::target_width(glx::kLeft);
        x0 = g_drawn_dots[0][0], x1 = g_drawn_dots[0][1], hh = glx::target_height(glx::kLeft);
        if (x1 <= x0 || x1 > sw || x0 < 0) x0 = 0, x1 = sw;
        const unsigned fbo = glx::target_framebuffer(glx::kLeft);
        if (fbo != 0) m.view.see(fbo, x0, x1, hh, m.dt);
        if (m.view.failed()) n.worn = n.held = false;
    }
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    m.cpu += took;
    if (n.held) m.cpu_held += took, m.cpu_most = std::max(m.cpu_most, took);
    return n.worn || n.held;
}
// 1.0.1 (item 59, perf87): each eye's openings in the scene's picture, worked out again where the mask, the eyes' distance or
// the pictures' frame changed.
bool mask_openings(const quest::FrameInfo& fi, int points) {
    MaskPlay& m = g_mp;
    const Quat inv = quest::conjugate(fi.head.orientation);
    const Vec3 middle = (fi.eye[0].position + fi.eye[1].position) * 0.5f;
    Pose eye[2];
    std::vector<float> now{static_cast<float>(points)};
    for (int e = 0; e < 2; e++) {
        eye[e] = Pose{quest::rotate(inv, fi.eye[e].position - middle), inv * fi.eye[e].orientation};  // (as mask_draw_frame)
        now.insert(now.end(), {eye[e].position.x, eye[e].position.y, eye[e].position.z});
        for (const Vec3& d : {Vec3{0, 0, -1}, Vec3{0.6f, 0, -1}, Vec3{0, 0.6f, -1}}) {
            float x = 0, y = 0;
            if (!scene_place(e, quest::rotate(quest::conjugate(eye[e].orientation), d), x, y)) return false;
            now.push_back(x), now.push_back(y);
        }
    }
    if (m.open_of.lock() != m.ready) m.open_of = m.ready, m.open_for.clear(), m.kept.clear();
    const auto same = [&](const std::vector<float>& a) {
        bool is = now.size() == a.size();
        for (size_t i = 0; is && i < now.size(); i++) is = std::fabs(now[i] - a[i]) < 3e-4f;
        return is;
    };
    if (same(m.open_for)) return m.open[0].n > 0 && m.open[1].n > 0;
    m.open_for = now;
    for (const MaskPlay::Openings& k : m.kept) {
        if (!same(k.at)) continue;
        std::copy(k.open, k.open + 2, m.open);
        return m.open[0].n > 0 && m.open[1].n > 0;
    }
    for (int e = 0; e < 2; e++) {
        const auto place = [&](const Vec3& d, float& x, float& y) { return scene_place(e, d, x, y); };
        if (!mask_fov(m.ready->shape, m.ready->shell, e, eye[e], place, std::min(points, kMaskFovMost), m.open[e])) m.open[e].n = 0;
    }
    if (m.kept.size() >= 4) m.kept.erase(m.kept.begin());
    m.kept.push_back({now, {m.open[0], m.open[1]}});
    return m.open[0].n > 0 && m.open[1].n > 0;
}
// Before the game draws, after the frame's foveation is set (update_foveation). Only while the mask sat whole over both eyes in
// the frames before and still does: off, moving, faded or not drawn, the scene has its own foveation at once.
void mask_fov_frame(const quest::FrameInfo& fi, bool three_d, double now) {
    MaskPlay& m = g_mp;
    m.drawn_run = m.drawn - m.drawn_was >= 2 ? m.drawn_run + 1 : 0;
    m.drawn_was = m.drawn;
    const bool worn = three_d && g_settings.immersive_mask && g_settings.mask_view && m.ready != nullptr && m.drawn_run >= 3 && !g_selfie_now &&
                      g_mask.cover >= 1.0f && g_mask.seen >= 1.0f;
    // (Foveation Off: never any. The review, session 88: nor in a frame whose view is another width than the last one's, by which the
    // openings are placed)
    const bool wants = worn && g_settings.foveation > 0 && same_plan(g_lens_seen, g_planned_lens);
    if (wants && m.fov.points > 0 && mask_openings(fi, m.fov.points)) {
        float open[2][2][5] = {};
        int n[2] = {m.open[0].n, m.open[1].n};
        for (int e = 0; e < 2; e++) for (int i = 0; i < n[e]; i++) mask_fov_gain(m.open[e].e[i], open[e][i]);
        m.fov = glx::set_mask_foveation(open, n);
    } else {
        m.fov = glx::set_mask_foveation(nullptr, nullptr);
    }
    if (!g_settings.immersive_mask) return;
    const bool fewer = (m.fov.n[0] > 0 || m.fov.n[1] > 0) && m.fov.given > m.given_was;  // (a picture of the scene was really given them)
    m.given_was = m.fov.given;
    if (const double g = g_headset->last_gpu_ms(); g > 0 && three_d) {
        const int k = fewer ? 2 : m.drawn_run > 0 ? 1 : 0;
        m.gpu[k] += g, m.gpu_n[k]++;
    }
    if (m.fov_told < 0) m.fov_told = now;
    if (now - m.fov_told < 10) return;
    const long readings[3] = {m.gpu_n[0], m.gpu_n[1], m.gpu_n[2]};
    for (int k = 0; k < 3; k++) {
        if (m.gpu_n[k] >= 60) m.gpu_mean[k] = m.gpu[k] / static_cast<double>(m.gpu_n[k]);
        m.gpu[k] = 0, m.gpu_n[k] = 0;
    }
    LOGI("1.0.1 the mask's cost over 10 s: the graphics chip %.1f ms a frame worn with the scene drawn coarser under its cloth (%ld readings), %.1f "
         "worn with it whole (%ld), %.1f not worn (%ld; each the last one known, 0.0: none yet); under the cloth now: %s: %.0f%% and %.0f%% of the "
         "scene's dots asked for, left and right (the foveation's level alone: %.0f%% and %.0f%%), %ld eyes' pictures so, %d focal points a picture",
         m.gpu_mean[2], readings[2], m.gpu_mean[1], readings[1], m.gpu_mean[0], readings[0],
         fewer ? "COARSER" : !g_settings.mask_view ? "as ever (See through the mask is Off)" : !worn ? "as ever (the mask not over both eyes)" : g_settings.foveation <= 0 ? "as ever (Foveation is Off)"
         : m.fov.points <= 0 ? "as ever (no foveated pictures here)" : !wants ? "as ever (the view just changed its width)" : m.fov.n[0] + m.fov.n[1] > 0 ? "as ever (asked for, not given to a picture yet)"
         : "as ever (the level asks for less)",
         100 * m.fov.asks[0], 100 * m.fov.asks[1], 100 * m.fov.level_asks[0], 100 * m.fov.level_asks[1], m.fov.given - m.fov_given, m.fov.points);
    m.fov_given = m.fov.given;
    m.fov_told = now;
}
// A new GL context: its names are gone; the suit is read again from the game's draws.
void mask_reset() {
    glx::mask_tap(false);
    g_mp.view.reset();
    g_mp.job = g_mp.ready = nullptr;
    g_mp.suit = g_mp.asked = 0;
    g_mp.look.tex = glx::MaskTex{};
    g_mp.mid_ok = g_mp.r_ok = g_mp.frame_ok = g_mp.shown = false;
}
