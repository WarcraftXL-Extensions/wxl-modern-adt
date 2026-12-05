// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::LoadDetailDoodadModels replaced whole: asks for the models of the ground clutter that a chunk's layers name
// through their ground effect (GroundEffectTexture.dbc), and says whether they are all loaded. Every layer the chunk
// holds is read (bind::LayerCount: a split tile's _tex0); a doodad the client's doodad list does not hold is skipped.

#include "bind/ChunkLayers.hpp"
#include "bind/GroundEffects.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CDetailDoodad.hpp"
#include "wxl/offsets/free/G.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        // The client's model load of a doodad of its list (cdecl): starts the load when needed, non-zero once loaded.
        inline const auto LoadModel = reinterpret_cast<int32_t(__cdecl*)(uint32_t)>(off::CDetailDoodad::LoadModel);

        /// The ground effect record of an effect id, or null (0, outside the table's ids, or no record).
        const GroundEffectTextureRec* EffectRecord(const WowClientDB_GroundEffectTextureRec& table, int32_t id)
        {
            if (id == 0 || id < table.m_minID || id > table.m_maxID)
                return nullptr;
            // Unsigned: the distance from the lowest id cannot overflow.
            return table.m_recordsById[static_cast<uint32_t>(id) - static_cast<uint32_t>(table.m_minID)];
        }
    }

    int32_t __fastcall CMapChunk_LoadDetailDoodadModels(CMapChunk* self, void* /*edx*/)
    {
        const auto& table = *reinterpret_cast<const WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
        int32_t ready = 1;
        const uint32_t count = bind::LayerCount(self);
        for (uint32_t k = 0; k < count; ++k)
        {
            const GroundEffectTextureRec* record = EffectRecord(table, static_cast<int32_t>(self->m_layers[k].m_offectId));
            if (!record)
                continue;
            for (const int32_t doodad : record->m_doodadID)
            {
                const uint32_t id = static_cast<uint32_t>(doodad);
                if (id == 0 || !bind::HasDoodad(id))
                    continue;
                if (!LoadModel(id))
                    ready = 0;
            }
        }
        return ready;
    }
}
