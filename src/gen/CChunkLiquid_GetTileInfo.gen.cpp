// SPDX-License-Identifier: GPL-3.0-or-later
// CChunkLiquid::GetTileInfo. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
        }
    }

    // CChunkLiquid::GetTileInfo, Wow.exe 0x007CE180 (thiscall).
    bool __fastcall CChunkLiquid_GetTileInfo(CChunkLiquid* self, void* /* edx */, const C2iVector & tile, int32_t * type, int32_t * flag6, int32_t * flag7)
    {
        if (!self->m_tiles) {
            return false;
        }

        const uint8_t* entry = &self->m_tiles[tile.x + 8 * tile.y];
        *type = *entry & 0xF;
        *flag6 = (*entry >> 6) & 1;
        *flag7 = *entry >> 7;

        return *type != 15 && ((*type ^ (self->m_type - 1)) & 3) == 0;
    }
}
