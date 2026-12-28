// Draws with OpenGL ES 3. The game's 640 x 480 go into a picture of their own, some times as large
// so that a scaled world map stays sharp; it is then scaled to the screen in one step.
#include "android/Android.hpp"
#include "ui/Cells.h"
#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <zlib.h>

namespace droid {
bool skipping;
unsigned drawCalls, quadsDrawn, uploads;
namespace {
struct Vertex { float x, y, u, v; uint32_t colour; };
struct Texture { GLuint id = 0; int w = 0, h = 0; bool solid = false; };   // solid: nothing to see through

GLuint program, buffer, array, gameTexture, gameTarget;
GLint placeAt, roundAt;
int gameScale = 2;                                     // of the game's picture
int screenW = 1, screenH = 1;
float unitScale = 1;
Texture white;
std::vector<Vertex> batch;
GLuint batchTexture;
bool toGame, batchRound, batchSolid;

std::map<uint32_t, Texture> pictures, skins;           // by plat::Image::id; by skin * 4 + team
struct Letters { Texture shades; std::vector<uint16_t> at; std::vector<uint8_t> width; int height = 0; } fonts[2];
Texture icons;
std::vector<uint16_t> iconStarts;
int paletteWidth;
std::vector<uint8_t> palette;                          // 37 rows of colours, 3 bytes each; row 0: what is replaced
constexpr int LETTER_SIZE = 2;                         // tools/assets/pack.py

const char* const VERTEX = R"(#version 300 es
uniform vec4 place;
layout(location = 0) in vec2 at;
layout(location = 1) in vec2 from;
layout(location = 2) in vec4 tint;
out highp vec2 uv;
out lowp vec4 colour;
void main() { gl_Position = vec4(at * place.xy + place.zw, 0.0, 1.0); uv = from; colour = tint; })";
const char* const FRAGMENT = R"(#version 300 es
precision mediump float;
uniform sampler2D picture;
uniform bool roundShape;
in highp vec2 uv;
in lowp vec4 colour;
out vec4 result;
void main() {
    if (roundShape) {
        highp float d = length(uv);
        result = vec4(colour.rgb, colour.a * clamp((1.0 - d) / fwidth(d) + 0.5, 0.0, 1.0));
    } else result = texture(picture, uv) * colour;
})";

GLuint shader(GLenum kind, const char* source) {
    const GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &source, nullptr);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char text[512];
        glGetShaderInfoLog(s, sizeof text, nullptr, text);
        plat::fatal(text);
    }
    return s;
}
Texture upload(const uint32_t* px, int w, int h, bool smooth = false) {
    Texture t{ 0, w, h };
    t.solid = px && std::all_of(px, px + static_cast<size_t>(w) * h, [](uint32_t c) { return c >> 24 == 255; });
    ++uploads;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    const GLint how = smooth ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, how);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, how);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
// A picture of the pack behind its plat::Image: number of colours, packed size, deflated colours and pixels.
std::vector<uint32_t> unpack(uint32_t offset, int w, int h) {
    uint32_t head[2];
    std::vector<uint32_t> out(static_cast<size_t>(w) * h);
    if (out.empty() || !plat::read(offset, head, 8)) return out;
    std::vector<uint8_t> packed(head[1]);
    const size_t count = out.size();
    std::vector<uint8_t> raw(head[0] ? head[0] * 4 + count : count * 4);
    uLongf n = raw.size();
    if (!plat::read(offset + 8, packed.data(), packed.size()) || uncompress(raw.data(), &n, packed.data(), packed.size()) != Z_OK || n != raw.size()) return out;
    if (head[0]) {
        std::vector<uint32_t> colours(head[0]);
        memcpy(colours.data(), raw.data(), head[0] * 4);
        for (uint32_t& c : colours) if (c >> 24) c |= 0xFF000000u;
        for (size_t i = 0; i < count; ++i) out[i] = colours[raw[head[0] * 4 + i]];
    } else memcpy(out.data(), raw.data(), count * 4);
    return out;
}

