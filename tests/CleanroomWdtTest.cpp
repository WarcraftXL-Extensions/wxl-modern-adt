// SPDX-License-Identifier: GPL-3.0-or-later
// The map file's load beside Wow.exe's own, both run on the same stand-ins (files, table, allocators, terrain set-up):
// the client's layout and its global map object give the same globals and placement bits; a newer map's differences
// (big alpha, absent roots, a global object by FileDataID, a scale) and the edge cases are checked on the native alone.

#include "Check.hpp"
#include "FakeNames.hpp"
#include "MapObjReference.hpp"
#include "StockImage.hpp"
#include "WdtFixture.hpp"
#include "X87Fixture.hpp"
#include "bind/FileNames.hpp"
#include "bind/TileTable.hpp"
#include "client/Types.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace bind = wxl_modern_adt::bind;
    using test::Check;
    using namespace wdt_fixture;   // off, native, the client's types, Rng, the stand-ins

    // --- the same as Wow.exe's ---

    void ClientLayout()
    {
        WdtParts w;
        Flag(w, 32, 31, 1), Flag(w, 32, 32, 1), Flag(w, 0, 0, 1), Flag(w, 63, 63, 1);
        bool same = true;
        for (uint32_t flags : {0x0u, 0x2u})
        {
            w.flags = flags;
            same &= SameAsStock(Wdt(w));
        }
        Check(same, "the client's layout, MPHD 0x0 and 0x2, no MAID: version, header, MAIN, vertex format the same as Wow.exe's");
        Load(&NativeLoad);
        const std::string read = "read " + std::to_string(Wdt(w).size());
        Check(g_events == Events({"open World\\Maps\\Test\\Test.wdt", "size", read.c_str(), "format 2", "validate", "close"}) &&
                  !g_oddArguments,
              "native: open, size, one read of the whole file (no count, no OVERLAPPED), format, shaders, close");
    }

    void GlobalObjects()
    {
        Rng rng{91};
        int cases = 0, same = 0;
        for (int i = 0; i < 2000; ++i, ++cases)
        {
            SMMapObjDef def{};
            def.m_nameId = static_cast<uint32_t>(rng.Int(0, 50));
            def.m_uniqueId = static_cast<uint32_t>(rng.Next());
            def.m_position = {rng.Uniform(0.0f, 34133.0f), rng.Uniform(-500.0f, 500.0f), rng.Uniform(0.0f, 34133.0f)};
            def.m_rotation = {rng.Uniform(-360.0f, 360.0f), rng.Uniform(-360.0f, 360.0f), rng.Uniform(-360.0f, 360.0f)};
            def.m_extents.b = {rng.Uniform(-500.0f, 500.0f), rng.Uniform(-500.0f, 500.0f), rng.Uniform(-500.0f, 500.0f)};
            const float size = rng.Int(0, 9) ? 400.0f : 0.002f;
            def.m_extents.t = {def.m_extents.b.x + rng.Uniform(0.0f, size), def.m_extents.b.y + rng.Uniform(0.0f, size),
                               def.m_extents.b.z + rng.Uniform(0.0f, size)};
            def.m_doodadSet = static_cast<uint16_t>(rng.Int(0, 8));
            def.m_nameSet = static_cast<uint16_t>(rng.Int(0, 3));
            def.m_flags = static_cast<uint16_t>(rng.Int(0, 3) | (i % 3 == 0 ? 0x4 : 0));
            // The scale: anything while MapObjectScale is off; 0 or 1024 (none, 1.0) while it is on.
            native::g_mapObjScale = i % 2 == 1;
            def.m_scale = native::g_mapObjScale ? (rng.Int(0, 1) ? 1024 : 0) : static_cast<uint16_t>(rng.Int(0, 65535));
            same += SameAsStock(Wdt(GlobalObject(def, rng.Int(0, 1) ? 0x1 : 0x3)));
        }
        native::g_mapObjScale = false;
        std::printf("     global map objects: %d cases, %d the same\n", cases, same);
        Check(same == cases, "a global WMO (any position, rotation -360 to 360, boxes down to thousandths, flag 0x4 unscaled): "
                             "globals, counter, bDungeon and placement bits the same as Wow.exe's");

        SMMapObjDef def{};
        def.m_position = {100.0f, 20.0f, 300.0f};
        def.m_rotation = {10.0f, 20.0f, 30.0f};
        g_files[kWdt] = Wdt(GlobalObject(def));
        Load(&NativeLoad);
        const std::string read = "read " + std::to_string(g_files[kWdt].size());
        Check(g_events == Events({"open World\\Maps\\Test\\Test.wdt", "size", read.c_str(), "ptr 4294967289", "alloc", "insert 4294967289",
                                  "create World\\wmo\\Test\\Global.wmo", "link new", "tail", "format 1", "validate", "close"}) &&
                  g_link.m_ref == nullptr && UniqueId() == -8 && Dungeon() == 1,
              "native, a global WMO: the counter's id looked up, made, inserted, created, linked at the tail (m_ref null)");

        g_hasCached = true;
        const bool cachedSame = SameAsStock(g_files[kWdt]);
        Load(&NativeLoad);
        g_hasCached = false;
        Check(cachedSame, "a global WMO already in the table: the same as Wow.exe's (that placement untouched)");
        Check(g_events == Events({"open World\\Maps\\Test\\Test.wdt", "size", read.c_str(), "ptr 4294967289", "link cached", "tail",
                                  "format 1", "validate", "close"}) &&
                  UniqueId() == -8 && Dungeon() == 1,
              "native, a placement in the table: nothing made, one more link, bDungeon set");
    }

    // --- what differs from Wow.exe's ---

    void NewerMaps()
    {
        g_files = {{"World\\Maps\\Test\\Test_32_31.adt", {}}};
        WdtParts w;
        Flag(w, 32, 31, 0x3, 0x1234), Flag(w, 32, 32, 0x3, 0x5678);
        for (uint32_t flags : {0x80u, 0x200u, 0x0u})
        {
            w.flags = flags;
            w.maid.clear();
            if (!flags)
            {
                w.maid.assign(64 * 64 * 32, 0);
                const uint32_t root = 777;
                std::memcpy(&w.maid[(31 * 64 + 32) * 32], &root, 4);
            }
            g_files[kWdt] = Wdt(w);
            const State a = Load(&StockLoad);
            const State b = Load(&NativeLoad);
            const SMAreaInfo* fileMain = reinterpret_cast<const SMAreaInfo*>(w.main.data());
            const std::string what = flags == 0x80 ? "MPHD 0x80" : flags == 0x200 ? "MPHD 0x200" : "MAID";
            Check(a.header.m_flags == flags && a.areas[31 * 64 + 32].m_flags == 3 && a.areas[32 * 64 + 32].m_flags == 3,
                  ("stock, " + what + ": no big alpha, every tile kept").c_str());
            const bool rest = std::equal(b.areas.begin(), b.areas.end(), fileMain, [&](const SMAreaInfo& x, const SMAreaInfo& y) {
                return &x == &b.areas[32 * 64 + 32] || !std::memcmp(&x, &y, sizeof x);
            });
            Check(b.header.m_flags == (flags == 0x80 ? 0x84u : flags) && b.areas[31 * 64 + 32].m_flags == 3 &&
                      b.areas[32 * 64 + 32].m_flags == 2 && b.areas[32 * 64 + 32].m_unused == 0x5678 && rest,
                  ("native, " + what + ": 0x4 only from 0x80, the rootless tile's bit 0x1 cleared, its other bits and m_unused "
                   "kept, every other tile as MAIN gives it").c_str());
        }
        const bind::TileFileIds* ids = bind::FileIdsOf(32, 31);
        Check(ids && ids->root == 777, "native: MAID kept for the tiles' names");
        // No FileDataID table names 777 here: its root is checked by the usual name.
        const auto root = std::find(g_events.begin(), g_events.end(), "open World\\Maps\\Test\\Test_32_31.adt");
        Check(root != g_events.end() && std::find(g_events.begin(), g_events.end(), "format 1") < root &&
                  g_events.back() == "close" && g_events[g_events.size() - 2] == "validate",
              "native: the roots checked after the vertex format, before the shaders and the close");
    }

    void GlobalObjectById()
    {
        g_files = {{"World\\WMO\\Test\\Named.wmo", {}}};
        const std::string csv = "1234;World/WMO/Test/Named.wmo\n4321;World/WMO/Test/Gone.wmo\n5555;World/" + std::string(260, 'x') + ".wmo\n";
        g_files["World\\Maps\\Test\\listfile.csv"].assign(csv.begin(), csv.end());
        bind::UseNames(fake_names::Table(g_files));
        SMMapObjDef def{};
        def.m_flags = 0x8;
        def.m_nameId = 1234;
        WdtParts w = GlobalObject(def);
        w.hasMwmo = false;
        g_files[kWdt] = Wdt(w);
        Load(&NativeLoad);
        const auto at = [](const char* e) { return std::find(g_events.begin(), g_events.end(), e) - g_events.begin(); };
        Check(at("create World\\WMO\\Test\\Named.wmo") < static_cast<ptrdiff_t>(g_events.size()) &&
                  at("open World\\WMO\\Test\\Named.wmo") + 1 == at("close") && at("close") < at("ptr 4294967289") &&
                  UniqueId() == -8 && Dungeon() == 1,
              "native, MODF 0x8 without MWMO: named by its FileDataID, its file opened and closed before the table");
        for (uint32_t id : {9999u, 4321u, 5555u})
        {
            def.m_nameId = id;
            w.modf = {def};
            g_files[kWdt] = Wdt(w);
            Load(&NativeLoad);
            const bool none = std::none_of(g_events.begin(), g_events.end(),
                                           [](const std::string& e) { return e.rfind("ptr", 0) == 0 || e.rfind("alloc", 0) == 0 || e == "fatal"; });
            Check(none && UniqueId() == -7 && Dungeon() == 0 && g_events.back() == "close",
                  ("native, MODF 0x8, FileDataID " + std::to_string(id) +
                   (id == 9999 ? " not named" : id == 4321 ? " named, not in the archives" : " named past 255 characters") +
                   ": left out, no fatal, the counter and bDungeon untouched").c_str());
        }
        g_files.erase("World\\Maps\\Test\\listfile.csv");
    }

    void Scaled()
    {
        native::g_mapObjScale = true;
        const uint16_t picked[] = {512, 768, 1536, 2048, 10240, 1, 1023, 1025, 65535};
        int same = 0, cases = 0;
        for (uint16_t u16 : picked)
        {
            SMMapObjDef def{};
            def.m_position = {17000.0f, 30.0f, 17100.0f};
            def.m_rotation = {12.5f, 45.0f, -7.0f};
            def.m_extents = {{-10.0f, -20.0f, -5.0f}, {10.0f, 20.0f, 35.0f}};
            def.m_flags = 0x4;
            def.m_scale = u16;
            g_files[kWdt] = Wdt(GlobalObject(def));
            State a = Load(&StockLoad);
            reference::ScalePlacement(reinterpret_cast<CMapObjDef*>(g_def), static_cast<float>(u16) / 1024.0f);
            const auto* from = reinterpret_cast<const uint8_t*>(&reinterpret_cast<CMapObjDef*>(g_def)->m_position);
            a.placement.assign(from, from + a.placement.size());
            same += Load(&NativeLoad).Same(a), ++cases;
        }
        native::g_mapObjScale = false;
        Check(same == cases, "MODF 0x4 under MapObjectScale: Wow.exe's placement then its own scale and scaled inverse");

        // The helpers on their own.
        native::g_mapObjScale = false;
        const bool settingOff = native::PlacementScale(0x4, 2048) == 0.0f;
        native::g_mapObjScale = true;
        Check(settingOff && native::PlacementScale(0x4, 2048) == 2.0f && native::PlacementScale(0x0, 2048) == 0.0f &&
                  native::PlacementScale(0x4, 0) == 0.0f,
              "PlacementScale: 0 with the setting off or without 0x4, u16 / 1024 else");
        native::g_mapObjScale = false;
        alignas(16) uint8_t before[sizeof(CMapObjDef)], after[sizeof(CMapObjDef)];
        for (uint8_t& b : before)
            b = 0x3C;
        std::memcpy(after, before, sizeof after);
        native::ScalePlacement(reinterpret_cast<CMapObjDef*>(after), 0.0f);
        native::ScalePlacement(reinterpret_cast<CMapObjDef*>(after), 1.0f);
        Check(!std::memcmp(before, after, sizeof after), "ScalePlacement with 0 or 1: nothing written");
    }

    // --- edge cases ---

    void Edges()
    {
        // Chunks out of the client's order, one it does not know between them: read by tag.
        WdtParts w;
        Flag(w, 10, 20, 1);
        w.flags = 0x2;
        const std::vector<uint8_t> ordered = Wdt(w);
        std::vector<uint8_t> shuffled;
        const uint32_t version = 18, header[8] = {0x2}, junk[3] = {1, 2, 3};
        Put(shuffled, "MAIN", w.main.data(), w.main.size());
        Put(shuffled, "MXYZ", junk, sizeof junk);
        Put(shuffled, "MPHD", header, sizeof header);
        Put(shuffled, "MVER", &version, 4);
        g_files[kWdt] = ordered;
        const State a = Load(&StockLoad);
        g_files[kWdt] = shuffled;
        Check(Load(&NativeLoad).Same(a), "native, chunks in another order with an unknown one between: Wow.exe's state of the ordered file");

        // Absent or short chunks: the globals untouched, or written over the chunk's length only.
        std::vector<uint8_t> partial;
        const uint32_t flagsOnly = 0x2, twoTiles[4] = {1, 0, 1, 0};
        Put(partial, "MPHD", &flagsOnly, 4);
        Put(partial, "MAIN", twoTiles, sizeof twoTiles);
        g_files[kWdt] = partial;
        const State s = Load(&NativeLoad);
        Reset();
        Check(s.version == 0xA5A5A5A5 && s.header.m_flags == 2 && !std::memcmp(&s.header.m_something, &Header().m_something, 28) &&
                  s.areas[0].m_flags == 1 && s.areas[0].m_unused == 0 && s.areas[1].m_flags == 1 &&
                  !std::memcmp(&s.areas[2], &Areas()[2], 4094 * sizeof(SMAreaInfo)),
              "native, no MVER, MPHD of 4 bytes, MAIN of 2 tiles: only those bytes written");

        // No 0x1: MWMO and MODF ignored.
        SMMapObjDef def{};
        def.m_position = {1.0f, 2.0f, 3.0f};
        g_files[kWdt] = Wdt(GlobalObject(def, 0x0));
        Load(&NativeLoad);
        Check(g_events.size() == 6 && UniqueId() == -7 && Dungeon() == 0, "native, MPHD without 0x1: no global object, the counter untouched");

        // Two records: the first placed. A long MWMO without its zero: 255 characters.
        SMMapObjDef second = def;
        second.m_position = {9.0f, 9.0f, 9.0f};
        w = GlobalObject(def);
        w.modf.push_back(second);
        w.mwmo = std::string(300, 'w'), w.mwmoBare = true;
        g_files[kWdt] = Wdt(w);
        Load(&NativeLoad);
        const CMapObjDef& placed = *reinterpret_cast<const CMapObjDef*>(g_def);
        Check(placed.m_position.x == -3.0f && placed.m_position.y == -1.0f && placed.m_position.z == 2.0f &&
                  std::count(g_events.begin(), g_events.end(), "create " + std::string(255, 'w')) == 1 &&
                  std::count(g_events.begin(), g_events.end(), std::string("alloc")) == 1,
              "native, two MODF records and a 300-byte MWMO without zero: the first placed at (-z, -x, y), named by 255 characters");

        // A record cut short: the rest read as zeros.
        def.m_extents = {{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}};
        def.m_doodadSet = 3;
        std::vector<uint8_t> cut;
        const uint32_t globalFlags[8] = {0x1};
        Put(cut, "MPHD", globalFlags, sizeof globalFlags);
        const char name[] = "a.wmo";
        Put(cut, "MWMO", name, sizeof name);
        Put(cut, "MODF", &def, 0x20);
        g_files[kWdt] = cut;
        Load(&NativeLoad);
        Check(placed.m_bbox.b.x == 0.0f && placed.m_bbox.t.z == 0.0f && placed.m_sphere.r == 0.0f && placed.m_doodadSet == 0 &&
                  placed.m_position.x == -3.0f,
              "native, MODF of 32 bytes: the record's rest (extents, sets) zero");

        // A file that does not open: the client's fatal error, nothing else.
        g_files.erase(kWdt);
        Load(&NativeLoad);
        Check(g_fatal == std::string("CMap::LoadWdt() failed %s\n|") + kWdt && g_events == Events({"open World\\Maps\\Test\\Test.wdt", "fatal"}),
              "native, no WDT: SErrDisplayAppFatal(\"CMap::LoadWdt() failed %s\\n\", the file's name), nothing read");
    }
}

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
    Check(test::x87::WowExeFpu(), "the FPU at Wow.exe's 53-bit precision");
    for (const auto& [at, to] : kStubs)
        stock::Stub(at, to);
    bind::UseNames(fake_names::Table(g_files));
    std::strcpy(reinterpret_cast<char*>(off::CMap::wdtFilename), kWdt);
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), "World\\Maps\\Test");
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Test");
    ClientLayout();
    GlobalObjects();
    NewerMaps();
    GlobalObjectById();
    Scaled();
    Edges();
    for (const auto& [at, to] : kStubs)
        stock::Unstub(at);
    return test::Result();
}
