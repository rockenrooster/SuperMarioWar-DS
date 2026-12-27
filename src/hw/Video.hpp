// Both DS screens. Upper (main engine): arena bitmap, pipe/ground front layer,
// text overlay, sprites. Lower (sub engine): picture, text and panels, sprites.
#pragma once
#include "assets.hpp"
#include <cstdint>

namespace smw::video {

struct Scheme { uint8_t outline, bright, middle, dark; };
constexpr Scheme GOLD{ UI_BROWN, UI_GOLD1, UI_GOLD2, UI_GOLD3 }, WHITE{ UI_BLACK, UI_WHITE, UI_PALE, UI_SILVER },
    GREY{ UI_BLACK, UI_GREY1, UI_GREY, UI_GREY3 }, SKY{ UI_BLACK, UI_SKY1, UI_SKY, UI_SKY3 };

// A 256x192 picture in RAM, copied to its screen in the next vertical blank.
struct Canvas {
    alignas(32) uint8_t px[192][256];
    int top, bottom;                                   // changed lines, top > bottom: none

    void touch(int y0, int y1) { if (y0 < top) top = y0; if (y1 > bottom) bottom = y1; }
    void clear();
    void fill(int x, int y, int w, int h, uint8_t color);
    void panel(int x, int y, int w, int h, uint8_t border, uint8_t inside);
    // Returns the x after the last letter.
    int text(int x, int y, const char* s, const Scheme& c, bool large = false);
    void centred(int cx, int y, const char* s, const Scheme& c, bool large = false);
};
int textWidth(const char* s, bool large = false);

extern Canvas upper, lower;

void init();
void showTitle();                                      // upper: title picture
void showArena();                                      // upper: the arena
void showMap(bool on);                                 // lower: small arena map in the middle
void setCamera(int x, int y);                          // upper-left corner in DS pixels
void loadSkins(int skin0, int skin1);                  // the two players' sprites, both screens

// Sprites are listed afresh every frame. Coordinates are screen pixels.
enum Layer { FRONT = 1, IN_PIPE = 2 };
void beginSprites();
void skinSprite(int player, int frame, bool flip, bool shielded, int x, int y, Layer layer);
void plantSprite(int frame, int x, int y);
void platformSprite(int x, int y);
void swirlSprite(int player, int frame, int x, int y);
void dustSprite(int frame, int x, int y);
void arrowSprite(int player, bool right, int x, int y);
void portrait(int player, int x, int y, bool visible = true);      // lower screen
void mapDot(int player, int x, int y);                             // lower screen, map pixels
void mapPlatform(int x, int y);
void present();                                        // wait for the blank, then show everything
extern volatile uint32_t frames;                       // vertical blanks since boot
}
