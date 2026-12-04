// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CInstanceVertexData::GetDepth. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // Liquid::CInstanceVertexData::GetDepth, Wow.exe 0x008A3160 (thiscall).
    uint8_t __fastcall Liquid_CInstanceVertexData_GetDepth(Liquid::CInstanceVertexData* self, void* /* edx */, uint32_t index)
    {
        const SMLiquidInstance* instance = self->m_instance;

        if (instance->m_vertexFormat == 0) {
            return (self->m_data + instance->m_offsetVertexData + 4 * self->m_vertexCount)[index];
        }

        if (instance->m_vertexFormat != 2) {
            return 0;
        }

        if (instance->m_offsetVertexData) {
            return (self->m_data + instance->m_offsetVertexData)[index];
        }

        return 0xFF;
    }
}
