"""Two linked consoles: both restart, then run menus and matches in lockstep.
  python tools/emu/wireless_test.py [seconds of play]
Real key presses in real time: run it alone, not next to other emulators."""
import random, struct, sys, time
import dsemu, try_ as t

STEPS = ["Off", "Choose", "Host", "Join", "Settings", "Playing", "Ended"]
failed = []


def link(c):
    tick, step, stalls = struct.unpack("<3I", c.peek("gProbe", 12, 112))
    return tick, STEPS[step], stalls


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok: failed.append(what)


def wait(c, step, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        if link(c)[1] == step: return True
        time.sleep(0.1)
    return False


def same(a, b):
    """The digests of the ticks that both consoles have, of the last thousand."""
    ta, tb = link(a)[0], link(b)[0]
    da, db = (struct.unpack("<1024I", c.peek("gTrace", 4096)) for c in (a, b))
    ticks = range(max(ta, tb) - 900, min(ta, tb))
    return sum(da[n & 1023] != db[n & 1023] for n in ticks if n > 0), min(ta, tb)


def linked(e):
    """Both consoles from the title into the linked main menu."""
    a, b = e[0], e[1]
    for c in (a, b):
        while t.probe(c)["ticks"] < 3: time.sleep(0.2)
    for c in (a, b):                                   # title, then "Wireless Play"
        c.tap("A"); time.sleep(1.5)
        c.tap("DOWN"); c.tap("DOWN"); c.tap("A"); time.sleep(0.3)
    check(wait(a, "Choose") and wait(b, "Choose"), "the main menu opens the wireless room")
    a.tap("A")
    b.tap("DOWN"); b.tap("A")
    check(wait(a, "Playing", 30) and wait(b, "Playing", 30), "the consoles find each other and restart together")
    time.sleep(1)
    return a, b


def play(a, b, seconds, keys, what):
    r = random.Random(5)
    first, end = same(a, b)[1], time.time() + seconds
    while time.time() < end:
        for c in (a, b): c.tap(r.choice(keys), hold=r.uniform(0.05, 0.3), after=0)
    bad, tick = same(a, b)
    check(tick - first > 60 * seconds * 0.5 and not bad, f"{what}: {tick - first} frames in lockstep, {bad} of the last 900 differ; stalls {link(a)[2]} and {link(b)[2]}")
    check(link(a)[1] == link(b)[1] == "Playing", "still linked")
    check(all(t.probe(c)["state"] == GAME for c in (a, b)), "both are in the match")


GAME = 5                                               # AppState::Game


def main():
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 40
    with dsemu.Emu(consoles=2, gdb_port=6000) as e:
        a, b = linked(e)
        # Start, Start, both players choose, match
        for c, key in ((a, "A"), (a, "A"), (a, "A"), (b, "RIGHT"), (b, "A"), (a, "A"), (a, "A")):
            c.tap(key); time.sleep(0.7)
        time.sleep(5)
        play(a, b, seconds, ["LEFT", "RIGHT", "A", "A", "X"], "one player each")
        a.shot("builds/shots/w0.png"); b.shot("builds/shots/w1.png")
        a.tap("SELECT"); time.sleep(0.5)
        if t.probe(a)["state"] == GAME: a.tap("LEFT"); time.sleep(0.3); a.tap("A")   # it asks first, unless the match is over
        time.sleep(3)
        check(all(t.probe(c)["state"] != GAME for c in (a, b)) and link(b)[1] == "Playing", "one leaves the match: both are in the menu, still linked")
    with dsemu.Emu(consoles=2, gdb_port=6040) as e:
        a, b = linked(e)
        # Players: all four human; then two on each console choose with L and R
        for key in "DOWN RIGHT RIGHT A A RIGHT A UP LEFT A A".split(): a.tap(key); time.sleep(0.3)
        time.sleep(0.5)
        for c in (a, b):
            for key in "LR": c.tap(key); time.sleep(0.4)
        time.sleep(1)
        for key in "LAA": a.tap(key); time.sleep(0.8)      # L: everybody is ready; then start
        time.sleep(5)
        play(a, b, seconds / 2, ["LEFT", "RIGHT", "UP", "Y", "A", "X", "L", "R"], "two players each")
        a.shot("builds/shots/w2.png"); b.shot("builds/shots/w3.png")
        b.gdb.halt()                                   # as if switched off
        check(wait(a, "Ended", 15), "the other console stops: this one says so")
        a.shot("builds/shots/w4.png")
        a.tap("A"); time.sleep(1)
        tick = t.probe(a)["ticks"]; time.sleep(1)
        check(t.probe(a)["ticks"] > tick and link(a)[1] == "Off", "and goes on alone")   # w5.png: at the main menu
        a.shot("builds/shots/w5.png")
    sys.exit(bool(failed))


main()
