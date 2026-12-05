// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha replaced whole: a render chunk of a big-alpha map drawn one pass
// per layer with the terrain's pixel programs and the fixed vertex path (native/LayerDraw.hpp), the first layer opaque
// and the later ones added without alpha under a black fog, each layer's texture transform scaled by its texture's
// scale; the terrain's fog colour put back after the passes, then layers 4 to 7 laid over.

#include "native/LayerDraw.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/C4Vector.hpp"

#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace gx = layerdraw::gx;
        namespace off = ::wxl::offsets;

        constexpr float kBlack[4] = {0.0f, 0.0f, 0.0f, 0.0f};

        // The fog through the GxRs_FogColor state when the device's caps say so (unk_0134), else pixel row 2.
        bool FogByState() { return gx::Caps().unk_0134 != 0; }

        // The later layers added without alpha, under a black fog.
        void AddedUnderBlackFog()
        {
            gx::Set(GxRs_BlendingMode, GxBlend_NoAlphaAdd);
            gx::UpdateAlphaRef();
            if (FogByState())
                gx::Set(GxRs_FogColor, 0);
            else
                gx::Rows(GxSh_Pixel, 2, kBlack, 1);
        }

        // The terrain's fog colour (CMapRenderChunk::s_fogColor) put back: its 32-bit word as the state, or its r, g, b,
        // a over 255 as pixel row 2, made by the client's C4Vector constructor from a CImVector.
        void FogPutBack()
        {
            const auto* const fog = reinterpret_cast<const CImVector*>(off::CMapRenderChunk::s_fogColor);
            if (FogByState()) {
                uint32_t word;
                std::memcpy(&word, fog, sizeof word);
                gx::Set(GxRs_FogColor, static_cast<int32_t>(word));
                return;
            }
            C4Vector colour;
            reinterpret_cast<void(__fastcall*)(C4Vector*, void*, const CImVector*)>(off::C4Vector::ctor)(&colour, nullptr, fog);
            gx::Rows(GxSh_Pixel, 2, &colour.x, 1);
        }
    }

    void __cdecl CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha(CMapRenderChunk* renderChunk)
    {
        layerdraw::MultiPassPixelShader(renderChunk, &AddedUnderBlackFog, &FogPutBack);
    }
}
