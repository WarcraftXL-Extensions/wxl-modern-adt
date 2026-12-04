// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CInstanceVertexData::CInstanceVertexData. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // Liquid::CInstanceVertexData::CInstanceVertexData, Wow.exe 0x008A3280 (thiscall).
    void __fastcall Liquid_CInstanceVertexData_ctor(Liquid::CInstanceVertexData* self, void* /* edx */, const Liquid::CAreaData * areaData, const SMLiquidInstance * instance)
    {
        self->m_data = areaData->m_data;
        self->m_instance = instance;
        self->m_vertexCount = (instance->m_width + 1) * (instance->m_height + 1);
    }
}
