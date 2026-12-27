#pragma once

#include "gfx.h"
#include "TileTypes.h"

#include <array>
#include <filesystem>
#include <vector>


enum class DrawSize {
    Ingame,
    Preview,
    Thumbnail,
};


class CTileset {
public:
    // The map format supports tilesets with up to 128x128 tiles
    static constexpr int MAX_TILES_PER_AXIS = 128;
    static constexpr int MAX_TILES = MAX_TILES_PER_AXIS * MAX_TILES_PER_AXIS;

    explicit CTileset(std::filesystem::path dir);
    void ensureLoaded();
    bool isLoaded() const { return m_sprite_large.operator bool(); }

    TileType tileType(size_t iTileCol, size_t iTileRow) const;

    void draw(DrawSize drawsize, const SDL_Rect& srcRect, SDL_Surface* dstSurface, const SDL_Rect& dstRect) const;

    const std::string& name() const { return m_name; }
    short height() const { return m_height; }
    short width() const { return m_width; }

    const gfxSprite& sprite(DrawSize size) const;

private:
    std::string m_name;
    std::filesystem::path m_tileset_dir;
    std::vector<TileType> m_tiletypes;

    gfxSprite m_sprite_large;
    gfxSprite m_sprite_medium;
    gfxSprite m_sprite_small;

    short m_width = 0;
    short m_height = 0;
};


class CTilesetManager {
public:
    explicit CTilesetManager(const std::filesystem::path& gfxPack);

    size_t indexFromName(const std::string& name) const;
    CTileset* tileset(size_t index);
    size_t count() const { return m_tilesets.size(); }

    void Draw(SDL_Surface* dstSurface, size_t iTilesetID, DrawSize iTileSize,
        short iSrcTileCol, short iSrcTileRow,
        short iDstTileCol, short iDstTileRow);

    size_t classicTilesetIndex() const {
        return m_classicTilesetIndex;
    }
    CTileset* classicTileset() {
        return tileset(classicTilesetIndex());
    }

    static SDL_Rect rect(DrawSize size, size_t col, size_t row);

private:
    std::vector<CTileset> m_tilesets;
    size_t m_classicTilesetIndex = SIZE_MAX;

};
