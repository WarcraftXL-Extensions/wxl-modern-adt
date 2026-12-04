// SPDX-License-Identifier: GPL-3.0-or-later
// Split tile reads (native/SplitReads.hpp): _tex0, _obj0 (and _obj1 for the far doodads) read as the root is, into
// buffers of the side table.

#include "native/SplitReads.hpp"
#include "native/FarCreate.hpp"

#include "bind/EmptyTile.hpp"
#include "bind/SplitArea.hpp"
#include "bind/TileTable.hpp"
#include "draw/Heights.hpp"
#include "native/Natives.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/AsyncFile.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/free/A.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto SFileOpenFile = reinterpret_cast<off::SFileOpenFileFn>(off::SFileOpenFile);
            inline const auto SFileCloseFile = reinterpret_cast<off::SFileCloseFileFn>(off::SFileCloseFile);
            inline const auto SFileGetFileSize = reinterpret_cast<uint32_t(__stdcall*)(void*, uint32_t*)>(off::SFileGetFileSize);
            inline const auto AllocAsyncLoadBuffer = reinterpret_cast<void*(__cdecl*)(int32_t)>(off::CMapArea::AllocAsyncLoadBuffer);
            inline const auto FreeAsyncLoadBuffer = reinterpret_cast<off::CMapArea::FreeAsyncLoadBufferFn>(off::CMapArea::FreeAsyncLoadBuffer);
            inline const auto AsyncFileReadAllocObject = reinterpret_cast<CAsyncObject*(__cdecl*)()>(off::AsyncFileReadAllocObject);
            inline const auto AsyncFileReadObject = reinterpret_cast<void(__cdecl*)(CAsyncObject*, int32_t)>(off::AsyncFileReadObject);
            inline const auto AsyncFileReadDestroyObject = reinterpret_cast<void(__cdecl*)(CAsyncObject*)>(off::AsyncFileReadDestroyObject);
            inline const auto AsyncFileCancel = reinterpret_cast<int32_t(__cdecl*)(CAsyncObject*, void*)>(off::AsyncFile::Cancel);
            inline void* const CMapArea_FreeAsyncObject = reinterpret_cast<void*>(off::CMapArea::FreeAsyncObject);
        }

        // The error lines of tiles without state and of tiles refused: the first ones of each, the rest counted.
        constexpr uint32_t kToldEach = 8;
        uint32_t g_noStateTold = 0;
        bind::SplitCounts g_told{};

        /// A _tex0/_obj0 read is in.
        void __cdecl PartRead(void* param);

        /// The next read of the area in flight becomes the one the client sees; with none left, the three files
        /// are processed, as the client's callback processes its one.
        void Advance(CMapArea* area, bind::SplitArea* split)
        {
            for (bind::SplitFile& file : split->files)
            {
                if (file.reading) {
                    area->m_asyncObject = static_cast<CAsyncObject*>(file.object);
                    area->m_file = area->m_asyncObject->m_file;
                    return;
                }
            }
            CMapArea_ProcessIffChunks(area, nullptr);
            area->m_asyncObject = nullptr;
            area->m_file = nullptr;
        }

        void __cdecl PartRead(void* param)
        {
            bind::SplitFile* file = static_cast<bind::SplitFile*>(param);
            bind::SplitArea* split = bind::SplitOf(file);
            CAsyncObject* object = static_cast<CAsyncObject*>(file->object);
            file->object = nullptr;
            file->reading = false;
            bind::CountFile(static_cast<bind::TilePart>(file->part), file->size);
            Advance(static_cast<CMapArea*>(const_cast<void*>(split->area)), split);
            stock::AsyncFileReadDestroyObject(object);
        }

        /// Ends a _tex0/_obj0 read: a current one frees its buffer through the client's cancel callback, any other
        /// is gone at once and its buffer freed here.
        void Cancel(bind::SplitFile& file)
        {
            if (!file.reading)
                return;
            if (stock::AsyncFileCancel(static_cast<CAsyncObject*>(file.object), stock::CMapArea_FreeAsyncObject))
                stock::FreeAsyncLoadBuffer(file.buffer, file.size);
            file = {nullptr, nullptr, 0, false, file.part, file.owner};
        }
    }

    void ReadTileParts(CMapArea* area, const char* rootName)
    {
        void* files[bind::kTileParts] = {};
        char names[2][bind::kNameSize];
        for (uint8_t part = bind::kTex0; part < bind::kTileParts; part++) {
            if (part == bind::kObj1 && !g_far.create)
                continue;
            const auto kind = static_cast<bind::TileFile>(part - bind::kTex0);
            const uint32_t n = bind::TilePartNames(area->m_index.x, area->m_index.y, rootName, kind, names);
            for (uint32_t i = 0; i < n && !files[part]; i++) {
                if (!stock::SFileOpenFile(names[i], &files[part]))
                    files[part] = nullptr;
            }
        }
        if (!files[bind::kTex0] && !files[bind::kObj0]) {
            if (files[bind::kObj1])
                stock::SFileCloseFile(files[bind::kObj1]);
            return;
        }

        bind::SplitArea* split = bind::BeginSplit(area);
        if (!split) {
            for (void* file : files)
                if (file)
                    stock::SFileCloseFile(file);
            // Its root goes on alone; a state is asked again when it is processed (CMapArea::ProcessIffChunks).
            if (g_noStateTold++ < kToldEach)
                wxl::Log::Error("terrain: no memory for the state of {}'s split files ({} times so far): read without its _tex0 and _obj0",
                                rootName, bind::SplitCountsNow().noState);
            return;
        }
        bind::SplitFile& root = split->files[bind::kRoot];
        root.object = area->m_asyncObject;
        root.buffer = area->m_fileBuffer;
        root.size = static_cast<uint32_t>(area->m_fileSize);
        root.reading = true;

        for (uint8_t part = bind::kTex0; part < bind::kTileParts; part++) {
            if (!files[part])
                continue;
            bind::SplitFile& file = split->files[part];
            file.size = stock::SFileGetFileSize(files[part], nullptr);
            file.buffer = stock::AllocAsyncLoadBuffer(static_cast<int32_t>(file.size));
            CAsyncObject* object = stock::AsyncFileReadAllocObject();
            object->m_file = static_cast<SFileImpl*>(files[part]);
            object->m_buffer = file.buffer;
            object->m_size = file.size;
            object->m_userArg = &file;
            object->m_userPostloadCallback = reinterpret_cast<void*>(&PartRead);
            file.object = object;
            file.reading = true;
            stock::AsyncFileReadObject(object, 0);
        }
    }

    bool RootRead(CMapArea* area)
    {
        bind::SplitArea* split = bind::FindSplit(area);
        if (!split)
            return false;
        // As the client's callback: the files processed (when all are in), then the read's object destroyed.
        bind::SplitFile& root = split->files[bind::kRoot];
        CAsyncObject* object = static_cast<CAsyncObject*>(root.object);
        root.object = nullptr;
        root.reading = false;
        bind::CountFile(bind::kRoot, root.size);
        split->rootKept = root.size;
        Advance(area, split);
        stock::AsyncFileReadDestroyObject(object);
        return true;
    }

    void CancelTileParts(CMapArea* area)
    {
        bind::SplitArea* split = bind::FindSplit(area);
        if (!split || !area->m_asyncObject)
            return;
        // The root's read as the client's Purge would end it; then the others. The client's own Purge then finds
        // no read in flight.
        bind::SplitFile& root = split->files[bind::kRoot];
        if (root.reading) {
            if (!stock::AsyncFileCancel(static_cast<CAsyncObject*>(root.object), stock::CMapArea_FreeAsyncObject))
                area->m_fileBuffer = nullptr;
            root.object = nullptr;
            root.reading = false;
        }
        for (uint8_t part = bind::kTex0; part < bind::kTileParts; part++)
            Cancel(split->files[part]);
        area->m_asyncObject = nullptr;
        area->m_file = nullptr;
    }

    void ReleaseTileParts(const void* area)
    {
        bind::SplitArea* split = bind::FindSplit(area);
        if (!split)
            return;
        for (uint8_t part = bind::kTex0; part < bind::kTileParts; part++) {
            bind::SplitFile& file = split->files[part];
            if (file.reading) {
                Cancel(file);
                continue;
            }
            if (file.buffer) {
                stock::FreeAsyncLoadBuffer(file.buffer, file.size);
                bind::CountFileFreed(static_cast<bind::TilePart>(part), file.size);
            }
        }
        if (split->rootKept)
            bind::CountFileFreed(bind::kRoot, split->rootKept);
        draw::ReleaseHeights(*split);
        ReleaseFarTable(*split);
        bind::EndSplit(split);
    }

    void RefuseTile(CMapArea* area, const char* why)
    {
        // Its _tex0/_obj0 buffers and its state, if it has any: the root's buffer stays the area's.
        ReleaseTileParts(area);
        // The empty tile in the area's own buffer (the client frees it with the area). A root too short to hold it
        // gets a buffer of the client's allocator in its place (SMemAlloc: it ends the client itself when it has none).
        if (!area->m_fileBuffer || static_cast<uint32_t>(area->m_fileSize) < bind::kEmptyTileBytes) {
            void* buffer = stock::AllocAsyncLoadBuffer(static_cast<int32_t>(bind::kEmptyTileBytes));
            if (area->m_fileBuffer)
                stock::FreeAsyncLoadBuffer(area->m_fileBuffer, static_cast<uint32_t>(area->m_fileSize));
            area->m_fileBuffer = buffer;
            area->m_fileSize = static_cast<int32_t>(bind::kEmptyTileBytes);
        }
        area->m_chunkInfo = bind::MakeEmptyTile(area->m_fileBuffer);
        area->m_header = bind::EmptyTileHeader();
        area->m_doodadDef = nullptr;
        area->m_mapObjDef = nullptr;
        area->m_doodadDefCount = 0;
        area->m_mapObjDefCount = 0;
        area->m_m2FileNames = nullptr;
        area->m_wmoFileNames = nullptr;
        area->m_modelFilenamesOffsets = nullptr;
        area->m_wmoFilenamesOffsets = nullptr;
        area->m_flyingBbox = nullptr;
        area->m_textureFlags = nullptr;

        const uint32_t refused = bind::CountRefusedTile();
        if (refused <= kToldEach)
            wxl::Log::Error("terrain: tile {},{} refused ({}): an empty tile in its place, nothing of it is drawn ({} refused so far)",
                            area->m_index.x, area->m_index.y, why, refused);
    }

    void SplitSummary()
    {
        const bind::SplitCounts now = bind::SplitCountsNow();
        if (!now.peak && now.noState == g_told.noState && now.refused == g_told.refused)
            return;
        wxl::Log::Info("terrain: split tiles: {} held at once at most on this map ({} now); since the start {} tiles refused, {} states "
                       "not had for want of memory",
                       now.peak, now.live, now.refused, now.noState);
        g_told = now;
        bind::ResetSplitPeak();
    }
}
