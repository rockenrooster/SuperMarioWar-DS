#pragma once

#include "uicontrol.h"

#include <string>
#include <vector>

class gfxSprite;


class MFS_ListItem {
public:
    MFS_ListItem() {}

    MFS_ListItem(std::string sname, short icon, bool fselected) {
        sName = std::move(sname);
        iIcon = icon;
        fSelected = fselected;
    }

    ~MFS_ListItem();

    std::string sName;  //Display name
    short iIcon = 0; //Icon to display with name
    bool fSelected = false; //Filter selected
};


class MI_MapFilterScroll : public UI_Control {
public:
    MI_MapFilterScroll(gfxSprite* nspr, short x, short y, short width, short numlines);

    void Cells(std::vector<UI_Cell>& cells) override;
    const std::string* Title() const override;
    const char* Hint() const override;
    MenuCodeEnum SendInput(CPlayerInput * playerInput) override;
    MenuCodeEnum Modify(bool modify) override;

    void Add(std::string name, short icon);

private:
    void Switch();

    std::vector<MFS_ListItem*> items;
    size_t iIndex = 0;
};
