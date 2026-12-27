#pragma once

// DS port: a menu is a list on the lower screen. The controls describe themselves as cells,
// src/ds/Lower.cpp draws them, and UI_Menu moves between them. A touched cell comes back as
// its number (CPlayerInput::taps), the same on all linked consoles.

#include <string>
#include <vector>

class UI_Control;

struct UI_Cell {
    enum Kind : unsigned char {
        Button,   ///< the label in the middle
        Choice,   ///< label, and a value that left and right change
        Toggle,   ///< label, on or off
        Info,     ///< label and value to read
        Card,     ///< a player: label is the character, value what the player does
        Small,    ///< a low line, nine of them fit
        Item,     ///< a picture and a name, two in a row
        Text,     ///< a line of writing in the middle
    };

    UI_Control* control = nullptr;
    short part = 0;  ///< which cell of its control
    Kind kind = Button;
    bool selected = false;
    bool on = false;  ///< Toggle: on. Card: ready. Info, Small: marked
    bool joined = false;  ///< in the same line as the cell before
    bool left = false, right = false;  ///< Choice: there is more on that side
    short icon = -1;  ///< UI_Icon
    short level = -1, levels = 0;  ///< Choice: drawn as a bar
    short player = -1;  ///< Card
    std::string label;
    std::string value;
};

/// The pictures of tools/assets/pack.py, ICONS: group * 256 + number
enum UI_Icon : short { ICON_ITEM = 0, ICON_MODE = 256, ICON_WORLD = 512, ICON_FILTER = 768, ICON_PLAYER = 1024, ICON_NUMBER = 1280, ICON_CARD = 1536, ICON_COIN = 1792 };

/// What the lower screen shows.
struct UI_Page {
    std::string title;
    std::string hint;  ///< the last line; empty: what the selected cell can do
    bool back = false;  ///< there is a way back (a button in the title)
    std::vector<UI_Cell> cells;
};

/// The current page of the menus, or of the pause dialog. False: a match is running.
bool ui_page(UI_Page& page);

const char* powerupName(int powerup);  ///< including the world map's items
