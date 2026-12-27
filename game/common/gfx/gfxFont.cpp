#include "gfxFont.h"

#include "gfx.h"

#include "plat/Files.hpp"

namespace {
constexpr int ASCII_FIRST_PRINTABLE = 33;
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
    for (const char ch : text) {
        if (dst_max_x < x)
            break;

        if (ch < ASCII_FIRST_PRINTABLE) {
            x += m_glyph_areas.front().w;
            continue;
        }

        const size_t idx = ch - ASCII_FIRST_PRINTABLE;
        if (idx >= m_glyph_areas.size())
            continue;

        const SDL_Rect src {
            m_glyph_areas[idx].x, 0,
            m_glyph_areas[idx].w, m_sprite.getHeight(),
        };
        if (dst_min_x <= x + src.w)
            m_sprite.draw(x, y, src);

        x += m_glyph_areas[idx].w;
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
    int width = 0;
    for (const char ch : text) {
        size_t idx = 0;
        if (ch >= ASCII_FIRST_PRINTABLE)
            idx = ch - ASCII_FIRST_PRINTABLE;
        if (idx < m_glyph_areas.size())
            width += m_glyph_areas[idx].w;
    }
    return width;
}
