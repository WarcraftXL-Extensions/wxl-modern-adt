// SPDX-License-Identifier: GPL-3.0-or-later
// Blend meshes drawn with their chunks: each MCBB batch with the placed map object's matrix and material, over the
// chunk's own terrain mix, straight from the root's vertices and indices.

#include "draw/BlendMeshes.hpp"

#include "bind/ChunkLayers.hpp"
#include "bind/SplitTile.hpp"
#include "draw/Gx.hpp"
#include "draw/Heights.hpp"
#include "draw/ProgramSlots.hpp"
#include "draw/Programs.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/free/G.hpp"

#include <cstring>
#include <vector>

namespace wxl_modern_adt::draw
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        BlendCounters g_counters;
        bool g_toldNotPlaced = false, g_toldNoMaterial = false, g_toldBadRange = false;
        char g_toldMap[64] = {};
        std::vector<uint16_t> g_rebased;   // a batch's indices from its first vertex (the device copies them at once)

        const float* VertexRow(uint32_t row)
        {
            return reinterpret_cast<const float*>(off::CMapRenderChunk::s_vertexShaderConsts) + 4 * row;
        }

        CMapObjDef* Placed(uint32_t uniqueId)
        {
            const auto ptr = reinterpret_cast<CMapObjDef*(__fastcall*)(void*, void*, uint32_t, const void*)>(
                off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            return ptr(reinterpret_cast<void*>(off::CMap::mapObjDefHash), nullptr, uniqueId,
                       reinterpret_cast<const void*>(off::CMap::s_mapObjDefHashKey));
        }

        /// The texture of material `index` of a loaded map object (its material made as its own batches make it),
        /// or null: not loaded yet (`missing` false) or no such material (`missing` true).
        CTexture* MaterialTexture(CMapObj* mapObj, uint32_t index, bool& missing)
        {
            missing = false;
            if (!mapObj || !mapObj->m_materialList)
                return nullptr;
            if (index >= static_cast<uint32_t>(mapObj->m_materialsCount) || index > 255) {
                missing = true;
                return nullptr;
            }
            SMOMaterial& material = mapObj->m_materialList[index];
            auto** textures = reinterpret_cast<CTexture**>(&material.m_runTimeData[2]);
            if (!textures[0])
                reinterpret_cast<void(__fastcall*)(CMapObj*, void*, int32_t)>(off::CMapObj::CreateMaterial)(
                    mapObj, nullptr, static_cast<int32_t>(index));
            return textures[0];
        }

        void Once(bool& told, const char* what, uint32_t value)
        {
            if (told)
                return;
            told = true;
            wxl::Log::Warn("blend meshes: {} (first: {}): left out", what, value);
        }

        /// Once a map: the draw is a reconstruction.
        void TellMap()
        {
            const char* map = reinterpret_cast<const char*>(off::CMap::mapName);
            if (std::strncmp(g_toldMap, map, sizeof g_toldMap - 1) == 0)
                return;
            std::strncpy(g_toldMap, map, sizeof g_toldMap - 1);
            wxl::Log::Info("blend meshes of {}: drawn by a reconstruction (no newer client's program for them could be read)", map);
        }
    }

    void DrawBlendMeshes(CMapRenderChunk* renderChunk)
    {
        if (!g_blend.on)
            return;
        const uint32_t layers = renderChunk->m_layersCount;
        if (layers < 1 || layers > 4)
            return;

        // The map chunks' batches, if any: nothing changes for a chunk without them.
        const bind::SplitArea* splits[2] = {};
        bool any = false;
        for (uint32_t m = 0; m < 2; ++m) {
            const CMapChunk* chunk = renderChunk->m_mapChunks[m];
            const bind::SplitArea* split = chunk ? bind::SplitOfChunk(chunk) : nullptr;
            const uint32_t i = chunk ? bind::ChunkIndex(chunk) : 0;
            if (split && split->blendMeshCount && (split->chunks->blendChunks[i / 32] & (1u << (i % 32))))
                splits[m] = split, any = true;
        }
        if (!any)
            return;
        TellMap();

        const bool big = (reinterpret_cast<const SMMapHeader*>(off::CMap::header)->m_flags & 0x4) != 0;
        const bool env = (renderChunk->m_layers[0].m_flags & 0x400) != 0;
        const bool height = HeightMap() && layers > 1;
        CGxShader* vertex = programs::BlendMeshVertex();
        CGxShader* pixel = programs::BlendMeshPixel(BlendProgramIndex(layers, big, env, height));
        if (!vertex || !pixel) {
            ++g_counters.noProgram;
            return;
        }

        // The chunk's terrain: its layers, alpha texture and heights where the program reads them.
        const slots::Map map = slots::BlendMeshMap(layers, height);
        const int8_t materialSlot = map.material;
        CGxTex* blendTex = renderChunk->m_terrainBlendTexture ? gx::GxTex(renderChunk->m_terrainBlendTexture, 1) : nullptr;
        if (!blendTex || materialSlot < 0)
            return;
        void* const vertexShader = gx::State(GxRs_VertexShader);
        void* const pixelShader = gx::State(GxRs_PixelShader);
        void* const culling = gx::State(GxRs_Culling);
        for (uint32_t k = 0; k < layers; ++k) {
            CGxTex* tex = renderChunk->m_layers[k].m_texture ? gx::GxTex(renderChunk->m_layers[k].m_texture, 0) : nullptr;
            gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + map.layer[k]), tex);
            if (tex)
                gx::Wrap(tex);
        }
        gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + map.blend), blendTex);
        if (height) {
            float rows[5][4] = {{1, 0, 0, 0}};
            for (uint32_t k = 0; k < layers; ++k) {
                const TextureHeight h = HeightOf(renderChunk->m_mapChunks[0], static_cast<uint32_t>(renderChunk->m_layers[k].m_textureId));
                CGxTex* tex = h.texture && !(k == 0 && env) ? gx::GxTex(h.texture, 0) : nullptr;
                rows[1][k] = tex ? h.scale : 0.0f;
                rows[3][k] = h.offset;
                gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + map.height[k]), tex ? tex : blendTex);
                if (tex)
                    gx::Wrap(tex);
            }
            gx::Rows(GxSh_Pixel, slots::kHeightOnRow, &rows[0][0], 5);
        }
        const float shade[4] = {g_blend.vertexColor ? 1.0f : 0.0f, 0, 0, 0};
        gx::Rows(GxSh_Vertex, kBlendShadeRow, shade, 1);
        gx::Rows(GxSh_Vertex, kBlendAlphaScaleRow, VertexRow(18 + layers), 1);
        gx::Rows(GxSh_Vertex, kBlendAlphaOffsetRow, VertexRow(13 + layers), 1);
        gx::Bind(GxRs_VertexShader, vertex);
        gx::Bind(GxRs_PixelShader, pixel);
        // Both faces: a mesh's winding is not the terrain's to know, and it lies on the ground seen from above.
        gx::Set(GxRs_Culling, 0);

        const auto vertexPtr = reinterpret_cast<void(__cdecl*)(uint32_t, const void*, uint32_t, const void*, uint32_t, const void*, uint32_t,
                                                               const void*, uint32_t, const void*, uint32_t)>(off::GxPrimVertexPtr_682400);
        const auto indexPtr = reinterpret_cast<void(__cdecl*)(uint32_t, const uint16_t*)>(off::GxPrimIndexPtr);
        const CMapObjDef* lastDef = nullptr;
        for (uint32_t m = 0; m < 2; ++m) {
            const bind::SplitArea* split = splits[m];
            if (!split)
                continue;
            uint32_t count = 0;
            const bind::BlendBatch* batches = bind::BlendBatchesOf(*split, bind::ChunkIndex(renderChunk->m_mapChunks[m]), count);
            const auto* meshes = reinterpret_cast<const bind::BlendMesh*>(split->blendMeshes);
            for (uint32_t b = 0; b < count; ++b) {
                bind::BlendBatch batch;
                std::memcpy(&batch, batches + b, sizeof batch);
                const bind::BlendFit fit = bind::FitBlendBatch(batch, meshes, split->blendMeshCount, split->blendVertexCount,
                                                               split->blendIndices, split->blendIndexCount);
                if (fit != bind::BlendFit::kFits) {
                    ++g_counters.badRange;
                    Once(g_toldBadRange, fit == bind::BlendFit::kNoMesh ? "a batch names a mesh the tile lacks"
                                         : fit == bind::BlendFit::kMeshOutside ? "a mesh's runs lie past MBMI or MBNV"
                                                                               : "a batch's indices or vertices lie outside its mesh's",
                         batch.mesh);
                    continue;
                }
                bind::BlendMesh mesh;
                std::memcpy(&mesh, meshes + batch.mesh, sizeof mesh);
                CMapObjDef* def = Placed(mesh.mapObjectId);
                if (!def) {
                    ++g_counters.notPlaced;
                    Once(g_toldNotPlaced, "a mesh's map object is not placed (its file absent, or its tile's placement left out)",
                         mesh.mapObjectId);
                    continue;
                }
                bool missing = false;
                CTexture* texture = MaterialTexture(def->m_owner, mesh.material, missing);
                CGxTex* materialTex = texture ? gx::GxTex(texture, 0) : nullptr;
                if (!materialTex) {
                    if (missing) {
                        ++g_counters.noMaterial;
                        Once(g_toldNoMaterial, "a mesh names a material its map object lacks", mesh.material);
                    } else
                        ++g_counters.notLoaded;   // the map object or its texture still loading: drawn once it is
                    continue;
                }
                if (def != lastDef) {
                    gx::Rows(GxSh_Vertex, kBlendPlacementRow, &def->m_mat.a0, 4);
                    lastDef = def;
                }
                gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + materialSlot), materialTex);
                gx::Wrap(materialTex);

                // The batch's vertices where the root keeps them; its indices from the batch's first vertex.
                const uint8_t* vertices = split->blendVertices + bind::kBlendVertexBytes * (mesh.vertexFirst + batch.vertexFirst);
                vertexPtr(batch.vertexCount, vertices, bind::kBlendVertexBytes, vertices + bind::kBlendVertexNormal, bind::kBlendVertexBytes,
                          vertices + bind::kBlendVertexColor, bind::kBlendVertexBytes, vertices + bind::kBlendVertexUv,
                          bind::kBlendVertexBytes, nullptr, 0);
                const uint16_t* indices = split->blendIndices + mesh.indexFirst + batch.indexFirst;
                g_rebased.resize(batch.indexCount);
                for (uint32_t k = 0; k < batch.indexCount; ++k)
                    g_rebased[k] = static_cast<uint16_t>(indices[k] - batch.vertexFirst);
                indexPtr(batch.indexCount, g_rebased.data());
                CGxBatch draw{GxPrim_Triangles, 0, batch.indexCount, 0, static_cast<uint16_t>(batch.vertexCount - 1)};
                gx::Draw(&draw);
                ++g_counters.drawn;
            }
        }

        // Every state put back: the client's programs and culling, the samplers this draw took past the client's own.
        gx::Bind(GxRs_VertexShader, vertexShader);
        gx::Bind(GxRs_PixelShader, pixelShader);
        gx::Set(GxRs_Culling, culling);
        for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
            if (map.height[k] >= 0)
                gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + map.height[k]), nullptr);
        gx::Bind(static_cast<EGxRenderState>(GxRs_Texture0 + materialSlot), nullptr);
    }

    BlendCounters BlendNow() { return g_counters; }

    void ResetBlendCounters()
    {
        g_counters = {};
        g_toldNotPlaced = g_toldNoMaterial = g_toldBadRange = false;
        g_toldMap[0] = 0;
    }
}
