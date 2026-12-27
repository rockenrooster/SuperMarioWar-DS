#pragma once

#include "MI_MapPreview.h"

#include <memory>
#include <string>

class MI_Image;


class MI_MapField: public MI_MapPreview {
public:
    MI_MapField(gfxSprite* nspr, short x, short y, std::string name, short width, short indent, bool showtags);

    void Cells(std::vector<UI_Cell>& cells) override;
    MenuCodeEnum Press(short part) override { return Step(part, 1, false); }
    MenuCodeEnum Step(short part, int direction, bool fast) override;
    MenuCodeEnum Random(short) override { return ChooseRandomMap(); }
    const char* Hint() const override { return "Hold L: ten at once    X: any map"; }

    MenuCodeEnum ChooseRandomMap();

    bool MovePrev(bool fScrollFast);
    bool MoveNext(bool fScrollFast);

protected:
    bool Move(bool fNext, bool fScrollFast);

    std::string szName;
};
