#include "MI_PlayerSelect.h"

#include "GameValues.h"
#include "ResourceManager.h"
#include "plat/Pads.hpp"
#include "ui/MI_Image.h"

#include <algorithm>

extern CResourceManager* rm;
extern CGameValues game_values;


MI_PlayerSelect::MI_PlayerSelect(gfxSprite*, short x, short y, std::string, short, short)
    : UI_Control(x, y)
{}

//DS port: four buttons in a line. Each goes through player, computer, nobody
void MI_PlayerSelect::Cells(std::vector<UI_Cell>& cells)
{
    static const char* const names[] = {"-", "You", "CPU"};
    for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
        UI_Cell cell;
        cell.part = iPlayer;
        cell.joined = iPlayer > 0;
        cell.icon = ICON_PLAYER + game_values.playercontrol[iPlayer];
        cell.label = names[game_values.playercontrol[iPlayer]];
        if (game_values.playercontrol[iPlayer] == 1 && plat::linked) {  //linked: whose it is, with all the room for the name
            cell.label = ui_who(iPlayer);
            cell.icon = -1;
        }
        cells.push_back(std::move(cell));
    }
}

MenuCodeEnum MI_PlayerSelect::Press(short iPlayer)
{
    //A linked console without a player could not do anything any more
    if (plat::linked && game_values.playercontrol[iPlayer] == 1
        && std::count(game_values.playercontrol, game_values.playercontrol + 4, 1) <= plat::consoles) {
        ui_notice("Both of you play: add others instead", true);
        return MENU_CODE_NONE;
    }

    const short iBefore = game_values.playercontrol[iPlayer];
    if (++game_values.playercontrol[iPlayer] > 2) {
        game_values.playercontrol[iPlayer] = 0;

        short iCountPlayers = 0;
        for (const short iControl : game_values.playercontrol)
            iCountPlayers += iControl > 0;
        if (iCountPlayers < 2)
            game_values.playercontrol[iPlayer] = 1;
    }
    //On a phone everybody but the first needs a controller
    if (iBefore != 1 && game_values.playercontrol[iPlayer] == 1
        && std::count(game_values.playercontrol, game_values.playercontrol + 4, 1) > plat::seats()) {
        game_values.playercontrol[iPlayer] = 2;
        ui_notice("Connect a controller for another player", true);
    }
    return MENU_CODE_NONE;
}
