# Local wireless

Two consoles, the same ROM, no access point. One hosts, one joins. Then both run the
whole program, menus included, in input-delay lockstep: a frame runs when the buttons of
both consoles for it are there.

`src/ds/Room.cpp` uses the protocol below like this:

1. When the consoles are linked, the host starts the protocol's "match". It lasts until
   somebody leaves; the game's own matches and menus all happen inside of it.
2. The first ticks carry the host's settings instead of buttons: a length, then the bytes
   that differ from the original's settings, as place and value.
3. Both call `game_reset(settings, seed)` in the same tick. It puts everything back that a
   session can change (`tests/run.py` compares it with a fresh start).
4. From then on each console's buttons go to its own players: the first human player to the
   first console, the second to the second, the third and fourth to their other halves.
5. The digest of the game's state after every tick goes to `report()`.

"Multiplayer" in the linked main menu, a lost peer or a difference ends the session. Each
console restarts with its own settings.

| Piece | Where |
| --- | --- |
| Game-facing API | `src/net/Net.hpp`, `Net.cpp` |
| Protocol (pure C++, no DS headers) | `src/net/Protocol.hpp`, `Protocol.cpp` |
| ARM9 side of the radio | `src/net/Link.hpp`, `Link.cpp`, `LinkShared.h` |
| ARM7 program with the radio | `src/arm7/`, built by `mk/arm7.mk` |
| Desktop protocol test | `make -f tests/net_host/Makefile` |
| Two consoles, protocol only | `make -C tests/net_rom`, then `python tools/emu/net_test.py` |
| Two consoles, the game | `python tools/emu/wireless_test.py` |

## Radio

The transport is the Smash64DS_Port one, which has run on an original DS
and a DS Lite. Calico's Mitsumi driver runs in infrastructure mode under a game
BSSID (`02:53:4D:57:44:53`, not Smash64DS's) on channel 13. Each console
broadcasts data frames marked FromDS and the ARM7 marks the station associated,
so the driver delivers them. Broadcasts are not acknowledged on air; the
protocol has to live with loss.

`net7_mwl_rx.c` replaces calico's receive drain. Calico's allocates a buffer for
every frame it hears and waits for ever when the pool is empty, which deadlocks
the radio thread on a busy real-world channel. melonDS never shows this. Ours
reads into one static buffer, never waits, walks at most 64 frames and skips to
the write cursor when a header is damaged. `mk/arm7.mk` fails the build if
calico's `mwl_rx.o` is ever linked again. `calico_mwl_common.h` is calico 1.2.0's
internal header: **a calico update needs it checked against the new version.**

The radio is linked into our ARM7 but stays off until `net::start()`.

The packet rings are at `0x02FFA000` (8 KB). That memory is uncached on the ARM9
and outside the ARM7's linker region, so neither CPU needs cache maintenance. It
belongs to the homebrew loader's return stub; `Link.cpp` copies the stub away
when a session starts and puts it back on `stop()` or on program exit, so
returning to the loader menu keeps working.

A console with the radio on does not sleep when the lid closes. The previous
setting comes back on `stop()`.

The ARM7 also starts the microphone server although the game never records:
libnds' first sound call waits for it and hangs without it.

## Packets

Every packet has a 24-byte header: magic, protocol version, type, match id,
build id, sender session, receiver session, sequence number. A session is a new
random number at every `start()`, so nothing sent before a restart is mistaken
for the present.

| Type | From | Rate | Content |
| --- | --- | --- | --- |
| Beacon | host, room open | 10 Hz | nothing |
| Join | guest searching | 6 Hz at a room, 2 Hz to nobody | nothing |
| Lobby | both, linked | 20 Hz and on change | name, 4 lobby bytes, start handshake, last match's end |
| Input | both, playing | every tick; every frame while waiting | all unacknowledged pads (up to 16), ack, digest |
| Bye | either | repeated | nothing |

Lobby packets are snapshots and an older one never undoes a newer one, so any of
them may be lost.

**Joining.** Beacon, Join, Lobby from the host, Lobby from the guest. The guest is
Linked at the third packet, the host at the fourth.

**Another build.** The magic, version, type, build id and sessions keep their
places in every protocol version. The guest sees the mismatch in the beacon and
the host in the guest's Join. Neither state is a dead end: a matching console
that turns up later still links.

**Start.** The host's Lobby packets carry an offer (match id, seed, options). The
guest accepts it in its own Lobby packets, the host answers GO every frame until
the guest's first Input packet or for 15 frames, and then plays. A guest that
lost every GO takes the host's first Input packet as GO. There is no point at
which one console is in a match the other cannot reach.

**Lockstep.** The pad of tick *t* takes effect at tick *t* + 3 (50 ms). Each Input
packet repeats everything the peer has not acknowledged, so a lost packet costs
nothing when the next one arrives in time. While data is missing `exchange()`
returns false, and the console repeats its packet once per frame.

**Pacing.** Two consoles never run at exactly one speed. When one has been ahead
of the other by about two ticks over 32 ticks, it holds one frame. That frame is
an `exchange()` returning false; it is not counted as a stall.

**Digests.** `report()` chains each tick's digest into a running hash. The chain
travels in every Input packet, so a difference in any one tick is noticed even
if that tick's packet was lost. Both consoles go to Desync.

**The end of a match.** `endMatch()` keeps the finished match's inputs and still
answers a peer that is a few ticks behind. A console whose peer left the match
early steps to the peer's last recorded tick and then returns to Linked by itself.

**Losing the peer.** `stop()` sends Bye ten times over 1/6 s. Without one, 10 s
without a packet, or 10 s waiting for the same tick, gives Lost. Frames this
console did not attend (a map load, a freeze) do not count against the peer. A
peer that restarted and looks for a room again gives Lost within a second or two.

## Using it

- Call `poll()` every frame outside a match, also while a map loads if possible.
  It keeps the other console from counting the silence.
- `state()` may change inside `poll()`, `exchange()` and `report()`. Check it after
  `exchange()` returns false: Lost, Desync or Linked end the match.
- Show "waiting" only after some false frames in a row (20, say): single ones are
  pacing and ordinary jitter.
- The game must depend on nothing but the seed, the settings and `in[]`: not on time, on
  sound, on addresses in memory or on memory that was never written.
- `start()` blocks for some tens of milliseconds and `stop()` for about 1/5 s.

## What is proven

- Desktop test: 0-60 % loss, duplicates, reordering, 2 s silences, freezes, both
  kinds of quitting, restarts, version mismatch, 20 rematches in a room, lost
  start packets, a one-hour match with drifting clocks, a third and fourth console.
- Two emulated consoles (melonDS, 2026-12-26): 6 full matches and an abandoned one in two rooms, 22,200
  ticks, no desync, no wrong pad, no lost packet; Lost after a guest left;
  WrongVersion on both; sound playing with the radio on; program exit with the
  radio on.
- **Not proven: real hardware.** The radio code is Smash64DS_Port's, but this
  build has not run on a console. melonDS carries no foreign traffic, so its
  zero loss says nothing about a real room. The DSi's radio switch
  (`gpioSetWlModule`) has never run.
- melonDS runs each console at its own speed, so on a busy PC one waits for the
  other. Those stalls come from the PC, not from the protocol.
