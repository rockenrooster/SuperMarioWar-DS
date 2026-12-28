#ifndef INPUT_H
#define INPUT_H

#include "SDL.h"
#include <stdint.h>

// DS port: a "key" is a set of DS buttons (plat::Button bits); any of them counts.

#define NUM_KEYS 8

#define KEY_NONE            0

struct CKeyState {
	bool fDown;
	bool fPressed;
};

struct CInputControl {
    union {
        struct {
			SDL_Keycode menu_up, menu_down, menu_left, menu_right, menu_select, menu_cancel, menu_random, menu_scrollfast;
		};
        struct {
			SDL_Keycode game_left, game_right, game_jump, game_down, game_turbo, game_powerup, game_start, game_cancel;
		};
		SDL_Keycode keys[NUM_KEYS];
	};
};

struct COutputControl {
    union {
        struct {
			CKeyState menu_up, menu_down, menu_left, menu_right, menu_select, menu_cancel, menu_random, menu_scrollfast;
		};
        struct {
			CKeyState game_left, game_right, game_jump, game_down, game_turbo, game_powerup, game_start, game_cancel;
		};
		CKeyState keys[NUM_KEYS];
	};

    void copyFrom(const COutputControl& other) {
        for (uint8_t k = 0; k < NUM_KEYS; k++) {
            keys[k] = other.keys[k];
        }
    }

	bool operator == (const COutputControl& control) const {
		for (uint8_t k = 0; k < NUM_KEYS; k++)
			if (this->keys[k].fDown != control.keys[k].fDown
				|| this->keys[k].fPressed != control.keys[k].fPressed)
					return false;
		return true;
	}

	bool operator != (const COutputControl& control) const {
		return !(*this == control);
	}
};

struct CInputPlayerControl {
	CInputControl inputGameControls[2]; //0 == game controls, 1 == menu controls
};

class CPlayerInput
{
	public:

		CPlayerInput();

		//Clears key pressed states
		void ClearPressedKeys(short iGameState);
		void ClearGameActionKeys();
		void ResetKeys();
		//Reads the consoles' buttons. Call once a frame, after ClearPressedKeys.
		//iGameState == 0 for in game and 1 for menu
		void Update(short iGameState);

		//The team select screen: two players of one console use half of it each
		bool fSplitMenu = false;
		//The team that controls the menu, or -1. Of two players on one console it is the turn of
		//the one in that team: his buttons are the console's
		short iMenuTeam = -1;

		//DS port: what was touched on the lower screens. A console sends it in place of its buttons,
		//with left and right set, which no d-pad does (src/plat/Pads.hpp)
		enum { TAP_CELL, TAP_LEFT, TAP_RIGHT, TAP_BACK, TAP_FOCUS };
		struct Tap {
			bool fPressed = false;
			short iPlayer = -1;  //the player of that console who uses the menus
			unsigned short iCell = 0, iAction = 0;
		};
		Tap taps[4];

		Uint16 iOldButtons[4] {};  //the consoles' buttons in the frame before

		//Use these structures to see what input has been pressed
		COutputControl outputControls[4];

		SDL_Keycode iPressedKey;  //always 0: there is no keyboard to type a map's first letter on
};

#endif // INPUT_H
