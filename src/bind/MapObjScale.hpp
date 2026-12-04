// SPDX-License-Identifier: GPL-3.0-or-later
// A map object placement's scale as its file record gives it (MODF, MLMD): the scale its matrix is built with.

#pragma once

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The placement flag (MODF, MLMD) that says its u16 scale is set; without it the u16 is padding.
    constexpr uint16_t kMapObjHasScale = 0x4;

    /// The scale a placement's flags and u16 give: u16 / 1024 under flag 0x4, else 0 (none given).
    constexpr float FileMapObjScale(uint16_t flags, uint16_t scale)
    {
        return (flags & kMapObjHasScale) ? static_cast<float>(scale) / 1024.0f : 0.0f;
    }
}
