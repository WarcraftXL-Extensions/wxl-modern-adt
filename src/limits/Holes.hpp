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

    /// The four cells of 2x2 block `block` (row-major over 4x4 blocks) among the 64 high-res bits.
    constexpr uint64_t BlockCells(int block) { return uint64_t{0x303} << (block / 4 * 16 + block % 4 * 2); }

    /// The client's 4x4 word standing for 64 high-res bits: bit `block` (the order of the client's bit table) set when
    /// any cell of that 2x2 block is a hole, so the word is nonzero exactly when any cell is a hole. All 16 bits stay set
    /// only when all 64 cells are holes: else the bit of the first block holding a solid cell is cleared.
    inline uint16_t LowResSummary(uint64_t bits)
    {
        uint32_t word = 0;
        for (int block = 0; block < 16; ++block)
            if (bits & BlockCells(block))
                word |= 1u << block;
        if (word == kAllLowResHoles && bits != ~uint64_t{0})
            for (int block = 0; block < 16; ++block)
                if ((bits & BlockCells(block)) != BlockCells(block))
                {
                    word &= ~(1u << block);
                    break;
                }
        return static_cast<uint16_t>(word);
    }
}
