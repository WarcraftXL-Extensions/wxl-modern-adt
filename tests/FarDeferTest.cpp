// SPDX-License-Identifier: GPL-3.0-or-later
// The far doodads' rules and pass without the client: reach by distance, the frustum's stretch, the box distance,
// the pass over waiting lists (file order, sorted lists, cap, loading screen), the guard, the per-tile table.

#include "Check.hpp"
#include "far/Area.hpp"
#include "far/Defer.hpp"
#include "far/Horizon.hpp"

#include "wxl/formats/Chunks.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::distance;
    using test::Check;

    void Reach()
    {
        View v;
        v.stretch = 1.0f;
        const Rules r;
        Check(Due(2, 349.9f, 0.0f, v, r) && !Due(2, 350.1f, 0.0f, v, r) && Due(4, 1426.0f, 0.0f, v, r) && !Due(4, 1428.0f, 0.0f, v, r),
              "reach: a level's end plus the margin; the largest to the far clip");
        v.farClip = 400.0f;
        Check(Due(3, 549.0f, 0.0f, v, r) && !Due(3, 551.0f, 0.0f, v, r), "reach: capped by the far clip");
        v.farClip = 1277.0f;
        v.stretch = 1.5f;
        Check(Due(2, 524.0f, 50.0f, v, r) && !Due(2, 526.0f, 50.0f, v, r), "reach: (end + the box's span) x the stretch, then the margin");

        const float camera[3] = {0, 0, 0}, dir[3] = {1, 0, 0};
        const float axis[2][3] = {{10, 0, 0}, {1000, 0, 0}};
        const float wide[2][3] = {{1000, 1000, 0}, {1000, -1000, 0}};
        const float behind[1][3] = {{-10, 0, 0}};
        const float steep[1][3] = {{1, 100, 0}};
        Check(FrustumStretch(axis, 2, camera, dir) == 1.0f && std::fabs(FrustumStretch(wide, 2, camera, dir) - 1.41421f) < 1e-4f &&
                  FrustumStretch(behind, 1, camera, dir) == kDefaultStretch && FrustumStretch(steep, 1, camera, dir) == kMaxStretch,
              "stretch: 1 on the axis, 1/cos at the corners, a default without a corner ahead, a cap");

        v = View{};
        v.camera[0] = -100.0f, v.player[0] = -20.0f;
        const float box[6] = {0, 0, 0, 10, 10, 10};
        v.player[1] = 5.0f, v.player[2] = 5.0f;
        Check(BoxDistance(box, v) == 20.0f && std::fabs(BoxExtent(box) - 17.3205f) < 1e-3f, "distance: the nearer of camera and player, to the box");
        v.player[0] = 5.0f;
        Check(BoxDistance(box, v) == 0.0f, "distance: 0 inside the box");
    }

    struct FakeHooks final : PassHooks
    {
        float box[6] = {0, 0, 0, 10, 10, 10};
        std::vector<uint32_t> made;
        void ChunkBox(const ChunkList&, float (&out)[6]) override
        {
            for (int i = 0; i < 6; ++i)
                out[i] = box[i];
        }
        uint64_t Model(const ChunkList& list, uint32_t position) override { return list.refs[position] % 2; }
        void* Make(ChunkList& list, uint32_t position) override
        {
            made.push_back(list.refs[position]);
            return &list.refs[position];
        }
        std::vector<uint32_t> freed;
        bool Free(ChunkList& list, uint32_t position) override
        {
            freed.push_back(list.refs[position]);
            return true;
        }
    };

    ChunkList& Waiting(Registry& registry, void* key, std::vector<uint8_t> levels, bool ordered, Counters& c)
    {
        ChunkList& list = registry.Add(key, nullptr);
        list.ordered = ordered;
        for (uint32_t i = 0; i < levels.size(); ++i)
        {
            list.refs.push_back(100 + i);
            list.level.push_back(levels[i]);
            list.state.push_back(ChunkList::kWaiting);
            list.links.push_back(nullptr);
        }
        list.waiting = static_cast<uint32_t>(levels.size());
        c.waiting += list.waiting;
        return list;
    }

    void PassOverLists()
    {
        Registry registry;
        Counters c;
        Guard guard;
        FakeHooks hooks;
        View v;
        v.stretch = 1.0f;
        v.camera[0] = v.player[0] = -300.0f;  // 300 yd from the box (span 17): levels 2 and up due (200 + 17 + 150)
        const Rules r;
        int key[2];
        Waiting(registry, &key[0], {1, 2, 3, 0}, false, c);
        Waiting(registry, &key[1], {1, 2, 3}, true, c);
        Pass(registry, v, r, 0, false, guard, hooks, c);
        Check(hooks.made == std::vector<uint32_t>{101, 102} && c.waiting == 5 && c.promoted == 2,
              "pass: what is due made, in order; a sorted list stops at its first not due");
        hooks.made.clear();
        v.camera[0] = v.player[0] = -100.0f;
        Pass(registry, v, r, 2, false, guard, hooks, c);
        Check(hooks.made.size() == 2 && c.waiting == 3, "pass: at most the cap a frame");
        Pass(registry, v, r, 2, true, guard, hooks, c);
        Check(c.waiting == 0 && c.promotedLoading == 3 && registry.Size() == 0, "pass: no cap on the loading screen; done lists pruned");

        ChunkList& list = Waiting(registry, &key[0], {1, 2, 3, 0}, false, c);
        list.state[1] = list.state[2] = ChunkList::kMade, list.links[1] = &key[1], list.links[2] = &key[0];
        list.waiting = 2, c.waiting -= 2;
        Check(list.NextLinkAfter(0) == &key[1] && list.NextLinkAfter(1) == &key[0] && list.NextLinkAfter(2) == nullptr,
              "list: the next made ref's link in file order");
        registry.Forget(&key[0], c);
        Check(c.waiting == 0 && registry.Size() == 0, "registry: a forgotten list no longer waits");
    }

    ChunkList& Made(Registry& registry, void* key, std::vector<uint8_t> levels, bool ordered)
    {
        ChunkList& list = registry.Add(key, nullptr);
        list.ordered = ordered;
        for (uint32_t i = 0; i < levels.size(); ++i)
        {
            list.refs.push_back(200 + i);
            list.level.push_back(levels[i]);
            list.state.push_back(ChunkList::kMade);
            list.links.push_back(&list.refs.back());
        }
        return list;
    }

    void FreeChecks()
    {
        Registry registry;
        registry.keep = true;
        Counters c;
        Guard guard;
        FakeHooks hooks;
        View v;
        v.stretch = 1.0f;
        v.camera[0] = v.player[0] = -1000.0f;  // levels 1 and 2 past their reach + 100 at 1000 yd, level 3 not
        const Rules r;
        int key[3];
        Made(registry, &key[0], {3, 2, 1}, false);
        Made(registry, &key[1], {1, 3, 2}, true);
        Made(registry, &key[2], {1, kUnknownLevel}, false);
        FreePass(registry, v, r, 3.0f, 0, guard, hooks, c);
        Check(hooks.freed.empty() && c.freed == 0, "free: nothing before the free time");
        FreePass(registry, v, r, 3.0f, 0, guard, hooks, c);
        std::vector<uint32_t> got = hooks.freed;
        std::sort(got.begin(), got.end());
        Check(got == std::vector<uint32_t>{200, 201, 202, 202} && c.freed == 4 && c.waiting == 4 && registry.Size() == 3,
              "free: past reach + margin for the free time; an ordered list only from its end; unknown levels kept; lists kept");
        ChunkList* ordered = registry.Find(&key[1]);
        Check(ordered && ordered->state[0] == ChunkList::kMade && ordered->state[1] == ChunkList::kMade &&
                  ordered->state[2] == ChunkList::kWaiting,
              "free: the ordered list's waiting ones a suffix");
        hooks.freed.clear();
        Registry nearRegistry;
        Made(nearRegistry, &key[0], {0, 1}, false);
        v.camera[0] = v.player[0] = -290.0f;
        Rules tight = r;
        tight.freeMargin = 25.0f;
        FreePass(nearRegistry, v, tight, 10.0f, 0, guard, hooks, c);
        FreePass(nearRegistry, v, tight, 10.0f, 0, guard, hooks, c);
        Check(hooks.freed.empty(), "free: never within 300 yd of the camera or the player");
    }

    void GuardChecks()
    {
        Guard guard;
        Counters c;
        guard.Made(7, 1, 2, false);
        guard.Made(7, 2, 2, true);
        guard.Made(9, 3, 3, true);
        guard.Made(9, 4, kUnknownLevel, true);
        std::vector<uint64_t> flagged;
        auto level = [](uint32_t uniqueId) { return uniqueId == 1 ? -1 : uniqueId == 2 ? 3 : uniqueId == 3 ? 3 : -2; };
        guard.Check(10, level, [&](uint64_t m) { flagged.push_back(m); }, c);
        Check(flagged == std::vector<uint64_t>{7} && c.late == 1 && c.guardModels == 1 && guard.Pending() == 1,
              "guard: a larger level flags its model once (late when it waited); not yet prepared kept, unknown never checked");
        guard.Made(7, 5, 2, true);
        Check(guard.Pending() == 1 && guard.Flagged(7) && !guard.Flagged(9), "guard: a flagged model's doodads not checked again");
    }

    void Table()
    {
        // Doodads 1 (far side 50) and 2 (far side 10), 3 without a far record; chunk 0 holds 1 and 3, chunk 1 holds 2.
        std::vector<uint8_t> obj1;
        auto put = [&](const char (&tag)[5], const void* data, size_t size) {
            const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(size)};
            obj1.insert(obj1.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
            obj1.insert(obj1.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
        };
        const uint32_t version = 18;
        const DoodadRecord nearList[3] = {{0, 1, {}, {}, 1024, 0}, {0, 2, {}, {}, 1024, 0}, {0, 3, {}, {}, 1024, 0}};
        const DoodadRecord farList[2] = {{0, 2, {}, {}, 1024, 0x20}, {0, 1, {}, {}, 1024, 0x20}};
        const FarBounds boxes[2] = {{{0, 0, 0, 10, 2, 7}, 6}, {{0, 0, 0, 50, 2, 30}, 26}};
        put("MVER", &version, 4);
        put("MLDD", farList, sizeof farList);
        put("MLDX", boxes, sizeof boxes);
        const uint32_t chunk0[] = {0, 2}, chunk1[] = {1};
        const std::span<const uint32_t> refs[2] = {chunk0, chunk1};
        const AreaTable t = BuildAreaTable(obj1, nearList, refs, kClientInitial, 0.1f);
        Check(t.level == std::vector<uint8_t>{3, 2, kUnknownLevel} && t.withoutFar == 1 && t.problems == 0,
              "table: each doodad's level from its far box by uniqueId, none without a far record");
        Check(t.chunkTop[0] == 30.0f && t.chunkTop[1] == 7.0f && t.chunkTop[2] == AreaTable::kNoTop, "table: each chunk's doodads' highest far top");
    }

    FarObject Object(uint32_t uniqueId, float x, float radius)
    {
        FarObject o{};
        o.record.uniqueId = uniqueId;
        o.bounds = {{x, -10.0f, 0.0f, x + 20.0f, 10.0f, 50.0f}, radius};
        return o;
    }

    void HorizonPure()
    {
        // The index: each uniqueId once across tiles, the low-detail file's left to it.
        FarSet a, b;
        const FarMapObjRecord ra[2] = {{0, 1}, {0, 2}}, rb[2] = {{0, 2}, {0, 3}};
        const FarBounds bounds[2] = {{{0, 0, 0, 1, 1, 1}, 1}, {{0, 0, 0, 1, 1, 1}, 1}};
        a.mapObjs = ra, a.mapObjBounds = bounds, b.mapObjs = rb, b.mapObjBounds = bounds;
        HorizonIndex index;
        const std::unordered_set<uint32_t> lowDetail = {3};
        Check(index.AddTile(1, 1, a, lowDetail) == 2 && index.AddTile(1, 2, b, lowDetail) == 0 && index.repeated == 1 &&
                  index.lowDetail == 1 && index.Objects().size() == 2,
              "horizon index: a placement once across tiles; the low-detail file's left to it");

        // Selection: beyond farZ - 50 and within the horizon's far plane, radius >= 0.03 x distance, nearest first.
        const std::vector<FarObject> objects = {Object(1, 1500, 60), Object(2, 1100, 40), Object(3, 900, 500), Object(4, 1500, 30),
                                                Object(5, 6000, 1000), Object(6, 1200, 50)};
        const float camera[3] = {0, 0, 0};
        Rules r;
        std::vector<uint8_t> listed;
        std::vector<Candidate> c = SelectHorizon(objects, camera, 1000.0f, 5000.0f, r, listed, 512);
        Check(c.size() == 3 && c[0].index == 1 && c[1].index == 5 && c[2].index == 0, "horizon: the band and the ratio, nearest first");
        const std::vector<uint8_t> excluded = {0, 0, 0, 0, 0, 1};
        c = SelectHorizon(objects, camera, 1000.0f, 5000.0f, r, listed, 512, excluded);
        Check(c.size() == 2 && !listed[5], "horizon: an excluded object never chosen");
        c = SelectHorizon(objects, camera, 1000.0f, 5000.0f, r, listed, 1);
        Check(c.size() == 1 && c[0].index == 5, "horizon: past the cap, the largest for its distance kept");
        std::vector<FarObject> edge = {Object(7, 1300, 37.0f)};
        std::vector<uint8_t> was = {1};
        Check(SelectHorizon(edge, camera, 1000.0f, 5000.0f, r, was, 8).size() == 1 &&
                  SelectHorizon(edge, camera, 1000.0f, 5000.0f, r, listed = {0}, 8).empty(),
              "horizon: a listed one kept on the eased rule, a new one not");

        // Occlusion heights: 17 x 17 a tile; another size skipped.
        std::vector<uint8_t> occ;
        auto put = [&](const char (&tag)[5], const void* data, size_t size) {
            const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(size)};
            occ.insert(occ.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
            occ.insert(occ.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
        };
        std::vector<int16_t> heights(289, 10);
        for (int j = 0; j < 17; ++j)
            heights[5 * 17 + j] = 90;
        struct Entry { uint16_t x, y; uint32_t offset, size; } entries[2] = {{30, 31, 0, 578}, {31, 31, 0, 400}};
        put("MVER", "\x12\0\0\0", 4);
        put("MAOI", entries, sizeof entries);
        put("MAOH", heights.data(), 578);
        OccHeights o;
        Check(o.Read(occ) && o.Tiles() == 1 && o.skipped == 1 && o.Tile(30, 31) && !o.Tile(31, 31), "occlusion heights: read by MAOI");
        float nearest, farthest;
        const float eye[3] = {kMapCenter - kTileSize * 31 + 1000.0f, kMapCenter - kTileSize * 30 - kTileSize * 0.5f, 0};
        TileReach(30, 31, eye, nearest, farthest);
        Check(std::fabs(nearest - 1000.0f) < 0.5f && farthest > nearest + kTileSize, "occlusion heights: a tile's reach");
        float ridge[17][3];
        Ridge(o.Tile(30, 31), 30, 31, eye, ridge);
        Check(ridge[0][2] == 90.0f && ridge[16][2] == 90.0f && std::fabs(ridge[0][0] - (kMapCenter - kTileSize * 31 - 5 * kTileSize / 16)) < 0.01f &&
                  ridge[0][1] != ridge[16][1],
              "occlusion heights: the ridge across the line of sight, its highest row");
    }
}

int main()
{
    HorizonPure();
    Reach();
    PassOverLists();
    FreeChecks();
    GuardChecks();
    Table();
    return test::Result();
}
