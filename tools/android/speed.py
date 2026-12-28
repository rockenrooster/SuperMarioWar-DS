"""How evenly the frames reach the screen: the times between them from SurfaceFlinger, in a match with four
computer players on several maps.   python tools/android/speed.py <serial> [map mode ...]"""
import sys, time
from app import App

a = App(sys.argv[1])
cases = [int(x) for x in sys.argv[2:]] or [100, 0, 44, 7, 122, 3, 270, 7, 321, 22]
layer = next(l for l in a.adb("shell", "dumpsys", "SurfaceFlinger", "--list").splitlines() if "SurfaceView" in l and a.pid() and "supermariowar" in l and "Background" not in l and "Bounds" not in l)
for m, mode in zip(cases[::2], cases[1::2]):
    a.run(f"match {mode} {m} 2222 {m + 1} run 60 speed")
    gaps, seen, end = [], set(), time.time() + 9
    while time.time() < end:
        time.sleep(1.5)
        rows = [l.split() for l in a.adb("shell", f"dumpsys SurfaceFlinger --latency '{layer}'").splitlines()[1:]]
        t = [int(r[1]) for r in rows if len(r) == 3 and 0 < int(r[1]) < 1 << 62]
        gaps += [(y - x) / 1e6 for x, y in zip(t, t[1:]) if y not in seen]
        seen |= set(t)
    gaps.sort()
    n = len(gaps)
    print(f"map {m:3} mode {mode:2}: {n} frames, {1000 * n / sum(gaps):.1f} a second, p95 {gaps[int(n * .95)]:.1f} ms, p99 {gaps[int(n * .99)]:.1f} ms, late {sum(g > 25 for g in gaps)}; in the app: {"; ".join(l[6:] for l in a.run("speed"))}", flush=True)
