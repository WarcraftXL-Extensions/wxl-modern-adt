// SPDX-License-Identifier: GPL-3.0-or-later
// The far object reader, its pairing with the near records and the distance rules, on made-up files.

#include "Check.hpp"
#include "far/Match.hpp"
#include "far/Obj1.hpp"
#include "far/Select.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cmath>
#include <cstring>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::distance;
    using test::Check;
    using wxl::formats::Tag;

    template <class T>
    void Put(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<T>& items, int extraBytes = 0)
    {
        const uint32_t size = static_cast<uint32_t>(items.size() * sizeof(T)) + extraBytes;
        const uint32_t head[2] = {Tag(tag), size};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        const auto* bytes = reinterpret_cast<const uint8_t*>(items.data());
        out.insert(out.end(), bytes, bytes + items.size() * sizeof(T));
        out.insert(out.end(), extraBytes > 0 ? extraBytes : 0, uint8_t{0});
    }

    DoodadRecord Doodad(uint32_t id, uint16_t flags, float x = 1.0f)
    {
        return {100 + id, id, {x, 2.0f, 3.0f}, {0.0f, 90.0f, 0.0f}, 1024, flags};
    }

    FarMapObjRecord FarMapObj(uint32_t id, uint16_t flags)
    {
        return {200 + id, id, {10.0f, 20.0f, 30.0f}, {0.0f, 45.0f, 0.0f}, flags, 1, 0, 1024};
    }

    MapObjRecord NearMapObj(uint32_t id, uint16_t flags)
    {
        const FarMapObjRecord f = FarMapObj(id, flags);
        return {f.nameId, f.uniqueId, {10.0f, 20.0f, 30.0f}, {0.0f, 45.0f, 0.0f}, {1, 2, 3, 4, 5, 6}, flags, 1, 0, 1024};
    }

    FarBounds Bounds(float side, float radius)
    {
        return {{0.0f, 0.0f, 0.0f, side, side * 0.5f, side * 0.25f}, radius};
    }

    std::vector<uint8_t> WholeFile()
    {
        std::vector<uint8_t> file;
        Put(file, "MVER", std::vector<uint32_t>{18});
        Put(file, "MLMD", std::vector<FarMapObjRecord>{FarMapObj(7, 0x4c), FarMapObj(8, 0xc)});
        Put(file, "MLDD", std::vector<DoodadRecord>{Doodad(1, 0x60), Doodad(2, 0x68), Doodad(3, 0x60)});
        Put(file, "MLDX", std::vector<FarBounds>{Bounds(120, 70), Bounds(14, 8), Bounds(0.5f, 0.3f)});
        Put(file, "MLMX", std::vector<FarBounds>{Bounds(300, 160), Bounds(40, 22)});
        const FarLevels levels = {{0, 2, 0}, {2, 1, 0}, {0, 0, 1}, {1, 0, 1}};
        Put(file, "MLFD", std::vector<FarLevels>{levels});
        Put(file, "MLDL", std::vector<float>{0.0f, 12.5f, 0.0f});
        Put(file, "MLDB", std::vector<uint8_t>{64, 32, 12});
        Put(file, "MLMB", std::vector<uint8_t>{25, 128});
        Put(file, "MWDR", std::vector<DoodadSetRange>{{0, 1}});
        Put(file, "MWDS", std::vector<uint16_t>{0, 3});
        return file;
    }

    void Reader()
    {
        const std::vector<uint8_t> file = WholeFile();
        const FarSet set = ReadFarSet(file);
        Check(set.Usable() && set.problems == 0, "reader: a whole file in any chunk order, no problem");
        Check(set.doodads.size() == 3 && set.doodadBounds.size() == 3 && set.mapObjs.size() == 2 &&
                  set.mapObjBounds.size() == 2 && set.liquidHeights.size() == 3 && set.doodadLodBits.size() == 3 &&
                  set.mapObjLodBits.size() == 2 && set.setRanges.size() == 1 && set.setIds.size() == 2,
              "reader: every list where the file keeps it");
        Check(set.doodads[1].uniqueId == 2 && set.mapObjs[1].uniqueId == 8 && set.doodadBounds[0].radius == 70.0f,
              "reader: records read in place");
        Check(set.levels && set.DoodadLevel(0) == 0 && set.DoodadLevel(2) == 1 && set.MapObjLevel(0) == 0 &&
                  set.MapObjLevel(1) == 2,
              "reader: each record's far level from MLFD");
        float height = 0.0f;
        Check(set.LiquidHeight(1, height) && height == 12.5f && !set.LiquidHeight(0, height) &&
                  !set.LiquidHeight(9, height),
              "reader: a liquid height only for a record in liquid (flag 0x8)");
        Check(Bounds(120, 70).LargestSide() == 120.0f && Bounds(14, 8).LargestSide() == 14.0f,
              "reader: a box's largest side");
    }

    void Problems()
    {
        std::vector<uint8_t> file;
        Put(file, "MVER", std::vector<uint32_t>{18});
        Put(file, "MLDD", std::vector<DoodadRecord>{Doodad(1, 0x60), Doodad(2, 0x60)}, 1);
        Put(file, "MLDX", std::vector<FarBounds>{Bounds(1, 1)});
        Put(file, "MLDL", std::vector<float>{1.0f, 2.0f});
        const FarLevels past = {{0, 0, 0}, {3, 0, 0}, {0, 0, 0}, {0, 0, 0}};
        Put(file, "MLFD", std::vector<FarLevels>{past});
        Put(file, "MLMB", std::vector<uint8_t>{1});
        FarSet set = ReadFarSet(file);
        Check(set.doodads.size() == 2 && (set.problems & kRaggedChunk), "problems: a ragged list keeps its whole records");
        Check(set.doodadBounds.empty() && (set.problems & kDoodadBounds) && set.liquidHeights.size() == 2,
              "problems: bounds of another count dropped, the rest kept");
        Check(!set.levels && (set.problems & kLevels) && set.DoodadLevel(0) == -1, "problems: a level range past its list: no levels");
        Check(set.mapObjLodBits.empty() && (set.problems & kMapObjLodBits), "problems: lod bits without their records dropped");
        char text[128];
        Check(std::strcmp(ProblemText(kDoodadBounds | kLevels, text, sizeof text), "doodad bounds, levels") == 0,
              "problems: named for the log");

        std::vector<uint8_t> cut = WholeFile();
        const uint32_t huge = 0x7FFFFFFF;
        std::memcpy(cut.data() + cut.size() - 8, &huge, 4); // MWDS's size field: past the end
        set = ReadFarSet(cut);
        Check((set.problems & kWalk) && set.doodads.size() == 3 && set.setIds.empty(), "problems: a cut file read up to the cut");

        std::vector<uint8_t> noVersion;
        Put(noVersion, "MLDD", std::vector<DoodadRecord>{Doodad(1, 0x60)});
        set = ReadFarSet(noVersion);
        Check(!set.Usable() && (set.problems & kVersion), "problems: no MVER 18, nothing used");
        Check(ReadFarSet({}).problems & kVersion, "problems: an empty file");
    }

    void Matching()
    {
        std::vector<DoodadRecord> nearList = {Doodad(1, 0x40), Doodad(2, 0x40), Doodad(3, 0x44), Doodad(4, 0x40), Doodad(5, 0x40)};
        std::vector<DoodadRecord> farList = {Doodad(3, 0x64), Doodad(1, 0x68), Doodad(2, 0x7c), Doodad(9, 0x60),
                                         Doodad(1, 0x60), Doodad(5, 0x60, 9.0f)};
        const Match m = MatchDoodads(nearList, farList);
        Check(m.farOf == std::vector<uint32_t>{1, 2, 0, kNone, 5}, "match: each near doodad to its far record by uniqueId");
        Check(m.counts.matched == 4 && m.counts.sameRecord == 2 && m.counts.otherFields == 1 && m.counts.otherFlags == 1,
              "match: records equal but the far bits; a moved one and other flags counted");
        Check(m.counts.nearAlone == 1 && m.counts.farAlone == 1 && m.counts.duplicateFar == 1,
              "match: near alone, far alone and a repeated uniqueId counted");

        std::vector<MapObjRecord> nearObjs = {NearMapObj(7, 0x4c), NearMapObj(8, 0xc), NearMapObj(6, 0x1)};
        std::vector<FarMapObjRecord> farObjs = {FarMapObj(8, 0xc), FarMapObj(7, 0x4c)};
        // NearMapObj's box {1 2 3 4 5 6} (file axes) in world axes: x = c - 6 .. c - 3, y = c - 4 .. c - 1, z 2 .. 5.
        constexpr float c = 17066.666f;
        std::vector<FarBounds> farBoxes = {Bounds(1, 1), {{-6 + c, -4 + c, 2, -3 + c, -1 + c, 5}, 3}};
        const Match o = MatchMapObjs(nearObjs, farObjs, farBoxes);
        Check(o.farOf == std::vector<uint32_t>{1, 0, kNone} && o.counts.sameRecord == 2 && o.counts.sameBox == 1,
              "match: map objects by uniqueId, the box compared with MLMX");
        Check(o.counts.destructibles == 1 && o.counts.nearAlone == 0 && o.counts.farAlone == 0,
              "match: a destructible building counted apart");
        // Sets by range (flag 0x80): another index in each file, the same ids.
        std::vector<MapObjRecord> rangedNear = {NearMapObj(7, 0x8c)};
        std::vector<FarMapObjRecord> rangedFar = {FarMapObj(7, 0x8c)};
        rangedNear[0].doodadSet = 0, rangedFar[0].doodadSet = 1;
        const std::vector<DoodadSetRange> nearRanges = {{0, 1}}, farRanges = {{2, 2}, {0, 1}};
        const std::vector<uint16_t> ids = {4, 9, 4};
        const Match ranged = MatchMapObjs(rangedNear, rangedFar, {}, {nearRanges, ids}, {farRanges, ids});
        const std::vector<uint16_t> otherIds = {4, 8, 4};
        const Match differ = MatchMapObjs(rangedNear, rangedFar, {}, {nearRanges, ids}, {farRanges, otherIds});
        Check(ranged.counts.sameRecord == 1 && ranged.counts.setRanges == 1 && ranged.counts.otherSetIndex == 1 &&
                  differ.counts.otherFields == 1 && SetTables{farRanges, ids}.Ids(5).empty(),
              "match: sets by range compared by the ids each file's index names");
        MatchCounts sum = m.counts;
        sum += o.counts;
        Check(sum.matched == 6 && sum.nearCount == 8, "match: counts add up");
    }

    void DistanceRules()
    {
        const Thresholds& t = kClientInitial;
        Check(ChunkFadeLevel(-1.0f, t) == 0 && ChunkFadeLevel(29.99f, t) == 0 && ChunkFadeLevel(30.0f, t) == 1 &&
                  ChunkFadeLevel(199.0f, t) == 2 && ChunkFadeLevel(200.0f, t) == 3 && ChunkFadeLevel(749.9f, t) == 3 &&
                  ChunkFadeLevel(750.0f, t) == 4,
              "rules: a chunk's fade level at the table's bounds");
        Check(SizeLevel(1.0f, t) == 0 && SizeLevel(1.01f, t) == 1 && SizeLevel(15.0f, t) == 2 && SizeLevel(100.0f, t) == 3 &&
                  SizeLevel(101.0f, t) == 4 && SizeLevel(std::nanf(""), t) == 4,
              "rules: a doodad's fade level from its size");
        Check(SafeSizeLevel(13.0f, t, 0.1f) == 2 && SafeSizeLevel(14.0f, t, 0.1f) == 3 && SafeSizeLevel(500.0f, t, 0.1f) == 4,
              "rules: within a tenth of a level's bound, the next level");
        Check(DrawDistance(0, t) == 30.0f && DrawDistance(3, t) == 750.0f && DrawDistance(4, t) < 0.0f,
              "rules: each level's draw distance; the last to any distance");
        const Rules r;
        Rules cut;
        cut.cutRatio = 0.025f;
        Check(PassesCut(1.0f, 5000.0f, r) && PassesCut(1.0f, 700.0f, cut) && PassesCut(25.5f, 1000.0f, cut) &&
                  !PassesCut(24.0f, 1000.0f, cut),
              "rules: the cut off by default, then radius against distance past its own distance");
        // farZ 1277: the horizon starts at 1227; far plane 5108.
        const bool joins = OnHorizon(false, 40.0f, 1300.0f, 1277.0f, 5108.0f, r);
        const bool tooSmall = OnHorizon(false, 38.0f, 1300.0f, 1277.0f, 5108.0f, r);
        const bool stays = OnHorizon(true, 36.0f, 1300.0f, 1277.0f, 5108.0f, r);
        const bool leaves = OnHorizon(true, 34.0f, 1300.0f, 1277.0f, 5108.0f, r);
        const bool nearList = OnHorizon(false, 400.0f, 1200.0f, 1277.0f, 5108.0f, r);
        const bool past = OnHorizon(false, 400.0f, 5200.0f, 1277.0f, 5108.0f, r);
        Check(joins && !tooSmall && stays && !leaves && !nearList && !past,
              "rules: the horizon's band and ratio, a listed one kept until the eased rule fails");
    }
}

int main()
{
    Reader();
    Problems();
    Matching();
    DistanceRules();
    return test::Result();
}
