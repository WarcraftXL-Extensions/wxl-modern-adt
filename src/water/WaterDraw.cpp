// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's draw: the client's water Draws followed, our rows and programs given to them for the length of the call,
// and the scene's copy bound on the samplers the client's water does not use (see RetailWater.hpp).
//
// The device is a pure device: nothing is read back from it. The client's own states, textures and rows go through its
// device (CGxDevice), whose cache stays true: the programs are the globals the client's Draw binds through RsSet, our rows
// go through its shader constant rows. The two textures of the scene are bound on samplers the client's water does not
// use (12 and 13) straight on the Direct3D device (water/WaterDevice), then given back as the client's cache holds them:
// the texture it sent, its cached sampler states marked unknown. No state block (BeginStateBlock writes the device's vtable
// back whole, taking the core's Reset and Present detours out).

#include "water/WaterShared.hpp"

#include "draw/ClientTexture.hpp"
#include "draw/Gx.hpp"
#include "draw/Programs.hpp"
#include "water/NativeWater.hpp"
#include "water/WaterDevice.hpp"
#include "water/WaterModel.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Light.hpp"
#include "wxl/Log.hpp"
#include "wxl/Scene.hpp"
#include "wxl/d3d9/SceneDepth.hpp"
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/Liquid.hpp"

#include <cmath>
#include <cstring>

