// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::LoadDetailDoodadModels on the layers a chunk holds (a split tile's in its _tex0) and the doodads its table has.

// baseline: gen/CMapChunk_LoadDetailDoodadModels.gen.cpp 0xcc5dc9155d5d2442

#include "gen/Types.gen.hpp"
#include "bind/ChunkLayers.hpp"
#include "bind/GroundEffects.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CDetailDoodad.hpp"
#include "wxl/offsets/free/G.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto CDetailDoodad_LoadModel = reinterpret_cast<int32_t(__cdecl*)(uint32_t)>(::wxl::offsets::CDetailDoodad::LoadModel);
            inline auto& g_groundEffectTextureDB = *reinterpret_cast<WowClientDB_GroundEffectTextureRec*>(::wxl::offsets::g_groundEffectTextureDB);
        }
    }

    // WowClientDB<GroundEffectTextureRec>::GetRecord, inlined in Wow.exe: a function of its own here.
    static GroundEffectTextureRec * __cdecl WowClientDB_GroundEffectTextureRec_GetRecord(WowClientDB_GroundEffectTextureRec* self, int32_t id)
    {
        using T [[maybe_unused]] = GroundEffectTextureRec;
        if (id < self->m_minID || id > self->m_maxID) {
            return nullptr;
        }

        return self->m_recordsById[id - self->m_minID];
    }

    // CMapChunk::LoadDetailDoodadModels, Wow.exe 0x007D05F0 (thiscall).
    int32_t __fastcall CMapChunk_LoadDetailDoodadModels(CMapChunk* self, void* /* edx */)
    {
        int32_t loaded = 1;
        // The layers behind m_layers (a split tile's root header counts none).
        const uint32_t layerCount = bind::LayerCount(self);

        for (uint32_t i = 0; i < layerCount; i++) {
            int32_t effectId = self->m_layers[i].m_offectId;

            if (!effectId) {
                continue;
            }

            GroundEffectTextureRec* record = WowClientDB_GroundEffectTextureRec_GetRecord(&(stock::g_groundEffectTextureDB), effectId);

            if (!record) {
                continue;
            }

            for (uint32_t j = 0; j < 4; j++) {
                // A doodad the client's table lacks is none (the client reads past its list, or waits on it for ever).
                if (record->m_doodadID[j] && bind::HasDoodad(record->m_doodadID[j]) && !stock::CDetailDoodad_LoadModel(record->m_doodadID[j])) {
                    loaded = 0;
                }
            }
        }

        return loaded;
    }
}
