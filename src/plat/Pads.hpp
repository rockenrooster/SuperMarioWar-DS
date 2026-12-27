// Buttons of up to four consoles, as the match sees them this frame.
#pragma once
#include <cstdint>

namespace plat {
enum Button : uint16_t {                               // same order as the DS key register
    BTN_A = 1, BTN_B = 2, BTN_SELECT = 4, BTN_START = 8, BTN_RIGHT = 16, BTN_LEFT = 32, BTN_UP = 64, BTN_DOWN = 128,
    BTN_R = 256, BTN_L = 512, BTN_X = 1024, BTN_Y = 2048,
    BTN_TOUCH_LEFT = 4096, BTN_TOUCH_RIGHT = 8192,     // the lower screen is touched, on that half
};
// Something was touched that the game drew (ui/Cells.h): its number and what to do with it.
// Left and right together mark it.
constexpr uint16_t BTN_TAP = BTN_LEFT | BTN_RIGHT;
constexpr bool isTap(uint16_t pad) { return (pad & BTN_TAP) == BTN_TAP; }
constexpr uint16_t tap(unsigned cell, unsigned action) {   // 0..127, 0..7
    const unsigned v = cell | action << 7;
    return BTN_TAP | (v & 15) | (v >> 4) << 6;
}
constexpr unsigned tapped(uint16_t pad) { return (pad & 15) | (pad >> 6 & 63) << 4; }
constexpr int MAX_CONSOLES = 4;
extern uint16_t pads[MAX_CONSOLES];                    // held buttons
extern int consoles;                                   // how many take part; 1: not linked
extern int thisConsole;
}
