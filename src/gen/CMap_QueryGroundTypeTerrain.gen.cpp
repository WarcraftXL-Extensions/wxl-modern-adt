// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::QueryGroundTypeTerrain. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMap_GetLoadedArea = reinterpret_cast<CMapArea *(__cdecl*)(int32_t, int32_t)>(::wxl::offsets::CMap::GetLoadedArea);
            inline const auto WowClientDB_GroundEffectTextureRec_GetRecord = reinterpret_cast<GroundEffectTextureRec *(__fastcall*)(WowClientDB_GroundEffectTextureRec*, void*, int32_t)>(::wxl::offsets::WowClientDB_LiquidTypeRec::GetRecord);
            inline uint32_t* const CMap_s_holeMask = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_holeMask);
            inline uint16_t* const CMap_s_2bitSplatMask = reinterpret_cast<uint16_t*>(::wxl::offsets::CMap::s_2bitSplatMask);
            inline uint32_t* const CMap_s_2bitSplatShft = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_2bitSplatShft);
            inline auto& g_groundEffectTextureDB = *reinterpret_cast<WowClientDB_GroundEffectTextureRec*>(::wxl::offsets::g_groundEffectTextureDB);
        }
    }

    // CMath::fint_, inlined in Wow.exe: a function of its own here.
    static int32_t __cdecl CMath_fint(float f)
    {
        return static_cast<int32_t>(lrintf(f));
    }

    // CMap::QueryGroundTypeTerrain, Wow.exe 0x007A0530 (cdecl).
    bool __cdecl CMap_QueryGroundTypeTerrain(C3Vector * pos, uint32_t * groundType)
    {
        float y = -(pos->y - 17066.666f);
        float x = -(pos->x - 17066.666f);

        if (y < 0.0f || x < 0.0f || y >= 34133.332f || x >= 34133.332f) {
            return false;
        }

        float cellYf = x * 0.24f;
        float cellXf = y * 0.24f;
        int32_t cellY = CMath_fint(cellYf - 0.5f);
        int32_t cellX = CMath_fint(cellXf - 0.5f);

        CMapArea* area = stock::CMap_GetLoadedArea((cellX >> 7) & 0x3F, (cellY >> 7) & 0x3F);

        if (!area) {
            return false;
        }

        CMapChunk* chunk = area->m_mapChunks[16 * ((cellY >> 3) & 0xF) + ((cellX >> 3) & 0xF)];

        if (!chunk) {
            return false;
        }

        int32_t col = cellX & 7;
        int32_t row = cellY & 7;

        if (chunk->m_header->m_holes & stock::CMap_s_holeMask[4 * (row >> 1) + (col >> 1)]) {
            return false;
        }

        uint32_t layer = (stock::CMap_s_2bitSplatMask[col] & reinterpret_cast<uint16_t*>(chunk->m_lowQualityTexMap)[row]) >> stock::CMap_s_2bitSplatShft[col];
        GroundEffectTextureRec* rec = stock::WowClientDB_GroundEffectTextureRec_GetRecord((WowClientDB_GroundEffectTextureRec*)(&(stock::g_groundEffectTextureDB)), nullptr, chunk->m_layers[layer].m_offectId);

        if (!rec) {
            return false;
        }

        *groundType = rec->m_sound;
        return true;
    }
}
