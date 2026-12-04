// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's liquid instances (MH2O) read where they lie: each one's vertex format, and whether its blocks fit.

#pragma once

#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::limits
{
    /// The u16 at +2 of an instance: a vertex format below 42, a liquid object from 42 on.
    inline constexpr uint16_t kFirstLiquidObject = 42;
    /// Vertex formats: heights + depths, heights + texture coordinates, depths only, heights + coordinates + depths.
    inline constexpr int32_t kHeightDepth = 0, kHeightUv = 1, kDepthOnly = 2, kHeightUvDepth = 3;
    inline constexpr int32_t kFormats = 4;
    /// Bytes a vertex takes in each format.
    inline constexpr uint32_t kVertexBytes[kFormats] = {5, 8, 1, 9};
    /// The chunk table: 256 entries (instances offset, instance count, attributes offset).
    inline constexpr uint32_t kChunkTableBytes = 256 * 12;
    inline constexpr uint32_t kInstanceBytes = 24;
    inline constexpr uint32_t kAttributeBytes = 16;

    /// One instance as the file holds it (the client's SMLiquidInstance).
    struct Instance
    {
        uint16_t type;
        uint16_t formatOrObject;
        float minHeight;
        float maxHeight;
        uint8_t x, y, width, height;
        uint32_t existsAt;
        uint32_t verticesAt;
    };
    static_assert(sizeof(Instance) == kInstanceBytes);

    /// A tile's MH2O data: the bytes after the chunk header, offsets relative to their start.
    struct Liquids
    {
        const uint8_t* data = nullptr;
        uint32_t size = 0;

        uint32_t U32(uint32_t at) const
        {
            uint32_t v;
            std::memcpy(&v, data + at, sizeof v);
            return v;
        }
        bool Fits(uint64_t at, uint64_t bytes) const { return at + bytes <= size; }
        /// Chunk c's table entry: (instances offset, count, attributes offset).
        void Chunk(uint32_t c, uint32_t& instancesAt, uint32_t& count, uint32_t& attributesAt) const
        {
            instancesAt = U32(12 * c);
            count = U32(12 * c + 4);
            attributesAt = U32(12 * c + 8);
        }
        Instance At(uint32_t at) const
        {
            Instance i;
            std::memcpy(&i, data + at, sizeof i);
            return i;
        }
    };

    /// Whether chunk c's table entry, instance array and attributes lie inside the data.
    inline bool ChunkFits(const Liquids& m, uint32_t c)
    {
        if (m.size < kChunkTableBytes || c >= 256)
            return false;
        uint32_t instancesAt, count, attributesAt;
        m.Chunk(c, instancesAt, count, attributesAt);
        if (count && !m.Fits(instancesAt, uint64_t{count} * kInstanceBytes))
            return false;
        return !count || !attributesAt || m.Fits(attributesAt, kAttributeBytes);
    }

    /// The first offset past `after` that the data addresses (an instance array, attributes, an exists bitmap or
    /// vertex data of any chunk), or the data's end: the room a block takes, since the blocks lie end to end.
    inline uint32_t NextBlock(const Liquids& m, uint32_t after)
    {
        uint32_t next = m.size;
        auto take = [&](uint32_t at) {
            if (at > after && at < next)
                next = at;
        };
        for (uint32_t c = 0; c < 256; ++c)
        {
            uint32_t instancesAt, count, attributesAt;
            m.Chunk(c, instancesAt, count, attributesAt);
            if (!count || !m.Fits(instancesAt, uint64_t{count} * kInstanceBytes))
                continue;
            take(instancesAt);
            if (attributesAt)
                take(attributesAt);
            for (uint32_t k = 0; k < count; ++k)
            {
                const uint32_t at = instancesAt + k * kInstanceBytes;
                take(m.U32(at + 16));
                take(m.U32(at + 20));
            }
        }
        return next;
    }

    inline uint32_t VertexCount(const Instance& i) { return (i.width + 1u) * (i.height + 1u); }

    /// An instance's vertex format: the file's own below 42; from 42 on, the format whose bytes a vertex fill the
    /// room its vertex data takes exactly (none: depths only, as the client draws an ocean without data); -1 when
    /// no format fits that room.
    inline int32_t VertexFormat(const Liquids& m, const Instance& i)
    {
        if (i.formatOrObject < kFirstLiquidObject)
            return i.formatOrObject;
        if (!i.verticesAt)
            return kDepthOnly;
        if (i.verticesAt >= m.size)
            return -1;
        const uint32_t room = NextBlock(m, i.verticesAt) - i.verticesAt;
        const uint32_t count = VertexCount(i);
        for (int32_t f = 0; f < kFormats; ++f)
            if (room == kVertexBytes[f] * count)
                return f;
        return -1;
    }

    /// Whether an instance of a known format lies inside its chunk (8 x 8 tiles) and the data: its exists bitmap
    /// and its vertex data.
    inline bool InstanceFits(const Liquids& m, const Instance& i, int32_t format)
    {
        if (format < 0 || format >= kFormats || i.x + i.width > 8 || i.y + i.height > 8)
            return false;
        if (i.existsAt && !m.Fits(i.existsAt, (i.width * i.height + 7u) / 8))
            return false;
        return !i.verticesAt || m.Fits(i.verticesAt, uint64_t{kVertexBytes[format]} * VertexCount(i));
    }
}
