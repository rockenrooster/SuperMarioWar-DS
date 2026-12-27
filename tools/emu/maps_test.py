"""Every map and every mode on the DS, with four computer players: the match must be the
same as in the PC build, tick for tick, and 95 % of the ticks must fit into a frame.
  python tools/emu/maps_test.py [first] [step] [ticks]     every <step>th map from <first>
  python tools/emu/maps_test.py modes                      only one map for each mode
"close" before that: one person who does nothing and three computer players, in the closer view."""
import json, struct, subprocess, sys, time
import dsemu, try_ as t

ROOT = dsemu.ROOT
MAPS, MODES, FRAME = 504, 28, 263


def pc(mode, map_, control, ticks):
    r = subprocess.run([str(ROOT / "builds/host/smw.exe"), str(ROOT / "builds/data"), "match", str(mode), str(map_), control, str(map_ + 1),
                        "trace", str(ticks)], capture_output=True, text=True, check=True).stdout
    return [int(l, 16) for l in r.split()]


def main():
    a = sys.argv[1:]
    control = "2222"
    if a[:1] == ["close"]: control = "1222"; a = a[1:]
    if a[:1] == ["modes"]: cases, first, ticks = [(m, (m * 37 + 11) % MAPS) for m in range(MODES)], 0, 600
    else:
        first, step, ticks = (int(v) for v in a + ["0", "1", "400"][len(a):])
        cases = [((m * 5 + m // MODES) % MODES, m) for m in range(first, MAPS, step)]
    bad, all_ = 0, [0] * 16
    out = open(ROOT / f"builds/maps{first}.json", "w")
    with dsemu.Emu(gdb_port=9000 + first * 20, limit_fps=False) as e:
        c = e[0]
        while t.probe(c)["ticks"] < 3: time.sleep(0.2)
        for mode, map_ in cases:
            want = pc(mode, map_, control, ticks)
            t.match(c, mode, map_, control, seed=map_ + 1, note=ticks)
            end = time.time() + 60
            while not struct.unpack("<I", c.peek("gProbe", 4, 124))[0]:
                if time.time() > end: raise SystemExit(f"mode {mode} map {map_}: stuck")
                time.sleep(0.2)
            c.gdb.halt()                               # the histogram of these ticks, not of later ones
            p = t.probe(c)
            ds = struct.unpack(f"<{ticks}I", c.peek("gTrace", ticks * 4))
            c.gdb.resume()
            differ = next((i + 1 for i in range(ticks) if ds[i] != want[i]), 0)
            hist = [p[f"h{i}"] for i in range(16)]
            for i in range(16): all_[i] += hist[i]
            slow = t.p95(p) > FRAME
            bad += bool(differ) or slow
            out.write(json.dumps({"mode": mode, "map": map_, "differ": differ, "p95": t.p95(p), "hist": hist, "quads": p["quads"], "heap": p["heapUsed"]}) + "\n")
            out.flush()
            if differ or slow: print(f"FAIL  mode {mode} map {map_}: " + (f"differs from tick {differ}" if differ else "") + f" p95 {t.p95(p)} lines", flush=True)
    print(f"{len(cases)} matches, {bad} bad; all ticks by work (32 of 263 lines a step): {all_}")
    sys.exit(bad > 0)


main()
