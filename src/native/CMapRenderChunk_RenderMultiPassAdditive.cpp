// SPDX-License-Identifier: GPL-3.0-or-later
// A render chunk's layers drawn one pass each without programs (big alpha maps): texture coordinates from the texture
// transforms, each layer with its own alpha texture on stage 1, the first layer opaque, the later ones added over it
// under a black fog (the fog counted once), each at its texture's scale; the fog color put back. No shadow pass, and
// layers 4 to 7 are not drawn on this path.

#include "native/LayerDrawMultipass.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    void __cdecl CMapRenderChunk_RenderMultiPassAdditive(CMapRenderChunk* renderChunk)
    {
        namespace gx = ::wxl_modern_adt::draw::gx;

        C44Matrix layerMatrix;
        multipass::BeginFixed(renderChunk, layerMatrix);
        multipass::FixedLayers(renderChunk, layerMatrix, [] {
            // The layers after the first: added, under a black and transparent fog.
            multipass::SetBlending(GxBlend_NoAlphaAdd);
            gx::Set(GxRs_FogColor, 0);
        });
        gx::Set(GxRs_FogColor, multipass::FogColorValue());
        multipass::ClearTextures();
    }
}
