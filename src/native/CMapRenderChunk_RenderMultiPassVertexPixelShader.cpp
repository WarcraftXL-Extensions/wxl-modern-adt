// SPDX-License-Identifier: GPL-3.0-or-later
// A render chunk's layers drawn one pass each through the terrain vertex program (maps without big alpha): the first
// layer opaque, the later ones alpha blended over it, each reading its channel of the chunk's alpha texture and drawn at
// its texture's scale; layers 4 to 7 laid over them, then no program and no texture left bound.

#include "native/LayerDraw.hpp"
#include "native/Natives.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    void __cdecl CMapRenderChunk_RenderMultiPassVertexPixelShader(CMapRenderChunk* renderChunk)
    {
        layerdraw::BeginVertexProgram(renderChunk);
        layerdraw::VertexProgramLayers(renderChunk, [renderChunk] {
            // The layers after the first: alpha blended, the later layers' pixel program, no specular light.
            layerdraw::SetBlending(GxBlend_Alpha);
            layerdraw::BindPixelProgram(0);
            if (layerdraw::Specular(renderChunk))
                layerdraw::SetVertexProgram(renderChunk, layerdraw::kProgramLayers, false);
        });
        layerdraw::FinishLayers(renderChunk, draw::Path::VertexProgram);
    }
}
