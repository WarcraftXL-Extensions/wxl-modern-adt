// SPDX-License-Identifier: GPL-3.0-or-later
// The low-detail map file (.wdl) by tag: where its chunks lie, for the client's low-detail areas and far map objects.

#pragma once

#include "client/Types.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace wxl_modern_adt::bind
{
    /// A far map object's placement (MLMD, 40 bytes): MODF's fields without its extents, the name by FileDataID.
    struct FarMapObjectDef
    {
        uint32_t m_nameId;     ///< FileDataID of the map object (flag 0x8)
        uint32_t m_uniqueId;
        client::C3Vector m_position;
        client::C3Vector m_rotation;
        uint16_t m_flags;
        uint16_t m_doodadSet;
        uint16_t m_nameSet;
        uint16_t m_scale;
    };
    static_assert(sizeof(FarMapObjectDef) == 40);

    /// A far map object's bounds (MLMX, 28 bytes), in world coordinates (x north, y west, z up), and its radius.
    struct FarMapObjectBounds
    {
        client::CAaBox m_box;
        float m_radius;
    };
    static_assert(sizeof(FarMapObjectBounds) == 28);

    /// Where the chunks the client reads lie in a .wdl, found by tag. Each pointer is into the file, null when the
    /// file lacks the chunk.
    struct LowDetailFile
    {
        char* mapObjNames = nullptr;           ///< MWMO
        uint32_t mapObjNamesSize = 0;
        uint32_t* mapObjNameOffsets = nullptr; ///< MWID
        uint32_t mapObjNameCount = 0;
        client::SMMapObjDef* mapObjDefs = nullptr; ///< MODF
        uint32_t mapObjDefCount = 0;
        uint32_t* areaOffsets = nullptr;       ///< MAOF: 4096 absolute offsets of MARE headers
        const FarMapObjectDef* farDefs = nullptr;         ///< MLMD
        const FarMapObjectBounds* farBounds = nullptr;    ///< MLMX, one for each MLMD record
        uint32_t farCount = 0;
        uint32_t farBoundsCount = 0;
        bool truncated = false;                ///< a chunk header names more bytes than the file holds
    };

    /// The file's top chunks by tag (any order; Legion+ puts MLDD..MSSF between MVER and MAOF).
    LowDetailFile ReadLowDetail(char* data, uint32_t size);

    /// The 545 heights of the MARE whose header is at `offset`, or null when no whole MARE is there.
    int16_t* AreaHeights(char* data, uint32_t size, uint32_t offset);

    /// The 16 rows of holes of the MAHO following the MARE at `offset` (an MAOE before or after it passed over), or
    /// null when that area has none.
    uint16_t* AreaHoles(char* data, uint32_t size, uint32_t offset);

    /// The bytes of a .wdl no client structure points into (the chunks a newer client adds: far doodads, sky
    /// scenes, the ocean mask), for the kept-bytes report.
    uint32_t ExtensionBytes(const char* data, uint32_t size);
}
