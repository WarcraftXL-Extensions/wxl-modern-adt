// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's frame: the device and the copy of the scene's colour at each liquid pass, the native passes under a
// renderer of the GX stream, the minute's lines and the install (see RetailWater.hpp).

#include "water/RetailWater.hpp"

#include "water/WaterShared.hpp"

#include "draw/PassClock.hpp"
#include "draw/Programs.hpp"
#include "fog/RetailFog.hpp"
#include "fog/SharedLights.hpp"
#include "lights/MapLightUse.hpp"
#include "water/NativeWater.hpp"
#include "water/WaterDevice.hpp"

#include "wxl/GxNative.hpp"
#include "wxl/Hook.hpp"
#include "wxl/Light.hpp"
#include "wxl/Log.hpp"
#include "wxl/Scene.hpp"
#include "wxl/SceneFog.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/Liquid.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>

namespace wxl_modern_adt::water
{
    using namespace detail;

    namespace
    {
        namespace off = ::wxl::offsets;

        bool g_installed = false;

        bool g_nativeOn = true;
        bool g_nativeNoiseSent = false;
        bool g_nativeTold = false;
        uint32_t g_nativeLastHostFrame = 0;
        uint32_t g_nativeLastRefusal = 0;

        struct NativeWaterMinute
        {
            uint64_t frames = 0;
            uint64_t shaded = 0;
            uint64_t draws = 0;
            uint64_t refused = 0;
            std::string why;
        } g_nativeMinute;
        draw::MinuteGate g_nativeGate;

        constexpr uintptr_t kDnInfo = off::DayNight::g_dnInfo;
        constexpr uintptr_t kLight0Dir = 0x170;

        wxl::GxNative* NativeNow()
        {
            static const wxl::Service<wxl::GxNative> native;
            return native.Get();
        }

        lights::MapLightUse& MapLights()
        {
            static lights::MapLightUse use("the native water's lamps");
            return use;
        }

        double QpcSeconds()
        {
            static LARGE_INTEGER freq{}, start{};
            LARGE_INTEGER now;
            if (!freq.QuadPart) {
                QueryPerformanceFrequency(&freq);
                QueryPerformanceCounter(&start);
            }
            QueryPerformanceCounter(&now);
            return static_cast<double>(now.QuadPart - start.QuadPart) / static_cast<double>(freq.QuadPart);
        }

        uint32_t SubmitNativePass(wxl::GxNative& gx, const native::PassDesc& desc, const void* params, uint32_t paramBytes)
        {
            WXL_GxNativePass pass = wxl::GxNative::Make(desc.name, desc.hasParams ? params : nullptr, desc.hasParams ? paramBytes : 0u);
            pass.flags = desc.flags;
            std::memcpy(pass.rect, desc.rect, sizeof pass.rect);
            pass.inputCount = desc.inputCount;
            pass.inputs = desc.inputCount ? desc.inputs : nullptr;
            return gx.Pass(pass);
        }

        void TellNativeMinute()
        {
            const NativeWaterMinute m = g_nativeMinute;
            g_nativeMinute = {};
            if (!m.frames && !m.shaded && !m.refused)
                return;
            wxl::Log::Info("retail water (native): last minute: {} frames, {} shaded ({} water draws), {} refused{}",
                           m.frames, m.shaded, m.draws, m.refused, m.why.empty() ? std::string() : " (" + m.why + ")");
        }

        draw::MinuteGate g_waterGate;
        bool g_told[kReasons] = {};

        template <class T>
        void Release(T*& p)
        {
            if (p)
                p->Release();
            p = nullptr;
        }

