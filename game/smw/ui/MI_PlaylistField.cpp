#include "MI_PlaylistField.h"

#include "FileList.h"
#include "GameValues.h"
#include "input.h"
#include "ResourceManager.h"
#include "ui/MI_Image.h"

extern MusicList *musiclist;
extern WorldMusicList *worldmusiclist;
extern CGameValues game_values;
extern CResourceManager* rm;


MI_PlaylistField::MI_PlaylistField(gfxSprite* nspr, short x, short y, std::string name, short width, short indent)
    : UI_Control(x, y)
    , spr(nspr)
    , szName(std::move(name))
    , iWidth(width)
    , iIndent(indent)
{
    miModifyImageLeft = std::make_unique<MI_Image>(nspr, m_pos.x + indent - 26, m_pos.y + 4, 32, 64, 26, 24, 4, 1, 8);
    miModifyImageLeft->setVisible(false);

    miModifyImageRight = std::make_unique<MI_Image>(nspr, m_pos.x + iWidth - 16, m_pos.y + 4, 32, 88, 26, 24, 4, 1, 8);
    miModifyImageRight->setVisible(false);
}

MenuCodeEnum MI_PlaylistField::Step(short, int direction, bool)
{
    if (direction > 0)
        musiclist->next();
    else
        musiclist->prev();
    Changed();
    return MENU_CODE_NONE;
}

MenuCodeEnum MI_PlaylistField::Random(short)
{
    musiclist->random();
    Changed();
    return MENU_CODE_NONE;
}

void MI_PlaylistField::Changed()
{
    rm->backgroundmusic[2].stop();
    rm->backgroundmusic[2] = sfxMusic(musiclist->music(1));
    if (game_values.music)
        rm->backgroundmusic[2].play(false, false);
}

void MI_PlaylistField::Cells(std::vector<UI_Cell>& cells)
{
    UI_Cell cell;
    cell.kind = UI_Cell::Choice;
    cell.label = szName;
    cell.value = musiclist->currentName();
    cell.left = cell.right = true;
    cells.push_back(std::move(cell));
}
