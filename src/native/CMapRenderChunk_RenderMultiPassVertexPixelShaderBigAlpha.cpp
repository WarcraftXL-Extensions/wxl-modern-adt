// SPDX-License-Identifier: GPL-3.0-or-later
// A render chunk's layers drawn one pass each through the terrain vertex program (big alpha maps): the first layer
// opaque, the later ones added over it under a black fog (the fog counted once), each at its texture's scale; the fog
// color put back, layers 4 to 7 laid over them, then no program and no texture left bound. The fog goes through the
// fog color render state when the device's caps flag it (CGxCaps::unk_0134), else through the pixel program's row 2.

#include "native/LayerDrawMultipass.hpp"

#include "wxl/offsets/C4Vector.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;
        namespace gx = ::wxl_modern_adt::draw::gx;

        bool FogAsState() { return gx::Caps().unk_0134 != 0; }

        /// The fog of the layers after the first: black and transparent.
        void BlackFog()
        {
            if (FogAsState())
                gx::Set(GxRs_FogColor, 0);
            else
                gx::Rows(GxSh_Pixel, multipass::kFogRow, multipass::kBlack, 1);
        }

        /// The fog color the chunks are drawn with, put back (as a row: its bytes over 255, by the client's own
        /// conversion).
        void RestoreFog()
        {
            if (FogAsState()) {
                gx::Set(GxRs_FogColor, multipass::FogColorValue());
                return;
            }
            C4Vector color{};
            reinterpret_cast<void(__fastcall*)(C4Vector*, void*, const CImVector*)>(off::C4Vector::ctor)(
                &color, nullptr, reinterpret_cast<const CImVector*>(off::CMapRenderChunk::s_fogColor));
            const float row[4] = {color.x, color.y, color.z, color.w};
            gx::Rows(GxSh_Pixel, multipass::kFogRow, row, 1);
        }
    }

    void __cdecl CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha(CMapRenderChunk* renderChunk)
    {
        multipass::BeginVertexProgram(renderChunk);
        multipass::VertexProgramLayers(renderChunk, [renderChunk] {
            // The layers after the first: added, under a black fog, the later layers' pixel program, no specular light.
            multipass::SetBlending(GxBlend_NoAlphaAdd);
            BlackFog();
            multipass::BindPixelProgram(0);
            if (multipass::IsSpecular(renderChunk))
                multipass::SetVertexProgram(renderChunk, false);
        });
        RestoreFog();
        multipass::FinishVertexProgram(renderChunk);
    }
}
