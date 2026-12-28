#include "input.h"
#include "uicontrol.h"

#include <string>

class gfxSprite;
class MI_Image;
class MI_Text;
class MI_Button;

/// Shows which buttons do something, and lets the player press another one.
class MI_InputControlField : public UI_Control
{
	public:
		MI_InputControlField(gfxSprite * nspr, short x, short y, std::string name, short width, short indent);

		void Cells(std::vector<UI_Cell>& cells) override;
		MenuCodeEnum SendInput(CPlayerInput * playerInput);

		MenuCodeEnum Modify(bool modify);

		/// The key to show and change, and the set of keys it belongs to
		void SetKey(CInputControl * control, short keyindex) {
			pControl = control;
			iKeyIndex = keyindex;
		}

	private:

		gfxSprite * spr;
		const std::string szName;

		short iWidth, iIndent;

		CInputControl * pControl = nullptr;
		short iKeyIndex = 0;
		bool fWaitForRelease = false;
};


class MI_InputControlContainer : public UI_Control
{
	public:

		MI_InputControlContainer(gfxSprite * spr_button, short x, short y, short playerID);
		virtual ~MI_InputControlContainer();

		void Update();
		void Draw();
		void Cells(std::vector<UI_Cell>& cells) override;
		const std::string* Title() const override;
		const char* Hint() const override;

		MenuCodeEnum SendInput(CPlayerInput * playerInput);
		MenuCodeEnum Modify(bool modify);

		/// 0: a player with a console alone, 1: left half of a shared console, 2: right half
		void SetPlayer(short iPlayerID);

	private:

		void SetVisibleInputFields();

		short iPlayerID;
		short iSelectedInputType;

		UI_Menu * mInputMenu;

		MI_Image * miImage[2];
		MI_Text * miText;
		MI_Button * miInputTypeButton;
		MI_InputControlField * miGameInputControlFields[NUM_KEYS];
		MI_InputControlField * miMenuInputControlFields[NUM_KEYS];

		MI_Button * miBackButton;
};