void setTarget() {
    glUniform4f(placeAt, toGame ? 2.f / plat::SCREEN_W : 2.f * unitScale / screenW, toGame ? 2.f / plat::SCREEN_H : -2.f * unitScale / screenH, -1, toGame ? -1 : 1);
}
void quad(GLuint texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1, Colour c, bool round = false, bool solid = false) {
    solid &= c >> 24 == 255;
    if (texture != batchTexture || round != batchRound || solid != batchSolid || batch.size() > 6000) flush();
    batchTexture = texture;
    batchSolid = solid;
    batchRound = round;
    const uint32_t colour = (c & 0xFF00FF00u) | (c & 255) << 16 | (c >> 16 & 255);
    const Vertex a{ x, y, u0, v0, colour }, b{ x + w, y, u1, v0, colour }, d{ x, y + h, u0, v1, colour }, e{ x + w, y + h, u1, v1, colour };
    batch.insert(batch.end(), { a, b, d, b, e, d });
}
void quad(const Texture& t, const SDL_Rect& from, float x, float y, float w, float h, Colour c) {
    quad(t.id, x, y, w, h, static_cast<float>(from.x) / t.w, static_cast<float>(from.y) / t.h, static_cast<float>(from.x + from.w) / t.w, static_cast<float>(from.y + from.h) / t.h, c, false, t.solid);
}

const Texture& picture(const plat::Image& im) {
    auto [at, isNew] = pictures.try_emplace(im.id);
    if (isNew) at->second = upload(unpack(im.offset, im.w, im.h).data(), im.w, im.h);
    return at->second;
}
// All looks of a character in one team colour: 9 states (normal, invincible, ...) of 6 pictures.
const Texture& look(int skin, int team) {
    auto [at, isNew] = skins.try_emplace(skin * 4 + team);
    if (!isNew) return at->second;
    const std::vector<uint32_t> px = unpack(plat::skinOffset(skin) + sizeof(plat::Image), 192, 32);
    std::vector<uint32_t> all(9 * 192 * 32);
    for (int state = 0; state < 9; ++state) {
        const uint8_t* to = &palette[(1 + team * 9 + state) * paletteWidth * 3];
        for (int i = 0; i < 192 * 32; ++i) {
            uint32_t c = px[i];
            if (c >> 24)
                for (int k = 0; k < paletteWidth; ++k) {
                    const uint8_t* key = &palette[k * 3];
                    if (key[0] == (c & 255) && key[1] == (c >> 8 & 255) && key[2] == (c >> 16 & 255)) {
                        c = 0xFF000000u | to[k * 3 + 2] << 16 | to[k * 3 + 1] << 8 | to[k * 3];
                        break;
                    }
                }
            all[(i / 192) * 9 * 192 + state * 192 + i % 192] = c;
        }
    }
    return at->second = upload(all.data(), 9 * 192, 32);
}

// The menus tint their letters: the outline stays black, the shades of the original become grey.
void loadFont(Letters& f, const std::string& path) {
    const plat::Image* im = plat::image(path);
    const std::vector<uint8_t> places = plat::load(path + ".glyphs");
    if (!im || places.empty()) plat::fatal("The game's data is damaged.");
    std::vector<uint32_t> px = unpack(im->offset, im->w, im->h);
    std::map<int, uint32_t> shades;                    // by brightness
    for (const uint32_t c : px) if (c >> 24) shades[(c & 255) + (c >> 8 & 255) + (c >> 16 & 255)] = c;
    const int darkest = shades.begin()->first, middle = shades.size() > 2 ? std::next(shades.begin(), shades.size() / 2)->first : darkest;
    for (uint32_t& c : px) {
        if (!(c >> 24)) continue;
        const int sum = (c & 255) + (c >> 8 & 255) + (c >> 16 & 255);
        c = sum == darkest ? 0xFF000000u : sum < middle ? 0xFFB8B8B8u : 0xFFFFFFFFu;
    }
    f.shades = upload(px.data(), im->w, im->h);
    f.height = im->h / LETTER_SIZE;
    f.at.clear(); f.width.clear();
    for (size_t i = 0; i + 3 < places.size(); i += 4) {
        f.at.push_back(static_cast<uint16_t>(places[i] | places[i + 1] << 8));
        f.width.push_back(places[i + 2]);
    }
}
} // namespace

