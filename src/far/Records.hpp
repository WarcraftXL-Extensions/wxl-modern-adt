// SPDX-License-Identifier: GPL-3.0-or-later
// The records of a tile's far object file (_obj1) and of the near one (_obj0) they repeat, as the files lay them out.

#pragma once

#include <cstdint>

namespace wxl_modern_adt::distance
{
    /// A doodad placement (MDDF of _obj0, MLDD of _obj1: 36 bytes). Position and rotation in the file's axes
    /// (x, height, z); rotation in degrees; scale 1024 = 1.0.
    struct DoodadRecord
    {
        uint32_t nameId;
        uint32_t uniqueId;
        float position[3];
        float rotation[3];
        uint16_t scale;
        uint16_t flags;
    };
    static_assert(sizeof(DoodadRecord) == 36);

    /// A map object placement of _obj0 (MODF: 64 bytes): MLMD's fields with the placement's box (file axes) between them.
    struct MapObjRecord
    {
        uint32_t nameId;
        uint32_t uniqueId;
        float position[3];
        float rotation[3];
        float extents[6];
        uint16_t flags;
        uint16_t doodadSet;
        uint16_t nameSet;
        uint16_t scale;
    };
    static_assert(sizeof(MapObjRecord) == 64);

    /// A far map object placement (MLMD: 40 bytes): MODF without its box.
    struct FarMapObjRecord
    {
        uint32_t nameId;
        uint32_t uniqueId;
        float position[3];
        float rotation[3];
        uint16_t flags;
        uint16_t doodadSet;
        uint16_t nameSet;
        uint16_t scale;
    };
    static_assert(sizeof(FarMapObjRecord) == 40);

    /// A far placement's bounds (MLDX, MLMX: 28 bytes): its box in the client's world axes (x north, y west, z up:
    /// x = 17066.666 - the file's z, y = 17066.666 - the file's x) and the radius around it.
    struct FarBounds
    {
        float box[6]; ///< minimum x, y, z, then maximum
        float radius;

        /// The box's largest side, the size the client sorts a doodad's fade level by.
        float LargestSide() const
        {
            float side = box[3] - box[0];
            for (int axis = 1; axis < 3; ++axis)
                side = box[3 + axis] - box[axis] > side ? box[3 + axis] - box[axis] : side;
            return side;
        }
    };
    static_assert(sizeof(FarBounds) == 28);

    /// Three far levels' ranges into MLDD then MLMD (MLFD: 48 bytes).
    struct FarLevels
    {
        uint32_t doodadStart[3];
        uint32_t doodadCount[3];
        uint32_t mapObjStart[3];
        uint32_t mapObjCount[3];
    };
    static_assert(sizeof(FarLevels) == 48);

    /// A far map object's doodad sets (MWDR: an inclusive range into MWDS).
    struct DoodadSetRange
    {
        uint32_t begin;
        uint32_t end;
    };
    static_assert(sizeof(DoodadSetRange) == 8);

    /// Doodad placement flags a far record adds to its near one: 0x8 in liquid (MLDL holds the surface), 0x10, and
    /// 0x20 its liquid state known.
    inline constexpr uint16_t kFarDoodadFlags = 0x8 | 0x10 | 0x20;
    inline constexpr uint16_t kDoodadInLiquid = 0x8;
    /// MODF flag 0x1: a destructible building (no MLMD record; MDLD holds the far ones).
    inline constexpr uint16_t kMapObjDestructible = 0x1;
    /// MODF/MLMD flag 0x80: doodadSet indexes the file's own MWDR (several sets, ids in MWDS), not the model's sets.
    inline constexpr uint16_t kMapObjSetRanges = 0x80;

    inline constexpr uint32_t kNone = 0xFFFFFFFFu;
}
