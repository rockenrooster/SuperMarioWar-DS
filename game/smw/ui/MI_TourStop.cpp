#include "MI_TourStop.h"
#include "MapTitles.h"

#include "GameValues.h"
#include "ResourceManager.h"
#include "WorldTourStop.h"
#include "gamemodes/MiniBoss.h"
#include "gamemodes/MiniBoxes.h"
#include "gamemodes/MiniPipe.h"
#include "ui/MI_Button.h"
#include "ui/MI_Image.h"
#include "ui/MI_ImageSelectField.h"
#include "ui/MI_MapField.h"
#include "ui/MI_SelectField.h"
#include "ui/MI_Text.h"

extern CGameValues game_values;
extern CResourceManager* rm;

extern CGameMode* gamemodes[GAMEMODE_LAST];
extern CGM_Pipe_MiniGame* pipegamemode;
extern CGM_Boss_MiniGame* bossgamemode;
extern CGM_Boxes_MiniGame* boxesgamemode;


//Call with x = 70 and y == 80
MI_TourStop::MI_TourStop(short x, short y, bool fWorld)
    : UI_Control(x, y)
    , fIsWorld(fWorld)
{
    ShowOnTop(true);
    if (fIsWorld) {
        miModeField = std::make_unique<MI_ImageSelectField>(&rm->spr_selectfielddisabled, &rm->menu_mode_small, 70, 85, "Mode", 305, 90, 16, 16);
        miGoalField = std::make_unique<MI_SelectField<short>>(&rm->spr_selectfielddisabled, 380, 85, "Goal", 190, 90);
        miPointsField = std::make_unique<MI_SelectField<short>>(&rm->spr_selectfielddisabled, 380, 125, "Score", 190, 90);

        miBonusField = std::make_unique<MI_SelectField<short>>(&rm->spr_selectfielddisabled, 70, 125, "Bonus", 305, 90);
        miBonusField->Disable(true);

        miEndStageImage[0] = std::make_unique<MI_Image>(&rm->spr_worlditemsplace, 54, 201, 0, 20, 80, 248, 1, 1, 0);
        miEndStageImage[0]->setVisible(false);

        miEndStageImage[1] = std::make_unique<MI_Image>(&rm->spr_worlditemsplace, 506, 201, 0, 20, 80, 248, 1, 1, 0);
        miEndStageImage[1]->setVisible(false);

        for (short iBonus = 0; iBonus < 10; iBonus++) {
            miBonusIcon[iBonus] = std::make_unique<MI_Image>(&rm->spr_worlditemssmall, 170 + iBonus * 20, 133, 0, 0, 16, 16, 1, 1, 0);
            miBonusBackground[iBonus] = std::make_unique<MI_Image>(&rm->spr_worlditemsplace, 168 + iBonus * 20, 131, 0, 0, 20, 20, 1, 1, 0);

            miBonusIcon[iBonus]->setVisible(false);
            miBonusBackground[iBonus]->setVisible(false);
        }
    } else {
        miModeField = std::make_unique<MI_ImageSelectField>(&rm->spr_selectfielddisabled, &rm->menu_mode_small, 70, 85, "Mode", 500, 120, 16, 16);
        miGoalField = std::make_unique<MI_SelectField<short>>(&rm->spr_selectfielddisabled, 70, 125, "Goal", 246, 120);
        miPointsField = std::make_unique<MI_SelectField<short>>(&rm->spr_selectfielddisabled, 70 + 254, 125, "Score", 246, 120);

        miBonusField = 0;
    }

    miStartButton = std::make_unique<MI_Button>(&rm->spr_selectfield, 70, 45, "Start", 500);
    miStartButton->SetCode(MENU_CODE_TOUR_STOP_CONTINUE);
    miStartButton->Select(true);

    miMapField = std::make_unique<MI_MapField>(&rm->spr_selectfielddisabled, 70, 165, "Map", 500, 120, false);
    miMapField->Disable(true);

    miModeField->Disable(true);
    miGoalField->Disable(true);
    miPointsField->Disable(true);

    miTourStopLeftHeaderBar = std::make_unique<MI_Image>(&rm->menu_plain_field, 0, 0, 0, 0, 320, 32, 1, 1, 0);
    miTourStopMenuRightHeaderBar = std::make_unique<MI_Image>(&rm->menu_plain_field, 320, 0, 192, 0, 320, 32, 1, 1, 0);
    miTourStopMenuHeaderText = std::make_unique<MI_HeaderText>("Tour Stop", 320, 5);
}

MenuCodeEnum MI_TourStop::Modify(bool fModify)
{
    return miStartButton->Modify(fModify);
}

void MI_TourStop::Update()
{
    if (!m_visible)
        return;

    miStartButton->Update();

    miModeField->Update();
    miGoalField->Update();
    miPointsField->Update();
    miMapField->Update();

    if (fIsWorld) {
        miBonusField->Update();
    }

    miTourStopLeftHeaderBar->Update();
    miTourStopMenuRightHeaderBar->Update();
    miTourStopMenuHeaderText->Update();
}

void MI_TourStop::Draw()
{
    miMapField->Draw();
}

const std::string* MI_TourStop::Title() const
{
    return miTourStopMenuHeaderText->Title();
}

