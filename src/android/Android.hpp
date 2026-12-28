// What the parts of the Android backend share.
//
// The upper picture of the DS version is the game at 640 x 480; what the DS has on its lower
// screen (menus, scores) and the touch controls are around it, in units of `ui.scale` pixels.
#pragma once
#include "plat/Draw.hpp"
#include "plat/Files.hpp"
#include "plat/Pads.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace droid {
void log(const char* format, ...) __attribute__((format(printf, 1, 2)));

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    Rect grown(float by) const { return { x - by, y - by, w + 2 * by, h + 2 * by }; }
};
using Colour = uint32_t;                               // 0xAARRGGBB

// --- Files.cpp
bool openPack(int fd, int64_t offset, const char* folder);   // of the pack in the APK; where the settings go
int packFd();
int64_t packStart();

// --- Screen.cpp: textured rectangles with OpenGL ES 3
void newSurface();                                     // the context is new: nothing is loaded
void showGame();                                       // what follows goes into the game's picture
void showScreen(int width, int height, float scale);   // ... to the screen, in units of `scale` pixels
void flush();
extern bool skipping;                                  // this tick is not shown
extern unsigned drawCalls, quadsDrawn, uploads;        // so far, for tests
void drawGame(const Rect& to);                         // the game's picture
void clip(const Rect* to);                             // nothing outside of it; nullptr: everywhere
void fill(const Rect& to, Colour c);
void shade(const plat::Image& image, const Rect& part, const Rect& to, Colour tint);   // a part of a picture, darker
void circle(float x, float y, float radius, Colour c); // filled, smooth edge
enum class Font { Small, Large };
float textWidth(Font f, std::string_view s, float size = 1);
float textHeight(Font f, float size = 1);
float text(Font f, float x, float y, std::string_view s, Colour c, float size = 1, float end = 1e9f);   // where it ends
void icon(float x, float y, float size, int which);    // UI_Icon
void character(const Rect& to, int skin, int team, int frame, uint8_t alpha = 255);
bool savePicture(const char* file, bool game);         // the game's picture, or the whole screen as shown; raw RGBA

// --- Ui.cpp
struct Pointer { int id; float x, y; };
void uiResize(int width, int height, float density, const float insets[4]);
void uiTouch(int action, int id, float x, float y);    // 0 down, 1 move, 2 up, 3 all are gone; pixels
void uiBack();
void uiController(bool used);                          // the last button came from a controller: no touch controls
uint16_t uiPad();                                      // what the touches mean this tick (plat::Button)
uint32_t uiMessageKeys();                              // the buttons of a message
bool uiHasMessage();
void uiTick();
void uiDraw();
void uiPlaces();                                       // tests: logs what can be touched, and where

// --- Audio.cpp
void startAudio();
void pauseAudio(bool pause);
void musicDone(int serial);                            // Java: the track has ended by itself
// what Java does (Main.cpp)
void javaMusic(int serial, int64_t offset, int64_t length, bool loop, int volume);
void javaMusicControl(int what, int volume);           // 0 stop, 1 pause, 2 go on, 3 volume

// --- Lan.cpp
void lanName(const char* name);
void lanPeer(const char* address, int port, int listen);   // tests: one fixed address instead of broadcasts
}
