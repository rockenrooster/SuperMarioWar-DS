#include "input.h"

#include "GameValues.h"
#include "GlobalConstants.h"
#include "plat/Pads.hpp"

extern CGameValues game_values;

extern short LookupTeamID(short id);

CPlayerInput::CPlayerInput()
{
    for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++) {
        for (int iKey = 0; iKey < NUM_KEYS; iKey++) {
			outputControls[iPlayer].keys[iKey].fPressed = false;
			outputControls[iPlayer].keys[iKey].fDown = false;
		}
	}

    iPressedKey = 0;
}

//Pass in 0 for game and 1 for menu
//Clear old button pushed states
void CPlayerInput::ClearPressedKeys(short iGameState)
{
    for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++) {
        COutputControl* outputControl = &outputControls[iPlayer];
        for (int iKey = 0; iKey < NUM_KEYS; iKey++) {
            outputControl->keys[iKey].fPressed = false;
        }
    }

    for (Tap& tap : taps)
        tap.fPressed = false;

    iPressedKey = 0;
}

void CPlayerInput::ClearGameActionKeys()
{
    for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++) {
		COutputControl * outputControl = &outputControls[iPlayer];

		// 0-3: direction keys, 4: turbo
        for (int iKey = 5; iKey < NUM_KEYS; iKey++) {
			outputControl->keys[iKey].fPressed = false;
			outputControl->keys[iKey].fDown = false;
		}
	}

	iPressedKey = 0;
}

//Clear all button pushed and down states
//Call this when switching from menu to game
void CPlayerInput::ResetKeys()
{
    for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++) {
        for (int iKey = 0; iKey < NUM_KEYS; iKey++) {
			outputControls[iPlayer].keys[iKey].fPressed = false;
			outputControls[iPlayer].keys[iKey].fDown = false;
		}
	}

	iPressedKey = 0;
}

void CPlayerInput::Update(short iGameState)
{
    //The human players take turns on the consoles: the first on the first console and so on.
    //Two players on one console get half of its buttons each.
    short iHumans[MAX_PLAYERS];
    int iHumanCount = 0;
    for (short iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++) {
        if (game_values.playercontrol[iPlayer] == 1)
            iHumans[iHumanCount++] = iPlayer;
    }
    if (iHumanCount == 0 && iGameState == 1)
        iHumans[iHumanCount++] = 0;

    //In the menus one player has all of his console's buttons
    int iInMenu[MAX_PLAYERS];
    for (int iConsole = 0; iConsole < MAX_PLAYERS; iConsole++) {
        iInMenu[iConsole] = iConsole;
        const int iSecond = iConsole + plat::consoles;
        if (iGameState == 1 && iMenuTeam >= 0 && iSecond < iHumanCount && iConsole < plat::consoles
            && LookupTeamID(iHumans[iConsole]) != iMenuTeam && LookupTeamID(iHumans[iSecond]) == iMenuTeam)
            iInMenu[iConsole] = iSecond;
    }

    //As with the original's keyboard events, only a button that goes down counts as pressed,
    //also when the keys were reset or got another meaning while it was held
    Uint16 iNewButtons[plat::MAX_CONSOLES], iPads[plat::MAX_CONSOLES];
    for (int iConsole = 0; iConsole < plat::MAX_CONSOLES; iConsole++) {
        Tap& tap = taps[iConsole];
        tap.fPressed = plat::isTap(plat::pads[iConsole]) && !plat::isTap(iOldButtons[iConsole]);
        tap.iCell = plat::tapped(plat::pads[iConsole]) & 127;
        tap.iAction = plat::tapped(plat::pads[iConsole]) >> 7;
        tap.iPlayer = iConsole < iHumanCount ? iHumans[iInMenu[iConsole]] : -1;
        iPads[iConsole] = plat::isTap(plat::pads[iConsole]) ? 0 : plat::pads[iConsole];
        iNewButtons[iConsole] = iPads[iConsole] & ~(plat::isTap(iOldButtons[iConsole]) ? 0 : iOldButtons[iConsole]);
        iOldButtons[iConsole] = plat::pads[iConsole];
    }

    Uint16 iKeys[MAX_PLAYERS][NUM_KEYS] = {};
    bool fNew[MAX_PLAYERS][NUM_KEYS] = {};
    for (int iHuman = 0; iHuman < iHumanCount; iHuman++) {
        const int iConsole = iHuman % plat::consoles;
        int iShare = iHuman / plat::consoles;
        if (iShare > 1 || (plat::PHONE && iShare == 1 && iGameState == 0))
            continue;

        bool fShared = iHuman + plat::consoles < iHumanCount || iShare == 1;
        if (plat::PHONE)
            fShared = false;
        if (iGameState == 1 && !fSplitMenu) {
            if (iHuman != iInMenu[iConsole])
                continue;
            iShare = 0;
            fShared = false;
        }

        const CInputPlayerControl& control = game_values.inputConfiguration[iShare][fShared];
        for (int iKey = 0; iKey < NUM_KEYS; iKey++) {
            SDL_Keycode iButtons = control.inputGameControls[iGameState].keys[iKey];
            //The lower screen's own buttons for pause and exit
            if (iGameState == 0 && iShare == 0 && iKey >= 6)
                iButtons |= iKey == 6 ? plat::BTN_TOUCH_LEFT : plat::BTN_TOUCH_RIGHT;
            iKeys[iHumans[iHuman]][iKey] = iButtons & iPads[iConsole];
            fNew[iHumans[iHuman]][iKey] = iButtons & iNewButtons[iConsole];
        }
    }

    //With only computer players, every console may still pause and leave
    if (iHumanCount == 0) {
        for (int iConsole = 0; iConsole < plat::consoles; iConsole++) {
            for (int iKey = 6; iKey < NUM_KEYS; iKey++) {
                const SDL_Keycode iButtons = game_values.inputConfiguration[0][0].inputGameControls[0].keys[iKey] | (iKey == 6 ? plat::BTN_TOUCH_LEFT : plat::BTN_TOUCH_RIGHT);
                iKeys[0][iKey] |= iButtons & iPads[iConsole];
                fNew[0][iKey] |= (iButtons & iNewButtons[iConsole]) != 0;
            }
        }
    }

    for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++) {
        for (int iKey = 0; iKey < NUM_KEYS; iKey++) {
            //The computer sets its own players' keys
            if (iGameState == 0 && game_values.playercontrol[iPlayer] != 1 && iKey < 6)
                continue;

            CKeyState& key = outputControls[iPlayer].keys[iKey];
            if (fNew[iPlayer][iKey] && !key.fDown) {
                key.fPressed = true;
                key.fDown = true;
            }
            if (iKeys[iPlayer][iKey] == 0)
                key.fDown = false;
        }
    }
}
