// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::AsyncCallback. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/free/A.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMapArea_ProcessIffChunks = reinterpret_cast<void(__fastcall*)(CMapArea*, void*)>(::wxl::offsets::CMapArea::ProcessIffChunks);
            inline const auto AsyncFileReadDestroyObject = reinterpret_cast<void(__cdecl*)(CAsyncObject *)>(::wxl::offsets::AsyncFileReadDestroyObject);
        }
    }

    // CMapArea::AsyncCallback, Wow.exe 0x007D7020 (cdecl).
    void __cdecl CMapArea_AsyncCallback(void * param)
    {
        CMapArea* area = static_cast<CMapArea*>(param);

        stock::CMapArea_ProcessIffChunks(area, nullptr);
        stock::AsyncFileReadDestroyObject(area->m_asyncObject);
        area->m_asyncObject = nullptr;
        area->m_file = nullptr;
    }
}
