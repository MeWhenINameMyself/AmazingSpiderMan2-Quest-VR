"""The port's shader injection against the game's own shaders, offline: each of the game's GLSL ES 1.00 shaders
(re/data/x/effects/*.glsl, from effects.pak) is compiled with glslangValidator as it is and then as the port's GL layer
rewrites it (gl_layer.cpp inject() for vertex shaders, inject_fragment() for fragment shaders, mirrored here line for
line). A shader that compiled before and does not after is a fault of the injection.

Usage: python -I tools/shader_check.py
"""
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EFFECTS = ROOT / "re/data/x/effects"
GLSLANG = Path("C:/RACQuest/toolchain/android/emulator/lib64/vulkan/glslangValidator.exe")
WORK = ROOT / "build/shader-check"


def find_main(s, start=0):
    """gl_layer.cpp find_main: the 'main' of 'void main(' outside comments."""
    i, n, prev = start, len(s), ""
    while i < n:
        ch = s[i]
        if ch == '/' and i + 1 < n and s[i + 1] == '/':
            while i < n and s[i] != '\n':
                i += 1
            continue
        if ch == '/' and i + 1 < n and s[i + 1] == '*':
            end = s.find("*/", i + 2)
            i = n if end < 0 else end + 2
            continue
        if ch.isalpha() or ch == '_':
            j = i
            while j < n and (s[j].isalnum() or s[j] == '_'):
                j += 1
            word = s[i:j]
            if word == "main" and prev == "void":
                k = j
                while k < n and s[k].isspace():
                    k += 1
                if k < n and s[k] == '(':
                    return i
            prev = word
            i = j
            continue
        if not ch.isspace():
            prev = ""
        i += 1
    return -1


def rename_mains(s):
    """gl_layer.cpp rename_mains: every 'void main(' renamed vr_main_ (one may be in each branch of an #if)."""
    frm, any_ = 0, False
    while True:
        at = find_main(s, frm)
        if at < 0:
            break
        s = s[:at] + "vr_main_" + s[at + 4:]
        frm = at + 8
        any_ = True
    return s if any_ else None


def es1_source(s):
    """gl_layer.cpp es1_source (0.6.8)."""
    return "#version 3" not in s


def cut_source(s):
    """gl_layer.cpp cut_source (0.6.8): a vertex shader that hands on the game's clip x, y, w (vr_cp)."""
    return es1_source(s) and "locP" in s


GL_LAYER = ROOT / "src/native/gl/gl_layer.cpp"


def bites_text():
    """1.0.1 (item 73): gl_layer.cpp kBitesVs, read from the file itself."""
    part = GL_LAYER.read_text(encoding="utf8").split("const char* const kBitesVs =", 1)[1].split('"#endif\\n";', 1)[0]
    return "".join(m.encode().decode("unicode_escape") for m in re.findall(r'"((?:[^"\\]|\\.)*)"', part)) + "#endif\n"


