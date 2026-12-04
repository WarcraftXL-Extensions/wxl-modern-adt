// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog as a native pass (wxl.gxnative; see RetailFog.hpp for the moment and the order): a renderer that draws the GX
// stream itself has no IDirect3DDevice9 and no wxl.scene depth; the height fog is asked of it as the program
// "wxl-modern-adt/fog" (shaders/native/fog.hlsl, fog.spv beside the DLL), with the window's depth (WXL_GX_NATIVE_READS_DEPTH), at
// the same moment as the Direct3D 9 pass. The client's fog is taken off the opaque world and given back after the pass the same
// way (its rows and DNInfo live in the client's memory and reach the renderer through the stream).

#include "fog/FogShared.hpp"

#include "draw/Gx.hpp"
#include "fog/RetailFogModel.hpp"
#include "fog/RetailFogPixel.hpp"
#include "fog/ViewDistance.hpp"
#include "fog/WorldDepth.hpp"

#include "wxl/Log.hpp"
#include "wxl/game/GxDevice.hpp"
#include "wxl/offsets/CGxDevice.hpp"

#include <windows.h>

#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog
{
    using namespace detail;

    namespace off = ::wxl::offsets;

    namespace
    {
        bool g_nativeTold = false;
        uint32_t g_nativeRefused = 0;   // the last refusal told (WXL_GX_NATIVE_*), 0 none
        uint32_t g_nativeRefusals = 0;
        bool g_worldDepthTold = false;
    }

    namespace detail
    {
        bool g_nativeOn = true;
        bool g_frameNative = false;
        NativeProjection g_sceneProjection;
        uint32_t g_sceneProjectionFrame = ~0u;
        NativeTally g_nativeTally;
        NativeProjection g_worldProjection;
        uint32_t g_worldProjectionFrame = ~0u;

        const wxl::GxNative* NativeNow()
        {
            static const wxl::Service<wxl::GxNative> native;
            const wxl::GxNative* gx = native.Get();
            return gx && gx->Available() ? gx : nullptr;
        }

        NativeProjection ReadProjection()
        {
            NativeProjection p;
            const void* device = draw::gx::Device();
            if (!device)
                return p;
            namespace fields = off::CGxDevice::fields;
            const float* m = ::wxl::game::gxdevice::ApiProjection(device);
            const float zMin = ::wxl::game::gxdevice::Field<float>(device, fields::m_viewport_m_z_m_l);
            const float zMax = ::wxl::game::gxdevice::Field<float>(device, fields::m_viewport_m_z_m_h);
            for (int i = 0; i < 16; ++i)
                if (!std::isfinite(m[i]))
                    return p;
            // wxl-modern-scene's ProjectionFromMatrix: a perspective projection (w = z), 0 < near < far.
            if (!std::isfinite(zMin) || !std::isfinite(zMax) || !(zMax > zMin) || std::fabs(m[11] - 1.0f) > 1.0e-3f || !(m[0] > 0.0f) ||
                !(m[5] > 0.0f) || !(m[10] > 1.0f) || !(m[14] < 0.0f))
                return p;
            p.zMin = zMin, p.zMax = zMax;
            p.depthRange[0] = zMin;
            p.depthRange[1] = 1.0f / (zMax - zMin);
            p.depthRange[2] = m[14];
            p.depthRange[3] = m[10];
            p.lens[0] = m[0];
            p.lens[1] = m[5];
            // The viewport as fractions of the window, y up; the target is y down (Runtime::CaptureProjection).
            const float x0 = ::wxl::game::gxdevice::Field<float>(device, fields::m_viewport_m_x_m_l);
            const float x1 = ::wxl::game::gxdevice::Field<float>(device, fields::m_viewport_m_x_m_h);
            const float y0 = ::wxl::game::gxdevice::Field<float>(device, fields::m_viewport_m_y_m_l);
            const float y1 = ::wxl::game::gxdevice::Field<float>(device, fields::m_viewport_m_y_m_h);
            const float u0 = x0, v0 = 1.0f - y1, u1 = x1, v1 = 1.0f - y0;
            if (u1 > u0 && v1 > v0 && u0 >= -0.01f && v0 >= -0.01f && u1 <= 1.01f && v1 <= 1.01f)
                p.u0 = u0, p.v0 = v0, p.u1 = u1, p.v1 = v1;
            p.window[0] = p.u0;
            p.window[1] = p.v0;
            p.window[2] = 1.0f / (p.u1 - p.u0);
            p.window[3] = 1.0f / (p.v1 - p.v0);
            p.valid = true;
            return p;
        }

        /// `p` (read after the world's viewport was put back) given the world's depth range and viewport: the
        /// renderer's frame block of this frame (wxl.gxnative v3 GetScene: where CGWorldFrame::OnWorldRender sets them) when
        /// there is one; else this frame's liquid pass's when there was one, else the device's zMin and the client's far depth
        /// of the world (0x00ADEEE4). Told once, and again when the source changes.
        NativeProjection WorldDepthOf(NativeProjection p, const char* where)
        {
            if (!p.valid)
                return p;
            const float deviceMin = p.zMin, deviceMax = p.zMax;
            const char* how = "";
            const wxl::GxNative* gx = NativeNow();
            WXL_GxNativeScene scene;
            std::memset(&scene, 0, sizeof scene);
            float zMin = 0.0f, zMax = 0.0f, uv[4] = {};
            if (gx && gx->ApiVersion() >= 3)
                scene = gx->Scene();
            if (scene.world && world_depth::RangeOfBlock(scene.viewport, zMin, zMax, uv)) {
                p.zMin = zMin, p.zMax = zMax;
                if (uv[2] > uv[0] && uv[3] > uv[1]) {
                    p.u0 = uv[0], p.v0 = uv[1], p.u1 = uv[2], p.v1 = uv[3];
                    p.window[0] = p.u0;
                    p.window[1] = p.v0;
                    p.window[2] = 1.0f / (p.u1 - p.u0);
                    p.window[3] = 1.0f / (p.v1 - p.v0);
                }
                how = "the renderer's frame block (wxl.gxnative v3)";
            } else if (g_worldProjectionFrame == g_frames && g_worldProjection.valid) {
                p.zMin = g_worldProjection.zMin, p.zMax = g_worldProjection.zMax;
                p.u0 = g_worldProjection.u0, p.v0 = g_worldProjection.v0, p.u1 = g_worldProjection.u1, p.v1 = g_worldProjection.v1;
                std::memcpy(p.window, g_worldProjection.window, sizeof p.window);
                how = "this frame's liquid pass's";
            } else {
                const float worldMax = *reinterpret_cast<const float*>(world_depth::kWorldZMaxAddress);
                zMin = p.zMin, zMax = p.zMax;
                if (!world_depth::WorldRange(p.zMin, worldMax, zMin, zMax)) {
                    how = "none (the client's far depth of the world makes no range): the device's";
                } else {
                    p.zMin = zMin, p.zMax = zMax;
                    how = "the device's zMin and the client's far depth of the world (0x00ADEEE4)";
                }
            }
            p.depthRange[0] = p.zMin;
            p.depthRange[1] = 1.0f / (p.zMax - p.zMin);
            static const char* s_how = nullptr;
            static uint32_t s_changes = 0;
            if (!g_worldDepthTold || (s_how != how && s_changes < 8)) {
                s_changes += g_worldDepthTold ? 1u : 0u;
                g_worldDepthTold = true;
                s_how = how;
                const float projA = p.depthRange[2], projB = p.depthRange[3];
                const float rawFar = world_depth::RawOf(800.0f, p.zMin, p.zMax, projA, projB);
                wxl::Log::Info("retail fog (native): the window's depth read {} with the world's depth range {:.3f}..{:.3f} ({}), the device's "
                               "there {:.3f}..{:.3f} (CGWorldFrame::OnWorldRender put the outer viewport back); projA {:.4f} projB {:.6f} xScale "
                               "{:.4f} yScale {:.4f}, viewport {:.3f} {:.3f} {:.3f} {:.3f}; a point 800 yards away reads {:.1f} yards with "
                               "the world's range, {:.2f} with the device's",
                               where, p.zMin, p.zMax, how, deviceMin, deviceMax, projA, projB, p.lens[0], p.lens[1], p.u0, p.v0, p.u1, p.v1,
                               world_depth::ViewDepth(rawFar, p.zMin, p.zMax, projA, projB, 1.0e9f),
                               world_depth::ViewDepth(rawFar, deviceMin, deviceMax, projA, projB, 1.0e9f));
            }
            return p;
        }

        /// The height fog as the native pass "wxl-modern-adt/fog", in place of the Direct3D 9 pass under a renderer
        /// of the GX stream: at the second liquid pass with the device's camera (`atLiquid`), else at the world's end with the
        /// view and projection taken at OnWorldSceneEnd. No fog volumes, no volumetric fog, no count of the cover: those are
        /// Direct3D 9 draws.
        void PassNative(bool atLiquid)
        {
            if (!g_active || g_drawn)
                return;
            g_drawn = true;
            GiveFogBack();
            const wxl::GxNative* gx = NativeNow();
            if (!gx) {
                Tell(kGpu, "the native pass is no longer available this frame (wxl.gxnative Available() 0): the opaque world unfogged");
                return;
            }
            WXL_LightState state{};
            const C3Vector camera = CameraPosition();
            if (!CameraState(state, camera))
                return;
            // The view and the projection of the world: on the device at the liquid pass; at the world's end, those of
            // OnWorldSceneEnd (CGWorldFrame::RenderWorld has put back the ones it found on entry).
            PixelFrame px;
            NativeProjection projection;
            float toWorld[3][4] = {};
            bool rows = false;
            if (atLiquid) {
                float toView[3][4];
                rows = ViewRows(toView, toWorld);
                projection = ReadProjection();
            } else if (g_sceneRowsFrame == g_frames && g_sceneProjectionFrame == g_frames) {
                std::memcpy(toWorld, g_sceneToWorld, sizeof toWorld);
                rows = true;
                projection = WorldDepthOf(g_sceneProjection, "by the height fog at the world's end");
            }
            if (!rows || !projection.valid) {
                ++g_nativeTally.noProjection;
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Warn("retail fog (native): pass {} not written: the world's {} not readable {} (frame {}): the opaque world unfogged",
                                   kNativeProgram, !rows ? "view" : "projection", atLiquid ? "at the second liquid pass" : "at the world's end",
                                   g_frames);
                }
                return;
            }
            std::memcpy(px.depthRange, projection.depthRange, sizeof px.depthRange);
            px.lens[0] = projection.lens[0];
            px.lens[1] = projection.lens[1];
            std::memcpy(px.window, projection.window, sizeof px.window);
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    px.toWorld[r][c] = toWorld[r][c];

            RecordNotes notes;
            const FogRecord record = RecordOf(state, SceneOf(camera), &notes);
            g_record = record;
            g_recordFrame = g_frames;
            uint32_t servedParams = 0;
            RetailServed(&servedParams);
            PublishFrame(record, state, notes, servedParams, camera);
            bool finite = true;
            for (const auto& row : record.f)
                for (float x : row)
                    finite = finite && !std::isnan(x);
            if (!finite) {
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Warn("retail fog (native): a record with a value not a number (LightParams {}): its pass left out", state.paramsId);
                }
                return;
            }
            // The sky near the horizon covered by the view's end colour as the Direct3D 9 pass does (no count here: never
            // suspended), a closed map at every angle.
            const bool closed = view::ClosedMap();
            px.sky[0] = view::CoverSky() ? 1.0f : 0.0f;
            px.sky[2] = closed ? 2.0f : 0.1392f;   // sin 8 degrees
            px.sky[3] = closed ? 3.0f : 0.4226f;   // sin 25 degrees

            const FogParams params = MakeFogParams(record, px);
            WXL_GxNativePass pass = wxl::GxNative::Make(kNativeProgram, &params, sizeof params);
            pass.flags = WXL_GX_NATIVE_READS_DEPTH | WXL_GX_NATIVE_BLEND;
            const uint32_t result = gx->Pass(pass);
            if (result != WXL_GX_NATIVE_OK) {
                ++g_nativeTally.refused;
                ++g_nativeRefusals;
                if (result != g_nativeRefused) {
                    g_nativeRefused = result;
                    const char* why = gx->LastError();
                    wxl::Log::Warn("retail fog (native): pass {} not written ({}: {}; {} refusal(s) so far): the opaque world unfogged this frame",
                                   kNativeProgram, result, why && *why ? why : "no reason given", g_nativeRefusals);
                }
                return;
            }
            g_nativeRefused = 0;
            ++g_nativeTally.written;
            ++(atLiquid ? g_nativeTally.atLiquid : g_nativeTally.atEnd);
            if (!g_nativeTold) {
                g_nativeTold = true;
                const WXL_GxNativeFrame frame = gx->Frame();
                wxl::Log::Info("retail fog: native pass {} (wxl.gxnative, abi {}) written {} on the {}x{} back buffer (frame {}), the window's depth "
                               "read, blended by its alpha; LightParams {} (Light {}), style {}; main density {:.5f}, height density {:.5f}, "
                               "start {:.1f}, height plane {:.1f} scaler {:.5f}; projection zMin {:.3f} zMax {:.3f} projA {:.4f} projB {:.6f} "
                               "xScale {:.4f} yScale {:.4f}, viewport {:.3f} {:.3f} {:.3f} {:.3f}; the opaque distance {:.0f} yd",
                               kNativeProgram, frame.abi, atLiquid ? "at the second liquid pass (the opaque world drawn, nothing transparent)" : "at the world's end",
                               frame.width, frame.height, frame.frame, state.paramsId, state.lightId, styles::Current(), record.f[0][2],
                               record.f[4][0], record.f[0][0], state.fogHeight, record.f[3][3], projection.zMin, projection.zMax,
                               projection.depthRange[2], projection.depthRange[3], projection.lens[0], projection.lens[1], projection.u0,
                               projection.v0, projection.u1, projection.v1, g_state.opaqueDistance);
            }
            TellDepthless();
            AfterPass();
        }

        /// The last minute's native passes (from OnWorldRenderEnd).
        void TellNative()
        {
            const uint64_t now = GetTickCount64();
            if (!g_nativeTally.since)
                g_nativeTally.since = now;
            if (now - g_nativeTally.since < 60000)
                return;
            const NativeTally t = g_nativeTally;
            g_nativeTally = {};
            g_nativeTally.since = now;
            if (!t.frames)
                return;
            wxl::Log::Info("retail fog (native): the last minute: {} frames fogged by the native pass {}, {} written ({} at the second liquid pass, "
                           "{} at the world's end), {} refused, {} without the world's view or projection; style {}; its GPU time in the "
                           "renderer's log (\"by program: {}\")",
                           t.frames, kNativeProgram, t.written, t.atLiquid, t.atEnd, t.refused, t.noProjection, styles::Current(), kNativeProgram);
        }
    }
}
