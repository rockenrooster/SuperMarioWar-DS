#include "MI_SliderField.h"

#include "input.h"
#include "ResourceManager.h"
#include "ui/MI_Image.h"

extern CResourceManager* rm;

/**************************************
 * MI_SliderField Class
 **************************************/

MI_SliderField::MI_SliderField(gfxSprite * nspr, gfxSprite * nsprSlider, short x, short y, const char * name, short width, short indent1, short indent2)
    : MI_SelectField<short>(nspr, x, y, name, width, indent1)
{
    m_indent2 = indent2;
    m_sprSlider = nsprSlider;

    SetPosition(x, y);
}

MI_SliderField::~MI_SliderField()
{}

void MI_SliderField::SetPosition(short x, short y)
{
    MI_SelectField<short>::SetPosition(x, y);
    miModifyImageLeft->SetPosition(m_pos.x + m_indent - 26, m_pos.y + 4);
    miModifyImageRight->SetPosition(m_pos.x + m_width - 16, m_pos.y + 4);
}

void MI_SliderField::Cells(std::vector<UI_Cell>& cells)
{
    MI_SelectField<short>::Cells(cells);
    cells.back().level = m_index;
    cells.back().levels = m_items.size();
}