def inject_vertex(src):
    if "gl_Position" not in src or "vr_eye_corr" in src:
        return src
    out = rename_mains(src)
    if out is None:
        return src
    cut = cut_source(src)
    skin = "attribute MEDIUMP vec4 SkinIndices;"  # 0.6.11 (body68): VR_SKIN inside the game's own #if round its palette
    if cut and skin in out:
        at = out.index(skin) + len(skin)
        out = out[:at] + "\n#define VR_SKIN 1\n" + out[at:]
    bite = cut and "HIGHP vec3 locP;" in src
    by = "viewprojection" if "viewprojection*vec4(locP" in src else "wvp"
    return (out + "\n"
            "uniform highp mat4 vr_eye_corr;\n"
            + ("varying highp vec4 vr_cp;\n" if cut else "")
            + ("varying highp float vr_red;\n" if cut else "")
            + (bites_text() if bite else "")
            + (
            "varying highp vec3 vr_sk;\n"
            "#ifdef VR_SKIN\n"
            "highp vec3 vr_mark(highp float vr_i)\n"
            "{\n"
            "    highp mat4 vr_b = BoneMatrices[int(vr_i)];\n"
            "    return vec3(vr_b[0].w, vr_b[1].w, fract(vr_b[2].w));\n"
            "}\n"
            "#endif\n"
               if cut else "") +
            "void main()\n"
            "{\n"
            "    vr_main_();\n"
            + ("    vr_red = 0.0;\n" if cut else "")
            + ("#ifdef VR_SKIN\n"
               "    highp vec4 vr_h = vr_row(0);\n"
               "    if (vr_h.w > 1.5) gl_Position += " + by + " * vec4(vr_bitten(locP, vr_h) - locP, 0.0);\n"
               "#endif\n" if bite else "") +
            "    highp vec4 vr_p = gl_Position;\n"
            "    highp vec4 vr_q = vr_eye_corr * vr_p;\n"
            "    if (vr_p.w > 0.0 && vr_p.z >= vr_p.w * 0.9999) vr_q.z = vr_q.w * (vr_p.z / vr_p.w);\n"
            "    gl_Position = vr_q;\n"
            + ("    vr_cp = vec4(vr_p.xyw, vr_eye_corr[2][0]);\n" if cut else "")
            + (
            "#ifdef VR_SKIN\n"
            "    highp vec4 vr_w = SkinWeights * WeightMask;\n"
            "    vr_sk = vr_w.x * vr_mark(SkinIndices.x) + vr_w.y * vr_mark(SkinIndices.y) + vr_w.z * vr_mark(SkinIndices.z) +\n"
            "            vr_w.w * vr_mark(SkinIndices.w);\n"
            + ("    if (vr_h.w > 1.5) vr_sk = vec3(0.0);\n" if bite else "") +
            "#else\n"
            "    vr_sk = vec3(0.0);\n"
            "#endif\n"
               if cut else "") +
            "}\n")


