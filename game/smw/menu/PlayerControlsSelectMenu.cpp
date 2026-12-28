#include "PlayerControlsSelectMenu.h"

#include "ResourceManager.h"
#include "ui/MI_Button.h"
#include "ui/MI_Image.h"
#include "ui/MI_Text.h"
#include "plat/Pads.hpp"

extern CResourceManager* rm;

UI_PlayerControlsSelectMenu::UI_PlayerControlsSelectMenu()
    : UI_Menu()
{
    miPlayer1ControlsButton = new MI_Button(&rm->spr_selectfield, 120, 140, plat::PHONE ? "Controller Buttons" : "One Player on This DS", 400, TextAlign::CENTER);
    miPlayer1ControlsButton->SetCode(MENU_CODE_TO_PLAYER_1_CONTROLS);

    miPlayer2ControlsButton = new MI_Button(&rm->spr_selectfield, 120, 180, "Two on This DS: Left Side", 400, TextAlign::CENTER);
    miPlayer2ControlsButton->SetCode(MENU_CODE_TO_PLAYER_2_CONTROLS);

    miPlayer3ControlsButton = new MI_Button(&rm->spr_selectfield, 120, 220, "Two on This DS: Right Side", 400, TextAlign::CENTER);
    miPlayer3ControlsButton->SetCode(MENU_CODE_TO_PLAYER_3_CONTROLS);

    //Everybody on a phone has a whole controller, and they are all set alike
    miPlayer2ControlsButton->setVisible(!plat::PHONE);
    miPlayer3ControlsButton->setVisible(!plat::PHONE);

    miPlayerControlsBackButton = new MI_Button(&rm->spr_selectfield, 544, 432, "Back", 80, TextAlign::CENTER);
    miPlayerControlsBackButton->SetCode(MENU_CODE_TO_MAIN_MENU);

    miPlayerControlsLeftHeaderBar = new MI_Image(&rm->menu_plain_field, 0, 0, 0, 0, 320, 32, 1, 1, 0);
    miPlayerControlsMenuRightHeaderBar = new MI_Image(&rm->menu_plain_field, 320, 0, 192, 0, 320, 32, 1, 1, 0);
    miPlayerControlsMenuHeaderText = new MI_HeaderText("Player Controls Menu", 320, 5);

    AddControl(miPlayer1ControlsButton, miPlayerControlsBackButton, miPlayer2ControlsButton, NULL, miPlayerControlsBackButton);
    AddControl(miPlayer2ControlsButton, miPlayer1ControlsButton, miPlayer3ControlsButton, NULL, miPlayerControlsBackButton);
    AddControl(miPlayer3ControlsButton, miPlayer2ControlsButton, miPlayerControlsBackButton, NULL, miPlayerControlsBackButton);
    AddControl(miPlayerControlsBackButton, miPlayer3ControlsButton, miPlayer1ControlsButton, miPlayer1ControlsButton, NULL);

    AddNonControl(miPlayerControlsLeftHeaderBar);
    AddNonControl(miPlayerControlsMenuRightHeaderBar);
    AddNonControl(miPlayerControlsMenuHeaderText);

    setInitialFocus(miPlayer1ControlsButton);
    SetCancelCode(MENU_CODE_TO_MAIN_MENU);
}
