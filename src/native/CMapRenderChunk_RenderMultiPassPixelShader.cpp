// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderMultiPassPixelShader replaced whole: a render chunk of a map without big alpha drawn one pass
// per layer with the terrain's pixel programs and the fixed vertex path, the first layer opaque and the later ones
// alpha blended (native/LayerDraw.hpp), each layer's texture transform scaled by its texture's scale, then layers 4 to 7
// laid over.

#include "native/LayerDraw.hpp"
#include "native/Natives.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace gx = layerdraw::gx;

        // The later layers laid over the first by their alpha.
        void AlphaBlended()
        {
            gx::Set(GxRs_BlendingMode, GxBlend_Alpha);
            gx::UpdateAlphaRef();
        }
    }

    void __cdecl CMapRenderChunk_RenderMultiPassPixelShader(CMapRenderChunk* renderChunk)
    {
        layerdraw::MultiPassPixelShader(renderChunk, &AlphaBlended, nullptr);
    }
}
