// SPDX-License-Identifier: GPL-3.0-or-later
// A map object placement's scale on the client's CMapObjDef, in a word no client code reads or writes.

#pragma once

#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::bind
{
    /// Where the scale lies in a CMapObjDef (0x158 bytes): a float, the placement's u16 / 1024. The client's
    /// constructor zeroes the word and nothing else touches it: 0 = no scale given, the object drawn at 1.
    constexpr uint32_t kMapObjScaleOffset = 0x108;
    /// The placement flag (MODF, MLMD) that says its u16 scale is set; without it the u16 is padding.
    constexpr uint16_t kMapObjHasScale = 0x4;

    /// The scale a placement's flags and u16 give: u16 / 1024 under flag 0x4, else 0 (none given).
    constexpr float FileMapObjScale(uint16_t flags, uint16_t scale)
    {
        return (flags & kMapObjHasScale) ? static_cast<float>(scale) / 1024.0f : 0.0f;
    }

    inline void SetMapObjScale(void* mapObjDef, float scale)
    {
        std::memcpy(static_cast<uint8_t*>(mapObjDef) + kMapObjScaleOffset, &scale, sizeof scale);
    }

    /// The word as stored: 0 when the placement gave no scale.
    inline float StoredMapObjScale(const void* mapObjDef)
    {
        float scale;
        std::memcpy(&scale, static_cast<const uint8_t*>(mapObjDef) + kMapObjScaleOffset, sizeof scale);
        return scale;
    }

    /// The scale to draw the placement at: the stored one, 1 when none was given.
    inline float MapObjScale(const void* mapObjDef)
    {
        const float scale = StoredMapObjScale(mapObjDef);
        return scale != 0.0f ? scale : 1.0f;
    }
}
