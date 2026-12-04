// SPDX-License-Identifier: GPL-3.0-or-later
// Split tile reading by tag (bind/SplitTile.hpp): bounds-checked walks, nothing written into the files.

#include "bind/SplitTile.hpp"

namespace wxl_modern_adt::bind
{
    namespace
    {
        using wxl::formats::Chunk;
        using wxl::formats::Chunks;
        using wxl::formats::Tag;

        constexpr uint32_t kMcnk = Tag("MCNK");
        constexpr uint32_t kMcly = Tag("MCLY");

        /// The MCNK at `at` (its tag's offset) of a file, or false.
        bool McnkAt(std::span<const uint8_t> file, uint32_t at, Chunk& out)
        {
            if (at == kNone || at >= file.size())
                return false;
            for (const Chunk& c : Chunks(file, at))
                return c.tag == kMcnk ? (out = c, true) : false;
            return false;
        }

        /// Records MCNK i's place in a file, up to the 256 a tile has; returns how many the file holds.
        template <class Each>
        uint32_t EachMcnk(std::span<const uint8_t> file, Each&& each)
        {
            uint32_t n = 0;
            for (const Chunk& c : Chunks(file))
                if (c.tag == kMcnk)
                    each(n++, c);
            return n;
        }

        /// A root MCNK's MCBB data (whole batches), or empty.
        std::span<const uint8_t> BatchesIn(const Chunk& mcnk)
        {
            if (mcnk.Size() <= kMcnkHeader)
                return {};
            for (const Chunk& sub : Chunks(mcnk.data.subspan(kMcnkHeader)))
                if (sub.tag == Tag("MCBB") && sub.Size() >= kBlendBatchBytes)
                    return sub.data.first(sub.Size() / kBlendBatchBytes * kBlendBatchBytes);
            return {};
        }

        uint32_t LayersOf(const Chunk& mcnk)
        {
            for (const Chunk& sub : wxl::formats::Inside(mcnk))
                if (sub.tag == kMcly)
                    return sub.Size() / sizeof(client::SMLayer);
            return 0;
        }
    }

    void KeepBlendMeshes(const SplitTables& tables, SplitArea& split)
    {
        if (tables.mbmh.Size() < sizeof(BlendMesh) || tables.mbnv.Size() < kBlendVertexBytes || tables.mbmi.Size() < 2)
            return;
        split.blendMeshes = tables.mbmh.data.data();
        split.blendMeshCount = tables.mbmh.Size() / sizeof(BlendMesh);
        split.blendVertices = tables.mbnv.data.data();
        split.blendVertexCount = tables.mbnv.Size() / kBlendVertexBytes;
        split.blendIndices = reinterpret_cast<const uint16_t*>(tables.mbmi.data.data());
        split.blendIndexCount = tables.mbmi.Size() / 2;
    }

    const BlendBatch* BlendBatchesOf(const SplitArea& split, uint32_t chunk, uint32_t& count)
    {
        count = 0;
        if (chunk >= kChunks || !split.chunks || !(split.chunks->blendChunks[chunk / 32] & (1u << (chunk % 32))))
            return nullptr;
        const std::span<const uint8_t> root(static_cast<const uint8_t*>(split.files[kRoot].buffer), split.files[kRoot].size);
        Chunk mcnk;
        if (!McnkAt(root, split.chunks->info[chunk].m_offset, mcnk))
            return nullptr;
        const std::span<const uint8_t> batches = BatchesIn(mcnk);
        count = static_cast<uint32_t>(batches.size() / kBlendBatchBytes);
        return count ? reinterpret_cast<const BlendBatch*>(batches.data()) : nullptr;
    }

