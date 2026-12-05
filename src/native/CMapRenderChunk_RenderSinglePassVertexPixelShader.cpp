// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderSinglePassVertexPixelShader replaced whole: a render chunk drawn once with the terrain's vertex
// program and the pixel program bound by the caller. Layer k's texture on stage k (an animated layer's move in its
// offset row c13 + k), the alpha texture on stage n, the vertex program set by the client's SetVertexShader, then each
// layer's scale and offset rows multiplied by its texture's scale. The height blend draws the chunk where it applies,
// else the client's one draw and layers 4 to 7; the animated offsets are cleared, the chunk's blend meshes drawn, every
// stage unbound.

#include "draw/BlendMeshes.hpp"
#include "draw/Heights.hpp"
#include "native/LayerDraw.hpp"
#include "native/Natives.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    void __fastcall CMapRenderChunk_RenderSinglePassVertexPixelShader(CMapRenderChunk* self, void* /*edx*/)
    {
        namespace ld = layerdraw;
        namespace gx = ld::gx;

        const uint32_t count = self->m_layersCount;
        CMapRenderChunk_SVertexShaderConstants& consts = ld::VertexConstants();

        ld::SetBlending(GxBlend_Opaque);
        if (self->m_renderFlags & ld::kLightingRow)
            ld::LightingRow(self, count);

        for (uint32_t k = 0; k < count; ++k) {
            const CMapRenderChunkLayer& layer = self->m_layers[k];
            ld::BindLayerTexture(ld::TextureStage(k), layer);
            if (ld::Animated(layer))
                ld::AnimateOffset(consts.m_texOffset[k], layer.m_flags);
        }
        gx::Bind(ld::TextureStage(count), self->m_terrainBlendTexture ? gx::GxTex(self->m_terrainBlendTexture, 1) : nullptr);

        ld::SetVertexProgram(self, static_cast<int32_t>(count + 1), ld::Specular(self));

        // Texture scale, over the rows SetVertexShader has just written (here only, or it would build up).
        bool scaled = false;
        for (uint32_t k = 0; k < count; ++k) {
            const float factor = ld::LayerFactor(self, self->m_layers[k]);
            if (factor == 1.0f)
                continue;
            consts.m_texScale[k + 1].x *= factor;
            consts.m_texScale[k + 1].y *= factor;
            consts.m_texOffset[k].x *= factor;
            consts.m_texOffset[k].y *= factor;
            scaled = true;
        }
        if (scaled) {
            gx::Rows(GxSh_Vertex, ld::kOffsetRow, &consts.m_texOffset[0].x, 4);
            gx::Rows(GxSh_Vertex, ld::kScaleRow, &consts.m_texScale[1].x, 4);
        }

        const bool heightDrawn = draw::DrawHeightBlend(self);
        if (!heightDrawn)
            gx::Draw(&self->m_batch);

        for (uint32_t k = 0; k < count; ++k) {
            if (!ld::Animated(self->m_layers[k]))
                continue;
            consts.m_texOffset[k].x = 0.0f;
            consts.m_texOffset[k].y = 0.0f;
            gx::Rows(GxSh_Vertex, ld::kOffsetRow + k, &consts.m_texOffset[k].x, 1);
        }

        if (!heightDrawn)
            draw::DrawExtraLayers(self, draw::Path::VertexProgram);
        draw::DrawBlendMeshes(self);
        ld::UnbindStages(count);
    }
}
