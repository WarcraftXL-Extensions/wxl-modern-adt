// SPDX-License-Identifier: GPL-3.0-or-later
// The natives' float results beside Wow.exe's own, bit for bit: a chunk's distance bucket, placements' bounds.

#include "HoleFixture.hpp"
#include "MapObjReference.hpp"
#include "StockImage.hpp"
#include "X87Fixture.hpp"
#include "bind/MapObjScale.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Natives.hpp"

#include "wxl/formats/Chunks.hpp"
#include "wxl/offsets/CFrustum.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldOcclusion.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/CWorldView.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace native = wxl_modern_adt::native;
    using namespace wxl_modern_adt::gen;
    using test::Chunk;
    using test::x87::Rng;
    using test::x87::Show;
    using test::x87::Steps;
    using test::x87::Tally;

    void Stubs(std::initializer_list<std::pair<uintptr_t, const void*>> list)
    {
        for (const auto& [at, to] : list)
            stock::Stub(at, to);
    }
    void Unstubs(std::initializer_list<uintptr_t> list)
    {
        for (uintptr_t at : list)
            stock::Unstub(at);
    }

    // --- a solid chunk's distance bucket (Wow.exe's own distance to the camera plane) ---

    Chunk g_chunk;
    C3Vector g_corner;

    uint32_t __fastcall FakeFrustumCull(void*, void*, const CAaBox*) { return 1; }
    uint32_t __cdecl FakeQueryVolumes(CAaSphere*) { return 0; }
    uint32_t __cdecl FakeQueryBuffer(CAaBox*, uint8_t) { return 0; }
    void __cdecl FakeCullDoodads(void*, uint8_t) {}
    int16_t __cdecl FakeFadeLevel(float) { return 0; }
    void __fastcall FakeRenderPrep(CMapChunk*, void*) {}
    void __fastcall FakeVertexPosition(CMapChunk*, void*, int32_t, C3Vector* out) { *out = g_corner; }

    template <class List>
    void Empty(List& list, ptrdiff_t linkOffset)
    {
        list.m_linkoffset = linkOffset;
        list.m_terminator.m_prevLink = &list.m_terminator;
        list.m_terminator.m_next =
            reinterpret_cast<decltype(list.m_terminator.m_next)>(reinterpret_cast<uintptr_t>(&list.m_terminator) | 1);
    }

    /// The distance bucket CullChunks links the chunk into, -1 for none.
    int BucketOf(void(__cdecl* fn)(CSortEntry*, uint32_t))
    {
        auto& table = *reinterpret_cast<CSortTable*>(off::CWorldScene::sortTable);
        const ptrdiff_t link = reinterpret_cast<uint8_t*>(&g_chunk.chunk.m_sortListLink) - reinterpret_cast<uint8_t*>(&g_chunk.chunk);
        for (CSortEntry& e : table.m_table)
            Empty(e.m_holedChunkList, link);
        static CSortEntry entry;
        std::memset(&entry, 0, sizeof entry);
        Empty(entry.m_mapChunkList, link);
        Empty(entry.m_holedChunkList, link);
        Empty(entry.m_occluderList, 0);
        TSLink_CMapChunk* tail = entry.m_mapChunkList.m_terminator.m_prevLink;
        g_chunk.chunk.m_sortListLink = {tail, tail->m_next};
        tail->m_next = &g_chunk.chunk;
        entry.m_mapChunkList.m_terminator.m_prevLink = &g_chunk.chunk.m_sortListLink;
        fn(&entry, 5);
        for (int k = 0; k < 64; ++k)
            if (table.m_table[k].m_holedChunkList.m_terminator.m_prevLink != &table.m_table[k].m_holedChunkList.m_terminator)
                return k;
        return -1;
    }

    void Culling()
    {
        const auto theirs = reinterpret_cast<void(__cdecl*)(CSortEntry*, uint32_t)>(off::CWorldScene::CullChunks);
        Stubs({{off::CFrustum::Cull, reinterpret_cast<const void*>(&FakeFrustumCull)},
               {off::CWorldOcclusion::QueryVolumes, reinterpret_cast<const void*>(&FakeQueryVolumes)},
               {off::CWorldOcclusion::QueryBuffer_78FDC0, reinterpret_cast<const void*>(&FakeQueryBuffer)},
               {off::CWorldScene::CullDoodadsExterior, reinterpret_cast<const void*>(&FakeCullDoodads)},
               {off::CWorldView::GetFadeLevelForDistance, reinterpret_cast<const void*>(&FakeFadeLevel)},
               {off::CMapChunk::RenderPrep, reinterpret_cast<const void*>(&FakeRenderPrep)},
               {off::CMapChunk::GetVertexPosition, reinterpret_cast<const void*>(&FakeVertexPosition)}});
        *reinterpret_cast<uint32_t*>(off::CWorld::enables) |= Enable_Culling;
        g_chunk.LowRes(0);
        g_chunk.chunk.m_renderChunk = nullptr;
        auto* plane = reinterpret_cast<float*>(off::CWorldScene::camPlaneXY);
        Rng rng{41};
        Tally tally{"CullChunks (distance bucket)"};
        for (int i = 0; i < 40000; ++i)
        {
            plane[0] = rng.Uniform(-1.0f, 1.0f);
            plane[1] = rng.Uniform(-1.0f, 1.0f);
            plane[2] = rng.Uniform(-0.2f, 0.2f);
            plane[3] = rng.Uniform(-500.0f, 500.0f);
            g_corner = {rng.Uniform(-17066.0f, 17066.0f), rng.Uniform(-17066.0f, 17066.0f), rng.Uniform(-500.0f, 500.0f)};
            // Most cases a few floats from a bucket's edge (distance x 0.03 whole), the others anywhere.
            if (i % 4 && std::fabs(plane[0]) > 0.05f)
            {
                const double target = rng.Int(0, 66) / static_cast<double>(0.029999999f);
                const double rest = g_corner.y * static_cast<double>(plane[1]) + g_corner.z * static_cast<double>(plane[2]) + plane[3];
                g_corner.x = Steps(static_cast<float>((target - rest) / plane[0]), rng.Int(-3, 3));
            }
            const int a = BucketOf(theirs), b = BucketOf(&native::CWorldScene_CullChunks);
            tally.Add(a == b, "corner " + Show(g_corner.x) + ", " + Show(g_corner.y) + ", " + Show(g_corner.z) + " plane " +
                                  Show(plane[0]) + ", " + Show(plane[1]) + ", " + Show(plane[2]) + ", " + Show(plane[3]) +
                                  ": Wow.exe bucket " + std::to_string(a) + ", native " + std::to_string(b));
        }
        tally.Report();
        Unstubs({off::CFrustum::Cull, off::CWorldOcclusion::QueryVolumes, off::CWorldOcclusion::QueryBuffer_78FDC0,
                 off::CWorldScene::CullDoodadsExterior, off::CWorldView::GetFadeLevelForDistance, off::CMapChunk::RenderPrep,
                 off::CMapChunk::GetVertexPosition});
    }

    // --- the global WMO of a map file (Wow.exe's own matrices) ---

    std::vector<uint8_t> g_wdt;
    size_t g_at;
    CMapObjDef g_objDef;
    CMapBaseObjLink g_link;

    int32_t __stdcall FakeOpen(const char*, void** file) { return g_at = 0, *file = &g_wdt, 1; }
    uint32_t __stdcall FakeSize(void*, uint32_t*) { return static_cast<uint32_t>(g_wdt.size()); }
    int32_t __stdcall FakeRead(void*, void* to, uint32_t size, uint32_t* read, void*, uint32_t)
    {
        const size_t n = std::min<size_t>(size, g_wdt.size() - g_at);
        std::memcpy(to, g_wdt.data() + g_at, n);
        g_at += n;
        if (read)
            *read = static_cast<uint32_t>(n);
        return n == size;
    }
    int32_t __stdcall FakeClose(void*) { return 1; }
    void __cdecl Nothing() {}
    void __cdecl NothingOne(uint32_t) {}
    CMapObjDef* __fastcall FakeHashPtr(void*, void*, uint32_t, const void*) { return nullptr; }
    void __fastcall FakeHashInsert(void*, void*, void*, uint32_t, const void*) {}
    CMapObjDef* __cdecl FakeAllocObjDef() { return std::memset(&g_objDef, 0, sizeof g_objDef), &g_objDef; }
    CMapBaseObjLink* __cdecl FakeAllocLink(void*) { return &g_link; }
    void __fastcall FakeLinkToTail(void*, void*, void*) {}
    void* __cdecl FakeObjCreate(char*) { return &g_objDef; }

    void Put(std::vector<uint8_t>& out, const char (&tag)[5], const void* data, size_t size)
    {
        const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(size)};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    }

    /// A map of no tiles and one global WMO.
    std::vector<uint8_t> Wdt(const SMMapObjDef& def)
    {
        static const std::vector<uint8_t> main(64 * 64 * 8, 0);
        const uint32_t version = 18, header[8] = {0x1};
        const char name[] = "World\\wmo\\Test\\Global.wmo";
        std::vector<uint8_t> out;
        Put(out, "MVER", &version, 4);
        Put(out, "MPHD", header, sizeof header);
        Put(out, "MAIN", main.data(), main.size());
        Put(out, "MWMO", name, sizeof name);
        Put(out, "MODF", &def, sizeof def);
        return out;
    }

    /// Generated extents: most a box of some size, some a few floats wide.
    CAaBox Extents(Rng& rng)
    {
        CAaBox box;
        box.b = {rng.Uniform(-500.0f, 500.0f), rng.Uniform(-500.0f, 500.0f), rng.Uniform(-500.0f, 500.0f)};
        const float size = rng.Int(0, 9) ? 400.0f : 0.002f;
        box.t = {box.b.x + rng.Uniform(0.0f, size), box.b.y + rng.Uniform(0.0f, size), box.b.z + rng.Uniform(0.0f, size)};
        return box;
    }

    /// The placement's position, bounds, sphere and matrices, as bytes.
    std::vector<uint8_t> PlacementOf(void(__cdecl* load)())
    {
        load();
        const auto* p = reinterpret_cast<const uint8_t*>(&g_objDef.m_position);
        return {p, reinterpret_cast<const uint8_t*>(&g_objDef.m_nameId)};
    }

    void StockLoad() { reinterpret_cast<void(__cdecl*)()>(off::CMap::LoadWdt)(); }

    void GlobalMapObject()
    {
        const uintptr_t linkToTail = off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail;
        Stubs({{off::SFileOpenFile, reinterpret_cast<const void*>(&FakeOpen)},
               {off::SFileGetFileSize, reinterpret_cast<const void*>(&FakeSize)},
               {off::SFileReadFile, reinterpret_cast<const void*>(&FakeRead)},
               {off::SFileCloseFile, reinterpret_cast<const void*>(&FakeClose)},
               {off::CMap::ValidateShaders, reinterpret_cast<const void*>(&Nothing)},
               {off::CMapRenderChunk::SetVertexFormat, reinterpret_cast<const void*>(&NothingOne)},
               {off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&FakeHashPtr)},
               {off::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert, reinterpret_cast<const void*>(&FakeHashInsert)},
               {off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&FakeAllocObjDef)},
               {off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&FakeAllocLink)},
               {linkToTail, reinterpret_cast<const void*>(&FakeLinkToTail)},
               {off::CMapObj::Create, reinterpret_cast<const void*>(&FakeObjCreate)}});
        std::strcpy(reinterpret_cast<char*>(off::CMap::wdtFilename), "World\\Maps\\Test\\Test.wdt");
        std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), "World\\Maps\\Test");
        std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Test");
        Rng rng{51};
        Tally tally{"LoadWdt (global WMO bounds, sphere, matrices)"};
        for (int i = 0; i < 4000; ++i)
        {
            SMMapObjDef def{};
            def.m_position = {rng.Uniform(0.0f, 34133.0f), rng.Uniform(-500.0f, 500.0f), rng.Uniform(0.0f, 34133.0f)};
            def.m_rotation = {rng.Uniform(-360.0f, 360.0f), rng.Uniform(-360.0f, 360.0f), rng.Uniform(-360.0f, 360.0f)};
            def.m_extents = Extents(rng);
            g_wdt = Wdt(def);
            const std::vector<uint8_t> a = PlacementOf(&StockLoad), b = PlacementOf(&native::CMap_LoadWdt);
            size_t at = 0;
            while (at + 4 <= a.size() && !std::memcmp(&a[at], &b[at], 4))
                at += 4;
            float x = 0, y = 0;
            if (at + 4 <= a.size())
                std::memcpy(&x, &a[at], 4), std::memcpy(&y, &b[at], 4);
            tally.Add(a == b, "rotation " + Show(def.m_rotation.x) + ", " + Show(def.m_rotation.y) + ", " + Show(def.m_rotation.z) +
                                  ", float " + std::to_string(at / 4) + " of the placement: Wow.exe " + Show(x) + ", native " + Show(y));
        }
        tally.Report();

        // A newer map file's global WMO with flag 0x4: placed as Wow.exe places it, the scale in its matrix and its word.
        SMMapObjDef scaled{};
        scaled.m_position = {17000.0f, 30.0f, 17100.0f};
        scaled.m_rotation = {0.0f, 45.0f, 0.0f};
        scaled.m_extents = Extents(rng);
        scaled.m_flags = 0x4;
        scaled.m_scale = 2048;
        g_wdt = Wdt(scaled);
        native::g_mapObjScale = true;
        // Wow.exe's placement with Wow.exe's own scale and scaled inverse in its matrix (the reference of a scaled one).
        PlacementOf(&StockLoad);
        const float before = wxl_modern_adt::bind::StoredMapObjScale(&g_objDef);
        reference::ScalePlacement(&g_objDef, 2.0f);
        const auto* placed = reinterpret_cast<const uint8_t*>(&g_objDef.m_position);
        const std::vector<uint8_t> theirs(placed, reinterpret_cast<const uint8_t*>(&g_objDef.m_nameId));
        const std::vector<uint8_t> ours = PlacementOf(&native::CMap_LoadWdt);
        const float kept = wxl_modern_adt::bind::StoredMapObjScale(&g_objDef);
        native::g_mapObjScale = false;
        test::Check(theirs == ours && before == 0.0f && kept == 2.0f,
                    "LoadWdt: a global WMO with flag 0x4 placed as Wow.exe places it scaled by 2 in its matrix, 2048 kept as 2 (Wow.exe: 0)");
        Unstubs({off::SFileOpenFile, off::SFileGetFileSize, off::SFileReadFile, off::SFileCloseFile, off::CMap::ValidateShaders,
                 off::CMapRenderChunk::SetVertexFormat, off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr,
                 off::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert, off::CMap::AllocMapObjDef, off::CMap::AllocBaseObjLink,
                 linkToTail, off::CMapObj::Create});
    }

    // --- a destructible building's proxy sphere ---

    CAaSphere g_proxy;
    int g_proxies;

    void __cdecl FakeFindOrCreateProxy(CDestructibleProxy* proxy) { g_proxy = proxy->m_sphere, ++g_proxies; }
    int32_t __cdecl FakeSysMsg(int32_t, uint32_t, const char*, ...) { return 0; }

    void DestructibleProxy()
    {
        using RefsFn = void(__fastcall*)(CMapChunk*, void*, CMapArea*, uint32_t*, uint32_t, uint32_t);
        const auto theirs = reinterpret_cast<RefsFn>(off::CMapChunk::CreateRefs);
        Stubs({{off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&FakeHashPtr)},
               {off::World::FindOrCreateDestructibleProxy, reinterpret_cast<const void*>(&FakeFindOrCreateProxy)},
               {off::SysMsgPrintf, reinterpret_cast<const void*>(&FakeSysMsg)}});
        static char names[] = "World\\wmo\\Test\\Building.wmo";
        static uint32_t nameOffsets[1] = {0};
        static SMMapObjDef def;
        static CMapArea area;
        area.m_mapObjDef = &def;
        area.m_mapObjDefCount = 1;
        area.m_wmoFileNames = names;
        area.m_wmoFilenamesOffsets = nameOffsets;
        Rng rng{61};
        Tally tally{"CreateRefs (destructible building sphere)"};
        for (int i = 0; i < 20000; ++i)
        {
            def = {};
            def.m_uniqueId = 0x5476ED;
            def.m_flags = 0x1;
            def.m_extents = Extents(rng);
            uint32_t refs[1] = {0};
            g_proxies = 0;
            theirs(&g_chunk.chunk, nullptr, &area, refs, 0, 1);
            const CAaSphere a = g_proxy;
            native::CMapChunk_CreateRefs(&g_chunk.chunk, nullptr, &area, refs, 0, 1);
            const CAaSphere b = g_proxy;
            tally.Add(g_proxies == 2 && !std::memcmp(&a, &b, sizeof a),
                      "extents from " + Show(def.m_extents.b.x) + ", " + Show(def.m_extents.b.y) + ", " + Show(def.m_extents.b.z) +
                          ": Wow.exe " + Show(a.c.x) + ", " + Show(a.c.y) + ", " + Show(a.c.z) + " r " + Show(a.r) + ", native " +
                          Show(b.c.x) + ", " + Show(b.c.y) + ", " + Show(b.c.z) + " r " + Show(b.r));
        }
        tally.Report();
        Unstubs({off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, off::World::FindOrCreateDestructibleProxy, off::SysMsgPrintf});
    }
}

void X87Culling() { Culling(); }

void X87Placements()
{
    GlobalMapObject();
    DestructibleProxy();
}
