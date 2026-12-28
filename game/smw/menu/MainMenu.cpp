#include "MainMenu.h"

#include "ResourceManager.h"
#include "ui/MI_Button.h"
#include "ui/MI_Image.h"
#include "ui/MI_PlayerSelect.h"
#include "plat/Pads.hpp"

extern CResourceManager* rm;


UI_MainMenu::UI_MainMenu()
    : UI_Menu()
{
    miSMWTitle = new MI_Image(&rm->menu_smw, 320 - ((short)rm->menu_smw.getWidth() >> 1), 60, 0, 0, 372, 140, 1, 1, 0);
    miSMWTitle->ShowOnTop();
    // miSMWVersionText = new MI_Text("Beta 2", 630, 45, 0, 2, 2);

    miMainStartButton = new MI_Button(&rm->spr_selectfield, 120, 210, "Start", 310);
    miMainStartButton->SetCode(MENU_CODE_TO_MATCH_SELECTION_MENU);

    miQuickGameButton = new MI_Button(&rm->spr_selectfield, 440, 210, "Quick Game", 80);
    miQuickGameButton->JoinLine();
    miQuickGameButton->SetCode(MENU_CODE_QUICK_GAME_START);

    miPlayerSelect = new MI_PlayerSelect(&rm->menu_player_select, 120, 250, "Players", 400, 140);

// disable Multiplayer button for web builds
#ifdef __EMSCRIPTEN__
    miMultiplayerButton = new MI_Button(&rm->spr_selectfield, 120, 322, "Multiplayer - Under Construction", 400);
    miOptionsButton = new MI_Button(&rm->spr_selectfield, 120, 362, "Options", 400);
    miControlsButton = new MI_Button(&rm->spr_selectfield, 120, 402, "Controls", 400);
#else
    miMultiplayerButton = new MI_Button(&rm->spr_selectfield, 120, 322, plat::linked ? "Leave the Room" : "Wireless Play", 400);
    miMultiplayerButton->SetCode(MENU_CODE_TO_NET_SERVERS_MENU);

    miOptionsButton = new MI_Button(&rm->spr_selectfield, 120, 362, "Options", 200);
    miControlsButton = new MI_Button(&rm->spr_selectfield, 320, 362, "Controls", 200);
    miControlsButton->JoinLine();
#endif
    miOptionsButton->SetCode(MENU_CODE_TO_OPTIONS_MENU);
    miControlsButton->SetCode(MENU_CODE_TO_CONTROLS_MENU);

#ifdef __EMSCRIPTEN__
    miExitButton = NULL;
#else
    miExitButton = new MI_Button(&rm->spr_selectfield, 120, 402, "Exit", 640 * 0.625f);
    miExitButton->SetCode(MENU_CODE_EXIT_ASK);
    miExitButton->setVisible(!plat::linked);  //it would end the game on both
#endif

#ifndef __EMSCRIPTEN__
    AddControl(miMainStartButton, miExitButton, miPlayerSelect, NULL, miQuickGameButton);
    AddControl(miQuickGameButton, miExitButton, miPlayerSelect, miMainStartButton, NULL);
    AddControl(miPlayerSelect, miMainStartButton, miMultiplayerButton, NULL, NULL);
    AddControl(miMultiplayerButton, miPlayerSelect, miOptionsButton, NULL, NULL);
    AddControl(miOptionsButton, miMultiplayerButton, miExitButton, miControlsButton, miControlsButton);
    AddControl(miControlsButton, miMultiplayerButton, miExitButton, miOptionsButton, miOptionsButton);
    AddControl(miExitButton, miOptionsButton, miMainStartButton, NULL, NULL);
#else
    AddControl(miMainStartButton, miControlsButton, miPlayerSelect, NULL, miQuickGameButton);
    AddControl(miQuickGameButton, miControlsButton, miPlayerSelect, miMainStartButton, NULL);
    AddNonControl(miMultiplayerButton);
    AddControl(miPlayerSelect, miMainStartButton, miOptionsButton, NULL, NULL);
    AddControl(miOptionsButton, miPlayerSelect, miControlsButton, NULL, NULL);
    AddControl(miControlsButton, miOptionsButton, miMainStartButton, NULL, NULL);
#endif

    setInitialFocus(miMainStartButton);
#ifndef __EMSCRIPTEN__
    SetCancelCode(MENU_CODE_NONE);  //DS port: B is easily pressed once too often; "Exit" still leaves
#endif

    AddNonControl(miSMWTitle);
    // AddNonControl(miSMWVersionText);

    miLeaveYesButton = new MI_Button(&rm->spr_selectfield, 235, 250, "Yes", 80, TextAlign::CENTER);
    miLeaveYesButton->setVisible(false);
    miLeaveNoButton = new MI_Button(&rm->spr_selectfield, 325, 250, "No", 80, TextAlign::CENTER);
    miLeaveNoButton->SetCode(MENU_CODE_LEAVE_NO);
    miLeaveNoButton->setVisible(false);
    AddControl(miLeaveYesButton, NULL, NULL, NULL, miLeaveNoButton);
    AddControl(miLeaveNoButton, NULL, NULL, miLeaveYesButton, NULL);
};

void UI_MainMenu::OpenLeaveDialog(bool fRoom)
{
    BeginDialog(fRoom ? "Leave the Room?" : "Exit the Game?", miLeaveYesButton, miLeaveNoButton);
    miLeaveYesButton->SetCode(fRoom ? MENU_CODE_LEAVE_ROOM_YES : MENU_CODE_EXIT_APPLICATION);
    miLeaveYesButton->setVisible(true);
    miLeaveNoButton->setVisible(true);

    RememberCurrent();

    setInitialFocus(miLeaveNoButton);
    SetCancelCode(MENU_CODE_LEAVE_NO);
    ResetMenu();
}

void UI_MainMenu::CloseLeaveDialog()
{
    EndDialog();
    miLeaveYesButton->setVisible(false);
    miLeaveNoButton->setVisible(false);

    setInitialFocus(miMainStartButton);
    SetCancelCode(MENU_CODE_NONE);

    RestoreCurrent();
}