        void TellWaterMinute()
        {
            const WaterMinute m = g_waterMinute;
            g_waterMinute = {};
            if (!m.copies.calls && !m.retail.calls && !m.client.calls)
                return;
            const double frames = m.frames ? static_cast<double>(m.frames) : 1.0;
            wxl::Log::Info("retail water: last minute: {} frames; {} copies of the scene's colour (one a liquid pass), {} read by a retail "
                           "draw, {} for nothing; their processor time {:.4f} ms a frame (worst {:.3f} ms; the GPU's copy itself not "
                           "measured); liquid Draws: {} by our programs, {:.4f} ms a frame (worst {:.3f}), {} by the client's, {:.4f} ms "
                           "a frame (the client's Draw below ours in both)",
                           m.frames, m.copies.calls, m.copiesUsed, m.copies.calls - (std::min)(m.copiesUsed, m.copies.calls),
                           m.copies.Ms() / frames, m.copies.WorstMs(), m.retail.calls, m.retail.Ms() / frames, m.retail.WorstMs(),
                           m.client.calls, m.client.Ms() / frames);
        }
    }

    namespace detail
    {
        bool g_on = true;
        bool g_nativePassArmed = false;
        bool g_nativeDepthOnly = false;
        uint32_t g_nativeDrawsThisFrame = 0;
        uint32_t g_nativeOceanCount = 0;
        double g_nativeOceanZSum = 0.0;
        native::FrameData g_nativeFrame{};

        IDirect3DDevice9* g_device = nullptr;

        IDirect3DTexture9* g_copy = nullptr;
        UINT g_copyW = 0, g_copyH = 0;
        D3DFORMAT g_copyFormat = D3DFMT_UNKNOWN;
        uint32_t g_copyFrame = 0;
        int g_copyPass = -1;
        bool g_copyDone = false;
        int g_pass = -1;

        WaterMinute g_waterMinute;
        bool g_copyUsed = false;             ///< the current copy was read by a retail draw

        void Tell(Reason reason, const char* why)
        {
            if (g_told[reason])
                return;
            g_told[reason] = true;
            wxl::Log::Warn("retail water: the client's water draws: {}", why);
        }

        wxl::Scene* SceneNow()
        {
            static const wxl::Service<wxl::Scene> scene;
            return scene.Get();
        }
    }

    void Configure(bool on)
    {
        if (on != g_on)
            for (bool& told : g_told)
                told = false;
        g_on = on;
    }

    void ConfigureNative(bool on)
    {
        if (on != g_nativeOn)
            wxl::Log::Info("retail water: RetailWaterNative {} (native passes {} / {} / {} under a renderer of the GX stream)",
                           on ? "on" : "off", native::kProgramNoise, native::kProgramDepth, native::kProgramShade);
        g_nativeOn = on;
    }

    bool NativeDepthOnly() { return g_nativeDepthOnly; }

