// SPDX-License-Identifier: GPL-3.0-or-later
// CMapLowDetail::Load by tag: the areas' MARE and MAHO wherever the file keeps them, far map objects by FileDataID.

// baseline: gen/CMapLowDetail_Load.gen.cpp 0xdde57ae7b4739210

#include "gen/Types.gen.hpp"
#include "bind/FileCheck.hpp"
#include "bind/FileNames.hpp"
#include "bind/LowDetail.hpp"
#include "native/FarHorizon.hpp"
#include "native/Natives.hpp"
#include "native/X87.hpp"

#include "wxl/Log.hpp"

#include <cstdio>

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/TSFixedArray.hpp"
#include "wxl/offsets/TSGrowableArray.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto TSGrowableArray_CMapObjDef_CalcChunkSize = reinterpret_cast<uint32_t(__fastcall*)(TSGrowableArray_CMapObjDef_ptr*, void*, uint32_t)>(::wxl::offsets::TSGrowableArray_FFX_Pass::CalcChunkSize);
            inline const auto TSFixedArray_CMapObjDef_ReallocData = reinterpret_cast<void(__fastcall*)(TSFixedArray_CMapObjDef_ptr*, void*, uint32_t)>(::wxl::offsets::TSFixedArray_T::ReallocData_7CC020);
            inline const auto SStrPrintf = reinterpret_cast<size_t(__cdecl*)(char *, size_t, const char *, ...)>(::wxl::offsets::SStrPrintf);
            inline const auto SFileOpenFile = reinterpret_cast<int32_t(__stdcall*)(const char *, SFileImpl **)>(::wxl::offsets::SFileOpenFile);
            inline const auto SFileGetFileSize = reinterpret_cast<uint32_t(__stdcall*)(SFileImpl *, uint32_t *)>(::wxl::offsets::SFileGetFileSize);
            inline const auto SMemAlloc = reinterpret_cast<void *(__stdcall*)(size_t, const char *, int32_t, uint32_t)>(::wxl::offsets::SMemAlloc);
            inline const auto SFileReadFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl *, void *, uint32_t, uint32_t *, SOVERLAPPED *, uint32_t)>(::wxl::offsets::SFileReadFile);
            inline const auto SFileCloseFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl *)>(::wxl::offsets::SFileCloseFile);
            inline const auto CMap_AllocAreaLow = reinterpret_cast<CMapAreaLow *(__cdecl*)()>(::wxl::offsets::CMap::AllocAreaLow);
            inline const auto CMap_CreateMapObjDef = reinterpret_cast<CMapObjDef *(__cdecl*)(char *, SMMapObjDef *, C3Vector *, bool)>(::wxl::offsets::CMap::CreateMapObjDef_7BF460);
            inline const auto CMapObj_WaitLoad = reinterpret_cast<void(__fastcall*)(CMapObj*, void*)>(::wxl::offsets::CMapObj::WaitLoad);
            inline const auto CMapObj_IsGroupLoaded = reinterpret_cast<int32_t(__fastcall*)(CMapObj*, void*, int32_t)>(::wxl::offsets::CMapObj::IsGroupLoaded);
            inline const auto CMapObj_ReadGroup = reinterpret_cast<void(__fastcall*)(CMapObj*, void*, uint32_t)>(::wxl::offsets::CMapObj::ReadGroup);
            inline const auto CMapObj_WaitLoadGroup = reinterpret_cast<void(__fastcall*)(CMapObj*, void*, uint32_t)>(::wxl::offsets::CMapObj::WaitLoadGroup);
            inline auto& CMap_s_isStreamingMode = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_isStreamingMode);
        }
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
    }

    // TSGrowableArray<CMapObjDef *>::SetCount, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSGrowableArray_CMapObjDef_SetCount(TSGrowableArray_CMapObjDef_ptr* self, uint32_t count)
    {
        using T [[maybe_unused]] = CMapObjDef *;
        if (count > self->m_count) {
            if (count > self->m_alloc) {
                uint32_t chunk = self->m_chunk ? self->m_chunk : stock::TSGrowableArray_CMapObjDef_CalcChunkSize(self, nullptr, count);
                uint32_t alloc = count;

                if (count % chunk) {
                    alloc = count + chunk - count % chunk;
                }

                stock::TSFixedArray_CMapObjDef_ReallocData(self, nullptr, alloc);
            }

            for (uint32_t i = self->m_count; i < count; i++) {
                new (&self->m_data[i]) T;
            }
        } else if (count < self->m_count) {
            for (uint32_t i = count; i < self->m_count; i++) {
                self->m_data[i].~T();
            }
        }

        self->m_count = count;
    }

    /// A low-detail map object's groups, read now unless the client streams (as the client's own loop does).
    static void LoadGroups(CMapObjDef* mapObjDef)
    {
        if (!stock::CMap_s_isStreamingMode) {
            CMapObj* mapObj = mapObjDef->m_owner;

            if (!mapObj->m_isGroupLoaded) {
                stock::CMapObj_WaitLoad(mapObj, nullptr);
            }

            uint32_t groupCount = mapObj->m_groupInfoCount;

            for (uint32_t group = 0; group < groupCount; group++) {
                if (!stock::CMapObj_IsGroupLoaded(mapObj, nullptr, group)) {
                    stock::CMapObj_ReadGroup(mapObj, nullptr, group);
                    stock::CMapObj_WaitLoadGroup(mapObj, nullptr, group);
                }
            }
        }
    }

    /// A far map object's name (by FileDataID, else MWMO's), or false when it has none or the archives lack it.
    static bool FarName(const bind::LowDetailFile& wdl, const bind::FarMapObjectDef& def, char (&name)[bind::kNameSize])
    {
        constexpr uint16_t kNameIsFileId = 0x8;
        if (def.m_flags & kNameIsFileId) {
            if (!bind::NameOf(def.m_nameId, "wmo", name)) {
                return false;
            }
        } else {
            if (def.m_nameId >= wdl.mapObjNameCount || wdl.mapObjNameOffsets[def.m_nameId] >= wdl.mapObjNamesSize) {
                return false;
            }
            const uint32_t at = wdl.mapObjNameOffsets[def.m_nameId];
            std::snprintf(name, sizeof name, "%.*s", static_cast<int>(strnlen(wdl.mapObjNames + at, wdl.mapObjNamesSize - at)), wdl.mapObjNames + at);
        }

        bool firstMiss = false;
        return bind::FileThere(name, firstMiss);
    }

    // CMapLowDetail::Load, Wow.exe 0x007CC310 (thiscall).
    void __fastcall CMapLowDetail_Load(CMapLowDetail* self, void* /* edx */, const char * mapPath, const char * mapName)
    {
        char fileName[256];
        SFileImpl* file;

        stock::SStrPrintf(fileName, sizeof(fileName), "%s\\%s.wdl", mapPath, mapName);
        stock::SFileOpenFile(fileName, &file);

        if (!file) {
            return;
        }

        uint32_t size = stock::SFileGetFileSize(file, nullptr);
        self->m_data = static_cast<char*>(stock::SMemAlloc(size, ".\\MapLowDetail.cpp", 0, 0));
        stock::SFileReadFile(file, self->m_data, size, nullptr, nullptr, 0);
        stock::SFileCloseFile(file);

        // The chunks by tag, where the file keeps them: a newer file puts its far doodads, far map objects and
        // sky scenes between MVER and MAOF, and may write an area's MAOE before its MAHO.
        const bind::LowDetailFile wdl = bind::ReadLowDetail(self->m_data, size);

        if (wdl.mapObjDefs && wdl.mapObjNames && wdl.mapObjNameOffsets) {
            self->m_mapObjNames = wdl.mapObjNames;
            self->m_mapObjNameOffsets = wdl.mapObjNameOffsets;
            self->m_mapObjDefs = wdl.mapObjDefs;
            self->m_mapObjDefCount = wdl.mapObjDefCount;
        }

        self->m_areaOffsets = wdl.areaOffsets;
        uint32_t badAreas = 0;

        if (!self->m_areaOffsets || wdl.truncated) {
            wxl::Log::Warn("terrain: {}.wdl {}: the low-detail areas it holds are read, no further", mapName,
                           self->m_areaOffsets ? "is cut short" : "has no MAOF");
        }

        uint32_t index = 0;

        for (uint32_t y = 0; y < 1024; y += 16) {
            for (uint32_t x = 0; x < 1024; x += 16) {
                int16_t* heights = self->m_areaOffsets && self->m_areaOffsets[index] ? bind::AreaHeights(self->m_data, size, self->m_areaOffsets[index]) : nullptr;
                badAreas += self->m_areaOffsets && self->m_areaOffsets[index] && !heights;

                if (heights) {
                    CMapAreaLow* area = stock::CMap_AllocAreaLow();
                    self->m_areas[index] = area;
                    area->m_heights = heights;

                    int32_t minHeight = 100000;
                    int32_t maxHeight = -100000;

                    for (uint32_t i = 0; i < 545; i++) {
                        int32_t height = area->m_heights[i];

                        if (height > maxHeight) {
                            maxHeight = height;
                        }

                        if (height < minHeight) {
                            minHeight = height;
                        }
                    }

                    area->m_index.x = x >> 4;
                    area->m_index.y = y >> 4;

                    // Kept unrounded between operations, as Wow.exe keeps them on the x87 (native/X87.hpp).
                    const double topExact = 17066.666f - static_cast<double>(y) * 33.333332f;
                    float top = static_cast<float>(topExact);
                    area->m_topLeft.x = top;
                    area->m_bbox.t.x = top;

                    const double leftExact = static_cast<double>(x) * -33.333332f + 17066.666f;
                    float left = static_cast<float>(leftExact);
                    area->m_topLeft.y = left;
                    area->m_bbox.t.y = left;
                    area->m_bbox.t.z = static_cast<float>(maxHeight);
                    area->m_bbox.b.x = static_cast<float>(topExact - 533.33331f);
                    area->m_bbox.b.y = static_cast<float>(leftExact - 533.33331f);
                    area->m_bbox.b.z = static_cast<float>(minHeight);

                    area->m_sphere.c.x = (area->m_bbox.t.x + area->m_bbox.b.x) * 0.5f;
                    area->m_sphere.c.y = (area->m_bbox.b.y + area->m_bbox.t.y) * 0.5f;
                    area->m_sphere.c.z = 0.5f * (area->m_bbox.b.z + area->m_bbox.t.z);
                    area->m_sphere.r = x87::CornerDistance(area->m_bbox.t, area->m_sphere.c);

                    if (uint16_t* holes = bind::AreaHoles(self->m_data, size, self->m_areaOffsets[index])) {
                        area->m_holes = holes;
                        area->m_indexCount = 0;

                        for (uint32_t row = 0; row < 16; row++) {
                            for (uint32_t bit = 0; bit < 16; bit++) {
                                if (!((1 << bit) & holes[row])) {
                                    area->m_indexCount += 12;
                                }
                            }
                        }
                    } else {
                        area->m_holes = nullptr;
                        area->m_indexCount = 3072;
                    }
                }

                index++;
            }
        }

        if (badAreas) {
            wxl::Log::Warn("terrain: {}.wdl: {} low-detail area(s) whose MAOF offset is not a whole MARE: left out", mapName, badAreas);
        }

        C3Vector center = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 17066.666f, 17066.666f, 0.0f); return wxl_t; }();
        // The far map objects of a newer file (MLMD with its MLMX bounds) join the client's own (MODF) in the list
        // the horizon draws from; one without a name or a file is left out (the client's open of a missing map
        // object is fatal).
        const uint32_t farCount = wdl.farBounds ? (wdl.farCount < wdl.farBoundsCount ? wdl.farCount : wdl.farBoundsCount) : 0;
        TSGrowableArray_CMapObjDef_SetCount(&(self->m_mapObjDefList), self->m_mapObjDefCount + farCount);
        uint32_t made = 0;
        uint32_t leftOut = 0;
        uint32_t firstLeftOut = 0;

        for (uint32_t i = 0; i < self->m_mapObjDefCount; i++) {
            SMMapObjDef* def = &self->m_mapObjDefs[i];

            if (def->m_nameId >= wdl.mapObjNameCount || self->m_mapObjNameOffsets[def->m_nameId] >= wdl.mapObjNamesSize) {
                firstLeftOut = leftOut++ ? firstLeftOut : def->m_nameId;
                continue;
            }

            CMapObjDef* mapObjDef = stock::CMap_CreateMapObjDef(self->m_mapObjNames + self->m_mapObjNameOffsets[def->m_nameId], def, &center, false);
            NoteLowDetailPlacement(def->m_uniqueId);
            LoadGroups(mapObjDef);
            mapObjDef->m_refCount++;
            self->m_mapObjDefList.m_data[made++] = mapObjDef;
        }

        for (uint32_t i = 0; i < farCount; i++) {
            char name[bind::kNameSize];

            if (!FarName(wdl, wdl.farDefs[i], name)) {
                firstLeftOut = leftOut++ ? firstLeftOut : wdl.farDefs[i].m_nameId;
                continue;
            }

            CMapObjDef* mapObjDef = CMap_CreateFarMapObjDef(name, &wdl.farDefs[i], &wdl.farBounds[i], &center, false);
            NoteLowDetailPlacement(wdl.farDefs[i].m_uniqueId);
            LoadGroups(mapObjDef);
            mapObjDef->m_refCount++;
            self->m_mapObjDefList.m_data[made++] = mapObjDef;
        }

        TSGrowableArray_CMapObjDef_SetCount(&(self->m_mapObjDefList), made);

        if (leftOut) {
            wxl::Log::Warn("terrain: {}.wdl: {} low-detail map object(s) without a name or a file left out (the first: {})", mapName, leftOut, firstLeftOut);
        }
    }
}
