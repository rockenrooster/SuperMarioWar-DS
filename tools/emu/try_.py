"""Runs the ROM off screen: try_.py out-prefix script [mode map control seed seconds]
Script as in dsemu.play; "shot" takes a picture. With a match, starts it directly."""
import struct, sys, time
import dsemu
P = ["magic", "frames", "ticks", "digest", "state", "work", "worst", "worstTick"] + [f"h{i}" for i in range(16)] + ["quads", "misses", "heapUsed", "heapFree"]


def probe(c):
    return dict(zip(P, struct.unpack("<28I", c.peek("gProbe", 112))))


class Watch:
    """A console hangs if its game does not run a single tick for a while. How long all of it takes says
    nothing: other programs may be using the PC."""
    def __init__(self, c, seconds=60): self.c, self.seconds, self.ticks, self.since = c, seconds, None, time.time()
    def hangs(self):
        now = probe(self.c)["ticks"]
        if now != self.ticks: self.ticks, self.since = now, time.time()
        return time.time() - self.since > self.seconds


def p95(p):
    """Upper bound of the scanlines that 95 % of the ticks stayed under."""
    n, acc = sum(p[f"h{i}"] for i in range(16)) or 1, 0
    for i in range(16):
        acc += p[f"h{i}"]
        if acc >= 0.95 * n: return (i + 1) * 32


def report(p):
    print({k: v for k, v in p.items() if not k.startswith("h") or k.startswith("heap")})
    print("work histogram (32 lines a step, 263 = a frame):", [p[f"h{i}"] for i in range(16)], "p95 <", p95(p))


def command(c, what, mode=0, map_=0, goal=0, control="0000", seed=1, note=0):
    """Gives the ROM an order and waits until it is carried out."""
    c.poke("gCommand", struct.pack("<iiii4iIi", what, mode, map_, goal, *(int(x) for x in control), seed, note))
    end = time.time() + 120
    while struct.unpack("<i", c.peek("gCommand", 4))[0]:
        if time.time() > end: raise SystemExit("the console does not react")
        time.sleep(0.05)


def match(c, mode, map_, control="2222", seed=1, goal=0, note=0):
    command(c, 1, mode, map_, goal, control, seed, note)


if __name__ == "__main__":
    out, script = sys.argv[1:3]
    n = 0
    with dsemu.Emu(gdb_port=5200) as e:
        c = e[0]
        time.sleep(4)
        for step in filter(None, script.split(",")):
            if step == "shot":
                c.shot(f"{out}{n}.png"); n += 1
            elif step.startswith("match:"):            # match:mode:map:control:seed
                a = step.split(":")
                match(c, int(a[1]), int(a[2]), a[3], int(a[4]) if len(a) > 4 else 1)
            elif step == "report":
                report(probe(c))
            else:
                dsemu.play(c, step)
        report(probe(c))
