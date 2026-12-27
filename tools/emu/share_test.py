"""Two people on one console, with real key presses and the stylus: both choose and move,
the lower screen pauses and leaves the match.   python tools/emu/share_test.py"""
import sys, time
import dsemu, try_ as t

failed = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok: failed.append(what)


def digests(c, seconds=0.5):
    """How many different states the match goes through."""
    seen, end = set(), time.time() + seconds
    while time.time() < end: seen.add(t.probe(c)["digest"])
    return len(seen)


def moves(c):
    """Does the match go on? Both walk meanwhile: standing players change nothing."""
    c.down("RIGHT", "Y"); n = digests(c); c.up("RIGHT", "Y")
    return n > 3


with dsemu.Emu(gdb_port=6100) as e:
    c = e[0]
    while t.probe(c)["ticks"] < 3: time.sleep(0.2)
    ROW = lambda n: 38 + 24 * n                        # the middle of a menu's line on the lower screen
    c.tap("A"); time.sleep(1.5)
    for x in (97, 97, 159): c.touch(x, ROW(1)); time.sleep(0.3)   # the second player: a person; the third: nobody
    c.touch(60, ROW(0)); time.sleep(0.8)               # Start
    c.touch(128, ROW(1)); time.sleep(0.8)              # Single Game: Start
    for key in "LRL": c.tap(key); time.sleep(0.8)
    c.touch(128, ROW(0))                               # Start
    time.sleep(5)
    check(t.probe(c)["state"] == 5, "through the menus by stylus, both are ready, the match starts")
    check(moves(c), "the players move")
    c.shot("builds/shots/share0.png")
    c.touch(60, 182); time.sleep(0.3)
    c.shot("builds/shots/share1.png")
    check(not moves(c), "touching Pause pauses")
    c.touch(128, ROW(0)); time.sleep(0.3)
    check(moves(c), "Go On goes on")
    c.touch(200, 182); time.sleep(0.5)
    c.shot("builds/shots/share2.png")
    check(not moves(c), "touching Leave asks first")
    c.touch(200, ROW(0)); time.sleep(0.5)              # No
    check(moves(c), "No goes on")
    c.touch(200, 182); time.sleep(0.5)
    c.touch(60, ROW(0)); time.sleep(2)                 # Yes
    check(t.probe(c)["state"] == 1, "Yes leaves the match")
sys.exit(bool(failed))
