"""Helpers for testing the Android version (debug build) on an emulator or a phone.

  python tools/android/app.py <serial> install|start|stop|log|shot <file.png>|run "<commands>"
Commands as in src/android/Main.cpp: press A 4, tap 3 0, run 60, match 0 100 2222 1, state, page, reset 1, sweep ..."""
import os, re, struct, subprocess, sys, time
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ADB = Path(os.environ.get("ANDROID_HOME") or Path(os.environ["LOCALAPPDATA"]) / "Android/Sdk") / "platform-tools/adb.exe"
APP = "dev.supermariowar.game.debug"
ACTIVITY = f"{APP}/dev.supermariowar.game.MainActivity"


class App:
    def __init__(self, serial): self.serial = serial

    def adb(self, *a, binary=False, check=True):
        r = subprocess.run([str(ADB), "-s", self.serial, *map(str, a)], capture_output=True)
        if check and r.returncode: raise SystemExit(f"adb {a}: {(r.stderr or r.stdout).decode(errors='replace')[-600:]}")
        return r.stdout if binary else r.stdout.decode(errors="replace")

    def install(self, apk=ROOT / "builds/SuperMarioWar-debug.apk"): return self.adb("install", "-r", "-t", apk)

    def start(self, **extra):
        words = [w for k, v in extra.items() for w in ("--es", k, f"'{v}'")]
        self.adb("shell", "am", "start", "-W", "-n", ACTIVITY, *words)

    def stop(self): self.adb("shell", "am", "force-stop", APP)

    def pid(self): return self.adb("shell", "pidof", APP, check=False).strip()

    def log(self, lines=4000):
        """Only this app's own lines."""
        pid = self.pid()
        return self.adb("logcat", "-d", "-v", "epoch", "-t", lines, "--pid", pid) if pid else ""

    def run(self, words, seconds=60):
        """Runs commands in the game; the lines they wrote. One tick after the other, as fast as it can."""
        mark = f"mark{time.time_ns()}"
        self.adb("shell", "am", "broadcast", "-a", "dev.supermariowar.TEST", "-p", APP, "--es", "run", f"'{words} {mark}'")
        end = time.time() + seconds
        while time.time() < end:
            out = [l.split("smw     : ", 1)[1] for l in self.log().splitlines() if "smw     : " in l]
            if any(mark in l for l in out):
                at = next(i for i, l in enumerate(out) if mark in l)
                if "done" in out[at:]:
                    first = max([i for i, l in enumerate(out[:at]) if l == "done"], default=-1) + 1
                    return out[first:at]
            if not self.pid(): raise SystemExit("the app has stopped")
            time.sleep(0.2)
        raise SystemExit("no answer")

    def shot(self, file=None):
        """What the window shows."""
        import io
        im = Image.open(io.BytesIO(self.adb("exec-out", "screencap", "-p", binary=True))).convert("RGB")
        if file: im.save(file)
        return im

    def game(self, words, file=None):
        """The game's own picture after these commands, at 640 x 480."""
        self.run(f"{words} game /data/data/{APP}/files/game.raw")
        raw = self.adb("exec-out", "run-as", APP, "cat", "files/game.raw", binary=True)
        w, h, _ = struct.unpack("<3i", raw[:12])
        im = Image.frombytes("RGBA", (w, h), raw[12:]).convert("RGB")
        if file: im.save(file)
        return im

    def touch(self, x, y): self.adb("shell", "input", "tap", int(x), int(y))


if __name__ == "__main__":
    app, what, rest = App(sys.argv[1]), sys.argv[2], sys.argv[3:]
    if what == "shot": app.shot(rest[0])
    elif what == "run": print("\n".join(app.run(rest[0])))
    elif what == "log": print(app.log())
    else: print(getattr(app, what)() or "")
