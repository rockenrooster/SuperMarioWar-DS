#include "MI_AnnouncerField.h"

#include "FileList.h"
#include "input.h"
#include "path.h"
#include "ResourceManager.h"
#include "ui/MI_Image.h"

extern CResourceManager* rm;


MI_AnnouncerField::MI_AnnouncerField(gfxSprite* nspr, short x, short y, std::string name, short width, short indent, SimpleFileList * pList)
    : UI_Control(x, y)
    , spr(nspr)
    , szName(std::move(name))
    , iWidth(width)
    , iIndent(indent)
    , list(pList)
{
    UpdateName();

    miModifyImageLeft = std::make_unique<MI_Image>(nspr, m_pos.x + indent - 26, m_pos.y + 4, 32, 64, 26, 24, 4, 1, 8);
    miModifyImageLeft->setVisible(false);

    miModifyImageRight = std::make_unique<MI_Image>(nspr, m_pos.x + iWidth - 16, m_pos.y + 4, 32, 88, 26, 24, 4, 1, 8);
    miModifyImageRight->setVisible(false);
}

MI_AnnouncerField::~MI_AnnouncerField() = default;

MenuCodeEnum MI_AnnouncerField::Step(short, int direction, bool)
{
    if (direction > 0)
        list->next();
    else
        list->prev();
    UpdateName();
    return MENU_CODE_NONE;
}

MenuCodeEnum MI_AnnouncerField::Random(short)
{
    list->random();
    UpdateName();
    return MENU_CODE_NONE;
}

void MI_AnnouncerField::UpdateName()
{
    szFieldName = GetNameFromFileName(list->currentPath().string());
}

void MI_AnnouncerField::Cells(std::vector<UI_Cell>& cells)
{
    UI_Cell cell;
    cell.kind = UI_Cell::Choice;
    cell.label = szName;
    cell.value = szFieldName;
    cell.left = cell.right = true;
    cells.push_back(std::move(cell));
}
