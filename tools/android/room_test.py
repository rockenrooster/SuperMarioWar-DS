"""Two emulated phones in a wireless room: they find each other, play in lockstep, one leaves.
Emulators do not reach each other, so each sends to a port of this PC that leads to the other one.
  python tools/android/room_test.py <emulator serial> <emulator serial>"""
import sys, time
from concurrent.futures import ThreadPoolExecutor
from app import App, ROOT

a, b = App(sys.argv[1]), App(sys.argv[2])
failed, STEPS = [], ["Off", "Choose", "Host", "Join", "Settings", "Playing", "Ended", "Connected"]
both = ThreadPoolExecutor(2)


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok: failed.append(what)


def places(c): return {l.split()[1]: tuple(map(int, l.split()[2:4])) for l in c.run("places") if l.startswith("place ")}
def tap(c, value, wait=0.6):
    p = places(c)
    if value not in p: check(False, f"nothing to touch for {value}: {c.run('page')[-1]}"); return
    c.touch(*p[value]); time.sleep(wait)
def step(c): return STEPS[int(c.run("room")[0].split()[1])]
def wait(c, what, seconds=15):
    end = time.time() + seconds
    while time.time() < end:
        if step(c) == what: return True
        time.sleep(0.2)
    return False
def states(c): return {int(l.split()[1]): l.split()[2] for l in c.run("room") if l.startswith("tick")}


for c, own, other in ((a, 5701, 5702), (b, 5702, 5701)):
    c.adb("emu", "redir", "add", f"udp:{own}:24893", check=False)
    c.stop(); c.start(peer=f"10.0.2.2:{other}:24893")
time.sleep(6)
for c in (a, b):
    c.run("reset 1"); time.sleep(0.5)
    tap(c, "c6")                                       # Wireless Play
check(step(a) == step(b) == "Choose", "the main menu opens the wireless room")
a.shot(ROOT / "builds/shots/room_choose.png")
tap(a, "m512"); a.shot(ROOT / "builds/shots/room_host.png")
tap(b, "m256")
check(wait(a, "Connected") and wait(b, "Connected"), "they find each other and both say so")
a.shot(ROOT / "builds/shots/room_a.png"); b.shot(ROOT / "builds/shots/room_b.png")
tap(a, "m1"); check(step(a) == "Connected", "it waits until both go on")
tap(b, "m1"); check(wait(a, "Playing") and wait(b, "Playing"), "then the linked main menu comes")
print("     ", a.run("page")[-1]); print("     ", b.run("page")[-1])
for c, what in ((a, "c0"), (a, "c1"), (a, "c0"), (b, "c1"), (b, "A"), (b, "c0")): tap(c, what, 1)
time.sleep(5)
check(a.run("page")[-1] == b.run("page")[-1] == "page none", "both are in the match")
a.shot(ROOT / "builds/shots/room_match_a.png"); b.shot(ROOT / "builds/shots/room_match_b.png")
pa, pb, end = places(a), places(b), time.time() + 20
n = 0
while time.time() < end:
    n += 1
    list(both.map(lambda x: x[0].adb("shell", "input", "swipe", *x[1], *x[1], 250), ((a, pa[("right", "jump", "left")[n % 3]]), (b, pb[("jump", "left", "right")[n % 3]]))))
sa, sb = states(a), states(b)
same = [t for t in sa if t in sb]
check(len(same) >= 15 and all(sa[t] == sb[t] for t in same) and len(set(sa.values())) > 10, f"in lockstep: {len(same)} states compared up to tick {max(sa)}, all the same; {a.run('room')[0]}")
b.adb("shell", "input", "keyevent", "BACK"); time.sleep(1)
print("     ", a.run("page")[-1]); check("paused" in a.run("page")[-1], "one pauses, the other sees who")
tap(b, "c1"); tap(b, "c0", 1.5)
check("left the match" in a.run("page")[-1], "one leaves the match: " + a.run("page")[-1][-40:])
b.stop()
check(wait(a, "Ended", 60), "the other phone stops: this one says so")
a.shot(ROOT / "builds/shots/room_ended.png")
tap(a, "m1", 1.5); check(step(a) == "Off" and "Wireless Play" in a.run("page")[-1], "and goes on alone")
sys.exit(bool(failed))
