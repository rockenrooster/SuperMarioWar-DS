#include "GSMenu.h"

#include "FileList.h"
#include "Game.h"
#include "GameValues.h"
#include "GSGameplay.h"
#include "plat/Draw.hpp"
#include "plat/Files.hpp"
#include "plat/Link.hpp"
#include "plat/Pads.hpp"
#include "map.h"
#include "MapList.h"
#include "path.h"
#include "RandomNumberGenerator.h"
#include "ResourceManager.h"
#include "Score.h"
#include "gamemodes/BonusHouse.h"
#include "gamemodes/MiniBoss.h"
#include "gamemodes/MiniBoxes.h"
#include "gamemodes/MiniPipe.h"
#include "ui/MI_BonusWheel.h"
#include "ui/MI_MapBrowser.h"
#include "ui/MI_MapField.h"
#include "ui/MI_MapFilterScroll.h"
#include "ui/MI_SelectField.h"
#include "ui/MI_TournamentScoreboard.h"
#include "ui/MI_TourStop.h"
#include "ui/MI_World.h"
#include "Version.h"
#include "world.h"
#include "WorldTourStop.h"

#include "menu/BonusWheelMenu.h"
#include "menu/GameSettingsMenu.h"
#include "menu/MainMenu.h"
#include "menu/MapFilterEditMenu.h"
#include "menu/MatchSelectionMenu.h"
#include "menu/ModeOptionsMenu.h"
#include "menu/OptionsMenu.h"
#include "menu/PlayerControlsMenu.h"
#include "menu/PlayerControlsSelectMenu.h"
#include "menu/TeamSelectMenu.h"
#include "menu/TournamentScoreboardMenu.h"
#include "menu/TourStopMenu.h"
#include "menu/WorldMenu.h"

#include "menu/options/EyeCandyOptionsMenu.h"
#include "menu/options/GameplayOptionsMenu.h"
#include "menu/options/GraphicsOptionsMenu.h"
#include "menu/options/PowerupDropRatesMenu.h"
#include "menu/options/PowerupSettingsMenu.h"
#include "menu/options/ProjectileLimitsMenu.h"
#include "menu/options/ProjectileOptionsMenu.h"
#include "menu/options/SoundOptionsMenu.h"
#include "menu/options/TeamOptionsMenu.h"


#include <algorithm>
#include <cstdlib> // atoi()
#include <cassert>


extern SDL_Surface* screen;
extern SDL_Surface* blitdest;


extern void SetGameModeSettingsFromMenu();
extern void LoadMapObjects(bool fPreview);
extern void UpdateScoreBoard();
extern short LookupTeamID(short id);

extern WorldMap g_worldmap;

extern void LoadCurrentMapBackground();
extern bool packsChanged;

extern CMap* g_map;

extern CScore *score[4];
extern short score_cnt;

extern CGameMode * gamemodes[GAMEMODE_LAST];
extern CGM_Bonus * bonushousemode;
extern CGM_Pipe_MiniGame * pipegamemode;
extern CGM_Boss_MiniGame * bossgamemode;
extern CGM_Boxes_MiniGame * boxesgamemode;
extern short currentgamemode;

extern CResourceManager* rm;
extern CGameValues game_values;

extern FiltersList *filterslist;
extern MapList *maplist;
extern SkinList *skinlist;
extern AnnouncerList *announcerlist;
extern MusicList *musiclist;
extern WorldMusicList *worldmusiclist;
extern GraphicsList *menugraphicspacklist;
extern GraphicsList *worldgraphicspacklist;
extern GraphicsList *gamegraphicspacklist;
extern SoundsList *soundpacklist;
extern TourList *tourlist;
extern WorldList *worldlist;

// std::uniue_ptr requires that the special member function have access
// to the complete types.
MenuState::MenuState() = default;
MenuState::~MenuState() = default;

MenuState& MenuState::instance()
{
    static MenuState menu;
    return menu;
}

bool MenuState::init()
{
    mMainMenu = std::make_unique<UI_MainMenu>();

    // Options menu
    mOptionsMenu = std::make_unique<UI_OptionsMenu>();
    mGameplayOptionsMenu = std::make_unique<UI_GameplayOptionsMenu>();
    mTeamOptionsMenu = std::make_unique<UI_TeamOptionsMenu>();
    mPowerupDropRatesMenu = std::make_unique<UI_PowerupDropRatesMenu>();
    mPowerupSettingsMenu = std::make_unique<UI_PowerupSettingsMenu>();
    mProjectileLimitsMenu = std::make_unique<UI_ProjectileLimitsMenu>();
    mProjectileOptionsMenu = std::make_unique<UI_ProjectileOptionsMenu>();
    mGraphicsOptionsMenu = std::make_unique<UI_GraphicsOptionsMenu>();
    mEyeCandyOptionsMenu = std::make_unique<UI_EyeCandyOptionsMenu>();
    mSoundOptionsMenu = std::make_unique<UI_SoundOptionsMenu>();

    // Controls menu
    mPlayerControlsSelectMenu = std::make_unique<UI_PlayerControlsSelectMenu>();
    mPlayerControlsMenu = std::make_unique<UI_PlayerControlsMenu>();

    // Gameplay menu
    mModeOptionsMenu = std::make_unique<UI_ModeOptionsMenu>();
    mMatchSelectionMenu = std::make_unique<UI_MatchSelectionMenu>();
    mGameSettingsMenu = std::make_unique<UI_GameSettingsMenu>();
    mMapFilterEditMenu = std::make_unique<UI_MapFilterEditMenu>();
    mTourStopMenu = std::make_unique<UI_TourStopMenu>();
    mWorldMenu = std::make_unique<UI_WorldMenu>();
    mTeamSelectMenu = std::make_unique<UI_TeamSelectMenu>();
    mTournamentScoreboardMenu = std::make_unique<UI_TournamentScoreboardMenu>();
    mBonusWheelMenu = std::make_unique<UI_BonusWheelMenu>();

    // Multiplayer menu

    mCurrentMenu = mMainMenu.get();
    szCurrentMapName = mGameSettingsMenu->miMapField->GetMapName();

    return true;
}

static const char* errorText(DisplayError error)
{
    switch (error) {
        case DISPLAY_ERROR_READ_TOUR_FILE: return "This tour can't be read";
        case DISPLAY_ERROR_READ_WORLD_FILE: return "This world can't be read";
        case DISPLAY_ERROR_MAP_FILTER: return "No map fits all these filters";
        default: return "";
    }
}

void MenuState::page(UI_Page& page) const
{
    page.title = mCurrentMenu->Title();
    page.back = mCurrentMenu->HasBack() && mCurrentMenu != mTournamentScoreboardMenu.get() && mCurrentMenu != mBonusWheelMenu.get();
    mCurrentMenu->Cells(page.cells);
    if (const char* hint = mCurrentMenu->Hint())
        page.hint = hint;
    if (mCurrentMenu == mGameSettingsMenu.get() && mCurrentMenu->currentFocus() == mGameSettingsMenu->miMapFilterScroll)
        page.back = true;  //the list of filters handles it itself
    page.turns = mCurrentMenu == mMapFilterEditMenu.get();
    if (mCurrentMenu == mWorldMenu.get() && mWorldMenu->miWorld->IsVisible() && !mWorldMenu->InDialog())
        page.walks = page.buttons = mWorldMenu->miWorld->CanWalk();
    else if (mCurrentMenu == mTeamSelectMenu.get())
        page.buttons = page.hint.starts_with("A  Go on");
    if (plat::linked && mCurrentMenu == mMainMenu.get() && !mMainMenu->InDialog())
        page.title = std::string("Linked with ") + plat::otherName;

    if (iDisplayError != DISPLAY_ERROR_NONE) {
        page.notice = errorText(iDisplayError);
        page.alert = true;
    } else if (iNoticeTimer > 0) {
        page.notice = notice;
        page.alert = fNoticeAlert;
    }
}

