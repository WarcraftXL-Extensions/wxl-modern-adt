// SPDX-License-Identifier: GPL-3.0-or-later
// CWorldScene::RenderChunks wrapped: the ground of a map flagged upside down drawn facing down.

#include "native/Natives.hpp"
#include "native/Originals.hpp"
#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    // CWorldScene::RenderChunks, Wow.exe 0x00798DA0 (cdecl).
    void __cdecl CWorldScene_RenderChunks(void)
    {
        namespace off = ::wxl::offsets;
        // A map flagged upside down (MPHD 0x20): its ground faces down, its lists drawn culled the other way. The
        // culling is set inside a push of the render states of its own, popped by the client's pop after the draw.
        const bool upsideDown =
            draw::g_draw.upsideDown && (reinterpret_cast<const SMMapHeader*>(off::CMap::header)->m_flags & draw::kUpsideDown);
        const int32_t culling = upsideDown ? draw::gx::Device()->m_appRenderStates.m_data[GxRs_Culling].m_value.m_data.i[0] : 0;
        if (culling != 1 && culling != 2)
        {
            g_original.renderChunks();
            return;
        }
        reinterpret_cast<off::CGxDevice::RsPushFn>(off::CGxDevice::RsPush)(draw::gx::Device(), nullptr);
        draw::gx::Set(GxRs_Culling, 3 - culling);
        g_original.renderChunks();
        reinterpret_cast<off::CGxDevice::RsPopFn>(off::CGxDevice::RsPop)(draw::gx::Device(), nullptr);
    }
}
