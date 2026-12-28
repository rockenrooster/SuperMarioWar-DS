// What the wireless room needs from the DS (room/Room.hpp).
#include "ds/Ds.hpp"
#include "smw/main.h"

namespace room {
static_assert(plat::BTN_A == KEY_A && plat::BTN_START == KEY_START && plat::BTN_R == KEY_R && plat::BTN_Y == KEY_Y);
void showMessage(const char* title, const char* text, std::initializer_list<MessageButton> buttons, int selected, Tone tone) { ds::lowerMessage(title, text, buttons, selected, tone); }
void showWaiting(uint32_t frame) { ds::lowerWaiting(frame); }
void showNow() { ds::waitBlank(); }
void showFrame() {
    ds::skipDrawing = false;
    game_frame();
    plat::present();
}
uint32_t clock() { return ds::blanks * 263 + REG_VCOUNT; }
uint16_t padOf(uint32_t held, uint32_t touched) { return ds::padOf(held, touched); }
}