namespace wxl_modern_adt::water::detail
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        /// ATI2's channels as the GPU reads them: BC5's first block (X) comes back in green, its second (Y) in red (proved by the
        /// device test, tests/WaterDeviceTest.cpp: a block of X 255, Y 0 drawn as (0, 255)); decoded textures keep X in red.
        constexpr bool kAti2Swapped = true;
        bool g_reflectionsTold = false;

        /// The water's draw by our programs, or false when the client's must draw it.
        bool Ready(Liquid::CMaterialSettings* settings, bool spec, wxl::Scene*& scene, WXL_SceneFrame& frame, WXL_LightState& light,
                   CGxShader* (&vertex)[4], CGxShader*& pixel)
        {
            if (!draw::programs::Ready(draw::programs::Feature::RetailWater) || !g_on || !g_device || !settings)
                return false;
            scene = SceneNow();
            if (!scene) {
                Tell(kNoScene, "wxl.scene is not published (wxl-modern-scene not installed)");
                return false;
            }
            frame = scene->Frame();
            if (!frame.valid || frame.stage < WXL_SCENE_STAGE_OPAQUE || !scene->DepthTexture()) {
                Tell(kSceneOff, "the scene's depth is not available (see wxl-modern-scene's lines: multisampling, no INTZ)");
                return false;
            }
            if (!g_copyDone || g_copyFrame != frame.frame || g_copyPass != g_pass || !g_copy) {
                Tell(kNoCopy, "no copy of the scene's colour in this liquid pass");
                return false;
            }
            if (g_copyW != frame.width || g_copyH != frame.height) {
                Tell(kSizes, "the scene's colour and depth differ in size");
                return false;
            }
            for (uint32_t k = 0; k < 4; ++k)
                if (!(vertex[k] = draw::programs::RetailWaterVertex(k))) {
                    Tell(kPrograms, "a retail water program was refused");
                    return false;
                }
            if (!(pixel = draw::programs::RetailWaterPixel(spec ? 1u : 0u))) {
                Tell(kPrograms, "a retail water program was refused");
                return false;
            }
            static const wxl::Service<wxl::Light> lights;
            const wxl::Light* service = lights.Get();
            if (!service || !service->Table()->Current(&light) || !light.valid) {
                Tell(kNoLight, "wxl.light has no light state here (its colours and alphas feed the water)");
                return false;
            }
            if (!SlotSettled(kColourSlot) || !SlotSettled(wxl::d3d9::kSceneDepthSampler)) {
                Tell(kSlots, "samplers 12 and 13 hold a texture the client has not sent yet");
                return false;
            }
            return true;
        }

        void RecordNativeDraw(TypeInfo& info, bool spec, const void* sphere)
        {
            ReadFlow(info);
            const bool flat = info.coefficientRead && !info.normalName[0];
            native::LayerData& dst = info.ocean ? g_nativeFrame.ocean : g_nativeFrame.river;
            // Deterministic selection across camera rotations: prefer the lowest LiquidType ID
            // (never dependent on frustum draw order, eliminating angle-based parameter pops).
            const bool take = !dst.present || (info.type > 0 && (dst.typeId == 0 || info.type < dst.typeId));
            if (take) {
                dst.present = true;
                dst.typeId = info.type;
                dst.specWeight = spec ? 1.0f : 0.82f;
                dst.colours = ColoursOf(g_nativeFrame.light, info.ocean);
                std::memcpy(dst.coefficient, info.coefficient, sizeof dst.coefficient);
                dst.waves = info.waves;
                if (flat)
                    dst.waves.normalScale = 0.0f;
                else if (dst.waves.normalScale <= 0.0f && !info.coefficientRead)
                    dst.waves.normalScale = 0.75f;
                dst.depthScale = info.depthScale;
                // Keep shoreline foam available for deep-water shores (shader suppresses foam on shallow puddles via depth neighborhood).
                const float baseFoam = info.foamOwn ? info.waves.foam : (info.coefficientRead ? 0.55f : 0.60f);
                dst.foamWeight = baseFoam;
                dst.still = info.liquidObject && info.flowSpeed == 0.0f;
                dst.flowSpeed = info.liquidObject ? info.flowSpeed : 0.0f;
                dst.flowDirection = info.flowDirection;
            } else if (spec) {
                dst.specWeight = 1.0f;
            }
            if (info.ocean && sphere) {
                const float z = static_cast<const float*>(sphere)[2];
                if (std::isfinite(z)) {
                    g_nativeOceanZSum += static_cast<double>(z);
                    ++g_nativeOceanCount;
                }
            }
            ++g_nativeDrawsThisFrame;
        }

        void Draw(wxl::Hook<DrawFn>& next, bool spec, uintptr_t vertexGlobals, uintptr_t pixelGlobal, void* self, void* edx, void* env,
                  void* geom, void* anim, void* camera, void* world, void* sphere, Liquid::CMaterialSettings* settings)
        {
            if (g_nativePassArmed && !g_device && settings) {
                RecordNativeDraw(InfoOf(settings), spec, sphere);
                g_copyUsed = true;
                g_nativeDepthOnly = true;
                next(self, edx, env, geom, anim, camera, world, sphere, settings);
                g_nativeDepthOnly = false;
                return;
            }
            wxl::Scene* scene = nullptr;
            WXL_SceneFrame frame{};
            WXL_LightState light{};
            CGxShader* vertex[4] = {};
            CGxShader* pixel = nullptr;
            if (!Ready(settings, spec, scene, frame, light, vertex, pixel)) {
                next(self, edx, env, geom, anim, camera, world, sphere, settings);
                return;
            }

            TypeInfo& info = InfoOf(settings);
            // Each type on its own: one whose normal map is still loading draws as the client's water this frame and is
            // asked again at the next; one that names none draws flat (cb1[38].w taken as 0: the retail program's normal is
            // then (0, 0, 1) whatever the texture reads), on the foam's texture or else the scene's own textures' sampler.
            float foamWeight = 0.0f;
            CGxTex* foamMap = FoamOf(info, foamWeight);
            if (!foamMap)
                foamWeight = 0.0f;   // not loaded yet, or no foam: weighed 0
            const bool flat = !info.normalName[0];
            // A BC5 normal map the client cannot make: ours on s11 (the client's sampler 2 then holds the stand-in below).
            IDirect3DTexture9* native = !flat ? NativeNormalOf(info.normalName) : nullptr;
            // A flat type still binds a texture on the normal map's sampler (read with a strength of 0): its foam, else the
            // water rows' normal map (LiquidType 1's Texture[2]).
            static void* flatStandIn = nullptr;
            static bool flatStandInTried = false;
            CGxTex* normalMap = !flat && !native ? NormalMapOf(info)
                              : foamMap ? foamMap : TextureOf("XTextures\\ocean\\newoceanbump.blp", flatStandIn, flatStandInTried);
            if (flat && !info.normalMissingTold) {
                info.normalMissingTold = true;
                wxl::Log::Warn("retail water: type {} ({}) names no normal map (LiquidType Texture[2]): drawn with a flat surface", info.type,
                               info.name);
            }
            if (!normalMap) {
                Tell(kNormalMap, flat ? "a type without a normal map waits for the texture it draws flat on"
                                      : "a type's normal map is loading: that type draws as the client's water until it is there");
                next(self, edx, env, geom, anim, camera, world, sphere, settings);
                return;
            }
            const Colours colours = ColoursOf(light, info.ocean);
            TellType(info, spec, light, colours, frame);

            // Our pixel rows (RetailWater.hlsl): kept by the client's device until its draw sends them.
            const float range = frame.zMax - frame.zMin;
            float rows[kRows][4] = {
                {info.coefficient[0], info.coefficient[1], info.coefficient[2], info.coefficient[3]},
                {colours.shallow.r, colours.shallow.g, colours.shallow.b, colours.shallow.a},
                {colours.deep.r, colours.deep.g, colours.deep.b, colours.deep.a},
                {colours.sky.r, colours.sky.g, colours.sky.b, info.depthScale},
                {frame.zMin, range != 0.0f ? 1.0f / range : 1.0f, frame.projA, frame.projB},
                {1.0f / static_cast<float>(frame.width), 1.0f / static_cast<float>(frame.height), 0.0f, 0.0f},
                // cb1[36].w: Float[10]; cb1[38].y: 1 (no column left for it; not confirmed); cb1[38].w: Float[6]; cb1[39].w: 1 (not confirmed).
                {info.waves.colourScale, 1.0f, flat ? 0.0f : info.waves.normalScale, 1.0f},
                // The second octave (cb1[33].w * 32): Float[4]; the foam (cb1[36].y): Float[7]; cb1[39].z: 1 (not confirmed).
                {info.waves.octave, foamWeight, 1.0f, 0.0f},
                {1.0f, static_cast<float>(kReflectionSteps), native ? 1.0f : 0.0f,
                 native && g_nativeMode == 1 && g_ati2 == 1 && kAti2Swapped ? 1.0f : 0.0f},
                {frame.viewport[0], frame.viewport[1], frame.viewport[2] - frame.viewport[0], frame.viewport[3] - frame.viewport[1]},
                {}, {}, {}, {},
            };
            // The projection the client's water Draw gives its vertex program (c0-c3): the device's projection
            // (CGxDevice::m_projNative), its third row negated when the device's API (m_api) is 0 (CMaterialWater::Draw,
            // CGxDevice::DeviceApi).
            {
                const auto* gx = reinterpret_cast<const uint8_t*>(draw::gx::Device());
                std::memcpy(&rows[10][0], gx + off::CGxDevice::fields::m_projNative, sizeof(float) * 16);
                if (*reinterpret_cast<const int32_t*>(gx + off::CGxDevice::fields::m_api) == 0)
                    for (int k = 0; k < 4; ++k)
                        rows[12][k] = -rows[12][k];
            }
            if (!g_reflectionsTold) {
                g_reflectionsTold = true;
                wxl::Log::Info("retail water: screen reflection on, march of {} steps ("
                               "not retail: steps growing to 128 yards against the scene's depth, three halvings, a hit faded by "
                               "the screen's edges only), then retail's one read of the scene's colour 128 yards along the reflected ray "
                               "faded by its height and the screen's edges, else the sky (procwaterabove 045.asm l.188-213); no planar pass",
                               kReflectionSteps);
            }
            draw::gx::Rows(GxSh_Pixel, kFirstRow, &rows[0][0], kRows);

            // Our vertex rows: the instance's world matrix (identity when the geometry says so, as the client's Draw asks it:
            // geom->vtable[4](world)), the two layers' matrices, their scrolls.
            const bool identity = reinterpret_cast<bool(__fastcall*)(void*, void*, void*)>(
                (*reinterpret_cast<void* const* const*>(geom))[4])(geom, nullptr, world);
            float vrows[7][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
            if (!identity && world)
                std::memcpy(vrows, world, sizeof(float) * 16);
            float ma[4], mb[4];
            LayerMatrix(info.waves.scaleA, info.waves.angleA, ma);
            LayerMatrix(info.waves.scaleB, info.waves.angleB, mb);
            const float seconds = static_cast<float>(static_cast<double>(GetTickCount64() % 3600000ull) / 1000.0);
            for (int k = 0; k < 4; ++k) {
                vrows[4][k] = ma[k];
                vrows[5][k] = mb[k];
            }
            ReadFlow(info);
            // Two motions. The waves (the two layers' opposed scrolls, Float[2] and Float[8]) always, at kStillWaterWaves of
            // their speed where the water has no current; the current's drift on top: FlowSpeed yards a second along
            // FlowDirection (degrees), one same world motion for both layers and the foam (the units of both columns are not confirmed).
            const bool still = info.liquidObject && info.flowSpeed == 0.0f;
            const float waveShare = still ? kStillWaterWaves : 1.0f;
            const float speedA = info.waves.speedA * kWaveSpeedScale * waveShare;
            const float speedB = info.waves.speedB * kWaveSpeedScale * waveShare;
            const float flow = info.liquidObject ? info.flowSpeed : 0.0f;
            if (!info.flowTold) {
                info.flowTold = true;
                TellFlow(info, speedA, speedB, flow);
            }
            float driftRows[2][4] = {};
            if (flow != 0.0f) {
                const double yards = static_cast<double>(flow) * static_cast<double>(seconds);
                const double angle = static_cast<double>(info.flowDirection) * 0.017453292519943295;
                // Yards to the layers' cells / 32 (RetailWater.hlsl), through each layer's matrix; layer B runs on -(p + 0.5).
                const double dx = yards * std::cos(angle) / (4.1666667 * 32.0), dy = yards * std::sin(angle) / (4.1666667 * 32.0);
                auto wrap = [](double v) { return static_cast<float>(v - std::floor(v)); };
                // The pattern at p now is the one at p - d before: layer A takes -M_A d, layer B (on -(p + 0.5)) +M_B d.
                driftRows[0][0] = wrap(-(ma[0] * dx + ma[1] * dy));
                driftRows[0][1] = wrap(-(ma[2] * dx + ma[3] * dy));
                driftRows[0][2] = wrap(mb[0] * dx + mb[1] * dy);
                driftRows[0][3] = wrap(mb[2] * dx + mb[3] * dy);
                driftRows[1][0] = wrap(-yards * std::cos(angle) / kFoamTileYards);
                driftRows[1][1] = wrap(-yards * std::sin(angle) / kFoamTileYards);
            }
            vrows[6][0] = ScrollOffset(speedA, seconds);
            vrows[6][1] = ScrollOffset(speedB, seconds);
            vrows[6][2] = seconds * waveShare;   // the foam's wobble time, slowed with the waves on still water
            vrows[6][3] = kFoamTileYards;
            draw::gx::Rows(GxSh_Vertex, 46, &vrows[0][0], 7);
            draw::gx::Rows(GxSh_Vertex, 53, &driftRows[0][0], 2);

            auto** vertexSlots = reinterpret_cast<CGxShader**>(vertexGlobals);
            auto** pixelSlot = reinterpret_cast<CGxShader**>(pixelGlobal);
            CGxShader* savedVertex[4];
            for (uint32_t k = 0; k < 4; ++k) {
                savedVertex[k] = vertexSlots[k];
                vertexSlots[k] = vertex[k];
            }
            CGxShader* savedPixel = *pixelSlot;
            *pixelSlot = pixel;

            // The normal map on sampler 2 through the client's device, inside our own push and pop of its states.
            reinterpret_cast<off::CGxDevice::RsPushFn>(off::CGxDevice::RsPush)(draw::gx::Device(), nullptr);
            draw::gx::Bind(GxRs_Texture2, normalMap);
            draw::gx::Bind(GxRs_Texture3, foamMap ? foamMap : normalMap);
            device::BindScene(g_device, g_copy, static_cast<IDirect3DTexture9*>(scene->DepthTexture()));
            g_copyUsed = true;
            if (native)
                device::BindNormal(g_device, native);

            next(self, edx, env, geom, anim, camera, world, sphere, settings);

            RestoreSlots();
            if (native) {
                CGxDevice* gx = draw::gx::Device();
                const void* sent = gx->m_hwRenderStates.m_data[GxRs_Texture0 + device::kNormalSlot].m_data.p;
                device::RestoreNormal(g_device, static_cast<IDirect3DBaseTexture9*>(draw::D3dTexture(static_cast<const CGxTex*>(sent))),
                                      wxl::d3d9::ClientSamplerStates(gx));
            }
            reinterpret_cast<off::CGxDevice::RsPopFn>(off::CGxDevice::RsPop)(draw::gx::Device(), nullptr);
            *pixelSlot = savedPixel;
            for (uint32_t k = 0; k < 4; ++k)
                vertexSlots[k] = savedVertex[k];
        }
    }

    wxl::Hook<DrawFn> g_drawSpec, g_drawNoSpec;

    // --- The draw ---

    /// Whether the client's cache holds a sampler's texture as sent (not waiting to be sent at the next draw).
    bool SlotSettled(uint32_t slot)
    {
        CGxDevice* device = draw::gx::Device();
        const auto which = static_cast<EGxRenderState>(GxRs_Texture0 + slot);
        const CGxAppRenderState& app = device->m_appRenderStates.m_data[which];
        return !app.m_dirty && app.m_value.m_data.p == device->m_hwRenderStates.m_data[which].m_data.p;
    }

    /// Samplers 12 and 13 given back as the client's cache holds them: the texture its sent state names (its device texture,
    /// CGxTex +0x38, as CGxDeviceD3d::ISetTexture 0x006A4900 binds it), its cached sampler states marked unknown.
    void RestoreSlots()
    {
        CGxDevice* gx = draw::gx::Device();
        IDirect3DBaseTexture9* restore[2] = {};
        const DWORD slots[2] = {kColourSlot, wxl::d3d9::kSceneDepthSampler};
        for (int k = 0; k < 2; ++k) {
            const void* sent = gx->m_hwRenderStates.m_data[GxRs_Texture0 + slots[k]].m_data.p;
            // A texture released before a Reset holds no Direct3D texture at +0x38 (draw::NeedsCreation): the Reset
            // left the slot empty, and so does this.
            restore[k] = static_cast<IDirect3DBaseTexture9*>(draw::D3dTexture(static_cast<const CGxTex*>(sent)));
        }
        device::RestoreSlots(g_device, restore, wxl::d3d9::ClientSamplerStates(gx));
    }

    void __fastcall DrawSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                             Liquid::CMaterialSettings* settings)
    {
        Timed([&] {
            Draw(g_drawSpec, true, off::Liquid::CMaterialWater::s_vertexShaders, off::Liquid::CMaterialWater::s_pixelShader, self, edx,
                 env, geom, anim, camera, world, sphere, settings);
        });
    }

    void __fastcall DrawNoSpec(void* self, void* edx, void* env, void* geom, void* anim, void* camera, void* world, void* sphere,
                               Liquid::CMaterialSettings* settings)
    {
        Timed([&] {
            Draw(g_drawNoSpec, false, off::Liquid::CMaterialWaterNoSpec::s_vertexShaders,
                 off::Liquid::CMaterialWaterNoSpec::s_pixelShader, self, edx, env, geom, anim, camera, world, sphere, settings);
        });
    }
}
