#include "host/Host.hpp"
#include "plat/Files.hpp"
#include "plat/Link.hpp"
#include "plat/Sound.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace host {
namespace {
FILE* pack;
FILE* rawFile;
struct Raw { long long at; int w, h; std::vector<uint32_t> px; };
std::vector<Raw> raws;                                 // pictures, then skins
int pictureCount;
std::vector<uint8_t> palette;                          // 3 bytes a colour; row 0: colour to replace
int paletteWidth;
std::vector<uint8_t> settings;

const Raw& raw(int n) {
    Raw& r = raws.at(n);
    if (r.px.empty()) {
        r.px.resize(static_cast<size_t>(r.w) * r.h);
        _fseeki64(rawFile, r.at, SEEK_SET);
        fread(r.px.data(), 4, r.px.size(), rawFile);
    }
    return r;
}
uint32_t recolour(uint32_t c, int row) {
    for (int i = 0; i < paletteWidth; ++i) {
        const uint8_t* key = &palette[i * 3];
        if (key[0] == (c & 255) && key[1] == (c >> 8 & 255) && key[2] == (c >> 16 & 255)) {
            const uint8_t* to = &palette[(row * paletteWidth + i) * 3];
            return 0xFF000000u | to[2] << 16 | to[1] << 8 | to[0];
        }
    }
    return c;
}
void put(int x, int y, uint32_t c, int alpha) {
    if (x < 0 || y < 0 || x >= plat::SCREEN_W || y >= plat::SCREEN_H) return;
    uint32_t& d = screen[y * plat::SCREEN_W + x];
    if (alpha == 255) { d = c; return; }
    uint32_t out = 0xFF000000u;
    for (int s = 0; s < 24; s += 8) out |= (((c >> s & 255) * alpha + (d >> s & 255) * (255 - alpha)) / 255) << s;
    d = out;
}
} // namespace

bool rendering = false, recording = false;
uint32_t screen[plat::SCREEN_W * plat::SCREEN_H];
Load load, worst;
std::vector<std::set<Cut>> cuts;

void open(const char* folder) {
    pack = fopen((std::string(folder) + "/data.pak").c_str(), "rb");
    if (!pack || !plat::openPack()) plat::fatal("no data.pak");
    rawFile = fopen((std::string(folder) + "/raw.bin").c_str(), "rb");
    if (!rawFile) return;
    uint32_t h[3];
    fread(h, 4, 3, rawFile);
    pictureCount = h[0];
    paletteWidth = h[2];
    palette.resize(37 * 3 * paletteWidth + 3);
    fread(palette.data(), 1, 37 * 3 * paletteWidth, rawFile);
    long long at = 12 + 37 * 3 * paletteWidth;
    at = (at + 3) & ~3ll;
    raws.resize(h[0] + h[1]);
    for (Raw& r : raws) {
        _fseeki64(rawFile, at, SEEK_SET);
        fread(&r.w, 4, 2, rawFile);
        r.at = at + 8;
        at += 8 + 4ll * r.w * r.h;
    }
    cuts.resize(pictureCount);
}
void clearScreen() { std::fill(std::begin(screen), std::end(screen), 0xFF000000u); }

void savePicture(const char* file, const uint32_t* px, int w, int h) {
    FILE* f = fopen(file, "wb");
    if (!f) return;
    const uint32_t size = 54 + w * h * 4;
    uint8_t head[54] = { 'B', 'M' };
    const auto put32 = [&](int at, uint32_t v) { memcpy(head + at, &v, 4); };
    put32(2, size); put32(10, 54); put32(14, 40); put32(18, w); put32(22, -h); put32(26, 1 | 32 << 16);
    fwrite(head, 1, 54, f);
    for (int i = 0; i < w * h; ++i) {
        const uint32_t c = px[i], bgr = (c & 0xFF00FF00) | (c & 255) << 16 | (c >> 16 & 255);
        fwrite(&bgr, 4, 1, f);
    }
    fclose(f);
}
} // namespace host

namespace plat {
using namespace host;
bool read(uint32_t offset, void* to, uint32_t size) {
    fseek(pack, offset, SEEK_SET);
    return fread(to, 1, size, pack) == size;
}
bool loadSettings(std::vector<uint8_t>& out) { out = settings; return !out.empty(); }
bool saveSettings(const std::vector<uint8_t>& data) { settings = data; return true; }
void fatal(const char* message) { fprintf(stderr, "FATAL: %s\n", message); fflush(stdout); _Exit(3); }

void showSource(const Source& src, const SDL_Rect& from, const SDL_Rect& to, uint8_t alpha) {
    ++host::load.quads;
    host::load.pixels += to.w * to.h;
    if (recording && src.kind == Source::File)
        cuts[src.image->id].insert({ static_cast<int16_t>(from.x), static_cast<int16_t>(from.y), static_cast<int16_t>(from.w), static_cast<int16_t>(from.h) });
    if (!rendering) return;
    if (src.kind != Source::File && src.kind != Source::Skin) return;
    const Raw& r = raw(src.kind == Source::File ? src.image->id : pictureCount + src.skin);
    for (int y = 0; y < to.h; ++y)
        for (int x = 0; x < to.w; ++x) {
            const int sx = from.x + x * from.w / to.w, sy = from.y + y * from.h / to.h;
            uint32_t c;
            if (src.kind == Source::Skin) {
                const int column = sx & 31, state = sx >> 5;
                c = r.px[sy * r.w + src.frame * 32 + (src.flip ? 31 - column : column)];
                if (c >> 24) c = recolour(c, 1 + src.team * 9 + state);
            } else c = r.px[sy * r.w + sx];
            if (c >> 24) put(to.x + x, to.y + y, c, alpha);
        }
}
void showFill(const SDL_Rect& to, Uint32 rgb, uint8_t alpha) {
    ++host::load.fills;
    if (!rendering) return;
    const uint32_t c = 0xFF000000u | (rgb & 255) << 16 | (rgb & 0xFF00) | rgb >> 16;
    for (int y = std::max(0, to.y); y < std::min(SCREEN_H, to.y + to.h); ++y)
        for (int x = std::max(0, to.x); x < std::min(SCREEN_W, to.x + to.w); ++x) put(x, y, c, alpha);
}
void showFrame() {
    worst.quads = std::max(worst.quads, host::load.quads);
    host::load = {};
}

// Silence, but effects have a length so that "is it still playing" behaves.
int sound(std::string_view path) {
    static std::vector<std::string> names;
    FileInfo f;
    if (!find(path, f)) return -1;
    for (size_t i = 0; i < names.size(); ++i) if (names[i] == path) return static_cast<int>(i);
    names.emplace_back(path);
    return static_cast<int>(names.size()) - 1;
}
void preloadSounds() {}
void playSound(int, int) {}
void stopSound(int) {}
bool soundPlaying(int) { return false; }
void stopSounds() {}
void soundVolume(int) {}
void playMusic(std::string_view, bool) {}
void stopMusic() {}
void pauseMusic(bool) {}
bool musicPlaying() { return true; }
void musicVolume(int) {}
bool musicEnded() { return false; }

static bool link;
void requestLink() { link = true; }
bool linkRequested() { const bool l = link; link = false; return l; }
}
