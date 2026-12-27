#include "MI_PowerupSlider.h"

#include "gfx/gfxSprite.h"
#include "ui/MI_Image.h"


MI_PowerupSlider::MI_PowerupSlider(gfxSprite* nspr, gfxSprite* nsprSlider, gfxSprite* nsprPowerup, short x, short y, short width, short powerupIndex)
    : MI_SliderField(nspr, nsprSlider, x, y, "", width, 0, 0)
    , m_sprPowerup(nsprPowerup)
    , m_powerupIndex(powerupIndex)
    , m_halfWidth((width - 38) / 2)
{
    miModifyImageLeft->SetPosition(m_pos.x + 25, m_pos.y + 4);
    miModifyImageRight->SetPosition(m_pos.x + m_width - 12, m_pos.y + 4);
}

const char* powerupName(int iPowerup)
{
    static const char* const names[] = {
        "Poison Shroom", "1UP", "2UP", "3UP", "5UP", "Fire Flower", "Star", "Clock", "Bob-omb", "POW Block",
        "Bullet Bill", "Hammer", "Green Shell", "Red Shell", "Spiny Shell", "Buzzy Shell", "MOD Block", "Feather",
        "Mystery Shroom", "Boomerang", "Tanooki Suit", "Ice Wand", "Podobo", "Bombs", "Leaf", "P-Wings",
        "Music Box", "Cloud", "Player Switch", "Next Turn", "Revive Stage", "Red Key", "Green Key", "Yellow Key", "Blue Key",
        "No Points", "Points +1", "Points +2", "Points +3", "Points x2", "Points x3",
    };
    return iPowerup >= 0 && iPowerup < static_cast<int>(std::size(names)) ? names[iPowerup] : "";
}

void MI_PowerupSlider::Cells(std::vector<UI_Cell>& cells)
{
    MI_SliderField::Cells(cells);
    cells.back().label = m_powerupIndex == 27 ? "Jail Key" : powerupName(m_powerupIndex);
    cells.back().icon = ICON_ITEM + m_powerupIndex;
}
