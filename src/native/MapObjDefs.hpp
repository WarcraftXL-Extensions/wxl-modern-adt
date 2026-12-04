// SPDX-License-Identifier: GPL-3.0-or-later
// What the client's three placement readers (MODF of a tile and of a map file, a far object) do alike.

#pragma once

#include "gen/Types.gen.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    /// Whether placements keep their scale on the client's CMapObjDef (setting MapObjectScale). Set once at install.
    inline bool g_mapObjScale = false;

    /// Once the position is in: the names and sets, the matrix from the position, the file's rotation (degrees) and
    /// the placement's scale (0 or 1: none, Wow.exe's own matrix), its inverse.
    void PlaceMapObjDef(gen::CMapObjDef* def, const gen::C3Vector& rotation, uint32_t nameId, uint16_t doodadSet,
                        uint16_t nameSet, float scale);

    /// The scale a placement's flags and u16 put in its matrix: 0 (none) when it gives none or MapObjectScale is off.
    float PlacementScale(uint16_t flags, uint16_t scale);

    /// The sphere around the placement's box, as Wow.exe rounds it.
    void SphereOfBox(gen::CMapObjDef* def);

    /// The placement's scale (flag 0x4 and its u16) kept where the map object extension reads it; nothing written
    /// when the placement gives none or the setting is off.
    void KeepMapObjScale(gen::CMapObjDef* def, uint16_t flags, uint16_t scale);
}
