# vr/powers_play.inl as it is (item 79) in the people's stand-in game (tests/powers_glue_test.cpp), the calls' places in the frame, and
# mutations. Usage: python -I tools/test_powers_glue.py [quick | the mutations to run by name]
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

VR = ROOT / "src/native/vr"
rd = lambda p: p.read_text(encoding="utf-8")
TASM, INL, OWN, COMIC, SMALL, PROPS = rd(VR / "tasm2vr.cpp"), rd(VR / "powers_play.inl"), rd(VR / "powers_own.inl"), rd(VR / "comic_play.inl"), rd(VR / "powers_small.inl"), rd(VR / "props.cpp")


def cut(a, b="\n}\n"):
    i = TASM.index(a)
    return TASM[i:TASM.index(b, i) + len(b)]


CUT = "\n".join([cut("struct WorldMap {", "\n};\n"), cut("void map_dir("), cut("struct ArmSpace {", "ArmSpace g_arm_space;\n"), cut("bool arm_world("), cut("bool arm_world_way("),
                 cut("void rotation_of("), cut("Pose relative_to_anchor("), cut("Mat4 leveling("), cut("Mat4 eye_from_base("), cut("Mat4 eye_correction("),
                 cut("void camera_position("), cut("WorldFromRoom overlay_world() {"), cut("Vec3 room_of("), cut("void world_of(")])
i = PROPS.index("void put(")
PUT = "static " + PROPS[i:PROPS.index("\n}\n", i) + 3]
j = PROPS.index("void prop_place(")
PUT += PROPS[j:PROPS.index("\n\n", j) + 1]
people = rd(ROOT / "tests/people_glue_test.cpp")
a = "int main() {\n    g.open();\n    g_host.cpu_call = &cpu_call;\n    pg::g_more = &more;\n    third_person();"
assert people.count(a) == 1
people = people.replace(a, "int people_glue_main() {\n    third_person();")


def run(tag, inl, own, comic=COMIC, small=SMALL):
    src = {"vr/people_hold.cpp": rd(VR / "people_hold.cpp"), "vr/enemy_hurt.cpp": rd(VR / "enemy_hurt.cpp"), "glue_cut.h": CUT, "props_cut.h": PUT, "people_glue_test_inl.h": people,
           "vr/powers_play_inl.h": inl.replace('#include "vr/powers_own.inl"', '#include "vr/powers_own_inl.h"').replace('#include "vr/comic_play.inl"', '#include "vr/comic_play_inl.h"').replace('#include "vr/powers_small.inl"', '#include "vr/powers_small_inl.h"'),
           "vr/powers_own_inl.h": own, "vr/comic_play_inl.h": comic, "vr/powers_small_inl.h": small}
    exe, why = build_game(ROOT, "powers_glue_test", src, "powers_glue_" + tag, ["-I", str(ROOT / "tests"), "-DTVR_PEOPLE_INL=\"vr/people_play.inl\"", "-DTVR_POWERS_INL=\"vr/powers_play_inl.h\""])
    if exe is None:
        return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
    return r.returncode, r.stdout


code, said = run("now", INL, OWN)
print(said.strip()[-4000:])
bad = code != 0
for a, b in (("powers_frame(env, in, fi, cam, now, dt)", "        mev = gamepad(env, *fg, in);"), ("        mev = gamepad(env, *fg, in);", "        powers_heard(env, mev, fi, now);"), ("        claims_body(in, fi, now, dt);", "powers_frame(env, in, fi, cam, now, dt)"),
             ("            powers_draw(props_at,", "            comic_draw(props_at, fi,"), ("            comic_draw(props_at, fi,", "const bool props_drawn = "),
             ("            props_begin();", "            powers_draw(props_at,"), ("            powers_draw(props_at,", "const bool props_drawn = "), ("    people_draw(ov, fi, seen,", "    powers_lines(env, ov, fi, seen,")):
    if TASM.count(a) != 1 or TASM.count(b) != 1 or TASM.index(a) > TASM.index(b):
        print("FAIL tasm2vr.cpp: %s before %s" % (a.strip(), b.strip())); bad = True
