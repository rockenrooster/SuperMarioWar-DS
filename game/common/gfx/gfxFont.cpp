#include "gfxFont.h"

#include "gfx.h"

#include "plat/Draw.hpp"
#include "plat/Files.hpp"

namespace {
constexpr int ASCII_FIRST_PRINTABLE = 33;
// Letters are shown pixel for pixel on the DS; one of its pixels is 2.5 of the game's.
constexpr int SPACE = 5;
#ifdef __ANDROID__
// A phone has finer pixels: there it is 2, as for the pictures of the original at twice their size.
constexpr int toGame(int px) { return px * 2; }
constexpr int widthToGame(int px) { return px * 2; }
constexpr int toDs(int v) { return (v + 1001) / 2 - 500; }
#else
constexpr int toGame(int px) { return px * 5 / 2; }
constexpr int widthToGame(int px) { return (px * 5 + 1) / 2; }
constexpr int toDs(int v) { return (v * 2 + 1002) / 5 - 200; }
#endif
} // namespace


// The pack stores each letter's place next to the picture: "<name>.glyphs".
gfxFont::gfxFont(const std::filesystem::path& path)
{
    m_sprite = ImageLoader(path).create();

    const std::vector<uint8_t> raw = plat::load(path.string() + ".glyphs");
    m_glyph_areas.resize(raw.size() / 4);
    for (size_t i = 0; i < m_glyph_areas.size(); i++) {
        m_glyph_areas[i].x = raw[i * 4] | raw[i * 4 + 1] << 8;
        m_glyph_areas[i].w = raw[i * 4 + 2];
    }
    if (m_glyph_areas.empty())
        plat::fatal("Missing letters of " + path.string());
}

void gfxFont::draw(int x, int y, std::string_view text, int dst_min_x, int dst_max_x) const
{
    if (plat::viewSet()) {  //in the arena: letters keep their size, their middle stays in its place
        const int half = getWidth(text) / 2;
        x = plat::viewX(x + half) - half;
        y = plat::viewY(y);
    }
    const plat::NoView screen;
    int left = toDs(x);
    y = toGame(toDs(y));
    for (const char ch : text) {
        x = toGame(left);
        if (dst_max_x < x)
            break;

        if (ch < ASCII_FIRST_PRINTABLE) {
            left += SPACE;
            continue;
        }

        const size_t idx = ch - ASCII_FIRST_PRINTABLE;
        if (idx >= m_glyph_areas.size())
            continue;

        const SDL_Rect src {
            m_glyph_areas[idx].x, 0,
            toGame(m_glyph_areas[idx].w), m_sprite.getHeight(),
        };
        if (dst_min_x <= x + src.w)
            m_sprite.draw(x, y, src);

        left += m_glyph_areas[idx].w - 1;  //neighbours share their outline
    }
}

void gfxFont::setAlpha(Uint8 alpha)
{
    m_sprite.setalpha(alpha);
}

int gfxFont::getHeight() const
{
    return m_sprite.getHeight();
}

int gfxFont::getWidth(std::string_view text) const
{
    int width = 1;
    for (const char ch : text) {
        const size_t idx = ch - ASCII_FIRST_PRINTABLE;
        if (ch < ASCII_FIRST_PRINTABLE)
            width += SPACE;
        else if (idx < m_glyph_areas.size())
            width += m_glyph_areas[idx].w - 1;
    }
    return widthToGame(width);
}
