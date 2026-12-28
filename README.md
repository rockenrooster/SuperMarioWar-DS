<h1 align="center">Super Mario War DS</h1>

<p align="center">
  <img src="docs/pictures/match.gif" alt="Four players fighting" width="512">
</p>

<p align="center">
  <b>Stomp your friends, on the Nintendo DS.</b><br>
  A port of the fan-made deathmatch game <a href="https://github.com/mmatyas/supermariowar">Super Mario War</a>:
  up to four players, computer players included,<br>on one DS or on two over local wireless. Also for Android phones.
</p>

<p align="center">
  <img alt="Runs on Nintendo DS and melonDS" src="https://img.shields.io/badge/runs_on-Nintendo_DS_%7C_melonDS-e60012">
  <img alt="1 to 4 players" src="https://img.shields.io/badge/players-1--4,_wireless-2f80ed">
  <img alt="110 characters" src="https://img.shields.io/badge/characters-110-f39c12">
  <img alt="GPL-2.0 licence" src="https://img.shields.io/badge/licence-GPL--2.0-3c9d5d">
</p>

<p align="center">
  <a href="../../releases/latest"><b>Download</b></a> ·
  <a href="#controls">Controls</a> ·
  <a href="#play-over-wireless">Wireless</a> ·
  <a href="#on-android">Android</a> ·
  <a href="#build-it-yourself">Build it</a> ·
  <a href="#credits">Credits</a>
</p>

> **Tested in melonDS, not yet on a real DS.** If you try it on hardware, please
> [tell me how it went](../../issues). [What to look for](docs/HARDWARE_TEST.md).

## The game

Jump on the other players' heads. This is the original game's own code, running on the DS,
with its content:

- **All 22 game modes,** from Classic, Coins and Capture the Flag to King of the Hill,
  Survival and Boxes, plus the boss fights and the other minigames.
- **All maps:** 290 to choose from, with map filters, and those of the worlds.
- **Worlds, tours and tournaments,** with the bonus houses and the bonus wheel.
- **110 characters,** four teams, and computer players in five strengths.
- **Every item, block, enemy and hazard,** both graphics packs, all music and sounds.
- **Made for the DS:** menus and scores on the lower screen, big enough to read and to touch. Alone
  on a DS, the camera follows you and a small map shows the rest; two on one DS see the whole arena.
- **Smooth:** 60 frames a second in the emulator, on every map.

<table>
  <tr>
    <td align="center"><img src="docs/pictures/world.png" alt="A world map" width="256"><br><sub>Worlds</sub></td>
    <td align="center"><img src="docs/pictures/share.png" alt="Two players choose their characters on one DS" width="256"><br><sub>Two players on one DS</sub></td>
    <td align="center"><img src="docs/pictures/modes.png" alt="The settings of a match, with its map" width="256"><br><sub>22 modes, 290 maps</sub></td>
  </tr>
</table>

## Get it

