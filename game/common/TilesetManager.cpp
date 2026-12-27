#include "TilesetManager.h"

#include "FileIO.h"
#include "path.h"
#include "util/ContainerHelpers.h"
#include "util/DirIterator.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <unordered_set>


namespace fs = std::filesystem;


namespace {
std::vector<TileType> readTileTypeFile(const fs::path& path)
{
    BinaryFile tsf(path, "rb");
    if (!tsf.is_open()) {
        return {};
    }

    int tiletype_count = tsf.read_i32();
    if (tiletype_count <= 0 || tiletype_count > CTileset::MAX_TILES)
        return {};

    std::vector<TileType> tiletypes;
    tiletypes.reserve(tiletype_count);
    for (int i = 0; i < tiletype_count; i++)
        tiletypes.emplace_back(static_cast<TileType>(tsf.read_i32()));

    return tiletypes;
}
} // namespace


/*********************************
*  CTileset
*********************************/
CTileset::CTileset(std::filesystem::path dir)
    : m_name(dir.filename().string())
    , m_tileset_dir(std::move(dir))
{}


void CTileset::ensureLoaded()
{
    if (isLoaded())
        return;

    m_tiletypes = readTileTypeFile(m_tileset_dir / "tileset.tls");

    m_sprite_large = ImageLoader(m_tileset_dir / "large.png").create();
    m_sprite_medium = ImageLoader(m_tileset_dir / "medium.png").create();
    m_sprite_small = ImageLoader(m_tileset_dir / "small.png").create();

    m_width = std::min(m_sprite_large.getWidth() / TILESIZE, MAX_TILES_PER_AXIS);
    m_height = std::min(m_sprite_large.getHeight() / TILESIZE, MAX_TILES_PER_AXIS);
}


const gfxSprite& CTileset::sprite(DrawSize size) const
{
    assert(m_sprite_large); // call ensureLoaded first!
    switch (size) {
        case DrawSize::Ingame: return m_sprite_large;
        case DrawSize::Preview: return m_sprite_medium;
        case DrawSize::Thumbnail: return m_sprite_small;
    }
    return m_sprite_large;
}


TileType CTileset::tileType(size_t tileCol, size_t tileRow) const
{
    const size_t idx = tileCol + tileRow * m_width;
    return (idx < m_tiletypes.size())
        ? m_tiletypes[idx]
        : TileType::NonSolid;
}


void CTileset::draw(DrawSize drawsize, const SDL_Rect& srcRect, SDL_Surface* dstSurface, const SDL_Rect& dstRect) const
{
    sprite(drawsize).draw(srcRect, dstSurface, dstRect);
}


/*********************************
*  CTilesetManager
*********************************/


CTilesetManager::CTilesetManager(const fs::path& gfxPack)
{
    std::unordered_set<std::string> found_tileset_names;

    SubdirsIterator dir((gfxPack / "tilesets").string());
    while (auto path = dir.next()) {
        CTileset tileset(*path);
        found_tileset_names.insert(tileset.name());
        m_tilesets.emplace_back(std::move(tileset));
    }

    //Add tilesets from the Classic pack to fill the gaps
    if (gfxPack.filename() != "Classic") {
        dir = SubdirsIterator(convertPath("gfx/packs/Classic/tilesets/"));
        while (auto path = dir.next()) {
            if (!found_tileset_names.contains(path->filename().string())) {
                CTileset tileset(*path);
                m_tilesets.emplace_back(std::move(tileset));
            }
        }
    }

    utils::sort(m_tilesets, [](const CTileset& a, const CTileset& b) {
        return a.name() < b.name();
    });

    const auto it = utils::find_if(m_tilesets, [](const CTileset& tileset){ return tileset.name() == "Classic"; });
    if (it != m_tilesets.cend()) {
        m_classicTilesetIndex = std::distance(m_tilesets.cbegin(), it);
    }
}


size_t CTilesetManager::indexFromName(const std::string& name) const
{
    for (size_t i = 0; i < m_tilesets.size(); i++) {
        if (m_tilesets[i].name() == name)
            return i;
    }

    return TILESETUNKNOWN;
}


void CTilesetManager::Draw(
    SDL_Surface* dstSurface, size_t iTilesetID, DrawSize drawsize,
    short iSrcTileCol, short iSrcTileRow,
    short iDstTileCol, short iDstTileRow)
{
    CTileset* tileset_ptr = tileset(iTilesetID);
    if (!tileset_ptr)
        return;

    const SDL_Rect src_rect = rect(drawsize, iSrcTileCol, iSrcTileRow);
    const SDL_Rect dst_rect = rect(drawsize, iDstTileCol, iDstTileRow);

    tileset_ptr->draw(drawsize, src_rect, dstSurface, dst_rect);
}


CTileset* CTilesetManager::tileset(size_t index)
{
    if (index < m_tilesets.size()) {
        m_tilesets[index].ensureLoaded();
        return &m_tilesets[index];
    }
    return nullptr;
}


SDL_Rect CTilesetManager::rect(DrawSize size, size_t col, size_t row)
{
    const int tilesize = size == DrawSize::Ingame ? TILESIZE : size == DrawSize::Preview ? PREVIEWTILESIZE : THUMBTILESIZE;
    return { static_cast<int>(col) * tilesize, static_cast<int>(row) * tilesize, tilesize, tilesize };
}
