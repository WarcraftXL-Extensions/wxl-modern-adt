// SPDX-License-Identifier: GPL-3.0-or-later
// CDetailDoodadData::Load replaced whole: a ground effect doodad's M2 model created once, from the path the doodad's
// record leads to (bind::DetailModelPath: the client's folder, a newer table's whole name or a name by FileDataID), with
// bind::DetailModelLoaded as its loaded callback. Returns 1 when the doodad has a model, else 0 (a later call tries again).

#include "bind/DetailModels.hpp"
#include "bind/FileNames.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/World.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace stock
        {
            namespace off = ::wxl::offsets;
            // CM2Scene::CreateModel (thiscall on the scene): the model's path, its flags.
            inline const auto CreateModel =
                reinterpret_cast<CM2Model*(__fastcall*)(void*, void*, const char*, uint32_t)>(off::CM2Scene::CreateModel);
            // CM2Model::SetLoadedCallback (thiscall on the model): the callback, its data.
            inline const auto SetLoadedCallback =
                reinterpret_cast<void(__fastcall*)(CM2Model*, void*, void(__cdecl*)(void*, void*), void*)>(off::CM2Model::SetLoadedCallback);
            inline void* WorldScene() { return *reinterpret_cast<void* const*>(off::World::s_m2Scene); }
        }
    }

    // CDetailDoodadData::Load (thiscall: the doodad in ecx).
    int32_t __fastcall CDetailDoodadData_Load(CDetailDoodadData* self, void* /*edx*/)
    {
        if (self->m_model)
            return 1;
        char path[bind::kNameSize];
        bind::DetailModelPath(self->m_record->m_doodadpath, path);
        CM2Model* model = stock::CreateModel(stock::WorldScene(), nullptr, path, 0);
        self->m_model = model;
        if (!model)
            return 0;
        stock::SetLoadedCallback(model, nullptr, &bind::DetailModelLoaded, self);
        return 1;
    }
}
