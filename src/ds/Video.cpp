// The upper screen. Everything the game draws becomes a textured rectangle of the 3D
// hardware, in the original's 640x480 coordinates; the projection scales them to 256x192.
// The backdrop (menu background, or a map's back layers) is a bitmap behind them.
//
// Video memory: A, B, C textures; D two backdrops; E, F, G texture palettes; H, I lower screen.
#include "ds/Ds.hpp"
#include <algorithm>
#include <stdio.h>
#include <string.h>

using plat::Image;
using plat::Source;

namespace ds {
volatile uint32_t blanks;
bool skipDrawing;
VideoStats stats;

namespace {
// --- Memory for textures and palettes: first fit; what was not drawn for longest goes first.

struct Block { uint32_t at, size; struct Texture* owner; };
struct Texture {
    int texture = -1, palette = -1;                    // byte offsets; -1: not loaded
    uint32_t textureBytes = 0, paletteBytes = 0;
    uint32_t used = 0;                                 // frame it was drawn last
    uint32_t format = 0;                               // GFX_TEX_FORMAT without the address
    bool big = false;                                  // 256 colours
};

template <uint32_t CAPACITY> struct Pool {
    std::vector<Block> blocks;                         // by address
    int take(uint32_t size, uint32_t align, Texture* owner) {
        uint32_t at = 0;
        size_t i = 0;
        for (; i < blocks.size(); ++i) {
            if (blocks[i].at >= at + size) break;
            at = (blocks[i].at + blocks[i].size + align - 1) & ~(align - 1);
        }
        if (at + size > CAPACITY) return -1;
        blocks.insert(blocks.begin() + i, { at, size, owner });
        return at;
    }
    uint32_t used() const { uint32_t n = 0; for (const Block& b : blocks) n += b.size; return n; }
    void give(int at) { std::erase_if(blocks, [&](const Block& b) { return b.at == static_cast<uint32_t>(at); }); }
};
constexpr uint32_t TEXTURE_MEMORY = 384 * 1024, PALETTE_MEMORY = 96 * 1024;
Pool<TEXTURE_MEMORY> textures;
Pool<PALETTE_MEMORY> palettes;
uint32_t frame = 1;

void drop(Texture& t) {
    if (t.texture >= 0) textures.give(t.texture);
    if (t.palette >= 0) palettes.give(t.palette);
    t.texture = t.palette = -1;
}
bool dropOldest() {
    Texture* oldest = nullptr;
    for (const Block& b : textures.blocks)
        if (b.owner->used != frame && (!oldest || b.owner->used < oldest->used)) oldest = b.owner;
    for (const Block& b : palettes.blocks)
        if (b.owner->used != frame && (!oldest || b.owner->used < oldest->used)) oldest = b.owner;
    if (oldest) drop(*oldest);
    return oldest;
}

// Texture memory can only be written while the 3D hardware does not use it: just after
// the screen was drawn. Before the first picture of a dark screen it does not matter.
bool dark;
void openMemory() {
    if (!dark) {
        const uint32_t b = blanks;
        while (blanks == b) threadWaitForVBlank();
    }
    vramSetBankA(VRAM_A_LCD);
    vramSetBankB(VRAM_B_LCD);
    vramSetBankC(VRAM_C_LCD);
    vramSetBankE(VRAM_E_LCD);
    vramSetBankF(VRAM_F_LCD);
    vramSetBankG(VRAM_G_LCD);
}
void closeMemory() {
    vramSetBankA(VRAM_A_TEXTURE_SLOT0);
    vramSetBankB(VRAM_B_TEXTURE_SLOT1);
    vramSetBankC(VRAM_C_TEXTURE_SLOT2);
    vramSetBankE(VRAM_E_TEX_PALETTE);
    vramSetBankF(VRAM_F_TEX_PALETTE_SLOT4);
    vramSetBankG(VRAM_G_TEX_PALETTE_SLOT5);
}
void copyOut(const void* from, uint32_t to, uint32_t bytes) {
    DC_FlushRange(from, bytes);
    dmaCopyWords(3, from, reinterpret_cast<void*>(to), (bytes + 3) & ~3u);
}

// Finds room, then copies. data: palettes, then the texture.
bool load(Texture& t, const uint8_t* data) {
    t.used = frame;                                    // or it might be thrown out to make room for itself
    while (t.texture < 0 && (t.texture = textures.take(t.textureBytes, 8, &t)) < 0)
        if (!dropOldest()) return false;
    while (t.palette < 0 && (t.palette = palettes.take(t.paletteBytes, 16, &t)) < 0)
        if (!dropOldest()) { drop(t); return false; }
    ++stats.misses;
    openMemory();
    copyOut(data, 0x06880000 + t.palette, t.paletteBytes);
    copyOut(data + t.paletteBytes, 0x06800000 + t.texture, t.textureBytes);
    closeMemory();
    return true;
}
uint32_t formatOf(unsigned s, unsigned t, unsigned format) { return s << 20 | t << 23 | format << 26 | 1u << 29; }

// --- Pictures

struct Sheet {                                         // a picture file and how to cut it
    Image image;
    Texture texture;
    uint32_t perCellX, perCellY;                       // 1 / cell size, 16.16, rounded up
    uint32_t toTexelX, toTexelY;                       // texels a pixel, 12.20
    uint32_t paletteStep;                              // bytes from one cell's palette to the next
    const uint8_t* data = nullptr;                     // in memory (map pictures); else in the pack
    const uint16_t* blocks = nullptr;                  // IMAGE_BLOCKS: which cell is where, frame by frame

