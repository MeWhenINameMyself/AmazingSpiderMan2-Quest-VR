# 1.0.2 HIS WEB IS HEARD AT THE TRIGGER (the owner's 1.0.1 test: "as soon as I shoot the web, like and I click trigger, I should
# hear it, but it still doesn't seem to be synced up"). Measured on his video against the game's own recordings: every web sound
# asked for at the trigger was heard 340 to 1000 ms later (median 650), for the game's sound engine loads the recording out of
# audio.bin and hands it on in its own time; a sound the port plays itself is heard 8 to 21 ms after it is asked for.
# So the game's own recordings (its events ev_mc_web_fly and ev_mc_web_shot, five each) are taken out of the player's own game
# data while the APK is built, and WebSound.java plays them. Nothing in them is changed but the silence before the shot.
# Usage: python -I tools/web_sounds.py <the base APK> <folder>    (needs ffmpeg: on the PATH, FFMPEG, or pip's imageio-ffmpeg)
import array
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import obb  # noqa: E402

RATE = 48000  # the headset's own, stereo, 16 bits: Android's quick way takes nothing else
NAMES = ["web_%s_%d" % (kind, i) for kind in ("fly", "shot") for i in range(1, 6)]
FOLDER = "soundpack/SFX/main_character/web/"


def ffmpeg():
    for p in (os.environ.get("FFMPEG"), shutil.which("ffmpeg")):
        if p and Path(p).is_file():
            return p
    for base in [Path(p) for p in sys.path] + [Path(os.environ.get("APPDATA", "")) / ("Python/Python3%d/site-packages" % sys.version_info[1])]:
        for p in sorted(base.glob("imageio_ffmpeg/binaries/ffmpeg*")):
            if p.is_file() and p.suffix in (".exe", ""):
                return str(p)
    sys.exit("web_sounds: no ffmpeg found (put it on the PATH, or set FFMPEG, or: pip install imageio-ffmpeg)")


def from_the_shot(pcm):
    """Stereo 16-bit samples from 2 ms before the shot is heard: the quiet lead (up to 55 ms) left out, eased in."""
    a = array.array("h")
    a.frombytes(pcm)
    step = 2 * RATE // 500  # 2 ms of both ears
    loud = [sum(v * v for v in a[i:i + step]) for i in range(0, len(a) - step, step)]
    first = next(i for i, v in enumerate(loud) if v >= 0.0064 * max(loud))  # (8 % of the loudest)
    a = a[max(0, first - 1) * step:]
    if first > 1:
        for i in range(step):
            a[i] = a[i] * (i // 2) // (step // 2)
    return a.tobytes(), max(0, first - 1) * 2


def main():
    apk, out = Path(sys.argv[1]), Path(sys.argv[2])
    tool = ffmpeg()
    out.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(apk) as z, z.open("assets/obb/main.obb") as f:
        _, entries = obb.entries_of(f)
        e = [e for e in entries if e["name"] == "audio.bin"]
        if len(e) != 1 or e[0]["method"] != 0:
            sys.exit("web_sounds: the game's audio.bin is not where it was")
        with zipfile.ZipFile(Part(f, obb.data_offset(f, e[0]["lho"]), e[0]["csize"])) as sounds:
            for name in NAMES:
                mpc = sounds.read(FOLDER + "sfx_" + name[:-1] + "0" + name[-1] + ".mpc")
                r = subprocess.run([tool, "-v", "error", "-f", "mpc8", "-i", "pipe:0", "-ac", "2", "-ar", str(RATE), "-f", "s16le", "pipe:1"], input=mpc, capture_output=True)
                if r.returncode or len(r.stdout) < RATE:
                    sys.exit("web_sounds: %s could not be read: %s" % (name, r.stderr.decode(errors="replace")[:300]))
                pcm, cut = from_the_shot(r.stdout)
                (out / (name + ".pcm")).write_bytes(pcm)
                print("web_sounds: %s %.2f s, %d ms of silence before it left out" % (name, len(pcm) / 4 / RATE, cut))


class Part:
    """A stretch of an open file, as a file."""

    def __init__(self, f, start, size):
        self.f, self.start, self.size, self.at = f, start, size, 0

    def seekable(self):
        return True

    def tell(self):
        return self.at

    def seek(self, to, whence=0):
        self.at = to + (0 if whence == 0 else self.at if whence == 1 else self.size)
        return self.at

    def read(self, n=-1):
        n = self.size - self.at if n is None or n < 0 else min(n, self.size - self.at)
        self.f.seek(self.start + self.at)
        d = self.f.read(max(0, n))
        self.at += len(d)
        return d


if __name__ == "__main__":
    main()
