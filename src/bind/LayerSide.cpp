// SPDX-License-Identifier: GPL-3.0-or-later
// A fixed open-addressing table of extra layers by render chunk, linear probes, backward-shift deletion.

#include "bind/LayerSide.hpp"

#include <atomic>

namespace wxl_modern_adt::bind
{
    namespace
    {
        // Several times the render chunks alive at once (a few thousand around the camera); slots go back as the
        // client frees render chunks, so the table never fills in a long session.
        constexpr size_t kSlots = 8192;
        ExtraLayers g_slots[kSlots];
        size_t g_used = 0;
        std::atomic<uint32_t> g_dropped{0};
        std::atomic<bool> g_reported{false};
        ReleaseHook g_release = nullptr;

        void Release(ExtraLayers& slot)
        {
            if (g_release && (slot.passTexture[0] || slot.passTexture[1]))
                g_release(slot);
        }

        size_t Home(const void* key) { return (reinterpret_cast<uintptr_t>(key) >> 4) * 0x9E3779B1u % kSlots; }
        size_t Next(size_t at) { return (at + 1) % kSlots; }

        ExtraLayers* Probe(const void* key, bool claim)
        {
            for (size_t i = 0, at = Home(key); i < kSlots; ++i, at = Next(at))
            {
                ExtraLayers& slot = g_slots[at];
                if (slot.renderChunk == key)
                    return &slot;
                if (!slot.renderChunk)
                {
                    if (!claim)
                        return nullptr;
                    ++g_used;
                    slot.renderChunk = key;
                    return &slot;
                }
            }
            return nullptr;
        }

        /// Empties slot `hole` and moves back the entries after it whose home lies before the hole, so every
        /// probe chain stays unbroken (no tombstones).
        void Erase(size_t hole)
        {
            Release(g_slots[hole]);
            for (size_t at = Next(hole); g_slots[at].renderChunk; at = Next(at))
            {
                const size_t home = Home(g_slots[at].renderChunk);
                const bool between = hole < at ? (hole < home && home <= at) : (hole < home || home <= at);
                if (between)
                    continue;
                g_slots[hole] = g_slots[at];
                hole = at;
            }
            g_slots[hole] = ExtraLayers{};
            --g_used;
        }
    }

    ExtraLayers* BeginExtraLayers(const void* renderChunk, const void* area)
    {
        ExtraLayers* side = Probe(renderChunk, true);
        if (!side)
        {
            g_dropped.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        Release(*side);
        side->area = area;
        side->count = 0;
        return side;
    }

    const ExtraLayers* FindExtraLayers(const void* renderChunk)
    {
        const ExtraLayers* side = Probe(renderChunk, false);
        return side && side->count ? side : nullptr;
    }

    void ReleaseRenderChunk(const void* renderChunk)
    {
        if (ExtraLayers* side = Probe(renderChunk, false))
            Erase(static_cast<size_t>(side - g_slots));
    }

    uint32_t ReleaseArea(const void* area)
    {
        uint32_t released = 0;
        for (size_t at = 0; at < kSlots;)
        {
            // An erase may move a later entry into this slot: look at it again.
            if (g_slots[at].renderChunk && g_slots[at].area == area)
                Erase(at), ++released;
            else
                ++at;
        }
        return released;
    }

    void ReleaseAll()
    {
        for (ExtraLayers& slot : g_slots)
            Release(slot), slot = ExtraLayers{};
        g_used = 0;
    }

    void SetReleaseHook(ReleaseHook hook) { g_release = hook; }

    ExtraLayers* FindSlot(const void* renderChunk) { return Probe(renderChunk, false); }

    size_t ExtraLayersInUse() { return g_used; }
    uint32_t ExtraLayersDropped() { return g_dropped.load(std::memory_order_relaxed); }
    bool FirstDrop() { return !g_reported.exchange(true); }
    void DropLayer() { g_dropped.fetch_add(1, std::memory_order_relaxed); }
}