void newSurface() {
    pictures.clear();
    skins.clear();
    batch.clear();
    gameTexture = 0;
    program = glCreateProgram();
    glAttachShader(program, shader(GL_VERTEX_SHADER, VERTEX));
    glAttachShader(program, shader(GL_FRAGMENT_SHADER, FRAGMENT));
    glLinkProgram(program);
    glUseProgram(program);
    placeAt = glGetUniformLocation(program, "place");
    roundAt = glGetUniformLocation(program, "roundShape");
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(8));
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), reinterpret_cast<void*>(16));
    for (int i = 0; i < 3; ++i) glEnableVertexAttribArray(i);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    const uint32_t one = 0xFFFFFFFFu;
    white = upload(&one, 1, 1);

    if (palette.empty()) {
        const std::vector<uint8_t> p = plat::load("ui/skins.pal");
        if (p.size() < 4) plat::fatal("The game's data is damaged.");
        memcpy(&paletteWidth, p.data(), 4);
        palette.assign(p.begin() + 4, p.end());
        const std::vector<uint8_t> s = plat::load("ui/icons.starts");
        for (size_t i = 0; i + 1 < s.size(); i += 2) iconStarts.push_back(static_cast<uint16_t>(s[i] | s[i + 1] << 8));
    }
    if (const plat::Image* im = plat::image("ui/icons.png")) icons = upload(unpack(im->offset, im->w, im->h).data(), im->w, im->h);
    loadFont(fonts[0], "gfx/packs/Classic/menu/menu_font_small.png");
    loadFont(fonts[1], "gfx/packs/Classic/menu/menu_font_large.png");
}

