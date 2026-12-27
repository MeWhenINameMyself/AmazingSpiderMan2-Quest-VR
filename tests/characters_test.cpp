// 1.0.1 (items 62, 82, 83) vr/characters.cpp whole, with the shipped files and a stand-in for the GL layer: the list at the start,
// a choice, a missing or damaged file, choices faster than the thread reads, the suits, the fight's colours, the shop
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <utility>
#include "vr/characters.cpp"
static int checks = 0, failed = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static std::mutex g_m; static std::string g_log; static int g_body = -9, g_extra = -9, g_hidden = -1, g_given = 0; static std::shared_ptr<const tvr::glx::CharacterFiles> g_files[2]; static tvr::glx::CharacterStatus g_status;
namespace tvr {
static double g_clock = 100;  // (the test sets the time)
double now_seconds() { return g_clock; }
void logf(int level, const char* f, ...) { char t[2000]; va_list a; va_start(a, f); std::vsnprintf(t, sizeof t, f, a); va_end(a); std::lock_guard<std::mutex> l(g_m); g_log += (level >= kWarn ? "W " : "I ") + std::string(t) + "\n"; }
namespace glx {
void set_character(int b, int e) { std::lock_guard<std::mutex> l(g_m); g_body = b, g_extra = e; for (int k = 0; k < 2; k++) if (g_files[k] && g_files[k]->id != (k ? e : b)) g_files[k].reset(); }
void give_character(std::shared_ptr<const CharacterFiles> f, bool x) { std::lock_guard<std::mutex> l(g_m); g_given++; if (f->id == (x ? g_extra : g_body)) g_files[x] = f; }
void set_character_menu(bool on, const float*) { g_hidden = on; }
static int g_face = -9, g_faces = 0; static std::shared_ptr<const CharacterFiles> g_face_files;  // (item 84: the face under the mask)
void set_character_face(int id) { std::lock_guard<std::mutex> l(g_m); g_face = id; g_face_files.reset(); }
void give_character_face(std::shared_ptr<const CharacterFiles> f) { std::lock_guard<std::mutex> l(g_m); g_faces++; if (f->id == g_face) g_face_files = f; }
CharacterStatus character_status() { return g_status; }
static own_view::Sum g_own;  // (what the own-view thread counted)
own_view::Sum take_own_view() { return std::exchange(g_own, own_view::Sum{}); }
}  // namespace glx
}  // namespace tvr
using namespace tvr::chars;
static std::string take_log() { std::lock_guard<std::mutex> l(g_m); std::string s; s.swap(g_log); return s; }
static bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }
static bool wait_for(const std::function<bool()>& f) { for (int i = 0; i < 1000; i++) { { std::lock_guard<std::mutex> l(g_m); if (f()) return true; } std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false; }
static bool body(int id) { return wait_for([=] { return g_files[0] && g_files[0]->id == id; }); }
static void all_read() { for (int i = 0; i < 2000 && tvr::chars::g_loading.load() != 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
int main(int, char** a) {
    const std::string dir = a[1]; std::map<std::string, std::vector<std::uint8_t>> files;
    for (int i = 2; ; i++) { if (a[i] == nullptr) break; std::vector<std::uint8_t> d; if (std::FILE* f = std::fopen((dir + "/" + a[i]).c_str(), "rb")) { std::uint8_t b[65536]; std::size_t n; while ((n = std::fread(b, 1, sizeof b, f)) > 0) d.insert(d.end(), b, b + n); std::fclose(f); } files[a[i]] = d; }
    unsigned c[4] = {1, 2, 3, 4}; CHECK(now() == nullptr && !fight_colours(c), "before the start"); choose("venom", ""); CHECK(g_body == -9, "a choice before the list is read does nothing");
    files["c12.bin"].resize(5000); files["c13.bin"].clear();  // (one damaged, one named but not to be read)
    Source s; for (const auto& [n, d] : files) if (n != "c40.bin" && n != "x40.bin") s.names.push_back(n); std::atomic<int> reads{0}, slow{0};  // (the Goblin as if his files were not there)
    s.read = [&](const std::string& n) { reads++; if (slow) std::this_thread::sleep_for(std::chrono::milliseconds(slow)); const auto it = files.find(n); return it == files.end() ? std::vector<std::uint8_t>() : it->second; };
    start(s); std::string log = take_log(); CHECK(reads == 1, "the start reads the list alone, not %d files", reads.load()); const std::size_t listed = read_table(std::string(files["characters.txt"].begin(), files["characters.txt"].end())).rows.size(); CHECK(listed >= 44 && table().rows.size() == listed - 1 && table().find("goblin") == nullptr && has(log, "not shown, their files are not there: Green Goblin") && !has(log, "W "), "%zu rows of %zu, the Goblin waiting: %s", table().rows.size(), listed, log.c_str());
    CHECK(now() == table().find("") && drawn()->himself(), "Spider-Man first"); choose("", ""); CHECK(g_body == -1 && g_extra == -1 && !fight_colours(c), "his own suit: nothing drawn for him, his suit's colours");
    take_log(); choose("venom", ""); CHECK(body(31), "Venom's files come"); CHECK(now()->key == "venom" && drawn() == now() && now()->can("eat"), "he plays Venom"); { std::lock_guard<std::mutex> l(g_m); CHECK(g_files[0]->mask_part == -1 && g_files[0]->shine == 130 && !g_files[0]->pictures.empty(), "a bare face, wet"); }
    log = take_log(); CHECK(has(log, "1.0.1 character: Venom") && !has(log, "W "), "said: %s", log.c_str());
    const int given = g_given; choose("venom", ""); CHECK(take_log().empty(), "another option changed: nothing said"); CHECK(!fight_colours(c) || c[1] == 0x08080a, "his colours come from combat_colours.h");
    // outfits: who he plays stays, what is drawn is the suit's
    choose("gwen-stacy", ""); CHECK(body(1) && now()->key == "gwen-stacy" && drawn() == now(), "Gwen in her own clothes"); choose("gwen-stacy", "suit"); CHECK(body(30) && now()->key == "gwen-stacy" && drawn()->key == "spider-gwen", "in suit"); { std::lock_guard<std::mutex> l(g_m); CHECK(g_files[0]->mask_part >= 0 && g_files[0]->shine == 60, "a mask to take off"); }
    choose("officer-cole", "miles"); CHECK(body(38) && now()->weapon == "pistol" && now()->powers.empty(), "an officer in Miles's suit is still the officer"); choose("peter-parker", "suit"); CHECK(g_body == -1 && drawn()->himself() && now()->key == "peter-parker", "Peter in suit: the game's own model"); { std::lock_guard<std::mutex> l(g_m); CHECK(!g_files[0], "the last one's files are let go"); }
    choose("officer-cole", "spider-gwen"); CHECK(body(30), "Spider-Gwen's suit"); const int g2 = g_given; choose("officer-lane", "spider-gwen"); std::this_thread::sleep_for(std::chrono::milliseconds(60)); CHECK(g_given == g2 && now()->key == "officer-lane", "the same model stays, not read again");
    // four colours of his own
    choose("street-boxer", ""); CHECK(body(24) && fight_colours(c) && c[0] == 0xff3b30 && c[1] == 0xffffff && c[2] == 0x2f6bff && c[3] == 0xffffff, "the boxer's colours %06x %06x %06x %06x", c[0], c[1], c[2], c[3]);
    // keys that are not in the list, damaged and missing files: his own suit, said, never a crash
    take_log(); choose("doctor-doom", ""); log = take_log(); CHECK(g_body == -1 && now()->himself() && has(log, "W ") && has(log, "\"doctor-doom\"") && has(log, "not in this version's list"), "an unknown key: %s", log.c_str());
    choose("goblin", ""); log = take_log(); CHECK(g_body == -1 && has(log, "\"goblin\""), "a row that waits for its files: %s", log.c_str()); choose("peter-parker", "cape"); CHECK(body(0) && has(take_log(), "\"cape\""), "an unknown outfit: his own clothes");
    choose("dr-morgan-ellis", ""); CHECK(wait_for([] { return has(g_log, "c12.bin is damaged: his own suit stays"); }), "a damaged file is said"); choose("dr-drew-blake", ""); CHECK(wait_for([] { return has(g_log, "c13.bin is not there: his own suit stays"); }), "an empty file is said"); { std::lock_guard<std::mutex> l(g_m); CHECK(!g_files[0], "nothing of them is given"); }
    // faster than the thread reads: only the last one is given
    take_log(); slow = 3; const int before = g_given; for (const Character& r : table().rows) if (r.key != "dr-morgan-ellis" && r.key != "dr-drew-blake") choose(r.key, ""); choose("spider-2099", ""); CHECK(body(37), "the last of the choices"); std::this_thread::sleep_for(std::chrono::milliseconds(300)); { std::lock_guard<std::mutex> l(g_m); CHECK(g_given - before <= 3 && g_files[0]->id == 37, "%d models read for one", g_given - before); } slow = 0;
    // his own object: with a stand-in Goblin's files (Peter's under his number), a second list: given with him, gone with its file
    { auto g = files; if (files.count("c40.bin") == 0) g["c40.bin"] = files["c00.bin"], g["x40.bin"] = files["c00.bin"], g["c40.bin"][4] = g["x40.bin"][4] = 40; const auto again = [&](bool glider) { all_read(), g_table = Table{}; Source w; for (const auto& [n, d] : g) if (glider || n != "x40.bin") w.names.push_back(n); w.read = [&g](const std::string& n) { const auto it = g.find(n); return it == g.end() ? std::vector<std::uint8_t>() : it->second; }; start(w); choose("goblin", ""); };
      again(true); CHECK(table().rows.size() == listed && body(40) && wait_for([] { return g_files[1] && g_files[1]->id == 40; }) && now()->ride == "glider" && g_extra == 40, "the Goblin and his glider"); std::this_thread::sleep_for(std::chrono::milliseconds(50)); choose("venom", ""); CHECK(body(31) && !g_files[1] && g_extra == -1, "the glider goes with him");
      std::this_thread::sleep_for(std::chrono::milliseconds(50)); take_log(); again(false); CHECK(body(40) && g_extra == -1 && now()->ride.empty() && has(take_log(), "x40.bin is not there: without his own object"), "no glider file: on foot, and said"); std::this_thread::sleep_for(std::chrono::milliseconds(50));
      all_read(), g_table = Table{}, g_turn = 0; take_log(); Source none; none.read = [](const std::string&) { return std::vector<std::uint8_t>(); }; start(none); CHECK(table().rows.size() == 1 && now()->himself() && has(take_log(), "Spider-Man alone"), "no list: the game as it is"); choose("venom", "miles"); CHECK(g_body == -1 && now()->himself(), "and any key is he"); all_read(), g_table = Table{}, g_turn = 0; start(s); choose("spider-2099", ""); CHECK(body(37), "the shipped list again"); }
    // item 84: a character's body never wears the mask of the suit before; by the model that is drawn, not by the option; whose face is under it
    { const auto shown = [&](int id) { g_status.shown = id; return mask_there(); }; CHECK(shown(-1), "he himself: his mask"); take_log(); CHECK(!shown(31) && has(take_log(), "nothing to pull off"), "Venom: none, and said"); CHECK(!shown(0) && take_log().empty(), "Peter Parker: none, said once"); choose("venom", ""); CHECK(shown(-1) && has(take_log(), "his own again"), "his files not there yet: his suit is drawn, with its mask");
      for (const Character& r : table().rows) if (!r.himself()) { shown(-1); const int id = std::atoi(r.model.c_str() + 1); CHECK(shown(id) == r.has_mask(), "%s: a mask", r.key.c_str()); } shown(-1);
      const auto under = [&](const char* who, const char* in) { choose(who, in); const Character* f = face_under(); return f ? f->key : std::string("nobody"); };
      CHECK(under("", "") == "peter-parker" && under("miles", "") == "miles-unmasked" && under("gwen-stacy", "suit") == "gwen-stacy" && under("officer-cole", "miles") == "officer-cole" && under("spider-gwen", "miles") == "miles-unmasked" && under("venom", "") == "nobody" && under("six-arms", "") == "nobody", "the faces under the masks"); choose("spider-2099", ""); CHECK(body(37), "and back"); }
    // ... that face made for the suit he wears, only while it is wanted, and said; whoever has none under it, or whose file is gone: none, never a crash
    { using tvr::glx::g_face; using tvr::glx::g_faces; using tvr::glx::g_face_files; const auto model = [](const char* key) { return std::atoi(table().find(key)->model.c_str() + 1); };
      const auto made = [&](const char* who, const char* in, int suit, const char* face) { choose(who, in); all_read(); take_log(); want_face(true); all_read(); const std::string said = take_log(); std::lock_guard<std::mutex> l(g_m);
          CHECK(g_face == tvr::glx::roster::face_id(suit, model(face)) && g_face_files && !g_face_files->model.parts.empty() && has(said, "1.0.1 mask: under it ") && !has(said, "W "), "%s in %s: a face of his: %s", who, in, said.c_str()); };
      for (const Character& r : table().rows) if (!r.himself() && r.mask == "own" && !r.under.empty()) made(r.key.c_str(), "", std::atoi(r.model.c_str() + 1), r.under.c_str());
      made("officer-cole", "miles", model("miles"), "officer-cole"); const int n = g_faces; want_face(true); all_read(); CHECK(g_faces == n, "asked again: not made again");
      want_face(false); CHECK(g_face == -1 && !g_face_files, "not wanted: let go"); want_face(true); all_read(); CHECK(g_faces == n + 1 && g_face_files, "wanted again: made"); choose("venom", ""); all_read(); want_face(true); all_read(); CHECK(g_face == -1 && !g_face_files, "Venom: nobody under it");
      const std::string gone = table().find("miles")->under.empty() ? "" : table().find(table().find("miles")->under)->model + ".bin"; auto kept = files[gone]; files[gone].clear(); choose("miles", ""); all_read(); take_log(); want_face(true); all_read(); const std::string said = take_log();
      CHECK(!g_face_files && has(said, "W ") && has(said, "face could not be made"), "its file is gone: said: %s", said.c_str()); files[gone] = kept; want_face(false); choose("spider-2099", ""); CHECK(body(37), "and back"); }
    // the shop, and the 10 s line
    take_log(); frame(1, true, nullptr); CHECK(g_hidden == 1, "a menu of the game's"); frame(2, false, nullptr); CHECK(g_hidden == 0, "and it is closed"); g_status.shown = 37, g_status.bodies = 1440, g_status.far = 40, g_status.bodies_sun = 720, g_status.draws = 9000, g_status.triangles = 1440L * 20000, g_status.triangles_sun = 720L * 3600; take_log(); frame(12, false, nullptr); log = take_log(); CHECK(has(log, "model 37 drawn 1440 times (40 the lighter one) and 720 in the sun's map") && has(log, "20000 triangles, 3600"), "the 10 s line: %s", log.c_str()); frame(15, false, nullptr); CHECK(take_log().empty(), "once in 10 s"); frame(23, false, nullptr); CHECK(has(take_log(), "his body not drawn"), "said when he is not drawn");
    // rule 88: a change from beginning to end with its times, what it cost, and why he was left the game's own
    { g_status = {}; choose("", ""); g_status.shown = -1; frame(100, false, nullptr); take_log(); tvr::g_clock = 200; choose("spider-2099", ""); CHECK(body(37), "read"); take_log(); tvr::g_clock = 200.5; frame(101, false, nullptr); CHECK(!has(take_log(), "on his body"), "not before it is there");
      g_status.shown = 37, g_status.pieces = 9, g_status.longest_ms = 4.5; frame(101.1, false, nullptr); CHECK(!has(take_log(), "on his body"), "nor before he is drawn"); tvr::g_clock = 200.75; g_status.bodies = 1, g_status.triangles = 20000, g_status.draw_seconds = .002, g_status.switches = 3, g_status.eye_cm = 412, g_status.unknown_piece = 5, g_status.vertex_array = 2; frame(101.2, false, nullptr); log = take_log(); CHECK(has(log, "model 37 on his body 750 ms after the choice") && has(log, "whole on the graphics chip after 500, 9 pieces, the longest 4.5 ms"), "the change to its end: %s", log.c_str());
      frame(101.3, false, nullptr); CHECK(!has(take_log(), "after the choice"), "said once"); frame(112, false, nullptr); log = take_log(); CHECK(has(log, "of the processor a frame") && has(log, "3 changes between the near and the far model, the camera now 4.1 m") && has(log, "5 draws not known as his, 2 with a vertex array"), "its cost and reasons: %s", log.c_str());
      tvr::g_clock = 300; choose("venom", ""); CHECK(body(31), "read"); g_status.shown = 31; frame(113, false, nullptr); take_log(); tvr::g_clock = 311; frame(114, false, nullptr); log = take_log(); CHECK(has(log, "chosen 11 s ago and not on his body: whole, but the game has drawn no body of his since"), "what it waits for: %s", log.c_str()); frame(115, false, nullptr); CHECK(!has(take_log(), "not on his body"), "said once"); }
    // whose eyes he was drawn for
    g_status.bodies += 60, g_status.own_eyes += 45, g_status.lens += 3; frame(122.5, false, nullptr); log = take_log(); CHECK(has(log, "45 in his own eyes, 15 from outside (third person, a cutscene), 3 while the selfie's picture was made"), "whose eyes: %s", log.c_str());
    // what got into his own view, and how the cloth sits on his joints
    { namespace ov = tvr::glx::own_view; ov::Answer one; one.body[0] = one.body[1] = 4608, one.wrist_cm[0] = .4f, one.wrist_cm[1] = 1.2f, one.shoulder_cm[0] = 2, one.shoulder_cm[1] = -1; tvr::glx::g_own = {}; tvr::glx::g_own.add(one), tvr::glx::g_own.add(one); g_status.bodies += 100; frame(133, false, nullptr); log = take_log();
      CHECK(has(log, "in his own eyes over 10 s, looked at 2 times: nothing of his head or neck; his body fills 50% of an eye") && has(log, "wrists left 0.4 / 0.4 right 1.2 / 1.2, shoulders left 2.0 / 2.0 right -1.0 / 0.0"), "the own view: %s", log.c_str());
      one.head[0] = 922, one.head[1] = 92, one.down_deg = 31, one.nearest_cm = 9; tvr::glx::g_own.add(one); g_status.bodies += 100; frame(144, false, nullptr); log = take_log(); CHECK(has(log, "his head or neck in 1 of them, at the worst 10.0% of the left eye and 1.0% of the right, looking 31 deg off straight down himself, the nearest 9 cm away"), "his chin in it: %s", log.c_str());
      g_status.bodies += 100; frame(155, false, nullptr); CHECK(!has(take_log(), "in his own eyes over 10 s"), "third person: no such line"); }
    all_read();  // (a thread that still reads must not outlive what it reads)
    std::printf("characters_test: %d checks, %d failed (%d given in all, %d before)\n", checks, failed, g_given, given); return failed != 0;
}
