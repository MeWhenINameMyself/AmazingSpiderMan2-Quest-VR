"""Check v1.10 model choices, progression and non-invasive save observation."""
from pathlib import Path
import re
root = Path(__file__).resolve().parents[1]
native = root / "src/native"
java = next((root / "src/java").rglob("GameHooks.java"))
guest = (native / "game/guest.cpp").read_text()
overlay = (native / "vr/overlay.cpp").read_text()
vr = (native / "vr/tasm2vr.cpp").read_text()
wrap = (native / "core/wrap.cpp").read_text()
hooks = java.read_text()
# 1.0.1: the suits' web table lives in vr/web_colour.h (kSuitWebs), read by guest.cpp's silk*.bdae hook and the suit worn
web_colour = (native / "vr/web_colour.h").read_text()
models = dict(re.findall(r'"(silk\w*\.bdae)", 0x([a-f0-9]{6})', guest + web_colour))
assert "for (const auto& m : kSuitWebs)" in guest, "guest.cpp's silk hook must read the shared table"
assert models == {"silk" + suffix + ".bdae": rgb for suffix, rgb in [
    ("", "ffffff"), ("_bagman", "74d0ff"), ("_bigtime", "eeffac"), ("_endofearth", "762f2f"),
    ("_future", "ffffff"), ("_iron", "ffd79d"), ("_milesmorales", "fff8a5"),
    ("_modenscarlet", "ff0000"), ("_symbiote", "161640")]}
assert guest.index("model_load(cpu)") < guest.index("silk.exchange(")
assert "ov.silk_rgb = guest::silk_rgb()" in vr
assert "frame.silk_rgb" in overlay and "vec3(lit) * u_silk" in overlay
assert 'bool unlock_all = false;' in (native / "vr/settings.h").read_text()
assert 'b("unlock_all", s.unlock_all)' in (native / "vr/settings.cpp").read_text()
assert wrap.index("settings_load();") < wrap.index('setenv("DEBUG_ASM2_COSTUMES", g_settings.unlock_all ? "1" : "0"') < wrap.index("host_open(")
assert "UNLOCK_ALL, SUIT_WEBS" in java.with_name("Options.java").read_text()
observer = hooks[hooks.index("private static synchronized void watchSaves"):hooks.index("public static void onCreate")]
for part in ['".sav"', '".dat"', '"freshsave"', 'CLOSE_WRITE', 'CLOSE_NOWRITE', 'MOVED_TO', 'f.length()']:
    assert part in observer
assert not any(k in observer for k in ['.delete(', 'renameTo(', 'OutputStream', 'InputStream'])
assert "watchSaves(app.getExternalFilesDir(null))" in hooks and "watchSaves(app.getFilesDir())" in hooks
print("PASS  nine Revived models, stereo tint, earned suits on fresh settings, read-only save observers")
