// DS port: skins keep their pixels in the data pack. A strip only records which
// skin, picture, team colour and direction it shows; the state (normal, shielded,
// frozen ...) is the 32-pixel column, as in the original.
#include "gfx.h"

#include "plat/Files.hpp"

namespace fs = std::filesystem;

extern SDL_Surface * blitdest;

extern short x_shake;
extern short y_shake;

namespace {
SDL_PixelFormat pixelFormat { 32, 0 };
constexpr int PLAYER_STATES = 9;  // normal, 3 x invincible, shielded, tagged, ztarred, got shine, frozen

gfxSprite skinPicture(int skin, int frame, int team, bool mirrored)
{
    auto surf = std::make_unique<SDL_Surface>();
    surf->w = 32 * PLAYER_STATES;
    surf->h = 32;
    surf->format = &pixelFormat;
    surf->src.kind = plat::Source::Skin;
    surf->src.skin = skin;
    surf->src.frame = frame;
    surf->src.team = team;
    surf->src.flip = mirrored;
    return gfxSprite(std::move(surf));
}

int skinOf(const fs::path& path)
{
    const int skin = plat::skinNumber(path.string());
    if (skin < 0)
        plat::fatal("Missing skin " + path.string());
    return skin;
}
} // namespace


void gfx_changefullscreen(bool) {}
void gfx_flipscreen() { plat::present(); }
void gfx_take_screenshot() {}
bool gfx_loadpalette(const fs::path&) { return true; }  // the skins' colours are converted

SpriteStrip gfx_loadmenuskin(const fs::path& path, short colorScheme, bool fLoadBothDirections)
{
    const int skin = skinOf(path);
    SpriteStrip strip;
    for (int i = 0; i < 2; i++) {
        strip[i * 2] = skinPicture(skin, i, colorScheme, false);
        if (fLoadBothDirections)
            strip[i * 2 + 1] = skinPicture(skin, i, colorScheme, true);
    }
    return strip;
}

SpriteStrip gfx_loadfullskin(const fs::path& path, short colorScheme)
{
    const int skin = skinOf(path);
    SpriteStrip strip;
    for (int k = 0; k < 4; k++) {
        for (int j = 0; j < 2; j++)
            strip[(k * 2) + j] = skinPicture(skin, k, colorScheme, j != 0);
    }
    strip[8] = skinPicture(skin, 4, colorScheme, false);  // Dead Flying Sprite
    strip[9] = skinPicture(skin, 5, colorScheme, false);  // Dead Stomped Sprite
    return strip;
}

void gfx_cliprect(SDL_Rect& srcRect, SDL_Rect& dstRect, const SDL_Rect& clipArea)
{
    if (dstRect.x >= clipArea.x + clipArea.w
        || dstRect.x + dstRect.w < clipArea.x
        || dstRect.y >= clipArea.y + clipArea.h
        || dstRect.y + dstRect.h < clipArea.y)
    {
        srcRect.w = 0;
        srcRect.h = 0;
        return;
    }

    if (dstRect.x < clipArea.x) {
        int iDiffX = clipArea.x - dstRect.x;
        srcRect.x += iDiffX;
        srcRect.w -= iDiffX;
        dstRect.x = clipArea.x;
    }

    if (dstRect.x + dstRect.w >= clipArea.x + clipArea.w) {
        int iDiffX = dstRect.x + dstRect.w - clipArea.x - clipArea.w;
        srcRect.w -= iDiffX;
    }

    if (dstRect.y < clipArea.y) {
        int iDiffY = clipArea.y - dstRect.y;
        srcRect.y += iDiffY;
        srcRect.h -= iDiffY;
        dstRect.y = clipArea.y;
    }

    if (dstRect.y + dstRect.h >= clipArea.y + clipArea.h) {
        int iDiffY = dstRect.y + dstRect.h - clipArea.y - clipArea.h;
        srcRect.h -= iDiffY;
    }
}

bool gfx_adjusthiddenrects(SDL_Rect& src, SDL_Rect& dst, ClipEdge edge, int threshold)
{
    switch (edge) {
        case ClipEdge::Top: {
            if (threshold < dst.y) // fully visible
                break;
            if (dst.y + dst.h <= threshold) // fully hidden
                return true;

            const int diff = threshold - dst.y;
            src.y += diff;
            src.h -= diff;
            dst.y = threshold + y_shake;
            dst.h = src.h;
            break;
        }
        case ClipEdge::Right: {
            if (dst.x + src.w < threshold) // fully visible
                break;
            if (threshold <= dst.x) // fully hidden
                return true;

            src.w = threshold - dst.x;
            dst.w = src.w;
            break;
        }
        case ClipEdge::Bottom: {
            if (dst.y + src.h < threshold) // fully visible
                break;
            if (threshold <= dst.y) // fully hidden
                return true;

            src.h = threshold - dst.y;
            dst.h = src.h;
            break;
        }
        case ClipEdge::Left: {
            if (threshold < dst.x) // fully visible
                break;
            if (dst.x + src.w <= threshold) // fully hidden
                return true;

            int diff = threshold - dst.x;
            src.x += diff;
            src.w -= diff;
            dst.x = threshold + x_shake;
            dst.w = src.w;
            break;
        }
    }

    return false;
}

void gfx_drawpreview(
    gfxSprite& sprite,
    short dstX, short dstY,
    short srcX, short srcY,
    short iw, short ih,
    const SDL_Rect& clipRect,
    bool wrap,
    std::optional<std::pair<ClipEdge, int>> clip)
{
    //need to set source rect before each blit so it can be clipped correctly
    SDL_Rect rSrcRect = {srcX, srcY, iw, ih};
    SDL_Rect rDstRect = {dstX, dstY, iw, ih};

    gfx_cliprect(rSrcRect, rDstRect, clipRect);

    if (clip) {
        auto [edge, threshold] = *clip;
        if (gfx_adjusthiddenrects(rSrcRect, rDstRect, edge, threshold))
            return;
    }

    // Blit onto the screen surface
    sprite.draw(rSrcRect, blitdest, rDstRect);

    if (wrap) {
        //Deal with wrapping over sides of screen
        bool fBlitSide = false;
        if (dstX < clipRect.x) {
            rDstRect.x = dstX + 320; // TODO: Get it from a global setting.
            fBlitSide = true;
        } else if (dstX + iw >= clipRect.x + clipRect.w) {
            rDstRect.x = dstX - 320; // TODO: Get it from a global setting.
            fBlitSide = true;
        }

        if (fBlitSide) {
            //need to set source rect before each blit so it can be clipped correctly
            rSrcRect.x = srcX;
            rSrcRect.y = srcY;
            rSrcRect.w = iw;
            rSrcRect.h = ih;

            rDstRect.y = dstY;
            rDstRect.w = iw;
            rDstRect.h = ih;

            gfx_cliprect(rSrcRect, rDstRect, clipRect);

            if (clip) {
                auto [edge, threshold] = *clip;
                if (gfx_adjusthiddenrects(rSrcRect, rDstRect, edge, threshold))
                    return;
            }

            sprite.draw(rSrcRect, blitdest, rDstRect);
        }
    }
}
