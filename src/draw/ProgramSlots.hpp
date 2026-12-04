// SPDX-License-Identifier: GPL-3.0-or-later
// Where the terrain programs read their textures and rows: the family table the programs are built from.

#pragma once

#include <cstdint>

namespace wxl_modern_adt::draw::slots
{
    /// The client's shadow families on ps_3_0, as GetTerrainPixelShader picks them.
    enum Shadow : uint8_t
    {
        kNone,          // Terrain1
        kTerrain2,
        kTerrain2Pcf,
        kTerrain3,      // modes 1 to 3
        kTerrain3Pcf,
        kShadows,
    };

    inline constexpr uint32_t kSamplers = 16;
    inline constexpr uint32_t kMaxLayers = 8;

    /// The samplers a shadow family's maps keep (the client binds them once for every chunk).
    constexpr bool ShadowSlot(Shadow shadow, uint32_t slot)
    {
        if (shadow == kTerrain2 || shadow == kTerrain2Pcf)
            return slot == 5;
        if (shadow == kTerrain3 || shadow == kTerrain3Pcf)
            return slot >= 5 && slot <= 8;
        return false;
    }

    constexpr uint32_t FreeSlots(Shadow shadow)
    {
        uint32_t n = 0;
        for (uint32_t s = 0; s < kSamplers; ++s)
            n += ShadowSlot(shadow, s) ? 0 : 1;
        return n;
    }

    /// Layers one part of a chunk of `total` layers carries (sixteen samplers less the maps, both alphas and the heights).
    constexpr uint32_t PartLayers(Shadow shadow, uint32_t total)
    {
        const uint32_t left = FreeSlots(shadow) - 2 - total;
        return left < 4 ? left : 4;
    }
    constexpr uint32_t Parts(Shadow shadow, uint32_t total)
    {
        const uint32_t per = PartLayers(shadow, total);
        return (total + per - 1) / per;
    }

    /// Where one draw's textures go: its layers, the alpha texture, the extra alphas, every layer's height.
    struct Map
    {
        int8_t layer[kMaxLayers] = {-1, -1, -1, -1, -1, -1, -1, -1};
        int8_t blend = -1;
        int8_t extra = -1;
        int8_t height[kMaxLayers] = {-1, -1, -1, -1, -1, -1, -1, -1};
        int8_t material = -1;
    };

    /// The map of a draw carrying layers [first, first + count), with `heights` layers' heights.
    constexpr Map MapOf(Shadow shadow, uint32_t first, uint32_t count, bool blend, bool extra, uint32_t heights)
    {
        Map m;
        uint32_t next = 0;
        auto take = [&]() -> int8_t {
            while (next < kSamplers && ShadowSlot(shadow, next))
                ++next;
            return next < kSamplers ? static_cast<int8_t>(next++) : static_cast<int8_t>(-1);
        };
        for (uint32_t k = first; k < first + count && k < kMaxLayers; ++k)
            m.layer[k] = take();
        if (blend)
            m.blend = take();
        if (extra)
            m.extra = take();
        for (uint32_t k = 0; k < heights && k < kMaxLayers; ++k)
            m.height[k] = take();
        return m;
    }

    /// The map of a blend mesh's draw: the chunk's layers, its alpha texture, their heights with the height blend, the map
    /// object's material; clear of every shadow map's sampler, so the chunk's stay bound.
    constexpr Map BlendMeshMap(uint32_t layers, bool height)
    {
        Map m = MapOf(kTerrain3, 0, layers, true, false, height ? layers : 0);
        uint32_t used = layers + 1 + (height ? layers : 0);
        for (uint32_t s = 0; s < kSamplers; ++s)
            if (!ShadowSlot(kTerrain3, s) && used-- == 0)
                return m.material = static_cast<int8_t>(s), m;
        return m;
    }

    /// A pass family's permutation: (mode, total, slot) with slot 0/1 the first part without/with a cube map, 2.. the others.
    inline constexpr uint32_t kPartSlots = 5, kTotals = 4;
    constexpr uint32_t PartIndex(uint32_t mode, uint32_t total, uint32_t part, bool env)
    {
        const uint32_t slot = part == 0 ? (env ? 1u : 0u) : part + 1;
        return ((mode - 1) * kTotals + (total - 5)) * kPartSlots + slot;
    }

    // Our rows (the client's are c1 unlit mask, c2 fog colour, c3 to c10 shadow taps).
    inline constexpr uint32_t kHeightOnRow = 16;      // x: 1 height blend on
    inline constexpr uint32_t kHeightScaleRow = 17;   // two rows: layers 0-3, 4-7
    inline constexpr uint32_t kHeightOffsetRow = 19;  // two rows
    inline constexpr uint32_t kFromAlphaRow = 21;     // + k: layer k's coordinates from the alpha texture's
    inline constexpr uint32_t kLitMaskRow = 29;       // two rows: a part's lit layers (1 lit, 0 unlit)
    inline constexpr uint32_t kRowsEnd = 31;
}
