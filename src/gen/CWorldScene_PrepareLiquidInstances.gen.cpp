// SPDX-License-Identifier: GPL-3.0-or-later
// CWorldScene::PrepareLiquidInstances. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/IOMpqArchiveUnit.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMapObj_GetGroup = reinterpret_cast<CMapObjGroup *(__fastcall*)(CMapObj*, void*, int32_t, int32_t)>(::wxl::offsets::CMapObj::GetGroup);
            inline const auto CMapObjGroup_GetLiquidType = reinterpret_cast<int32_t(__fastcall*)(CMapObjGroup*, void*)>(::wxl::offsets::CMapObjGroup::GetLiquidType);
            inline const auto SysMsgPrintf = reinterpret_cast<int32_t(__cdecl*)(STATUS_TYPE, uint32_t, const char *, ...)>(::wxl::offsets::SysMsgPrintf);
            inline const auto WowClientDB_LiquidTypeRec_GetRecord = reinterpret_cast<LiquidTypeRec *(__fastcall*)(WowClientDB_LiquidTypeRec*, void*, int32_t)>(::wxl::offsets::WowClientDB_LiquidTypeRec::GetRecord);
            inline const auto Liquid_CClientEnvironment_Create = reinterpret_cast<Liquid::CClientEnvironment *(__cdecl*)(int32_t)>(::wxl::offsets::Liquid::CClientEnvironment::Create);
            inline const auto Liquid_CMeshGeomFactory_Create = reinterpret_cast<Liquid::CMeshGeomFactory *(__cdecl*)(CMapObj *, CMapObjGroup *)>(::wxl::offsets::Liquid::CMeshGeomFactory::Create);
            inline const auto Liquid_CMeshGeomFactory_SetMagma = reinterpret_cast<void(__fastcall*)(Liquid::CMeshGeomFactory*, void*, int32_t)>(::wxl::offsets::Liquid::CMeshGeomFactory::SetMagma);
            inline const auto CMapObj_GetLiquidMaterial = reinterpret_cast<SMOMaterial *(__fastcall*)(CMapObj*, void*, int32_t)>(::wxl::offsets::CMapObj::GetLiquidMaterial);
            inline const auto Liquid_CMeshGeomFactory_SetDiffuseColor = reinterpret_cast<void(__fastcall*)(Liquid::CMeshGeomFactory*, void*, const CImVector &)>(::wxl::offsets::Liquid::CMeshGeomFactory::SetDiffuseColor);
            inline const auto Liquid_CMeshGeomFactory_SetTexCoord1ValueX = reinterpret_cast<void(__fastcall*)(Liquid::CMeshGeomFactory*, void*, float)>(::wxl::offsets::Liquid::CMeshGeomFactory::SetTexCoord1ValueX);
            inline const auto Liquid_CInstance_Create = reinterpret_cast<Liquid::CInstance *(__cdecl*)()>(::wxl::offsets::Liquid::CInstance::Create);
            inline const auto Liquid_CMaterialBank_GetMaterial = reinterpret_cast<Liquid::IMaterial *(__cdecl*)(uint32_t)>(::wxl::offsets::Liquid::CMaterialBank::GetMaterial);
            inline const auto Liquid_CSettingsBank_GetSettings = reinterpret_cast<Liquid::CMaterialSettings *(__cdecl*)(uint32_t)>(::wxl::offsets::Liquid::CSettingsBank::GetSettings);
            inline const auto C44Matrix_op_set = reinterpret_cast<C44Matrix &(__fastcall*)(C44Matrix*, void*, const C44Matrix &)>(::wxl::offsets::C44Matrix::operator_assign);
            inline const auto Liquid_CRenderer_Draw = reinterpret_cast<void(__fastcall*)(Liquid::CRenderer*, void*, Liquid::CInstance *)>(::wxl::offsets::Liquid::CRenderer::Draw);
            inline auto& CWorldScene_sortTable = *reinterpret_cast<CSortTable*>(::wxl::offsets::CWorldScene::sortTable);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
            inline auto& CWorldScene_s_liquidRenderer = *reinterpret_cast<Liquid::CRenderer **>(::wxl::offsets::CWorldScene::s_liquidRenderer);
            inline auto& g_liquidTypeDB = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(::wxl::offsets::g_liquidTypeDB);
            inline auto& g_liquidMaterialDB = *reinterpret_cast<WowClientDB_LiquidMaterialRec*>(::wxl::offsets::g_liquidMaterialDB);
        }
    }

    // TSLink<CMapObjDefGroup>::Next, inlined in Wow.exe: a function of its own here.
    static CMapObjDefGroup * __cdecl TSLink_CMapObjDefGroup_Next(TSLink_CMapObjDefGroup* self)
    {
        using T [[maybe_unused]] = CMapObjDefGroup;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSGetExplicitLink<CMapObjDefGroup>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapObjDefGroup * __cdecl TSGetExplicitLink_CMapObjDefGroup_Link(CMapObjDefGroup * nodeptr, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapObjDefGroup;
        return reinterpret_cast<TSLink_CMapObjDefGroup*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
    }

    // TSList<CMapObjDefGroup, TSGetExplicitLink<CMapObjDefGroup>>::Link, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapObjDefGroup * __cdecl TSList_CMapObjDefGroup_TSGetExplicitLink_Link(TSList_CMapObjDefGroup_TSGetExplicitLink_CMapObjDefGroup* self, CMapObjDefGroup * ptr)
    {
        using T [[maybe_unused]] = CMapObjDefGroup;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapObjDefGroup;
        return ptr ? TSGetExplicitLink_CMapObjDefGroup_Link(ptr, self->m_linkoffset) : &self->m_terminator;
    }

    // TSList<CMapObjDefGroup, TSGetExplicitLink<CMapObjDefGroup>>::Next, inlined in Wow.exe: a function of its own here.
    static CMapObjDefGroup * __cdecl TSList_CMapObjDefGroup_TSGetExplicitLink_Next(TSList_CMapObjDefGroup_TSGetExplicitLink_CMapObjDefGroup* self, CMapObjDefGroup * ptr)
    {
        using T [[maybe_unused]] = CMapObjDefGroup;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapObjDefGroup;
        return TSLink_CMapObjDefGroup_Next(TSList_CMapObjDefGroup_TSGetExplicitLink_Link(self, ptr));
    }

    // CImVector::CImVector, inlined in Wow.exe: a function of its own here.
    static void __cdecl CImVector_ctor(CImVector* self)
    {
        self->b = 0;
        self->g = 0;
        self->r = 0;
        self->a = 0;
    }

    // TSLink<CMapObjDefGroup>::NextLink, inlined in Wow.exe: a function of its own here.
    static TSLink_CMapObjDefGroup * __cdecl TSLink_CMapObjDefGroup_NextLink(TSLink_CMapObjDefGroup* self, ptrdiff_t linkoffset)
    {
        using T [[maybe_unused]] = CMapObjDefGroup;
        uintptr_t next = reinterpret_cast<uintptr_t>(self->m_next);

        if ((next & 1) || !next) {
            return reinterpret_cast<TSLink_CMapObjDefGroup*>(next & ~static_cast<uintptr_t>(1));
        }

        if (linkoffset < 0) {
            linkoffset = reinterpret_cast<uint8_t*>(self) - reinterpret_cast<uint8_t*>(self->m_prevLink->m_next);
        }

        return reinterpret_cast<TSLink_CMapObjDefGroup*>(reinterpret_cast<uint8_t*>(self->m_next) + linkoffset);
    }

    // TSLink<CMapObjDefGroup>::Unlink, inlined in Wow.exe: a function of its own here.
    static void __cdecl TSLink_CMapObjDefGroup_Unlink(TSLink_CMapObjDefGroup* self)
    {
        using T [[maybe_unused]] = CMapObjDefGroup;
        if (self->m_prevLink) {
            TSLink_CMapObjDefGroup_NextLink(self, -1)->m_prevLink = self->m_prevLink;
            self->m_prevLink->m_next = self->m_next;
            self->m_prevLink = nullptr;
            self->m_next = nullptr;
        }
    }

    // TSList<CMapObjDefGroup, TSGetExplicitLink<CMapObjDefGroup>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapObjDefGroup * __cdecl TSList_CMapObjDefGroup_TSGetExplicitLink_Head(TSList_CMapObjDefGroup_TSGetExplicitLink_CMapObjDefGroup* self)
    {
        using T [[maybe_unused]] = CMapObjDefGroup;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapObjDefGroup;
        return TSLink_CMapObjDefGroup_Next(&(self->m_terminator));
    }

    // TSLink<CMapBaseObjLink>::Next, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSLink_CMapBaseObjLink_Next(TSLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        return (reinterpret_cast<uintptr_t>(self->m_next) & 1) ? nullptr : self->m_next;
    }

    // TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink>>::Head, inlined in Wow.exe: a function of its own here.
    static CMapBaseObjLink * __cdecl TSList_CMapBaseObjLink_TSGetExplicitLink_Head(TSList_CMapBaseObjLink_TSGetExplicitLink_CMapBaseObjLink* self)
    {
        using T [[maybe_unused]] = CMapBaseObjLink;
        using TGetLink [[maybe_unused]] = TSGetExplicitLink_CMapBaseObjLink;
        return TSLink_CMapBaseObjLink_Next(&(self->m_terminator));
    }

    // WowClientDB<LiquidTypeRec>::GetRecord, inlined in Wow.exe: a function of its own here.
    static LiquidTypeRec * __cdecl WowClientDB_LiquidTypeRec_GetRecord(WowClientDB_LiquidTypeRec* self, int32_t id)
    {
        using T [[maybe_unused]] = LiquidTypeRec;
        if (id < self->m_minID || id > self->m_maxID) {
            return nullptr;
        }

        return self->m_recordsById[id - self->m_minID];
    }

    // WowClientDB<LiquidMaterialRec>::GetRecord, inlined in Wow.exe: a function of its own here.
    static LiquidMaterialRec * __cdecl WowClientDB_LiquidMaterialRec_GetRecord(WowClientDB_LiquidMaterialRec* self, int32_t id)
    {
        using T [[maybe_unused]] = LiquidMaterialRec;
        if (id < self->m_minID || id > self->m_maxID) {
            return nullptr;
        }

        return self->m_recordsById[id - self->m_minID];
    }

    // CWorldScene::PrepareLiquidInstances, Wow.exe 0x00793D20 (cdecl).
    void __cdecl CWorldScene_PrepareLiquidInstances(void)
    {
        CMapObjDefGroup* group = TSList_CMapObjDefGroup_TSGetExplicitLink_Head(&(stock::CWorldScene_sortTable.m_interiorLiquidGroupList));

        while (group) {
            CMapObjDefGroup* next = TSList_CMapObjDefGroup_TSGetExplicitLink_Next(&(stock::CWorldScene_sortTable.m_interiorLiquidGroupList), group);
            TSLink_CMapObjDefGroup_Unlink(&(group->m_liquidLink));

            if ((stock::CWorld_enables & Enable_MapObjs) && stock::CWorldScene_s_liquidRenderer) {
                if (!group->m_liquidInstance) {
                    CMapObjDef* def = static_cast<CMapObjDef*>(TSList_CMapBaseObjLink_TSGetExplicitLink_Head(&(group->m_parentLinkList))->m_ref);
                    CMapObj* mapObj = def->m_owner;
                    CMapObjGroup* mapObjGroup = stock::CMapObj_GetGroup(mapObj, nullptr, group->m_groupNum, 0);
                    uint32_t liquidType = stock::CMapObjGroup_GetLiquidType((CMapObjGroup*)(mapObjGroup), nullptr);
                    const LiquidTypeRec* typeRec = WowClientDB_LiquidTypeRec_GetRecord(&(stock::g_liquidTypeDB), liquidType);

                    if (!typeRec) {
                        stock::SysMsgPrintf(STATUS_ERROR, 2, "WMO: Liquid type [%d] not found, defaulting to water!", liquidType);
                        liquidType = 1;
                        typeRec = stock::WowClientDB_LiquidTypeRec_GetRecord((WowClientDB_LiquidTypeRec*)(&(stock::g_liquidTypeDB)), nullptr, liquidType);
                    }

                    int32_t exterior;

                    if (((mapObjGroup->m_flags & 0x48) && !(group->m_flags & 2)) || (typeRec->m_flags & 0x200)) {
                        exterior = 1;
                    } else {
                        exterior = 0;

                        if (liquidType < 21 && liquidType && !((liquidType - 1) & 3)) {
                            liquidType = 17;
                            typeRec = WowClientDB_LiquidTypeRec_GetRecord(&(stock::g_liquidTypeDB), liquidType);
                        }
                    }

                    Liquid::CClientEnvironment* environment = stock::Liquid_CClientEnvironment_Create(exterior == 0);
                    Liquid::CMeshGeomFactory* geomFactory = stock::Liquid_CMeshGeomFactory_Create(mapObj, mapObjGroup);
                    const LiquidMaterialRec* materialRec = WowClientDB_LiquidMaterialRec_GetRecord(&(stock::g_liquidMaterialDB), typeRec->m_materialID);
                    stock::Liquid_CMeshGeomFactory_SetMagma(geomFactory, nullptr, materialRec->m_lvf == 1);

                    float texCoord1ValueX = 0.0f;
                    CImVector color = [&] { CImVector wxl_t; CImVector_ctor(&wxl_t); return wxl_t; }();
                    *reinterpret_cast<int32_t*>(&color) = -1;

                    if (!exterior) {
                        SMOMaterial* material = stock::CMapObj_GetLiquidMaterial(mapObj, nullptr, group->m_groupNum);

                        if (material) {
                            color = material->m_diffColor;
                        }

                        texCoord1ValueX = 1.0f;
                    }

                    stock::Liquid_CMeshGeomFactory_SetDiffuseColor(geomFactory, nullptr, color);
                    stock::Liquid_CMeshGeomFactory_SetTexCoord1ValueX(geomFactory, nullptr, texCoord1ValueX);

                    group->m_liquidInstance = stock::Liquid_CInstance_Create();
                    group->m_liquidInstance->m_material = stock::Liquid_CMaterialBank_GetMaterial(liquidType);
                    group->m_liquidInstance->m_settings = stock::Liquid_CSettingsBank_GetSettings(liquidType);
                    group->m_liquidInstance->m_environment = environment;
                    group->m_liquidInstance->m_geomFactory = geomFactory;
                    stock::C44Matrix_op_set(&(group->m_liquidInstance->m_transform), nullptr, def->m_mat);
                    group->m_liquidInstance->m_bounds = group->m_sphere;
                }

                stock::Liquid_CRenderer_Draw(stock::CWorldScene_s_liquidRenderer, nullptr, group->m_liquidInstance);
            }

            group = next;
        }
    }
}
