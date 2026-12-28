"""Game controllers, made up with Android's uinput command: one plays in place of the touch screen, two make
two players.   python tools/android/pad_test.py <serial of an emulator with Android 14 or later>"""
import json, subprocess, sys, time
from app import ADB, App, ROOT

a, failed = App(sys.argv[1]), []
K = dict(A=304, B=305, X=307, Y=308, L=310, R=311, SELECT=314, START=315)


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok: failed.append(what)


class Pad:
    def __init__(self, n):
        self.p = subprocess.Popen([str(ADB), "-s", a.serial, "shell", "uinput", "-"], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.n = n
        axis = lambda c, m: {"code": c, "info": {"value": 0, "minimum": -m, "maximum": m, "fuzz": 0, "flat": 0, "resolution": 0}}
        self.send(command="register", name=f"Test Pad {n}", vid=0x045E, pid=0x028E, bus="usb", port=f"usb:{n}",
                  configuration=[{"type": 100, "data": [1, 3]}, {"type": 101, "data": list(K.values())}, {"type": 103, "data": [0, 1, 16, 17]}],
                  abs_info=[axis(0, 32767), axis(1, 32767), axis(16, 1), axis(17, 1)])
    def send(self, **k): self.p.stdin.write((json.dumps({"id": self.n, **k}) + "\n").encode()); self.p.stdin.flush()
    def key(self, name, wait=0.4):
        self.send(command="inject", events=[1, K[name], 1, 0, 0, 0]); time.sleep(0.1)
        self.send(command="inject", events=[1, K[name], 0, 0, 0, 0]); time.sleep(wait)
    def hat(self, x, y, hold=0.1, wait=0.4):
        self.send(command="inject", events=[3, 16, x, 3, 17, y, 0, 0, 0]); time.sleep(hold)
        self.send(command="inject", events=[3, 16, 0, 3, 17, 0, 0, 0, 0]); time.sleep(wait)
    def stick(self, x, hold):
        self.send(command="inject", events=[3, 0, int(x * 32000), 0, 0, 0]); time.sleep(hold)
        self.send(command="inject", events=[3, 0, 0, 0, 0, 0]); time.sleep(0.2)
    def off(self): self.p.stdin.close(); self.p.terminate()


def page(): return a.run("page")[-1]
def at(n): return [int(l.split()[2]) for l in a.run("where") if l.startswith("player " + str(n))][0]


a.stop(); a.start(); time.sleep(5)
one = Pad(1); time.sleep(2)
one.key("B", 1.5); check("Quick Game" in page(), "a controller's right button leaves the title")
a.run("reset 1"); time.sleep(0.5)
one.hat(0, 1); check(">You" in page(), "its direction pad moves in the menus")
a.shot(ROOT / "builds/shots/pad_menu.png")
one.hat(1, 0); one.key("B"); check("You >-" in page(), "its button changes a player")
one.key("B"); check("You >You" in page(), "a second person may play now: one touches, one has the controller")
one.key("B"); check("You >CPU" in page(), "and is the computer again")
a.run("match 0 100 1100 3 run 200"); time.sleep(1)
x = [at(0), at(1)]; one.stick(1, 0.5); y = [at(0), at(1)]
check(x[0] == y[0] and abs(y[1] - x[1]) > 10, f"then the controller moves the second player ({x} {y})")
two = Pad(2); time.sleep(2.5)
x = [at(0), at(1)]; one.stick(-1, 0.5); y = [at(0), at(1)]
check(abs(y[0] - x[0]) > 10 and abs(y[1] - x[1]) < 5, f"with two controllers the first one is the first player's ({x} {y})")
time.sleep(1); x = [at(0), at(1)]; two.hat(-1, 0, 0.5); y = [at(0), at(1)]
check(abs(y[1] - x[1]) > 10 and abs(y[0] - x[0]) < 5, f"and the second one the second's ({x} {y})")
a.shot(ROOT / "builds/shots/pad_match.png")
one.key("START"); check("Pause" in page(), "START pauses")
one.hat(0, -1); one.key("A"); time.sleep(0.5); check(page() == "page none", "and the button below goes on")
two.off(); time.sleep(2); check("Pause" in page(), "a controller that is gone pauses the match")
one.off(); time.sleep(1.5)
a.run("reset 1 tap 3 0 tap 3 0"); before = page(); a.run("tap 0 0 run 3 tap 1 0 run 3")
print("     ", before, page())
sys.exit(bool(failed))
