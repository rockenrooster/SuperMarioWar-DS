#pragma once

#include "uicontrol.h"

#include <memory>
#include <string>

class gfxSprite;
class SimpleFileList;
class MI_Image;


class MI_AnnouncerField : public UI_Control {
public:
    MI_AnnouncerField(gfxSprite* nspr, short x, short y, std::string name, short width, short indent, SimpleFileList* pList);
    virtual ~MI_AnnouncerField();

    //Called when user selects this control to change it's value

    //Updates animations or other events every frame

    //Draws every frame

    //Sends player input to control on every frame
    void Cells(std::vector<UI_Cell>& cells) override;
    MenuCodeEnum Press(short part) override { return Step(part, 1, false); }
    MenuCodeEnum Step(short part, int direction, bool fast) override;
    MenuCodeEnum Random(short part) override;

protected:
    void UpdateName();

    gfxSprite* spr = nullptr;

    std::string szName;
    short iWidth = 0;
    short iIndent = 0;

    std::string szFieldName;

    std::unique_ptr<MI_Image> miModifyImageLeft;
    std::unique_ptr<MI_Image> miModifyImageRight;

    SimpleFileList* list = nullptr;
};
