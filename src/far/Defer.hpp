// SPDX-License-Identifier: GPL-3.0-or-later
// Doodads made when the client could draw them: each chunk's refs in file order, which are made and which wait, the
// pass that makes the waiting ones as they come within reach, and the guard for models the far bounds misjudge.

#pragma once

#include "far/Select.hpp"

#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace wxl_modern_adt::distance
{
    /// The tally of one map, for the log.
    struct Counters
    {
        uint64_t refs = 0;            ///< doodad refs of split tiles' chunks met
        uint64_t atOnce = 0;          ///< made when their chunk was made
        uint64_t deferred = 0;        ///< refs that waited
        uint64_t waiting = 0;         ///< waiting now
        uint64_t waitingPeak = 0;
        uint64_t promoted = 0;        ///< waiting refs made by the pass
        uint64_t promotedLoading = 0; ///< of them, during the loading screen
        uint64_t byGuard = 0;         ///< of them, made because their model's far bounds misjudge it
        uint64_t late = 0;            ///< made after waiting, then found drawn at a larger level than their far bounds said
        uint64_t guardModels = 0;
        uint64_t withoutFar = 0;      ///< refs made at once for want of a far record
        uint64_t problemTiles = 0;    ///< tiles whose far file had problems
        uint64_t tiles = 0;           ///< tiles with a far table
        uint64_t freed = 0;           ///< made doodads freed again once far behind (back to waiting)
    };

    /// One chunk's doodad refs (MDDF indices in MCRD order) and what became of each.
    struct ChunkList
    {
        enum State : uint8_t { kWaiting, kMade, kSkipped };

        void* chunk = nullptr;
        void* area = nullptr;
        std::vector<uint32_t> refs;
        std::vector<uint8_t> level;   ///< each ref's level (kUnknownLevel never waits)
        std::vector<uint8_t> state;
        std::vector<void*> links;     ///< the link made for a ref in this chunk, null otherwise
        uint32_t waiting = 0;
        /// The map sorts its doodad refs (MPHD 0x8): the client stops a chunk's walk at its first doodad too small for
        /// the chunk's level, so the waiting refs are a suffix of the list, made in order up to the first not due.
        bool ordered = false;
        /// Seconds the chunk has been past each level's free distance (FreePass).
        float farFor[5] = {};

        /// The link of the first ref made after `position` (a new link goes before it to keep file order), or null.
        void* NextLinkAfter(uint32_t position) const;
    };

    /// The chunks with refs waiting, by chunk.
    class Registry
    {
    public:
        ChunkList& Add(void* chunk, void* area);
        ChunkList* Find(void* chunk);
        /// Forgets a chunk (purged): its waiting refs are no longer counted as waiting.
        void Forget(void* chunk, Counters& counters);
        void Clear(Counters& counters);
        size_t Size() const { return m_lists.size(); }
        /// Keep lists with nothing waiting (their made doodads may be freed again later).
        bool keep = false;

        template <class F>
        void Each(F&& f)
        {
            for (auto& [chunk, list] : m_lists)
                f(list);
        }
        /// Drops the lists with nothing left waiting.
        void Prune();

    private:
        std::unordered_map<void*, ChunkList> m_lists;
    };

    /// Models whose loaded box passes their far box: their waiting refs are made at once, named once in the log.
    class Guard
    {
    public:
        /// A doodad was made: its model's level is checked once the client has prepared it (by uniqueId).
        void Made(uint64_t model, uint32_t uniqueId, uint8_t estimate, bool waited);
        bool Flagged(uint64_t model) const { return m_flagged.count(model) != 0; }
        bool AnyFlagged() const { return !m_flagged.empty(); }

        /// Checks up to `budget` made doodads. `level(uniqueId)` gives the client's level of a prepared doodad, -1 when
        /// it is not prepared yet (kept), -2 when it is gone (dropped). Calls `flag(model)` once for each model found
        /// drawn at a larger level than its far bounds said. Returns the checks done.
        template <class Level, class Flag>
        uint32_t Check(uint32_t budget, Level&& level, Flag&& flag, Counters& counters);

        size_t Pending() const { return m_pending.size(); }
        void Clear();

    private:
        struct Entry
        {
            uint64_t model;
            uint32_t uniqueId;
            uint8_t estimate;
            bool waited;
        };
        std::vector<Entry> m_pending;
        size_t m_cursor = 0;
        std::unordered_set<uint64_t> m_flagged;
    };

    /// What the pass asks of the client.
    struct PassHooks
    {
        /// The chunk's box as the client holds it (minimum x, y, z, then maximum).
        virtual void ChunkBox(const ChunkList& list, float (&box)[6]) = 0;
        /// The model of a waiting ref, for the guard.
        virtual uint64_t Model(const ChunkList& list, uint32_t position) = 0;
        /// Makes a waiting ref by the client's own steps, linked in file order; its link, or null when it cannot be
        /// made (then skipped for good).
        virtual void* Make(ChunkList& list, uint32_t position) = 0;
        /// Frees a made ref's link (and its doodad when nothing else links it) the client's own way; false when it
        /// cannot be freed now (then it stays made).
        virtual bool Free(ChunkList& list, uint32_t position) = 0;
    };

    /// Makes the waiting refs now within reach (Due), or of a flagged model, at most `budget` (0: no bound, the
    /// loading screen); in an ordered list, in order up to the first not due. Returns how many were made.
    uint32_t Pass(Registry& registry, const View& view, const Rules& rules, uint32_t budget, bool loading, const Guard& guard,
                  PassHooks& hooks, Counters& counters);

    /// Frees again the made refs whose chunk has been past their level's reach plus the free margin for the free
    /// time, never within the keep distance, never of a flagged model or of unknown level; in an ordered list, only
    /// from its end (the waiting ones stay a suffix). At most `budget` a call. Returns how many were freed.
    uint32_t FreePass(Registry& registry, const View& view, const Rules& rules, float seconds, uint32_t budget, const Guard& guard,
                      PassHooks& hooks, Counters& counters);
}

#include "far/Defer.inl"
