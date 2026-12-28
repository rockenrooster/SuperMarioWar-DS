/* This file is part of SMW.

    SMW is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    SMW is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with SMW.  If not, see <http://www.gnu.org/licenses/>. */


#include "FileList.h"
#include "GameMode.h"
#include "GameValues.h"
#include "map.h"
#include "MapList.h"
#include "net.h"
#include "plat/Files.hpp"
#include "plat/Pads.hpp"
#include "plat/Sound.hpp"
#include "path.h"
#include "player.h"
#include "ResourceManager.h"
#include "sfx.h"
#include "TilesetManager.h"
#include "gamemodes/BonusHouse.h"
#include "gamemodes/CaptureTheFlag.h"
#include "gamemodes/CardCollection.h"
#include "gamemodes/Chase.h"
#include "gamemodes/Chicken.h"
#include "gamemodes/Classic.h"
#include "gamemodes/Coins.h"
#include "gamemodes/Domination.h"
#include "gamemodes/Eggs.h"
#include "gamemodes/Frag.h"
#include "gamemodes/Frenzy.h"
#include "gamemodes/Greed.h"
#include "gamemodes/Health.h"
#include "gamemodes/Jail.h"
#include "gamemodes/KingOfTheHill.h"
#include "gamemodes/MiniBoss.h"
#include "gamemodes/MiniBoxes.h"
#include "gamemodes/MiniPipe.h"
#include "gamemodes/Owned.h"
#include "gamemodes/Race.h"
#include "gamemodes/ShyGuyTag.h"
#include "gamemodes/Star.h"
#include "gamemodes/Stomp.h"
#include "gamemodes/Survival.h"
#include "gamemodes/Tag.h"
#include "gamemodes/TimeLimit.h"

#include "GSGameplay.h"
#include "GSMenu.h"
#include "GSSplashScreen.h"
#include "RandomNumberGenerator.h"
#include "WorldTourStop.h"
#include "world.h"
#include "Version.h"
#include "main.h"

#include <algorithm>
#include <ctime>
#include <cmath>
#include <cstdlib> // srand()




//now it's really time for an "engine" (aka resource manager)


//------ system stuff ------
SDL_Surface		*screen = NULL;		//for gfx (maybe the gfx system should be improved -> resource manager)
SDL_Surface		*blitdest = NULL;	//the destination surface for all drawing (can be swapped from screen to another surface)

short			x_shake = 0;
short			y_shake = 0;


//------ game relevant stuff ------
std::vector<CPlayer*> players;

CScore			*score[4];

short			score_cnt;


//Locations for swirl spawn effects
short g_iSwirlSpawnLocations[4][2][25];


extern CGameValues game_values;
CGameMode			*gamemodes[GAMEMODE_LAST];
CGM_Bonus			*bonushousemode = NULL;
CGM_Pipe_MiniGame	*pipegamemode = NULL;
CGM_Boss_MiniGame	*bossgamemode = NULL;
CGM_Boxes_MiniGame	*boxesgamemode = NULL;

short currentgamemode = 0;

extern WorldMap g_worldmap;

Networking netplay { {}, game_values.playerInput };

extern CMap* g_map;
extern CTilesetManager* g_tilesetmanager;

extern FiltersList* filterslist;
extern MapList* maplist;
extern SkinList* skinlist;
extern AnnouncerList* announcerlist;
extern MusicList* musiclist;
extern WorldMusicList* worldmusiclist;
extern GraphicsList* menugraphicspacklist;
extern GraphicsList* worldgraphicspacklist;
extern GraphicsList* gamegraphicspacklist;
extern SoundsList* soundpacklist;
extern TourList* tourlist;
extern WorldList* worldlist;

extern CResourceManager* rm;

