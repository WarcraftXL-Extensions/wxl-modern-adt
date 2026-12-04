// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's doodads made when the client could draw them, on made-up tiles: what waits by distance, the pass
// making it in file order as the camera nears, the map's sorted order (MPHD 0x8), the per-frame cap and the loading
// screen, the guard, and the lifetimes of tables and lists (Wow.exe laid at its base; the doodad maker stood in for).

#include "Check.hpp"
#include "FarCreateFixture.hpp"

#include <string>
#include <vector>

namespace
{
    using namespace farfix;
    using test::Check;
    using Ids = std::vector<uint32_t>;

    const float kBoxA[6] = {0.0f, 0.0f, 0.0f, 33.333f, 33.333f, 10.0f};
    const float kBoxB[6] = {33.333f, 0.0f, 0.0f, 66.666f, 33.333f, 10.0f};

    /// The camera `distance` yards before box A, on its axis.
    void At(float distance) { Camera(-distance, 16.0f, 5.0f); }

    std::string Text(const Ids& ids)
    {
        std::string out;
        for (uint32_t id : ids)
            out += (out.empty() ? "" : " ") + std::to_string(id);
        return "[" + out + "]";
    }

    /// The lists' contents shown when a check fails.
    void Show(std::initializer_list<const CMapChunk*> chunks)
    {
        if (!test::g_failures)
            return;
        for (const CMapChunk* chunk : chunks)
            std::printf("     list %s\n", Text(Listed(chunk)).c_str());
        const distance::Counters& c = native::FarCounters();
        std::printf("     refs %llu at once %llu deferred %llu waiting %llu promoted %llu guard %llu late %llu models %llu\n",
                    static_cast<unsigned long long>(c.refs), static_cast<unsigned long long>(c.atOnce), static_cast<unsigned long long>(c.deferred),
                    static_cast<unsigned long long>(c.waiting), static_cast<unsigned long long>(c.promoted), static_cast<unsigned long long>(c.byGuard),
                    static_cast<unsigned long long>(c.late), static_cast<unsigned long long>(c.guardModels));
    }

    void Passes(int n)
    {
        for (int i = 0; i < n; ++i)
            native::FarPass();
    }

    void ByDistance()
    {
        // Far boxes of sides 50 / 10 / 3 / 0.5 give levels 3 / 2 / 1 / 0 (made within ~948 / 398 / 298 / 228 yd of a
        // chunk at environmentDetail 1.0, margin 150); 14 has no far record; 11 lies in both chunks.
        const Tile t = MakeTile(30, 30,
                                {{10, 0, 50}, {11, 1, 10}, {12, 2, 3}, {13, 3, 0.5f}, {14, 4, -1}, {15, 2, 3}, {16, 0, 50}},
                                {{0, {0, 1, 2, 3, 4}}, {1, {5, 6, 1}}});
        Check(t.split->farTable && !t.split->files[bind::kObj1].buffer, "table: made from _obj1, its buffer freed");
        At(600);
        CMapChunk* a = MakeChunk(t, 0, kBoxA);
        CMapChunk* b = MakeChunk(t, 1, kBoxB);
        const distance::Counters& c = native::FarCounters();
        Check(Listed(a) == Ids{10, 14} && Listed(b) == Ids{16}, "600 yd: only what the client could draw made, and the doodad without a far record");
        Check(c.refs == 8 && c.atOnce == 3 && c.deferred == 5 && c.waiting == 5 && c.withoutFar == 1, "600 yd: counted");
        Check(a->m_bbox.t.z == 12.5f, "a chunk's box raised at once to its doodads' far tops");
        Passes(2);
        Check(Listed(a) == Ids{10, 14} && c.promoted == 0, "600 yd: the pass makes nothing more");
        At(350);
        Passes(1);
        Check(Listed(a) == Ids{10, 11, 14} && Listed(b) == Ids{16, 11}, "350 yd: level 2 made, linked in file order (a shared doodad in both)");
        At(250);
        Passes(1);
        Check(Listed(a) == Ids{10, 11, 12, 14} && Listed(b) == Ids{15, 16, 11}, "250 yd: level 1 made, in file order");
        At(100);
        Passes(1);
        Check(Listed(a) == Ids{10, 11, 12, 13, 14} && c.waiting == 0 && c.promoted == 5, "100 yd: all made, the list as the client's");
    }

