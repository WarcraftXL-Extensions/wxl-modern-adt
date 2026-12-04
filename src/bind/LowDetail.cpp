// SPDX-License-Identifier: GPL-3.0-or-later
// The low-detail map file by tag (bind/LowDetail.hpp): bounds-checked walks over the buffer the client keeps.

#include "bind/LowDetail.hpp"

#include "wxl/formats/Chunks.hpp"

namespace wxl_modern_adt::bind
{
    namespace
    {
        using wxl::formats::Chunk;
        using wxl::formats::Chunks;
        using wxl::formats::Tag;

        constexpr uint32_t kAreaCount = 4096;
        constexpr uint32_t kHeightsSize = (17 * 17 + 16 * 16) * sizeof(int16_t);
        constexpr uint32_t kHolesSize = 16 * sizeof(uint16_t);

        std::span<const uint8_t> Bytes(const char* data, uint32_t size)
        {
            return {reinterpret_cast<const uint8_t*>(data), size};
        }

        template <class T>
        T* At(char* data, const Chunk& chunk)
        {
            return reinterpret_cast<T*>(data + chunk.offset + Chunks::kHeaderSize);
        }

        /// The chunk whose header is at `offset`, if a whole one is there.
        bool ChunkAt(const char* data, uint32_t size, uint32_t offset, Chunk& out)
        {
            if (offset > size)
                return false;
            for (const Chunk& chunk : Chunks(Bytes(data, size), offset))
                return out = chunk, true;
            return false;
        }
    }

    LowDetailFile ReadLowDetail(char* data, uint32_t size)
    {
        LowDetailFile file;
        const Chunks chunks(Bytes(data, size));
        bool seen[6] = {};
        auto first = [&](int which) { return !seen[which] && (seen[which] = true); };
        for (const Chunk& chunk : chunks)
        {
            if (chunk.tag == Tag("MWMO") && first(0)) {
                file.mapObjNames = At<char>(data, chunk);
                file.mapObjNamesSize = chunk.Size();
            } else if (chunk.tag == Tag("MWID") && first(1)) {
                file.mapObjNameOffsets = At<uint32_t>(data, chunk);
                file.mapObjNameCount = chunk.Size() / sizeof(uint32_t);
            } else if (chunk.tag == Tag("MODF") && first(2)) {
                file.mapObjDefs = At<client::SMMapObjDef>(data, chunk);
                file.mapObjDefCount = chunk.Size() / sizeof(client::SMMapObjDef);
            } else if (chunk.tag == Tag("MAOF") && first(3)) {
                if (chunk.Size() >= kAreaCount * sizeof(uint32_t))
                    file.areaOffsets = At<uint32_t>(data, chunk);
            } else if (chunk.tag == Tag("MLMD") && first(4)) {
                file.farDefs = At<const FarMapObjectDef>(data, chunk);
                file.farCount = chunk.Size() / sizeof(FarMapObjectDef);
            } else if (chunk.tag == Tag("MLMX") && first(5)) {
                file.farBounds = At<const FarMapObjectBounds>(data, chunk);
                file.farBoundsCount = chunk.Size() / sizeof(FarMapObjectBounds);
            }
        }
        file.truncated = chunks.Error() != wxl::formats::ChunkError::None;
        return file;
    }

    int16_t* AreaHeights(char* data, uint32_t size, uint32_t offset)
    {
        Chunk chunk;
        if (!ChunkAt(data, size, offset, chunk) || chunk.tag != Tag("MARE") || chunk.Size() < kHeightsSize)
            return nullptr;
        return At<int16_t>(data, chunk);
    }

    uint16_t* AreaHoles(char* data, uint32_t size, uint32_t offset)
    {
        Chunk chunk;
        if (!ChunkAt(data, size, offset, chunk) || chunk.tag != Tag("MARE"))
            return nullptr;
        // The area's MAHO: next, or after its MAOE (a newer file writes the ocean mask before or after the holes).
        for (int step = 0; step < 2; ++step)
        {
            if (!ChunkAt(data, size, static_cast<uint32_t>(chunk.offset + Chunks::kHeaderSize + chunk.Size()), chunk))
                return nullptr;
            if (chunk.tag == Tag("MAHO"))
                return chunk.Size() >= kHolesSize ? At<uint16_t>(data, chunk) : nullptr;
            if (chunk.tag != Tag("MAOE"))
                return nullptr;
        }
        return nullptr;
    }

    uint32_t ExtensionBytes(const char* data, uint32_t size)
    {
        uint32_t bytes = 0;
        for (const Chunk& chunk : Chunks(Bytes(data, size)))
        {
            const uint32_t tag = chunk.tag;
            const bool client = tag == Tag("MVER") || tag == Tag("MWMO") || tag == Tag("MWID") || tag == Tag("MODF") ||
                                tag == Tag("MAOF") || tag == Tag("MARE") || tag == Tag("MAHO") || tag == Tag("MLMD") ||
                                tag == Tag("MLMX");
            if (!client)
                bytes += static_cast<uint32_t>(Chunks::kHeaderSize) + chunk.Size();
        }
        return bytes;
    }
}
