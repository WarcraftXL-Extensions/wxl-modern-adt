// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CAreaData::GetFishableTable. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/Liquid.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline uint8_t* const Liquid_CAreaData_s_emptyTable = reinterpret_cast<uint8_t*>(::wxl::offsets::Liquid::CAreaData::s_emptyTable);
            inline uint8_t* const Liquid_CAreaData_s_fullTable = reinterpret_cast<uint8_t*>(::wxl::offsets::Liquid::CAreaData::s_fullTable);
        }
    }

    // Liquid::CAreaData::GetFishableTable, Wow.exe 0x008A30B0 (thiscall).
    const uint8_t * __fastcall Liquid_CAreaData_GetFishableTable(Liquid::CAreaData* self, void* /* edx */, const SMLiquidChunkDesc * chunk)
    {
        if (!chunk->m_layerCount) {
            return stock::Liquid_CAreaData_s_emptyTable;
        }

        if (chunk->m_offsetAttributes) {
            return self->m_data + chunk->m_offsetAttributes;
        }

        return stock::Liquid_CAreaData_s_fullTable;
    }
}
