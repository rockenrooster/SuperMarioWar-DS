// Wireless play. The linked consoles run the whole program in lockstep: menus,
// maps and matches come out the same because they start equal and see the same
// buttons in the same frame. See docs/netcode/wireless.md.
#pragma once
#include <cstdint>

namespace plat {
void requestLink();                                    // the main menu's "Multiplayer" was chosen
bool linkRequested();                                  // true once
}
