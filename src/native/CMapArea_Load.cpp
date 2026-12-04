// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::Load reading a split tile's _tex0 and _obj0 beside its root, the root by its FileDataID's name on a newer map.

// baseline: gen/CMapArea_Load.gen.cpp 0x5898682ad759f35f

#include "gen/Types.gen.hpp"
#include "bind/TileTable.hpp"
#include "native/SplitReads.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/free/A.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CMap_SafeOpen = reinterpret_cast<int32_t(__cdecl*)(const char *, SFileImpl **)>(::wxl::offsets::CMap::SafeOpen);
            inline const auto SFileGetFileSize = reinterpret_cast<uint32_t(__stdcall*)(SFileImpl *, uint32_t *)>(::wxl::offsets::SFileGetFileSize);
            inline const auto CMapArea_AllocAsyncLoadBuffer = reinterpret_cast<void *(__cdecl*)(int32_t)>(::wxl::offsets::CMapArea::AllocAsyncLoadBuffer);
            inline const auto AsyncFileReadAllocObject = reinterpret_cast<CAsyncObject *(__cdecl*)()>(::wxl::offsets::AsyncFileReadAllocObject);
            inline const auto AsyncFileReadObject = reinterpret_cast<void(__cdecl*)(CAsyncObject *, int32_t)>(::wxl::offsets::AsyncFileReadObject);
            inline const auto CMapArea_AsyncCallback = reinterpret_cast<void*>(::wxl::offsets::CMapArea::AsyncCallback);
            inline char* const CMap_mapPath = reinterpret_cast<char*>(::wxl::offsets::CMap::mapPath);
            inline char* const CMap_mapName = reinterpret_cast<char*>(::wxl::offsets::CMap::mapName);
        }
    }

    // CMapArea::Load, Wow.exe 0x007D7150 (thiscall).
    void __fastcall CMapArea_Load(CMapArea* self, void* /* edx */, const char * fileName)
    {
        // A newer map names its roots by FileDataID (MAID): the name from the FileDataID tables, else the usual one.
        char rootName[bind::kNameSize];

        if (bind::FileIdsOf(self->m_index.x, self->m_index.y)) {
            bind::TileRootName(self->m_index.x, self->m_index.y, stock::CMap_mapPath, stock::CMap_mapName, rootName);
            fileName = rootName;
        }

        stock::CMap_SafeOpen(fileName, &self->m_file);
        self->m_fileSize = stock::SFileGetFileSize(self->m_file, nullptr);
        self->m_fileBuffer = stock::CMapArea_AllocAsyncLoadBuffer(self->m_fileSize);
        self->m_asyncObject = stock::AsyncFileReadAllocObject();
        self->m_asyncObject->m_file = self->m_file;
        self->m_asyncObject->m_buffer = self->m_fileBuffer;
        self->m_asyncObject->m_size = self->m_fileSize;
        self->m_asyncObject->m_userArg = self;
        self->m_asyncObject->m_userPostloadCallback = reinterpret_cast<void*>(stock::CMapArea_AsyncCallback);
        stock::AsyncFileReadObject(self->m_asyncObject, 0);

        // A split tile's _tex0 and _obj0, read beside the root.
        ReadTileParts(self, fileName);
    }
}
