// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::AllocShadowTexture wrapped: no shadow texture for a chunk without a shadow map, else the client's.

#include "native/Natives.hpp"
#include "native/Originals.hpp"

#include "wxl/offsets/free/H.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    // CMapRenderChunk::AllocShadowTexture, Wow.exe 0x007B9EE0 (thiscall).
    void __fastcall CMapRenderChunk_AllocShadowTexture(CMapRenderChunk* self, void* edx)
    {
        // A split chunk flagged as shadowed whose _tex0 holds no MCSH has no shadow map: its texture closed, none made
        // (the client's makes one for every chunk flagged as shadowed, and fills it from the chunk's map).
        if (!self->m_mapChunks[0]->m_shadowMap)
        {
            if (self->m_shadowTexture)
                reinterpret_cast<::wxl::offsets::HandleCloseFn>(::wxl::offsets::HandleClose)(self->m_shadowTexture);
            self->m_shadowTexture = nullptr;
            return;
        }
        g_original.allocShadowTexture(self, edx);
    }
}
