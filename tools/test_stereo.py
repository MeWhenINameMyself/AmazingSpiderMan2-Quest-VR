# 0.6.6: which camera each part of a frame goes by (src/native/vr/tasm2vr.cpp j_step), for both eyes' pictures:
#  - the depth copies are of THIS frame's camera: their near and far (ov.depth: the hands' touch, what hides the webs and
#    the phone) must be read from glx::camera() after the frame's end, not from the one taken before the game's step;
#  - the draws before the frame's camera is seen: their matrices made from the plan, after the plan, before the frame begins
#    (the matrices themselves: tests/gl_stereo_test.cpp early_draws); the plan they go by proven against the camera of the
#    frame it was made for (g_lens_seen: set after the frame's end, only when glx::camera() is a new one; a selfie
#    lens's plan is no eye's: never one);
#  - the spare stepped once, before the plan;
#  - (0.6.6, stereo39) the eyes' drawn views (Eye test 4: the game's own field of view) from this frame's camera too.
# The places in the source in order, and what a wrong near plane does to a distance. Exit 0 when every check holds.
# Usage: python -I tools/test_stereo.py [tasm2vr.cpp]
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "src/native/vr/tasm2vr.cpp"
bad = 0
count = 0


def check(ok, what):
    global bad, count
    count += 1
    if not ok:
        bad += 1
        print("FAIL:", what)


def rows(near, far):  # the game's projection (looking along +z): its z rows
    return (far + near) / (far - near), -2 * far * near / (far - near)


def window(dist, near, far):
    a, b = rows(near, far)
    return ((a * dist + b) / dist) * 0.5 + 0.5


def distance(d, near, far):  # overlay.cpp depth_to_distance
    a, b = rows(near, far)
    return b / (d * 2 - 1 - a)


text = SRC.read_bytes().decode("utf8").replace("\r\n", "\n")
text = re.sub(r"//[^\n]*", "", text)
step = text[text.index("void j_step(JNIEnv* env, jclass cls) {"):]
begin, end = step.index("glx::begin_frame("), step.index("glx::end_frame()")
check(step.index("const glx::Camera cam = glx::camera();") < begin, "`cam` is the camera from before the step")

block = step[step.index("ov.depth.valid = true;"):step.index("ov.depth.depth_texture")]
used = sorted(set(re.findall(r"(?<!\.)\b(\w+)\.(?:projection|forward)", block)))
check(len(used) == 1, "the depth's rows from one camera (%s)" % ", ".join(used))
for name in used:
    made = [m.start() for m in re.finditer(r"glx::Camera %s = glx::camera\(\);" % name, step)]
    check(len(made) == 1 and end < made[0] < step.index("ov.depth.valid = true;"),
          "the depth's near and far are this frame's camera's: `%s` taken after the frame's end" % name)

order = ["step_spare(fi);", "plan_camera(g_first_person", "corr_from_camera(cam, corr);", "corr_before_draws(cam, corr);",
         "glx::begin_frame("]
at = [step.find(o) for o in order]
check(all(a >= 0 for a in at) and at == sorted(at), "the spare, the plan, the matrices, the frame: in that order (%s)" % at)
for fn, end_mark in (("void plan_camera(bool own) {", "\n}\n"), ("void plan_cutscene() {", "\n}\n")):
    body = text[text.index(fn):]
    body = body[:body.index(end_mark)]
    plans = body.count("plan_eyes(plan)")
    check(body.count("plan_lens(plan);") == plans and plans > 0, "%s: each plan's lens kept for the first draws" % fn[:20])

# the plan's proof: the plan of the frame glx::camera() is from, kept after the frame's end, when the camera is new
seen_at = [m.start() for m in re.finditer(r"g_lens_seen = ", step)]
check(len(seen_at) == 1 and end < seen_at[0] < step.index("eyes_drawn_views("), "the plan kept with its camera, after the frame")
if seen_at:
    line = step[seen_at[0] - 120:step.index("\n", seen_at[0])]
    check("seen.frame != cam.frame" in line and "three_d ? g_planned_lens : LensPlan{}" in line,
          "only for a new camera, and none for a frame with no plan (%s)" % line.strip()[-120:])
lens_fn = text[text.find("void plan_lens(const CamPlan& plan) {"):]
lens_fn = lens_fn[:lens_fn.find("\n}\n")]
check("void plan_lens(" in text and "!g_selfie_now" in lens_fn, "the selfie lens's plan is none")
check(len(re.findall(r"g_lens_seen = ", text)) == 1, "g_lens_seen set nowhere else")
check(re.search(r"eyes_drawn_views\(fi, seen\)", step) is not None, "the drawn views from this frame's camera")

# what it did: his hand's surroundings at 0.5 m as he jumps (8 cm, then 12), as he leaves a wall (4 cm, then 8 or 12)
for was, now in ((0.08, 0.12), (0.12, 0.08), (0.04, 0.12), (0.12, 0.04)):
    d = window(0.5, now, 5000)
    right, wrong = distance(d, now, 5000), distance(d, was, 5000)
    check(abs(right - 0.5) < 1e-6, "this frame's rows give the distance")
    check(abs(wrong / right - was / now) < 0.01, "last frame's: off by the near planes' share")
    print("  near %2.0f -> %2.0f cm: a wall 50 cm off read at %3.0f cm by last frame's camera" % (was * 100, now * 100, wrong * 100))
print("%d FAILED of %d" % (bad, count) if bad else "ALL PASS: %d checks" % count)
sys.exit(1 if bad else 0)
