// SPDX-License-Identifier: GPL-3.0-or-later
// The fog styles of the game (fog/FogStyles.hpp): fog_styles.json beside the DLL, looked at once a second and read again when
// its size or time changes (a file refused keeps the styles before it), the style at the camera chosen each frame and faded
// in over the file's fadeSeconds when the choice changes. No file: the retail fog. Lines "fog styles:" in the log.

#pragma once

#include "wxl/abi/Light.h"

#include <cstdint>
#include <string>

namespace wxl_modern_adt::fog::styles
{
    /// The styles on or off (RetailFogStyles): off, the retail fog whatever the file says. Followed live.
    void Configure(bool on);

    /// Once a frame, before the fog's record is made from `state`: the style at the camera applied to its fog columns.
    void Frame(WXL_LightState& state, int32_t mapId, float cameraX, float cameraY);

    /// The style the last Frame applied, in a line ("retail" when none).
    std::string Current();

    /// The style the last Frame applied (its fade included): the volumetric wall's members are read from it.
    struct Style;
    const Style& Shown();

    /// The generation of the file read last (it changes with every file read).
    uint32_t Generation();
}
