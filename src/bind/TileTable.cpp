// SPDX-License-Identifier: GPL-3.0-or-later
// The current map's MAID, kept for the tiles' file names (one map at a time, as the client has).

#include "bind/TileTable.hpp"

#include <cstdio>
#include <cstring>

namespace wxl_modern_adt::bind
{
    namespace
    {
        constexpr uint32_t kHeightTexturing = 0x80;
        constexpr uint32_t kFileDataIds = 0x200;
        constexpr uint32_t kBigAlpha = 0x4;

        TileFileIds g_tiles[kTiles];
        bool g_hasTiles = false;
    }

    bool ReadTileFileIds(const wxl::formats::Chunks& wdt)
    {
        wxl::formats::Chunk maid;
        g_hasTiles = wdt.Find(wxl::formats::Tag("MAID"), maid) && maid.Size() >= sizeof g_tiles;
        if (g_hasTiles)
            std::memcpy(g_tiles, maid.data.data(), sizeof g_tiles);
        else
            std::memset(g_tiles, 0, sizeof g_tiles);
        return g_hasTiles;
    }

    const TileFileIds* FileIdsOf(uint32_t x, uint32_t y)
    {
        return g_hasTiles && x < 64 && y < 64 ? &g_tiles[y * 64 + x] : nullptr;
    }

    bool IsNewerMap(uint32_t mphdFlags) { return g_hasTiles || (mphdFlags & (kHeightTexturing | kFileDataIds)) != 0; }

    uint32_t WithBigAlpha(uint32_t mphdFlags)
    {
        return mphdFlags & kHeightTexturing ? mphdFlags | kBigAlpha : mphdFlags;
    }

    void TileRootName(uint32_t x, uint32_t y, const char* mapPath, const char* mapName, char (&out)[kNameSize])
    {
        const TileFileIds* ids = FileIdsOf(x, y);
        if (ids && ids->root && NameOf(ids->root, "adt", out))
            return;
        std::snprintf(out, kNameSize, "%s\\%s_%u_%u.adt", mapPath, mapName, x, y);
    }

    uint32_t TilePartNames(uint32_t x, uint32_t y, const char* rootName, TileFile file, char (&out)[2][kNameSize])
    {
        uint32_t n = 0;
        const TileFileIds* ids = FileIdsOf(x, y);
        const uint32_t id = !ids ? 0 : file == TileFile::Tex0 ? ids->tex0 : file == TileFile::Obj0 ? ids->obj0 : ids->obj1;
        const char* suffix = file == TileFile::Tex0 ? "_tex0" : file == TileFile::Obj0 ? "_obj0" : "_obj1";
        if (id)
            NameOf(id, "adt", out[n++]);
        const char* dot = std::strrchr(rootName, '.');
        const int stem = static_cast<int>(dot ? dot - rootName : std::strlen(rootName));
        std::snprintf(out[n++], kNameSize, "%.*s%s.adt", stem, rootName, suffix);
        return n;
    }
}
