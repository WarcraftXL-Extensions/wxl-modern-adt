// SPDX-License-Identifier: GPL-3.0-or-later
// What the placement makers share (MapObjDefs.cpp): the map file's MODF reader builds its placement with them, the
// tile's and the far ones (CMap_CreateMapObjDef.cpp) take their scale and sphere from them.

#pragma once

#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    /// Whether placements keep their scale on the client's CMapObjDef (setting MapObjectScale). Set once at install.
    inline bool g_mapObjScale = false;

    /// Once the position is in: the names and sets, the matrix from the position, the file's rotation (degrees) and
    /// the placement's scale (0 or 1: none, Wow.exe's own matrix), its inverse.
    void PlaceMapObjDef(client::CMapObjDef* def, const client::C3Vector& rotation, uint32_t nameId, uint16_t doodadSet,
                        uint16_t nameSet, float scale);

    /// The placement's scale after its translation and rotation (translate x rotate x scale), its inverse as the client
    /// inverts its scaled doodads'. None (0) or 1.0: the matrices left as they are.
    void ScalePlacement(client::CMapObjDef* def, float scale);

    /// The scale a placement's flags and u16 put in its matrix: 0 (none) when it gives none or MapObjectScale is off.
    float PlacementScale(uint16_t flags, uint16_t scale);

    /// The sphere around the placement's box, as Wow.exe rounds it.
    void SphereOfBox(client::CMapObjDef* def);
}
