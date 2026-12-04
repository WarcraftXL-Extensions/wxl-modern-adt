// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::CreateDoodadDef. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapDoodadDef.hpp"
#include "wxl/offsets/TSHashTable.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Ptr = reinterpret_cast<CMapDoodadDef *(__fastcall*)(TSHashTable_CMapDoodadDef_HASHKEY_DWORD*, void*, uint32_t, const HASHKEY_DWORD &)>(::wxl::offsets::TSHashTable_CMapDoodadDef_HASHKEY_DWORD::Ptr);
            inline const auto CMap_AllocDoodadDef = reinterpret_cast<CMapDoodadDef *(__cdecl*)()>(::wxl::offsets::CMap::AllocDoodadDef);
            inline const auto TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Insert = reinterpret_cast<void(__fastcall*)(TSHashTable_CMapDoodadDef_HASHKEY_DWORD*, void*, CMapDoodadDef *, uint32_t, const HASHKEY_DWORD &)>(::wxl::offsets::TSHashTable_T_TKey::Insert_7BEA70);
            inline const auto C44Matrix_RotateAroundZ = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundZ);
            inline const auto CMapDoodadDef_CreateModel = reinterpret_cast<void(__cdecl*)(const char *, CMapDoodadDef *, int32_t, int32_t)>(::wxl::offsets::CMapDoodadDef::CreateModel);
            inline auto& CMap_uniqueId = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::uniqueId);
            inline auto& CMap_doodadDefHash = *reinterpret_cast<TSHashTable_CMapDoodadDef_HASHKEY_DWORD*>(::wxl::offsets::CMap::doodadDefHash);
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

    // CMap::CreateDoodadDef, Wow.exe 0x007BEB40 (cdecl).
    CMapDoodadDef * __cdecl CMap_CreateDoodadDef_007BEB40(const char * fileName, const C3Vector * position, float facing, int32_t waitForLoad)
    {
        int32_t id = stock::CMap_uniqueId--;
        HASHKEY_DWORD key = { 0 };
        stock::TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Ptr(&(stock::CMap_doodadDefHash), nullptr, id, key);
        CMapDoodadDef* doodadDef = stock::CMap_AllocDoodadDef();
        HASHKEY_DWORD insertKey = { 0 };
        stock::TSHashTable_CMapDoodadDef_HASHKEY_DWORD_Insert(&(stock::CMap_doodadDefHash), nullptr, doodadDef, id, insertKey);
        doodadDef->m_position = *position;
        doodadDef->m_scale = 1.0f;
        doodadDef->m_sphere.r = 0.0f;
        doodadDef->m_sphere.c = doodadDef->m_position;
        doodadDef->m_bbox.b = doodadDef->m_position;
        doodadDef->m_bbox.t = doodadDef->m_position;
        C44Matrix_op_set(&(doodadDef->m_mat), [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }());
        doodadDef->m_mat.d0 = position->x;
        doodadDef->m_mat.d1 = position->y;
        doodadDef->m_mat.d2 = position->z;
        stock::C44Matrix_RotateAroundZ(&(doodadDef->m_mat), nullptr, facing);
        C44Matrix_op_set(&(doodadDef->m_identity), [&] { C44Matrix wxl_t; C44Matrix_ctor(&wxl_t); return wxl_t; }());
        doodadDef->m_flags = MAPOBJ_FLAG_UNPLACED;
        doodadDef->m_model = nullptr;
        stock::CMapDoodadDef_CreateModel(fileName, doodadDef, waitForLoad, 0);

        return doodadDef;
    }
}