static std::vector<uint8_t> settingsBefore;  //when the options were opened

//The original writes them only before a match and at the end of the program, but a DS is just switched off
static void KeepOptions()
{
    if (game_values.PackConfig() == settingsBefore)
        return;
    if (plat::linked)
        ui_notice("Changed until you leave the room");
    else if (game_values.WriteConfig())
        ui_notice("Settings saved");
    else
        ui_notice("Not saved: no access to the card", true);
}

void ui_notice(std::string text, bool alert)
{
    MenuState::instance().SetNotice(std::move(text), alert);
}

bool ui_page(UI_Page& page)
{
    const GameState* state = GameStateManager::instance().currentState;
    if (state == &GameplayState::instance())
        return GameplayState::instance().page(page);
    if (state == &MenuState::instance()) {
        MenuState::instance().page(page);
        return true;
    }
    //The title screen
    page.title = plat::PHONE ? "Super Mario War" : "Super Mario War DS";
    page.hint = plat::PHONE ? "Touch to begin" : "Press A to begin";
    for (const char* line : {"A tribute to Nintendo", "and Samuele Poletto", "", "Created by", "Florian Hufsky, Two52,", "Steven Graff, Jared", "and many others"}) {
        UI_Cell cell;
        cell.kind = UI_Cell::Text;
        cell.on = cell.label.empty() && !strcmp(line, "Created by");
        cell.label = line;
        page.cells.push_back(std::move(cell));
    }
    return true;
}

//---------------------------------------------------------------
// RUN THE MENU
//---------------------------------------------------------------

void MenuState::onEnterState()
{
    iUnlockMinigameOptionIndex = 0;

    iTournamentAIStep = 0;
    iTournamentAITimer = 0;

    //Reset the keys each time we switch from menu to game and back
    game_values.playerInput.ResetKeys();

    fNeedMenuMusicReset = false;

    if (game_values.gamemode->winningteam > -1 && game_values.tournamentwinner == -1 &&
            (((game_values.matchtype == MatchType::SingleGame || game_values.matchtype == MatchType::QuickGame || game_values.matchtype == MatchType::MiniGame || game_values.matchtype == MatchType::Tournament || game_values.matchtype == MatchType::NetGame) && game_values.bonuswheel == 2) || (game_values.matchtype == MatchType::Tour && game_values.tourstops[game_values.tourstopcurrent - 1]->iBonusType))) {
        mBonusWheelMenu->miBonusWheel->Reset(false);
        mCurrentMenu = mBonusWheelMenu.get();
    } else if (game_values.matchtype != MatchType::SingleGame && game_values.matchtype != MatchType::QuickGame && game_values.matchtype != MatchType::MiniGame && game_values.matchtype != MatchType::NetGame) {
        mCurrentMenu = mTournamentScoreboardMenu.get();
    } else if (game_values.matchtype == MatchType::QuickGame) {
        //Reset back to main menu after quick game
        mCurrentMenu = mMainMenu.get();
        mCurrentMenu->ResetMenu();
    }

    if (game_values.matchtype == MatchType::World) {
        if (game_values.gamemode->winningteam > -1 && game_values.tournamentwinner == -1) { //Stage is completed
            mWorldMenu->miWorld->SetControllingTeam(game_values.gamemode->winningteam);
            mWorldMenu->miWorld->SetCurrentStageToCompleted(game_values.gamemode->winningteam);

            mWorldMenu->CloseStageStart();

            //Clear out the stored powerups after a game that had a winner
            if (!game_values.worldskipscoreboard) {
                //Only clear out the stored powerup if we were allowed to use it in the game
                if (game_values.gamemode->HasStoredPowerups()) {
                    for (short iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++)
                        game_values.storedpowerups[iPlayer] = -1;
                }
            }
        }
        /*else if (game_values.tournamentwinner > -1) //World is completed
        {
            miBonusWheel->Reset(true);
            mCurrentMenu = mBonusWheelMenu;
        }*/

        UpdateScoreBoard();

        //If we're suposed to skip the scoreboard, then reset back to the world map
        if (game_values.worldskipscoreboard) {
            mCurrentMenu = mWorldMenu.get();
            mCurrentMenu->ResetMenu();

            game_values.worldskipscoreboard = false;
        } else {
            mTournamentScoreboardMenu->miTournamentScoreboard->RefreshWorldScores(game_values.gamemode->winningteam);
        }
    } else if (game_values.matchtype == MatchType::Tour) {
        mTournamentScoreboardMenu->miTournamentScoreboard->RefreshTourScores();

        if (game_values.tourstopcurrent < game_values.tourstops.size())
            mTourStopMenu->miTourStop->Refresh(game_values.tourstopcurrent);
    } else if (game_values.matchtype == MatchType::Tournament) {
        mTournamentScoreboardMenu->miTournamentScoreboard->StopSwirl();
        if (game_values.gamemode->winningteam > -1) {
            mTournamentScoreboardMenu->miTournamentScoreboard->RefreshTournamentScores(game_values.gamemode->winningteam);

            //Set the next controlling team
            switch (game_values.tournamentcontrolstyle) {
            case TournamentControlStyle::GameWinner: { //Winning Team
                game_values.tournamentcontrolteam = game_values.gamemode->winningteam;
                break;
            }

            case TournamentControlStyle::GameLoser: { //Losing Team
                short iNumInPlace = 0;
                short iInPlace[4];
                short iLowestPlace = 0;
                for (short iScore = 0; iScore < score_cnt; iScore++) {
                    if (score[iScore]->place == iLowestPlace) {
                        iInPlace[iNumInPlace++] = iScore;
                    } else if (score[iScore]->place > iLowestPlace) {
                        iNumInPlace = 1;
                        iInPlace[0] = iScore;
                        iLowestPlace = score[iScore]->place;
                    }
                }

                game_values.tournamentcontrolteam = iInPlace[RANDOM_INT(iNumInPlace)];
                break;
            }

            case TournamentControlStyle::LeadingTeams: { //Tournament Ahead Teams
                short iNumInPlace = 0;
                short iInPlace[4];
                short iMostWins = 0;
                for (short iTeam = 0; iTeam < score_cnt; iTeam++) {
                    if (game_values.tournament_scores[iTeam].wins == iMostWins) {
                        iInPlace[iNumInPlace++] = iTeam;
                    } else if (game_values.tournament_scores[iTeam].wins > iMostWins) {
                        iNumInPlace = 1;
                        iInPlace[0] = iTeam;
                        iMostWins = game_values.tournament_scores[iTeam].wins;
                    }
                }

                game_values.tournamentcontrolteam = iInPlace[RANDOM_INT(iNumInPlace)];
                break;
            }

            case TournamentControlStyle::TrailingTeams: { //Tournament Behind Teams
                short iNumInPlace = 0;
                short iInPlace[4] = {0,0,0,0};
                short iLeastWins = 20; //Most possible wins are 10

                for (short iTeam = 0; iTeam < score_cnt; iTeam++) {
                    if (game_values.tournament_scores[iTeam].wins == iLeastWins) {
                        iInPlace[iNumInPlace++] = iTeam;
                    } else if (game_values.tournament_scores[iTeam].wins < iLeastWins) {
                        iNumInPlace = 1;
                        iInPlace[0] = iTeam;
                        iLeastWins = game_values.tournament_scores[iTeam].wins;
                    }
                }

                game_values.tournamentcontrolteam = iInPlace[RANDOM_INT(iNumInPlace)];
                break;
            }

            case TournamentControlStyle::Random: { //Random
                game_values.tournamentcontrolteam = RANDOM_INT( score_cnt);
                break;
            }

            case TournamentControlStyle::RandomLoser: { //Random Losing Team
                short iNumInPlace = 0;
                short iInPlace[4] = {0, 0, 0, 0};
                short iWinner = 0;

                for (short iTeam = 0; iTeam < score_cnt; iTeam++) {
                    if (score[iTeam]->place == 0) {
                        iWinner = iTeam;
                        break;
                    }
                }

                for (short iTeam = 0; iTeam < score_cnt; iTeam++) {
                    if (iTeam == iWinner)
                        continue;

                    iInPlace[iNumInPlace++] = iTeam;
                }

                game_values.tournamentcontrolteam = iInPlace[RANDOM_INT(iNumInPlace)];
                break;
            }

            case TournamentControlStyle::RoundRobin: { //Round Robin
                game_values.tournamentcontrolteam = game_values.tournamentnextcontrol;

                if (++game_values.tournamentnextcontrol >= score_cnt)
                    game_values.tournamentnextcontrol = 0;

                break;
            }

            default: {
                game_values.tournamentcontrolteam = -1;
                break;
            }
            }
        }
    }

    //Reset game mode back to the current game mode in case we came from boss mode
    game_values.gamemode = gamemodes[currentgamemode];

    //Keep track if we entered the menu loop as part of a tournament, if we exit the tournament
    //we need to reset the menu music back to normal
    if (game_values.matchtype != MatchType::SingleGame && game_values.matchtype != MatchType::QuickGame && game_values.matchtype != MatchType::MiniGame && game_values.matchtype != MatchType::NetGame)
        fNeedMenuMusicReset = true;

    if (game_values.music) {
        if (game_values.tournamentwinner < 0) {
            if (game_values.matchtype == MatchType::SingleGame || game_values.matchtype == MatchType::QuickGame || game_values.matchtype == MatchType::MiniGame || game_values.matchtype == MatchType::NetGame)
                rm->backgroundmusic[2].play(false, false);
            else if (game_values.matchtype == MatchType::World)
                rm->backgroundmusic[5].play(false, false);
            else
                rm->backgroundmusic[3].play(false, false);
        }
    }

    if (game_values.matchtype != MatchType::World && game_values.matchtype != MatchType::QuickGame && game_values.matchtype != MatchType::NetGame) {
        if (mCurrentMenu == mGameSettingsMenu.get() || mCurrentMenu == mTournamentScoreboardMenu.get())
            mGameSettingsMenu->miMapField->LoadCurrentMap();
    }

    // On return from a game, refresh room list
}

