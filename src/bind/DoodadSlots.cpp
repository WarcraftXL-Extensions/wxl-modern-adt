// SPDX-License-Identifier: GPL-3.0-or-later
// The 16 doodad slots of a ground effect cell: each write goes 13 slots on from the last (mod 16), the record's four
// doodads first as many times as their weights, then the doodads in turn for the slots left. Negative weights count as
// none; weights past 16 in all are scaled to 16 first, the units lost to rounding given to the largest remainders.

#include "bind/GroundEffects.hpp"

#include <cstdint>

namespace wxl_modern_adt::bind
{
    namespace
    {
        constexpr uint32_t kSlots = 16;
        constexpr uint32_t kStep = 13;

        /// Weights of at most 16 in all scaled to 16: each the whole part of 16 w / total, then one more unit at a
        /// time to the largest remainder (the first index on a tie), whose remainder then drops to 0.
        void ScaleToSlots(int64_t (&weights)[4], int64_t total)
        {
            int64_t remainders[4];
            int64_t given = 0;
            for (int i = 0; i < 4; ++i)
            {
                remainders[i] = kSlots * weights[i] % total;
                weights[i] = kSlots * weights[i] / total;
                given += weights[i];
            }
            for (; given < static_cast<int64_t>(kSlots); ++given)
            {
                int largest = 0;
                for (int i = 1; i < 4; ++i)
                    if (remainders[i] > remainders[largest])
                        largest = i;
                ++weights[largest];
                remainders[largest] = 0;
            }
        }
    }

    void FillDoodadSlots(const client::GroundEffectTextureRec* record, int32_t (&doodads)[16])
    {
        int64_t weights[4];
        int64_t total = 0;
        for (int i = 0; i < 4; ++i)
        {
            weights[i] = record->m_doodadWeight[i] < 0 ? 0 : record->m_doodadWeight[i];
            total += weights[i];
        }
        if (total > static_cast<int64_t>(kSlots))
        {
            ScaleToSlots(weights, total);
            total = kSlots;
        }

        uint32_t written = 0;
        const auto put = [&](int32_t id) {
            doodads[kStep * written % kSlots] = id;
            ++written;
        };
        for (int i = 0; i < 4; ++i)
            for (int64_t n = 0; n < weights[i]; ++n)
                put(record->m_doodadID[i]);
        for (uint32_t rank = static_cast<uint32_t>(total); rank < kSlots; ++rank)
            put(record->m_doodadID[rank % 4]);
    }
}
