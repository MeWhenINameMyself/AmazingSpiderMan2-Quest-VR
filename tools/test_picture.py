# TASM2 Quest VR 0.6.8 (perf44; the owner's 0.6.7 run on the Quest 3: "still not as crisp as I would prefer ... this weird
# grain ... some stuttering now, some jitter ... frame dropping"): the picture's settings.
# 1. tests/picture_test.cpp (xr/xr.h eye_layer_flags): the eyes' layer's filter flags; with the headset's automatic filter
#    the sharpening and quality super-sampling, each only where it helps; without, 0.6.7's sharpening alone.
# 2. the wiring: the Texture sharpness (anisotropic filtering: gl_layer.cpp, its picture proof is tools/test_gl_stereo.py
#    "anisotropy_on_the_game_textures") and the headset's filter, options in the launcher and the headset (the same keys,
#    at once), settings.h/.cpp, the runtime's extension enabled where offered, the flags on the eyes' layer, the line
#    "vr: the picture now" at the start and every 10 s, the 0.6.8 lines in whats_new.
# 3. 0.6.9 (msaa; the owner's 0.6.8: "still too blurry ... grainy"): the anti-aliasing on the chip and the 3D scene
#    foveated (gl_layer.cpp; its picture proof is tools/test_gl_stereo.py "scene_msaa_on_the_chip"): options in the launcher
#    and the headset (the same keys, On, at once), settings, the start and reload_settings, the picture's line, the
#    layer's own fallbacks and log lines, the 0.6.9 lines in whats_new.
# (The Resolution's default 120%: tools/test_resolution.py.)  Usage: python -I tools/test_picture.py   Exit 0: all hold.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def flags(out):
    exe = out / "picture_test.exe"
    r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS",
                        "-I", str(ROOT / "src/native"), str(ROOT / "tests/picture_test.cpp"), "-o", str(exe)])
    if r.returncode != 0:
        print("FAIL  picture_test: the build failed (xr/xr.h has no eye_layer_flags / layer_flag_words?)")
        return 1
    return subprocess.run([str(exe)]).returncode


def body(text, head):
    m = re.search(re.escape(head) + r"(.*?)\n\}\n", text, re.S)
    return m.group(1) if m else ""


