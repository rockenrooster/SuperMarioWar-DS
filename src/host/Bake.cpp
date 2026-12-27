// Writes every map's finished layers as raw pictures for tools/assets/pack.py:
// the DS shows these instead of putting 1200 tiles together itself.
#include "host/Host.hpp"
#include "FileList.h"
#include "GameValues.h"
#include "ResourceManager.h"
#include "TilesetManager.h"
#include "map.h"
#include "movingplatform.h"
#include "smw/main.h"
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

extern CMap* g_map;
extern CResourceManager* rm;
extern CTilesetManager* g_tilesetmanager;
extern SDL_Surface* screen;
extern void LoadCurrentMapBackground();

struct MapBaker {
    static void put(const void* p, size_t n) { fwrite(p, 1, n, stdout); }
    static void number(uint32_t v) { put(&v, 4); }

    static void clear() { memset(host::screen, 0, sizeof host::screen); }
    // the top left w x h of the screen
    static void picture(int w, int h) { for (int y = 0; y < h; ++y) put(host::screen + y * plat::SCREEN_W, w * 4); }

    static void tile(const TilesetTile& t, int x, int y, int frame) {
        const SDL_Rect to{ x, y, 32, 32 };
        if (t.iID >= 0) {
            if (CTileset* set = g_tilesetmanager->tileset(t.iID))
                set->draw(DrawSize::Ingame, CTilesetManager::rect(DrawSize::Ingame, t.iCol, t.iRow), screen, to);
        } else if (t.iID == TILESETANIMATED)
            rm->spr_tileanimation[0].draw(CTilesetManager::rect(DrawSize::Ingame, t.iCol * 4 + frame, t.iRow), screen, to);
        else if (t.iID == TILESETUNKNOWN)
            rm->spr_unknowntile[0].draw(CTilesetManager::rect(DrawSize::Ingame, 0, 0), screen, to);
    }
    static bool layers(int first, int last, int frame) {
        bool animated = false;
        for (int k = first; k <= last; ++k)
            for (int i = 0; i < MAPWIDTH; ++i)
                for (int j = 0; j < MAPHEIGHT; ++j) {
                    const TilesetTile& t = g_map->mapdata[i][j][k];
                    if (t.iID == TILESETNONE) continue;
                    animated |= t.iID == TILESETANIMATED;
                    tile(t, i * 32, j * 32, frame);
                }
        return animated;
    }
    // Four frames if something moves, else one.
    template <class Draw> static void frames(int w, int h, bool animated, Draw draw) {
        const int n = animated ? 4 : 1;
        number(n);
        for (int f = 0; f < n; ++f) { clear(); draw(f); picture(w, h); }
    }

    static void bake(const char* file) {
        number(0x4B414250);
        number(strlen(file));
        put(file, strlen(file));

        g_map->loadMap(file, read_type_full);
        LoadCurrentMapBackground();
        clear();
        const bool back = layers(0, 1, 0), front = layers(2, 3, 0);
        frames(640, 480, back, [](int f) { rm->spr_background.draw(0, 0); layers(0, 1, f); });
        frames(640, 480, front, [](int f) { layers(2, 3, f); });

        // What of the front layer the original shows: some maps leave parts out.
        number(g_map->numdrawareas);
        for (int a = 0; a < g_map->numdrawareas; ++a) put(&g_map->drawareas[a], sizeof(SDL_Rect));

        number(g_map->platforms.size());
        for (MovingPlatform* p : g_map->platforms) {
            bool animated = false;
            for (const TilesetTile& t : p->iTileData) animated |= t.iID == TILESETANIMATED;
            number(p->iTileWidth);
            number(p->iTileHeight);
            frames(p->iTileWidth * 32, p->iTileHeight * 32, animated, [&](int f) {
                for (int x = 0; x < p->iTileWidth; ++x)
                    for (int y = 0; y < p->iTileHeight; ++y) tile(p->tileAt(x, y), x * 32, y * 32, f);
            });
        }

        // The menus' map preview, half size, with blocks, items and warps
        g_map->loadMap(file, read_type_preview);
        LoadCurrentMapBackground();
        gfxSprite a = gfxSprite::blank(320, 240);
        clear();
        rm->spr_background.drawStretch({ 0, 0, 640, 480 }, screen, { 0, 0, 320, 240 });
        g_map->preDrawPreviewBackground(a, false);
        g_map->preDrawPreviewMapItems(a, false);
        a.draw(screen, Vec2i{ 0, 0 });
        a = gfxSprite::blank(320, 240);                // this one empties its surface first
        g_map->preDrawPreviewBlocks(a, false);
        a.draw(screen, Vec2i{ 0, 0 });
        picture(320, 240);
        a = gfxSprite::blank(320, 240);
        clear();
        g_map->preDrawPreviewForeground(a, false);
        g_map->preDrawPreviewWarps(a, false);
        a.draw(screen, Vec2i{ 0, 0 });
        picture(320, 240);

        // The map browser's thumbnail
        clear();
        rm->spr_background.drawStretch({ 0, 0, 640, 480 }, screen, { 0, 0, 160, 120 });
        g_map->thumbnail(file).draw(screen, Vec2i{ 0, 0 });
        picture(160, 120);
    }
};

void bakeMaps(int first, int step) {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    setvbuf(stdout, nullptr, _IOFBF, 1 << 20);
    game_direct({ 0, 0, 0, { 2, 2, 0, 0 }, 1 });       // loads the pictures and leaves the title
    host::rendering = true;
    for (int m = first; m < game_mapCount(); m += step) MapBaker::bake(game_mapName(m));
    fflush(stdout);
}
