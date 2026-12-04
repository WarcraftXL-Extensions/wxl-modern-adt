// SPDX-License-Identifier: GPL-3.0-or-later
// CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha with each layer at its texture's scale and the layers past four laid over the four.

// baseline: gen/CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha.gen.cpp 0x4674de445ea35861

#include "gen/Types.gen.hpp"
#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C3Vector.hpp"
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/C4Vector.hpp"
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"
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
            inline const auto C44Matrix_op_set = reinterpret_cast<C44Matrix &(__fastcall*)(C44Matrix*, void*, const C44Matrix &)>(::wxl::offsets::C44Matrix::operator_assign);
            inline auto& g_theGxDevicePtr = *reinterpret_cast<CGxDevice **>(::wxl::offsets::g_theGxDevicePtr);
            inline const auto CGxDevice_IRsDirty = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState)>(::wxl::offsets::CGxDevice::IRsDirty);
            inline uint32_t* const CGxDevice_s_alphaRef = reinterpret_cast<uint32_t*>(::wxl::offsets::CGxDevice::s_alphaRef);
            inline const auto C44Matrix_Translate = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, const C3Vector &)>(::wxl::offsets::C44Matrix::Translate);
            inline const auto CMapRenderChunk_ComputeTexMatrices = reinterpret_cast<void(__cdecl*)(C44Matrix &, C44Matrix &, const C3Vector &, float)>(::wxl::offsets::CMapRenderChunk::ComputeTexMatrices);
            inline const auto CGxDevice_RsSet = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState, void *)>(::wxl::offsets::CGxDevice::RsSet);
            inline const auto TextureGetGxTex = reinterpret_cast<CGxTex *(__cdecl*)(CTexture *, int32_t, CStatus *)>(::wxl::offsets::TextureGetGxTex);
            inline const auto GxTexSetWrap = reinterpret_cast<void(__cdecl*)(CGxTex *, EGxTexWrapMode, EGxTexWrapMode)>(::wxl::offsets::GxTexSetWrap);
            inline const auto C3Vector_ctor = reinterpret_cast<void(__fastcall*)(C3Vector*, void*, const C4Vector &)>(::wxl::offsets::C3Vector::ctor);
            inline const auto CGxDevice_Caps = reinterpret_cast<CGxCaps &(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder);
            inline const auto C4Vector_ctor = reinterpret_cast<void(__fastcall*)(C4Vector*, void*, const CImVector &)>(::wxl::offsets::C4Vector::ctor);
            inline auto& CWorldScene_s_activeWorldView = *reinterpret_cast<C3Vector*>(::wxl::offsets::CWorldScene::s_camPos);
            inline auto& CMapChunk_s_geoToTex = *reinterpret_cast<float*>(::wxl::offsets::CMapChunk::s_geoToTex);
            inline CGxShader ** const CMapRenderChunk_s_pixelShader = reinterpret_cast<CGxShader **>(::wxl::offsets::CMapRenderChunk::s_pixelShader);
            inline C4Vector* const World_texVect = reinterpret_cast<C4Vector*>(::wxl::offsets::World::texVect);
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

    // C44Matrix::C44Matrix, inlined in Wow.exe: a function of its own here.
    static void __cdecl C44Matrix_ctor(C44Matrix* self)
    {
        self->a0 = 1.0f;
        self->a1 = 0.0f;
        self->a2 = 0.0f;
        self->a3 = 0.0f;
        self->b0 = 0.0f;
        self->b2 = 0.0f;
        self->b3 = 0.0f;
        self->c0 = 0.0f;
        self->c1 = 0.0f;
        self->c3 = 0.0f;
        self->d0 = 0.0f;
        self->d1 = 0.0f;
        self->d2 = 0.0f;
        self->b1 = 1.0f;
        self->c2 = 1.0f;
        self->d3 = 1.0f;
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self)
    {
        self->x = 0.0f;
        self->y = 0.0f;
        self->z = 0.0f;
    }

    // operator-, inlined in Wow.exe: a function of its own here.
    static C3Vector __cdecl op_sub(const C3Vector & l, const C3Vector & r)
    {
        C3Vector result = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t); return wxl_t; }();
        result.x = l.x - r.x;
        result.y = l.y - r.y;
        result.z = l.z - r.z;
        return result;
    }

    // GxXformSet, inlined in Wow.exe: a function of its own here.
    static void __cdecl GxXformSet(EGxXform xf, const C44Matrix & matrix)
    {
        CGxMatrixStack& stack = stock::g_theGxDevicePtr->m_xforms[xf];
        stack.m_dirty = 1;
        stack.m_flags[stack.m_level] &= ~F_Identity;
        stock::C44Matrix_op_set(&(stack.m_mtx[stack.m_level]), nullptr, matrix);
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

    // GxXformTranslate, inlined in Wow.exe: a function of its own here.
    static void __cdecl GxXformTranslate(EGxXform xf, const C3Vector & move)
    {
        CGxMatrixStack& stack = stock::g_theGxDevicePtr->m_xforms[xf];
        stack.m_dirty = 1;
        stack.m_flags[stack.m_level] &= ~F_Identity;
        stock::C44Matrix_Translate(&(stack.m_mtx[stack.m_level]), nullptr, move);
    }

    // GxShaderConstantsSet, inlined in Wow.exe: a function of its own here.
    static void __cdecl GxShaderConstantsSet(EGxShTarget target, uint32_t index, const float * constants, uint32_t count)
    {
        if (constants) {
            [&](void* wxl_o) { return reinterpret_cast<void(__fastcall*)(void*, void*, EGxShTarget, uint32_t, const float *, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[70])(wxl_o, nullptr, target, index, constants, count); }(stock::g_theGxDevicePtr);
        }
    }

    // CMapRenderChunk::RenderMultiPassPixelShaderBigAlpha, Wow.exe 0x007D13F0 (cdecl).
    void __cdecl CMapRenderChunk_RenderMultiPassPixelShaderBigAlpha(CMapRenderChunk * renderChunk)
    {
        C44Matrix layerMatrix = [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }();
        C44Matrix alphaMatrix = [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }();
        C3Vector offset = op_sub(stock::CWorldScene_s_activeWorldView, renderChunk->m_vec1);
        stock::CMapRenderChunk_ComputeTexMatrices(layerMatrix, alphaMatrix, offset, -stock::CMapChunk_s_geoToTex);
        GxXformSet(GxXform_Tex0, layerMatrix);
        GxXformSet(GxXform_Tex1, alphaMatrix);

        GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
        GxUpdateAlphaRef(GxRs_AlphaRef);

        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_Texture1, stock::TextureGetGxTex(renderChunk->m_terrainBlendTexture, 1, nullptr));

        int32_t specular = (renderChunk->m_renderFlags & 0x4) != 0;
        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_PixelShader, stock::CMapRenderChunk_s_pixelShader[1]);

        for (int32_t i = 0; i < renderChunk->m_layersCount; i++) {
            CMapRenderChunkLayer* layer = &renderChunk->m_layers[i];
            // The layer texture's scale (MTXP): its coordinates divided by 2^scale.
            const float scale = draw::LayerScale(renderChunk, static_cast<uint32_t>(layer->m_textureId));
            CGxTex* gxTex = stock::TextureGetGxTex(layer->m_texture, 0, nullptr);
            stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_Texture0, gxTex);
            stock::GxTexSetWrap(gxTex, GxTex_Wrap, GxTex_Wrap);

            if (i == 0 && specular) {
                GxRsSet(GxRs_TexGen0, GxTexGen_ReflectionMap);
                GxRsSet(GxRs_TextureShader0, 0);
            }

            if (layer->m_flags & 0x80) {
                GxRsSet(GxRs_Lighting, 0);
            }

            if (layer->m_flags & 0x40) {
                C3Vector move = [&] { C3Vector wxl_t; stock::C3Vector_ctor(&wxl_t, nullptr, stock::World_texVect[layer->m_flags & 7]); return wxl_t; }();
                float moveScale = 1.0f / stock::CMapChunk_s_geoToTex / stock::s_texAnimRate[(layer->m_flags >> 3) & 7];
                move.x *= moveScale;
                move.y *= moveScale;
                move.z *= moveScale;
                GxXformTranslate(GxXform_Tex0, move);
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
            }

            if (scale != 1.0f && !(i == 0 && specular)) {
                draw::gx::ScaleTexture(GxXform_Tex0, scale);
            }

            GxShaderConstantsSet(GxSh_Pixel, 0, stock::s_layerChannel[i], 1);
            [&](void* wxl_o) { return reinterpret_cast<void(__fastcall*)(void*, void*, CGxBatch *, int32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[42])(wxl_o, nullptr, &renderChunk->m_batch, 1); }(stock::g_theGxDevicePtr);

            if (i == 0 && specular) {
                GxRsSet(GxRs_TexGen0, GxTexGen_EyeLinear);
                GxRsSet(GxRs_TextureShader0, 1);
            }

            if (layer->m_flags & 0x80) {
                GxRsSet(GxRs_Lighting, 1);
            }

            if ((layer->m_flags & 0x40) || scale != 1.0f) {
                GxXformSet(GxXform_Tex0, layerMatrix);
            }
        }

        if (stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).unk_0134) {
            GxRsSet(GxRs_FogColor, *reinterpret_cast<int32_t*>(&stock::CMapRenderChunk_s_fogColor));
        } else {
            C4Vector fogColor = [&] { C4Vector wxl_t; stock::C4Vector_ctor(&wxl_t, nullptr, stock::CMapRenderChunk_s_fogColor); return wxl_t; }();
            GxShaderConstantsSet(GxSh_Pixel, 2, &fogColor.x, 1);
        }

        // The layers past the client's four, laid over its own.
        draw::DrawExtraLayers(renderChunk, draw::Path::FixedVertex);

        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_VertexShader, static_cast<CGxShader*>(nullptr));
        stock::CGxDevice_RsSet(stock::g_theGxDevicePtr, nullptr, GxRs_PixelShader, static_cast<CGxShader*>(nullptr));
        GxRsSet(GxRs_Texture0, 0);
        GxRsSet(GxRs_Texture1, 0);
    }
}
