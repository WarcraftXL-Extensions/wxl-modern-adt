// SPDX-License-Identifier: GPL-3.0-or-later
// CChunkLiquid::GetHeight. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // CChunkLiquid::GetHeight, Wow.exe 0x007CE0B0 (thiscall).
    bool __fastcall CChunkLiquid_GetHeight(CChunkLiquid* self, void* /* edx */, const C2Vector & frac, const C2iVector & tile, float & height)
    {
        if (tile.x < self->m_tileBegin.y || tile.y < self->m_tileBegin.x || tile.x > self->m_tileEnd.y || tile.y > self->m_tileEnd.x) {
            return false;
        }

        int32_t cols = self->m_tileEnd.y - self->m_tileBegin.y + 1;
        uint32_t index = (tile.x - self->m_tileBegin.y) + cols * (tile.y - self->m_tileBegin.x);
        uint32_t next = index + cols;

        float h00 = [&](void* wxl_o) { return reinterpret_cast<float(__fastcall*)(void*, void*, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, index); }(self->m_vertexData);
        float h01 = [&](void* wxl_o) { return reinterpret_cast<float(__fastcall*)(void*, void*, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, index + 1); }(self->m_vertexData);
        float h10 = [&](void* wxl_o) { return reinterpret_cast<float(__fastcall*)(void*, void*, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, next); }(self->m_vertexData);
        float h11 = [&](void* wxl_o) { return reinterpret_cast<float(__fastcall*)(void*, void*, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, next + 1); }(self->m_vertexData);

        float top = h00 + (h01 - h00) * frac.x;
        height = top + (h10 + (h11 - h10) * frac.x - top) * frac.y;

        return true;
    }
}