void MenuState::update()
{
    //Reset the keys that were down the last frame
    game_values.playerInput.ClearPressedKeys(1);

    game_values.playerInput.fSplitMenu = mCurrentMenu == mTeamSelectMenu.get();
    game_values.playerInput.iMenuTeam = mCurrentMenu == mWorldMenu.get() ? mWorldMenu->miWorld->ControllingTeam() : mCurrentMenu->ControllingTeam();
    game_values.playerInput.Update(1);

    //If AI is controlling the tournament menu, select the options
    if (game_values.matchtype == MatchType::Tournament && iTournamentAITimer > 0 && mCurrentMenu == mGameSettingsMenu.get() && mGameSettingsMenu->IsOnStartBtn()) {
        if (--iTournamentAITimer == 0) {
            iTournamentAIStep++;

            if (iTournamentAIStep == 1) {
                mGameSettingsMenu->miMapField->ChooseRandomMap();

                iTournamentAITimer = 60;
            } else if (iTournamentAIStep == 2) {
                currentgamemode = RANDOM_INT(GAMEMODE_LAST);
                game_values.gamemode = gamemodes[currentgamemode];
                mGameSettingsMenu->GameModeChanged(currentgamemode);
                game_values.gamemode = gamemodes[mGameSettingsMenu->GetCurrentGameModeID()];

                iTournamentAITimer = 60;
            } else if (iTournamentAIStep == 3) {
                SModeOption * options = game_values.gamemode->GetOptions();

                //Choose a goal from the lower values for a quicker game
                short iRandOption = (RANDOM_INT(6)) + 1;
                game_values.gamemode->goal  = options[iRandOption].iValue;

                mGameSettingsMenu->miGoalField[currentgamemode]->setCurrentValue(gamemodes[currentgamemode]->goal);

                mModeOptionsMenu->SetRandomGameModeSettings(game_values.gamemode->gamemode);

                iTournamentAITimer = 60;
            } else if (iTournamentAIStep == 4) {
                iTournamentAIStep = 0;
                StartGame();
            }
        }
    }

    //Watch for the konami code to unlock the minigames match type
    /*
    if (!game_values.minigameunlocked && mCurrentMenu == mMatchSelectionMenu) {
        if (!mCurrentMenu->GetCurrentControl()->IsModifying()) {
            int keymask =
                (game_values.playerInput.outputControls[0].menu_up.fPressed?1:0) |
                (game_values.playerInput.outputControls[0].menu_down.fPressed?2:0) |
                (game_values.playerInput.outputControls[0].menu_left.fPressed?4:0) |
                (game_values.playerInput.outputControls[0].menu_right.fPressed?8:0) |
                (game_values.playerInput.outputControls[0].menu_random.fPressed?16:0);

            if (iUnlockMinigameOptionIndex < 11) {
                static const int konami_code[11] = {1,1,2,2,4,8,4,8,16,16,16};

                if (keymask & konami_code[iUnlockMinigameOptionIndex])
                    iUnlockMinigameOptionIndex++;
                else if (keymask & ~konami_code[iUnlockMinigameOptionIndex]) {
                    iUnlockMinigameOptionIndex = 0;

                    if (keymask & konami_code[iUnlockMinigameOptionIndex])
                        iUnlockMinigameOptionIndex++;
                }

                if (iUnlockMinigameOptionIndex == 11) {
                    ifSoundOnPlay(rm->sfx_transform);
                    game_values.minigameunlocked = true;

                    mMatchSelectionMenu->ActivateMinigameField();
                }
            }
        }
    }
    */


    if (AppState::Menu == game_values.appstate) {
        const UI_Menu* const before = mCurrentMenu;
        MenuCodeEnum code = mCurrentMenu->SendInput(&game_values.playerInput);


        if (MENU_CODE_EXIT_ASK == code) {
            mMainMenu->OpenLeaveDialog(false);
        } else if (MENU_CODE_EXIT_APPLICATION == code) {
            mMainMenu->CloseLeaveDialog();
            Exit();
            return;
        } else if (MENU_CODE_TO_MAIN_MENU == code) {
            iDisplayError = DISPLAY_ERROR_NONE;
            iDisplayErrorTimer = 0;

            if (mCurrentMenu == mOptionsMenu.get() || mCurrentMenu == mPlayerControlsSelectMenu.get())
                KeepOptions();
            mCurrentMenu = mMainMenu.get();
        } else if (MENU_CODE_BACK_TO_MATCH_SELECTION_MENU == code) {
            mCurrentMenu = mMatchSelectionMenu.get();
            iUnlockMinigameOptionIndex = 0;
        } else if (MENU_CODE_TO_MATCH_SELECTION_MENU == code) {
            mMatchSelectionMenu->WorldMapChanged();

            mCurrentMenu = mMatchSelectionMenu.get();
            mCurrentMenu->ResetMenu();
            iUnlockMinigameOptionIndex = 0;
        } else if (MENU_CODE_MATCH_SELECTION_START == code || MENU_CODE_QUICK_GAME_START == code) {

            if (MENU_CODE_QUICK_GAME_START == code)
                game_values.matchtype = MatchType::QuickGame;
            else
                game_values.matchtype = mMatchSelectionMenu->GetSelectedMatchType();

            //A phone: who was here with a controller may be gone
            if (plat::PHONE) {
                int iHumans = std::count(game_values.playercontrol, game_values.playercontrol + 4, 1);
                for (short i = 3; i >= 0 && iHumans > plat::seats(); i--) {
                    if (game_values.playercontrol[i] != 1)
                        continue;
                    game_values.playercontrol[i] = 2;
                    iHumans--;
                    ui_notice("No controller for Player " + std::to_string(i + 1) + ": the computer plays");
                }
            }

            mTeamSelectMenu->ResetTeamSelect();
            mCurrentMenu = mTeamSelectMenu.get();
            mCurrentMenu->ResetMenu();

            if (game_values.matchtype != MatchType::Tournament) {
                game_values.tournamentcontrolteam = -1;
                SetControllingTeamForSettingsMenu(game_values.tournamentcontrolteam, false);
            }
        } else if (MENU_CODE_MATCH_SELECTION_MATCH_CHANGED == code) {
            mMatchSelectionMenu->SelectionChanged();
        } else if (MENU_CODE_WORLD_MAP_CHANGED == code) {
            mMatchSelectionMenu->WorldMapChanged();
        } else if (MENU_CODE_TO_OPTIONS_MENU == code) {
            settingsBefore = game_values.PackConfig();
            mCurrentMenu = mOptionsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_BACK_TO_OPTIONS_MENU == code) {
            mCurrentMenu = mOptionsMenu.get();
        } else if (MENU_CODE_TO_NET_SERVERS_MENU == code) {
            //DS port: the wireless room is outside of the original's menus
            if (plat::linked)
                mMainMenu->OpenLeaveDialog(true);
            else
                plat::requestLink();
        } else if (MENU_CODE_LEAVE_ROOM_YES == code || MENU_CODE_LEAVE_NO == code) {
            mMainMenu->CloseLeaveDialog();
            if (MENU_CODE_LEAVE_ROOM_YES == code)
                plat::requestLink();
        } else if (MENU_CODE_BACK_TO_GRAPHIC_OPTIONS_MENU == code) {
            mCurrentMenu = mGraphicsOptionsMenu.get();
        } else if (MENU_CODE_TO_CONTROLS_MENU == code) {
            settingsBefore = game_values.PackConfig();
            mCurrentMenu = mPlayerControlsSelectMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_BACK_TO_CONTROLS_MENU == code) {
            mCurrentMenu = mPlayerControlsSelectMenu.get();
        } else if (MENU_CODE_TO_PLAYER_1_CONTROLS == code) {
            mPlayerControlsMenu->SetPlayer(0);
            mCurrentMenu = mPlayerControlsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_PLAYER_2_CONTROLS == code) {
            mPlayerControlsMenu->SetPlayer(1);
            mCurrentMenu = mPlayerControlsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_PLAYER_3_CONTROLS == code) {
            mPlayerControlsMenu->SetPlayer(2);
            mCurrentMenu = mPlayerControlsMenu.get();
            mCurrentMenu->ResetMenu();
        }
        else if (MENU_CODE_TOGGLE_FULLSCREEN == code) {
			gfx_changefullscreen(game_values.fullscreen);
            blitdest = screen;
        }
        else if (MENU_CODE_TO_GAME_SETUP_MENU == code) {
            //Moves teams to the first arrays in the list and counts the number of teams
            score_cnt = mTeamSelectMenu->GetTeamCount();
            iDisplayError = DISPLAY_ERROR_NONE;
            iDisplayErrorTimer = 0;
            bool fErrorReadingTourFile = false;

            if (MatchType::MiniGame == game_values.matchtype) {
                const Minigame minigame = mMatchSelectionMenu->GetMinigame();
                switch (minigame) {
                    case Minigame::PipeCoin:
                        pipegamemode->goal = 50;
                        game_values.gamemode = pipegamemode;
                        break;
                    case Minigame::HammerBoss:
                    case Minigame::BombBoss:
                    case Minigame::FireBoss:
                        game_values.gamemodemenusettings.boss.difficulty = 2;
                        game_values.gamemodemenusettings.boss.hitpoints = 5;

                        bossgamemode->goal = 5;
                        game_values.gamemode = bossgamemode;
                        break;
                    case Minigame::Boxes:
                        boxesgamemode->goal = 10;
                        game_values.gamemode = boxesgamemode;
                        break;
                }
                switch (minigame) {
                    case Minigame::HammerBoss:
                        game_values.gamemodemenusettings.boss.bosstype = Boss::Hammer;
                        break;
                    case Minigame::BombBoss:
                        game_values.gamemodemenusettings.boss.bosstype = Boss::Bomb;
                        break;
                    case Minigame::FireBoss:
                        game_values.gamemodemenusettings.boss.bosstype = Boss::Fire;
                        break;
                    default:
                        break;
                }
                StartGame();
            } else if (MatchType::QuickGame == game_values.matchtype) {
                short iRandomMode = RANDOM_INT( GAMEMODE_LAST);
                game_values.gamemode = gamemodes[iRandomMode];

                SModeOption * options = game_values.gamemode->GetOptions();

                //Choose a goal from the lower values for a quicker game
                short iRandOption = (RANDOM_INT(6)) + 1;
                game_values.gamemode->goal  = options[iRandOption].iValue;

                game_values.tournamentwinner = -1;

                StartGame();
            } else {

                //Load the tour here if one was selected
                if (game_values.matchtype == MatchType::Tour) {
                    if (!ReadTourFile()) {
                        iDisplayError = DISPLAY_ERROR_READ_TOUR_FILE;
                        iDisplayErrorTimer = 120;
                        fErrorReadingTourFile = true;
                    } else {
                        mTournamentScoreboardMenu->miTournamentScoreboard->CreateScoreboard(score_cnt, game_values.tourstops.size(), &rm->spr_tour_markers);
                    }
                } else if (game_values.matchtype == MatchType::Tournament) {
                    //Set who is controlling the tournament menu
                    if (game_values.tournamentcontrolstyle == TournamentControlStyle::Random || game_values.tournamentcontrolstyle == TournamentControlStyle::RandomLoser) //Random
                        game_values.tournamentcontrolteam = RANDOM_INT( score_cnt);
                    else if (game_values.tournamentcontrolstyle == TournamentControlStyle::RoundRobin) //Round robin
                        game_values.tournamentcontrolteam = 0;
                    else //The first game of the tournament is controlled by all players
                        game_values.tournamentcontrolteam = -1;

                    game_values.tournamentnextcontrol = 1;  //if round robin is selected, choose the next team next

                    mTournamentScoreboardMenu->miTournamentScoreboard->CreateScoreboard(score_cnt, game_values.tournamentgames, &rm->menu_mode_large);
                } else if (game_values.matchtype == MatchType::World) {
                    g_worldmap = WorldMap(worldlist->at(game_values.worldindex).string(), TILESIZE);
                    if (g_worldmap.loadedOk) {

                        mTournamentScoreboardMenu->miTournamentScoreboard->CreateScoreboard(score_cnt, 0, &rm->spr_tour_markers);

                        g_worldmap.SetInitialPowerups();

                        //If a player had a stored powerup from another game, add it to their inventory
                        for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
                            if (game_values.storedpowerups[iPlayer] != -1) {
                                short iTeamId = LookupTeamID(iPlayer);
                                if (game_values.worldpowerupcount[iTeamId] < 32)
                                    game_values.worldpowerups[iTeamId][game_values.worldpowerupcount[iTeamId]++] = game_values.storedpowerups[iPlayer];

                                game_values.storedpowerups[iPlayer] = -1;
                            }
                        }

                        mWorldMenu->miWorld->Init();
                        mWorldMenu->miWorld->SetControllingTeam(RANDOM_INT( score_cnt));
                    }
                    else {
                        iDisplayError = DISPLAY_ERROR_READ_WORLD_FILE;
                        iDisplayErrorTimer = 120;
                        fErrorReadingTourFile = true;
                    }
                }

                if (!fErrorReadingTourFile) {
                    mTournamentScoreboardMenu->ClearEyeCandy();

                    //Initialize tournament values
                    game_values.tournamentwinner = -1;

                    //Setup wins counters for tournament/tour
                    for (int k = 0; k < 4; k++) {
                        game_values.tournament_scores[k].wins = 0;
                        game_values.tournament_scores[k].total = 0;
                    }

                    if (MatchType::SingleGame == game_values.matchtype || MatchType::Tournament == game_values.matchtype || MatchType::NetGame == game_values.matchtype) {
                        maplist->findexact(szCurrentMapName, false);
                        mGameSettingsMenu->miMapField->LoadCurrentMap();

                        game_values.gamemode = gamemodes[mGameSettingsMenu->GetCurrentGameModeID()];

                        for (short iMode = 0; iMode < GAMEMODE_LAST; iMode++) {
                            gamemodes[iMode]->goal = mGameSettingsMenu->miGoalField[iMode]->currentValue();
                        }

                        if (mGameSettingsMenu->GetCurrentGameModeID() == game_mode_owned)
                            mGameSettingsMenu->HideGMSettingsBtn();

                        mCurrentMenu = mGameSettingsMenu.get();
                        mCurrentMenu->ResetMenu();

                        //If it is a tournament, then set the controlling team
                        if (MatchType::Tournament == game_values.matchtype)
                            SetControllingTeamForSettingsMenu(game_values.tournamentcontrolteam, true);
                        } else if (MatchType::Tour == game_values.matchtype) {
                            mCurrentMenu = mTourStopMenu.get();
                            mCurrentMenu->ResetMenu();
                        } else if (MatchType::World == game_values.matchtype) {
                            game_values.screenfadespeed = 8;
                            game_values.screenfade = 8;
                            game_values.appstate = AppState::StartWorld;

                            //Play enter world sound
                            rm->sfx_enterstage.play();
                        }

                    //Setup items on next menu
                    for (short iGameMode = 0; iGameMode < GAMEMODE_LAST; iGameMode++) {
                        mGameSettingsMenu->miGoalField[iGameMode]->hideItem(-1, game_values.matchtype == MatchType::Tournament);
                    }

                    if (game_values.matchtype == MatchType::World)
                        mGameSettingsMenu->SetHeaderText("World Game Menu");
                    else if (game_values.matchtype == MatchType::Tour)
                        mGameSettingsMenu->SetHeaderText("Tour Game Menu");
                    else if (game_values.matchtype == MatchType::Tournament)
                        mGameSettingsMenu->SetHeaderText("Tournament Game Menu");
                    else
                        mGameSettingsMenu->SetHeaderText("Single Game Menu");

                }
            }
        } else if (MENU_CODE_BACK_TO_GAME_SETUP_MENU == code) {
            bool fNeedTeamAnnouncement = false;
            if (game_values.matchtype == MatchType::World) {
                if (game_values.tournamentwinner == -2 || (game_values.tournamentwinner >= 0 && game_values.bonuswheel == 0)) {
                    ResetTournamentBackToMainMenu();
                } else if (game_values.tournamentwinner >= 0) {
                    mBonusWheelMenu->miBonusWheel->Reset(true);
                    mCurrentMenu = mBonusWheelMenu.get();
                } else {
                    mCurrentMenu = mWorldMenu.get();
                    mWorldMenu->miWorldStop->Refresh(game_values.tourstopcurrent);

                    fNeedTeamAnnouncement = true;
                }
            } else {
                if (game_values.tournamentwinner == -2) { //Tied Tour Result
                    ResetTournamentBackToMainMenu();
                } else if (game_values.tournamentwinner >= 0) { //Tournament/Tour Won and Bonus Wheel will be spun
                    if (game_values.bonuswheel == 0 || (game_values.matchtype == MatchType::Tour && !game_values.tourstops[game_values.tourstopcurrent - 1]->iBonusType)) {
                        ResetTournamentBackToMainMenu();
                    } else {
                        mBonusWheelMenu->miBonusWheel->Reset(true);
                        mCurrentMenu = mBonusWheelMenu.get();
                    }
                } else { //Next Tour/Tourament Game
                    if (game_values.matchtype == MatchType::Tour) {
                        mCurrentMenu = mTourStopMenu.get();
                    } else {
                        mCurrentMenu = mGameSettingsMenu.get();
                    }
                }
            }

            mCurrentMenu->ResetMenu();

            //Set the controlling team for tournament mode
            if (MatchType::Tournament == game_values.matchtype && game_values.tournamentwinner == -1)
                SetControllingTeamForSettingsMenu(game_values.tournamentcontrolteam, true);

            if (fNeedTeamAnnouncement)
                mWorldMenu->miWorld->DisplayTeamControlAnnouncement();
        } else if (MENU_CODE_BACK_TO_GAME_SETUP_MENU_FROM_MODE_SETTINGS == code) {
            mCurrentMenu = mGameSettingsMenu.get();
        } else if (MENU_CODE_MODE_CHANGED == code) {
            game_values.gamemode = gamemodes[mGameSettingsMenu->GetCurrentGameModeID()];
            mGameSettingsMenu->RefreshGameModeButtons();
        } else if (MENU_CODE_BACK_TEAM_SELECT_MENU == code) {
            if (game_values.matchtype == MatchType::World) {
                mWorldMenu->OpenExitDialog();
            } else if (game_values.matchtype == MatchType::Tour) {
                mTourStopMenu->OpenExitDialog();
            } else if (game_values.matchtype == MatchType::Tournament) {
                mGameSettingsMenu->OpenExitDialog();

                if (iTournamentAITimer > 0)
                    SetControllingTeamForSettingsMenu(-1, false);
            } else {
                mCurrentMenu = mTeamSelectMenu.get();
                mCurrentMenu->ResetMenu();
            }
        } else if (MENU_CODE_SOUND_VOLUME_CHANGED == code) {
            game_values.sound = game_values.soundvolume > 0;
            sfx_setsoundvolume(game_values.soundvolume);
            ifSoundOnPlay(rm->sfx_coin);
        } else if (MENU_CODE_MUSIC_VOLUME_CHANGED == code) {
            sfx_setmusicvolume(game_values.musicvolume);

            if (game_values.musicvolume == 0)
                rm->backgroundmusic[2].stop();
            else if (game_values.musicvolume > 0 && !game_values.music)
                rm->backgroundmusic[2].play(false, false);

            game_values.music = game_values.musicvolume > 0;
        } else if (MENU_CODE_START_GAME == code) {
            StartGame();
        } else if (MENU_CODE_EXIT_TOURNAMENT_YES == code || MENU_CODE_EXIT_TOURNAMENT_NO == code) {
            mGameSettingsMenu->CloseExitDialog();

            if (MENU_CODE_EXIT_TOURNAMENT_YES == code)
                ResetTournamentBackToMainMenu();
            else
                SetControllingTeamForSettingsMenu(game_values.tournamentcontrolteam, false);
        } else if (MENU_CODE_EXIT_TOUR_YES == code || MENU_CODE_EXIT_TOUR_NO == code) {
            mTourStopMenu->CloseExitDialog();

            if (MENU_CODE_EXIT_TOUR_YES == code)
                ResetTournamentBackToMainMenu();
        } else if (MENU_CODE_EXIT_WORLD_YES == code || MENU_CODE_EXIT_WORLD_NO == code) {
            mWorldMenu->CloseExitDialog();

            if (MENU_CODE_EXIT_WORLD_YES == code) {
                //Clear out any stored items a player might have
                for (short iPlayer = 0; iPlayer < 4; iPlayer++)
                    game_values.storedpowerups[iPlayer] = -1;

                ResetTournamentBackToMainMenu();
                mWorldMenu->miWorldStop->setVisible(false);
                mWorldMenu->miWorld->setVisible(true);
            }
        } else if (MENU_CODE_BONUS_DONE == code) {
            if (mBonusWheelMenu->miBonusWheel->GetPowerupSelectionDone()) {
                if (game_values.matchtype == MatchType::World) {
                    if (game_values.tournamentwinner == -1)
                        mCurrentMenu = mTournamentScoreboardMenu.get();
                    else
                        ResetTournamentBackToMainMenu();
                } else {
                    if ((game_values.matchtype == MatchType::Tour || game_values.matchtype == MatchType::Tournament) && game_values.tournamentwinner == -1 &&
                            ((game_values.matchtype != MatchType::Tour && game_values.bonuswheel == 2) || (game_values.matchtype == MatchType::Tour && game_values.tourstops[game_values.tourstopcurrent - 1]->iBonusType))) {
                        mCurrentMenu = mTournamentScoreboardMenu.get();
                    } else if (game_values.matchtype == MatchType::SingleGame) {
                        mCurrentMenu = mGameSettingsMenu.get();
                        mCurrentMenu->ResetMenu();
                        mGameSettingsMenu->miMapField->LoadCurrentMap();
                    } else {
                        ResetTournamentBackToMainMenu();
                    }
                }
            }
        } else if (MENU_CODE_TO_POWERUP_SELECTION_MENU == code) {
            mCurrentMenu = mPowerupDropRatesMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_POWERUP_SETTINGS_MENU == code) {
            mCurrentMenu = mPowerupSettingsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_GRAPHICS_OPTIONS_MENU == code) {
            mCurrentMenu = mGraphicsOptionsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_EYECANDY_OPTIONS_MENU == code) {
            mCurrentMenu = mEyeCandyOptionsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_SOUND_OPTIONS_MENU == code) {
            mCurrentMenu = mSoundOptionsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_GAMEPLAY_OPTIONS_MENU == code) {
            mCurrentMenu = mGameplayOptionsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_TEAM_OPTIONS_MENU == code) {
            mCurrentMenu = mTeamOptionsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_PROJECTILES_OPTIONS_MENU == code) {
            mCurrentMenu = mProjectileOptionsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_PROJECTILES_LIMITS_MENU == code) {
            mCurrentMenu = mProjectileLimitsMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_MODE_SETTINGS_MENU == code) {
            for (short iGameMode = 0; iGameMode < GAMEMODE_LAST; iGameMode++) {
                if (mGameSettingsMenu->miGoalField[iGameMode]->IsVisible()) {
                    mCurrentMenu = mModeOptionsMenu->GetOptionsMenu(iGameMode);
                    mCurrentMenu->ResetMenu();
                    break;
                }
            }
        } else if (MENU_CODE_MENU_GRAPHICS_PACK_CHANGED == code) {
            packsChanged = true;
            rm->loadMenuGraphics();

            blitdest = rm->menu_backdrop.getSurface();
            rm->menu_shade.setalpha(App::menuTransparency);
            rm->menu_shade.draw(0, 0);
            blitdest = screen;
        } else if (MENU_CODE_WORLD_GRAPHICS_PACK_CHANGED == code) {
            packsChanged = true;
            rm->loadWorldGraphics();
        } else if (MENU_CODE_GAME_GRAPHICS_PACK_CHANGED == code) {
            packsChanged = true;
            gfx_loadpalette(convertPath("gfx/packs/palette.png", gamegraphicspacklist->currentPath()));
            rm->loadGameGraphics();
        } else if (MENU_CODE_SOUND_PACK_CHANGED == code) {
            rm->LoadGameSounds();

            if (!game_values.soundcapable) {
                game_values.sound = false;
                game_values.music = false;
                game_values.soundvolume = 0;
                game_values.musicvolume = 0;
            }
        } else if (MENU_CODE_WORLD_STAGE_START == code) {
            mWorldMenu->OpenStageStart();
        } else if (MENU_CODE_WORLD_STAGE_NO_START == code) {
            mWorldMenu->CloseStageStart();
        } else if (MENU_CODE_WORLD_MUSIC_CHANGED == code) {
            worldmusiclist->setCurrent(mSoundOptionsMenu->GetCurrentWorldMusicID());
        } else if (MENU_CODE_TOUR_STOP_CONTINUE == code || MENU_CODE_TOUR_STOP_CONTINUE_FORCED == code) {
            //If this tour stop is forced, we need to load the map first
            if (MENU_CODE_TOUR_STOP_CONTINUE_FORCED == code)
                mWorldMenu->miWorldStop->Refresh(game_values.tourstopcurrent);

            mWorldMenu->miWorld->ClearCloud();

            //Tour bonus house
            if (game_values.matchtype == MatchType::World && game_values.tourstops[game_values.tourstopcurrent]->iStageType == 1) {
                bonushousemode->goal = 0;
                game_values.gamemode = bonushousemode;
            } else {
                short iGameMode = game_values.tourstops[game_values.tourstopcurrent]->iMode;

                if (iGameMode == game_mode_pipe_minigame)
                    game_values.gamemode = pipegamemode;
                else if (iGameMode == game_mode_boss_minigame)
                    game_values.gamemode = bossgamemode;
                else if (iGameMode == game_mode_boxes_minigame)
                    game_values.gamemode = boxesgamemode;
                else
                    game_values.gamemode = gamemodes[iGameMode];

                game_values.gamemode->goal = game_values.tourstops[game_values.tourstopcurrent]->iGoal;
            }

            StartGame();
        } else if (MENU_CODE_RESET_STORED_POWERUPS == code) {
            bool fAny = false;
            for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
                fAny |= game_values.storedpowerups[iPlayer] >= 0;
                game_values.storedpowerups[iPlayer] = -1;
            }
            ui_notice(fAny ? "Stored items cleared" : "No items were stored");
        } else if (MENU_CODE_MAP_CHANGED == code) {
            if (game_values.matchtype != MatchType::Tour)
                szCurrentMapName = mGameSettingsMenu->miMapField->GetMapName();
        } else if (MENU_CODE_MAP_FILTER_EXIT == code) {
            maplist->ApplyFilters(game_values.pfFilters);

            //If the filtered map list has at least 1 map in it, then allow exiting the filter menu
            if (maplist->MapInFilteredSet()) {
                mGameSettingsMenu->miMapField->LoadCurrentMap();
                szCurrentMapName = mGameSettingsMenu->miMapField->GetMapName();

                mGameSettingsMenu->CloseMapFilters();
                ui_notice(game_values.fFiltersOn ? std::to_string(maplist->filteredCount()) + " maps to choose from" : "All maps to choose from");

                iDisplayError = DISPLAY_ERROR_NONE;
            } else { //otherwise display a message
                iDisplayError = DISPLAY_ERROR_MAP_FILTER;
                iDisplayErrorTimer = 120;
            }
        } else if (MENU_CODE_TO_MAP_FILTERS == code) {
            mGameSettingsMenu->OpenMapFilters();
        } else if (MENU_CODE_TO_MAP_FILTER_EDIT == code) {
            mMapFilterEditMenu->miMapBrowser->Reset(0);

            mCurrentMenu = mMapFilterEditMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_MAP_BROWSER_EXIT == code) {
            mGameSettingsMenu->miMapField->LoadCurrentMap();
            szCurrentMapName = mGameSettingsMenu->miMapField->GetMapName();

            mCurrentMenu = mGameSettingsMenu.get();
            //mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_TO_MAP_BROWSER_THUMBNAILS == code) {
            mMapFilterEditMenu->miMapBrowser->Reset(1);

            mCurrentMenu = mMapFilterEditMenu.get();
            mCurrentMenu->ResetMenu();
        } else if (MENU_CODE_HEALTH_MODE_START_LIFE_CHANGED == code) {
            mModeOptionsMenu->HealthModeStartLifeChanged();
        } else if (MENU_CODE_HEALTH_MODE_MAX_LIFE_CHANGED == code) {
            mModeOptionsMenu->HealthModeMaxLifeChanged();
        }
        //On another page the notice of the last one has been read, and hides its hint
        if (mCurrentMenu != before && iNoticeTimer < 100)
            iNoticeTimer = 0;
        /*if (code != MENU_CODE_NONE)*/
    }

    //--------------- draw everything ----------------------

    //Don't draw backdrop for world
    if (mCurrentMenu != mWorldMenu.get()) {
        if (!mCurrentMenu->FillsTop())
            rm->menu_backdrop.draw(0, 0);
    } else
        SDL_FillRect(screen, NULL, SDL_MapRGB(screen->format, 0, 0, 0));

    if (iNoticeTimer > 0)
        --iNoticeTimer;

    mCurrentMenu->Update();
    mCurrentMenu->Draw();
    if (plat::linked && mCurrentMenu == mMainMenu.get())
        DrawRoom();

    if (iDisplayError > DISPLAY_ERROR_NONE) {
        plat::drawFill({0, 200, 640, 80}, 0x901010, 255);
        rm->menu_font_small.drawCentered(320, 222, errorText(iDisplayError));

        if (--iDisplayErrorTimer == 0)
            iDisplayError = DISPLAY_ERROR_NONE;
    }

    if (game_values.screenfadespeed != 0) {
        game_values.screenfade += game_values.screenfadespeed;

        if (game_values.screenfade <= 0) {
            game_values.screenfadespeed = 0;
            game_values.screenfade = 0;
        } else if (game_values.screenfade >= 255) {
            game_values.screenfadespeed = 0;
            game_values.screenfade = 255;
        }
    }

    if (game_values.screenfade > 0) {
        rm->menu_shade.setalpha((Uint8)game_values.screenfade);
        rm->menu_shade.draw(0, 0);
    }

    if (game_values.screenfade == 255) {
        if (AppState::StartGame == game_values.appstate) {
            if (game_values.matchtype == MatchType::QuickGame)
                mModeOptionsMenu->SetRandomGameModeSettings(game_values.gamemode->gamemode);
            else if (game_values.matchtype == MatchType::NetGame)
                // TODO: set from network
                mModeOptionsMenu->SetRandomGameModeSettings(game_values.gamemode->gamemode);
            else
                SetGameModeSettingsFromMenu();

            if (game_values.matchtype == MatchType::World && game_values.tourstops[game_values.tourstopcurrent]->iStageType == 1) {
                g_map->loadMap(convertPath("maps/special/two52_special_bonushouse.map"), read_type_full);
                LoadCurrentMapBackground();

                if (game_values.music) {
                    rm->backgroundmusic[0] = sfxMusic(worldmusiclist->currentMusic(WorldMusicCategory::Bonus, ""));
                    rm->backgroundmusic[0].play(false, false);
                }
            } else {
                std::string sShortMapName = "";

                bool fMiniGameMapFound = false;

                if (game_values.matchtype == MatchType::World) {
                    if (game_values.gamemode->gamemode == game_mode_pipe_minigame ||
                            game_values.gamemode->gamemode == game_mode_boss_minigame ||
                            game_values.gamemode->gamemode == game_mode_boxes_minigame) {
                        fMiniGameMapFound = maplist->findexact(game_values.tourstops[game_values.tourstopcurrent]->pszMapFile.c_str(), true);

                        if (fMiniGameMapFound) {
                            g_map->loadMap(maplist->currentFilename(), read_type_full);
                            sShortMapName = maplist->currentShortmapname();
                        }
                    }
                }

                if (game_values.gamemode->gamemode == game_mode_pipe_minigame) {
                    if (!fMiniGameMapFound) {
                        g_map->loadMap(convertPath("maps/special/two52_special_pipe_minigame.map"), read_type_full);
                        sShortMapName = "minigamepipe";
                    }
                } else if (game_values.gamemode->gamemode == game_mode_boss_minigame) {
                    if (!fMiniGameMapFound) {
                        Boss bossType = game_values.gamemodesettings.boss.bosstype;
                        bossgamemode->SetBossType(bossType);
                        switch (bossType) {
                            case Boss::Hammer:
                                g_map->loadMap(convertPath("maps/special/two52_special_hammerboss_minigame.map"), read_type_full);
                                break;
                            case Boss::Bomb:
                                g_map->loadMap(convertPath("maps/special/two52_special_bombboss_minigame.map"), read_type_full);
                                break;
                            case Boss::Fire:
                                g_map->loadMap(convertPath("maps/special/two52_special_fireboss_minigame.map"), read_type_full);
                                break;
                        }
                        sShortMapName = "minigameboss";
                    }
                } else if (game_values.gamemode->gamemode == game_mode_boxes_minigame) {
                    if (!fMiniGameMapFound) {
                        g_map->loadMap(convertPath("maps/special/two52_special_boxes_minigame.map"), read_type_full);
                        sShortMapName = "minigameboxes";
                    }
                } else if (game_values.matchtype == MatchType::QuickGame) {
                    //Load a random map for the quick game
                    std::string szMapName = maplist->randomFilename();
                    g_map->loadMap(szMapName, read_type_full);
                    sShortMapName = stripPathAndExtension(szMapName);
                } else if (!directMapFile.empty()) {
                    g_map->loadMap(directMapFile, read_type_full);
                    sShortMapName = stripPathAndExtension(directMapFile);
                    directMapFile.clear();
                } else {
                    g_map->loadMap(maplist->currentFilename(), read_type_full);
                    sShortMapName = maplist->currentShortmapname();
                }

                LoadCurrentMapBackground();

                //Allows all players to start the game
                game_values.singleplayermode = -1;

                if (game_values.music) {
                    musiclist->setRandomMusic(static_cast<MusicCategory>(g_map->musicCategoryID), sShortMapName.c_str(), g_map->szBackgroundFile);
                    rm->backgroundmusic[0] = sfxMusic(musiclist->currentMusic());
                    rm->backgroundmusic[0].play(game_values.playnextmusic, false);
                }
            }

            game_values.appstate = AppState::Game;

            g_map->predrawbackground(rm->spr_background, rm->spr_backmap[0]);
            g_map->predrawforeground(rm->spr_frontmap[0]);

            g_map->predrawbackground(rm->spr_background, rm->spr_backmap[1]);
            g_map->predrawforeground(rm->spr_frontmap[1]);

            g_map->SetupAnimatedTiles();
            LoadMapObjects(false);

            GameStateManager::instance().changeStateTo(&GameplayState::instance());
            return;
        } else if (AppState::StartWorld == game_values.appstate) { //Fade to world match type
            game_values.screenfadespeed = -8;

            mCurrentMenu = mWorldMenu.get();
            mCurrentMenu->ResetMenu();

            rm->backgroundmusic[2].stop();
            rm->backgroundmusic[5] = sfxMusic(worldmusiclist->currentMusic(g_worldmap.GetMusicCategory(), g_worldmap.GetWorldName()));
            rm->backgroundmusic[5].play(false, false);
            fNeedMenuMusicReset = true;

            mWorldMenu->miWorld->DisplayTeamControlAnnouncement();

            game_values.appstate = AppState::Menu;
        }
    }


