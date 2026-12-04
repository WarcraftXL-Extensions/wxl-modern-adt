// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CAreaData::GetExistsTable. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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
            inline uint8_t* const Liquid_CAreaData_s_fullTable = reinterpret_cast<uint8_t*>(::wxl::offsets::Liquid::CAreaData::s_fullTable);
        }
    }

    // Liquid::CAreaData::GetExistsTable, Wow.exe 0x008A3110 (thiscall).
    const uint8_t * __fastcall Liquid_CAreaData_GetExistsTable(Liquid::CAreaData* self, void* /* edx */, const SMLiquidInstance * instance)
    {
        if (instance->m_offsetExistsBitmap) {
            return self->m_data + instance->m_offsetExistsBitmap;
        }

        return stock::Liquid_CAreaData_s_fullTable;
    }
}
