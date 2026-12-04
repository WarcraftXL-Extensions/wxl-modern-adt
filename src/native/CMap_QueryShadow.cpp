// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::QueryShadow at the tile's alpha scale (a split tile's _tex0 MAMP).

// baseline: gen/CMap_QueryShadow.gen.cpp 0x45ed99b611b35a22

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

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
        // Kept unrounded for the bounds and the cell across, stored for the rest, as Wow.exe does (native/X87.hpp).
        const double yExact = -(pos->y - static_cast<double>(17066.666f));
        const double xExact = -(pos->x - static_cast<double>(17066.666f));
        const float y = static_cast<float>(yExact);
        const float x = static_cast<float>(xExact);

        if (yExact < 0.0 || xExact < 0.0 || yExact >= 34133.332f || xExact >= 34133.332f) {
            return false;
        }

        int32_t cellX = CMath_fint(static_cast<float>(yExact * 0.029999999f) - 0.5f);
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
        uint8_t mamp = bind::MampValue(area);
        int32_t bitX = shadowX >> mamp;

        return (chunk->m_shadowMap[(bitX >> 3) + (shadowY >> mamp) * (8 >> mamp)] & (1 << (bitX & 7))) != 0;
    }
}
