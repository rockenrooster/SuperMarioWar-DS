#include "MI_MapBrowser.h"
#include "MapTitles.h"

#include "plat/Draw.hpp"

#include "Game.h"
#include "GameValues.h"
#include "map.h"
#include "MapList.h"
#include "path.h"
#include "ResourceManager.h"

extern CGameValues game_values;
extern CResourceManager* rm;
extern CMap* g_map;
extern MapList* maplist;

extern SDL_Surface* blitdest;

extern short LookupTeamID(short id);

namespace {
#ifndef __EMSCRIPTEN__
inline void smallDelay() { SDL_Delay(10); }
#else
inline void smallDelay() {}
#endif
} // namespace


MI_MapBrowser::MI_MapBrowser()
    : UI_Control(0, 0)
{
    ShowOnTop();
}

void MI_MapBrowser::Update()
{
    if (++iFilterTagAnimationTimer > 8) {
        iFilterTagAnimationTimer = 0;

        iFilterTagAnimationFrame += 24;
        if (iFilterTagAnimationFrame > 24)
            iFilterTagAnimationFrame = 0;
    }
}

void MI_MapBrowser::Draw()
{
    //DS port: only the pictures; the names are below (Cells)
    for (short iMap = 0; iMap < 9 && iMap + iPage * 9 < iMapCount; iMap++) {
        const short iX = iMap % 3 * 200 + 40, iY = iMap / 3 * 150 + 30;
        if (iMap == iSelectedRow * 3 + iSelectedCol) {
            plat::drawFill({iX - 15, iY - 15, 190, 150}, 0x000000, 255);
            plat::drawFill({iX - 10, iY - 10, 180, 140}, 0xFFF060, 255);
        } else {
            plat::drawFill({iX - 5, iY - 5, 170, 130}, 0x000000, 255);
        }
        mapSurfaces[iMap].draw({0, 0, 160, 120}, blitdest, Vec2i {iX, iY});
        if (iType == 0 && mapListNodes[iMap]->pfFilters[game_values.selectedmapfilter])
            rm->menu_map_filter.drawStretch({iFilterTagAnimationFrame, 24, 24, 24}, blitdest, {iX, iY, 48, 48});
    }
}

const std::string* MI_MapBrowser::Title() const
{
    return &sTitle;
}

const char* MI_MapBrowser::Hint() const
{
    return iType == 0 ? "A  In the filter     B  Done" : "A  Choose     B  Back";
}

void MI_MapBrowser::Cells(std::vector<UI_Cell>& cells)
{
    for (short iMap = 0; iMap < 9 && iMap + iPage * 9 < iMapCount; iMap++) {
        UI_Cell cell;
        cell.kind = UI_Cell::Small;
        cell.control = this;
        cell.part = iMap;
        cell.selected = iMap == iSelectedRow * 3 + iSelectedCol;
        cell.on = iType == 0 && mapListNodes[iMap]->pfFilters[game_values.selectedmapfilter];
        cell.label = mapTitle(mapNames[iMap]);
        cells.push_back(std::move(cell));
    }
}

MenuCodeEnum MI_MapBrowser::Modify(bool modify)
{
    fModifying = modify;
    return MENU_CODE_MODIFY_ACCEPTED;
}

