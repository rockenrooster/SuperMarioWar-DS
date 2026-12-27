# Goal

All of [Super Mario War](https://github.com/mmatyas/supermariowar) on the Nintendo DS: every
game mode, map, world, tour, character, item and enemy, playing as closely to the original as
makes sense on a DS, at 60 frames a second (95 % of the frames ready in time).

Version 1.0 had a smaller goal: one mode on one map for two players.

## How

- **The original's own code** runs on the DS, over a small layer that replaces SDL, files and
  sound ([HOW_IT_WORKS.md](HOW_IT_WORKS.md)). So its rules need no second version.
- **The rules are the original's, the screens are the DS's.** The upper screen shows the arena, the
  lower one the menus and scores, at a size to read and to touch. Where the original's look does
  not work on a DS, the DS wins.
- **Up to four players:** one or two people on each of one or two consoles, the rest computer
  players. Two consoles play over local wireless, in lockstep.
- **One ROM** for both consoles, with all data inside.

## Limits that do not move

- 4 MB of memory for code and data, 656 KB of video memory.
- Everything that decides a match depends only on the settings, the seed and the buttons, or
  linked consoles drift apart.

## Not part of it

The level and world editors, internet play, single-card Download Play.

## Done when

1. All content is in, and what is left out is listed with its reason in [STATUS.md](STATUS.md).
2. The DS plays every map tick for tick like the PC build, in time for 60 frames a second.
3. It has run on real consoles ([HARDWARE_TEST.md](HARDWARE_TEST.md)). This needs a person.
