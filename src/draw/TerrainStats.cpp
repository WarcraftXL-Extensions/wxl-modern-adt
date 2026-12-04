// SPDX-License-Identifier: GPL-3.0-or-later
// TerrainStats: the terrain's single pass timed part by part one frame in eight (draw/TerrainStats.hpp).

#include "draw/TerrainStats.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CGxDeviceD3d.hpp"
#include "wxl/offsets/CGxDeviceD3d9Ex.hpp"
#include "wxl/offsets/CM2Lighting.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorldScene.hpp"

#include <windows.h>
#include <intrin.h>

#include <cstdint>

namespace wxl_modern_adt::draw::terrainstats
{
    namespace
    {
        namespace off = ::wxl::offsets;
        constexpr uintptr_t kSinglePass = off::CWorldScene::RenderChunksSinglePass, kRenderSetup = off::CMapRenderChunk::RenderSetup,
                            kAllocLayerTextures = off::CMapRenderChunk::AllocLayerTextures,
                            kBuildLighting = 0x00790440,   // CM2Lighting::ctor in the SDK's names; the use here is not confirmed
                            kSceneSelectLights = off::CM2Scene::SelectLights, kChunkSelectLights = off::CMapRenderChunk::SelectLights,
                            kSetupGxLights = off::CM2Lighting::SetupGxLights, kSetupGxFog = off::CM2Lighting::SetupGxFog,
                            kVertexPixel = off::CMapRenderChunk::RenderSinglePassVertexPixelShader,
                            kSetVertexShader = off::CMapRenderChunk::SetVertexShader, kDeviceDraw = off::CGxDeviceD3d::Draw,
                            kFlush = off::CGxDeviceD3d9Ex::IShaderConstantsFlush, kRsSync = off::CGxDevice::IRsSync;
        constexpr int kOuter = -1000, kInner = 1000;

        enum Part : uint32_t
        {
            kPass, kSetupOuter, kSetupInner, kLayers, kBuild, kSceneOuter, kSceneInner, kChunkLights, kGxLights, kGxFog,
            kDrawOuter, kDrawInner, kVsOuter, kVsInner, kDevOuter, kDevInner, kFlushPart, kRsPart, kParts
        };
        struct Minute
        {
            uint64_t ticks[kParts] = {}, calls[kParts] = {};
            uint32_t frames = 0;
        } g_minute;

        bool g_on = false, g_sampling = false;
        uint32_t g_frameNo = 0;
        int g_pass = 0, g_device = 0;
        uint64_t g_since = 0, g_tscSince = 0;
        LARGE_INTEGER g_qpcSince{};

        inline uint64_t Now() { return __rdtsc(); }
        inline void Add(Part p, uint64_t t) { g_minute.ticks[p] += t, ++g_minute.calls[p]; }

        using VoidFn = void(__fastcall*)(void*, void*);
        using OneFn = void(__fastcall*)(void*, void*, void*);
        using SetupFn = void(__fastcall*)(void*, void*, int32_t);
        using CdeclPassFn = void(__cdecl*)();
        using VsFn = void(__cdecl*)(void*, int32_t, int32_t);
        using DrawFn = void(__fastcall*)(void*, void*, void*, int32_t);
        using RsFn = void(__fastcall*)(void*, void*, int32_t);

        wxl::Hook<CdeclPassFn> g_singlePass;
        wxl::Hook<SetupFn> g_setupOuter, g_setupInner;
        wxl::Hook<VoidFn> g_layers, g_drawOuter, g_drawInner, g_flush, g_gxFog;
        wxl::Hook<OneFn> g_build, g_sceneOuter, g_sceneInner, g_chunkLights, g_gxLights;
        wxl::Hook<VsFn> g_vsOuter, g_vsInner;
        wxl::Hook<DrawFn> g_devOuter, g_devInner;
        wxl::Hook<RsFn> g_rs;

