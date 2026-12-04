// SPDX-License-Identifier: GPL-3.0-or-later
// A tile's map object placement beside Wow.exe's own: the client's records byte for byte, a newer record's scale in its
// matrix (Wow.exe's own scale and scaled inverse on Wow.exe's placement) and kept in its word.

#include "Check.hpp"
#include "MapObjReference.hpp"
#include "StockImage.hpp"
#include "X87Fixture.hpp"
#include "bind/LowDetail.hpp"
#include "bind/MapObjScale.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObjDef.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/TSHashTable.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    namespace bind = wxl_modern_adt::bind;
    using namespace wxl_modern_adt::gen;
    using test::Check;
    using test::x87::Rng;

    static_assert(sizeof(CMapObjDef) == 0x158);

    // One placement buffer for both functions, built by the client's own constructor (its lists point into it).
    alignas(16) uint8_t g_def[sizeof(CMapObjDef)];
    CMapObjDef* g_cached = nullptr;
    int g_creates = 0;

    CMapObjDef* __cdecl FakeAlloc()
    {
        std::memset(g_def, 0xCD, sizeof g_def);
        reinterpret_cast<void*(__fastcall*)(void*, void*)>(off::CMapObjDef::ctor)(g_def, nullptr);
        return reinterpret_cast<CMapObjDef*>(g_def);
    }
    CMapObjDef* __fastcall FakeHashPtr(void*, void*, uint32_t, const void*) { return g_cached; }
    void __fastcall FakeHashInsert(void*, void*, void*, uint32_t, const void*) {}
    void* __cdecl FakeCreate(char*) { return ++g_creates, reinterpret_cast<void*>(0x5A5A0000); }

    using Make = CMapObjDef*(__cdecl*)(char*, SMMapObjDef*, C3Vector*, bool);
    const Make kTheirs = reinterpret_cast<Make>(off::CMap::CreateMapObjDef_7BF460);

    std::vector<uint8_t> Placement(Make make, SMMapObjDef def, bool cached = false)
    {
        static char name[] = "World\\wmo\\Test\\Placed.wmo";
        C3Vector center = {17066.666f, 17066.666f, 0.0f};
        make(name, &def, &center, cached);
        return {g_def, g_def + sizeof g_def};
    }

    /// The first byte at which two placements differ, -1 when none.
    int FirstDiffer(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, size_t from = 0, size_t to = sizeof(CMapObjDef))
    {
        for (size_t i = from; i < to; ++i)
            if (a[i] != b[i])
                return static_cast<int>(i);
        return -1;
    }

    SMMapObjDef Generated(Rng& rng)
    {
        SMMapObjDef def{};
        def.m_nameId = static_cast<uint32_t>(rng.Int(0, 400));
        def.m_uniqueId = static_cast<uint32_t>(rng.Next());
        def.m_position = {rng.Uniform(0.0f, 34133.0f), rng.Uniform(-500.0f, 500.0f), rng.Uniform(0.0f, 34133.0f)};
        def.m_rotation = {rng.Uniform(-360.0f, 360.0f), rng.Uniform(-360.0f, 360.0f), rng.Uniform(-360.0f, 360.0f)};
        def.m_extents.b = {rng.Uniform(0.0f, 34133.0f), rng.Uniform(-500.0f, 500.0f), rng.Uniform(0.0f, 34133.0f)};
        const float size = rng.Int(0, 9) ? 400.0f : 0.002f;
        def.m_extents.t = {def.m_extents.b.x + rng.Uniform(0.0f, size), def.m_extents.b.y + rng.Uniform(0.0f, size),
                           def.m_extents.b.z + rng.Uniform(0.0f, size)};
        def.m_doodadSet = static_cast<uint16_t>(rng.Int(0, 8));
        def.m_nameSet = static_cast<uint16_t>(rng.Int(0, 3));
        return def;
    }

    /// The client's own records: flags 0-3, the last word padding (zero in its files, or anything): byte for byte.
    void ClientRecords()
    {
        Rng rng{71};
        int same = 0, cases = 0, firstAt = -1;
        for (int i = 0; i < 4000; ++i, ++cases)
        {
            SMMapObjDef def = Generated(rng);
            def.m_flags = static_cast<uint16_t>(rng.Int(0, 3));
            def.m_scale = i % 2 ? 0 : static_cast<uint16_t>(rng.Int(0, 65535));
            const auto a = Placement(kTheirs, def), b = Placement(&native::CMap_CreateMapObjDef, def);
            const int at = FirstDiffer(a, b);
            same += at < 0;
            if (at >= 0 && firstAt < 0)
                firstAt = at;
        }
        std::printf("     client records: %d cases, %d differ (first differing byte: %d)\n", cases, cases - same, firstAt);
        Check(same == cases, "client records (flags 0-3, any padding): the whole CMapObjDef equals Wow.exe's, bit for bit");
    }

    /// Every MODF record of the client's own tiles and map files (WXL_STOCK_MODF: the 64-byte records end to end).
    void StockFileRecords()
    {
        const char* path = std::getenv("WXL_STOCK_MODF");
        FILE* f = path && *path ? std::fopen(path, "rb") : nullptr;
        if (!f)
        {
            std::printf("     no WXL_STOCK_MODF: the client's own records not run\n");
            return;
        }
        std::vector<SMMapObjDef> defs;
        SMMapObjDef def;
        while (std::fread(&def, sizeof def, 1, f) == 1)
            defs.push_back(def);
        std::fclose(f);
        size_t same = 0, scaled = 0;
        for (const SMMapObjDef& d : defs)
        {
            same += FirstDiffer(Placement(kTheirs, d), Placement(&native::CMap_CreateMapObjDef, d)) < 0;
            scaled += (d.m_flags & bind::kMapObjHasScale) != 0;
        }
        std::printf("     the client's files: %zu records, %zu with flag 0x4, %zu equal\n", defs.size(), scaled, same);
        Check(!defs.empty() && same == defs.size(), "every MODF record of the client's own files: the CMapObjDef equals Wow.exe's");
    }

    /// Newer records (flag 0x4 and the FileDataID flag): Wow.exe's placement, and the scale in its word.
    void NewerRecords()
    {
        Rng rng{73};
        const uint16_t picked[] = {1024, 512, 768, 102, 10240, 2048, 1, 65535};
        int rest = 0, kept = 0, cases = 0;
        for (int i = 0; i < 4000; ++i, ++cases)
        {
            SMMapObjDef def = Generated(rng);
            def.m_flags = static_cast<uint16_t>(0x4 | 0x8 | (rng.Int(0, 1) ? 0x100 : 0) | (rng.Int(0, 3) ? 0 : 0x80));
            def.m_scale = i < 8 ? picked[i] : static_cast<uint16_t>(rng.Int(1, 65535));
            auto a = Placement(kTheirs, def);
            reference::ScalePlacement(reinterpret_cast<CMapObjDef*>(a.data()), static_cast<float>(def.m_scale) / 1024.0f);
            const auto b = Placement(&native::CMap_CreateMapObjDef, def);
            const size_t o = bind::kMapObjScaleOffset;
            rest += FirstDiffer(a, b, 0, o) < 0 && FirstDiffer(a, b, o + 4) < 0;
            float word, expected = static_cast<float>(def.m_scale) / 1024.0f;
            std::memcpy(&word, &b[o], 4);
            uint32_t theirs;
            std::memcpy(&theirs, &a[o], 4);
            kept += word == expected && theirs == 0 && bind::MapObjScale(b.data()) == expected;
        }
        std::printf("     newer records: %d cases, %d placed as Wow.exe scales, %d scales kept\n", cases, rest, kept);
        Check(rest == cases, "newer records: every byte but the scale word equals Wow.exe's placement with Wow.exe's own scale and scaled "
                             "inverse in its matrix (box and sphere the record's)");
        Check(kept == cases, "newer records: the word holds u16 / 1024 (1024 = 1.0, 512 = 0.5, 10240 = 10), Wow.exe's 0");
    }

    void Edges()
    {
        Rng rng{79};
        SMMapObjDef def = Generated(rng);
        def.m_flags = 0x4 | 0x8;
        def.m_scale = 0;
        auto b = Placement(&native::CMap_CreateMapObjDef, def);
        Check(bind::StoredMapObjScale(b.data()) == 0.0f && bind::MapObjScale(b.data()) == 1.0f,
              "flag 0x4 with a zero scale: nothing written, drawn at 1");

        def.m_flags = 0x8;
        def.m_scale = 2048;
        b = Placement(&native::CMap_CreateMapObjDef, def);
        Check(bind::StoredMapObjScale(b.data()) == 0.0f, "a u16 without flag 0x4 is padding: nothing written");

        native::g_mapObjScale = false;
        def.m_flags = 0x4 | 0x8;
        b = Placement(&native::CMap_CreateMapObjDef, def);
        Check(FirstDiffer(Placement(kTheirs, def), b) < 0, "setting off: the placement equals Wow.exe's, the word left 0");
        native::g_mapObjScale = true;

        // A placement made before (cached): returned as it is, nothing made, nothing written.
        auto first = Placement(&native::CMap_CreateMapObjDef, def);
        g_cached = reinterpret_cast<CMapObjDef*>(g_def);
        std::memset(&g_def[bind::kMapObjScaleOffset], 0, 4);
        const int creates = g_creates;
        static char name[] = "World\\wmo\\Test\\Placed.wmo";
        C3Vector center = {17066.666f, 17066.666f, 0.0f};
        CMapObjDef* got = native::CMap_CreateMapObjDef(name, &def, &center, true);
        g_cached = nullptr;
        Check(got == reinterpret_cast<CMapObjDef*>(g_def) && g_creates == creates && bind::StoredMapObjScale(g_def) == 0.0f,
              "a cached placement: the one made before, untouched");
    }

    /// A far map object (MLMD flag 0x4 and its u16 at +0x26) keeps its scale the same way.
    void FarObjects()
    {
        bind::FarMapObjectDef def{};
        def.m_nameId = 1001;
        def.m_uniqueId = 7;
        def.m_position = {17000.0f, 20.0f, 17100.0f};
        def.m_rotation = {0.0f, 90.0f, 0.0f};
        def.m_flags = 0x4 | 0x8;
        def.m_scale = 1536;
        bind::FarMapObjectBounds bounds{};
        bounds.m_box = {{-10.0f, -10.0f, 0.0f}, {10.0f, 10.0f, 20.0f}};
        bounds.m_radius = 17.0f;
        static char name[] = "World\\wmo\\Test\\Far.wmo";
        C3Vector center = {17066.666f, 17066.666f, 0.0f};
        native::CMap_CreateFarMapObjDef(name, &def, &bounds, &center, false);
        Check(bind::StoredMapObjScale(g_def) == 1.5f, "far map object with flag 0x4: 1536 kept as 1.5");
        def.m_flags = 0x8;
        native::CMap_CreateFarMapObjDef(name, &def, &bounds, &center, false);
        Check(bind::StoredMapObjScale(g_def) == 0.0f, "far map object without flag 0x4: nothing written");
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
    static CMapObjDef layout;
    Check(reinterpret_cast<uint8_t*>(&layout.unused_0108) - reinterpret_cast<uint8_t*>(&layout) == bind::kMapObjScaleOffset,
          "the scale word is the client's unused word at +0x108");
    stock::Stub(off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&FakeAlloc));
    stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&FakeHashPtr));
    stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert, reinterpret_cast<const void*>(&FakeHashInsert));
    stock::Stub(off::CMapObj::Create, reinterpret_cast<const void*>(&FakeCreate));
    native::g_mapObjScale = true;
    ClientRecords();
    StockFileRecords();
    NewerRecords();
    Edges();
    FarObjects();
    return test::Result();
}
