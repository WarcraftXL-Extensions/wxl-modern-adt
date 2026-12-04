// SPDX-License-Identifier: GPL-3.0-or-later
// The map's tiles as a newer WDT names them: the FileDataIDs of each tile's files (MAID), and absent roots.

#pragma once

#include "bind/FileNames.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    inline constexpr uint32_t kTiles = 64 * 64;

    /// One tile's files by FileDataID, as MAID lists them (0: none).
    struct TileFileIds
    {
        uint32_t root, obj0, obj1, tex0, lod, mapTexture, mapTextureN, minimapTexture;
    };
    static_assert(sizeof(TileFileIds) == 32);

    /// Takes a WDT's MAID (or forgets the last map's): true when the WDT has one.
    bool ReadTileFileIds(const wxl::formats::Chunks& wdt);

    /// The FileDataIDs of tile (x, y) of the current map, or null without MAID.
    const TileFileIds* FileIdsOf(uint32_t x, uint32_t y);

    /// A newer map: MAID, or MPHD flags only newer clients set (0x80 height texturing, 0x200 MAID).
    bool IsNewerMap(uint32_t mphdFlags);

    /// MPHD 0x80 says alpha maps are 4096 bytes, as the client's big alpha (0x4) does: given it here.
    uint32_t WithBigAlpha(uint32_t mphdFlags);

    /// The name tile (x, y)'s root is checked by: its MAID FileDataID's path from the FileDataID tables when they name it,
    /// else "<mapPath>\\<mapName>_<x>_<y>.adt".
    void TileRootName(uint32_t x, uint32_t y, const char* mapPath, const char* mapName, char (&out)[kNameSize]);

    /// A split tile's file beside its root.
    enum class TileFile : uint8_t
    {
        Tex0,
        Obj0,
        Obj1,
    };

    /// The names tile (x, y)'s _tex0, _obj0 or _obj1 may be found by, to be tried in order: its MAID FileDataID's name
    /// (the FileDataID tables' path, else the fallback), then the root's name with the part's suffix ("_tex0", "_obj0", "_obj1").
    /// Returns how many were written (1 without MAID, 2 with).
    uint32_t TilePartNames(uint32_t x, uint32_t y, const char* rootName, TileFile file, char (&out)[2][kNameSize]);

    /// Clears MAIN's flag of each tile whose root the archives lack (the client's open of it is fatal), by the
    /// name TileRootName gives; `exists(name)` asks the client's file layer. Returns the tiles cleared.
    template <class Exists>
    uint32_t ClearMissingRoots(uint32_t* mainFlags, uint32_t stride, const char* mapPath, const char* mapName, Exists&& exists);
}

#include "bind/TileTable.inl"