void MI_TourStop::Cells(std::vector<UI_Cell>& cells)
{
    miStartButton->Cells(cells);
    cells.back().control = this;
    cells.back().selected = true;
    const size_t iInfo = cells.size();
    miModeField->Cells(cells);
    miGoalField->Cells(cells);
    miPointsField->Cells(cells);
    if (fIsWorld) {
        const TourStop* tourstop = game_values.tourstops[game_values.tourstopcurrent];
        for (short iBonus = 0; iBonus < tourstop->iNumBonuses; iBonus++) {
            static const char* const places[] = {"1st Place", "2nd Place", "3rd Place", "4th Place"};
            const WorldStageBonus& bonus = tourstop->wsbBonuses[iBonus];
            UI_Cell cell;
            cell.kind = UI_Cell::Info;
            cell.label = places[bonus.iWinnerPlace & 3];
            cell.value = powerupName(bonus.iBonus);
            cell.icon = bonus.iBonus < NUM_POWERUPS ? ICON_ITEM + bonus.iBonus : ICON_WORLD + bonus.iBonus - NUM_POWERUPS;
            cells.push_back(std::move(cell));
        }
    }
    for (size_t i = iInfo; i < cells.size(); i++)
        cells[i].control = this;
}

MenuCodeEnum MI_TourStop::Press(short)
{
    return miStartButton->Modify(true);
}

void MI_TourStop::Refresh(short iTourStop)
{
    TourStop * tourstop = game_values.tourstops[iTourStop];

    if (tourstop->iStageType == 0) {
        miModeField->clear();

        CGameMode * gamemode = NULL;
        short tourstopicon = 0;
        if (tourstop->iMode == game_mode_pipe_minigame) {
            gamemode = pipegamemode;
            tourstopicon = 25;
        } else if (tourstop->iMode == game_mode_boss_minigame) {
            bossgamemode->SetBossType(tourstop->gmsSettings.boss.bosstype);
            gamemode = bossgamemode;
            tourstopicon = 26;
        } else if (tourstop->iMode == game_mode_boxes_minigame) {
            gamemode = boxesgamemode;
            tourstopicon = 27;
        } else {
            gamemode = gamemodes[tourstop->iMode];
            tourstopicon = tourstop->iMode;
        }

        miModeField->add(gamemode->GetModeName(), tourstopicon);

        miGoalField->clear();
        char szTemp[16];
        sprintf(szTemp, "%d", tourstop->iGoal);
        miGoalField->add(szTemp, 0, false);
        miGoalField->setTitle(gamemode->GetGoalName());

        miPointsField->clear();
        sprintf(szTemp, "%d", tourstop->iPoints);
        miPointsField->add(szTemp, 0, false);

        if (tourstop->iMode == game_mode_pipe_minigame) {
            bool fFound = miMapField->SetMap(tourstop->pszMapFile.c_str(), true);

            if (!fFound)
                miMapField->SetSpecialMap("Pipe Minigame", "maps/special/two52_special_pipe_minigame.map");
        } else if (tourstop->iMode == game_mode_boss_minigame) {
            bool fFound = miMapField->SetMap(tourstop->pszMapFile.c_str(), true);

            if (!fFound) {
                switch (tourstop->gmsSettings.boss.bosstype) {
                    case Boss::Hammer:
                        miMapField->SetSpecialMap("Hammer Boss Minigame", "maps/special/two52_special_hammerboss_minigame.map");
                        break;
                    case Boss::Bomb:
                        miMapField->SetSpecialMap("Bomb Boss Minigame", "maps/special/two52_special_bombboss_minigame.map");
                        break;
                    case Boss::Fire:
                        miMapField->SetSpecialMap("Fire Boss Minigame", "maps/special/two52_special_fireboss_minigame.map");
                        break;
                }
            }
        } else if (tourstop->iMode == game_mode_boxes_minigame) {
            bool fFound = miMapField->SetMap(tourstop->pszMapFile.c_str(), true);

            if (!fFound)
                miMapField->SetSpecialMap("Boxes Minigame", "maps/special/two52_special_boxes_minigame.map");
        } else {
            miMapField->SetMap(tourstop->pszMapFile.c_str(), true);
        }

        miTourStopMenuHeaderText->SetText(mapTitle(tourstop->szName));

        if (fIsWorld) {
            miBonusField->clear();
            miEndStageImage[0]->setVisible(tourstop->fEndStage);
            miEndStageImage[1]->setVisible(tourstop->fEndStage);

            for (short iBonus = 0; iBonus < 10; iBonus++) {
                bool fShowBonus = iBonus < tourstop->iNumBonuses;
                if (fShowBonus) {
                    short iBonusIcon = tourstop->wsbBonuses[iBonus].iBonus;
                    miBonusIcon[iBonus]->SetImageSource(iBonusIcon < NUM_POWERUPS ? &rm->spr_storedpowerupsmall : &rm->spr_worlditemssmall);
                    miBonusIcon[iBonus]->SetImage((iBonusIcon < NUM_POWERUPS ? iBonusIcon : iBonusIcon - NUM_POWERUPS) << 4, 0, 16, 16);
                    miBonusBackground[iBonus]->SetImage(tourstop->wsbBonuses[iBonus].iWinnerPlace * 20, 0, 20, 20);
                }

                miBonusIcon[iBonus]->setVisible(fShowBonus);
                miBonusBackground[iBonus]->setVisible(fShowBonus);
            }
        }
    }
}
