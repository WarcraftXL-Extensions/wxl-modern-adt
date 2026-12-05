// SPDX-License-Identifier: GPL-3.0-or-later
// The low-detail map file: the native load beside Wow.exe's own on the client's layout, and a newer file's layout.

#include "Check.hpp"
#include "WdlFixture.hpp"
#include "native/Natives.hpp"

#include <cstdio>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    using namespace wdl;
    using test::Check;

    // --- a map object's groups: read through the client unless it streams ---
    int g_waits = 0, g_reads = 0;
    void __fastcall WaitLoad(CMapObj* obj, void*) { ++g_waits, obj->m_isGroupLoaded = 1; }
    int32_t __fastcall IsGroupLoaded(CMapObj*, void*, int32_t) { return 0; }
    void __fastcall ReadGroup(CMapObj*, void*, uint32_t) { ++g_reads; }
    void __fastcall WaitLoadGroup(CMapObj*, void*, uint32_t) {}

    /// What the client keeps of a low-detail map, as values: pointers as offsets into the file buffer.
    struct View
    {
        std::vector<int64_t> at;       // m_mapObjNames, m_mapObjNameOffsets, m_mapObjDefs, m_areaOffsets
        uint32_t mapObjDefCount = 0;
        std::vector<std::vector<uint8_t>> areas, heights, holes;   // index order, each area's fields
        std::vector<uint32_t> areaIndex;
        std::vector<std::vector<uint8_t>> defs;
        std::vector<uint32_t> nameIds;
        std::vector<std::string> created;
        int waits = 0, reads = 0;
        bool operator==(const View&) const = default;
    };

    template <class T>
    std::vector<uint8_t> Bytes(const T* p, size_t n)
    {
        return p ? std::vector<uint8_t>(reinterpret_cast<const uint8_t*>(p), reinterpret_cast<const uint8_t*>(p) + n) : std::vector<uint8_t>();
    }

    View Take(Load load, const std::vector<uint8_t>& file, bool offsets)
    {
        static CMapLowDetail d;
        Reset(d);
        fake::g_files["World\\Maps\\Test\\Test.wdl"] = file;
        g_waits = g_reads = 0;
        for (const char* name : kObjectNames)
            g_objects[name].m_isGroupLoaded = 0, g_objects[name].m_groupInfoCount = 2;
        load(&d, nullptr, "World\\Maps\\Test", "Test");

        View v;
        auto rel = [&](const void* p) { return p ? static_cast<int64_t>(static_cast<const char*>(p) - d.m_data) : -1; };
        if (offsets)
            v.at = {rel(d.m_mapObjNames), rel(d.m_mapObjNameOffsets), rel(d.m_mapObjDefs), rel(d.m_areaOffsets)};
        v.mapObjDefCount = d.m_mapObjDefCount;
        for (uint32_t i = 0; i < 4096; ++i)
        {
            const CMapAreaLow* area = d.m_areas[i];
            if (!area)
                continue;
            CMapAreaLow fields = *area;
            fields.m_heights = nullptr;
            fields.m_holes = nullptr;
            v.areaIndex.push_back(i);
            v.areas.push_back(Bytes(&fields, sizeof fields));
            v.heights.push_back(Bytes(area->m_heights, 545 * 2));
            v.holes.push_back(Bytes(area->m_holes, 32));
        }
        for (uint32_t i = 0; i < d.m_mapObjDefList.m_count; ++i)
        {
            CMapObjDef def = *d.m_mapObjDefList.m_data[i];
            v.nameIds.push_back(def.m_nameId);
            def.m_nameId = 0;
            v.defs.push_back(Bytes(&def, sizeof def));
        }
        v.created = g_created;
        v.waits = g_waits;
        v.reads = g_reads;
        return v;
    }

    void ClientLayout()
    {
        const View a = Take(StockLoad(), ClientWdl(), true);
        const View b = Take(&native::CMapLowDetail_Load, ClientWdl(), true);
        Check(a.areas.size() == 4 && a.defs.size() == 2 && a.reads == 4 && a.waits == 2,
              "stock, the client's layout: 4 areas, 2 map objects, their groups read");
        Check(a == b, "native, the client's layout: the same low-detail state as Wow.exe's (fields, areas, map objects, groups)");
        Check(b.holes[1].empty() && b.areas[1] == a.areas[1], "native: an area without MAHO has no holes and all 3072 indices, as stock");
    }

    /// Every tile of the 64x64 grid with an area: each position's bounds and sphere as Wow.exe computes them.
    void EveryTile()
    {
        std::vector<uint8_t> file;
        Put(file, "MVER", std::vector<uint32_t>{18});
        Put(file, "MAOF", std::vector<uint32_t>(4096, 0));
        const size_t maof = file.size() - 4 * 4096;
        for (uint32_t tile = 0; tile < 4096; ++tile)
        {
            const uint32_t at = static_cast<uint32_t>(file.size());
            std::memcpy(file.data() + maof + 4 * tile, &at, 4);
            Put(file, "MARE", Heights(tile));
            Put(file, "MAHO", std::vector<uint16_t>(16, static_cast<uint16_t>(tile * 0x9E37)));
        }
        const View a = Take(StockLoad(), file, true);
        const View b = Take(&native::CMapLowDetail_Load, file, true);
        Check(a.areas.size() == 4096 && a == b, "native, all 4096 tiles: every area's bounds, sphere and index count the same as Wow.exe's");
    }

    void NewerLayout()
    {
        const View a = Take(StockLoad(), ClientWdl(), false);
        const View b = Take(&native::CMapLowDetail_Load, NewerWdl(1001, 1002), false);
        Check(b.areaIndex == a.areaIndex && b.areas == a.areas && b.heights == a.heights && b.holes == a.holes,
              "native, a newer file (MLDD..MSSF before MAOF, MAOE around MAHO): the same areas as the client's file gives Wow.exe");
        Check(b.defs == a.defs && b.created == a.created && b.reads == a.reads,
              "native, far map objects from MLMD and MLMX: the same map objects as Wow.exe makes from MODF");
        Check(b.nameIds == std::vector<uint32_t>{1001, 1002} && b.mapObjDefCount == 0,
              "native: a far map object keeps its FileDataID as its name id, MODF's fields stay empty");

        const View c = Take(&native::CMapLowDetail_Load, NewerWdl(1001, 1002, 1003), false);
        const View d = Take(&native::CMapLowDetail_Load, NewerWdl(1001, 4040), false);
        Check(c.defs.size() == 2 && c.created == a.created, "native: a far map object whose file is not in the archives left out");
        Check(d.defs.size() == 1 && d.created.size() == 1, "native: a far map object no FileDataID table names left out");
    }

    void Damaged()
    {
        std::vector<uint8_t> file = NewerWdl(1001, 1002);
        const wxl::formats::Chunks chunks(file);
        wxl::formats::Chunk maof;
        chunks.Find(wxl::formats::Tag("MAOF"), maof);
        uint32_t* offsets = reinterpret_cast<uint32_t*>(file.data() + maof.offset + 8);
        offsets[5] = static_cast<uint32_t>(file.size()) + 100;   // past the end
        offsets[6] = static_cast<uint32_t>(maof.offset);          // a chunk that is not MARE
        offsets[7] = static_cast<uint32_t>(file.size()) - 4;      // a header cut short
        View v = Take(&native::CMapLowDetail_Load, file, false);
        Check(v.areas.size() == 4, "native: MAOF offsets past the end, onto another chunk or a cut header left out, the others read");

        std::vector<uint8_t> cut = NewerWdl(1001, 1002);
        cut.resize(cut.size() - 600);
        v = Take(&native::CMapLowDetail_Load, cut, false);
        Check(v.areas.size() == 3 && v.defs.size() == 2, "native: a file cut inside its last MARE: that area left out");

        std::vector<uint8_t> none;
        Put(none, "MVER", std::vector<uint32_t>{18});
        Put(none, "MLDD", std::vector<uint8_t>(36, 0));
        v = Take(&native::CMapLowDetail_Load, none, false);
        Check(v.areas.empty() && v.defs.empty(), "native: a file without MAOF: no areas, nothing read past it");
    }
}

#include "CleanroomWdlTest.inl"

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        Check(false, why.c_str());
        return test::Result();
    }
    Install();
    stock::Stub(off::CMapObj::WaitLoad, reinterpret_cast<const void*>(&WaitLoad));
    stock::Stub(off::CMapObj::IsGroupLoaded, reinterpret_cast<const void*>(&IsGroupLoaded));
    stock::Stub(off::CMapObj::ReadGroup, reinterpret_cast<const void*>(&ReadGroup));
    stock::Stub(off::CMapObj::WaitLoadGroup, reinterpret_cast<const void*>(&WaitLoadGroup));
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), "World\\Maps\\Test");
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Test");
    fake::g_files["World\\Maps\\Test\\listfile.csv"] = {};
    const char listfile[] = "1001;World/wmo/Test/Far_A.wmo\n1002;World/wmo/Test/Far_B.wmo\n1003;World/wmo/Test/Gone.wmo\n";
    fake::g_files["World\\Maps\\Test\\listfile.csv"].assign(listfile, listfile + sizeof listfile - 1);
    for (const char* name : kObjectNames)
        fake::g_files[name] = {};
    ClientLayout();
    EveryTile();
    NewerLayout();
    Damaged();
    CleanroomWdl();
    return test::Result();
}
