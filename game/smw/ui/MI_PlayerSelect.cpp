#include "MI_PlayerSelect.h"

#include "GameValues.h"
#include "ResourceManager.h"
#include "ui/MI_Image.h"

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
        cells.push_back(std::move(cell));
    }
}

MenuCodeEnum MI_PlayerSelect::Press(short iPlayer)
{
    if (++game_values.playercontrol[iPlayer] > 2) {
        game_values.playercontrol[iPlayer] = 0;

        short iCountPlayers = 0;
        for (const short iControl : game_values.playercontrol)
            iCountPlayers += iControl > 0;
        if (iCountPlayers < 2)
            game_values.playercontrol[iPlayer] = 1;
    }
    return MENU_CODE_NONE;
}
