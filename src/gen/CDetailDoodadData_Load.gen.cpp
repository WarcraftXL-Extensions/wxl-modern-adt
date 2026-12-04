// SPDX-License-Identifier: GPL-3.0-or-later
// CDetailDoodadData::Load. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CDetailDoodadData.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#ifndef STORM_MAX_STR
#define STORM_MAX_STR 0x7FFFFFFF
#endif

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto SStrCopy = reinterpret_cast<size_t(__stdcall*)(char *, const char *, size_t)>(::wxl::offsets::SStrCopy);
            inline const auto CM2Scene_CreateModel = reinterpret_cast<CM2Model *(__fastcall*)(CM2Scene*, void*, const char *, uint32_t)>(::wxl::offsets::CM2Scene::CreateModel);
            inline const auto CM2Model_SetLoadedCallback = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, void*, void *)>(::wxl::offsets::CM2Model::SetLoadedCallback);
            inline const auto CDetailDoodadData_ModelLoadedCallback = reinterpret_cast<void*>(::wxl::offsets::CDetailDoodadData::ModelLoadedCallback);
            inline auto& World_s_m2Scene = *reinterpret_cast<CM2Scene **>(::wxl::offsets::World::s_m2Scene);
        }
    }

    // CDetailDoodadData::Load, Wow.exe 0x007B3050 (thiscall).
    int32_t __fastcall CDetailDoodadData_Load(CDetailDoodadData* self, void* /* edx */)
    {
        if (!self->m_model) {
            char path[260];
            size_t length = stock::SStrCopy(path, "World\\NoDXT\\Detail\\", STORM_MAX_STR);
            stock::SStrCopy(path + length, self->m_record->m_doodadpath, STORM_MAX_STR);

            self->m_model = stock::CM2Scene_CreateModel(stock::World_s_m2Scene, nullptr, path, 0);

            if (!self->m_model) {
                return 0;
            }

            stock::CM2Model_SetLoadedCallback(self->m_model, nullptr, stock::CDetailDoodadData_ModelLoadedCallback, self);
        }

        return 1;
    }
}