    void set(const Image& im) {
        image = im;
        perCellX = 65536 / im.cellW + 1;
        perCellY = 65536 / im.cellH + 1;
        toTexelX = (im.texW << 20) / im.cellW;
        toTexelY = (im.texH << 20) / im.cellH;
        texture.textureBytes = (im.textureBytes() + 7) & ~7u;
        texture.paletteBytes = im.paletteBytes();
        texture.big = im.format == 4;
        texture.format = formatOf(im.sizeS, im.sizeT, im.format);
        paletteStep = im.palettes > 1 ? (texture.big ? 512 : 32) : 0;
    }
};
std::vector<Sheet*> sheets;                            // by picture number

Sheet& sheetOf(const Image& im) {
    if (im.id >= sheets.size()) sheets.resize(im.id + 1);
    Sheet*& s = sheets[im.id];
    if (!s) { s = new Sheet; s->set(im); }
    return *s;
}
std::vector<Sheet*> nearSheets;                        // the same at half size, for the closer view
Sheet& nearSheetOf(const Image& im) {
    if (!(im.flags & plat::IMAGE_NEAR)) return sheetOf(im);
    if (im.id >= nearSheets.size()) nearSheets.resize(im.id + 1);
    Sheet*& s = nearSheets[im.id];
    if (!s) {
        const uint32_t at = im.offset + ((im.paletteBytes() + im.textureBytes() + 3) & ~3u);
        Image half;
        plat::read(at, &half, sizeof half);
        half.offset = at + sizeof half;
        s = new Sheet;
        s->set(half);
    }
    return *s;
}
bool ready(Sheet& s) {
    if (s.texture.texture >= 0) return true;
    if (s.data) return load(s.texture, s.data);
    std::vector<uint8_t> data(s.texture.paletteBytes + s.texture.textureBytes);
    plat::read(s.image.offset, data.data(), s.texture.paletteBytes + s.image.textureBytes());
    return load(s.texture, data.data());
}

enum SkinSize { SMALL, FULL, HALF };                   // 13 x 13; standing and walking at 32 x 32, for the menus; 16 x 16
struct Skin { Texture textures[3]; };
constexpr uint32_t SKIN_PALETTES = 36 * 32, SKIN_BYTES[3] = { 64 * 26 / 2, 64 * 32 / 2, 64 * 32 / 2 };
std::vector<Skin*> skins;
Texture* skinTexture(int number, SkinSize size) {
    if (number < 0) return nullptr;
    if (number >= static_cast<int>(skins.size())) skins.resize(number + 1);
    Skin*& s = skins[number];
    if (!s) {
        s = new Skin;
        for (int i = 0; i < 3; ++i) {
            s->textures[i].paletteBytes = SKIN_PALETTES;
            s->textures[i].textureBytes = SKIN_BYTES[i];
            s->textures[i].format = formatOf(3, 2, 3);
        }
    }
    Texture& t = s->textures[size];
    if (t.texture < 0) {
        uint32_t at = plat::skinOffset(number) + SKIN_PALETTES;
        for (int i = 0; i < size; ++i) at += SKIN_BYTES[i];
        std::vector<uint8_t> data(t.paletteBytes + t.textureBytes);
        plat::read(plat::skinOffset(number), data.data(), t.paletteBytes);
        plat::read(at, &data[t.paletteBytes], t.textureBytes);
        if (!load(t, data.data())) return nullptr;
    }
    return &t;
}

// --- Map pictures

enum Part { BACK, BACK_ANIMATION, FRONT, FRONT_ANIMATION, PLATFORMS, THUMB, NEAR };   // NEAR: the first five again, for the closer view
static_assert(NEAR + THUMB == MINIMAP);

struct Animation {                                     // 8x8 blocks that change
    std::vector<uint8_t> data;
    int blocks() const { return data.empty() ? 0 : data[0] | data[1] << 8; }
    const uint16_t* block(int i) const { return reinterpret_cast<const uint16_t*>(&data[4 + i * 10]); }
    const uint8_t* tile(int n) const { return &data[4 + ((blocks() * 10 + 3) & ~3) + n * 64]; }
};
struct Arena {                                         // the map being played or previewed
    int map = -1;
    bool near = false;                                 // 320 x 240 pixels instead of 256 x 192
    std::vector<uint8_t> front, rightData;
    Sheet frontSheet, frontRight;                      // near: 256 and 64 pixels
    int frontTop = 0;
    Animation backMoves, frontMoves;
    int backFrame = 0, frontFrame = 0;
    std::vector<uint8_t> platformData;
    std::vector<Sheet*> platforms;
} arena;
int platformMap = -1;                                  // whose platforms are loaded
bool platformNear;

Image plainImage(int w, int h, int texW, int texH, int rows, int s, int t) {
    Image im{};
    im.w = im.cellW = w; im.h = im.cellH = h;
    im.texW = texW; im.texH = texH;
    im.perRow = im.columns = 1;
    im.sizeS = s; im.sizeT = t;
    im.format = 4;
    im.palettes = 1;
    im.rows = rows;
    return im;
}
void loadPlatforms(int map, bool near) {
    if (platformMap == map && platformNear == near) return;
    platformNear = near;
    for (Sheet* s : arena.platforms) { drop(s->texture); delete s; }
    arena.platforms.clear();
    arena.platformData = unpack(plat::mapName(map), near ? NEAR + PLATFORMS : PLATFORMS);
    platformMap = map;
    const uint8_t* p = arena.platformData.data();
    uint32_t n;
    memcpy(&n, p, 4);
    p += 4;
    while (n--) {
        Image im;
        memcpy(&im, p, sizeof im);
        Sheet* s = new Sheet;
        s->set(im);
        s->data = p + sizeof im;
        arena.platforms.push_back(s);
        p += (sizeof im + im.paletteBytes() + im.textureBytes() + 3) & ~3u;
        if (im.flags & plat::IMAGE_BLOCKS) {
            s->blocks = reinterpret_cast<const uint16_t*>(p);
            p += (im.columns * ((im.w + 79) / 80) * ((im.h + 79) / 80) * 2 + 3) & ~3;
        }
    }
}

// Thumbnails: loaded while they are on the screen.
struct Small { int map = -1, part = 0; Sheet sheet; };
std::vector<Small*> smalls;
Sheet* smallPicture(int map, int part) {
    Small* free = nullptr;
    for (Small* s : smalls) {
        if (s->map == map && s->part == part) {
            if (!s->sheet.image.format) return nullptr;
            if (s->sheet.texture.texture >= 0) return &s->sheet;
            free = s;                                  // others needed its memory: load it again
            break;
        }
        if (s->sheet.texture.used + 2 < frame && (!free || s->sheet.texture.used < free->sheet.texture.used)) free = s;
    }
    if (!free) smalls.push_back(free = new Small);
    drop(free->sheet.texture);
    const std::vector<uint8_t> data = unpack(plat::mapName(map), part);
    free->map = map; free->part = part;
    free->sheet.texture.used = frame;
    if (data.empty()) { free->sheet.image = Image{}; return nullptr; }
    free->sheet.set(plainImage(160, 120, 64, 48, 48, 3, 3));
    return load(free->sheet.texture, data.data()) ? &free->sheet : nullptr;
}

// --- The backdrop: two bitmaps, one shown.

int bg, shownBackdrop;                                 // 0 or 1
const void* backdropKey;                               // what is in the shown one
int backdropMap = -1;
bool backdropPlayed;                                   // backdropMap was loaded for a match, not only to look at it
bool flipWanted, backdropDrawn;
bool bigShown, bigWanted;                              // the bitmap is 512 x 256, for an arena of 320 x 240 pixels
int scrollX, scrollY;                                  // DS pixels, big only
std::vector<uint8_t> newPalette;

uint16_t* bitmap(int which) { return BG_GFX + which * 0x8000; }

void putBackdrop(const uint8_t* data) {                // 256 colours, 256 x 192 pixels
    if (bigShown) {                                    // its memory is what is shown: black until the flip
        setBrightness(1, -16);
        shownBackdrop = 1;
    }
    bigWanted = false;
    const int hidden = 1 - shownBackdrop;
    copyOut(data + 512, reinterpret_cast<uint32_t>(bitmap(hidden)), 256 * 192);
    newPalette.assign(data, data + 512);
    flipWanted = true;
}
void putBigBackdrop(const uint8_t* data) {             // 320 x 240 pixels
    setBrightness(1, -16);
    DC_FlushRange(data + 512, 320 * 240);
    for (int y = 0; y < 240; ++y) dmaCopyWords(3, data + 512 + y * 320, bitmap(0) + y * 256, 320);
    newPalette.assign(data, data + 512);
    bigWanted = flipWanted = true;
}
void showImageBackdrop(Sheet& s) {
    if (backdropKey == &s) return;
    std::vector<uint8_t> data(512 + 256 * 192);
    plat::read(s.image.offset, data.data(), data.size());
    putBackdrop(data.data());
    backdropKey = &s;
    backdropMap = -1;
}
// A match begins, and the screen is black: load what it may show, so that nothing has to
// be fetched while it runs. The last ones win if the memory is too small.
bool wantedInMatch(const std::string& path) {
    static const char* const folders[] = { "/awards/", "/blocks/", "/eyecandy/", "/fonts/", "/hazards/", "/modeobjects/", "/powerups/", "/projectiles/",
                                           "menu_mode_large", "game_countdown", "score_", "menu/dialog", "menu_font_large", "menu_announcement", "menu_boxed_numbers" };
    if (path.find("_preview") != path.npos) return false;
    for (const char* f : folders) if (path.find(f) != path.npos) return true;
    return false;
}
bool preloadBig;
bool preloadNear;
void preload(const std::string& path, const Image& im) {
    if (!im.format || (im.textureBytes() > 12000) != preloadBig || (im.flags & plat::IMAGE_BACKDROP) || !wantedInMatch(path)) return;
    Sheet& s = preloadNear ? nearSheetOf(im) : sheetOf(im);
    if (textures.used() + s.texture.textureBytes + 80 * 1024 > TEXTURE_MEMORY) { ++stats.leftOut; return; }
    ready(s);
}
void loadFront(int map, bool near);
void loadForMatch(int map, bool near) {
    const bool was = dark;
    dark = true;
    for (Sheet* s : sheets) if (s) drop(s->texture);
    for (Sheet* s : nearSheets) if (s) drop(s->texture);
    // The front layer and some platforms (whole airships) need up to 60 KB in one piece: first of all
    loadFront(map, near);
    drop(arena.frontSheet.texture);
    drop(arena.frontRight.texture);
    if (!arena.front.empty()) {
        ready(arena.frontSheet);
        if (near) ready(arena.frontRight);
    }
    loadPlatforms(map, near);
    for (Sheet* s : arena.platforms) {
        drop(s->texture);
        if (textures.used() + s->texture.textureBytes < TEXTURE_MEMORY / 2) ready(*s);
    }
    preloadNear = near;
    preloadBig = false;
    plat::eachImage(preload);
    preloadBig = true;                                 // the few big ones, as far as there is room
    plat::eachImage(preload);
    dark = was;
}
void showMapBackdrop(int map, bool played, bool near) {
    static bool isNear;
    if (backdropMap == map && backdropPlayed == played && isNear == near) return;
    if (played) loadForMatch(map, near);
    backdropPlayed = played;
    if (backdropMap == map && isNear == near) return;
    isNear = near;
    const std::vector<uint8_t> data = unpack(plat::mapName(map), near ? NEAR + BACK : BACK);
    if (near) putBigBackdrop(data.data()); else putBackdrop(data.data());
    backdropMap = map;
    backdropKey = nullptr;
    arena.backMoves.data = unpack(plat::mapName(map), near ? NEAR + BACK_ANIMATION : BACK_ANIMATION);
    arena.backFrame = 0;
}
void loadFront(int map, bool near) {
    if (arena.map == map && arena.near == near) return;
    drop(arena.frontSheet.texture);
    drop(arena.frontRight.texture);
    arena.front = unpack(plat::mapName(map), near ? NEAR + FRONT : FRONT);
    arena.frontMoves.data = unpack(plat::mapName(map), near ? NEAR + FRONT_ANIMATION : FRONT_ANIMATION);
    arena.frontFrame = 0;
    arena.map = map;
    arena.near = near;
    if (arena.front.empty()) return;
    const uint16_t* h = reinterpret_cast<const uint16_t*>(arena.front.data());
    arena.frontTop = h[0];
    unsigned t = 0;
    while (8u << t < h[1]) ++t;
    // The picture's cell is the used stripe of the arena: 640 x (lines * 2.5), or near: 512 + 128 x (lines * 2)
    arena.frontSheet.set(near ? plainImage(512, h[1] * 2, 256, h[1], h[1], 5, t) : plainImage(640, h[1] * 5 / 2, 256, h[1], h[1], 5, t));
    arena.frontSheet.data = arena.front.data() + 4;
    if (!near) return;
    arena.frontRight.set(plainImage(128, h[1] * 2, 64, h[1], h[1], 3, t));
    // load() wants the palette right before the pixels
    arena.rightData.assign(arena.front.data() + 4, arena.front.data() + 4 + 512);
    arena.rightData.insert(arena.rightData.end(), arena.front.data() + 4 + 512 + 256 * h[1], arena.front.data() + 4 + 512 + 320 * h[1]);
    arena.frontRight.data = arena.rightData.data();
}

// Copies the blocks of the wanted animation frame, an eighth of them a call.
int movePart;
template <class Address> ITCM_CODE void moveBlocks(const Animation& a, int frameNumber, int part, Address address) {   // address(x, y, words to the next line)
    const int n = a.blocks(), from = n * part / 8, to = n * (part + 1) / 8;
    for (int i = from; i < to; ++i) {
        const uint16_t* b = a.block(i);
        const uint32_t* s = reinterpret_cast<const uint32_t*>(a.tile(b[1 + frameNumber]));
        int next = 64;
        uint32_t* d = address(b[0] & 255, b[0] >> 8, next);
        for (int y = 0; y < 8; ++y, d += next, s += 2) { d[0] = s[0]; d[1] = s[1]; }
    }
}
int animationFrame, frontPart = 8, backPart = 8;
void animate() {                                       // in the vertical blank
    if (plat::mapFrame != animationFrame) {
        // finish the last frame first, so no block is left behind
        animationFrame = plat::mapFrame;
        backPart = frontPart = 0;
    }
    if (backPart < 8 && backdropMap >= 0) {
        uint16_t* base = bitmap(bigShown ? 0 : shownBackdrop);
        moveBlocks(arena.backMoves, animationFrame, backPart++, [&](int x, int y, int& next) {
            if (bigShown) next = 128;
            return reinterpret_cast<uint32_t*>(base + y * 8 * next * 2 + x * 4);
        });
    }
    if (frontPart < 8) {
        if (arena.frontMoves.blocks() && arena.frontSheet.texture.texture >= 0 && arena.frontSheet.texture.used + 2 > frame) {
            vramSetBankA(VRAM_A_LCD); vramSetBankB(VRAM_B_LCD); vramSetBankC(VRAM_C_LCD);
            uint8_t* base = reinterpret_cast<uint8_t*>(0x06800000 + arena.frontSheet.texture.texture);
            uint8_t* right = reinterpret_cast<uint8_t*>(0x06800000 + std::max(0, arena.frontRight.texture.texture));
            const bool both = arena.near && arena.frontRight.texture.texture >= 0;
            static uint32_t nowhere[2];
            moveBlocks(arena.frontMoves, animationFrame, frontPart, [&](int x, int y, int& next) {
                if (x < 32) return reinterpret_cast<uint32_t*>(base + (y * 8 - arena.frontTop) * 256 + x * 8);
                next = both ? 16 : 0;
                return both ? reinterpret_cast<uint32_t*>(right + (y * 8 - arena.frontTop) * 64 + (x - 32) * 8) : nowhere;
            });
            vramSetBankA(VRAM_A_TEXTURE_SLOT0); vramSetBankB(VRAM_B_TEXTURE_SLOT1); vramSetBankC(VRAM_C_TEXTURE_SLOT2);
        }
        ++frontPart;
    }
}

// --- Rectangles

int depth;                                             // every rectangle is nearer than the one before
uint32_t lastTexture, lastPalette, lastAttributes;
unsigned blendId;

void attributes(uint8_t alpha) {
    unsigned a = (alpha * 31 + 127) / 255;
    if (!a) a = 1;
    // See-through rectangles only mix with each other if their numbers differ.
    const uint32_t v = 0xC0 | a << 16 | (a == 31 ? 0u : (blendId = blendId % 60 + 1) << 24);
    if (v == lastAttributes) return;
    lastAttributes = v;
    GFX_POLY_FORMAT = v;
    GFX_BEGIN = GL_QUADS;
}
inline void corner(int x, int y, int z) {
    GFX_VERTEX16 = (y << 16) | (x & 0xFFFF);
    GFX_VERTEX16 = z;
}
inline void cornerXY(int x, int y) { GFX_VERTEX_XY = (y << 16) | (x & 0xFFFF); }
inline void texel(int u, int v) { GFX_TEX_COORD = (v << 16) | (u & 0xFFFF); }

// One rectangle: corners in half pixels of the original (a DS pixel is 5), u, v in 1/16 texels.
inline void rawQuad(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1) {
    ++stats.quads;
    texel(u0, v0); corner(x0, y0, depth--);
    texel(u0, v1); cornerXY(x0, y1);
    texel(u1, v1); cornerXY(x1, y1);
    texel(u1, v0); cornerXY(x1, y0);
}
inline void quad(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1) {
    rawQuad(x0 * 2, y0 * 2, x1 * 2, y1 * 2, u0, v0, u1, v1);
}
void use(Texture& t, uint32_t paletteOffset) {
    t.used = frame;
    const uint32_t format = t.format | t.texture >> 3, pal = (t.palette + paletteOffset) >> 4;
    if (format != lastTexture) GFX_TEX_FORMAT = lastTexture = format;
    if (pal != lastPalette) GFX_PAL_FORMAT = lastPalette = pal;
}

// Sheets that are one big cell are cut anywhere. A cut that starts or ends within a texel
// leaves that one out: it is mixed with the neighbouring picture.
inline void inside(int& a, int& b) {
    const int from = (a + 13) & ~15, to = (b + 2) & ~15;
    if (to - from >= 16) { a = from; b = to; }
}

ITCM_CODE void drawSheet(Sheet& s, const SDL_Rect& from, const SDL_Rect& to, uint8_t alpha, int cellOffset = 0) {
    const Image& im = s.image;
    s.texture.used = frame;
    if (!ready(s)) return;
    attributes(alpha);
    int column = from.x * s.perCellX >> 16, row = from.y * s.perCellY >> 16;
    const bool scaled = from.w != to.w || from.h != to.h;
    int fromX = from.x - column * im.cellW, fromY = from.y - row * im.cellH;
    if (fromX + from.w <= im.cellW && fromY + from.h <= im.cellH) {   // almost always: inside of one cell
        const int cell = row * im.columns + column + cellOffset;
        const int line = im.perRow == 1 ? cell : cell / im.perRow, place = cell - line * im.perRow;
        const int u = place * im.texW * 16, v = line * im.texH * 16;
        use(s.texture, s.paletteStep * cell);
        if (im.flags & plat::IMAGE_FONT) {             // letters: whole DS pixels, texel by texel
            const int x = (to.x * 2 + 2) / 5 * 5, y = (to.y * 2 + 2) / 5 * 5, w = std::min((from.w * 2 + 4) / 5, static_cast<int>(im.texW));
            rawQuad(x, y, x + w * 5, y + im.texH * 5, u, v, u + w * 16, v + im.texH * 16);
            return;
        }
        int u0 = fromX * s.toTexelX >> 16, v0 = fromY * s.toTexelY >> 16;
        int u1 = (fromX + from.w) * s.toTexelX >> 16, v1 = (fromY + from.h) * s.toTexelY >> 16;
        if (im.cellW > 64) inside(u0, u1);
        if (im.cellH > 64) inside(v0, v1);
        quad(to.x, to.y, to.x + to.w, to.y + to.h, u + u0, v + v0, u + u1, v + v1);
        return;
    }
    for (int y = 0; y < from.h; ++row, fromY = 0) {
        const int h = std::min(im.cellH - fromY, from.h - y);
        int startX = fromX;
        for (int x = 0, c = column; x < from.w; ++c, startX = 0) {
            const int w = std::min(im.cellW - startX, from.w - x);
            const int cell = row * im.columns + c, line = cell / im.perRow, place = cell - line * im.perRow;
            const int u = place * im.texW * 16, v = line * im.texH * 16;
            use(s.texture, s.paletteStep * cell);
            int x0 = x, x1 = x + w, y0 = y, y1 = y + h;
            if (scaled) { x0 = x0 * to.w / from.w; x1 = x1 * to.w / from.w; y0 = y0 * to.h / from.h; y1 = y1 * to.h / from.h; }
            quad(to.x + x0, to.y + y0, to.x + x1, to.y + y1, u + (startX * s.toTexelX >> 16), v + (fromY * s.toTexelY >> 16),
                 u + ((startX + w) * s.toTexelX >> 16), v + ((fromY + h) * s.toTexelY >> 16));
            x += w;
        }
        y += h;
    }
}

void onBlank() { blanks = blanks + 1; }

void startFrame() {
    depth = 4000;
    lastTexture = lastPalette = lastAttributes = ~0u;
}
} // namespace

void initVideo() {
    videoSetMode(MODE_3_3D);
    lcdMainOnTop();
    vramSetBankD(VRAM_D_MAIN_BG_0x06000000);
    setBackdropColor(0);
    bg = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    bgSetPriority(bg, 3);
    memset(bitmap(0), 0, 128 * 1024);
    REG_BG0CNT = (REG_BG0CNT & ~3) | 1;
    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG0 | BLEND_DST_BG3 | BLEND_DST_BACKDROP;

    glInit();
    glEnable(GL_TEXTURE_2D | GL_BLEND);
    glClearColor(0, 0, 0, 0);
    glClearPolyID(63);
    glClearDepth(GL_MAX_DEPTH);
    glViewport(0, 0, 255, 191);
    // Vertices are half pixels of the original as raw 4.12 numbers.
    glMatrixMode(GL_PROJECTION);
    m4x4 m{};
    m.m[0] = 26214;                                    // 2 * 4096 / 1280
    m.m[5] = -34953;                                   // -2 * 4096 / 960
    m.m[10] = 4096;
    m.m[12] = -4096;
    m.m[13] = 4096;
    m.m[15] = 4096;
    glLoadMatrix4x4(&m);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glColor3b(255, 255, 255);

    irqSet(IRQ_VBLANK, onBlank);
    irqEnable(IRQ_VBLANK);
    dark = true;
    closeMemory();
    startFrame();
}

int shownMap() { return backdropMap; }
void waitBlank() {
    const uint32_t before = blanks;
    while (blanks == before) threadWaitForVBlank();
    showLower();
}
} // namespace ds

