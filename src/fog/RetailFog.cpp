// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's fog on retail maps (see RetailFog.hpp for the moment and the order, RetailFogModel.hpp for the
// formulas and their sources).

#include "fog/RetailFog.hpp"
#include "DeviceRelease.hpp"

#include "api/GxNative.hpp"
#include "bind/Liquids.hpp"
#include "draw/ClientTexture.hpp"
#include "draw/Gx.hpp"
#include "draw/OwnPrograms.hpp"
#include "fog/FogDevice.hpp"
#include "fog/FogStyleFile.hpp"
#include "fog/FogWall.hpp"
#include "fog/RetailFogModel.hpp"
#include "fog/RetailFogPixel.hpp"
#include "fog/ViewDistance.hpp"
#include "fog/VolumeFog.hpp"
#include "fog/WorldDepth.hpp"
#include "gen/Types.gen.hpp"
#include "limits/LiquidInstances.hpp"
#include "ao/NativeAo.hpp"
#include "water/RetailWater.hpp"
#include "water/WaterModel.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Light.hpp"
#include "wxl/Scene.hpp"
#include "wxl/Intercept.hpp"
#include "wxl/Log.hpp"
#include "wxl/game/GxDevice.hpp"
#include "wxl/offsets/CGxDeviceD3d.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CShaderEffect.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <d3d9.h>
#include <windows.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wxl_modern_adt::fog
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace off = ::wxl::offsets;

        // DayNight's override fog (DayNight::SetOverrideFog 0x007ED870): UpdateFog (0x007F16F0) takes the override's fog
        // instead of the light's while this is not 0.
        constexpr uintptr_t kOverrideFog = off::s_fogOverride;
        // The terrain's fog row: c12 of CMapRenderChunk::s_vertexShaderConsts (InitializeVertexShaderConstants 0x007CFBE0
        // writes it at 0x00D25160 from DNInfo::m_fog: -s_fogMul / (end - start), end / (end - start), rate, 0).
        constexpr uintptr_t kTerrainFogRow = off::CMapRenderChunk::s_vertexShaderConsts + 12 * 16;
        // The fog row that makes fog = min(pow(max(z * 0 + 1, 0), 1), 1) = 1: CShaderEffect::SetFogEnabled (0x00873390)
        // sends this very row when fog is off.
        constexpr float kNeutralRow[4] = {0.0f, 1.0f, 1.0f, 0.0f};
        // The sky's fog while the opaque liquids draw (liquid pass 0): a ramp from 200000 to 300000 yards, 1 everywhere.
        constexpr float kFarStart = 200000.0f, kFarEnd = 300000.0f;

        constexpr uint32_t kMaxChunks = 4096;
        constexpr uint32_t kMaxVolumes = 128;
        constexpr uint32_t kMaxVertices = 64 * 6 * 128;

        bool g_heightOn = true;
        bool g_volumesOn = true;
        bool g_lateOn = false;
        /// Which draws after the pass take the late fog (RetailFogLateDrawsMask): 1 the second liquid pass, 2 the models'
        /// CM2Scene::Draw(1), 4 weather, 8 everything else after the pass (then the fog stays from the pass to the end).
        uint32_t g_lateMask = 15;
        bool g_lateArmed = false;   // this frame's pass drawn: a category in the mask may take the late fog
        bool g_installed = false;

        IDirect3DDevice9* g_device = nullptr;
        device::FogDevice g_gpu;

        /// This frame: the client's fog is taken off the opaque world (active), and whether the pass has run.
        bool g_active = false;
        bool g_drawn = false;
        uint32_t g_frames = 0;
        uint32_t g_terrainRows = 0, g_batchRows = 0, g_batchKept = 0, g_liquidPasses = 0;
        uint32_t g_firstCounts = 0;

        /// The chunks the client prepared to draw this frame (CMapChunk::RenderPrep), for their fog volumes.
        std::vector<CMapChunk*> g_chunks;
        std::vector<VolumeVertex> g_scratch;
        std::vector<device::VolumeVertex> g_vertices;
        std::vector<device::VolumeDraw> g_draws;

        wxl::Interception g_setFog, g_terrainFog, g_flushBefore, g_flushAfter, g_renderPrep, g_release, g_fogEnabled;
        wxl::Interception g_m2Before, g_m2After, g_weatherBefore, g_weatherAfter;

        /// What the client is drawing (for the count of the draws the retail fog does not reach). CGWorldFrame::OnWorldRender
        /// (0x004F8EA0), above water: CWorldScene::Render (terrain, map objects, sky, liquid pass 0), CM2Scene::Draw(0),
        /// detail doodads, CM2Scene::Draw(2), then 0x00790A80: liquid pass 1 (Liquid::CRenderer::Flush 0x008A2240, where
        /// OnLiquidRender, so the retail pass, comes first), the ripples, weather (0x0077F030), the barriers, CM2Scene::Draw(1).
        enum Category : uint32_t { kCatWorld, kCatM2Pass0, kCatM2Pass1, kCatM2Pass2, kCatLiquid0, kCatLiquid1, kCatWeather, kCatCount };
        constexpr const char* kCatNames[kCatCount] = {"terrain, map objects and the rest", "models (CM2Scene::Draw 0)", "models (CM2Scene::Draw 1)",
                                                      "models (CM2Scene::Draw 2)", "liquids (pass 0)", "liquids (pass 1)", "weather"};
        Category g_cat = kCatWorld;
        bool g_inWorld = false;
        /// Per category, the minute's draws: before the pass writing depth (the pass fogs them), before it writing none (the
        /// retail ramp or the client's fog kept, or no fog), after it (the client's fog only, or ours when g_lateOn).
        struct EscapeTally
        {
            uint32_t depth[kCatCount] = {}, depthlessOurs[kCatCount] = {}, depthlessClient[kCatCount] = {}, depthlessNone[kCatCount] = {};
            uint32_t after[kCatCount] = {}, afterNone[kCatCount] = {};
            uint32_t unfoggedBlend[12] = {};   // the unfogged draws after the pass, by EGxBlend, fogged by RetailFogUnfoggedDraws
            uint32_t frames = 0, lateFrames = 0;
            /// Outside the world (from OnWorldRenderEnd to the next OnWorldRender: the interface, its model scenes, the
            /// portraits): the draws, those that met the sky fog still ours, those whose fog row was ours or neutral.
            uint32_t outside = 0, outsideLate = 0, outsideRows = 0;
            uint64_t since = 0;
        };
        EscapeTally g_escape;

        /// The draws after the pass (the second liquid pass, the ripples, weather, CM2Scene::Draw(1): the blended models,
        /// the models fading between levels of detail among them) read the client's sky fog (DNInfo::m_fog: SetFogParams for
        /// models, Liquid::CClientEnv::SetupFogAndLight for liquids) when they draw: while they do, it is the retail fog as
        /// the client's ramp draws it (start 0, end 64 s_fogMul / k, rate 64: within 0.2 of exp(-k z) at 5 e-folds, k the
        /// published density, the colour the retail one at the opaque distance; a chosen approximation as for the depthless draws).
        DNFogInfo g_lateSaved{};
        bool g_late = false;

        /// The late phase of a frame, kept for the line told when RetailFogLateDraws or its mask is turned off in play (the
        /// moment the user sees the screen all one colour): what was handed to the client and what its draws did with it.
        struct LateSnapshot
        {
            uint32_t frame = 0;
            bool swapped = false;
            DNFogInfo ours{}, client{};
            float k = 0.0f, opaque = 0.0f, farClip = 0.0f, worldFarClip = 0.0f;
            uint32_t draws[kCatCount] = {}, unfogged[kCatCount] = {}, depthWriting[kCatCount] = {};
            uint32_t blends[12] = {};
            uint32_t setFogCalls = 0;
            float setFogMinStart = 0.0f, setFogMinEnd = 0.0f, setFogMaxEnd = 0.0f, setFogMaxRate = 0.0f;
        };
        LateSnapshot g_snapNow, g_snapLast;

        /// The fog we hand the client, watched each frame: the ramp's k (from the opaque distance), the sky fog we put in
        /// DNInfo::m_fog, the client's own. Aberrant (not finite, an end at or under its start, under 10 yards, a k past 0.3:
        /// opaque nearer than 10 yards) is never handed on and told once with everything; the minute's extremes told.
        bool g_fogBadTold = false, g_clientFogBadTold = false;
        float g_minOpaque = 0.0f, g_maxK = 0.0f, g_minLateEnd = 0.0f, g_minClientEnd = 0.0f;
        uint32_t g_rampRefused = 0, g_lateRefused = 0;

        bool SaneRow(const float (&row)[4])
        {
            for (float x : row)
                if (!std::isfinite(x))
                    return false;
            const float k = -row[0] * row[2];   // the ramp's k: (-k / 64) * 64
            return row[1] == 1.0f && k > 0.0f && k <= 0.3f;
        }

        /// What the models' and map objects' fog row (vertex c30, sent by CShaderEffect::SetFogEnabled 0x00873390) holds:
        /// the sky's taken off (neutral), a fog of its own, or no fog (the material is unfogged).
        enum class Row30 { Other, Neutral, Off };
        Row30 g_row30 = Row30::Other;
        /// A draw that writes no depth leaves the depth behind it in the scene's buffer: the pass fogs that pixel by the
        /// depth behind (or, over the cleared depth, not at all), so such a draw keeps the client's fog (its row put back for
        /// the draw: CGxDeviceD3d::Draw 0x006A3620 sends the cached rows in IStateSync before it draws).
        using DrawFn = void(__fastcall*)(void* self, void* edx, void* batch, int32_t indexed);
        void __fastcall DrawDetour(void* self, void* edx, void* batch, int32_t indexed);
        wxl::Hook<DrawFn> g_draw;
        uint32_t g_depthlessDraws = 0;

        /// The fog of the last frame drawn: what the draws after the pass and the logs read.
        struct FrameFog
        {
            bool active = false;           ///< the retail fog was drawn in the last frame (else the client's fog is the world's)
            uint32_t frame = 0;            ///< counts the frames the retail fog was drawn
            uint32_t paramsId = 0;         ///< the LightParams set its LightData came from
            float opaqueDistance = 0.0f;   ///< yards along the ground, at the camera's height, past which less than 5% of the scene is left
            float density = 0.0f;          ///< ln(20) / opaqueDistance
            float farClip = 0.0f;          ///< the client's far clip, in yards
            bool colourValid = false;      ///< colour is this frame's (a sane ramp was made from the fog)
            float colour[3] = {};          ///< the retail fog's colour at the opaque distance along the view
        };
        FrameFog g_state;

        /// The opaque liquids' fog, kept while liquid pass 0 draws with the sky's pushed away.
        DNFogInfo g_savedFog{}, g_savedInterior{};
        bool g_swapped = false;

        enum Reason : uint32_t
        {
            kNoScene, kSceneOff, kSizes, kNoLight, kNotRetail, kOverride, kViewerFog, kInterior, kGpu, kNoPass, kNoTexture, kReasons
        };
        bool g_told[kReasons] = {};

        /// The last light state at the camera on this map (RetailFogHoldLight): held while wxl.light has none (outside every
        /// Light of a map without a global one, as Quillgrave past its lights), instead of no fog at all.
        bool g_holdOn = true;
        /// FogHeightCoefficients all 0 read as the line (RetailFogLinearHeightCurve; FogScene::linearHeightCurve).
        bool g_linearCurve = true;
        WXL_LightState g_heldState{};
        int32_t g_heldMap = -1;
        bool g_heldThisFrame = false;
        /// This frame's record, for the fog wall's colour (valid while g_recordFrame is this frame).
        FogRecord g_record{};
        uint32_t g_recordFrame = ~0u;
        /// The world's view rows, taken where the world's camera is still on the device (FFX::DoPass, OnWorldSceneEnd): after
        /// CGWorldFrame::OnWorldRender, CGWorldFrame::RenderWorld (0x004FAF90) puts back the projection and the view it found
        /// on entry (saved from the device at its start, set again through the device's vtable +0xA0 and +0xA4,
        /// XformSetProjection 0x00689040 and XformSetView 0x00689050), before the core's OnWorldRenderEnd: not the world's.
        float g_sceneToWorld[3][4] = {};
        /// Their inverse, world axes to view space (the native wall's history).
        float g_sceneToView[3][4] = {};
        uint32_t g_sceneRowsFrame = ~0u;
        /// The light state at the camera of the frame (CameraState), for the native wall's sun.
        WXL_LightState g_frameState{};
        uint32_t g_frameStateFrame = ~0u;

        // --- The native pass (wxl.gxnative): a renderer that draws the GX stream itself has no IDirect3DDevice9
        // and no wxl.scene depth; the height fog is asked of it as the program "wxl-modern-adt/fog" (shaders/native/fog.hlsl,
        // fog.spv beside the DLL), with the window's depth (WXL_GXNATIVE_READS_DEPTH), at the same moment as the Direct3D 9
        // pass. The client's fog taken off the opaque world and given back after the pass the same way (its rows and DNInfo
        // live in the client's memory and reach the renderer through the stream).

        /// RetailFogNative: the height fog as a native pass under such a renderer. Off: the client's fog there.
        bool g_nativeOn = true;
        /// This frame's world is fogged by the native pass (chosen at OnWorldRender).
        bool g_frameNative = false;

        /// The world's projection and viewport in SceneApi.h's terms, read from the client's device (CGxDevice::m_projNative,
        /// the matrix handed to the renderer, and m_viewport), as wxl-modern-scene's Runtime::CaptureProjection reads them.
        struct NativeProjection
        {
            bool valid = false;
            float depthRange[4] = {};   ///< zMin, 1 / (zMax - zMin), projA, projB
            float lens[2] = {};
            float window[4] = {0.0f, 0.0f, 1.0f, 1.0f};
            float zMin = 0.0f, zMax = 1.0f, u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
        };
        /// The one taken at OnWorldSceneEnd, for a pass at the world's end (after it, CGWorldFrame::RenderWorld 0x004FAF90 has
        /// put back the projection it found on entry).
        NativeProjection g_sceneProjection;
        uint32_t g_sceneProjectionFrame = ~0u;

        /// The last minute's native passes, told once a minute; the first written and every new refusal told at once.
        struct NativeTally
        {
            uint32_t written = 0, atLiquid = 0, atEnd = 0, refused = 0, noProjection = 0, frames = 0;
            uint64_t since = 0;
        };
        NativeTally g_nativeTally;
        bool g_nativeTold = false;
        uint32_t g_nativeRefused = 0;   // the last refusal told (WXL_GXNATIVE_*), 0 none
        uint32_t g_nativeRefusals = 0;
        constexpr const char* kNativeProgram = "wxl-modern-adt/fog";

        const GxNative* NativeNow()
        {
            static const wxl::Service<GxNative> native;
            const GxNative* gx = native.Get();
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

        /// The world's projection as the world was drawn: read at a liquid pass, inside CGWorldFrame::OnWorldRender's
        /// own viewport (its depth range 0..0.94: fog/WorldDepth.hpp). FFX::DoPass and OnWorldSceneEnd come after the client
        /// put the outer viewport back (0..1): a native pass written there reads the window's depth with the world's range.
        NativeProjection g_worldProjection;
        uint32_t g_worldProjectionFrame = ~0u;
        bool g_worldDepthTold = false;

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
            const GxNative* gx = NativeNow();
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
        /// The frame whose wall is drawn (once a frame: at FFX::DoPass, else at the world's end).
        uint32_t g_wallFrame = ~0u;
        /// FFX::DoPass (0x008C1010, cdecl, no arguments): the client's full-screen effects (the glow), the last call of
        /// CGWorldFrame::OnWorldRender (0x004F9281), after everything of the world is drawn (the water at 0x004F9170, the
        /// transparent models, the weather, the particles) and while its camera is still on the device. The wall is drawn just
        /// before it, as the newer client fogs before its post-processing. Also called by CSimpleModelFFX::Render (0x004E6190)
        /// for the interface's model frames: only the call inside the world draws the wall.
        using FfxDoPassFn = void(__cdecl*)();
        void __cdecl FfxDoPassDetour();
        wxl::Hook<FfxDoPassFn> g_ffx;
        int32_t MapId() { return *reinterpret_cast<const int32_t*>(::wxl::offsets::s_mapId); }
        void Tell(Reason reason, const char* why)
        {
            if (g_told[reason])
                return;
            g_told[reason] = true;
            wxl::Log::Info("retail fog: {}", why);
        }

        DayNight::DNInfo& Info() { return *reinterpret_cast<DayNight::DNInfo*>(off::DayNight::g_dnInfo); }

        bool Near(float a, float b) { return std::fabs(a - b) <= 1.0e-3f * std::max(1.0f, std::fabs(b)); }
        bool SameFog(const DNFogInfo& a, const DNFogInfo& b)
        {
            return Near(a.m_start, b.m_start) && Near(a.m_end, b.m_end) && Near(a.m_density, b.m_density);
        }

        wxl::Scene* SceneNow()
        {
            static const wxl::Service<wxl::Scene> scene;
            return scene.Get();
        }

        const wxl::Light* LightNow()
        {
            static const wxl::Service<wxl::Light> light;
            return light.Get();
        }

        /// Whether wxl.light has a state at the camera (the world is lit by the retail tables), and its LightParams set.
        bool RetailServed(uint32_t* paramsId = nullptr)
        {
            const wxl::Light* service = LightNow();
            WXL_LightState state{};
            if (!service || !service->Table()->Current || !service->Table()->Current(&state) || !state.valid)
                return false;
            if (paramsId)
                *paramsId = state.paramsId;
            return true;
        }

        /// Whether the client's fog this frame is the sky's: what UpdateFog (0x007F16F0) makes from the light's bands when no
        /// override, no liquid around the camera and no map object's fog changes it (end = min(band end, far clip), start =
        /// end * start fraction, rate = the band rate; the interior fog the same).
        /// Liquid::GetUnderwaterDarkenInfo (0x00780620, cdecl (float* depth)): the liquid type the camera is under, 0 when none
        /// (DayNight::UpdateFog 0x007F16F0 calls it with 0 and then takes the liquid's fog).
        int32_t UnderwaterLiquid() { return reinterpret_cast<int32_t(__cdecl*)(float*)>(off::World::SceneCamLiquidStatus)(nullptr); }

        std::string FogText(const DNFogInfo& f)
        {
            char text[96];
            std::snprintf(text, sizeof text, "%.1f..%.1f rate %.2f colour %08X", f.m_start, f.m_end, f.m_density,
                          *reinterpret_cast<const uint32_t*>(&f.m_color));
            return text;
        }

        /// Whether the retail fog draws this frame. The client's fog of the camera is the sky's, or a map object's fog
        /// (DayNight::UpdateFog: inside a group of a map object with fogs, Liquid::QueryViewerFogAndPortalDist answers its MFOG,
        /// BuildUnderwaterFogFromMFOG 0x007ED1B0 makes DNInfo::m_fogGroup of it and m_fog and m_fogInterior become the sky's fog
        /// moved toward it by m_interiorFogBlend): the retail sky's fog is drawn in both, as retail fogs the outside seen from
        /// an inside; the client's fog, whichever it is, is taken off the opaque world. Not under a liquid, not under a
        /// scripted fog: their fog is the client's.
        bool SkyFog(const char*& why, Reason& reason)
        {
            const DayNight::DNInfo& info = Info();
            if (*reinterpret_cast<const int32_t*>(kOverrideFog)) {
                why = "a scripted fog (DayNight::SetOverrideFog) is on: the client's fog";
                reason = kOverride;
                return false;
            }
            if (const int32_t liquid = UnderwaterLiquid()) {
                static char text[96];
                std::snprintf(text, sizeof text, "the camera is under a liquid (type %d): the client's liquid fog", liquid);
                why = text;
                reason = kViewerFog;
                return false;
            }
            const DayNight::CurrentLight& bands = info.m_bands;
            const float end = std::min(bands.m_fogEnd, info.m_farClip);
            const bool sky = Near(info.m_fog.m_end, end) && Near(info.m_fog.m_start, end * bands.m_fogStartMul) &&
                             Near(info.m_fog.m_density, bands.m_fogRate) && SameFog(info.m_fog, info.m_fogInterior);
            // Told when the camera goes from one to the other, with the client's numbers.
            static int s_state = -1;
            if (s_state != (sky ? 1 : 0)) {
                s_state = sky ? 1 : 0;
                wxl::Log::Info("retail fog: the camera's fog is {}: client fog {} (interior {}, map object's {} blended {:.2f}); the sky's "
                               "bands {:.1f}..{:.1f} rate {:.2f}; the retail sky fog drawn, the client's taken off the opaque world",
                               sky ? "the sky's" : "a map object's (inside a group with fogs)", FogText(info.m_fog), FogText(info.m_fogInterior),
                               FogText(info.m_fogGroup), info.m_interiorFogBlend, end * bands.m_fogStartMul, end, bands.m_fogRate);
            }
            return true;
        }
        // --- The client's fog taken off the opaque world ---

        void SetRow(uintptr_t at) { std::memcpy(reinterpret_cast<void*>(at), kNeutralRow, sizeof kNeutralRow); }

        /// CShaderEffect::SetFogParams (cdecl: start, end, rate, CImVector* colour), after it ran: its row is the sky's fog of
        /// a model or map object batch; while the opaque world draws, (0, 1, 1, 0). A batch with another fog (a map object's
        /// own, a model lit for an interior) keeps it.
        void AfterSetFog(float start, float end, float rate)
        {
            if (g_inWorld && g_drawn) {
                LateSnapshot& s = g_snapNow;
                if (!s.setFogCalls++) {
                    s.setFogMinStart = start, s.setFogMinEnd = s.setFogMaxEnd = end, s.setFogMaxRate = rate;
                } else {
                    s.setFogMinStart = std::min(s.setFogMinStart, start);
                    s.setFogMinEnd = std::min(s.setFogMinEnd, end);
                    s.setFogMaxEnd = std::max(s.setFogMaxEnd, end);
                    s.setFogMaxRate = std::max(s.setFogMaxRate, rate);
                }
            }
            if (!g_active || g_drawn || !*reinterpret_cast<const int32_t*>(off::CShaderEffect::s_enableShaders))
                return;
            const DNFogInfo& sky = Info().m_fog;
            if (Near(start, sky.m_start) && Near(end, sky.m_end) && Near(rate, sky.m_density)) {
                SetRow(off::CShaderEffect::s_fogParams);
                ++g_batchRows;
            } else {
                ++g_batchKept;
            }
        }

        /// The opaque liquids (liquid pass 0) read the sky's fog when they draw (Liquid::CClientEnv::SetupFogAndLight
        /// 0x007D4F40: CM2Lighting::SetFog from DNInfo::m_fog or m_fogInterior): pushed past the far clip for that pass only.
        void SwapLiquidFog(bool on)
        {
            DayNight::DNInfo& info = Info();
            if (on && g_active && !g_drawn && !g_swapped) {
                g_savedFog = info.m_fog;
                g_savedInterior = info.m_fogInterior;
                info.m_fog.m_start = info.m_fogInterior.m_start = kFarStart;
                info.m_fog.m_end = info.m_fogInterior.m_end = kFarEnd;
                g_swapped = true;
                ++g_liquidPasses;
            } else if (!on && g_swapped) {
                info.m_fog = g_savedFog;
                info.m_fogInterior = g_savedInterior;
                g_swapped = false;
            }
        }

        /// The sky's fog row as SetFogParams (0x00873210) makes it: -s_fogMul / (end - start), end / (end - start), rate, 0.
        void SkyRow(float (&row)[4])
        {
            const DNFogInfo& sky = Info().m_fog;
            const float span = sky.m_end - sky.m_start;
            const float inv = span != 0.0f ? 1.0f / span : 0.0f;
            row[0] = -*reinterpret_cast<const float*>(off::CShaderEffect::s_fogMul) * inv;
            row[1] = sky.m_end * inv;
            row[2] = sky.m_density;
            row[3] = 0.0f;
        }

        /// CShaderEffect::SetFogEnabled (cdecl: on), after it ran: what c30 now holds.
        void AfterFogEnabled(uint32_t on)
        {
            if (!on) {
                g_row30 = Row30::Off;
                return;
            }
            g_row30 = std::memcmp(reinterpret_cast<const void*>(off::CShaderEffect::s_fogParams), kNeutralRow, sizeof kNeutralRow) == 0 ? Row30::Neutral
                                                                                                                              : Row30::Other;
        }

        /// The retail fog as the client's ramp draws it, for the draws that write no depth: min(pow(max(1 - z k / n, 0), n), 1)
        /// tends to exp(-k z) as n grows (n = 64: within 0.2 of the exponential's share at 5 e-folds, the order a chosen value), k the
        /// published density (5% left at the opaque distance along the ground) and the colour the retail colour there.
        constexpr float kRampOrder = 64.0f;
        bool g_retailRowValid = false;
        float g_retailRow[4] = {};
        float g_retailColour[3] = {};

        CImVector ColourInt(const float (&rgb)[3])
        {
            CImVector c{};
            auto* bytes = reinterpret_cast<uint8_t*>(&c);
            for (int i = 0; i < 3; ++i)
                bytes[2 - i] = static_cast<uint8_t>(std::clamp(rgb[i], 0.0f, 1.0f) * 255.0f + 0.5f);
            bytes[3] = 0xFF;
            return c;
        }

        void RetailRows(const FogRecord& record, float opaque)
        {
            if (!(opaque > 0.0f)) {
                g_retailRowValid = false;
                return;
            }
            const float k = std::log(20.0f) / opaque;
            g_minOpaque = g_minOpaque > 0.0f ? std::min(g_minOpaque, opaque) : opaque;
            g_maxK = std::max(g_maxK, k);
            if (!std::isfinite(k) || !(k > 0.0f) || k > 0.3f) {
                // Opaque nearer than 10 yards (or no number): such a ramp would turn every draw it reaches the fog's colour.
                g_retailRowValid = false;
                ++g_rampRefused;
                if (!g_fogBadTold) {
                    g_fogBadTold = true;
                    const auto& f = record.f;
                    wxl::Log::Warn("retail fog: the ramp handed to the client's draws is aberrant: opaque distance {} (k {}), not handed on; the "
                                   "record: main density {} height density {} start {} end {} view ramp {}..{} far clip row {}; DNInfo far clip {}, "
                                   "World far clip {}",
                                   opaque, k, f[0][2], f[4][0], f[0][0], f[0][1], f[7][1],
                                   f[7][2] > 0.0f ? f[7][1] + 1.0f / f[7][2] : 0.0f, f[12][0], Info().m_farClip,
                                   *reinterpret_cast<const float*>(::wxl::offsets::World::s_farClip));
                }
                return;
            }
            g_retailRow[0] = -k / kRampOrder;
            g_retailRow[1] = 1.0f;
            g_retailRow[2] = kRampOrder;
            g_retailRow[3] = 0.0f;
            const float at[3] = {opaque, 0.0f, 0.0f};
            const FogSample s = Evaluate(record, at);
            for (int i = 0; i < 3; ++i)
                g_retailColour[i] = s.colour[i];
            g_retailRowValid = true;
        }

        /// The sky's own client fog, whatever the camera's: what DayNight::UpdateFog (0x007F16F0) makes from the light's bands
        /// when no map object's fog moves it (end = min(band end, far clip), start = end * start fraction, rate = the band rate;
        /// colour = sky colour 5, 0x00D38BF4), as SetFogParams makes its row; and its colour row (pixel c2, its w the shader
        /// effect's alpha reference kept).
        void OutdoorRows(float (&row)[4], float (&colour)[4], CImVector& colourInt)
        {
            const DayNight::DNInfo& info = Info();
            const DayNight::CurrentLight& bands = info.m_bands;
            const float end = std::min(bands.m_fogEnd, info.m_farClip);
            const float start = end * bands.m_fogStartMul;
            const float span = end - start;
            const float inv = span != 0.0f ? 1.0f / span : 0.0f;
            row[0] = -*reinterpret_cast<const float*>(off::CShaderEffect::s_fogMul) * inv;
            row[1] = end * inv;
            row[2] = bands.m_fogRate;
            row[3] = 0.0f;
            colourInt = bands.m_skyColors[5];
            const auto* bytes = reinterpret_cast<const uint8_t*>(&colourInt);   // b, g, r, a (SetFogParams: [2], [1], [0] / 255)
            const float* current = reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef);
            colour[0] = bytes[2] / 255.0f;
            colour[1] = bytes[1] / 255.0f;
            colour[2] = bytes[0] / 255.0f;
            colour[3] = current[3];
        }

        void CountDraw(bool depthless, bool ours);
        void LateFog(bool on);

        uint32_t g_countWidth = 0, g_countHeight = 0;
        bool g_coveredTold = false;
        bool g_skySuspended = false;
        bool g_emptyTold = false;
        uint32_t g_frameDraws = 0, g_frameWorld = 0, g_frameModels = 0;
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

        /// A draw after the pass whose material turned the client's fog off (SetFogEnabled(0): the M2 batches marked unfogged,
        /// 40 a frame on Floodgate after the pass, the cliffs' waterfalls among them): in a retail fog it would stand out of it
        /// (a modulating one darkening what the pass fogged), so it gets the retail fog for this draw, its colour by its blend
        /// as the client gives a fogged batch (black where it adds, white where it multiplies, grey where it multiplies by
        /// two; not confirmed: the newer client has no such flag on these materials). RetailFogUnfoggedDraws.
        void __fastcall UnfoggedDraw(void* self, void* edx, void* batch, int32_t indexed)
        {
            const auto blend = static_cast<uint32_t>(reinterpret_cast<intptr_t>(draw::gx::State(GxRs_BlendingMode)));
            float colour[4] = {g_retailColour[0], g_retailColour[1], g_retailColour[2],
                               reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef)[3]};
            switch (blend) {
            case GxBlend_Add: case GxBlend_ModAdd: case GxBlend_InvSrcAlphaAdd: case GxBlend_NoAlphaAdd:
                colour[0] = colour[1] = colour[2] = 0.0f;
                break;
            case GxBlend_Mod:
                colour[0] = colour[1] = colour[2] = 1.0f;
                break;
            case GxBlend_Mod2x:
                colour[0] = colour[1] = colour[2] = 0.5f;
                break;
            default:
                break;
            }
            if (blend < 12)
                ++g_escape.unfoggedBlend[blend];
            const float rgb[3] = {colour[0], colour[1], colour[2]};
            const CImVector colourInt = ColourInt(rgb);
            void* const savedColour = draw::gx::State(GxRs_FogColor);
            void* const savedFog = draw::gx::State(GxRs_Fog);
            draw::gx::Rows(GxSh_Vertex, 30, g_retailRow, 1);
            draw::gx::Rows(GxSh_Pixel, 2, colour, 1);
            draw::gx::Set(GxRs_FogColor, *reinterpret_cast<const int32_t*>(&colourInt));
            draw::gx::Set(GxRs_Fog, 1);
            g_draw(self, edx, batch, indexed);
            draw::gx::Rows(GxSh_Vertex, 30, kNeutralRow, 1);
            draw::gx::Rows(GxSh_Pixel, 2, reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef), 1);
            draw::gx::Set(GxRs_FogColor, savedColour);
            draw::gx::Set(GxRs_Fog, savedFog);
        }

        void __fastcall DrawDetour(void* self, void* edx, void* batch, int32_t indexed)
        {
            if (!g_inWorld) {
                // The retail fog is the world's alone: nothing of ours may reach the interface's draws.
                ++g_escape.outside;
                if (g_late) {
                    ++g_escape.outsideLate;
                    LateFog(false);
                }
                if (g_row30 == Row30::Neutral)
                    ++g_escape.outsideRows;
                return g_draw(self, edx, batch, indexed);
            }
            ++g_frameDraws;
            if (g_cat == kCatWorld)
                ++g_frameWorld;
            else if (g_cat == kCatM2Pass0 || g_cat == kCatM2Pass1 || g_cat == kCatM2Pass2)
                ++g_frameModels;
            if (water::NativeDepthOnly()) {
                void* const savedDepthWrite = draw::gx::State(GxRs_DepthWrite);
                void* const savedColorWrite = draw::gx::State(GxRs_ColorWrite);
                draw::gx::Set(GxRs_DepthWrite, 1);
                draw::gx::Set(GxRs_ColorWrite, 0);
                g_draw(self, edx, batch, indexed);
                draw::gx::Set(GxRs_DepthWrite, savedDepthWrite);
                draw::gx::Set(GxRs_ColorWrite, savedColorWrite);
                return;
            }
            // Semi-transparent alpha-blended M2 draws (e.g. zoom-faded player character) that still write depth punch
            // near-depth holes into post-process fog and mist (X-ray vision through the zoomed-in player). Suppress
            // depth write on them while preserving depth testing; opaque (0) and binary cutout AlphaKey (1) draws are
            // untouched, and 3D overhead unit names draw after volumetric fog / mist (at CM2Scene::Draw(1) end).
            const bool writesNone = reinterpret_cast<intptr_t>(draw::gx::State(GxRs_DepthWrite)) == 0;
            const auto blendMode = static_cast<uint32_t>(reinterpret_cast<intptr_t>(draw::gx::State(GxRs_BlendingMode)));
            const bool isM2Cat = g_cat == kCatM2Pass0 || g_cat == kCatM2Pass1 || g_cat == kCatM2Pass2;
            const bool suppressTranslucentDepth = !writesNone && g_nativeOn && isM2Cat &&
                                                  (blendMode == GxBlend_Alpha || blendMode == GxBlend_ConstantAlpha);
            void* const savedTranslucentDepth = suppressTranslucentDepth ? draw::gx::State(GxRs_DepthWrite) : nullptr;
            if (suppressTranslucentDepth)
                draw::gx::Set(GxRs_DepthWrite, 0);
            const bool depthless = g_active && !g_drawn && g_row30 == Row30::Neutral && (writesNone || suppressTranslucentDepth);
            CountDraw(writesNone || suppressTranslucentDepth, depthless);
            if (g_inWorld && g_drawn && g_late && g_row30 == Row30::Off && g_retailRowValid && SaneRow(g_retailRow)) {
                UnfoggedDraw(self, edx, batch, indexed);
                if (suppressTranslucentDepth)
                    draw::gx::Set(GxRs_DepthWrite, savedTranslucentDepth);
                return;
            }
            if (!depthless) {
                g_draw(self, edx, batch, indexed);
                if (suppressTranslucentDepth)
                    draw::gx::Set(GxRs_DepthWrite, savedTranslucentDepth);
                return;
            }
            // The retail fog in the client's terms when it is known (the last pass's): the client's ramp made an exponential,
            // so the batch fades as the pass fades what is behind it; else the sky's client fog (never the camera's, which
            // inside a map object with fogs is the group's MFOG).
            float row[4], colour[4];
            CImVector colourInt{};
            OutdoorRows(row, colour, colourInt);
            if (g_retailRowValid && SaneRow(g_retailRow)) {
                std::memcpy(row, g_retailRow, sizeof row);
                colour[0] = g_retailColour[0], colour[1] = g_retailColour[1], colour[2] = g_retailColour[2];
                colourInt = ColourInt(g_retailColour);
            }
            void* const savedColour = draw::gx::State(GxRs_FogColor);
            draw::gx::Rows(GxSh_Vertex, 30, row, 1);
            draw::gx::Rows(GxSh_Pixel, 2, colour, 1);
            draw::gx::Set(GxRs_FogColor, *reinterpret_cast<int32_t*>(&colourInt));
            g_draw(self, edx, batch, indexed);
            draw::gx::Rows(GxSh_Vertex, 30, kNeutralRow, 1);
            draw::gx::Rows(GxSh_Pixel, 2, reinterpret_cast<const float*>(off::CShaderEffect::s_fogColorAlphaRef), 1);
            draw::gx::Set(GxRs_FogColor, savedColour);
            if (suppressTranslucentDepth)
                draw::gx::Set(GxRs_DepthWrite, savedTranslucentDepth);
            ++g_depthlessDraws;
        }

        /// The client's fog back for what is drawn next: the shader effect's row made again from the sky's fog, as the next
        /// batch would make it, and the row c30 holds (sent by SetFogEnabled, which a draw after the pass may not call again).
        void GiveFogBack()
        {
            const DNFogInfo& sky = Info().m_fog;
            CImVector colour = sky.m_color;
            reinterpret_cast<void(__cdecl*)(float, float, float, const CImVector*)>(off::CShaderEffect::SetFogParams)(sky.m_start, sky.m_end,
                                                                                                                     sky.m_density, &colour);
            if (g_row30 == Row30::Neutral) {
                float row[4];
                SkyRow(row);
                draw::gx::Rows(GxSh_Vertex, 30, row, 1);
                g_row30 = Row30::Other;
            }
        }

        void LateFog(bool on)
        {
            DayNight::DNInfo& info = Info();
            if (on && !g_late && g_lateOn && g_retailRowValid) {
                const float mul = *reinterpret_cast<const float*>(off::CShaderEffect::s_fogMul);
                const float k = -g_retailRow[0] * kRampOrder;
                if (!(k > 0.0f) || !(mul > 0.0f))
                    return;
                const float end = kRampOrder * mul / k;
                g_minLateEnd = g_minLateEnd > 0.0f ? std::min(g_minLateEnd, end) : end;
                if (!std::isfinite(end) || end < 10.0f || !SaneRow(g_retailRow)) {
                    ++g_lateRefused;
                    if (!g_fogBadTold) {
                        g_fogBadTold = true;
                        wxl::Log::Warn("retail fog: the sky fog for the draws after the pass is aberrant: end {} (k {}, s_fogMul {}, row {} {} {} {}), "
                                       "not handed on; the client's {}..{} rate {}",
                                       end, k, mul, g_retailRow[0], g_retailRow[1], g_retailRow[2], g_retailRow[3], info.m_fog.m_start,
                                       info.m_fog.m_end, info.m_fog.m_density);
                    }
                    return;
                }
                g_lateSaved = info.m_fog;
                info.m_fog.m_start = 0.0f;
                info.m_fog.m_end = end;
                info.m_fog.m_density = kRampOrder;
                info.m_fog.m_color = ColourInt(g_retailColour);
                g_late = true;
                ++g_escape.lateFrames;
                g_snapNow.swapped = true;
                g_snapNow.ours = info.m_fog;
                g_snapNow.client = g_lateSaved;
                g_snapNow.k = k;
            } else if (!on && g_late) {
                info.m_fog = g_lateSaved;
                g_late = false;
            }
        }

        /// A category in the late mask: the late fog in place while it draws (when the mask holds no 8: not already in place).
        void LateCategory(uint32_t bit, bool on)
        {
            if (!g_inWorld || !g_drawn || !g_lateArmed || (g_lateMask & 8u) || !(g_lateMask & bit))
                return;
            LateFog(on);
            if (on && g_late)
                GiveFogBack();
        }

        void CountDraw(bool depthless, bool ours)
        {
            if (!g_inWorld)
                return;
            if (g_drawn) {
                ++g_escape.after[g_cat];
                if (g_row30 == Row30::Off)
                    ++g_escape.afterNone[g_cat];
                ++g_snapNow.draws[g_cat];
                if (g_row30 == Row30::Off)
                    ++g_snapNow.unfogged[g_cat];
                if (!depthless)
                    ++g_snapNow.depthWriting[g_cat];
                const auto blend = static_cast<uint32_t>(reinterpret_cast<intptr_t>(draw::gx::State(GxRs_BlendingMode)));
                if (blend < 12)
                    ++g_snapNow.blends[blend];
            } else if (g_active) {
                if (!depthless)
                    ++g_escape.depth[g_cat];
                else if (ours)
                    ++g_escape.depthlessOurs[g_cat];
                else if (g_row30 == Row30::Off)
                    ++g_escape.depthlessNone[g_cat];
                else
                    ++g_escape.depthlessClient[g_cat];
            }
        }

        void TellEscapes()
        {
            const uint64_t now = GetTickCount64();
            if (!g_escape.since)
                g_escape.since = now;
            if (now - g_escape.since < 60000)
                return;
            const EscapeTally e = g_escape;
            g_escape = {};
            g_escape.since = now;
            if (!e.frames)
                return;
            std::string text;
            const double f = static_cast<double>(e.frames);
            for (uint32_t c = 0; c < kCatCount; ++c) {
                const uint32_t all = e.depth[c] + e.depthlessOurs[c] + e.depthlessClient[c] + e.depthlessNone[c] + e.after[c];
                if (!all)
                    continue;
                char line[400];
                std::snprintf(line, sizeof line,
                              "%s%s: %.1f writing depth (fogged by the pass), %.1f writing none with our ramp, %.1f with the client's own "
                              "fog, %.1f unfogged, %.1f after the pass (%.1f of them unfogged)",
                              text.empty() ? "" : "; ", kCatNames[c], e.depth[c] / f, e.depthlessOurs[c] / f, e.depthlessClient[c] / f,
                              e.depthlessNone[c] / f, e.after[c] / f, e.afterNone[c] / f);
                text += line;
            }
            wxl::Log::Info("retail fog: the last minute's draws a frame, by what the client draws ({} frames; the draws after the pass "
                           "{} the retail fog through the client's own in {} frames, RetailFogLateDraws): {}",
                           e.frames, g_lateOn ? "took" : "did not take", e.lateFrames, text);
            static constexpr const char* kBlends[12] = {"opaque", "alpha key", "alpha", "add", "mod", "mod2x", "mod add", "inv src alpha add",
                                                        "inv src alpha opaque", "src alpha opaque", "no alpha add", "constant alpha"};
            std::string blends;
            for (uint32_t b = 0; b < 12; ++b)
                if (e.unfoggedBlend[b]) {
                    char part[64];
                    std::snprintf(part, sizeof part, "%s%s %.1f", blends.empty() ? "" : ", ", kBlends[b], e.unfoggedBlend[b] / f);
                    blends += part;
                }
            if (!blends.empty())
                wxl::Log::Info("retail fog: the unfogged draws after the pass given the retail fog a frame, by blend (RetailFogUnfoggedDraws): {}",
                               blends);
            wxl::Log::Info("retail fog: the minute's fog handed to the client: nearest opaque distance {:.1f} yd (k at most {:.4f}), the late sky "
                           "fog's end at least {} yd, the client's own at least {:.0f} yd; ramps refused {}, late fogs refused {}",
                           g_minOpaque, g_maxK, g_minLateEnd > 0.0f ? std::to_string(static_cast<int>(g_minLateEnd)) : std::string("(none put: RetailFogLateDraws off)"),
                           g_minClientEnd, g_rampRefused, g_lateRefused);
            g_minOpaque = g_maxK = g_minLateEnd = g_minClientEnd = 0.0f;
            g_rampRefused = g_lateRefused = 0;
            wxl::Log::Info("retail fog: outside the world (the interface, its model scenes) {:.1f} draws a frame, {:.2f} of them met the sky "
                           "fog still ours (given back at once), {:.2f} the models' fog row still neutral",
                           e.outside / f, e.outsideLate / f, e.outsideRows / f);
        }

        // --- The frame's numbers ---

        /// The rows taking world axes to view space (the client's view matrix, row vectors: view = rel.x r0 + rel.y r1 +
        /// rel.z r2) and their inverse; false when the matrix cannot be inverted.
        bool ViewRows(float (&toView)[3][4], float (&toWorld)[3][4])
        {
            const C44Matrix& m = draw::gx::Top(GxXform_View);
            const float a[3][3] = {{m.a0, m.a1, m.a2}, {m.b0, m.b1, m.b2}, {m.c0, m.c1, m.c2}};
            const float det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                              a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
            if (!(std::fabs(det) > 1.0e-6f))
                return false;
            const float inv = 1.0f / det;
            const float b[3][3] = {
                {(a[1][1] * a[2][2] - a[1][2] * a[2][1]) * inv, (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * inv, (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * inv},
                {(a[1][2] * a[2][0] - a[1][0] * a[2][2]) * inv, (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * inv, (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * inv},
                {(a[1][0] * a[2][1] - a[1][1] * a[2][0]) * inv, (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * inv, (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * inv},
            };
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) {
                    toView[r][c] = c < 3 ? a[r][c] : 0.0f;
                    toWorld[r][c] = c < 3 ? b[r][c] : 0.0f;
                }
            return true;
        }

        C3Vector CameraPosition() { return *reinterpret_cast<const C3Vector*>(off::CWorldScene::s_camPos); }

        FogScene SceneOf(const C3Vector& camera)
        {
            const DayNight::DNInfo& info = Info();
            FogScene s;
            s.cameraZ = camera.z;
            s.farClip = info.m_farClip;
            s.linearHeightCurve = g_linearCurve;
            // Ours: the scene fades into the fog's colour toward the view's end (fog/ViewDistance.hpp; RetailViewFog).
            view::Ramp(s.viewStart, s.viewEnd);
            // Into the client's own fog colour (its sky's horizon: DayNight's sky colour 5, the older client's fog colour).
            const auto* sky = reinterpret_cast<const uint8_t*>(&info.m_bands.m_skyColors[5]);   // b, g, r, a
            s.viewColour[0] = sky[2] / 255.0f;
            s.viewColour[1] = sky[1] / 255.0f;
            s.viewColour[2] = sky[0] / 255.0f;
            // Towards the sun: the direct light's direction (DNInfo::m_light0, the way its light goes) reversed.
            const C3Vector d = info.m_light0.m_dir;
            const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (len > 1.0e-6f) {
                s.sunDir[0] = -d.x / len;
                s.sunDir[1] = -d.y / len;
                s.sunDir[2] = -d.z / len;
            }
            return s;
        }

        std::string Colour(const WXL_LightRgb& c)
        {
            char text[48];
            std::snprintf(text, sizeof text, "(%.3f, %.3f, %.3f)", c.r, c.g, c.b);
            return text;
        }

        /// The light row the fog is drawn with, told when its set or its light changes (at most once a second) and every
        /// minute of the game's clock.
        void TellLight(const WXL_LightState& s, const RecordNotes& notes, uint32_t servedParams, float cameraZ, float opaque)
        {
            const wxl::Light* service = LightNow();
            const float t = service && service->Table()->WorldTimeHalfMinutes ? service->Table()->WorldTimeHalfMinutes() : 0.0f;
            const int halfMinutes = static_cast<int>(t);
            static uint64_t s_key = ~0ull, s_last = 0;
            const uint64_t key = (uint64_t{s.paramsId} << 32) ^ (uint64_t{s.lightId} << 12) ^ static_cast<uint64_t>(halfMinutes / 2);
            const uint64_t now = GetTickCount64();
            if (key == s_key || (s_last && now - s_last < 1000))
                return;
            s_key = key;
            s_last = now;
            const float* h = s.fogHeightCoefficients;
            wxl::Log::Info("retail fog: LightData of LightParams {} (Light {}) at {:02}:{:02} (wxl.light's state at the camera; the client's "
                           "lighting set is retail {}): FogDensity {:.4g}, FogHeight {:.4g}, FogHeightScaler {:.4g}, FogHeightDensity {:.4g}, "
                           "FogEnd {:.4g} ({}), MainFogStartDist {:.4g}, FogStartOffset {:.4g}, FogZScalar {:.4g}, EndFogColorDistance {:.4g} "
                           "({}), SunFogAngle {:.4g}, SunFogStrength {:.4g} ({}), FogHeightCoefficients [{:.5g}, {:.5g}, {:.5g}, {:.5g}]; "
                           "SkyFogColor {}, EndFogColor {}, FogHeightColor {}, EndFogHeightColor {}, SunFogColor {}; density unit {} a yard "
                           "(a chosen value), the registers' columns in fog/RetailFogModel.cpp (not confirmed)",
                           s.paramsId, s.lightId, halfMinutes / 120, (halfMinutes % 120) / 2, servedParams, s.fogDensity, s.fogHeight,
                           s.fogHeightScaler, s.fogHeightDensity, s.fogEnd, notes.endGiven ? "end ramp on" : "no end ramp", s.mainFogStartDist,
                           s.fogStartOffset, s.fogZScalar, s.endFogColorDistance, notes.endColourGiven ? "colour toward EndFogColor" : "near colours only",
                           s.sunFogAngle, s.sunFogStrength, notes.sunGiven ? "sun fog on" : "no sun fog", h[0], h[1], h[2], h[3],
                           Colour(s.skyFog), Colour(s.endFogColor), Colour(s.fogHeightColor), Colour(s.endFogHeightColor), Colour(s.sunFogColor),
                           kDensityUnit);
            wxl::Log::Info("retail fog: LightParams {}: the height factor shaped by {} (RetailFogLinearHeightCurve {}); the camera {:.0f} yards {} "
                           "FogHeight; 5% of the scene left at {:.0f} yards along the ground (a chosen threshold)",
                           s.paramsId, notes.heightCurveLinear ? "the line (FogHeightCoefficients all 0)" : "FogHeightCoefficients as they are",
                           g_linearCurve ? "on" : "off", std::fabs(cameraZ - s.fogHeight), cameraZ >= s.fogHeight ? "above" : "below", opaque);
        }

        // --- Fog volumes ---

        /// A fog type's row and noise, found at its first volume.
        struct TypeInfo
        {
            uint32_t type = 0;
            const char* name = "";
            const char* noiseName = "";
            void* handle = nullptr;
            bool tried = false;
            VolumeParams params;
            bool told = false;
            bool waitingTold = false;
            bool nativeTold = false;
        };
        std::vector<TypeInfo> g_types;

        TypeInfo* TypeOf(uint32_t type)
        {
            for (TypeInfo& t : g_types)
                if (t.type == type)
                    return &t;
            const auto& db = *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
            if (!db.m_recordsById || static_cast<int32_t>(type) < db.m_minID || static_cast<int32_t>(type) > db.m_maxID)
                return nullptr;
            const LiquidTypeRec* row = db.m_recordsById[type - db.m_minID];
            if (!row)
                return nullptr;
            TypeInfo info;
            info.type = type;
            info.name = row->m_name ? row->m_name : "";
            info.noiseName = row->m_texture[0] ? row->m_texture[0] : "";
            info.params = VolumeOf(row->m_float, static_cast<uint32_t>(row->m_color[0]));
            g_types.push_back(info);
            return &g_types.back();
        }

        CMapArea* AreaOf(CMapChunk* chunk)
        {
            const TSLink_CMapBaseObjLink& head = chunk->m_parentLinkList.m_terminator;
            CMapBaseObjLink* link = (reinterpret_cast<uintptr_t>(head.m_next) & 1) ? nullptr : head.m_next;
            return link ? static_cast<CMapArea*>(link->m_ref) : nullptr;
        }

        struct VolumeTally
        {
            uint32_t volumes = 0, cells = 0, waiting = 0;
            uint32_t types[8] = {}, counts[8] = {};
            uint32_t typeCount = 0;
        };

        /// This frame's fog volumes as draws (their vertices in g_vertices), from the chunks the client prepared.
        void BuildVolumes(const C3Vector& camera, float seconds, VolumeTally& tally)
        {
            g_vertices.clear();
            g_draws.clear();
            if (g_scratch.size() < 6 * 64)
                g_scratch.resize(6 * 64);
            struct Pending
            {
                size_t first, count;
                TypeInfo* type;
                float distance;
            };
            Pending pending[kMaxVolumes];
            uint32_t pendingCount = 0;
            // A chunk prepared twice in a frame is drawn once.
            std::sort(g_chunks.begin(), g_chunks.end());
            g_chunks.erase(std::unique(g_chunks.begin(), g_chunks.end()), g_chunks.end());
            for (CMapChunk* chunk : g_chunks) {
                CMapArea* area = chunk ? AreaOf(chunk) : nullptr;
                if (!area || !area->m_liquid)
                    continue;
                bind::FogVolume volumes[8];
                const uint32_t found = bind::FogVolumes(area->m_liquid, static_cast<uint32_t>(chunk->m_aIndex.x),
                                                        static_cast<uint32_t>(chunk->m_aIndex.y), volumes, 8);
                const limits::Liquids m = bind::LiquidsOf(area->m_liquid);
                for (uint32_t k = 0; k < found && pendingCount < kMaxVolumes; ++k) {
                    limits::Instance i;
                    std::memcpy(&i, volumes[k].instance, sizeof i);
                    const int32_t format = limits::VertexFormat(m, i);
                    if (!limits::InstanceFits(m, i, format))
                        continue;
                    TypeInfo* type = TypeOf(i.type);
                    if (!type)
                        continue;
                    const float* heights = (i.verticesAt && format != limits::kDepthOnly) ? reinterpret_cast<const float*>(m.data + i.verticesAt) : nullptr;
                    const uint8_t* exists = i.existsAt ? m.data + i.existsAt : nullptr;
                    const uint32_t n = BuildSurface(chunk->m_topLeftCoords.x, chunk->m_topLeftCoords.y, i.x, i.y, i.width, i.height, heights,
                                                    i.maxHeight, exists, g_scratch.data(), static_cast<uint32_t>(g_scratch.size()));
                    if (!n || g_vertices.size() + n > kMaxVertices)
                        continue;
                    const size_t first = g_vertices.size();
                    float cx = 0, cy = 0, cz = 0;
                    for (uint32_t v = 0; v < n; ++v) {
                        const VolumeVertex& s = g_scratch[v];
                        // Continuous over chunks: the grid in cells of the world, along the instance's x then y.
                        g_vertices.push_back({s.x - camera.x, s.y - camera.y, s.z - camera.z, -s.y / kCellYards, -s.x / kCellYards});
                        cx += s.x, cy += s.y, cz += s.z;
                    }
                    cx /= static_cast<float>(n), cy /= static_cast<float>(n), cz /= static_cast<float>(n);
                    const float dx = cx - camera.x, dy = cy - camera.y, dz = cz - camera.z;
                    pending[pendingCount++] = {first, n, type, std::sqrt(dx * dx + dy * dy + dz * dz)};
                    tally.cells += n / 6;
                }
            }
            // The draws once the vertices are all in (their storage no longer moves).
            for (uint32_t p = 0; p < pendingCount; ++p) {
                TypeInfo& type = *pending[p].type;
                draw::MakeClientTexture(type.noiseName, type.handle, type.tried, "fog volumes");
                bool loaded = false;
                CGxTex* tex = draw::LoadedTexture(type.handle, loaded);
                auto* noise = static_cast<IDirect3DBaseTexture9*>(loaded ? draw::D3dTextureMade(tex, "fog volumes") : nullptr);
                if (!noise) {
                    ++tally.waiting;
                    if (!type.waitingTold && type.handle) {
                        type.waitingTold = true;
                        wxl::Log::Info("fog volumes: type {} ({}) waits for its noise {} (Texture[0]) to load", type.type, type.name, type.noiseName);
                    } else if (!type.handle) {
                        Tell(kNoTexture, "a fog volume type names no noise texture it could make (Texture[0]): left out");
                    }
                    continue;
                }
                const VolumeParams& v = type.params;
                device::VolumeDraw d{};
                d.vertices = g_vertices.data() + pending[p].first;
                d.count = static_cast<uint32_t>(pending[p].count);
                d.noise = noise;
                d.colour[0] = v.colour[0], d.colour[1] = v.colour[1], d.colour[2] = v.colour[2], d.colour[3] = 1.0f;
                d.volume[0] = v.density;
                d.volume[1] = DistanceFactor(pending[p].distance, v.falloff);
                water::LayerMatrix(v.scaleA, v.angleA, reinterpret_cast<float(&)[4]>(d.layerA));
                water::LayerMatrix(v.scaleB, v.angleB, reinterpret_cast<float(&)[4]>(d.layerB));
                // The layers scroll along their own u: a chosen reading, speed in texture lengths a second (wrapped).
                const double a = static_cast<double>(v.speedA) * seconds, b = static_cast<double>(v.speedB) * seconds;
                d.offsets[0] = static_cast<float>(a - std::floor(a));
                d.offsets[2] = static_cast<float>(b - std::floor(b));
                g_draws.push_back(d);
                ++tally.volumes;
                uint32_t slot = 0;
                while (slot < tally.typeCount && tally.types[slot] != type.type)
                    ++slot;
                if (slot == tally.typeCount && tally.typeCount < 8)
                    tally.types[tally.typeCount++] = type.type;
                if (slot < 8)
                    ++tally.counts[slot];
                if (!type.told) {
                    type.told = true;
                    wxl::Log::Info("fog volumes: type {} ({}) drawn by the retail liquid fog (liquidfog 004): colour ({:.3f}, {:.3f}, {:.3f}) from "
                                   "Color[0] times its alpha (cb1[18]), density {:.4g} (Float[1], cb1[17].y), falloff {:.4g} a yard (Float[0], "
                                   "cb1[17].x, with the camera's distance as cb1[16].z), noise {} (Texture[0]) in two layers: scale {:.3g} per cell "
                                   "(Float[3]) at {:.3g} a second (Float[9]), scale {:.3g} (Float[4]) turned {:.3g} degrees (Float[5]) at {:.3g} a "
                                   "second (Float[10]); every column not confirmed",
                                   type.type, type.name, v.colour[0], v.colour[1], v.colour[2], v.density, v.falloff, type.noiseName, v.scaleA,
                                   v.speedA, v.scaleB, v.angleB, v.speedB);
                }
            }
        }

        void TellVolumes(const VolumeTally& t)
        {
            static uint32_t s_volumes = ~0u, s_cells = ~0u;
            static uint64_t s_last = 0;
            const uint64_t now = GetTickCount64();
            if ((t.volumes == s_volumes && t.cells == s_cells) || (s_last && now - s_last < 1000))
                return;
            s_volumes = t.volumes;
            s_cells = t.cells;
            s_last = now;
            char text[200] = "";
            size_t at = 0;
            for (uint32_t k = 0; k < t.typeCount && at + 24 < sizeof text; ++k)
                at += static_cast<size_t>(std::snprintf(text + at, sizeof text - at, " %u x%u", t.types[k], t.counts[k]));
            wxl::Log::Info("fog volumes: {} drawn ({} cells) of {} chunks prepared, by type:{}{}", t.volumes, t.cells, g_chunks.size(),
                           t.typeCount ? text : " none", t.waiting ? " (some wait for their noise texture)" : "");
        }

        /// This frame's liquid fog volumes as sources of the native volumetric fog, in place of their Direct3D 9
        /// surfaces: each fog instance of the chunks the client prepared a rectangle of the liquid grid (CreateVertXY's
        /// corners) under its surface (its four corners' heights, the instance's highest without heights), its type's colour
        /// and density times the distance factor (fog/RetailFogModel.hpp VolumeOf, DistanceFactor: the columns as the Direct3D
        /// 9 pass reads them); the flat ones of a type side by side at one height joined into one; nearest first. The noise's
        /// two layers are the nearest's type's (scales, angle, speeds as the Direct3D 9 pass). Returns the instances found.
        uint32_t NativeLiquids(const C3Vector& camera, const styles::Style& style, volumetric::Sources& out)
        {
            out.liquids.clear();
            if (g_chunks.empty())
                return 0;
            std::sort(g_chunks.begin(), g_chunks.end());
            g_chunks.erase(std::unique(g_chunks.begin(), g_chunks.end()), g_chunks.end());
            struct Item
            {
                volumetric::LiquidFog fog;
                TypeInfo* type;
                float distance;
                bool flat;
            };
            std::vector<Item> items;
            uint32_t found = 0;
            for (CMapChunk* chunk : g_chunks) {
                CMapArea* area = chunk ? AreaOf(chunk) : nullptr;
                if (!area || !area->m_liquid)
                    continue;
                bind::FogVolume volumes[8];
                const uint32_t n = bind::FogVolumes(area->m_liquid, static_cast<uint32_t>(chunk->m_aIndex.x), static_cast<uint32_t>(chunk->m_aIndex.y),
                                                    volumes, 8);
                const limits::Liquids m = bind::LiquidsOf(area->m_liquid);
                for (uint32_t k = 0; k < n; ++k) {
                    limits::Instance i;
                    std::memcpy(&i, volumes[k].instance, sizeof i);
                    const int32_t format = limits::VertexFormat(m, i);
                    if (!limits::InstanceFits(m, i, format) || !i.width || !i.height)
                        continue;
                    TypeInfo* type = TypeOf(i.type);
                    if (!type)
                        continue;
                    ++found;
                    const float* heights = (i.verticesAt && format != limits::kDepthOnly) ? reinterpret_cast<const float*>(m.data + i.verticesAt) : nullptr;
                    const uint32_t cols = i.width + 1u;
                    auto height = [&](uint32_t row, uint32_t col) { return heights ? heights[row * cols + col] : i.maxHeight; };
                    const float left = chunk->m_topLeftCoords.x, top = chunk->m_topLeftCoords.y;
                    Item it;
                    volumetric::LiquidFog& f = it.fog;
                    // CreateVertXY: vertex (row r, column c) at x = left - (r + y offset) cells, y = top - (c + x offset) cells.
                    f.rect[0] = left - static_cast<float>(i.y + i.height) * kCellYards;
                    f.rect[2] = left - static_cast<float>(i.y) * kCellYards;
                    f.rect[1] = top - static_cast<float>(i.x + i.width) * kCellYards;
                    f.rect[3] = top - static_cast<float>(i.x) * kCellYards;
                    f.heights[0] = height(i.height, i.width);   // x min, y min
                    f.heights[1] = height(0, i.width);          // x max, y min
                    f.heights[2] = height(i.height, 0);         // x min, y max
                    f.heights[3] = height(0, 0);                // x max, y max
                    const float lo = std::min({f.heights[0], f.heights[1], f.heights[2], f.heights[3]});
                    const float hi = std::max({f.heights[0], f.heights[1], f.heights[2], f.heights[3]});
                    it.flat = hi - lo < 0.05f;
                    const float cx = 0.5f * (f.rect[0] + f.rect[2]) - camera.x, cy = 0.5f * (f.rect[1] + f.rect[3]) - camera.y, cz = hi - camera.z;
                    it.distance = std::sqrt(cx * cx + cy * cy + cz * cz);
                    const VolumeParams& v = type->params;
                    std::memcpy(f.colour, v.colour, sizeof f.colour);
                    f.density = v.density * DistanceFactor(it.distance, v.falloff) * style.liquidFogDensity;
                    it.type = type;
                    items.push_back(it);
                }
            }
            // The flat ones of a type at one height that share a whole side, joined (a chunk's instance is its 8 x 8 cells).
            for (bool joined = true; joined;) {
                joined = false;
                for (size_t a = 0; a < items.size() && !joined; ++a)
                    for (size_t b = a + 1; b < items.size() && !joined; ++b) {
                        Item& p = items[a];
                        const Item& q = items[b];
                        if (!p.flat || !q.flat || p.type != q.type || std::fabs(p.fog.heights[0] - q.fog.heights[0]) > 0.05f)
                            continue;
                        const float* r = p.fog.rect;
                        const float* s = q.fog.rect;
                        const bool sameY = std::fabs(r[1] - s[1]) < 0.01f && std::fabs(r[3] - s[3]) < 0.01f;
                        const bool sameX = std::fabs(r[0] - s[0]) < 0.01f && std::fabs(r[2] - s[2]) < 0.01f;
                        const bool besideX = sameY && (std::fabs(r[2] - s[0]) < 0.01f || std::fabs(s[2] - r[0]) < 0.01f);
                        const bool besideY = sameX && (std::fabs(r[3] - s[1]) < 0.01f || std::fabs(s[3] - r[1]) < 0.01f);
                        if (!besideX && !besideY)
                            continue;
                        const float areaP = (r[2] - r[0]) * (r[3] - r[1]), areaQ = (s[2] - s[0]) * (s[3] - s[1]);
                        p.fog.density = (p.fog.density * areaP + q.fog.density * areaQ) / (areaP + areaQ);
                        p.fog.rect[0] = std::min(r[0], s[0]), p.fog.rect[1] = std::min(r[1], s[1]);
                        p.fog.rect[2] = std::max(r[2], s[2]), p.fog.rect[3] = std::max(r[3], s[3]);
                        p.distance = std::min(p.distance, q.distance);
                        items.erase(items.begin() + static_cast<std::ptrdiff_t>(b));
                        joined = true;
                    }
            }
            std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.distance < b.distance; });
            for (const Item& it : items)
                out.liquids.push_back(it.fog);
            if (!items.empty()) {
                // The noise's layers of the nearest's type: the Direct3D 9 pass's matrices, its grid (u along -y, v along -x in
                // cells) folded with the camera into the offsets, layer B half a cell on, the layers scrolled along u.
                const VolumeParams& v = items.front().type->params;
                water::LayerMatrix(v.scaleA, v.angleA, out.liquidLayerA);
                water::LayerMatrix(v.scaleB, v.angleB, out.liquidLayerB);
                const double seconds = static_cast<double>(GetTickCount64() % 3600000ull) / 1000.0;
                const double gu = -static_cast<double>(camera.y) / kCellYards, gv = -static_cast<double>(camera.x) / kCellYards;
                const float* la = out.liquidLayerA;
                const float* lb = out.liquidLayerB;
                auto wrap = [](double x) { return static_cast<float>(x - std::floor(x)); };
                out.liquidOffsets[0] = wrap(gu * la[0] + gv * la[1] + static_cast<double>(v.speedA) * seconds);
                out.liquidOffsets[1] = wrap(gu * la[2] + gv * la[3]);
                out.liquidOffsets[2] = wrap((gu + 0.5) * lb[0] + (gv + 0.5) * lb[1] + static_cast<double>(v.speedB) * seconds);
                out.liquidOffsets[3] = wrap((gu + 0.5) * lb[2] + (gv + 0.5) * lb[3]);
                for (Item& it : items) {
                    TypeInfo& type = *it.type;
                    if (type.nativeTold)
                        continue;
                    type.nativeTold = true;
                    wxl::Log::Info("fog volumes (native): type {} ({}) a source of the volumetric fog: colour ({:.3f}, {:.3f}, {:.3f}), density {:.4g} "
                                   "a yard of view depth times the noise (Float[1]), falloff {:.4g} a yard of the camera's distance (Float[0]), down to "
                                   "{:.0f} yards under its surface; the noise two slices of the volumetric fog's own (density.blp in the Direct3D 9 "
                                   "pass) in its layers: scale {:.3g} at {:.3g} a second, scale {:.3g} turned {:.3g} degrees at {:.3g} a second; every "
                                   "column not confirmed",
                                   type.type, type.name, type.params.colour[0], type.params.colour[1], type.params.colour[2], type.params.density, type.params.falloff,
                                   volumetric::kLiquidDepth, type.params.scaleA, type.params.speedA, type.params.scaleB, type.params.angleB,
                                   type.params.speedB);
                }
            }
            return found;
        }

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

        // --- The passes ---

        /// The light state at the camera: wxl.light's, else the map's last one held (RetailFogHoldLight); then the fog style
        /// at the camera (fog/FogStyleFile.hpp) applied to its fog columns. False: no retail fog this frame.
        bool CameraState(WXL_LightState& state, const C3Vector& camera)
        {
            const wxl::Light* service = LightNow();
            if (!service || !service->Table()->Current(&state) || !state.valid) {
                if (!g_holdOn || g_heldMap != MapId() || !g_heldState.valid) {
                    Tell(kNoLight, "wxl.light has no state at the camera: no retail fog");
                    return false;
                }
                state = g_heldState;
                g_heldThisFrame = true;
                if (!g_told[kNoLight]) {
                    g_told[kNoLight] = true;
                    wxl::Log::Info("retail fog: wxl.light has no state at the camera (map {}, camera {:.1f} {:.1f} {:.1f}: outside every Light of a "
                                   "map without a global one): the last state held (Light {}, LightParams {}; RetailFogHoldLight)",
                                   MapId(), CameraPosition().x, CameraPosition().y, CameraPosition().z, state.lightId, state.paramsId);
                }
            } else {
                g_heldState = state;
                g_heldMap = MapId();
            }
            styles::Frame(state, MapId(), camera.x, camera.y);
            g_frameState = state;
            g_frameStateFrame = g_frames;
            return true;
        }

        /// This frame's fog recorded (where it is all but opaque along the ground at the camera's height: 5% left, a chosen
        /// threshold) and the ramp handed to the client's draws, the light row told.
        void PublishFrame(const FogRecord& record, const WXL_LightState& state, const RecordNotes& notes, uint32_t servedParams,
                          const C3Vector& camera)
        {
            const float farClip = Info().m_farClip;
            const float opaque = OpaqueDistance(record, 0.05f, farClip);
            TellLight(state, notes, servedParams, camera.z, opaque);
            g_state.active = true;
            ++g_state.frame;
            g_state.paramsId = state.paramsId;
            g_state.opaqueDistance = opaque;
            g_state.density = opaque > 0.0f ? std::log(20.0f) / opaque : 0.0f;
            g_state.farClip = farClip;
            RetailRows(record, opaque);
            // The colour the ramp fogs toward (RetailRows: the retail colour at the opaque distance).
            g_state.colourValid = g_retailRowValid;
            for (int i = 0; i < 3; ++i)
                g_state.colour[i] = g_retailRowValid ? g_retailColour[i] : 0.0f;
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
            const GxNative* gx = NativeNow();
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
            WXL_GxNativePass pass = GxNative::Make(kNativeProgram, &params, sizeof params);
            pass.flags = WXL_GXNATIVE_READS_DEPTH | WXL_GXNATIVE_BLEND;
            const uint32_t result = gx->Pass(pass);
            if (result != WXL_GXNATIVE_OK) {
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

    namespace
    {
        /// The fog wall over the whole world, at its end (fog/FogWall.hpp): the scene's depth, this frame's record for its
        /// colour (else the client's fog colour).
        /// The fog wall as the volumetric fog of a renderer of the GX stream: its passes written now. `onDevice`: the
        /// world's camera is on the client's device (FFX::DoPass), else the view and projection of OnWorldSceneEnd.
        void WallNative(const GxNative& gx, const char* where, bool onDevice)
        {
            if (!wall::NativeMode() && !volume::NativeMode())
                return;
            if (gx.ApiVersion() < 2) {
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Info("fog wall (native): the renderer's wxl.gxnative is version {}: no compute passes, no volumes: no wall there",
                                   gx.ApiVersion());
                }
                return;
            }
            {
                static const char* s_where = nullptr;
                if (s_where != where) {
                    s_where = where;
                    wxl::Log::Info("fog wall (native): written {}", where);
                }
            }
            // The projection now on the device (onDevice) or OnWorldSceneEnd's: both after the outer viewport was put back,
            // given the world's depth range (read with 0..1, the whole world stood within 3.3 yards of the eye).
            NativeProjection projection;
            if (onDevice) {
                projection = WorldDepthOf(ReadProjection(), "by the volumetric fog at FFX::DoPass");
            } else if (g_sceneProjectionFrame == g_frames) {
                projection = WorldDepthOf(g_sceneProjection, "by the volumetric fog at the world's end");
            }
            if (g_sceneRowsFrame != g_frames || !projection.valid) {
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Warn("fog wall (native): the world's {} not readable {} (frame {}): no wall this frame",
                                   g_sceneRowsFrame != g_frames ? "view" : "projection", where, g_frames);
                }
                return;
            }
            const WXL_GxNativeFrame frame = gx.Frame();
            wall::NativeFrame f;
            f.gx = &gx;
            std::memcpy(f.depthRange, projection.depthRange, sizeof f.depthRange);
            f.lens[0] = projection.lens[0], f.lens[1] = projection.lens[1];
            std::memcpy(f.window, projection.window, sizeof f.window);
            f.viewportWidth = projection.u1 - projection.u0;
            f.viewportHeight = projection.v1 - projection.v0;
            std::memcpy(f.toWorld, g_sceneToWorld, sizeof f.toWorld);
            std::memcpy(f.toView, g_sceneToView, sizeof f.toView);
            const C3Vector camera = CameraPosition();
            f.camera[0] = camera.x, f.camera[1] = camera.y, f.camera[2] = camera.z;
            f.width = frame.width, f.height = frame.height;
            f.record = g_recordFrame == g_frames ? &g_record : nullptr;
            const auto* c = reinterpret_cast<const uint8_t*>(&Info().m_fog.m_color);   // b, g, r, a
            f.plain[0] = c[2] / 255.0f, f.plain[1] = c[1] / 255.0f, f.plain[2] = c[0] / 255.0f;
            // The sun's colour: the light state's direct colour (LightData DirectColor through wxl.light), the frame's or the last.
            if (g_frameStateFrame != ~0u) {
                f.sunColour[0] = g_frameState.direct.r, f.sunColour[1] = g_frameState.direct.g, f.sunColour[2] = g_frameState.direct.b;
            } else {
                f.sunColour[0] = f.sunColour[1] = f.sunColour[2] = 0.8f;   // a chosen value: no state seen yet
            }
            f.mapId = MapId();
            f.underwater = UnderwaterLiquid() != 0;
            f.held = g_heldThisFrame;
            f.where = where;
            // The other sources: the map's VFOG and liquid fog volumes near the camera, on a world lit by the
            // retail tables, not under a liquid (as their Direct3D 9 passes).
            static volumetric::Sources s_sources;
            s_sources.vfogs.clear();
            s_sources.liquids.clear();
            const int mode = volume::NativeMode();
            // The light state's ambient (a VFOG's light).
            if (g_frameStateFrame != ~0u) {
                s_sources.ambient[0] = g_frameState.ambient.r, s_sources.ambient[1] = g_frameState.ambient.g;
                s_sources.ambient[2] = g_frameState.ambient.b;
            } else {
                s_sources.ambient[0] = s_sources.ambient[1] = s_sources.ambient[2] = 0.4f;   // a chosen value: no state seen yet
            }
            if (mode && !f.underwater && RetailServed()) {
                const styles::Style& style = styles::Shown();
                s_sources.mode = mode;
                volume::NativeSources(f.camera, style, s_sources);
                NativeLiquids(camera, style, s_sources);
                s_sources.anisotropy = style.vfogAnisotropy;
                s_sources.sunStrength = style.vfogLight;
                s_sources.vfogInWall = style.vfogInWall;
                s_sources.vfogNoise = mode == 2 ? 0.0f : style.vfogNoise;
                s_sources.liquidNoise = mode == 2 ? 0.0f : style.liquidFogNoise;
            }
            wall::DrawNative(f, &s_sources);
        }

        void Wall(const char* where, bool onDevice)
        {
            if (!g_installed || g_wallFrame == g_frames)
                return;
            if (const GxNative* gx = NativeNow()) {
                g_wallFrame = g_frames;
                WallNative(*gx, where, onDevice);
                return;
            }
            if (!g_device)
                return;
            g_wallFrame = g_frames;
            {
                static const char* s_where = nullptr;
                if (s_where != where) {
                    s_where = where;
                    wxl::Log::Info("fog wall: drawn {}", where);
                }
            }
            wxl::Scene* scene = SceneNow();
            if (!scene)
                return;
            const WXL_SceneFrame frame = scene->Frame();
            auto* depth = static_cast<IDirect3DBaseTexture9*>(scene->DepthTexture());
            if (!frame.valid || frame.stage < WXL_SCENE_STAGE_OPAQUE || !depth)
                return;
            IDirect3DSurface9* target = nullptr;
            D3DSURFACE_DESC desc{};
            if (SUCCEEDED(g_device->GetRenderTarget(0, &target)) && target) {
                target->GetDesc(&desc);
                target->Release();
            }
            if (desc.Width != frame.width || desc.Height != frame.height)
                return;
            wall::Frame f;
            if (g_sceneRowsFrame != g_frames) {
                static bool s_told = false;
                if (!s_told) {
                    s_told = true;
                    wxl::Log::Info("fog wall: no world view rows this frame (OnWorldSceneEnd did not come): the wall left out");
                }
                return;
            }
            std::memcpy(f.toWorld, g_sceneToWorld, sizeof f.toWorld);
            {
                // Once: the view as it is now, at the world's end, beside the world's (the proof of the identity).
                static bool s_viewTold = false;
                float endView[3][4], endWorld[3][4];
                if (!s_viewTold && ViewRows(endView, endWorld)) {
                    s_viewTold = true;
                    bool identity = true;
                    for (int r = 0; r < 3; ++r)
                        for (int c = 0; c < 3; ++c)
                            identity = identity && std::fabs(endWorld[r][c] - (r == c ? 1.0f : 0.0f)) < 1.0e-5f;
                    wxl::Log::Info("fog wall: the device's view at OnWorldRenderEnd: rows to world ({:.3f} {:.3f} {:.3f}) ({:.3f} {:.3f} {:.3f}) "
                                   "({:.3f} {:.3f} {:.3f}){}, as CGWorldFrame::RenderWorld put it back; the world's: ({:.3f} {:.3f} {:.3f}) ({:.3f} {:.3f} {:.3f}) "
                                   "({:.3f} {:.3f} {:.3f}): the wall marches with the world's",
                                   endWorld[0][0], endWorld[0][1], endWorld[0][2], endWorld[1][0], endWorld[1][1], endWorld[1][2], endWorld[2][0],
                                   endWorld[2][1], endWorld[2][2], identity ? " (identity)" : "",
                                   f.toWorld[0][0], f.toWorld[0][1], f.toWorld[0][2], f.toWorld[1][0], f.toWorld[1][1], f.toWorld[1][2],
                                   f.toWorld[2][0], f.toWorld[2][1], f.toWorld[2][2]);
                }
            }
            const float range = frame.zMax - frame.zMin;
            if (!(range > 0.0f) || !std::isfinite(frame.xScale) || !std::isfinite(frame.yScale) || frame.xScale == 0.0f || frame.yScale == 0.0f)
                return;
            f.device = g_device;
            f.depth = depth;
            f.width = frame.width, f.height = frame.height;
            f.depthRange[0] = frame.zMin, f.depthRange[1] = 1.0f / range, f.depthRange[2] = frame.projA, f.depthRange[3] = frame.projB;
            f.lens[0] = frame.xScale, f.lens[1] = frame.yScale;
            f.lens[2] = 1.0f / static_cast<float>(frame.width), f.lens[3] = 1.0f / static_cast<float>(frame.height);
            const float spanU = frame.viewport[2] - frame.viewport[0], spanV = frame.viewport[3] - frame.viewport[1];
            f.window[0] = frame.viewport[0], f.window[1] = frame.viewport[1];
            f.window[2] = spanU > 0.0f ? 1.0f / spanU : 1.0f, f.window[3] = spanV > 0.0f ? 1.0f / spanV : 1.0f;
            const C3Vector camera = CameraPosition();
            f.camera[0] = camera.x, f.camera[1] = camera.y, f.camera[2] = camera.z;
            f.record = g_recordFrame == g_frames ? &g_record : nullptr;
            const auto* c = reinterpret_cast<const uint8_t*>(&Info().m_fog.m_color);   // b, g, r, a
            f.plain[0] = c[2] / 255.0f, f.plain[1] = c[1] / 255.0f, f.plain[2] = c[0] / 255.0f;
            f.mapId = MapId();
            f.underwater = UnderwaterLiquid() != 0;
            f.held = g_heldThisFrame;
            wall::Draw(f);
        }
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
        // The view's end on retail maps (RetailViewDistance), before anything below returns.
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
                if (const GxNative* gx = NativeNow(); gx && gx->ApiVersion() >= 3) {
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

    void WorldSceneEnd()
    {
        if (ViewRows(g_sceneToView, g_sceneToWorld))
            g_sceneRowsFrame = g_frames;
        // The projection too, for a native pass at the world's end (the Direct3D 9 pass has wxl.scene's), and for the
        // native wall's.
        if (g_frameNative || NativeNow()) {
            g_sceneProjection = ReadProjection();
            if (g_sceneProjection.valid)
                g_sceneProjectionFrame = g_frames;
        }
    }

    void ConfigureNative(bool on)
    {
        if (on != g_nativeOn)
            wxl::Log::Info("retail fog: RetailFogNative {} (the height fog as the native pass {} under a renderer of the GX stream)",
                           on ? "on" : "off", kNativeProgram);
        g_nativeOn = on;
    }

    void ConfigureHold(bool hold)
    {
        if (hold != g_holdOn)
            wxl::Log::Info("retail fog: RetailFogHoldLight {} (the last light state at the camera held where wxl.light has none)", hold ? "on" : "off");
        g_holdOn = hold;
    }

    void ConfigureHeightCurve(bool linear)
    {
        if (linear != g_linearCurve)
            wxl::Log::Info("retail fog: RetailFogLinearHeightCurve {} (FogHeightCoefficients all 0 read {})", linear ? "on" : "off",
                           linear ? "as the line" : "as they are: the height fog whole at every height");
        g_linearCurve = linear;
    }

    bool LastFogRecord(FogRecord& out)
    {
        if (g_recordFrame != g_frames)
            return false;
        out = g_record;
        return true;
    }
}
