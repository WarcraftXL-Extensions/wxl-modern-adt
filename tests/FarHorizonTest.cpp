// SPDX-License-Identifier: GPL-3.0-or-later
// Far map objects on the horizon, on made-up tiles: the map's index (each placement once, the low-detail file's left
// to it), the objects listed in the client's own horizon list, those behind the map's occlusion heights hidden through
// Wow.exe's own clip buffer, roots without LOD levels left off, the 256-group bound, and the defs' lifetimes.

#include "Check.hpp"
#include "FakeClient.hpp"
#include "far/Records.hpp"
#include "client/Types.hpp"
#include "native/FarHorizon.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldOcclusion.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/FrameTime.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/formats/Chunks.hpp"

#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace
{
    using namespace wxl_modern_adt;
    using namespace wxl_modern_adt::client;
    namespace off = wxl::offsets;
    namespace dist = wxl_modern_adt::distance;
    using test::Check;
    using Bytes = std::vector<uint8_t>;

    // --- the client's map object defs and roots, stood in for ---
    uint8_t g_withLevels[64], g_without[64];
    int g_purged = 0;
    CMapObjDef* __cdecl AllocDef() { return static_cast<CMapObjDef*>(std::calloc(1, sizeof(CMapObjDef))); }
    CMapObj* __cdecl CreateRoot(char* name)
    {
        auto* root = static_cast<CMapObj*>(std::calloc(1, sizeof(CMapObj)));
        root->m_isGroupLoaded = 1;
        root->m_groupInfoCount = 100;
        root->m_header = reinterpret_cast<SMOHeader*>(std::strstr(name, "w1") ? g_without : g_withLevels);
        return root;
    }
    void __cdecl Purge(CMapObjDef* def)
    {
        if (!def->m_refCount)
            ++g_purged;
    }
    int32_t __cdecl NotCulled(const void*) { return 0; }
    uint32_t __cdecl NoVolume(const void*) { return 0; }

    void Put(Bytes& out, const char (&tag)[5], const void* data, size_t size)
    {
        const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(size)};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    }

    struct Far
    {
        uint32_t uniqueId, fdid;
        float x, top, radius;  ///< box from world x to x + 20, y -280..-250, z 0..top
    };

    /// A tile's _obj1 holding far map objects (MLMD, MLMX).
    Bytes Obj1(const std::vector<Far>& objects)
    {
        std::vector<dist::FarMapObjRecord> records;
        std::vector<dist::FarBounds> bounds;
        for (const Far& f : objects)
        {
            records.push_back({f.fdid, f.uniqueId, {16000.0f, 0.0f, 16000.0f}, {0, 0, 0}, 0x8, 0, 0, 0});
            bounds.push_back({{f.x, -280.0f, 0.0f, f.x + 20.0f, -250.0f, f.top}, f.radius});
        }
        Bytes out;
        const uint32_t version = 18;
        Put(out, "MVER", &version, 4);
        Put(out, "MLMD", records.data(), records.size() * sizeof(dist::FarMapObjRecord));
        Put(out, "MLMX", bounds.data(), bounds.size() * sizeof(dist::FarBounds));
        return out;
    }

    void Tile(uint32_t x, uint32_t y, const std::vector<Far>& objects)
    {
        reinterpret_cast<uint32_t*>(off::CMap::m_areaInfo)[2 * (64 * y + x)] = 1;
        fake::g_files["World\\Maps\\Far\\Far_" + std::to_string(x) + "_" + std::to_string(y) + "_obj1.adt"] = Obj1(objects);
    }

    /// The camera at (x, y, z) looking along +x; the clip buffer cleared, its matrix mapping a world point to
    /// (lateral, height, depth) from the camera, as the client's view does for its occlusion line.
    void Camera(float x, float y, float z)
    {
        const float camera[3] = {x, y, z}, dir[3] = {1, 0, 0};
        std::memcpy(reinterpret_cast<void*>(off::CWorldScene::s_camPos), camera, sizeof camera);
        std::memcpy(reinterpret_cast<void*>(off::CWorldScene::camVec), dir, sizeof dir);
        auto* buffer = reinterpret_cast<float*>(off::CWorldScene::s_clipBuffer);
        for (int i = 0; i < 384; ++i)
            buffer[i] = -1000000.0f;
        std::memset(reinterpret_cast<void*>(off::CWorldScene::s_clipBufferMask), 0, 384);
        C44Matrix m{};
        m.b0 = 1.0f, m.d0 = -y;
        m.c1 = 1.0f, m.d1 = -z;
        m.a2 = 1.0f, m.d2 = -x;
        m.d3 = 1.0f;
        std::memcpy(reinterpret_cast<void*>(off::CWorldScene::s_clipBufferMatrix), &m, sizeof m);
    }

    /// The client's horizon list emptied (as its draw leaves it), and the boxes' first x of the defs it holds.
    auto& HorizonList() { return *reinterpret_cast<TSList_CMapObjDef_TSGetExplicitLink_CMapObjDef*>(off::CWorldScene::sortTable + 0x2080); }
    void ClearList()
    {
        auto& list = HorizonList();
        list.m_linkoffset = 0x10C;  // CMapObjDef::m_horizonLink (client/Types.hpp)
        list.m_terminator.m_prevLink = &list.m_terminator;
        list.m_terminator.m_next = reinterpret_cast<CMapObjDef*>(reinterpret_cast<uintptr_t>(&list.m_terminator) | 1);
    }
    std::set<int> Listed()
    {
        std::set<int> out;
        auto& list = HorizonList();
        for (CMapObjDef* def = list.m_terminator.m_next; def && !(reinterpret_cast<uintptr_t>(def) & 1);
             def = reinterpret_cast<TSLink_CMapObjDef*>(reinterpret_cast<uint8_t*>(def) + list.m_linkoffset)->m_next)
            out.insert(static_cast<int>(def->m_bbox.b.x));
        return out;
    }

    void Cull()
    {
        ClearList();
        const C3Vector camera = *reinterpret_cast<const C3Vector*>(off::CWorldScene::s_camPos);
        native::HorizonCull(&camera);
    }
}

