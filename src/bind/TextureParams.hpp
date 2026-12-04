// SPDX-License-Identifier: GPL-3.0-or-later
// A tile texture's flags as the drawing reads them: a split tile's MTXP (or MTXF) entry, a one-file tile's MTXF entry.

#pragma once

#include "bind/SplitArea.hpp"
#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// The flags of texture `textureId` of an area (0 without a table, or past the area's textures or a split tile's table).
    inline uint32_t TextureFlagsOf(const client::CMapArea* area, uint32_t textureId)
    {
        if (!area || textureId >= area->m_textures.m_count)
            return 0;
        if (AnySplit())
            if (const SplitArea* split = FindSplit(area))
                return split->textureFlags && textureId < split->textureFlagCount
                           ? split->textureFlags[textureId * split->textureFlagStride]
                           : 0;
        return area->m_textureFlags ? static_cast<uint32_t>(area->m_textureFlags[textureId]) : 0;
    }

    /// The texture scale of a texture's flags (bits 4 to 7): the texture is drawn 2^scale times larger.
    inline uint32_t ScaleShift(uint32_t flags) { return (flags >> 4) & 0xF; }

    /// The texture coordinates' factor of a scale shift: 1 / 2^shift.
    inline float ScaleFactor(uint32_t shift) { return 1.0f / static_cast<float>(1u << (shift & 0xF)); }
}
