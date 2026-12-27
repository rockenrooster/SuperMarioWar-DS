// DS port: pictures come converted from the data pack and are drawn by src/plat.
#include "gfxSprite.h"

#include "gfx.h"
#include "plat/Files.hpp"

#include <cassert>

extern SDL_Surface * blitdest;
extern short x_shake;
extern short y_shake;

static SDL_PixelFormat pixelFormat { 32, 0 };


gfxSprite::gfxSprite(SdlSurfacePtr image, std::optional<int> wrap)
    : m_picture(std::move(image))
    , m_wrap_x(wrap)
{}

gfxSprite gfxSprite::blank(unsigned w, unsigned h)
{
    auto surf = std::make_unique<SDL_Surface>();
    surf->w = w;
    surf->h = h;
    surf->format = &pixelFormat;
    surf->list = std::make_unique<std::vector<plat::Blit>>();
    return gfxSprite(std::move(surf));
}

gfxSprite gfxSprite::mapPicture(const std::string& mapfile, plat::Source::Kind kind)
{
    auto surf = std::make_unique<SDL_Surface>();
    const int divide = kind == plat::Source::MapThumb ? 4 : kind >= plat::Source::MapPreviewBack ? 2 : 1;
    surf->w = 640 / divide;
    surf->h = 480 / divide;
    surf->format = &pixelFormat;
    surf->src.kind = kind;
    surf->src.map = plat::mapNumber(mapfile);
    return gfxSprite(std::move(surf), std::nullopt);
}

void gfxSprite::draw(int x, int y) const
{
    blit(nullptr, blitdest, {x + x_shake, y + y_shake});
}

void gfxSprite::draw(int x, int y, const SDL_Rect& srcRect) const
{
    blit(&srcRect, blitdest, {x + x_shake, y + y_shake});
}

void gfxSprite::blit(const SDL_Rect* srcRect, SDL_Surface* dst, Vec2i dstPos) const
{
    assert(m_picture);

    plat::blit(*m_picture, srcRect, *dst, dstPos.x, dstPos.y);

    if (m_wrap_x) {
        const int w = srcRect ? srcRect->w : getWidth();
        if (dstPos.x + w >= *m_wrap_x) {
            plat::blit(*m_picture, srcRect, *dst, dstPos.x - *m_wrap_x, dstPos.y);
        } else if (dstPos.x < 0) {
            plat::blit(*m_picture, srcRect, *dst, dstPos.x + *m_wrap_x, dstPos.y);
        }
    }
}

void gfxSprite::draw(int x, int y, const SDL_Rect& srcRect, ClipEdge clipEdge, int clipTreshold) const
{
    assert(m_picture);

    const auto drawClipped = [&](int offset) {
        SDL_Rect src = srcRect;
        SDL_Rect dst {x + x_shake + offset, y + y_shake, srcRect.w, srcRect.h};
        if (!gfx_adjusthiddenrects(src, dst, clipEdge, clipTreshold))
            plat::blit(*m_picture, &src, *blitdest, dst.x, dst.y);
    };

    drawClipped(0);
    if (m_wrap_x) {
        if (x + srcRect.w >= *m_wrap_x)
            drawClipped(-*m_wrap_x);
        else if (x < 0)
            drawClipped(*m_wrap_x);
    }
}

void gfxSprite::drawStretch(const SDL_Rect& srcRect, SDL_Surface* dst, const SDL_Rect& dstRect) const
{
    assert(m_picture);
    plat::blitScaled(*m_picture, srcRect, *dst, dstRect);
}

void gfxSprite::setalpha(Uint8 alpha)
{
    assert(m_picture);
    m_picture->alpha = alpha;
}

void gfxSprite::setWrap(short wrapsize)
{
    m_wrap_x = wrapsize;
}


gfxSprite ImageLoader::create() const
{
    const plat::Image* image = plat::image(m_path.string());
    if (!image)
        plat::fatal("Missing picture " + m_path.string());

    auto surf = std::make_unique<SDL_Surface>();
    surf->w = image->w;
    surf->h = image->h;
    surf->format = &pixelFormat;
    surf->src.kind = plat::Source::File;
    surf->src.image = image;
    surf->alpha = m_alpha.value_or(255);
    return gfxSprite(std::move(surf), m_wrap_x);
}
