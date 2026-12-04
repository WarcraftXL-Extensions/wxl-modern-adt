// SPDX-License-Identifier: GPL-3.0-or-later
// What a chunk's ground clutter reads beyond the client's fields: a split tile's extra layer bits and doodad cells.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The extra predominant-layer bits of a split tile's root MCNK (MPTX: 2 bits a cell, the layer's high ones, a
    /// 16-bit word a row as the client's low-quality map), or null (a one-file tile, or none in the file).
    const uint16_t* ExtraLayerBits(const client::CMapChunk* chunk);

    /// The cells where no detail doodad grows (a bit a cell, a byte a row): a split tile's MCDD of 8 bytes when its
    /// root MCNK has one, else the client's own map in the chunk header.
    const uint8_t* NoDoodadCells(const client::CMapChunk* chunk);

    /// The 16 doodad slots of a cell, in the client's order (each slot 13 on from the last). A table whose weights
    /// pass the 16 slots (a newer client's are out of 100) fills them in proportion, largest remainders first; the
    /// client's own weights fill them as it does (a negative one as none).
    void FillDoodadSlots(const client::GroundEffectTextureRec* record, int32_t (&doodads)[16]);

    /// Whether a doodad id names a doodad of the client's table (CDetailDoodad's list holds its data).
    bool HasDoodad(uint32_t id);

    /// The layer cell (row, col) is mostly drawn with: the client's 2-bit map (low bits) and, with `extra`, the
    /// split tile's high bits.
    inline uint32_t PredominantLayer(const client::CMapChunk* chunk, const uint16_t* extra, int row, int col)
    {
        const uint32_t low = (reinterpret_cast<const uint16_t*>(chunk->m_lowQualityTexMap)[row] >> (2 * col)) & 3;
        return extra ? low | ((extra[row] >> (2 * col)) & 3) << 2 : low;
    }
}
