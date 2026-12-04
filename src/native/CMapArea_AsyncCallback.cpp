// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::AsyncCallback, a split tile processed once its three files are in.

// baseline: gen/CMapArea_AsyncCallback.gen.cpp 0x782ab90745225e48

#include "gen/Types.gen.hpp"
#include "native/SplitReads.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMapArea.hpp"
#include "wxl/offsets/free/A.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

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

        // A split tile is processed once its _tex0 and _obj0 are in too.
        if (RootRead(area)) {
            return;
        }

        stock::CMapArea_ProcessIffChunks(area, nullptr);
        stock::AsyncFileReadDestroyObject(area->m_asyncObject);
        area->m_asyncObject = nullptr;
        area->m_file = nullptr;
    }
}
