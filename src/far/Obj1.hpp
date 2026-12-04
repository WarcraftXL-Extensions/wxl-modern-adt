// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's far object file (_obj1) by tag: every chunk where it lies, each checked against the counts it must share.

#pragma once

#include "far/Records.hpp"

#include <cstdint>
#include <span>

namespace wxl_modern_adt::distance
{
    /// Why part of a far file cannot be used. A set bit drops only what it names; the rest stays readable.
    enum Problem : uint32_t
    {
        kWalk = 0x1,             ///< a chunk header names more bytes than the file holds: chunks past it unread
        kVersion = 0x2,          ///< MVER absent or not 18: nothing used
        kDoodadBounds = 0x4,     ///< MLDX count is not MLDD's: no doodad bounds
        kMapObjBounds = 0x8,     ///< MLMX count is not MLMD's: no map object bounds
        kLevels = 0x10,          ///< MLFD shorter than 48 bytes or a range past its list: no levels
        kLiquidHeights = 0x20,   ///< MLDL count is not MLDD's: no liquid heights
        kDoodadLodBits = 0x40,   ///< MLDB count is not MLDD's
        kMapObjLodBits = 0x80,   ///< MLMB count is not MLMD's
        kRaggedChunk = 0x100,    ///< a record chunk's size is not a whole number of records (the tail ignored)
    };

    /// Where a far file keeps each chunk; every span is into the file, empty when the file lacks the chunk.
    struct FarSet
    {
        uint32_t version = 0;
        uint32_t problems = 0;
        std::span<const DoodadRecord> doodads;          ///< MLDD
        std::span<const FarBounds> doodadBounds;        ///< MLDX, one for each MLDD record (else empty)
        std::span<const FarMapObjRecord> mapObjs;       ///< MLMD
        std::span<const FarBounds> mapObjBounds;        ///< MLMX, one for each MLMD record (else empty)
        const FarLevels* levels = nullptr;              ///< MLFD, null when absent or unusable
        std::span<const float> liquidHeights;           ///< MLDL, one for each MLDD record (else empty)
        std::span<const uint8_t> doodadLodBits;         ///< MLDB, one for each MLDD record (else empty)
        std::span<const uint8_t> mapObjLodBits;         ///< MLMB, one for each MLMD record (else empty)
        std::span<const DoodadSetRange> setRanges;      ///< MWDR
        std::span<const uint16_t> setIds;               ///< MWDS
        std::span<const uint32_t> destructibleRefs;     ///< MDLI
        std::span<const uint8_t> destructibles;         ///< MDLD (32-byte records, layout not read)
        std::span<const char> modelNames;               ///< MMDX (names of records without the FileDataID flag)
        std::span<const uint32_t> modelNameOffsets;     ///< MMID
        std::span<const char> mapObjNames;              ///< MWMO
        std::span<const uint32_t> mapObjNameOffsets;    ///< MWID

        bool Usable() const { return !(problems & kVersion); }

        /// The far level (0-2) whose MLFD range holds a record, or -1 when the file has no levels or none holds it.
        int DoodadLevel(uint32_t index) const;
        int MapObjLevel(uint32_t index) const;

        /// The liquid surface height at a doodad when its record says it lies in liquid (flag 0x8), else false.
        bool LiquidHeight(uint32_t index, float& height) const;
    };

    /// Reads a far file in any chunk order. Never fails: what cannot be used is left empty and named in `problems`.
    FarSet ReadFarSet(std::span<const uint8_t> file);

    /// The problems' names, for a log line ("doodad bounds, levels"); writes at most `size` bytes.
    const char* ProblemText(uint32_t problems, char* out, uint32_t size);
}
