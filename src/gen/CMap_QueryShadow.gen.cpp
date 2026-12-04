// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::QueryShadow. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CMap_GetLoadedArea = reinterpret_cast<CMapArea *(__cdecl*)(int32_t, int32_t)>(::wxl::offsets::CMap::GetLoadedArea);
        }
    }

    // CMath::fint_, inlined in Wow.exe: a function of its own here.
    static int32_t __cdecl CMath_fint(float f)
    {
        return static_cast<int32_t>(lrintf(f));
    }

    // CMap::QueryShadow, Wow.exe 0x007A06A0 (cdecl).
    bool __cdecl CMap_QueryShadow(C3Vector * pos)
    {
        float y = -(pos->y - 17066.666f);
        float x = -(pos->x - 17066.666f);

        if (y < 0.0f || x < 0.0f || y >= 34133.332f || x >= 34133.332f) {
            return false;
        }

        int32_t cellX = CMath_fint(y * 0.029999999f - 0.5f);
        int32_t cellY = CMath_fint(x * 0.029999999f - 0.5f);
        CMapArea* area = stock::CMap_GetLoadedArea((cellX >> 4) & 0x3F, (cellY >> 4) & 0x3F);

        if (!area) {
            return false;
        }

        CMapChunk* chunk = area->m_mapChunks[16 * (cellY & 0xF) + (cellX & 0xF)];

        if (!chunk || !chunk->m_shadowMap) {
            return false;
        }

        int32_t shadowX = CMath_fint(y * 1.92f - 0.5f) & 0x3F;
        int32_t shadowY = CMath_fint(x * 1.92f - 0.5f) & 0x3F;
        uint8_t mamp = area->m_header->m_mampValue;
        int32_t bitX = shadowX >> mamp;

        return (chunk->m_shadowMap[(bitX >> 3) + (shadowY >> mamp) * (8 >> mamp)] & (1 << (bitX & 7))) != 0;
    }
}
