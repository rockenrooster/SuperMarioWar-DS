"""The rules on Android are those of the PC build: every map, all 28 modes in turn, four computer
players; then random sessions through the menus. Both must end in the same state.
  python tools/android/rules_test.py <serial> [every nth map]"""
import random, subprocess, sys, time
from app import App, ROOT

a, step = App(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 1
PC = [str(ROOT / "builds/host/smw.exe"), str(ROOT / "builds/data")]
failed = 0
start = time.time()
pc = subprocess.Popen(PC + ["sweep", "0", str(step), "400"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
theirs = {}
for first in range(0, 504, 24 * step):                 # in portions: the log is short
    for l in a.run(f"sweep {first} {step} 400 {24 * step}", 240):
        w = l.split()
        if w[0] == "sweep": theirs[int(w[1])] = w[3]
mine = {int(l.split()[0]): l.split()[2] for l in pc.communicate()[0].splitlines()}
differ = [m for m in mine if theirs.get(m) != mine[m]]
print(f"{'FAIL' if differ else 'ok  '}  {len(mine)} maps, {len(differ)} differ {differ[:8]}  ({time.time() - start:.0f} s)", flush=True)
failed += bool(differ)

KEYS = "u" * 3 + "d" * 5 + "r" * 4 + "l" * 2 + "A" * 7 + "B" + "X" + "S" + "L" * 2 + "R" * 2
differ, start = [], time.time()
for seed in range(12):
    r = random.Random(seed)
    words = ["reset", str(seed + 1), "run", "3"]
    if seed % 4: words += "press A run 5 press u".split() + ["press", "r"] * (seed % 4) + "run 5 press d".split() + ["press", "r"] * seed + "press d press A run 5".split()
    for _ in range(150):
        words += ["press", r.choice(KEYS), "4"] if r.random() > 0.15 else ["tap", str(r.randint(0, 5)), str(r.choice((0, 0, 1, 2)))]
        if r.random() < 0.15: words += ["run", str(r.randint(20, 240))]
    pc = subprocess.run(PC + words + ["state"], capture_output=True, text=True).stdout.split()[-1]
    got = a.run(" ".join(words) + " state", 120)[-1].split()[-1]
    if got != pc: differ.append(seed)
print(f"{'FAIL' if differ else 'ok  '}  12 sessions through the menus, {len(differ)} differ {differ}  ({time.time() - start:.0f} s)")
failed += bool(differ)
sys.exit(failed)
