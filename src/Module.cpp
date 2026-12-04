// SPDX-License-Identifier: GPL-3.0-or-later
// wxl-modern-adt: terrain files of newer clients read natively by the client. Entry point.

#include "ModernAdt.hpp"
#include "DeviceRelease.hpp"
#include "ModernAdtSettings.settings.hpp"
#include "format/Tables.hpp"
#include "grade/GradePass.hpp"
#include "native/Install.hpp"
#include "native/SplitReads.hpp"
#include "draw/TerrainStats.hpp"
#include "bind/Liquids.hpp"
#include "water/RetailWater.hpp"
#include "fog/RetailFog.hpp"
#include "fog/SunShafts.hpp"
#include "sound/play/SoundEmitters.hpp"
#include "effects/WaterEffects.hpp"
#include "maplight/play/MapLightScene.hpp"
#include "wxl/offsets/Liquid.hpp"

using namespace wxl;

class ModernAdt : public Extension
{
    Settings<ModernAdtSettings> m_settings;
    Listener m_follow;
    Listener m_gradeFollow;
    Listener m_mapLightsFollow;

    void OnStart() override
    {
        m_settings.Start();
        size_t handlers = 0;
        wxl_modern_adt::format::EachHandler([&](const wxl_modern_adt::format::Handler&) { ++handlers; });
        Log::Info("terrain readers: {} chunk handlers", handlers);
        wxl_modern_adt::bind::SetSettingsProbe([](uint32_t type) {
            return static_cast<const wxl_modern_adt::gen::Liquid::CMaterialSettings*>(
                reinterpret_cast<wxl::offsets::Liquid::CSettingsBank::GetSettingsFn>(wxl::offsets::Liquid::CSettingsBank::GetSettings)(type));
        });
        wxl_modern_adt::InstallNative(m_settings.Values());
        m_follow = On(m_settings.Changed(), [this](const auto&) { wxl_modern_adt::FollowSettings(m_settings.Values()); });
        Grade();
        m_gradeFollow = On(m_settings.Changed(), [this](const auto&) { Grade(); });
        if (m_settings.Values().Enabled)
            wxl_modern_adt::maplight::Install();
        MapLights();
        m_mapLightsFollow = On(m_settings.Changed(), [this](const auto&) { MapLights(); });
    }

    void OnStop() override { wxl_modern_adt::maplight::Stop(); }

    /// The retail map lights follow their settings live.
    void MapLights()
    {
        const ModernAdtSettings& s = m_settings.Values();
        wxl_modern_adt::maplight::Configure({s.Enabled, s.MapLightFlicker, s.MapLightProbe, s.MapLightTerrainSkipChoice, s.MapLightCost,
                                             s.MapLightChoiceKeep, s.MapLightTerrainKeep});
    }

    /// The colour grading pass follows its settings live.
    void Grade()
    {
        const ModernAdtSettings& s = m_settings.Values();
        wxl_modern_adt::grade::Configure(s.Enabled, static_cast<uint32_t>(s.ColorGradingForce));
    }

    // The world is drawn, the interface is not: the pass reads the image back and grades it (under a renderer of the GX stream,
    // wxl.gxnative, the renderer runs it as the native pass wxl-modern-adt/grade).
    // The retail water: the device of the world pass, and the scene's colour copied before each liquid pass.
    // The retail fog: the opaque world drawn without the client's fog, then the height fog and the fog volumes at the second
    // liquid pass, before the water copies the scene (so the water refracts them).
    // The retail map lights: a new map's made, those around the camera linked, their colours written.
    void OnWorldRender(void* device) override
    {
        wxl_modern_adt::maplight::Update();
        wxl_modern_adt::maplight::UploadSharedLights();
        wxl_modern_adt::draw::terrainstats::NewFrame();
        wxl_modern_adt::fog::WorldRender(device);
        wxl_modern_adt::water::WorldRender(device);
    }
    void OnLiquidRender(const LiquidRenderArgs& args) override
    {
        wxl_modern_adt::fog::LiquidPass(args.passType);
        wxl_modern_adt::water::LiquidPass(args.passType);
    }

    // The world's camera is still on the device: the fog wall takes its view rows (RenderWorld resets them after).
    void OnWorldSceneEnd(void*, void*) override { wxl_modern_adt::fog::WorldSceneEnd(); }

    void OnWorldRenderEnd(void* device) override
    {
        wxl_modern_adt::fog::WorldRenderEnd(device);
        wxl_modern_adt::fog::sun::Render();
        wxl_modern_adt::grade::Render(device);
    }
    void OnDeviceLost(void*, void*) override { wxl_modern_adt::ReleaseDefault("OnDeviceLost"); }
    void OnDeviceReset(void*, void*) override { wxl_modern_adt::grade::DeviceReset(); }

    // The retail sound emitters: their lines follow the listener, their tiles told; the map's tally on leaving it.
    void OnUpdate(float, uint32_t) override { wxl_modern_adt::sound::Update(); }
    // The water effects' tally too, and the split tiles'.
    void OnWorldLeave(MapId) override
    {
        wxl_modern_adt::native::SplitSummary();
        wxl_modern_adt::sound::Summary();
        wxl_modern_adt::effects::Summary();
        wxl_modern_adt::maplight::Leave();
    }
};

Export<ModernAdt> extension;
