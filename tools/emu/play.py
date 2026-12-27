"""Open the game in the accurate melonDS build to play it yourself, with sound.

  python tools/emu/play.py          one console
  python tools/emu/play.py --two    two linked consoles (wireless)

Keys: arrows, X = A, Z = B, S = X, A = Y, Q = L, W = R, Enter = START, Right Shift = SELECT.
"""
import argparse, os, subprocess
import dsemu

PLAY_KEYS = {"A": 88, "B": 90, "X": 83, "Y": 65, "L": 81, "R": 87, "START": 16777220, "SELECT": -2130706400,
             "UP": 16777235, "DOWN": 16777237, "LEFT": 16777234, "RIGHT": 16777236}

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("--two", action="store_true")
a = ap.parse_args()
n = 2 if a.two else 1
exe = dsemu.install(a.two)
dsemu.KEYSETS = [{k: (0, v) for k, v in PLAY_KEYS.items()}] * 2
cfg = exe.parent / "melonDS.toml"
if not cfg.exists():                                   # later runs keep your own settings
    text = dsemu.config(n, 4900, True, 60.0, volume=256)
    cfg.write_text(text.replace("Enabled = true\n[Instance0.Gdb.ARM9]", "Enabled = false\n[Instance0.Gdb.ARM9]")
                   .replace("Enabled = true\n[Instance1.Gdb.ARM9]", "Enabled = false\n[Instance1.Gdb.ARM9]"))
subprocess.Popen([str(exe), str(dsemu.ROOT / "SuperMarioWar.nds")], cwd=exe.parent, env=dict(os.environ, MELONDS_MP_INSTANCES=str(n)))
