# SuperMarioWar Upstream Survey — Source, Build & Asset Formats

**Date:** 2026-06-26
**Purpose:** Inform the NDS port (sub-projects 2–7) with real facts from the SMW
upstream codebase. Surveyed from `smw-upstream/` (cloned shallow from
`github.com/mmatyas/supermariowar`).

> **Note:** the `data/` submodule (actual art/audio/maps) is **not checked out**.
> Format facts below are confirmed from the loader source; per-file sizes/counts for
> the full shipping asset set require `git submodule update --init` (the
> `supermariowar-data` repo). The 56 `.map` files in `testmaps.zip` are present and
> were used for map-size sampling.

---

## Critical corrections to the original design spec

The brainstorming-phase assumptions were wrong on three counts; this doc supersedes them:

| Assumption in `2026-06-26-nds-port-design.md` | Reality |
|---|---|
| "minimal yaml parser" needed | **No YAML anywhere.** Config is **toml11 (TOML)**; asset manifests are hand-rolled **INI**. |
| zlib needed for assets | **zlib is for network savegame compression only** — which we're cutting. **No zlib needed.** |
| SDL1.2 | **SDL2** (release-2.32.10), plus SDL2_image (PNG) and SDL2_mixer (OGG). |
| (implicit) C++11/14 | The core requires **C++20**. ✅ Verified: devkitARM 15.2.0 compiles C++20 (concepts+ranges) cleanly. |
| Map is single-screen, ~256×192 | Source map is **640×480** (20×15 tiles × 32px). Needs a scrolling viewport or 16px tiles on the 256×192 DS screen. |

---

## 1. Build system & dependencies

- **FetchContent-based** vendoring (on-demand) with `find_package` fallbacks. See
  `CMakeLists.txt` (root) and `cmake/BundledDeps.cmake`.
- **Language floor: C++20** (`src/common/CMakeLists.txt:82`, `target_compile_features(... cxx_std_20)`).
- **Targets:** `CommonFiles` (core gameplay + SDL gfx/audio, static lib), `smw` (main game exe),
  `smw-leveledit`, `smw-worldedit`, `smw-server`, `smw-tests`. Subdirs of `smw/`:
  `player_components/`, `menu/`, `gamemodes/`, `objects/`, `ui/`.

| Dependency | Version | Needed for core game? |
|---|---|---|
| **SDL2** | 2.32.10 | Yes — rendering/input/window (to be replaced by libnds) |
| **SDL2_image** | 2.8.8 (PNG backend only) | Yes — PNG/BMP loading (replace with libnds PNG) |
| **SDL2_mixer** | 2.8.1 | Yes — OGG music + WAV SFX (replace with libnds audio) |
| **toml11** | v4.4.0 | Yes — config parsing (replace with a minimal TOML reader) |
| **zlib** | 1.3.2 | **No** — network savegame compression only; cut with netcode |
| **ENet** | custom fork | **No** — cut with netcode (multi-cart uses libnds dswifi instead) |
| doctest | — | No — tests only |

**Existing portability seams (important — these help us):**
- `-DNO_NETWORK=ON` cleanly removes ENet + server + netplay UI; `smw` gets `NETWORK_DISABLED`.
- **Emscripten platform file** (`cmake/PlatformEmscripten.cmake`) is the precedent for swapping
  the SDL backend via a platform file — the template for our libnds backend.
- **`NetworkLayer` is an abstract base** with a ready-made **NULL no-op backend**
  (`src/smw/platform/network/null/NetworkLayerNULL.h`) — a clean seam to drop in a dswifi backend.
- **SDL is well-isolated**: ~7 files contain the heavy SDL surface (see §3 below).

## 2. Source structure (for the hybrid strategy)

Total: **536 .cpp/.h files**. Layout (`src/`):

