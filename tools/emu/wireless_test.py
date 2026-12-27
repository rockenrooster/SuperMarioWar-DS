"""Two linked consoles play the real ROM through its own menus with real key
presses: room, characters, a match to the end, a rematch, one player leaving.
Pictures go to builds/shots/.   python tools/emu/wireless_test.py"""
import random, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from dsemu import Emu, ROOT
import game_test as g
from game_test import MENU, HELP, SEARCH, ROOM, MATCH, check, probe, wait

SHOTS = ROOT / "builds/shots"
NONE = 0xFFFFFFFF


def pair(e, name):
    for i in (0, 1):
        e[i].shot(SHOTS / f"net_{name}{i}.png")


def play(e, seconds):
    """The host runs and jumps about; the guest keeps walking onto the left
    pipe, where the piranha plant ends the match in a minute or so."""
    end, n = time.time() + seconds, 0
    while time.time() < end:
        a = random.choice(["LEFT", "RIGHT"])
        p = probe(e[1])
        if p["winner"] != NONE or p["screen"] != MATCH:
            return
        off = 229 - p["x1"]
        e[0].down(a, *random.choice([["A"], ["A", "Y"], []]))
        if abs(off) > 14:
            e[1].tap("RIGHT" if off > 0 else "LEFT", hold=min(.6, abs(off) / 260), after=.15)
        else:
            time.sleep(.4)
        e[0].up(a, "A", "Y")
        n += 1
        if n % 20 == 0:
            pair(e, "play")


def main():
    random.seed(11)
    with Emu(consoles=2, gdb_port=4760) as e:
        host, guest = e[0], e[1]
        time.sleep(4)
        for c in (host, guest):
            c.tap("A", after=.4)
        host.tap("DOWN"); host.tap("DOWN"); host.tap("A", after=1)
        check(wait(host, SEARCH, 3)["screen"] == SEARCH, "a room opens")
        for _ in range(3): guest.tap("DOWN")
        guest.tap("A")
        a, b = wait(host, ROOM, 10), wait(guest, ROOM, 10)
        check(a["screen"] == ROOM and b["screen"] == ROOM, "the other console joins it")
        for _ in range(3): guest.tap("DOWN") if _ == 0 else guest.tap("RIGHT")
        host.tap("DOWN"); host.tap("RIGHT"); host.tap("DOWN"); host.tap("LEFT")          # Luigi, 3 lives
        host.tap("UP"); host.tap("UP")
        guest.tap("UP"); guest.tap("A", after=.6); pair(e, "room")
        host.tap("A", after=1.5)
        a, b = wait(host, MATCH, 5), wait(guest, MATCH, 5)
        check(a["screen"] == MATCH and b["screen"] == MATCH, "the match starts on both")
        time.sleep(4)

        a, t = [probe(c) for c in (host, guest)], time.time()
        time.sleep(15)
        b, dt = [probe(c) for c in (host, guest)], time.time() - t
        for i in (0, 1):
            print(f"      console {i}: {b[i]['ticks'] - a[i]['ticks']} ticks in {b[i]['frames'] - a[i]['frames']} frames, "
                  f"{dt:.1f} s of PC time, busiest frame {b[i]['worst']} of 263 lines")
        check(all(b[i]["ticks"] - a[i]["ticks"] >= .97 * (b[i]["frames"] - a[i]["frames"]) for i in (0, 1)), "both run at full speed")

        play(e, 300)
        time.sleep(2)
        a, b = probe(host), probe(guest)
        check(a["screen"] == MATCH and a["winner"] != NONE and a["winner"] == b["winner"], "both agree on the winner")
        check(all(a[k] == b[k] for k in ("lives0", "lives1")), f"and on the lives left ({a['lives0']} to {a['lives1']})")
        check(a["net"] == b["net"] == 4, "no desync or lost link")
        pair(e, "win"); time.sleep(2)
        host.tap("A")
        a, b = wait(host, ROOM, 5), wait(guest, ROOM, 8)
        check(a["screen"] == ROOM and b["screen"] == ROOM, "both are back in the room")
        time.sleep(.5); guest.tap("A", after=.6); host.tap("A", after=1)
        a, b = wait(host, MATCH, 5), wait(guest, MATCH, 5)
        check(a["screen"] == MATCH and b["screen"] == MATCH, "a rematch starts")
        play(e, 20)
        guest.tap("START", after=.3); pair(e, "leave"); guest.tap("DOWN"); guest.tap("A", after=1)
        check(wait(guest, MENU, 4)["screen"] == MENU, "a player can leave")
        check(wait(host, HELP, 6)["screen"] == HELP, "the other one is told")
        time.sleep(1); pair(e, "left")
        left, menu = (e[i].shot().crop((0, 0, 256, 192)).tobytes() for i in (0, 1))
        check(left == menu, "with no sprites left over from the match")
        host.tap("A"); check(wait(host, MENU, 3)["screen"] == MENU, "and returns to the menu")
    print("FAILED: " + ", ".join(g.failed) if g.failed else "all wireless checks passed")
    return bool(g.failed)


if __name__ == "__main__":
    sys.exit(main())
