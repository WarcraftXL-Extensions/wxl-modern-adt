// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CAreaData::GetInstanceDesc. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // Liquid::CAreaData::GetInstanceDesc, Wow.exe 0x008A3090 (thiscall).
    const SMLiquidInstance * __fastcall Liquid_CAreaData_GetInstanceDesc(Liquid::CAreaData* self, void* /* edx */, const SMLiquidChunkDesc * chunk, uint32_t index)
    {
        return reinterpret_cast<const SMLiquidInstance*>(self->m_data + chunk->m_offsetInstances) + index;
    }
}
