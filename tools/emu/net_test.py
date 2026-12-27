"""Run tests/net_rom on two linked consoles and report what happened.

  python tools/emu/net_test.py [--port 4800] [--timeout 480] [--shots]

Build the ROM first (make -C tests/net_rom). PLAYER1 hosts, PLAYER2 joins; the
ROM plays its script alone (tests/net_rom/source/main.cpp). melonDS's gdb stub
stops a console while it is read, and that would show up as a stall in a match,
so nothing is read until the script should be over; the screenshots taken on
the way (--shots) do not disturb it.
"""
import argparse, struct, sys, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from dsemu import Emu, Gdb, ROOT

OUT = ROOT / "builds" / "net"
ROM = OUT / "net_rom" / "net_test.nds"
FINISHED, FAILED, EXITED = 6, 7, 8
MATCHES, MATCH_TICKS, LEAVE_AT = 6, 3600, 600       # as in main.cpp
DS_FPS = 33513982 / (355 * 263 * 6)
PHASES = "boot room rematches leave relink version finished FAILED".split()
WORDS = """magic phase player state failLine matches badPads desyncs ticks linkFrames
lostFrames relinkFrames versionFrames stubKept radioOff soundChannel frame sent received
rxRingFull txDropped rxForeign rxResync""".split()


def results(con):
    size = 4 * len(WORDS) + 16 + 7 * 24
    raw = con.peek("gR", size)
    r = dict(zip(WORDS, struct.unpack_from(f"<{len(WORDS)}I", raw)))
    at = 4 * len(WORDS)
    r["peer"] = raw[at:at + 12].split(b"\0")[0].decode("latin1")
    r["peerLobby"] = list(raw[at + 12:at + 16])
    r["match"] = [dict(zip("ticks frames stalls longest sim seed".split(),
                           struct.unpack_from("<6I", raw, at + 16 + 24 * i))) for i in range(7)]
    return r


def sound_channels(port):
    """SOUNDxCNT of the 16 channels, from the ARM7's own stub."""
    g = Gdb(port + 1)
    try:
        g.halt()
        v = [struct.unpack("<I", g.read(0x04000400 + 16 * i, 4))[0] for i in range(16)]
        g.resume()
        return v
    finally:
        g.s.close()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=4800)
    ap.add_argument("--timeout", type=int, default=480)
    ap.add_argument("--wait", type=int, default=385, help="seconds before the first memory read")
    ap.add_argument("--shots", action="store_true", help="save pictures of both consoles on the way")
    ap.add_argument("--fps", type=float, default=60.0)
    a = ap.parse_args()
    bad = []

    def need(ok, text):
        if not ok:
            bad.append(text)

    with Emu(ROM, consoles=2, gdb_port=a.port, fps=a.fps) as e:
        t0 = time.time()
        n = 0
        while time.time() - t0 < a.wait:
            time.sleep(min(20, max(0.1, a.wait - (time.time() - t0))))
            if a.shots:
                for i in (0, 1):
                    e[i].shot(OUT / f"shot{n:02d}-{i}.png")
                n += 1
        while True:
            r = [results(e[i]) for i in (0, 1)]
            if all(x["phase"] >= FINISHED for x in r) or time.time() - t0 > a.timeout:
                break
            time.sleep(5)
        wall = time.time() - t0
        for i in (0, 1):
            e[i].shot(OUT / f"final-{i}.png")
        sound = [sound_channels(e[i].port) for i in (0, 1)]
        # Last: leave the program with the radio on (L+R+START+SELECT does the same).
        ended = [0, 0]
        if all(x["phase"] == FINISHED for x in r):
            for i in (0, 1):
                e[i].poke("gExit", b"\1\0\0\0")
            time.sleep(8)
            ended = [e[i].peek32("gR", 4) for i in (0, 1)]

    for i, x in enumerate(r):
        who = f"console {i}"
        print(f"{who}: PLAYER{x['player']} phase {PHASES[min(x['phase'], 7)]} (line {x['failLine']}) peer {x['peer']!r} "
              f"lobby {x['peerLobby']}, {x['frame']} frames in {wall:.0f} s")
        print(f"  {x['matches']} matches, {x['ticks']} ticks, desyncs {x['desyncs']}, bad pads {x['badPads']}")
        for k, m in enumerate(x["match"]):
            if m["ticks"]:
                print(f"  match {k}: {m['ticks']} ticks in {m['frames']} frames = "
                      f"{m['ticks'] * DS_FPS / max(1, m['frames']):.2f} ticks/s, {m['stalls']} stalls, "
                      f"longest this session {m['longest']}, sim {m['sim']:08X}")
        print(f"  joined in {x['linkFrames']} frames, peer's leaving seen after {x['lostFrames']}, rejoined in "
              f"{x['relinkFrames']}, wrong version after {x['versionFrames']}")
        print(f"  sent {x['sent']} received {x['received']} ring full {x['rxRingFull']} dropped {x['txDropped']} "
              f"foreign {x['rxForeign']} resync {x['rxResync']}")
        print(f"  radio off {x['radioOff']}, loader stub kept {x['stubKept']}, samples started {x['soundChannel']}, "
              f"channels sounding {[c for c, v in enumerate(sound[i]) if v >> 31]}")
        print(f"  program exit with the radio on: {'clean' if ended[i] == EXITED else f'phase {ended[i]}'}")
        need(ended[i] == EXITED, f"{who}: exit with the radio on")
        need(x["magic"] == 0x54455354, f"{who}: the ROM did not run")
        need(x["player"] == i + 1, f"{who} is PLAYER{x['player']}: window/port order is not instance order")
        need(x["phase"] == FINISHED, f"{who}: script not finished")
        need(x["matches"] == MATCHES, f"{who}: {x['matches']} matches")
        need(x["desyncs"] == 0 and x["badPads"] == 0, f"{who}: desync or wrong pads")
        need(x["peer"] == f"PLAYER{2 - i}", f"{who}: peer name {x['peer']!r}")
        need(x["stubKept"] == 1 and x["radioOff"] == 1, f"{who}: not cleaned up")
        need(any(v >> 31 for v in sound[i]), f"{who}: no ARM7 sound channel is running")
    need([m["sim"] for m in r[0]["match"]] == [m["sim"] for m in r[1]["match"]], "the two sims differ")
    for b in bad:
        print("FAIL", b)
    print("NET TEST", "FAILED" if bad else "OK")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
