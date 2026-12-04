// SPDX-License-Identifier: GPL-3.0-or-later
// Far map objects on the horizon (setting FarHorizon): each tile's _obj1 map objects, beyond the far clip, put in the
// client's own horizon list as defs of their own, as the client puts the low-detail file's; hidden behind the map's
// occlusion heights (_occ.wdt) when it has them.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    struct HorizonConfig
    {
        bool on = false;           ///< FarHorizon
        float ratio = 0.03f;       ///< FarHorizonRatio / 1000
        uint32_t max = 512;        ///< FarHorizonMaxPlacements
        bool occlusion = true;     ///< FarHorizonOcclusion
    };
    inline HorizonConfig g_horizon;

    /// The tally of one map, for the log and the tests.
    struct HorizonTally
    {
        uint32_t tiles = 0, objects = 0, repeated = 0, lowDetail = 0, occTiles = 0;
        uint32_t made = 0, released = 0, withoutLevels = 0, unnamed = 0;
        uint32_t listedPeak = 0, listedLast = 0, hiddenLast = 0, hiddenPeak = 0, boundLast = 0;
        uint64_t hidden = 0, bound = 0, frames = 0;
    };

    /// A placement the low-detail file puts on the horizon itself (its MODF or MLMD): left to it.
    void NoteLowDetailPlacement(uint32_t uniqueId);

    /// Once a map, in the loading screen's area updates: every tile's far map objects read, and the occlusion heights.
    void HorizonPrepare();

    /// After the client's CMapLowDetail::CullHorizonAreas (the horizon frustum still set): the far map objects now on
    /// the horizon made, hidden or listed (within the group bound of the horizon's draw).
    void HorizonCull(const client::C3Vector* camera);

    /// The map ends: every def released, the tally in the log.
    void HorizonMapEnd();

    const HorizonTally& HorizonCounts();
}
