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

    namespace
    {
        namespace off = ::wxl::offsets;

        // CMapRenderChunk::SVertexShaderConstants rows: m_texOffset[k] is c13 + k, m_texScale[k] is c17 + k.
        constexpr uint32_t kOffsetRow = 13;
        constexpr uint32_t kLayerScaleRow = 18;   // m_texScale[1], layer 0's
    }

    void __fastcall CMapRenderChunk_RenderSinglePassVertexPixelShader(CMapRenderChunk* self, void* /*edx*/)
    {
        namespace ld = layerdraw;
        namespace gx = ld::gx;

        const uint32_t count = self->m_layersCount;
        auto& consts = *reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(off::CMapRenderChunk::s_vertexShaderConsts);

        gx::Set(GxRs_BlendingMode, GxBlend_Opaque);
        gx::UpdateAlphaRef();
        if (self->m_renderFlags & ld::kLightingRow)
            ld::LightingRow(self, count);

        for (uint32_t k = 0; k < count; ++k) {
            const CMapRenderChunkLayer& layer = self->m_layers[k];
            CGxTex* const texture = gx::GxTex(layer.m_texture, 0);
            gx::Bind(ld::TextureStage(k), texture);
            gx::Wrap(texture);
            if (layer.m_flags & ld::kAnimated) {
                const C4Vector move = draw::Animation(static_cast<uint16_t>(layer.m_flags));
                consts.m_texOffset[k].x = -(move.x * 0.125f);
                consts.m_texOffset[k].y = -(move.y * 0.125f);
            }
        }
        gx::Bind(ld::TextureStage(count), self->m_terrainBlendTexture ? gx::GxTex(self->m_terrainBlendTexture, 1) : nullptr);

        reinterpret_cast<void(__cdecl*)(CMapRenderChunk*, int32_t, int32_t)>(off::CMapRenderChunk::SetVertexShader)(
            self, static_cast<int32_t>(count + 1), ld::Specular(self) ? 1 : 0);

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
            gx::Rows(GxSh_Vertex, kOffsetRow, &consts.m_texOffset[0].x, 4);
            gx::Rows(GxSh_Vertex, kLayerScaleRow, &consts.m_texScale[1].x, 4);
        }

        const bool heightDrawn = draw::DrawHeightBlend(self);
        if (!heightDrawn)
            gx::Draw(&self->m_batch);

        for (uint32_t k = 0; k < count; ++k) {
            if (!(self->m_layers[k].m_flags & ld::kAnimated))
                continue;
            consts.m_texOffset[k].x = 0.0f;
            consts.m_texOffset[k].y = 0.0f;
            gx::Rows(GxSh_Vertex, kOffsetRow + k, &consts.m_texOffset[k].x, 1);
        }

        if (!heightDrawn)
            draw::DrawExtraLayers(self, draw::Path::VertexProgram);
        draw::DrawBlendMeshes(self);
        ld::UnbindStages(count);
    }
}
