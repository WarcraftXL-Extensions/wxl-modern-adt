// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::LoadArea. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto SStrPrintf = reinterpret_cast<size_t(__cdecl*)(char *, size_t, const char *, ...)>(::wxl::offsets::SStrPrintf);
            inline const auto CMapArea_Load = reinterpret_cast<void(__fastcall*)(CMapArea*, void*, const char *)>(::wxl::offsets::CMapArea::Load);
            inline char* const CMap_mapPath = reinterpret_cast<char*>(::wxl::offsets::CMap::mapPath);
            inline char* const CMap_mapName = reinterpret_cast<char*>(::wxl::offsets::CMap::mapName);
        }
    }

    // CMap::LoadArea, Wow.exe 0x007D9A20 (cdecl).
    void __cdecl CMap_LoadArea(CMapArea * area)
    {
        char fileName[256];
        stock::SStrPrintf(fileName, sizeof(fileName), "%s\\%s_%d_%d.adt", stock::CMap_mapPath, stock::CMap_mapName, area->m_index.x, area->m_index.y);
        stock::CMapArea_Load(area, nullptr, fileName);
    }
}
