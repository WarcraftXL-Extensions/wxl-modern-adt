// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's interceptors and its settings (see RetailFog.hpp for the moment and the order): what it hooks in the client
// and what follows the settings live.

#include "fog/FogShared.hpp"

#include "DeviceRelease.hpp"
#include "bind/Liquids.hpp"
#include "water/RetailWater.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Intercept.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CGxDeviceD3d.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CShaderEffect.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/World.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <string>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace off = ::wxl::offsets;

    namespace
    {
        // The terrain's fog row: c12 of CMapRenderChunk::s_vertexShaderConsts (InitializeVertexShaderConstants 0x007CFBE0
        // writes it at 0x00D25160 from DNInfo::m_fog: -s_fogMul / (end - start), end / (end - start), rate, 0).
        constexpr uintptr_t kTerrainFogRow = off::CMapRenderChunk::s_vertexShaderConsts + 12 * 16;
        constexpr uint32_t kMaxChunks = 4096;

        wxl::Interception g_flushBefore, g_flushAfter, g_renderPrep, g_release, g_fogEnabled;
        wxl::Interception g_m2Before, g_m2After, g_weatherBefore, g_weatherAfter;

        /// FFX::DoPass (0x008C1010, cdecl, no arguments): the client's full-screen effects (the glow), the last call of
        /// CGWorldFrame::OnWorldRender (0x004F9281), after everything of the world is drawn (the water at 0x004F9170, the
        /// transparent models, the weather, the particles) and while its camera is still on the device. The wall is drawn just
        /// before it, as the newer client fogs before its post-processing. Also called by CSimpleModelFFX::Render (0x004E6190)
        /// for the interface's model frames: only the call inside the world draws the wall.
        using FfxDoPassFn = void(__cdecl*)();
        void __cdecl FfxDoPassDetour();
        wxl::Hook<FfxDoPassFn> g_ffx;
    }

    namespace detail
    {
        bool g_installed = false;
        bool g_heightOn = true;
        bool g_volumesOn = true;
        wxl::Interception g_setFog, g_terrainFog;
    }

    void Configure(bool on, bool lateDraws, int lateMask)
    {
        const uint32_t mask = static_cast<uint32_t>(std::clamp(lateMask, 0, 15));
        if (g_installed && g_lateOn && (!lateDraws || mask != g_lateMask)) {
            // Turned off or narrowed in play: most likely because the screen went one colour. The last frame's late phase.
            const LateSnapshot& s = g_snapLast;
            std::string cats;
            for (uint32_t c = 0; c < kCatCount; ++c)
                if (s.draws[c]) {
                    char part[200];
                    std::snprintf(part, sizeof part, "%s%s %u (%u unfogged, %u writing depth)", cats.empty() ? "" : "; ", kCatNames[c], s.draws[c],
                                  s.unfogged[c], s.depthWriting[c]);
                    cats += part;
                }
            std::string blends;
            for (uint32_t b = 0; b < 12; ++b)
                if (s.blends[b]) {
                    char part[32];
                    std::snprintf(part, sizeof part, "%s%u: %u", blends.empty() ? "" : ", ", b, s.blends[b]);
                    blends += part;
                }
            wxl::Log::Warn("retail fog: RetailFogLateDraws {} in play (mask {} -> {}); the last frame's late phase (frame {}): ours {} in DNInfo::m_fog "
                           "{}..{} rate {} colour {:08X} (k {}, opaque {:.1f} yd), the client's {}..{} rate {} colour {:08X}; far clips DNInfo {} World "
                           "{}; SetFogParams after the pass {} calls, start at least {}, end {}..{}, rate at most {}; draws: {}; blends: {}",
                           lateDraws ? "kept" : "turned off", g_lateMask, mask, s.frame, s.swapped ? "put" : "not put", s.ours.m_start,
                           s.ours.m_end, s.ours.m_density, *reinterpret_cast<const uint32_t*>(&s.ours.m_color), s.k, s.opaque, s.client.m_start,
                           s.client.m_end, s.client.m_density, *reinterpret_cast<const uint32_t*>(&s.client.m_color), s.farClip, s.worldFarClip,
                           s.setFogCalls, s.setFogMinStart, s.setFogMinEnd, s.setFogMaxEnd, s.setFogMaxRate, cats, blends);
        }
        g_lateMask = mask;
        g_lateOn = lateDraws;
        if (on != g_heightOn)
            for (bool& told : g_told)
                told = false;
        g_heightOn = on;
        g_volumesOn = on;
        bind::SetFogVolumesDrawn(on);
    }

    void Install()
    {
        if (g_installed)
            return;
        g_installed = true;
        g_chunks.reserve(kMaxChunks);
        g_setFog = wxl::Intercept<off::CShaderEffect::SetFogParamsFn, off::CShaderEffect::SetFogParams>().After([](auto& call) {
            AfterSetFog(std::bit_cast<float>(call.template Arg<0>()), std::bit_cast<float>(call.template Arg<1>()),
                        std::bit_cast<float>(call.template Arg<2>()));
        });
        g_terrainFog = wxl::Intercept<off::CMapRenderChunk::InitializeVertexShaderConstantsFn, off::CMapRenderChunk::InitializeVertexShaderConstants>().After(
            [](auto&) {
                if (g_active && !g_drawn) {
                    SetRow(kTerrainFogRow);
                    ++g_terrainRows;
                }
            });
        g_flushBefore = wxl::Intercept<off::Liquid::CRenderer::FlushFn, off::Liquid::CRenderer::Flush>().Before([](auto& call) {
            g_cat = call.template Arg<3>() == 0 ? kCatLiquid0 : kCatLiquid1;
            if (call.template Arg<3>() == 0)
                SwapLiquidFog(true);
            else
                LateCategory(1u, true);
        });
        g_flushAfter = wxl::Intercept<off::Liquid::CRenderer::FlushFn, off::Liquid::CRenderer::Flush>().After([](auto& call) {
            const uint32_t pass = call.template Arg<3>();
            g_cat = kCatWorld;
            if (pass == 0) {
                SwapLiquidFog(false);
            } else {
                LateCategory(1u, false);
                water::FlushAfter(static_cast<int>(pass));
            }
        });
        g_fogEnabled = wxl::Intercept<off::CShaderEffect::SetFogEnabledFn, off::CShaderEffect::SetFogEnabled>().After(
            [](auto& call) { AfterFogEnabled(call.template Arg<0>()); });
        // What the client draws, for the count of the draws the retail fog does not reach.
        g_m2Before = wxl::Intercept<off::CM2Scene::DrawFn, off::CM2Scene::Draw>().Before([](auto& call) {
            const uint32_t pass = call.template Arg<2>();
            g_cat = pass == 0 ? kCatM2Pass0 : pass == 1 ? kCatM2Pass1 : kCatM2Pass2;
            if (pass == 1)
                LateCategory(2u, true);
        });
        g_m2After = wxl::Intercept<off::CM2Scene::DrawFn, off::CM2Scene::Draw>().After([](auto& call) {
            const bool wasPass1 = (g_cat == kCatM2Pass1);
            if (wasPass1)
                LateCategory(2u, false);
            g_cat = kCatWorld;
            // Draw volumetric fog and mist immediately after the world's transparent M2 pass (CM2Scene::Draw 1),
            // before 3D overhead unit names render, so names sit cleanly in front of distant mist with zero depth halo.
            void* const worldM2Scene = *reinterpret_cast<void* const*>(off::World::s_m2Scene);
            if (wasPass1 && g_inWorld && g_drawn && call.template Arg<0>() == worldM2Scene) {
                if (ViewRows(g_sceneToView, g_sceneToWorld))
                    g_sceneRowsFrame = g_frames;
                Wall("after transparent models (CM2Scene::Draw 1): before 3D overhead unit names, with the world's camera", true);
            }
        });
        g_weatherBefore = wxl::Intercept<void(__cdecl*)(), off::CWorldScene::RenderWeather>().Before([](auto&) {
            g_cat = kCatWeather;
            LateCategory(4u, true);
        });
        g_weatherAfter = wxl::Intercept<void(__cdecl*)(), off::CWorldScene::RenderWeather>().After([](auto&) {
            LateCategory(4u, false);
            g_cat = kCatWorld;
        });
        if (!g_ffx.Attach("FFX::DoPass", 0x008C1010, &FfxDoPassDetour))
            wxl::Log::Warn("fog wall: FFX::DoPass could not be followed: the wall is drawn at the world's end");
        if (!g_draw.Attach("CGxDeviceD3d::Draw", off::CGxDeviceD3d::Draw, &DrawDetour))
            wxl::Log::Warn("retail fog: CGxDeviceD3d::Draw could not be hooked: a draw writing no depth loses its fog");
        g_renderPrep = wxl::Intercept<off::CMapChunk::RenderPrepFn, off::CMapChunk::RenderPrep>().Before([](auto& call) {
            if (g_volumesOn && g_chunks.size() < kMaxChunks)
                g_chunks.push_back(static_cast<CMapChunk*>(call.template Arg<0>()));
        });
        // The client releases its device resources itself before it resets the device (CGxDeviceD3d::ISceneBegin after a
        // lost device, a resize) or destroys it; OnDeviceLost only comes from the Reset after: the state block goes first.
        // Every default-pool object of the extension goes there (the water's copy and the grading's too), told in the log.
        g_release = wxl::Intercept<off::CGxDeviceD3d::IReleaseD3dResourcesFn, off::CGxDeviceD3d::IReleaseD3dResources>().Before([](auto&) {
            ::wxl_modern_adt::ReleaseDefault("the client releases its device resources");
        });
        if (!g_setFog || !g_terrainFog)
            wxl::Log::Warn("retail fog: the client's fog functions could not be intercepted (SetFogParams {}, the terrain's {}): no height fog",
                           static_cast<bool>(g_setFog), static_cast<bool>(g_terrainFog));
        if (!g_flushBefore || !g_flushAfter)
            wxl::Log::Warn("retail fog: the liquid passes could not be intercepted: the opaque liquids keep the client's fog under the retail one");
        if (!g_renderPrep)
            wxl::Log::Warn("retail fog: CMapChunk::RenderPrep could not be intercepted: no fog volumes");
        if (!g_release)
            wxl::Log::Warn("retail fog: CGxDeviceD3d::IReleaseD3dResources could not be intercepted: the state block goes at OnDeviceLost only");
        wxl::Log::Info("retail fog: height fog {}, fog volumes {}", g_heightOn ? "on" : "off", g_volumesOn ? "on" : "off");
    }

    void ConfigureNative(bool on)
    {
        if (on != g_nativeOn)
            wxl::Log::Info("retail fog: RetailFogNative {} (the height fog as the native pass {} under a renderer of the GX stream)",
                           on ? "on" : "off", kNativeProgram);
        g_nativeOn = on;
    }

    namespace
    {
        void __cdecl FfxDoPassDetour()
        {
            if (g_inWorld) {
                // The world's view, now on the device (RenderWorld resets it only after OnWorldRender).
                if (ViewRows(g_sceneToView, g_sceneToWorld))
                    g_sceneRowsFrame = g_frames;
                Wall("before the client's full-screen effects (FFX::DoPass 0x008C1010, the end of CGWorldFrame::OnWorldRender): after the "
                     "water and the transparent things, with the world's camera", true);
            }
            g_ffx();
        }
    }
}
