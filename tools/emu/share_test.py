"""Two people on one console, with real key presses and the stylus: both choose and move,
the lower screen pauses and leaves the match.   python tools/emu/share_test.py"""
import struct, sys, time
import dsemu, try_ as t

failed = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok: failed.append(what)


def box(c, path):
    """The green box in the middle, of the pause and of "Exit Game"?"""
    im = c.shot(path)
    return sum(p[1] > 90 and p[0] < 80 and p[2] < 60 for p in (im.getpixel((x, 78)) for x in range(98, 158))) > 40


def digests(c, seconds=0.5):
    """How many different states the match goes through."""
    seen, end = set(), time.time() + seconds
    while time.time() < end: seen.add(t.probe(c)["digest"])
    return len(seen)


with dsemu.Emu(gdb_port=6100) as e:
    c = e[0]
    while t.probe(c)["ticks"] < 3: time.sleep(0.2)
    c.tap("A"); time.sleep(1.5)
    for key in ("A", "A", "L", "R", "L", "A", "A"): c.tap(key); time.sleep(0.8)
    time.sleep(5)
    check(t.probe(c)["state"] == 5, "both are ready, the match starts")
    c.down("RIGHT", "Y"); moving = digests(c); c.up("RIGHT", "Y")
    check(moving > 3, "the players move")
    c.shot("builds/shots/share0.png")
    c.touch(60, 180); time.sleep(0.3)
    check(box(c, "builds/shots/share1.png"), "touching the left half pauses")
    c.touch(60, 180); time.sleep(0.3)
    c.down("RIGHT", "Y"); moving = digests(c); c.up("RIGHT", "Y")
    check(moving > 3 and not box(c, "builds/shots/share3.png"), "and goes on")
    c.touch(200, 180); time.sleep(0.5)
    check(box(c, "builds/shots/share2.png"), "touching the right half asks whether to leave")
    c.tap("LEFT"); time.sleep(0.3); c.tap("A"); time.sleep(2)
    check(t.probe(c)["state"] == 1, "and leaves the match")
sys.exit(bool(failed))
