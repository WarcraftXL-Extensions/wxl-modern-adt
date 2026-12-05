// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha replaced whole: a render chunk of a big-alpha map drawn one pass
// per layer with the terrain's pixel programs and the fixed vertex path (native/LayerDraw.hpp), the first layer opaque
// and the later ones added without alpha under a black fog, each layer's texture transform scaled by its texture's
// scale; the terrain's fog colour put back after the passes, then layers 4 to 7 laid over. The fog goes through the
// fog color render state when the device's caps flag it (CGxCaps::unk_0134), else through the pixel program's row 2.

#include "native/LayerDraw.hpp"
#include "native/Natives.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        // The later layers added without alpha, under a black fog.
        void AddedUnderBlackFog()
        {
            layerdraw::SetBlending(GxBlend_NoAlphaAdd);
            layerdraw::BlackFog();
        }
    }

    void __cdecl CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha(CMapRenderChunk* renderChunk)
    {
        layerdraw::MultiPassPixelShader(renderChunk, &AddedUnderBlackFog, &layerdraw::RestoreFog);
    }
}
