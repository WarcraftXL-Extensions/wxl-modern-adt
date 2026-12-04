// SPDX-License-Identifier: GPL-3.0-or-later
// The 8x8 holes of a chunk, read where the file keeps them: the client knows a 4x4 mask only.

#pragma once

#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::limits
{
    /// The chunk header flag: 64 bits of holes, one per cell, in place of the height and normal offsets.
    inline constexpr uint32_t kHighResHoles = 0x10000;
    inline constexpr size_t kHighResHolesAt = 0x14;
    /// The client's 4x4 mask with every quad a hole.
    inline constexpr uint32_t kAllLowResHoles = 0xFFFF;

    /// The 64 high-res bits of a header that has them: byte = row, bit = column.
    inline uint64_t HighResHoles(const void* header)
    {
        uint64_t bits;
        std::memcpy(&bits, static_cast<const uint8_t*>(header) + kHighResHolesAt, sizeof bits);
        return bits;
    }

    /// Whether cell (row, col) of an 8x8 grid is a hole: the high-res bits when the header has them (one byte
    /// a row, bit = column), else the client's 4x4 mask through its own bit table.
    inline bool IsHole(const void* header, uint32_t flags, uint32_t lowRes, const uint32_t* holeMask, int row, int col)
    {
        if (flags & kHighResHoles)
            return HighResHoles(header) >> (row * 8 + col) & 1;
        return (lowRes & holeMask[(row / 2) * 4 + (col / 2)]) != 0;
    }

    /// Whether any cell of the chunk is a hole (the client's holed chunk: drawn, but hiding nothing behind it).
    inline bool AnyHole(const void* header, uint32_t flags, uint32_t lowRes)
    {
        if (flags & kHighResHoles)
            return HighResHoles(header) != 0;
        return lowRes != 0;
    }

    /// Whether every cell of the chunk is a hole (the client draws nothing of it).
    inline bool AllHoles(const void* header, uint32_t flags, uint32_t lowRes)
    {
        if (flags & kHighResHoles)
            return HighResHoles(header) == ~uint64_t{0};
        return lowRes == kAllLowResHoles;
    }

    /// The holes word for a callee that only asks whether there is any hole: the client's 4x4 mask as it is,
    /// else 1 when any 8x8 cell is a hole.
    inline uint32_t AnyHoleWord(const void* header, uint32_t flags, uint32_t lowRes)
    {
        if (flags & kHighResHoles)
            return HighResHoles(header) != 0;
        return lowRes;
    }
}
