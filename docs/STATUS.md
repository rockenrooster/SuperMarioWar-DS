# Status

2026-12-27. The DS port runs the original game's own code (upstream commit `051723d`),
on top of a small replacement for SDL. Version 1.0 was a rewrite of one mode on one map.

## What is in it

| | Original | DS |
| --- | --- | --- |
| Game modes | 22, and bonus house, pipe, 3 bosses, boxes | all |
| Maps | 290 to choose, 208 of the worlds, 6 of the minigames | all |
| Worlds, tours, tournaments, minigames | 15 worlds, 12 tours | all |
| Players | 1 to 4, computer players, teams | the same |
| Characters | 110 | all, in all team colours |
| Items, blocks, enemies, hazards | | all |
| Graphics packs | Classic, Retro | both |
| Music, sounds, announcer | 42 tracks, 55 sounds | all |
| Options | | all but those below |

## Checked

In the [accurate melonDS build](https://github.com/rockenrooster/Smash64DS_Port/releases/tag/melonds-aa8850cb)
of the Smash 64 DS port (interpreter, DS mode):

- **The rules are the original's.** Every one of the 504 maps, with all 28 modes in turn
  and four computer players, or one idle person and three, gives the same state after each of 400 ticks on the DS as in the
  PC build of the same code (`maps_test.py`). Eight matches still agree after 10,000 ticks
  (`long_test.py`).
- **Speed.** 95 % of the ticks of every map take at most 128 of the 263 scanlines of a frame, 224 in the closer view; the
  slowest menu and world sessions 192. Over all maps 99 % fit into a frame. The rest are mostly
  the ticks that load a match, up to a quarter of a second. After a late frame the game runs a
  tick without drawing it, so it keeps its speed.
- **Menus.** 48 sessions of random buttons through menus, tournaments, all 12 tours and 12 of the 15 worlds
  end in the same state as on the PC, with the same pictures (`menus_test.py`).
- **Two people on one console,** and the stylus: menus, pause, leaving (`share_test.py`).
- **What the menus say** after something was done, alone and linked (`feedback` in `tests/run.py`).
- **Settings** survive switching off, on an emulated memory card (`save_test.py`).
- **Wireless.** Two emulated consoles find each other, restart together, say so, and play in lockstep
  without a difference, with one and with two people on each. One leaves the match or the room, or is
  switched off: the other notices (`wireless_test.py`).

The Android version has its own list in [ANDROID.md](ANDROID.md).

On the PC (`python tests/run.py`): all maps and 96 random sessions with address and undefined
behaviour checks, a restart that plays like a fresh start, and the wireless protocol over a
simulated lossy link.

## Not checked

- **Real hardware.** Nothing here has run on a DS. The ROM is 51 MB and reads its data while it
  runs, so the flashcart and its loader matter: the loader must pass the ROM's path (argv).
  See [HARDWARE_TEST.md](HARDWARE_TEST.md).
- **How it sounds.** The tests are silent. Only the converted samples and the sound hardware's
  registers were looked at.
- **Whole tours, tournaments and worlds** from beginning to end. The sessions above start
  them and play parts.
- **The ordinary melonDS release,** and wireless between real consoles with this version.

## Left out, and why

- **The level editor and the world editor.** Separate programs for mouse and keyboard, which
  write files that the game then loads. The ROM's data is read-only.
- **Internet play.** The original's needs its own server and up to four PCs. Local wireless
  replaces it: two consoles, each with one or two players, so four people need two consoles.
- **Frame limit, window size, "Refresh Maps", typing a letter to find a map, screenshots,
  joysticks and mouse.** There is nothing on a DS that they could do.

## Different from the original

- 59.8 frames a second instead of 62: the DS screen sets the pace. Everything runs 3.5 % slower.
- **One person on a DS sees the arena closer:** 16-pixel characters, a camera that follows, the
  numbers of the others at the edges, and a small map on the lower screen with everybody, the view
  and what the mode is about (coins, eggs, flags, the hill). Linked consoles each follow their own
  player. Two people on one DS, or none, see all of the arena, at 256x192.
- The game starts with one person against two computer players and, in Classic, 5 lives.
- Maps, worlds and tours are shown with readable names (`game/common/MapTitles.cpp`); the files,
  and the order in the lists, are the original's.
- **The menus are made for the DS.** They are lists on the lower screen, for the buttons or the
  stylus, with left and right changing a value directly. The upper screen shows the map, the teams
  or the world. Pause and leaving a match are there too.
- Scores, stored items, hearts, cards and the seconds until a player is back are on the lower
  screen, not over the arena. So "Score Location" is not among the options.
- The world map shows 16 x 12 tiles around the player instead of 20 x 15.
- The title, credits and what Toad says in a bonus house are on the lower screen.
- The controls follow the original's keyboard rules, as the d-pad is not a stick: Down alone
  drops through a ledge.
- Music is one channel at 32 kHz, sounds are at 22 kHz.
- Spotlights have hard, straight-edged steps two pixels high.
- Changed options are saved when you go back to the main menu, not only before the next match.
- In the menus of a tournament or world, two people on one DS take turns with all of its buttons;
  up to 2.1 the second one's turn could not be played.
- B in the main menu does nothing; the original's Escape key ends the program there. "Exit"
  still does, after a question.
- Changes to the player's map filters are saved with the settings, not in the filter files.

- The clock of the modes that have one is large, in the middle of the upper edge.
- Several see-through pictures over each other (the swirl of a player who appears) are paler than
  on the PC: the DS's 3D hardware does not add up their opacity.

## Faults of the original that are fixed here

They would have crashed the DS, or let two linked consoles drift apart:

- The computer players recognise objects by a number that nothing ever set.
- Memory that was never freed: the stages of every world that was shown (12 KB for each match on the DS), a list of
  the scoreboard, and what a computer player notes while it stares at a goal. `leaks` in `tests/run.py` watches this.
- Reads past the ends of the map's tables next to the left and right edge.
- Objects that are carried when a match ends touched their deleted owner.
- The boss minigame's cards wrote into another mode's variables.
- After a match, the preview of a world used one that was not loaded.
- Some objects read variables before anything was stored in them; new memory is now zero.
