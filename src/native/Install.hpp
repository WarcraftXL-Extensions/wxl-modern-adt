// SPDX-License-Identifier: GPL-3.0-or-later
// The replaced function groups, installed by the settings that name them.

#pragma once

#include "ModernAdtSettings.settings.hpp"
#include "gen/Types.gen.hpp"

namespace wxl_modern_adt
{
    void InstallNative(const ModernAdtSettings& settings);
    /// The settings followed while the client runs (the blend meshes).
    void FollowSettings(const ModernAdtSettings& settings);
}
