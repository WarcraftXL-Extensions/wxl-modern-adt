// SPDX-License-Identifier: GPL-3.0-or-later
// The extra layers' draws: each over what is drawn with the client's per-layer program, alpha blended.

#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include "bind/ChunkLayers.hpp"

#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CGxShader.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::draw
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        constexpr float kChannel[3][4] = {{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}};
        constexpr float kWhite[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        constexpr float kZero[4] = {};
        // The vertex program's rows (CMapRenderChunk::SVertexShaderConstants): c13 layer 0's offset, c14 layer 1's,
        // c18 layer 0's scale, c19 layer 1's (the per-layer program's alpha coordinates), c25 the ambient light.
        constexpr uint32_t kOffsetRow = 13, kScaleRow = 18, kAmbientRow = 25;

        CGxShader* PassProgram()
        {
            CGxShader* program = reinterpret_cast<CGxShader**>(off::CMap::pixelShader_Terrain0)[0];
            if (!program)
                return nullptr;
            const auto valid = reinterpret_cast<int32_t(__fastcall*)(CGxShader*, void*)>(off::CGxShader::Valid);
            return valid(program, nullptr) ? program : nullptr;
        }

        CTexture* LayerTexture(const CMapChunk* chunk, uint32_t textureId)
        {
            const auto* area = static_cast<const CMapArea*>(bind::AreaOf(chunk));
            return area && textureId < area->m_textures.m_count ? area->m_textures.m_data[textureId].m_texture : nullptr;
        }

    }

    C4Vector Animation(uint32_t flags)
    {
        C4Vector* const directions = reinterpret_cast<C4Vector*>(off::World::texVect);
        float* const rates = reinterpret_cast<float*>(off::s_texAnimRate);
        const float geoToTex = *reinterpret_cast<float*>(off::CMapChunk::s_geoToTex);
        C4Vector move = directions[flags & 7];
        const float scale = 1.0f / geoToTex / rates[(flags >> 3) & 7];
        move.x *= scale, move.y *= scale, move.z *= scale, move.w *= scale;
        return move;
    }

    void DrawExtraLayers(CMapRenderChunk* renderChunk, Path path)
    {
        if (!g_draw.layerPass)
            return;
        const bind::ExtraLayers* slot = bind::FindExtraLayers(renderChunk);
        const SMLayer* layers[kExtra];
        // The height blend's alphas are not this pass's (its own draws carry those layers).
        const uint32_t count = slot && slot->passTexture[0] && !slot->rawAlphas ? PassLayers(renderChunk, nullptr, layers) : 0;
        if (!count)
            return;
        CGxTex* alpha[2] = {gx::GxTex(static_cast<CTexture*>(slot->passTexture[0]), 1),
                            slot->passTexture[1] ? gx::GxTex(static_cast<CTexture*>(slot->passTexture[1]), 1) : nullptr};
        CGxShader* program = PassProgram();
        if (!alpha[0] || !program)
            return;

        // Everything the passes change, put back after them.
        void* const pixelShader = gx::State(GxRs_PixelShader);
        void* const blending = gx::State(GxRs_BlendingMode);
        void* const texture0 = gx::State(GxRs_Texture0);
        void* const texture1 = gx::State(GxRs_Texture1);
        void* const lighting = gx::State(GxRs_Lighting);
        void* const texGen0 = gx::State(GxRs_TexGen0);
        void* const textureShader0 = gx::State(GxRs_TextureShader0);
        const C44Matrix tex0 = gx::Top(GxXform_Tex0), tex1 = gx::Top(GxXform_Tex1);
        auto& consts = *reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(off::CMapRenderChunk::s_vertexShaderConsts);
        const float geoToTex = *reinterpret_cast<float*>(off::CMapChunk::s_geoToTex);

        gx::Set(GxRs_BlendingMode, GxBlend_Alpha);
        gx::UpdateAlphaRef();
        gx::Bind(GxRs_PixelShader, program);
        C44Matrix layerMatrix, alphaMatrix;
        if (path == Path::VertexProgram) {
            // The bound vertex program's second texture coordinates become the alpha texture's (c19, c14).
            const float alphaRow[4] = {-geoToTex * 0.125f, -geoToTex * 0.125f, 0.0f, 0.0f};
            gx::Rows(GxSh_Vertex, kScaleRow + 1, alphaRow, 1);
            gx::Rows(GxSh_Vertex, kOffsetRow + 1, kZero, 1);
        } else {
            const C3Vector& view = *reinterpret_cast<C3Vector*>(off::CWorldScene::s_camPos);
            const C3Vector offset{view.x - renderChunk->m_vec1.x, view.y - renderChunk->m_vec1.y, view.z - renderChunk->m_vec1.z};
            reinterpret_cast<void(__cdecl*)(C44Matrix&, C44Matrix&, const C3Vector&, float)>(off::CMapRenderChunk::ComputeTexMatrices)(
                layerMatrix, alphaMatrix, offset, -geoToTex);
            gx::Set(GxRs_TexGen0, GxTexGen_EyeLinear);
            gx::Set(GxRs_TextureShader0, 1);
            gx::SetTop(GxXform_Tex1, alphaMatrix);
        }

        uint32_t drawn = 0;
        for (uint32_t k = 0; k < count; ++k) {
            const SMLayer* layer = layers[k];
            CGxTex* texture = gx::GxTex(LayerTexture(renderChunk->m_mapChunks[0], layer->m_textureId), 0);
            if (!texture || !alpha[k / 3])
                continue;   // not loaded yet: drawn once it is
            gx::Bind(GxRs_Texture0, texture);
            gx::Wrap(texture);
            gx::Bind(GxRs_Texture1, alpha[k / 3]);
            gx::Rows(GxSh_Pixel, 0, kChannel[k % 3], 1);
            const float f = LayerScale(renderChunk, layer->m_textureId);
            const bool unlit = (layer->m_flags & 0x80) != 0;
            if (path == Path::VertexProgram) {
                const float scaleRow[4] = {-geoToTex * f, -geoToTex * f, 0.0f, 0.0f};
                float offsetRow[4] = {};
                if (layer->m_flags & 0x40) {
                    const C4Vector move = Animation(layer->m_flags);
                    offsetRow[0] = -(move.x * 0.125f) * f;
                    offsetRow[1] = -(move.y * 0.125f) * f;
                }
                gx::Rows(GxSh_Vertex, kScaleRow, scaleRow, 1);
                gx::Rows(GxSh_Vertex, kOffsetRow, offsetRow, 1);
                if (unlit)
                    gx::Rows(GxSh_Vertex, kAmbientRow, kWhite, 1);
            } else {
                gx::SetTop(GxXform_Tex0, layerMatrix);
                if (layer->m_flags & 0x40) {
                    const C4Vector move = Animation(layer->m_flags);
                    C44Matrix m = gx::Top(GxXform_Tex0);
                    const C3Vector by{move.x, move.y, move.z};
                    reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, const C3Vector&)>(off::C44Matrix::Translate)(&m, nullptr, by);
                    gx::SetTop(GxXform_Tex0, m);
                }
                if (f != 1.0f)
                    gx::ScaleTexture(GxXform_Tex0, f);
                if (unlit)
                    gx::Set(GxRs_Lighting, 0);
            }
            gx::Draw(&renderChunk->m_batch);
            ++drawn;
            if (unlit && path == Path::VertexProgram)
                gx::Rows(GxSh_Vertex, kAmbientRow, &consts.m_sunAmbient.x, 1);
            else if (unlit)
                gx::Set(GxRs_Lighting, lighting);
        }

        if (path == Path::VertexProgram) {
            gx::Rows(GxSh_Vertex, kOffsetRow, &consts.m_texOffset[0].x, 2);
            gx::Rows(GxSh_Vertex, kScaleRow, &consts.m_texScale[1].x, 2);
        } else {
            gx::SetTop(GxXform_Tex0, tex0);
            gx::SetTop(GxXform_Tex1, tex1);
            gx::Set(GxRs_TexGen0, texGen0);
            gx::Set(GxRs_TextureShader0, textureShader0);
        }
        gx::Bind(GxRs_PixelShader, pixelShader);
        gx::Set(GxRs_BlendingMode, blending);
        gx::UpdateAlphaRef();
        gx::Bind(GxRs_Texture0, texture0);
        gx::Bind(GxRs_Texture1, texture1);
        PassDrawn(drawn);
    }
}
