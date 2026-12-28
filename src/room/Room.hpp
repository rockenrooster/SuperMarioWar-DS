// Wireless play for two: finding each other, and then the lockstep. The same on the DS and on
// the phone; what differs is the network below it (net/Link.hpp) and how a message looks.
#pragma once
#include <cstdint>
#include <initializer_list>

namespace room {
// --- The backend implements these
enum class Tone { Plain, Good, Bad };                  // the colour of the title's bar
struct MessageButton { const char* label; uint32_t key; };   // touching it is this plat::Button
void showMessage(const char* title, const char* text, std::initializer_list<MessageButton> buttons = {}, int selected = 0, Tone tone = Tone::Plain);   // "": none
void showWaiting(uint32_t frame);                      // on a message: something moves, it is not stuck
void showNow();                                        // the rest takes a moment: bring the message to the screen
void showFrame();                                      // runs and shows one frame of the game
uint32_t clock();                                      // differs each time
uint16_t padOf(uint32_t held, uint32_t touched);       // this machine's buttons as plat::Button

// --- Room.cpp
bool roomFrame(uint32_t down, uint32_t held, uint32_t touched);          // sets plat::pads; false: the game must not run a frame
void roomTicked(uint32_t digest);                      // after every frame of the game
uint32_t roomTick();                                   // of the lockstep; 0: alone
int roomStep();
}
