// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::CreateDoodadDef. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapStaticEntity.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/World.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Ptr = reinterpret_cast<CMapDoodadDef *(__fastcall*)(TSHashTable_CMapDoodadDef_HASHKEY_DWORD*, void*, uint32_t, const HASHKEY_DWORD &)>(::wxl::offsets::TSHashTable_CMapDoodadDef_HASHKEY_DWORD::Ptr);
            inline const auto CMap_AllocDoodadDef = reinterpret_cast<CMapDoodadDef *(__cdecl*)()>(::wxl::offsets::CMap::AllocDoodadDef);
            inline const auto TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Insert = reinterpret_cast<void(__fastcall*)(TSHashTable_CMapDoodadDef_HASHKEY_DWORD*, void*, CMapDoodadDef *, uint32_t, const HASHKEY_DWORD &)>(::wxl::offsets::TSHashTable_T_TKey::Insert_7BEA70);
            inline const auto TSList_CMapDoodadDef_TSGetExplicitLink_CMapDoodadDef_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapDoodadDef_TSGetExplicitLink_CMapDoodadDef*, void*, CMapDoodadDef *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto C44Matrix_RotateAroundZ = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundZ);
            inline const auto C44Matrix_RotateAroundY = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundY);
            inline const auto C44Matrix_RotateAroundX = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundX);
            inline const auto C44Matrix_Scale = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::Scale_4C1BF0);
            inline const auto CM2Scene_CreateModel = reinterpret_cast<CM2Model *(__fastcall*)(CM2Scene*, void*, const char *, uint32_t)>(::wxl::offsets::CM2Scene::CreateModel);
            inline const auto C44Matrix_op_set = reinterpret_cast<C44Matrix &(__fastcall*)(C44Matrix*, void*, const C44Matrix &)>(::wxl::offsets::C44Matrix::operator_assign);
            inline const auto CM2Model_SetEventCallback = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, void *, uint64_t)>(::wxl::offsets::CM2Model::SetEventCallback);
            inline const auto CM2Model_SetBoneSequence = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, uint32_t, uint32_t, float, int32_t, int32_t)>(::wxl::offsets::CM2Model::SetBoneSequence);
            inline const auto CMapStaticEntity_ModelEventCallback = reinterpret_cast<void*>(::wxl::offsets::CMapStaticEntity::ModelEventCallback);
            inline const auto CMapStaticEntity_ModelLightingCallback = reinterpret_cast<void*>(::wxl::offsets::CMapStaticEntity::ModelLightingCallback);
            inline auto& CMap_doodadDefHash = *reinterpret_cast<TSHashTable_CMapDoodadDef_HASHKEY_DWORD*>(::wxl::offsets::CMap::doodadDefHash);
            inline auto& CMap_doodadDefList = *reinterpret_cast<TSList_CMapDoodadDef_TSGetExplicitLink_CMapDoodadDef*>(::wxl::offsets::CMap::doodadDefList);
            inline auto& World_s_m2Scene = *reinterpret_cast<CM2Scene **>(::wxl::offsets::World::s_m2Scene);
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

    // CMap::CreateDoodadDef, Wow.exe 0x007BECD0 (cdecl).
    CMapDoodadDef * __cdecl CMap_CreateDoodadDef_007BECD0(const char * fileName, SMDoodadDef * doodadDef, C3Vector * center)
    {
        HASHKEY_DWORD key = { 0 };
        CMapDoodadDef* mapDoodadDef = stock::TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Ptr(&(stock::CMap_doodadDefHash), nullptr, doodadDef->m_uniqueId, key);

        if (mapDoodadDef) {
            return mapDoodadDef;
        }

        mapDoodadDef = stock::CMap_AllocDoodadDef();
        HASHKEY_DWORD insertKey = { 0 };
        stock::TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Insert(&(stock::CMap_doodadDefHash), nullptr, mapDoodadDef, doodadDef->m_uniqueId, insertKey);
        stock::TSList_CMapDoodadDef_TSGetExplicitLink_CMapDoodadDef_LinkToTail(&(stock::CMap_doodadDefList), nullptr, mapDoodadDef);

        mapDoodadDef->m_position.x = -doodadDef->m_position.z;
        mapDoodadDef->m_position.y = -doodadDef->m_position.x;
        mapDoodadDef->m_position.z = doodadDef->m_position.y;
        mapDoodadDef->m_position.x = mapDoodadDef->m_position.x + center->x;
        mapDoodadDef->m_position.y = center->y + mapDoodadDef->m_position.y;
        mapDoodadDef->m_position.z = center->z + mapDoodadDef->m_position.z;

        mapDoodadDef->m_sphere.c = mapDoodadDef->m_position;
        mapDoodadDef->m_bbox.b = mapDoodadDef->m_position;
        mapDoodadDef->m_bbox.t = mapDoodadDef->m_position;
        mapDoodadDef->m_scale = doodadDef->m_scale * 0.0009765625f;
        mapDoodadDef->m_sphere.r = 0.0f;
        mapDoodadDef->m_flags = MAPOBJ_FLAG_UNPLACED;

        if (doodadDef->m_flags & 0x1) {
            mapDoodadDef->m_flags = static_cast<MapObjFlag>(MAPOBJ_FLAG_BIODOME | MAPOBJ_FLAG_UNPLACED);
        }

        mapDoodadDef->m_model = nullptr;

        float rotX = doodadDef->m_rotation.z * 0.017453292f;
        float rotY = doodadDef->m_rotation.x * 0.017453292f;
        float rotZ = 0.017453292f * doodadDef->m_rotation.y;

        C44Matrix_op_set(&(mapDoodadDef->m_mat), [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }());
        mapDoodadDef->m_mat.d0 = mapDoodadDef->m_position.x;
        mapDoodadDef->m_mat.d1 = mapDoodadDef->m_position.y;
        mapDoodadDef->m_mat.d2 = mapDoodadDef->m_position.z;
        stock::C44Matrix_RotateAroundZ(&(mapDoodadDef->m_mat), nullptr, rotZ + 3.1415927f);
        stock::C44Matrix_RotateAroundY(&(mapDoodadDef->m_mat), nullptr, rotY);
        stock::C44Matrix_RotateAroundX(&(mapDoodadDef->m_mat), nullptr, rotX);
        stock::C44Matrix_Scale(&(mapDoodadDef->m_mat), nullptr, mapDoodadDef->m_scale);
        C44Matrix_op_set(&(mapDoodadDef->m_identity), [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }());

        CM2Model* model = stock::CM2Scene_CreateModel(stock::World_s_m2Scene, nullptr, fileName, 0x20);
        mapDoodadDef->m_model = model;

        if (model) {
            model->m_fFlags |= 0x8000;
            stock::C44Matrix_op_set(&(model->m_worldTransform), nullptr, mapDoodadDef->m_mat);
            stock::CM2Model_SetEventCallback(mapDoodadDef->m_model, nullptr, reinterpret_cast<void*>(stock::CMapStaticEntity_ModelEventCallback), reinterpret_cast<uintptr_t>(mapDoodadDef));
            mapDoodadDef->m_model->m_lightingCallback = stock::CMapStaticEntity_ModelLightingCallback;
            mapDoodadDef->m_model->m_lightingArg = mapDoodadDef;
            stock::CM2Model_SetBoneSequence(mapDoodadDef->m_model, nullptr, 0xFFFFFFFF, 0, 0xFFFFFFFF, 0, 1.0f, 1, 1);
        }

        return mapDoodadDef;
    }
}
