#include "MI_MapFilterScroll.h"

#include "GameValues.h"
#include "ResourceManager.h"

extern CGameValues game_values;
extern CResourceManager* rm;

extern short LookupTeamID(short id);


MI_MapFilterScroll::MI_MapFilterScroll(gfxSprite* nspr, short x, short y, short width, short numlines)
    : UI_Control(x, y)
{}

void MI_MapFilterScroll::Add(std::string name, short icon)
{
    items.push_back(new MFS_ListItem(std::move(name), icon, false));
}

MenuCodeEnum MI_MapFilterScroll::Modify(bool modify)
{
    fModifying = modify;
    return MENU_CODE_MODIFY_ACCEPTED;
}

static const std::string filtersTitle = "Map Filters";
const std::string* MI_MapFilterScroll::Title() const
{
    return &filtersTitle;
}

const char* MI_MapFilterScroll::Hint() const
{
    return iIndex >= NUM_AUTO_FILTERS ? "A  On, off     X  Edit" : "A  On, off     B  Done";
}

void MI_MapFilterScroll::Cells(std::vector<UI_Cell>& cells)
{
    for (size_t i = 0; i < items.size(); i++) {
        UI_Cell cell;
        cell.kind = UI_Cell::Toggle;
        cell.control = this;
        cell.part = i;
        cell.selected = i == iIndex;
        cell.on = items[i]->fSelected;
        cell.icon = ICON_FILTER + items[i]->iIcon;
        cell.label = items[i]->sName;
        cells.push_back(std::move(cell));
    }
}

void MI_MapFilterScroll::Switch()
{
    items[iIndex]->fSelected = !items[iIndex]->fSelected;
    game_values.pfFilters[iIndex] = !game_values.pfFilters[iIndex];
}

MenuCodeEnum MI_MapFilterScroll::SendInput(CPlayerInput* playerInput)
{
    for (const CPlayerInput::Tap& tap : playerInput->taps) {
        if (!tap.fPressed || (iControllingTeam != -1 && (tap.iPlayer < 0 || iControllingTeam != LookupTeamID(tap.iPlayer))))
            continue;
        if (tap.iAction == CPlayerInput::TAP_BACK)
            return MENU_CODE_MAP_FILTER_EXIT;
        if (tap.iCell < items.size()) {
            iIndex = tap.iCell;
            if (tap.iAction == CPlayerInput::TAP_CELL)
                Switch();
        }
        return MENU_CODE_NONE;
    }

    for (int iPlayer = 0; iPlayer < 4; iPlayer++) {
        //Only allow the controlling team to control the menu (if there is one)
        if (iControllingTeam != -1) {
            if (iControllingTeam != LookupTeamID(iPlayer) || game_values.playercontrol[iPlayer] != 1)
                continue;
        }

        const COutputControl& keys = playerInput->outputControls[iPlayer];
        const int iCount = items.size();
        if (keys.menu_down.fPressed)
            iIndex = (iIndex + 1) % iCount;
        else if (keys.menu_up.fPressed)
            iIndex = (iIndex + iCount - 1) % iCount;
        else if (keys.menu_left.fPressed || keys.menu_right.fPressed || keys.menu_select.fPressed)
            Switch();
        else if (keys.menu_random.fPressed && iIndex >= NUM_AUTO_FILTERS) {
            game_values.selectedmapfilter = iIndex;
            return MENU_CODE_TO_MAP_FILTER_EDIT;
        } else if (keys.menu_cancel.fPressed)
            return MENU_CODE_MAP_FILTER_EXIT;
        else
            continue;
        return MENU_CODE_NONE;
    }

    return MENU_CODE_NONE;
}
