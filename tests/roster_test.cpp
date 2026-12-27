// 1.0.1 (item 62) gl/roster.h: every character's file and picture as shipped read whole; damaged ones refused, never read past
// their end; which of his draws becomes the character; (item 82) the list of the characters: every row whole, bad rows left out and said
#include <array>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <set>
#include "gl/roster.h"
#include "vr/characters.h"
#if __has_include("vr/combat_colours.h")
#include "vr/combat_colours.h"
#endif
using namespace tvr::glx::roster;
static int checks = 0, failed = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static std::vector<std::uint8_t> file(const std::string& n) { std::vector<std::uint8_t> s; if (std::FILE* f = std::fopen(n.c_str(), "rb")) { std::uint8_t b[65536]; std::size_t g; while ((g = std::fread(b, 1, sizeof b, f)) > 0) s.insert(s.end(), b, b + g); std::fclose(f); } return s; }
static std::string text(const std::string& n) { const auto d = file(n); return {d.begin(), d.end()}; }
int main(int, char** a) {
    using namespace tvr::chars;
    const std::string dir = a[1], credits = text(a[2]); std::mt19937 r(7); std::uint32_t most = 0, far_ = 0, shade = 0; std::size_t memory = 0; int waiting = 0, drawn = 0;
    const Table t = read_table(text(dir + "/characters.txt")); for (const auto& f : t.faults) CHECK(false, "characters.txt: %s", f.c_str());
    CHECK(!t.rows.empty() && t.rows[0].key == kHimself && t.find("") == &t.rows[0] && t.rows[0].himself(), "Spider-Man is the first row");
    // the rows: blocks of a group together, a credit in credits.txt, files there (a row waiting for its files is said, not failed)
    std::set<std::string> groups, models; std::string group; std::map<std::string, std::array<std::uint32_t, 4>> kinds_of;
    for (const Character& c : t.rows) {
        if (c.group != group) { CHECK(groups.insert(c.group).second, "%s: its group %s stands in two places", c.key.c_str(), c.group.c_str()); group = c.group; }
        CHECK(c.name.size() <= 20 && c.tip.size() <= 220, "%s: a name or tip too long to read", c.key.c_str()); CHECK(c.credit.empty() || credits.find(c.credit) != std::string::npos, "%s: \"%s\" is not in credits.txt", c.key.c_str(), c.credit.c_str());
        CHECK(c.bare || c.body == "suit" || c.body == "gwen", "%s: a mask on this body?", c.key.c_str());
        if (c.himself()) continue;
        CHECK(models.insert(c.model).second, "%s: its model stands in two rows", c.key.c_str());
        const std::string n = dir + "/" + c.model + ".bin"; const auto d = file(n); if (d.empty()) { waiting++; std::printf("  waiting for its files, not shown until then: %s (%s)\n", c.name.c_str(), c.model.c_str()); continue; }
        Model m; drawn++; CHECK(read_model(d.data(), d.size(), m) && m.id == std::atoi(c.model.c_str() + 1), "%s: %s is damaged", c.key.c_str(), n.c_str());
        most = std::max(most, m.level_corners[kNear] / 3); far_ = std::max(far_, m.level_corners[kFar] / 3); shade = std::max(shade, m.level_corners[kShadow] / 3);
        CHECK(m.level_corners[kNear] <= 36300 * 3 && m.level_corners[kFar] <= 12300 * 3 && m.level_corners[kShadow] <= 5500 * 3 && m.points <= 36500, "%s: %u / %u / %u triangles", c.key.c_str(), m.level_corners[0] / 3, m.level_corners[1] / 3, m.level_corners[2] / 3);
        // item 84: what his head is made of: the triangles where they are said to be, on the head or not; a mask of his own is there to take, a bare head too
        { std::uint32_t kinds[kHeadKinds] = {}, body = 0, wrong = 0; for (const Part& p : m.parts) for (int l = 0; l < kLevels; l++) { std::uint32_t at = p.head_first(l, 0); CHECK(at >= p.first[l] && at % 3 == 0 && p.head_first(l, kHeadKinds) == p.first[l] + p.corners[l], "%s: a head past its part", c.key.c_str());
              for (std::uint32_t k = p.first[l]; k + 2 < p.first[l] + p.corners[l]; k += 3) { bool on = true; for (int e = 0; e < 3; e++) { std::uint16_t x; std::memcpy(&x, &d[m.corners_at + (k + e) * 2], 2); const std::uint8_t* v = &d[m.points_at + x * kPointBytes]; int w = 0; for (int b = 0; b < 4; b++) w += v[24 + b] == 0 || v[24 + b] == 25 ? v[28 + b] : 0; on = on && w > 127; } wrong += k >= at && !on; if (l == kNear) body += k < at; }
              for (int k = 0; k < kHeadKinds; k++) { CHECK(p.head_first(l, k) + p.head[l][k] == p.head_first(l, k + 1), "%s: the kinds do not join", c.key.c_str()); if (l == kNear) kinds[k] += p.head[l][k] / 3; } }
          CHECK(wrong == 0 && body > 400 && kinds[kCloth] >= 100, "%s: %u triangles not on his head among its %u of cloth", c.key.c_str(), wrong, kinds[kCloth]);
          if (c.mask == "own") { CHECK(kinds[kCloth] >= 150, "%s: a mask of %u triangles", c.key.c_str(), kinds[kCloth]); std::printf("  %-14s mask: %5u cloth %4u rim %4u lens %5u stays%s; under it: %s\n", c.key.c_str(), kinds[kCloth], kinds[kRim], kinds[kLens], kinds[kStays], kinds[kLens] ? "" : " (NO LENS PIECE: only in its picture)", c.under.c_str()); CHECK(kinds[kLens] == 0 || kinds[kLens] >= 50, "%s: a lens of %u triangles", c.key.c_str(), kinds[kLens]); }
          kinds_of[c.key] = {kinds[0], kinds[1], kinds[2], kinds[3]}; }
        std::size_t one = m.points * kPointBytes + m.corners * std::size_t{2}; std::set<std::string> had;
        for (const Part& p : m.parts) { char q[16]; std::snprintf(q, sizeof q, "/%c%02u.pic", p.pack, p.picture); const auto e = file(dir + q); Picture pic; CHECK(read_picture(e.data(), e.size(), pic) && pic.sizes[0].at == 16, "%s: picture %s", c.key.c_str(), q); if (e.empty() || !had.insert(q).second) continue; one += e.size();
            for (int k = 0; k < 6; k++) { std::vector<std::uint8_t> z(e.begin(), e.begin() + r() % e.size()); CHECK(!read_picture(z.data(), z.size(), pic), "picture %s cut", q); z = e; z[r() % 16] ^= std::uint8_t(1 + r() % 255); if (read_picture(z.data(), z.size(), pic)) for (const auto& s : pic.sizes) CHECK(s.at + s.bytes <= z.size(), "past the picture's end"); } }
        memory = std::max(memory, one); CHECK(one <= 6u << 20, "%s: %.1f MB (at most 6 on a Quest 2)", c.key.c_str(), one / 1048576.0);
        // cut short anywhere, a byte more, any byte changed: refused or still whole within its bounds, never past its end
        for (int k = 0; k < 40; k++) { const std::size_t cut = r() % d.size(); std::vector<std::uint8_t> e(d.begin(), d.begin() + cut); CHECK(!read_model(e.data(), e.size(), m), "%s cut at %zu", c.key.c_str(), cut); }
        auto e = d; e.push_back(0); CHECK(!read_model(e.data(), e.size(), m), "%s with a byte more", c.key.c_str());
        for (int k = 0; k < 30; k++) { e = d; e[k < 24 ? r() % 40 : r() % e.size()] ^= std::uint8_t(1 + r() % 255); if (read_model(e.data(), e.size(), m)) { for (const Part& p : m.parts) for (int l = 0; l < kLevels; l++) CHECK(p.first[l] + p.corners[l] <= m.corners, "past the list"); CHECK(m.corners_at + m.corners * std::size_t{2} <= e.size(), "past the end"); } }
    }
    // item 84: every masked row says whose face is under it, every bare one has no mask; the kinds as the models show them
    for (const Character& c : t.rows) { CHECK(c.mask == "own" || c.mask == "none" || t.find(c.mask) != nullptr, "%s: mask = %s", c.key.c_str(), c.mask.c_str()); CHECK(c.has_mask() == !c.under.empty(), "%s: a mask and no face under it, or a face under none", c.key.c_str()); CHECK(!c.bare || !c.has_mask(), "%s: a bare face with a mask", c.key.c_str()); if (!c.under.empty()) CHECK(t.find(c.under) && t.find(c.under)->bare, "%s: under = %s", c.key.c_str(), c.under.c_str()); }
    { const auto under = [&](const char* k) { const Character* c = t.find(k); return c ? c->under : std::string("nobody"); }; CHECK(under("") == "peter-parker" && under("miles") == "miles-unmasked" && under("miles-hoodie") == "miles-unmasked" && under("spider-gwen") == "gwen-stacy" && under("venom").empty(), "the faces under the masks");
      const auto has = [&](const char* k, int kind) { return kinds_of[k][static_cast<std::size_t>(kind)] > 0; }; for (const char* k : {"no-way-home", "black-gold", "symbiote", "miles-hoodie", "venom"}) CHECK(has(k, kLens), "%s has lens pieces", k); for (const char* k : {"no-way-home", "black-gold", "symbiote", "miles-hoodie", "spider-2099"}) CHECK(has(k, kRim), "%s has rims", k);
      for (const char* k : {"spider-gwen", "miles-hoodie", "gwen-stacy"}) CHECK(has(k, kStays), "%s: her hair or the hood stays", k); CHECK(!has("miles", kLens) && !has("spider-gwen", kLens), "these have none");
      const auto one = [](const std::string& w) { return read_table("[a]\nname = A\ngroup = G\nmodel = c01\nface = masked\n" + w + "\n[b]\nname = B\ngroup = G\nmodel = c02\nface = bare\n"); };
      { const Table b = one("under = b"); CHECK(b.faults.empty() && b.rows[0].mask == "own" && b.rows[0].under == "b" && b.rows[1].mask == "none" && !b.rows[1].has_mask(), "own and none by the face"); } { const Table b = one("mask = none"); CHECK(b.faults.empty() && !b.rows[0].has_mask(), "none said"); }
      for (const char* w : {"mask = c", "mask = b", "mask = a", "mask = mine", "under = c", "under = a", "under = nobody"}) { const Table b = one(w); CHECK(b.rows.size() == 2 && b.faults.size() == 1 && b.rows[0].mask == "own" && b.rows[0].under.empty(), "\"%s\": %zu faults", w, b.faults.size()); } }
    // who is drawn: Spider-Man as he is; own clothes; in suit; any suit on anyone; keys that are not in the list
    const auto who = [&](const char* c, const char* o) { const Character* x = look(t, c, o); return x ? x->key : std::string("nobody"); };
    CHECK(who("", "") == kHimself && who("spider-man", "") == kHimself && who("", kInSuit.data()) == kHimself, "his own suit"); bool odd = false; look(t, "nobody-1", "", &odd); CHECK(odd && who("nobody-1", "") == kHimself && who("41", "x") == kHimself, "a key not in the list: his own suit, said");
    look(t, "venom", "", &odd); CHECK(!odd, "a key in the list is not said"); CHECK(who("gwen-stacy", "") == "gwen-stacy" && who("gwen-stacy", "suit") == "spider-gwen" && who("peter-parker", "suit") == kHimself && who("venom", "suit") == "venom" && who("officer-taylor", "miles") == "miles" && who("officer-taylor", "bruiser") == "officer-taylor", "outfits");
    for (const Character& c : t.rows) { CHECK(who(c.key.c_str(), "") == c.key, "%s in his own clothes", c.key.c_str()); for (const Character& o : t.rows) CHECK(who(c.key.c_str(), o.key.c_str()) == (o.outfit ? o.key : c.key), "%s in %s", c.key.c_str(), o.key.c_str()); }
    { int suits = 0; for (const Character& c : t.rows) suits += c.outfit; CHECK(suits == 11, "11 suits for anybody, not %d", suits); const Character* v = t.find("venom"); CHECK(v && v->can("eat") && !v->can("shock") && v->bare && t.find("officer-cole")->weapon == "pistol" && t.find("goblin")->ride == "glider" && t.find("symbiote")->web == 0x202026, "what a row says"); }
    { const Character *f = t.find("the-flash"), *b = t.find("batman"); CHECK(f && f->model == "c96" && f->ability == "speed" && f->can("speed") && f->powers.size() == 1 && !f->webs && !f->grapples() && !f->has_mask(), "the Flash: super speed on the click, no webs, no power that shoots");
      CHECK(b && b->model == "c44" && !b->webs && b->line == "grapple" && b->ability.empty() && b->powers.empty() && !b->has_mask(), "Batman: no webs, his grapple gun"); }
    // item 83: the fight's colours: the words are the header's, every row's own line stands out from its rim, bad ones are said
#if __has_include("vr/combat_colours.h")
    { std::size_t n = 0; for (const auto& k : tvr::fight_colours::kNamed) { n++; CHECK(known(kFights, k.key), "combat_colours.h's %s is not a word of the table", k.key); } CHECK(n == std::size(kFights), "%zu words, %zu in combat_colours.h", std::size(kFights), n); }
#endif
    { const auto light = [](std::uint32_t c) { return 0.299 * (c >> 16 & 255) + 0.587 * (c >> 8 & 255) + 0.114 * (c & 255); }; int own = 0;
      for (const Character& c : t.rows) if (c.fight.empty()) { own++; for (int i = 0; i < 4; i += 2) CHECK(std::abs(light(c.fight_own[i]) - light(c.fight_own[i + 1])) > 55, "%s: a line like its rim", c.key.c_str()); }
      const auto fight = [&](const char* k) { const Character* c = t.find(k); return c ? c->fight : std::string("nobody"); };
      CHECK(own >= 8 && fight("venom") == "venom" && fight("miles") == "miles" && fight("spider-gwen") == "gwen" && fight("goblin") == "goblin" && fight("officer-cole") == "police" && fight("alex-reed") == "spider" && fight("") == "spider", "who fights in which colours");
      const auto one = [](const char* v) { return read_table(std::string("[a]\nname = A\ngroup = G\nmodel = c01\nfight = ") + v + "\n"); };
      const Table g = one("FF0000  00ff00 0000ff 123456"); CHECK(g.faults.empty() && g.rows[0].fight.empty() && g.rows[0].fight_own[0] == 0xff0000 && g.rows[0].fight_own[3] == 0x123456, "four colours of his own");
      for (const char* bad : {"", "pink", "ff0000", "ff0000 00ff00 0000ff", "ff0000 00ff00 0000ff 12345", "ff0000 00ff00 0000ff 123456 1", "ff0000 00ff00 0000fg 123456"}) { const Table b = one(bad); CHECK(b.rows.size() == 1 && b.faults.size() == 1 && b.rows[0].fight == "spider", "\"%s\" is said, and Spider-Man's stay", bad); } }
    // bad rows: left out and said, the others stay
    { const Table b = read_table("[a]\nname = A\ngroup = G\nmodel = c01\npowers = shock fly\n[a]\nname = B\ngroup = G\nmodel = c02\n[C d]\nname = C\ngroup = G\nmodel = c03\n[e]\nname = E\nmodel = c04\n[f]\nname = F\ngroup = G\nmodel = ../x\n[suit]\nname = S\ngroup = G\nmodel = c05\n[h]\r\nname = H\r\ngroup = G\r\nmodel = c06\r\nweb = 12345g\r\nbogus = 1\r\nsuit = zz\r\nwords");
      CHECK(b.rows.size() == 2 && b.rows[0].powers.size() == 1 && b.rows[1].key == "h" && b.rows[1].name == "H", "%zu rows of the bad list", b.rows.size()); CHECK(b.faults.size() == 11, "%zu faults said", b.faults.size()); CHECK(look(b, "a", "") == &b.rows[0] && look(b, "zz", "") == nullptr, "no Spider-Man in the list: nobody, never a crash");
      CHECK(read_table("").rows.empty(), "an empty list"); const std::string whole = text(dir + "/characters.txt"); for (int k = 0; k < 3000; k++) { std::string s = whole; for (int j = 0; j < 4; j++) s[r() % s.size()] = char(r()); if (k & 1) s.resize(r() % s.size()); const Table q = read_table(s); for (const Character& c : q.rows) CHECK((c.model.empty() || c.model.size() == 3) && !c.name.empty(), "a damaged list"); } }
    { Model m; Picture p; CHECK(!read_model(nullptr, 0, m) && !read_picture(nullptr, 9, p), "nothing at all"); std::uint32_t h[5] = {4, 4, 1, 8, 0}; CHECK(!read_picture(reinterpret_cast<std::uint8_t*>(h), 20, p), "a short block"); }
    { struct K { int b, o; bool operator==(const K& k) const { return b == k.b && o == k.o; } }; Pieces<K> s; const K body{1, 0}, lens{1, 10428}, web{2, 0}, other{7, 0}, small{8, 0};
      CHECK(s.piece(1, lens, 756) == Piece::kAsIs && s.piece(1, body, 10428) == Piece::kAsIs, "the first frame: his suit, whole");
      for (long f = 2; f < 6; f++) { CHECK(s.piece(f, lens, 756) == Piece::kLeftOut, "lenses before"); for (int pass = 0; pass < 5; pass++) CHECK(s.piece(f, body, 10428) == Piece::kCharacter, "his body in every pass (3 of the sun's, the outline's, the eyes')"); CHECK(s.piece(f, lens, 756) == Piece::kLeftOut, "lenses after"); }
      CHECK(s.piece(6, body, 10428) == Piece::kCharacter && s.piece(6, web, 300) == Piece::kAsIs, "a bit never seen: one frame"); CHECK(s.piece(7, web, 300) == Piece::kLeftOut && s.piece(7, body, 10428) == Piece::kCharacter, "then known");
      CHECK(s.piece(8, small, 9000) == Piece::kAsIs, "a new suit with a smaller body: one frame of it"); CHECK(s.piece(9, small, 9000) == Piece::kCharacter, "then the character"); CHECK(s.piece(10, other, 12000) == Piece::kAsIs && s.piece(11, other, 12000) == Piece::kCharacter, "a bigger one the same");
      CHECK(s.piece(13, other, 12000) == Piece::kCharacter, "not drawn for a frame"); CHECK(s.piece(400, other, 12000) == Piece::kAsIs && s.piece(401, other, 12000) == Piece::kCharacter, "gone for long: known again a frame later"); s.forget(); CHECK(s.piece(402, other, 12000) == Piece::kAsIs, "a new context"); }
    std::printf("roster_test: %d checks, %d failed; %d characters drawn, %d waiting for files; the heaviest %u / %u / %u triangles, %.1f MB\n", checks, failed, drawn, waiting, most, far_, shade, memory / 1048576.0); return failed != 0;
}