namespace plat {
using namespace ds;

ITCM_CODE void showSource(const Source& src, const SDL_Rect& from, const SDL_Rect& to, uint8_t alpha) {
    if (skipDrawing) return;
    switch (src.kind) {
    case Source::File: {
        const Image& im = *src.image;
        if (im.flags & IMAGE_SOLID) { showFill(to, im.solid, alpha); return; }
        Sheet& s = sheetOf(im);
        if (im.flags & IMAGE_BACKDROP) { backdropDrawn = true; showImageBackdrop(s); return; }
        const bool near = im.flags & IMAGE_NEAR && (to.w > from.w || to.h > from.h);
        if (im.format) drawSheet(near ? nearSheetOf(im) : s, from, to, alpha);
        return;
    }
    case Source::Skin: {
        const bool full = to.w > from.w * 3 / 2 && src.frame < 2, half = !full && (to.w > from.w || to.h > from.h);
        Texture* t = skinTexture(src.skin, full ? FULL : half ? HALF : SMALL);
        if (!t) return;
        attributes(alpha);
        const int state = from.x >> 5, x = from.x & 31;
        use(*t, (src.team * 9 + state) * 32);
        if (full) {
            int u0 = src.frame * 32 * 16 + x * 16, u1 = u0 + from.w * 16;
            if (src.flip) std::swap(u0, u1);
            quad(to.x, to.y, to.x + to.w, to.y + to.h, u0, from.y * 16, u1, (from.y + from.h) * 16);
            return;
        }
        if (half) {
            const int u = (src.frame & 3) * 16 * 16, v = (src.frame >> 2) * 16 * 16;
            int u0 = x * 8, u1 = (x + from.w) * 8;
            if (src.flip) { u0 = 16 * 16 - 1 - u0; u1 = 16 * 16 - 1 - u1; }
            quad(to.x, to.y, to.x + to.w, to.y + to.h, u + u0, v + from.y * 8, u + u1, v + (from.y + from.h) * 8);
            return;
        }
        // 32 pixels are 13 texels: 6.5 sixteenths a pixel
        const int u = (src.frame & 3) * 13 * 16, v = (src.frame >> 2) * 13 * 16;
        int u0 = x * 13 / 2, u1 = (x + from.w) * 13 / 2;
        if (src.flip) { u0 = 13 * 16 - 1 - u0; u1 = 13 * 16 - 1 - u1; }
        quad(to.x, to.y, to.x + to.w, to.y + to.h, u + u0, v + from.y * 13 / 2, u + u1, v + (from.y + from.h) * 13 / 2);
        return;
    }
    case Source::MapBack:
        backdropDrawn = true;
        showMapBackdrop(src.map, true, to.w > from.w);
        scrollX = (2 - to.x * 2) / 5;                  // the place of its corner, in DS pixels
        scrollY = (2 - to.y * 2) / 5;
        return;
    case Source::MapPreviewBack:                       // the menus show the arena itself, the whole screen
        backdropDrawn = true;
        showMapBackdrop(src.map, false, false);
        return;
    case Source::MapPreviewFront:
        loadFront(src.map, false);
        if (!arena.front.empty()) drawSheet(arena.frontSheet, { 0, 0, 640, arena.frontSheet.image.h }, { 0, arena.frontTop * 5 / 2, 640, arena.frontSheet.image.h }, alpha);
        return;
    case Source::MapFront: {
        const bool near = to.w > from.w;
        loadFront(src.map, near);
        if (arena.front.empty()) return;
        if (near) {                                    // two textures; the view is 5:4
            const int y0 = std::max(from.y, arena.frontTop * 2), y1 = std::min(from.y + from.h, arena.frontTop * 2 + arena.frontSheet.image.h);
            const auto side = [&](Sheet& s, int left, int width) {
                const int x0 = std::max(from.x, left), x1 = std::min(from.x + from.w, left + width);
                if (x0 >= x1 || y0 >= y1) return;
                const int x = to.x + (x0 - from.x) * 5 / 4, y = to.y + (y0 - from.y) * 5 / 4;
                drawSheet(s, { x0 - left, y0 - arena.frontTop * 2, x1 - x0, y1 - y0 },
                          { x, y, to.x + (x1 - from.x) * 5 / 4 - x, to.y + (y1 - from.y) * 5 / 4 - y }, alpha);
            };
            side(arena.frontSheet, 0, 512);
            side(arena.frontRight, 512, 128);
            return;
        }
        const int top = arena.frontTop * 5 / 2, height = arena.frontSheet.image.h;
        SDL_Rect f = from, t = to;                     // the part of the used stripe
        if (f.y < top) { t.y += top - f.y; f.h -= top - f.y; f.y = top; }
        f.y -= top;
        f.h = std::min(f.h, height - f.y);
        if (f.h <= 0) return;
        t.h = f.h;
        drawSheet(arena.frontSheet, f, t, alpha);
        return;
    }
    case Source::Platform: {
        loadPlatforms(src.map, !src.half && to.w > from.w);
        if (src.platform >= static_cast<int>(arena.platforms.size())) return;
        Sheet& s = *arena.platforms[src.platform];
        SDL_Rect f = from;
        if (src.half) { f.x *= 2; f.y *= 2; f.w *= 2; f.h *= 2; }
        const int frameNumber = s.image.columns > 1 ? mapFrame : 0;
        if (s.blocks) {
            // `f` is all of the platform, but for what lies outside of the screen anyway
            const int cols = (s.image.w + 79) / 80, lines = (s.image.h + 79) / 80;
            const uint16_t* block = s.blocks + frameNumber * cols * lines;
            const int across = std::max(1, static_cast<int>(f.w)), left = to.x - f.x * to.w / across, top = to.y - f.y * to.w / across;
            const auto place = [&](int v) { return v * to.w / across; };
            for (int y = 0; y < lines; ++y)
                for (int x = 0; x < cols; ++x, ++block) {
                    if (*block == 65535) continue;
                    const SDL_Rect r{ left + place(x * 80), top + place(y * 80), place(80), place(80) };
                    if (r.x >= SCREEN_W || r.y >= SCREEN_H || r.x + r.w <= 0 || r.y + r.h <= 0) continue;
                    drawSheet(s, { 0, 0, 80, 80 }, r, alpha, *block);
                }
            return;
        }
        drawSheet(s, f, to, alpha, frameNumber);
        return;
    }
    case Source::MapThumb: {
        if (Sheet* s = smallPicture(src.map, THUMB)) drawSheet(*s, from, to, alpha);
        return;
    }
    default: return;
    }
}

void showFill(const SDL_Rect& to, Uint32 rgb, uint8_t alpha) {
    if (skipDrawing || !alpha) return;
    if (alpha == 255 && to.x <= 0 && to.y <= 0 && to.w >= SCREEN_W && to.h >= SCREEN_H && depth == 4000) {
        backdropDrawn = false;                         // a cleared screen: the hardware does that
        if (!rgb) return;
    }
    attributes(alpha);
    if (lastTexture) GFX_TEX_FORMAT = lastTexture = 0;
    GFX_COLOR = RGB15(rgb >> 19 & 31, rgb >> 11 & 31, rgb >> 3 & 31);
    const int x0 = std::max(to.x, -1000), y0 = std::max(to.y, -1000), x1 = std::min(to.x + to.w, 2000), y1 = std::min(to.y + to.h, 2000);
    quad(x0, y0, x1, y1, 0, 0, 0, 0);
    GFX_COLOR = RGB15(31, 31, 31);
}

void showFrame() {
    if (!skipDrawing) glFlush(GL_TRANS_MANUALSORT);
    audioFrame();
    const uint32_t before = blanks;
    while (blanks == before) threadWaitForVBlank();
    dark = false;
    if (!skipDrawing) {
        if (flipWanted) {
            flipWanted = false;
            if (bigWanted != bigShown) {
                bigShown = bigWanted;
                bg = bgInit(3, BgType_Bmp8, bigShown ? BgSize_B8_512x256 : BgSize_B8_256x256, 0, 0);
                bgSetPriority(bg, 3);
            }
            if (!bigShown) {
                shownBackdrop = 1 - shownBackdrop;
                bgSetMapBase(bg, shownBackdrop * 4);
            }
            bgSetScroll(bg, 0, 0);
            bgUpdate();
            setBrightness(1, 0);
            DC_FlushRange(newPalette.data(), 512);
            dmaCopyWords(3, newPalette.data(), BG_PALETTE, 512);
        }
        if (bigShown) { bgSetScroll(bg, scrollX, scrollY); bgUpdate(); }
        if (backdropDrawn) bgShow(bg); else bgHide(bg);
        backdropDrawn = false;
        animate();
        ++frame;
        startFrame();
    }
    showLower();
}
}