// TODO: FIX
/*#if	!_DEBUG
    if (game_values.showfps)
#endif
        rm->menu_font_large.drawf(0, App::screenHeight - rm->menu_font_large.getHeight(), "Actual:%.1f/%.1f, Flip:%.1f, Potential:%.1f", realfps, 1000.0f / (float)WAITTIME, flipfps, 1000.0f / (float)ticks);
*/
}

bool MenuState::ReadTourFile()
{
    ResetTourStops();

    plat::TextFile fp(tourlist->at(game_values.tourindex).string());
    const char* const ignorable_leads = " #\n\r\t";

    char buffer[256];
    bool fReadVersion = false;
    Version version;
    while (fp.gets(buffer, 256) && game_values.tourstops.size() < 10) {
        if (strchr(ignorable_leads, buffer[0]))
            continue;

        if (!fReadVersion) {
            fReadVersion = true;

            char * psz = strtok(buffer, ".\n");
            if (psz)
                version.major = atoi(psz);

            psz = strtok(NULL, ".\n");
            if (psz)
                version.minor = atoi(psz);

            psz = strtok(NULL, ".\n");
            if (psz)
                version.patch = atoi(psz);

            psz = strtok(NULL, ".\n");
            if (psz)
                version.build = atoi(psz);

            continue;
        }

        TourStop* ts = new TourStop();
        *ts = ParseTourStopLine(buffer, version, false);
        game_values.tourstops.push_back(ts);
    }

    if (game_values.tourstops.size() != 0) {
        mTourStopMenu->miTourStop->Refresh(game_values.tourstopcurrent);

        //For old tours, turn on the bonus wheel at the end
        if (version.major == 1 && version.minor == 7 && version.patch == 0 && version.build <= 1)
            game_values.tourstops[game_values.tourstops.size() - 1]->iBonusType = 1;
    }

    return game_values.tourstops.size() != 0;
}