def inject_fragment(src):
    if "vr_cut" in src or "gl_FragDepth" in src or not es1_source(src):
        return src
    if "CharDiffuseColor" not in src and "SilhouetteColor" not in src:
        return src
    out = rename_mains(src)
    if out is None:
        return src
    return (out + "\n"
            "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
            "#define VR_P highp\n"
            "#else\n"
            "#define VR_P mediump\n"
            "#endif\n"
            "varying VR_P vec4 vr_cp;\n"
            "varying VR_P vec3 vr_sk;\n"
            "varying VR_P float vr_red;\n"
            "uniform VR_P mat4 vr_cut;\n"
            "uniform VR_P mat4 vr_low;\n"
            "uniform VR_P mat4 vr_low2;\n"
            "VR_P float vr_seg(VR_P vec3 p, VR_P vec3 a, VR_P vec3 b)\n"
            "{\n"
            "    VR_P vec3 ab = b - a;\n"
            "    VR_P float t = clamp(dot(p - a, ab) / max(dot(ab, ab), 0.0001), 0.0, 1.0);\n"
            "    return length(p - a - ab * t);\n"
            "}\n"
            "VR_P float vr_segs(VR_P vec3 p, VR_P vec3 q, VR_P vec3 a, VR_P vec3 b)\n"
            "{\n"
            "    VR_P vec3 d1 = q - p;\n"
            "    VR_P vec3 d2 = b - a;\n"
            "    VR_P vec3 r = p - a;\n"
            "    VR_P float aa = max(dot(d1, d1), 0.0001);\n"
            "    VR_P float e = max(dot(d2, d2), 0.0001);\n"
            "    VR_P float bb = dot(d1, d2);\n"
            "    VR_P float c = dot(d1, r);\n"
            "    VR_P float f = dot(d2, r);\n"
            "    VR_P float s = clamp((bb * f - c * e) / max(aa * e - bb * bb, 0.0001), 0.0, 1.0);\n"
            "    VR_P float t = clamp((bb * s + f) / e, 0.0, 1.0);\n"
            "    s = clamp((bb * t - c) / aa, 0.0, 1.0);\n"
            "    return length(r + d1 * s - d2 * t);\n"
            "}\n"
            "void main()\n"
            "{\n"
            "    VR_P vec4 vr_d = vr_cut * vec4(vr_cp.xyz, 1.0);\n"
            "    if (vr_sk.y < -0.01) {\n"
            "        VR_P vec2 vr_vo = mod(floor(gl_FragCoord.xy), 4.0);\n"
            "        VR_P vec2 vr_vl = mod(vr_vo, 2.0);\n"
            "        VR_P vec2 vr_vh = floor(vr_vo * 0.5);\n"
            "        if (1.0 + vr_sk.y < (4.0 * mod(3.0 * vr_vl.y + 2.0 * vr_vl.x, 4.0) + mod(3.0 * vr_vh.y + 2.0 * vr_vh.x, 4.0) + 0.5) / 16.0) "
            "discard;\n"
            "    }\n"
            "    if (vr_cut[1].w > 0.0) {\n"
            "        VR_P float vr_r = length(vr_d.xyz);\n"
            "        VR_P float vr_R = sqrt(max(vr_cut[3].w, 0.0));\n"
            "        VR_P float vr_show = clamp((vr_r - vr_R) / max(0.3 * vr_R, 0.001), 0.0, 1.0);\n"
            "        VR_P vec3 vr_e = vr_d.xyz - vr_low2[3].xyz - vec3(sign(vr_cp.w) * vr_cut[2].w, 0.0, 0.0);\n"
            "        VR_P float vr_wide = vr_low2[2].w > 0.0 ? vr_sk.x : 0.0;\n"
            "        VR_P float vr_gone = vr_cut[0].w + (max(vr_cut[0].w, 0.5 * vr_low2[2].w) - vr_cut[0].w) * vr_wide;\n"
            "        VR_P float vr_full = vr_cut[1].w + (vr_low2[2].w - vr_cut[1].w) * vr_wide;\n"
            "        VR_P float vr_near = clamp((length(vr_e) - vr_gone) / max(vr_full - vr_gone, 0.001), 0.0, 1.0);\n"
            "        if (vr_sk.z > 0.01) vr_near = min(1.0 + (vr_near - 1.0) * clamp(2.0 * vr_sk.x, 0.0, 1.0), clamp((vr_sk.z - 0.02) / 0.24 - "
            "1.0, 0.0, 1.0));\n"
            "        vr_show *= vr_near * "
            "clamp((0.65 - vr_sk.y) / 0.3, 0.0, 1.0);\n"
            "        if (vr_sk.x > 0.0 && vr_low2[1].w > 0.0) {\n"
            "            VR_P float vr_k = clamp((vr_segs(vr_d.xyz - vr_e, vr_d.xyz, vec3(vr_low[0].w, vr_low[1].w, vr_low[2].w), "
            "0.5 * (vr_low[0].xyz + vr_low2[0].xyz)) / vr_low2[1].w - 1.0) / 0.5, 0.0, 1.0);\n"
            "            vr_show *= 1.0 + (vr_k - 1.0) * vr_sk.x;\n"
            "        }\n"
            "        vr_show *= clamp((vr_cp.z - vr_low2[0].w) / max(vr_cut[0].w - vr_low2[0].w, 0.001), 0.0, 1.0);\n"
            "        if (vr_low[3].w > 0.0 && vr_r < vr_low[3].y) {\n"
            "            VR_P float vr_g = min(min(vr_seg(vr_d.xyz, vr_low[0].xyz, vr_low[1].xyz), vr_seg(vr_d.xyz, vr_low[1].xyz, "
            "vr_low[2].xyz)), min(vr_seg(vr_d.xyz, vr_low2[0].xyz, vr_low2[1].xyz), vr_seg(vr_d.xyz, vr_low2[1].xyz, vr_low2[2].xyz)));\n"
            "            if (vr_g < vr_low[3].z) {\n"
            "                VR_P float vr_t = clamp((vr_r - vr_low[3].x) / max(vr_low[3].y - vr_low[3].x, 0.001), 0.0, 1.0);\n"
            "                vr_show *= min(vr_t * vr_t * (3.0 - 2.0 * vr_t), 1.0 - vr_low2[3].w);\n"
            "            }\n"
            "        }\n"
            "        if (vr_show < 1.0) {\n"
            "            VR_P vec2 vr_o = mod(floor(gl_FragCoord.xy), 4.0);\n"
            "            VR_P vec2 vr_l = mod(vr_o, 2.0);\n"
            "            VR_P vec2 vr_h = floor(vr_o * 0.5);\n"
            "            if (vr_show < (4.0 * mod(3.0 * vr_l.y + 2.0 * vr_l.x, 4.0) + mod(3.0 * vr_h.y + 2.0 * vr_h.x, 4.0) + 0.5) / "
            "16.0) discard;\n"
            "        }\n"
            "    } else {\n"
            "    if (vr_sk.y > 0.5) discard;\n"
            "    if (dot(vr_d.xyz, vr_d.xyz) < vr_cut[3].w || abs(vr_cp.z) < vr_cut[2].w) discard;\n"
            "    if (vr_low[3].w > 0.0) {\n"
            "        VR_P float vr_r = length(vr_d.xyz);\n"
            "        if (vr_r < vr_low[3].y) {\n"
            "            VR_P float vr_g = min(min(vr_seg(vr_d.xyz, vr_low[0].xyz, vr_low[1].xyz), vr_seg(vr_d.xyz, vr_low[1].xyz, "
            "vr_low[2].xyz)), min(vr_seg(vr_d.xyz, vr_low2[0].xyz, vr_low2[1].xyz), vr_seg(vr_d.xyz, vr_low2[1].xyz, vr_low2[2].xyz)));\n"
            "            if (vr_g < vr_low[3].z) {\n"
            "                VR_P float vr_t = clamp((vr_r - vr_low[3].x) / max(vr_low[3].y - vr_low[3].x, 0.001), 0.0, 1.0);\n"
            "                VR_P float vr_a = 0.06711056 * gl_FragCoord.x + 0.00583715 * gl_FragCoord.y;\n"
            "                if (vr_t * vr_t * (3.0 - 2.0 * vr_t) < fract(52.9829189 * fract(vr_a))) discard;\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "    }\n"
            "    vr_main_();\n"
            "    if (vr_red > 0.004) gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(0.42, 0.012, 0.02) * (0.4 + 0.6 * dot(gl_FragColor.rgb, "
            "vec3(0.334))), clamp(vr_red * 1.6, 0.0, 1.0));\n"
            "    if (vr_sk.y > 0.12 && vr_sk.y < 0.30) {\n"
            "        VR_P float vr_cl = clamp(dot(gl_FragColor.rgb, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);\n"
            "        VR_P float vr_cs = 5.0 * sqrt(vr_cl);\n"
            "        VR_P float vr_cq = 0.2 * (floor(vr_cs) + smoothstep(0.35, 0.65, fract(vr_cs)));\n"
            "        vr_cq = max(vr_cq * vr_cq, 0.4 * vr_cl);\n"
            "        gl_FragColor.rgb = clamp(mix(vec3(vr_cq), gl_FragColor.rgb * (vr_cq / max(vr_cl, 0.004)), 1.25), 0.0, 1.0);\n"
            "    }\n"
            "}\n")


