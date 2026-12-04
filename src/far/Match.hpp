// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's far records paired with its near ones (_obj0) by uniqueId: the two files order them differently.

#pragma once

#include "far/Obj1.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace wxl_modern_adt::distance
{
    /// What pairing one tile's lists found.
    struct MatchCounts
    {
        uint32_t nearCount = 0;           ///< near records (MDDF or MODF)
        uint32_t farCount = 0;            ///< far records (MLDD or MLMD)
        uint32_t matched = 0;         ///< near records with a far one of the same uniqueId
        uint32_t sameRecord = 0;      ///< of them, every field equal but the flags the far file adds
        uint32_t otherFlags = 0;      ///< of them, flags differing by more than the far file's own bits
        uint32_t otherFields = 0;     ///< of them, another field differing (name, position, rotation, scale, sets)
        uint32_t sameBox = 0;         ///< map objects: MODF's box, in world axes as the client turns it, equal to MLMX's
        uint32_t nearAlone = 0;       ///< near records without a far one (destructibles counted apart)
        uint32_t destructibles = 0;   ///< near map objects flagged destructible (never in MLMD)
        uint32_t farAlone = 0;        ///< far records without a near one
        uint32_t duplicateFar = 0;    ///< far records repeating a uniqueId already listed
        uint32_t setRanges = 0;       ///< map objects with flag 0x80 (sets by range), compared by their set ids
        uint32_t otherSetIndex = 0;   ///< of them, with another index in each file naming the same ids

        MatchCounts& operator+=(const MatchCounts& other);
    };

    /// For each near record, the index of its far record, or kNone.
    struct Match
    {
        std::vector<uint32_t> farOf;
        MatchCounts counts;
    };

    /// Pairs a tile's MDDF with its MLDD.
    Match MatchDoodads(std::span<const DoodadRecord> nearList, std::span<const DoodadRecord> farList);

    /// A file's doodad set tables (MWDR ranges into MWDS ids), for placements with flag 0x80.
    struct SetTables
    {
        std::span<const DoodadSetRange> ranges;
        std::span<const uint16_t> ids;

        /// The set ids a range index names, empty when the index or its range lies outside the tables.
        std::span<const uint16_t> Ids(uint32_t index) const;
    };

    /// Pairs a tile's MODF with its MLMD; with MLMX given (same count as MLMD), compares the boxes too. A placement
    /// with flag 0x80 is compared by the set ids its index names in each file's own tables, not by the index.
    Match MatchMapObjs(std::span<const MapObjRecord> nearList, std::span<const FarMapObjRecord> farList,
                       std::span<const FarBounds> farBounds, const SetTables& nearSets = {}, const SetTables& farSets = {});
}
