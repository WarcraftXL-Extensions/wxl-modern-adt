// SPDX-License-Identifier: GPL-3.0-or-later
// CChunkLiquid::CreateVertXY. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // CChunkLiquid::CreateVertXY, Wow.exe 0x007CDF80 (thiscall).
    void __fastcall CChunkLiquid_CreateVertXY(CChunkLiquid* self, void* /* edx */)
    {
        CMapChunk* owner = self->m_owner;
        int32_t chunkX = owner->m_cOffset.x;
        int32_t chunkY = owner->m_cOffset.y;
        int32_t beginY = self->m_tileBegin.y;
        int32_t rows = self->m_tileEnd.x - self->m_tileBegin.x + 1;
        int32_t beginX = self->m_tileBegin.x;
        int32_t cols = self->m_tileEnd.y - beginY + 1;

        C3Vector* vert = self->m_verts;
        uint32_t index = 0;

        float stepY = -(17066.666f - chunkX * 33.333332f - (17066.666f - (chunkX + 1) * 33.333332f)) * 0.125f;

        for (int32_t row = 0; row < rows; row++) {
            float stepX = 0.125f * -(17066.666f - chunkY * 33.333332f - (17066.666f - (chunkY + 1) * 33.333332f));
            float x = (row + beginX) * stepX;

            for (int32_t col = 0; col < cols; col++) {
                vert->x = x;
                vert->y = (col + beginY) * stepY;
                vert->z = [&](void* wxl_o) { return reinterpret_cast<float(__fastcall*)(void*, void*, uint32_t)>((*reinterpret_cast<void* const* const*>(wxl_o))[1])(wxl_o, nullptr, index++); }(self->m_vertexData) - self->m_owner->m_topLeftCoords.z;
                vert++;
            }
        }
    }
}
