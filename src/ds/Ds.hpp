// What the parts of the DS backend share.
#pragma once
#include "plat/Draw.hpp"
#include "plat/Files.hpp"
#include "plat/Pads.hpp"
#include "room/Room.hpp"
#include <nds.h>
#include <initializer_list>
#include <string>

namespace ds {
// --- Card.cpp
void openCard();                                       // the data pack inside the ROM
constexpr int MINIMAP = 11, LAST_PART = MINIMAP;       // the lower screen's small map; the others: see Part in Video.cpp
std::vector<uint8_t> unpack(const std::string& file, int part);   // a part of a map's .gfx file

// --- Video.cpp (upper screen)
void initVideo();
extern bool skipDrawing;                               // this tick is not shown: the console is behind
extern volatile uint32_t blanks;                       // vertical blanks since the start
int shownMap();                                        // the arena behind the pictures; -1: none
void waitBlank();                                      // the picture stays; the lower screen is brought up to date
struct VideoStats { int quads, misses, leftOut; };
extern VideoStats stats;

// --- Lower.cpp (lower screen)
void initLower();
void loadLower();                                      // once the pack is open
void lowerFrame();                                     // looks at the game and redraws what changed
using room::MessageButton, room::Tone;
void lowerMessage(const char* title, const char* text, std::initializer_list<MessageButton> buttons = {}, int selected = 0, Tone tone = Tone::Plain);
void lowerWaiting(uint32_t frame);                     // on a message: something moves, the console is not stuck
bool lowerHasMessage();
uint32_t lowerTouch(bool down, int x, int y);          // what is touched: a pad value, or a message button's key
void showLower();                                      // during the vertical blank

uint16_t padOf(uint32_t held, uint32_t touched);       // Console.cpp: the buttons as plat::Button

// --- Audio.cpp
void initAudio();
void audioFrame();                                     // keeps the music stream full: at least 3 times a second
}