Download `SuperMarioWar.nds` from the [latest release](../../releases/latest). Copy it to a
DS flashcart, or open it in [melonDS](https://melonds.kuribo64.net/).

For a phone with Android 8 or later, download `SuperMarioWar.apk` there, open it and allow the
installation. [More about the Android version](#on-android).

## Controls

| | One player on this DS | Two: left side | Two: right side |
| --- | --- | --- | --- |
| **Move** | D-pad | D-pad left, right | Y, A |
| **Jump** | A or B | D-pad up | X |
| **Run, pick up, throw** | hold X or Y | hold L | hold R |
| **Drop down, enter a pipe** | D-pad down | D-pad down | B |
| **Use the stored item** | L or R | SELECT | START |
| **Pause** | START, or touch **Pause** | touch **Pause** | the same |
| **Leave the match** | SELECT, or touch **Leave** | touch **Leave** | the same |

All menus are on the lower screen: use the buttons or the stylus. Left and right change a value.
You can change the buttons under **Controls**.
Hold the button for a higher jump. A running jump goes higher still.

## Play over wireless

Two consoles with the same version of the ROM. Each can have one or two players, and
computer players fill up the rest. There is no access point, internet or setup involved.

1. Both choose **Wireless Play** in the main menu.
2. One chooses **Open a Room**, the other **Join a Room**.
3. Both show **Connected!** with the other player's name. Once both have chosen **Go On**, you are
   in the main menu together: everything you choose happens on both, and the first console's
   settings count. The green bars at the top right of the menus mean that you are linked.
4. **Leave the Room** in the main menu ends it for both, and brings back your own settings.

To try it on a PC, open a second window in melonDS with **System > Multiplayer > Launch
new instance** and load the ROM in both.

## On Android

<p align="center"><img src="docs/pictures/android.png" alt="A match on a phone, with touch controls" width="600"></p>

The same game, sideways on a phone with Android 8 or later: the original's pictures at full size, the
whole arena in view, touch controls or up to three game controllers, and wireless play for two phones
on the same Wi-Fi. [docs/ANDROID.md](docs/ANDROID.md) has the controls and how to build it.

## Build it yourself

You need [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the NDS tools
(devkitARM, calico, libnds and libfat). To convert the original's data you also need git,
Python 3 with Pillow, numpy and lz4, ffmpeg, and g++ and make for Windows. Then:

```powershell
.\build.ps1
```

The first time, this downloads the original game (code and data) into `smw-upstream` and
converts it, which takes a few minutes. The result is `SuperMarioWar.nds`.

<details>
<summary><b>How the source is laid out</b></summary>

| Folder | What it holds |
| --- | --- |
| `game` | The original's source, with small changes for the DS |
| `src/plat` | What the game needs from outside: files, drawing, sound, buttons |
| `src/ds` | That on the DS: both screens, sound, card |
| `src/android`, `android` | That on a phone ([the Android version](docs/ANDROID.md)) |
| `src/room` | The wireless room, for both |
| `src/host` | That on a PC, for the tests and for drawing the maps in advance |
| `src/net`, `src/arm7` | Local wireless ([how it works](docs/netcode/wireless.md)) |
| `tests`, `tools` | Tests, asset converter, emulator scripts |

[docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md) explains the parts.

</details>

<details>
<summary><b>Tests</b></summary>

`python tests/run.py` plays every map and random menu sessions on the PC, with memory and
undefined behaviour checks (needs clang), and tests the wireless protocol.

These run the ROM on Windows in emulated consoles, and compare it with the PC build:
`maps_test.py` (all maps), `long_test.py`, `menus_test.py`, `share_test.py`, `save_test.py` and
`wireless_test.py` in
`tools/emu`. They expect two custom melonDS builds in `emulators/melonds` and
`emulators/melonds-mp`. The first is the
[Smash 64 DS port's build](https://github.com/rockenrooster/Smash64DS_Port/releases/tag/melonds-aa8850cb);
the two-console one is not published yet.

[docs/STATUS.md](docs/STATUS.md) lists what has been checked and what has not.

</details>

## What it leaves out

The level and world editors, and internet play, which local wireless replaces. Four people
need two consoles. [docs/STATUS.md](docs/STATUS.md) has the details and the small differences.

## Credits

- **[Super Mario War](https://github.com/mmatyas/supermariowar)** by Florian Hufsky, Two52,
  Mátyás Mustoha and many contributors: the game, its rules, art, sounds and music. The
  maps carry their authors' names.
- **[devkitPro](https://devkitpro.org)**, calico and libnds by fincs, WinterMute and others.
- **[melonDS](https://melonds.kuribo64.net/)** by Arisotura and contributors.
- The wireless radio code comes from the [Smash 64 DS port](https://github.com/rockenrooster/Smash64DS_Port).

The code is under the [GNU GPL, version 2](LICENSE), like the original. A few files in
`src/arm7` carry their own licence notices.

This is a free fan project. It is not made, endorsed or sponsored by Nintendo. Mario and the
other characters belong to their owners.
