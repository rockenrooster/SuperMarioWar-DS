#include "MI_MapField.h"
#include "MapTitles.h"

#include "Game.h"
#include "input.h"
#include "MapList.h"
#include "ObjectContainer.h"
#include "ResourceManager.h"
#include "ui/MI_Image.h"

#include <cstring>

extern MapList *maplist;
extern CResourceManager* rm;
extern CObjectContainer objectcontainer[3];

/**************************************
 * MI_MapField Class
 **************************************/

MI_MapField::MI_MapField(gfxSprite* nspr, short x, short y, std::string name, short width, short indent, bool)
    : MI_MapPreview(nspr, x, y, width, indent)
    , szName(std::move(name))
{}

void MI_MapField::Cells(std::vector<UI_Cell>& cells)
{
    UI_Cell cell;
    cell.kind = fDisable ? UI_Cell::Info : UI_Cell::Choice;
    cell.label = szName;
    cell.value = mapTitle(szMapName);
    cell.left = cell.right = true;
    cells.push_back(std::move(cell));
}

MenuCodeEnum MI_MapField::Step(short, int direction, bool fast)
{
    return !fDisable && Move(direction > 0, fast) ? MENU_CODE_MAP_CHANGED : MENU_CODE_NONE;
}

MenuCodeEnum MI_MapField::ChooseRandomMap()
{
    short iOldIndex = maplist->GetCurrent()->second.iIndex;
    maplist->random(true);

    if (iOldIndex != maplist->GetCurrent()->second.iIndex) {
        LoadCurrentMap();
        return MENU_CODE_MAP_CHANGED;
    }

    return MENU_CODE_NONE;
}

bool MI_MapField::MovePrev(bool fScrollFast)
{
    return Move(false, fScrollFast);
}

bool MI_MapField::MoveNext(bool fScrollFast)
{
    return Move(true, fScrollFast);
}

bool MI_MapField::Move(bool fNext, bool fScrollFast)
{
    int numadvance = 1;
    if (fScrollFast)
        numadvance = 10;

    short iOldIndex = maplist->GetCurrent()->second.iIndex;
    for (int k = 0; k < numadvance; k++) {
        if (fNext)
            maplist->next(true);
        else
            maplist->prev(true);
    }

    if (iOldIndex != maplist->GetCurrent()->second.iIndex) {
        LoadCurrentMap();
        return true;
    }

    return false;
}

