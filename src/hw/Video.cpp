#include "hw/Video.hpp"
#include <nds.h>
#include <string.h>

namespace smw::video {
Canvas upper, lower;
volatile uint32_t frames;

namespace {
int bgOverlay, bgArena, bgFront, bgLower, bgLowerText;
int cameraX, cameraY;
int mainCount, subCount;

// Sprite tiles, in 32-byte units from the start of sprite memory (both engines).
enum { T_SKIN0 = 0, T_SKIN1 = 24, T_PLANT = 48, T_PLATFORM = 64, T_SWIRL = 72, T_DUST = 88, T_ARROW = 92 };
enum { S_PORTRAIT0 = 0, S_PORTRAIT1 = 16, S_DOT = 32, S_BAR = 33 };
constexpr int P_SKIN = 0, OBJECT_BANK = 4;             // palettes: player * 2 + shielded, then ObjectPalette

void onBlank() { frames = frames + 1; }

void addSprite(OamState& oam, int& count, int max, int x, int y, SpriteSize size, int w, int h, int tile, int pal, int prio, bool flip) {
    if (count >= max || x <= -w || x >= 256 || y <= -h || y >= 192) return;
    u16* base = &oam == &oamMain ? SPRITE_GFX : SPRITE_GFX_SUB;
    oamSet(&oam, count++, x, y, prio, pal, size, SpriteColorFormat_16Color, base + tile * 16, -1, false, false, flip, false, false);
}
void add(int x, int y, SpriteSize size, int w, int h, int tile, int pal, int prio, bool flip = false) {
    addSprite(oamMain, mainCount, 128, x, y, size, w, h, tile, pal, prio, flip);
}
void addLower(int x, int y, SpriteSize size, int w, int h, int tile, int pal) {
    addSprite(oamSub, subCount, 32, x, y, size, w, h, tile, pal, 0, false);
}

void copyLines(const uint8_t* from, u16* to, int first, int last) {
    DC_FlushRange(from + first * 256, (last - first + 1) * 256);
    dmaCopyWords(3, from + first * 256, to + first * 128, (last - first + 1) * 256);
}
void show(Canvas& c, int bg) {
    if (c.top <= c.bottom) copyLines(&c.px[0][0], bgGetGfxPtr(bg), c.top, c.bottom);
    c.top = 192; c.bottom = -1;
}
struct Font { const uint8_t* px; const uint8_t* w; const uint16_t* at; int h, space; };
const Font SMALL{ small_font_pixels, small_font_widths, small_font_offsets, SMALL_FONT_HEIGHT, 6 };
const Font LARGE{ large_font_pixels, large_font_widths, large_font_offsets, LARGE_FONT_HEIGHT, 10 };
} // namespace

void Canvas::clear() { memset(px, 0, sizeof px); touch(0, 191); }

void Canvas::fill(int x, int y, int w, int h, uint8_t color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 256) w = 256 - x;
    if (y + h > 192) h = 192 - y;
    if (w <= 0 || h <= 0) return;
    for (int i = 0; i < h; ++i) memset(&px[y + i][x], color, w);
    touch(y, y + h - 1);
}

void Canvas::panel(int x, int y, int w, int h, uint8_t border, uint8_t inside) {
    fill(x + 2, y, w - 4, h, UI_BLACK);
    fill(x + 1, y + 1, w - 2, h - 2, UI_BLACK);
    fill(x, y + 2, w, h - 4, UI_BLACK);
    fill(x + 2, y + 1, w - 4, h - 2, border);
    fill(x + 1, y + 2, w - 2, h - 4, border);
    fill(x + 3, y + 3, w - 6, h - 6, inside);
}

int textWidth(const char* s, bool large) {
    const Font& f = large ? LARGE : SMALL;
    int w = 0;
    for (; *s; ++s) w += (*s > 32 && *s < 127) ? f.w[*s - 33] : f.space;
    return w;
}

