"""Long matches between four computer players: still the same as on the PC, in time, and
without filling the memory.   python tools/emu/long_test.py [ticks]     (8 emulators at once)"""
import struct, sys, time
from concurrent.futures import ThreadPoolExecutor
import subprocess
import dsemu, try_ as t

TICKS = int(sys.argv[1]) if len(sys.argv) > 1 else 10000
# mode, map: classic, coins, flags, tag, king of the hill, star, survival, boxes...
CASES = [(0, 8), (2, 56), (7, 96), (11, 258), (18, 76), (27, 50), (9, 480), (17, 48)]


def one(n):
    mode, map_ = CASES[n]
    r = subprocess.run([str(dsemu.ROOT / "builds/host/smw.exe"), str(dsemu.ROOT / "builds/data"), "match", str(mode), str(map_), "2222", "9",
                        "trace", str(TICKS)], capture_output=True, text=True, check=True).stdout.split()
    with dsemu.Emu(gdb_port=6300 + n * 20, limit_fps=False) as e:
        c = e[0]
        while t.probe(c)["ticks"] < 3: time.sleep(0.2)
        t.match(c, mode, map_, seed=9, note=TICKS)
        end = time.time() + 400
        while not (got := struct.unpack("<I", c.peek("gProbe", 4, 124))[0]):
            if time.time() > end: return False, f"mode {mode} map {map_}: stuck at {t.probe(c)['ticks']}"
            time.sleep(1)
        p = t.probe(c)
        ok = got == int(r[-1], 16) and t.p95(p) <= 263
        return ok, f"mode {mode} map {map_}: {TICKS} ticks {'the same' if got == int(r[-1], 16) else 'DIFFERENT'} ({len(set(r))} different states), p95 {t.p95(p)} of 263 lines, memory {p['heapUsed'] >> 10} KB"


with ThreadPoolExecutor(8) as ex: results = list(ex.map(one, range(len(CASES))))
for ok, what in results: print("ok   " if ok else "FAIL ", what)
sys.exit(not all(ok for ok, _ in results))