void MenuState::StartDirect(const std::string& mapfile)
{
    game_values.matchtype = MatchType::SingleGame;
    game_values.tournamentwinner = -1;
    game_values.tournamentcontrolteam = -1;
    mTeamSelectMenu->ResetTeamSelect();
    score_cnt = mTeamSelectMenu->GetTeamCount();
    directMapFile = mapfile;
    StartGame();
}

void MenuState::StartGame()
{

    game_values.appstate = AppState::StartGame;
    //backgroundonly = false;
    //fastmap = false;

    game_values.WriteConfig();

    //Load skins for players
    for (int k = 0; k < 4; k++) {
        if (game_values.playercontrol[k] > 0) {
            if (game_values.randomskin[k]) {
                game_values.skinids[k] = RANDOM_INT( skinlist->count());
                rm->spr_player[k] = rm->LoadFullSkin(game_values.skinids[k], game_values.colorids[k]);
            }
            else {
                rm->spr_player[k] = rm->LoadFullSkin(game_values.skinids[k], game_values.colorids[k]);
            }
        }
    }

    //Load announcer sounds if changed
    if (game_values.loadedannouncer != announcerlist->currentIndex()) {
        game_values.loadedannouncer = announcerlist->currentIndex();

        //Delete the old sounds
        for (int k = 0; k < PANNOUNCER_SOUND_LAST; k++)
            rm->sfx_announcer[k] = {};

        plat::TextFile announcerfile(announcerlist->currentPath().string());

        char szBuffer[256];

        int announcerIndex = 0;

        while (announcerfile.gets(szBuffer, 256) && announcerIndex < PANNOUNCER_SOUND_LAST) {
            //Ignore comment lines
            if (szBuffer[0] == '#' || szBuffer[0] == ' ' || szBuffer[0] == '\t' || szBuffer[0] == '\n' || szBuffer[0] == '\r')
                continue;

            //Clean off carriage returns
            for (int k = 0; k < (int)strlen(szBuffer); k++) {
                if (szBuffer[k] == '\r' || szBuffer[k] == '\n') {
                    szBuffer[k] = '\0';
                    break;
                }
            }

            //If it is not "[none]", then add this announcer sound
            if (strcmp(szBuffer, "[none]"))
                rm->sfx_announcer[announcerIndex] = sfxSound(convertPath(szBuffer));

            announcerIndex++;
        }

    }

    //Load soundtrack music if changed
    if (game_values.loadedmusic != musiclist->currentIndex()) {
        game_values.loadedmusic = (short)musiclist->currentIndex();
        rm->backgroundmusic[1] = sfxMusic(musiclist->music(0)); //Stage Clear
        rm->backgroundmusic[3] = sfxMusic(musiclist->music(2)); //Tournament Menu
        rm->backgroundmusic[4] = sfxMusic(musiclist->music(3)); //Tournament Over
    }

    rm->backgroundmusic[2].stop();
    rm->sfx_announcer[11].play();

    game_values.screenfade = 8;
    game_values.screenfadespeed = 8;
}

