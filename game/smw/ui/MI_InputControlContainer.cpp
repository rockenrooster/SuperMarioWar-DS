#include "MI_InputControlContainer.h"

#include "GameValues.h"
#include "gfx/gfxSprite.h"
#include "plat/Pads.hpp"
#include "uimenu.h"
#include "ui/MI_Button.h"
#include "ui/MI_Image.h"
#include "ui/MI_Text.h"
#include "ResourceManager.h"

#include <cstdlib>
#include <cstring>

extern CGameValues game_values;
extern CResourceManager* rm;



namespace {
const std::array<std::string, NUM_KEYS> GameInputNames {
    "Left",
    "Right",
    "Jump",
    "Down",
    "Turbo",
    "Use Item",
    "Pause",
    "Exit",
};
const std::array<std::string, NUM_KEYS> MenuInputNames {
    "Up",
    "Down",
    "Left",
    "Right",
    "Select",
    "Cancel",
    "Random",
    "Fast Map",
};
} // namespace


/**************************************
 * MI_InputControlField Class
 **************************************/

MI_InputControlField::MI_InputControlField(gfxSprite * nspr, short x, short y, std::string name, short width, short indent) :
    UI_Control(x, y),
    szName(std::move(name))
{
    spr = nspr;

    iWidth = width;
    iIndent = indent;
    fSelected = false;
}

MenuCodeEnum MI_InputControlField::Modify(bool modify)
{
    fModifying = modify;
    fWaitForRelease = true;
    return MENU_CODE_MODIFY_ACCEPTED;
}

static std::string ButtonNames(SDL_Keycode keys);

MenuCodeEnum MI_InputControlField::SendInput(CPlayerInput *)
{
    Uint16 iButtons = 0;
    for (int iConsole = 0; iConsole < plat::consoles; iConsole++)
        iButtons |= plat::isTap(plat::pads[iConsole]) ? 0 : plat::pads[iConsole];

    if (fWaitForRelease) {
        fWaitForRelease = iButtons != 0;
        return MENU_CODE_NONE;
    }
    if (iButtons == 0)
        return MENU_CODE_NONE;

    //One button, even if several went down together
    const SDL_Keycode key = iButtons & -iButtons;

    //The control that had this button gets the old one, and that is said
    const auto& names = szName == MenuInputNames[iKeyIndex] ? MenuInputNames : GameInputNames;
    std::string said = szName + ": " + ButtonNames(key);
    for (int i = 0; i < NUM_KEYS; i++) {
        SDL_Keycode& other = pControl->keys[i];
        if (i == iKeyIndex || !(other & key))
            continue;
        other = (other & ~key) ? (other & ~key) : pControl->keys[iKeyIndex];
        said += "     " + names[i] + ": " + ButtonNames(other);
    }
    pControl->keys[iKeyIndex] = key;
    ui_notice(std::move(said));

    game_values.playerInput.ResetKeys();

    fModifying = false;
    return MENU_CODE_UNSELECT_ITEM;
}

static std::string ButtonNames(SDL_Keycode keys)
{
    static const char * const names[] = { "A", "B", "Select", "Start", "Right", "Left", "Up", "Down", "R", "L", "X", "Y" };

    std::string text;
    for (int iButton = 0; iButton < 12; iButton++) {
        if (keys & (1 << iButton)) {
            if (!text.empty())
                text += " or ";
            text += names[iButton];
        }
    }
    return text.empty() ? "None" : text;
}

void MI_InputControlField::Cells(std::vector<UI_Cell>& cells)
{
    UI_Cell cell;
    cell.kind = UI_Cell::Choice;
    cell.label = szName;
    cell.value = fModifying ? "Press a button" : ButtonNames(pControl->keys[iKeyIndex]);
    cells.push_back(std::move(cell));
}

/**************************************
 * MI_InputControlContainer Class
 **************************************/

