"""Plays the ROM in the accurate melonDS with real key presses and checks it.
Pictures go to builds/shots/.   python tools/emu/game_test.py"""
import struct, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from dsemu import Emu, ROOT

SHOTS = ROOT / "builds/shots"
TITLE, MENU, HELP, SETUP, SEARCH, ROOM, MATCH, RESULT = range(8)
failed = []


def probe(c):
    k = ("screen", "ticks", "digest", "frames", "matches", "winner", "slow", "net", "worst", "worst_tick", "x0", "x1", "lives0", "lives1")
    return dict(zip(k, struct.unpack("<10I4i", c.peek("gProbe", 56))))


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failed.append(what)


def wait(c, screen, seconds):
    end = time.time() + seconds
    while time.time() < end:
        p = probe(c)
        if p["screen"] == screen:
            return p
        time.sleep(0.5)
    return probe(c)


def main():
    with Emu() as e:
        c = e[0]
        time.sleep(3)
        check(probe(c)["screen"] == TITLE, "boots to the title")
        c.shot(SHOTS / "title.png")
        c.tap("A"); check(probe(c)["screen"] == MENU, "A opens the menu"); time.sleep(.2); c.shot(SHOTS / "menu.png")
        c.tap("UP"); c.tap("A"); check(probe(c)["screen"] == HELP, "help opens"); time.sleep(.2); c.shot(SHOTS / "help.png")
        c.tap("B"); check(probe(c)["screen"] == MENU, "B leaves help")
        c.tap("A"); check(probe(c)["screen"] == SETUP, "1 Player setup")
        c.tap("DOWN"); c.tap("RIGHT"); c.tap("RIGHT"); c.tap("DOWN"); c.tap("LEFT"); c.tap("LEFT")
        c.tap("DOWN"); c.tap("LEFT"); time.sleep(.2); c.shot(SHOTS / "setup.png")
        c.tap("START"); p = probe(c); check(p["screen"] == MATCH, "match starts")

        time.sleep(5)
        a = probe(c); t = time.time(); time.sleep(10); b = probe(c); dt = time.time() - t
        ticks, frames = b["ticks"] - a["ticks"], b["frames"] - a["frames"]
        print(f"      {ticks} ticks in {frames} frames, {dt:.1f} s of PC time, {b['slow'] - a['slow']} slow frames")
        check(ticks >= frames - 1 and b["slow"] == a["slow"], "simulation runs at the full 60 a second")

        c.tap("START"); time.sleep(.2); a = probe(c); c.shot(SHOTS / "pause.png"); time.sleep(.5)
        check(probe(c)["ticks"] == a["ticks"], "START pauses")
        c.tap("START"); time.sleep(.3); check(probe(c)["ticks"] > a["ticks"], "START continues")

        # Keep the human moving at random until somebody has lost three lives.
        import random
        random.seed(3)
        end = time.time() + 240
        n = 0
        while time.time() < end and probe(c)["winner"] == 0xFFFFFFFF:
            c.tap(random.choice(["LEFT", "RIGHT"]), *random.choice([["A"], ["B", "Y"], []]), hold=random.uniform(.1, .6), after=.05)
            n += 1
            if n % 12 == 0:
                c.shot(SHOTS / f"play{n // 12 % 6}.png")
        p = probe(c)
        check(p["winner"] in (0, 1) and p["screen"] == MATCH, "the match has a winner")
        time.sleep(.5); c.shot(SHOTS / "win.png"); time.sleep(2)
        c.tap("A"); check(wait(c, RESULT, 3)["screen"] == RESULT, "result menu"); time.sleep(.2); c.shot(SHOTS / "result.png")
        c.tap("A"); p = wait(c, MATCH, 2); check(p["screen"] == MATCH and p["ticks"] < 200, "play again")
        time.sleep(5); c.tap("START"); c.tap("DOWN"); c.tap("A")
        check(wait(c, MENU, 2)["screen"] == MENU, "a paused match can be left")

        c.tap("DOWN"); c.tap("A"); check(probe(c)["screen"] == SETUP, "2 Players setup")
        c.tap("A"); time.sleep(6)
        c.down("RIGHT", "Y"); time.sleep(.7); c.up("RIGHT", "Y"); c.tap("UP", "X", hold=.25)
        c.shot(SHOTS / "duel.png")
        p = probe(c); check(p["screen"] == MATCH, "2 Players match runs")
        print(f"      busiest frame: {p['worst']} of 263 lines, at tick {p['worst_tick']}")
        check(p["slow"] == 0 and p["worst"] < 230, "no slow frame in any match")
    print("FAILED: " + ", ".join(failed) if failed else "all game checks passed")
    return bool(failed)


if __name__ == "__main__":
    sys.exit(main())
