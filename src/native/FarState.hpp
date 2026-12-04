// SPDX-License-Identifier: GPL-3.0-or-later
// The far doodads' state for one map, shared by the plan (FarCreate.cpp) and the pass (FarPass.cpp).

#pragma once

#include "far/Defer.hpp"
#include "far/Select.hpp"
#include "client/Types.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace wxl_modern_adt::native::far_state
{
    struct State
    {
        distance::Registry registry;
        distance::Guard guard;
        distance::Counters counters;
        /// Names of models known by name only (no FileDataID), by key, for the guard's log line.
        std::unordered_map<uint64_t, std::string> names;
        uint32_t problemLines = 0;
        bool told = false;
        uint64_t tableBytes = 0, tableBytesPeak = 0;
    };

    State& Get();

    /// The rules as the settings give them.
    distance::Rules Rules();

    /// Where the client looks from now: camera, player, far clip, frustum stretch, fade tables.
    distance::View CurrentView();

    /// A chunk's box as the client holds it.
    void BoxOf(const client::CMapChunk* chunk, float (&box)[6]);

    /// The current count of waiting refs into the peak.
    inline void NotePeak(distance::Counters& c)
    {
        c.waitingPeak = c.waiting > c.waitingPeak ? c.waiting : c.waitingPeak;
    }
}
