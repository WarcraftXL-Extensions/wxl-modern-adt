// SPDX-License-Identifier: GPL-3.0-or-later
// CWorldScene::UpdateViewerLiquid with particles only for types the client's particulate can place (bind/LiquidMaterials).

// baseline: gen/CWorldScene_UpdateViewerLiquid.gen.cpp 0x0252d65472e5b66c

#include "gen/Types.gen.hpp"
#include "bind/LiquidMaterials.hpp"
#include "bind/Liquids.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapObjGroup.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/DayNight.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/Particulate.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/O.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CMap_QueryLiquidStatus = reinterpret_cast<bool(__cdecl*)(C3Vector *, int32_t *, float *, int32_t *, int32_t)>(::wxl::offsets::CMap::QueryLiquidStatus);
            inline const auto op_mul = reinterpret_cast<C3Vector*(__cdecl*)(C3Vector*, const C3Vector &, const C44Matrix &)>(::wxl::offsets::operator_mul_4C21B0);
            inline const auto CMapObj_GetGroup = reinterpret_cast<CMapObjGroup *(__fastcall*)(CMapObj*, void*, int32_t, int32_t)>(::wxl::offsets::CMapObj::GetGroup);
            inline const auto CMapObjGroup_QueryLiquid = reinterpret_cast<bool(__fastcall*)(CMapObjGroup*, void*, const C3Vector &, int32_t *, float *)>(::wxl::offsets::CMapObjGroup::QueryLiquid);
            inline const auto Particulate_InitParticles = reinterpret_cast<void(__fastcall*)(Particulate*, void*, uint32_t)>(::wxl::offsets::Particulate::InitParticles);
            inline const auto Particulate_SetScale = reinterpret_cast<void(__fastcall*)(Particulate*, void*, float)>(::wxl::offsets::Particulate::SetScale);
            inline const auto DayNight_ResetFogAccumulators = reinterpret_cast<void(__cdecl*)(bool)>(::wxl::offsets::DayNight::ResetFogAccumulators);
            inline const auto Liquid_InvalidateProceduralTextures = reinterpret_cast<void(__cdecl*)()>(::wxl::offsets::Liquid::InvalidateProceduralTextures);
            inline auto& s_viewerLiquidDepth = *reinterpret_cast<float*>(::wxl::offsets::s_viewerLiquidDepth);
            inline auto& CWorldScene_s_viewerMapObjDef = *reinterpret_cast<CMapObjDef **>(::wxl::offsets::CWorldScene::s_viewerMapObjDef);
            inline auto& CWorldScene_s_activeWorldView = *reinterpret_cast<C3Vector*>(::wxl::offsets::CWorldScene::s_camPos);
            inline auto& CWorldScene_s_viewerMapObjGroups = *reinterpret_cast<TSGrowableArray_unsignedint*>(::wxl::offsets::CWorldScene::s_viewerMapObjGroups);
            inline auto& s_liquidTypeId = *reinterpret_cast<uint32_t*>(::wxl::offsets::s_liquidTypeId);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
            inline auto& g_liquidTypeDB = *reinterpret_cast<WowClientDB_LiquidTypeRec*>(::wxl::offsets::g_liquidTypeDB);
            inline auto& CWorld_particulate = *reinterpret_cast<Particulate **>(::wxl::offsets::CWorld::particulate);
        }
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

    // CWorldScene::UpdateViewerLiquid, Wow.exe 0x00790920 (cdecl).
    void __cdecl CWorldScene_UpdateViewerLiquid(void)
    {
        bind::Tick();
        stock::s_viewerLiquidDepth = 0.0f;
        int32_t liquidType = 0;
        float level;

        if (!stock::CWorldScene_s_viewerMapObjDef) {
            int32_t flags = 0;

            if (stock::CMap_QueryLiquidStatus(&stock::CWorldScene_s_activeWorldView, &liquidType, &level, &flags, 1)) {
                stock::s_viewerLiquidDepth = level - stock::CWorldScene_s_activeWorldView.z;
            }
        } else {
            C3Vector local = [&] { C3Vector wxl_r; stock::op_mul(&wxl_r, stock::CWorldScene_s_activeWorldView, stock::CWorldScene_s_viewerMapObjDef->m_invMat); return wxl_r; }();
            CMapObjGroup* group = stock::CMapObj_GetGroup(stock::CWorldScene_s_viewerMapObjDef->m_owner, nullptr, stock::CWorldScene_s_viewerMapObjGroups.m_data[0], 0);

            if (group && stock::CMapObjGroup_QueryLiquid(group, nullptr, local, &liquidType, &level)) {
                stock::s_viewerLiquidDepth = level - local.z;
            }
        }

        int32_t leftLiquid = 0;

        if (liquidType) {
            if (liquidType != static_cast<int32_t>(stock::s_liquidTypeId) && (stock::CWorld_enables & 0x2000000)) {
                const LiquidTypeRec* rec = WowClientDB_LiquidTypeRec_GetRecord(&(stock::g_liquidTypeDB), liquidType);
                // Particles only where the client's particulate can place them (its slot table's rows).
                bool particles = (rec->m_flags & 8) != 0 && bind::ParticlesDrawable(liquidType, rec);
                stock::CWorld_particulate->m_enabled = particles;

                if (particles) {
                    stock::Particulate_InitParticles(stock::CWorld_particulate, nullptr, liquidType);
                    stock::Particulate_SetScale(stock::CWorld_particulate, nullptr, rec->m_particleScale * 0.027777778f);
                }
            }
        } else if (stock::s_liquidTypeId) {
            leftLiquid = 1;
        }

        stock::s_liquidTypeId = liquidType;

        if (leftLiquid) {
            stock::DayNight_ResetFogAccumulators(true);
        }

        stock::Liquid_InvalidateProceduralTextures();
    }
}