    void SortedMap()
    {
        Ordered(true);
        const Tile t = MakeTile(31, 30, {{20, 0, 50}, {21, 2, 3}, {22, 0, 50}, {23, 1, 10}}, {{2, {0, 1, 2, 3}}});
        At(600);
        CMapChunk* chunk = MakeChunk(t, 2, kBoxA);
        Check(Listed(chunk) == Ids{20}, "sorted map: after the first waiting doodad, all wait (the client's walk stops there)");
        Show({chunk});
        At(350);
        Passes(1);
        Check(Listed(chunk) == Ids{20}, "sorted map: made in order only, up to the first not due");
        At(250);
        Passes(1);
        Check(Listed(chunk) == Ids{20, 21, 22, 23}, "sorted map: the rest made in order once the first is due");
        Ordered(false);
    }

    void CapAndLoading()
    {
        native::g_far.perFrame = 1;
        const Tile t = MakeTile(32, 30, {{30, 1, 10}, {31, 1, 10}, {32, 1, 10}, {33, 1, 10}, {34, 1, 10}}, {{3, {0, 1, 2}}, {4, {3, 4}}});
        At(600);
        CMapChunk* first = MakeChunk(t, 3, kBoxA);
        CMapChunk* second = MakeChunk(t, 4, kBoxA);
        At(100);
        Passes(1);
        Check(Listed(first).size() + Listed(second).size() == 1, "per-frame cap: one made a frame");
        Passes(1);
        Check(Listed(first).size() + Listed(second).size() == 2, "per-frame cap: the next frame one more");
        Loading(true);
        Passes(1);
        Loading(false);
        Check(Listed(first) == Ids{30, 31, 32} && Listed(second) == Ids{33, 34} && native::FarCounters().promotedLoading == 3,
              "loading screen: everything in reach made at once");
        native::g_far.perFrame = 256;
    }

    void Guard()
    {
        // Models 5 and 6: far boxes of side 10 (level 2), the client's level 3 once loaded.
        g_clientLevel[40] = g_clientLevel[41] = g_clientLevel[42] = 3;
        const float nearBox[6] = {0.0f, 0.0f, 0.0f, 33.333f, 33.333f, 10.0f};
        const float farBox[6] = {500.0f, 0.0f, 0.0f, 533.333f, 33.333f, 10.0f};
        const Tile t = MakeTile(33, 30, {{40, 5, 10}, {41, 5, 10}, {42, 6, 10}}, {{5, {0}}, {6, {1}}, {7, {2}}});
        At(50);
        CMapChunk* seen = MakeChunk(t, 5, nearBox);
        CMapChunk* waiting = MakeChunk(t, 6, farBox);
        CMapChunk* later = MakeChunk(t, 7, farBox);
        const distance::Counters& c = native::FarCounters();
        Check(Listed(seen) == Ids{40} && Listed(waiting).empty() && Listed(later).empty(), "guard: the near one made, the far ones wait");
        Passes(1);
        Check(c.guardModels == 1 && Listed(waiting).empty(), "guard: the made one's level passes its far box's: its model flagged");
        Passes(1);
        Check(Listed(waiting) == Ids{41} && c.byGuard == 1 && Listed(later).empty(), "guard: the flagged model's doodads made at once");
        Camera(110.0f, 16.0f, 5.0f);
        Passes(1);
        Check(Listed(later) == Ids{42} && c.late == 1 && c.guardModels == 2, "guard: a waited one found larger counted made late, its model flagged");
    }

