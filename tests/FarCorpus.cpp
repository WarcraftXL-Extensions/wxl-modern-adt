// SPDX-License-Identifier: GPL-3.0-or-later
// Every tile's far object file over corpora of maps: read by tag, paired with its _obj0 by uniqueId, its levels'
// shapes, its liquid heights against the root's liquids, its lod bytes counted (argument: map folders, ';' between).

#include "Check.hpp"
#include "FarCorpusFiles.hpp"
#include "far/Match.hpp"
#include "far/Obj1.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::distance;
    using test::Check;
    using test::farfiles::Tile;

    constexpr float kChunkSize = 533.33333f / 16.0f;
    constexpr float kHeightSlack = 0.01f;

    /// A root's liquid instances: each chunk's [minimum, maximum] surface heights (MH2O instances).
    struct Liquids
    {
        std::vector<std::pair<float, float>> chunk[256];

        bool Any(int index) const { return index >= 0 && index < 256 && !chunk[index].empty(); }
        bool Holds(int index, float height) const
        {
            if (!Any(index))
                return false;
            for (const auto& [low, high] : chunk[index])
                if (height >= low - kHeightSlack && height <= high + kHeightSlack)
                    return true;
            return false;
        }
    };

    Liquids ReadLiquids(std::span<const uint8_t> root)
    {
        Liquids out;
        wxl::formats::Chunk mh2o;
        if (!wxl::formats::Chunks(root).Find(wxl::formats::Tag("MH2O"), mh2o) || mh2o.Size() < 256 * 12)
            return out;
        const uint8_t* base = mh2o.data.data();
        for (int i = 0; i < 256; ++i)
        {
            uint32_t head[3];
            std::memcpy(head, base + i * 12, sizeof head);
            for (uint32_t layer = 0; layer < head[1]; ++layer)
            {
                const uint64_t at = static_cast<uint64_t>(head[0]) + layer * 24ull;
                if (!head[0] || at + 24 > mh2o.Size())
                    break;
                float range[2];
                std::memcpy(range, base + at + 4, sizeof range);
                out.chunk[i].emplace_back(std::min(range[0], range[1]), std::max(range[0], range[1]));
            }
        }
        return out;
    }

    struct LiquidCounts
    {
        uint64_t values = 0, inChunk = 0, inNeighbour = 0, noLiquidNearby = 0, outsideRanges = 0, outsideTile = 0;
        uint64_t swappedInChunk = 0, setWithoutFlag = 0, noRoot = 0;
    };

    /// A liquid height against the root's liquids: the doodad's own chunk, then the 3x3 around it in the tile.
    void CheckLiquid(const Tile& tile, const Liquids& liquids, const DoodadRecord& doodad, float height, LiquidCounts& c)
    {
        ++c.values;
        const int lx = static_cast<int>(std::floor(doodad.position[0] / kChunkSize)) - tile.x * 16;
        const int ly = static_cast<int>(std::floor(doodad.position[2] / kChunkSize)) - tile.y * 16;
        if (lx < 0 || lx > 15 || ly < 0 || ly > 15)
        {
            ++c.outsideTile;
            return;
        }
        c.swappedInChunk += liquids.Holds(lx * 16 + ly, height) ? 1 : 0;
        if (liquids.Holds(ly * 16 + lx, height))
        {
            ++c.inChunk;
            return;
        }
        bool nearby = false, held = false;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int nx = lx + dx, ny = ly + dy;
                if (nx < 0 || nx > 15 || ny < 0 || ny > 15)
                    continue;
                nearby = nearby || liquids.Any(ny * 16 + nx);
                held = held || liquids.Holds(ny * 16 + nx, height);
            }
        ++(held ? c.inNeighbour : nearby ? c.outsideRanges : c.noLiquidNearby);
    }

    struct Totals
    {
        uint64_t files = 0, empty = 0, problemFiles = 0, noObj0 = 0, noRoot = 0, bytes = 0, mapObjPartBytes = 0;
        uint64_t withLevels = 0, withLiquid = 0, withDoodadBits = 0, withMapObjBits = 0, withSets = 0, withDestructibles = 0;
        uint64_t doodadLevelRecords[3] = {}, mapObjLevelRecords[3] = {}, doodadsWithoutLevel = 0, mapObjsWithoutLevel = 0;
        uint64_t levelsCoverDoodads = 0, levelsCoverMapObjs = 0;
        std::map<uint32_t, uint64_t> problems;
        std::map<uint8_t, uint64_t> doodadBits, mapObjBits;
        MatchCounts doodads, mapObjs;
        LiquidCounts liquid;
        std::vector<std::string> examples;
    };

    /// Whether a list's three level ranges follow one another from 0 and cover it.
    bool Covers(const uint32_t (&start)[3], const uint32_t (&count)[3], size_t size)
    {
        uint64_t at = 0;
        for (int level = 0; level < 3; ++level)
        {
            if (count[level] && start[level] != at)
                return false;
            at += count[level];
        }
        return at == size;
    }

    void OneTile(Tile& tile, Totals& t)
    {
        ++t.files;
        t.bytes += tile.obj1.size();
        const FarSet set = ReadFarSet(tile.obj1);
        if (set.problems)
        {
            ++t.problemFiles;
            for (uint32_t bit = 1; bit; bit <<= 1)
                t.problems[bit] += set.problems & bit ? 1 : 0;
            if (t.examples.size() < 8)
            {
                char text[160];
                t.examples.push_back(tile.folder + "/" + tile.obj1Path + ": " + ProblemText(set.problems, text, sizeof text));
            }
        }
        if (set.doodads.empty() && set.mapObjs.empty())
            ++t.empty;
        t.mapObjPartBytes += set.mapObjs.size_bytes() + set.mapObjBounds.size_bytes() + set.mapObjLodBits.size() +
                             (set.levels ? sizeof(FarLevels) : 0);
        t.withLevels += set.levels ? 1 : 0;
        t.withLiquid += set.liquidHeights.empty() ? 0 : 1;
        t.withDoodadBits += set.doodadLodBits.empty() ? 0 : 1;
        t.withMapObjBits += set.mapObjLodBits.empty() ? 0 : 1;
        t.withSets += set.setRanges.empty() ? 0 : 1;
        t.withDestructibles += set.destructibles.empty() ? 0 : 1;
        for (uint8_t b : set.doodadLodBits)
            ++t.doodadBits[b];
        for (uint8_t b : set.mapObjLodBits)
            ++t.mapObjBits[b];

        for (uint32_t i = 0; i < set.doodads.size(); ++i)
        {
            const int level = set.DoodadLevel(i);
            ++(level < 0 ? t.doodadsWithoutLevel : t.doodadLevelRecords[level]);
        }
        for (uint32_t i = 0; i < set.mapObjs.size(); ++i)
        {
            const int level = set.MapObjLevel(i);
            ++(level < 0 ? t.mapObjsWithoutLevel : t.mapObjLevelRecords[level]);
        }
        if (set.levels)
        {
            t.levelsCoverDoodads += Covers(set.levels->doodadStart, set.levels->doodadCount, set.doodads.size()) ? 1 : 0;
            t.levelsCoverMapObjs += Covers(set.levels->mapObjStart, set.levels->mapObjCount, set.mapObjs.size()) ? 1 : 0;
        }

        if (!tile.haveObj0)
            ++t.noObj0;
        const auto nearDoodads = test::farfiles::Records<DoodadRecord>(tile.obj0, "MDDF");
        const auto nearMapObjs = test::farfiles::Records<MapObjRecord>(tile.obj0, "MODF");
        t.doodads += MatchDoodads(nearDoodads, set.doodads).counts;
        const SetTables nearSets{test::farfiles::Records<DoodadSetRange>(tile.obj0, "MWDR"), test::farfiles::Records<uint16_t>(tile.obj0, "MWDS")};
        t.mapObjs += MatchMapObjs(nearMapObjs, set.mapObjs, set.mapObjBounds, nearSets, {set.setRanges, set.setIds}).counts;

        if (set.liquidHeights.empty())
            return;
        if (!tile.haveRoot)
        {
            ++t.noRoot;
            t.liquid.noRoot += set.liquidHeights.size();
            return;
        }
        const Liquids liquids = ReadLiquids(tile.root);
        for (uint32_t i = 0; i < set.doodads.size(); ++i)
        {
            float height;
            if (set.LiquidHeight(i, height))
                CheckLiquid(tile, liquids, set.doodads[i], height, t.liquid);
            else if (set.liquidHeights[i] != 0.0f)
                ++t.liquid.setWithoutFlag;
        }
    }

    void PrintMatch(const char* what, const MatchCounts& m)
    {
        std::printf("  %s: near %u, far %u, matched %u (same record %u, other flags %u, other fields %u, same box %u), "
                    "near alone %u, destructible %u, far alone %u, repeated far %u; sets by range %u (%u by another index)\n",
                    what, m.nearCount, m.farCount, m.matched, m.sameRecord, m.otherFlags, m.otherFields, m.sameBox, m.nearAlone,
                    m.destructibles, m.farAlone, m.duplicateFar, m.setRanges, m.otherSetIndex);
    }

    void PrintBits(const char* what, const std::map<uint8_t, uint64_t>& bits)
    {
        std::vector<std::pair<uint64_t, uint8_t>> sorted;
        for (const auto& [value, count] : bits)
            sorted.emplace_back(count, value);
        std::sort(sorted.rbegin(), sorted.rend());
        std::printf("  %s (read, not applied):", what);
        for (size_t i = 0; i < sorted.size() && i < 10; ++i)
            std::printf(" %u x%llu", sorted[i].second, static_cast<unsigned long long>(sorted[i].first));
        std::printf(" (%zu distinct)\n", sorted.size());
    }

    void Print(const char* name, const Totals& t)
    {
        auto u = [](uint64_t v) { return static_cast<unsigned long long>(v); };
        std::printf("%s: %llu far files (%llu empty), %.1f MB, map object part %.2f MB, %llu with problems, "
                    "%llu without _obj0, %llu with liquid heights but no root\n",
                    name, u(t.files), u(t.empty), t.bytes / 1e6, t.mapObjPartBytes / 1e6, u(t.problemFiles), u(t.noObj0), u(t.noRoot));
        PrintMatch("doodads", t.doodads);
        PrintMatch("map objects", t.mapObjs);
        std::printf("  levels (MLFD) in %llu files: doodads %llu / %llu / %llu, none %llu, ranges covering the list in %llu; "
                    "map objects %llu / %llu / %llu, none %llu, covering in %llu\n",
                    u(t.withLevels), u(t.doodadLevelRecords[0]), u(t.doodadLevelRecords[1]), u(t.doodadLevelRecords[2]),
                    u(t.doodadsWithoutLevel), u(t.levelsCoverDoodads), u(t.mapObjLevelRecords[0]), u(t.mapObjLevelRecords[1]),
                    u(t.mapObjLevelRecords[2]), u(t.mapObjsWithoutLevel), u(t.levelsCoverMapObjs));
        const LiquidCounts& l = t.liquid;
        std::printf("  liquid heights (MLDL) in %llu files: %llu for doodads in liquid; within a liquid of their chunk %llu, "
                    "of a chunk beside %llu, liquids near but none at that height %llu, no liquid near %llu, doodad off its "
                    "tile %llu; chunk index swapped %llu; set without the flag %llu\n",
                    u(t.withLiquid), u(l.values), u(l.inChunk), u(l.inNeighbour), u(l.outsideRanges), u(l.noLiquidNearby),
                    u(l.outsideTile), u(l.swappedInChunk), u(l.setWithoutFlag));
        std::printf("  doodad sets (MWDR) in %llu files, destructibles (MDLD) in %llu files\n", u(t.withSets), u(t.withDestructibles));
        PrintBits("doodad lod bytes (MLDB)", t.doodadBits);
        PrintBits("map object lod bytes (MLMB)", t.mapObjBits);
        for (const std::string& line : t.examples)
            std::printf("  problem: %s\n", line.c_str());
    }
}

