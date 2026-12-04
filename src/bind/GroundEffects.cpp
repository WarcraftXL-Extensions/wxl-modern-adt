// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's root MCNK sub-chunks the ground clutter reads, found by tag where they lie, and a cell's doodad slots.

#include "bind/GroundEffects.hpp"

#include "bind/ChunkLayers.hpp"
#include "bind/SplitTile.hpp"

#include "wxl/formats/Chunks.hpp"

#include "wxl/offsets/CDetailDoodad.hpp"

#include <span>

namespace wxl_modern_adt::bind
{
    namespace
    {
        constexpr uint32_t kMptx = 0x4D505458;
        constexpr uint32_t kMcdd = 0x4D434444;

        /// A sub-chunk of a split tile's root MCNK of `size` bytes, or null.
        const uint8_t* RootSub(const client::CMapChunk* chunk, uint32_t tag, uint32_t size)
        {
            if (!chunk->m_chunkInfoBeginPtr || !SplitOfChunk(chunk))
                return nullptr;
            const auto* head = reinterpret_cast<const client::SIffChunk*>(chunk->m_chunkInfoBeginPtr);
            const std::span<const uint8_t> mcnk(reinterpret_cast<const uint8_t*>(&head->m_data), head->m_size);
            for (const wxl::formats::Chunk& sub : wxl::formats::Chunks(mcnk, kMcnkHeader))
                if (sub.tag == tag)
                    return sub.data.size() == size ? sub.data.data() : nullptr;
            return nullptr;
        }
    }

    const uint16_t* ExtraLayerBits(const client::CMapChunk* chunk)
    {
        return reinterpret_cast<const uint16_t*>(RootSub(chunk, kMptx, 16));
    }

    const uint8_t* NoDoodadCells(const client::CMapChunk* chunk)
    {
        if (const uint8_t* mcdd = RootSub(chunk, kMcdd, 8))
            return mcdd;
        return chunk->m_predTexture;
    }

    bool HasDoodad(uint32_t id)
    {
        const auto& list = *reinterpret_cast<const client::TSGrowableArray_CDetailDoodadData_ptr*>(wxl::offsets::CDetailDoodad::s_doodadList);
        return id < list.m_count && list.m_data[id];
    }

    void FillDoodadSlots(const client::GroundEffectTextureRec* record, int32_t (&doodads)[16])
    {
        int32_t weights[4];
        uint32_t total = 0;

        // A negative weight would run the client's fill for ever: none.
        for (uint32_t k = 0; k < 4; k++) {
            weights[k] = record->m_doodadWeight[k] > 0 ? record->m_doodadWeight[k] : 0;
            total += static_cast<uint32_t>(weights[k]);
        }

        if (total > 16) {
            uint32_t given = 0;
            uint32_t rest[4];

            for (uint32_t k = 0; k < 4; k++) {
                const uint32_t w = static_cast<uint32_t>(weights[k]);
                weights[k] = static_cast<int32_t>(16 * w / total);
                rest[k] = 16 * w % total;
                given += static_cast<uint32_t>(weights[k]);
            }

            for (; given < 16; given++) {
                uint32_t best = 0;

                for (uint32_t k = 1; k < 4; k++) {
                    if (rest[k] > rest[best]) {
                        best = k;
                    }
                }

                weights[best]++;
                rest[best] = 0;
            }
        }

        uint32_t slot = 0;
        uint32_t filled = 0;

        for (uint32_t k = 0; k < 4; k++) {
            int32_t weight = weights[k];
            int32_t id = record->m_doodadID[k];

            if (weight) {
                filled += weight;

                do {
                    doodads[slot & 15] = id;
                    slot += 13;
                } while (--weight);
            }
        }

        for (; filled < 16; filled++) {
            doodads[slot & 15] = record->m_doodadID[filled & 3];
            slot += 13;
        }
    }
}
