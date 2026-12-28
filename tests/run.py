"""Tests on the PC, in about a minute and a half:   python tests/run.py [quick]

  protocol   the wireless protocol over a simulated lossy link
  maps       every map, every mode, four computer players, with address and undefined
             behaviour checks (clang); quick: a quarter of the maps
  menus      random buttons through all menus, worlds, tours and matches, same checks
  reach      those sessions really got into matches and worlds
  reset      after a random session a restart plays exactly like a fresh start: linked
             consoles depend on it
  leaks      nothing stays in memory from one match, tournament, tour or world to the next
  feedback   what the lower screen says after something was done, alone and linked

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
    words = ["press", "A", "run", 5, "press", "u"] + ["press", "r"] * kind + ["run", 5, "press", "d"]
    return words + ["press", "r"] * (n // 4) + ["press", "d", "press", "A", "run", 5]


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


def leaks(n):
    """The same session four times: from the second on, it must leave as many blocks as before.
    The original forgot the stages of every world it had shown, 12 KB for each match."""
    again = ["reset", 1, *opening(n), "monkey", 8000, n, "reset", 1, "run", 5, "heap"]
    r = run([EXE, DATA, *again * 4])
    blocks = [int(l.split()[2]) for l in r.stdout.splitlines() if l.startswith("heap")]
    return 1, [] if len(blocks) == 4 and len(set(blocks[1:])) == 1 else [f"session {n}: {blocks} blocks after each time"]


# Buttons, and what the last "page" (or "tile": the place on the world map) must say.
TWO = "tap 3 0 tap 3 0 tap 4 0 tap 0 0 run 3"          # two people on this console, "Choose a Match"
WORLD = TWO + " tap 0 2 tap 0 2 tap 0 2 tap 2 0 run 3 press L press R press L run 300"
MATCH = "link press A press A press A as 1 press A as 0 press A run 5 press A run 400"
FEEDBACK = [
    ("reset 1 tap 7 0 run 3 tap 0 0 run 3 tap 0 2 press B press B page", "{Settings saved}"),
    ("reset 1 tap 7 0 run 3 tap 0 0 run 3 press B press B page", "{}"),
    ("reset 1 tap 8 0 run 3 press A run 3 tap 3 0 page", "(Press the new button for it)"),
    ("reset 1 tap 8 0 run 3 press A run 3 tap 3 0 press R page", "{Jump: R     Use Item: L}"),
    ("reset 1 tap 7 0 run 3 tap 2 0 run 3 press u press A press l press A page", "{This item set is empty now}"),
    ("reset 1 tap 7 0 run 3 tap 2 0 run 3 press u press u press A press l press A page", "{This item set is as it was}"),
    ("reset 1 tap 7 0 run 3 tap 3 0 run 3 press u press u press A page", "{No items were stored}"),
    ("reset 1 tap 0 0 run 3 tap 1 0 run 3 press A press A run 3 tap 5 0 run 3 press A press B run 3 page", "maps to choose from}"),
    ("reset 1 tap 7 0 run 3 tap 8 0 run 3 page", "[Sound Options]"),
    ("reset 1 tap 3 0 tap 3 0 tap 4 0 from 1 page", "You You - -"),       # settings of 2.1 are kept
    ("reset 1 tap 3 0 tap 3 0 tap 4 0 from 0 page", "You CPU CPU -"),     # 2.0's old start is replaced
    ("reset 1 tap 2 0 tap 3 0 tap 5 0 from 0 page", "CPU - CPU You"),     # but not what somebody chose
    ("reset 1 tap 3 0 tap 3 0 from 9 page", "You CPU CPU -"),             # of a later version: not understood
    ("reset 1 tap 9 0 page", "[Exit the Game?] Yes >No"),
    ("reset 1 tap 9 0 press A page", "[Super Mario War DS]"),
    ("reset 3 " + WORLD + " page", "(Player 2 walks"),
    ("reset 3 " + WORLD + " press r run 30 tile", "tile 16 16"),       # and his buttons are the console's
    ("reset 1 " + WORLD + " press r run 30 tile", "tile 16 16"),
    ("link page", "[Linked with Ann] >Start Quick Game You Ann CPU - Leave the Room Options Controls ("),
    ("link as 1 page", "Ann You CPU"),
    ("link tap 3 0 page", "!{Both of you play: add others instead}"),
    ("link tap 5 0 tap 2 0 page", "CPU You CPU Ann"),
    ("link tap 6 0 page", "[Leave the Room?] Yes >No"),
    ("link tap 6 0 press A page", "[Linked with Ann]"),
    ("link tap 7 0 run 3 tap 0 0 run 3 tap 0 2 press B press B page", "{Changed until you leave the room}"),
    ("link press A press A press A page", "(Waiting for Ann...)"),
    ("link press A press A press A as 1 page", "AnnMario=Ready! YouMario=Choosing"),
    (MATCH + " press S page", "[You paused]"),
    (MATCH + " press S as 1 page", "[Ann paused]"),
    (MATCH + " press E as 1 page", "[Ann: Leave the Match?]"),
    (MATCH + " press E press l press A page", "{You left the match}"),
    (MATCH + " see 1 press E press l press A page", "{Ann left the match}"),
]


def feedback(case):
    words, expected = case
    r = run([SAN, DATA, *words.split()])
    said = (r.stdout.strip().splitlines() or ["nothing"])[-1]
    return 1, ([] if expected in said else [f"{words}: expected {expected}, not {said}"]) + bad_output(r)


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
    group("leaks", [lambda k=k: leaks(k) for k in range(12 if quick else 32)], "{} sessions, four times each")
    group("feedback", [lambda c=c: feedback(c) for c in FEEDBACK], "{} messages")
    print("all passed" if not failed else "FAILED: " + ", ".join(failed))
    sys.exit(bool(failed))


main()