    void ReadSplitTile(const SplitTileFiles& files, SplitChunks& chunks, SplitTables& tables)
    {
        tables = SplitTables{};
        tables.rootChunks = EachMcnk(files.root, [&](uint32_t i, const Chunk& c) {
            if (i >= kChunks)
                return;
            chunks.info[i] = {static_cast<uint32_t>(c.offset), c.Size() + 8, 0, {}};
            // Whether the chunk has blend mesh batches (MCBB), among the sub-chunks after its header.
            if (BatchesIn(c).empty())
                chunks.blendChunks[i / 32] &= ~(1u << (i % 32));
            else
                chunks.blendChunks[i / 32] |= 1u << (i % 32);
        });
        tables.tex0Chunks = EachMcnk(files.tex0, [&](uint32_t i, const Chunk& c) {
            if (i >= kChunks)
                return;
            chunks.tex0[i] = static_cast<uint32_t>(c.offset);
            const uint32_t layers = LayersOf(c);
            chunks.layers[i] = static_cast<uint8_t>(layers < 255 ? layers : 255);
        });
        tables.obj0Chunks = EachMcnk(files.obj0, [&](uint32_t i, const Chunk& c) {
            if (i < kChunks)
                chunks.obj0[i] = static_cast<uint32_t>(c.offset);
        });

        for (const Chunk& c : Chunks(files.tex0))
        {
            if (c.tag == Tag("MTEX"))
                tables.mtex = c;
            else if (c.tag == Tag("MDID"))
                tables.mdid = c;
            else if (c.tag == Tag("MHID"))
                tables.mhid = c;
            else if (c.tag == Tag("MTXP"))
                tables.mtxp = c;
            else if (c.tag == Tag("MTXF"))
                tables.mtxf = c;
            else if (c.tag == Tag("MAMP"))
                tables.mamp = c;
        }
        for (const Chunk& c : Chunks(files.root))
        {
            if (c.tag == Tag("MBMH"))
                tables.mbmh = c;
            else if (c.tag == Tag("MBBB"))
                tables.mbbb = c;
            else if (c.tag == Tag("MBNV"))
                tables.mbnv = c;
            else if (c.tag == Tag("MBMI"))
                tables.mbmi = c;
        }
        for (const Chunk& c : Chunks(files.obj0))
        {
            if (c.tag == Tag("MDDF"))
                tables.mddf = c;
            else if (c.tag == Tag("MODF"))
                tables.modf = c;
            else if (c.tag == Tag("MMDX"))
                tables.mmdx = c;
            else if (c.tag == Tag("MMID"))
                tables.mmid = c;
            else if (c.tag == Tag("MWMO"))
                tables.mwmo = c;
            else if (c.tag == Tag("MWID"))
                tables.mwid = c;
        }
    }

    void ReadTex0Chunk(std::span<const uint8_t> tex0, uint32_t at, SplitChunkParts& out)
    {
        Chunk mcnk;
        if (!McnkAt(tex0, at, mcnk))
            return;
        for (const Chunk& sub : wxl::formats::Inside(mcnk))
        {
            if (sub.tag == kMcly)
                out.mcly = sub.data.data(), out.layers = sub.Size() / sizeof(client::SMLayer);
            else if (sub.tag == Tag("MCAL"))
                out.mcal = sub.data.data(), out.mcalSize = sub.Size();
            else if (sub.tag == Tag("MCSH"))
                out.mcsh = sub.data.data(), out.mcshSize = sub.Size();
        }
    }

    void ReadObj0Chunk(std::span<const uint8_t> obj0, uint32_t at, SplitChunkParts& out)
    {
        Chunk mcnk;
        if (!McnkAt(obj0, at, mcnk))
            return;
        for (const Chunk& sub : wxl::formats::Inside(mcnk))
        {
            if (sub.tag == Tag("MCRD"))
                out.doodadRefs = reinterpret_cast<const uint32_t*>(sub.data.data()), out.doodadRefCount = sub.Size() / 4;
            else if (sub.tag == Tag("MCRW"))
                out.mapObjRefs = reinterpret_cast<const uint32_t*>(sub.data.data()), out.mapObjRefCount = sub.Size() / 4;
        }
    }
}
