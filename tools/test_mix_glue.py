# vr/mix_play.inl as it is (item 89b) in the people's stand-in game (tests/mix_glue_test.cpp), the calls' places in the frame, and
# mutations. Usage: python -I tools/test_mix_glue.py [quick | parts and their names | the mutations to run by name]
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

VR = ROOT / "src/native/vr"
rd = lambda p: p.read_text(encoding="utf-8")
TASM, PROPS, MIX, RULES, CLAIMS, FIGHT = (rd(VR / n) for n in ("tasm2vr.cpp", "props.cpp", "mix_play.inl", "powers_mix.h", "claims.h", "glider_fight.inl"))


def cut(a, b="\n}\n", text=TASM):
    i = text.index(a)
    return text[i:text.index(b, i) + len(b)]


CUT = "\n".join([cut("struct WorldMap {", "\n};\n"), cut("void map_dir("), cut("struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut("bool arm_world("), cut("bool arm_world_way("),
                 cut("void rotation_of("), cut("Pose relative_to_anchor("), cut("Mat4 leveling("), cut("Mat4 eye_from_base("), cut("Mat4 eye_correction("),
                 cut("void camera_position("), cut("WorldFromRoom overlay_world() {"), cut("Vec3 room_of("), cut("void world_of(")])
PUT = "static " + cut("void put(", text=PROPS)
j = PROPS.index("void prop_place(")
PUT += PROPS[j:PROPS.index("\n\n", j) + 1]
BODY = rd(VR / "mix_body.inl")
people, powers = rd(ROOT / "tests/people_glue_test.cpp"), rd(ROOT / "tests/powers_glue_test.cpp")
for a in ("int main() {\n    g.open();\n    g_host.cpu_call = &cpu_call;\n    pg::g_more = &more;\n    third_person();",):
    assert people.count(a) == 1
    people = people.replace(a, "int people_glue_main() {\n    third_person();")
ROPE = "struct { struct { bool live() const { return false; } } rope; } g_phys[2];"
assert people.count(ROPE) == 1
people = people.replace(ROPE, "struct { struct { bool on = false; bool live() const { return on; } } rope; } g_phys[2];")
assert powers.count("\nint main() {\n") == 1
powers = powers.replace("\nint main() {\n", "\nint powers_glue_main() {\n")
BASE = {"vr/people_hold.cpp": rd(VR / "people_hold.cpp"), "vr/enemy_hurt.cpp": rd(VR / "enemy_hurt.cpp"), "glue_cut.h": CUT, "props_cut.h": PUT, "people_glue_test_inl.h": people, "powers_glue_test_inl.h": powers,
        "glider_cut.h": cut("Vec3 glider_up() {", text=FIGHT) + cut("int glider_around(", text=FIGHT)}
PARTS = [["first80L", "third125L"], ["first100L", "third80R"], ["first125L", "third100R"], ["first80R", "third125R"], ["first100R", "third80L"], ["first125R", "third100L"], ["whose"], ["middle"], ["own", "off"], ["balance"], ["clap", "stretch"], ["flight", "shield", "vrmenu"]]


def build(tag, mix, rules, claims, body):
    src = dict(BASE, **{"vr/mix_play_inl.h": mix, "vr/mix_body_inl.h": body, "vr/powers_mix.h": rules, "vr/claims.h": claims})
    return build_game(ROOT, "mix_glue_test", src, "mix_glue_" + tag, ["-I", str(ROOT / "tests"), "-DTVR_PEOPLE_INL=\"vr/people_play.inl\"", "-DTVR_POWERS_INL=\"vr/powers_play.inl\"", "-DTVR_MIX_INL=\"vr/mix_play_inl.h\"", "-DTVR_BODY_INL=\"vr/mix_body_inl.h\""])


def play(exe, part):
    r = subprocess.run([str(exe)] + part, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=170)
    return r.returncode, r.stdout


bad = False
only = sys.argv[1:]
if only[:1] == ["draws"]:  # (for tools/test_mix_pics.py: what is given to the drawer, written down)
    exe, why = build("draws", MIX, RULES, CLAIMS, BODY)
    if exe is None: raise SystemExit("DOES NOT BUILD\n" + why)
    raise SystemExit(subprocess.run([str(exe), "draws", only[1]], stdin=subprocess.DEVNULL, timeout=170).returncode)
if only[:1] == ["parts"]: PARTS, only = [[p] for p in only[1:]], ["quick"]
exe, why = build("now", MIX, RULES, CLAIMS, BODY)
if exe is None:
    print("test_mix_glue: DOES NOT BUILD\n" + why)
    raise SystemExit(1)
with ThreadPoolExecutor(2) as pool:
    for part, (code, said) in zip(PARTS, pool.map(lambda p: play(exe, p), PARTS)):
        print("--- %s\n%s" % (" ".join(part), said.strip()[-3500:]))
        bad |= code != 0
for a, b in (("powers_frame(env, in, fi, cam, now, dt)", "        mix_frame(env, in, fi, now, dt);"), ("        mix_frame(env, in, fi, now, dt);", "        mev = gamepad(env, *fg, in);"), ("            powers_draw(props_at,", "            mix_draw(props_at,"),
             ("            mix_draw(props_at,", "const bool props_drawn = ")):
    if TASM.count(a) != 1 or TASM.count(b) != 1 or TASM.index(a) > TASM.index(b):
        print("FAIL tasm2vr.cpp: %s before %s" % (a.strip(), b.strip())); bad = True
# every sound it asks for is one that is made (SfxSynth.java)
made = set(re.findall(r'"([a-z_]+)"', (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/SfxSynth.java").read_text(encoding="utf-8").split("NAMES = {")[1].split("};")[0]))
asked = {n for f in (MIX, BODY) for line in f.split("\n") if "powers_sound" in line or "kPiece" in line for n in re.findall(r'"([a-z_]+)(?:#\\d)?"', re.sub(r'TVR_LOG.*', "", line))}
if not {"beam", "arc", "clap", "ki_go", "disc_hit"} <= asked or asked - made:
    print("FAIL sounds nobody makes: %s" % sorted(asked - made)); bad = True
if only == ["quick"]: raise SystemExit(bad)
MUT = [  # name, the part that must see it, as it is, broken
    ("star_none", "own", 'who->key == "captain-america"', 'who->key == "nobody"'), ("star_all", "own", "star_shield() ? kStarShield : kPlainShield", "kStarShield"),
    ("star_arm", "shield", "star_shield() ? 4 : 1", "1"),
    ("mute_stream", "own", "    if (b.from < 0) return;\n", "    if (b.from < 1e9) return;\n"), ("mute_pull", "own", "        if (pull && !s.begins) {", "        if (pull && !s.begins && now < 0) {"),
    ("aim", "first100R", "way{p.aim_w[h][0], p.aim_w[h][1], p.aim_w[h][2]};", "way{p.aim_w[h][0] + 0.2f, p.aim_w[h][1], p.aim_w[h][2]};"),
    ("palm", "first100R", "const Vec3 start = from + way * 0.10f", "const Vec3 start = from + way * 0.80f"),
    ("size", "first80L", "const Vec3 from = Vec3{p.palm_w[h][0], p.palm_w[h][1], p.palm_w[h][2]} * (1 / per)", "const Vec3 from = Vec3{p.palm_w[h][0], p.palm_w[h][1], p.palm_w[h][2]} * 0.01f"),
    ("wall", "first100R", "const int wall = disc && f.back ? 0 : swing_drive_world_ray(a, c, hit);", "const int wall = disc && f.back ? 0 : 0;"),
    ("wall_stream", "first100R", "swing_drive_world_ray(p.palm_w[h], c, w) == 1 && quest::length(Vec3{w[0]", "swing_drive_world_ray(p.palm_w[h], c, w) == 7 && quest::length(Vec3{w[0]"),
    # (a passer-by in a burst or a cone: enemy_hurt.cpp refuses him too, tests/enemy_hurt_test.cpp: no mutation of these two shows)
    ("civ_bolt", "first100R", "        if (who[i].civilian) continue;\n        bool had = false;", "        bool had = false;"),
    ("cone", "first100R", "(a == kFire ? kFireWide : kIceWide) + std::atan", "3.2f + std::atan"),
    ("reach", "first100R", "const int n = glider_around(from, r.reach, near, 24, per);", "const int n = glider_around(from, 0.5f, near, 24, per);"),
    ("whose", "whose", "his = g_claims.mine(claims::kTrigPower, h),", "his = true,"),

    ("claim_fist", "whose", "(f.fist || (open && !f.bomb)), kTrigPower);", "true, kTrigPower);"),
    ("claim_glider", "whose", "s.add_if(f.riding && f.fist, kTrigGliderGun);", "s.add_if(f.riding && f.fist && !f.power, kTrigGliderGun);"),
    ("opens", "whose", "return g_mix.hand[h].since >= 0 || o.streams || o.in_hand ? 1.0f : 0.0f;", "return 0.0f;"),
    ("late", "whose", "const bool fresh = pull && !m_down;", "const bool fresh = pull;"),
    ("menu", "middle", "if (may) mix_fly(env, per, up, now, dt);", "mix_fly(env, per, up, now, dt);"),
    ("load", "middle", 'if (const std::uint32_t player = player_object(); player != g.player) mix_clear("a load", now), g.player = player;', "if (const std::uint32_t player = player_object(); player != g.player) g.player = player;"),
    ("other", "middle", 'if (std::string whose = on ? who->name : ""; whose != g.whose) mix_clear(', 'if (std::string whose = on ? "x" : ""; whose != g.whose) mix_clear('),
    ("scene", "middle", 'else if (now - g.scene_since > 0.25) mix_clear("a scene", now);', ""),
    ("off_now", "middle", "const bool on = g_settings.powers && who != nullptr;", "const bool on = who != nullptr;"),
    ("hops", "own", "hops++, worth *= kArcLess;", "hops++;"),
    ("disc_two", "own", "for (const Flier& f : g.flier) away = away || (f.is == kDisc && f.hand == h);", ""),
    ("disc_again", "own", "for (int k = 0; k < f.met_n && k < powers::kDiscMost; k++) had = had || f.met[k] == near[i].id;", ""),
    ("ball", "own", "f = launched(a, h, s.charge, start,", "f = launched(a, h, 0.3f, start,"),
    ("pair", "own", "i < (a == kRockets ? 2 : 1)", "i < 1"),
    ("burn", "own", "g.weather.light(near[i].id, now);", "g.weather.light(0, now);"),
    ("frozen", "own", "mix_hurt(a, near[i].id, enemy_hurt::kFrozen, 0.8f), g.frozen++", "g.frozen++"),
    ("heal", "own", 'who->can("healing") && player_health', "player_health"),
    # ---- his body's (vr/mix_body.inl)
    ("clap_rest", "clap", "if (!m.clap_rest.ready(now)) {", "if (false) {"),
    ("clap_round", "clap", "if (worth <= 0 || (far > 0.8f && along < std::cos(kClapWide) * l)) continue;", "if (worth <= 0 || along < -1e9f) continue;"),
    ("clap_wall", "clap", "far > 1.0f && swing_drive_world_ray(m.clap_from, at, hit) == 1", "false"),
    ("clap_civil", "clap", "        if (who[i].civilian) {\n            spared++;\n            continue;\n        }\n        if (far > 1.0f", "        if (far > 1.0f"),
    # (a clap in a menu, a scene: claims.h refuses it there too: no mutation of the first of the two shows)
    ("clap_size", "clap", "const float far = l / per, worth = clap_punches(far);", "const float far = l / 100, worth = clap_punches(far) * (per == 100 ? 1 : 0);"),
    ("fly_ground", "flight", "if (!b.air || b.sign || b.wall < kWallNear", "if (b.sign || b.wall < kWallNear"),
    ("fly_sign", "flight", "if (!b.air || b.sign || b.wall", "if (!b.air || b.wall"),
    ("fly_stick", "flight", "if (steers) (left ? o.right_x : o.left_x) = 0, (left ? o.right_y : o.left_y) = 0;", ""),
    ("fly_jump", "flight", "if (m.eat_a) (left ? o.x : o.a) = false;", ""),
    ("fly_wall", "flight", 'else if (g_climb_has || in.on_wall || in.climbing) why = "a wall has him";', ""),
    ("fly_web", "flight", 'else if (g_phys[0].rope.live() || g_phys[1].rope.live()) why = "a web bears him";', ""),
    ("fly_menu", "flight", "else if (in.menus || g_opts_shown) why = nullptr;", 'else if (in.menus || g_opts_shown) why = "x";'),
    ("fly_menu_on", "flight", "const bool steers = g_flies && may;", "const bool steers = g_flies;"),
    ("fly_lies", "flight", "lies = flight::lies(", "if (false) lies = flight::lies("),
    ("fly_power", "flight", 'if (!g_settings.powers || who == nullptr || !who->can("flight")) why = "the power is not his any more";', "if (who == nullptr) why = nullptr;"),
    ("fly_scene", "flight", 'else if (scene && now - m.scene_at > 0.25) why = "the game has him";', ""),
    ("arm_near", "stretch", "if (id != 0 && far <= kStretchNear) continue;", ""),
    ("arm_far", "stretch", "if (id == 0 || far > kStretchFar) {", "if (id == 0) {"),
    ("arm_early", "stretch", "if (a.struck || now - a.at < kStretchOut) continue;", "if (a.struck) continue;"),
    ("arm_again", "stretch", "|| now < m.arm_rest[h]) continue;", ") continue;"),
    ("arm_whose", "stretch", '|| !p.may || !who->can("stretch")) return;', "|| !p.may) return;"),
    ("shield_across", "shield", "const float in = h == 0 ? across : -across;", "const float in = 1 + 0 * (h == 0 ? across : -across);"),
    ("shield_side", "shield", "const float in = h == 0 ? across : -across;", "const float in = h == 0 ? across : across;"),
    ("shield_spent", "shield", "if (m.shield_left < 1 && !g_no_rest) m.spent = true,", "if (m.shield_left < 1 && !g_no_rest)"),
    ("shield_back", "shield", "if (m.spent && m.shield_left >= 2) m.spent = false;", ""),
    ("shield_whose", "shield", 'mix_shield(env, fi, may && can("shield"), now, dt);', "mix_shield(env, fi, may, now, dt);"),
    ("shield_faces", "shield", "arm_world_way(p.space, ahead * (1.0f / std::max(0.1f, quest::length(ahead))), faces)", "arm_world_way(p.space, ahead * (-1.0f / std::max(0.1f, quest::length(ahead))), faces)"),
    ("menu_told", "vrmenu", 'mix_stream_told(h, "a menu", g.ran_at)', 'mix_stream_told(h, "a menu", now)'), ("menu_drop", "vrmenu", "g.hand[h].drop(), g.pulled[h] = true;", "g.pulled[h] = true;"),
    ("menu_held", "vrmenu", "void drop() { since = -1, m_down = true; }", "void drop() { since = -1, m_down = false; }"), ("menu_a", "vrmenu", "if (in.scene_changed) m.a_was = true;", ""),
    ("menu_shield", "vrmenu", "|| m.shield[0].up || m.shield[1].up) mix_shield(", ") mix_shield("),
    ("weak_beam", "balance", "kStream, 0.20, 0.72f, 35,", "kStream, 0.20, 0.45f, 35,"), ("weak_bolt", "balance", "kBolt, 0.42, 1.5f, 40,", "kBolt, 0.42, 0.9f, 40,"),
    ("strong_ball", "balance", "kCharge, 0.35, 1.4f, 60,", "kCharge, 0.35, 6.0f, 60,"), ("fire_all", "balance", "i == best ? kFireOnOne : r.punches", "3.0f"), ("fire_none", "balance", "i == best ? kFireOnOne : r.punches", "r.punches"),
]
TEXTS = (MIX, RULES, CLAIMS, BODY)
odd = [(m[0], sum(t.count(m[2]) for t in TEXTS)) for m in MUT if sum(t.count(m[2]) for t in TEXTS) != 1]
assert not odd, odd
MUT = [m for m in MUT if not only or m[0] in only]


def broken(m):
    exe, why = build("m_" + m[0], *[t.replace(m[2], m[3]) for t in TEXTS])
    return (None, why) if exe is None else play(exe, [m[1]])


with ThreadPoolExecutor(2) as pool:
    for m, (code, said) in zip(MUT, pool.map(broken, MUT)):
        print("mutation %s: %s" % (m[0], "caught" if code else "NOT CAUGHT (%s)" % (code if code is not None else "does not build: " + said[:400])), flush=True)
        bad |= not code
print("test_mix_glue: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