void create_globals()
{
    // this instance will contain the other relevant objects
    rm = new CResourceManager();
#pragma warning ("delete these or use boost GC shared_ptr")

    g_map = new CMap();

    filterslist = new FiltersList();
    maplist = new MapList(false);

    //TODO: add proper test via size
    if (maplist->isEmpty()) {
        plat::fatal("Empty map directory");
    }

    skinlist = new SkinList();
    musiclist = new MusicList();
    worldmusiclist = new WorldMusicList();
    soundpacklist = new SoundsList();
    announcerlist = new AnnouncerList();
    tourlist = new TourList();
    worldlist = new WorldList();

    menugraphicspacklist = new GraphicsList();
    worldgraphicspacklist = new GraphicsList();
    gamegraphicspacklist = new GraphicsList();

    announcerlist->setCurrentIndex(0);
    musiclist->setCurrent(0);
    worldmusiclist->setCurrent(0);
    menugraphicspacklist->setCurrentIndex(0);
    worldgraphicspacklist->setCurrentIndex(0);
    gamegraphicspacklist->setCurrentIndex(0);
    soundpacklist->setCurrentIndex(0);

    players.reserve(4);

    UpdateMusicWithOverrides(*musiclist, *worldmusiclist);
}

void create_gamemodes()
{
    //set game modes
    gamemodes[0] = new CGM_Classic();
    gamemodes[1] = new CGM_Frag();
    gamemodes[2] = new CGM_TimeLimit();
    gamemodes[3] = new CGM_Jail();
    gamemodes[4] = new CGM_Coins();
    gamemodes[5] = new CGM_Stomp();
    gamemodes[6] = new CGM_Eggs();
    gamemodes[7] = new CGM_CaptureTheFlag();
    gamemodes[8] = new CGM_Chicken();
    gamemodes[9] = new CGM_Tag();
    gamemodes[10] = new CGM_Star();
    gamemodes[11] = new CGM_Domination();
    gamemodes[12] = new CGM_KingOfTheHill();
    gamemodes[13] = new CGM_Race();
    gamemodes[14] = new CGM_Owned();
    gamemodes[15] = new CGM_Frenzy();
    gamemodes[16] = new CGM_Survival();
    gamemodes[17] = new CGM_Greed();
    gamemodes[18] = new CGM_Health();
    gamemodes[19] = new CGM_Collection();
    gamemodes[20] = new CGM_Chase();
    gamemodes[21] = new CGM_ShyGuyTag();

    currentgamemode = 0;
    game_values.gamemode = gamemodes[currentgamemode];

    //Special modes
    bonushousemode = new CGM_Bonus();
    pipegamemode = new CGM_Pipe_MiniGame();
    bossgamemode = new CGM_Boss_MiniGame();
    boxesgamemode = new CGM_Boxes_MiniGame();
}

void init_spawnlocations()
{
        //Calculate the swirl spawn effect locations
    float spawnradius = 100.0f;
    float spawnangle = 0.0f;

    for (short i = 0; i < 25; i++) {
        g_iSwirlSpawnLocations[0][0][i] = (short)(spawnradius * cos(spawnangle));
        g_iSwirlSpawnLocations[0][1][i] = (short)(spawnradius * sin(spawnangle));

        float angle = spawnangle + HALF_PI;
        g_iSwirlSpawnLocations[1][0][i] = (short)(spawnradius * cos(angle));
        g_iSwirlSpawnLocations[1][1][i] = (short)(spawnradius * sin(angle));

        angle = spawnangle + PI;
        g_iSwirlSpawnLocations[2][0][i] = (short)(spawnradius * cos(angle));
        g_iSwirlSpawnLocations[2][1][i] = (short)(spawnradius * sin(angle));

        angle = spawnangle + THREE_HALF_PI;
        g_iSwirlSpawnLocations[3][0][i] = (short)(spawnradius * cos(angle));
        g_iSwirlSpawnLocations[3][1][i] = (short)(spawnradius * sin(angle));

        spawnradius -= 4.0f;
        spawnangle += 0.1f;
    }
}


//*************************************
//  WHAT THE DS PROGRAM CALLS
//*************************************

static SDL_Surface screenSurface;
static std::vector<uint8_t> original_settings;

