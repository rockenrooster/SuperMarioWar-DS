#include "Camera.h"

#include "GameMode.h"
#include "GameValues.h"
#include "ObjectContainer.h"
#include "map.h"
#include "movingplatform.h"
#include "objects/moving/MO_CarriedObject.h"
#include "ResourceManager.h"
#include "objects/moving/MovingObject.h"
#include "objects/overmap/WO_Area.h"
#include "objects/overmap/WO_KingOfTheHillZone.h"
#include "objects/overmap/WO_PipeBonus.h"
#include "objects/overmap/WO_PipeCoin.h"
#include "objects/overmap/WO_RaceGoal.h"
#include "plat/Draw.hpp"
#include "plat/Pads.hpp"
#include "player.h"

#include <algorithm>

extern CGameValues game_values;
extern CResourceManager* rm;
extern std::vector<CPlayer*> players;
extern CObjectContainer noncolcontainer;
extern CObjectContainer objectcontainer[3];
extern SDL_Surface* blitdest;
extern CMap* g_map;

Camera camera;

void Camera::Reset()
{
    //As in CPlayerInput::Update: the people take turns on the consoles
    int iHumans = 0, iHere = 0;
    iPlayer = -1;
    for (int i = 0; i < 4; i++) {
        if (game_values.playercontrol[i] != 1)
            continue;
        if (iHumans++ % plat::consoles == plat::thisConsole && iHere++ == 0)
            iPlayer = i;
    }
    fClose = !plat::PHONE && iHere == 1;
    fSnap = true;
    iExactLeft = (640 - WIDTH) / 2 * 16;
    iExactTop = (480 - HEIGHT) / 2 * 16;
    Update();
}

void Camera::Update()
{
    if (!fClose)
        return;

    //Out of the match: watch somebody else
    const CPlayer* target = nullptr;
    for (const CPlayer* player : players) {
        if (player->getGlobalID() == iPlayer || !target)
            target = player;
    }

    if (target && !target->isdead()) {
        const int iGoalX = std::clamp(target->centerX() - WIDTH / 2, 0, 640 - WIDTH) * 16;
        const int iGoalY = std::clamp(target->centerY() - HEIGHT / 2, 0, 480 - HEIGHT) * 16;
        const auto follow = [&](int& at, int goal) {
            const int way = goal - at;
            at = fSnap || std::abs(way) < 8 ? goal : at + way / 8;
        };
        follow(iExactLeft, iGoalX);
        follow(iExactTop, iGoalY);
        fSnap = false;
    }

    //Whole pixels of the DS, 2 of the arena's, or the pictures would shiver against the background
    iLeft = (iExactLeft + 16) / 32 * 2;
    iTop = (iExactTop + 16) / 32 * 2;
}

void Camera::Begin() const
{
    if (fClose)
        plat::setView(5, 4, iLeft, iTop);
}

void Camera::End() const
{
    plat::setView();
}

void Camera::DrawOthers() const
{
    if (!fClose || game_values.gamemode->gameover)
        return;

    for (const CPlayer* player : players) {
        if (player->isdead())
            continue;
        const int iX = (player->centerX() - iLeft) * 5 / 4, iY = (player->centerY() - iTop) * 5 / 4;
        if (iX > -10 && iX < 650 && iY > -10 && iY < 490)
            continue;
        const short iID = player->getGlobalID();
        rm->spr_menu_boxed_numbers.drawStretch({iID * 16, game_values.colorids[iID] * 16, 16, 16}, blitdest,
            {std::clamp(iX - 20, 5, 595), std::clamp(iY - 20, 5, 435), 40, 40});
    }
}

void mapMarks(std::vector<MapMark>& marks)
{
    for (const MovingPlatform* platform : g_map->movingPlatforms()) {
        platform->eachTile([&](int x, int y) {
            x = ((x + 16) % 640 + 640) % 640 - 16;  //the arena joins left to right
            if (y > -32 && y < 480)
                marks.push_back({static_cast<short>(x + 16), static_cast<short>(y + 16), -2});
        });
    }

    const auto goal = [&](CObject& object) {
        marks.push_back({static_cast<short>(object.x() + object.collisionRectW() / 2), static_cast<short>(object.y() + object.collisionRectH() / 2), -1});
    };
    CObjectContainer* const containers[] = {&noncolcontainer, &objectcontainer[0], &objectcontainer[1], &objectcontainer[2]};
    for (CObjectContainer* container : containers) {
        for (const std::unique_ptr<CObject>& object : container->list()) {
            if (object->isDead())
                continue;
            if (auto* moving = dynamic_cast<IO_MovingObject*>(object.get())) {
                switch (moving->getMovingObjectType()) {
                    case movingobject_egg: case movingobject_star: case movingobject_flag: case movingobject_flagbase:
                    case movingobject_phantokey: case movingobject_yoshi: case movingobject_coin: case movingobject_collectioncard:
                    case movingobject_treasurechest: case movingobject_sledgebrother:
                        goal(*object);
                    default:
                        break;
                }
            } else if (dynamic_cast<OMO_KingOfTheHillZone*>(object.get()) || dynamic_cast<OMO_RaceGoal*>(object.get()) || dynamic_cast<OMO_Area*>(object.get())
                    || dynamic_cast<OMO_PipeCoin*>(object.get()) || dynamic_cast<OMO_PipeBonus*>(object.get())) {
                goal(*object);
            }
        }
    }
    for (const CPlayer* player : players) {
        if (!player->isdead())
            marks.push_back({player->centerX(), player->centerY(), game_values.colorids[player->getGlobalID()]});
    }
}