if sys.argv[1:] == ["quick"]: raise SystemExit(bad)
MUT = [("off", "    if (!g_settings.powers) {\n        for (int h", "    if (false) {\n        for (int h"), ("rider", " && !g_webless", ""), ("rest", "p.splat_rest.begin(now, powers::kSplatRest);", ""),
       ("hush", "if (first < 0) p.trig[h].take(), p.waited++;", "if (first < 0 && h > 9) p.waited++;"), ("late", "p.trig[p.splat.first].give(now);\n", "p.splat.first += 0;\n"), ("civ", "if (who[i].civilian) { bystanders++; continue; }", ""), ("civ_hides", "        if (who[i].civilian) continue;\n        const Vec3 feet", "        if (who[i].civilian) return 0;\n        const Vec3 feet"),
       ("wall", " > 0.5f * per) continue;\n        std::copy(to, to + 3, at);", " > 1e9f) continue;\n        std::copy(to, to + 3, at);"), ("sign", " && !b.sign;", ";"), ("tie_once", "p.tie_spent = true, p.ties_n++;", "p.ties_n++;"), ("tie_rest", "p.tie_rest.begin(now, powers::kTieRest);", ""),
       ("tie", "p.ties.no = enemy_hurt::end(p.ties.id, enemy_hurt::kTied);", "p.ties.no = enemy_hurt::end(0, enemy_hurt::kTied);"),
       ("strike_once", "p.zip_struck = true, p.strikes++;", "p.strikes++;"), ("strike_far", "if (who[i].along <= claims::ZipStrike::kEnemy) id", "if (who[i].along <= 99) id"), ("strike_zip", "p.strike.step(h, b, p.zip_at, 0,", "p.strike.step(h, b, now, 0,"),
       ("jump_rest", "p.jumping = false, p.jump_rest.begin(now, powers::kJumpRest);", "p.jumping = false;"), ("jump_launch", "if (g_physics_on) swing_drive_launch(v);", "swing_drive_launch(v);"), ("jump_press", "if (powers_jump(env, fi, moves, now)) s_trig[2] = 1;", "powers_jump(env, fi, moves, now);"),
       ("shock_rest", "o.shock_rest.begin(now, powers::kShockRest), ", ""), ("shock_wall", "> 0.5f * per) c.walls++;", "> 900.5f * per) c.walls++;"), ("shock_again", "had = had || c.id[k] == who[i].id;", "had = had || false;"),
       ("shock_civ", "bool had = who[i].civilian;", "bool had = false;"), ("shock_word", 'own && powers_can(who, "shock")', "own"), ("cloak_wakes", "    people_hold::unfool();\n", ""), ("cloak_struck", "if (struck) powers_cloak_ends", "if (false) powers_cloak_ends"),
       ("cloak_rest", "o.cloak_rest.begin(now, powers::kCloakRest), ", ""), ("cloak_off", "        powers_own_off(env, now);\n", ""), ("cloak_late", "        o.lost = people_hold::fool(powers::kCloakReach, &o.bosses), o.lost_most", "        o.lost_most"),
       ("cloak_word", 'own && powers_can(who, "camouflage")', "own"),
       ("car_word", 'own && powers_can(who, "cars")', "own"), ("car_wall", "if (!traffic_car_near(hit, powers::kCarMiddle, mid)) {", "if (false) {"), ("car_people", "if (threw > 0) o.car_people.begin(now, 4.0);", ""), ("car_civ", "if (!who[i].civilian) enemy_hurt::hurt(who[i].id, enemy_hurt::kByCar", "enemy_hurt::hurt(who[i].id, enemy_hurt::kByCar"),
       ("vine_word", 'drawn && powers_can(chars::now(), "tendrils")', "drawn"), ("vine_join", "on(powers::vine_at(i + 1))", "on(powers::vine_at(i + 1) * 0.9f)"),
       ("comic_word", ' && powers_can(chars::now(), "comic")', ""), ("comic_twice", "landed && now - c.touch_at > 0.25", "landed"), ("comic_slow", "if (alpha <= 0) continue;", ""), ("comic_fight", "(g_claims_here & claims::kFight) != 0 && ", ""), ("comic_off", "c.on = on, glx::set_comic(on);", "c.on = on, glx::set_comic(true);"),
       ("dash_word", 'moves && powers_can(who, "dash")', "moves"), ("dash_twice", "if (o.dashes >= powers::kDashes) {", "if (false) {"), ("dash_land", "    if (!b.air) o.dashes = 0;\n", ""), ("dash_both", "if (other.valid && other.speed > 0.8f * powers::kDashFist) {", "if (other.valid && other.speed > 999) {"),
       ("dash_fight", "!b.air || b.fight || b.sign", "!b.air || b.sign"), ("dash_kick_civ", "if (who[i].civilian) continue;\n            o.kicks = false", "o.kicks = false"), ("dash_kick_once", "o.kicks = false, o.kicked++;", "o.kicked++;"), ("dash_physics", "        if (!g_physics_on) {\n", "        if (false) {\n"),
       ("talon_word", 'own && powers_can(who, "talons")', "own"), ("talon_fist", "!g_motion.fist(h) && k.grip < 0.3f", "true"), ("talon_push", " && across > 1.3f * std::fabs(k.way.ahead)", ""), ("talon_jump", " && across < powers::kRakeMost", ""), ("talon_once", "        o.rake_done[h] = true;\n", ""), ("talon_rest", "if (!o.rake_rest[h].ready(now)) continue;", ""), ("talon_civ", "if (!who[i].civilian) id = who[i].id, far", "id = who[i].id, far"),
       ("dash_glide", "        if (g_gliding || g_flies) {\n            powers_near", "        if (false) {\n            powers_near"), ("dash_slow", "if (slow > 1.0f && slow < powers::kDashFist) {", "if (slow > 99) {"), ("car_slow", "if (slow > 0.8f && slow < powers::kCarFast &&", "if (slow > 99 &&"), ("heavy_word", 'powers_can(chars::now(), "heavy")', "true"), ("heavy_light", "if (known && o.hard < powers::kHeavyFast) {", "if (false) {"), ("heavy_boss", " || people_hold::boss(id)", ""), ("heavy_rest", "!o.heavy_rest.ready(now)", "false"),
       ("volley_word", 'powers_can(chars::now(), "volley")', "true"), ("volley_rest", " || !o.volley_rest.ready(now)) return;", ") return;"), ("volley_first", "if (who[i].civilian || who[i].id == first) continue;", "if (who[i].civilian) continue;"), ("volley_civ", "if (who[i].civilian || who[i].id == first)", "if (who[i].id == first)"),
       ("volley_back", "if (d < 0.45f * l) continue;", ""), ("volley_wall", "> 0.5f * per) continue;\n        std::copy(at, at + 3, s.to);", "> 900.5f * per) continue;\n        std::copy(at, at + 3, s.to);")]
odd = [(tag, sum(t.count(a) for t in (INL, OWN, COMIC, SMALL))) for tag, a, b in MUT if sum(t.count(a) for t in (INL, OWN, COMIC, SMALL)) != 1]
assert not odd, odd
MUT = [m for m in MUT if len(sys.argv) < 2 or m[0] in sys.argv[1:]]
with ThreadPoolExecutor(2) as pool:
    answers = list(pool.map(lambda m: run("m_" + m[0], INL.replace(m[1], m[2]), OWN.replace(m[1], m[2]), COMIC.replace(m[1], m[2]), SMALL.replace(m[1], m[2])), MUT))
for (tag, a, b), (code, said) in zip(MUT, answers):
    print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s)" % (code if code is not None else "does not build: " + said[:300])))
    bad |= not code
print("test_powers_glue: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
