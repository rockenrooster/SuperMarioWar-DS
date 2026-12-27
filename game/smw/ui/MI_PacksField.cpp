#include "MI_PacksField.h"

#include "FileList.h"
#include "input.h"


MI_PacksField::MI_PacksField(gfxSprite* nspr, short x, short y, std::string name, short width, short indent, SimpleFileList* pList, MenuCodeEnum code)
    : MI_AnnouncerField(nspr, x, y, std::move(name), width, indent, pList)
    , itemChangedCode(code)
{}


MenuCodeEnum MI_PacksField::Step(short part, int direction, bool fast)
{
    const size_t iLastIndex = list->currentIndex();
    MI_AnnouncerField::Step(part, direction, fast);
    return iLastIndex != list->currentIndex() ? itemChangedCode : MENU_CODE_NONE;
}

MenuCodeEnum MI_PacksField::Random(short part)
{
    const size_t iLastIndex = list->currentIndex();
    MI_AnnouncerField::Random(part);
    return iLastIndex != list->currentIndex() ? itemChangedCode : MENU_CODE_NONE;
}
