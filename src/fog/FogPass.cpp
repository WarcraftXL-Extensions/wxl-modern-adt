// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's frame and passes (see RetailFog.hpp for the moment and the order, RetailFogModel.hpp for the formulas): the
// client's fog taken off the opaque world as a frame starts, the height fog and the fog volumes drawn at the second liquid pass,
// the frame's end.

#include "fog/FogShared.hpp"

#include "ao/NativeAo.hpp"
#include "draw/Gx.hpp"
#include "draw/OwnPrograms.hpp"
#include "fog/FogWall.hpp"
#include "fog/ViewDistance.hpp"
#include "fog/VolumeFog.hpp"

#include "wxl/Log.hpp"
#include "wxl/game/GxDevice.hpp"
#include "wxl/offsets/World.hpp"

#include <d3d9.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace
    {
        device::FogDevice g_gpu;
        uint32_t g_firstCounts = 0;

        uint32_t g_countWidth = 0, g_countHeight = 0;
        bool g_coveredTold = false;
        bool g_skySuspended = false;
        bool g_emptyTold = false;
        uint32_t g_lastFrameDraws = 0, g_lastFrameWorld = 0, g_lastFrameModels = 0;
        float g_lastDepthRange[4] = {}, g_lastLens[4] = {};

        /// When the pass covers most of the screen at full opacity (more than 90% of its pixels: the screen one colour),
        /// everything that sets it is told once (until it falls under half again).
        void CheckCovered(const FogRecord& record, const WXL_LightState& state, const C3Vector& camera, uint32_t stage, uint32_t status)
        {
            uint32_t pixels = 0, skyPixels = 0;
            if (!g_gpu.Counted(pixels, skyPixels) || !g_countWidth || !g_countHeight)
                return;
            const double screen = static_cast<double>(g_countWidth) * g_countHeight;
            const double share = static_cast<double>(pixels) / screen;
            const double skyShare = static_cast<double>(skyPixels) / screen;
            // Most of the screen the cleared depth: the world drew next to nothing there (a cull that took everything away,
            // the camera in the void); the cover would make it all fog, told once with the frame's draws.
            if (skyShare >= 0.9 && !g_emptyTold) {
                g_emptyTold = true;
                const C44Matrix& vm = draw::gx::Top(GxXform_View);
                wxl::Log::Warn("retail fog: {:.1f}% of the screen is the cleared depth (sky) with the camera at ({:.1f}, {:.1f}, {:.1f}) looking "
                               "along ({:.2f}, {:.2f}, {:.2f}); the world's draws that frame: {} (terrain, map objects and the rest {}, models "
                               "{}); the sky's cover {} (closed map {}): if the scene is not open sky there, what draws it left it empty",
                               skyShare * 100.0, camera.x, camera.y, camera.z, vm.a2, vm.b2, vm.c2, g_lastFrameDraws, g_lastFrameWorld,
                               g_lastFrameModels, view::CoverSky() ? "on" : "off", view::ClosedMap() ? "yes" : "no");
            }
            if (skyShare < 0.5)
                g_emptyTold = false;
            if (share < 0.5) {
                g_coveredTold = false;
                g_skySuspended = false;
            }
            if (share < 0.85)
                return;
            // Not on a closed map: there a screen of covered sky is an opening the cut made, looked up into.
            g_skySuspended = view::CoverSky() && !view::ClosedMap();
            if (g_coveredTold)
                return;
            g_coveredTold = true;
            float farNow = 0.0f, farClient = 0.0f;
            view::FarClips(farNow, farClient);
            const auto& f = record.f;
            const C44Matrix& v = draw::gx::Top(GxXform_View);
            wxl::Log::Warn("retail fog: {:.1f}% of the screen covered at full opacity ({}x{}); camera ({:.1f}, {:.1f}, {:.1f}), looking "
                           "along ({:.2f}, {:.2f}, {:.2f}); far clip {:.0f} (the client's {:.0f}), sky covered {}, the view ramp {:.0f} to {:.0f} "
                           "into ({:.3f}, {:.3f}, {:.3f}); LightParams {}, main density {:.5f}, height density {:.5f}, start {:.1f}, end {:.0f}, "
                           "height plane w {:.1f} scaler {:.5f}; colours sky ({:.3f}, {:.3f}, {:.3f}) end ({:.3f}, {:.3f}, {:.3f}); opaque "
                           "distance {:.0f}; the scene's stage {} status {}, depth range {:.6f}..{:.6f}, projA {:.6f} projB {:.6f}, xScale "
                           "{:.4f} yScale {:.4f}; under a liquid {}; the client's fog override {}; the sky's cover {}",
                           share * 100.0, g_countWidth, g_countHeight, camera.x, camera.y, camera.z, v.a2, v.b2, v.c2, farNow, farClient,
                           view::CoverSky() ? "yes" : "no", f[7][1], f[7][2] > 0.0f ? f[7][1] + 1.0f / f[7][2] : 0.0f, f[1][1], f[1][2],
                           f[1][3], state.paramsId, f[0][2], f[4][0], f[0][0], f[0][1], f[2][3], f[3][3], f[3][0], f[3][1], f[3][2], f[4][1],
                           f[4][2], f[4][3], g_state.opaqueDistance, stage, status, g_lastDepthRange[0],
                           g_lastDepthRange[1] != 0.0f ? g_lastDepthRange[0] + 1.0f / g_lastDepthRange[1] : 0.0f, g_lastDepthRange[2],
                           g_lastDepthRange[3], g_lastLens[0], g_lastLens[1], UnderwaterLiquid() ? "yes" : "no",
                           *reinterpret_cast<const int32_t*>(kOverrideFog) ? "set" : "not set",
                           g_skySuspended ? "suspended until the count falls under half" : "off");
        }

        /// The height fog (when the frame is active) and the volumes (when asked), drawn now.
        void Passes(bool volumes)
        {
            if (g_frameNative) {
                PassNative(volumes);
                return;
            }
            // The Direct3D 9 passes need the extension's own programs (draw/OwnPrograms.hpp): none is built, nothing is drawn.
            if (!draw::programs::kBuilt)
                return;
            const bool fogNow = g_active && !g_drawn;
            if (fogNow) {
                g_drawn = true;
                GiveFogBack();
            }
            const bool volumesNow = volumes && g_volumesOn && !g_chunks.empty();
            // The volumetric fogs: at the second liquid pass, on a world lit by the retail tables, not under a liquid.
            const bool volumeFogNow = volumes && volume::On() && RetailServed() && !UnderwaterLiquid();
            if ((!fogNow && !volumesNow && !volumeFogNow) || !g_device)
                return;
            wxl::Scene* scene = SceneNow();
            if (!scene) {
                Tell(kNoScene, "wxl.scene is not published (wxl-modern-scene not installed): the client's fog, no fog volumes");
                return;
            }
            const WXL_SceneFrame frame = scene->Frame();
            auto* depth = static_cast<IDirect3DBaseTexture9*>(scene->DepthTexture());
            if (!frame.valid || frame.stage < WXL_SCENE_STAGE_OPAQUE || !depth) {
                Tell(kSceneOff, "the scene's depth is not there this frame (see wxl-modern-scene's lines): this frame unfogged");
                return;
            }
            IDirect3DSurface9* target = nullptr;
            D3DSURFACE_DESC desc{};
            if (SUCCEEDED(g_device->GetRenderTarget(0, &target)) && target) {
                target->GetDesc(&desc);
                target->Release();
            }
            if (desc.Width != frame.width || desc.Height != frame.height) {
                Tell(kSizes, "the render target and the scene's depth differ in size: the client's fog");
                return;
            }
            WXL_LightState state{};
            const C3Vector camera = CameraPosition();
            if (!CameraState(state, camera))
                return;
            device::FogPass fog{};
            device::VolumePass shared{};
            if (!ViewRows(shared.toView, fog.toWorld)) {
                Tell(kGpu, "the client's view matrix cannot be inverted this frame");
                return;
            }
            RecordNotes notes;
            const FogRecord record = RecordOf(state, SceneOf(camera), &notes);
            g_record = record;
            g_recordFrame = g_frames;
            uint32_t servedParams = 0;
            RetailServed(&servedParams);
            if (fogNow)
                PublishFrame(record, state, notes, servedParams, camera);

            const float range = frame.zMax - frame.zMin;
            const float depthRange[4] = {frame.zMin, range != 0.0f ? 1.0f / range : 1.0f, frame.projA, frame.projB};
            bool finite = std::isfinite(frame.xScale) && std::isfinite(frame.yScale) && frame.xScale != 0.0f && frame.yScale != 0.0f &&
                          range > 0.0f;
            for (float x : depthRange)
                finite = finite && std::isfinite(x);
            for (const auto& row : record.f)
                for (float x : row)
                    finite = finite && !std::isnan(x);
            if (!finite) {
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Warn("retail fog: a frame with a value not finite (depth range {}..{}, projA {}, projB {}, xScale {}, yScale {}, "
                                   "far clip {}): its passes left out, the client's fog given back",
                                   frame.zMin, frame.zMax, frame.projA, frame.projB, frame.xScale, frame.yScale, Info().m_farClip);
                }
                return;
            }
            std::memcpy(fog.record, record.f, sizeof fog.record);
            std::memcpy(fog.depthRange, depthRange, sizeof depthRange);
            fog.lens[0] = frame.xScale;
            fog.lens[1] = frame.yScale;
            fog.lens[2] = 1.0f / static_cast<float>(frame.width);
            fog.lens[3] = 1.0f / static_cast<float>(frame.height);
            const float spanU = frame.viewport[2] - frame.viewport[0], spanV = frame.viewport[3] - frame.viewport[1];
            fog.window[0] = frame.viewport[0];
            fog.window[1] = frame.viewport[1];
            fog.window[2] = spanU > 0.0f ? 1.0f / spanU : 1.0f;
            fog.window[3] = spanV > 0.0f ? 1.0f / spanV : 1.0f;
            // The sky covered near the horizon only, where the cut opens (chosen values: full under 8 degrees, none past 25): over
            // the whole sky, a view of the sky alone (looking up through Terremine's opening) turned all one colour.
            // Suspended while the last count found most of the screen covered (a depth read empty, the camera through a wall
            // into the void: the screen one colour), until a count finds it under half again.
            fog.countSky = view::CoverSky() ? 1.0f : 0.0f;
            fog.sky[0] = g_skySuspended ? 0.0f : fog.countSky;
            // A closed map (RetailClosedMaps: a cavern, whose sky is never meant to be seen) covered at every angle: the
            // openings the cut makes in its ceiling as in its walls.
            const bool closed = view::ClosedMap();
            fog.sky[2] = closed ? 2.0f : 0.1392f;   // sin 8 degrees
            fog.sky[3] = closed ? 3.0f : 0.4226f;   // sin 25 degrees
            // Every 30 frames, the pixels the pass covers at full opacity counted (read a few frames later).
            fog.count = fogNow && (g_frames % 30) == 0;
            g_countWidth = frame.width, g_countHeight = frame.height;
            std::memcpy(g_lastDepthRange, depthRange, sizeof g_lastDepthRange);
            std::memcpy(g_lastLens, fog.lens, sizeof g_lastLens);

            VolumeTally tally;
            if (volumesNow) {
                std::memcpy(shared.record, record.f, sizeof shared.record);
                std::memcpy(shared.depthRange, depthRange, sizeof depthRange);
                shared.size[0] = fog.lens[2];
                shared.size[1] = fog.lens[3];
                std::memcpy(shared.projection, ::wxl::game::gxdevice::ApiProjection(draw::gx::Device()), sizeof shared.projection);
                const float seconds = static_cast<float>(static_cast<double>(GetTickCount64() % 3600000ull) / 1000.0);
                BuildVolumes(camera, seconds, tally);
            }

            const char* error = "";
            const bool ok = (fogNow || !g_draws.empty()) &&
                            g_gpu.Draw(g_device, depth, fogNow ? &fog : nullptr, g_draws.empty() ? nullptr : &shared, g_draws.data(),
                                       static_cast<uint32_t>(g_draws.size()), &error);
            if (volumeFogNow) {
                // After the height fog (the light a volume sends is fogged inside the march by the height fog in front of it).
                volume::Frame v;
                v.device = g_device;
                v.depth = depth;
                v.width = frame.width;
                v.height = frame.height;
                std::memcpy(v.depthRange, depthRange, sizeof depthRange);
                std::memcpy(v.lens, fog.lens, sizeof fog.lens);
                std::memcpy(v.window, fog.window, sizeof fog.window);
                std::memcpy(v.toWorld, fog.toWorld, sizeof fog.toWorld);
                v.record = &record;
                v.light = &state;
                v.camera[0] = camera.x, v.camera[1] = camera.y, v.camera[2] = camera.z;
                const FogScene sun = SceneOf(camera);
                std::memcpy(v.sunDir, sun.sunDir, sizeof v.sunDir);
                v.farClip = Info().m_farClip;
                volume::Draw(v);
            }
            if (!ok && (fogNow || !g_draws.empty())) {
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Warn("retail fog: the passes could not be drawn: {}", error);
                }
            }
            if (volumesNow)
                TellVolumes(tally);
            if (fogNow && ok && !g_firstCounts++)
                wxl::Log::Info("retail fog: the height fog drawn over the opaque world at the second liquid pass ({}x{}); the client's fog taken "
                               "off {} terrain passes, {} model and map object batches ({} kept their own fog) and {} opaque liquid passes this frame; {} "
                               "draws writing no depth kept the client's fog",
                               frame.width, frame.height, g_terrainRows, g_batchRows, g_batchKept, g_liquidPasses, g_depthlessDraws);
            if (fogNow && ok) {
                TellDepthless();
                CheckCovered(record, state, camera, frame.stage, frame.status);
                AfterPass();
            }
        }
    }

    namespace detail
    {
        IDirect3DDevice9* g_device = nullptr;

        /// The draws that wrote no depth while the client's fog was off (blended map object and model batches): told when
        /// their count changes, at most every ten seconds.
        void TellDepthless()
        {
            static uint32_t s_count = 0;
            static uint64_t s_last = 0;
            const uint64_t now = GetTickCount64();
            if (g_depthlessDraws == s_count || (s_last && now - s_last < 10000))
                return;
            s_count = g_depthlessDraws;
            s_last = now;
            wxl::Log::Info("retail fog: {} draws writing no depth before the pass kept the client's fog this frame (the pass sees the "
                           "depth behind them, not theirs)",
                           g_depthlessDraws);
        }

        /// After the pass is drawn: the draws after it take the retail fog through the client's own, all of them from here
        /// (mask 8), or each category in the mask while it draws (the interceptors below).
        void AfterPass()
        {
            g_lateArmed = true;
            g_snapNow.opaque = g_state.opaqueDistance;
            g_snapNow.farClip = Info().m_farClip;
            g_snapNow.worldFarClip = *reinterpret_cast<const float*>(::wxl::offsets::World::s_farClip);
            if (g_lateMask & 8u) {
                LateFog(true);
                if (g_late)
                    GiveFogBack();
            }
        }
    }

    void WorldRender(void* rawDevice)
    {
        auto* device = static_cast<IDirect3DDevice9*>(rawDevice);
        if (device && device != g_device) {
            g_gpu.Release();
            volume::DeviceChanged();
            wall::DeviceChanged();
            g_device = device;
        }
        // The client's own sky fog (what every draw we do not touch reads): aberrant, told once with the camera.
        {
            const DNFogInfo& own = Info().m_fog;
            const bool sane = std::isfinite(own.m_start) && std::isfinite(own.m_end) && std::isfinite(own.m_density) &&
                              own.m_end > own.m_start + 1.0f && own.m_end >= 10.0f;
            if (std::isfinite(own.m_end))
                g_minClientEnd = g_minClientEnd > 0.0f ? std::min(g_minClientEnd, own.m_end) : own.m_end;
            if (!sane && !g_clientFogBadTold) {
                g_clientFogBadTold = true;
                const C3Vector at = CameraPosition();
                const DayNight::DNInfo& info = Info();
                wxl::Log::Warn("retail fog: the client's own sky fog is aberrant at the frame's start: {}..{} rate {} colour {:08X} (interior {}..{}, "
                               "map object's {}..{} blended {}), far clip {}; camera ({:.1f}, {:.1f}, {:.1f}); ours handed on last frame: {}",
                               own.m_start, own.m_end, own.m_density, *reinterpret_cast<const uint32_t*>(&own.m_color), info.m_fogInterior.m_start,
                               info.m_fogInterior.m_end, info.m_fogGroup.m_start, info.m_fogGroup.m_end, info.m_interiorFogBlend, info.m_farClip,
                               at.x, at.y, at.z, g_late ? "still in place (not given back)" : "given back");
            }
        }
        // The view's end on retail maps (the scene's RetailViewDistance), before anything below returns.
        view::Update(g_installed && RetailServed());
        ++g_frames;
        g_lateArmed = false;
        g_heldThisFrame = false;
        g_snapLast = g_snapNow;
        g_snapNow = LateSnapshot{};
        g_snapNow.frame = g_frames;
        g_lastFrameDraws = g_frameDraws, g_lastFrameWorld = g_frameWorld, g_lastFrameModels = g_frameModels;
        g_frameDraws = g_frameWorld = g_frameModels = 0;
        LateFog(false);
        g_inWorld = true;
        g_cat = kCatWorld;
        ++g_escape.frames;
        g_active = false;
        g_drawn = false;
        g_chunks.clear();
        g_state.active = false;   // 1 again once this frame's pass is drawn
        g_terrainRows = g_batchRows = g_batchKept = g_liquidPasses = g_depthlessDraws = 0;
        g_frameNative = false;
        if (!g_heightOn || !g_installed || !g_setFog || !g_terrainFog)
            return;
        // A renderer that draws the GX stream itself (wxl.gxnative Available(): no IDirect3DDevice9, no wxl.scene depth): the
        // height fog is its native pass, the client's fog taken off the opaque world the same way.
        if (NativeNow()) {
            static int s_told = -1;
            if (s_told != (g_nativeOn ? 1 : 0)) {
                s_told = g_nativeOn ? 1 : 0;
                if (g_nativeOn)
                    wxl::Log::Info("retail fog: the GX stream is drawn by a renderer of its own (wxl.gxnative v{}): the height fog is its native "
                                   "pass {} (fog.spv beside the DLL) at the second liquid pass, over the window's depth; the fog wall, the _fogs.wdt "
                                   "volumetric fogs and the liquid fog volumes the sources of its volumetric fog (vfog_*.spv, RetailFogWallNative {}, "
                                   "RetailFogVolumesNative {}, wxl.gxnative v2 and more), their Direct3D 9 draws not made there (RetailFogNative on)",
                                   NativeNow()->ApiVersion(), kNativeProgram, wall::NativeMode(), volume::NativeMode());
                else
                    wxl::Log::Info("retail fog: the GX stream is drawn by a renderer of its own (wxl.gxnative) and RetailFogNative is off: the client's fog");
            }
            if (!g_nativeOn)
                return;
            if (!RetailServed()) {
                Tell(kNotRetail, "the world is not lit by a retail set of the retail tables (NativeLight): the client's fog");
                return;
            }
            const char* why = "";
            Reason reason = kViewerFog;
            if (!SkyFog(why, reason)) {
                Tell(reason, why);
                return;
            }
            g_frameNative = true;
            ++g_nativeTally.frames;
            g_active = true;
            return;
        }
        // The Direct3D 9 pass needs the extension's own programs (draw/OwnPrograms.hpp): none is built, the client's fog stays.
        if (!draw::programs::kBuilt)
            return;
        wxl::Scene* scene = SceneNow();
        if (!scene) {
            Tell(kNoScene, "wxl.scene is not published (wxl-modern-scene not installed): the client's fog, no fog volumes");
            return;
        }
        // The scene's status of the frame before (this frame's world pass has not drawn yet): ready, the depth comes.
        const WXL_SceneFrame frame = scene->Frame();
        if (frame.status != WXL_SCENE_STATUS_READY) {
            Tell(kSceneOff, "the scene's depth is not available (see wxl-modern-scene's lines: multisampling, no INTZ): the client's fog");
            return;
        }
        if (!RetailServed()) {
            Tell(kNotRetail, "the world is not lit by a retail set of the retail tables (NativeLight): the client's fog");
            return;
        }
        const char* why = "";
        Reason reason = kViewerFog;
        if (!SkyFog(why, reason)) {
            Tell(reason, why);
            return;
        }
        g_active = true;
    }

    void LiquidPass(int pass)
    {
        // The world's projection as the world is drawn (its own viewport), for the passes written after it.
        if (g_inWorld && g_worldProjectionFrame != g_frames && NativeNow()) {
            const NativeProjection p = ReadProjection();
            if (p.valid) {
                g_worldProjection = p;
                g_worldProjectionFrame = g_frames;
            }
        }
        if (pass == 1) {
            if (g_inWorld && !UnderwaterLiquid()) {
                if (const wxl::GxNative* gx = NativeNow(); gx && gx->ApiVersion() >= 3) {
                    const WXL_GxNativeFrame nf = gx->Frame();
                    const float shadowOp = g_frameStateFrame != ~0u ? g_frameState.shadowOpacity : 0.5f;
                    ao::Draw(*gx, nf.width, nf.height, shadowOp);
                }
            }
            Passes(true);
        }
    }

    void WorldRenderEnd(void*)
    {
        if (g_active && !g_drawn) {
            Tell(kNoPass, "a frame had no second liquid pass: its fog drawn at the end of the world, over the transparent things too");
            Passes(false);
        }
        if (g_swapped)
            SwapLiquidFog(false);
        LateFog(false);
        Wall("at the world's end (OnWorldRenderEnd), FFX::DoPass not seen this frame: with the world's view rows taken at OnWorldSceneEnd", false);
        g_inWorld = false;
        TellEscapes();
        if (g_nativeTally.frames)
            TellNative();
        g_active = false;
        g_drawn = true;
    }

    void DeviceLost()
    {
        g_gpu.ReleaseBlock();
        volume::DeviceLost();
        wall::DeviceLost();
    }

    void AliveDefault(std::string& out)
    {
        if (g_gpu.HasBlock()) {
            if (!out.empty())
                out += ", ";
            out += "the height fog's state block";
        }
        volume::AliveDefault(out);
        wall::AliveDefault(out);
    }
}