static void applyPreset()
{
    //Assign the powerup weights to the selected preset
    for (short iPowerup = 0; iPowerup < NUM_POWERUPS; iPowerup++) {
        game_values.powerupweights[iPowerup] = game_values.allPowerupPresets[game_values.poweruppreset][iPowerup];
    }
}

void game_start()
{
    static SDL_PixelFormat format { 32, 0 };
    screenSurface.w = App::screenWidth;
    screenSurface.h = App::screenHeight;
    screenSurface.format = &format;
    screenSurface.screen = true;
    screen = blitdest = &screenSurface;

    create_globals();

    for (short iScore = 0; iScore < 4; iScore++)
        score[iScore] = new CScore(iScore);

    game_values.init();
    create_gamemodes();
    original_settings = game_values.PackConfig();
    game_values.ReadBinaryConfig();

    applyPreset();

    init_spawnlocations();

    SplashScreenState::instance().init();
    GameStateManager::instance().currentState = &SplashScreenState::instance();
}

extern void musicfinished();

void game_frame()
{
    if (plat::musicEnded())
        musicfinished();

    GameStateManager::instance().currentState->update();
}


static std::vector<std::string>& mapFiles()
{
    static std::vector<std::string> files = maplist->allFiles();
    return files;
}

bool game_finished() { return game_values.appstate == AppState::Quit; }
int game_state() { return static_cast<int>(game_values.appstate); }
void game_continue() { game_values.appstate = AppState::Menu; }

void game_mapSummary()
{
    if (!g_tilesetmanager)
        g_tilesetmanager = new CTilesetManager(gamegraphicspacklist->currentPath());
    maplist->ReadFilters();
    for (int i = 0; i < maplist->count(); i++) {
        const auto itr = maplist->iteratorAt(i);
        printf("%s", itr->first.c_str());
        for (size_t iFilter = 0; iFilter < NUM_AUTO_FILTERS; iFilter++)
            printf(",%d", itr->second.pfFilters[iFilter] ? 1 : 0);
        printf("\n");
    }
}

int game_mapCount() { return mapFiles().size(); }
const char* game_mapName(int map) { return mapFiles()[map].c_str(); }

void CleanUp();

bool packsChanged = false;  //by the graphics options

void game_reset(const std::vector<uint8_t>* settings, unsigned seed)
{
    //The title screen loads everything, then a button leaves it
    for (int i = 0; game_values.appstate == AppState::Splash; i++) {
        plat::pads[0] = i & 1 ? plat::BTN_A : 0;
        game_frame();
    }
    plat::pads[0] = 0;

    CleanUp();
    ResetTourStops();
    g_worldmap = WorldMap(0, 0);

    const bool fSound = game_values.soundcapable;  //the sounds stay loaded
    game_values = CGameValues {};
    game_values.soundcapable = fSound;
    game_values.init();
    game_values.appstate = AppState::Menu;

    for (CGameMode*& mode : gamemodes)
        delete mode;
    delete bonushousemode;
    delete pipegamemode;
    delete bossgamemode;
    delete boxesgamemode;
    create_gamemodes();

    for (short iScore = 0; iScore < 4; iScore++)
        *score[iScore] = CScore(iScore);
    score_cnt = 0;

    maplist->Reset();
    for (SimpleFileList* list : { (SimpleFileList*)announcerlist, (SimpleFileList*)tourlist, (SimpleFileList*)worldlist, (SimpleFileList*)filterslist,
            (SimpleFileList*)soundpacklist, (SimpleFileList*)menugraphicspacklist, (SimpleFileList*)worldgraphicspacklist, (SimpleFileList*)gamegraphicspacklist })
        list->setCurrentIndex(0);
    musiclist->setCurrent(0);
    worldmusiclist->setCurrent(0);

    RandomNumberGenerator::generator().reseed(seed);

    if (settings)
        game_values.ReadBinaryConfig(*settings);  //no buttons are held here, on any console

    //Everybody with a linked console plays
    for (int iHumans = std::count(game_values.playercontrol, game_values.playercontrol + 4, 1), i = 0; iHumans < (plat::linked ? plat::consoles : 0) && i < 4; i++) {
        if (game_values.playercontrol[i] != 1) {
            game_values.playercontrol[i] = 1;
            iHumans++;
        }
    }
    applyPreset();

    //The pictures of the packs that are now chosen, if others were loaded
    static size_t loadedPacks[3];
    const size_t packs[3] = { menugraphicspacklist->currentIndex(), worldgraphicspacklist->currentIndex(), gamegraphicspacklist->currentIndex() };
    if (!std::equal(packs, packs + 3, loadedPacks) || packsChanged) {
        rm->loadMenuGraphics();
        rm->loadWorldGraphics();
        rm->loadGameGraphics();
        blitdest = rm->menu_backdrop.getSurface();
        rm->menu_shade.setalpha(App::menuTransparency);
        rm->menu_shade.draw(0, 0);
        blitdest = screen;
        std::copy(packs, packs + 3, loadedPacks);
        packsChanged = false;
    }

    renewState(GameplayState::instance());
    renewState(MenuState::instance());
    MenuState::instance().init();
    GameplayState::instance().init();
    GameStateManager::instance().currentState = &MenuState::instance();
}

