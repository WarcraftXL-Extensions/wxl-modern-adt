// SPDX-License-Identifier: GPL-3.0-or-later
// The placement makers' shared steps (native/MapObjDefs.hpp), as Wow.exe rounds them.

#include "client/Types.hpp"
#include "bind/MapObjScale.hpp"
#include "native/MapObjDefs.hpp"
#include "native/X87.hpp"

#include "wxl/offsets/C44Matrix.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            inline const auto C44Matrix_RotateAroundZ = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundZ);
            inline const auto C44Matrix_RotateAroundY = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundY);
            inline const auto C44Matrix_RotateAroundX = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::RotateAroundX);
            inline const auto C44Matrix_AffineInverse = reinterpret_cast<C44Matrix*(__fastcall*)(C44Matrix*, void*, C44Matrix*)>(::wxl::offsets::C44Matrix::AffineInverse);
            inline const auto C44Matrix_Scale = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(::wxl::offsets::C44Matrix::Scale_4C1BF0);
            inline const auto C44Matrix_AffineInverseScaled = reinterpret_cast<C44Matrix*(__fastcall*)(C44Matrix*, void*, C44Matrix*, float)>(::wxl::offsets::C44Matrix::AffineInverse_4C30A0);
        }
    }

    // C44Matrix::operator=, inlined in Wow.exe: a function of its own here.
    static C44Matrix & __cdecl C44Matrix_op_set(C44Matrix* self, const C44Matrix & m)
    {
        self->a0 = m.a0;
        self->a1 = m.a1;
        self->a2 = m.a2;
        self->a3 = m.a3;
        self->b0 = m.b0;
        self->b1 = m.b1;
        self->b2 = m.b2;
        self->b3 = m.b3;
        self->c0 = m.c0;
        self->c1 = m.c1;
        self->c2 = m.c2;
        self->c3 = m.c3;
        self->d0 = m.d0;
        self->d1 = m.d1;
        self->d2 = m.d2;
        self->d3 = m.d3;
        return *self;
    }

    void PlaceMapObjDef(CMapObjDef* mapObjDef, const C3Vector& rotation, uint32_t nameId, uint16_t doodadSet, uint16_t nameSet, float scale)
    {
        float rotX = rotation.z * 0.017453292f;
        float rotY = rotation.x * 0.017453292f;

        mapObjDef->m_flags = static_cast<MapObjFlag>(0);
        mapObjDef->m_nameId = nameId;
        mapObjDef->m_doodadSet = doodadSet;
        mapObjDef->m_nameSet = nameSet;
        mapObjDef->m_objectGuid = WOWGUID();
        mapObjDef->m_doodadSetOverrides[0] = 0;
        mapObjDef->m_doodadSetOverrides[1] = 0;
        mapObjDef->m_doodadSetOverrides[2] = 0;

        mapObjDef->m_mat.d3 = 1.0f;
        mapObjDef->m_mat.c2 = 1.0f;
        mapObjDef->m_mat.b1 = 1.0f;
        mapObjDef->m_mat.a0 = 1.0f;
        mapObjDef->m_mat.d2 = 0.0f;
        mapObjDef->m_mat.d1 = 0.0f;
        mapObjDef->m_mat.d0 = 0.0f;
        mapObjDef->m_mat.c3 = 0.0f;
        mapObjDef->m_mat.c1 = 0.0f;
        mapObjDef->m_mat.c0 = 0.0f;
        mapObjDef->m_mat.b3 = 0.0f;
        mapObjDef->m_mat.b2 = 0.0f;
        mapObjDef->m_mat.b0 = 0.0f;
        mapObjDef->m_mat.a3 = 0.0f;
        mapObjDef->m_mat.a2 = 0.0f;
        mapObjDef->m_mat.a1 = 0.0f;
        mapObjDef->m_mat.d0 = mapObjDef->m_position.x;
        mapObjDef->m_mat.d1 = mapObjDef->m_position.y;
        mapObjDef->m_mat.d2 = mapObjDef->m_position.z;
        // rotZ + pi with the product unrounded, as Wow.exe keeps it on the x87 (native/X87.hpp).
        stock::C44Matrix_RotateAroundZ(&(mapObjDef->m_mat), nullptr, static_cast<float>(static_cast<double>(0.017453292f) * rotation.y + 3.1415927f));
        stock::C44Matrix_RotateAroundY(&(mapObjDef->m_mat), nullptr, rotY);
        stock::C44Matrix_RotateAroundX(&(mapObjDef->m_mat), nullptr, rotX);

        if (scale != 0.0f && scale != 1.0f) {
            ScalePlacement(mapObjDef, scale);
            return;
        }

        C44Matrix_op_set(&(mapObjDef->m_invMat), [&] { C44Matrix wxl_r; stock::C44Matrix_AffineInverse((C44Matrix*)(&(mapObjDef->m_mat)), nullptr, &wxl_r); return wxl_r; }());
    }

    void ScalePlacement(CMapObjDef* mapObjDef, float scale)
    {
        if (scale == 0.0f || scale == 1.0f) {
            return;
        }

        stock::C44Matrix_Scale(&mapObjDef->m_mat, nullptr, scale);
        C44Matrix inverse;
        stock::C44Matrix_AffineInverseScaled(&mapObjDef->m_mat, nullptr, &inverse, scale);
        mapObjDef->m_invMat = inverse;
    }

    float PlacementScale(uint16_t flags, uint16_t scale)
    {
        return g_mapObjScale ? bind::FileMapObjScale(flags, scale) : 0.0f;
    }

    void SphereOfBox(CMapObjDef* mapObjDef)
    {
        mapObjDef->m_sphere.c.x = (mapObjDef->m_bbox.b.x + mapObjDef->m_bbox.t.x) * 0.5f;
        mapObjDef->m_sphere.c.y = (mapObjDef->m_bbox.t.y + mapObjDef->m_bbox.b.y) * 0.5f;
        mapObjDef->m_sphere.c.z = 0.5f * (mapObjDef->m_bbox.t.z + mapObjDef->m_bbox.b.z);
        mapObjDef->m_sphere.r = x87::CornerDistance(mapObjDef->m_bbox.t, mapObjDef->m_sphere.c);
    }
}
