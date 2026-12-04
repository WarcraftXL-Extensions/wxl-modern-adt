// SPDX-License-Identifier: GPL-3.0-or-later
// The fog styles of the game (fog/FogStyles.hpp): fog_styles.json beside the DLL, looked at once a second and read again when
// its size or time changes (a file refused keeps the styles before it), the style at the camera chosen each frame and faded
// in over the file's fadeSeconds when the choice changes. No file: the wall and the volumes as shipped. Lines "fog styles:"
// in the log.

#pragma once

#include <cstdint>
#include <string>

namespace wxl_modern_adt::fog::styles
{
    /// Once a frame, before the passes draw: the style at the camera chosen (and faded in) for the wall and the volumes.
    void Frame(int32_t mapId, float cameraX, float cameraY);

    /// The style the last Frame chose, in a line ("retail" when none).
    std::string Current();

    /// The style the last Frame chose (its fade included): the volumetric wall's and the volumes' members are read from it.
    struct Style;
    const Style& Shown();

    /// The generation of the file read last (it changes with every file read).
    uint32_t Generation();
}
