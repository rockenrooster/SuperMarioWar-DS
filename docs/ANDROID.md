# The Android version

The same code as the ROM (`game`, `src/plat`, `src/room`, `src/net`) over `src/android` instead of
`src/ds`. For Android 8 and later with a 64-bit ARM processor and OpenGL ES 3. Always sideways.

## Playing

| | Touch | Controller (places as on a DS) |
| --- | --- | --- |
| **Move** | the arrows, left thumb | direction pad or left stick |
| **Jump** | **Jump** | right or lower button |
| **Run, pick up, throw** | hold **Run** | hold the upper or left button |
| **Drop down, enter a pipe** | the arrow down | down |
| **Use the stored item** | **Item** | a shoulder button |
| **Pause** | **Pause**, or Back | START |

- A thumb between **Run** and **Jump** presses both.
- **Several people:** everybody but the first needs a controller. One person may touch and up to three
  use controllers; with as many controllers as people, nobody has to touch.
- **Wireless Play** links two phones on the same Wi-Fi, or one in the other's hotspot. Both need the
  same version. It cannot link with a DS. Some guest networks keep phones from seeing each other.
- Leaving the app pauses the match. Settings are saved when you go back to the main menu.

## Building

`.\build-android.ps1` makes `builds\SuperMarioWar-debug.apk`; `-Release` the signed
`builds\SuperMarioWar.apk`. It needs the Android SDK with NDK 27.2.12479018 and CMake 3.22.1, a
JDK 17, and once the tools of `build.ps1` to convert the original's data.
`tools\android\release-key.ps1` makes the signing key, once. **Keep a copy of `keys\`:** phones accept
an update only if it is signed with the same key.

## How it differs from the ROM

- **Pictures.** `pack.py --android` packs the original's own pictures; maps are put together from their
  tiles as on a PC (`src/android/Screen.cpp`). The game draws into a picture of 640 x 480 times 2 to 4,
  which is then scaled to the screen.
- **Menus.** The same cells (`ui/Cells.h`) as on the DS's lower screen, as lists that scroll
  (`src/android/Ui.cpp`). A touch reaches the game as the cell's number, so it works in a wireless room
  too. What a hint says about X or A becomes a button.
- **Sound.** Effects are mixed in `Audio.cpp`; music is the original's Ogg files, played by Android.
- **Wireless.** `Lan.cpp` stands in for the DS's radio: UDP port 24893, broadcast until the two know
  each other, then straight to the other one. Nothing goes to the internet.
- **Speed.** 60 ticks a second on every screen.

## Checked

With `tools/android` (debug build), on emulators with Android 11 and 15:

| Test | What |
| --- | --- |
| `rules_test.py` | all 504 maps with all 28 modes, and sessions through the menus: the same state as the PC build |
| `touch_test.py` | from the title through the menus into a match by touch, move, pause, leave, Back, Home |
| `pad_test.py` | one and two controllers, and one that disconnects |
| `room_test.py` | two emulated phones find each other, play in lockstep without a difference, leave, disappear |
| `speed.py` | times between the frames on the screen |

On a phone (Motorola One 5G Ace, Android 11): every fourth map and the menu sessions give the PC build's
state; four maps with four computer players run at 59.4 to 59.9 frames a second, 95 % of the frames within
17.2 ms of the one before, at most one late in 600. Measure only while nothing else runs on the phone:
another game in the background takes most of its speed.

Not checked: two real phones over real Wi-Fi, a real controller, tablets, how it sounds.
