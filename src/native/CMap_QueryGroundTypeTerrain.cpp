// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::QueryGroundTypeTerrain with the file's 8x8 holes and only the layers a chunk holds (eight on a split tile).

// baseline: gen/CMap_QueryGroundTypeTerrain.gen.cpp 0x333d9af8c3aab900

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"
#include "bind/GroundEffects.hpp"
#include "limits/Holes.hpp"
#include "native/Natives.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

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
        // Kept unrounded for the bounds and the cell across, stored for the rest, as Wow.exe does (native/X87.hpp).
        const double yExact = -(pos->y - static_cast<double>(17066.666f));
        const double xExact = -(pos->x - static_cast<double>(17066.666f));
        const float x = static_cast<float>(xExact);

        if (yExact < 0.0 || xExact < 0.0 || yExact >= 34133.332f || xExact >= 34133.332f) {
            return false;
        }

        float cellYf = x * 0.24f;
        float cellXf = static_cast<float>(yExact * 0.24f);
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

        const bool hole = g_groundQuery.holes
            ? limits::IsHole(chunk->m_header, chunk->m_header->m_flags, chunk->m_header->m_holes, stock::CMap_s_holeMask, row, col)
            : (chunk->m_header->m_holes & stock::CMap_s_holeMask[4 * (row >> 1) + (col >> 1)]) != 0;

        if (hole) {
            return false;
        }

        uint32_t layer = (stock::CMap_s_2bitSplatMask[col] & reinterpret_cast<uint16_t*>(chunk->m_lowQualityTexMap)[row]) >> stock::CMap_s_2bitSplatShft[col];

        // Only layers the chunk holds are read: none gives the client's own answer for ground it cannot name;
        // a cell naming a layer past them takes the base layer, the one drawn under every cell.
        if (g_groundQuery.bounded) {
            const uint32_t count = bind::LayerCount(chunk);

            // A split tile names layers past the client's four with two more bits a cell beside its map.
            if (const uint16_t* extra = bind::ExtraLayerBits(chunk)) {
                layer = bind::PredominantLayer(chunk, extra, row, col);
            }

            if (!count) {
                return false;
            }

            if (layer >= count) {
                layer = 0;
            }
        }

        GroundEffectTextureRec* rec = stock::WowClientDB_GroundEffectTextureRec_GetRecord((WowClientDB_GroundEffectTextureRec*)(&(stock::g_groundEffectTextureDB)), nullptr, chunk->m_layers[layer].m_offectId);

        if (!rec) {
            return false;
        }

        *groundType = rec->m_sound;
        return true;
    }
}
