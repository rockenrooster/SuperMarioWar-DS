#ifndef UI_FRENZY_MODE_OPTIONS_H
#define UI_FRENZY_MODE_OPTIONS_H

#include "uimenu.h"
#include "uicontrol.h"
#include "ui/MI_SelectField.h"
#include "ui/MI_PowerupSlider.h"

class MI_Button;

class MI_FrenzyModeOptions : public UI_Control
{
public:

    MI_FrenzyModeOptions(short x, short y, short width, short numlines);
    ~MI_FrenzyModeOptions() override;

    MenuCodeEnum Modify(bool modify) override;
    MenuCodeEnum SendInput(CPlayerInput * playerInput) override;

    void Update() override;
    void Draw() override;

    void Cells(std::vector<UI_Cell>& cells) override;

    void SetRandomGameModeSettings();


    void Refresh() override;

private:



    UI_Menu * mMenu;

    MI_SelectField<short> * miQuantityField;
    MI_SelectField<short> * miRateField;
    MI_SelectField<bool>* miStoredShellsField;
    MI_PowerupSlider * miPowerupSlider[NUMFRENZYCARDS];
    MI_Button * miBackButton;

};

#endif // UI_FRENZY_MODE_OPTIONS_H