    void FlushAfter(int pass)
    {
        if (pass != 1 || !g_nativePassArmed)
            return;
        g_nativePassArmed = false;
        g_nativeDepthOnly = false;
        if (!g_nativeDrawsThisFrame)
            return;
        wxl::GxNative* gx = NativeNow();
        if (!gx || !gx->Available() || gx->ApiVersion() < 3)
            return;
        if (g_nativeOceanCount)
            g_nativeFrame.ocean.avgZ = static_cast<float>(g_nativeOceanZSum / static_cast<double>(g_nativeOceanCount));
        else
            g_nativeFrame.ocean.avgZ = 0.0f;

        // The retail fog's record of wxl.scene.fog, when this frame's fog passes drew with it (the water is fogged as they are).
        g_nativeFrame.hasFogRecord = false;
        if (fog::RecordDrawn()) {
            static const wxl::Service<wxl::SceneFog> sceneFog;
            if (const wxl::SceneFog* fogState = sceneFog.Get()) {
                const WXL_SceneFogState state = fogState->State();
                g_nativeFrame.hasFogRecord =
                    state.structSize >= offsetof(WXL_SceneFogState, record) + sizeof state.record && state.recordValid;
                if (g_nativeFrame.hasFogRecord)
                    std::memcpy(g_nativeFrame.fogRecord.f, state.record, sizeof g_nativeFrame.fogRecord.f);
            }
        }
        const bool sharedLights = (gx->ApiVersion() >= 4) && fog::SharedLightsActive(*gx);
        if (sharedLights) {
            // Shared lights (v4): read point/spot lights from NativeFrame::lights BDA instead of duplicating up to 3,072 B in NPAS params.
            g_nativeFrame.lampCount = 0;
        } else {
            const WXL_GxNativeScene sceneNow = gx->Scene();
            if (sceneNow.world) {
                // The scene's map lights nearest the camera, within 180 yards, positions in world coordinates (origin 0).
                static const float origin[3] = {0.0f, 0.0f, 0.0f};
                const wxl::MapLight* map = MapLights().Get();
                WXL_MapLightRows lamps[native::kMaxLamps];
                const uint32_t n = map ? map->Near(sceneNow.camera, 180.0f, origin, lamps, native::kMaxLamps) : 0u;
                g_nativeFrame.lampCount = n;
                for (uint32_t k = 0; k < n; ++k)
                    std::memcpy(g_nativeFrame.lampRows[k * 4u], &lamps[k], sizeof(lamps[k]));
            } else {
                g_nativeFrame.lampCount = 0;
            }
        }
        const native::Params params = native::BuildParams(g_nativeFrame);
        const native::PassDesc shade = native::DescribeShade(g_nativeFrame.width, g_nativeFrame.height, sharedLights);
        const uint32_t res = SubmitNativePass(*gx, shade, params.rows, params.Bytes());
        if (res != WXL_GX_NATIVE_OK) {
            ++g_nativeMinute.refused;
            const char* e = gx->LastError();
            g_nativeMinute.why = (e && *e) ? e : "water_shade refused";
            if (res != g_nativeLastRefusal) {
                g_nativeLastRefusal = res;
                wxl::Log::Warn("retail water (native): {} refused ({}: {})", native::kProgramShade, res, g_nativeMinute.why);
            }
            return;
        }
        g_nativeLastRefusal = 0;
        ++g_nativeMinute.shaded;
        g_nativeMinute.draws += g_nativeDrawsThisFrame;
        if (!g_nativeTold) {
            g_nativeTold = true;
            wxl::Log::Info("retail water (native): active on {}x{} (wxl.gxnative v{}): {} water draws this frame (river {}, ocean {}, oceanZ {:.2f}, "
                           "height fog {}); GPU times in renderer log (\"by program: wxl-modern-adt/water_...\")",
                           g_nativeFrame.width, g_nativeFrame.height, gx->ApiVersion(), g_nativeDrawsThisFrame,
                           g_nativeFrame.river.present ? "yes" : "no", g_nativeFrame.ocean.present ? "yes" : "no",
                           g_nativeFrame.ocean.avgZ, g_nativeFrame.hasFogRecord ? "on" : "off");
        }
    }

    void Install()
    {
        if (g_installed)
            return;
        g_installed = true;
        const bool spec = g_drawSpec.Attach("Liquid::CMaterialWater::Draw", off::Liquid::CMaterialWater::Render, &DrawSpec);
        const bool noSpec = g_drawNoSpec.Attach("Liquid::CMaterialWaterNoSpec::Draw", off::Liquid::CMaterialWaterNoSpec::Render, &DrawNoSpec);
        if (!spec || !noSpec)
            wxl::Log::Warn("retail water: the client's water Draws could not be attached ({}, {}): the client's water draws", spec, noSpec);
        if (!g_drawMagma.Attach("Liquid::CMaterialMagma::Draw", off::Liquid::CMaterialMagma::Render, &DrawMagma))
            wxl::Log::Warn("retail surface: the client's magma Draw could not be attached: the surface liquids keep the client's magma");
    }

    void WorldRender(void* device)
    {
        g_nativePassArmed = false;
        g_nativeDepthOnly = false;
        ++g_waterMinute.frames;
        if (g_waterGate.Due())
            TellWaterMinute();
        if (g_nativeGate.Due())
            TellNativeMinute();
        auto* d = static_cast<IDirect3DDevice9*>(device);
        if (d && d != g_device) {
            Release(g_copy);
            ReleaseNatives();
            g_ati2 = -1;
            g_device = d;
        }
    }

