// SPDX-License-Identifier: GPL-3.0-or-later
// The client's per-cell hole tests patched in place for the file's 8x8 holes, and the 4x4 word written where the
// whole-chunk tests read it (limits/Holes.hpp).

#pragma once

#include "client/Types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace wxl_modern_adt::native::holes
{
    /// A window's size: `mov R, [chunk+0x110]` (6 bytes) then `movzx R, word [R+0x3C]` (4 bytes), replaced by a jmp to
    /// an adapter (5 bytes) and 5 nops.
    inline constexpr size_t kWindow = 10;
    /// The per-cell sites: CreateIndices, Intersect (ray, box, frustum), GetTriSubchunk, GetHeightTerrain.
    inline constexpr size_t kSiteCount = 6;

    /// One window: the client's own bytes there and the detour that replaces them. The adapter it jumps to puts in R the
    /// 4x4 word for a chunk without 8x8 holes, else 0xFFFFFFFF for a hole cell and 0 for a solid one; the client's own
    /// test against its bit table and its jump then decide.
    struct Site
    {
        const char* name;
        uintptr_t address;
        std::array<uint8_t, kWindow> expected;
        std::array<uint8_t, kWindow> detour;
    };

    /// The six windows, their detours aimed at this module's adapters.
    std::array<Site, kSiteCount> Sites();

    /// Writes the 4x4 summary of a header's 8x8 holes into its m_holes (limits::LowResSummary); a header without them is
    /// left as it is.
    void Summarize(client::SMChunk* header);
}
