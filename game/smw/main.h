#pragma once

#include <cstdint>
#include <vector>

void game_start();  ///< Once, after the data pack is open
/// Back to the main menu as if just started, but with these settings (none: the original's).
/// Consoles that do this with the same arguments, and then see the same buttons in every
/// frame, stay the same.
void game_reset(const std::vector<uint8_t>* settings, unsigned seed);
std::vector<uint8_t> game_settings();  ///< the current ones
const std::vector<uint8_t>& game_originalSettings();  ///< nothing changed by the player

/// For tests: a match without the menus. mode: 0..21, then bonus house, pipe, boss
/// (3 of them) and boxes; map: number in MapList::allFiles; control: 0 nobody, 1 player, 2 computer.
struct DirectMatch {
    int mode, map, goal;  // goal 0: the mode's usual one
    short control[4];
    unsigned seed;
};
void game_direct(const DirectMatch& match);
int game_mapCount();
const char* game_mapName(int map);
void game_chime(bool good);  ///< something happened outside of the menus: linked, or no longer
unsigned game_digest();  ///< of everything the rules depend on; equal on linked consoles

void game_mapSummary();  ///< prints which automatic filters each map matches (the pack's maps/cache)

bool game_finished();  ///< the player chose "Exit"
int game_state();  ///< AppState
void game_continue();  ///< for tests with random buttons: back to the menu after "Exit"

void game_frame();  ///< One tick: input, rules, drawing. The caller then presents the frame.