void game_chime(bool good) { ifSoundOnPlay(good ? rm->sfx_collectpowerup : rm->sfx_stun); }

std::vector<uint8_t> game_settings() { return game_values.PackConfig(); }
const std::vector<uint8_t>& game_originalSettings() { return original_settings; }

void game_direct(const DirectMatch& match)
{
    game_reset(nullptr, match.seed);

    for (int k = 0; k < 4; k++)
        game_values.playercontrol[k] = match.control[k];
    game_values.cpudifficulty = 4;
    game_values.startgamecountdown = false;

    CGameMode* special[] = { bonushousemode, pipegamemode, bossgamemode, bossgamemode, bossgamemode, boxesgamemode };
    game_values.gamemode = match.mode < GAMEMODE_LAST ? gamemodes[match.mode] : special[match.mode - GAMEMODE_LAST];
    if (match.goal)
        game_values.gamemode->goal = match.goal;
    if (match.mode >= GAMEMODE_LAST + 2 && match.mode <= GAMEMODE_LAST + 4) {
        game_values.gamemodemenusettings.boss.difficulty = 2;
        game_values.gamemodemenusettings.boss.hitpoints = 5;
        game_values.gamemodemenusettings.boss.bosstype = static_cast<Boss>(match.mode - GAMEMODE_LAST - 2);
    }
    if (match.mode == GAMEMODE_LAST) {  //The bonus house belongs to a world's stage
        ResetTourStops();
        TourStop* ts = new TourStop();
        char line[] = "1,Test House,0,Welcome!|Pick a chest,5,6,7";
        *ts = ParseTourStopLine(line, {1, 8, 0, 4}, true);
        game_values.tourstops.push_back(ts);
        game_values.tourstopcurrent = 0;
    }
    MenuState::instance().StartDirect(mapFiles()[match.map]);
}

unsigned game_digest()
{
    unsigned h = 2166136261u;
    const auto add = [&h](const void* p, size_t n) {
        for (const auto* b = static_cast<const unsigned char*>(p); n--; b++)
            h = (h ^ *b) * 16777619u;
    };
    for (const CPlayer* player : players) {
        add(&player->fx, sizeof(float));
        add(&player->fy, sizeof(float));
        add(&player->velx, sizeof(float));
        add(&player->vely, sizeof(float));
        add(&player->ix, sizeof(short));
    }
    for (short iScore = 0; iScore < score_cnt; iScore++)
        add(&score[iScore]->score, sizeof(score[iScore]->score));
    const unsigned random = RandomNumberGenerator::generator().peek();
    add(&random, sizeof random);
    add(&game_values.appstate, sizeof game_values.appstate);
    return h;
}
