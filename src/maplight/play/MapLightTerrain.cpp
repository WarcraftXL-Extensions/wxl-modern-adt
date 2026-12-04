// SPDX-License-Identifier: GPL-3.0-or-later
// The map lights of the world's scene (see MapLightScene.hpp): MapLightTerrainVS, the terrain's own vertex program with every map
// light reaching the chunk.

#include "maplight/play/MapLightSceneShared.hpp"

#include "draw/Gx.hpp"
#include "draw/Programs.hpp"

#include "wxl/Log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace wxl_modern_adt::maplight
{
    using namespace detail;

    namespace
    {
        /// The ground's box of a render chunk: its one or two CMapChunk (+0x10, +0x14, as CMapRenderChunk::AddBatch 0x007B7AF0
        /// reads them), x and y from each one's box (+0x4C: the tile's square, never raised), z from its 145 heights (+0x11C)
        /// above its corner (+0x7C), as CMapChunk's own box is made before doodads raise its top (MapChunk.cpp: 29 x 5
        /// heights, + m_topLeftCoords.z).
        bool GroundBox(const void* renderChunk, Box& out)
        {
            const auto* rc = static_cast<const gen::CMapRenderChunk*>(renderChunk);
            bool any = false;
            for (const gen::CMapChunk* chunk : rc->m_mapChunks) {
                if (!chunk)
                    continue;
                const float* h = chunk->m_height;
                if (!h)
                    return false;
                float lo = h[0], hi = h[0];
                for (int k = 1; k < 145; ++k)
                    lo = std::min(lo, h[k]), hi = std::max(hi, h[k]);
                const Box b{{chunk->m_bbox.b.x, chunk->m_bbox.b.y, lo + chunk->m_topLeftCoords.z},
                            {chunk->m_bbox.t.x, chunk->m_bbox.t.y, hi + chunk->m_topLeftCoords.z}};
                if (!std::isfinite(b.b.z) || !std::isfinite(b.t.z))
                    return false;
                if (!any)
                    out = b;
                else
                    out = {{std::min(out.b.x, b.b.x), std::min(out.b.y, b.b.y), std::min(out.b.z, b.b.z)},
                           {std::max(out.t.x, b.t.x), std::max(out.t.y, b.t.y), std::max(out.t.z, b.t.z)}};
                any = true;
            }
            return any;
        }

        /// GroundBox's x and y alone (the chunks' squares joined, the same numbers), without reading the heights: what a kept
        /// ground is found by (MapLightTerrainKeep). False where GroundBox is without reading a height: no chunk, or one
        /// without heights.
        bool GroundSquare(const void* renderChunk, float (&out)[4])
        {
            const auto* rc = static_cast<const gen::CMapRenderChunk*>(renderChunk);
            bool any = false;
            for (const gen::CMapChunk* chunk : rc->m_mapChunks) {
                if (!chunk)
                    continue;
                if (!chunk->m_height)
                    return false;
                const float bx = chunk->m_bbox.b.x, by = chunk->m_bbox.b.y, tx = chunk->m_bbox.t.x, ty = chunk->m_bbox.t.y;
                if (!any)
                    out[0] = bx, out[1] = by, out[2] = tx, out[3] = ty;
                else
                    out[0] = std::min(out[0], bx), out[1] = std::min(out[1], by), out[2] = std::max(out[2], tx), out[3] = std::max(out[3], ty);
                any = true;
            }
            return any;
        }
        bool g_terrainRefusedTold = false;
        uint32_t g_groundGiven = 0;
    }

    namespace detail
    {
        TerrainCount g_terrain;

        /// After the client's CMapRenderChunk::SetVertexShader (it bound CMap::vertexShader_Terrain[index] and its rows c0-c36,
        /// 0x007D0050): ours beside the same permutation without its point lights bit, every map light reaching the chunk's
        /// sphere (+0x24) in c49 on.
        void TerrainProgram(const void* renderChunk)
        {
            Pool* pool = g_active;
            if (!pool || !g_options.on || !renderChunk) {
                ++g_terrain.noLights;
                return;
            }
            const void* bound = draw::gx::State(gen::GxRs_VertexShader);
            const auto* table = reinterpret_cast<const void* const*>(off::CMap::vertexShader_Terrain);
            int index = -1;
            for (int k = 0; k < 128 && index < 0; ++k)
                index = bound && table[k] == bound ? k : -1;
            if (index < 0) {
                ++g_terrain.otherProgram;
                return;
            }
            gen::CGxShader* ours = draw::programs::TerrainLightsVertex(static_cast<uint32_t>(index) & 63u);
            if (!ours) {
                ++g_terrain.refused;
                if (!g_terrainRefusedTold) {
                    g_terrainRefusedTold = true;
                    wxl::Log::Warn("map lights terrain: TerrainLightsVertex:{} not made: the terrain keeps the client's program and "
                                   "its 3 lights", index & 63);
                }
                return;
            }
            // The ground's box: the chunks' heights (not the render chunk's sphere +0x24, whose box's top the doodads raise).
            const uint64_t t0 = Ticks();
            // MapLightTerrainKeep: the ground and the lights reaching it are the chunk's and the map's alone (its heights, the
            // lights made: nothing of the frame), so those kept for the chunks' square are given; one in kCheckEvery given is
            // worked out again and compared. A chunk reached by more lights than the program reads is never kept: its weakest
            // are left out by the frame's colours (InBox).
            float square[4];
            const bool keepable = g_options.terrainKeep && pool->keepable && g_generation != 0 && GroundSquare(renderChunk, square);
            const KeptGround* kept = keepable ? g_grounds.Find(square, g_generation, g_frame) : nullptr;
            const bool given = kept && (++g_groundGiven % kCheckEvery) != 0;
            Box box;
            const bool ground = given || GroundBox(renderChunk, box);
            if (given)
                box = {{square[0], square[1], kept->low}, {square[2], square[3], kept->high}};
            if (!ground) {
                const float* sphere = reinterpret_cast<const float*>(static_cast<const uint8_t*>(renderChunk) + 0x24);
                box = {{sphere[0] - sphere[3], sphere[1] - sphere[3], sphere[2] - sphere[3]},
                       {sphere[0] + sphere[3], sphere[1] + sphere[3], sphere[2] + sphere[3]}};
                ++g_terrain.noHeights;
            } else {
                const float sphereTop = reinterpret_cast<const float*>(static_cast<const uint8_t*>(renderChunk) + 0x24)[2] +
                                        reinterpret_cast<const float*>(static_cast<const uint8_t*>(renderChunk) + 0x24)[3];
                g_terrain.raised += sphereTop > box.t.z + 0.5f * (box.t.x - box.b.x) + 30.0f ? 1 : 0;
            }
            static std::vector<Pick> picks;
            const SceneLight* first = pool->lights.get();
            const uint64_t t1 = Ticks();
            uint32_t reached = 0, count = 0;
            if (given) {
                reached = count = kept->count;
                ++g_cost.groundGiven;
            } else {
                reached = InBox(*pool, box, picks, kTerrainMaxLights);
                count = static_cast<uint32_t>(std::min<size_t>(picks.size(), kTerrainMaxLights));
                if (keepable && ground && reached <= kTerrainMaxLights) {
                    KeptGround now;
                    now.low = box.b.z, now.high = box.t.z;
                    now.count = static_cast<uint16_t>(count);
                    for (uint32_t k = 0; k < count; ++k)
                        now.light[k] = static_cast<uint16_t>(static_cast<const SceneLight*>(picks[k].light) - first);
                    const bool same = kept && *kept == now;
                    if (kept) {
                        ++g_cost.groundChecked;
                        g_cost.groundDiffering += same ? 0 : 1;
                    } else
                        ++g_cost.groundMade;
                    if (!same)
                        g_grounds.Store(square, g_generation, g_frame) = now;
                } else {
                    g_cost.groundPast += keepable && ground ? 1 : 0;
                    if (kept) { // a kept ground whose chunk has no ground any more, or more lights: never on one map's lights
                        ++g_cost.groundChecked;
                        ++g_cost.groundDiffering;
                    }
                }
            }
            const uint64_t t2 = Ticks();
            g_terrain.truncated += reached > kTerrainMaxLights ? 1 : 0;
            static float rows[(1 + 4 * kTerrainMaxLights) * 4];
            rows[0] = static_cast<float>(count), rows[1] = rows[2] = rows[3] = 0.0f;
            const Vec3 camera = Camera();
            for (uint32_t k = 0; k < count; ++k) {
                const size_t i = given ? kept->light[k] : static_cast<size_t>(static_cast<const SceneLight*>(picks[k].light) - first);
                const SceneLight& l = first[i];
                LightRows(rows + 4 + 16 * k, l.position, camera, pool->ends[i], l.colour, {l.constant, l.linear, l.quadratic},
                          pool->spot[i] ? &pool->cones[i] : nullptr);
            }
            draw::gx::Rows(gen::GxSh_Vertex, kTerrainCountRow, rows, 1 + 4 * count);
            draw::gx::Bind(gen::GxRs_VertexShader, ours);
            const uint64_t t3 = Ticks();
            g_terrain.groundTicks += t1 - t0, g_terrain.inBoxTicks += t2 - t1, g_terrain.rowsTicks += t3 - t2;
            g_terrain.worst = std::max<uint64_t>(g_terrain.worst, t3 - t0);
            ++g_terrain.chunks;
            g_terrain.lights += count;
            g_terrain.maxLights = std::max<uint64_t>(g_terrain.maxLights, reached);
        }
    }
}
