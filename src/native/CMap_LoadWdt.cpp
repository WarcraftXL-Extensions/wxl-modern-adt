// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::LoadWdt replaced whole: reads the current map's WDT into the client's globals (MVER, MPHD, MAIN), each chunk
// found by its tag; keeps a newer map's MAID for the tiles' names and gives its MPHD 0x80 the big alpha (0x4); places a
// map without terrain's global map object (MWMO or a FileDataID, MODF, its scale under MapObjectScale) in the client's
// placement table and link list; sets the terrain's vertex format; clears MAIN's flag of a newer map's tiles whose
// root the archives lack; validates the terrain shaders.

#include "bind/FileNames.hpp"
#include "bind/TileTable.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/formats/Chunks.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <span>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            // The client's file layer (stdcall).
            inline const auto SFileOpenFile = reinterpret_cast<int32_t(__stdcall*)(const char*, SFileImpl**)>(off::SFileOpenFile);
            inline const auto SFileGetFileSize = reinterpret_cast<uint32_t(__stdcall*)(SFileImpl*, uint32_t*)>(off::SFileGetFileSize);
            inline const auto SFileReadFile =
                reinterpret_cast<int32_t(__stdcall*)(SFileImpl*, void*, uint32_t, uint32_t*, void*, uint32_t)>(off::SFileReadFile);
            inline const auto SFileCloseFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl*)>(off::SFileCloseFile);
            inline const auto SErrDisplayAppFatal = reinterpret_cast<void(__cdecl*)(const char*, ...)>(off::SErrDisplayAppFatal);

            // The placement table and list (thiscall: the object in ecx, edx unused) and the allocators (cdecl).
            inline const auto HashPtr = reinterpret_cast<CMapObjDef*(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t,
                                                                                    const HASHKEY_NONE*)>(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline const auto HashInsert = reinterpret_cast<void(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, CMapObjDef*, uint32_t,
                                                                              const HASHKEY_NONE*)>(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert);
            // The client's shared append at a list's tail (thiscall: the list, the node).
            inline const auto LinkToTail = reinterpret_cast<void(__fastcall*)(void*, void*, CMapBaseObjLink*)>(
                off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto AllocMapObjDef = reinterpret_cast<CMapObjDef*(__cdecl*)()>(off::CMap::AllocMapObjDef);
            inline const auto AllocBaseObjLink = reinterpret_cast<CMapBaseObjLink*(__cdecl*)(CMapBaseObj*)>(off::CMap::AllocBaseObjLink);
            inline const auto CreateMapObj = reinterpret_cast<CMapObj*(__cdecl*)(char*)>(off::CMapObj::Create);

            // The terrain's set-up (cdecl).
            inline const auto SetVertexFormat = reinterpret_cast<void(__cdecl*)(EGxVertexBufferFormat)>(off::CMapRenderChunk::SetVertexFormat);
            inline const auto ValidateShaders = reinterpret_cast<void(__cdecl*)()>(off::CMap::ValidateShaders);

            // The map's globals.
            inline const char* const wdtFilename = reinterpret_cast<const char*>(off::CMap::wdtFilename);
            inline const char* const mapPath = reinterpret_cast<const char*>(off::CMap::mapPath);
            inline const char* const mapName = reinterpret_cast<const char*>(off::CMap::mapName);
            inline void* const version = reinterpret_cast<void*>(off::CMap::version);
            inline SMMapHeader* const header = reinterpret_cast<SMMapHeader*>(off::CMap::header);
            inline SMAreaInfo* const areaInfo = reinterpret_cast<SMAreaInfo*>(off::CMap::m_areaInfo);
            inline int32_t* const uniqueId = reinterpret_cast<int32_t*>(off::CMap::uniqueId);
            inline int32_t* const dungeon = reinterpret_cast<int32_t*>(off::CMap::bDungeon);
            inline TSHashTable_CMapObjDef_HASHKEY_NONE* const mapObjDefHash =
                reinterpret_cast<TSHashTable_CMapObjDef_HASHKEY_NONE*>(off::CMap::mapObjDefHash);
            inline const HASHKEY_NONE* const mapObjDefHashKey = reinterpret_cast<const HASHKEY_NONE*>(off::CMap::s_mapObjDefHashKey);
            inline void* const mapObjDefLinkList = reinterpret_cast<void*>(off::CMap::mapObjDefLinkList);
        }

        using wxl::formats::Chunk;
        using wxl::formats::Chunks;
        using wxl::formats::Tag;

        constexpr uint32_t kGlobalObject = 0x1;      // MPHD: no terrain, one global map object
        constexpr uint32_t kVertexColors = 0x2;      // MPHD: the terrain has vertex colours
        constexpr uint16_t kNamedById = 0x8;         // MODF: m_nameId is a FileDataID
        constexpr size_t kAreaInfoCount = 64 * 64;
        constexpr size_t kNameLength = 255;          // the longest global object name kept

        /// Whether `name` opens through the client's file layer (closed at once when it does).
        bool FileExists(const char* name)
        {
            SFileImpl* file = nullptr;
            const int32_t opened = stock::SFileOpenFile(name, &file);
            if (file)
                stock::SFileCloseFile(file);
            return opened != 0 && file != nullptr;
        }

        /// Copies at most `size` bytes of `from` to `to` (nothing from an empty one). Returns the bytes copied.
        size_t CopyAtMost(void* to, const Chunk& from, size_t size)
        {
            const size_t length = std::min(size, from.Size());
            if (length)
                std::memcpy(to, from.data.data(), length);
            return length;
        }

        /// Copies chunk `tag` over `size` bytes at `to`, at most the chunk's length. Absent: `to` untouched.
        void CopyChunk(const Chunks& chunks, uint32_t tag, void* to, size_t size)
        {
            Chunk chunk;
            if (chunks.Find(tag, chunk))
                CopyAtMost(to, chunk, size);
        }

        /// The global object's name: MWMO's first 255 bytes, or the FileDataID's path when the record says so (that
        /// file in the archives). False, told, when it has none.
        bool GlobalObjectName(const Chunks& chunks, const SMMapObjDef& record, char (&name)[kNameLength + 1])
        {
            if (!(record.m_flags & kNamedById))
            {
                Chunk mwmo;
                if (!chunks.Find(Tag("MWMO"), mwmo))
                {
                    wxl::Log::Warn("map file {}: its global map object has no MWMO name: not placed", stock::wdtFilename);
                    return false;
                }
                name[CopyAtMost(name, mwmo, kNameLength)] = 0;
                return true;
            }
            char path[bind::kNameSize];
            if (!bind::NameOf(record.m_nameId, "wmo", path) || std::strlen(path) > kNameLength || !FileExists(path))
            {
                wxl::Log::Warn("map file {}: its global map object (FileDataID {}) has no name or no file: not placed",
                               stock::wdtFilename, record.m_nameId);
                return false;
            }
            std::strcpy(name, path);
            return true;
        }

        /// A new placement's fields from the file's record: position and box from the file's axes, matrices, sphere,
        /// no lights, its map object.
        void FillPlacement(CMapObjDef* def, const SMMapObjDef& record, char* name)
        {
            const C3Vector& at = record.m_position;
            def->m_position = {-at.z, -at.x, at.y};
            PlaceMapObjDef(def, record.m_rotation, record.m_nameId, record.m_doodadSet, record.m_nameSet,
                           PlacementScale(record.m_flags, record.m_scale));
            const C3Vector& low = record.m_extents.b;
            const C3Vector& high = record.m_extents.t;
            def->m_bbox.b = {-high.z, -high.x, low.y};
            def->m_bbox.t = {-low.z, -low.x, high.y};
            SphereOfBox(def);
            def->m_lightsArray.m_count = 0;
            def->m_owner = stock::CreateMapObj(name);
        }

        /// The map's one global map object (MODF's first record), placed and linked unless it has no name.
        void PlaceGlobalObject(const Chunks& chunks)
        {
            Chunk modf;
            if (!chunks.Find(Tag("MODF"), modf))
                return;
            SMMapObjDef record{};
            CopyAtMost(&record, modf, sizeof record);
            char name[kNameLength + 1];
            if (!GlobalObjectName(chunks, record, name))
                return;

            // Unsigned arithmetic: the counter wraps instead of overflowing.
            record.m_uniqueId = static_cast<uint32_t>(*stock::uniqueId);
            *stock::uniqueId = static_cast<int32_t>(record.m_uniqueId - 1u);

            CMapObjDef* def = stock::HashPtr(stock::mapObjDefHash, nullptr, record.m_uniqueId, stock::mapObjDefHashKey);
            if (!def)
            {
                def = stock::AllocMapObjDef();
                if (!def)
                {
                    wxl::Log::Warn("map file {}: no memory for its global map object {}: not placed", stock::wdtFilename, name);
                    return;
                }
                stock::HashInsert(stock::mapObjDefHash, nullptr, def, record.m_uniqueId, stock::mapObjDefHashKey);
                FillPlacement(def, record, name);
            }
            if (CMapBaseObjLink* link = stock::AllocBaseObjLink(def))
            {
                link->m_ref = nullptr;
                stock::LinkToTail(stock::mapObjDefLinkList, nullptr, link);
            }
            else
                wxl::Log::Warn("map file {}: no memory for its global map object's link: not listed", stock::wdtFilename);
            *stock::dungeon = 1;
        }

        /// The whole file, read in one call into a buffer of ours (zeros past what the read gives).
        struct WholeFile
        {
            std::unique_ptr<uint8_t[]> bytes;
            uint32_t size = 0;
        };

        /// Empty, told, when there is no memory for it (no read then).
        WholeFile ReadWhole(SFileImpl* file)
        {
            WholeFile whole;
            const uint32_t size = stock::SFileGetFileSize(file, nullptr);
            whole.bytes.reset(new (std::nothrow) uint8_t[size]());
            if (!whole.bytes)
            {
                wxl::Log::Warn("map file {}: no memory for its {} bytes: read as empty", stock::wdtFilename, size);
                return whole;
            }
            whole.size = size;
            stock::SFileReadFile(file, whole.bytes.get(), size, nullptr, nullptr, 0);
            return whole;
        }
    }

    void __cdecl CMap_LoadWdt(void)
    {
        SFileImpl* file = nullptr;
        if (!stock::SFileOpenFile(stock::wdtFilename, &file) || !file)
        {
            stock::SErrDisplayAppFatal("CMap::LoadWdt() failed %s\n", stock::wdtFilename);
            return;
        }
        const WholeFile whole = ReadWhole(file);
        const Chunks chunks(std::span<const uint8_t>(whole.bytes.get(), whole.size));

        CopyChunk(chunks, Tag("MVER"), stock::version, sizeof(uint32_t));
        CopyChunk(chunks, Tag("MPHD"), stock::header, sizeof(SMMapHeader));
        CopyChunk(chunks, Tag("MAIN"), stock::areaInfo, kAreaInfoCount * sizeof(SMAreaInfo));

        bind::ReadTileFileIds(chunks);
        const bool newer = bind::IsNewerMap(stock::header->m_flags);
        stock::header->m_flags = bind::WithBigAlpha(stock::header->m_flags);

        if (stock::header->m_flags & kGlobalObject)
            PlaceGlobalObject(chunks);

        stock::SetVertexFormat(stock::header->m_flags & kVertexColors ? GxVBF_PNC : GxVBF_PN);

        if (newer)
        {
            constexpr uint32_t kStride = sizeof(SMAreaInfo) / sizeof(uint32_t);
            const uint32_t cleared = bind::ClearMissingRoots(&stock::areaInfo[0].m_flags, kStride, stock::mapPath, stock::mapName,
                                                             [](const char* name) { return FileExists(name); });
            if (cleared)
                wxl::Log::Warn("map file {}: {} tiles without their root left out", stock::wdtFilename, cleared);
        }

        stock::ValidateShaders();
        stock::SFileCloseFile(file);
    }
}
