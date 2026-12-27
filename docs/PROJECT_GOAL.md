# PROJECT_GOAL.md — SuperMarioWar (NDS Port)

## One-line goal

A **limited, focused port** of [SuperMarioWar](https://github.com/mmatyas/supermariowar)
to the **Nintendo DS**, delivering a single, polished slice of the game: **a stomp/lives
deathmatch on one faithfully-ported map, 2 players over multi-cart local wireless.**

---

## Scope (what we ARE building)

| Area            | Decision                                                       |
|-----------------|----------------------------------------------------------------|
| **Game mode**   | **Stomp/lives deathmatch**: upstream's "Classic" mode, ported from its source. |
| **Map**         | **One selected SMW map**: Mr. Island (`MrMister_MrIslandBattle.map`). |
| **Players**     | **2 players** — 1 per DS.                                      |
| **Networking**  | **Multi-cart (2nd cart)** local wireless. Both DSes run the identical full ROM; state is kept in sync via deterministic input-sync lockstep. P1 hosts, P2 joins. No access point: the radio code comes from Smash64DS. One DS alone plays against the computer or two on one console. |
| **Screens**     | **Gameplay on the top screen** (scrolling playfield); **HUD on the bottom screen** (scores, lives, round info). |
| **Sprites/objects** | **2 Marios + selected-map extras only**. Strict object/OAM budget. No full item/powerup roster for v1. |
| **Graphics**    | **Faithful** — original sprites/tilesets converted to DS format (palette/size limits respected). |
| **Audio**       | **Faithful within DS limits** — upstream's music and SFX as IMA ADPCM on the DS sound channels. |
| **Code strategy** | **Hybrid** — lift SMW's gameplay core (physics, collision, object behaviors, scoring); write a fresh libnds platform layer behind abstract interfaces. |
| **Test loop**   | **Emulator for daily dev** (the accurate Smash64DS melonDS build, one or two linked consoles), **real DS at milestones**. |

## Out of scope (what we are NOT building — for now)

- Other game modes (CTF, Chicken, Coin, survival, etc.).
- More than one map.
- 3- or 4-player support.
- Single-card Download Play (possible **stretch goal** after multi-cart ships, not the starting point).
- The map/level editor.
- Internet (Wi-Fi Connection-style) play — local wireless only.
- The full SMW item/powerup roster.
- Online leaderboards / accounts / anything server-side.

## Decomposition (sub-projects, each its own spec → plan → build)

1. **Toolchain bring-up** — devkitPro/libnds set up, a C++ ROM that boots and draws to both screens.
2. **Replace platform dependencies** — route rendering, input, audio, files, and networking through the libnds PAL; assets are converted ahead of the build (`tools/assets/build.py`).
3. **Platform Abstraction Layer** — `IRenderer` / `IAudio` / `IInput` / `IFileSystem` / `INet` interfaces + libnds impls.
4. **Asset pipeline** — convert/repack sprites, the chosen map, and audio to fit DS RAM/VRAM.
5. **Port the gameplay core** — SMW physics/collision/objects/stomp-deathmatch scoring, adapted to fixed-point determinism and the PAL.
6. **Netcode** — multi-cart input-sync lockstep over the game's own radio layer, match handshake, desync detection.
7. **Performance/memory tuning** — fit within 4 MB RAM, VRAM/OAM budgets.

## Hard constraints (non-negotiable)

- **4 MB RAM** total — every asset and code path must fit.
- **Deterministic simulation** — fixed-point integer math, fixed 60 Hz timestep, no FP / unordered iteration in the sim step (required by input-sync netcode).
- **One identical ROM on both consoles** — no asymmetric binaries.

## Success criteria

A `.nds` ROM that:
1. Boots on real DS hardware (and melonDS).
2. Shows a menu: **Host** / **Join**.
3. Host picks the chosen map; client joins; match starts in sync on both screens.
4. Two players play a full **stomp deathmatch** round (gameplay on top screen, HUD on bottom), with faithful SMW graphics and audio.
5. The round resolves a winner, returns to menu, and can be replayed.

Physical DS boot, audible hardware audio, and real two-DS Host/Join are success
criteria that require a human tester report.
