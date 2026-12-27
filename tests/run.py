"""Tests on the PC, in about a minute and a half:   python tests/run.py [quick]

  protocol   the wireless protocol over a simulated lossy link
  maps       every map, every mode, four computer players, with address and undefined
             behaviour checks (clang); quick: a quarter of the maps
  menus      random buttons through all menus, worlds, tours and matches, same checks
  reach      those sessions really got into matches and worlds
  reset      after a random session a restart plays exactly like a fresh start: linked
             consoles depend on it

Needs g++, clang++ and make on PATH, and builds/data (tools/assets/pack.py --raw)."""
import os, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
quick = "quick" in sys.argv
SAN, EXE, DATA = (str(ROOT / p) for p in ("builds/host-san/smw.exe", "builds/host/smw.exe", "builds/data"))
failed = []


def run(cmd):
    # New memory is zero in the game, as on the DS; the checked build must do the same.
    env = dict(os.environ, UBSAN_OPTIONS="print_stacktrace=1", ASAN_OPTIONS="max_malloc_fill_size=1000000000:malloc_fill_byte=0")
    return subprocess.run([str(c) for c in cmd], cwd=ROOT, capture_output=True, text=True, errors="replace", env=env)


def report(name, ok, what, start):
    print(f"{'ok  ' if ok else 'FAIL'}  {name}: {what}  ({time.time() - start:.0f} s)", flush=True)
    if not ok: failed.append(name)


def bad_output(r):
    return [l for l in r.stderr.replace("\r", "\n").splitlines() if "runtime error" in l or "ERROR: Addr" in l or "FATAL" in l or "Assert" in l]


def protocol():
    s = time.time()
    exe = ROOT / "builds/nettest.exe"
    r = run(["g++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-fno-exceptions", "-Isrc/net", "tests/net_host/net_host_test.cpp", "src/net/Protocol.cpp", "-o", exe])
    if r.returncode == 0: r = run([exe])
    report("protocol", r.returncode == 0, (r.stdout.strip().splitlines() or ["?"])[-1], s)


def sweep(lane, lanes, ticks):
    r = run([SAN, DATA, "sweep", lane, lanes, ticks])
    return len(r.stdout.splitlines()), ([] if r.returncode == 0 else [f"lane {lane} ended with {r.returncode}"]) + bad_output(r)


def opening(n):
    """Buttons from the main menu into the character choice: of a tournament, each of the 12
    tours, each of the 15 worlds; every fourth session starts at the main menu instead."""
    kind = n % 4
    if not kind: return []
    words = ["press", "A", "run", 5, "press", "u", "press", "A"] + ["press", "r"] * kind + ["press", "A", "run", 5, "press", "d", "press", "A"]
    return words + ["press", "r"] * (n // 4) + ["press", "A", "press", "d", "press", "A", "run", 5]


reached = [0] * 16                                     # frames in each AppState, all sessions


def monkey(seed):
    r = run([SAN, DATA, "reset", seed, *opening(seed), "monkey", 16000, seed])
    line = next((l.split() for l in r.stdout.splitlines() if l.startswith("monkey")), None)
    if line:
        for i, n in enumerate(line[2:]): reached[i] += int(n)
    return 1, ([] if r.returncode == 0 and line else [f"seed {seed} ended with {r.returncode}"]) + bad_output(r)


def reset(case):
    fresh = run([EXE, DATA, "match", *case, "trace", 600]).stdout
    later = run([EXE, DATA, "match", 7, 44, 2222, 9, "run", 700, "press", "S", "monkey", 3000, 3, "match", *case, "trace", 600]).stdout
    fresh, later = ([l for l in t.splitlines() if not l.startswith("monkey")] for t in (fresh, later))
    return 1, [] if len(set(fresh)) > 100 and fresh == later else [f"match {case} plays differently after another session"]


def group(name, jobs, what, workers=16):
    s = time.time()
    with ThreadPoolExecutor(workers) as ex: done = list(ex.map(lambda j: j(), jobs))
    problems = [p for _, ps in done for p in ps]
    for p in problems[:10]: print("     ", p)
    report(name, not problems, what.format(sum(n for n, _ in done)), s)


def main():
    s = time.time()
    make = lambda *a: subprocess.run(["make", "-C", "tests/host", "-j12", "--no-print-directory", *a], cwd=ROOT).returncode
    if make() or make("SAN=1"): sys.exit("the PC build failed")
    print(f"built  ({time.time() - s:.0f} s)")
    protocol()
    lanes = 16
    group("maps", [lambda k=k: sweep(k, lanes * (4 if quick else 1), 500) for k in range(lanes)], "{} maps with four computer players")
    group("menus", [lambda k=k: monkey(k) for k in range(24 if quick else 96)], "{} random sessions")
    menu, matches, worlds, play = reached[1], reached[2] // 24, reached[3] // 24, reached[5]
    enough = 24 if quick else 96
    # A session that hangs somewhere looks like one without faults: look at what they reached.
    report("reach", matches >= enough and worlds >= enough // 5 and min(menu, play) > 1000 * enough,
           f"the sessions spent {menu} frames in menus and {play} in play, started {matches} matches and {worlds} worlds", time.time())
    group("reset", [lambda c=c: reset(c) for c in ((3, 122, 2222, 4), (13, 492, 2222, 14), (7, 270, 2222, 8), (0, 11, 2222, 1), (22, 321, 2222, 5), (15, 62, 2222, 6))], "{} matches")
    print("all passed" if not failed else "FAILED: " + ", ".join(failed))
    sys.exit(bool(failed))


main()
