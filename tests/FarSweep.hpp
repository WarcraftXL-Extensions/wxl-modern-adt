// SPDX-License-Identifier: GPL-3.0-or-later
// The far sweep's pieces: real tiles through the native area processing, chunk boxes as the client makes them, a
// camera frustum, the client's chunk fade walk.

#pragma once

#include "Check.hpp"
#include "FarClient.hpp"
#include "FarCreateFixture.hpp"
#include "SplitHarness.hpp"

#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

namespace sweep
{
    using namespace farfix;
    using test::Check;
    namespace files = test::farfiles;

    inline void* __stdcall Alloc(size_t size, const char*, int32_t, uint32_t) { return std::calloc(1, size); }
    inline void __fastcall LiquidCtor(void*, void*, const void*) {}
    inline void __fastcall LiquidSetData(void* self, void*, const void* data) { static_cast<Liquid::CAreaData*>(self)->m_data = static_cast<const uint8_t*>(data); }
    inline void* __fastcall MapObjHash(void*, void*, uint32_t, const void*) { return &harness::g_mapObjDef; }
    inline fake::Open g_present = {nullptr, 0};
    inline std::vector<uint8_t> g_empty;
    inline int32_t __stdcall OpenFile(const char* name, void** file)
    {
        if (fake::OpenFile(name, file))
            return 1;
        g_present = {&g_empty, 0};
        *file = &g_present;
        return 1;
    }
    inline int32_t __stdcall CloseFile(void* file) { return file == &g_present ? 1 : fake::CloseFile(file); }

    struct Loaded
    {
        CMapArea* area;
        int x, y;
        std::vector<CMapChunk*> chunks;
        std::vector<std::vector<uint32_t>> refs;  ///< each chunk's MCRD (MDDF indices)
    };

    inline std::string TileName(const std::string& folder, const std::string& map, int x, int y, const char* part)
    {
        return folder + "/" + map + "_" + std::to_string(x) + "_" + std::to_string(y) + part + ".adt";
    }

    /// A tile through the native area processing (its four files as their reads leave them).
    inline bool LoadTile(const std::string& folder, const std::string& map, int x, int y, Loaded& out)
    {
        std::vector<uint8_t> parts[4];
        const char* suffix[4] = {"", "_tex0", "_obj0", "_obj1"};
        for (int k = 0; k < 4; ++k)
            if (!files::ReadWhole(TileName(folder, map, x, y, suffix[k]), parts[k]) && k != 1)
                return false;
        out = {harness::NewArea(x, y), x, y, {}, {}};
        bind::SplitArea* split = bind::BeginSplit(out.area);
        for (int k = 0; k < 4; ++k)
        {
            void* buffer = fake::AllocBuffer(static_cast<int32_t>(parts[k].size()));
            std::memcpy(buffer, parts[k].data(), parts[k].size());
            split->files[k].buffer = buffer, split->files[k].size = static_cast<uint32_t>(parts[k].size());
        }
        out.area->m_fileBuffer = split->files[bind::kRoot].buffer;
        out.area->m_fileSize = static_cast<int32_t>(parts[0].size());
        native::CMapArea_ProcessIffChunks(out.area, nullptr);
        return bind::FindSplit(out.area) && bind::FindSplit(out.area)->farTable;
    }

    /// Chunk i's box as CMapChunk::CreateBounds makes it (world axes; heights from the root's MCVT).
    inline void ChunkBox(const Loaded& t, uint32_t i, float (&box)[6])
    {
        const uint8_t* root = static_cast<const uint8_t*>(t.area->m_fileBuffer);
        const uint32_t at = t.area->m_chunkInfo[i].m_offset;
        uint32_t size;
        std::memcpy(&size, root + at + 4, 4);
        wxl::formats::Chunk mcnk{wxl::formats::Tag("MCNK"), {root + at + 8, size}, at};
        float base;
        std::memcpy(&base, root + at + 8 + 0x68 + 8, 4);
        float low = 0.0f, high = 0.0f;
        for (const wxl::formats::Chunk& sub : wxl::formats::Inside(mcnk, 128))
            if (sub.tag == wxl::formats::Tag("MCVT"))
            {
                const auto heights = sub.Array<float>();
                low = high = heights.empty() ? 0.0f : heights[0];
                for (float h : heights)
                    low = std::fmin(low, h), high = std::fmax(high, h);
            }
        const int row = t.y * 16 + static_cast<int>(i / 16), col = t.x * 16 + static_cast<int>(i % 16);
        box[0] = 17066.666f - 33.333332f * (row + 1), box[3] = 17066.666f - 33.333332f * row;
        box[1] = 17066.666f - 33.333332f * (col + 1), box[4] = 17066.666f - 33.333332f * col;
        box[2] = base + low, box[5] = base + high;
    }

