// SPDX-License-Identifier: GPL-3.0-or-later
// CMapLowDetail::Load. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/TSFixedArray.hpp"
#include "wxl/offsets/TSGrowableArray.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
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

        uint32_t* chunk = reinterpret_cast<uint32_t*>(self->m_data + reinterpret_cast<uint32_t*>(self->m_data)[1] + 8);
        char* data = self->m_data + reinterpret_cast<uint32_t*>(self->m_data)[1] + 16;

        if (chunk[0] == 0x4D574D4F) {
            self->m_mapObjNames = data;
            uint32_t* mwid = reinterpret_cast<uint32_t*>(data + chunk[1]);
            self->m_mapObjNameOffsets = mwid + 2;
            uint32_t* modf = reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(mwid) + mwid[1] + 8);
            self->m_mapObjDefs = reinterpret_cast<SMMapObjDef*>(modf + 2);
            self->m_mapObjDefCount = modf[1] >> 6;
            data = reinterpret_cast<char*>(modf + 2) + modf[1] + 8;
        }

        self->m_areaOffsets = reinterpret_cast<uint32_t*>(data);

        uint32_t index = 0;

        for (uint32_t y = 0; y < 1024; y += 16) {
            for (uint32_t x = 0; x < 1024; x += 16) {
                if (self->m_areaOffsets[index]) {
                    char* mare = self->m_data + self->m_areaOffsets[index];
                    CMapAreaLow* area = stock::CMap_AllocAreaLow();
                    self->m_areas[index] = area;
                    area->m_heights = reinterpret_cast<int16_t*>(mare + 8);
                    uint32_t* next = reinterpret_cast<uint32_t*>(mare + reinterpret_cast<uint32_t*>(mare)[1] + 8);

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

                    float top = 17066.666f - static_cast<float>(y) * 33.333332f;
                    area->m_topLeft.x = top;
                    area->m_bbox.t.x = top;

                    float left = static_cast<float>(x) * -33.333332f + 17066.666f;
                    area->m_topLeft.y = left;
                    area->m_bbox.t.y = left;
                    area->m_bbox.t.z = static_cast<float>(maxHeight);
                    area->m_bbox.b.x = top - 533.33331f;
                    area->m_bbox.b.y = left - 533.33331f;
                    area->m_bbox.b.z = static_cast<float>(minHeight);

                    area->m_sphere.c.x = (area->m_bbox.t.x + area->m_bbox.b.x) * 0.5f;
                    area->m_sphere.c.y = (area->m_bbox.b.y + area->m_bbox.t.y) * 0.5f;
                    area->m_sphere.c.z = 0.5f * (area->m_bbox.b.z + area->m_bbox.t.z);
                    float dz = area->m_bbox.t.z - area->m_sphere.c.z;
                    float dy = area->m_bbox.t.y - area->m_sphere.c.y;
                    float dx = area->m_bbox.t.x - area->m_sphere.c.x;
                    area->m_sphere.r = sqrtf(dx * dx + dy * dy + dz * dz);

                    if (next[0] == 0x4D41484F) {
                        uint16_t* holes = reinterpret_cast<uint16_t*>(next + 2);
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

        C3Vector center = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 17066.666f, 17066.666f, 0.0f); return wxl_t; }();
        TSGrowableArray_CMapObjDef_SetCount(&(self->m_mapObjDefList), self->m_mapObjDefCount);

        for (uint32_t i = 0; i < self->m_mapObjDefCount; i++) {
            SMMapObjDef* def = &self->m_mapObjDefs[i];
            CMapObjDef* mapObjDef = stock::CMap_CreateMapObjDef(self->m_mapObjNames + self->m_mapObjNameOffsets[def->m_nameId], def, &center, false);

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

            mapObjDef->m_refCount++;
            self->m_mapObjDefList.m_data[i] = mapObjDef;
        }
    }
}
