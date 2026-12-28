#pragma once

#include "uimenu.h"

class MI_Button;
class MI_Image;
class MI_PlayerSelect;

/*
    This is the main menu you see at the start of the game.
*/
class UI_MainMenu : public UI_Menu {
public:
    UI_MainMenu();

    /// Asks before the room ends for both consoles, or the game ends.
    void OpenLeaveDialog(bool fRoom);
    void CloseLeaveDialog();

private:
    MI_Image* miSMWTitle;

    MI_Button* miMainStartButton;
    MI_Button* miQuickGameButton;
    MI_Button* miMultiplayerButton;

    MI_PlayerSelect* miPlayerSelect;

    MI_Button* miOptionsButton;
    MI_Button* miControlsButton;

    MI_Button* miExitButton;

    MI_Button* miLeaveYesButton;
    MI_Button* miLeaveNoButton;
};