def stage_of(name):
    low = name.lower()
    if re.search(r"(_fp|fp|_fs|fs|frag|_ps|ps)\.glsl$", low) or "fs_" in low:
        return "frag"
    if re.search(r"(_vp|vp|_vs|vs|vert)\.glsl$", low) or "vs_" in low:
        return "vert"
    return None


def read_shader(path):
    """A shader's text; many of effects.pak's are stored with every byte XOR 0xAB (the engine undoes it)."""
    raw = path.read_bytes()
    head = raw[:64]
    if head and sum(32 <= b < 127 or b in (9, 10, 13) for b in head) < len(head) * 0.9:
        decoded = bytes(b ^ 0xAB for b in raw)
        if sum(32 <= b < 127 or b in (9, 10, 13) for b in decoded[:64]) >= len(head) * 0.9:
            raw = decoded
    return raw.decode("utf8", errors="replace")


def compiles(text, stage, tag):
    text = re.sub(r"[^\x00-\x7f]", " ", text)  # the game's comments hold non-ASCII bytes the reference compiler refuses
    if not text.lstrip().startswith("#version"):
        text = "#version 100\n" + text
    path = WORK / f"{tag}.{stage}"
    path.write_text(text, encoding="utf8", newline="\n")
    r = subprocess.run([str(GLSLANG), str(path)], capture_output=True, text=True)
    return r.returncode == 0, (r.stdout + r.stderr).strip()


