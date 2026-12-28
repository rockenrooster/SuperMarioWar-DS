#ifndef GAMESTATE_MENU_H
#define GAMESTATE_MENU_H

#include "GameState.h"

#include <memory>
#include <vector>

struct UI_Page;
class UI_Menu;

class UI_BonusWheelMenu;
class UI_GameSettingsMenu;
class UI_MainMenu;
class UI_MapFilterEditMenu;
class UI_MatchSelectionMenu;
class UI_ModeOptionsMenu;
class UI_OptionsMenu;
class UI_PlayerControlsMenu;
class UI_PlayerControlsSelectMenu;
class UI_TeamSelectMenu;
class UI_TournamentScoreboardMenu;
class UI_TourStopMenu;
class UI_WorldMenu;

class UI_EyeCandyOptionsMenu;
class UI_GameplayOptionsMenu;
class UI_GraphicsOptionsMenu;
class UI_PowerupDropRatesMenu;
class UI_PowerupSettingsMenu;
class UI_ProjectileLimitsMenu;
class UI_ProjectileOptionsMenu;
class UI_SoundOptionsMenu;
class UI_TeamOptionsMenu;




enum DisplayError {
	DISPLAY_ERROR_NONE,
	DISPLAY_ERROR_READ_TOUR_FILE,
	DISPLAY_ERROR_READ_WORLD_FILE,
	DISPLAY_ERROR_MAP_FILTER
};

class MenuState : public GameState
{
	public:
        bool init() override;
        void update() override;

        static MenuState& instance();
        void page(UI_Page& page) const;  ///< DS port: the lower screen

        /// DS port, for tests: starts the current mode on a map without the menus.
        void StartDirect(const std::string& mapfile);

        void SetNotice(std::string text, bool alert) { notice = std::move(text); fNoticeAlert = alert; iNoticeTimer = 150; }  ///< see ui_notice


        template <class State> friend void renewState(State&);
	private:
		MenuState();
		~MenuState();

		void onEnterState() override;

		void CreateMenu();
		bool ReadTourFile();
		void StartGame();
		std::string directMapFile;
		void Exit();
		void ResetTournamentBackToMainMenu();

		void SetControllingTeamForSettingsMenu(short iControlTeam, bool fDisplayMessage);
		void DisplayControllingTeamMessage(short iControlTeam);
		void DrawRoom();


		UI_Menu* mCurrentMenu = nullptr;
		std::unique_ptr<UI_MainMenu> mMainMenu;

		// Options menu
		std::unique_ptr<UI_OptionsMenu> mOptionsMenu;
		std::unique_ptr<UI_GameplayOptionsMenu> mGameplayOptionsMenu;
		std::unique_ptr<UI_TeamOptionsMenu> mTeamOptionsMenu;
		std::unique_ptr<UI_PowerupDropRatesMenu> mPowerupDropRatesMenu;
		std::unique_ptr<UI_PowerupSettingsMenu> mPowerupSettingsMenu;
		std::unique_ptr<UI_ProjectileLimitsMenu> mProjectileLimitsMenu;
		std::unique_ptr<UI_ProjectileOptionsMenu> mProjectileOptionsMenu;
		std::unique_ptr<UI_GraphicsOptionsMenu> mGraphicsOptionsMenu;
		std::unique_ptr<UI_EyeCandyOptionsMenu> mEyeCandyOptionsMenu;
		std::unique_ptr<UI_SoundOptionsMenu> mSoundOptionsMenu;

		// Controls menu
		std::unique_ptr<UI_PlayerControlsSelectMenu> mPlayerControlsSelectMenu;
		std::unique_ptr<UI_PlayerControlsMenu> mPlayerControlsMenu;

		// Gameplay menus
		std::unique_ptr<UI_ModeOptionsMenu> mModeOptionsMenu;
		std::unique_ptr<UI_MatchSelectionMenu> mMatchSelectionMenu;
		std::unique_ptr<UI_GameSettingsMenu> mGameSettingsMenu;
		std::unique_ptr<UI_MapFilterEditMenu> mMapFilterEditMenu;
		std::unique_ptr<UI_TourStopMenu> mTourStopMenu;
		std::unique_ptr<UI_WorldMenu> mWorldMenu;
		std::unique_ptr<UI_TeamSelectMenu> mTeamSelectMenu;
		std::unique_ptr<UI_TournamentScoreboardMenu> mTournamentScoreboardMenu;
		std::unique_ptr<UI_BonusWheelMenu> mBonusWheelMenu;

		DisplayError iDisplayError = DISPLAY_ERROR_NONE;
		short iDisplayErrorTimer = 0;
		std::string notice;
		bool fNoticeAlert = false;
		short iNoticeTimer = 0;
		bool fNeedMenuMusicReset;

		const char * szCurrentMapName;

		short iUnlockMinigameOptionIndex;

		short iTournamentAIStep;
		short iTournamentAITimer;

		friend class GameplayState;
};

#endif // GAMESTATE_MENU_H
