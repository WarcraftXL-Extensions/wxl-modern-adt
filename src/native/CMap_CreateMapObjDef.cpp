// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::CreateMapObjDef wrapped: the client's placement of a tile's MODF record, then the record's scale in its matrix
// and inverse; a far map object (MLMD, MLMX) placed by the client from a record made of it.

#include "client/Types.hpp"
#include "bind/LowDetail.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"
#include "native/Originals.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/TSHashTable.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr = reinterpret_cast<CMapObjDef*(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t, const HASHKEY_NONE&)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline auto& CMap_mapObjDefHash = *reinterpret_cast<TSHashTable_CMapObjDef_HASHKEY_NONE*>(::wxl::offsets::CMap::mapObjDefHash);
            inline auto& CMap_s_mapObjDefHashKey = *reinterpret_cast<HASHKEY_NONE*>(::wxl::offsets::CMap::s_mapObjDefHashKey);
        }

        /// Whether the client's call makes a new placement: not for a cached one already in the client's table (it is
        /// returned as it is).
        bool MakesNew(uint32_t uniqueId, bool cached)
        {
            return !cached || !stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr(&stock::CMap_mapObjDefHash, nullptr, uniqueId, stock::CMap_s_mapObjDefHashKey);
        }

        /// The client's placement of `record`, scaled when it is new.
        CMapObjDef* Create(char* fileName, SMMapObjDef* record, C3Vector* center, bool cached, bool& made)
        {
            made = MakesNew(record->m_uniqueId, cached);
            CMapObjDef* mapObjDef = g_original.createMapObjDef(fileName, record, center, cached);

            if (made) {
                ScalePlacement(mapObjDef, PlacementScale(record->m_flags, record->m_scale));
            }

            return mapObjDef;
        }
    }

    // CMap::CreateMapObjDef, Wow.exe 0x007BF460 (cdecl): a tile's MODF placement.
    CMapObjDef* __cdecl CMap_CreateMapObjDef(char* fileName, SMMapObjDef* mapObjectDef, C3Vector* center, bool cached)
    {
        bool made;
        return Create(fileName, mapObjectDef, center, cached, made);
    }

    // A far map object: MLMD's fields in a MODF record, MLMX's world bounds as the record's extents around `center`.
    CMapObjDef* __cdecl CMap_CreateFarMapObjDef(char* fileName, const bind::FarMapObjectDef* mapObjectDef, const bind::FarMapObjectBounds* bounds,
                                               C3Vector* center, bool cached)
    {
        // MODF's extents are in the file's axes (y up) from the map's corner: the world's x is center.x - z, its y is
        // center.y - x, its z is center.z + y (the box's low world corner from the extents' high x and z).
        const CAaBox& box = bounds->m_box;
        SMMapObjDef record{};
        record.m_nameId = mapObjectDef->m_nameId;
        record.m_uniqueId = mapObjectDef->m_uniqueId;
        record.m_position = mapObjectDef->m_position;
        record.m_rotation = mapObjectDef->m_rotation;
        record.m_extents.b = {center->y - box.t.y, box.b.z - center->z, center->x - box.t.x};
        record.m_extents.t = {center->y - box.b.y, box.t.z - center->z, center->x - box.b.x};
        record.m_flags = mapObjectDef->m_flags;
        record.m_doodadSet = mapObjectDef->m_doodadSet;
        record.m_nameSet = mapObjectDef->m_nameSet;
        record.m_scale = mapObjectDef->m_scale;

        bool made;
        CMapObjDef* mapObjDef = Create(fileName, &record, center, cached, made);

        // MLMX's box kept as the file gives it: the extents' way through `center` can round it by a unit in the last place.
        if (made) {
            mapObjDef->m_bbox = box;
            SphereOfBox(mapObjDef);
        }

        return mapObjDef;
    }
}
