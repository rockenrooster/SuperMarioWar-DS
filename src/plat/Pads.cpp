#include "plat/Pads.hpp"

namespace plat {
uint16_t pads[MAX_CONSOLES];
int consoles = 1, thisConsole = 0;
bool linked;
char otherName[11];
int extraPads;
int seats() { return !PHONE ? consoles * 2 : linked ? consoles : 1 + extraPads; }
}
