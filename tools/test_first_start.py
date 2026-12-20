# 1.0.0: the launcher's first start shows one window at a time: a short welcome on a fresh install (not the
# What's new list written for owners of the version before), and Android's music question only on a start without it
from pathlib import Path
import re, sys
root=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1]
ui=next((root/"src/java").rglob("LauncherActivity.java")).read_text(encoding="utf8")
on=ui[ui.index("protected void onCreate("):]
on=on[:on.index("\n    }")]
assert re.search(r"if \(!showWhatsNewOnce\(\)\) \{\s*askMusicOnce\(\);\s*\}", on), "music question stacked over What's new"
assert "private boolean showWhatsNewOnce()" in ui and "before.isEmpty()" in ui and "welcomeText()" in ui
w=ui[ui.index("static String welcomeText()"):]
w=w[:w.index("\n    }")]
assert "Restore from Downloads" in w and "Play" in w
print("PASS first start: welcome on a fresh install, one window at a time, music asked on a later start or on use")