int main(int argc, char** argv)
{
    const std::vector<std::string> folders = test::farfiles::Folders(argc > 1 ? argv[1] : std::getenv("WXL_CORPUS_DIR"));
    if (folders.empty())
    {
        std::printf("no corpus (argument or WXL_CORPUS_DIR): skipped\n");
        return 77;
    }
    Totals all;
    bool read = true;
    for (const std::string& folder : folders)
    {
        Totals t;
        read = test::farfiles::EachTile({folder}, [&](Tile& tile) { OneTile(tile, t); }) && read;
        Print(folder.c_str(), t);
        all.files += t.files, all.problemFiles += t.problemFiles;
        all.doodads += t.doodads, all.mapObjs += t.mapObjs;
        all.liquid.values += t.liquid.values, all.liquid.inChunk += t.liquid.inChunk;
        all.liquid.inNeighbour += t.liquid.inNeighbour, all.liquid.outsideRanges += t.liquid.outsideRanges;
        all.liquid.setWithoutFlag += t.liquid.setWithoutFlag;
    }
    Check(read && all.files > 0, "corpus: every folder read, far files met");
    Check(all.problemFiles == 0, "reader: every far file read whole, every list with the count it shares");
    Check(all.doodads.farAlone == 0 && all.doodads.nearAlone == 0 && all.doodads.duplicateFar == 0,
          "doodads: every far record has its near one and every near one its far one, by uniqueId");
    Check(all.doodads.otherFields == 0 && all.doodads.otherFlags == 0,
          "doodads: a far record is its near one, flags 0x8/0x10/0x20 added");
    Check(all.mapObjs.farAlone == 0 && all.mapObjs.nearAlone == 0 && all.mapObjs.otherFields == 0 && all.mapObjs.otherFlags == 0,
          "map objects: every far record is its near one (sets by range by their ids), every near one but destructibles has one");
    Check(all.mapObjs.sameBox == all.mapObjs.matched, "map objects: MLMX's box is MODF's in world axes, as the client turns it");
    const uint64_t withLiquidNear = all.liquid.inChunk + all.liquid.inNeighbour + all.liquid.outsideRanges;
    Check(all.liquid.setWithoutFlag == 0 && all.liquid.inChunk + all.liquid.inNeighbour >= withLiquidNear * 99 / 100,
          "liquid heights: set only in liquid, and within the root's liquid around the doodad (99 % of those near liquid)");
    return test::Result();
}
