// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderMultiPassVertexPixelShaderBigAlpha with each layer at its texture's scale and the layers past four laid over the four.

// baseline: gen/CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha.gen.cpp 0x939431d8674dbc3d

#include "gen/Types.gen.hpp"
#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C4Vector.hpp"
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
            inline const auto CGxDevice_RsSet = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState, void *)>(::wxl::offsets::CGxDevice::RsSet);
            inline const auto TextureGetGxTex = reinterpret_cast<CGxTex *(__cdecl*)(CTexture *, int32_t, CStatus *)>(::wxl::offsets::TextureGetGxTex);
            inline const auto CMapRenderChunk_SetVertexShader = reinterpret_cast<void(__cdecl*)(CMapRenderChunk *, int32_t, int32_t)>(::wxl::offsets::CMapRenderChunk::SetVertexShader);
            inline const auto GxTexSetWrap = reinterpret_cast<void(__cdecl*)(CGxTex *, EGxTexWrapMode, EGxTexWrapMode)>(::wxl::offsets::GxTexSetWrap);
            inline const auto CGxDevice_Caps = reinterpret_cast<CGxCaps &(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder);
            inline const auto C4Vector_ctor = reinterpret_cast<void(__fastcall*)(C4Vector*, void*, const CImVector &)>(::wxl::offsets::C4Vector::ctor);
            inline auto& CMapRenderChunk_s_vertexShaderConsts = *reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(::wxl::offsets::CMapRenderChunk::s_vertexShaderConsts);
            inline CGxShader ** const CMapRenderChunk_s_pixelShader = reinterpret_cast<CGxShader **>(::wxl::offsets::CMapRenderChunk::s_pixelShader);
            inline C4Vector* const World_texVect = reinterpret_cast<C4Vector*>(::wxl::offsets::World::texVect);
            inline auto& CMapChunk_s_geoToTex = *reinterpret_cast<float*>(::wxl::offsets::CMapChunk::s_geoToTex);
            inline float* const s_texAnimRate = reinterpret_cast<float*>(::wxl::offsets::s_texAnimRate);
            inline float (* const s_layerChannel)[4] = reinterpret_cast<float(*)[4]>(::wxl::offsets::s_layerChannel);
            inline auto& CMapRenderChunk_s_fogColor = *reinterpret_cast<CImVector*>(::wxl::offsets::CMapRenderChunk::s_fogColor);
        }
    }

    // CImVector::CImVector, inlined in Wow.exe: a function of its own here.
    static void __cdecl CImVector_ctor(CImVector* self)
    {
        self->b = 0;
        self->g = 0;
        self->r = 0;
        self->a = 0;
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

    // CMapRenderChunk::RenderMultiPassVertexPixelShaderBigAlpha, Wow.exe 0x007D20A0 (cdecl).
    void __cdecl CMapRenderChunk_RenderMultiPassVertexPixelShaderBigAlpha(CMapRenderChunk * renderChunk)
    {
        CMapRenderChunk_SVertexShaderConstants& consts = stock::CMapRenderChunk_s_vertexShaderConsts;
        C4Vector white;
        white.x = 1.0f;
        white.y = 1.0f;
        white.z = 1.0f;
        white.w = 1.0f;

        GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
        GxUpdateAlphaRef(GxRs_AlphaRef);

        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_Texture1, stock::TextureGetGxTex(renderChunk->m_terrainBlendTexture, 1, nullptr));

        CGxShader* pixelShader = stock::CMapRenderChunk_s_pixelShader[1];
        int32_t specular = (renderChunk->m_renderFlags & 0x4) != 0;
        stock::CMapRenderChunk_SetVertexShader(renderChunk, 2, specular);
        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_PixelShader, pixelShader);

        for (int32_t i = 0; i < renderChunk->m_layersCount; i++) {
            CMapRenderChunkLayer* layer = &renderChunk->m_layers[i];
            // The layer texture's scale (MTXP): its coordinates divided by 2^scale.
            const float scale = draw::LayerScale(renderChunk, static_cast<uint32_t>(layer->m_textureId));
            CGxTex* gxTex = stock::TextureGetGxTex(layer->m_texture, 0, nullptr);
            stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_Texture0, gxTex);
            stock::GxTexSetWrap(gxTex, GxTex_Wrap, GxTex_Wrap);

            if (layer->m_flags & 0x80) {
                GxShaderConstantsSet(GxSh_Vertex, 25, &white.x, 1);
            }

            if (layer->m_flags & 0x40) {
                C4Vector dir = stock::World_texVect[layer->m_flags & 7];
                float moveScale = 1.0f / stock::CMapChunk_s_geoToTex / stock::s_texAnimRate[(layer->m_flags >> 3) & 7];
                consts.m_texOffset[0].x = -(dir.x * moveScale * 0.125f);
                consts.m_texOffset[0].y = -(dir.y * moveScale * 0.125f);
                GxShaderConstantsSet(GxSh_Vertex, 13, &consts.m_texOffset[0].x, 1);
            }

            if (i == 1) {
                GxRsSet(GxRs_BlendingMode, GxBlend_NoAlphaAdd);
                GxUpdateAlphaRef(GxRs_AlphaRef);

                if (stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).unk_0134) {
                    CImVector black = [&] { CImVector wxl_t; CImVector_ctor(&wxl_t); return wxl_t; }();
                    black.b = 0;
                    black.g = 0;
                    black.r = 0;
                    black.a = 0;
                    GxRsSet(GxRs_FogColor, *reinterpret_cast<int32_t*>(&black));
                } else {
                    C4Vector black;
                    black.x = 0.0f;
                    black.y = 0.0f;
                    black.z = 0.0f;
                    black.w = 0.0f;
                    GxShaderConstantsSet(GxSh_Pixel, 2, &black.x, 1);
                }

                stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_PixelShader, stock::CMapRenderChunk_s_pixelShader[0]);

                if (specular) {
                    stock::CMapRenderChunk_SetVertexShader(renderChunk, 2, 0);
                }
            }

            const C4Vector scaleRow = {consts.m_texScale[1].x * scale, consts.m_texScale[1].y * scale, consts.m_texScale[1].z, consts.m_texScale[1].w};
            const C4Vector offsetRow = {consts.m_texOffset[0].x * scale, consts.m_texOffset[0].y * scale, consts.m_texOffset[0].z, consts.m_texOffset[0].w};

            if (scale != 1.0f) {
                GxShaderConstantsSet(GxSh_Vertex, 18, &scaleRow.x, 1);
                GxShaderConstantsSet(GxSh_Vertex, 13, &offsetRow.x, 1);
            }

            GxShaderConstantsSet(GxSh_Pixel, 0, stock::s_layerChannel[i], 1);
            [&](void* wxl_o) { return reinterpret_cast<void(__fastcall*)(void*, void*, CGxBatch *, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[42])(wxl_o, nullptr, &renderChunk->m_batch, 1); }(stock::g_theGxDevicePtr);

            if (scale != 1.0f) {
                GxShaderConstantsSet(GxSh_Vertex, 18, &consts.m_texScale[1].x, 1);
                GxShaderConstantsSet(GxSh_Vertex, 13, &consts.m_texOffset[0].x, 1);
            }

            if (layer->m_flags & 0x80) {
                GxShaderConstantsSet(GxSh_Vertex, 25, &consts.m_sunAmbient.x, 1);
            }

            if (layer->m_flags & 0x40) {
                consts.m_texOffset[0].x = 0.0f;
                consts.m_texOffset[0].y = 0.0f;
                GxShaderConstantsSet(GxSh_Vertex, 13, &consts.m_texOffset[0].x, 1);
            }
        }

        if (stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).unk_0134) {
            GxRsSet(GxRs_FogColor, *reinterpret_cast<int32_t*>(&stock::CMapRenderChunk_s_fogColor));
        } else {
            C4Vector fogColor = [&] { C4Vector wxl_t; stock::C4Vector_ctor(&wxl_t, nullptr, stock::CMapRenderChunk_s_fogColor); return wxl_t; }();
            GxShaderConstantsSet(GxSh_Pixel, 2, &fogColor.x, 1);
        }

        // The layers past the client's four, laid over its own.
        draw::DrawExtraLayers(renderChunk, draw::Path::VertexProgram);

        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_VertexShader, static_cast<CGxShader*>(nullptr));
        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_PixelShader, static_cast<CGxShader*>(nullptr));
        GxRsSet(GxRs_Texture0, 0);
        GxRsSet(GxRs_Texture1, 0);
    }
}
