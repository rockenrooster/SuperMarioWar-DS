"""Plays by touch: from the title into a match, moves, pauses, leaves, browses maps.
  python tools/android/touch_test.py <serial>        pictures in builds/shots/touch_*.png"""
import subprocess, sys, time
from app import ADB, App, ROOT

a, failed = App(sys.argv[1]), []
(ROOT / "builds/shots").mkdir(parents=True, exist_ok=True)


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok: failed.append(what)


def page(): return a.run("page")[-1]
def places():
    """What can be touched now, by its value: the app tells (pixels)."""
    return {l.split()[1]: tuple(map(int, l.split()[2:4])) for l in a.run("places") if l.startswith("place ")}
def tap(value, wait=0.5):
    p = places()
    if value not in p: check(False, f"nothing to touch for {value}: {page()}"); return
    a.touch(*p[value]); time.sleep(wait)
def hold(name, ms):                                    # a control of the match, in the background
    x, y = places()[name]
    return subprocess.Popen([str(ADB), "-s", a.serial, "shell", "input", "swipe", str(x), str(y), str(x), str(y), str(ms)])
def at(): return [tuple(map(float, l.split()[2:])) for l in a.run("where") if l.startswith("player")]


a.stop(); a.start(); time.sleep(5)
s = a.shot(); check(s.width > s.height, "it is sideways, however the phone is held"); a.touch(s.width // 2, s.height // 2); time.sleep(1.5)
check("Quick Game" in page(), "touching the title opens the main menu")
a.run("reset 1"); time.sleep(0.5)
tap("c0"); check("Choose a Match" in page(), "Start")
tap("c1"); check("Teams" in page(), "Single Game")
before = page(); tap("r0"); check(page() != before, "the arrow chooses another character")
tap("c0"); check("Ready" in page(), "Ready")
tap("A"); check("Single Game" in page(), "Go on")
before = page(); tap("r3"); check(page() != before, "the arrow chooses another map")
p = places(); a.shot(ROOT / f"builds/shots/touch_menu.png")
tap("c6", 1); check("Maps 1/" in page(), "the pictures of the maps")
tap("r0"); check("Maps 2/" in page(), "the next page")
a.shot(ROOT / f"builds/shots/touch_maps.png")
a.adb("shell", "input", "keyevent", "BACK"); time.sleep(0.5); check("Single Game" in page(), "Back goes back")
a.run("reset 1 match 0 100 1000 1 run 200"); time.sleep(0.3)   # alone in the arena: nobody pushes
x = at()[0][0]; h = hold("right", 600); time.sleep(0.35); a.shot(ROOT / f"builds/shots/touch_right.png"); h.wait()
moved = at()[0][0] - x; check(moved > 20, f"the pad walks right ({moved:.0f})")
x = at()[0][0]; hold("left", 600).wait(); check(at()[0][0] < x - 20, "and left")
time.sleep(0.6); y = at()[0][1]; h = hold("jump", 400); low = min(at()[0][1] for _ in range(3)); h.wait(); check(low < y - 15, f"Jump jumps ({y - low:.0f})")
time.sleep(1); tap("pause"); check("Pause" in page(), "Pause")
a.shot(ROOT / f"builds/shots/touch_pause.png")
tap("c0"); check(page() == "page none", "Go On")
a.adb("shell", "input", "keyevent", "BACK"); time.sleep(0.5); check("Pause" in page(), "Back pauses")
tap("c1"); check("Leave the Match?" in page(), "leaving asks first")
tap("c0", 1); check("Quick Game" in page() or "Single Game" in page(), "Yes leaves the match")
a.run("match 0 100 1222 1 run 100"); a.adb("shell", "input", "keyevent", "HOME"); time.sleep(1.5)
a.adb("shell", "am", "start", "-n", f"{'/'.join(__import__('app').ACTIVITY.split('/'))}"); time.sleep(1.5)
check("Pause" in page(), "leaving the app pauses the match")
sys.exit(bool(failed))