int main(int argc, char** argv)
{
    const char* exe = wxl::stock::ExePath(argc, argv);
    if (!exe)
        return std::printf("no Wow.exe (argument or WXL_WOW_EXE): skipped\n"), wxl::stock::kSkipped;
    std::string why;
    if (!wxl::stock::Map(exe, why))
        return Check(false, why.c_str()), test::Result();
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), "World\\Maps\\Far");
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Far");
    fake::Install(reinterpret_cast<const void*>(&native::CMapArea_AsyncCallback));
    using wxl::stock::Stub;
    Stub(off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&AllocDef));
    Stub(off::CMapObj::Create, reinterpret_cast<const void*>(&CreateRoot));
    Stub(off::CMap::PurgeMapObjDef, reinterpret_cast<const void*>(&Purge));
    Stub(off::CWorldScene::FrustumCull, reinterpret_cast<const void*>(&NotCulled));
    Stub(off::CWorldOcclusion::QueryVolumes, reinterpret_cast<const void*>(&NoVolume));
    const uint16_t levels[2] = {0x10, 3};
    std::memcpy(g_withLevels + 0x3C, levels, 4);
    *reinterpret_cast<uint32_t*>(off::CWorld::enables) |= 0x20;
    *reinterpret_cast<float*>(off::World::s_farClip) = 1000.0f;
    *reinterpret_cast<float*>(off::World::s_horizonFarClipScale) = 4.0f;
    *reinterpret_cast<float*>(off::FrameTime::s_tickTimeSec) = 0.1f;
    std::string listfile = "7001;world/far/w0.wmo\n7002;world/far/w1.wmo\n";
    fake::g_files["World\\Maps\\Far\\listfile.csv"].assign(listfile.begin(), listfile.end());
    fake::g_files["world\\far\\w0.wmo"] = {};
    fake::g_files["world\\far\\w1.wmo"] = {};

    // Camera in tile 32,32 (world x -266) looking +x; tile 30,32 (world x 533..1066) a ridge 100 high in the occlusion
    // heights; C before it, A low behind it, B and B2 tall behind it, D too small, G a root without levels, N inside the far
    // clip; A again in another tile, L placed by the low-detail file.
    Tile(32, 30, {{1, 7001, 1800, 50, 70}, {2, 7001, 1900, 600, 100}, {3, 7001, 900, 50, 45}, {4, 7001, 1500, 50, 10},
                  {5, 7002, 1400, 50, 60}, {6, 7001, 600, 50, 500}, {7, 7001, 1950, 600, 100}});
    Tile(32, 29, {{1, 7001, 1800, 50, 70}, {8, 7001, 1600, 600, 100}});
    native::g_horizon = {true, 0.03f, 512, true};
    native::NoteLowDetailPlacement(8);
    std::vector<int16_t> ridge(289, 0);
    for (int16_t& h : ridge)
        h = 100;
    Bytes occ;
    const uint32_t version = 18;
    struct Entry { uint16_t x, y; uint32_t offset, size; } entry = {32, 30, 0, 578};
    Put(occ, "MVER", &version, 4);
    Put(occ, "MAOI", &entry, sizeof entry);
    Put(occ, "MAOH", ridge.data(), 578);
    fake::g_files["World\\Maps\\Far\\Far_occ.wdt"] = occ;

    native::HorizonPrepare();
    const native::HorizonTally& t = native::HorizonCounts();
    Check(t.tiles == 2 && t.objects == 7 && t.repeated == 1 && t.lowDetail == 1 && t.occTiles == 1,
          "index: every tile's far map objects, each placement once, the low-detail file's left to it, the occlusion heights read");
    Camera(-266.0f, -266.0f, 10.0f);
    Cull();
    Check(Listed() == std::set<int>{900, 1900}, "horizon: the one before the ridge and the tall one behind it listed");
    Check(t.hiddenLast == 1 && t.withoutLevels == 1 && t.boundLast == 1 && t.made == 5,
          "horizon: the low one behind the ridge hidden, the root without levels left off, the third tall one past 256 groups");

    native::g_horizon.occlusion = false;
    native::HorizonMapEnd();
    native::NoteLowDetailPlacement(8);
    native::HorizonPrepare();
    Camera(-266.0f, -266.0f, 10.0f);
    Cull();
    Check(Listed() == std::set<int>{900, 1800} && t.occTiles == 0, "no occlusion heights: the low one listed too (then the bound)");

    *reinterpret_cast<float*>(off::FrameTime::s_tickTimeSec) = 6.0f;
    Camera(-266.0f, 8000.0f, 10.0f);
    Cull();
    Cull();
    const int purgedBefore = g_purged;
    Check(t.released == t.made && Listed().empty(), "lifetime: defs off the horizon for more than 10 s released");
    native::HorizonMapEnd();
    Check(native::HorizonCounts().objects == 0 && g_purged == purgedBefore, "lifetime: the map's end clears the index");
    return test::Result();
}
