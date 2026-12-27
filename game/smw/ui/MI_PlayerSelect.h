#pragma once

#include "uicontrol.h"

#include <array>
#include <memory>
#include <string>

class gfxSprite;
class MI_Image;


class MI_PlayerSelect : public UI_Control {
public:
    MI_PlayerSelect(gfxSprite* nspr, short x, short y, std::string name, short width, short indent);

    void Cells(std::vector<UI_Cell>& cells) override;
    MenuCodeEnum Press(short iPlayer) override;
    const char* Hint() const override { return "A  You, computer or nobody"; }
};