        void __cdecl SinglePass()
        {
            if (!g_sampling)
                return g_singlePass();
            ++g_pass;
            const uint64_t t = Now();
            g_singlePass();
            Add(kPass, Now() - t);
            --g_pass;
        }

#define WXL_TIMED(name, hook, part, Sig, args, call)                                                                         \
    Sig name args                                                                                                             \
    {                                                                                                                         \
        if (!g_pass)                                                                                                          \
            return hook call;                                                                                                 \
        const uint64_t t = Now();                                                                                             \
        hook call;                                                                                                            \
        Add(part, Now() - t);                                                                                                 \
    }
        WXL_TIMED(SetupOuter, g_setupOuter, kSetupOuter, void __fastcall, (void* s, void* e, int32_t a), (s, e, a))
        WXL_TIMED(SetupInner, g_setupInner, kSetupInner, void __fastcall, (void* s, void* e, int32_t a), (s, e, a))
        WXL_TIMED(Layers, g_layers, kLayers, void __fastcall, (void* s, void* e), (s, e))
        WXL_TIMED(Build, g_build, kBuild, void __fastcall, (void* s, void* e, void* a), (s, e, a))
        WXL_TIMED(SceneOuter, g_sceneOuter, kSceneOuter, void __fastcall, (void* s, void* e, void* a), (s, e, a))
        WXL_TIMED(SceneInner, g_sceneInner, kSceneInner, void __fastcall, (void* s, void* e, void* a), (s, e, a))
        WXL_TIMED(ChunkLights, g_chunkLights, kChunkLights, void __fastcall, (void* s, void* e, void* a), (s, e, a))
        WXL_TIMED(GxLights, g_gxLights, kGxLights, void __fastcall, (void* s, void* e, void* a), (s, e, a))
        WXL_TIMED(GxFog, g_gxFog, kGxFog, void __fastcall, (void* s, void* e), (s, e))
        WXL_TIMED(DrawOuter, g_drawOuter, kDrawOuter, void __fastcall, (void* s, void* e), (s, e))
        WXL_TIMED(DrawInner, g_drawInner, kDrawInner, void __fastcall, (void* s, void* e), (s, e))
        WXL_TIMED(VsOuter, g_vsOuter, kVsOuter, void __cdecl, (void* c, int32_t l, int32_t a), (c, l, a))
        WXL_TIMED(VsInner, g_vsInner, kVsInner, void __cdecl, (void* c, int32_t l, int32_t a), (c, l, a))
        WXL_TIMED(DevInner, g_devInner, kDevInner, void __fastcall, (void* s, void* e, void* b, int32_t n), (s, e, b, n))
#undef WXL_TIMED

        void __fastcall DevOuter(void* s, void* e, void* b, int32_t n)
        {
            if (!g_pass)
                return g_devOuter(s, e, b, n);
            ++g_device;
            const uint64_t t = Now();
            g_devOuter(s, e, b, n);
            Add(kDevOuter, Now() - t);
            --g_device;
        }
        void __fastcall Flush(void* s, void* e)
        {
            if (!g_device)
                return g_flush(s, e);
            const uint64_t t = Now();
            g_flush(s, e);
            Add(kFlushPart, Now() - t);
        }
        void __fastcall Rs(void* s, void* e, int32_t a)
        {
            if (!g_device)
                return g_rs(s, e, a);
            const uint64_t t = Now();
            g_rs(s, e, a);
            Add(kRsPart, Now() - t);
        }

        void Tell()
        {
            const uint64_t now = GetTickCount64();
            LARGE_INTEGER qpc, hz;
            QueryPerformanceCounter(&qpc);
            QueryPerformanceFrequency(&hz);
            const uint64_t tsc = Now();
            if (!g_since) {
                g_since = now, g_qpcSince = qpc, g_tscSince = tsc;
                return;
            }
            if (now - g_since < 60000)
                return;
            const double seconds = static_cast<double>(qpc.QuadPart - g_qpcSince.QuadPart) / static_cast<double>(hz.QuadPart);
            const double usPerTick = tsc > g_tscSince ? seconds * 1.0e6 / static_cast<double>(tsc - g_tscSince) : 0.0;
            g_since = now, g_qpcSince = qpc, g_tscSince = tsc;
            const Minute m = g_minute;
            g_minute = {};
            if (!m.frames || !usPerTick || !m.calls[kSetupOuter])
                return;
            const double chunks = static_cast<double>(m.calls[kSetupOuter]);
            const auto us = [&](Part p) { return static_cast<double>(m.ticks[p]) * usPerTick / chunks; };
            wxl::Log::Info(
                "terrain stats (the last minute, {} frames measured, one in eight): the single pass {:.3f} ms a frame, {:.1f} chunks; a "
                "chunk in microseconds: {:.2f} in all; its setup {:.2f} (the links on it {:.2f}; the client's: its layers' textures {:.2f}, "
                "its lighting made {:.2f}, the scene's lights chosen {:.2f} (the links on it, map lights', {:.2f}), the chunk's lights "
                "{:.2f}, the device's lights {:.2f}, fog {:.2f}); its draw {:.2f} (the links on it {:.2f}; its vertex program {:.2f}, of it "
                "the links on it (TerrainLightsVertex's) {:.2f}; the device's draw {:.2f}, of it the links {:.2f}, its constants' flush "
                "{:.2f}, its render states {:.2f}); the rest of the pass {:.2f} (TerrainStats; the measure's links on every frame)",
                m.frames, static_cast<double>(m.ticks[kPass]) * usPerTick / 1000.0 / m.frames, chunks / m.frames,
                static_cast<double>(m.ticks[kPass]) * usPerTick / chunks, us(kSetupOuter), us(kSetupOuter) - us(kSetupInner), us(kLayers),
                us(kBuild), us(kSceneOuter), us(kSceneOuter) - us(kSceneInner), us(kChunkLights), us(kGxLights), us(kGxFog), us(kDrawOuter),
                us(kDrawOuter) - us(kDrawInner), us(kVsOuter), us(kVsOuter) - us(kVsInner), us(kDevOuter), us(kDevOuter) - us(kDevInner),
                us(kFlushPart), us(kRsPart),
                static_cast<double>(m.ticks[kPass]) * usPerTick / chunks - us(kSetupOuter) - us(kDrawOuter));
        }
    }

