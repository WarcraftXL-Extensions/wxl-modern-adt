// SPDX-License-Identifier: GPL-3.0-or-later
// wxl-modern-adt: terrain files of newer clients read natively by the client. Entry point.

#include "ModernAdt.hpp"
#include "DeviceRelease.hpp"
#include "draw/DiagnosticsSettings.settings.hpp"
#include "draw/Programs.hpp"
#include "draw/TerrainLights.hpp"
#include "far/FarSettings.settings.hpp"
#include "fog/FogSettings.settings.hpp"
#include "fog/SharedLights.hpp"
#include "format/Tables.hpp"
#include "native/Install.hpp"
#include "native/NativeSettings.settings.hpp"
#include "sound/SoundSettings.settings.hpp"
#include "water/WaterSettings.settings.hpp"
#include "native/SplitReads.hpp"
#include "draw/TerrainStats.hpp"
#include "bind/Liquids.hpp"
#include "water/RetailWater.hpp"
#include "fog/RetailFog.hpp"
#include "sound/play/SoundEmitters.hpp"
#include "effects/WaterEffects.hpp"
#include "wxl/offsets/Liquid.hpp"

using namespace wxl;

class ModernAdt : public Extension
{
    Settings<ModernAdtNativeSettings> m_native;
    Settings<ModernAdtFarSettings> m_far;
    Settings<ModernAdtFogSettings> m_fog;
    Settings<ModernAdtWaterSettings> m_water;
    Settings<ModernAdtSoundSettings> m_sound;
    Settings<ModernAdtDiagnosticsSettings> m_diagnostics;
    Listener m_follow;

    void OnStart() override
    {
        m_native.Start();
        m_far.Start();
        m_fog.Start();
        m_water.Start();
        m_sound.Start();
        m_diagnostics.Start();
        size_t handlers = 0;
        wxl_modern_adt::format::EachHandler([&](const wxl_modern_adt::format::Handler&) { ++handlers; });
        Log::Info("terrain readers: {} chunk handlers", handlers);
        wxl_modern_adt::bind::SetSettingsProbe([](uint32_t type) {
            return static_cast<const wxl_modern_adt::client::Liquid::CMaterialSettings*>(
                reinterpret_cast<wxl::offsets::Liquid::CSettingsBank::GetSettingsFn>(wxl::offsets::Liquid::CSettingsBank::GetSettings)(type));
        });
        // The extension's own programs compiled (or read from the cache) before the client makes its device; a family that
        // cannot be made leaves its draws to the client's programs, and its pass off.
        if (m_native.Values().Enabled)
            wxl_modern_adt::draw::programs::Adopt(wxl_modern_adt::draw::programs::Build({}));
        wxl_modern_adt::InstallNative(m_native.Values(), m_far.Values(), m_fog.Values(), m_water.Values(), m_sound.Values(),
                                      m_diagnostics.Values());
        // Changed() is raised for each setting of the extension, whichever group holds it, once every group has taken the
        // new value: one listener per user of the settings follows them all.
        m_follow = On(m_native.Changed(), [this](const auto&) { Follow(); });
        // The terrain's vertex program with the scene's map lights (wxl.maplight).
        if (m_native.Values().Enabled)
            wxl_modern_adt::draw::terrainlights::Install();
    }

    /// The replaced functions' and the passes' settings, followed live.
    void Follow()
    {
        wxl_modern_adt::FollowSettings(m_native.Values(), m_fog.Values(), m_water.Values(), m_diagnostics.Values());
    }

    // The retail water: the device of the world pass, and the scene's colour copied before each liquid pass.
    // The retail fog: the opaque world drawn without the client's fog, then the height fog and the fog volumes at the second
    // liquid pass, before the water copies the scene (so the water refracts them).
    // The scene's map lights (wxl.maplight) near the camera are uploaded to the renderer's passes once a frame.
    void OnWorldRender(void* device) override
    {
        if (m_native.Values().Enabled)
            wxl_modern_adt::fog::UploadSharedLights();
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
    }
    void OnDeviceLost(void*, void*) override { wxl_modern_adt::ReleaseDefault("OnDeviceLost"); }

    // The retail sound emitters: their lines follow the listener, their tiles told; the map's tally on leaving it.
    void OnUpdate(float, uint32_t) override { wxl_modern_adt::sound::Update(); }
    // The water effects' tally too, and the split tiles'.
    void OnWorldLeave(MapId) override
    {
        wxl_modern_adt::native::SplitSummary();
        wxl_modern_adt::sound::Summary();
        wxl_modern_adt::effects::Summary();
        wxl_modern_adt::fog::ForgetSharedLights();
    }
};

Export<ModernAdt> extension;
