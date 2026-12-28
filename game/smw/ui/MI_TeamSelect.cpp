#include "MI_TeamSelect.h"

#include "plat/Pads.hpp"

#include "gfx.h"
#include "Game.h"
#include "GameValues.h"
#include "RandomNumberGenerator.h"
#include "ResourceManager.h"
#include "FileList.h"
#include "ui/MI_Image.h"

extern CGameValues game_values;
extern CResourceManager* rm;

extern SkinList *skinlist;
extern SDL_Surface* blitdest;

/**************************************
 * MI_TeamSelect Class
 **************************************/

MI_TeamSelect::MI_TeamSelect(gfxSprite * spr_background_ref, short x, short y) :
    UI_Control(x, y)
{
    ShowOnTop();
    spr = spr_background_ref;
    for (short iTeam = 0; iTeam < 4; iTeam++) {
        iTeamCounts[iTeam] = game_values.teamcounts[iTeam];

        for (short iSlot = 0; iSlot < 3; iSlot++)
            iTeamIDs[iTeam][iSlot] = game_values.teamids[iTeam][iSlot];

        fReady[iTeam] = false;
    }

    iAnimationTimer = 0;
    iAnimationFrame = 0;
    iRandomAnimationFrame = 0;
}

MI_TeamSelect::~MI_TeamSelect()
{
}

void MI_TeamSelect::Update()
{
    if (++iAnimationTimer > 7) {
        iAnimationTimer = 0;

        iAnimationFrame += 2;
        if (iAnimationFrame > 2)
            iAnimationFrame = 0;

        iRandomAnimationFrame += 32;
        if (iRandomAnimationFrame >= 128)
            iRandomAnimationFrame = 0;
    }
}

//Two people on one console: each has half of its buttons
static bool SharedConsole()
{
    int iHumans = 0;
    for (const short iControl : game_values.playercontrol)
        iHumans += iControl == 1;
    return !plat::PHONE && iHumans > plat::consoles;
}

const std::string* MI_TeamSelect::Title() const
{
    static const std::string title = "Teams and Characters";
    return &title;
}

const char* MI_TeamSelect::Hint() const
{
    //Linked: this console is ready, the other one is not
    if (plat::linked && !fAllReady) {
        bool fOwnReady = true;
        for (short iPlayer = 0; iPlayer < 4; iPlayer++)
            fOwnReady &= fReady[iPlayer] || !ui_here(iPlayer);
        static std::string waiting;
        waiting = std::string("Waiting for ") + plat::otherName + "...";
        if (fOwnReady)
            return waiting.c_str();
    }
    return SharedConsole() ? "Ready: L,  R     Back: SELECT, START" : fAllReady ? "A  Go on     B  Change" : plat::PHONE ? "D-Pad  Change   X  Random Character   A  Ready" : "D-Pad  Change   X  Any   A  Ready";
}

void MI_TeamSelect::Draw()
{
    //DS port: the four teams fill the upper screen; the names are below (Cells)
    const SDL_Rect rBackground {0, 0, 416, 208};
    spr->drawStretch(rBackground, blitdest, {0, 90, 640, 320});
    rm->menu_font_large.drawCentered(320, 26, "Choose Your Team");
    if (fAllReady)
        rm->menu_font_small.drawCentered(320, 428, SharedConsole() ? "Press L or R to go on" : plat::PHONE ? "Everybody is ready" : "Press A to go on");

    for (short iTeam = 0; iTeam < 4; iTeam++) {
        for (short iTeamItem = 0; iTeamItem < iTeamCounts[iTeam]; iTeamItem++) {
            const short iPlayerID = iTeamIDs[iTeam][iTeamItem];
            const int iX = iTeam * 148 + 28 + 32, iY = 135 + iTeamItem * 82;
            if (game_values.randomskin[iPlayerID])
                spr->drawStretch({416, fReady[iPlayerID] ? 0 : iRandomAnimationFrame, 42, 32}, blitdest, {iX, iY + 8, 80, 62});
            else
                rm->spr_player[iPlayerID][fReady[iPlayerID] ? 0 : iAnimationFrame].drawStretch({0, 0, 32, 32}, blitdest, {iX, iY, 80, 80});
            rm->spr_menu_boxed_numbers.drawStretch({iPlayerID * 16, game_values.colorids[iPlayerID] * 16, 16, 16}, blitdest, {iX - 28, iY + 38, 40, 40});
        }
    }
}

