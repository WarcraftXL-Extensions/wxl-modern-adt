// SPDX-License-Identifier: GPL-3.0-or-later
// What the native layer draws share: the render chunk's flags they read, the client's texture transforms of a chunk
// and of an animated layer, a layer's texture scale, the single pass's lighting row and unbinding, and the multi-pass
// draw with pixel programs (its second pass's blending and its end left to each variant).

#pragma once

#include "client/Types.hpp"
#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdint>

namespace wxl_modern_adt::native::layerdraw
{
    using namespace wxl_modern_adt::client;
    namespace off = ::wxl::offsets;
    namespace gx = ::wxl_modern_adt::draw::gx;

    // CMapRenderChunk::m_renderFlags (low byte).
    inline constexpr int16_t kLightingRow = 0x1;   // the single pass sends the layers' lighting row
    inline constexpr int16_t kSpecular = 0x4;      // layer 0 is a reflection map

    // CMapRenderChunkLayer::m_flags (low byte).
    inline constexpr int16_t kAnimated = 0x40;
    inline constexpr int16_t kUnlit = 0x80;

    inline EGxRenderState TextureStage(uint32_t stage) { return static_cast<EGxRenderState>(GxRs_Texture0 + stage); }
    inline EGxXform TextureTransform(uint32_t stage) { return static_cast<EGxXform>(GxXform_Tex0 + stage); }

    inline bool Specular(const CMapRenderChunk* renderChunk) { return (renderChunk->m_renderFlags & kSpecular) != 0; }

    inline C44Matrix Identity() { return {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}; }

    /// The layers' (`layers`) and the alpha texture's (`alpha`) texture transforms of a render chunk, composed by the
    /// client's CMapRenderChunk::ComputeTexMatrices onto identity, from the camera's offset to the chunk.
    inline void TextureMatrices(const CMapRenderChunk* renderChunk, C44Matrix& layers, C44Matrix& alpha)
    {
        const C3Vector& camera = *reinterpret_cast<const C3Vector*>(off::CWorldScene::s_camPos);
        const C3Vector offset{camera.x - renderChunk->m_vec1.x, camera.y - renderChunk->m_vec1.y, camera.z - renderChunk->m_vec1.z};
        const float geoToTex = *reinterpret_cast<const float*>(off::CMapChunk::s_geoToTex);
        layers = Identity();
        alpha = Identity();
        reinterpret_cast<void(__cdecl*)(C44Matrix&, C44Matrix&, const C3Vector&, float)>(off::CMapRenderChunk::ComputeTexMatrices)(
            layers, alpha, offset, -geoToTex);
    }

    /// A layer's animation (its direction and speed flags) applied in place to a transform's current matrix by the
    /// client's C44Matrix::Translate, the stack marked as set first.
    inline void Animate(EGxXform xform, int16_t flags)
    {
        const C44Matrix current = gx::Top(xform);
        gx::SetTop(xform, current);
        const C4Vector move = draw::Animation(static_cast<uint16_t>(flags));
        const C3Vector by{move.x, move.y, move.z};
        reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, const C3Vector&)>(off::C44Matrix::Translate)(&gx::Top(xform), nullptr, by);
    }

    /// The texture scale factor of a layer (1 when texture scale is off or the texture has none).
    inline float LayerFactor(const CMapRenderChunk* renderChunk, const CMapRenderChunkLayer& layer)
    {
        return draw::LayerScale(renderChunk, static_cast<uint32_t>(layer.m_textureId));
    }

    /// The single pass's lighting row (pixel row 1): component k is 0 for an unlit layer k below `count`, else 1.
    inline void LightingRow(const CMapRenderChunk* renderChunk, uint32_t count)
    {
        float row[4];
        for (uint32_t k = 0; k < 4; ++k)
            row[k] = (k < count && (renderChunk->m_layers[k].m_flags & kUnlit) != 0) ? 0.0f : 1.0f;
        gx::Rows(GxSh_Pixel, 1, row, 1);
    }

    /// Texture stages `last` down to 0 bound to nothing through the device.
    inline void UnbindStages(uint32_t last)
    {
        for (uint32_t stage = last + 1; stage-- > 0;)
            gx::Bind(TextureStage(stage), nullptr);
    }

    /// A render chunk drawn one pass per layer with the terrain's pixel programs and texture transforms: each layer's
    /// texture on stage 0 under the layers' transform (animated, scaled), the alpha texture on stage 1, the first pass
    /// opaque with pixel program 1, the later ones blended as `secondPass` sets up when the second pass starts, with
    /// pixel program 0. After the passes `afterPasses` (when given), layers 4 to 7, then the programs and stages cleared.
    inline void MultiPassPixelShader(CMapRenderChunk* renderChunk, void (*secondPass)(), void (*afterPasses)())
    {
        const uint32_t count = renderChunk->m_layersCount;
        const bool specular = Specular(renderChunk);
        CGxShader* const* const programs = reinterpret_cast<CGxShader* const*>(off::CMapRenderChunk::s_pixelShader);
        const C4Vector* const channels = reinterpret_cast<const C4Vector*>(off::s_layerChannel);

        C44Matrix layers, alpha;
        TextureMatrices(renderChunk, layers, alpha);
        gx::SetTop(GxXform_Tex0, layers);
        gx::SetTop(GxXform_Tex1, alpha);

        gx::Set(GxRs_BlendingMode, GxBlend_Opaque);
        gx::UpdateAlphaRef();
        gx::Bind(GxRs_Texture1, gx::GxTex(renderChunk->m_terrainBlendTexture, 1));
        gx::Bind(GxRs_PixelShader, programs[1]);

        for (uint32_t k = 0; k < count; ++k) {
            const CMapRenderChunkLayer& layer = renderChunk->m_layers[k];
            const bool reflection = k == 0 && specular;
            const bool unlit = (layer.m_flags & kUnlit) != 0;
            const bool animated = (layer.m_flags & kAnimated) != 0;

            CGxTex* const texture = gx::GxTex(layer.m_texture, 0);
            gx::Bind(GxRs_Texture0, texture);
            gx::Wrap(texture);
            if (reflection) {
                gx::Set(GxRs_TexGen0, GxTexGen_ReflectionMap);
                gx::Set(GxRs_TextureShader0, 0);
            }
            if (unlit)
                gx::Set(GxRs_Lighting, 0);
            if (animated)
                Animate(GxXform_Tex0, layer.m_flags);
            if (k == 1) {
                secondPass();
                gx::Bind(GxRs_PixelShader, programs[0]);
            }
            const float factor = LayerFactor(renderChunk, layer);
            if (factor != 1.0f && !reflection)
                gx::ScaleTexture(GxXform_Tex0, factor);
            gx::Rows(GxSh_Pixel, 0, &channels[k].x, 1);
            gx::Draw(&renderChunk->m_batch);

            if (reflection) {
                gx::Set(GxRs_TexGen0, GxTexGen_EyeLinear);
                gx::Set(GxRs_TextureShader0, 1);
            }
            if (unlit)
                gx::Set(GxRs_Lighting, 1);
            if (animated || factor != 1.0f)
                gx::SetTop(GxXform_Tex0, layers);
        }

        if (afterPasses)
            afterPasses();
        draw::DrawExtraLayers(renderChunk, draw::Path::FixedVertex);
        gx::Bind(GxRs_VertexShader, nullptr);
        gx::Bind(GxRs_PixelShader, nullptr);
        gx::Set(GxRs_Texture0, 0);
        gx::Set(GxRs_Texture1, 0);
    }
}
