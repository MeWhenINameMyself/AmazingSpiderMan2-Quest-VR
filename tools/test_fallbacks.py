# TASM2 Quest VR 1.0.1 (item 25: Quest 2 / 3S / Pro, the README's "tested only on Quest 3"): every renderer feature the port
# uses has a fallback where the headset or its graphics chip lacks it: never black, both eyes the same, said in the log (an
# option that is On never goes quiet).
# 1. tests/fallbacks_test.cpp (xr/fallbacks.h) plays model headsets and chips that lack each: the refresh rates offered
#    (the same choice as 1.0.0, named where the option's is not offered), the scene with no anti-aliasing (Anti-aliasing on
#    the chip says it has nothing to work on), no foveation (said).
# 2. the wiring of those, and the audit: each feature's fallback and its log line still there (AA on the chip, multiview and
#    its ways, foveation, SpaceWarp, the eyes' layer's filter and sharpening, performance levels, the refresh rate, the sun's
#    shadow map, anisotropic filtering), the foveation the same for both eyes where one eye's picture is refused it, and the
#    options' texts saying what runs.
# Usage: python -I tools/test_fallbacks.py     Exit 0 when every check holds.
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def played():
    if not CLANG.is_file():
        print("FAIL  no clang++ at %s" % CLANG)
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "fallbacks_test.exe"
        r = subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I",
                            str(ROOT / "src/native"), str(ROOT / "tests/fallbacks_test.cpp"), "-o", str(exe)],
                           stdin=subprocess.DEVNULL)
        if r.returncode != 0:
            print("FAIL  fallbacks_test: the build failed (no xr/fallbacks.h?)")
            return 1
        return 0 if subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode == 0 else 1


def wiring():
    bad = []
    src = ROOT / "src/native"
    xr = (src / "xr/xr_openxr.cpp").read_text(encoding="utf8")
    gl = (src / "gl/gl_layer.cpp").read_text(encoding="utf8")
    glh = (src / "gl/gl_layer.h").read_text(encoding="utf8")
    vr = (src / "vr/tasm2vr.cpp").read_text(encoding="utf8")
    opts = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    want = [
        # the new ones (1.0.1)
        (xr, '#include "fallbacks.h"', "xr_openxr.cpp does not include xr/fallbacks.h"),
        (xr, "const RefreshPick pick = pick_refresh(hertz, rates);", "set_refresh does not pick by xr/fallbacks.h"),
        (xr, "info(refresh_words(hertz, rates, pick));", "set_refresh does not say what rate runs"),
        (xr, "if (hertz > 0.0f) info(refresh_missing_words(hertz));", "no line for a runtime without the refresh rates"),
        (xr, "the runtime has no XR_EXT_performance_settings", "no line for a runtime without performance levels"),
        (xr, "m_foveate(m_foveated[other], 0, 0, m_focal[other][0], m_focal[other][1], 0.0f, 0.0f, 0.0f);",
         "an eye's picture refused foveation leaves the other foveated (the eyes differ)"),
        (glh, "int fov_offered = -1;", "PictureStatus has no fov_offered"),
        (gl, "s.fov_offered = !g_fov.checked ? -1", "picture_status does not say whether the chip offers foveation"),
        (gl, "g_fov.tex_refused.insert(other);", "an eye's own target refused foveation leaves the other's foveated"),
        (vr, "quest::aa_none_words(g_frames > 0, ps.msaa_chip_option, ps.fov_offered)",
         "the picture's line does not say Anti-aliasing on the chip has nothing to work on"),
        (vr, "quest::foveation_words(g_fov_level, g_settings.foveation, g_settings.foveation_dynamic, ps.fov_offered)",
         "the picture's line does not say a chip offers no foveation"),
        (opts, "runs the nearest one below it, and the log names it", "Options: Refresh rate does not say what runs"),
        (opts, "it has nothing to do; the log says which", "Options: Anti-aliasing on the chip does not say when it is idle"),
        (opts, "graphics profile for an older headset's chip leaves it out", "Options: Anti-aliasing does not say when it is left out"),
        # the audit: each feature's fallback, as 1.0.0 has it, still there (never black, the log says what ran)
        (gl, 'chip_refuse("the driver offers no GL_EXT_multisampled_render_to_texture");', "AA on the chip: no extension"),
        (gl, 'chip_refuse("the driver\'s most samples %d, the scene\'s %d"', "AA on the chip: too few samples"),
        (gl, 'chip_refuse("the driver\'s proof failed: %s", why);', "AA on the chip: its proof"),
        (gl, 'mv_status_why("not offered by the driver (no GL_OVR_multiview2): 0.6.8\'s way");', "multiview: no extension"),
        (gl, "no way for framebuffer %u (%s): 0.6.8's way", "multiview: no way proven"),
        (gl, '"its stencil cannot be carried as a colour"', "multiview: the packed depth's own limit"),
        (glh, "const char* depth_missing(Target t);", "the depth: why an eye's depth was not given"),
        (vr, "OVER the most the headset takes: made at its most", "the Resolution over the headset's most"),
        (gl, 'LOGI("gl: foveated rendering offered: framebuffers %s, textures %s"', "foveation: what the chip offers"),
        (gl, 'LOGW("gl: the scene\'s texture %u cannot be foveated (offered %d)"', "foveation: a texture refused"),
        (gl, "the driver made none of %d x %d: the game's own %d x %d %s", "the sun's shadow map: too big for the driver"),
        (gl, "GL_EXT_texture_filter_anisotropic", "anisotropic filtering: the extension asked"),
        (xr, 'info("[openxr] smoother frames: the runtime has no XR_FB_space_warp");', "SpaceWarp: no extension"),
        (xr, 'warn("[openxr] smoother frames: off, " + why);', "SpaceWarp: its targets refused"),
        (xr, 'info("[openxr] sharpening: the runtime has no XR_FB_composition_layer_settings");', "sharpening: no extension"),
        (xr, "the headset's automatic filter: the runtime has no XR_META_automatic_layer_filter", "the automatic filter: none"),
        (xr, "[openxr] foveated rendering: the graphics chip does not offer it (GL_QCOM_texture_foveated)", "the eyes' foveation"),
    ]
    for text, part, what in want:
        if part not in text:
            bad.append(what)
    if "none (the game's anti-aliasing off: the scene a texture" in vr:
        bad.append("tasm2vr.cpp still says only \"the game's anti-aliasing off\" (not the option that has nothing to do)")
    for b in bad:
        print("FAIL  " + b)
    if not bad:
        print("ok    the wiring, the audit of every feature's fallback (%d checks) and the options' texts" % len(want))
    return 1 if bad else 0


def main():
    failed = played() + wiring()
    print("test_fallbacks: %s" % ("every check holds" if failed == 0 else "FAILED"))
    sys.exit(0 if failed == 0 else 1)


if __name__ == "__main__":
    main()
