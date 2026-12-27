"""Random buttons through the menus, worlds, tours and matches: the DS must end up in the
same state as the PC build, on the same picture.
  python tools/emu/menus_test.py [first seed] [seeds] [presses]"""
import random, struct, subprocess, sys, time
from PIL import Image, ImageChops
import dsemu, try_ as t, script

ROOT = dsemu.ROOT
# mostly moving and choosing; now and then back, random, faster, pause
KEYS = "u" * 3 + "d" * 5 + "r" * 4 + "l" * 2 + "A" * 7 + "B" + "X" + "S" + "L" * 2 + "R" * 2


def buttons(seed, presses):
    r = random.Random(seed)
    words = ["reset", str(seed + 1), "run", "3"]
    kind = seed % 4                                    # 0 the main menu, 1 tournament, 2 tour, 3 world
    if kind:
        words += "press A run 5 press u press A".split() + ["press", "r"] * kind + "press A run 5 press d press A".split()
        words += ["press", "r"] * (seed // 4) + "press A press d press A run 5".split()
    for n in range(presses):
        words += ["press", r.choice(KEYS), str(r.choice((2, 4, 4, 12)))]
        if r.random() < 0.15: words += ["run", str(r.randint(20, 240))]
        if n % (presses // 4) == presses // 4 - 1:     # look, then leave the match, if it is one
            words += "run 20 shot press E run 12 press l run 12 press A run 12".split()
    return words


def main():
    first, count, presses = (int(v) for v in (sys.argv[1:] + ["0", "4", "120"][len(sys.argv) - 1:]))
    bad = 0
    with dsemu.Emu(gdb_port=5700 + first * 20, limit_fps=False) as e:
        c = e[0]
        script.start(c)
        for seed in range(first, first + count):
            words = buttons(seed, presses)
            shots = []
            before = time.time()
            script.ds_run(c, script.parse(words), shots)
            p = t.probe(c)
            outs = [str(ROOT / f"builds/shots/menu{seed}.{i}.bmp") for i in range(len(shots))]
            names, cmd = iter(outs), []
            for w in words: cmd += [w, next(names)] if w == "shot" else [w]
            r = subprocess.run([str(ROOT / "builds/host/smw.exe"), str(ROOT / "builds/data")] + cmd + ["state"], capture_output=True, text=True)
            pc = int(r.stdout.split("digest ")[1][:8], 16) if r.returncode == 0 else 0
            both, apart = Image.new("RGB", (len(shots) * 260, 386)), 0
            for i, out in enumerate(outs):             # the DS above, the PC below
                a, b = shots[i].crop((0, 0, 256, 192)), Image.open(out).convert("RGB").resize((256, 192), Image.LANCZOS)
                # by area: the DS picture is made of small textures, so its fine detail differs
                areas = ImageChops.difference(a.resize((16, 12), Image.BOX), b.resize((16, 12), Image.BOX)).tobytes()
                apart = max([apart] + [sum(areas[k:k + 3]) / 3 for k in range(0, len(areas), 3)])
                both.paste(a, (i * 260, 0)); both.paste(b, (i * 260, 194))
            both.save(ROOT / f"builds/shots/menu{seed}.png")
            ok = p["digest"] == pc and apart < 26
            bad += not ok
            print(f"seed {seed}: state {'same' if p['digest'] == pc else 'DIFFERENT'}, pictures {apart:.1f} apart, p95 of work {t.p95(p)}, "
                  f"worst {p['worst']}, memory {(p['heapUsed']) >> 10} KB, {time.time() - before:.0f} s{'' if ok else '   <-- look'}", flush=True)
    sys.exit(bad > 0)


main()
