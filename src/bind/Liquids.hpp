// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's liquid instances bound to the client's liquid tables, and the reader of the vertex formats it lacks.

#pragma once

#include "client/Types.hpp"
#include "limits/LiquidInstances.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    /// What the native chunk liquids left out, for the log and the tests.
    struct LiquidCounts
    {
        uint32_t unknownType = 0;   ///< a type the client's LiquidType table has no row (or material) for
        uint32_t fog = 0;           ///< a fog volume (visual-only material): kept in the tile's data, not a liquid
        uint32_t unknownFormat = 0; ///< no vertex format fits the instance's data
        uint32_t outside = 0;       ///< a block past the data, or a rectangle past its chunk
        uint32_t retailReader = 0;  ///< instances read by the format reader below (formats past the client's)
    };
    LiquidCounts& Counts();

    /// An instance bound to the client's liquids, counted by type and format; the counts (and what was left out) are told
    /// in the log for the 1st, 64th, 512th, 4096th... instance, so a map's liquids are listed by what draws them.
    void CountBound(uint32_t type, int32_t format);

    /// Asks the client's settings bank for a type's settings (set by the extension; null in tests): the summary then
    /// tells, by type, how many texture frames the settings hold and whether the first one is loaded on the device.
    using SettingsProbe = const client::Liquid::CMaterialSettings* (*)(uint32_t type);
    void SetSettingsProbe(SettingsProbe probe);

    /// Called every frame the viewer's liquid is updated: tells the texture state a few times once the world has loaded.
    void Tick();

    /// The tile's MH2O data, from the client's liquid area data (its size in the chunk header before it).
    limits::Liquids LiquidsOf(const client::Liquid::CAreaData* area);

    /// Whether the client's tables hold a liquid type: a LiquidType row and its LiquidMaterial row.
    bool KnownLiquidType(uint32_t type);

    /// LiquidMaterial's flag of a visual-only material: a fog volume, drawn by no client material, never a liquid.
    inline constexpr int32_t kVisualOnlyMaterial = 0x2;

    /// Whether a type the client's tables hold is a fog volume (its material visual-only).
    bool FogLiquidType(uint32_t type);

    /// Whether the retail fog draws the fog volumes (RetailFogVolumes), for what the log says of their types.
    void SetFogVolumesDrawn(bool drawn);

    /// A fog volume of a chunk as the tile's data holds it: its type, its rectangle of cells, its heights.
    struct FogVolume
    {
        uint32_t type;
        uint8_t x, y, width, height;
        float minHeight, maxHeight;
        const client::SMLiquidInstance* instance;   ///< in the tile's data, valid while the client keeps the area
    };

    /// The fog volumes of chunk (x, y) of a tile's liquid data, up to `room` of them into `out`; their count.
    uint32_t FogVolumes(const client::Liquid::CAreaData* area, uint32_t x, uint32_t y, FogVolume* out, uint32_t room);

    /// An instance's vertex format when the client can take it (its type in the client's tables, every block
    /// inside the data), else -1: the instance is left out, counted and logged once by cause and type.
    int32_t BindInstance(const client::Liquid::CAreaData* area, const client::SMLiquidInstance* instance);

    /// The LiquidObject a type's instances name (MH2O liquid_object_or_lvf at or past 42, the first one bound), 0 when none
    /// did; `distinct` counts the different ones seen for the type.
    struct TypeObject
    {
        uint32_t object = 0;
        uint32_t distinct = 0;
    };
    TypeObject LiquidObjectOf(uint32_t type);

    /// Whether the client's own instance reader reads this format the way the file holds it.
    inline bool ClientReads(const client::SMLiquidInstance* instance, int32_t format)
    {
        return format <= limits::kDepthOnly && instance->m_vertexFormat == format;
    }

    /// The client's vertex data interface over an instance in any format, in the client's memory (it frees it
    /// through the interface's deleting destructor); null when the allocation fails.
    client::Liquid::IVertexData* NewInstanceVertices(const client::Liquid::CAreaData* area,
                                                  const client::SMLiquidInstance* instance, int32_t format);
}
