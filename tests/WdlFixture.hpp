// SPDX-License-Identifier: GPL-3.0-or-later
// The low-detail map file's tests: the client pieces its load reaches stood in for, and .wdl files made up.

#pragma once

#include "FakeClient.hpp"
#include "bind/LowDetail.hpp"
#include "client/Types.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapLowDetail.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/TSFixedArray.hpp"
#include "wxl/offsets/free/S.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace wdl
{
    using namespace wxl_modern_adt;
    using namespace wxl_modern_adt::client;
    namespace off = wxl::offsets;

    // --- what the load allocates: its file buffer, its areas, its map objects ---
    inline int g_allocs = 0;
    inline uint64_t g_allocBytes = 0;
    inline void* __stdcall Alloc(size_t size, const char*, int32_t, uint32_t)
    {
        ++g_allocs, g_allocBytes += size;
        return std::calloc(1, size ? size : 1);
    }

    /// Storm's formatter, stood in for (Wow.exe's needs the client's runtime set up).
    inline size_t __cdecl Format(char* out, size_t size, const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        const int n = std::vsnprintf(out, size, format, args);
        va_end(args);
        return n < 0 ? 0 : static_cast<size_t>(n);
    }

    inline CMapAreaLow g_areas[4096];
    inline uint32_t g_areaCount = 0;
    inline CMapAreaLow* __cdecl AllocAreaLow()
    {
        CMapAreaLow* area = &g_areas[g_areaCount % 4096];
        std::memset(area, 0, sizeof *area);
        area->m_objectIndex = g_areaCount++;
        return area;
    }

    inline CMapObjDef g_defs[256];
    inline uint32_t g_defCount = 0;
    inline CMapObjDef* __cdecl AllocMapObjDef()
    {
        CMapObjDef* def = &g_defs[g_defCount % 256];
        std::memset(def, 0, sizeof *def);
        def->m_objectIndex = g_defCount++;
        return def;
    }

    /// One map object per name (one not set up by the test: loaded, no groups), and the names asked for in order.
    inline std::map<std::string, CMapObj> g_objects;
    inline std::vector<std::string> g_created;
    inline CMapObj* __cdecl CreateMapObj(char* name)
    {
        g_created.emplace_back(name);
        const auto [it, made] = g_objects.try_emplace(name);
        if (made)
            it->second.m_isGroupLoaded = 1, it->second.m_groupInfoCount = 0;
        return &it->second;
    }

    inline void __fastcall ReallocData(TSGrowableArray_CMapObjDef_ptr* self, void*, uint32_t count)
    {
        g_allocBytes += count > self->m_alloc ? (count - self->m_alloc) * sizeof(CMapObjDef*) : 0;
        self->m_data = static_cast<CMapObjDef**>(std::realloc(self->m_data, (count ? count : 1) * sizeof(CMapObjDef*)));
        self->m_alloc = count;
    }

    inline void Install()
    {
        using wxl::stock::Stub;
        Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&fake::OpenFile));
        Stub(off::SFileGetFileSize, reinterpret_cast<const void*>(&fake::FileSize));
        Stub(off::SFileReadFile, reinterpret_cast<const void*>(&fake::ReadFile));
        Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&fake::CloseFile));
        Stub(off::SMemAlloc, reinterpret_cast<const void*>(&Alloc));
        Stub(off::SStrPrintf, reinterpret_cast<const void*>(&Format));
        Stub(off::CMap::AllocAreaLow, reinterpret_cast<const void*>(&AllocAreaLow));
        Stub(off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&AllocMapObjDef));
        Stub(off::CMapObj::Create, reinterpret_cast<const void*>(&CreateMapObj));
        Stub(off::TSFixedArray_T::ReallocData_7CC020, reinterpret_cast<const void*>(&ReallocData));
        *reinterpret_cast<int32_t*>(off::CMap::s_isStreamingMode) = 0;
        // Names by FileDataID from the listfile among the fake files.
        wxl_modern_adt::bind::UseNames(fake_names::Table(fake::g_files));
    }

    /// A fresh low-detail state, the load's allocations released.
    inline void Reset(CMapLowDetail& d)
    {
        std::free(d.m_data);
        std::free(d.m_mapObjDefList.m_data);
        std::memset(&d, 0, sizeof d);
        g_areaCount = g_defCount = 0;
        g_created.clear();
    }

    using Load = void(__fastcall*)(CMapLowDetail*, void*, const char*, const char*);
    inline Load StockLoad() { return reinterpret_cast<Load>(off::CMapLowDetail::Load); }

    // --- files ---
    inline void Put(std::vector<uint8_t>& out, const char (&tag)[5], const void* data, size_t size)
    {
        const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(size)};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    }
    template <class T>
    void Put(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<T>& data)
    {
        Put(out, tag, data.data(), data.size() * sizeof(T));
    }

    /// The made-up map: which tiles have an area, which have holes, which an ocean mask (where it is written).
    struct Tile
    {
        uint32_t index;
        uint16_t holes;     ///< 0: no MAHO at all
        int oceanMask;      ///< 0 none, 1 before MAHO, 2 after it
    };
    inline const Tile kTiles[] = {{64 * 30 + 31, 0x0F0F, 1}, {64 * 30 + 32, 0, 0}, {64 * 31 + 31, 0x8001, 2}, {64 * 31 + 32, 0xFFFF, 0}};

    inline std::vector<int16_t> Heights(uint32_t tile)
    {
        std::vector<int16_t> h(545);
        for (uint32_t i = 0; i < 545; ++i)
            h[i] = static_cast<int16_t>((i * 37 + tile * 11) % 900 - 300);
        return h;
    }

    /// Two map objects as the client's MODF has them, and their names.
    inline const char* const kObjectNames[] = {"World\\wmo\\Test\\Far_A.wmo", "World\\wmo\\Test\\Far_B.wmo"};
    inline SMMapObjDef ObjectDef(uint32_t i)
    {
        SMMapObjDef d{};
        d.m_nameId = i;
        d.m_uniqueId = 900 + i;
        d.m_position = {8000.5f + 100 * i, 42.25f, 9000.75f - 50 * i};
        d.m_rotation = {3.0f, 90.0f + 45 * i, 1.5f};
        d.m_extents.b = {7900.0f + 100 * i, 10.5f, 8900.0f - 50 * i};
        d.m_extents.t = {8100.0f + 100 * i, 80.5f, 9100.0f - 50 * i};
        d.m_doodadSet = static_cast<uint16_t>(i + 1);
        d.m_nameSet = static_cast<uint16_t>(2 * i);
        return d;
    }

    /// The same object as a newer file places it (MLMD, by FileDataID) with its bounds (MLMX, world coordinates as
    /// the client turns MODF's extents into them).
    inline bind::FarMapObjectDef FarDef(uint32_t i, uint32_t fileDataId)
    {
        const SMMapObjDef d = ObjectDef(i);
        return {fileDataId, d.m_uniqueId, d.m_position, d.m_rotation, 0x8, d.m_doodadSet, d.m_nameSet, 1024};
    }
    inline bind::FarMapObjectBounds FarBounds(uint32_t i)
    {
        const SMMapObjDef d = ObjectDef(i);
        bind::FarMapObjectBounds b{};
        b.m_box.b = {17066.666f + -d.m_extents.t.z, -d.m_extents.t.x + 17066.666f, 0.0f + d.m_extents.b.y};
        b.m_box.t = {17066.666f + -d.m_extents.b.z, -d.m_extents.b.x + 17066.666f, d.m_extents.t.y + 0.0f};
        b.m_radius = 150.0f;
        return b;
    }

    /// The areas after MAOF, their offsets written into it (`maof` is the offset of MAOF's data in `out`).
    inline void PutAreas(std::vector<uint8_t>& out, size_t maof, bool newer)
    {
        for (const Tile& t : kTiles)
        {
            const uint32_t at = static_cast<uint32_t>(out.size());
            std::memcpy(out.data() + maof + 4 * t.index, &at, 4);
            Put(out, "MARE", Heights(t.index));
            const std::vector<uint8_t> mask(32, static_cast<uint8_t>(t.index));
            if (newer && t.oceanMask == 1)
                Put(out, "MAOE", mask);
            if (t.holes)
                Put(out, "MAHO", std::vector<uint16_t>(16, t.holes));
            if (newer && t.oceanMask == 2)
                Put(out, "MAOE", mask);
        }
    }

    /// A .wdl as the client's own files are: MVER, MWMO MWID MODF, MAOF, then each area's MARE and MAHO.
    inline std::vector<uint8_t> ClientWdl()
    {
        std::vector<uint8_t> out;
        Put(out, "MVER", std::vector<uint32_t>{18});
        std::string names;
        std::vector<uint32_t> offsets;
        for (const char* name : kObjectNames)
            offsets.push_back(static_cast<uint32_t>(names.size())), names += name, names += '\0';
        Put(out, "MWMO", names.data(), names.size());
        Put(out, "MWID", offsets);
        Put(out, "MODF", std::vector<SMMapObjDef>{ObjectDef(0), ObjectDef(1)});
        Put(out, "MAOF", std::vector<uint32_t>(4096, 0));
        PutAreas(out, out.size() - 4 * 4096, false);
        return out;
    }

    /// The same map as a newer client writes it: far doodads, far map objects by FileDataID and sky scenes before
    /// MAOF, no MWMO/MWID/MODF, ocean masks around the holes. `extraId` adds a third far map object.
    inline std::vector<uint8_t> NewerWdl(uint32_t firstId, uint32_t secondId, uint32_t extraId = 0)
    {
        std::vector<uint8_t> out;
        Put(out, "MVER", std::vector<uint32_t>{18});
        Put(out, "MLDD", std::vector<uint8_t>(36, 0x11));
        Put(out, "MLDX", std::vector<uint8_t>(28, 0x22));
        std::vector<bind::FarMapObjectDef> defs{FarDef(0, firstId), FarDef(1, secondId)};
        std::vector<bind::FarMapObjectBounds> bounds{FarBounds(0), FarBounds(1)};
        if (extraId)
            defs.push_back(FarDef(1, extraId)), bounds.push_back(FarBounds(1));
        Put(out, "MLMD", defs);
        Put(out, "MLMX", bounds);
        Put(out, "MSSN", std::vector<uint8_t>(32, 0x33));
        Put(out, "MSSO", std::vector<uint8_t>(48, 0x44));
        Put(out, "MSSF", std::vector<uint8_t>(8, 0x55));
        Put(out, "MAOF", std::vector<uint32_t>(4096, 0));
        PutAreas(out, out.size() - 4 * 4096, true);
        return out;
    }
}
