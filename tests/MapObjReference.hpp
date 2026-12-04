// SPDX-License-Identifier: GPL-3.0-or-later
// The reference of a scaled placement: Wow.exe's own placement of the record, then Wow.exe's own C44Matrix::Scale and
// scaled AffineInverse on its matrix (as the client scales its doodads); the box and sphere left as Wow.exe made them.

#pragma once

#include "client/Types.hpp"

#include "wxl/offsets/C44Matrix.hpp"

namespace reference
{
    using namespace wxl_modern_adt::client;

    inline void ScalePlacement(CMapObjDef* def, float scale)
    {
        namespace off = wxl::offsets;
        if (scale == 0.0f || scale == 1.0f)
            return;
        reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(off::C44Matrix::Scale_4C1BF0)(&def->m_mat, nullptr, scale);
        C44Matrix inverse;
        reinterpret_cast<C44Matrix*(__fastcall*)(C44Matrix*, void*, C44Matrix*, float)>(off::C44Matrix::AffineInverse_4C30A0)(
            &def->m_mat, nullptr, &inverse, scale);
        def->m_invMat = inverse;
    }
}
