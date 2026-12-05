// SPDX-License-Identifier: GPL-3.0-or-later
// What the eight native layer draws share: the render chunk's and the layers' flags, the program rows they write, the
// client's texture transforms of a chunk and of an animated layer, a layer's texture scale, the fog of the big alpha
// maps, the single pass's lighting row and unbinding, and the multi-pass loops: one draw per layer through the terrain
// vertex program (its constant rows) or through the fixed vertex path (texture transforms), the latter either with the
// terrain's pixel programs and the chunk's alpha texture or with each layer's own alpha texture. Each draw names what it
// does at its second layer and around the layers; the loops here do the rest.

#pragma once

#include "client/Types.hpp"
#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/C4Vector.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdint>
#include <cstring>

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

    // CMapRenderChunk::SVertexShaderConstants rows: m_texOffset[k] is c13 + k, m_texScale[k] is c17 + k (layer 0's scale
    // is m_texScale[1]), the ambient light c25.
    inline constexpr uint32_t kOffsetRow = 13;
    inline constexpr uint32_t kScaleRow = 18;
    inline constexpr uint32_t kAmbientRow = 25;
    // The pixel program's rows: the alpha channel a layer reads, the fog color (programs of the big alpha maps).
    inline constexpr uint32_t kChannelRow = 0;
    inline constexpr uint32_t kFogRow = 2;

    /// The layer count the multi-pass vertex program is always set up for.
    inline constexpr int32_t kProgramLayers = 2;

    inline constexpr float kWhite[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    inline constexpr float kBlack[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    inline EGxRenderState TextureStage(uint32_t stage) { return static_cast<EGxRenderState>(GxRs_Texture0 + stage); }
    inline EGxXform TextureTransform(uint32_t stage) { return static_cast<EGxXform>(GxXform_Tex0 + stage); }

    inline bool Specular(const CMapRenderChunk* renderChunk) { return (renderChunk->m_renderFlags & kSpecular) != 0; }
    inline bool Animated(const CMapRenderChunkLayer& layer) { return (layer.m_flags & kAnimated) != 0; }
    inline bool Unlit(const CMapRenderChunkLayer& layer) { return (layer.m_flags & kUnlit) != 0; }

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

    /// A transform stack's current matrix marked as set (dirty, no longer the identity).
    inline void MarkTop(EGxXform xform)
    {
        CGxMatrixStack& stack = gx::Device()->m_xforms[xform];
        stack.m_dirty = 1;
        stack.m_flags[stack.m_level] &= ~static_cast<uint32_t>(F_Identity);
    }

    /// A layer's animation (its direction and speed flags) applied in place to a transform's current matrix by the
    /// client's C44Matrix::Translate, the stack marked as set first.
    inline void Animate(EGxXform xform, int16_t flags)
    {
        const C4Vector move = draw::Animation(static_cast<uint16_t>(flags));
        const C3Vector by{move.x, move.y, move.z};
        MarkTop(xform);
        reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, const C3Vector*)>(off::C44Matrix::Translate)(&gx::Top(xform), nullptr, &by);
    }

    /// A layer's animation (its direction and speed flags) as its vertex program offset: x and y, an eighth of the
    /// move, negated.
    inline void AnimateOffset(C4Vector& offset, int16_t flags)
    {
        const C4Vector move = draw::Animation(static_cast<uint16_t>(flags));
        offset.x = -(move.x * 0.125f);
        offset.y = -(move.y * 0.125f);
    }

    /// The texture scale factor of a layer (1 when texture scale is off or the texture has none; a negative id reads
    /// as none).
    inline float LayerFactor(const CMapRenderChunk* renderChunk, const CMapRenderChunkLayer& layer)
    {
        return draw::LayerScale(renderChunk, static_cast<uint32_t>(layer.m_textureId));
    }

    /// A blending mode and the alpha reference that goes with it.
    inline void SetBlending(EGxBlend mode)
    {
        gx::Set(GxRs_BlendingMode, static_cast<int32_t>(mode));
        gx::UpdateAlphaRef();
    }

    /// A layer's own texture on a stage, wrapped.
    inline void BindLayerTexture(EGxRenderState stage, const CMapRenderChunkLayer& layer)
    {
        CGxTex* const texture = gx::GxTex(layer.m_texture, 0);
        gx::Bind(stage, texture);
        gx::Wrap(texture);
    }

    /// The pixel program row of layer k's alpha channel, as the client holds it (CMapRenderChunk's s_layerChannel).
    inline const float* LayerChannel(uint32_t k) { return &reinterpret_cast<const C4Vector*>(off::s_layerChannel)[k].x; }

    /// The pixel program for the first layer (1) or the later ones (0), as the client holds it now.
    inline void BindPixelProgram(uint32_t which)
    {
        gx::Bind(GxRs_PixelShader, reinterpret_cast<CGxShader* const*>(off::CMapRenderChunk::s_pixelShader)[which]);
    }

    /// The single pass's lighting row (pixel row 1): component k is 0 for an unlit layer k below `count`, else 1.
    inline void LightingRow(const CMapRenderChunk* renderChunk, uint32_t count)
    {
        float row[4];
        for (uint32_t k = 0; k < 4; ++k)
            row[k] = (k < count && Unlit(renderChunk->m_layers[k])) ? 0.0f : 1.0f;
        gx::Rows(GxSh_Pixel, 1, row, 1);
    }

    /// Texture stages `last` down to 0 bound to nothing through the device.
    inline void UnbindStages(uint32_t last)
    {
        for (uint32_t stage = last + 1; stage-- > 0;)
            gx::Bind(TextureStage(stage), nullptr);
    }

    /// Stages 0 and 1 left without texture.
    inline void ClearTextures()
    {
        gx::Set(GxRs_Texture0, nullptr);
        gx::Set(GxRs_Texture1, nullptr);
    }

    /// After the multi-pass layers: layers 4 to 7 over them on `path`, then no program and no texture left bound.
    inline void FinishLayers(CMapRenderChunk* renderChunk, draw::Path path)
    {
        draw::DrawExtraLayers(renderChunk, path);
        gx::Bind(GxRs_VertexShader, nullptr);
        gx::Bind(GxRs_PixelShader, nullptr);
        ClearTextures();
    }

    // --- the fog of the big alpha maps ---------------------------------------------------------------------------

    /// The fog goes through the GxRs_FogColor state when the device's caps flag it (CGxCaps::unk_0134), else through
    /// the pixel program's fog row.
    inline bool FogByState() { return gx::Caps().unk_0134 != 0; }

    /// The terrain's fog color (CMapRenderChunk::s_fogColor) as the render state holds it (its four bytes as one 32-bit
    /// value).
    inline void* FogColorValue()
    {
        uint32_t bits = 0;
        std::memcpy(&bits, reinterpret_cast<const void*>(off::CMapRenderChunk::s_fogColor), sizeof bits);
        return reinterpret_cast<void*>(static_cast<uintptr_t>(bits));
    }

    /// The fog of the layers after the first: black and transparent.
    inline void BlackFog()
    {
        if (FogByState())
            gx::Set(GxRs_FogColor, 0);
        else
            gx::Rows(GxSh_Pixel, kFogRow, kBlack, 1);
    }

    /// The terrain's fog color put back: as the state, or as the fog row (its bytes over 255, by the client's C4Vector
    /// constructor from a CImVector).
    inline void RestoreFog()
    {
        if (FogByState()) {
            gx::Set(GxRs_FogColor, FogColorValue());
            return;
        }
        C4Vector color{};
        reinterpret_cast<void(__fastcall*)(C4Vector*, void*, const CImVector*)>(off::C4Vector::ctor)(
            &color, nullptr, reinterpret_cast<const CImVector*>(off::CMapRenderChunk::s_fogColor));
        const float row[4] = {color.x, color.y, color.z, color.w};
        gx::Rows(GxSh_Pixel, kFogRow, row, 1);
    }

    // --- the vertex program path ---------------------------------------------------------------------------------

    inline CMapRenderChunk_SVertexShaderConstants& VertexConstants()
    {
        return *reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(off::CMapRenderChunk::s_vertexShaderConsts);
    }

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

    /// The vertex program set up by the client's CMapRenderChunk::SetVertexShader for `layers` layers, with or without
    /// the specular light.
    inline void SetVertexProgram(CMapRenderChunk* renderChunk, int32_t layers, bool specular)
    {
        reinterpret_cast<void(__cdecl*)(CMapRenderChunk*, int32_t, int32_t)>(off::CMapRenderChunk::SetVertexShader)(
            renderChunk, layers, specular ? 1 : 0);
    }

    /// Before the first layer: opaque, the chunk's alpha texture on stage 1, the vertex and first pixel programs.
    inline void BeginVertexProgram(CMapRenderChunk* renderChunk)
    {
        SetBlending(GxBlend_Opaque);
        gx::Bind(GxRs_Texture1, gx::GxTex(renderChunk->m_terrainBlendTexture, 1));
        SetVertexProgram(renderChunk, kProgramLayers, Specular(renderChunk));
        BindPixelProgram(1);
    }

    /// Each layer drawn once with its texture, channel, light and animation; `secondLayer` runs just before the
    /// second layer's scale rows (it switches the blending and the programs for the layers after the first).
    template <class SecondLayer>
    void VertexProgramLayers(CMapRenderChunk* renderChunk, SecondLayer&& secondLayer)
    {
        CMapRenderChunk_SVertexShaderConstants& consts = VertexConstants();
        for (uint32_t k = 0; k < renderChunk->m_layersCount; ++k) {
            const CMapRenderChunkLayer& layer = renderChunk->m_layers[k];
            const bool unlit = Unlit(layer);
            const bool animated = Animated(layer);
            const float f = LayerFactor(renderChunk, layer);

            BindLayerTexture(GxRs_Texture0, layer);
            if (unlit)
                gx::Rows(GxSh_Vertex, kAmbientRow, kWhite, 1);
            if (animated) {
                AnimateOffset(consts.m_texOffset[0], layer.m_flags);
                VertexRow(kOffsetRow, consts.m_texOffset[0]);
            }
            if (k == 1)
                secondLayer();
            if (f != 1.0f) {
                ScaledVertexRow(kScaleRow, consts.m_texScale[1], f);
                ScaledVertexRow(kOffsetRow, consts.m_texOffset[0], f);
            }
            gx::Rows(GxSh_Pixel, kChannelRow, LayerChannel(k), 1);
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

    // --- the fixed vertex path -----------------------------------------------------------------------------------

    /// Where the multi-pass fixed path's layers read their alpha: the chunk's alpha texture on stage 1 (bound before the
    /// layers), each layer its channel through pixel program row 0 and the later layers through pixel program 0; or
    /// each layer's own alpha texture on stage 1, without programs.
    enum class FixedAlpha : uint8_t
    {
        PixelProgram,
        LayerTexture,
    };

    /// Before the first layer: the layers' and the alphas' texture transforms worked out for the view and set on
    /// stages 0 and 1, then opaque. The layers' transform is kept in `layerMatrix` for the draws.
    inline void BeginFixed(CMapRenderChunk* renderChunk, C44Matrix& layerMatrix)
    {
        C44Matrix alphaMatrix;
        TextureMatrices(renderChunk, layerMatrix, alphaMatrix);
        gx::SetTop(GxXform_Tex0, layerMatrix);
        gx::SetTop(GxXform_Tex1, alphaMatrix);
        SetBlending(GxBlend_Opaque);
    }

    /// Each layer drawn once with its texture, its alpha (as `alpha` says), light, animation and scale; the first layer
    /// of a specular chunk takes its coordinates from the reflection map (never scaled). `secondLayer` runs after the
    /// second layer's animation, before its alpha (it switches the blending for the layers after the first).
    template <class SecondLayer>
    void FixedLayers(CMapRenderChunk* renderChunk, const C44Matrix& layerMatrix, FixedAlpha alpha, SecondLayer&& secondLayer)
    {
        const bool specular = Specular(renderChunk);
        for (uint32_t k = 0; k < renderChunk->m_layersCount; ++k) {
            const CMapRenderChunkLayer& layer = renderChunk->m_layers[k];
            const bool unlit = Unlit(layer);
            const bool animated = Animated(layer);
            const bool reflected = specular && k == 0;
            const float f = LayerFactor(renderChunk, layer);

            BindLayerTexture(GxRs_Texture0, layer);
            if (reflected) {
                gx::Set(GxRs_TexGen0, static_cast<int32_t>(GxTexGen_ReflectionMap));
                gx::Set(GxRs_TextureShader0, 0);
            }
            if (unlit)
                gx::Set(GxRs_Lighting, 0);
            if (animated)
                Animate(GxXform_Tex0, layer.m_flags);
            if (k == 1) {
                secondLayer();
                if (alpha == FixedAlpha::PixelProgram)
                    BindPixelProgram(0);
            }
            if (alpha == FixedAlpha::LayerTexture) {
                if (layer.m_layerTexture)
                    gx::Bind(GxRs_Texture1, gx::GxTex(layer.m_layerTexture, 1));
                else
                    gx::Set(GxRs_Texture1, nullptr);
            }
            if (f != 1.0f && !reflected)
                gx::ScaleTexture(GxXform_Tex0, f);
            if (alpha == FixedAlpha::PixelProgram)
                gx::Rows(GxSh_Pixel, kChannelRow, LayerChannel(k), 1);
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

    /// A render chunk drawn one pass per layer with the terrain's pixel programs and the fixed vertex path: the chunk's
    /// alpha texture on stage 1 and pixel program 1 for the first, opaque pass, the later ones blended as `secondPass`
    /// sets up when the second pass starts, with pixel program 0. After the passes `afterPasses` (when given), layers 4
    /// to 7, then the programs and stages cleared.
    inline void MultiPassPixelShader(CMapRenderChunk* renderChunk, void (*secondPass)(), void (*afterPasses)())
    {
        C44Matrix layerMatrix;
        BeginFixed(renderChunk, layerMatrix);
        gx::Bind(GxRs_Texture1, gx::GxTex(renderChunk->m_terrainBlendTexture, 1));
        BindPixelProgram(1);
        FixedLayers(renderChunk, layerMatrix, FixedAlpha::PixelProgram, secondPass);
        if (afterPasses)
            afterPasses();
        FinishLayers(renderChunk, draw::Path::FixedVertex);
    }
}
