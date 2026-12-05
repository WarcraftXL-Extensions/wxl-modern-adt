// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::Load wrapped: a newer map's root named by its FileDataID before the client's read, a split tile's _tex0
// and _obj0 read beside it after.

#include "client/Types.hpp"
#include "bind/TileTable.hpp"
#include "native/Natives.hpp"
#include "native/Originals.hpp"
#include "native/SplitReads.hpp"

#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    // CMapArea::Load, Wow.exe 0x007D7150 (thiscall).
    void __fastcall CMapArea_Load(CMapArea* self, void* edx, const char* fileName)
    {
        // A newer map names its roots by FileDataID (MAID): the name from the FileDataID tables, else the usual one.
        char rootName[bind::kNameSize];

        if (bind::FileIdsOf(self->m_index.x, self->m_index.y)) {
            bind::TileRootName(self->m_index.x, self->m_index.y, reinterpret_cast<char*>(::wxl::offsets::CMap::mapPath),
                               reinterpret_cast<char*>(::wxl::offsets::CMap::mapName), rootName);
            fileName = rootName;
        }

        // The client opens the root and queues its read (area->m_asyncObject, called back by CMapArea::AsyncCallback).
        g_original.areaLoad(self, edx, fileName);

        // A split tile's _tex0 and _obj0, read beside the root.
        ReadTileParts(self, fileName);
    }
}
