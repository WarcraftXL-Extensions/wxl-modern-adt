// SPDX-License-Identifier: GPL-3.0-or-later
// A map chunk's area, how many texture layers (MCLY entries) it holds, and its area's alpha size, for their readers.

#pragma once

#include "bind/SplitArea.hpp"
#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The area a map chunk belongs to (its first parent link, as the client reads it), or null.
    inline const void* AreaOf(const client::CMapChunk* chunk)
    {
        const client::CMapBaseObjLink* head = chunk->m_parentLinkList.m_terminator.m_next;
        if (!head || (reinterpret_cast<uintptr_t>(head) & 1))
            return nullptr;
        return head->m_ref;
    }

    /// The split tile state of a map chunk's area once its files are processed, or null (a one-file tile).
    inline SplitArea* SplitOfChunk(const client::CMapChunk* chunk)
    {
        if (!AnySplit())
            return nullptr;
        SplitArea* split = FindSplit(AreaOf(chunk));
        return split && split->chunks ? split : nullptr;
    }

    /// A map chunk's index in its area.
    inline uint32_t ChunkIndex(const client::CMapChunk* chunk)
    {
        return static_cast<uint32_t>(16 * chunk->m_aIndex.y + chunk->m_aIndex.x) % kChunks;
    }

    /// The entries behind chunk->m_layers: the header's count for a one-file tile, the _tex0 MCNK's MCLY entries
    /// for a split one (its root header counts none), none without an MCLY.
    inline uint32_t LayerCount(const client::CMapChunk* chunk)
    {
        if (!chunk->m_layers)
            return 0;
        if (const SplitArea* split = SplitOfChunk(chunk))
            return split->chunks->layers[ChunkIndex(chunk)];
        return chunk->m_header->m_nLayers;
    }

    /// An area's alpha and shadow scale (their textures' side is 64 >> it): a split tile's _tex0 MAMP when it has
    /// one (its root header's value is overridden), else the header's (MHDR) as the client reads it.
    inline uint8_t MampValue(const client::CMapArea* area)
    {
        if (AnySplit())
            if (const SplitArea* split = FindSplit(area); split && split->mamp >= 0)
                return static_cast<uint8_t>(split->mamp);
        return area->m_header->m_mampValue;
    }

    /// The alpha scale of a map chunk's area.
    inline uint8_t MampValue(const client::CMapChunk* chunk)
    {
        return MampValue(static_cast<const client::CMapArea*>(AreaOf(chunk)));
    }
}
