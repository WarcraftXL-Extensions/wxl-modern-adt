// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::LoadWdt by tag: MAID kept, big alpha from height texturing, names by FileDataID, absent roots left out.

// baseline: gen/CMap_LoadWdt.gen.cpp 0xc0af7b6bf4ec5c3f

#include "gen/Types.gen.hpp"
#include "bind/FileNames.hpp"
#include "bind/TileTable.hpp"
#include "native/MapObjDefs.hpp"

#include "wxl/formats/Chunks.hpp"
#include "wxl/Log.hpp"

#include <cstring>
#include <vector>

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto SFileOpenFile = reinterpret_cast<int32_t(__stdcall*)(const char *, SFileImpl **)>(::wxl::offsets::SFileOpenFile);
            inline const auto SErrDisplayAppFatal = reinterpret_cast<void(__cdecl*)(const char *, ...)>(::wxl::offsets::SErrDisplayAppFatal);
            inline const auto SFileReadFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl *, void *, uint32_t, uint32_t *, SOVERLAPPED *, uint32_t)>(::wxl::offsets::SFileReadFile);
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr = reinterpret_cast<CMapObjDef *(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline const auto CMap_AllocMapObjDef = reinterpret_cast<CMapObjDef *(__cdecl*)()>(::wxl::offsets::CMap::AllocMapObjDef);
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Insert = reinterpret_cast<void(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, CMapObjDef *, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert);
            inline const auto CMapObj_Create = reinterpret_cast<CMapObj *(__cdecl*)(char *)>(::wxl::offsets::CMapObj::Create);
            inline const auto CMap_AllocBaseObjLink = reinterpret_cast<CMapBaseObjLink *(__cdecl*)(CMapBaseObj *)>(::wxl::offsets::CMap::AllocBaseObjLink);
            inline const auto TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink*, void*, CMapBaseObjLink *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto CMapRenderChunk_SetVertexFormat = reinterpret_cast<void(__cdecl*)(EGxVertexBufferFormat)>(::wxl::offsets::CMapRenderChunk::SetVertexFormat);
            inline const auto CMap_ValidateShaders = reinterpret_cast<void(__cdecl*)()>(::wxl::offsets::CMap::ValidateShaders);
            inline const auto SFileCloseFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl *)>(::wxl::offsets::SFileCloseFile);
            inline char* const CMap_wdtFilename = reinterpret_cast<char*>(::wxl::offsets::CMap::wdtFilename);
            inline const auto SFileGetFileSize = reinterpret_cast<::wxl::offsets::SFileGetFileSizeFn>(::wxl::offsets::SFileGetFileSize);
            inline char* const CMap_mapPath = reinterpret_cast<char*>(::wxl::offsets::CMap::mapPath);
            inline char* const CMap_mapName = reinterpret_cast<char*>(::wxl::offsets::CMap::mapName);
            inline auto& CMap_version = *reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::version);
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
            inline SMAreaInfo* const CMap_m_areaInfo = reinterpret_cast<SMAreaInfo*>(::wxl::offsets::CMap::m_areaInfo);
            inline auto& CMap_uniqueId = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::uniqueId);
            inline auto& CMap_mapObjDefHash = *reinterpret_cast<TSHashTable_CMapObjDef_HASHKEY_NONE*>(::wxl::offsets::CMap::mapObjDefHash);
            inline auto& CMap_s_mapObjDefHashKey = *reinterpret_cast<HASHKEY_NONE*>(::wxl::offsets::CMap::s_mapObjDefHashKey);
            inline auto& CMap_mapObjDefLinkList = *reinterpret_cast<TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink*>(::wxl::offsets::CMap::mapObjDefLinkList);
            inline auto& CMap_bDungeon = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::bDungeon);
        }
    }

    // CMap::LoadWdt, Wow.exe 0x007BF8B0 (cdecl).
    /// A chunk's data copied into the client's own global, at most its size; false when the WDT lacks it.
    static bool Copy(const wxl::formats::Chunks& chunks, const char (&tag)[5], void* to, size_t size)
    {
        wxl::formats::Chunk chunk;
        if (!chunks.Find(wxl::formats::Tag(tag), chunk))
            return false;
        std::memcpy(to, chunk.data.data(), chunk.Size() < size ? chunk.Size() : size);
        return true;
    }

    /// Whether the client's file layer opens `name`.
    static bool Exists(const char* name)
    {
        SFileImpl* file = nullptr;
        if (!stock::SFileOpenFile(name, &file) || !file)
            return false;
        stock::SFileCloseFile(file);
        return true;
    }

    /// The global WMO's name and placement. A placement naming its file by FileDataID (MODF flag 0x8, no
    /// MWMO) takes its path from the FileDataID tables; one they do not name, or the archives lack, is left out: the
    /// client's open of a missing file is fatal.
    static bool GlobalMapObject(const wxl::formats::Chunks& chunks, char (&name)[256], SMMapObjDef& def)
    {
        constexpr uint16_t kNameIsFileId = 0x8;
        if (!Copy(chunks, "MODF", &def, sizeof def))
            return false;
        if (!(def.m_flags & kNameIsFileId)) {
            if (Copy(chunks, "MWMO", name, sizeof name - 1))
                return true;
            wxl::Log::Warn("global map object without MWMO: left out");
            return false;
        }
        char byId[bind::kNameSize];
        if (!bind::NameOf(def.m_nameId, "wmo", byId) || std::strlen(byId) >= sizeof name) {
            wxl::Log::Warn("global map object {} is named by FileDataID and the FileDataID tables do not name it: left out", def.m_nameId);
            return false;
        }
        if (!Exists(byId)) {
            wxl::Log::Warn("global map object {} ({}) is not in the archives: left out", def.m_nameId, byId);
            return false;
        }
        std::memcpy(name, byId, std::strlen(byId) + 1);
        return true;
    }

    void __cdecl CMap_LoadWdt(void)
    {
        SFileImpl* file = nullptr;
        stock::SFileOpenFile(stock::CMap_wdtFilename, &file);

        if (!file) {
            stock::SErrDisplayAppFatal("CMap::LoadWdt() failed %s\n", stock::CMap_wdtFilename);
        }

        // The whole file, read once and walked by tag: a newer WDT puts MAID after MAIN and may name its
        // global WMO by FileDataID (no MWMO). The client's own globals take what they always took.
        std::vector<uint8_t> bytes(stock::SFileGetFileSize(file, nullptr));
        stock::SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), nullptr, nullptr, 0);
        const wxl::formats::Chunks chunks(bytes);
        Copy(chunks, "MVER", &stock::CMap_version, sizeof(stock::CMap_version));
        Copy(chunks, "MPHD", &stock::CMap_header, sizeof(stock::CMap_header));
        Copy(chunks, "MAIN", stock::CMap_m_areaInfo, 4096 * sizeof(SMAreaInfo));
        bind::ReadTileFileIds(chunks);
        const bool newer = bind::IsNewerMap(stock::CMap_header.m_flags);
        stock::CMap_header.m_flags = bind::WithBigAlpha(stock::CMap_header.m_flags);

        char fileName[256] = {};
        SMMapObjDef def{};
        if ((stock::CMap_header.m_flags & 1) && GlobalMapObject(chunks, fileName, def)) {
            def.m_uniqueId = stock::CMap_uniqueId--;

            CMapObjDef* mapObjDef = stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr(&(stock::CMap_mapObjDefHash), nullptr, def.m_uniqueId, stock::CMap_s_mapObjDefHashKey);

            if (!mapObjDef) {
                mapObjDef = stock::CMap_AllocMapObjDef();
                stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Insert(&(stock::CMap_mapObjDefHash), nullptr, mapObjDef, def.m_uniqueId, stock::CMap_s_mapObjDefHashKey);

                mapObjDef->m_position.x = -def.m_position.z;
                mapObjDef->m_position.y = -def.m_position.x;
                mapObjDef->m_position.z = def.m_position.y;

                PlaceMapObjDef(mapObjDef, def.m_rotation, def.m_nameId, def.m_doodadSet, def.m_nameSet, PlacementScale(def.m_flags, def.m_scale));

                mapObjDef->m_bbox.b.x = -def.m_extents.t.z;
                mapObjDef->m_bbox.b.y = -def.m_extents.t.x;
                mapObjDef->m_bbox.b.z = def.m_extents.b.y;
                mapObjDef->m_bbox.t.x = -def.m_extents.b.z;
                mapObjDef->m_bbox.t.y = -def.m_extents.b.x;
                mapObjDef->m_bbox.t.z = def.m_extents.t.y;

                SphereOfBox(mapObjDef);

                mapObjDef->m_lightsArray.m_count = 0;
                KeepMapObjScale(mapObjDef, def.m_flags, def.m_scale);
                mapObjDef->m_owner = stock::CMapObj_Create(fileName);
            }

            CMapBaseObjLink* link = stock::CMap_AllocBaseObjLink(mapObjDef);
            link->m_ref = nullptr;
            stock::TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail(&(stock::CMap_mapObjDefLinkList), nullptr, link);
            stock::CMap_bDungeon = 1;
        }

        if (stock::CMap_header.m_flags & 2) {
            stock::CMapRenderChunk_SetVertexFormat(GxVBF_PNC);
        } else {
            stock::CMapRenderChunk_SetVertexFormat(GxVBF_PN);
        }

        if (newer) {
            const uint32_t cleared = bind::ClearMissingRoots(&stock::CMap_m_areaInfo[0].m_flags, 2, stock::CMap_mapPath,
                                                             stock::CMap_mapName, Exists);
            if (cleared)
                wxl::Log::Warn("{}: {} tile(s) MAIN marks present have no root file: left out", stock::CMap_mapName, cleared);
        }

        stock::CMap_ValidateShaders();
        stock::SFileCloseFile(file);
    }
}
