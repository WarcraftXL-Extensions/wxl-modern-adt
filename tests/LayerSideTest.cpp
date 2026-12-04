// SPDX-License-Identifier: GPL-3.0-or-later
// The extra layer table over a long session: render chunks made and freed far past its size, areas, maps.

#include "Check.hpp"
#include "bind/LayerSide.hpp"

#include <cstdint>
#include <deque>

namespace
{
    using namespace wxl_modern_adt::bind;
    using test::Check;

    const void* Key(uintptr_t i) { return reinterpret_cast<const void*>(0x10000000 + i * 0x150); }

    void LongSession()
    {
        constexpr uintptr_t kMade = 200000, kAlive = 3000;
        std::deque<uintptr_t> alive;
        size_t peak = 0;
        bool found = true;
        for (uintptr_t i = 0; i < kMade; ++i)
        {
            ExtraLayers* side = BeginExtraLayers(Key(i), nullptr);
            if (side)
                side->count = 1;
            alive.push_back(i);
            if (alive.size() > kAlive)
            {
                ReleaseRenderChunk(Key(alive.front()));
                alive.pop_front();
            }
            peak = ExtraLayersInUse() > peak ? ExtraLayersInUse() : peak;
            if (i % 997 == 0)
                for (uintptr_t k : alive)
                    found = found && FindExtraLayers(Key(k));
        }
        Check(ExtraLayersDropped() == 0, "200000 render chunks made and freed: none dropped");
        Check(peak == kAlive && ExtraLayersInUse() == kAlive, "occupancy bounded by the render chunks alive (3000)");
        Check(found, "every live render chunk still found after the deletions (probe chains intact)");
        for (uintptr_t k : alive)
            ReleaseRenderChunk(Key(k));
        Check(ExtraLayersInUse() == 0, "all released: the table empty");
    }

    void Areas()
    {
        int a = 0, b = 0;
        for (uintptr_t i = 0; i < 1000; ++i)
            BeginExtraLayers(Key(i), i % 2 ? &a : &b)->count = 1;
        Check(ReleaseArea(&a) == 500, "an area freed: its 500 slots released");
        bool kept = true;
        for (uintptr_t i = 0; i < 1000; i += 2)
            kept = kept && FindExtraLayers(Key(i));
        Check(kept && ExtraLayersInUse() == 500, "the other area's slots kept and found");
        ReleaseAll();
        Check(ExtraLayersInUse() == 0 && !FindExtraLayers(Key(0)), "a map unloaded: every slot released");
    }

    void Full()
    {
        for (uintptr_t i = 0; i < 8192; ++i)
            BeginExtraLayers(Key(i), nullptr);
        Check(!BeginExtraLayers(Key(9000), nullptr) && ExtraLayersDropped() == 1 && FirstDrop() && !FirstDrop(),
              "a full table refuses, counts the drop, and reports it once");
        ReleaseAll();
    }
}

int main()
{
    LongSession();
    Areas();
    Full();
    return test::Result();
}