void MI_TeamSelect::Cells(std::vector<UI_Cell>& cells)
{
    for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
        if (game_values.playercontrol[iPlayer] == 0)
            continue;
        UI_Cell cell;
        cell.kind = UI_Cell::Card;
        cell.control = this;
        cell.part = cell.player = iPlayer;
        cell.on = fReady[iPlayer];
        cell.level = game_values.colorids[iPlayer];
        cell.label = game_values.randomskin[iPlayer] ? "Random" : skinlist->at(game_values.skinids[iPlayer]).name;
        cell.value = game_values.playercontrol[iPlayer] == 2 ? "Computer" : fReady[iPlayer] ? "Ready!" : "Choosing";
        cell.joined = cells.size() % 2;
        if (plat::linked && game_values.playercontrol[iPlayer] == 1)
            cell.owner = ui_who(iPlayer);
        cells.push_back(std::move(cell));
    }

    //Room for the most important buttons
    if (cells.size() > 2)
        return;
    if (plat::PHONE)
        return;
    static const char* const alone[] = {"In the match", "D-Pad: move     A: jump", "Hold X: run, pick up, throw", "L: use the stored item"};
    static const char* const shared[] = {"In the match", "Left: D-Pad, Up jumps, L runs", "Right: Y and A, X jumps, R runs", "Items: SELECT, START"};
    for (int i = 0; i < 4; i++) {
        UI_Cell cell;
        cell.kind = UI_Cell::Text;
        cell.control = this;
        cell.on = i == 0;
        cell.label = (SharedConsole() ? shared : alone)[i];
        cells.push_back(std::move(cell));
    }
}

MenuCodeEnum MI_TeamSelect::SendInput(CPlayerInput * playerInput)
{
    //A touched card is that player's A, or B if the player is ready already
    for (const CPlayerInput::Tap& tap : playerInput->taps) {
        if (!tap.fPressed)
            continue;
        if (tap.iAction == CPlayerInput::TAP_BACK) {
            fModifying = false;
            return MENU_CODE_BACK_TO_MATCH_SELECTION_MENU;
        }
        short iCard = 0;
        for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
            if (game_values.playercontrol[iPlayer] > 0 && iCard++ == tap.iCell) {
                if (tap.iAction != CPlayerInput::TAP_CELL) {  //the phone's cards have buttons for these
                    COutputControl& keys = playerInput->outputControls[iPlayer];
                    if (game_values.playercontrol[iPlayer] == 1)
                        (tap.iAction == CPlayerInput::TAP_LEFT ? keys.menu_up : tap.iAction == CPlayerInput::TAP_RIGHT ? keys.menu_down : keys.menu_right).fPressed = true;
                    continue;
                }
                if (game_values.playercontrol[iPlayer] == 1 && fReady[iPlayer] && !fAllReady)
                    playerInput->outputControls[iPlayer].menu_cancel.fPressed = true;
                else
                    playerInput->outputControls[iPlayer].menu_select.fPressed = true;
            }
        }
    }

    for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
        COutputControl * playerKeys = &game_values.playerInput.outputControls[iPlayer];

        if (game_values.playercontrol[iPlayer] > 0 && !fReady[iPlayer]) { //if this player is player or cpu
            if (playerKeys->menu_left.fPressed) {
                if (playerKeys->menu_right.fDown)
                    game_values.randomskin[iPlayer] = !game_values.randomskin[iPlayer];
                else
                    FindNewTeam(iPlayer, -1);
            }

            if (playerKeys->menu_right.fPressed) {
                if (playerKeys->menu_left.fDown)
                    game_values.randomskin[iPlayer] = !game_values.randomskin[iPlayer];
                else
                    FindNewTeam(iPlayer, 1);
            }

            //Scroll up/down through player skins
            if (!game_values.randomskin[iPlayer]) {
                if (playerKeys->menu_up.fPressed) {
                    do {
                        if (playerKeys->menu_down.fDown) {
                            game_values.skinids[iPlayer] = RANDOM_INT(skinlist->count());
                        } else {
                            if (--game_values.skinids[iPlayer] < 0)
                                game_values.skinids[iPlayer] = (short)skinlist->count() - 1;
                        }
                    } while (!rm->LoadMenuSkin(iPlayer, game_values.skinids[iPlayer], game_values.colorids[iPlayer], false));
                } else if (playerKeys->menu_up.fDown) {
                    if (iFastScroll[iPlayer] == 0) {
                        if (++iFastScrollTimer[iPlayer] > 40) {
                            iFastScroll[iPlayer] = 1;
                        }
                    } else {
                        if (++iFastScrollTimer[iPlayer] > 5) {
                            do {
                                if (--game_values.skinids[iPlayer] < 0)
                                    game_values.skinids[iPlayer] = (short)skinlist->count() - 1;
                            } while (!rm->LoadMenuSkin(iPlayer, game_values.skinids[iPlayer], game_values.colorids[iPlayer], false));

                            iFastScrollTimer[iPlayer] = 0;
                        }
                    }
                }

                if (playerKeys->menu_down.fPressed) {
                    do {
                        if (playerKeys->menu_up.fDown) {
                            game_values.skinids[iPlayer] = RANDOM_INT( skinlist->count());
                        } else {
                            if (++game_values.skinids[iPlayer] >= skinlist->count())
                                game_values.skinids[iPlayer] = 0;
                        }
                    } while (!rm->LoadMenuSkin(iPlayer, game_values.skinids[iPlayer], game_values.colorids[iPlayer], false));
                } else if (playerKeys->menu_down.fDown) {
                    if (iFastScroll[iPlayer] == 0) {
                        if (++iFastScrollTimer[iPlayer] > 40) {
                            iFastScroll[iPlayer] = 1;
                        }
                    } else {
                        if (++iFastScrollTimer[iPlayer] > 5) {
                            do {
                                if (++game_values.skinids[iPlayer] >= skinlist->count())
                                    game_values.skinids[iPlayer] = 0;
                            } while (!rm->LoadMenuSkin(iPlayer, game_values.skinids[iPlayer], game_values.colorids[iPlayer], false));

                            iFastScrollTimer[iPlayer] = 0;
                        }
                    }
                }

                if ((!playerKeys->menu_up.fDown && !playerKeys->menu_down.fDown) ||
                        (playerKeys->menu_up.fDown && playerKeys->menu_down.fDown)) {
                    iFastScroll[iPlayer] = 0;
                    iFastScrollTimer[iPlayer] = 0;
                }
            } else {
                iFastScroll[iPlayer] = 0;
                iFastScrollTimer[iPlayer] = 0;
            }

            if (playerKeys->menu_random.fPressed) {
                if (playerKeys->menu_scrollfast.fDown) {
                    game_values.randomskin[iPlayer] = !game_values.randomskin[iPlayer];
                } else if (!game_values.randomskin[iPlayer]) {
                    do {
                        game_values.skinids[iPlayer] = RANDOM_INT(skinlist->count());
                    } while (!rm->LoadMenuSkin(iPlayer, game_values.skinids[iPlayer], game_values.colorids[iPlayer], false));
                }
            }
        }

        if (playerInput->outputControls[iPlayer].menu_select.fPressed) {
            fReady[iPlayer] = true;

            if (fAllReady) {
                fModifying = false;
                return MENU_CODE_TO_GAME_SETUP_MENU;
            }

            fAllReady = true;
            for (short i = 0; i < 4; i++) {
                if (!fReady[i]) {
                    fAllReady = false;
                    break;
                }
            }
        }

        if (playerInput->outputControls[iPlayer].menu_cancel.fPressed) {
            if (game_values.playercontrol[iPlayer] > 0 && fReady[iPlayer]) {
                fReady[iPlayer] = false;
                fAllReady = false;
            } else {
                fModifying = false;
                return MENU_CODE_BACK_TO_MATCH_SELECTION_MENU;
            }
        }
    }

    return MENU_CODE_NONE;
}

