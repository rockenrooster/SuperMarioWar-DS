"""Two linked consoles: both restart, then run menus and matches in lockstep.
  python tools/emu/wireless_test.py [seconds of play]
Real key presses. Pauses are counted in the consoles' frames, so a slow PC only makes it slower."""
import random, struct, sys, time
import dsemu, try_ as t

STEPS = ["Off", "Choose", "Host", "Join", "Settings", "Playing", "Ended", "Connected"]
failed = []


def link(c):
    tick, step, stalls = struct.unpack("<3I", c.peek("gProbe", 12, 112))
    return tick, STEPS[step], stalls


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok: failed.append(what)


def rest(c, seconds):
    """Of the console's own time."""
    # While linked its time is the lockstep's: a button that comes and goes while it waits is not seen
    def now():
        tick, step, _ = link(c)
        return (step, tick) if tick else (step, t.probe(c)["frames"])
    left, last, limit = seconds * 60, now(), time.time() + 20 + seconds * 5
    while left > 0 and time.time() < limit:
        time.sleep(0.05)
        at = now()
        if at[0] == last[0]: left -= at[1] - last[1]
        last = at


def tap(c, key, after=0.3):
    c.tap(key, hold=0.12, after=0)                     # no gdb in between: a late answer holds the button, and it repeats
    rest(c, after)


def wait(c, step, seconds=20):
    end, limit = t.probe(c)["frames"] + seconds * 60, time.time() + 20 + seconds * 5
    while t.probe(c)["frames"] < end and time.time() < limit:
        if link(c)[1] == step: return True
        time.sleep(0.05)
    return link(c)[1] == step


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
        tap(c, "A", 1.5)
        tap(c, "DOWN"); tap(c, "DOWN"); tap(c, "A", 0.3)
    check(wait(a, "Choose") and wait(b, "Choose"), "the main menu opens the wireless room")
    tap(a, "A")
    tap(b, "DOWN"); tap(b, "A")
    check(wait(a, "Connected", 30) and wait(b, "Connected", 30), "the consoles find each other, restart together and both say so")
    rest(a, 0.5)
    a.shot("builds/shots/w_connected0.png"); b.shot("builds/shots/w_connected1.png")
    tap(a, "A", 1)
    check(link(a)[1] == link(b)[1] == "Connected", "nobody misses it: the game waits until both go on")
    tap(b, "A")
    check(wait(a, "Playing", 5) and wait(b, "Playing", 5), "then the linked main menu comes")
    rest(a, 1)
    check(all(t.probe(c)["state"] == MENU for c in (a, b)), "and does not get the button that was pressed for it")
    return a, b


def play(a, b, seconds, keys, what):
    r = random.Random(5)
    first, end, limit = same(a, b)[1], t.probe(a)["frames"] + seconds * 60, time.time() + 20 + seconds * 5
    while t.probe(a)["frames"] < end and time.time() < limit:
        for c in (a, b): c.tap(r.choice(keys), hold=r.uniform(0.05, 0.3), after=0)
    bad, tick = same(a, b)
    check(tick - first > 60 * seconds * 0.5 and not bad, f"{what}: {tick - first} frames in lockstep, {bad} of the last 900 differ; stalls {link(a)[2]} and {link(b)[2]}")
    check(link(a)[1] == link(b)[1] == "Playing", "still linked")
    check(all(t.probe(c)["state"] == GAME for c in (a, b)), "both are in the match")


MENU, GAME = 1, 5                                      # AppState


def leave(a, b):
    """From the menu of the match to the main menu; b leaves the room, after thinking twice."""
    for _ in range(4): tap(a, "B", 0.6)              # the first takes "Ready" back
    a.shot("builds/shots/w_linked0.png"); b.shot("builds/shots/w_linked1.png")
    for key in ("DOWN", "DOWN", "A", "A"): tap(b, key, 0.4)
    check(link(a)[1] == link(b)[1] == "Playing", "leaving the room asks first")
    for key in ("A", "LEFT", "A"): tap(b, key, 0.4)
    check(wait(a, "Ended", 10) and wait(b, "Ended", 10), "one leaves the room: both are told")
    rest(a, 1.5)
    a.shot("builds/shots/w_left0.png"); b.shot("builds/shots/w_left1.png")
    for c in (a, b): tap(c, "A")
    check(wait(a, "Off", 5) and wait(b, "Off", 5), "and both go on alone")


def main():
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 40
    with dsemu.Emu(consoles=2, gdb_port=6000) as e:
        a, b = linked(e)
        # Start, Start, both players choose, match
        for c, key in ((a, "A"), (a, "A"), (a, "A"), (b, "RIGHT"), (b, "A"), (a, "A"), (a, "A")):
            tap(c, key, 0.7)
        rest(a, 5)
        play(a, b, seconds, ["LEFT", "RIGHT", "A", "A", "X"], "one player each")
        a.shot("builds/shots/w0.png"); b.shot("builds/shots/w1.png")
        tap(a, "SELECT", 0.5)
        if t.probe(a)["state"] == GAME: tap(a, "LEFT", 0.3); tap(a, "A")   # it asks first, unless the match is over
        rest(a, 3)
        check(all(t.probe(c)["state"] != GAME for c in (a, b)) and link(b)[1] == "Playing", "one leaves the match: both are in the menu, still linked")
        leave(a, b)
    with dsemu.Emu(consoles=2, gdb_port=6040) as e:
        a, b = linked(e)
        # Players: all four human; then two on each console choose with L and R
        for key in "DOWN RIGHT RIGHT A A RIGHT A UP LEFT A A".split(): tap(a, key, 0.3)
        rest(a, 0.5)
        for c in (a, b):
            for key in "LR": tap(c, key, 0.4)
        rest(a, 1)
        for key in "LAA": tap(a, key, 0.8)      # L: everybody is ready; then start
        rest(a, 5)
        play(a, b, seconds / 2, ["LEFT", "RIGHT", "UP", "Y", "A", "X", "L", "R"], "two players each")
        a.shot("builds/shots/w2.png"); b.shot("builds/shots/w3.png")
        b.gdb.halt()                                   # as if switched off
        check(wait(a, "Ended", 15), "the other console stops: this one says so")
        a.shot("builds/shots/w4.png")
        tap(a, "A", 1)
        tick = t.probe(a)["ticks"]; rest(a, 1)
        check(t.probe(a)["ticks"] > tick and link(a)[1] == "Off", "and goes on alone")   # w5.png: at the main menu
        a.shot("builds/shots/w5.png")
    sys.exit(bool(failed))


main()