def wiring():
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    # (1.0.1: the Sharpening always; sharp in a turn; item 54 R3, on purpose: the Texture sharpness Auto by headset)
    for key, default in (("anisotropy", "auto"), ("layer_filter", "0"), ("turn_sharp", "1")):
        m = re.search(r'static final Option (\w+) = new Option\(PERFORMANCE, "%s", "[^"]+",\s*"([^"]|"\s*\+\s*")*",'
                      r'\s*Store\.VR, "(\w+)"' % key, java, re.S)
        if not m or m.group(3) != default:
            bad.append("Options.java: no Performance option %s, default %s" % (key, default))
    if not re.search(r'"anisotropy".*?new String\[\] \{"Auto \(by headset\)", "Off", "2x", "4x", "8x", "16x"\},\s*'
                     r'new String\[\] \{"auto", "1", "2", "4", "8", "16"\}', java, re.S):
        bad.append("Options.java: Texture sharpness is not Auto (by headset), Off, 2x, 4x, 8x, 16x")
    nxt = body(java, "static boolean nextStart(Option o) {")
    if "o != ANISOTROPY" not in nxt or "o != LAYER_FILTER" not in nxt:
        bad.append("Options.java nextStart: the two do not change at once")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S).group(1)
    if not re.search(r"SHARPEN,\s*ANISOTROPY,\s*LAYER_FILTER,", every):
        bad.append("Options.java ALL: the two are not right under the Sharpening")
    if not re.search(r'"sharpen", "Sharpening",.*?Store\.VR, "2",', java, re.S):
        bad.append("Options.java: the Sharpening's default for new players is not Quality")
    head = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    for want in ("int anisotropy = 4;", "bool layer_filter = false;", "bool turn_sharp = true;", "int sharpen = 2;"):
        if want not in head:
            bad.append("settings.h: no " + want)
    read = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    for want in ('i("anisotropy", s.anisotropy, 1, 16);', 'b("layer_filter", s.layer_filter);', 'b("turn_sharp", s.turn_sharp);'):
        if want not in read:
            bad.append("settings.cpp: no " + want)
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    rel = body(cpp, "\nvoid reload_settings() {")
    if "g_headset->set_layer_filter(g_settings.layer_filter)" not in rel or "glx::set_anisotropy(g_settings.anisotropy);" not in rel:
        bad.append("tasm2vr.cpp reload_settings: the two are not taken at once")
    if "g_spare.sharp = g_settings.turn_sharp;" not in body(cpp, "\nvoid step_spare(const quest::FrameInfo& fi) {"):
        bad.append("tasm2vr.cpp step_spare: the option turn_sharp does not reach the view (1.0.1)")
    start = body(cpp, "\nbool start_headset(JNIEnv* env) {")
    for want in ("xs.layer_filter = g_settings.layer_filter;", "glx::set_anisotropy(g_settings.anisotropy);",
                 'log_picture_now("as the game starts");'):
        if want not in start:
            bad.append("tasm2vr.cpp start_headset: no " + want)
    if cpp.count('log_picture_now("these 10 s");') != 1:
        bad.append("tasm2vr.cpp: the picture's line is not in the 10 s log")
    line = body(cpp, "\nvoid log_picture_now(const char* when) {")
    for want in ("glx::picture_status()", "ps.msaa_samples", "anisotropic filtering", "quest::layer_flag_words(flags)",
                 "eye_layer_flags_given()", "sharpening", "foveation", "g_settings.resolution"):
        if want not in line:
            bad.append("tasm2vr.cpp log_picture_now: no " + want)
    xr = (ROOT / "src/native/xr/xr_openxr.cpp").read_text(encoding="utf8")
    for want in ("m_auto_filter_extension = m_sharpen_extension && has(XR_META_AUTOMATIC_LAYER_FILTER_EXTENSION_NAME);",
                 "extensions.push_back(XR_META_AUTOMATIC_LAYER_FILTER_EXTENSION_NAME);",
                 "m_layer_flags_given = eye_layer_flags(m_sharpen_extension, m_auto_filter_extension, m_settings.sharpen,",
                 "sharpen.layerFlags = m_layer_flags_given;", "m_settings.layer_filter = on;",
                 '"; the eyes\' layer: " + layer_flag_words(m_layer_flags_given)'):
        if want not in xr:
            bad.append("xr_openxr.cpp: no " + want)
    gl = (ROOT / "src/native/gl/gl_layer.cpp").read_text(encoding="utf8")
    if gl.count("const bool kept = after_texture_parameter(t, p, ") != 4:
        bad.append("gl_layer.cpp: not every glTexParameter hook gives the game's textures their anisotropy")
    if gl.count("&& changes && kept)") != 4:
        bad.append("gl_layer.cpp: the game's own anisotropy is recorded for the replay (the right eye would lose it)")
    if "apply_anisotropy();" not in body(gl, "\nvoid begin_frame(Mode mode, const Mat4& corr_left, const Mat4& corr_right) {"):
        bad.append("gl_layer.cpp begin_frame: a change of the Texture sharpness is not applied")
    if "glTexParameterf(t.target, kAnisoParam, an->second.set);" not in body(gl, "\nGLuint copy_texture(GLuint name, const Tex& t) {"):
        bad.append("gl_layer.cpp copy_texture: the right eye's copies are not filtered as the left's")
    if "g_aniso_tex.erase(t);" not in body(gl, "\nvoid forget_texture(GLuint t) {"):
        bad.append("gl_layer.cpp forget_texture: a deleted texture is not forgotten")
    if "g_aniso_tex.clear();  // 0.6.8 (perf44): the old context's names" not in body(gl, "\nvoid enter_gl_thread() {"):
        bad.append("gl_layer.cpp enter_gl_thread: a new GL context keeps the old one's anisotropy entries")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    draft = (news[news.find("\n0.6.8") + 1:] if not news.startswith("0.6.8") else news).split("\n\n0.6.7")[0]  # (0.6.9: a newer block may stand over it)
    if not draft.startswith("0.6.8") or "110%" not in draft or "Texture sharpness" not in draft or \
            "Headset picks the filter" not in draft:
        bad.append("assets/whats_new.txt: the 0.6.8 (draft) block does not tell of 110%, Texture sharpness and the filter")
    # 0.6.9 (msaa): the anti-aliasing on the chip and the scene's foveation
    for key in ("scene_msaa", "scene_fov"):
        m = re.search(r'new Option\(PERFORMANCE, "%s", "[^"]+",(.*?)\);\n' % key, java, re.S)
        if not m or 'Store.VR, "1", ON_OFF, ONE_ZERO' not in m.group(1) or "at once" not in m.group(1):
            bad.append("Options.java: no Performance option %s, On, changing at once" % key)
        if "bool %s = true;" % key not in head:
            bad.append("settings.h: no bool %s = true;" % key)
        if 'b("%s", s.%s);' % (key, key) not in read:
            bad.append("settings.cpp: %s not read" % key)
    if "o != SCENE_MSAA && o != SCENE_FOV" not in nxt or not re.search(r"LAYER_FILTER,\s*SCENE_MSAA, SCENE_FOV,", every):
        bad.append("Options.java: the two 0.6.9 options do not change at once or are not under the filter's")
    for want in ("glx::set_scene_msaa(g_settings.scene_msaa);", "glx::set_scene_fov(g_settings.scene_fov);"):
        if want not in rel or want not in start:
            bad.append("tasm2vr.cpp: no " + want + " at the start and in reload_settings")
    if "ps.msaa_on_chip" not in line or "ps.scene_fov_why" not in line or "ps.msaa_chip_why" not in line:
        bad.append("tasm2vr.cpp log_picture_now: the anti-aliasing on the chip and the scene's foveation are not said")
    begin = body(gl, "\nvoid begin_frame(Mode mode, const Mat4& corr_left, const Mat4& corr_right) {")
    if begin.find("chip_frame_start();") < 0 or begin.find("chip_frame_start();") > begin.find("apply_state(g_state, false);"):
        bad.append("gl_layer.cpp begin_frame: the anti-aliasing on the chip is not settled before the frame's GL state")
    for want in ('"gl: anti-aliasing on the chip: on: ', '"gl: anti-aliasing on the chip is not possible (%s)',
                 '"gl: anti-aliasing on the chip off (%s)', '"gl: the scene foveated: on: ',
                 '"gl: the scene foveated is not possible (%s)', '"gl: the scene foveated: off (%s)',
                 "g_chip.probe = chip_probe(depth.format, nullptr, why, sizeof why) ? 1 : -1;",
                 "chip_probe(dm->second.format, g_fov.tex_params, why, sizeof why)",
                 'chip_revert("the Resolution changed: on the chip again at the new size");'):
        if want not in gl:
            bad.append("gl_layer.cpp: no " + want)
    if gl.count("glCheckFramebufferStatus(GL_FRAMEBUFFER)") < 6:
        bad.append("gl_layer.cpp: the scene's framebuffers are not checked at each change")
    new = (news[re.search(r"^0\.6\.9:", news, re.M).start():] if re.search(r"^0\.6\.9:", news, re.M) else "").split("\n\n0.6.8")[0]  # (0.6.10 vis67: a newer block stands over 0.6.9's)
    if not new.startswith("0.6.9") or "Anti-aliasing on the chip" not in new or "Foveation on the 3D scene" not in new \
            or "120%" not in new or "Quality" not in new:
        bad.append("assets/whats_new.txt: the 0.6.9 (draft) block does not tell of the anti-aliasing on the chip, the "
                   "scene's foveation, 120% and the Sharpening")
    for b in bad:
        print("FAIL  " + b)
    if not bad:
        print("wiring: the options, the headset's filter, the anisotropy, the anti-aliasing on the chip, the scene's "
              "foveation and the picture's line hold")
    return 1 if bad else 0


def main():
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    failed = 0
    for name, part in (("picture_test", lambda: flags(out)), ("wiring", wiring)):
        if part() != 0:
            failed += 1
    print("test_picture: " + ("every part holds" if failed == 0 else "%d part(s) FAILED" % failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
