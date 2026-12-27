# How it works

    game/        the original's source, changed as little as possible
    src/plat/    what it needs from outside: files, drawing, sound, buttons
    src/ds/      that on the DS          src/host/   and on the PC, for the tests
    src/net/     the wireless protocol   src/arm7/   the ARM7 with the radio

**The game's code.** `game/common` and `game/smw` are upstream's folders. Gone are the internet
play, joystick and window code, log output, exceptions and what only the editors need. Places
that differ say "DS port". The headers in `src/plat/compat` stand in for `SDL.h` and
`<filesystem>`. Floating point stays: the ARM9 computes it in software, with the same results
as a PC.

**Drawing.** The original copies parts of pictures to a 640x480 screen. `gfxSprite` passes each
copy to `plat::showSource`, and on the DS each one becomes a textured rectangle of the 3D
hardware, nearer than the one before. The projection scales 640x480 to 256x192. The pictures
are scaled down in advance, frame by frame. A match shows 40 to 150 rectangles, a world map
about 600.

**Maps.** An arena has up to 1200 tiles in four layers. The PC build draws every map once
(`src/host/Bake.cpp`), and `tools/assets/pack.py` stores the result: a bitmap for what is
behind the players, a texture for what is in front of them, the blocks that move, the moving
platforms, the preview and the thumbnail.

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
