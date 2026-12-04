// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderSinglePassVertexPixelShader with each layer at its texture's scale, the layers past four laid over the
// four, the height blend's own program on maps flagged for it, and the blend meshes its chunks list.

// baseline: gen/CMapRenderChunk_RenderSinglePassVertexPixelShader.gen.cpp 0x13473837104a211d

#include "gen/Types.gen.hpp"
#include "draw/BlendMeshes.hpp"
#include "draw/Gx.hpp"
#include "draw/Heights.hpp"
#include "draw/LayerPass.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CGxDevice_IRsDirty = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState)>(::wxl::offsets::CGxDevice::IRsDirty);
            inline auto& g_theGxDevicePtr = *reinterpret_cast<CGxDevice **>(::wxl::offsets::g_theGxDevicePtr);
            inline uint32_t* const CGxDevice_s_alphaRef = reinterpret_cast<uint32_t*>(::wxl::offsets::CGxDevice::s_alphaRef);
            inline const auto TextureGetGxTex = reinterpret_cast<CGxTex *(__cdecl*)(CTexture *, int32_t, CStatus *)>(::wxl::offsets::TextureGetGxTex);
            inline const auto CGxDevice_RsSet = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState, void *)>(::wxl::offsets::CGxDevice::RsSet);
            inline const auto GxTexSetWrap = reinterpret_cast<void(__cdecl*)(CGxTex *, EGxTexWrapMode, EGxTexWrapMode)>(::wxl::offsets::GxTexSetWrap);
            inline const auto CMapRenderChunk_SetVertexShader = reinterpret_cast<void(__cdecl*)(CMapRenderChunk *, int32_t, int32_t)>(::wxl::offsets::CMapRenderChunk::SetVertexShader);
            inline auto& CMapRenderChunk_s_vertexShaderConsts = *reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(::wxl::offsets::CMapRenderChunk::s_vertexShaderConsts);
            inline C4Vector* const World_texVect = reinterpret_cast<C4Vector*>(::wxl::offsets::World::texVect);
            inline auto& CMapChunk_s_geoToTex = *reinterpret_cast<float*>(::wxl::offsets::CMapChunk::s_geoToTex);
            inline float* const s_texAnimRate = reinterpret_cast<float*>(::wxl::offsets::s_texAnimRate);
        }
    }

    // TSBaseArray<CGxAppRenderState>::operator[], inlined in Wow.exe: a function of its own here.
    static CGxAppRenderState & __cdecl TSBaseArray_CGxAppRenderState_operator(TSBaseArray_CGxAppRenderState* self, uint32_t index)
    {
        using T [[maybe_unused]] = CGxAppRenderState;
        return self->m_data[index];
    }

    // GxRsSet, inlined in Wow.exe: a function of its own here.
    static void __cdecl GxRsSet(EGxRenderState which, int32_t value)
    {
        if (!stock::g_theGxDevicePtr->m_context) {
            return;
        }

        CGxAppRenderState& state = TSBaseArray_CGxAppRenderState_operator(&(stock::g_theGxDevicePtr->m_appRenderStates), which);

        if (state.m_value.m_data.p != reinterpret_cast<void*>(static_cast<intptr_t>(value))) {
            stock::CGxDevice_IRsDirty(stock::g_theGxDevicePtr, nullptr, which);
            state.m_value.m_data.p = reinterpret_cast<void*>(static_cast<intptr_t>(value));
        }
    }

    // GxUpdateAlphaRef, inlined in Wow.exe: a function of its own here.
    static void __cdecl GxUpdateAlphaRef(EGxRenderState which)
    {
        if (which != GxRs_AlphaRef || !stock::g_theGxDevicePtr->m_context) {
            return;
        }

        int32_t value = stock::CGxDevice_s_alphaRef[TSBaseArray_CGxAppRenderState_operator(&(stock::g_theGxDevicePtr->m_appRenderStates), GxRs_BlendingMode).m_value.m_data.i[0]];
        CGxAppRenderState& state = TSBaseArray_CGxAppRenderState_operator(&(stock::g_theGxDevicePtr->m_appRenderStates), GxRs_AlphaRef);

        if (state.m_value.m_data.i[0] != value) {
            stock::CGxDevice_IRsDirty(stock::g_theGxDevicePtr, nullptr, GxRs_AlphaRef);
            state.m_value.m_data.i[0] = value;
        }
    }

    // GxShaderConstantsSet, inlined in Wow.exe: a function of its own here.
    static void __cdecl GxShaderConstantsSet(EGxShTarget target, uint32_t index, const float * constants, uint32_t count)
    {
        if (constants) {
            [&](void* wxl_o) { return reinterpret_cast<void(__fastcall*)(void*, void*, EGxShTarget, uint32_t, const float *, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[70])(wxl_o, nullptr, target, index, constants, count); }(stock::g_theGxDevicePtr);
        }
    }

    // CMapRenderChunk::RenderSinglePassVertexPixelShader, Wow.exe 0x007D2D70 (thiscall).
    void __fastcall CMapRenderChunk_RenderSinglePassVertexPixelShader(CMapRenderChunk* self, void* /* edx */)
    {
        CMapRenderChunk_SVertexShaderConstants& consts = stock::CMapRenderChunk_s_vertexShaderConsts;

        GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
        GxUpdateAlphaRef(GxRs_AlphaRef);

        if (self->m_renderFlags & 0x1) {
            float lighting[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

            for (uint32_t i = 0; i < self->m_layersCount; i++) {
                if (self->m_layers[i].m_flags & 0x80) {
                    lighting[i] = 0.0f;
                }
            }

            GxShaderConstantsSet(GxSh_Pixel, 1, lighting, 1);
        }

        int32_t specular = (self->m_renderFlags & 0x4) != 0;
        int32_t i = 0;

        for (; i < self->m_layersCount; i++) {
            CMapRenderChunkLayer* layer = &self->m_layers[i];
            CGxTex* gxTex = stock::TextureGetGxTex(layer->m_texture, 0, nullptr);
            stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, static_cast<EGxRenderState>(GxRs_Texture0 + i), gxTex);
            stock::GxTexSetWrap(gxTex, GxTex_Wrap, GxTex_Wrap);

            if (layer->m_flags & 0x40) {
                C4Vector dir = stock::World_texVect[layer->m_flags & 7];
                float moveScale = 1.0f / stock::CMapChunk_s_geoToTex / stock::s_texAnimRate[(layer->m_flags >> 3) & 7];
                consts.m_texOffset[i].x = -(dir.x * moveScale * 0.125f);
                consts.m_texOffset[i].y = -(dir.y * moveScale * 0.125f);
            }
        }

        CGxTex* blendTex = self->m_terrainBlendTexture ? stock::TextureGetGxTex(self->m_terrainBlendTexture, 1, nullptr) : nullptr;
        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, static_cast<EGxRenderState>(GxRs_Texture0 + i), blendTex);

        stock::CMapRenderChunk_SetVertexShader(self, self->m_layersCount + 1, specular);
        // Each layer at its texture's scale (MTXP): its scale and offset rows (c18 + k, c13 + k) divided by 2^scale.
        bool scaled = false;

        for (uint32_t k = 0; k < self->m_layersCount; k++) {
            const float scale = draw::LayerScale(self, static_cast<uint32_t>(self->m_layers[k].m_textureId));

            if (scale != 1.0f) {
                consts.m_texScale[k + 1].x *= scale;
                consts.m_texScale[k + 1].y *= scale;
                consts.m_texOffset[k].x *= scale;
                consts.m_texOffset[k].y *= scale;
                scaled = true;
            }
        }

        if (scaled) {
            GxShaderConstantsSet(GxSh_Vertex, 13, &consts.m_texOffset[0].x, 4);
            GxShaderConstantsSet(GxSh_Vertex, 18, &consts.m_texScale[1].x, 4);
        }

        // On a map that blends by height, our program draws the chunk (all its layers); else the client's.
        const bool height = draw::DrawHeightBlend(self);

        if (!height) {
            [&](void* wxl_o) { return reinterpret_cast<void(__fastcall*)(void*, void*, CGxBatch *, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[42])(wxl_o, nullptr, &self->m_batch, 1); }(stock::g_theGxDevicePtr);
        }

        for (uint32_t j = 0; j < self->m_layersCount; j++) {
            if (self->m_layers[j].m_flags & 0x40) {
                consts.m_texOffset[j].x = 0.0f;
                consts.m_texOffset[j].y = 0.0f;
                GxShaderConstantsSet(GxSh_Vertex, 13 + j, &consts.m_texOffset[j].x, 1);
            }
        }

        // The layers past the client's four, laid over its own.
        if (!height) {
            draw::DrawExtraLayers(self, draw::Path::VertexProgram);
        }

        // The blend meshes its map chunks list, over the finished terrain.
        draw::DrawBlendMeshes(self);

        for (; i >= 0; i--) {
            stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, static_cast<EGxRenderState>(GxRs_Texture0 + i), static_cast<CGxTex*>(nullptr));
        }
    }
}
