// SPDX-License-Identifier: GPL-3.0-or-later
// The native terrain functions beside Wow.exe's own: the same on the client's own data, the limits lifted past it.

#include "Check.hpp"
#include "FakeNames.hpp"
#include "HolePatchFixture.hpp"
#include "StockImage.hpp"
#include "bind/FileNames.hpp"
#include "bind/LayerSide.hpp"
#include "bind/TileTable.hpp"
#include "client/Types.hpp"
#include "native/Natives.hpp"

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CMapObj.hpp"
#include "wxl/offsets/CMapRenderChunk.hpp"
#include "wxl/offsets/TSHashTable.hpp"
#include "wxl/offsets/TSList.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    using namespace wxl_modern_adt;
    using namespace wxl_modern_adt::client;
    using test::Check;

    // --- layers: CreateLayer stood in for (it reads the device), the same for both CreateLayers ---

    void __fastcall FakeCreateLayer(CMapRenderChunk* self, void*, CMapArea*, SMLayer* layer, int32_t checkDuplicate)
    {
        for (int k = 0; checkDuplicate && k < self->m_layersCount; ++k)
            if (self->m_layers[k].m_textureId == static_cast<int32_t>(layer->m_textureId))
                return;
        CMapRenderChunkLayer& made = self->m_layers[self->m_layersCount];
        made.m_textureId = static_cast<int32_t>(layer->m_textureId);
        made.m_layerIndex = self->m_layersCount++;
    }

    struct LayerCase
    {
        alignas(8) uint8_t room[sizeof(CMapRenderChunk) + 256];  // a render chunk, then a canary
        CMapChunk chunks[2];
        SMChunk headers[2];
        SMLayer layers[2][8];
        CMapBaseObjLink link;
        CMapArea area;
        CMapRenderChunk* render() { return reinterpret_cast<CMapRenderChunk*>(room); }
    };

    void Build(LayerCase& c, uint32_t first, uint32_t second, uint32_t sharedFrom)
    {
        std::memset(&c, 0, sizeof c);
        std::memset(c.room + sizeof(CMapRenderChunk), 0xA5, 256);
        c.link.m_ref = reinterpret_cast<CMapBaseObj*>(&c.area);
        const uint32_t counts[2] = {first, second};
        for (int i = 0; i < 2; ++i)
        {
            c.chunks[i].m_header = &c.headers[i];
            c.chunks[i].m_layers = c.layers[i];
            c.chunks[i].m_parentLinkList.m_terminator.m_next = &c.link;
            c.headers[i].m_nLayers = counts[i];
            for (uint32_t j = 0; j < 8; ++j)
                c.layers[i][j].m_textureId = i && j < sharedFrom ? j : 10 * i + j;
            if (counts[i])
                c.render()->m_mapChunks[i] = &c.chunks[i];
        }
    }

    bool CanaryIntact(const LayerCase& c)
    {
        for (int i = 0; i < 256; ++i)
            if (c.room[sizeof(CMapRenderChunk) + i] != 0xA5)
                return false;
        return true;
    }

    void Layers()
    {
        using Fn = void(__fastcall*)(CMapRenderChunk*, void*);
        const auto stockLayers = reinterpret_cast<Fn>(off::CMapRenderChunk::CreateLayers);
        auto& header = *reinterpret_cast<SMMapHeader*>(off::CMap::header);
        static LayerCase a, b;
        const struct { uint32_t first, second, shared, flags; const char* what; } same[] = {
            {3, 0, 0, 0, "CreateLayers, 3 layers: the same render chunk as Wow.exe's"},
            {2, 4, 2, 4, "CreateLayers, a big-alpha pair sharing 2 of 4: the same"},
            {4, 0, 0, 0, "CreateLayers, 4 layers: the same"},
        };
        for (const auto& s : same)
        {
            header.m_flags = s.flags;
            Build(a, s.first, s.second, s.shared);
            Build(b, s.first, s.second, s.shared);
            stockLayers(a.render(), nullptr);
            native::CMapRenderChunk_CreateLayers(b.render(), nullptr);
            // Each case's map chunks are its own: the two pointers to them are left out of the comparison.
            std::memset(a.render()->m_mapChunks, 0, sizeof a.render()->m_mapChunks);
            std::memset(b.render()->m_mapChunks, 0, sizeof b.render()->m_mapChunks);
            Check(std::memcmp(a.room, b.room, sizeof a.room) == 0 && !bind::FindExtraLayers(b.render()), s.what);
        }
        header.m_flags = 0;
        Build(a, 8, 0, 0);
        Build(b, 8, 0, 0);
        stockLayers(a.render(), nullptr);
        native::CMapRenderChunk_CreateLayers(b.render(), nullptr);
        Check(a.render()->m_layersCount == 8 && !CanaryIntact(a),
              "stock, 8 layers: 8 written into its 4 slots, past the render chunk (CullChunks then indexes past its 24 lists)");
        const bind::ExtraLayers* extra = bind::FindExtraLayers(b.render());
        Check(b.render()->m_layersCount == 4 && CanaryIntact(b) && extra && extra->count == 4 &&
                  extra->layer[0] == &b.layers[0][4] && extra->layer[3] == &b.layers[0][7],
              "native, 8 layers: 4 in the render chunk, 4 kept beside it, nothing written past it");
        Check(4 * b.render()->m_layersCount + 3 < 24, "native: CullChunks' list index stays inside its 24 lists");
        header.m_flags = 0x4;
        Build(b, 8, 8, 0);
        native::CMapRenderChunk_CreateLayers(b.render(), nullptr);
        extra = bind::FindExtraLayers(b.render());
        Check(b.render()->m_layersCount == 4 && extra && extra->count == 12 && bind::ExtraLayersDropped() == 0 && CanaryIntact(b),
              "native, a big-alpha pair of 8 + 8 layers: 4 in the render chunk, 12 kept, none dropped");
        Build(b, 8, 8, 8);
        native::CMapRenderChunk_CreateLayers(b.render(), nullptr);
        extra = bind::FindExtraLayers(b.render());
        Check(b.render()->m_layersCount == 4 && extra && extra->count == 4,
              "native, a pair whose second chunk shares all 8 textures: 4 + 4, nothing twice");
        bind::ReleaseAll();
        header.m_flags = 0;
    }

    // --- holes ---

    /// The client's CreateIndices: its count, then its indices.
    std::vector<uint16_t> Indices(CMapChunk& chunk)
    {
        using Fn = int16_t(__fastcall*)(CMapChunk*, void*, char*, int32_t);
        uint16_t indices[768] = {};
        const int16_t n = reinterpret_cast<Fn>(off::CMapChunk::CreateIndices)(&chunk, nullptr, reinterpret_cast<char*>(indices), 0);
        std::vector<uint16_t> out{static_cast<uint16_t>(n)};
        out.insert(out.end(), indices, indices + 768);
        return out;
    }

    void Holes()
    {
        SMChunk header{};
        CMapChunk chunk{};
        chunk.m_header = &header;
        bool same = test::PatchHoles(false);
        for (uint32_t holes = 0; holes < 0x10000 && same; holes += 0x111)
        {
            header.m_holes = static_cast<uint16_t>(holes);
            same = test::Patched([&] { return Indices(chunk); }) == Indices(chunk);
        }
        Check(same, "CreateIndices patched, without high-res holes: the same as Wow.exe's for 4x4 masks");
        header.m_flags = 0x10000;
        header.m_holes = 0;
        const uint8_t rows[8] = {0x01, 0, 0, 0x80, 0, 0, 0, 0xFF};
        std::memcpy(reinterpret_cast<uint8_t*>(&header) + 0x14, rows, sizeof rows);
        const std::vector<uint16_t> holed = test::Patched([&] { return Indices(chunk); });
        Check(holed[0] == (64 - 10) * 12, "CreateIndices patched, with 8x8 holes: 10 cells left out, each of its own");
    }

    // --- the map file ---

    std::map<std::string, std::vector<uint8_t>> g_files;
    struct Open { std::vector<uint8_t>* bytes; size_t at; };
    Open g_open[8];

    int32_t __stdcall FakeOpen(const char* name, void** file)
    {
        auto it = g_files.find(name);
        *file = nullptr;
        if (it == g_files.end())
            return 0;
        for (Open& o : g_open)
            if (!o.bytes)
                return o = {&it->second, 0}, *file = &o, 1;
        return 0;
    }
    uint32_t __stdcall FakeSize(void* file, uint32_t*) { return static_cast<uint32_t>(static_cast<Open*>(file)->bytes->size()); }
    int32_t __stdcall FakeRead(void* file, void* to, uint32_t size, uint32_t* read, void*, uint32_t)
    {
        Open& o = *static_cast<Open*>(file);
        const size_t n = std::min<size_t>(size, o.bytes->size() - o.at);
        std::memcpy(to, o.bytes->data() + o.at, n);
        o.at += n;
        if (read)
            *read = static_cast<uint32_t>(n);
        return n == size;
    }
    int32_t __stdcall FakeClose(void* file) { return static_cast<Open*>(file)->bytes = nullptr, 1; }
    void __cdecl Nothing() {}
    void __cdecl NothingOne(uint32_t) {}

    void Put(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<uint8_t>& data)
    {
        const uint32_t head[2] = {wxl::formats::Tag(tag), static_cast<uint32_t>(data.size())};
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(head), reinterpret_cast<const uint8_t*>(head) + 8);
        out.insert(out.end(), data.begin(), data.end());
    }

    std::vector<uint8_t> Wdt(uint32_t flags, bool maid)
    {
        std::vector<uint8_t> mphd(32, 0), main(64 * 64 * 8, 0), ids(64 * 64 * 32, 0);
        std::memcpy(mphd.data(), &flags, 4);
        for (uint32_t tile : {64 * 31 + 32, 64 * 32 + 32})
            main[tile * 8] = 1, ids[tile * 32] = static_cast<uint8_t>(tile);
        std::vector<uint8_t> out;
        Put(out, "MVER", {18, 0, 0, 0});
        Put(out, "MPHD", mphd);
        Put(out, "MAIN", main);
        if (maid)
            Put(out, "MAID", ids);
        return out;
    }

    struct MapState
    {
        uint32_t version, flags, tile31, tile32;
        bool operator==(const MapState&) const = default;
    };

    MapState LoadWith(void (*load)())
    {
        auto* areas = reinterpret_cast<SMAreaInfo*>(off::CMap::m_areaInfo);
        std::memset(areas, 0, 4096 * sizeof(SMAreaInfo));
        load();
        return {*reinterpret_cast<uint32_t*>(off::CMap::version), reinterpret_cast<SMMapHeader*>(off::CMap::header)->m_flags,
                areas[64 * 31 + 32].m_flags, areas[64 * 32 + 32].m_flags};
    }

    void StockLoad() { reinterpret_cast<void(__cdecl*)()>(off::CMap::LoadWdt)(); }

    void MapFile()
    {
        stock::Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&FakeOpen));
        stock::Stub(off::SFileGetFileSize, reinterpret_cast<const void*>(&FakeSize));
        stock::Stub(off::SFileReadFile, reinterpret_cast<const void*>(&FakeRead));
        stock::Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&FakeClose));
        bind::UseNames(fake_names::Table(g_files));
        stock::Stub(off::CMap::ValidateShaders, reinterpret_cast<const void*>(&Nothing));
        stock::Stub(off::CMapRenderChunk::SetVertexFormat, reinterpret_cast<const void*>(&NothingOne));
        std::strcpy(reinterpret_cast<char*>(off::CMap::wdtFilename), "World\\Maps\\Test\\Test.wdt");
        std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), "World\\Maps\\Test");
        std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Test");

        g_files = {{"World\\Maps\\Test\\Test.wdt", Wdt(0x2, false)}};
        Check(LoadWith(&StockLoad) == LoadWith(&native::CMap_LoadWdt), "LoadWdt, the client's own layout: the same map state");
        g_files = {{"World\\Maps\\Test\\Test.wdt", Wdt(0x80 | 0x200, true)}, {"World\\Maps\\Test\\Test_32_31.adt", {}}};
        const MapState stockState = LoadWith(&StockLoad);
        const MapState nativeState = LoadWith(&native::CMap_LoadWdt);
        Check(stockState.flags == 0x280 && stockState.tile32 == 1, "stock, a newer map: no big alpha, every tile kept");
        Check(nativeState.flags == (0x280 | 0x4) && nativeState.tile31 == 1 && nativeState.tile32 == 0,
              "native, a newer map: big alpha from 0x80, the tile without a root left out");
        const bind::TileFileIds* ids = bind::FileIdsOf(32, 31);
        Check(ids && ids->root == ((64 * 31 + 32) & 0xFF), "native: the tiles' FileDataIDs taken from MAID");
    }

    // --- names by FileDataID: the global WMO and the roots, named from the FileDataID tables ---

    CMapObjDef g_objDef;
    CMapBaseObjLink g_link;
    std::string g_created;
    int g_creates = 0;

    CMapObjDef* __fastcall FakeHashPtr(void*, void*, uint32_t, const void*) { return nullptr; }
    void __fastcall FakeHashInsert(void*, void*, void*, uint32_t, const void*) {}
    CMapObjDef* __cdecl FakeAllocObjDef() { return std::memset(&g_objDef, 0, sizeof g_objDef), &g_objDef; }
    CMapBaseObjLink* __cdecl FakeAllocLink(void*) { return &g_link; }
    void __fastcall FakeLinkToTail(void*, void*, void*) {}
    void* __cdecl FakeObjCreate(char* name) { return g_created = name, ++g_creates, &g_objDef; }

    /// A newer WDT with a global WMO named by FileDataID and three tiles whose roots MAID names.
    std::vector<uint8_t> WdtById(uint32_t wmoId)
    {
        std::vector<uint8_t> mphd(32, 0), main(64 * 64 * 8, 0), ids(64 * 64 * 32, 0), modf(sizeof(SMMapObjDef));
        const uint32_t flags = 0x1 | 0x200;
        std::memcpy(mphd.data(), &flags, 4);
        const struct { uint32_t tile, root; } tiles[] = {{64 * 31 + 32, 500}, {64 * 32 + 32, 501}, {64 * 31 + 33, 502}};
        for (const auto& t : tiles)
            main[t.tile * 8] = 1, std::memcpy(&ids[t.tile * 32], &t.root, 4);
        SMMapObjDef def{};
        def.m_nameId = wmoId;
        def.m_flags = 0x8;
        std::memcpy(modf.data(), &def, sizeof def);
        std::vector<uint8_t> out;
        Put(out, "MVER", {18, 0, 0, 0});
        Put(out, "MPHD", mphd);
        Put(out, "MAIN", main);
        Put(out, "MAID", ids);
        Put(out, "MODF", modf);
        return out;
    }

    std::vector<uint8_t> Text(const char* text) { return {text, text + std::strlen(text)}; }

    void NamesById()
    {
        stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&FakeHashPtr));
        stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Insert, reinterpret_cast<const void*>(&FakeHashInsert));
        stock::Stub(off::CMap::AllocMapObjDef, reinterpret_cast<const void*>(&FakeAllocObjDef));
        stock::Stub(off::CMap::AllocBaseObjLink, reinterpret_cast<const void*>(&FakeAllocLink));
        stock::Stub(off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail,
                    reinterpret_cast<const void*>(&FakeLinkToTail));
        stock::Stub(off::CMapObj::Create, reinterpret_cast<const void*>(&FakeObjCreate));
        std::strcpy(reinterpret_cast<char*>(off::CMap::wdtFilename), "World\\Maps\\Named\\Named.wdt");
        std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), "World\\Maps\\Named");
        std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Named");
        // 500 named by the table and there; 501 not named, its usual name there; 502 named, absent (its usual
        // name there: the check goes by the table's).
        g_files = {{"World\\Maps\\Named\\Named.wdt", WdtById(1234)},
                   {"World\\Maps\\Named\\listfile.csv",
                    Text("1234;World/WMO/Test/Named.wmo\n500;world/maps/named/named_32_31.adt\n502;world/maps/named/gone.adt\n")},
                   {"World\\WMO\\Test\\Named.wmo", {}},
                   {"world\\maps\\named\\named_32_31.adt", {}},
                   {"World\\Maps\\Named\\Named_32_32.adt", {}},
                   {"World\\Maps\\Named\\Named_33_31.adt", {}}};
        auto* areas = reinterpret_cast<SMAreaInfo*>(off::CMap::m_areaInfo);
        g_creates = 0;
        const MapState state = LoadWith(&native::CMap_LoadWdt);
        Check(g_creates == 1 && g_created == "World\\WMO\\Test\\Named.wmo",
              "native: a global WMO named by FileDataID created by the FileDataID tables' path");
        Check(state.tile31 == 1 && state.tile32 == 1 && areas[64 * 31 + 33].m_flags == 0,
              "native: roots checked by MAID's name from the FileDataID tables (else the usual one), the named one absent left out");
        char name[bind::kNameSize];
        Check(bind::HaveNames() && bind::NameOf(500, "adt", name) && std::strcmp(name, "world\\maps\\named\\named_32_31.adt") == 0 &&
                  !bind::NameOf(501, "adt", name) && std::strcmp(name, "fdid\\501.adt") == 0,
              "NameOf: the names of the FileDataID table, the fallback name else");
        bind::UseNames(nullptr);   // no table given and no service published (no core here)
        const bool fallback = !bind::HaveNames() && !bind::NameOf(500, "adt", name) && std::strcmp(name, "fdid\\500.adt") == 0;
        bind::UseNames(fake_names::Table(g_files));
        Check(fallback, "NameOf without the wxl.fdid service: the fallback name fdid\\<id>.<ext>, as without the FileDataID tables");

        std::strcpy(reinterpret_cast<char*>(off::CMap::wdtFilename), "World\\Maps\\Other\\Other.wdt");
        std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Other");
        g_files["World\\Maps\\Other\\Other.wdt"] = WdtById(9999);
        g_creates = 0;
        LoadWith(&native::CMap_LoadWdt);
        Check(g_creates == 0, "native: a global WMO no FileDataID table names left out");
        g_files["World\\Maps\\Other\\Other.wdt"] = WdtById(1234);
        g_files.erase("World\\WMO\\Test\\Named.wmo");
        LoadWith(&native::CMap_LoadWdt);
        Check(g_creates == 0, "native: a global WMO named but not in the archives left out (the other map's pack still names it)");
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
    stock::Stub(off::CMapRenderChunk::CreateLayer, reinterpret_cast<const void*>(&FakeCreateLayer));
    Layers();
    Holes();
    MapFile();
    NamesById();
    return test::Result();
}
