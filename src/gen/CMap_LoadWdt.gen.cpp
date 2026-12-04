// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::LoadWdt. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto SFileOpenFile = reinterpret_cast<int32_t(__stdcall*)(const char *, SFileImpl **)>(::wxl::offsets::SFileOpenFile);
            inline const auto SErrDisplayAppFatal = reinterpret_cast<void(__cdecl*)(const char *, ...)>(::wxl::offsets::SErrDisplayAppFatal);
            inline const auto SFileReadFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl *, void *, uint32_t, uint32_t *, SOVERLAPPED *, uint32_t)>(::wxl::offsets::SFileReadFile);
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr = reinterpret_cast<CMapObjDef *(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr);
            inline const auto CMap_AllocMapObjDef = reinterpret_cast<CMapObjDef *(__cdecl*)()>(::wxl::offsets::CMap::AllocMapObjDef);
            inline const auto TSHashTable_CMapObjDef_HASHKEY_NONE_Insert = reinterpret_cast<void(__fastcall*)(TSHashTable_CMapObjDef_HASHKEY_NONE*, void*, CMapObjDef *, uint32_t, const HASHKEY_NONE &)>(::wxl::offsets::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert);
            inline const auto C44Matrix_RotateAroundZ = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundZ);
            inline const auto C44Matrix_RotateAroundY = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundY);
            inline const auto C44Matrix_RotateAroundX = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundX);
            inline const auto C44Matrix_AffineInverse = reinterpret_cast<C44Matrix*(__fastcall*)(C44Matrix*, void*, C44Matrix*)>(::wxl::offsets::C44Matrix::AffineInverse);
            inline const auto CMapObj_Create = reinterpret_cast<CMapObj *(__cdecl*)(char *)>(::wxl::offsets::CMapObj::Create);
            inline const auto CMap_AllocBaseObjLink = reinterpret_cast<CMapBaseObjLink *(__cdecl*)(CMapBaseObj *)>(::wxl::offsets::CMap::AllocBaseObjLink);
            inline const auto TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail = reinterpret_cast<void(__fastcall*)(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink*, void*, CMapBaseObjLink *)>(::wxl::offsets::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
            inline const auto CMapRenderChunk_SetVertexFormat = reinterpret_cast<void(__cdecl*)(EGxVertexBufferFormat)>(::wxl::offsets::CMapRenderChunk::SetVertexFormat);
            inline const auto CMap_ValidateShaders = reinterpret_cast<void(__cdecl*)()>(::wxl::offsets::CMap::ValidateShaders);
            inline const auto SFileCloseFile = reinterpret_cast<int32_t(__stdcall*)(SFileImpl *)>(::wxl::offsets::SFileCloseFile);
            inline char* const CMap_wdtFilename = reinterpret_cast<char*>(::wxl::offsets::CMap::wdtFilename);
            inline auto& CMap_version = *reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::version);
            inline auto& CMap_header = *reinterpret_cast<SMMapHeader*>(::wxl::offsets::CMap::header);
            inline SMAreaInfo* const CMap_m_areaInfo = reinterpret_cast<SMAreaInfo*>(::wxl::offsets::CMap::m_areaInfo);
            inline auto& CMap_uniqueId = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::uniqueId);
            inline auto& CMap_mapObjDefHash = *reinterpret_cast<TSHashTable_CMapObjDef_HASHKEY_NONE*>(::wxl::offsets::CMap::mapObjDefHash);
            inline auto& CMap_s_mapObjDefHashKey = *reinterpret_cast<HASHKEY_NONE*>(::wxl::offsets::CMap::s_mapObjDefHashKey);
            inline auto& CMap_mapObjDefLinkList = *reinterpret_cast<TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink*>(::wxl::offsets::CMap::mapObjDefLinkList);
            inline auto& CMap_bDungeon = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::bDungeon);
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

    // CMap::LoadWdt, Wow.exe 0x007BF8B0 (cdecl).
    void __cdecl CMap_LoadWdt(void)
    {
        SFileImpl* file = nullptr;
        stock::SFileOpenFile(stock::CMap_wdtFilename, &file);

        if (!file) {
            stock::SErrDisplayAppFatal("CMap::LoadWdt() failed %s\n", stock::CMap_wdtFilename);
        }

        SIffChunk iffChunk;
        iffChunk.m_token = 0;
        iffChunk.m_size = 0;

        stock::SFileReadFile(file, &iffChunk, offsetof(SIffChunk, m_data), nullptr, nullptr, 0);
        stock::SFileReadFile(file, &stock::CMap_version, sizeof(stock::CMap_version), nullptr, nullptr, 0);
        stock::SFileReadFile(file, &iffChunk, offsetof(SIffChunk, m_data), nullptr, nullptr, 0);
        stock::SFileReadFile(file, &stock::CMap_header, sizeof(stock::CMap_header), nullptr, nullptr, 0);
        stock::SFileReadFile(file, &iffChunk, offsetof(SIffChunk, m_data), nullptr, nullptr, 0);
        stock::SFileReadFile(file, stock::CMap_m_areaInfo, 4096 * sizeof(SMAreaInfo), nullptr, nullptr, 0);

        if (stock::CMap_header.m_flags & 1) {
            char fileName[256];
            stock::SFileReadFile(file, &iffChunk, offsetof(SIffChunk, m_data), nullptr, nullptr, 0);
            stock::SFileReadFile(file, fileName, iffChunk.m_size, nullptr, nullptr, 0);
            stock::SFileReadFile(file, &iffChunk, offsetof(SIffChunk, m_data), nullptr, nullptr, 0);

            SMMapObjDef def;
            stock::SFileReadFile(file, &def, sizeof(def), nullptr, nullptr, 0);
            def.m_uniqueId = stock::CMap_uniqueId--;

            CMapObjDef* mapObjDef = stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Ptr(&(stock::CMap_mapObjDefHash), nullptr, def.m_uniqueId, stock::CMap_s_mapObjDefHashKey);

            if (!mapObjDef) {
                mapObjDef = stock::CMap_AllocMapObjDef();
                stock::TSHashTable_CMapObjDef_HASHKEY_NONE_Insert(&(stock::CMap_mapObjDefHash), nullptr, mapObjDef, def.m_uniqueId, stock::CMap_s_mapObjDefHashKey);

                mapObjDef->m_position.x = -def.m_position.z;
                mapObjDef->m_position.y = -def.m_position.x;
                mapObjDef->m_position.z = def.m_position.y;

                float rotX = def.m_rotation.z * 0.017453292f;
                float rotY = def.m_rotation.x * 0.017453292f;
                float rotZ = 0.017453292f * def.m_rotation.y;

                mapObjDef->m_flags = static_cast<MapObjFlag>(0);
                mapObjDef->m_nameId = def.m_nameId;
                mapObjDef->m_doodadSet = def.m_doodadSet;
                mapObjDef->m_nameSet = def.m_nameSet;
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
                stock::C44Matrix_RotateAroundZ(&(mapObjDef->m_mat), nullptr, rotZ + 3.1415927f);
                stock::C44Matrix_RotateAroundY(&(mapObjDef->m_mat), nullptr, rotY);
                stock::C44Matrix_RotateAroundX(&(mapObjDef->m_mat), nullptr, rotX);
                C44Matrix_op_set(&(mapObjDef->m_invMat), [&] { C44Matrix wxl_r; stock::C44Matrix_AffineInverse((C44Matrix*)(&(mapObjDef->m_mat)), nullptr, &wxl_r); return wxl_r; }());

                mapObjDef->m_bbox.b.x = -def.m_extents.t.z;
                mapObjDef->m_bbox.b.y = -def.m_extents.t.x;
                mapObjDef->m_bbox.b.z = def.m_extents.b.y;
                mapObjDef->m_bbox.t.x = -def.m_extents.b.z;
                mapObjDef->m_bbox.t.y = -def.m_extents.b.x;
                mapObjDef->m_bbox.t.z = def.m_extents.t.y;

                mapObjDef->m_sphere.c.x = (mapObjDef->m_bbox.b.x + mapObjDef->m_bbox.t.x) * 0.5f;
                mapObjDef->m_sphere.c.y = (mapObjDef->m_bbox.t.y + mapObjDef->m_bbox.b.y) * 0.5f;
                mapObjDef->m_sphere.c.z = 0.5f * (mapObjDef->m_bbox.t.z + mapObjDef->m_bbox.b.z);
                float dz = mapObjDef->m_bbox.t.z - mapObjDef->m_sphere.c.z;
                float dy = mapObjDef->m_bbox.t.y - mapObjDef->m_sphere.c.y;
                float dx = mapObjDef->m_bbox.t.x - mapObjDef->m_sphere.c.x;
                mapObjDef->m_sphere.r = sqrtf(dx * dx + dy * dy + dz * dz);

                mapObjDef->m_lightsArray.m_count = 0;
                mapObjDef->m_owner = stock::CMapObj_Create(fileName);
            }

            CMapBaseObjLink* link = stock::CMap_AllocBaseObjLink(mapObjDef);
            link->m_ref = nullptr;
            stock::TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink_LinkToTail(&(stock::CMap_mapObjDefLinkList), nullptr, link);
            stock::CMap_bDungeon = 1;
        }

        if (stock::CMap_header.m_flags & 2) {
            stock::CMapRenderChunk_SetVertexFormat(GxVBF_PNC);
        } else {
            stock::CMapRenderChunk_SetVertexFormat(GxVBF_PN);
        }

        stock::CMap_ValidateShaders();
        stock::SFileCloseFile(file);
    }
}