MenuCodeEnum MI_MapBrowser::SendInput(CPlayerInput * playerInput)
{
    //A touched name: select it, and the same as A
    for (const CPlayerInput::Tap& tap : playerInput->taps) {
        if (!tap.fPressed || (iControllingTeam != -1 && (tap.iPlayer < 0 || iControllingTeam != LookupTeamID(tap.iPlayer))))
            continue;
        if (tap.iAction == CPlayerInput::TAP_BACK)
            return MENU_CODE_MAP_BROWSER_EXIT;
        if (tap.iAction == CPlayerInput::TAP_LEFT || tap.iAction == CPlayerInput::TAP_RIGHT) {
            const short iPages = (iMapCount + 8) / 9;
            iPage = (iPage + (tap.iAction == CPlayerInput::TAP_RIGHT ? 1 : iPages - 1)) % iPages;
            iSelectedRow = iSelectedCol = 0;
            iSelectedIndex = iPage * 9;
            LoadPage(iPage, iType == 1);
            return MENU_CODE_NONE;
        }
        if (tap.iCell < 9 && tap.iCell + iPage * 9 < iMapCount) {
            iSelectedRow = tap.iCell / 3;
            iSelectedCol = tap.iCell % 3;
            iSelectedIndex = tap.iCell + iPage * 9;
            playerInput->outputControls[tap.iPlayer < 0 ? 0 : tap.iPlayer].menu_select.fPressed = true;
        }
    }

    for (int iPlayer = 0; iPlayer < 4; iPlayer++) {
        //Only allow the controlling team to control the menu (if there is one)
        if (iControllingTeam != -1) {
            if (iControllingTeam != LookupTeamID(iPlayer) || game_values.playercontrol[iPlayer] != 1)
                continue;
        }

        if (playerInput->outputControls[iPlayer].menu_down.fPressed) {
            short iSkipRows = 1;
            if (playerInput->outputControls[iPlayer].menu_scrollfast.fDown)
                iSkipRows = 3;

            iSelectedIndex = (iSelectedRow + iSkipRows) * 3 + iSelectedCol + iPage * 9;

            if (iSelectedIndex >= iMapCount)
                iSelectedIndex = iMapCount - 1;

            iSelectedRow = (iSelectedIndex / 3) % 3;
            iSelectedCol = iSelectedIndex % 3;

            short iOldPage = iPage;
            iPage = iSelectedIndex / 9;

            if (iOldPage != iPage)
                LoadPage(iPage, iType == 1);

            return MENU_CODE_NONE;
        }

        if (playerInput->outputControls[iPlayer].menu_up.fPressed) {
            short iSkipRows = 1;
            if (playerInput->outputControls[iPlayer].menu_scrollfast.fDown)
                iSkipRows = 3;

            iSelectedIndex = (iSelectedRow - iSkipRows) * 3 + iSelectedCol + iPage * 9;

            if (iSelectedIndex < 0)
                iSelectedIndex = 0;

            iSelectedRow = (iSelectedIndex / 3) % 3;
            iSelectedCol = iSelectedIndex % 3;

            short iOldPage = iPage;
            iPage = iSelectedIndex / 9;

            if (iOldPage != iPage)
                LoadPage(iPage, iType == 1);

            return MENU_CODE_NONE;
        }

        if (playerInput->outputControls[iPlayer].menu_left.fPressed) {
            short iNextIndex = iSelectedRow * 3 + iSelectedCol - 1 + iPage * 9;

            if (iNextIndex < 0)
                return MENU_CODE_NONE;

            iSelectedIndex = iNextIndex;

            if (--iSelectedCol < 0) {
                iSelectedCol = 2;

                if (--iSelectedRow < 0) {
                    iSelectedRow = 2;
                    LoadPage(--iPage, iType == 1);
                }
            }

            return MENU_CODE_NONE;
        }

        if (playerInput->outputControls[iPlayer].menu_right.fPressed) {
            short iNextIndex = iSelectedRow * 3 + iSelectedCol + 1 + iPage * 9;

            if (iNextIndex >= iMapCount)
                return MENU_CODE_NONE;

            iSelectedIndex = iNextIndex;

            if (++iSelectedCol > 2) {
                iSelectedCol = 0;

                if (++iSelectedRow > 2) {
                    iSelectedRow = 0;
                    LoadPage(++iPage, iType == 1);
                }
            }

            return MENU_CODE_NONE;
        }

        if (playerInput->outputControls[iPlayer].menu_select.fPressed) {
            if (iType == 0) {
                mapListNodes[iSelectedRow * 3 + iSelectedCol]->pfFilters[game_values.selectedmapfilter] = !mapListNodes[iSelectedRow * 3 + iSelectedCol]->pfFilters[game_values.selectedmapfilter];
                game_values.fNeedWriteFilters = true;
            } else {
                maplist->SetCurrent(mapListItr[iSelectedRow * 3 + iSelectedCol]);
                return MENU_CODE_MAP_BROWSER_EXIT;
            }

            return MENU_CODE_NONE;
        }

        if (playerInput->outputControls[iPlayer].menu_cancel.fPressed) {
            return MENU_CODE_MAP_BROWSER_EXIT;
        }
    }

    return MENU_CODE_NONE;
}

void MI_MapBrowser::Reset(short type)
{
    iType = type;

    if (iType == 0) {
        iSelectedIndex = maplist->GetCurrent()->second.iIndex;

        iFilterTagAnimationTimer = 0;
        iFilterTagAnimationFrame = 72;

        iMapCount = maplist->count();
    } else {
        iSelectedIndex = maplist->GetCurrent()->second.iFilteredIndex;
        iMapCount = maplist->filteredCount();
    }

    iSelectedRow = (iSelectedIndex / 3) % 3;
    iSelectedCol = iSelectedIndex % 3;
    iPage = iSelectedIndex / 9;

    LoadPage(iPage, iType == 1);
}

void MI_MapBrowser::LoadPage(short page, bool fUseFilters)
{
    sTitle = "Maps " + std::to_string(page + 1) + "/" + std::to_string((iMapCount + 8) / 9);
    for (short iMap = 0; iMap < 9; iMap++) {
        short iIndex = iMap + page * 9;

        if (iIndex >= iMapCount)
            return;

        std::map<std::string, MapListNode>::iterator itr = maplist->GetIteratorAt(iIndex, fUseFilters);

        mapSurfaces[iMap] = g_map->thumbnail((*itr).second.filename);
        mapListNodes[iMap] = &(*itr).second;
        mapNames[iMap] = (*itr).first.c_str();
        mapListItr[iMap] = itr;
    }
}