void MenuState::SetControllingTeamForSettingsMenu(short iControlTeam, bool fDisplayMessage)
{
    mGameSettingsMenu->SetControllingTeam(iControlTeam);

    mModeOptionsMenu->SetControllingTeam(iControlTeam);

    mGameSettingsMenu->miMapFilterScroll->SetControllingTeam(iControlTeam);
    mMapFilterEditMenu->miMapBrowser->SetControllingTeam(iControlTeam);

    if (fDisplayMessage)
        DisplayControllingTeamMessage(iControlTeam);

    //Scan controlling team members and if they are only bots, then let the cpu control the selection
    iTournamentAITimer = 0;
    iTournamentAIStep = 0;
    mGameSettingsMenu->SetAllowExit(false);

    if (iControlTeam >= 0) {
        bool fNeedAI = true;
        for (short iPlayer = 0; iPlayer < game_values.teamcounts[iControlTeam]; iPlayer++) {
            if (game_values.playercontrol[game_values.teamids[iControlTeam][iPlayer]] == 1) {
                fNeedAI = false;
                break;
            }
        }

        if (fNeedAI) {
            iTournamentAITimer = 60;
            mGameSettingsMenu->SetAllowExit(true);
        }
    }
}

//The upper screen of the main menu while two consoles are linked
void MenuState::DrawRoom()
{
    plat::drawFill({60, 240, 520, 190}, 0x181818, 170);
    rm->menu_font_large.drawCentered(320, 255, "Wireless Room");
    short iY = 320;
    for (int iConsole = 0; iConsole < 2; iConsole++) {
        std::string who, numbers;
        for (short iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++) {
            if (game_values.playercontrol[iPlayer] != 1 || ui_here(iPlayer) != (iConsole == 0))
                continue;
            numbers += (numbers.empty() ? "Player " : " and ") + std::to_string(iPlayer + 1);
        }
        rm->menu_font_small.drawCentered(320, iY, (iConsole ? std::string(plat::otherName) : "You") + ": " + (numbers.empty() ? "watching" : numbers));
        iY += 45;
    }
}

