// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's far records paired with its near ones by uniqueId.

#include "far/Match.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace wxl_modern_adt::distance
{
    namespace
    {
        using Key = std::pair<uint32_t, uint32_t>; ///< uniqueId, far index

        /// The far list's uniqueIds sorted, the first of each kept; repeats counted.
        std::vector<Key> Index(std::span<const uint32_t> ids, uint32_t& duplicates)
        {
            std::vector<Key> keys;
            keys.reserve(ids.size());
            for (uint32_t i = 0; i < ids.size(); ++i)
                keys.emplace_back(ids[i], i);
            std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.first < b.first; });
            const auto last = std::unique(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.first == b.first; });
            duplicates = static_cast<uint32_t>(keys.end() - last);
            keys.erase(last, keys.end());
            return keys;
        }

        uint32_t Find(const std::vector<Key>& keys, uint32_t uniqueId)
        {
            const auto at = std::lower_bound(keys.begin(), keys.end(), Key{uniqueId, 0},
                                             [](const Key& a, const Key& b) { return a.first < b.first; });
            return at != keys.end() && at->first == uniqueId ? at->second : kNone;
        }

        /// MODF's box in the client's world axes, as CMap::CreateMapObjDef turns it (center 17066.666, 17066.666, 0).
        void WorldBox(const float (&extents)[6], float (&out)[6])
        {
            constexpr float kCenter = 17066.666f;
            out[0] = -extents[5] + kCenter, out[1] = -extents[3] + kCenter, out[2] = extents[1];
            out[3] = -extents[2] + kCenter, out[4] = -extents[0] + kCenter, out[5] = extents[4];
        }

        bool SameFloats(const float* a, const float* b, size_t count)
        {
            return std::memcmp(a, b, count * sizeof(float)) == 0;
        }

        /// Flags equal once the far file's own bits are set aside.
        bool SameFlags(uint16_t nearList, uint16_t farList, uint16_t farOwn)
        {
            return static_cast<uint16_t>(nearList & ~farOwn) == static_cast<uint16_t>(farList & ~farOwn);
        }

        template <class Far>
        std::vector<uint32_t> Ids(std::span<const Far> farList)
        {
            std::vector<uint32_t> ids(farList.size());
            for (size_t i = 0; i < farList.size(); ++i)
                ids[i] = farList[i].uniqueId;
            return ids;
        }

        void CountFarAlone(Match& match, size_t farCount)
        {
            std::vector<bool> used(farCount, false);
            for (uint32_t at : match.farOf)
                if (at != kNone)
                    used[at] = true;
            const uint32_t distinctFar = match.counts.farCount - match.counts.duplicateFar;
            uint32_t usedCount = 0;
            for (bool u : used)
                usedCount += u ? 1 : 0;
            match.counts.farAlone = distinctFar - usedCount;
        }
    }

    MatchCounts& MatchCounts::operator+=(const MatchCounts& other)
    {
        nearCount += other.nearCount, farCount += other.farCount, matched += other.matched, sameRecord += other.sameRecord;
        otherFlags += other.otherFlags, otherFields += other.otherFields, sameBox += other.sameBox;
        nearAlone += other.nearAlone, destructibles += other.destructibles, farAlone += other.farAlone;
        duplicateFar += other.duplicateFar, setRanges += other.setRanges, otherSetIndex += other.otherSetIndex;
        return *this;
    }

    Match MatchDoodads(std::span<const DoodadRecord> nearList, std::span<const DoodadRecord> farList)
    {
        Match match;
        match.counts.nearCount = static_cast<uint32_t>(nearList.size());
        match.counts.farCount = static_cast<uint32_t>(farList.size());
        const std::vector<uint32_t> ids = Ids(farList);
        const std::vector<Key> keys = Index(ids, match.counts.duplicateFar);
        match.farOf.assign(nearList.size(), kNone);

        for (size_t i = 0; i < nearList.size(); ++i)
        {
            const uint32_t at = Find(keys, nearList[i].uniqueId);
            if (at == kNone)
            {
                ++match.counts.nearAlone;
                continue;
            }
            match.farOf[i] = at;
            ++match.counts.matched;
            const DoodadRecord& a = nearList[i];
            const DoodadRecord& b = farList[at];
            const bool fields = a.nameId == b.nameId && a.scale == b.scale && SameFloats(a.position, b.position, 3) &&
                                SameFloats(a.rotation, b.rotation, 3);
            const bool flags = SameFlags(a.flags, b.flags, kFarDoodadFlags);
            match.counts.sameRecord += fields && flags ? 1 : 0;
            match.counts.otherFields += fields ? 0 : 1;
            match.counts.otherFlags += flags ? 0 : 1;
        }
        CountFarAlone(match, farList.size());
        return match;
    }

    std::span<const uint16_t> SetTables::Ids(uint32_t index) const
    {
        if (index >= ranges.size())
            return {};
        const DoodadSetRange& range = ranges[index];
        if (range.begin > range.end || range.end >= ids.size())
            return {};
        return ids.subspan(range.begin, range.end - range.begin + 1);
    }

    Match MatchMapObjs(std::span<const MapObjRecord> nearList, std::span<const FarMapObjRecord> farList,
                       std::span<const FarBounds> farBounds, const SetTables& nearSets, const SetTables& farSets)
    {
        Match match;
        match.counts.nearCount = static_cast<uint32_t>(nearList.size());
        match.counts.farCount = static_cast<uint32_t>(farList.size());
        const std::vector<uint32_t> ids = Ids(farList);
        const std::vector<Key> keys = Index(ids, match.counts.duplicateFar);
        match.farOf.assign(nearList.size(), kNone);
        const bool boxes = farBounds.size() == farList.size();

        for (size_t i = 0; i < nearList.size(); ++i)
        {
            const uint32_t at = Find(keys, nearList[i].uniqueId);
            if (at == kNone)
            {
                ++(nearList[i].flags & kMapObjDestructible ? match.counts.destructibles : match.counts.nearAlone);
                continue;
            }
            match.farOf[i] = at;
            ++match.counts.matched;
            const MapObjRecord& a = nearList[i];
            const FarMapObjRecord& b = farList[at];
            bool sets = a.doodadSet == b.doodadSet;
            if (a.flags & b.flags & kMapObjSetRanges)
            {
                ++match.counts.setRanges;
                const auto nearIds = nearSets.Ids(a.doodadSet);
                const auto farIds = farSets.Ids(b.doodadSet);
                sets = !nearIds.empty() && nearIds.size() == farIds.size() &&
                       std::equal(nearIds.begin(), nearIds.end(), farIds.begin());
                match.counts.otherSetIndex += sets && a.doodadSet != b.doodadSet ? 1 : 0;
            }
            const bool fields = a.nameId == b.nameId && sets && a.nameSet == b.nameSet &&
                                a.scale == b.scale && SameFloats(a.position, b.position, 3) &&
                                SameFloats(a.rotation, b.rotation, 3);
            const bool flags = a.flags == b.flags;
            match.counts.sameRecord += fields && flags ? 1 : 0;
            match.counts.otherFields += fields ? 0 : 1;
            match.counts.otherFlags += flags ? 0 : 1;
            float world[6];
            WorldBox(a.extents, world);
            match.counts.sameBox += boxes && SameFloats(world, farBounds[at].box, 6) ? 1 : 0;
        }
        CountFarAlone(match, farList.size());
        return match;
    }
}