# 1.0.0 (shad74): gl/sun_shadow.h sun_filter, its text read from the header itself
SUN_H = ROOT / "src/native/gl/sun_shadow.h"


def sun_filter(src):
    sampler = "uniform LOWP sampler2D global_ShadowMapSampler;"
    own = "LOWP float computeVisibility(HIGHP vec4 worldPos)"
    user = "LOWP vec3 computeShadowColor(LOWP float NdotL, HIGHP vec4 worldPos)"
    if not all(src.count(t) == 1 for t in (sampler, own, user)) or "uniform HIGHP mat4 global_LiSPMatrix;" not in src:
        return src
    part = SUN_H.read_text(encoding="utf8").split("// SUN-BEGIN", 1)[1].split("// SUN-END", 1)[0]
    text = "".join(m.encode().decode("unicode_escape") for m in re.findall(r'"((?:[^"\\]|\\.)*)"', part.split("\n", 1)[1]))
    out = src.replace(user, text + "\n" + user)
    out = out.replace(own, own.replace("computeVisibility", "vr_sun_own"), 1)
    return out.replace(sampler, "uniform HIGHP sampler2D global_ShadowMapSampler;")


def sun_check():
    """The city's shader with the sun's shadows compiled in: as the game has it, and with the layer's smooth way."""
    f = EFFECTS / "lightmap_fp.glsl"
    if not SUN_H.is_file() or not f.is_file():
        return 0
    src = read_shader(f)
    out = sun_filter(src)
    if out == src:
        print("BROKEN: lightmap_fp.glsl: the sun's shadows' smooth way finds no place in it")
        return 1
    bad = made = 0
    for k, defs in enumerate(("", "#define USE_SPECULAR\n", "#define USE_CUBEMAP\n", "#define ALPHA_TEST\n")):
        defs = "#define Shader_Shadowed 1\n" + defs
        ok, _ = compiles(defs + src, "frag", f"sun_{k}.orig")
        if not ok:
            continue
        ok, log = compiles(defs + out, "frag", f"sun_{k}.vr")
        made += ok
        if not ok:
            bad += 1
            print(f"BROKEN: lightmap_fp.glsl with the sun's shadows, variant {k}\n{log}\n")
    print(f"{made} of the city's shader's variants with the sun's shadows compile with their smooth way, {bad} do not")
    return bad + (made == 0)


