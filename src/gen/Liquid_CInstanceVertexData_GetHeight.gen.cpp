// SPDX-License-Identifier: GPL-3.0-or-later
// Liquid::CInstanceVertexData::GetHeight. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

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

    // Liquid::CInstanceVertexData::GetHeight, Wow.exe 0x008A3130 (thiscall).
    float __fastcall Liquid_CInstanceVertexData_GetHeight(Liquid::CInstanceVertexData* self, void* /* edx */, uint32_t index)
    {
        if (self->m_instance->m_vertexFormat > 1) {
            return 0.0f;
        }

        return reinterpret_cast<const float*>(self->m_data + self->m_instance->m_offsetVertexData)[index];
    }
}
