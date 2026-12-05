// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::QueryGroundTypeTerrain replaced whole: the ground type (the footstep sound of a ground effect) under a world
// position. The loaded tile, chunk and 8x8 cell under it are found, holes give none, and the cell's predominant layer
// names the ground effect whose sound is returned. Holes are read in 8x8 where newer files keep them (setting Holes);
// only the layers a chunk holds are read, eight on a split tile, a missing one read as the base layer (GroundQuery).
// Float steps follow Wow.exe's x87 at double precision: doubles where it keeps a value, a float cast where it stores.

#include "bind/ChunkLayers.hpp"
#include "bind/GroundEffects.hpp"
#include "limits/Holes.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"

#include <cmath>
#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            inline const auto GetLoadedArea = reinterpret_cast<CMapArea*(__cdecl*)(int32_t, int32_t)>(off::CMap::GetLoadedArea);
            // The client's shared record lookup (thiscall on a table's IDatabase part): the id.
            inline const auto GetRecord =
                reinterpret_cast<GroundEffectTextureRec*(__fastcall*)(void*, void*, int32_t)>(off::WowClientDB_LiquidTypeRec::GetRecord);
            // The ground effect table's IDatabase part, as the client passes it.
            inline void* EffectTable() { return reinterpret_cast<void*>(off::g_groundEffectTextureDB + 0x18); }
            inline const uint32_t* HoleMask() { return reinterpret_cast<const uint32_t*>(off::CMap::s_holeMask); }
            inline const uint16_t* LayerMask() { return reinterpret_cast<const uint16_t*>(off::CMap::s_2bitSplatMask); }
            inline const uint32_t* LayerShift() { return reinterpret_cast<const uint32_t*>(off::CMap::s_2bitSplatShft); }
        }

        constexpr float kHalfWorld = 17066.666f;
        constexpr float kWorld = 34133.332f;
        constexpr float kCellsPerYard = 0.24f;

        /// The nearest integer, ties to even, as the x87 stores it: 0x80000000 for NaN and out of range.
        int32_t NearestInt(double v)
        {
            const double r = std::nearbyint(v);
            return r >= -2147483648.0 && r <= 2147483647.0 ? static_cast<int32_t>(r) : INT32_MIN;
        }
    }

    // CMap::QueryGroundTypeTerrain (cdecl): the position, where the ground type goes.
    bool __cdecl CMap_QueryGroundTypeTerrain(C3Vector* pos, uint32_t* groundType)
    {
        // Distances from the map's corner, kept as computed; NaN passes the bounds as it does in the client.
        const double ey = static_cast<double>(kHalfWorld) - pos->y;
        const double ex = static_cast<double>(kHalfWorld) - pos->x;
        if (ey < 0.0 || ex < 0.0 || ey >= kWorld || ex >= kWorld)
            return false;
        // Map cell indices: the column from the computed distance, the row from the stored one, both then in floats.
        const float colScaled = static_cast<float>(ey * kCellsPerYard);
        const float colCentred = colScaled - 0.5f;
        const int32_t gc = NearestInt(colCentred);
        const float exStored = static_cast<float>(ex);
        const float rowScaled = exStored * kCellsPerYard;
        const float rowCentred = rowScaled - 0.5f;
        const int32_t gr = NearestInt(rowCentred);

        const CMapArea* area = stock::GetLoadedArea((gc >> 7) & 63, (gr >> 7) & 63);
        if (!area)
            return false;
        const CMapChunk* chunk = area->m_mapChunks[16 * ((gr >> 3) & 15) + ((gc >> 3) & 15)];
        if (!chunk)
            return false;
        const int col = gc & 7, row = gr & 7;

        const SMChunk* header = chunk->m_header;
        if (g_groundQuery.holes)
        {
            if (limits::IsHole(header, header->m_flags, header->m_holes, stock::HoleMask(), row, col))
                return false;
        }
        else if (header->m_holes & stock::HoleMask()[4 * (row / 2) + col / 2])
            return false;

        const uint16_t word = reinterpret_cast<const uint16_t*>(chunk->m_lowQualityTexMap)[row];
        uint32_t layer = (word & stock::LayerMask()[col]) >> (stock::LayerShift()[col] & 31);
        if (g_groundQuery.bounded)
        {
            if (const uint16_t* extra = bind::ExtraLayerBits(chunk))
                layer = bind::PredominantLayer(chunk, extra, row, col);
            const uint32_t layers = bind::LayerCount(chunk);
            if (!layers)
                return false;
            if (layer >= layers)
                layer = 0;
        }

        const GroundEffectTextureRec* record =
            stock::GetRecord(stock::EffectTable(), nullptr, static_cast<int32_t>(chunk->m_layers[layer].m_offectId));
        if (!record)
            return false;
        *groundType = static_cast<uint32_t>(record->m_sound);
        return true;
    }
}
