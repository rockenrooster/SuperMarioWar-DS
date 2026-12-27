"""The same buttons, frame by frame, on the DS and on the PC; the pictures side by side.
  python tools/emu/script.py out.png press S press A run 60 shot ...
Commands as in src/host/main.cpp: reset <seed>, press <buttons> [frames], run <frames>, match <mode> <map> <control> [seed], shot,
tap <cell> <0 all of it, 1 left arrow, 2 right arrow, 3 back>: the lower screen is touched."""
import struct, subprocess, sys, time
from PIL import Image
import dsemu, try_ as t

NAMES = "ABESrludRLXYTU"
ROOT = dsemu.ROOT
(ROOT / "builds/shots").mkdir(parents=True, exist_ok=True)


def mask(s):
    return sum(1 << NAMES.index(c) for c in s)


def parse(words):
    """-> list of ("frames", mask, n), ("match", ...), ("shot",)"""
    out, i = [], 0
    while i < len(words):
        w = words[i]; i += 1
        if w == "press":
            m = mask(words[i]); i += 1
            n = 4
            if i < len(words) and words[i].isdigit(): n = int(words[i]); i += 1
            out += [("frames", m, n), ("frames", 0, 4)]
        elif w == "tap":                                # a cell of the lower screen, and 0 all of it, 1 left, 2 right, 3 back
            v = int(words[i]) | int(words[i + 1]) << 7; i += 2
            out += [("frames", 0x30 | v & 15 | v >> 4 << 6, 4), ("frames", 0, 4)]
        elif w == "run": out.append(("frames", 0, int(words[i]))); i += 1
        elif w == "match":
            a = words[i:i + 3]; i += 3
            seed = 1
            if i < len(words) and words[i].isdigit(): seed = int(words[i]); i += 1
            out.append(("match", int(a[0]), int(a[1]), a[2], seed))
        elif w == "reset": out.append(("reset", int(words[i]))); i += 1
        elif w == "shot": out.append(("shot",))
        else: raise SystemExit("unknown command " + w)
    return out


def ds_run(c, steps, shots):
    """Plays the steps on a console that stands on the title; pictures go to `shots`."""
    def feed(entries):
        c.poke("gScript", struct.pack(f"<{len(entries) + 2}I", 0, len(entries), *entries))
        end = time.time() + 40
        while struct.unpack("<I", c.peek("gScript", 4))[0] < len(entries):
            if time.time() > end: raise SystemExit(f"stuck at {struct.unpack('<2I', c.peek('gScript', 8))} {t.probe(c)}")
            time.sleep(0.05)
    pending = []
    for s in steps:
        if s[0] == "frames": pending.append(s[1] << 16 | s[2]); continue
        while pending: feed(pending[:240]); pending = pending[240:]
        if s[0] == "match": t.match(c, *s[1:])
        elif s[0] == "reset": t.command(c, 3, seed=s[1])
        else:
            feed([1])                                  # one frame, as "shot" draws one on the PC
            time.sleep(0.1)
            shots.append(c.shot())
    while pending: feed(pending[:240]); pending = pending[240:]


def pc_shots(words):
    n = words.count("shot")
    out, k = [], 0
    for w in words:
        out.append(w)
        if w == "shot": out.append(str(ROOT / f"builds/shots/pc{k}.bmp")); k += 1
    subprocess.run([str(ROOT / "builds/host/smw.exe"), str(ROOT / "builds/data")] + out, check=True, capture_output=True)
    return [Image.open(ROOT / f"builds/shots/pc{i}.bmp").convert("RGB") for i in range(n)]


def start(c):
    """Waits for the title and takes over the buttons."""
    while t.probe(c)["ticks"] < 3: time.sleep(0.1)
    c.poke("gScript", struct.pack("<II", 1, 1))


def main():
    out, words = sys.argv[1], sys.argv[2:]
    shots = []
    with dsemu.Emu(gdb_port=5600, limit_fps=False) as e:
        start(e[0])
        ds_run(e[0], parse(words), shots)
        t.report(t.probe(e[0]))
    pc = pc_shots(words)
    n = len(shots)
    cols = min(n, 3)
    sheet = Image.new("RGB", (cols * 520, -(-n // cols) * 390), (90, 0, 90))
    for i in range(n):
        x, y = i % cols * 520, i // cols * 390
        sheet.paste(shots[i], (x, y))
        sheet.paste(pc[i].resize((256, 192), Image.LANCZOS), (x + 258, y))
    sheet.save(out)


if __name__ == "__main__":
    main()
