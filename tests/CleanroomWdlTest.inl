// SPDX-License-Identifier: GPL-3.0-or-later
// The low-detail map file's load, native and Wow.exe's own (thiscall, by its address) on the same files and stand-ins:
// every field of the low-detail state, each area as stored (its pointers as offsets into the file buffer), the map
// objects made in order and each group call they cause. Then what the native load does differently, checked on its own.
// Included by WdlStockTest.cpp, after its helpers.

#include <cstddef>

namespace
{
    namespace cleanroom_wdl
    {
        /// One group call of a map object: W(ait), I(s loaded), R(ead), G(roup wait), with the object's name and group.
        struct GroupCall
        {
            char kind;
            std::string object;
            int32_t group;
            bool operator==(const GroupCall&) const = default;
        };
        inline std::vector<GroupCall> g_calls;

        std::string ObjectName(const CMapObj* obj)
        {
            for (const auto& [name, o] : g_objects)
                if (&o == obj)
                    return name;
            return "?";
        }
        void __fastcall RecordWaitLoad(CMapObj* obj, void*)
        {
            g_calls.push_back({'W', ObjectName(obj), -1});
            obj->m_isGroupLoaded = 1;
        }
        int32_t __fastcall RecordIsGroupLoaded(CMapObj* obj, void*, int32_t g)
        {
            g_calls.push_back({'I', ObjectName(obj), g});
            return g % 2;
        }
        void __fastcall RecordReadGroup(CMapObj* obj, void*, int32_t g) { g_calls.push_back({'R', ObjectName(obj), g}); }
        void __fastcall RecordWaitLoadGroup(CMapObj* obj, void*, int32_t g) { g_calls.push_back({'G', ObjectName(obj), g}); }

        void Swap(uintptr_t at, const void* with)
        {
            stock::Unstub(at);
            stock::Stub(at, with);
        }

        /// Everything a load leaves, as values: pointers into the file as offsets, others as they are.
        struct Full
        {
            std::vector<int64_t> at;   // m_data (0 or -1), m_mapObjNames, m_mapObjNameOffsets, m_mapObjDefs, m_areaOffsets
            uint32_t mapObjDefCount = 0, listCount = 0, listAlloc = 0, listChunk = 0;
            std::vector<uint32_t> areaIndex;
            std::vector<std::vector<uint8_t>> areas;
            std::vector<std::vector<uint8_t>> defs;
            std::vector<std::string> created;
            std::vector<GroupCall> calls;
            int allocs = 0;
            bool operator==(const Full&) const = default;
        };

        /// The load on `file` (absent when null), from a zeroed state, with `streaming` as CMap::s_isStreamingMode.
        Full Run(Load load, const std::vector<uint8_t>* file, int32_t streaming, CMapLowDetail** state = nullptr)
        {
            static CMapLowDetail d;
            Reset(d);
            const char* path = "World\\Maps\\Test\\Test.wdl";
            if (file)
                fake::g_files[path] = *file;
            else
                fake::g_files.erase(path);
            for (const char* name : kObjectNames)
                g_objects[name].m_isGroupLoaded = 0, g_objects[name].m_groupInfoCount = 3;
            *reinterpret_cast<int32_t*>(off::CMap::s_isStreamingMode) = streaming;
            g_calls.clear();
            g_allocs = 0;
            load(&d, nullptr, "World\\Maps\\Test", "Test");
            *reinterpret_cast<int32_t*>(off::CMap::s_isStreamingMode) = 0;
            if (state)
                *state = &d;

            Full v;
            auto rel = [&](const void* p) { return p ? static_cast<int64_t>(static_cast<const char*>(p) - d.m_data) : -1; };
            v.at = {d.m_data ? 0 : -1, rel(d.m_mapObjNames), rel(d.m_mapObjNameOffsets), rel(d.m_mapObjDefs), rel(d.m_areaOffsets)};
            v.mapObjDefCount = d.m_mapObjDefCount;
            v.listCount = d.m_mapObjDefList.m_count;
            v.listAlloc = d.m_mapObjDefList.m_alloc;
            v.listChunk = d.m_mapObjDefList.m_chunk;
            for (uint32_t i = 0; i < 4096; ++i)
                if (const CMapAreaLow* area = d.m_areas[i])
                {
                    CMapAreaLow fields = *area;
                    const int64_t heights = rel(area->m_heights), holes = rel(area->m_holes);
                    fields.m_heights = nullptr;
                    fields.m_holes = nullptr;
                    std::vector<uint8_t> bytes = Bytes(&fields, sizeof fields);
                    bytes.insert(bytes.end(), reinterpret_cast<const uint8_t*>(&heights), reinterpret_cast<const uint8_t*>(&heights) + 8);
                    bytes.insert(bytes.end(), reinterpret_cast<const uint8_t*>(&holes), reinterpret_cast<const uint8_t*>(&holes) + 8);
                    v.areaIndex.push_back(i);
                    v.areas.push_back(std::move(bytes));
                }
            for (uint32_t i = 0; i < d.m_mapObjDefList.m_count; ++i)
                v.defs.push_back(Bytes(d.m_mapObjDefList.m_data[i], sizeof(CMapObjDef)));
            v.created = g_created;
            v.calls = g_calls;
            v.allocs = g_allocs;
            return v;
        }

