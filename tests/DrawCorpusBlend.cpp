// SPDX-License-Identifier: GPL-3.0-or-later
// The corpus walk's blend meshes: a split root's MBMH, MBNV and MBMI, each mesh linked to its tile's placements, each chunk's
// batches against the draw's own range rule.

#include "DrawCorpus.hpp"

#include "bind/SplitTile.hpp"

#include "wxl/formats/Chunks.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace draw_corpus
{
    using wxl::formats::Chunks;
    using wxl::formats::Tag;

    /// A split root's blend meshes: each linked by uid to its tile's placements (_obj0 MODF), each chunk's batches
    /// against the draw's own range rule, the bytes they keep in the root and what each batch draws.
    void BlendTile(const std::string& stem, std::span<const uint8_t> root, Totals& t)
    {
        namespace bind = wxl_modern_adt::bind;
        std::span<const uint8_t> mbmh, mbnv, mbmi;
        uint64_t bytes = 0;
        for (const auto& c : Chunks(root)) {
            if (c.tag == Tag("MBMH"))
                mbmh = c.data;
            else if (c.tag == Tag("MBNV"))
                mbnv = c.data;
            else if (c.tag == Tag("MBMI"))
                mbmi = c.data;
            if (c.tag == Tag("MBMH") || c.tag == Tag("MBBB") || c.tag == Tag("MBNV") || c.tag == Tag("MBMI"))
                bytes += c.Size();
        }
        if (mbmh.size() < sizeof(bind::BlendMesh))
            return;
        std::vector<bind::BlendMesh> meshes(mbmh.size() / sizeof(bind::BlendMesh));
        std::memcpy(meshes.data(), mbmh.data(), meshes.size() * sizeof(bind::BlendMesh));
        std::vector<uint16_t> indices(mbmi.size() / 2);
        std::memcpy(indices.data(), mbmi.data(), indices.size() * 2);
        const uint32_t vertices = static_cast<uint32_t>(mbnv.size() / bind::kBlendVertexBytes);
        ++t.blendTiles;
        t.blendMeshes += meshes.size(), t.blendVertices += vertices, t.blendIndices += indices.size();

        std::vector<uint8_t> obj0;
        std::set<uint32_t> placed;
        if (ReadFile(stem + "_obj0.adt", obj0) || ReadFile(stem + "_obj0.ADT", obj0))
            for (const auto& c : Chunks(obj0))
                if (c.tag == Tag("MODF"))
                    for (size_t at = 0; at + 64 <= c.data.size(); at += 64) {
                        uint32_t uid;
                        std::memcpy(&uid, c.data.data() + at + 4, 4);
                        placed.insert(uid);
                    }
        for (const bind::BlendMesh& m : meshes) {
            (placed.count(m.mapObjectId) ? t.blendLinked : t.blendUnlinked) += 1;
            t.blendMaterials.insert(m.material);
        }

        for (const auto& c : Chunks(root)) {
            if (c.tag != Tag("MCNK") || c.Size() <= bind::kMcnkHeader)
                continue;
            for (const auto& sub : Chunks(c.data.subspan(bind::kMcnkHeader))) {
                if (sub.tag != Tag("MCBB"))
                    continue;
                bytes += sub.Size();
                const uint32_t count = sub.Size() / bind::kBlendBatchBytes;
                ++t.blendChunks;
                t.blendWorstBatchChunk = std::max<uint64_t>(t.blendWorstBatchChunk, count);
                for (uint32_t k = 0; k < count; ++k) {
                    bind::BlendBatch batch;
                    std::memcpy(&batch, sub.data.data() + k * bind::kBlendBatchBytes, sizeof batch);
                    ++t.blendBatches;
                    const bind::BlendFit fit = bind::FitBlendBatch(batch, meshes.data(), static_cast<uint32_t>(meshes.size()), vertices,
                                                                   indices.data(), static_cast<uint32_t>(indices.size()));
                    ++t.blendFits[static_cast<int>(fit)];
                    if (fit == bind::BlendFit::kFits)
                        t.blendBatchIndices += batch.indexCount, t.blendBatchVertices += batch.vertexCount,
                        t.blendWorstBatch = std::max<uint64_t>(t.blendWorstBatch, batch.vertexCount);
                }
            }
        }
        t.blendBytes += bytes;
        t.blendWorstTile = std::max(t.blendWorstTile, bytes);
    }

    void BlendReport(const Totals& t)
    {
        if (!t.blendTiles) {
            std::printf("blend meshes: none\n");
            return;
        }
        std::printf("blend meshes: %llu tiles, %llu meshes (%llu linked to their tile's MODF, %llu not), %llu vertices, %llu indices, "
                    "%zu material indices used;\n  %llu batches in %llu chunks (worst %llu a chunk): %llu drawable, left out: %llu no mesh, "
                    "%llu mesh past MBMI/MBNV, %llu batch past its mesh, %llu index outside;\n  in the roots %.2f MB (%.1f KB a tile, worst "
                    "%.1f KB); a batch draws %.1f vertices (worst %llu) and %.1f indices on average\n",
                    (unsigned long long)t.blendTiles, (unsigned long long)t.blendMeshes, (unsigned long long)t.blendLinked,
                    (unsigned long long)t.blendUnlinked, (unsigned long long)t.blendVertices, (unsigned long long)t.blendIndices,
                    t.blendMaterials.size(), (unsigned long long)t.blendBatches, (unsigned long long)t.blendChunks,
                    (unsigned long long)t.blendWorstBatchChunk, (unsigned long long)t.blendFits[0], (unsigned long long)t.blendFits[1],
                    (unsigned long long)t.blendFits[2], (unsigned long long)t.blendFits[3], (unsigned long long)t.blendFits[4], t.blendBytes / 1e6,
                    t.blendBytes / 1024.0 / static_cast<double>(t.blendTiles), t.blendWorstTile / 1024.0,
                    t.blendFits[0] ? static_cast<double>(t.blendBatchVertices) / static_cast<double>(t.blendFits[0]) : 0.0,
                    (unsigned long long)t.blendWorstBatch,
                    t.blendFits[0] ? static_cast<double>(t.blendBatchIndices) / static_cast<double>(t.blendFits[0]) : 0.0);
    }
}
