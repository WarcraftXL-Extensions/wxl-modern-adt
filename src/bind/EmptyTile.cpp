// SPDX-License-Identifier: GPL-3.0-or-later
// An empty tile laid in an area's buffer (bind/EmptyTile.hpp).

#include "bind/EmptyTile.hpp"

#include "limits/Holes.hpp"

#include <cstring>

namespace wxl_modern_adt::bind
{
    namespace
    {
        constexpr uint32_t kIndexBytes = kChunks * sizeof(client::SMChunkInfo);
        constexpr uint32_t kHeights = 145;
        // The normals' size as CMapChunk::ProcessIffChunks (0x007C3A10) sets it on a chunk's first use: three bytes a
        // vertex and the 13 the files leave after them.
        constexpr uint32_t kNormalBytes = 448;

        static_assert(sizeof(client::SMChunkInfo) == 16 && sizeof(client::SMChunk) == 0x80);
        static_assert(kEmptyTileBytes == kIndexBytes + kEmptyChunkBytes);

        client::SMAreaHeader g_header{};

        uint8_t* Put(uint8_t* at, uint32_t tag, uint32_t size)
        {
            std::memcpy(at, &tag, 4);
            std::memcpy(at + 4, &size, 4);
            return at + 8;
        }
    }

    client::SMChunkInfo* MakeEmptyTile(void* buffer)
    {
        uint8_t* const base = static_cast<uint8_t*>(buffer);
        std::memset(base, 0, kEmptyTileBytes);

        // The index: every chunk is the one that follows it.
        client::SMChunkInfo* index = reinterpret_cast<client::SMChunkInfo*>(base);
        for (uint32_t i = 0; i < kChunks; ++i)
        {
            index[i].m_offset = kIndexBytes;
            index[i].m_size = kEmptyChunkBytes;
        }

        // MCNK: its header (every cell a hole, by the client's own 4x4 mask), then MCVT and MCNR in the order and
        // with the sizes the client's sequential reader walks.
        uint8_t* at = Put(base + kIndexBytes, 0x4D434E4B, kEmptyChunkBytes - 8);
        client::SMChunk* header = reinterpret_cast<client::SMChunk*>(at);
        header->m_holes = static_cast<uint16_t>(limits::kAllLowResHoles);
        at += sizeof(client::SMChunk);
        at = Put(at, 0x4D435654, kHeights * 4) + kHeights * 4;
        at = Put(at, 0x4D434E52, kNormalBytes);
        for (uint32_t i = 0; i < kHeights; ++i)
            at[3 * i + 2] = 127; // straight up, as the files store a flat ground's
        return index;
    }

    client::SMAreaHeader* EmptyTileHeader() { return &g_header; }
}