def main():
    if not GLSLANG.is_file():
        sys.exit(f"no glslangValidator at {GLSLANG}")
    WORK.mkdir(parents=True, exist_ok=True)
    tested = broken = skipped = unchanged = bitten = 0
    for f in sorted(EFFECTS.glob("*.glsl")):
        stage = stage_of(f.name)
        if stage is None:
            skipped += 1
            continue
        src = read_shader(f)
        if stage == "vert" and "locP" in src:  # 1.0.1 (item 73): skinned on the GPU as on Android, a bitten body's skin moved
            hard = "#define USE_HW_SKINNING\n#define Shader_Android_GPUSkinning 1\n" + src
            if compiles(hard, stage, f.stem + ".skin.orig")[0]:
                out = inject_vertex(hard)
                ok2, log = compiles(out, stage, f.stem + ".skin.vr")
                tested += 1
                bitten += ok2 and "vr_bitten(locP, vr_h)" in out
                if not ok2:
                    broken += 1
                    print(f"BROKEN by the injection (skinned): {f.name}\n{log}\n")
        ok, _ = compiles(src, stage, f.stem + ".orig")
        if not ok:
            skipped += 1  # needs the engine's own defines to compile at all
            continue
        out = sun_filter(inject_fragment(src)) if stage == "frag" else inject_vertex(src)
        if out == src:
            unchanged += 1
            continue
        tested += 1
        ok2, log = compiles(out, stage, f.stem + ".vr")
        if not ok2:
            broken += 1
            print(f"BROKEN by the injection: {f.name}\n{log}\n")
    print(f"{tested} shaders compiled before and after the injection, {broken} broken by it, {unchanged} left as they "
          f"are, {skipped} not compilable alone or not a stage")
    print(f"{bitten} of the 4 shaders that skin by locP take a bite out of a body")
    broken += bitten != 4
    pairs_bad = pair_check() + sun_check()
    sys.exit(1 if broken or pairs_bad else 0)


# 0.6.8: the programs the game draws his body with (effects.pak character_*.bdae, refl_fake_ssr_*.bdae name these pairs),
# both stages as the layer injects them, linked (the varying vr_cp of the cut of his head at the eyes: written by the
# vertex shader whenever the fragment shader reads it, of the same type), unskinned and skinned on the GPU as on Android.
PAIRS = (("character_vp", "character_fp"), ("silhouette_pass_vp", "silhouette_pass_fp"))
VARIANTS = ("", "#define USE_HW_SKINNING\n#define Shader_Android_GPUSkinning 1\n")


def pair_check():
    bad = linked = 0
    for vp, fp in PAIRS:
        for k, defs in enumerate(VARIANTS):
            vs = defs + read_shader(EFFECTS / (vp + ".glsl"))
            fs = defs + read_shader(EFFECTS / (fp + ".glsl"))
            vs2, fs2 = inject_vertex(vs), inject_fragment(fs)
            why = ""
            if "vr_cp" in fs2 and "vr_cp = vec4(vr_p.xyw, vr_eye_corr[2][0]);" not in vs2:
                why = "the fragment shader reads vr_cp, the vertex shader does not write it"
            elif "vr_cut" not in fs2:
                why = "the fragment shader has no cut"
            else:
                paths = []
                for text, stage in ((vs2, "vert"), (fs2, "frag")):
                    text = re.sub(r"[^\x00-\x7f]", " ", text)
                    if not text.lstrip().startswith("#version"):
                        text = "#version 100\n" + text
                    path = WORK / f"pair_{vp}_{k}.{stage}"
                    path.write_text(text, encoding="utf8", newline="\n")
                    paths.append(str(path))
                r = subprocess.run([str(GLSLANG), "-l"] + paths, capture_output=True, text=True)
                if r.returncode != 0:
                    why = (r.stdout + r.stderr).strip()
            if why:
                bad += 1
                print(f"BROKEN pair {vp} + {fp} (variant {k}): {why}")
            else:
                linked += 1
    print(f"{linked} of {len(PAIRS) * len(VARIANTS)} of his body's programs linked with the cut of his head at the eyes")
    return bad


if __name__ == "__main__":
    main()
