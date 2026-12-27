// What the parts of the DS backend share.
#pragma once
#include "plat/Draw.hpp"
#include "plat/Files.hpp"
#include <nds.h>
#include <string>

namespace ds {
// --- Card.cpp
void openCard();                                       // the data pack inside the ROM
std::vector<uint8_t> unpack(const std::string& file, int part);   // a part of a map's .gfx file

// --- Video.cpp (upper screen)
void initVideo();
extern bool skipDrawing;                               // this tick is not shown: the console is behind
extern volatile uint32_t blanks;                       // vertical blanks since the start
void waitBlank();                                      // the picture stays; the lower screen is brought up to date
struct VideoStats { int quads, misses, leftOut; };
extern VideoStats stats;

// --- Lower.cpp (lower screen)
void initLower();
void loadLower();                                      // once the pack is open
void lowerFrame();                                     // looks at the game and redraws what changed
void lowerMessage(const char* title, const char* text);
void showLower();                                      // during the vertical blank

// --- Room.cpp (wireless)
uint16_t padOf(uint32_t held);                         // the console's buttons as plat::Button
bool roomFrame(uint32_t down, uint32_t held);          // sets plat::pads; false: the game must not run a frame
void roomTicked(uint32_t digest);                      // after every frame of the game
uint32_t roomTick();                                   // of the linked consoles; 0: alone
int roomStep();

// --- Audio.cpp
void initAudio();
void audioFrame();                                     // keeps the music stream full: at least 3 times a second
}
