// SPDX-License-Identifier: GPL-3.0-or-later
// CChunkLiquid::TileExists. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CBitArray.hpp"
#include "wxl/offsets/CChunkLiquid.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CChunkLiquid_GetTileInfo = reinterpret_cast<bool(__fastcall*)(CChunkLiquid*, void*, const C2iVector &, int32_t *, int32_t *, int32_t *)>(::wxl::offsets::CChunkLiquid::GetTileInfo);
            inline const auto CBitArray_Get = reinterpret_cast<int32_t(__fastcall*)(CBitArray*, void*, uint32_t)>(::wxl::offsets::CBitArray::Get);
        }
    }

    // CChunkLiquid::TileExists, Wow.exe 0x007CE1F0 (thiscall).
    bool __fastcall CChunkLiquid_TileExists(CChunkLiquid* self, void* /* edx */, uint32_t x, uint32_t y)
    {
        if (self->m_tiles) {
            C2iVector tile;
            tile.x = x;
            tile.y = y;

            int32_t type;
            int32_t flag6;
            int32_t flag7;

            return stock::CChunkLiquid_GetTileInfo((CChunkLiquid*)(self), nullptr, tile, &type, &flag6, &flag7);
        }

        if (x < static_cast<uint32_t>(self->m_tileBegin.y)) {
            return false;
        }

        return y >= static_cast<uint32_t>(self->m_tileBegin.x) && x < static_cast<uint32_t>(self->m_tileEnd.y) && y < static_cast<uint32_t>(self->m_tileEnd.x) && stock::CBitArray_Get((CBitArray*)(&(self->m_tileBits)), nullptr, x + (self->m_tileEnd.y - self->m_tileBegin.y) * (y - self->m_tileBegin.x) - self->m_tileBegin.y);
    }
}
