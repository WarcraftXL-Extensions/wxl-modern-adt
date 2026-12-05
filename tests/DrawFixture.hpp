// SPDX-License-Identifier: GPL-3.0-or-later
// The client's device stood in for while terrain draws run: every state, row, transform and draw logged in order.

#pragma once

#include "StockImage.hpp"
#include "client/Types.hpp"

#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CShadowCache.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/T.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace drawfx
{
    using namespace wxl_modern_adt::client;
    namespace off = wxl::offsets;

    inline std::vector<std::string> g_log;
    inline bool g_logging = true;

    inline void Log(const char* fmt, ...)
    {
        if (!g_logging)
            return;
        char line[4096];   // a draw line holds every state and transform
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(line, sizeof line, fmt, args);
        va_end(args);
        g_log.emplace_back(line);
    }

    inline uint32_t Bits(float f)
    {
        uint32_t u;
        std::memcpy(&u, &f, 4);
        return u;
    }

    // --- the device: its object, app states, vtable (Draw, ShaderConstantsSet), constant rows ---

    alignas(16) inline uint8_t g_deviceBytes[sizeof(CGxDevice)];
    inline CGxAppRenderState g_states[GxRenderStates_Last];
    inline void* g_vtable[256];
    inline float g_rows[2][256][4];

    inline CGxDevice& Device() { return *reinterpret_cast<CGxDevice*>(g_deviceBytes); }

    /// The device's state at a draw: every app state, every transform's current matrix, the program rows written.
    inline std::string Snapshot()
    {
        std::string s;
        char part[64];
        for (uint32_t k = 0; k < GxRenderStates_Last; ++k)
            std::snprintf(part, sizeof part, " %X", static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_states[k].m_value.m_data.p))), s += part;
        s += " |";
        for (const CGxMatrixStack& stack : Device().m_xforms) {
            const float* m = &stack.m_mtx[stack.m_level].a0;
            for (int k = 0; k < 16; ++k)
                std::snprintf(part, sizeof part, " %X", Bits(m[k])), s += part;
        }
        return s;
    }

    inline void __fastcall Draw(void*, void*, CGxBatch* batch, int32_t count)
    {
        Log("draw %p %d%s", static_cast<void*>(batch), count, Snapshot().c_str());
    }

    inline void __fastcall Constants(void*, void*, uint32_t target, uint32_t index, const float* rows, uint32_t count)
    {
        const uint32_t t = target == GxSh_Pixel ? 1 : 0;
        for (uint32_t k = 0; k < count && index + k < 256; ++k) {
            std::memcpy(g_rows[t][index + k], rows + 4 * k, 16);
            Log("row %u %u %X %X %X %X", t, index + k, Bits(rows[4 * k]), Bits(rows[4 * k + 1]), Bits(rows[4 * k + 2]), Bits(rows[4 * k + 3]));
        }
    }

    inline void __fastcall Unexpected(void*, void*)
    {
        std::printf("FAIL a device method the draws were not expected to call\n");
        std::exit(3);
    }

    // --- the device's non-virtual calls and the texture layer ---

    inline void __fastcall RsSet(CGxDevice*, void*, EGxRenderState which, void* value)
    {
        Log("rs %u %X", which, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(value)));
        g_states[which].m_value.m_data.p = value;
    }
    inline void __fastcall Dirty(CGxDevice*, void*, EGxRenderState which) { Log("dirty %u", which); }
    inline void __fastcall RsPush(CGxDevice*, void*) { Log("push"); }
    inline void __fastcall RsPop(CGxDevice*, void*) { Log("pop"); }

    inline CGxTex* __cdecl GxTex(CTexture* texture, int32_t, CStatus*)
    {
        return texture ? reinterpret_cast<CGxTex*>(reinterpret_cast<uintptr_t>(texture) + 0x100) : nullptr;
    }
    inline void __cdecl Wrap(CGxTex* texture, int32_t u, int32_t v) { Log("wrap %p %d %d", static_cast<void*>(texture), u, v); }

    /// The vertex program setter's effect on the rows (its lights and program choice left out): logged.
    inline void __cdecl SetVertexShader(CMapRenderChunk* renderChunk, int32_t layerCount, int32_t a3)
    {
        auto& consts = *reinterpret_cast<CMapRenderChunk_SVertexShaderConstants*>(off::CMapRenderChunk::s_vertexShaderConsts);
        const float geoToTex = *reinterpret_cast<float*>(off::CMapChunk::s_geoToTex);
        for (int32_t i = 1; i < layerCount; i++)
            consts.m_texScale[i] = {-geoToTex, -geoToTex, 0.0f, 0.0f};
        consts.m_texScale[layerCount] = {-geoToTex * 0.125f, -geoToTex * 0.125f, 0.0f, 0.0f};
        Log("vertex program %p %d %d", static_cast<void*>(renderChunk), layerCount, a3);
        Constants(nullptr, nullptr, GxSh_Vertex, 0, reinterpret_cast<const float*>(&consts), sizeof consts / 16);
    }

    // --- textures made by the pass: their sizes, formats and texels at the first latch ---

    struct Made
    {
        uint32_t width, height;
        int32_t format;
        void* user;
        void* callback;
        std::vector<uint8_t> texels;
    };
    inline std::vector<Made> g_made;
    inline std::vector<void*> g_closed;
    inline uint8_t g_textures[64][16];

    inline CTexture* __cdecl AllocTexture(uint32_t w, uint32_t h, void* user, void* callback, int32_t format, int32_t)
    {
        g_made.push_back({w, h, format, user, callback, {}});
        return reinterpret_cast<CTexture*>(g_textures[40 + (g_made.size() - 1) % 24]);
    }
    inline void __cdecl TexUpdate(CGxTex* texture, int32_t, int32_t, int32_t w, int32_t h, int32_t)
    {
        Made& made = g_made.back();
        using Latch = void(__cdecl*)(int32_t, uint32_t, uint32_t, uint32_t, uint32_t, void*, uint32_t&, const void*&);
        uint32_t stride = 0;
        const void* texels = nullptr;
        reinterpret_cast<Latch>(made.callback)(1, static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1, 0, made.user, stride, texels);
        made.texels.assign(static_cast<const uint8_t*>(texels), static_cast<const uint8_t*>(texels) + stride * static_cast<uint32_t>(h));
        Log("texture update %p %d %d", static_cast<void*>(texture), w, h);
    }
    inline void __cdecl Close(void* handle) { g_closed.push_back(handle); }

    // --- the world's draw of the chunk lists (CWorldScene::RenderChunks' callees) ---

    inline DayNight::DNInfo g_dayNight;
    inline DayNight::DNInfo* __cdecl DayNightInfo() { return &g_dayNight; }
    inline void __cdecl List(const char* which)
    {
        Log("%s culling %X", which, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_states[GxRs_Culling].m_value.m_data.p)));
    }
    inline void __cdecl SinglePassList() { List("single pass"); }
    inline void __cdecl SolidList() { List("solid"); }
    inline void __cdecl ZoneList() { List("zone"); }
    inline void __cdecl ShadowMapTerrain() { Log("shadow map terrain"); }
    inline void __cdecl InitConstants(const C44Matrix&, const C44Matrix&) { Log("vertex constants"); }

    // --- the client's globals the draws read ---

    inline CGxShader g_shaders[8];

    template <class T>
    T& Global(uintptr_t address) { return *reinterpret_cast<T*>(address); }

    /// The device and every stub in place, the draws' globals set to known values.
    inline void Install()
    {
        using wxl::stock::Stub;
        std::memset(g_deviceBytes, 0, sizeof g_deviceBytes);
        for (void*& slot : g_vtable)
            slot = reinterpret_cast<void*>(&Unexpected);
        g_vtable[42] = reinterpret_cast<void*>(&Draw);
        g_vtable[70] = reinterpret_cast<void*>(&Constants);
        *reinterpret_cast<void***>(g_deviceBytes) = g_vtable;
        CGxDevice& device = Device();
        device.m_context = 1;
        device.m_appRenderStates.m_alloc = device.m_appRenderStates.m_count = GxRenderStates_Last;
        device.m_appRenderStates.m_data = g_states;
        device.m_caps.m_numTmus = 8;
        for (CGxMatrixStack& stack : device.m_xforms)
            stack.m_mtx[0] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, stack.m_flags[0] = F_Identity;
        Global<CGxDevice*>(off::g_theGxDevicePtr) = &device;

        Stub(off::CGxDevice::RsSet, reinterpret_cast<const void*>(&RsSet));
        Stub(off::CGxDevice::IRsDirty, reinterpret_cast<const void*>(&Dirty));
        Stub(off::CGxDevice::RsPush, reinterpret_cast<const void*>(&RsPush));
        Stub(off::CGxDevice::RsPop, reinterpret_cast<const void*>(&RsPop));
        Stub(off::TextureGetGxTex, reinterpret_cast<const void*>(&GxTex));
        Stub(off::GxTexSetWrap, reinterpret_cast<const void*>(&Wrap));
        Stub(off::CMapRenderChunk::SetVertexShader, reinterpret_cast<const void*>(&SetVertexShader));
        Stub(off::CMapRenderChunk::AllocTexture, reinterpret_cast<const void*>(&AllocTexture));
        Stub(off::GxTexUpdate_681F20, reinterpret_cast<const void*>(&TexUpdate));
        Stub(off::HandleClose, reinterpret_cast<const void*>(&Close));
        Stub(off::DayNight::GetInfo, reinterpret_cast<const void*>(&DayNightInfo));
        Stub(off::CWorldScene::RenderChunksSinglePass, reinterpret_cast<const void*>(&SinglePassList));
        Stub(off::CWorldScene::RenderChunksSolid, reinterpret_cast<const void*>(&SolidList));
        Stub(off::CWorldScene::RenderChunksZoneDebug, reinterpret_cast<const void*>(&ZoneList));
        Stub(off::CShadowCache::SetShadowMapTerrain, reinterpret_cast<const void*>(&ShadowMapTerrain));
        Stub(off::CMapRenderChunk::InitializeVertexShaderConstants, reinterpret_cast<const void*>(&InitConstants));

        Global<float>(off::CMapChunk::s_geoToTex) = 0.24f;
        Global<int32_t>(off::CWorld::terrainAlphaBitDepth) = 8;
        auto& directions = Global<C4Vector[8]>(off::World::texVect);
        for (int k = 0; k < 8; ++k)
            directions[k] = {static_cast<float>(k % 3) - 1.0f, static_cast<float>(k % 2) * 0.5f, 0.25f, 1.0f};
        Global<C3Vector>(off::CWorldScene::s_camPos) = {101.0f, -37.5f, 12.25f};
        for (CGxShader& shader : g_shaders)
            std::memset(&shader, 0, sizeof shader), shader.m_loaded = 1, shader.m_valid = 1;
        Global<CGxShader*[2]>(off::CMapRenderChunk::s_pixelShader)[0] = &g_shaders[0];
        Global<CGxShader*[2]>(off::CMapRenderChunk::s_pixelShader)[1] = &g_shaders[1];
        Global<CGxShader*[3]>(off::CMap::pixelShader_Terrain0)[0] = &g_shaders[2];
        auto& consts = Global<CMapRenderChunk_SVertexShaderConstants>(off::CMapRenderChunk::s_vertexShaderConsts);
        consts.m_sunAmbient = {0.25f, 0.5f, 0.75f};
        consts.m_sunAmbientW = 1.0f;
        Global<CImVector>(off::CMapRenderChunk::s_fogColor) = {10, 20, 30, 255};
        g_dayNight.m_fog.m_color = {1, 2, 3, 4};
        g_dayNight.m_fog.m_start = 100.0f, g_dayNight.m_fog.m_end = 900.0f;
    }

    /// The log of one run, from a cleared one.
    template <class F>
    std::vector<std::string> Run(F&& draw)
    {
        g_log.clear();
        draw();
        return g_log;
    }

    /// The first line two logs differ at (for a failing check), or -1.
    inline int FirstDifference(const std::vector<std::string>& a, const std::vector<std::string>& b)
    {
        for (size_t k = 0; k < a.size() || k < b.size(); ++k)
            if (k >= a.size() || k >= b.size() || a[k] != b[k])
                return static_cast<int>(k);
        return -1;
    }
}