void flush() {
    if (batch.empty()) return;
    glUniform1i(roundAt, batchRound);
    batchSolid ? glDisable(GL_BLEND) : glEnable(GL_BLEND);   // the arena's background fills everything: no need to read what is below
    glBindTexture(GL_TEXTURE_2D, batchTexture);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch.size() * sizeof(Vertex)), batch.data(), GL_STREAM_DRAW);
    ++drawCalls;
    quadsDrawn += static_cast<unsigned>(batch.size() / 6);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(batch.size()));
    batch.clear();
}
void showGame() {
    flush();
    if (!gameTexture) {
        glGenTextures(1, &gameTexture);
        glBindTexture(GL_TEXTURE_2D, gameTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, plat::SCREEN_W * gameScale, plat::SCREEN_H * gameScale, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &gameTarget);
        glBindFramebuffer(GL_FRAMEBUFFER, gameTarget);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gameTexture, 0);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, gameTarget);
    glViewport(0, 0, plat::SCREEN_W * gameScale, plat::SCREEN_H * gameScale);
    toGame = true;
    setTarget();
    if (!skipping) glClear(GL_COLOR_BUFFER_BIT);       // each picture is drawn anew: the chip need not fetch the last one
}
void showScreen(int width, int height, float scale) {
    flush();
    screenW = width; screenH = height; unitScale = scale;
    const int wanted = std::clamp((std::min(width * 3 / 4, height) + 479) / 480, 2, 4);
    if (wanted != gameScale) {                         // only when the window changes
        gameScale = wanted;
        glDeleteTextures(1, &gameTexture);
        glDeleteFramebuffers(1, &gameTarget);
        gameTexture = 0;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    toGame = false;
    setTarget();
    glClear(GL_COLOR_BUFFER_BIT);
}
void clip(const Rect* r) {
    flush();
    if (!r) { glDisable(GL_SCISSOR_TEST); return; }
    glEnable(GL_SCISSOR_TEST);
    glScissor(static_cast<GLint>(r->x * unitScale), screenH - static_cast<GLint>((r->y + r->h) * unitScale), static_cast<GLsizei>(r->w * unitScale), static_cast<GLsizei>(r->h * unitScale));
}
void drawGame(const Rect& to) { if (gameTexture) quad(gameTexture, to.x, to.y, to.w, to.h, 0, 0, 1, 1, 0xFFFFFFFFu, false, true); }

void fill(const Rect& r, Colour c) { quad(white.id, r.x, r.y, r.w, r.h, 0, 0, 1, 1, c, false, true); }
void shade(const plat::Image& im, const Rect& part, const Rect& to, Colour tint) {
    const Texture& t = picture(im);
    quad(t, { static_cast<int>(part.x), static_cast<int>(part.y), static_cast<int>(part.w), static_cast<int>(part.h) }, to.x, to.y, to.w, to.h, tint);
}
void circle(float x, float y, float r, Colour c) {
    const float e = r + 1;                             // room for the soft edge
    quad(white.id, x - e, y - e, 2 * e, 2 * e, -e / r, -e / r, e / r, e / r, c, true);
}
float textWidth(Font f, std::string_view s, float size) {
    const Letters& l = fonts[static_cast<int>(f)];
    int w = 1;
    for (const char c : s) {
        const unsigned n = static_cast<unsigned char>(c) - 33u;
        w += c <= ' ' ? 5 : n < l.width.size() ? l.width[n] - 1 : 0;
    }
    return static_cast<float>(w) * size;
}
float textHeight(Font f, float size) { return static_cast<float>(fonts[static_cast<int>(f)].height) * size; }
float text(Font f, float x, float y, std::string_view s, Colour c, float size, float end) {
    const Letters& l = fonts[static_cast<int>(f)];
    const float pixel = 1 / unitScale;                 // letters stay on whole pixels
    x = std::round(x / pixel) * pixel;
    y = std::round(y / pixel) * pixel;
    for (const char ch : s) {
        if (ch <= ' ') { x += 5 * size; continue; }
        const unsigned n = static_cast<unsigned char>(ch) - 33u;
        if (n >= l.width.size()) continue;
        if (x + static_cast<float>(l.width[n]) * size > end) break;
        quad(l.shades, { l.at[n], 0, l.width[n] * LETTER_SIZE, l.height * LETTER_SIZE }, x, y, static_cast<float>(l.width[n]) * size, static_cast<float>(l.height) * size, c);
        x += static_cast<float>(l.width[n] - 1) * size;
    }
    return x;
}
void icon(float x, float y, float size, int which) {
    if (which < 0 || static_cast<size_t>(which >> 8) >= iconStarts.size()) return;
    const int n = iconStarts[which >> 8] + (which & 255);
    quad(icons, { n % 32 * 32, n / 32 * 32, 32, 32 }, x, y, size, size, 0xFFFFFFFFu);
}
void character(const Rect& to, int skin, int team, int frame, uint8_t alpha) {
    if (skin < 0) return;
    quad(look(skin, team), { frame * 32, 0, 32, 32 }, to.x, to.y, to.w, to.h, alpha << 24 | 0xFFFFFFu);
}
bool savePicture(const char* file, bool game) {
    flush();
    GLint was;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &was);
    glBindFramebuffer(GL_FRAMEBUFFER, game ? gameTarget : 0);
    const int w = game ? plat::SCREEN_W * gameScale : screenW, h = game ? plat::SCREEN_H * gameScale : screenH;
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(was));
    FILE* f = fopen(file, "wb");
    if (!f) return false;
    const int32_t head[3] = { w, h, game };            // the game's picture is top first, the screen bottom first
    fwrite(head, 4, 3, f);
    fwrite(px.data(), 4, px.size(), f);
    fclose(f);
    return true;
}
} // namespace droid

namespace plat {
using namespace droid;
void showSource(const Source& src, const SDL_Rect& from, const SDL_Rect& to, uint8_t alpha) {
    if (skipping || to.w <= 0 || to.h <= 0) return;
    const Colour c = alpha << 24 | 0xFFFFFFu;
    if (src.kind == Source::File) {
        quad(picture(*src.image), from, static_cast<float>(to.x), static_cast<float>(to.y), static_cast<float>(to.w), static_cast<float>(to.h), c);
    } else if (src.kind == Source::Skin) {
        const Texture& t = look(src.skin, src.team);
        const int cell = ((from.x >> 5) * 6 + src.frame) * 32, column = from.x & 31;
        SDL_Rect part{ cell + column, from.y, from.w, from.h };
        if (src.flip) { part.x = cell + 32 - column; part.w = -from.w; }
        quad(t, part, static_cast<float>(to.x), static_cast<float>(to.y), static_cast<float>(to.w), static_cast<float>(to.h), c);
    }
}
void showFill(const SDL_Rect& to, Uint32 rgb, uint8_t alpha) {
    if (skipping) return;
    fill({ static_cast<float>(to.x), static_cast<float>(to.y), static_cast<float>(to.w), static_cast<float>(to.h) }, alpha << 24 | (rgb & 0xFFFFFF));
}
void showFrame() {}
}