    void FreeAgain()
    {
        native::g_far.free = true;
        native::g_far.freeAfter = 5.0f;
        native::g_far.freeMargin = 100.0f;
        *reinterpret_cast<float*>(off::FrameTime::s_tickTimeSec) = 2.0f;
        const int purged = g_purged, links = g_links;
        // Chunk 12 (box A): levels 3 / 2 / 1, 83 (level 2) also in chunk 13 near x -600, 85 of the flagged model 5.
        const float nearStop[6] = {-620.0f, 0.0f, 0.0f, -587.0f, 33.333f, 10.0f};
        const Tile t = MakeTile(37, 30, {{80, 0, 50}, {81, 1, 10}, {82, 2, 3}, {83, 1, 10}, {84, 3, 0.5f}, {85, 5, 10}},
                                {{12, {0, 1, 2, 3, 5}}, {13, {3, 4}}});
        At(100);
        CMapChunk* a = MakeChunk(t, 12, kBoxA);
        CMapChunk* b = MakeChunk(t, 13, nearStop);
        const distance::Counters& c = native::FarCounters();
        const uint64_t freedBefore = c.freed;
        Check(Listed(a) == Ids{80, 81, 82, 83, 85} && Listed(b).empty(), "free: near, all made");
        At(600);
        Passes(3);
        Check(Listed(a) == Ids{80, 85} && Listed(b) == Ids{83, 84} && c.freed - freedBefore == 3,
              "free: far behind for the free time, levels 2 and 1 freed; level 3 and the flagged model's kept");
        Check(g_purged == purged + 2 && g_defs.count(83), "free: the client's own purge frees a doodad nothing links; one a near chunk links lives");
        At(100);
        Passes(1);
        Check(Listed(a) == Ids{80, 81, 82, 83, 85}, "free: made again on the way back, in file order");
        Check(g_links - links == static_cast<int>(Listed(a).size() + Listed(b).size()), "free: no link left behind");

        Ordered(true);
        const Tile o = MakeTile(38, 30, {{90, 2, 3}, {91, 0, 50}, {92, 1, 10}}, {{14, {0, 1, 2}}});
        At(100);
        CMapChunk* sorted = MakeChunk(o, 14, kBoxA);
        At(600);
        Passes(3);
        Check(Listed(sorted) == Ids{90, 91}, "free, sorted map: only from the list's end (level 1 before a level 3 kept)");
        Ordered(false);
        native::g_far.free = false;
    }

    void Lifetimes()
    {
        const int buffers = fake::g_buffers;
        Tile t = MakeTile(34, 30, {{50, 1, 10}, {51, 2, 3}}, {{8, {0, 1}}, {9, {1}}});
        Check(fake::g_buffers == buffers + 1, "lifetime: _obj1's buffer freed once its table is made (_obj0's kept)");
        At(600);
        CMapChunk* a = MakeChunk(t, 8, kBoxA);
        CMapChunk* b = MakeChunk(t, 9, kBoxA);
        const distance::Counters& c = native::FarCounters();
        const uint64_t waiting = c.waiting;
        native::FarChunkPurged(a);
        Check(c.waiting == waiting - 2, "lifetime: a purged chunk's list forgotten, its refs no longer waiting");
        native::ReleaseFarTable(*t.split);
        Check(!t.split->farTable && c.waiting == waiting - 3, "lifetime: the area's table and its last chunk's list go with it");
        (void)b;
        native::FarMapEnd();
        Check(c.refs == 0 && c.waiting == 0 && c.tiles == 0, "lifetime: the map's end clears the tally");
    }

    void OffAndNear()
    {
        const std::vector<Doodad> doodads = {{60, 0, 50}, {61, 1, 10}, {62, 2, 3}, {63, 4, -1}};
        native::g_far.create = false;
        Tile off = MakeTile(35, 30, doodads, {{10, {0, 1, 2, 3}}});
        At(600);
        CMapChunk* stockChunk = MakeChunk(off, 10, kBoxA);
        const uint64_t refs = native::FarCounters().refs;
        Check(Listed(stockChunk) == Ids{60, 61, 62, 63} && refs == 0 && !off.split->farTable,
              "off: no far file read, every doodad made with its chunk in file order");
        native::g_far.create = true;
        Tile on = MakeTile(36, 30, {{70, 0, 50}, {71, 1, 10}, {72, 2, 3}, {73, 4, -1}}, {{11, {0, 1, 2, 3}}});
        At(0);
        CMapChunk* nearChunk = MakeChunk(on, 11, kBoxA);
        Check(Listed(nearChunk) == Ids{70, 71, 72, 73} && native::FarCounters().waiting == 0,
              "on, the camera at the chunk: the same list as the client's, nothing waiting");
    }
}

int main(int argc, char** argv)
{
    const char* exe = wxl::stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return wxl::stock::kSkipped;
    }
    std::string why;
    if (!wxl::stock::Map(exe, why))
    {
        Check(false, why.c_str());
        return test::Result();
    }
    Install();
    Ordered(false);
    Loading(false);
    native::g_far = {true, 150.0f, 256};
    ByDistance();
    SortedMap();
    CapAndLoading();
    Guard();
    FreeAgain();
    Lifetimes();
    OffAndNear();
    return test::Result();
}