        /// A file of every tile: holes of any rows, every 7th tile without MAHO.
        std::vector<uint8_t> EveryTileAnyHoles()
        {
            std::vector<uint8_t> file;
            Put(file, "MVER", std::vector<uint32_t>{18});
            Put(file, "MAOF", std::vector<uint32_t>(4096, 0));
            const size_t maof = file.size() - 4 * 4096;
            uint32_t seed = 12345;
            for (uint32_t tile = 0; tile < 4096; ++tile)
            {
                const uint32_t at = static_cast<uint32_t>(file.size());
                std::memcpy(file.data() + maof + 4 * tile, &at, 4);
                Put(file, "MARE", Heights(tile * 7 + 3));
                if (tile % 7 == 0)
                    continue;
                std::vector<uint16_t> rows(16);
                for (uint16_t& row : rows)
                    seed = seed * 1664525u + 1013904223u, row = static_cast<uint16_t>(seed >> 16);
                Put(file, "MAHO", rows);
            }
            return file;
        }

        void SameAsClient()
        {
            const std::vector<uint8_t> client = ClientWdl();
            for (const int32_t streaming : {0, 1})
            {
                const Full a = Run(StockLoad(), &client, streaming);
                const Full b = Run(&native::CMapLowDetail_Load, &client, streaming);
                const bool groups = streaming ? a.calls.empty() : !a.calls.empty();
                Check(a.areas.size() == 4 && a.defs.size() == 2 && groups,
                      streaming ? "stock, the client's layout, streaming: 4 areas, 2 map objects, no group call"
                                : "stock, the client's layout: 4 areas, 2 map objects, their groups waited for and read");
                Check(a == b, streaming ? "native, the client's layout, streaming: Wow.exe's state, areas, map objects, no group call"
                                        : "native, the client's layout: Wow.exe's state (list room too), areas, map objects, each group call");
            }

            const std::vector<uint8_t> every = EveryTileAnyHoles();
            const Full a = Run(StockLoad(), &every, 0);
            const Full b = Run(&native::CMapLowDetail_Load, &every, 0);
            Check(a.areas.size() == 4096 && a == b, "native, 4096 tiles with any holes and some without MAHO: Wow.exe's areas");

            const Full absentA = Run(StockLoad(), nullptr, 0);
            CMapLowDetail* state = nullptr;
            const Full absentB = Run(&native::CMapLowDetail_Load, nullptr, 0, &state);
            static const CMapLowDetail zero{};
            Check(absentA == absentB && absentB.allocs == 0 && std::memcmp(state, &zero, sizeof zero) == 0,
                  "native, no .wdl: the state left as it was, nothing allocated, as Wow.exe");
        }

        /// The first chunk of a tag in a file, its data's offset (0 when absent).
        size_t DataOf(const std::vector<uint8_t>& file, const char (&tag)[5])
        {
            wxl::formats::Chunk chunk;
            return wxl::formats::Chunks(file).Find(wxl::formats::Tag(tag), chunk) ? chunk.offset + 8 : 0;
        }

