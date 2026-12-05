// SPDX-License-Identifier: GPL-3.0-or-later
// A render chunk's layers drawn one pass each without programs (maps without big alpha): texture coordinates from the
// texture transforms, each layer with its own alpha texture on stage 1, the first layer opaque, the later ones alpha
// blended over it, each at its texture's scale; then the shadow pass when shadows are on. Layers 4 to 7 are not drawn
// on this path.

#include "native/LayerDrawMultipass.hpp"

#include "wxl/offsets/CWorld.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;
        namespace gx = ::wxl_modern_adt::draw::gx;

        /// CWorld::enables' shadow flag (Enable_Shadow), in its low byte.
        constexpr uint8_t kShadows = 0x40;

        /// The chunk's shadow over its layers: the shadow modulation texture on stage 0, the chunk's shadow on stage 1,
        /// with the transforms, light and coordinates the last layer left.
        void DrawShadow(CMapRenderChunk* renderChunk)
        {
            const uint8_t enables = *reinterpret_cast<const uint8_t*>(off::CWorld::enables);
            if (!renderChunk->m_shadowTexture || !(enables & kShadows))
                return;
            multipass::SetBlending(GxBlend_Alpha);
            gx::Bind(GxRs_Texture0, gx::GxTex(*reinterpret_cast<CTexture* const*>(off::CWorld::shadowModTexture), 1));
            gx::Bind(GxRs_Texture1, gx::GxTex(renderChunk->m_shadowTexture, 1));
            gx::Draw(&renderChunk->m_batch);
        }
    }

    void __cdecl CMapRenderChunk_RenderMultiPassAlpha(CMapRenderChunk* renderChunk)
    {
        C44Matrix layerMatrix;
        multipass::BeginFixed(renderChunk, layerMatrix);
        multipass::FixedLayers(renderChunk, layerMatrix, [] { multipass::SetBlending(GxBlend_Alpha); });
        DrawShadow(renderChunk);
        multipass::ClearTextures();
    }
}
