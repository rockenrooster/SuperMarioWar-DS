#include "MI_StoredPowerupResetButton.h"

#include "GameValues.h"
#include "ResourceManager.h"

extern CResourceManager* rm;
extern CGameValues game_values;


MI_StoredPowerupResetButton::MI_StoredPowerupResetButton(gfxSprite* nspr, short x, short y, std::string name, short width, TextAlign align) :
    MI_Button(nspr, x, y, std::move(name), width, align)
{}


void MI_StoredPowerupResetButton::Cells(std::vector<UI_Cell>& cells)
{
    MI_Button::Cells(cells);
    for (const short iPowerup : game_values.storedpowerups) {
        if (iPowerup >= 0)
            cells.back().icon = ICON_ITEM + iPowerup;
    }
}
