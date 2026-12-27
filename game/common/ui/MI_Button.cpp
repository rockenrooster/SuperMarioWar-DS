#include "MI_Button.h"

#include "GameValues.h"
#include "ResourceManager.h"

extern CGameValues game_values;
extern CResourceManager* rm;


MI_Button::MI_Button(gfxSprite * nspr, short x, short y, std::string name, short width, TextAlign align)
    : UI_Control(x, y)
    , spr(nspr)
    , szName(std::move(name))
    , iWidth(width)
    , m_text_align(align)
    , iTextW(rm->menu_font_large.getWidth(szName.c_str()))
    , iAdjustmentY(width > 256 ? 0 : 128)
    , iHalfWidth(width / 2)
{}

MenuCodeEnum MI_Button::Modify(bool)
{
    if (fDisable)
        return MENU_CODE_UNSELECT_ITEM;

    onPressFn();
    return menuCode;
}

MenuCodeEnum MI_Button::SendInput(CPlayerInput*)
{
    //If input is being sent, that means the button is selected i.e. clicked
    onPressFn();
    return menuCode;
}

void MI_Button::Cells(std::vector<UI_Cell>& cells)
{
    UI_Cell cell;
    cell.label = szName;
    cells.push_back(std::move(cell));
}

void MI_Button::SetName(std::string name)
{
    szName = std::move(name);
    iTextW = rm->menu_font_large.getWidth(szName.c_str());
}

void MI_Button::SetImage(gfxSprite* nsprImage, short x, short y, short w, short h)
{
    sprImage = nsprImage;
    iImageSrcX = x;
    iImageSrcY = y;
    iImageW = w;
    iImageH = h;
}

void MI_Button::SetOnPress(std::function<void()>&& func)
{
    onPressFn = std::move(func);
}
