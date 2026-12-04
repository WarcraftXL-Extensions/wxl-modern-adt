// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::CreateIndices. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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
            inline uint32_t* const CMap_s_holeMask = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_holeMask);
        }
    }

    // CMapChunk::CreateIndices, Wow.exe 0x007C3B60 (thiscall).
    int16_t __fastcall CMapChunk_CreateIndices(CMapChunk* self, void* /* edx */, char * buf, int32_t baseVertex)
    {
        uint16_t* indexDst = reinterpret_cast<uint16_t*>(buf);
        int16_t totalIndices = 0;

        for (int row = 0; row < 8; ++row) {
            for (int col = 0; col < 8; ++col) {
                int holeMaskIndex = (row / 2) * 4 + (col / 2);
                if (self->m_header->m_holes & stock::CMap_s_holeMask[holeMaskIndex])
                    continue;

                uint16_t TL = baseVertex + col;
                uint16_t TR = baseVertex + col + 1;
                uint16_t C = baseVertex + col + 9;
                uint16_t BL = baseVertex + col + 17;
                uint16_t BR = baseVertex + col + 18;

                indexDst[0] = C;
                indexDst[1] = TL;
                indexDst[2] = BL;
                indexDst[3] = C;
                indexDst[4] = TR;
                indexDst[5] = TL;
                indexDst[6] = C;
                indexDst[7] = BR;
                indexDst[8] = TR;
                indexDst[9] = C;
                indexDst[10] = BL;
                indexDst[11] = BR;
                indexDst += 12;
                totalIndices += 12;
            }

            baseVertex += 17;
        }

        return totalIndices;
    }
}
