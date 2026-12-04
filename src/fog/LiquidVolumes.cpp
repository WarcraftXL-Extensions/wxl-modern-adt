// SPDX-License-Identifier: GPL-3.0-or-later
// The fog volumes of the liquids (see RetailFog.hpp for the moment and the order, LiquidFogModel.hpp for their formulas): the
// Direct3D 9 draws made of the chunks the client prepared, and the same volumes as sources of the native volumetric fog.

#include "fog/FogShared.hpp"

#include "bind/Liquids.hpp"
#include "draw/ClientTexture.hpp"
#include "fog/FogStyles.hpp"
#include "fog/LiquidFogModel.hpp"
#include "limits/LiquidInstances.hpp"
#include "water/WaterModel.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/free/G.hpp"

#include <d3d9.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace off = ::wxl::offsets;

    namespace
    {
        constexpr uint32_t kMaxVolumes = 128;
        constexpr uint32_t kMaxVertices = 64 * 6 * 128;

        /// A fog type's row and noise, found at its first volume.
        struct TypeInfo
        {
            uint32_t type = 0;
            const char* name = "";
            const char* noiseName = "";
            void* handle = nullptr;
            bool tried = false;
            VolumeParams params;
            bool told = false;
            bool waitingTold = false;
            bool nativeTold = false;
        };
        std::vector<TypeInfo> g_types;

        TypeInfo* TypeOf(uint32_t type)
        {
            for (TypeInfo& t : g_types)
                if (t.type == type)
                    return &t;
            const auto& db = *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
            if (!db.m_recordsById || static_cast<int32_t>(type) < db.m_minID || static_cast<int32_t>(type) > db.m_maxID)
                return nullptr;
            const LiquidTypeRec* row = db.m_recordsById[type - db.m_minID];
            if (!row)
                return nullptr;
            TypeInfo info;
            info.type = type;
            info.name = row->m_name ? row->m_name : "";
            info.noiseName = row->m_texture[0] ? row->m_texture[0] : "";
            info.params = VolumeOf(row->m_float, static_cast<uint32_t>(row->m_color[0]));
            g_types.push_back(info);
            return &g_types.back();
        }

        CMapArea* AreaOf(CMapChunk* chunk)
        {
            const TSLink_CMapBaseObjLink& head = chunk->m_parentLinkList.m_terminator;
            CMapBaseObjLink* link = (reinterpret_cast<uintptr_t>(head.m_next) & 1) ? nullptr : head.m_next;
            return link ? static_cast<CMapArea*>(link->m_ref) : nullptr;
        }
        std::vector<VolumeVertex> g_scratch;
        std::vector<device::VolumeVertex> g_vertices;
    }

    namespace detail
    {
        std::vector<CMapChunk*> g_chunks;
        std::vector<device::VolumeDraw> g_draws;

        /// This frame's fog volumes as draws (their vertices in g_vertices), from the chunks the client prepared.
        void BuildVolumes(const C3Vector& camera, float seconds, VolumeTally& tally)
        {
            g_vertices.clear();
            g_draws.clear();
            if (g_scratch.size() < 6 * 64)
                g_scratch.resize(6 * 64);
            struct Pending
            {
                size_t first, count;
                TypeInfo* type;
                float distance;
            };
            Pending pending[kMaxVolumes];
            uint32_t pendingCount = 0;
            // A chunk prepared twice in a frame is drawn once.
            std::sort(g_chunks.begin(), g_chunks.end());
            g_chunks.erase(std::unique(g_chunks.begin(), g_chunks.end()), g_chunks.end());
            for (CMapChunk* chunk : g_chunks) {
                CMapArea* area = chunk ? AreaOf(chunk) : nullptr;
                if (!area || !area->m_liquid)
                    continue;
                bind::FogVolume volumes[8];
                const uint32_t found = bind::FogVolumes(area->m_liquid, static_cast<uint32_t>(chunk->m_aIndex.x),
                                                        static_cast<uint32_t>(chunk->m_aIndex.y), volumes, 8);
                const limits::Liquids m = bind::LiquidsOf(area->m_liquid);
                for (uint32_t k = 0; k < found && pendingCount < kMaxVolumes; ++k) {
                    limits::Instance i;
                    std::memcpy(&i, volumes[k].instance, sizeof i);
                    const int32_t format = limits::VertexFormat(m, i);
                    if (!limits::InstanceFits(m, i, format))
                        continue;
                    TypeInfo* type = TypeOf(i.type);
                    if (!type)
                        continue;
                    const float* heights = (i.verticesAt && format != limits::kDepthOnly) ? reinterpret_cast<const float*>(m.data + i.verticesAt) : nullptr;
                    const uint8_t* exists = i.existsAt ? m.data + i.existsAt : nullptr;
                    const uint32_t n = BuildSurface(chunk->m_topLeftCoords.x, chunk->m_topLeftCoords.y, i.x, i.y, i.width, i.height, heights,
                                                    i.maxHeight, exists, g_scratch.data(), static_cast<uint32_t>(g_scratch.size()));
                    if (!n || g_vertices.size() + n > kMaxVertices)
                        continue;
                    const size_t first = g_vertices.size();
                    float cx = 0, cy = 0, cz = 0;
                    for (uint32_t v = 0; v < n; ++v) {
                        const VolumeVertex& s = g_scratch[v];
                        // Continuous over chunks: the grid in cells of the world, along the instance's x then y.
                        g_vertices.push_back({s.x - camera.x, s.y - camera.y, s.z - camera.z, -s.y / kCellYards, -s.x / kCellYards});
                        cx += s.x, cy += s.y, cz += s.z;
                    }
                    cx /= static_cast<float>(n), cy /= static_cast<float>(n), cz /= static_cast<float>(n);
                    const float dx = cx - camera.x, dy = cy - camera.y, dz = cz - camera.z;
                    pending[pendingCount++] = {first, n, type, std::sqrt(dx * dx + dy * dy + dz * dz)};
                    tally.cells += n / 6;
                }
            }
            // The draws once the vertices are all in (their storage no longer moves).
            for (uint32_t p = 0; p < pendingCount; ++p) {
                TypeInfo& type = *pending[p].type;
                draw::MakeClientTexture(type.noiseName, type.handle, type.tried, "fog volumes");
                bool loaded = false;
                CGxTex* tex = draw::LoadedTexture(type.handle, loaded);
                auto* noise = static_cast<IDirect3DBaseTexture9*>(loaded ? draw::D3dTextureMade(tex, "fog volumes") : nullptr);
                if (!noise) {
                    ++tally.waiting;
                    if (!type.waitingTold && type.handle) {
                        type.waitingTold = true;
                        wxl::Log::Info("fog volumes: type {} ({}) waits for its noise {} (Texture[0]) to load", type.type, type.name, type.noiseName);
                    } else if (!type.handle) {
                        Tell(kNoTexture, "a fog volume type names no noise texture it could make (Texture[0]): left out");
                    }
                    continue;
                }
                const VolumeParams& v = type.params;
                device::VolumeDraw d{};
                d.vertices = g_vertices.data() + pending[p].first;
                d.count = static_cast<uint32_t>(pending[p].count);
                d.noise = noise;
                d.colour[0] = v.colour[0], d.colour[1] = v.colour[1], d.colour[2] = v.colour[2], d.colour[3] = 1.0f;
                d.volume[0] = v.density;
                d.volume[1] = DistanceFactor(pending[p].distance, v.falloff);
                water::LayerMatrix(v.scaleA, v.angleA, reinterpret_cast<float(&)[4]>(d.layerA));
                water::LayerMatrix(v.scaleB, v.angleB, reinterpret_cast<float(&)[4]>(d.layerB));
                // The layers scroll along their own u: a chosen reading, speed in texture lengths a second (wrapped).
                const double a = static_cast<double>(v.speedA) * seconds, b = static_cast<double>(v.speedB) * seconds;
                d.offsets[0] = static_cast<float>(a - std::floor(a));
                d.offsets[2] = static_cast<float>(b - std::floor(b));
                g_draws.push_back(d);
                ++tally.volumes;
                uint32_t slot = 0;
                while (slot < tally.typeCount && tally.types[slot] != type.type)
                    ++slot;
                if (slot == tally.typeCount && tally.typeCount < 8)
                    tally.types[tally.typeCount++] = type.type;
                if (slot < 8)
                    ++tally.counts[slot];
                if (!type.told) {
                    type.told = true;
                    wxl::Log::Info("fog volumes: type {} ({}) drawn by the retail liquid fog (liquidfog 004): colour ({:.3f}, {:.3f}, {:.3f}) from "
                                   "Color[0] times its alpha (cb1[18]), density {:.4g} (Float[1], cb1[17].y), falloff {:.4g} a yard (Float[0], "
                                   "cb1[17].x, with the camera's distance as cb1[16].z), noise {} (Texture[0]) in two layers: scale {:.3g} per cell "
                                   "(Float[3]) at {:.3g} a second (Float[9]), scale {:.3g} (Float[4]) turned {:.3g} degrees (Float[5]) at {:.3g} a "
                                   "second (Float[10]); every column not confirmed",
                                   type.type, type.name, v.colour[0], v.colour[1], v.colour[2], v.density, v.falloff, type.noiseName, v.scaleA,
                                   v.speedA, v.scaleB, v.angleB, v.speedB);
                }
            }
        }

        void TellVolumes(const VolumeTally& t)
        {
            static uint32_t s_volumes = ~0u, s_cells = ~0u;
            static uint64_t s_last = 0;
            const uint64_t now = GetTickCount64();
            if ((t.volumes == s_volumes && t.cells == s_cells) || (s_last && now - s_last < 1000))
                return;
            s_volumes = t.volumes;
            s_cells = t.cells;
            s_last = now;
            char text[200] = "";
            size_t at = 0;
            for (uint32_t k = 0; k < t.typeCount && at + 24 < sizeof text; ++k)
                at += static_cast<size_t>(std::snprintf(text + at, sizeof text - at, " %u x%u", t.types[k], t.counts[k]));
            wxl::Log::Info("fog volumes: {} drawn ({} cells) of {} chunks prepared, by type:{}{}", t.volumes, t.cells, g_chunks.size(),
                           t.typeCount ? text : " none", t.waiting ? " (some wait for their noise texture)" : "");
        }

        /// This frame's liquid fog volumes as sources of the native volumetric fog, in place of their Direct3D 9
        /// surfaces: each fog instance of the chunks the client prepared a rectangle of the liquid grid (CreateVertXY's
        /// corners) under its surface (its four corners' heights, the instance's highest without heights), its type's colour
        /// and density times the distance factor (fog/LiquidFogModel.hpp VolumeOf, DistanceFactor: the columns as the Direct3D
        /// 9 pass reads them); the flat ones of a type side by side at one height joined into one; nearest first. The noise's
        /// two layers are the nearest's type's (scales, angle, speeds as the Direct3D 9 pass). Returns the instances found.
        uint32_t NativeLiquids(const C3Vector& camera, const styles::Style& style, volumetric::Sources& out)
        {
            out.liquids.clear();
            if (g_chunks.empty())
                return 0;
            std::sort(g_chunks.begin(), g_chunks.end());
            g_chunks.erase(std::unique(g_chunks.begin(), g_chunks.end()), g_chunks.end());
            struct Item
            {
                volumetric::LiquidFog fog;
                TypeInfo* type;
                float distance;
                bool flat;
            };
            std::vector<Item> items;
            uint32_t found = 0;
            for (CMapChunk* chunk : g_chunks) {
                CMapArea* area = chunk ? AreaOf(chunk) : nullptr;
                if (!area || !area->m_liquid)
                    continue;
                bind::FogVolume volumes[8];
                const uint32_t n = bind::FogVolumes(area->m_liquid, static_cast<uint32_t>(chunk->m_aIndex.x), static_cast<uint32_t>(chunk->m_aIndex.y),
                                                    volumes, 8);
                const limits::Liquids m = bind::LiquidsOf(area->m_liquid);
                for (uint32_t k = 0; k < n; ++k) {
                    limits::Instance i;
                    std::memcpy(&i, volumes[k].instance, sizeof i);
                    const int32_t format = limits::VertexFormat(m, i);
                    if (!limits::InstanceFits(m, i, format) || !i.width || !i.height)
                        continue;
                    TypeInfo* type = TypeOf(i.type);
                    if (!type)
                        continue;
                    ++found;
                    const float* heights = (i.verticesAt && format != limits::kDepthOnly) ? reinterpret_cast<const float*>(m.data + i.verticesAt) : nullptr;
                    const uint32_t cols = i.width + 1u;
                    auto height = [&](uint32_t row, uint32_t col) { return heights ? heights[row * cols + col] : i.maxHeight; };
                    const float left = chunk->m_topLeftCoords.x, top = chunk->m_topLeftCoords.y;
                    Item it;
                    volumetric::LiquidFog& f = it.fog;
                    // CreateVertXY: vertex (row r, column c) at x = left - (r + y offset) cells, y = top - (c + x offset) cells.
                    f.rect[0] = left - static_cast<float>(i.y + i.height) * kCellYards;
                    f.rect[2] = left - static_cast<float>(i.y) * kCellYards;
                    f.rect[1] = top - static_cast<float>(i.x + i.width) * kCellYards;
                    f.rect[3] = top - static_cast<float>(i.x) * kCellYards;
                    f.heights[0] = height(i.height, i.width);   // x min, y min
                    f.heights[1] = height(0, i.width);          // x max, y min
                    f.heights[2] = height(i.height, 0);         // x min, y max
                    f.heights[3] = height(0, 0);                // x max, y max
                    const float lo = std::min({f.heights[0], f.heights[1], f.heights[2], f.heights[3]});
                    const float hi = std::max({f.heights[0], f.heights[1], f.heights[2], f.heights[3]});
                    it.flat = hi - lo < 0.05f;
                    const float cx = 0.5f * (f.rect[0] + f.rect[2]) - camera.x, cy = 0.5f * (f.rect[1] + f.rect[3]) - camera.y, cz = hi - camera.z;
                    it.distance = std::sqrt(cx * cx + cy * cy + cz * cz);
                    const VolumeParams& v = type->params;
                    std::memcpy(f.colour, v.colour, sizeof f.colour);
                    f.density = v.density * DistanceFactor(it.distance, v.falloff) * style.liquidFogDensity;
                    it.type = type;
                    items.push_back(it);
                }
            }
            // The flat ones of a type at one height that share a whole side, joined (a chunk's instance is its 8 x 8 cells).
            for (bool joined = true; joined;) {
                joined = false;
                for (size_t a = 0; a < items.size() && !joined; ++a)
                    for (size_t b = a + 1; b < items.size() && !joined; ++b) {
                        Item& p = items[a];
                        const Item& q = items[b];
                        if (!p.flat || !q.flat || p.type != q.type || std::fabs(p.fog.heights[0] - q.fog.heights[0]) > 0.05f)
                            continue;
                        const float* r = p.fog.rect;
                        const float* s = q.fog.rect;
                        const bool sameY = std::fabs(r[1] - s[1]) < 0.01f && std::fabs(r[3] - s[3]) < 0.01f;
                        const bool sameX = std::fabs(r[0] - s[0]) < 0.01f && std::fabs(r[2] - s[2]) < 0.01f;
                        const bool besideX = sameY && (std::fabs(r[2] - s[0]) < 0.01f || std::fabs(s[2] - r[0]) < 0.01f);
                        const bool besideY = sameX && (std::fabs(r[3] - s[1]) < 0.01f || std::fabs(s[3] - r[1]) < 0.01f);
                        if (!besideX && !besideY)
                            continue;
                        const float areaP = (r[2] - r[0]) * (r[3] - r[1]), areaQ = (s[2] - s[0]) * (s[3] - s[1]);
                        p.fog.density = (p.fog.density * areaP + q.fog.density * areaQ) / (areaP + areaQ);
                        p.fog.rect[0] = std::min(r[0], s[0]), p.fog.rect[1] = std::min(r[1], s[1]);
                        p.fog.rect[2] = std::max(r[2], s[2]), p.fog.rect[3] = std::max(r[3], s[3]);
                        p.distance = std::min(p.distance, q.distance);
                        items.erase(items.begin() + static_cast<std::ptrdiff_t>(b));
                        joined = true;
                    }
            }
            std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.distance < b.distance; });
            for (const Item& it : items)
                out.liquids.push_back(it.fog);
            if (!items.empty()) {
                // The noise's layers of the nearest's type: the Direct3D 9 pass's matrices, its grid (u along -y, v along -x in
                // cells) folded with the camera into the offsets, layer B half a cell on, the layers scrolled along u.
                const VolumeParams& v = items.front().type->params;
                water::LayerMatrix(v.scaleA, v.angleA, out.liquidLayerA);
                water::LayerMatrix(v.scaleB, v.angleB, out.liquidLayerB);
                const double seconds = static_cast<double>(GetTickCount64() % 3600000ull) / 1000.0;
                const double gu = -static_cast<double>(camera.y) / kCellYards, gv = -static_cast<double>(camera.x) / kCellYards;
                const float* la = out.liquidLayerA;
                const float* lb = out.liquidLayerB;
                auto wrap = [](double x) { return static_cast<float>(x - std::floor(x)); };
                out.liquidOffsets[0] = wrap(gu * la[0] + gv * la[1] + static_cast<double>(v.speedA) * seconds);
                out.liquidOffsets[1] = wrap(gu * la[2] + gv * la[3]);
                out.liquidOffsets[2] = wrap((gu + 0.5) * lb[0] + (gv + 0.5) * lb[1] + static_cast<double>(v.speedB) * seconds);
                out.liquidOffsets[3] = wrap((gu + 0.5) * lb[2] + (gv + 0.5) * lb[3]);
                for (Item& it : items) {
                    TypeInfo& type = *it.type;
                    if (type.nativeTold)
                        continue;
                    type.nativeTold = true;
                    wxl::Log::Info("fog volumes (native): type {} ({}) a source of the volumetric fog: colour ({:.3f}, {:.3f}, {:.3f}), density {:.4g} "
                                   "a yard of view depth times the noise (Float[1]), falloff {:.4g} a yard of the camera's distance (Float[0]), down to "
                                   "{:.0f} yards under its surface; the noise two slices of the volumetric fog's own (density.blp in the Direct3D 9 "
                                   "pass) in its layers: scale {:.3g} at {:.3g} a second, scale {:.3g} turned {:.3g} degrees at {:.3g} a second; every "
                                   "column not confirmed",
                                   type.type, type.name, type.params.colour[0], type.params.colour[1], type.params.colour[2], type.params.density, type.params.falloff,
                                   volumetric::kLiquidDepth, type.params.scaleA, type.params.speedA, type.params.scaleB, type.params.angleB,
                                   type.params.speedB);
                }
            }
            return found;
        }
    }
}
