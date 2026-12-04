// SPDX-License-Identifier: GPL-3.0-or-later
// A corpus' MODF records through Wow.exe's placement and the native one: the same placement (a scaled one with Wow.exe's own
// scale in its matrix), the scale in its word.

#pragma once

#include "X87Fixture.hpp"
#include "MapObjReference.hpp"
#include "bind/MapObjScale.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"

#include "StockImage.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapObjDef.hpp"

#include <cstdio>
#include <cstring>
#include <map>

namespace placement_corpus
{
    using namespace wxl_modern_adt::gen;
    namespace bind = wxl_modern_adt::bind;
    namespace native = wxl_modern_adt::native;
    namespace off = wxl::offsets;

    struct Totals
    {
        uint64_t records = 0, scaled = 0, notOne = 0, differ = 0, wrong = 0;
        std::map<uint16_t, uint64_t> values;   // u16 scale -> records, under flag 0x4
    };
    inline Totals g_totals;

    // One placement buffer, built by the client's own constructor (its lists point into it).
    alignas(16) inline uint8_t g_def[sizeof(CMapObjDef)];
    inline CMapObjDef* __cdecl Alloc()
    {
        std::memset(g_def, 0xCD, sizeof g_def);
        reinterpret_cast<void*(__fastcall*)(void*, void*)>(off::CMapObjDef::ctor)(g_def, nullptr);
        return reinterpret_cast<CMapObjDef*>(g_def);
    }
    inline void* __cdecl CreateMapObj(char*) { return nullptr; }

    /// Every MODF record of a tile, through both (Wow.exe's own entry stood in for while the tile is read: `stand`).
    inline void Tile(const CMapArea* area, const void* stand)
    {
        using Make = CMapObjDef*(__cdecl*)(char*, SMMapObjDef*, C3Vector*, bool);
        const auto theirs = reinterpret_cast<Make>(off::CMap::CreateMapObjDef_7BF460);
        static char name[] = "World\\wmo\\Corpus.wmo";
        static bool once = (test::x87::WowExeFpu(), wxl::stock::Stub(off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&Alloc)),
                            wxl::stock::Stub(off::CMapObj::Create, reinterpret_cast<const void*>(&CreateMapObj)), true);
        (void)once;
        native::g_mapObjScale = true;
        wxl::stock::Unstub(off::CMap::CreateMapObjDef_7BF460);
        uint8_t a[sizeof g_def];
        const size_t o = bind::kMapObjScaleOffset;
        for (int32_t i = 0; i < area->m_mapObjDefCount; ++i)
        {
            SMMapObjDef def = area->m_mapObjDef[i];
            C3Vector center = {17066.666f, 17066.666f, 0.0f};
            theirs(name, &def, &center, false);
            reference::ScalePlacement(reinterpret_cast<CMapObjDef*>(g_def), bind::FileMapObjScale(def.m_flags, def.m_scale));
            std::memcpy(a, g_def, sizeof a);
            native::CMap_CreateMapObjDef(name, &def, &center, false);
            Totals& t = g_totals;
            ++t.records;
            t.differ += std::memcmp(a, g_def, o) || std::memcmp(a + o + 4, g_def + o + 4, sizeof a - o - 4);
            const float expected = bind::FileMapObjScale(def.m_flags, def.m_scale);
            uint32_t before;
            std::memcpy(&before, a + o, 4);
            t.wrong += before != 0 || bind::StoredMapObjScale(g_def) != expected;
            if (def.m_flags & bind::kMapObjHasScale)
                ++t.scaled, ++t.values[def.m_scale], t.notOne += def.m_scale != 1024;
        }
        wxl::stock::Stub(off::CMap::CreateMapObjDef_7BF460, stand);
    }

    inline void Print()
    {
        const Totals& t = g_totals;
        std::printf("map object placements: %llu MODF records, %llu with flag 0x4 (%llu not 1.0, %zu distinct",
                    (unsigned long long)t.records, (unsigned long long)t.scaled, (unsigned long long)t.notOne, t.values.size());
        if (!t.values.empty())
            std::printf(", %.4f to %.4f", t.values.begin()->first / 1024.0, t.values.rbegin()->first / 1024.0);
        std::printf("); %llu placed otherwise than Wow.exe, %llu scale words wrong\n", (unsigned long long)t.differ,
                    (unsigned long long)t.wrong);
    }

    inline uint64_t Errors() { return g_totals.differ + g_totals.wrong; }
}
