// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CAreaData::HasData. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // Liquid::CAreaData::HasData, Wow.exe 0x008A3060 (thiscall).
    bool __fastcall Liquid_CAreaData_HasData(Liquid::CAreaData* self, void* /* edx */)
    {
        return self->m_data != nullptr;
    }
}
