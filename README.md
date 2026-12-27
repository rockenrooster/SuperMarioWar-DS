<h1 align="center">Super Mario War DS</h1>

<p align="center">
  <img src="docs/pictures/match.gif" alt="Toad and Luigi fighting on Mr. Island" width="512">
</p>

<p align="center">
  <b>Stomp your friends, on the Nintendo DS.</b><br>
  A port of the fan-made deathmatch game <a href="https://github.com/mmatyas/supermariowar">Super Mario War</a>:
  one player against the computer,<br>two players on one DS, or two consoles over local wireless.
</p>

<p align="center">
  <img alt="Runs on Nintendo DS and melonDS" src="https://img.shields.io/badge/runs_on-Nintendo_DS_%7C_melonDS-e60012">
  <img alt="1 or 2 players" src="https://img.shields.io/badge/players-1--2,_wireless-2f80ed">
  <img alt="16 characters" src="https://img.shields.io/badge/characters-16-f39c12">
  <img alt="GPL-2.0 licence" src="https://img.shields.io/badge/licence-GPL--2.0-3c9d5d">
</p>

<p align="center">
  <a href="../../releases/latest"><b>Download the ROM</b></a> ·
  <a href="#controls">Controls</a> ·
  <a href="#play-over-wireless">Wireless</a> ·
  <a href="#build-it-yourself">Build it</a> ·
  <a href="#credits">Credits</a>
</p>

> **Tested in melonDS, not yet on a real DS.** If you try it on hardware, please
> [tell me how it went](../../issues). [What to look for](docs/HARDWARE_TEST.md).

## The game

Jump on the other player's head. Whoever runs out of lives first loses. Mind the
piranha plants, ride the moving platform, and use the two linked pipes to get behind
somebody. The arena joins up left and right.

- **Three ways to play:** against the computer (Easy to Expert), two players sharing
  one DS, or two consoles over wireless.
- **16 characters:** Mario, Luigi, Wario, Toad, Peach, Yoshi, DK, Bowser, Boo, Shy Guy,
  Link, Samus, Kirby, Mega Man, Pikachu and Sonic.
- **The real thing:** movement, stomps and collisions are ported from the original
  game's source, with its own art, sounds and music.
- **Smooth:** the emulator runs it at a steady 60 frames a second.

<table>
  <tr>
    <td align="center"><img src="docs/pictures/setup.png" alt="Choosing characters, lives and level" width="256"><br><sub>Pick characters, lives and level</sub></td>
    <td align="center"><img src="docs/pictures/duel.png" alt="Two players on one DS" width="256"><br><sub>Two players on one DS</sub></td>
    <td align="center"><img src="docs/pictures/wireless.png" alt="A wireless room" width="256"><br><sub>A wireless room</sub></td>
  </tr>
</table>

## Get it

Download `SuperMarioWar.nds` from the [latest release](../../releases/latest). Copy it to a
DS flashcart, or open it in [melonDS](https://melonds.kuribo64.net/).

## Controls

| | One player, or wireless | Two on one DS: left side | Two on one DS: right side |
| --- | --- | --- | --- |
| **Move** | D-pad | D-pad left, right | Y, A |
| **Jump** | A or B | D-pad up | X |
| **Run** | hold X, Y, L or R | hold L | hold R |
| **Drop down, enter a pipe** | D-pad down | D-pad down | B |
| **Pause** | START | START | START |

Hold the button for a higher jump. A running jump goes higher still. The menus also work
with the stylus.

## Play over wireless

Each player needs a DS and the same version of the ROM. There is no access point,
internet or setup involved.

1. One player chooses **Wireless: open a room**.
2. The other chooses **Wireless: join a room**, then **Ready**.
3. The first player chooses **Start the match**. After a match you are both back in the
   room for another.

To try it on a PC, open a second window in melonDS with **System > Multiplayer > Launch
new instance** and load the ROM in both.

## Build it yourself

You need [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the NDS tools
(devkitARM, calico and libnds). On Windows:

```powershell
.\build.ps1
```

Elsewhere, set `DEVKITPRO` and `DEVKITARM` and run `make`. Both write
`SuperMarioWar.nds`. The converted art and sound are in the repository. To convert them
again, run `python tools/assets/build.py` (Python 3 with Pillow and numpy, and ffmpeg).

<details>
<summary><b>How the source is laid out</b></summary>

| Folder | What it holds |
| --- | --- |
| `src/sim` | The match: a fixed-point port of the original's rules, without any hardware calls |
| `src/app` | Menus, match loop, drawing, computer player |
| `src/hw` | Screens, sprites, text, sound |
| `src/net`, `src/arm7` | Local wireless ([how it works](docs/netcode/wireless.md)) |
| `assets/upstream-selected` | The original's files that this port uses |
| `gen` | The same files converted for the DS |
| `tests`, `tools` | Tests, asset converter, emulator scripts |

</details>

<details>
<summary><b>Tests</b></summary>

`sh tools/test.sh` checks the rules and the wireless protocol on the PC. It needs a desktop
g++.

`python tools/emu/game_test.py` and `python tools/emu/wireless_test.py` play the ROM with
real key presses in one and two emulated consoles. They run on Windows and expect two
custom melonDS builds in `emulators/melonds` and `emulators/melonds-mp`. The first is the
[Smash 64 DS port's build](https://github.com/rockenrooster/Smash64DS_Port/releases/tag/melonds-aa8850cb);
the two-console one is not published yet.

[docs/STATUS.md](docs/STATUS.md) lists what has been checked and what has not.

</details>

## What it leaves out

The original has more than twenty modes, power-ups and hundreds of maps for up to four players.
This port is one map (Mr. Island), two players and the "Classic" mode. That map has no
item blocks, so there are no power-ups.

## Credits

- **[Super Mario War](https://github.com/mmatyas/supermariowar)** by Florian Hufsky, Two52,
  Mátyás Mustoha and many contributors: the game, its rules, art, sounds and music. The
  Mr. Island map is by MrMister.
- **[devkitPro](https://devkitpro.org)**, calico and libnds by fincs, WinterMute and others.
- **[melonDS](https://melonds.kuribo64.net/)** by Arisotura and contributors.
- The wireless radio code comes from the [Smash 64 DS port](https://github.com/rockenrooster/Smash64DS_Port).

The code is under the [GNU GPL, version 2](LICENSE), like the original. A few files in
`src/arm7` carry their own licence notices.

This is a free fan project. It is not made, endorsed or sponsored by Nintendo. Mario and the
other characters belong to their owners.