//call with x = 94, y = 19
MI_InputControlContainer::MI_InputControlContainer(gfxSprite * spr_button, short x, short y, short playerID) :
    UI_Control(x, y)
{
    ShowOnTop();
    iPlayerID = playerID;
    iSelectedInputType = 0;

    miText = new MI_HeaderText("", 320, 5);

    miImage[0] = new MI_Image(spr_button, 0, 0, 0, 0, 320, 32, 1, 1, 0);
    miImage[1] = new MI_Image(spr_button, 320, 0, 192, 0, 320, 32, 1, 1, 0);

    miInputTypeButton = new MI_Button(spr_button, x + 336, y + 84, "Now: In a match", 100, TextAlign::CENTER);
    miInputTypeButton->SetCode(MENU_CODE_INPUT_TYPE_CHANGED);


    for (short iKey = 0; iKey < NUM_KEYS; iKey++) {
        miGameInputControlFields[iKey] = new MI_InputControlField(spr_button, x + 16, y + 118 + iKey * 34, GameInputNames[iKey], 420, 150);
    }

    for (short iKey = 0; iKey < NUM_KEYS; iKey++) {
        miMenuInputControlFields[iKey] = new MI_InputControlField(spr_button, x + 16, y + 118 + iKey * 34, MenuInputNames[iKey], 420, 150);
    }

    miBackButton = new MI_Button(&rm->spr_selectfield, 544, 432, "Back", 80, TextAlign::CENTER);
    miBackButton->SetCode(MENU_CODE_BACK_TO_CONTROLS_MENU);

    mInputMenu = new UI_Menu();
    mInputMenu->SetCancelCode(MENU_CODE_BACK_TO_CONTROLS_MENU);
    mInputMenu->AddNonControl(miImage[0]);
    mInputMenu->AddNonControl(miImage[1]);
    mInputMenu->AddNonControl(miText);

    mInputMenu->AddControl(miInputTypeButton, miBackButton, miGameInputControlFields[0], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[0], miInputTypeButton, miGameInputControlFields[1], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[1], miGameInputControlFields[0], miGameInputControlFields[2], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[2], miGameInputControlFields[1], miGameInputControlFields[3], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[3], miGameInputControlFields[2], miGameInputControlFields[4], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[4], miGameInputControlFields[3], miGameInputControlFields[5], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[5], miGameInputControlFields[4], miGameInputControlFields[6], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[6], miGameInputControlFields[5], miGameInputControlFields[7], NULL, miBackButton);
    mInputMenu->AddControl(miGameInputControlFields[7], miGameInputControlFields[6], miMenuInputControlFields[0], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[0], miGameInputControlFields[7], miMenuInputControlFields[1], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[1], miMenuInputControlFields[0], miMenuInputControlFields[2], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[2], miMenuInputControlFields[1], miMenuInputControlFields[3], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[3], miMenuInputControlFields[2], miMenuInputControlFields[4], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[4], miMenuInputControlFields[3], miMenuInputControlFields[5], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[5], miMenuInputControlFields[4], miMenuInputControlFields[6], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[6], miMenuInputControlFields[5], miMenuInputControlFields[7], NULL, miBackButton);
    mInputMenu->AddControl(miMenuInputControlFields[7], miMenuInputControlFields[6], miBackButton, NULL, miBackButton);

    mInputMenu->AddControl(miBackButton, miMenuInputControlFields[7], miInputTypeButton, miInputTypeButton, NULL);

    mInputMenu->setInitialFocus(miInputTypeButton);

    SetPlayer(playerID);
}

MI_InputControlContainer::~MI_InputControlContainer()
{
    //takes care of deleting all added controls
    delete mInputMenu;
}


void MI_InputControlContainer::Update()
{
    mInputMenu->Update();
}

void MI_InputControlContainer::Draw()
{
    mInputMenu->Draw();
}

void MI_InputControlContainer::Cells(std::vector<UI_Cell>& cells)
{
    mInputMenu->Cells(cells);
}

const std::string* MI_InputControlContainer::Title() const
{
    return &miText->Text();
}

const char* MI_InputControlContainer::Hint() const
{
    return mInputMenu->IsModifying() ? "Press the new button for it" : nullptr;
}

MenuCodeEnum MI_InputControlContainer::SendInput(CPlayerInput * playerInput)
{
    MenuCodeEnum ret = mInputMenu->SendInput(playerInput);

    if (MENU_CODE_CANCEL_INPUT == ret) {
        fModifying = false;
        return MENU_CODE_UNSELECT_ITEM;
    } else if (MENU_CODE_INPUT_TYPE_CHANGED == ret) {
        if (0 == iSelectedInputType) {
            iSelectedInputType = 1;
            miInputTypeButton->SetName("Now: In the menus");
        } else {
            iSelectedInputType = 0;
            miInputTypeButton->SetName("Now: In a match");
        }

        SetVisibleInputFields();

        return MENU_CODE_NONE;
    }

    return ret;
}

MenuCodeEnum MI_InputControlContainer::Modify(bool modify)
{
    fModifying = modify;
    return MENU_CODE_MODIFY_ACCEPTED;
}

void MI_InputControlContainer::SetVisibleInputFields()
{
    for (int iKey = 0; iKey < NUM_KEYS; iKey++) {
        miGameInputControlFields[iKey]->setVisible(0 == iSelectedInputType);
        miMenuInputControlFields[iKey]->setVisible(1 == iSelectedInputType);
    }
}

void MI_InputControlContainer::SetPlayer(short playerID)
{
    iPlayerID = playerID;

    static const char * const titles[3] = { "One Player", "Left Side", "Right Side" };
    miText->SetText(titles[iPlayerID]);

    CInputPlayerControl& controls = game_values.inputConfiguration[iPlayerID == 2][iPlayerID != 0];
    for (int iKey = 0; iKey < NUM_KEYS; iKey++) {
        miGameInputControlFields[iKey]->SetKey(&controls.inputGameControls[0], iKey);
        miMenuInputControlFields[iKey]->SetKey(&controls.inputGameControls[1], iKey);
    }

    SetVisibleInputFields();
    mInputMenu->ResetMenu();
}
