// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CInstanceVertexData::GetTexCoord. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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
            inline uint16_t* const Liquid_CAreaData_s_defaultTexCoord = reinterpret_cast<uint16_t*>(::wxl::offsets::Liquid::CAreaData::s_defaultTexCoord);
        }
    }

    // Liquid::CInstanceVertexData::GetTexCoord, Wow.exe 0x008A31B0 (thiscall).
    const uint16_t * __fastcall Liquid_CInstanceVertexData_GetTexCoord(Liquid::CInstanceVertexData* self, void* /* edx */, uint32_t index)
    {
        if (self->m_instance->m_vertexFormat == 1) {
            return reinterpret_cast<const uint16_t*>(self->m_data + self->m_instance->m_offsetVertexData + 4 * (index + self->m_vertexCount));
        }

        return stock::Liquid_CAreaData_s_defaultTexCoord;
    }
}
