// SPDX-License-Identifier: GPL-3.0-or-later
// The client's device calls the drawing pass makes: render states, shader rows, texture transforms, draws.

#pragma once

#include "client/Types.hpp"

#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/T.hpp"

#include <cstdint>

namespace wxl_modern_adt::draw::gx
{
    using namespace wxl_modern_adt::client;
    namespace off = ::wxl::offsets;

    inline CGxDevice* Device() { return *reinterpret_cast<CGxDevice**>(off::g_theGxDevicePtr); }

    /// A render state's value as the client holds it (its app state).
    inline void* State(EGxRenderState which) { return Device()->m_appRenderStates.m_data[which].m_value.m_data.p; }

    /// A render state set as the client's GxRsSet does (dirtied only when it changes).
    inline void Set(EGxRenderState which, void* value)
    {
        CGxDevice* device = Device();
        if (!device->m_context)
            return;
        CGxAppRenderState& state = device->m_appRenderStates.m_data[which];
        if (state.m_value.m_data.p != value) {
            reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState)>(off::CGxDevice::IRsDirty)(device, nullptr, which);
            state.m_value.m_data.p = value;
        }
    }
    inline void Set(EGxRenderState which, int32_t value) { Set(which, reinterpret_cast<void*>(static_cast<intptr_t>(value))); }

    /// The alpha reference of the current blending mode, as GxUpdateAlphaRef sets it.
    inline void UpdateAlphaRef()
    {
        uint32_t* const alphaRef = reinterpret_cast<uint32_t*>(off::CGxDevice::s_alphaRef);
        const int32_t mode = Device()->m_appRenderStates.m_data[GxRs_BlendingMode].m_value.m_data.i[0];
        Set(GxRs_AlphaRef, static_cast<int32_t>(alphaRef[mode]));
    }

    /// A texture or program bound through the device's own RsSet.
    inline void Bind(EGxRenderState which, void* value)
    {
        reinterpret_cast<void(__fastcall*)(CGxDevice*, void*, EGxRenderState, void*)>(off::CGxDevice::RsSet)(Device(), nullptr, which, value);
    }

    /// Shader constant rows (vec4s) of a target, through the device.
    inline void Rows(EGxShTarget target, uint32_t index, const float* rows, uint32_t count)
    {
        CGxDevice* device = Device();
        reinterpret_cast<void(__fastcall*)(void*, void*, EGxShTarget, uint32_t, const float*, uint32_t)>(
            (*reinterpret_cast<void* const* const*>(device))[70])(device, nullptr, target, index, rows, count);
    }

    inline void Draw(CGxBatch* batch)
    {
        CGxDevice* device = Device();
        reinterpret_cast<void(__fastcall*)(void*, void*, CGxBatch*, int32_t)>((*reinterpret_cast<void* const* const*>(device))[42])(
            device, nullptr, batch, 1);
    }

    /// A transform stack's current matrix, and setting it as GxXformSet does.
    inline C44Matrix& Top(EGxXform xf)
    {
        CGxMatrixStack& stack = Device()->m_xforms[xf];
        return stack.m_mtx[stack.m_level];
    }
    inline void SetTop(EGxXform xf, const C44Matrix& m)
    {
        CGxMatrixStack& stack = Device()->m_xforms[xf];
        stack.m_dirty = 1;
        stack.m_flags[stack.m_level] &= ~F_Identity;
        stack.m_mtx[stack.m_level] = m;
    }

    /// A texture transform's u and v scaled by f (its first two columns, translation included).
    inline void ScaleTexture(EGxXform xf, float f)
    {
        C44Matrix m = Top(xf);
        m.a0 *= f, m.b0 *= f, m.c0 *= f, m.d0 *= f;
        m.a1 *= f, m.b1 *= f, m.c1 *= f, m.d1 *= f;
        SetTop(xf, m);
    }

    inline CGxTex* GxTex(CTexture* texture, int32_t a)
    {
        return reinterpret_cast<CGxTex*(__cdecl*)(CTexture*, int32_t, CStatus*)>(off::TextureGetGxTex)(texture, a, nullptr);
    }

    inline void Wrap(CGxTex* texture)
    {
        reinterpret_cast<void(__cdecl*)(CGxTex*, EGxTexWrapMode, EGxTexWrapMode)>(off::GxTexSetWrap)(texture, GxTex_Wrap, GxTex_Wrap);
    }

    inline CGxCaps& Caps() { return Device()->m_caps; }
}