void MenuState::DisplayControllingTeamMessage(short iControlTeam)
{
    //Display the team that is in control of selecting the next game
    char szMessage[128];
    const std::string who = iControlTeam < 0 ? "" : ui_who(game_values.teamids[iControlTeam][0]);
    if (iControlTeam < 0)
        sprintf(szMessage, "All Teams Are In Control");
    else if (game_values.teamcounts[iControlTeam] <= 1)
        sprintf(szMessage, "%s %s In Control", who.c_str(), who == "You" ? "Are" : "Is");
    else
        sprintf(szMessage, "Team %d Is In Control", iControlTeam + 1);

    mCurrentMenu->AddEyeCandy<EC_Announcement>(&rm->menu_font_small, &rm->spr_announcementicons, szMessage, iControlTeam < 0 ? 4 : game_values.colorids[game_values.teamids[iControlTeam][0]], 120, 100);
}

void MenuState::Exit()
{
#ifdef __EMSCRIPTEN__
    return;
#endif
    game_values.appstate = AppState::Quit;
    game_values.WriteConfig();
}

void MenuState::ResetTournamentBackToMainMenu()
{
    mCurrentMenu = mMainMenu.get();
    mCurrentMenu->ResetMenu();

    if (game_values.matchtype != MatchType::SingleGame && game_values.matchtype != MatchType::QuickGame && game_values.matchtype != MatchType::MiniGame && game_values.matchtype != MatchType::NetGame) {
        if (fNeedMenuMusicReset) {
            rm->backgroundmusic[3].stop();
            rm->backgroundmusic[2].play(false, false);
            fNeedMenuMusicReset = false;
        }
    }
}
