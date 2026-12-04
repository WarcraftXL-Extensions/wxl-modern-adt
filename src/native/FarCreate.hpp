// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's doodads made when the client could draw them (setting FarCreate): the tile's far file read beside
// _obj0, each chunk's refs made at once or left waiting, and a pass each frame that makes them as they come in reach.

#pragma once

#include "bind/SplitArea.hpp"
#include "far/Defer.hpp"
#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::native
{
    struct FarConfig
    {
        bool create = false;       ///< FarCreate (with split tiles and their placements)
        float margin = 150.0f;     ///< FarCreateMargin
        uint32_t perFrame = 256;   ///< FarCreatePerFrame
        bool free = false;         ///< FarFree: made doodads freed again once far behind
        float freeAfter = 5.0f;    ///< FarFreeAfter (seconds)
        float freeMargin = 100.0f; ///< FarFreeMargin (yards past the reach)
    };
    inline FarConfig g_far;

    /// The area's _obj1 is in: its table made (doodad levels, chunk tops) and its buffer freed. Nothing without one.
    void TakeFarFile(client::CMapArea* area, bind::SplitArea& split);

    /// The area goes: its table and any of its chunks still listed.
    void ReleaseFarTable(bind::SplitArea& split);

    /// CreateRefs' doodad refs of one chunk: which wait and which are made now. Inactive (nothing waits, nothing
    /// changes) without FarCreate or a far table.
    class FarPlan
    {
    public:
        FarPlan(client::CMapChunk* chunk, client::CMapArea* area, const bind::SplitArea* split, const uint32_t* refs, uint32_t count);
        bool Waits(uint32_t position) const { return m_active && m_list.state[position] == distance::ChunkList::kWaiting; }
        /// A ref CreateRefs made (or left out: link null).
        void Made(uint32_t position, client::CMapBaseObjLink* link, client::CMapDoodadDef* def);
        /// The chunk listed when any ref waits.
        void Finish();

    private:
        bool m_active = false;
        distance::ChunkList m_list;
    };

    /// Once a frame (and in each pass of the loading screen), after the client's areas are updated: waiting refs
    /// made as they come in reach, the made ones' models checked.
    void FarPass();

    /// A chunk the client purges: its list forgotten.
    void FarChunkPurged(client::CMapChunk* chunk);

    /// The map ends: its tally in the log, every list and check forgotten.
    void FarMapEnd();

    /// The tally so far (the tests).
    const distance::Counters& FarCounters();

    /// The model key of a split tile's doodad ref (its FileDataID, else its name's hash).
    uint64_t FarModelKey(const client::CMapArea* area, uint32_t ref);
}
