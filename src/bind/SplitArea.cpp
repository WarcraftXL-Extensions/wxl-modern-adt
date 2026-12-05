// SPDX-License-Identifier: GPL-3.0-or-later
// The split tiles' side table: the areas' states by area, each its own block in a chained table (no bound), counted.

#include "bind/SplitArea.hpp"

#include "wxl/mem/Accounts.hpp"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <new>

namespace wxl_modern_adt::bind
{
    namespace
    {
        // The chains' heads. The areas held at once are those of the map file's tiles in the client's reach: one a
        // tile, 196 at most by its reach at its longest view (14 x 14 tiles: its far clip's 1583 yards doubled,
        // World::PrepareAreaOfInterest 0x00780860), 4096 by its table. A chain is a state or two long even then.
        constexpr uint32_t kBuckets = 1024;
        SplitArea* g_buckets[kBuckets] = {};
        size_t g_used = 0, g_peak = 0;
        std::atomic<uint32_t> g_noState{0}, g_refused{0};
        uint32_t g_failStates = 0, g_failChunkBlocks = 0;

        wxl::mem::Account g_accounts[] = {wxl::mem::Account("adt.root"), wxl::mem::Account("adt.tex0"),
                                          wxl::mem::Account("adt.obj0"), wxl::mem::Account("adt.obj1")};
        wxl::mem::Account g_side("adt.side");

        /// An area's chain: its address past the alignment bits, spread (Knuth's multiplier), the top ten bits kept.
        SplitArea*& BucketOf(const void* area)
        {
            return g_buckets[static_cast<uint32_t>(reinterpret_cast<uintptr_t>(area) >> 3) * 2654435761u >> 22];
        }
    }

    SplitArea* BeginSplit(const void* area)
    {
        if (!area)
            return nullptr;
        if (SplitArea* known = FindSplit(area))
            return known;
        SplitArea* split = g_failStates ? (--g_failStates, nullptr) : new (std::nothrow) SplitArea{};
        if (!split)
        {
            g_noState.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        split->area = area;
        for (uint8_t part = 0; part < kTileParts; ++part)
            split->files[part].part = part, split->files[part].owner = split;
        SplitArea*& head = BucketOf(area);
        split->next = head;
        head = split;
        if (++g_used > g_peak)
            g_peak = g_used;
        g_side.Load(sizeof(SplitArea), sizeof(SplitArea));
        return split;
    }

    SplitArea* FindSplit(const void* area)
    {
        if (!g_used || !area)
            return nullptr;
        for (SplitArea* split = BucketOf(area); split; split = split->next)
            if (split->area == area)
                return split;
        return nullptr;
    }

    SplitArea* SplitOf(const SplitFile* file) { return file ? file->owner : nullptr; }

    SplitChunks* MakeChunks(SplitArea* split)
    {
        if (!split->chunks)
        {
            split->chunks = g_failChunkBlocks ? (--g_failChunkBlocks, nullptr) : static_cast<SplitChunks*>(std::malloc(sizeof(SplitChunks)));
            if (!split->chunks)
                return nullptr;
            g_side.Load(sizeof(SplitChunks), sizeof(SplitChunks));
        }
        std::memset(split->chunks->info, 0, sizeof split->chunks->info);
        std::memset(split->chunks->tex0, 0xFF, sizeof split->chunks->tex0);
        std::memset(split->chunks->obj0, 0xFF, sizeof split->chunks->obj0);
        std::memset(split->chunks->layers, 0, sizeof split->chunks->layers);
        std::memset(split->chunks->blendChunks, 0, sizeof split->chunks->blendChunks);
        return split->chunks;
    }

    char* MakeNames(SplitArea* split, uint32_t size)
    {
        if (split->names || !size)
            return split->names;
        split->names = static_cast<char*>(std::malloc(size));
        if (split->names)
        {
            split->namesSize = size;
            g_side.Load(size, size);
        }
        return split->names;
    }

    uint32_t* MakeTextureFlags(SplitArea* split, uint32_t count)
    {
        if (split->clientTextureFlags)
        {
            std::free(split->clientTextureFlags), g_side.Free(split->clientTextureFlagCount * 4);
            split->clientTextureFlags = nullptr, split->clientTextureFlagCount = 0;
        }
        if (!count)
            return nullptr;
        split->clientTextureFlags = static_cast<uint32_t*>(std::calloc(count, 4));
        if (split->clientTextureFlags)
        {
            split->clientTextureFlagCount = count;
            g_side.Load(count * 4, count * 4);
        }
        return split->clientTextureFlags;
    }

    void* MakeHeights(SplitArea* split, uint32_t count, uint32_t entryBytes)
    {
        if (split->heights || !count)
            return split->heights;
        split->heights = std::calloc(count, entryBytes);
        if (split->heights)
        {
            split->heightCount = count;
            g_side.Load(count * entryBytes, count * entryBytes);
        }
        return split->heights;
    }

    void EndSplit(SplitArea* split)
    {
        if (!split || !split->area)
            return;
        if (split->heights)
            std::free(split->heights), g_side.Free(split->heightCount * kHeightEntryBytes);
        if (split->chunks)
            std::free(split->chunks), g_side.Free(sizeof(SplitChunks));
        if (split->names)
            std::free(split->names), g_side.Free(split->namesSize);
        if (split->clientTextureFlags)
            std::free(split->clientTextureFlags), g_side.Free(split->clientTextureFlagCount * 4);
        // Out of its chain, its block freed.
        for (SplitArea** link = &BucketOf(split->area); *link; link = &(*link)->next)
        {
            if (*link != split)
                continue;
            *link = split->next;
            delete split;
            g_side.Free(sizeof(SplitArea));
            --g_used;
            return;
        }
        // Not a state of the table (never the case for BeginSplit's): its freed blocks forgotten.
        *split = SplitArea{};
    }

    bool AnySplit() { return g_used != 0; }
    size_t SplitAreasInUse() { return g_used; }

    SplitCounts SplitCountsNow()
    {
        return {static_cast<uint32_t>(g_used), static_cast<uint32_t>(g_peak), g_noState.load(std::memory_order_relaxed),
                g_refused.load(std::memory_order_relaxed)};
    }

    void ResetSplitPeak() { g_peak = 0; }
    uint32_t CountRefusedTile() { return g_refused.fetch_add(1, std::memory_order_relaxed) + 1; }
    void FailSplits(uint32_t states, uint32_t chunkBlocks) { g_failStates = states, g_failChunkBlocks = chunkBlocks; }

    void CountFile(TilePart part, uint32_t bytes) { g_accounts[part].Load(bytes, bytes); }
    void CountFileFreed(TilePart part, uint32_t bytes) { g_accounts[part].Free(bytes); }

    SplitMemory SplitMemoryNow()
    {
        const wxl::mem::Totals r = g_accounts[kRoot].Read(), t = g_accounts[kTex0].Read(), o = g_accounts[kObj0].Read(),
                               s = g_side.Read();
        return {r.liveBytes, t.liveBytes, o.liveBytes, s.liveBytes, r.peakBytes, t.peakBytes, o.peakBytes, s.peakBytes};
    }
}