        void OursOnly()
        {
            // MODF naming no MWID entry, or an MWID offset past MWMO: that object left out, the other made.
            std::vector<uint8_t> file = ClientWdl();
            const uint32_t pastMwid = 7;
            std::memcpy(file.data() + DataOf(file, "MODF") + 64 + offsetof(SMMapObjDef, m_nameId), &pastMwid, 4);
            Full v = Run(&native::CMapLowDetail_Load, &file, 0);
            Check(v.created == std::vector<std::string>{kObjectNames[0]} && v.listCount == 1 && v.mapObjDefCount == 2,
                  "native: a MODF naming no MWID entry left out, the list counting the made one alone");
            file = ClientWdl();
            const uint32_t pastMwmo = 100000;
            std::memcpy(file.data() + DataOf(file, "MWID") + 4, &pastMwmo, 4);
            v = Run(&native::CMapLowDetail_Load, &file, 0);
            Check(v.created == std::vector<std::string>{kObjectNames[0]} && v.listCount == 1,
                  "native: an MWID offset past MWMO left out, the other object made");

            // MAHO of fewer than 16 rows: no holes, every index.
            std::vector<uint8_t> shortHoles;
            Put(shortHoles, "MVER", std::vector<uint32_t>{18});
            Put(shortHoles, "MAOF", std::vector<uint32_t>(4096, 0));
            const uint32_t at = static_cast<uint32_t>(shortHoles.size());
            std::memcpy(shortHoles.data() + shortHoles.size() - 4 * 4096 + 4 * 65, &at, 4);
            Put(shortHoles, "MARE", Heights(65));
            Put(shortHoles, "MAHO", std::vector<uint16_t>(15, 0xFFFF));
            CMapLowDetail* state = nullptr;
            v = Run(&native::CMapLowDetail_Load, &shortHoles, 0, &state);
            const CMapAreaLow* area = state->m_areas[65];
            Check(v.areas.size() == 1 && area && !area->m_holes && area->m_indexCount == 3072 && area->m_index.x == 1 && area->m_index.y == 1,
                  "native: a MAHO shorter than 32 bytes gives no holes and all 3072 indices");

            // MLMD longer than MLMX: the records without bounds passed over, not counted as left out.
            std::vector<uint8_t> longer;
            Put(longer, "MVER", std::vector<uint32_t>{18});
            Put(longer, "MLMD", std::vector<bind::FarMapObjectDef>{FarDef(0, 1001), FarDef(1, 1002), FarDef(1, 1002)});
            Put(longer, "MLMX", std::vector<bind::FarMapObjectBounds>{FarBounds(0), FarBounds(1)});
            Put(longer, "MAOF", std::vector<uint32_t>(4096, 0));
            PutAreas(longer, longer.size() - 4 * 4096, true);
            v = Run(&native::CMapLowDetail_Load, &longer, 0);
            Check(v.defs.size() == 2 && v.listCount == 2 && v.created.size() == 2,
                  "native: MLMD past MLMX: as many far map objects as MLMX bounds");

            // A file without MWMO, MWID and MODF: the state's MODF fields kept.
            static char names[] = "kept";
            static uint32_t offsets[1] = {0};
            static SMMapObjDef defs[1] = {};
            CMapLowDetail& d = *state;
            Reset(d);
            d.m_mapObjNames = names, d.m_mapObjNameOffsets = offsets, d.m_mapObjDefs = defs;
            fake::g_files["World\\Maps\\Test\\Test.wdl"] = NewerWdl(1001, 1002);
            native::CMapLowDetail_Load(&d, nullptr, "World\\Maps\\Test", "Test");
            Check(d.m_mapObjNames == names && d.m_mapObjNameOffsets == offsets && d.m_mapObjDefs == defs && d.m_mapObjDefCount == 0 &&
                      d.m_areaOffsets && d.m_mapObjDefList.m_count == 2,
                  "native: a file without MWMO, MWID and MODF keeps the state's MODF fields, its far objects listed");
            d.m_mapObjNames = nullptr, d.m_mapObjNameOffsets = nullptr, d.m_mapObjDefs = nullptr;
        }
    }

    void CleanroomWdl()
    {
        using namespace cleanroom_wdl;
        Swap(off::CMapObj::WaitLoad, reinterpret_cast<const void*>(&RecordWaitLoad));
        Swap(off::CMapObj::IsGroupLoaded, reinterpret_cast<const void*>(&RecordIsGroupLoaded));
        Swap(off::CMapObj::ReadGroup, reinterpret_cast<const void*>(&RecordReadGroup));
        Swap(off::CMapObj::WaitLoadGroup, reinterpret_cast<const void*>(&RecordWaitLoadGroup));
        SameAsClient();
        OursOnly();
        Swap(off::CMapObj::WaitLoad, reinterpret_cast<const void*>(&WaitLoad));
        Swap(off::CMapObj::IsGroupLoaded, reinterpret_cast<const void*>(&IsGroupLoaded));
        Swap(off::CMapObj::ReadGroup, reinterpret_cast<const void*>(&ReadGroup));
        Swap(off::CMapObj::WaitLoadGroup, reinterpret_cast<const void*>(&WaitLoadGroup));
        for (const char* name : kObjectNames)
            g_objects[name].m_isGroupLoaded = 0, g_objects[name].m_groupInfoCount = 2;
    }
}
