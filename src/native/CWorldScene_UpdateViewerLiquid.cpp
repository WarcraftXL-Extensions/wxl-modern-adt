// SPDX-License-Identifier: GPL-3.0-or-later
// CWorldScene::UpdateViewerLiquid wrapped: particles only for types the client's particulate can place (bind/LiquidMaterials).

#include "native/Natives.hpp"
#include "native/Originals.hpp"
#include "bind/LiquidMaterials.hpp"
#include "bind/Liquids.hpp"

#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

#include <vector>

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        /// A liquid type row's flag that turns the viewer's particles on.
        constexpr int32_t kParticles = 0x8;

        /// The rows whose flag is cleared for one call (kept between calls for their capacity).
        std::vector<LiquidTypeRec*> g_cleared;

        WowClientDB_LiquidTypeRec& TypeTable() { return *reinterpret_cast<WowClientDB_LiquidTypeRec*>(::wxl::offsets::g_liquidTypeDB); }

        LiquidTypeRec* TypeRow(int32_t id)
        {
            WowClientDB_LiquidTypeRec& table = TypeTable();
            if (!table.m_recordsById || id < table.m_minID || id > table.m_maxID)
                return nullptr;
            return table.m_recordsById[id - table.m_minID];
        }
    }

    // CWorldScene::UpdateViewerLiquid, Wow.exe 0x00790920 (cdecl).
    void __cdecl CWorldScene_UpdateViewerLiquid(void)
    {
        namespace off = ::wxl::offsets;
        bind::Tick();
        // The client turns the particles on for a new type whose row has the flag, and places them in the row's slots:
        // the rows whose slots lie past its table lose the flag for the call, so their particles stay off.
        WowClientDB_LiquidTypeRec& table = TypeTable();
        g_cleared.clear();
        if (table.m_recordsById)
            for (int32_t id = table.m_minID; id <= table.m_maxID; ++id)
                if (LiquidTypeRec* row = table.m_recordsById[id - table.m_minID];
                    row && (row->m_flags & kParticles) && !bind::ParticleSlotsFit(row))
                {
                    row->m_flags &= ~kParticles;
                    g_cleared.push_back(row);
                }
        const uint32_t before = *reinterpret_cast<const uint32_t*>(off::s_liquidTypeId);
        g_original.updateViewerLiquid();
        for (LiquidTypeRec* row : g_cleared)
            row->m_flags |= kParticles;
        // The type entered with its particles left off: told and counted once a type.
        const uint32_t type = *reinterpret_cast<const uint32_t*>(off::s_liquidTypeId);
        if (type && type != before && (*reinterpret_cast<const uint32_t*>(off::CWorld::enables) & Enable_Particulates))
            if (const LiquidTypeRec* row = TypeRow(static_cast<int32_t>(type)); row && (row->m_flags & kParticles))
                bind::ParticlesDrawable(type, row);
    }
}