    bool Install(bool on)
    {
        if (!on)
        {
            wxl::Log::Info("terrain stats: off (TerrainStats, read at start): no hook, no \"terrain stats\" line");
            return true;
        }
        bool ok = g_singlePass.Attach("CWorldScene::RenderChunksSinglePass (terrain stats)", kSinglePass, &SinglePass, kOuter);
        ok = ok && g_setupOuter.Attach("CMapRenderChunk::RenderSetup (terrain stats)", kRenderSetup, &SetupOuter, kOuter) &&
             g_setupInner.Attach("CMapRenderChunk::RenderSetup (terrain stats, inner)", kRenderSetup, &SetupInner, kInner);
        ok = ok && g_layers.Attach("CMapRenderChunk::AllocLayerTextures (terrain stats)", kAllocLayerTextures, &Layers, kInner);
        ok = ok && g_build.Attach("Liquid::BuildCM2Lighting (terrain stats)", kBuildLighting, &Build, kInner);
        ok = ok && g_sceneOuter.Attach("CM2Scene::SelectLights (terrain stats)", kSceneSelectLights, &SceneOuter, kOuter) &&
             g_sceneInner.Attach("CM2Scene::SelectLights (terrain stats, inner)", kSceneSelectLights, &SceneInner, kInner);
        ok = ok && g_chunkLights.Attach("CMapRenderChunk::SelectLights (terrain stats)", kChunkSelectLights, &ChunkLights, kInner);
        ok = ok && g_gxLights.Attach("CM2Lighting::SetupGxLights (terrain stats)", kSetupGxLights, &GxLights, kInner);
        ok = ok && g_gxFog.Attach("CM2Lighting::SetupGxFog (terrain stats)", kSetupGxFog, &GxFog, kInner);
        ok = ok && g_drawOuter.Attach("CMapRenderChunk::RenderSinglePassVertexPixelShader (terrain stats)", kVertexPixel, &DrawOuter, kOuter) &&
             g_drawInner.Attach("CMapRenderChunk::RenderSinglePassVertexPixelShader (terrain stats, inner)", kVertexPixel, &DrawInner, kInner);
        ok = ok && g_vsOuter.Attach("CMapRenderChunk::SetVertexShader (terrain stats)", kSetVertexShader, &VsOuter, kOuter) &&
             g_vsInner.Attach("CMapRenderChunk::SetVertexShader (terrain stats, inner)", kSetVertexShader, &VsInner, kInner);
        ok = ok && g_devOuter.Attach("CGxDeviceD3d::Draw (terrain stats)", kDeviceDraw, &DevOuter, kOuter) &&
             g_devInner.Attach("CGxDeviceD3d::Draw (terrain stats, inner)", kDeviceDraw, &DevInner, kInner);
        ok = ok && g_flush.Attach("CGxDeviceD3d::IShaderConstantsFlush (terrain stats)", kFlush, &Flush, kInner) &&
             g_rs.Attach("CGxDevice::IRsSync (terrain stats)", kRsSync, &Rs, kInner);
        g_on = ok;
        wxl::Log::Info("terrain stats: {}", ok ? "TerrainStats on: the terrain's single pass timed part by part one frame in eight, a "
                                                 "minute's line \"terrain stats\""
                                               : "a link refused: nothing measured");
        return ok;
    }

    void NewFrame()
    {
        if (!g_on)
            return;
        if (g_sampling)
            ++g_minute.frames;
        ++g_frameNo;
        g_sampling = (g_frameNo & 7) == 0 && !g_pass;
        Tell();
    }
}
