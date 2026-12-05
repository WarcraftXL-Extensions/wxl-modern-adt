// SPDX-License-Identifier: GPL-3.0-or-later
// The steps the four multi-pass layer draws share: one draw per layer of a render chunk, either through the terrain
// vertex program (its constant rows) or through the fixed vertex path (texture transforms), each layer at its texture's
// scale. Each draw names what it does at its second layer and around the layers; the loops here do the rest.

#pragma once

#include "native/Natives.hpp"

#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::native::multipass
{
    using namespace wxl_modern_adt::client;
    namespace off = ::wxl::offsets;
    namespace gx = ::wxl_modern_adt::draw::gx;

    /// A layer's flags: its texture animated, its draw unlit.
    inline constexpr uint32_t kAnimated = 0x40;
    inline constexpr uint32_t kUnlit = 0x80;
    /// A render chunk's flag for the specular terrain (its first layer lit by the reflection map).
    inline constexpr uint32_t kSpecular = 0x4;

    /// The vertex program's rows: layer 0's texture offset, layer 0's texture scale, the ambient light.
    inline constexpr uint32_t kOffsetRow = 13;
    inline constexpr uint32_t kScaleRow = 18;
    inline constexpr uint32_t kAmbientRow = 25;
    /// The pixel program's rows: the alpha channel a layer reads, the fog color (programs of the big alpha maps).
    inline constexpr uint32_t kChannelRow = 0;
    inline constexpr uint32_t kFogRow = 2;

    /// The layer count the vertex program is always set up for.
    inline constexpr int32_t kProgramLayers = 2;

    inline constexpr float kWhite[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    inline constexpr float kBlack[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    inline CMapRenderChunk_SVertexShaderConstants& VertexConstants()
    {
        return *reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(off::CMapRenderChunk::s_vertexShaderConsts);
    }

    inline float GeoToTex() { return *reinterpret_cast<const float*>(off::CMapChunk::s_geoToTex); }

    inline bool IsSpecular(const CMapRenderChunk* renderChunk)
    {
        return (static_cast<uint32_t>(static_cast<uint16_t>(renderChunk->m_renderFlags)) & kSpecular) != 0;
    }

    inline uint32_t FlagsOf(const CMapRenderChunkLayer& layer) { return static_cast<uint16_t>(layer.m_flags); }

    /// The layer's texture coordinates factor (1, or 1 / 2^s of its texture's flags); a negative id reads as none.
    inline float FactorOf(const CMapRenderChunk* renderChunk, const CMapRenderChunkLayer& layer)
    {
        return draw::LayerScale(renderChunk, static_cast<uint32_t>(layer.m_textureId));
    }

    /// A blending mode and the alpha reference that goes with it.
    inline void SetBlending(EGxBlend mode)
    {
        gx::Set(GxRs_BlendingMode, static_cast<int32_t>(mode));
        gx::UpdateAlphaRef();
    }

    /// A layer's own texture on stage 0, wrapped.
    inline void BindLayerTexture(const CMapRenderChunkLayer& layer)
    {
        CGxTex* const texture = gx::GxTex(layer.m_texture, 0);
        gx::Bind(GxRs_Texture0, texture);
        gx::Wrap(texture);
    }

    /// The fog color as the render state holds it (its four bytes as one 32-bit value).
    inline void* FogColorValue()
    {
        uint32_t bits = 0;
        std::memcpy(&bits, reinterpret_cast<const void*>(off::CMapRenderChunk::s_fogColor), sizeof bits);
        return reinterpret_cast<void*>(static_cast<uintptr_t>(bits));
    }

    /// Stages 0 and 1 left without texture.
    inline void ClearTextures()
    {
        gx::Set(GxRs_Texture0, nullptr);
        gx::Set(GxRs_Texture1, nullptr);
    }

    // --- the vertex program path ---------------------------------------------------------------------------------

    /// One vertex program row from a vector (its four floats).
    inline void VertexRow(uint32_t index, const C4Vector& v)
    {
        const float row[4] = {v.x, v.y, v.z, v.w};
        gx::Rows(GxSh_Vertex, index, row, 1);
    }

    /// One vertex program row from a vector with x and y times f.
    inline void ScaledVertexRow(uint32_t index, const C4Vector& v, float f)
    {
        const float row[4] = {v.x * f, v.y * f, v.z, v.w};
        gx::Rows(GxSh_Vertex, index, row, 1);
    }

    /// The vertex program set up for two layers, with or without the specular light.
    inline void SetVertexProgram(CMapRenderChunk* renderChunk, bool specular)
    {
        reinterpret_cast<void(__cdecl*)(CMapRenderChunk*, int32_t, int32_t)>(off::CMapRenderChunk::SetVertexShader)(
            renderChunk, kProgramLayers, specular ? 1 : 0);
    }

    /// The pixel program for the first layer (1) or the later ones (0), as the client holds it now.
    inline void BindPixelProgram(uint32_t which)
    {
        gx::Bind(GxRs_PixelShader, reinterpret_cast<CGxShader* const*>(off::CMapRenderChunk::s_pixelShader)[which]);
    }

    /// Before the first layer: opaque, the chunk's alpha texture on stage 1, the vertex and first pixel programs.
    inline void BeginVertexProgram(CMapRenderChunk* renderChunk)
    {
        SetBlending(GxBlend_Opaque);
        gx::Bind(GxRs_Texture1, gx::GxTex(renderChunk->m_terrainBlendTexture, 1));
        SetVertexProgram(renderChunk, IsSpecular(renderChunk));
        BindPixelProgram(1);
    }

    /// Each layer drawn once with its texture, channel, light and animation; `secondLayer` runs just before the
    /// second layer's scale rows (it switches the blending and the programs for the layers after the first).
    template <class SecondLayer>
    void VertexProgramLayers(CMapRenderChunk* renderChunk, SecondLayer&& secondLayer)
    {
        CMapRenderChunk_SVertexShaderConstants& consts = VertexConstants();
        const auto* const channels = reinterpret_cast<const float(*)[4]>(off::s_layerChannel);
        for (uint32_t k = 0; k < renderChunk->m_layersCount; ++k) {
            const CMapRenderChunkLayer& layer = renderChunk->m_layers[k];
            const uint32_t flags = FlagsOf(layer);
            const bool unlit = (flags & kUnlit) != 0;
            const bool animated = (flags & kAnimated) != 0;
            const float f = FactorOf(renderChunk, layer);

            BindLayerTexture(layer);
            if (unlit)
                gx::Rows(GxSh_Vertex, kAmbientRow, kWhite, 1);
            if (animated) {
                const C4Vector move = draw::Animation(flags);
                consts.m_texOffset[0].x = -(move.x * 0.125f);
                consts.m_texOffset[0].y = -(move.y * 0.125f);
                VertexRow(kOffsetRow, consts.m_texOffset[0]);
            }
            if (k == 1)
                secondLayer();
            if (f != 1.0f) {
                ScaledVertexRow(kScaleRow, consts.m_texScale[1], f);
                ScaledVertexRow(kOffsetRow, consts.m_texOffset[0], f);
            }
            gx::Rows(GxSh_Pixel, kChannelRow, channels[k], 1);
            gx::Draw(&renderChunk->m_batch);
            if (f != 1.0f) {
                VertexRow(kScaleRow, consts.m_texScale[1]);
                VertexRow(kOffsetRow, consts.m_texOffset[0]);
            }
            if (unlit) {
                const C4Vector ambient{consts.m_sunAmbient.x, consts.m_sunAmbient.y, consts.m_sunAmbient.z, consts.m_sunAmbientW};
                VertexRow(kAmbientRow, ambient);
            }
            if (animated) {
                consts.m_texOffset[0].x = 0.0f;
                consts.m_texOffset[0].y = 0.0f;
                VertexRow(kOffsetRow, consts.m_texOffset[0]);
            }
        }
    }

    /// After the layers: layers 4 to 7 over them, then no program and no texture left bound.
    inline void FinishVertexProgram(CMapRenderChunk* renderChunk)
    {
        draw::DrawExtraLayers(renderChunk, draw::Path::VertexProgram);
        gx::Bind(GxRs_VertexShader, nullptr);
        gx::Bind(GxRs_PixelShader, nullptr);
        ClearTextures();
    }

    // --- the fixed vertex path -----------------------------------------------------------------------------------

    /// A transform stack's current matrix marked as set (dirty, no longer the identity).
    inline void MarkTop(EGxXform xf)
    {
        CGxMatrixStack& stack = gx::Device()->m_xforms[xf];
        stack.m_dirty = 1;
        stack.m_flags[stack.m_level] &= ~static_cast<uint32_t>(F_Identity);
    }

    /// Before the first layer: the layers' and the alphas' texture transforms worked out for the view and set on
    /// stages 0 and 1, then opaque. The layers' transform is kept in `layerMatrix` for the draws.
    inline void BeginFixed(CMapRenderChunk* renderChunk, C44Matrix& layerMatrix)
    {
        constexpr C44Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        layerMatrix = kIdentity;
        C44Matrix alphaMatrix = kIdentity;
        const C3Vector& view = *reinterpret_cast<const C3Vector*>(off::CWorldScene::s_camPos);
        const C3Vector offset{view.x - renderChunk->m_vec1.x, view.y - renderChunk->m_vec1.y, view.z - renderChunk->m_vec1.z};
        reinterpret_cast<void(__cdecl*)(C44Matrix*, C44Matrix*, const C3Vector*, float)>(off::CMapRenderChunk::ComputeTexMatrices)(
            &layerMatrix, &alphaMatrix, &offset, -GeoToTex());
        gx::SetTop(GxXform_Tex0, layerMatrix);
        gx::SetTop(GxXform_Tex1, alphaMatrix);
        SetBlending(GxBlend_Opaque);
    }

    /// Each layer drawn once with its texture, its own alpha texture, light, animation and scale; the first layer of a
    /// specular chunk takes its coordinates from the reflection map (never scaled). `secondLayer` runs after the second
    /// layer's animation, before its alpha texture (it switches the blending for the layers after the first).
    template <class SecondLayer>
    void FixedLayers(CMapRenderChunk* renderChunk, const C44Matrix& layerMatrix, SecondLayer&& secondLayer)
    {
        const bool specular = IsSpecular(renderChunk);
        for (uint32_t k = 0; k < renderChunk->m_layersCount; ++k) {
            const CMapRenderChunkLayer& layer = renderChunk->m_layers[k];
            const uint32_t flags = FlagsOf(layer);
            const bool unlit = (flags & kUnlit) != 0;
            const bool animated = (flags & kAnimated) != 0;
            const bool reflected = specular && k == 0;
            const float f = FactorOf(renderChunk, layer);

            BindLayerTexture(layer);
            if (reflected) {
                gx::Set(GxRs_TexGen0, static_cast<int32_t>(GxTexGen_ReflectionMap));
                gx::Set(GxRs_TextureShader0, 0);
            }
            if (unlit)
                gx::Set(GxRs_Lighting, 0);
            if (animated) {
                const C4Vector move = draw::Animation(flags);
                const C3Vector by{move.x, move.y, move.z};
                MarkTop(GxXform_Tex0);
                reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, const C3Vector*)>(off::C44Matrix::Translate)(
                    &gx::Top(GxXform_Tex0), nullptr, &by);
            }
            if (k == 1)
                secondLayer();
            if (layer.m_layerTexture)
                gx::Bind(GxRs_Texture1, gx::GxTex(layer.m_layerTexture, 1));
            else
                gx::Set(GxRs_Texture1, nullptr);
            if (f != 1.0f && !reflected)
                gx::ScaleTexture(GxXform_Tex0, f);
            gx::Draw(&renderChunk->m_batch);
            if (reflected) {
                gx::Set(GxRs_TexGen0, static_cast<int32_t>(GxTexGen_EyeLinear));
                gx::Set(GxRs_TextureShader0, 1);
            }
            if (unlit)
                gx::Set(GxRs_Lighting, 1);
            if (animated || f != 1.0f)
                gx::SetTop(GxXform_Tex0, layerMatrix);
        }
    }
}
