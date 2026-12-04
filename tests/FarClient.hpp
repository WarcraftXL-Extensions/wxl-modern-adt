// SPDX-License-Identifier: GPL-3.0-or-later
// The level Wow.exe gives a doodad placement once its model is loaded: the placement made as CMap::CreateDoodadDef
// makes it, its model's header bounds handed to Wow.exe's own CMapDoodadDef::UpdateBounds (a stock test's image).

#pragma once

#include "FarModels.hpp"
#include "far/Records.hpp"
#include "client/Types.hpp"

#include "wxl/offsets/C44Matrix.hpp"
#include "wxl/offsets/CM2Shared.hpp"
#include "wxl/offsets/CMapDoodadDef.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace test::farfiles
{
    namespace off = wxl::offsets;
    using wxl_modern_adt::distance::DoodadRecord;

    using RotateFn = void(__fastcall*)(wxl_modern_adt::client::C44Matrix*, void*, float);
    using UpdateBoundsFn = void(__cdecl*)(wxl_modern_adt::client::CMapDoodadDef*);

    /// A model as Wow.exe holds it once loaded: its shared part flagged loaded, pointing at the file's header.
    struct LoadedModel
    {
        std::array<uint8_t, kHeaderBytes> header{};
        alignas(16) uint8_t shared[off::CM2Shared::fields::kSize]{};
        alignas(16) wxl_modern_adt::client::CM2Model model{};

        void Bind()
        {
            uint32_t loaded = 1;
            std::memcpy(shared + off::CM2Shared::fields::m_flags, &loaded, 4);
            const uint8_t* data = header.data();
            std::memcpy(shared + off::CM2Shared::fields::m_data, &data, 4);
            model.m_shared = reinterpret_cast<wxl_modern_adt::client::CM2Shared*>(shared);
        }
    };

    /// The fade level Wow.exe gives the placement of a record once its model is loaded (into `into` when given: the
    /// placement Wow.exe made, its model the given one).
    inline int ClientLevel(const DoodadRecord& r, LoadedModel& m, float& clientSide, wxl_modern_adt::client::CMapDoodadDef* into = nullptr)
    {
        using namespace wxl_modern_adt::client;
        alignas(16) static CMapDoodadDef scratch;
        CMapDoodadDef& def = into ? *into : scratch;
        std::memset(&def, 0, sizeof def);
        // CMap::CreateDoodadDef's placement (center 17066.666, 17066.666, 0).
        def.m_position.x = -r.position[2] + 17066.666f;
        def.m_position.y = -r.position[0] + 17066.666f;
        def.m_position.z = r.position[1];
        def.m_scale = r.scale * 0.0009765625f;
        const float rotX = r.rotation[2] * 0.017453292f;
        const float rotY = r.rotation[0] * 0.017453292f;
        const float rotZ = static_cast<float>(static_cast<double>(0.017453292f) * r.rotation[1] + 3.1415927f);
        C44Matrix& mat = def.m_mat;
        std::memset(&mat, 0, sizeof mat);
        mat.a0 = mat.b1 = mat.c2 = mat.d3 = 1.0f;
        mat.d0 = def.m_position.x, mat.d1 = def.m_position.y, mat.d2 = def.m_position.z;
        reinterpret_cast<RotateFn>(off::C44Matrix::RotateAroundZ)(&mat, nullptr, rotZ);
        reinterpret_cast<RotateFn>(off::C44Matrix::RotateAroundY)(&mat, nullptr, rotY);
        reinterpret_cast<RotateFn>(off::C44Matrix::RotateAroundX)(&mat, nullptr, rotX);
        reinterpret_cast<RotateFn>(off::C44Matrix::Scale_4C1BF0)(&mat, nullptr, def.m_scale);
        m.model.m_fFlags = 0;
        def.m_model = &m.model;
        reinterpret_cast<UpdateBoundsFn>(off::CMapDoodadDef::UpdateBounds)(&def);
        const CAaBox& box = def.m_bbox;
        clientSide = std::max({box.t.x - box.b.x, box.t.y - box.b.y, box.t.z - box.b.z});
        return def.m_fadeLevel;
    }

}