    struct Frustum
    {
        float camera[3], dir[3], right[3], up[3];
        float tanH = 1.0f, tanV = 0.5625f, nearZ = 0.2f, farZ = 1277.0f;

        static Frustum Looking(const float (&camera)[3], float yaw, float farZ)
        {
            Frustum f;
            std::memcpy(f.camera, camera, sizeof f.camera);
            f.dir[0] = std::cos(yaw), f.dir[1] = std::sin(yaw), f.dir[2] = 0.0f;
            f.right[0] = -f.dir[1], f.right[1] = f.dir[0], f.right[2] = 0.0f;
            f.up[0] = 0.0f, f.up[1] = 0.0f, f.up[2] = 1.0f;
            f.farZ = farZ;
            return f;
        }
        void Corners(float (&out)[8][3]) const
        {
            for (int i = 0; i < 8; ++i)
            {
                const float d = i < 4 ? nearZ : farZ, sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f;
                for (int a = 0; a < 3; ++a)
                    out[i][a] = camera[a] + dir[a] * d + right[a] * sx * tanH * d + up[a] * sy * tanV * d;
            }
        }
        /// The client's FrustumCull of a box: culled when all its corners lie outside one plane.
        bool Culls(const float (&box)[6]) const
        {
            for (int plane = 0; plane < 6; ++plane)
            {
                bool allOut = true;
                for (int c = 0; c < 8 && allOut; ++c)
                {
                    const float p[3] = {box[(c & 1) ? 3 : 0] - camera[0], box[(c & 2) ? 4 : 1] - camera[1], box[(c & 4) ? 5 : 2] - camera[2]};
                    const float d = p[0] * dir[0] + p[1] * dir[1] + p[2] * dir[2];
                    const float x = p[0] * right[0] + p[1] * right[1] + p[2] * right[2];
                    const float y = p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
                    const float v[6] = {nearZ - d, d - farZ, x - tanH * d, -x - tanH * d, y - tanV * d, -y - tanV * d};
                    allOut = v[plane] > 0.0f;
                }
                if (allOut)
                    return true;
            }
            return false;
        }
        /// The chunk's fade distance: the camera-plane distance of the box corner nearest that plane.
        float PlaneDistance(const float (&box)[6]) const
        {
            float sum = 0.0f;
            for (int a = 0; a < 3; ++a)
                sum += ((dir[a] >= 0.0f ? box[a] : box[3 + a]) - camera[a]) * dir[a];
            return sum;
        }
    };

    inline void SetCamera(const Frustum& f)
    {
        Camera(f.camera[0], f.camera[1], f.camera[2], f.farZ);
        float corners[8][3];
        f.Corners(corners);
        std::memcpy(reinterpret_cast<void*>(off::CWorldScene::s_frustumCorners), corners, sizeof corners);
        std::memcpy(reinterpret_cast<void*>(off::CWorldScene::camVec), f.dir, sizeof f.dir);
    }

    /// The client's walk of one chunk's doodads at its level (stopping at the first too small on a sorted map).
    template <class Ids>
    inline void Walk(const Ids& ids, int level, bool ordered, std::set<uint32_t>& drawn)
    {
        for (uint32_t id : ids)
        {
            const int own = g_clientLevel.count(id) ? g_clientLevel[id] : 4;
            if (own < level)
            {
                if (ordered)
                    return;
                continue;
            }
            drawn.insert(id);
        }
    }
}

