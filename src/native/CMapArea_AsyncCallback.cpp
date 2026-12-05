// SPDX-License-Identifier: GPL-3.0-or-later
// CMapArea::AsyncCallback wrapped: a split tile waits for its three files, a one-file tile goes to the client's callback.

#include "client/Types.hpp"
#include "native/Natives.hpp"
#include "native/Originals.hpp"
#include "native/SplitReads.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    // CMapArea::AsyncCallback, Wow.exe 0x007D7020 (cdecl).
    void __cdecl CMapArea_AsyncCallback(void* param)
    {
        // A split tile is processed once its _tex0 and _obj0 are in too (native/SplitReads.hpp).
        if (RootRead(static_cast<CMapArea*>(param))) {
            return;
        }

        g_original.areaCallback(param);
    }
}
