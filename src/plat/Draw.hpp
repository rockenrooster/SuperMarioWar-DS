// Drawing for the game code. Coordinates are the original's 640x480 pixels; the
// backend (src/ds or src/host) scales them.
#pragma once
#include "SDL.h"
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace plat {
constexpr int SCREEN_W = 640, SCREEN_H = 480;

// A picture file as tools/assets/pack.py describes it, scaled to DS pixels. Sheets are
// scaled cell by cell, so the frames of an animation never bleed into each other. The
// pack has the palettes (16 or 256 colours each) and the texture right after it.
struct Image {
    uint16_t id;                                       // running number of the picture
    uint16_t w, h;                                     // original size
    uint16_t cellW, cellH;                             // original cell size
    uint16_t texW, texH;                               // cell size in texels
    uint8_t perRow;                                    // cells in a row of the texture
    uint8_t columns;                                   // cells in a row of the original
    uint8_t sizeS, sizeT;                              // texture size: 8 << n
    uint8_t format;                                    // 0 no pixels, 3 16 colours, 4 256 colours, 6 8 with opacity
    uint8_t flags;                                     // ImageFlags
    uint16_t palettes;                                 // 1, or one a cell
    uint16_t rows;                                     // of texels that are really there
    uint32_t solid;                                    // IMAGE_SOLID: the colour, 0xRRGGBB
    uint32_t offset;                                   // of the palettes in the pack (set when loaded)
    uint32_t textureBytes() const { return format ? (8u << sizeS) * rows >> (format == 3) : 0; }
    uint32_t paletteBytes() const { return palettes * (format == 4 ? 512u : 32u); }
};
static_assert(sizeof(Image) == 32);
enum ImageFlags : uint8_t { IMAGE_BACKDROP = 1, IMAGE_SOLID = 2, IMAGE_FONT = 4, IMAGE_NEAR = 8, IMAGE_BLOCKS = 16 };  // backdrop: fills the screen, 256 x 192; near: the same at half size follows, aligned to 4; blocks: a table of them follows

struct Source {                                        // what a blit takes its pixels from
    enum Kind : uint8_t { Nothing, File, Skin, Platform, MapBack, MapFront, MapPreviewBack, MapPreviewFront, MapThumb } kind = Nothing;
    const Image* image = nullptr;
    int16_t skin = -1;                                 // Skin: number in the skin list, or a mode skin
    uint8_t frame = 0, team = 0;                       // Skin: picture 0..5, colour 0..3
    bool flip = false;                                 // Skin: looks left
    int16_t map = -1;                                  // Map...: mapNumber
    int16_t platform = -1;                             // Platform: number in the map
    bool half = false;                                 // Platform: in the menus' map preview
};

struct Blit { Source src; SDL_Rect from; int16_t x, y; uint8_t alpha; };

struct Picture {
    int w = 0, h = 0;
    SDL_PixelFormat* format = nullptr;
    Source src;
    uint8_t alpha = 255;
    bool screen = false;
    std::unique_ptr<std::vector<Blit>> list;           // drawn-into surface: what is on it
    Uint32 fill = 0;                                   // drawn-into surface: its colour below the list
    bool filled = false;
#ifndef __NDS__
    Source under;                                      // drawn-into surface: a scaled picture below the list
    SDL_Rect underFrom;                                // (the DS has the map previews ready-made instead)
#endif
};

const Image* image(std::string_view path);             // descriptor; stays loaded. nullptr: missing
void eachImage(void (*what)(const std::string& path, const Image& image));   // that was asked for so far
int skinNumber(std::string_view path);
uint32_t skinOffset(int number);                       // of its palettes and texture in the pack
int mapNumber(std::string_view path);
const std::string& mapName(int number);

// from: pixels of src; a missing one means all of it. Clips to both pictures.
void blit(const Picture& src, const SDL_Rect* from, Picture& dst, int x, int y);
void blitScaled(const Picture& src, const SDL_Rect& from, Picture& dst, const SDL_Rect& to);

struct Light { int x, y, radius; };
void drawDarkness(const std::vector<Light>& lights);   // black everywhere else; lights wrap sideways

// Everything drawn to the screen is cut at this window; nullptr: the whole screen.
void setWindow(const SDL_Rect* window);

// Until the next call, everything drawn to the screen is moved and scaled:
// screen = (x - left) * times / of. setView() ends it. Letters move, but keep their size.
void setView(int times = 1, int of = 1, int left = 0, int top = 0);
bool viewSet();
struct NoView {                                        // while it exists: the screen itself
    NoView();
    ~NoView();
    int times, of, left, top;
};
int viewX(int x);                                      // where a place would be drawn
int viewY(int y);

// The last frame's rectangles again, for a paused game: the original leaves its screen
// alone then, the DS has to draw it anew. Call before drawing anything else.
void repeatFrame();

void drawFill(const SDL_Rect& to, Uint32 rgb, uint8_t alpha);
extern int mapFrame;                                   // 0..3: animated tiles
void present();                                        // end of a frame: show it

// --- The backend implements these. Everything goes to the screen, in order. ---
void showSource(const Source& src, const SDL_Rect& from, const SDL_Rect& to, uint8_t alpha);
void showFill(const SDL_Rect& to, Uint32 rgb, uint8_t alpha);
void showFrame();
}
