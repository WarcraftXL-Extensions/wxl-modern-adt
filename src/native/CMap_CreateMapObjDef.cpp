// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::CreateMapObjDef: a tile's MODF placement and a far map object's (MLMD, MLMX), the placement's scale in its matrix.

// baseline: gen/CMap_CreateMapObjDef_007BF460.gen.cpp 0x0328faf8eb8b44e9

#include "gen/Types.gen.hpp"
#include "bind/LowDetail.hpp"
#include "bind/MapObjScale.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"
#include "native/X87.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/TSHashTable.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr = reinterpret_cast<CMapObjDef *(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline const auto CMap_AllocMapObjDef = reinterpret_cast<CMapObjDef *(__cdecl*)()>(::wxl::offsets::CMap::AllocMapObjDef);
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Insert = reinterpret_cast<void(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, CMapObjDef *, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert);
            inline const auto C44Matrix_RotateAroundZ = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundZ);
            inline const auto C44Matrix_RotateAroundY = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundY);
            inline const auto C44Matrix_RotateAroundX = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundX);
            inline const auto C44Matrix_AffineInverse = reinterpret_cast<C44Matrix*(__fastcall*)(C44Matrix*, void*, C44Matrix*)>(::wxl::offsets::C44Matrix::AffineInverse);
            inline const auto C44Matrix_Scale = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::Scale_4C1BF0);
            inline const auto C44Matrix_AffineInverseScaled = reinterpret_cast<C44Matrix*(__fastcall*)(C44Matrix*, void*, C44Matrix*, float)>(::wxl::offsets::C44Matrix::AffineInverse_4C30A0);
            inline const auto CMapObj_Create = reinterpret_cast<CMapObj *(__cdecl*)(char *)>(::wxl::offsets::CMapObj::Create);
            inline auto& CMap_mapObjDefHash = *reinterpret_cast<TSHashTable_CMapObjDef_HASHKEY_NONE*>(::wxl::offsets::CMap::mapObjDefHash);
            inline auto& CMap_s_mapObjDefHashKey = *reinterpret_cast<HASHKEY_NONE*>(::wxl::offsets::CMap::s_mapObjDefHashKey);
        }
    }

    // C44Matrix::operator=, inlined in Wow.exe: a function of its own here.
    static C44Matrix & __cdecl C44Matrix_op_set(C44Matrix* self, const C44Matrix & m)
    {
        self->a0 = m.a0;
        self->a1 = m.a1;
        self->a2 = m.a2;
        self->a3 = m.a3;
        self->b0 = m.b0;
        self->b1 = m.b1;
        self->b2 = m.b2;
        self->b3 = m.b3;
        self->c0 = m.c0;
        self->c1 = m.c1;
        self->c2 = m.c2;
        self->c3 = m.c3;
        self->d0 = m.d0;
        self->d1 = m.d1;
        self->d2 = m.d2;
        self->d3 = m.d3;
        return *self;
    }

    void PlaceMapObjDef(CMapObjDef* mapObjDef, const C3Vector& rotation, uint32_t nameId, uint16_t doodadSet, uint16_t nameSet, float scale)
    {
        float rotX = rotation.z * 0.017453292f;
        float rotY = rotation.x * 0.017453292f;

        mapObjDef->m_flags = static_cast<MapObjFlag>(0);
        mapObjDef->m_nameId = nameId;
        mapObjDef->m_doodadSet = doodadSet;
        mapObjDef->m_nameSet = nameSet;
        mapObjDef->m_objectGuid = WOWGUID();
        mapObjDef->m_doodadSetOverrides[0] = 0;
        mapObjDef->m_doodadSetOverrides[1] = 0;
        mapObjDef->m_doodadSetOverrides[2] = 0;

        mapObjDef->m_mat.d3 = 1.0f;
        mapObjDef->m_mat.c2 = 1.0f;
        mapObjDef->m_mat.b1 = 1.0f;
        mapObjDef->m_mat.a0 = 1.0f;
        mapObjDef->m_mat.d2 = 0.0f;
        mapObjDef->m_mat.d1 = 0.0f;
        mapObjDef->m_mat.d0 = 0.0f;
        mapObjDef->m_mat.c3 = 0.0f;
        mapObjDef->m_mat.c1 = 0.0f;
        mapObjDef->m_mat.c0 = 0.0f;
        mapObjDef->m_mat.b3 = 0.0f;
        mapObjDef->m_mat.b2 = 0.0f;
        mapObjDef->m_mat.b0 = 0.0f;
        mapObjDef->m_mat.a3 = 0.0f;
        mapObjDef->m_mat.a2 = 0.0f;
        mapObjDef->m_mat.a1 = 0.0f;
        mapObjDef->m_mat.d0 = mapObjDef->m_position.x;
        mapObjDef->m_mat.d1 = mapObjDef->m_position.y;
        mapObjDef->m_mat.d2 = mapObjDef->m_position.z;
        // rotZ + pi with the product unrounded, as Wow.exe keeps it on the x87 (native/X87.hpp).
        stock::C44Matrix_RotateAroundZ(&(mapObjDef->m_mat), nullptr, static_cast<float>(static_cast<double>(0.017453292f) * rotation.y + 3.1415927f));
        stock::C44Matrix_RotateAroundY(&(mapObjDef->m_mat), nullptr, rotY);
        stock::C44Matrix_RotateAroundX(&(mapObjDef->m_mat), nullptr, rotX);

        // The placement's scale after the rotation (translate x rotate x scale), its inverse as the client inverts
        // its scaled doodads'; none or 1.0: the client's own matrix.
        if (scale != 0.0f && scale != 1.0f) {
            stock::C44Matrix_Scale(&(mapObjDef->m_mat), nullptr, scale);
            C44Matrix_op_set(&(mapObjDef->m_invMat), [&] { C44Matrix wxl_r; stock::C44Matrix_AffineInverseScaled((C44Matrix*)(&(mapObjDef->m_mat)), nullptr, &wxl_r, scale); return wxl_r; }());
            return;
        }

        C44Matrix_op_set(&(mapObjDef->m_invMat), [&] { C44Matrix wxl_r; stock::C44Matrix_AffineInverse((C44Matrix*)(&(mapObjDef->m_mat)), nullptr, &wxl_r); return wxl_r; }());
    }

    float PlacementScale(uint16_t flags, uint16_t scale)
    {
        return g_mapObjScale ? bind::FileMapObjScale(flags, scale) : 0.0f;
    }

    void SphereOfBox(CMapObjDef* mapObjDef)
    {
        mapObjDef->m_sphere.c.x = (mapObjDef->m_bbox.b.x + mapObjDef->m_bbox.t.x) * 0.5f;
        mapObjDef->m_sphere.c.y = (mapObjDef->m_bbox.t.y + mapObjDef->m_bbox.b.y) * 0.5f;
        mapObjDef->m_sphere.c.z = 0.5f * (mapObjDef->m_bbox.t.z + mapObjDef->m_bbox.b.z);
        mapObjDef->m_sphere.r = x87::CornerDistance(mapObjDef->m_bbox.t, mapObjDef->m_sphere.c);
    }

    void KeepMapObjScale(CMapObjDef* mapObjDef, uint16_t flags, uint16_t scale)
    {
        const float value = bind::FileMapObjScale(flags, scale);
        if (g_mapObjScale && value != 0.0f)
            bind::SetMapObjScale(mapObjDef, value);
    }

    /// The placement made for `uniqueId`, or the one already made (`made` true) when it is cached.
    static CMapObjDef* AllocPlacement(uint32_t uniqueId, bool cached, bool& made)
    {
        CMapObjDef* mapObjDef = nullptr;
        made = cached && (mapObjDef = stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr(&(stock::CMap_mapObjDefHash), nullptr, uniqueId, stock::CMap_s_mapObjDefHashKey)) != nullptr;

        if (made) {
            return mapObjDef;
        }

        mapObjDef = stock::CMap_AllocMapObjDef();

        if (cached) {
            stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Insert(&(stock::CMap_mapObjDefHash), nullptr, mapObjDef, uniqueId, stock::CMap_s_mapObjDefHashKey);
        }

        return mapObjDef;
    }

    /// The file's position (y up, from the map's corner) moved to the world's around `center`.
    static void PlacePosition(CMapObjDef* mapObjDef, const C3Vector& position, const C3Vector* center)
    {
        mapObjDef->m_position.x = -position.z;
        mapObjDef->m_position.y = -position.x;
        mapObjDef->m_position.z = position.y;
        mapObjDef->m_position.x = center->x + mapObjDef->m_position.x;
        mapObjDef->m_position.y = mapObjDef->m_position.y + center->y;
        mapObjDef->m_position.z = center->z + mapObjDef->m_position.z;
    }

    // CMap::CreateMapObjDef, Wow.exe 0x007BF460 (cdecl): a tile's MODF placement.
    CMapObjDef * __cdecl CMap_CreateMapObjDef(char * fileName, SMMapObjDef * mapObjectDef, C3Vector * center, bool cached)
    {
        bool made;
        CMapObjDef* mapObjDef = AllocPlacement(mapObjectDef->m_uniqueId, cached, made);

        if (made) {
            return mapObjDef;
        }

        PlacePosition(mapObjDef, mapObjectDef->m_position, center);
        PlaceMapObjDef(mapObjDef, mapObjectDef->m_rotation, mapObjectDef->m_nameId, mapObjectDef->m_doodadSet, mapObjectDef->m_nameSet,
                       PlacementScale(mapObjectDef->m_flags, mapObjectDef->m_scale));

        mapObjDef->m_bbox.b.x = -mapObjectDef->m_extents.t.z;
        mapObjDef->m_bbox.b.y = -mapObjectDef->m_extents.t.x;
        mapObjDef->m_bbox.b.z = mapObjectDef->m_extents.b.y;
        mapObjDef->m_bbox.b.x = center->x + mapObjDef->m_bbox.b.x;
        mapObjDef->m_bbox.b.y = mapObjDef->m_bbox.b.y + center->y;
        mapObjDef->m_bbox.b.z = center->z + mapObjDef->m_bbox.b.z;
        mapObjDef->m_bbox.t.x = -mapObjectDef->m_extents.b.z;
        mapObjDef->m_bbox.t.y = -mapObjectDef->m_extents.b.x;
        mapObjDef->m_bbox.t.z = mapObjectDef->m_extents.t.y;
        mapObjDef->m_bbox.t.x = center->x + mapObjDef->m_bbox.t.x;
        mapObjDef->m_bbox.t.y = mapObjDef->m_bbox.t.y + center->y;
        mapObjDef->m_bbox.t.z = mapObjDef->m_bbox.t.z + center->z;
        SphereOfBox(mapObjDef);

        mapObjDef->m_lightsArray.m_count = 0;
        KeepMapObjScale(mapObjDef, mapObjectDef->m_flags, mapObjectDef->m_scale);
        mapObjDef->m_owner = stock::CMapObj_Create(fileName);

        return mapObjDef;
    }

    // CMap::CreateMapObjDef, Wow.exe 0x007BF460 (cdecl), for a far map object: the placement from MLMD, the
    // bounds from MLMX, already in world coordinates.
    CMapObjDef * __cdecl CMap_CreateFarMapObjDef(char * fileName, const bind::FarMapObjectDef * mapObjectDef, const bind::FarMapObjectBounds * bounds, C3Vector * center, bool cached)
    {
        bool made;
        CMapObjDef* mapObjDef = AllocPlacement(mapObjectDef->m_uniqueId, cached, made);

        if (made) {
            return mapObjDef;
        }

        PlacePosition(mapObjDef, mapObjectDef->m_position, center);
        PlaceMapObjDef(mapObjDef, mapObjectDef->m_rotation, mapObjectDef->m_nameId, mapObjectDef->m_doodadSet, mapObjectDef->m_nameSet,
                       PlacementScale(mapObjectDef->m_flags, mapObjectDef->m_scale));

        mapObjDef->m_bbox.b = bounds->m_box.b;
        mapObjDef->m_bbox.t = bounds->m_box.t;
        SphereOfBox(mapObjDef);

        mapObjDef->m_lightsArray.m_count = 0;
        KeepMapObjScale(mapObjDef, mapObjectDef->m_flags, mapObjectDef->m_scale);
        mapObjDef->m_owner = stock::CMapObj_Create(fileName);

        return mapObjDef;
    }
}
