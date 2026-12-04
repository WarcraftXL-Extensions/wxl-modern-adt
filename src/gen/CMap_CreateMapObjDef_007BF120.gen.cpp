// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::CreateMapObjDef. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CWorldMath.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/O.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Initialize = reinterpret_cast<void(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Initialize);
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_MonitorFullness = reinterpret_cast<int32_t(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::MonitorFullness);
            inline const auto TSList_CMapObjDef_TSGetExplicitLink_CMapObjDef_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapObjDef_TSGetExplicitLink_CMapObjDef*, void*, CMapObjDef *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr = reinterpret_cast<CMapObjDef *(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline const auto CMap_AllocMapObjDef = reinterpret_cast<CMapObjDef *(__cdecl*)()>(::wxl::offsets::CMap::AllocMapObjDef);
            inline const auto CMapObj_Create = reinterpret_cast<CMapObj *(__cdecl*)(char *)>(::wxl::offsets::CMapObj::Create);
            inline const auto CMapObj_WaitLoad = reinterpret_cast<void(__fastcall*)(CMapObj*, void*)>(::wxl::offsets::CMapObj::WaitLoad);
            inline const auto C44Matrix_RotateAroundZ = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundZ);
            inline const auto C44Matrix_AffineInverse = reinterpret_cast<C44Matrix*(__fastcall*)(C44Matrix*, void*, C44Matrix*)>(::wxl::offsets::C44Matrix::AffineInverse);
            inline const auto CMapObj_GetBounds_007AE520 = reinterpret_cast<void(__fastcall*)(CMapObj*, void*, CAaSphere &)>(::wxl::offsets::CMapObj::GetBounds);
            inline const auto op_mul_set = reinterpret_cast<C3Vector*(__cdecl*)(C3Vector*, C3Vector &, const C44Matrix &)>(::wxl::offsets::operator_mul_assign);
            inline const auto CMapObj_GetBounds_007AE5E0 = reinterpret_cast<void(__fastcall*)(CMapObj*, void*, CAaBox *)>(::wxl::offsets::CMapObj::GetBounds_7AE5E0);
            inline const auto CWorldMath_TransformAABox = reinterpret_cast<void(__cdecl*)(C44Matrix &, CAaBox &, CAaBox &)>(::wxl::offsets::CWorldMath::TransformAABox_7F9430);
            inline auto& CMap_uniqueId = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::uniqueId);
            inline auto& CMap_mapObjDefHash = *reinterpret_cast<TSHashTable_CMapObjDef_HASHKEY_NONE*>(::wxl::offsets::CMap::mapObjDefHash);
            inline auto& CMap_s_mapObjDefHashKey = *reinterpret_cast<HASHKEY_NONE*>(::wxl::offsets::CMap::s_mapObjDefHashKey);
        }
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
    }

    // TSBaseArray<TSExplicitList<CMapObjDef>>::operator[], inlined in Wow.exe: a function of its own here.
    static TSExplicitList_CMapObjDef_572662307 & __cdecl TSBaseArray_TSExplicitList_operator(TSBaseArray_TSExplicitList_CMapObjDef* self, uint32_t index)
    {
        using T [[maybe_unused]] = TSExplicitList_CMapObjDef_572662307;
        return self->m_data[index];
    }

    // TSHashTable<CMapObjDef, HASHKEY_NONE>::InternalLinkNode, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSHashTable_CMapObjDef_HASHKEY_NONE_InternalLinkNode(TSHashTable_CMapObjDef_HASHKEY_NONE* self, CMapObjDef * ptr, uint32_t hashval)
    {
        using T [[maybe_unused]] = CMapObjDef;
        using TKey [[maybe_unused]] = HASHKEY_NONE;
        if (self->m_slotmask == 0xFFFFFFFF) {
            stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Initialize(self, nullptr);
        }

        uint32_t slot = hashval & self->m_slotmask;

        if (stock::TSHashTable_CMapObjDef_HASHKEY_NONE_MonitorFullness(self, nullptr, slot)) {
            slot = hashval & self->m_slotmask;
        }

        stock::TSList_CMapObjDef_TSGetExplicitLink_CMapObjDef_LinkToTail(&(TSBaseArray_TSExplicitList_operator(&(self->m_slotlistarray), slot)), nullptr, ptr);
        stock::TSList_CMapObjDef_TSGetExplicitLink_CMapObjDef_LinkToTail(&(self->m_fulllist), nullptr, ptr);
        ptr->m_hashval = hashval;
    }

    // TSHashTable<CMapObjDef, HASHKEY_NONE>::Insert, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSHashTable_CMapObjDef_HASHKEY_NONE_Insert(TSHashTable_CMapObjDef_HASHKEY_NONE* self, CMapObjDef * ptr, uint32_t hashval, const HASHKEY_NONE & key)
    {
        using T [[maybe_unused]] = CMapObjDef;
        using TKey [[maybe_unused]] = HASHKEY_NONE;
        TSHashTable_CMapObjDef_HASHKEY_NONE_InternalLinkNode(self, ptr, hashval);
        ptr->m_key = key;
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

    // C44Matrix::C44Matrix, inlined in Wow.exe: a function of its own here.
    static void __cdecl C44Matrix_ctor(C44Matrix* self)
    {
        self->a0 = 1.0f;
        self->a1 = 0.0f;
        self->a2 = 0.0f;
        self->a3 = 0.0f;
        self->b0 = 0.0f;
        self->b2 = 0.0f;
        self->b3 = 0.0f;
        self->c0 = 0.0f;
        self->c1 = 0.0f;
        self->c3 = 0.0f;
        self->d0 = 0.0f;
        self->d1 = 0.0f;
        self->d2 = 0.0f;
        self->b1 = 1.0f;
        self->c2 = 1.0f;
        self->d3 = 1.0f;
    }

    // CAaBox::CAaBox, inlined in Wow.exe: a function of its own here.
    static void __cdecl CAaBox_ctor(CAaBox* self, const C3Vector & b, const C3Vector & t)
    {
        self->b = b;
        self->t = t;
    }

    // CMap::CreateMapObjDef, Wow.exe 0x007BF120 (cdecl).
    CMapObjDef * __cdecl CMap_CreateMapObjDef_007BF120(const char * fileName, const C3Vector * position, float facing, int32_t waitLoad, uint32_t doodadSetCount, const int16_t * doodadSets, float * radius, uint32_t id)
    {
        uint32_t uniqueId = id;

        if (!id) {
            uniqueId = stock::CMap_uniqueId--;
        }

        stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr(&(stock::CMap_mapObjDefHash), nullptr, uniqueId, stock::CMap_s_mapObjDefHashKey);
        CMapObjDef* mapObjDef = stock::CMap_AllocMapObjDef();
        TSHashTable_CMapObjDef_HASHKEY_NONE_Insert(&(stock::CMap_mapObjDefHash), mapObjDef, uniqueId, stock::CMap_s_mapObjDefHashKey);
        CMapObj* mapObj = stock::CMapObj_Create(const_cast<char*>(fileName));
        mapObjDef->m_owner = mapObj;

        if (waitLoad && !mapObj->m_isGroupLoaded) {
            stock::CMapObj_WaitLoad(mapObj, nullptr);
        }

        mapObjDef->m_flags = static_cast<MapObjFlag>(0);

        if (doodadSetCount) {
            mapObjDef->m_flags = MAPOBJ_FLAG_MAPOBJDEF;
        }

        mapObjDef->m_nameId = 0;
        mapObjDef->m_doodadSet = 0;
        mapObjDef->m_nameSet = 0;
        mapObjDef->m_position = *position;
        mapObjDef->m_objectGuid = WOWGUID();

        for (int32_t i = 0; i < 3; i++) {
            mapObjDef->m_doodadSetOverrides[i] = i < static_cast<int32_t>(doodadSetCount) ? doodadSets[i] : 0;
        }

        C44Matrix_op_set(&(mapObjDef->m_mat), [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }());
        mapObjDef->m_mat.d0 = position->x;
        mapObjDef->m_mat.d1 = position->y;
        mapObjDef->m_mat.d2 = position->z;
        stock::C44Matrix_RotateAroundZ(&(mapObjDef->m_mat), nullptr, facing);
        C44Matrix_op_set(&(mapObjDef->m_invMat), [&] { C44Matrix wxl_r; stock::C44Matrix_AffineInverse((C44Matrix*)(&(mapObjDef->m_mat)), nullptr, &wxl_r); return wxl_r; }());

        if (mapObj->m_isGroupLoaded) {
            CAaBox bounds = [&] { CAaBox wxl_t; CAaBox_ctor(&wxl_t, [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 0.0f, 0.0f, 0.0f); return wxl_t; }(), [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, 0.0f, 0.0f, 0.0f); return wxl_t; }()); return wxl_t; }();
            stock::CMapObj_GetBounds_007AE520(mapObj, nullptr, mapObjDef->m_sphere);
            [&] { C3Vector wxl_r; stock::op_mul_set(&wxl_r, mapObjDef->m_sphere.c, mapObjDef->m_mat); return wxl_r; }();
            stock::CMapObj_GetBounds_007AE5E0(mapObj, nullptr, &bounds);
            stock::CWorldMath_TransformAABox(mapObjDef->m_mat, bounds, mapObjDef->m_bbox);
            mapObjDef->m_lightsArray.m_count = 0;
            return mapObjDef;
        }

        float sphereRadius;

        if (radius) {
            CAaBox extents;
            extents.b.x = *radius * -1.0f;
            extents.b.y = extents.b.x;
            extents.b.z = extents.b.x;
            extents.t.x = *radius;
            extents.t.y = *radius;
            extents.t.z = *radius;
            stock::CWorldMath_TransformAABox(mapObjDef->m_mat, extents, mapObjDef->m_bbox);
            sphereRadius = *radius;
        } else {
            sphereRadius = 0.0f;
            mapObjDef->m_bbox.b = *position;
            mapObjDef->m_bbox.t = *position;
        }

        mapObjDef->m_sphere.c = *position;
        mapObjDef->m_sphere.r = sphereRadius;
        mapObjDef->m_lightsArray.m_count = 0;

        return mapObjDef;
    }
}
