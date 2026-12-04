// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CAreaData::GetChunkDesc. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // Liquid::CAreaData::GetChunkDesc, Wow.exe 0x008A3070 (thiscall).
    const SMLiquidChunkDesc * __fastcall Liquid_CAreaData_GetChunkDesc(Liquid::CAreaData* self, void* /* edx */, uint32_t x, uint32_t y)
    {
        return reinterpret_cast<const SMLiquidChunkDesc*>(self->m_data) + (x + 16 * y);
    }
}
