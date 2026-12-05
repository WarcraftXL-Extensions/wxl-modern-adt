// SPDX-License-Identifier: GPL-3.0-or-later
// The pieces of a CMapObjDef placement shared by the map file's global object, the tiles' placements and the far ones:
// names and sets, the matrix from position and rotation (degrees) with its inverse, the optional scale, the bounding
// sphere of the box. The float steps are written in doubles with a float cast where a value is stored, so that they
// round as the x87 does at 53-bit precision (native/X87.hpp).

#include "native/MapObjDefs.hpp"

#include "bind/MapObjScale.hpp"
#include "native/X87.hpp"

#include "wxl/offsets/C44Matrix.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            // The client's C44Matrix methods, thiscall: the matrix in ecx (edx unused), the rest on the stack.
            inline const auto RotateAroundZ = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(off::C44Matrix::RotateAroundZ);
            inline const auto RotateAroundY = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(off::C44Matrix::RotateAroundY);
            inline const auto RotateAroundX = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(off::C44Matrix::RotateAroundX);
            inline const auto AffineInverse =
                reinterpret_cast<C44Matrix*(__fastcall*)(const C44Matrix*, void*, C44Matrix*)>(off::C44Matrix::AffineInverse);
            inline const auto Scale = reinterpret_cast<void(__fastcall*)(C44Matrix*, void*, float)>(off::C44Matrix::Scale_4C1BF0);
            inline const auto ScaledAffineInverse =
                reinterpret_cast<C44Matrix*(__fastcall*)(const C44Matrix*, void*, C44Matrix*, float)>(off::C44Matrix::AffineInverse_4C30A0);
        }

        /// Degrees to radians, as a float constant.
        constexpr float kDegreesToRadians = 0.017453292f;
        /// Half a turn added to the rotation about Z, as a float constant.
        constexpr float kHalfTurn = 3.1415927f;

        bool HasScale(float scale) { return scale != 0.0f && scale != 1.0f; }

        /// The identity with `position` as its translation row.
        C44Matrix Translation(const C3Vector& position)
        {
            C44Matrix m{};
            m.a0 = m.b1 = m.c2 = m.d3 = 1.0f;
            m.d0 = position.x;
            m.d1 = position.y;
            m.d2 = position.z;
            return m;
        }

        /// A half of the sum of two floats, kept in double until it is stored.
        float Middle(float low, float high) { return static_cast<float>((static_cast<double>(low) + high) * 0.5); }
    }

    void PlaceMapObjDef(CMapObjDef* def, const C3Vector& rotation, uint32_t nameId, uint16_t doodadSet, uint16_t nameSet, float scale)
    {
        def->m_flags = static_cast<MapObjFlag>(0);
        def->m_nameId = static_cast<int32_t>(nameId);
        def->m_doodadSet = doodadSet;
        def->m_nameSet = nameSet;
        def->m_objectGuid.m_guid = 0;
        for (uint16_t& set : def->m_doodadSetOverrides)
            set = 0;

        // Z: the exact product (a float times a float fits a double) plus half a turn, rounded once. Y and X: each
        // product rounded to float.
        const float aroundZ = static_cast<float>(static_cast<double>(rotation.y) * kDegreesToRadians + static_cast<double>(kHalfTurn));
        const float aroundY = static_cast<float>(static_cast<double>(rotation.x) * kDegreesToRadians);
        const float aroundX = static_cast<float>(static_cast<double>(rotation.z) * kDegreesToRadians);
        def->m_mat = Translation(def->m_position);
        stock::RotateAroundZ(&def->m_mat, nullptr, aroundZ);
        stock::RotateAroundY(&def->m_mat, nullptr, aroundY);
        stock::RotateAroundX(&def->m_mat, nullptr, aroundX);

        if (HasScale(scale))
        {
            ScalePlacement(def, scale);
            return;
        }
        C44Matrix inverse;
        stock::AffineInverse(&def->m_mat, nullptr, &inverse);
        def->m_invMat = inverse;
    }

    void ScalePlacement(CMapObjDef* def, float scale)
    {
        if (!HasScale(scale))
            return;
        stock::Scale(&def->m_mat, nullptr, scale);
        C44Matrix inverse;
        stock::ScaledAffineInverse(&def->m_mat, nullptr, &inverse, scale);
        def->m_invMat = inverse;
    }

    float PlacementScale(uint16_t flags, uint16_t scale)
    {
        return g_mapObjScale ? bind::FileMapObjScale(flags, scale) : 0.0f;
    }

    void SphereOfBox(CMapObjDef* def)
    {
        const CAaBox& box = def->m_bbox;
        CAaSphere& sphere = def->m_sphere;
        sphere.c.x = Middle(box.b.x, box.t.x);
        sphere.c.y = Middle(box.b.y, box.t.y);
        sphere.c.z = Middle(box.b.z, box.t.z);
        sphere.r = x87::CornerDistance(box.t, sphere.c);
    }
}
