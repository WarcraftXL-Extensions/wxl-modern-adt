// SPDX-License-Identifier: GPL-3.0-or-later
// A map chunk of the client's own layout made up for the hole tests: heights, header, layers, its holes.

#pragma once

#include "client/Types.hpp"

#include <cstdint>
#include <cstring>

namespace test
{
    /// The client's cell size (a chunk is eight cells a side).
    inline constexpr float kCell = 4.1666665f;

    /// A cell pattern of 8x8 holes (byte = row, bit = column): corners, a full row, scattered cells.
    inline constexpr uint64_t kHighRes = 0x0100240018FF0081ull;

    struct Chunk
    {
        wxl_modern_adt::client::SMChunk header{};
        wxl_modern_adt::client::CMapChunk chunk{};
        float heights[145]{};
        wxl_modern_adt::client::SMLayer layers[8]{};
        uint16_t lowQuality[8]{};

        Chunk()
        {
            chunk.m_header = &header;
            chunk.m_height = heights;
            chunk.m_layers = layers;
            chunk.m_lowQualityTexMap = reinterpret_cast<uint8_t*>(lowQuality);
            chunk.m_topLeftCoords.x = 100.0f;
            chunk.m_topLeftCoords.y = 200.0f;
            chunk.m_topLeftCoords.z = 10.0f;
            for (int i = 0; i < 145; ++i)
                heights[i] = static_cast<float>(i * 37 % 11) * 0.75f;
            header.m_nLayers = 4;
            for (uint32_t k = 0; k < 8; ++k)
                layers[k].m_offectId = 100 + k;
            // Each cell names layer (row + col) & 3 in the low-quality map (2 bits a cell, 8 cells a row).
            for (int row = 0; row < 8; ++row)
                for (int col = 0; col < 8; ++col)
                    lowQuality[row] |= static_cast<uint16_t>(((row + col) & 3) << (2 * col));
        }

        /// The client's own 4x4 holes, no high-res bits.
        void LowRes(uint16_t mask)
        {
            header.m_flags = 0;
            header.m_holes = mask;
        }

        /// The file's 8x8 holes (flag 0x10000), with a 4x4 word beside them that must be ignored.
        void HighRes(uint64_t bits, uint16_t lowRes = 0)
        {
            header.m_flags = 0x10000;
            header.m_holes = lowRes;
            std::memcpy(reinterpret_cast<uint8_t*>(&header) + 0x14, &bits, sizeof bits);
        }

        static bool Bit(uint64_t bits, int row, int col) { return bits >> (row * 8 + col) & 1; }
    };
}