| Dir | Files | Lines | Role | Port action |
|---|---|---|---|---|
| `common/` | 107 | ~20k | Engine core: gfx, map, tilesets, sfx, input, UI base, objects base, eyecandy, platforms, game values, file IO, RNG | **Lift** (swap gfx/sfx/input/FileIO) |
| `smw/` | 405 | ~49k | Main game: states, player, AI, gamemodes, objects, menus, UI, world/tour, net glue, `main.cpp` | **Lift** gameplay; drop net/menu/world |
| `common_netplay/` | 5 | 566 | Net abstraction (`NetPeer`, `NetworkEventHandler`) + ENet impl | **Drop** |
| `server/` | 16 | 1.6k | Matchmaking server (separate binary) | **Drop** |
| `leveleditor/` | 1 | 5,258 | Level editor | **Drop** |
| `worldeditor/` | 1 | 4,816 | World editor | **Drop** |
| `screenshot/` | 1 | 363 | Map screenshot tool (no CMakeLists) | **Drop** |

### Gameplay core to LIFT
- `smw/player.cpp` (**2,988 lines** — biggest gameplay file), `player.h`, `player_components/` (24
  files: collisions, cape, wings, tail, tanooki, shield, etc.)
- `smw/ai.cpp` (1,179) — CPU logic → `COutputControl`
- `smw/objects/` — blocks/, carriable/ (`CO_*`), moving/ (`MO_*`: fireball, hammer, shell…),
  powerup/ (`PU_*`, ~25), walkingenemy/ (`WE_*`), overmap/ (`WO_*`)
- `smw/ObjectContainer.h/.cpp` — owns live objects; globals `objectcontainer[3]`, `noncolcontainer`
- `common/map.cpp` (2,456) + `map/MapReader*` — tilemap + binary `.map` parsing (portable)
- `common/movingplatform.cpp` (1,350), `MovingPlatformPaths`
- `common/ObjectBase.h` (`CObject` base, collision helpers)
- `smw/gamemodes/Domination.cpp/.h` — **`CGM_Domination`** (small; our one mode) + base `GameMode`
- `common/GameValues.cpp` (560), `Score.h` — scoring/round/lives
- `smw/GSGameplay.cpp` (2,691) — in-match frame loop

### Platform layer to REWRITE (~7 files, well-bounded)
- `common/gfx/gfxSDL.cpp/.h`, `gfxSprite.cpp/.h`, `gfxFont.cpp/.h`, `gfxPalette.cpp`,
  `common/gfx.cpp/.h` (425) — all SDL rendering. **Reimplement against libnds (OAM/BG/VRAM).**
- `common/sfx.cpp/.h` — **the entire SDL_mixer surface** (all 24 `Mix_*` calls). Replace with libnds
  audio (MAXMOD or streaming).
- `common/input.cpp/.h` — `CPlayerInput::Update(SDL_Event)` maps SDL events to `COutputControl`.
  **Reimplement `Update` to read libnds keypad/touch.** Downstream code uses the abstracted struct.
- `common/FileIO.cpp/.h` — only uses `SDL_endian.h` for byte-swap; replace with `<stdint.h>`.
- `common/FileList.cpp`, `MapList.cpp`, `util/DirIterator` — directory enumeration via `<filesystem>`;
  adapt to libnds FAT (`fatInitDefault`, `fat:` paths).

### Structural coupling (the main porting friction)
There is **no formal HAL**, but SDL is confined. The one structural leak: **`extern SDL_Surface*
screen;` and `extern SDL_Surface* blitdest;`** plus `SDL_Rect`/`SDL_Event` referenced in ~10
draw/input files (`GSGameplay.cpp`, `GSMenu.cpp`, `GSSplashScreen.cpp`, `world.cpp`, `eyecandy.cpp`,
`map.cpp`, `movingplatform.cpp`, `ui/MI_Image.cpp`, `ui/MI_MapPreview.cpp`). Mitigation: keep
`SDL_Rect` as a trivial `{x,y,w,h}` POD typedef and provide stub `screen`/`blitdest` targets (or a
thin `Rect`/`gfxTarget` abstraction) early to unblock compilation of the lifted core.

### Globals / god objects (porting hazards)
`game_values` (`CGameValues`, central config+round state), `rm` (`CResourceManager`, owns all
sprites/fonts/sounds), `gamemodes[GAMEMODE_LAST]`, `objectcontainer[3]` + `noncolcontainer`,
`g_map`. No true singletons (no static-instance getters) but `extern` globals act as implicit ones.
**Strategy: keep the global table as-is; only swap implementations behind gfx*/sfx*/input/NetworkLayer.**

