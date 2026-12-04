// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's three files read where they lie: the chunk index, each chunk's _tex0/_obj0 MCNK, the tables.

#pragma once

#include "bind/SplitArea.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cstdint>
#include <cstring>
#include <span>

namespace wxl_modern_adt::bind
{
    /// The three files of a tile (a missing one is empty).
    struct SplitTileFiles
    {
        std::span<const uint8_t> root, tex0, obj0;
    };

    /// The top-level tables the client's area fields point into (empty when the file lacks them).
    struct SplitTables
    {
        wxl::formats::Chunk mtex, mdid, mhid, mtxp, mtxf, mamp;
        wxl::formats::Chunk mddf, modf, mmdx, mmid, mwmo, mwid;
        wxl::formats::Chunk mbmh, mbbb, mbnv, mbmi;   ///< the root's blend meshes
        uint32_t rootChunks = 0, tex0Chunks = 0, obj0Chunks = 0;
    };

    /// Fills the chunk block (index of the root's MCNKs, each chunk's _tex0/_obj0 MCNK and layer count) and the
    /// tables, by tag. The index's offsets are the MCNK tags' offsets in the root (the client adds its buffer).
    /// Root chunks past 256 are not indexed; the counts say what each file holds.
    void ReadSplitTile(const SplitTileFiles& files, SplitChunks& chunks, SplitTables& tables);

    /// One chunk's sub-chunks in _tex0 (MCLY MCAL MCSH) and _obj0 (MCRD MCRW), where they lie (null when absent).
    struct SplitChunkParts
    {
        const uint8_t* mcly = nullptr;
        uint32_t layers = 0;
        const uint8_t* mcal = nullptr;
        uint32_t mcalSize = 0;
        const uint8_t* mcsh = nullptr;
        uint32_t mcshSize = 0;
        const uint32_t* doodadRefs = nullptr;
        uint32_t doodadRefCount = 0;
        const uint32_t* mapObjRefs = nullptr;
        uint32_t mapObjRefCount = 0;
    };

    /// The parts of chunk `index` (an MCNK at kNone, or past the file, gives none).
    void ReadTex0Chunk(std::span<const uint8_t> tex0, uint32_t at, SplitChunkParts& out);
    void ReadObj0Chunk(std::span<const uint8_t> obj0, uint32_t at, SplitChunkParts& out);

    /// The root MCNK's 128-byte header, in its fixed place before the sub-chunks.
    inline constexpr uint32_t kMcnkHeader = 0x80;

    /// A blend mesh (MBMH, 28 bytes): the placed map object's uid, the index of its material that the mesh fades
    /// in, and its runs of MBMI indices and MBNV vertices.
    struct BlendMesh
    {
        uint32_t mapObjectId;
        uint32_t material;
        uint32_t unknown;
        uint32_t indexCount, vertexCount;
        uint32_t indexFirst, vertexFirst;
    };
    static_assert(sizeof(BlendMesh) == 28);

    /// A blend mesh's vertex (MBNV, 44 bytes): position and normal in its map object's space, the material's uv,
    /// three colours (the first's alpha fades the material into the terrain).
    inline constexpr uint32_t kBlendVertexBytes = 44;
    inline constexpr uint32_t kBlendVertexNormal = 12, kBlendVertexUv = 24, kBlendVertexColor = 32;

    /// A chunk's blend batch (MCBB, 20 bytes): its mesh, its run of the mesh's indices and vertices (from the mesh's).
    struct BlendBatch
    {
        uint32_t mesh;
        uint32_t indexCount, indexFirst;
        uint32_t vertexCount, vertexFirst;
    };
    static_assert(sizeof(BlendBatch) == 20);
    inline constexpr uint32_t kBlendBatchBytes = sizeof(BlendBatch);

    /// Why a blend batch is not drawn, or kFits: its mesh in the tile, the mesh's runs inside MBMI and MBNV, the
    /// batch's inside the mesh's (a whole number of triangles), every index inside the batch's vertices.
    enum class BlendFit : uint8_t
    {
        kFits,
        kNoMesh,
        kMeshOutside,
        kBatchOutside,
        kIndexOutside,
    };
    inline BlendFit FitBlendBatch(const BlendBatch& batch, const BlendMesh* meshes, uint32_t meshCount, uint32_t vertexCount,
                                  const uint16_t* indices, uint32_t indexCount)
    {
        if (batch.mesh >= meshCount)
            return BlendFit::kNoMesh;
        BlendMesh mesh;
        std::memcpy(&mesh, meshes + batch.mesh, sizeof mesh);
        if (uint64_t{mesh.indexFirst} + mesh.indexCount > indexCount || uint64_t{mesh.vertexFirst} + mesh.vertexCount > vertexCount)
            return BlendFit::kMeshOutside;
        if (!batch.indexCount || batch.indexCount % 3 || !batch.vertexCount || uint64_t{batch.indexFirst} + batch.indexCount > mesh.indexCount ||
            uint64_t{batch.vertexFirst} + batch.vertexCount > mesh.vertexCount || uint64_t{batch.vertexFirst} + batch.vertexCount > 0x10000)
            return BlendFit::kBatchOutside;
        const uint16_t* run = indices + mesh.indexFirst + batch.indexFirst;
        for (uint32_t k = 0; k < batch.indexCount; ++k)
            if (run[k] < batch.vertexFirst || run[k] >= batch.vertexFirst + batch.vertexCount)
                return BlendFit::kIndexOutside;
        return BlendFit::kFits;
    }

    /// A chunk's blend batches where they lie in the root (its MCNK's MCBB), or null (count 0) for a chunk without.
    const BlendBatch* BlendBatchesOf(const SplitArea& split, uint32_t chunk, uint32_t& count);

    /// The root's blend meshes kept where they lie (MBMH, MBNV, MBMI): none unless all three are there.
    void KeepBlendMeshes(const SplitTables& tables, SplitArea& split);
}
