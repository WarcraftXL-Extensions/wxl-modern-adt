// SPDX-License-Identifier: GPL-3.0-or-later
// CDetailDoodadData::Load with the model named where the table's path finds it (the client's folder, a whole name, by FileDataID).

// baseline: gen/CDetailDoodadData_Load.gen.cpp 0x7c85331f10f7a21e

#include "gen/Types.gen.hpp"
#include "bind/DetailModels.hpp"
#include "native/Natives.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#ifndef STORM_MAX_STR
#define STORM_MAX_STR 0x7FFFFFFF
#endif

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CM2Scene_CreateModel = reinterpret_cast<CM2Model *(__fastcall*)(CM2Scene*, void*, const char *, uint32_t)>(::wxl::offsets::CM2Scene::CreateModel);
            inline const auto CM2Model_SetLoadedCallback = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, void*, void *)>(::wxl::offsets::CM2Model::SetLoadedCallback);
            inline auto& World_s_m2Scene = *reinterpret_cast<CM2Scene **>(::wxl::offsets::World::s_m2Scene);
        }
    }

    // CDetailDoodadData::Load, Wow.exe 0x007B3050 (thiscall).
    int32_t __fastcall CDetailDoodadData_Load(CDetailDoodadData* self, void* /* edx */)
    {
        if (!self->m_model) {
            // The client's folder and name when its model is there, a newer table's whole or by-id name else.
            char path[bind::kNameSize];
            bind::DetailModelPath(self->m_record->m_doodadpath, path);

            self->m_model = stock::CM2Scene_CreateModel(stock::World_s_m2Scene, nullptr, path, 0);

            if (!self->m_model) {
                return 0;
            }

            stock::CM2Model_SetLoadedCallback(self->m_model, nullptr, reinterpret_cast<void*>(&bind::DetailModelLoaded), self);
        }

        return 1;
    }
}