## 3. Asset & data formats

> Assets ship as **loose files** — no archive/container, no PHYSFS, no runtime zip. Resolved by
> `convertPath()` (`src/common/path.cpp:125`). `data/` submodule not yet checked out.

### Graphics
- **PNG (preferred) + BMP (legacy)**, loaded via `IMG_Load` (`gfxSprite.cpp:40`).
- **32-bit RGBA at runtime** (converted to screen format); magenta `#FF00FF` is the transparency
  color key (`gfxSprite.h:103`); per-surface alpha for some eyecandy. **No native indexed storage.**
- Layout: a "graphics pack" `gfx/packs/<PackName>/` with subfolders `blocks/`, `powerups/`,
  `eyecandy/`, `modeskins/`, `modeobjects/`, `backgrounds/`, `menu/`, `tilesets/`. Player skins in
  `gfx/skins/`. `Classic` is always the fallback.
- **Player skin = fixed 192×32 strip = 6 frames × 32×32** (`gfx.cpp:216-260`); frame indices are the
  hardcoded `PGFX_*` constants. No animation metadata file.
- **Team coloring is already palette-swap based** (`createSkinSurface`, `gfx.cpp:84-137`, using a
  color-sheet palette image `gfxPalette.cpp`) — maps cleanly to DS palette banks (per-team palettes).
- **Tilesets** (`TilesetManager.cpp`): each tileset is a subdir with `large.png` (32×32 tiles),
  `medium.png` (16×16 — useful for DS!), `small.png` (8×8), and `tileset.tls` (binary: `int32 count`
  then `count × int32` TileType enums). Classic tileset ~30×30 tiles @ 32px ≈ 960×960.

### Maps (the most DS-relevant format)
- **Binary `.map`, little-endian**, via `BinaryFile` (`FileIO.cpp`). Header: 4× int32 version
  `{major,minor,patch,build}`; then a version-specific reader. **Port the v1.8.2 reader only**
  (`src/common/map/MapReader18xx.cpp`).
- **Fixed dimensions: 20×15 tiles × 4 layers** (`GlobalConstants.h`) = 640×480 at 32px.
- Load order (v1.8): autofilters, tileset table (by name), tile grid (per cell: 3×i8 tile ref + i8
  objectType + bool hidden), background name, switches, moving platforms, items, hazards, eyecandy,
  music category, warp locations/areas/exits, spawn areas, gamemode settings.
- **Size: ~11–15 KB each** (tile data dominates). Smallest test map present:
  `testmaps/000toomanyblocks.map` (11,098 B). To pick the smallest *real* map, check out the data
  submodule and size-sort `data/maps/*.map`.

### Audio
- **Music: OGG Vorbis** (`.ogg`), scanned in `music/game/<PackName>/` with a plain-text `Music.txt`
  manifest (INI grammar: `[land]`, `[underground]`, etc.). **44.1 kHz stereo — infeasible as-is on
  NDS; must transcode** to MAXMOD tracker format or low-rate raw/ADPCM.
- **SFX: WAV** via `Mix_LoadWAV`, individual files under `sfx/packs/<PackName>/` (~50+ hardcoded:
  `jump.wav`, `coin.wav`, `fireball.wav`…). Announcer clips via text manifest.
- **Mixer opened at 44100 Hz, AUDIO_S16, stereo, 2048-byte buffer** (`sfx.cpp:22`).

### Config / metadata
- **No YAML.** Config is **TOML** (toml11). Asset manifests are hand-rolled **INI** (`[section]` +
  comma/value lines, `#` comments), parsed with `std::getline` loops.
- Binary config via `BinaryFile`: `options.bin`, `tileset.tls`, `.map`.
- **Implication: a minimal hand-written INI/TOML reader suffices — no YAML library.**

### Compression
- **No asset compression.** zlib is used **only** in `src/smw/network/FileCompressor.cpp` (netplay
  savegame/state), linked as `smw_zlib`. Cutting netcode removes the only zlib use. **No zlib needed.**

---

## NDS porting implications (revised)

