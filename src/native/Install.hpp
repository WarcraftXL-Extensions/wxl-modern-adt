// SPDX-License-Identifier: GPL-3.0-or-later
// The replaced function groups, installed by the settings that name them.

#pragma once

#include "draw/DiagnosticsSettings.settings.hpp"
#include "far/FarSettings.settings.hpp"
#include "fog/FogSettings.settings.hpp"
#include "gen/Types.gen.hpp"
#include "native/NativeSettings.settings.hpp"
#include "post/PostSettings.settings.hpp"
#include "sound/SoundSettings.settings.hpp"
#include "water/WaterSettings.settings.hpp"

namespace wxl_modern_adt
{
    void InstallNative(const ModernAdtNativeSettings& nativeSettings, const ModernAdtFarSettings& farSettings,
                       const ModernAdtFogSettings& fogSettings, const ModernAdtWaterSettings& waterSettings,
                       const ModernAdtSoundSettings& soundSettings, const ModernAdtPostSettings& postSettings,
                       const ModernAdtDiagnosticsSettings& diagnosticsSettings);
    /// The settings followed while the client runs (the blend meshes, the passes and the diagnostics).
    void FollowSettings(const ModernAdtNativeSettings& nativeSettings, const ModernAdtFogSettings& fogSettings,
                        const ModernAdtWaterSettings& waterSettings, const ModernAdtPostSettings& postSettings,
                        const ModernAdtDiagnosticsSettings& diagnosticsSettings);
}
