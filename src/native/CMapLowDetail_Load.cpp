// SPDX-License-Identifier: GPL-3.0-or-later
// CMapLowDetail::Load replaced whole: the map's .wdl kept in memory, one low-detail area per tile its MAOF names (heights,
// holes, box, sphere, index count) and the horizon's map objects (MODF, and a newer file's far ones from MLMD and MLMX),
// their groups loaded, listed in m_mapObjDefList. Chunks are found by tag, every read is bounded by the file, and a
// placement without a name or a file is left out.

#include "bind/FileCheck.hpp"
#include "bind/FileNames.hpp"
#include "bind/LowDetail.hpp"
#include "native/FarHorizon.hpp"
#include "native/Natives.hpp"
#include "native/X87.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/TSFixedArray.hpp"
#include "wxl/offsets/TSGrowableArray.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto SStrPrintf = reinterpret_cast<int32_t(__cdecl*)(char*, uint32_t, const char*, ...)>(off::SStrPrintf);
            inline const auto SFileOpenFile = reinterpret_cast<int32_t(__stdcall*)(const char*, SFileImpl**)>(off::SFileOpenFile);
            inline const auto SFileGetFileSize = reinterpret_cast<uint32_t(__stdcall*)(SFileImpl*, uint32_t*)>(off::SFileGetFileSize);
            inline const auto SFileReadFile =
                reinterpret_cast<int32_t(__stdcall*)(SFileImpl*, void*, uint32_t, uint32_t*, void*, uint32_t)>(off::SFileReadFile);
            inline const auto SFileCloseFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl*)>(off::SFileCloseFile);
            inline const auto SMemAlloc = reinterpret_cast<void*(__stdcall*)(size_t, const char*, int32_t, uint32_t)>(off::SMemAlloc);
            inline const auto AllocAreaLow = reinterpret_cast<CMapAreaLow*(__cdecl*)()>(off::CMap::AllocAreaLow);
            inline const auto CreateMapObjDef =
                reinterpret_cast<CMapObjDef*(__cdecl*)(char*, SMMapObjDef*, C3Vector*, bool)>(off::CMap::CreateMapObjDef_7BF460);
            inline const auto ReallocData =
                reinterpret_cast<void(__fastcall*)(TSGrowableArray_CMapObjDef_ptr*, void*, uint32_t)>(off::TSFixedArray_T::ReallocData_7CC020);
            // The step a growable array whose own step is 0 grows by, for the count it is set to (thiscall on the array).
            using ChunkSizeFn = uint32_t(__fastcall*)(TSGrowableArray_CMapObjDef_ptr*, void*, uint32_t);
            inline const auto CalcChunkSize = reinterpret_cast<ChunkSizeFn>(off::TSGrowableArray_FFX_Pass::CalcChunkSize);
            inline const auto WaitLoad = reinterpret_cast<void(__fastcall*)(CMapObj*, void*)>(off::CMapObj::WaitLoad);
            inline const auto IsGroupLoaded = reinterpret_cast<int32_t(__fastcall*)(CMapObj*, void*, int32_t)>(off::CMapObj::IsGroupLoaded);
            inline const auto ReadGroup = reinterpret_cast<void(__fastcall*)(CMapObj*, void*, int32_t)>(off::CMapObj::ReadGroup);
            inline const auto WaitLoadGroup = reinterpret_cast<void(__fastcall*)(CMapObj*, void*, int32_t)>(off::CMapObj::WaitLoadGroup);
            inline int32_t StreamingMode() { return *reinterpret_cast<const int32_t*>(off::CMap::s_isStreamingMode); }
        }

        constexpr uint32_t kTiles = 4096;
        constexpr uint32_t kGrid = 64;
        constexpr uint32_t kHeightCount = 17 * 17 + 16 * 16;
        constexpr uint32_t kHoleRows = 16;
        constexpr uint32_t kIndicesPerCell = 12;
        constexpr uint32_t kCellsPerTile = 16 * 16;
        constexpr uint16_t kFarByFileDataId = 0x8;
        /// Half the world's width, a 16th of a tile, a tile: the client's own float constants.
        constexpr float kHalfWorld = 17066.666f;
        constexpr float kStep = 33.333332f;
        constexpr float kTileSize = 533.33331f;
        /// The longest name a placement is given (the room of bind::kNameSize, its terminator kept).
        constexpr uint32_t kNameChars = bind::kNameSize - 1;

        template <class T>
        T Read(const void* at)
        {
            T value;
            std::memcpy(&value, at, sizeof value);
            return value;
        }

        /// One tile's low-detail area: its place on the grid, its box from its corner and heights, its sphere, its holes.
        void FillArea(CMapAreaLow* area, uint32_t x, uint32_t y, int16_t* heights, uint16_t* holes)
        {
            area->m_heights = heights;
            area->m_index.x = static_cast<int32_t>(x);
            area->m_index.y = static_cast<int32_t>(y);

            // The corner and its far side in doubles, each rounded once where it is stored.
            const double top = static_cast<double>(kHalfWorld) - static_cast<double>(y * 16) * static_cast<double>(kStep);
            const double left = static_cast<double>(kHalfWorld) - static_cast<double>(x * 16) * static_cast<double>(kStep);
            const float topF = static_cast<float>(top);
            const float leftF = static_cast<float>(left);
            area->m_topLeft.x = topF;
            area->m_topLeft.y = leftF;
            area->m_bbox.t.x = topF;
            area->m_bbox.t.y = leftF;
            area->m_bbox.b.x = static_cast<float>(top - static_cast<double>(kTileSize));
            area->m_bbox.b.y = static_cast<float>(left - static_cast<double>(kTileSize));

            int16_t highest = Read<int16_t>(heights);
            int16_t lowest = highest;
            for (uint32_t i = 1; i < kHeightCount; ++i)
            {
                const int16_t h = Read<int16_t>(heights + i);
                highest = std::max(highest, h);
                lowest = std::min(lowest, h);
            }
            area->m_bbox.t.z = static_cast<float>(highest);
            area->m_bbox.b.z = static_cast<float>(lowest);

            const CAaBox& box = area->m_bbox;
            area->m_sphere.c.x = static_cast<float>((static_cast<double>(box.b.x) + box.t.x) * 0.5);
            area->m_sphere.c.y = static_cast<float>((static_cast<double>(box.b.y) + box.t.y) * 0.5);
            area->m_sphere.c.z = static_cast<float>((static_cast<double>(box.b.z) + box.t.z) * 0.5);
            area->m_sphere.r = x87::CornerDistance(box.t, area->m_sphere.c);

            area->m_holes = holes;
            uint32_t openCells = kCellsPerTile;
            if (holes)
            {
                openCells = 0;
                for (uint32_t row = 0; row < kHoleRows; ++row)
                    openCells += 16 - static_cast<uint32_t>(std::popcount(Read<uint16_t>(holes + row)));
            }
            area->m_indexCount = kIndicesPerCell * openCells;
        }

        /// The client's TSGrowableArray::SetCount on the horizon list: grown (to a whole number of steps) when its room is
        /// short, then counted.
        void SetListCount(TSGrowableArray_CMapObjDef_ptr& list, uint32_t count)
        {
            if (count > list.m_alloc)
            {
                uint32_t step = list.m_chunk ? list.m_chunk : stock::CalcChunkSize(&list, nullptr, count);
                if (!step)
                    step = count;
                const uint64_t rounded = (static_cast<uint64_t>(count) + step - 1) / step * step;
                stock::ReallocData(&list, nullptr, static_cast<uint32_t>(rounded));
            }
            list.m_count = count;
        }

        /// The name MWID entry `nameId` gives in MWMO, copied (bounded by MWMO's end and kNameChars). False when MWID
        /// has no such entry or its offset is not inside MWMO.
        bool TableName(const bind::LowDetailFile& file, uint32_t nameId, char (&name)[bind::kNameSize])
        {
            if (!file.mapObjNames || !file.mapObjNameOffsets || nameId >= file.mapObjNameCount)
                return false;
            const uint32_t at = Read<uint32_t>(file.mapObjNameOffsets + nameId);
            if (at >= file.mapObjNamesSize)
                return false;
            const uint32_t room = std::min(file.mapObjNamesSize - at, kNameChars);
            const char* from = file.mapObjNames + at;
            const size_t length = strnlen(from, room);
            std::memcpy(name, from, length);
            name[length] = '\0';
            return true;
        }

        /// What the horizon list is filled with, and what was left out of it.
        struct Listing
        {
            CMapLowDetail* self;
            uint32_t listed = 0;
            uint32_t leftOut = 0;
            uint32_t firstLeftOut = 0;

            void LeaveOut(uint32_t nameId)
            {
                if (!leftOut++)
                    firstLeftOut = nameId;
            }

            /// A placement made: told to the horizon, its groups loaded unless the client streams, counted and listed.
            void Keep(CMapObjDef* def, uint32_t uniqueId, uint32_t nameId)
            {
                if (!def)
                {
                    LeaveOut(nameId);
                    return;
                }
                NoteLowDetailPlacement(uniqueId);
                if (stock::StreamingMode() == 0)
                    if (CMapObj* owner = def->m_owner)
                    {
                        if (!owner->m_isGroupLoaded)
                            stock::WaitLoad(owner, nullptr);
                        for (int32_t g = 0; g < owner->m_groupInfoCount; ++g)
                            if (!stock::IsGroupLoaded(owner, nullptr, g))
                            {
                                stock::ReadGroup(owner, nullptr, g);
                                stock::WaitLoadGroup(owner, nullptr, g);
                            }
                    }
                ++def->m_refCount;
                self->m_mapObjDefList.m_data[listed++] = def;
            }
        };
    }

    // CMapLowDetail::Load (thiscall: the low-detail state in ecx, the map's folder and name on the stack).
    void __fastcall CMapLowDetail_Load(CMapLowDetail* self, void* /*edx*/, const char* mapPath, const char* mapName)
    {
        char fileName[256];
        stock::SStrPrintf(fileName, sizeof fileName, "%s\\%s.wdl", mapPath, mapName);
        SFileImpl* handle = nullptr;
        stock::SFileOpenFile(fileName, &handle);
        if (!handle)
            return;
        const uint32_t size = stock::SFileGetFileSize(handle, nullptr);
        self->m_data = static_cast<char*>(stock::SMemAlloc(size, ".\\MapLowDetail.cpp", 0, 0));
        stock::SFileReadFile(handle, self->m_data, size, nullptr, nullptr, 0);
        stock::SFileCloseFile(handle);

        char* const data = self->m_data;
        const bind::LowDetailFile file = bind::ReadLowDetail(data, size);
        const bool tileObjects = file.mapObjNames && file.mapObjNameOffsets && file.mapObjDefs;
        if (tileObjects)
        {
            self->m_mapObjNames = file.mapObjNames;
            self->m_mapObjNameOffsets = file.mapObjNameOffsets;
            self->m_mapObjDefs = file.mapObjDefs;
            self->m_mapObjDefCount = file.mapObjDefCount;
        }
        self->m_areaOffsets = file.areaOffsets;
        if (!file.areaOffsets)
            wxl::Log::Warn("low detail {}: no MAOF of 4096 offsets: no areas", fileName);
        if (file.truncated)
            wxl::Log::Warn("low detail {}: a chunk runs past the file's end: only the whole areas read", fileName);

        // The areas, one for each tile whose MAOF offset leads to a whole MARE.
        uint32_t badTiles = 0;
        if (file.areaOffsets)
            for (uint32_t i = 0; i < kTiles; ++i)
            {
                const uint32_t at = Read<uint32_t>(file.areaOffsets + i);
                if (!at)
                    continue;
                int16_t* heights = bind::AreaHeights(data, size, at);
                if (!heights)
                {
                    ++badTiles;
                    continue;
                }
                CMapAreaLow* area = stock::AllocAreaLow();
                self->m_areas[i] = area;
                FillArea(area, i % kGrid, i / kGrid, heights, bind::AreaHoles(data, size, at));
            }
        if (badTiles)
            wxl::Log::Warn("low detail {}: {} tiles whose MAOF offset leads to no whole MARE left without an area", fileName, badTiles);

        // The horizon's map objects: the tile's (MODF), then the far ones (MLMD, each with the MLMX of its rank).
        C3Vector center;
        center.x = kHalfWorld, center.y = kHalfWorld, center.z = 0.0f;
        const uint32_t farCount = file.farDefs && file.farBounds ? std::min(file.farCount, file.farBoundsCount) : 0;
        SetListCount(self->m_mapObjDefList, self->m_mapObjDefCount + farCount);
        Listing listing{self};

        const uint32_t tileCount = tileObjects ? file.mapObjDefCount : 0;
        for (uint32_t r = 0; r < tileCount; ++r)
        {
            SMMapObjDef* record = file.mapObjDefs + r;
            const uint32_t nameId = Read<uint32_t>(&record->m_nameId);
            const bool listed = nameId < file.mapObjNameCount;
            const uint32_t at = listed ? Read<uint32_t>(file.mapObjNameOffsets + nameId) : 0;
            if (!listed || at >= file.mapObjNamesSize)
            {
                listing.LeaveOut(nameId);
                continue;
            }
            listing.Keep(stock::CreateMapObjDef(file.mapObjNames + at, record, &center, false), Read<uint32_t>(&record->m_uniqueId),
                         nameId);
        }

        for (uint32_t i = 0; i < farCount; ++i)
        {
            const bind::FarMapObjectDef* record = file.farDefs + i;
            const uint32_t nameId = Read<uint32_t>(&record->m_nameId);
            const uint16_t flags = Read<uint16_t>(&record->m_flags);
            char name[bind::kNameSize];
            bool firstMiss = false;
            const bool named = (flags & kFarByFileDataId) ? bind::NameOf(nameId, "wmo", name) : TableName(file, nameId, name);
            if (!named || !bind::FileThere(name, firstMiss))
            {
                listing.LeaveOut(nameId);
                continue;
            }
            listing.Keep(CMap_CreateFarMapObjDef(name, record, file.farBounds + i, &center, false), Read<uint32_t>(&record->m_uniqueId),
                         nameId);
        }

        self->m_mapObjDefList.m_count = listing.listed;
        if (listing.leftOut)
            wxl::Log::Warn("low detail {}: {} map objects without a name or a file left out (the first: name id {})", fileName,
                           listing.leftOut, listing.firstLeftOut);
    }
}
