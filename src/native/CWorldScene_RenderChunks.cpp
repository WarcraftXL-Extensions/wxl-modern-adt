// SPDX-License-Identifier: GPL-3.0-or-later
// CWorldScene::RenderChunks with the ground of a map flagged upside down drawn facing down.

// baseline: gen/CWorldScene_RenderChunks.gen.cpp 0x51900a59e4919dae

#include "gen/Types.gen.hpp"
#include "draw/Gx.hpp"
#include "draw/LayerPass.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/C4Vector.hpp"
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CShadowCache.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/free/G.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CGxDevice_IRsDirty = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState)>(::wxl::offsets::CGxDevice::IRsDirty);
            inline auto& g_theGxDevicePtr = *reinterpret_cast<CGxDevice **>(::wxl::offsets::g_theGxDevicePtr);
            inline const auto CGxDevice_RsPush = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::CGxDevice::RsPush);
            inline const auto C44Matrix_Translate = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, const C3Vector &)>(::wxl::offsets::C44Matrix::Translate);
            inline const auto C44Matrix_op_set = reinterpret_cast<C44Matrix &(__fastcall*)(C44Matrix*, void*, const C44Matrix &)>(::wxl::offsets::C44Matrix::operator_assign);
            inline const auto CMapRenderChunk_InitializeVertexShaderConstants = reinterpret_cast<void(__cdecl*)(const C44Matrix &, const C44Matrix &)>(::wxl::offsets::CMapRenderChunk::InitializeVertexShaderConstants);
            inline const auto DayNight_GetInfo = reinterpret_cast<DayNight::DNInfo *(__cdecl*)()>(::wxl::offsets::DayNight::GetInfo);
            inline const auto GxRsSet = reinterpret_cast<void(__cdecl*)(EGxRenderState, float)>(::wxl::offsets::GxRsSet_763C70);
            inline const auto CGxDevice_Caps = reinterpret_cast<CGxCaps &(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::BSN::BSNEncodedObject_Battlenet_Presence_FieldVal_Protocol::GetEncoder);
            inline const auto C4Vector_ctor = reinterpret_cast<void(__fastcall*)(C4Vector*, void*, const CImVector &)>(::wxl::offsets::C4Vector::ctor);
            inline const auto CShadowCache_SetShadowMapTerrain = reinterpret_cast<void(__cdecl*)()>(::wxl::offsets::CShadowCache::SetShadowMapTerrain);
            inline const auto CWorldScene_RenderChunksSinglePass = reinterpret_cast<void(__cdecl*)()>(::wxl::offsets::CWorldScene::RenderChunksSinglePass);
            inline const auto CWorldScene_RenderChunksSolid = reinterpret_cast<void(__cdecl*)()>(::wxl::offsets::CWorldScene::RenderChunksSolid);
            inline const auto CWorldScene_RenderChunksZoneDebug = reinterpret_cast<void(__cdecl*)()>(::wxl::offsets::CWorldScene::RenderChunksZoneDebug);
            inline const auto CGxDevice_RsPop = reinterpret_cast<void(__fastcall*)(CGxDevice*, void*)>(::wxl::offsets::CGxDevice::RsPop);
            inline auto& CMapRenderChunk_s_fogColor = *reinterpret_cast<CImVector*>(::wxl::offsets::CMapRenderChunk::s_fogColor);
            inline auto& CMap_enableTerrainShaderVertex = *reinterpret_cast<bool*>(::wxl::offsets::CMap::enableTerrainShaderVertex);
            inline auto& CWorldScene_s_activeWorldView = *reinterpret_cast<C3Vector*>(::wxl::offsets::CWorldScene::s_camPos);
            inline auto& CMap_enableSpecularTerrain = *reinterpret_cast<bool*>(::wxl::offsets::CMap::enableSpecularTerrain);
            inline auto& CMap_gTerrainPixelShadersValid = *reinterpret_cast<bool*>(::wxl::offsets::CMap::gTerrainPixelShadersValid);
        }
    }

    // TSBaseArray<CGxAppRenderState>::operator[], inlined in Wow.exe: a function of its own here.
    static CGxAppRenderState & __cdecl TSBaseArray_CGxAppRenderState_operator(TSBaseArray_CGxAppRenderState* self, uint32_t index)
    {
        using T [[maybe_unused]] = CGxAppRenderState;
        return self->m_data[index];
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

    // C3Vector::operator-, inlined in Wow.exe: a function of its own here.
    static C3Vector __cdecl C3Vector_op_sub(C3Vector* self)
    {
        C3Vector result = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t); return wxl_t; }();
        result.x = -self->x;
        result.y = -self->y;
        result.z = -self->z;
        return result;
    }

    // GxRsSet, inlined in Wow.exe: a function of its own here.
    static void __cdecl GxRsSet(EGxRenderState which, float value)
    {
        if (!stock::g_theGxDevicePtr->m_context) {
            return;
        }

        CGxAppRenderState& state = TSBaseArray_CGxAppRenderState_operator(&(stock::g_theGxDevicePtr->m_appRenderStates), which);

        if (value != state.m_value.m_data.f[0]) {
            stock::CGxDevice_IRsDirty(stock::g_theGxDevicePtr, nullptr, which);
            state.m_value.m_data.f[0] = value;
        }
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

    // CGxMatrixStack::Identity, inlined in Wow.exe: a function of its own here.
    static void __cdecl CGxMatrixStack_Identity(CGxMatrixStack* self)
    {
        if (self->m_flags[self->m_level] & F_Identity) {
            return;
        }

        C44Matrix& m = self->m_mtx[self->m_level];
        m.d3 = 1.0f;
        m.c2 = 1.0f;
        m.b1 = 1.0f;
        m.a0 = 1.0f;
        m.d2 = 0.0f;
        m.d1 = 0.0f;
        m.d0 = 0.0f;
        m.c3 = 0.0f;
        m.c1 = 0.0f;
        m.c0 = 0.0f;
        m.b3 = 0.0f;
        m.b2 = 0.0f;
        m.b0 = 0.0f;
        m.a3 = 0.0f;
        m.a2 = 0.0f;
        m.a1 = 0.0f;

        self->m_dirty = 1;
        self->m_flags[self->m_level] = F_Identity;
    }

    // CWorldScene::RenderChunks, Wow.exe 0x00798DA0 (cdecl).
    void __cdecl CWorldScene_RenderChunks(void)
    {
        stock::CGxDevice_RsPush(stock::g_theGxDevicePtr, nullptr);

        // A map flagged upside down (MPHD 0x20): its ground faces down, drawn culled the other way (popped below).
        if (draw::g_draw.upsideDown && (reinterpret_cast<const SMMapHeader*>(::wxl::offsets::CMap::header)->m_flags & draw::kUpsideDown)) {
            const int32_t culling = TSBaseArray_CGxAppRenderState_operator(&(stock::g_theGxDevicePtr->m_appRenderStates), GxRs_Culling).m_value.m_data.i[0];

            if (culling == 1 || culling == 2) {
                GxRsSet(GxRs_Culling, 3 - culling);
            }
        }
        stock::CMapRenderChunk_s_fogColor = *reinterpret_cast<CImVector*>(&TSBaseArray_CGxAppRenderState_operator(&(stock::g_theGxDevicePtr->m_appRenderStates), GxRs_FogColor).m_value.m_data.i[0]);

        if (stock::CMap_enableTerrainShaderVertex) {
            C44Matrix world = [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }();
            stock::C44Matrix_Translate(&(world), nullptr, C3Vector_op_sub(&(stock::CWorldScene_s_activeWorldView)));
            C44Matrix view = [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }();
            CGxMatrixStack& viewStack = stock::g_theGxDevicePtr->m_xforms[GxXform_View];
            stock::C44Matrix_op_set(&(view), nullptr, viewStack.m_mtx[viewStack.m_level]);
            stock::CMapRenderChunk_InitializeVertexShaderConstants(world, view);
        } else {
            DayNight::DNInfo* info = stock::DayNight_GetInfo();
            GxRsSet(GxRs_FogStart, info->m_fog.m_start);
            GxRsSet(GxRs_FogEnd, info->m_fog.m_end);
            GxRsSet(GxRs_MatDiffuse, static_cast<int32_t>(0xFF7F7F7F));

            if (stock::CMap_enableSpecularTerrain) {
                GxRsSet(GxRs_MatSpecular, static_cast<int32_t>(0xFFFFFFFF));
                stock::GxRsSet(GxRs_MatSpecularExp, 20.0f);
            }

            for (int32_t i = 0; i < 5; i++) {
                GxRsSet(static_cast<EGxRenderState>(GxRs_TextureCoord0 + i), i);
                GxRsSet(static_cast<EGxRenderState>(GxRs_TexGen0 + i), GxTexGen_EyeLinear);
                GxRsSet(static_cast<EGxRenderState>(GxRs_TextureShader0 + i), 1);
            }
        }

        if (stock::CMap_gTerrainPixelShadersValid) {
            DayNight::DNInfo* info = stock::DayNight_GetInfo();

            if (stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).unk_0134) {
                GxRsSet(GxRs_FogColor, *reinterpret_cast<int32_t*>(&info->m_fog.m_color));
            } else {
                C4Vector color = [&] { C4Vector wxl_t; stock::C4Vector_ctor(&wxl_t, nullptr, info->m_fog.m_color); return wxl_t; }();
                [&](void* wxl_o) { return reinterpret_cast<void(__fastcall*)(void*, void*, EGxShTarget, uint32_t, const float *, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[70])(wxl_o, nullptr, GxSh_Pixel, 2, reinterpret_cast<const float*>(&color), 1); }(stock::g_theGxDevicePtr);
            }

            if (stock::CGxDevice_Caps(stock::g_theGxDevicePtr, nullptr).unk_0138) {
                GxRsSet(GxRs_Fog, 1);
            }

            stock::CShadowCache_SetShadowMapTerrain();
        } else {
            DayNight::DNInfo* info = stock::DayNight_GetInfo();
            GxRsSet(GxRs_FogColor, *reinterpret_cast<int32_t*>(&info->m_fog.m_color));
            GxRsSet(GxRs_Fog, 1);
            GxRsSet(GxRs_ColorOp0, GxTexOp_Mod2x);
            GxRsSet(GxRs_AlphaOp0, GxTexOp_Mod);
            GxRsSet(GxRs_ColorOp1, GxTexOp_Mod);
            GxRsSet(GxRs_AlphaOp1, GxTexOp_Mod);
        }

        stock::CWorldScene_RenderChunksSinglePass();
        stock::CWorldScene_RenderChunksSolid();
        stock::CWorldScene_RenderChunksZoneDebug();

        for (int32_t i = 0; i < 5; i++) {
            CGxMatrixStack_Identity(&(stock::g_theGxDevicePtr->m_xforms[i]));
        }

        stock::CGxDevice_RsPop(stock::g_theGxDevicePtr, nullptr);
    }
}
