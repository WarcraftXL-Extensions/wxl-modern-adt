// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's root MCNK sub-chunks the ground clutter reads, found by tag where they lie.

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
}