| Concern | Finding → action |
|---|---|
| C++20 core | ✅ devkitARM 15.2.0 supports C++20 (verified). Lift core as-is. |
| SDL2 rendering | Confined to ~7 gfx files. Reimplement `gfxSprite`/`gfxSDL`/`gfx.cpp`/`gfxFont`/`gfxPalette` on libnds. |
| SDL_mixer audio | Only `sfx.cpp`. Replace with MAXMOD/streaming. **Transcode OGG → tracker/low-rate; WAV → raw.** |
| SDL input | Only `input.cpp::Update`. Read libnds keypad/touch into `COutputControl`. |
| `screen`/`blitdest` globals | Provide stub targets + `SDL_Rect` POD typedef to unblock core compile. |
| 640×480 map on 256×192 screen | Scrolling viewport (top screen), or render 16px tiles (`medium.png` exists). |
| 32-bit RGBA sprites | Convert to 4bpp/8bpp indexed at build time; magenta → transparent; per-team palettes map to DS palette banks. |
| OGG @ 44.1kHz stereo | Transcode (MAXMOD or low-rate ADPCM). |
| Maps ~11–15 KB binary | Port v1.8.2 reader; fits RAM trivially. |
| No YAML/zlib/archives | Simpler pipeline. Loose files or a NitroFS layout. |
| Networking | Drop ENet; use libnds dswifi behind the existing `NetworkLayer` interface. |

## Sub-project 2 scope (corrected by this survey)

**Original (wrong):** port zlib, PNG, Tremor OGG, minimal YAML.
**Corrected:** there is **no zlib and no YAML** to port. Sub-project 2 becomes much smaller:
1. **PNG decode** for libnds (libpng port, or a build-time converter + npo at runtime).
2. **A minimal TOML reader** (replacing toml11) — small; or convert config to a simpler format at
   build time.
3. **Audio transcode pipeline** (build-time, PC-side): OGG → MAXMOD tracker or low-rate raw;
   WAV → raw. (Runtime decode of OGG on NDS is the alternative but heavier.)
4. **The libnds gfx/sfx/input/FileIO backends** for the PAL (this is really sub-project 3, but
   tightly coupled — may merge).

---

## Appendix: concrete asset budget & map pick (after submodule checkout)

The full shipping asset set is **~43 MB** — impossible in 4 MB DS RAM. The port uses only a **tiny
slice**. Measured totals (`smw-upstream/data/`):

| Asset class | Files | Total size |
|---|---|---|
| gfx (all packs) | 947 | 9.9 MB |
| music (OGG) | 46 | **27.0 MB** |
| sfx (WAV) | 56 | 6.4 MB |
| maps (`.map`) | 290 | 3.8 MB |

gfx breakdown (Classic pack): backgrounds 5.4 MB, **tilesets 3.4 MB** (17 tilesets, ~3.3 MB), the
rest < 0.6 MB. Player skins: 110 files, only **0.1 MB total** (~300–400 B each as PNG).

**Minimal slice needed for one Domination match (estimate):**
- **1 tileset** (~200 KB raw, ~40 KB after → 4bpp indexed) — e.g. one of 17.
- **2 player skins** (~400 B each) + the small sprite sets they reference (blocks, powerups in use,
  a few projectiles) — a few KB indexed.
- **1 map** binary (~11 KB).
- **1 music track** + ~8–12 SFX (OGG→tracker/raw, WAV→raw) — tens of KB.

This comfortably fits 4 MB once indexed and transcoded; the constraint is VRAM/OAM, not RAM.

**Map pick:** smallest real map is `data/maps/hazey_Bubble Bobble 2.map` (**11,113 bytes**). Ten
smallest cluster at 11.1–11.5 KB. Fallback engineering test map: `testmaps/000toomanyblocks.map`
(11,098 B). **Recommend `hazey_Bubble Bobble 2.map`** as the port map pending review of its
tileset/layout in the editor; confirm it's a simple, flat-ish 2-player arena (not a puzzle map).

**Music pick:** shortest OGGs are `SMB2_Boss.ogg` (434 KB) and `SMB2_Underground.ogg` (405 KB) —
candidates for the single transcoded track.

