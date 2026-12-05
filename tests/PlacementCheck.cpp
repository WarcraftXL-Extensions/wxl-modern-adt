// SPDX-License-Identifier: GPL-3.0-or-later
// A map's map object placements end to end: every tile of a folder through the native split load and CreateRefs into
// one set of client placements (the uid hash shared, as with every tile loaded), each held to Wow.exe's own placement
// of its MODF record, each chunk's links to its own tile's MCRW; the low-detail file's far objects beside them.
//
//   WXL_CORPUS_DIR: one world/maps folder; WXL_LISTFILE: a name list for FileDataID names (the pack's own is read too).

#include "SplitHarness.hpp"
#include "WdlFixture.hpp"
#include "X87Fixture.hpp"
#include "MapObjReference.hpp"

#include "bind/LowDetail.hpp"
#include "bind/MapObjScale.hpp"
#include "bind/SplitArea.hpp"
#include "format/Walk.hpp"
#include "native/MapObjDefs.hpp"
#include "native/Originals.hpp"
#include "native/SplitReads.hpp"

#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapObjDef.hpp"
#include "wxl/offsets/TSHashTable.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    using namespace harness;
    using namespace wxl_modern_adt::format;
    using wxl::formats::Tag;
    namespace fs = std::filesystem;

    // --- the client's placement store, stood in for: allocation, the uid hash, map objects by name ---

    std::vector<CMapObjDef*> g_defs;
    std::map<uint32_t, CMapObjDef*> g_hash;
    std::map<uint32_t, uint32_t> g_inserts;
    std::map<const void*, std::string> g_ownerName;
    std::map<std::string, std::unique_ptr<uint8_t[]>> g_owners;
    uint32_t g_hashCallsOutsideTiles = 0;
    bool g_inTiles = false;

    CMapObjDef* __cdecl AllocMapObjDef()
    {
        auto* def = static_cast<CMapObjDef*>(std::calloc(1, sizeof(CMapObjDef)));
        reinterpret_cast<void*(__fastcall*)(void*, void*)>(off::CMapObjDef::ctor)(def, nullptr);
        g_defs.push_back(def);
        return def;
    }
    CMapObjDef* __fastcall HashPtr(void*, void*, uint32_t uid, const void*)
    {
        g_hashCallsOutsideTiles += g_inTiles ? 0 : 1;
        const auto it = g_hash.find(uid);
        return it == g_hash.end() ? nullptr : it->second;
    }
    void __fastcall HashInsert(void*, void*, CMapObjDef* def, uint32_t uid, const void*)
    {
        g_hashCallsOutsideTiles += g_inTiles ? 0 : 1;
        g_hash[uid] = def;
        ++g_inserts[uid];
    }
    CMapObj* __cdecl CreateMapObj(char* name)
    {
        std::string key(name);
        for (char& c : key)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c == '/' ? '\\' : c)));
        auto& owner = g_owners[key];
        if (!owner)
            owner.reset(new uint8_t[sizeof(CMapObj)]()), g_ownerName[owner.get()] = key;
        return reinterpret_cast<CMapObj*>(owner.get());
    }

    // --- the links a chunk's refs make: the placements they point at, in order ---

    std::vector<CMapObjDef*> g_chunkLinks;
    CMapBaseObjLink g_link;
    CMapBaseObjLink* __cdecl LinkFor(void* object)
    {
        g_chunkLinks.push_back(static_cast<CMapObjDef*>(object));
        std::memset(&g_link, 0, sizeof g_link);
        return &g_link;
    }
    void __fastcall LinkTail(void*, void*, void*) {}

    fake::Open g_present = {nullptr, 0};
    std::vector<uint8_t> g_empty;
    int32_t __stdcall OpenFile(const char* name, void** file)
    {
        if (fake::OpenFile(name, file))
            return 1;
        if (std::strstr(name, "listfile"))
            return 0;
        g_present = {&g_empty, 0};
        *file = &g_present;
        return 1;
    }
    int32_t __stdcall CloseFile(void* file) { return file == &g_present ? 1 : fake::CloseFile(file); }
    void* __stdcall Alloc(size_t size, const char*, int32_t, uint32_t) { return std::calloc(1, size); }

    // --- what the files say ---

    struct Record
    {
        std::string tile;
        SMMapObjDef def;
    };
    std::map<uint32_t, std::vector<Record>> g_records;   // uid -> every MODF entry of it, tile by tile
    uint64_t g_modf = 0, g_refs = 0, g_linksMade = 0, g_chunkErrors = 0, g_tiles = 0, g_spanning = 0;
    std::vector<std::string> g_examples;

    void Fail(std::string what)
    {
        if (g_examples.size() < 20)
            g_examples.push_back(std::move(what));
    }

    std::vector<uint8_t> ReadFile(const fs::path& path)
    {
        std::ifstream in(path, std::ios::binary);
        return in ? std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {}) : std::vector<uint8_t>{};
    }

    /// Each chunk's MCRW of an _obj0, by MCNK index.
    std::vector<std::vector<uint32_t>> MapObjRefs(std::span<const uint8_t> obj0)
    {
        std::vector<std::vector<uint32_t>> refs(256);
        Walk(FileKind::Obj0, obj0, [&](const Visit& v) {
            if (v.chunkIndex < 256 && v.scope == Scope::Mcnk && v.chunk.tag == Tag("MCRW")) {
                const auto r = v.chunk.Array<uint32_t>();
                refs[v.chunkIndex].assign(r.begin(), r.end());
            }
        });
        return refs;
    }

    std::span<const SMMapObjDef> Modf(std::span<const uint8_t> obj0)
    {
        for (const auto& c : wxl::formats::Chunks(obj0))
            if (c.tag == Tag("MODF"))
                return {reinterpret_cast<const SMMapObjDef*>(c.data.data()), c.Size() / sizeof(SMMapObjDef)};
        return {};
    }

    void Tile(const std::string& name, int32_t x, int32_t y, std::vector<uint8_t> files[3])
    {
        CMapArea* area = NewArea(x, y);
        const uint32_t sizes[3] = {static_cast<uint32_t>(files[0].size()), static_cast<uint32_t>(files[1].size()),
                                   static_cast<uint32_t>(files[2].size())};
        void* buffers[3] = {};
        for (int k = 0; k < 3; ++k)
            buffers[k] = fake::AllocBuffer(static_cast<int32_t>(sizes[k])), std::memcpy(buffers[k], files[k].data(), sizes[k]);
        area->m_fileBuffer = buffers[0];
        area->m_fileSize = static_cast<int32_t>(sizes[0]);
        bind::SplitArea* begun = bind::BeginSplit(area);
        for (int k = 0; k < 3; ++k)
            begun->files[k].buffer = buffers[k], begun->files[k].size = sizes[k];
        native::CMapArea_ProcessIffChunks(area, nullptr);
        const std::span<const uint8_t> obj0{static_cast<const uint8_t*>(buffers[2]), sizes[2]};
        const auto modf = Modf(obj0);
        const auto refs = MapObjRefs(obj0);
        ++g_tiles;
        g_modf += modf.size();
        if ((!modf.empty() && area->m_mapObjDef != modf.data()) || static_cast<size_t>(area->m_mapObjDefCount) != modf.size())
            Fail(name + ": the area's MODF is not this tile's _obj0 MODF (" + std::to_string(reinterpret_cast<uintptr_t>(area->m_mapObjDef)) + "/" + std::to_string(area->m_mapObjDefCount) + " vs " + std::to_string(reinterpret_cast<uintptr_t>(modf.data())) + "/" + std::to_string(modf.size()) + ")");
        std::set<uint32_t> tileUids;
        for (const SMMapObjDef& d : modf) {
            g_records[d.m_uniqueId].push_back({name, d});
            tileUids.insert(d.m_uniqueId);
        }
        const auto base = static_cast<const uint8_t*>(buffers[0]);
        for (uint32_t i = 0; i < 256; ++i) {
            static CMapChunk chunk;
            static CMapBaseObjLink parent;
            std::memset(&chunk, 0, sizeof chunk);
            parent.m_ref = area;
            chunk.m_parentLinkList.m_terminator.m_next = &parent;
            chunk.m_aIndex = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
            for (auto* list : {&chunk.m_doodadDefLinkList, &chunk.m_mapObjDefLinkList}) {
                list->m_linkoffset = offsetof(CMapBaseObjLink, m_refLink);
                list->m_terminator.m_prevLink = &list->m_terminator;
                list->m_terminator.m_next = reinterpret_cast<CMapBaseObjLink*>(reinterpret_cast<uintptr_t>(&list->m_terminator) | 1);
            }
            chunk.m_chunkInfoBeginPtr = const_cast<uint8_t*>(base + area->m_chunkInfo[i].m_offset);
            native::CMapChunk_ProcessIffChunks(&chunk, nullptr, true);
            // Doodads are not looked at here: their links are left out of the comparison.
            const uint32_t savedDoodads = static_cast<uint32_t>(g_chunkLinks.size());
            g_chunkLinks.clear();
            (void)savedDoodads;
            native::CMapChunk_CreateRefs(&chunk, nullptr, area, reinterpret_cast<uint32_t*>(chunk.m_mcrfPtr), 0, 0);
            // The map object links come first (CreateRefs makes them before the doodads'): the MCRW's count of them.
            const std::vector<uint32_t>& want = refs[i];
            g_refs += want.size();
            bool ok = g_chunkLinks.size() >= want.size();
            for (size_t k = 0; ok && k < want.size(); ++k) {
                ok = want[k] < modf.size();
                const uint32_t uid = ok ? modf[want[k]].m_uniqueId : 0;
                const auto it = g_hash.find(uid);
                ok = ok && it != g_hash.end() && it->second == g_chunkLinks[k];
            }
            g_linksMade += want.size();
            if (!ok) {
                ++g_chunkErrors;
                Fail(name + " chunk " + std::to_string(i) + ": its links are not its own MCRW's placements");
            }
        }
        // A uid this tile places that another tile placed first: one placement shared (the client's cache).
        for (uint32_t uid : tileUids)
            if (g_records[uid].size() > 1 && g_records[uid].front().tile != name)
                ++g_spanning;
        native::ReleaseTileParts(area);
        fake::FreeBuffer(buffers[0], 0);
        g_textures.erase(area);
        std::free(area);
    }

    // --- Wow.exe's own placement of a record, for the comparison ---

    alignas(16) uint8_t g_scratch[sizeof(CMapObjDef)];
    bool g_scratchMode = false;
    CMapObjDef* __cdecl AllocAny()
    {
        if (!g_scratchMode)
            return AllocMapObjDef();
        std::memset(g_scratch, 0xCD, sizeof g_scratch);
        reinterpret_cast<void*(__fastcall*)(void*, void*)>(off::CMapObjDef::ctor)(g_scratch, nullptr);
        return reinterpret_cast<CMapObjDef*>(g_scratch);
    }

    std::string NameOfRecord(const SMMapObjDef& d)
    {
        char name[bind::kNameSize];
        bind::NameOf(d.m_nameId, "wmo", name);
        std::string key(name);
        for (char& c : key)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c == '/' ? '\\' : c)));
        return key;
    }

    struct Diff
    {
        uint64_t compared = 0, same = 0, sameRecords = 0, owners = 0, scaled = 0, notOne = 0;
    };

    /// The client's own CreateMapObjDef behind its stand-in, for the native wrap: unstubbed for the call, stood in for
    /// again after (the stock kit gives no trampoline).
    CMapObjDef* __cdecl ClientCreateMapObjDef(char* fileName, SMMapObjDef* def, C3Vector* center, bool cached)
    {
        stock::Unstub(off::CMap::CreateMapObjDef_7BF460);
        CMapObjDef* made = reinterpret_cast<native::CreateMapObjDefFn>(off::CMap::CreateMapObjDef_7BF460)(fileName, def, center, cached);
        stock::Stub(off::CMap::CreateMapObjDef_7BF460, reinterpret_cast<const void*>(&native::CMap_CreateMapObjDef));
        return made;
    }

    /// Each placement against Wow.exe's own placement of its first record: position, box, sphere, matrices, ids, sets.
    Diff Compare()
    {
        Diff d;
        using Make = CMapObjDef*(__cdecl*)(char*, SMMapObjDef*, C3Vector*, bool);
        stock::Unstub(off::CMap::CreateMapObjDef_7BF460);
        const auto theirs = reinterpret_cast<Make>(off::CMap::CreateMapObjDef_7BF460);
        g_scratchMode = true;
        for (const auto& [uid, records] : g_records) {
            const auto made = g_hash.find(uid);
            if (made == g_hash.end()) {
                Fail("uid " + std::to_string(uid) + ": placed by " + records.front().tile + ", never made");
                continue;
            }
            ++d.compared;
            bool sameRecords = true;
            for (const Record& r : records)
                sameRecords = sameRecords && std::memcmp(&r.def, &records.front().def, sizeof r.def) == 0;
            d.sameRecords += sameRecords;
            if (!sameRecords)
                Fail("uid " + std::to_string(uid) + ": its MODF records differ between tiles");
            SMMapObjDef def = records.front().def;
            C3Vector center{17066.666f, 17066.666f, 0.0f};
            std::string name = NameOfRecord(def);
            CMapObjDef* want = theirs(name.data(), &def, &center, false);
            reference::ScalePlacement(want, bind::FileMapObjScale(def.m_flags, def.m_scale));
            const CMapObjDef* got = made->second;
            const auto* a = reinterpret_cast<const uint8_t*>(want);
            const auto* b = reinterpret_cast<const uint8_t*>(got);
            const bool same = std::memcmp(a + 0x3C, b + 0x3C, 0xF4 - 0x3C) == 0 && std::memcmp(a + 0x100, b + 0x100, 12) == 0;
            d.same += same;
            if (!same)
                Fail("uid " + std::to_string(uid) + ": its placement differs from Wow.exe's of its record");
            const bool owner = g_ownerName[got->m_owner] == name;
            d.owners += owner;
            if (!owner)
                Fail("uid " + std::to_string(uid) + ": map object " + g_ownerName[got->m_owner] + ", its record names " + name);
            const float scale = bind::FileMapObjScale(def.m_flags, def.m_scale);
            d.scaled += scale != 0.0f;
            d.notOne += scale != 0.0f && scale != 1.0f;
        }
        g_scratchMode = false;
        stock::Stub(off::CMap::CreateMapObjDef_7BF460, reinterpret_cast<const void*>(&native::CMap_CreateMapObjDef));
        return d;
    }
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const char* exe = stock::ExePath(argc, argv);
    const char* corpus = std::getenv("WXL_CORPUS_DIR");
    if (!exe || !corpus || !corpus[0]) {
        std::printf("no Wow.exe or no corpus (WXL_CORPUS_DIR: one world/maps folder): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
        return std::printf("FAIL %s\n", why.c_str()), 1;
    test::x87::WowExeFpu();
    fake::Install(nullptr);
    harness::Install();
    wdl::Install();
    native::g_mapObjScale = true;
    stock::Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
    stock::Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
    stock::Stub(off::SMemAlloc, reinterpret_cast<const void*>(&Alloc));
    stock::Stub(off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&AllocAny));
    stock::Stub(off::CMapObj::Create, reinterpret_cast<const void*>(&CreateMapObj));
    stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&HashPtr));
    stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert, reinterpret_cast<const void*>(&HashInsert));
    stock::Stub(off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&LinkFor));
    stock::Stub(off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail,
                reinterpret_cast<const void*>(&LinkTail));
    stock::Stub(off::CMap::CreateMapObjDef_7BF460, reinterpret_cast<const void*>(&native::CMap_CreateMapObjDef));
    native::g_original.createMapObjDef = &ClientCreateMapObjDef;

    // The maps folder's one map: its name lists (the pack's own, then a global one) for names by FileDataID.
    const fs::path maps(corpus);
    fs::path mapDir;
    for (const auto& e : fs::directory_iterator(maps))
        if (e.is_directory())
            mapDir = e.path();
    const std::string map = mapDir.filename().string();
    std::snprintf(reinterpret_cast<char*>(off::CMap::mapName), 256, "%s", map.c_str());
    fake::g_files["World\\Maps\\" + map + "\\listfile.csv"] = ReadFile(mapDir / "listfile.csv");
    if (const char* listfile = std::getenv("WXL_LISTFILE"); listfile && listfile[0])
        fake::g_files["listfile.csv"] = ReadFile(listfile);

    // Every tile with its _tex0 and _obj0, in name order; the obj1 far placements counted from the files.
    uint64_t obj1Files = 0, obj1Mlmd = 0, obj1Shared = 0;
    std::set<uint32_t> obj1Uids;
    std::vector<fs::path> roots;
    for (const auto& e : fs::directory_iterator(mapDir)) {
        const std::string f = e.path().filename().string();
        int x, y;
        char rest[16] = {};
        if (std::sscanf(f.c_str(), (map + "_%d_%d%15s").c_str(), &x, &y, rest) == 3 && std::string(rest) == ".adt")
            roots.push_back(e.path());
        if (f.size() > 9 && f.compare(f.size() - 9, 9, "_obj1.adt") == 0) {
            ++obj1Files;
            const std::vector<uint8_t> obj1 = ReadFile(e.path());
            for (const auto& c : wxl::formats::Chunks(obj1))
                if (c.tag == Tag("MLMD"))
                    for (size_t at = 0; at + 40 <= c.Size(); at += 40) {
                        uint32_t uid;
                        std::memcpy(&uid, c.data.data() + at + 4, 4);
                        ++obj1Mlmd, obj1Uids.insert(uid);
                    }
        }
    }
    std::sort(roots.begin(), roots.end());
    g_inTiles = true;
    for (const fs::path& root : roots) {
        std::string stem = root.string().substr(0, root.string().size() - 4);
        std::vector<uint8_t> files[3] = {ReadFile(root), ReadFile(stem + "_tex0.adt"), ReadFile(stem + "_obj0.adt")};
        int x = 0, y = 0;
        std::sscanf(root.filename().string().c_str(), (map + "_%d_%d").c_str(), &x, &y);
        Tile(root.filename().string(), x, y, files);
    }
    g_inTiles = false;
    for (uint32_t uid : obj1Uids)
        obj1Shared += g_records.count(uid);

    uint32_t twice = 0;
    for (const auto& [uid, n] : g_inserts)
        twice += n > 1;
    const size_t madeByTiles = g_defs.size();
    const Diff d = Compare();

    // The low-detail file's far objects: made apart from the uid hash, beside the near placement of the same uid.
    static CMapLowDetail low;
    wdl::Reset(low);
    const auto wdlBytes = ReadFile(mapDir / (map + ".wdl"));
    fake::g_files["World\\Maps\\" + map + "\\" + map + ".wdl"] = wdlBytes;
    const size_t defsBefore = g_defs.size();
    const uint32_t hashBefore = g_hashCallsOutsideTiles;
    native::CMapLowDetail_Load(&low, nullptr, ("World\\Maps\\" + map).c_str(), map.c_str());
    const size_t farMade = g_defs.size() - defsBefore;
    std::string farReport;
    for (uint32_t k = 0; k < low.m_mapObjDefList.m_count; ++k) {
        const CMapObjDef* far = low.m_mapObjDefList.m_data[k];
        uint32_t uid = 0;
        for (const auto& c : wxl::formats::Chunks(wdlBytes))
            if (c.tag == Tag("MLMD") && c.Size() >= 40 * (k + 1))
                std::memcpy(&uid, c.data.data() + 40 * k + 4, 4);
        const auto near = g_hash.find(uid);
        char line[512];
        if (near == g_hash.end())
            std::snprintf(line, sizeof line, "  far %u: uid %u %s, no near placement\n", k, uid, g_ownerName[far->m_owner].c_str());
        else {
            const CMapObjDef* n = near->second;
            std::snprintf(line, sizeof line,
                          "  far %u: uid %u %s; near %s: same def %s, position far (%.3f %.3f %.3f) near (%.3f %.3f %.3f), matrix %s, "
                          "box far (%.1f %.1f %.1f)-(%.1f %.1f %.1f) near (%.1f %.1f %.1f)-(%.1f %.1f %.1f)\n",
                          k, uid, g_ownerName[far->m_owner].c_str(), g_ownerName[n->m_owner].c_str(), far == n ? "yes" : "no",
                          far->m_position.x, far->m_position.y, far->m_position.z, n->m_position.x, n->m_position.y, n->m_position.z,
                          std::memcmp(&far->m_mat, &n->m_mat, sizeof n->m_mat) == 0 ? "the same" : "differs", far->m_bbox.b.x,
                          far->m_bbox.b.y, far->m_bbox.b.z, far->m_bbox.t.x, far->m_bbox.t.y, far->m_bbox.t.z, n->m_bbox.b.x, n->m_bbox.b.y,
                          n->m_bbox.b.z, n->m_bbox.t.x, n->m_bbox.t.y, n->m_bbox.t.z);
        }
        farReport += line;
    }

    // The map file: a global map object only on a map without terrain (MPHD 0x1).
    uint32_t mphd = 0, wdtModf = 0;
    const std::vector<uint8_t> wdt = ReadFile(mapDir / (map + ".wdt"));
    for (const auto& c : wxl::formats::Chunks(wdt)) {
        if (c.tag == Tag("MPHD") && c.Size() >= 4)
            std::memcpy(&mphd, c.data.data(), 4);
        wdtModf += c.tag == Tag("MODF") ? c.Size() / 64 : 0;
    }

    std::printf("%s: %llu tiles, %llu MODF records, %zu uids; %llu MCRW refs, %llu links\n", map.c_str(), (unsigned long long)g_tiles,
                (unsigned long long)g_modf, g_records.size(), (unsigned long long)g_refs, (unsigned long long)g_linksMade);
    std::printf("placements made by the tiles: %zu (uid hash inserts %zu, a uid inserted twice: %u); uids placed by more than one "
                "tile, shared: %llu\n",
                madeByTiles, g_inserts.size(), twice, (unsigned long long)g_spanning);
    std::printf("chunks whose links are not their own MCRW's placements: %llu\n", (unsigned long long)g_chunkErrors);
    std::printf("against Wow.exe's own placement of the record (scaled by Wow.exe's own scale and scaled inverse): %llu of %llu the same "
                "(position, box, sphere, matrices, ids, sets); "
                "records of a uid alike in every tile %llu; map object by its record's name %llu (%llu with a scale, %llu not "
                "1.0)\n",
                (unsigned long long)d.same, (unsigned long long)d.compared, (unsigned long long)d.sameRecords,
                (unsigned long long)d.owners, (unsigned long long)d.scaled, (unsigned long long)d.notOne);
    std::printf("low detail: %u far objects made (%zu allocations, %u uid hash calls), drawn by the horizon pass:\n%s",
                low.m_mapObjDefList.m_count, farMade, g_hashCallsOutsideTiles - hashBefore, farReport.c_str());
    std::printf("obj1: %llu files, %llu MLMD records (%zu uids, %llu also in obj0 MODF): never read\n", (unsigned long long)obj1Files,
                (unsigned long long)obj1Mlmd, obj1Uids.size(), (unsigned long long)obj1Shared);
    std::printf("WDT: MPHD 0x%X, %u MODF records (a global map object only under 0x1)\n", mphd, wdtModf);
    for (const std::string& e : g_examples)
        std::printf("ERROR %s\n", e.c_str());
    const bool ok = g_examples.empty() && twice == 0 && d.same == d.compared && d.owners == d.compared;
    std::printf("%s\n", ok ? "no placement differs from its record or is made twice" : "FAIL");
    return ok ? 0 : 1;
}
