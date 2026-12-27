# Status

2026-12-26. The game was rewritten. The earlier ROM did not work: its lower screen stayed
black, starting a match crashed it (a 12 KB map structure on the DS's 16 KB stack), and
Host/Join needed a Wi-Fi access point.

## Works, checked in the accurate melonDS

Checked with real key presses in the [Smash64DS melonDS build](https://github.com/rockenrooster/Smash64DS_Port/releases/tag/melonds-aa8850cb) (JIT off, DS mode):

- Title, menus (buttons and touch), help, character, lives and level choice.
- One player against the computer, from start to winner, play again, pause, leave.
- Two players on one DS.
- Wireless with two linked consoles: room, characters, whole matches with the same winner
  and lives on both, back to the room, rematch, one player leaving.
- Speed: a tick every frame. A normal frame uses about 5 of 263 screen lines, the busiest
  one 173.
- Sound: music and effects run on the sound channels, and the music loops.

`tools/test.sh` checks the rules on the PC (200 computer matches, 100,000 random ticks run
twice with equal results) and the wireless protocol under up to 60 % packet loss.

## Not checked

- **Real hardware.** Nothing here has run on a DS. The radio code comes from Smash64DS,
  where it has, but this build has not. See [HARDWARE_TEST.md](HARDWARE_TEST.md).
- **How it sounds.** The emulator runs were muted; only the sound registers and the
  converted samples were checked.

## Differences from upstream

- One map, two players, "Classic" mode. No power-ups: this map has no item blocks.
- Upstream kills a player who stands still for five seconds. This does not.
- Pressing Down alone drops through a ledge, as upstream does on a keyboard.
- The speed is 60 ticks a second against upstream's 62.