MenuCodeEnum MI_TeamSelect::Modify(bool modify)
{
    fModifying = modify;
    return MENU_CODE_MODIFY_ACCEPTED;
}

void MI_TeamSelect::FindNewTeam(short iPlayerID, short iDirection)
{
    for (short iTeam = 0; iTeam < 4; iTeam++) {
        for (short iTeamItem = 0; iTeamItem < iTeamCounts[iTeam]; iTeamItem++) {
            if (iTeamIDs[iTeam][iTeamItem] == iPlayerID) {
                iTeamCounts[iTeam]--;

                for (int iMovePlayer = iTeamItem; iMovePlayer < iTeamCounts[iTeam]; iMovePlayer++)
                    iTeamIDs[iTeam][iMovePlayer] = iTeamIDs[iTeam][iMovePlayer + 1];

                short iNewTeam = iTeam;
                bool fOnlyTeam = true;

                do {
                    iNewTeam += iDirection;

                    if (iNewTeam < 0)
                        iNewTeam = 3;
                    else if (iNewTeam > 3)
                        iNewTeam = 0;

                    fOnlyTeam = true;
                    for (int iMovePlayer = 0; iMovePlayer < 4; iMovePlayer++) {
                        if (iMovePlayer == iNewTeam)
                            continue;

                        if (iTeamCounts[iMovePlayer] > 0) {
                            fOnlyTeam = false;
                            break;
                        }
                    }
                } while (fOnlyTeam);

                iTeamIDs[iNewTeam][iTeamCounts[iNewTeam]] = iPlayerID;
                iTeamCounts[iNewTeam]++;

                if (game_values.teamcolors) {
                    game_values.colorids[iPlayerID] = iNewTeam;

                    //Skip skins that are invalid
                    while (!rm->LoadMenuSkin(iPlayerID, game_values.skinids[iPlayerID], iNewTeam, false)) {
                        if (++game_values.skinids[iPlayerID] >= skinlist->count())
                            game_values.skinids[iPlayerID] = 0;
                    }
                }

                return;
            }
        }
    }
}

