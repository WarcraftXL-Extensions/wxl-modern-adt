// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderSinglePassPixelShader replaced whole: a render chunk drawn once with the terrain's pixel
// program bound by the caller and the fixed vertex path. Layer k's texture on stage k under the layers' texture
// transform (moved for an animated layer, scaled by its texture's scale; a specular chunk's layer 0 a reflection map
// instead), the alpha texture on stage n under its own transform, one draw, layers 4 to 7 laid over, every stage unbound.

#include "native/LayerDraw.hpp"
#include "native/Natives.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    void __fastcall CMapRenderChunk_RenderSinglePassPixelShader(CMapRenderChunk* self, void* /*edx*/)
    {
        namespace ld = layerdraw;
        namespace gx = ld::gx;

        const uint32_t count = self->m_layersCount;
        const bool specular = ld::Specular(self);
        C44Matrix layers, alpha;
        ld::TextureMatrices(self, layers, alpha);

        gx::Set(GxRs_BlendingMode, GxBlend_Opaque);
        gx::UpdateAlphaRef();
        if (self->m_renderFlags & ld::kLightingRow)
            ld::LightingRow(self, count);

        for (uint32_t k = 0; k < count; ++k) {
            const CMapRenderChunkLayer& layer = self->m_layers[k];
            CGxTex* const texture = gx::GxTex(layer.m_texture, 0);
            gx::Bind(ld::TextureStage(k), texture);
            gx::Wrap(texture);
            if (k == 0 && specular) {
                gx::Set(GxRs_TexGen0, GxTexGen_ReflectionMap);
                gx::Set(GxRs_TextureShader0, 0);
                continue;
            }
            const EGxXform xform = ld::TextureTransform(k);
            gx::SetTop(xform, layers);
            if (layer.m_flags & ld::kAnimated)
                ld::Animate(xform, layer.m_flags);
            const float factor = ld::LayerFactor(self, layer);
            if (factor != 1.0f)
                gx::ScaleTexture(xform, factor);
        }

        gx::Bind(ld::TextureStage(count), gx::GxTex(self->m_terrainBlendTexture, 1));
        gx::SetTop(ld::TextureTransform(count), alpha);
        gx::Draw(&self->m_batch);

        draw::DrawExtraLayers(self, draw::Path::FixedVertex);
        ld::UnbindStages(count);
    }
}
