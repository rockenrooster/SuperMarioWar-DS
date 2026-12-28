# How it works

    game/        the original's source, changed as little as possible
    src/plat/    what it needs from outside: files, drawing, sound, buttons
    src/ds/      that on the DS          src/host/   and on the PC, for the tests
    src/net/     the wireless protocol   src/arm7/   the ARM7 with the radio
    src/room/    finding each other, and the lockstep
    src/android/ what replaces src/ds on a phone (ANDROID.md)

**The game's code.** `game/common` and `game/smw` are upstream's folders. Gone are the internet
play, joystick and window code, log output, exceptions and what only the editors need. Places
that differ say "DS port". The headers in `src/plat/compat` stand in for `SDL.h` and
`<filesystem>`. Floating point stays: the ARM9 computes it in software, with the same results
as a PC.

**Drawing.** The original copies parts of pictures to a 640x480 screen. `gfxSprite` passes each
copy to `plat::showSource`, and on the DS each one becomes a textured rectangle of the 3D
hardware, nearer than the one before. The projection scales 640x480 to 256x192. The pictures
are scaled in advance, frame by frame; `ZOOM` in `tools/assets/pack.py` lists those that keep
more pixels, because `plat::setView` or the menus show them bigger. Letters are never scaled:
one pixel of a letter is one of the DS. A match shows 40 to 150 rectangles, a world map about 400.

**Menus.** The original's menus run, but are not drawn. Every control describes itself as cells
(`game/common/ui/Cells.h`): a button, a choice, a switch. `UI_Menu` moves between the cells, and
`src/ds/Lower.cpp` draws them on the lower screen. A touched cell goes to the game as its number
in place of the console's buttons, so touching works over wireless too. The upper screen shows
only the controls that call `ShowOnTop()`: the map, the teams, the world. What would otherwise
happen unseen (settings saved, something cleared, the other player left the match) is said for a
moment in the last line: `ui_notice()`. On linked consoles `ui_who()` gives "You" or the other
console's name.

**The closer view.** `game/smw/Camera.cpp` follows this console's player with `plat::setView(5, 4, ...)`.
Everything drawn 5:4 then uses pictures at half the original's size, 16 pixels a tile, which the pack
has next to the usual ones (`NEAR` in `pack.py`), and the background scrolls. The camera has no
effect on the match.

**Maps.** An arena has up to 1200 tiles in four layers. The PC build draws every map once
(`src/host/Bake.cpp`), and `tools/assets/pack.py` stores the result: a bitmap for what is
behind the players, a texture for what is in front of them, the blocks that move, the moving
platforms, the thumbnail and the small map. Large platforms, such as a whole airship, are
blocks of 80 x 80, each different one stored once. The menus preview a map with the same pictures.

**Memory.** The program takes 0.7 MB, the rest of the 4 MB is heap; about 1.2 MB of it is used.
Textures live in 384 KB of video memory. What was not drawn for longest makes room for what
is missing; a match loads its pictures before it starts.

**Data.** `builds/nitro/data.pak` in the ROM's file system. Music is streamed from the card as
ADPCM and unpacked by the ARM9.

**Wireless.** See [netcode/wireless.md](netcode/wireless.md): linked consoles restart the game
with the same settings and seed, and then run every frame with the buttons of both.

**Checks.** `game_digest()` sums up the state of a match. The same match gives the same digest
after every frame on the DS and on the PC, so the PC build can test the rules quickly and the
emulator only has to confirm them.
