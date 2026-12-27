#include "plat/Draw.hpp"
#include "plat/Files.hpp"
#include <algorithm>
#include <map>
#include <string>

#ifdef __NDS__
#include <nds/ndstypes.h>
#define FAST ITCM_CODE
#else
#define FAST
#endif

namespace plat {
int mapFrame = 0;

static std::map<std::string, Image, std::less<>> loaded;
const Image* image(std::string_view path) {
    if (auto it = loaded.find(path); it != loaded.end()) return &it->second;
    FileInfo f;
    Image im;
    if (!find(path, f) || f.size < sizeof im || !read(f.offset, &im, sizeof im)) return nullptr;
    im.offset = f.offset + sizeof im;
    return &loaded.emplace(path, im).first->second;
}
void eachImage(void (*what)(const std::string&, const Image&)) { for (const auto& [path, im] : loaded) what(path, im); }

static std::vector<uint32_t> skinOffsets;
int skinNumber(std::string_view path) {
    uint16_t n;
    FileInfo f;
    if (!find(path, f) || f.size <= 2 || !read(f.offset, &n, 2)) return -1;
    if (skinOffsets.size() <= n) skinOffsets.resize(n + 1);
    skinOffsets[n] = f.offset + 4;
    return n;
}
uint32_t skinOffset(int number) { return skinOffsets[number]; }

// The pictures of the maps are files next to them. The number stands for the file name.
static std::vector<std::string>& mapNames() { static std::vector<std::string> names; return names; }
int mapNumber(std::string_view path) {
    auto& names = mapNames();
    for (size_t i = 0; i < names.size(); ++i) if (names[i] == path) return static_cast<int>(i);
    names.emplace_back(path);
    return static_cast<int>(names.size()) - 1;
}
const std::string& mapName(int number) { return mapNames()[number]; }

namespace {
struct Drawn { Source src; SDL_Rect from, to; Uint32 rgb; uint8_t alpha; };
std::vector<Drawn> drawn;                              // this frame, or the one that is repeated
bool repeating, fresh = true;

void note(const Drawn& d) {
    if (repeating) return;
    if (fresh) { drawn.clear(); fresh = false; }
    drawn.push_back(d);
}
SDL_Rect window;
bool windowed;
// Only for pictures that are drawn at their own size.
bool cutToWindow(SDL_Rect& from, SDL_Rect& to) {
    if (!windowed || from.w != to.w || from.h != to.h) return true;
    const int left = std::max(0, window.x - to.x), above = std::max(0, window.y - to.y);
    from.x += left; to.x += left; from.y += above; to.y += above;
    to.w = std::min(to.w - left, window.x + window.w - to.x);
    to.h = std::min(to.h - above, window.y + window.h - to.y);
    from.w = to.w; from.h = to.h;
    return to.w > 0 && to.h > 0;
}
struct { int times = 1, of = 1, left = 0, top = 0; } view;
// Rounded to the nearest: down would put half of the pictures a DS pixel beside the background.
int scaled(int v) {
    if (view.times == view.of) return v;
    v = v * view.times * 2 + view.of;
    const int d = view.of * 2;
    return v >= 0 ? v / d : -((d - 1 - v) / d);
}
void toView(SDL_Rect& r) {
    const int x = scaled(r.x - view.left), y = scaled(r.y - view.top);
    r.w = scaled(r.x + r.w - view.left) - x; r.h = scaled(r.y + r.h - view.top) - y;
    r.x = x; r.y = y;
}
FAST void drawSource(const Source& src, SDL_Rect from, SDL_Rect to, uint8_t alpha) {
    if (!cutToWindow(from, to)) return;
    if (view.times != view.of || view.left || view.top) {
        toView(to);
        if (to.x >= SCREEN_W || to.y >= SCREEN_H || to.x + to.w <= 0 || to.y + to.h <= 0) return;
    }
    note({ src, from, to, 0, alpha });
    showSource(src, from, to, alpha);
}
// Cuts the part of `from` (and the matching part of the target) that is outside a w x h picture.
bool clip(SDL_Rect& from, int& x, int& y, int w, int h) {
    if (from.x < 0) { from.w += from.x; x -= from.x; from.x = 0; }
    if (from.y < 0) { from.h += from.y; y -= from.y; from.y = 0; }
    from.w = std::min(from.w, w - from.x);
    from.h = std::min(from.h, h - from.y);
    return from.w > 0 && from.h > 0;
}
bool clipTarget(SDL_Rect& from, int& x, int& y, int w, int h) {
    if (x < 0) { from.x -= x; from.w += x; x = 0; }
    if (y < 0) { from.y -= y; from.h += y; y = 0; }
    from.w = std::min(from.w, w - x);
    from.h = std::min(from.h, h - y);
    return from.w > 0 && from.h > 0;
}
bool covers(const Blit& a, const Blit& b) {
    return b.x >= a.x && b.y >= a.y && b.x + b.from.w <= a.x + a.from.w && b.y + b.from.h <= a.y + a.from.h;
}
} // namespace

FAST void blit(const Picture& src, const SDL_Rect* part, Picture& dst, int x, int y) {
    SDL_Rect from = part ? *part : SDL_Rect{ 0, 0, src.w, src.h };
    if (!clip(from, x, y, src.w, src.h)) return;
    if (src.list) {                                    // replay what was drawn into it
        if (!dst.screen && dst.list) {                 // repainted (animated tiles): forget what was there
            const Blit area{ {}, { 0, 0, from.w, from.h }, static_cast<int16_t>(x), static_cast<int16_t>(y), 255 };
            std::erase_if(*dst.list, [&](const Blit& b) { return covers(area, b); });
        }
        if (src.filled && dst.screen) drawFill({ x, y, from.w, from.h }, src.fill, src.alpha);
#ifndef __NDS__
        if (src.under.kind != Source::Nothing && dst.screen) {
            const SDL_Rect& u = src.underFrom;
            drawSource(src.under, { u.x + from.x * u.w / src.w, u.y + from.y * u.h / src.h, from.w * u.w / src.w, from.h * u.h / src.h }, { x, y, from.w, from.h }, src.alpha);
        }
#endif
        for (const Blit& b : *src.list) {
            SDL_Rect f = b.from;
            int bx = b.x - from.x, by = b.y - from.y;
            if (!clipTarget(f, bx, by, from.w, from.h)) continue;
            Picture one;
            one.w = b.from.x + b.from.w; one.h = b.from.y + b.from.h;
            one.src = b.src; one.alpha = static_cast<uint8_t>(b.alpha * src.alpha / 255);
            blit(one, &f, dst, x + bx, y + by);
        }
        return;
    }
    if (dst.screen) {
        if (x >= SCREEN_W || y >= SCREEN_H || x + from.w <= 0 || y + from.h <= 0) return;
        drawSource(src.src, from, { x, y, from.w, from.h }, src.alpha);
        return;
    }
    if (!clipTarget(from, x, y, dst.w, dst.h)) return;
    if (!dst.list) {
        dst.list = std::make_unique<std::vector<Blit>>();
        if (dst.src.kind != Source::Nothing)           // a picture file that is drawn over
            dst.list->push_back({ dst.src, { 0, 0, dst.w, dst.h }, 0, 0, 255 });
    }
    dst.list->push_back({ src.src, from, static_cast<int16_t>(x), static_cast<int16_t>(y), src.alpha });
}

void blitScaled(const Picture& src, const SDL_Rect& from, Picture& dst, const SDL_Rect& to) {
    if (dst.screen && !src.list && to.w > 0 && to.h > 0) drawSource(src.src, from, to, src.alpha);
#ifndef __NDS__
    if (!dst.screen && !src.list && to.w == dst.w && to.h == dst.h) {
        dst.list = std::make_unique<std::vector<Blit>>();
        dst.under = src.src;
        dst.underFrom = from;
    }
#endif
}

void drawFill(const SDL_Rect& to, Uint32 rgb, uint8_t alpha) {
    note({ {}, {}, to, rgb, alpha });
    showFill(to, rgb, alpha);
}
void setWindow(const SDL_Rect* w) {
    windowed = w;
    if (w) window = *w;
}
void setView(int times, int of, int left, int top) { view = { times, of, left, top }; }
bool viewSet() { return view.times != view.of || view.left || view.top; }
NoView::NoView() : times(view.times), of(view.of), left(view.left), top(view.top) { view = {}; }
NoView::~NoView() { view = { times, of, left, top }; }
int viewX(int x) { return scaled(x - view.left); }
int viewY(int y) { return scaled(y - view.top); }
void repeatFrame() {
    repeating = true;
    for (const Drawn& d : drawn)
        if (d.src.kind == Source::Nothing) showFill(d.to, d.rgb, d.alpha);
        else showSource(d.src, d.from, d.to, d.alpha);
}
void present() {
    showFrame();
    repeating = false;
    fresh = true;
}

void drawDarkness(const std::vector<Light>& world) {
    constexpr int BAND = 5;                            // two DS lines
    std::vector<Light> lights = world;
    for (Light& l : lights) l = { viewX(l.x), viewY(l.y), l.radius * view.times / view.of };
    const int around = SCREEN_W * view.times / view.of;
    for (int y = 0; y < SCREEN_H; y += BAND) {
        // The lit stretches of this band, sorted; the rest is black.
        std::vector<std::pair<int, int>> lit;
        for (const Light& l : lights) {
            const int dy = y + BAND / 2 - l.y;
            if (dy * dy >= l.radius * l.radius) continue;
            int half = 0;
            while ((half + 1) * (half + 1) + dy * dy <= l.radius * l.radius) ++half;
            for (int wrap = -around; wrap <= around; wrap += around)
                if (l.x + wrap + half > 0 && l.x + wrap - half < SCREEN_W) lit.push_back({ l.x + wrap - half, l.x + wrap + half });
        }
        std::sort(lit.begin(), lit.end());
        int x = 0;
        for (const auto& [from, to] : lit) {
            if (from > x) drawFill({ x, y, from - x, BAND }, 0, 255);
            x = std::max(x, to);
        }
        if (x < SCREEN_W) drawFill({ x, y, SCREEN_W - x, BAND }, 0, 255);
    }
}
}

Uint32 SDL_MapRGB(const SDL_PixelFormat*, Uint8 r, Uint8 g, Uint8 b) { return r << 16 | g << 8 | b; }
int SDL_SetColorKey(SDL_Surface*, int, Uint32) { return 0; }
int SDL_FillRect(SDL_Surface* dst, const SDL_Rect* rect, Uint32 color) {
    const SDL_Rect all{ 0, 0, dst->w, dst->h }, r = rect ? *rect : all;
    if (dst->screen) { plat::drawFill(r, color, 255); return 0; }
    if (!dst->list) dst->list = std::make_unique<std::vector<plat::Blit>>();
    const plat::Blit area{ {}, { 0, 0, r.w, r.h }, static_cast<int16_t>(r.x), static_cast<int16_t>(r.y), 255 };
    std::erase_if(*dst->list, [&](const plat::Blit& b) { return plat::covers(area, b); });
    if (!rect) { dst->filled = color != 0xFF00FF; dst->fill = color; }   // magenta: transparent
    return 0;
}