    void LiquidPass(int pass)
    {
        g_pass = pass;
        if (pass == 1 && g_on && g_nativeOn && !g_device) {
            g_nativePassArmed = false;
            g_nativeDepthOnly = false;
            g_nativeDrawsThisFrame = 0;
            g_nativeOceanCount = 0;
            g_nativeOceanZSum = 0.0;
            wxl::GxNative* gx = NativeNow();
            if (!gx || !gx->Available() || gx->ApiVersion() < 3)
                return;
            ++g_nativeMinute.frames;
            const WXL_GxNativeFrame nf = gx->Frame();
            const WXL_GxNativeScene sc = gx->Scene();
            if (!nf.inFrame || !nf.width || !nf.height || !sc.world)
                return;
            static const wxl::Service<wxl::Light> lights;
            const wxl::Light* lightSvc = lights.Get();
            WXL_LightState light{};
            if (!lightSvc || !lightSvc->Table()->Current || !lightSvc->Table()->Current(&light) || !light.valid)
                return;
            if (!g_nativeNoiseSent || nf.frame < g_nativeLastHostFrame) {
                const uint32_t nr = SubmitNativePass(*gx, native::DescribeNoise(), nullptr, 0);
                if (nr != WXL_GX_NATIVE_OK) {
                    ++g_nativeMinute.refused;
                    const char* e = gx->LastError();
                    g_nativeMinute.why = (e && *e) ? e : "water_noise refused";
                    return;
                }
                g_nativeNoiseSent = true;
            }
            g_nativeLastHostFrame = nf.frame;
            const uint32_t dr = SubmitNativePass(*gx, native::DescribeDepth(nf.width, nf.height), nullptr, 0);
            if (dr != WXL_GX_NATIVE_OK) {
                ++g_nativeMinute.refused;
                const char* e = gx->LastError();
                g_nativeMinute.why = (e && *e) ? e : "water_depth refused";
                return;
            }
            g_nativeFrame = {};
            g_nativeFrame.width = nf.width;
            g_nativeFrame.height = nf.height;
            g_nativeFrame.seconds = sc.seconds > 0.0 ? sc.seconds : QpcSeconds();
            const auto* dir = reinterpret_cast<const float*>(kDnInfo + kLight0Dir);
            g_nativeFrame.sunDir[0] = -dir[0];
            g_nativeFrame.sunDir[1] = -dir[1];
            g_nativeFrame.sunDir[2] = -dir[2];
            g_nativeFrame.light = light;
            g_nativePassArmed = true;
            return;
        }
        if ((!draw::programs::Ready(draw::programs::Feature::RetailWater) && !draw::programs::Ready(draw::programs::Feature::RetailSurface)) ||
            !g_on || !g_device)
            return;
        wxl::Scene* scene = SceneNow();
        if (!scene)
            return;
        const WXL_SceneFrame frame = scene->Frame();
        // The frame counter moves at the world pass's start: this handler may run before wxl-modern-scene's own. Each liquid
        // pass copies what is drawn by then: the water is in the second (transparent) one, after the opaque models.
        if (!frame.frame || (g_copyDone && g_copyFrame == frame.frame && g_copyPass == pass))
            return;
        g_copyDone = false;
        if (g_copyUsed)
            ++g_waterMinute.copiesUsed;
        g_copyUsed = false;
        const uint64_t start = draw::ClockNow();
        const bool copied = device::CopyTarget(g_device, g_copy, g_copyW, g_copyH, g_copyFormat);
        g_waterMinute.copies.Add(draw::ClockNow() - start);
        if (!copied) {
            Tell(kCopyFailed, "the scene's colour could not be copied");
            return;
        }
        g_copyDone = true;
        g_copyFrame = frame.frame;
        g_copyPass = pass;
    }

    void DeviceLost()
    {
        Release(g_copy);
        g_copyW = g_copyH = 0;
        g_copyDone = false;
    }

    void AliveDefault(std::string& out)
    {
        if (!g_copy)
            return;
        if (!out.empty())
            out += ", ";
        out += "the retail water's copy of the scene";
    }
}
