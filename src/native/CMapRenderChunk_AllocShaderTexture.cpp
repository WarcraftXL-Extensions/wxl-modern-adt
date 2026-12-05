// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::AllocShaderTexture wrapped: the client's alpha texture, then the extra layers' pass textures.

#include "native/Natives.hpp"
#include "native/Originals.hpp"
#include "draw/LayerPass.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    // CMapRenderChunk::AllocShaderTexture, Wow.exe 0x007B9F90 (thiscall).
    void __fastcall CMapRenderChunk_AllocShaderTexture(CMapRenderChunk* self, void* edx)
    {
        g_original.allocShaderTexture(self, edx);
        // The textures of the pass over the client's four layers (layers 4 to 7), made at the same size.
        draw::AllocPassTextures(self);
    }
}