int Canvas::text(int x, int y, const char* s, const Scheme& c, bool large) {
    const Font& f = large ? LARGE : SMALL;
    const uint8_t map[5] = { 0, c.outline, c.bright, c.middle, c.dark };
    for (; *s; ++s) {
        if (*s <= 32 || *s >= 127) { x += f.space; continue; }
        const int g = *s - 33, w = f.w[g];
        const uint8_t* src = f.px + f.at[g];
        for (int r = 0; r < f.h; ++r, src += w) {
            if (y + r < 0 || y + r >= 192) continue;
            for (int i = 0; i < w; ++i)
                if (src[i] && x + i >= 0 && x + i < 256) px[y + r][x + i] = map[src[i]];
        }
        x += w;
    }
    touch(y < 0 ? 0 : y, y + f.h > 192 ? 191 : y + f.h - 1);
    return x;
}
void Canvas::centred(int cx, int y, const char* s, const Scheme& c, bool large) { text(cx - textWidth(s, large) / 2, y, s, c, large); }

void init() {
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
    vramSetBankE(VRAM_E_MAIN_SPRITE);
    vramSetBankC(VRAM_C_SUB_BG_0x06200000);
    vramSetBankD(VRAM_D_SUB_SPRITE);
    setBackdropColor(0);
    setBackdropColorSub(0);

    bgFront = bgInit(1, BgType_Text8bpp, BgSize_T_512x256, 0, 1);
    bgOverlay = bgInit(2, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    bgArena = bgInit(3, BgType_Bmp8, BgSize_B8_512x256, 8, 0);
    bgSetPriority(bgOverlay, 0);
    bgSetPriority(bgFront, 1);
    bgSetPriority(bgArena, 3);
    bgLowerText = bgInitSub(2, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    bgLower = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    bgSetPriority(bgLowerText, 1);
    bgSetPriority(bgLower, 3);

    // The front layer covers the ground rows only; map cell 0 is transparent.
    u16* map = bgGetMapPtr(bgFront);
    dmaFillHalfWords(0, map, 4096);
    dmaCopyWords(3, front_tiles, bgGetGfxPtr(bgFront), sizeof front_tiles);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 40; ++x) map[(x >> 5) * 1024 + (26 + y) * 32 + (x & 31)] = front_map[y * 40 + x];

    dmaCopyWords(3, lower_palette, BG_PALETTE_SUB, 512);
    copyLines(lower_pixels, bgGetGfxPtr(bgLower), 0, 191);
    upper.clear();
    lower.clear();
    show(upper, bgOverlay);
    show(lower, bgLowerText);

    oamInit(&oamMain, SpriteMapping_1D_32, false);
    oamInit(&oamSub, SpriteMapping_1D_32, false);
    dmaCopyWords(3, plant_tiles, SPRITE_GFX + T_PLANT * 16, sizeof plant_tiles);
    dmaCopyWords(3, platform_tiles, SPRITE_GFX + T_PLATFORM * 16, sizeof platform_tiles);
    dmaCopyWords(3, swirl_tiles, SPRITE_GFX + T_SWIRL * 16, sizeof swirl_tiles);
    dmaCopyWords(3, dust_tiles, SPRITE_GFX + T_DUST * 16, sizeof dust_tiles);
    dmaCopyWords(3, arrow_tiles, SPRITE_GFX + T_ARROW * 16, sizeof arrow_tiles);
    dmaCopyWords(3, object_palettes, SPRITE_PALETTE + OBJECT_BANK * 16, OBJPAL_COUNT * 32);
    // Map markers: a round 4-pixel dot and an 8x3 bar, colour 1.
    static const u32 marks[16] = { 0, 0, 0x00011000, 0x00111100, 0x00111100, 0x00011000, 0, 0,
                                   0, 0, 0, 0x11111111, 0x11111111, 0x11111111, 0, 0 };
    dmaCopyWords(3, marks, SPRITE_GFX_SUB + S_DOT * 16, sizeof marks);
    SPRITE_PALETTE_SUB[OBJECT_BANK * 16 + 1] = RGB15(31, 8, 8);
    SPRITE_PALETTE_SUB[OBJECT_BANK * 16 + 17] = RGB15(20, 31, 4);
    SPRITE_PALETTE_SUB[OBJECT_BANK * 16 + 33] = RGB15(31, 26, 4);

    irqSet(IRQ_VBLANK, onBlank);
    irqEnable(IRQ_VBLANK);
    showTitle();
}

void showTitle() {
    swiWaitForVBlank();
    bgHide(bgFront);
    dmaCopyWords(3, title_palette, BG_PALETTE, 512);
    u16* to = bgGetGfxPtr(bgArena);
    for (int y = 0; y < 192; ++y) dmaCopyWords(3, title_pixels + y * 256, to + y * 256, 256);
    setCamera(0, 0);
}

void showArena() {
    swiWaitForVBlank();
    dmaCopyWords(3, arena_palette, BG_PALETTE, 512);
    u16* to = bgGetGfxPtr(bgArena);
    for (int y = 0; y < 240; ++y) dmaCopyWords(3, world_pixels + y * 320, to + y * 256, 320);
    bgShow(bgFront);
}

void showMap(bool on) {
    u16* to = bgGetGfxPtr(bgLower);
    for (int y = 0; y < 96; ++y) {
        const uint8_t* from = on ? map_pixels + y * 128 : lower_pixels + (y + 74) * 256 + 64;
        dmaCopyWords(3, from, to + (y + 74) * 128 + 32, 128);
    }
}

void setCamera(int x, int y) { cameraX = x; cameraY = y; }

void loadSkins(int skin0, int skin1) {
    const int skin[2] = { skin0, skin1 };
    for (int i = 0; i < 2; ++i) {
        dmaCopyWords(3, skin_tiles + skin[i] * 768, SPRITE_GFX + (i ? T_SKIN1 : T_SKIN0) * 16, 768);
        dmaCopyWords(3, skin_portraits + skin[i] * 512, SPRITE_GFX_SUB + (i ? S_PORTRAIT1 : S_PORTRAIT0) * 16, 512);
        const uint16_t* pal = skin_palettes + skin[i] * 64 + i * 32;
        dmaCopyWords(3, pal, SPRITE_PALETTE + (P_SKIN + i * 2) * 16, 64);
        dmaCopyWords(3, pal, SPRITE_PALETTE_SUB + (P_SKIN + i * 2) * 16, 64);
    }
}

void beginSprites() { mainCount = subCount = 0; }
void skinSprite(int player, int frame, bool flip, bool shielded, int x, int y, Layer layer) {
    add(x, y, SpriteSize_16x16, 16, 16, (player ? T_SKIN1 : T_SKIN0) + frame * 4, P_SKIN + player * 2 + shielded, layer, flip);
}
void plantSprite(int frame, int x, int y) { add(x, y, SpriteSize_16x32, 16, 32, T_PLANT + frame * 8, OBJECT_BANK + OBJPAL_PLANT, IN_PIPE); }
void platformSprite(int x, int y) { add(x, y, SpriteSize_32x16, 32, 16, T_PLATFORM, OBJECT_BANK + OBJPAL_PLATFORM, FRONT); }
void swirlSprite(int player, int frame, int x, int y) {
    add(x, y, SpriteSize_16x16, 16, 16, T_SWIRL + frame * 4, OBJECT_BANK + (player ? OBJPAL_SWIRL_GREEN : OBJPAL_SWIRL_RED), FRONT);
}
void dustSprite(int frame, int x, int y) { add(x, y, SpriteSize_8x8, 8, 8, T_DUST + frame, OBJECT_BANK + OBJPAL_DUST, FRONT); }
void arrowSprite(int player, bool right, int x, int y) {
    add(x, y, SpriteSize_16x16, 16, 16, T_ARROW + player * 4, OBJECT_BANK + OBJPAL_ARROW, 0, right);
}
void portrait(int player, int x, int y, bool visible) {
    if (visible) addLower(x, y, SpriteSize_32x32, 32, 32, player ? S_PORTRAIT1 : S_PORTRAIT0, P_SKIN + player * 2);
}
void mapDot(int player, int x, int y) { addLower(64 + x - 4, 74 + y - 4, SpriteSize_8x8, 8, 8, S_DOT, OBJECT_BANK + player); }
void mapPlatform(int x, int y) { addLower(64 + x - 4, 74 + y - 4, SpriteSize_8x8, 8, 8, S_BAR, OBJECT_BANK + 2); }

void present() {
    for (int i = mainCount; i < SPRITE_COUNT; ++i) oamMain.oamMemory[i].attribute[0] = ATTR0_DISABLED;
    for (int i = subCount; i < SPRITE_COUNT; ++i) oamSub.oamMemory[i].attribute[0] = ATTR0_DISABLED;
    swiWaitForVBlank();
    oamUpdate(&oamMain);
    oamUpdate(&oamSub);
    bgSetScroll(bgArena, cameraX, cameraY);
    bgSetScroll(bgFront, cameraX, cameraY);
    bgUpdate();
    show(upper, bgOverlay);
    show(lower, bgLowerText);
}
} // namespace smw::video
