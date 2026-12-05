// SPDX-License-Identifier: GPL-3.0-or-later
// A render chunk's layers drawn one pass each through the terrain vertex program (big alpha maps): the first layer
// opaque, the later ones added over it under a black fog (the fog counted once), each at its texture's scale; the fog
// color put back, layers 4 to 7 laid over them, then no program and no texture left bound. The fog goes through the
// fog color render state when the device's caps flag it (CGxCaps::unk_0134), else through the pixel program's row 2.

#include "native/LayerDraw.hpp"
#include "native/Natives.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    void __cdecl CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha(CMapRenderChunk* renderChunk)
    {
        layerdraw::BeginVertexProgram(renderChunk);
        layerdraw::VertexProgramLayers(renderChunk, [renderChunk] {
            // The layers after the first: added, under a black fog, the later layers' pixel program, no specular light.
            layerdraw::SetBlending(GxBlend_NoAlphaAdd);
            layerdraw::BlackFog();
            layerdraw::BindPixelProgram(0);
            if (layerdraw::Specular(renderChunk))
                layerdraw::SetVertexProgram(renderChunk, layerdraw::kProgramLayers, false);
        });
        layerdraw::RestoreFog();
        layerdraw::FinishLayers(renderChunk, draw::Path::VertexProgram);
    }
}
