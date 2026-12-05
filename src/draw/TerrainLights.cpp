// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain's vertex program with every map light reaching the chunk (see TerrainLights.hpp).

#include "draw/TerrainLights.hpp"

#include "draw/Gx.hpp"
#include "draw/Programs.hpp"
#include "client/Types.hpp"
#include "lights/MapLightUse.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/abi/MapLight.h"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace wxl_modern_adt::draw::terrainlights
{
    namespace
    {
        namespace off = ::wxl::offsets;

        /// What the program reads from c49: the count row, then the lights' rows as the service writes them.
        struct TerrainRows
        {
            float count[4];
            WXL_MapLightRows lights[kMaxLights];
        };
        static_assert(sizeof(WXL_MapLightRows) == 64 && offsetof(TerrainRows, lights) == 16 && sizeof(TerrainRows) == 16 + 64 * kMaxLights);

        using SetVertexShaderFn = void(__cdecl*)(void* renderChunk, int32_t layerCount, int32_t a3);
        wxl::Hook<SetVertexShaderFn> g_setVertexShader;
        bool g_refusedTold = false;

        lights::MapLightUse& Map()
        {
            static lights::MapLightUse use("the terrain's vertex program");
            return use;
        }

        /// The ground's box of a render chunk, world coordinates: its one or two CMapChunk (+0x10, +0x14, as
        /// CMapRenderChunk::AddBatch 0x007B7AF0 reads them), x and y from each one's box (+0x4C: the tile's square, never raised),
        /// z from its 145 heights (+0x11C) above its corner (+0x7C), as CMapChunk's own box is made before doodads raise its top.
        /// The least corner in box[0..2], the greatest in box[3..5]; false when a chunk has no heights or one that is not finite.
        bool GroundBox(const void* renderChunk, float (&box)[6])
        {
            const auto* rc = static_cast<const client::CMapRenderChunk*>(renderChunk);
            bool any = false;
            for (const client::CMapChunk* chunk : rc->m_mapChunks) {
                if (!chunk)
                    continue;
                const float* h = chunk->m_height;
                if (!h)
                    return false;
                float lo = h[0], hi = h[0];
                for (int k = 1; k < 145; ++k)
                    lo = std::min(lo, h[k]), hi = std::max(hi, h[k]);
                const float own[6] = {chunk->m_bbox.b.x, chunk->m_bbox.b.y, lo + chunk->m_topLeftCoords.z,
                                      chunk->m_bbox.t.x, chunk->m_bbox.t.y, hi + chunk->m_topLeftCoords.z};
                if (!std::isfinite(own[2]) || !std::isfinite(own[5]))
                    return false;
                for (int a = 0; a < 3; ++a) {
                    box[a] = any ? std::min(box[a], own[a]) : own[a];
                    box[3 + a] = any ? std::max(box[3 + a], own[3 + a]) : own[3 + a];
                }
                any = true;
            }
            return any;
        }

        /// The render chunk's sphere (m_sphere) as a box: where a chunk has no heights to take the ground's box from.
        void SphereBox(const void* renderChunk, float (&box)[6])
        {
            const float* sphere = reinterpret_cast<const float*>(static_cast<const uint8_t*>(renderChunk) + ::wxl::offsets::CMapRenderChunk::fields::m_sphere);
            for (int a = 0; a < 3; ++a) {
                box[a] = sphere[a] - sphere[3];
                box[3 + a] = sphere[a] + sphere[3];
            }
        }

        /// After the client's CMapRenderChunk::SetVertexShader (it bound CMap::vertexShader_Terrain[index] and its rows c0-c36,
        /// 0x007D0050): ours beside the same permutation without its point lights bit, every map light reaching the chunk in
        /// c49 on.
        void TerrainProgram(const void* renderChunk)
        {
            if (!renderChunk)
                return;
            const void* bound = draw::gx::State(client::GxRs_VertexShader);
            const auto* table = reinterpret_cast<const void* const*>(off::CMap::vertexShader_Terrain);
            int index = -1;
            for (int k = 0; k < 128 && index < 0; ++k)
                index = bound && table[k] == bound ? k : -1;
            if (index < 0)
                return;
            client::CGxShader* ours = draw::programs::TerrainLightsVertex(static_cast<uint32_t>(index) & 63u);
            if (!ours) {
                if (!g_refusedTold) {
                    g_refusedTold = true;
                    wxl::Log::Warn("terrain lights: TerrainLightsVertex:{} not made: the terrain keeps the client's program and its 3 "
                                   "lights", index & 63);
                }
                return;
            }
            const wxl::MapLight* map = Map().Get();
            if (!map || !map->LightCount())
                return;
            // The ground's box: the chunks' heights (not the render chunk's sphere, whose top the doodads raise).
            float box[6];
            if (!GroundBox(renderChunk, box))
                SphereBox(renderChunk, box);
            const float* eye = reinterpret_cast<const float*>(off::CWorldScene::s_camPos);
            const float camera[3] = {eye[0], eye[1], eye[2]};
            static TerrainRows rows;
            const uint32_t count = map->InChunk(box, camera, rows.lights, kMaxLights);
            rows.count[0] = static_cast<float>(count);
            rows.count[1] = rows.count[2] = rows.count[3] = 0.0f;
            draw::gx::Rows(client::GxSh_Vertex, kCountRow, reinterpret_cast<const float*>(&rows), 1 + 4 * count);
            draw::gx::Bind(client::GxRs_VertexShader, ours);
        }

        void __cdecl SetVertexShader(void* renderChunk, int32_t layerCount, int32_t a3)
        {
            g_setVertexShader(renderChunk, layerCount, a3);
            TerrainProgram(renderChunk);
        }
    }

    bool Install()
    {
        if (!draw::programs::Ready(draw::programs::Feature::TerrainLights))
            return false;
        const bool hooked = g_setVertexShader.Attach("CMapRenderChunk::SetVertexShader (terrain lights)",
                                                     off::CMapRenderChunk::SetVertexShader, &SetVertexShader);
        if (!hooked)
            wxl::Log::Warn("terrain lights: CMapRenderChunk::SetVertexShader not hooked: the terrain keeps the client's program");
        return hooked;
    }
}
