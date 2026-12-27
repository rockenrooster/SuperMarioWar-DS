#include "MI_ImageSelectField.h"

#include "ResourceManager.h"
#include "ui/MI_Image.h"

extern CResourceManager* rm;

/**************************************
 * MI_ImageSelectField Class
 **************************************/

MI_ImageSelectField::MI_ImageSelectField(
        gfxSprite* nspr, gfxSprite* nspr_image,
        short x, short y,
        std::string name,
        short width, short indent,
        short imageHeight, short imageWidth)
    : MI_SelectField<short>(nspr, x, y, std::move(name), width, indent)
    , spr_image(nspr_image)
    , iImageWidth(imageWidth)
    , iImageHeight(imageHeight)
{}

void MI_ImageSelectField::Cells(std::vector<UI_Cell>& cells)
{
    MI_SelectField<short>::Cells(cells);
    if (!m_items.empty())
        cells.back().icon = ICON_MODE + (currentItem().iconOverride >= 0 ? currentItem().iconOverride : currentItem().value);
}