void MI_TeamSelect::Reset()
{
    for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
        short iTeamID;
        short iSlotID;
        bool fFound = false;
        for (iTeamID = 0; iTeamID < 4; iTeamID++) {
            for (iSlotID = 0; iSlotID < iTeamCounts[iTeamID]; iSlotID++) {
                if (iTeamIDs[iTeamID][iSlotID] == iPlayer) {
                    fFound = true;
                    break;
                }
            }

            if (fFound)
                break;
        }

        if (fFound) {
            //Need to remove the player
            if (game_values.playercontrol[iPlayer] == 0) {
                iTeamCounts[iTeamID]--;

                if (iTeamCounts[iTeamID] > iSlotID) {
                    for (short iSlot = iSlotID; iSlot < iTeamCounts[iTeamID]; iSlot++) {
                        iTeamIDs[iTeamID][iSlot] = iTeamIDs[iTeamID][iSlot + 1];
                    }
                }
            }
        } else {
            //A new player was added so find a spot for him
            if (game_values.playercontrol[iPlayer] > 0) {
                short iLookForNewTeam = iPlayer;

                while (iTeamCounts[iLookForNewTeam] >= 3) {
                    if (++iLookForNewTeam >= 4)
                        iLookForNewTeam = 0;
                }

                iTeamIDs[iLookForNewTeam][iTeamCounts[iLookForNewTeam]] = iPlayer;
                iTeamCounts[iLookForNewTeam]++;

                if (game_values.teamcolors)
                    game_values.colorids[iPlayer] = iLookForNewTeam;
            }
        }
    }

    //Check to see if there is only one team and if so, split them up

    short iCountTeams = 0;
    short iLastTeam = 0;
    for (short iTeamID = 0; iTeamID < 4; iTeamID++) {
        if (iTeamCounts[iTeamID] > 0) {
            iCountTeams++;
            iLastTeam = iTeamID;
        }
    }

    if (iCountTeams == 1) {
        short iLookForNewTeam = iLastTeam;
        if (++iLookForNewTeam >= 4)
            iLookForNewTeam = 0;

        iTeamCounts[iLastTeam]--;
        short iPlayer = iTeamIDs[iLastTeam][iTeamCounts[iLastTeam]];
        iTeamIDs[iLookForNewTeam][iTeamCounts[iLookForNewTeam]] = iPlayer;
        iTeamCounts[iLookForNewTeam]++;

        if (game_values.teamcolors)
            game_values.colorids[iPlayer] = iLookForNewTeam;
    }

    iAnimationTimer = 0;
    iAnimationFrame = 0;

    fAllReady = true;

    for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
        iFastScroll[iPlayer] = 0;
        iFastScrollTimer[iPlayer] = 0;

        if (game_values.playercontrol[iPlayer] == 1) {
            fReady[iPlayer] = false;
            fAllReady = false;
        } else {
            fReady[iPlayer] = true;
        }

        //If debug build, then ignore the player ready stuff
#ifdef _DEBUG
        fReady[iPlayer] = true;
        fAllReady = true;
#endif

        if (game_values.playercontrol[iPlayer] == 0)
            continue;

        if (game_values.teamcolors)
            game_values.colorids[iPlayer] = GetTeam(iPlayer);
        else
            game_values.colorids[iPlayer] = iPlayer;

        //Skip skins that are invalid
        //TODO: this loops forever in emscripten build
        while (!rm->LoadMenuSkin(iPlayer, game_values.skinids[iPlayer], game_values.colorids[iPlayer], false)) {
            if (++game_values.skinids[iPlayer] >= skinlist->count())
                game_values.skinids[iPlayer] = 0;
        }
    }
}

short MI_TeamSelect::OrganizeTeams()
{
    iNumTeams = 0;
    for (short iTeam = 0; iTeam < 4; iTeam++) {
        game_values.teamcounts[iTeam] = 0;

        if (iTeamCounts[iTeam] > 0) {
            for (short iTeamSpot = 0; iTeamSpot < 3; iTeamSpot++)
                game_values.teamids[iNumTeams][iTeamSpot] = iTeamIDs[iTeam][iTeamSpot];

            game_values.teamcounts[iNumTeams] = iTeamCounts[iTeam];
            iNumTeams++;
        }
    }

    return iNumTeams;
}

short MI_TeamSelect::GetTeam(short iPlayerID)
{
    for (short iTeam = 0; iTeam < 4; iTeam++) {
        for (short iSlot = 0; iSlot < iTeamCounts[iTeam]; iSlot++) {
            if (iTeamIDs[iTeam][iSlot] == iPlayerID) {
                return iTeam;
            }
        }
    }

    return -1;
}
