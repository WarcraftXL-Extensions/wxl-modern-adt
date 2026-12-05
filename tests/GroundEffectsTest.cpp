// SPDX-License-Identifier: GPL-3.0-or-later
// A chunk's ground clutter beside Wow.exe's own: the client's chunks byte for byte (every doodad, its place, turn,
// size, normal and colour, and the statics), then what only the files of newer clients hold, and the doodad models.

#include "Check.hpp"
#include "GroundFixture.hpp"
#include "bind/DetailModels.hpp"
#include "bind/GroundEffects.hpp"

#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CDetailDoodadData.hpp"
#include "wxl/offsets/CDetailDoodad.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/S.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>

namespace
{
    using namespace ground;
    using test::Check;
    namespace native = wxl_modern_adt::native;
    namespace bind = wxl_modern_adt::bind;

    Tables g_tables;

    /// The statics both functions build and read (planes and colour gradients of every cell's triangles).
    std::vector<uint8_t> Statics()
    {
        std::vector<uint8_t> out;
        for (auto [at, size] : {std::pair{off::CMapChunk::s_planes, 256u * 16}, {off::CMapChunk::s_colorBase, 256u * 12},
                                {off::CMapChunk::s_colorEdgeA, 256u * 12}, {off::CMapChunk::s_colorEdgeB, 256u * 12},
                                {off::CMapChunk::s_cells, 256u * 8}, {off::CMapChunk::s_detailStaticsBuilt, 4u}})
            out.insert(out.end(), reinterpret_cast<const uint8_t*>(at), reinterpret_cast<const uint8_t*>(at) + size);
        return out;
    }

    /// Random chunks of the client's own layout: the native's doodads and statics are Wow.exe's, bit for bit.
    void StockChunks()
    {
        std::mt19937 rng(1234);
        const uint32_t densities[] = {16, 64, 100, 256};
        uint32_t same = 0, statics = 0, cases = 0, adds = 0, firstBad = ~0u;
        for (uint32_t c = 0; c < 2000; ++c)
        {
            Chunk ch;
            ch.Make(rng, c % 5, c % 3 != 0, c % 4 != 1);
            Density(densities[c % 4]);
            const std::vector<Add> wow = Run(StockCreate(), ch.chunk);
            const std::vector<uint8_t> wowStatics = Statics();
            const std::vector<Add> ours = Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
            ++cases, adds += static_cast<uint32_t>(wow.size());
            same += wow == ours;
            statics += wowStatics == Statics();
            if (wow != ours && firstBad == ~0u)
                firstBad = c;
        }
        std::printf("     %u chunks, %u doodads; the same: %u (doodads), %u (statics); first that differs: %d\n", cases, adds,
                    same, statics, static_cast<int>(firstBad));
        Check(same == cases && adds > 10000, "client's chunks: every detail doodad the native makes is Wow.exe's, bit for bit");
        Check(statics == cases, "client's chunks: the planes, colour gradients, cells and their guard as Wow.exe leaves them");
    }

    uint32_t CellOf(const Add& a) { return a.tri / 4; }

    /// 8x8 holes (flag 0x10000) where the file keeps them; the client's 4x4 mask without the Holes setting.
    void Holes()
    {
        // The chunk comes from a seed; a seed whose random layers plant nothing says nothing about holes (the standard
        // libraries' distributions differ), so the first seed that plants is taken.
        std::mt19937 rng(77);
        Density(64);
        Chunk ch;
        const uint64_t bits = 0x0100240018FF0081ull;
        for (uint32_t seed = 77; seed < 277; ++seed)
        {
            rng.seed(seed);
            ch.Make(rng, 4, true, false);
            ch.Header().m_predTex = 0;
            ch.Header().m_flags = 0x10000;
            ch.Header().m_holes = 0x0021;
            std::memcpy(reinterpret_cast<uint8_t*>(&ch.Header()) + 0x14, &bits, 8);
            native::g_groundEffects.holes = false;
            if (!Run(StockCreate(), ch.chunk).empty())
                break;
        }
        native::g_groundEffects.holes = false;
        const bool client = Run(StockCreate(), ch.chunk) == Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
        native::g_groundEffects.holes = true;
        const std::vector<Add> ours = Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
        bool none = !ours.empty();
        for (const Add& a : ours)
            none &= !(bits >> CellOf(a) & 1);
        Check(client, "holes setting off: the client's 4x4 mask, as Wow.exe reads it");
        Check(none, "8x8 holes: no detail doodad in a holed cell, the others planted");
        // A high-res mask that is the 4x4 one cell for cell gives Wow.exe's clutter of that 4x4 mask.
        uint64_t folded = 0;
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                folded |= uint64_t((0x0021 >> (4 * (row / 2) + col / 2)) & 1) << (8 * row + col);
        std::memcpy(reinterpret_cast<uint8_t*>(&ch.Header()) + 0x14, &folded, 8);
        const std::vector<Add> high = Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
        ch.Header().m_flags = 0;
        Check(high == Run(StockCreate(), ch.chunk), "8x8 holes equal to a 4x4 mask: Wow.exe's clutter of that mask");
    }

    /// A cell naming a layer the chunk lacks plants nothing; a table's weights past 16 fill the slots in proportion.
    void Bounds()
    {
        std::mt19937 rng(5);
        Density(64);
        Chunk ch;
        ch.Make(rng, 2, false, false);
        ch.Header().m_predTex = 0, ch.Header().m_holes = 0;
        for (int row = 0; row < 8; ++row)
        {
            const uint16_t bits = row < 4 ? 0x5555 : 0xFFFF;   // layer 1, then layer 3 the chunk lacks
            std::memcpy(ch.Header().m_lowQualityTextureMap + 2 * row, &bits, 2);
        }
        ch.layers[1].m_offectId = 101, ch.layers[3].m_offectId = 104;
        const std::vector<Add> ours = Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
        bool inside = !ours.empty();
        for (const Add& a : ours)
            inside &= CellOf(a) < 32;
        Check(inside, "layer past the chunk's count: its cells plant nothing (the client reads past its layers)");
        ch.layers[3].m_offectId = 0;
        Check(Run(StockCreate(), ch.chunk) == Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk),
              "layer past the count with no effect behind it: Wow.exe's clutter");

        GroundEffectTextureRec& e = g_tables.effects[1];
        const GroundEffectTextureRec kept = e;
        const int32_t ids[4] = {1, 2, 4, 5};
        for (int j = 0; j < 4; ++j)
            e.m_doodadID[j] = ids[j], e.m_doodadWeight[j] = 25;
        e.m_density = 24;
        std::map<uint32_t, uint32_t> ourCount, wowCount;
        for (const Add& a : Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk))
            ++ourCount[a.id];
        for (const Add& a : Run(StockCreate(), ch.chunk))
            ++wowCount[a.id];
        const uint32_t total = ourCount[1] + ourCount[2] + ourCount[4] + ourCount[5];
        std::printf("     weights 25/25/25/25: native %u/%u/%u/%u, Wow.exe %zu doodad kind(s)\n", ourCount[1], ourCount[2],
                    ourCount[4], ourCount[5], wowCount.size());
        Check(total && ourCount.size() == 4 && ourCount[1] * 8 > total && ourCount[5] * 8 > total,
              "weights out of 100: the four doodads share the cell's slots (the client's ring keeps the last one only)");
        // The client's own row of four weights of 25, all one doodad: the same slots either way.
        for (int j = 0; j < 4; ++j)
            e.m_doodadID[j] = 4;
        Check(Run(StockCreate(), ch.chunk) == Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk),
              "weights out of 100 on one doodad (the client's own row 73127): Wow.exe's clutter");
        e = kept;
    }

    /// A split tile: its layer count from _tex0, layers past four by MPTX's bits, no-doodad cells from MCDD.
    void Split()
    {
        std::mt19937 rng(9);
        Density(256);
        const Tables saved = g_tables;
        for (int k = 0; k < 8; ++k)
            for (int j = 0; j < 4; ++j)
                g_tables.effects[k].m_doodadID[j] = 1 + k, g_tables.effects[k].m_doodadWeight[j] = 1;
        Chunk ch;
        ch.Make(rng, 0, false, false);
        ch.Header().m_predTex = 0, ch.Header().m_holes = 0;
        uint16_t high[8];
        for (int k = 0; k < 8; ++k)
            ch.layers[k].m_offectId = 100 + k, high[k] = static_cast<uint16_t>(rng());
        for (int row = 0; row < 8; ++row)
        {
            const uint16_t low = static_cast<uint16_t>(rng());
            std::memcpy(ch.Header().m_lowQualityTextureMap + 2 * row, &low, 2);
        }
        ch.Sub("MPTX", high, 16);
        const uint8_t noDoodads[8] = {0x81, 0, 0, 0x18, 0, 0, 0, 0xFF};
        ch.Sub("MCDD", noDoodads, 8);
        SplitOne one;
        one.Attach(ch.chunk, 8);
        const std::vector<Add> ours = Run(&native::CMapChunk_CreateDetailDoodads, ch.chunk);
        bool layered = !ours.empty(), past = false, cleared = true;
        for (const Add& a : ours)
        {
            const uint32_t cell = CellOf(a);
            const uint32_t layer = bind::PredominantLayer(&ch.chunk, high, static_cast<int>(cell / 8), static_cast<int>(cell % 8));
            layered &= a.id == 1 + layer;
            past |= layer >= 4;
            cleared &= !(noDoodads[cell / 8] >> (cell % 8) & 1);
        }
        Check(layered && past, "split tile: each cell's doodads from its layer of eight (the 2-bit map and MPTX's high bits)");
        Check(cleared, "split tile: no doodad in a cell MCDD marks");
        Check(bind::ExtraLayerBits(&ch.chunk) == reinterpret_cast<const uint16_t*>(ch.mcnk + 8 + 128 + 8) &&
              bind::NoDoodadCells(&ch.chunk) == ch.mcnk + 8 + 128 + 24 + 8, "split tile: MPTX and MCDD read where the root keeps them");
        g_tables = saved;
        g_tables.Install();
    }

    // --- the doodads' models ---

    std::set<std::string> g_present;
    std::string g_created;
    int32_t __stdcall OpenFile(const char* name, void** file)
    {
        std::string key(name);
        for (char& c : key)
            c = static_cast<char>(c == '/' ? '\\' : std::tolower(static_cast<unsigned char>(c)));
        return *file = g_present.count(key) ? reinterpret_cast<void*>(1) : nullptr, *file != nullptr;
    }
    int32_t __stdcall CloseFile(void*) { return 1; }
    CM2Model g_model{};
    CM2Model* __fastcall CreateModel(void*, void*, const char* path, uint32_t) { return g_created = path, &g_model; }
    void __fastcall SetLoadedCallback(void*, void*, void*, void*) {}
    int __cdecl NameOr(uint32_t id, const char* ext, char* out, uint32_t size)
    {
        if (id == 1002)
            return std::snprintf(out, size, "world\\expansion08\\doodads\\9pebble01.m2"), 1;
        return std::snprintf(out, size, "fdid\\%u.%s", id, ext), 0;
    }

    std::string LoadPath(int32_t(__fastcall* load)(CDetailDoodadData*, void*), const char* recordPath)
    {
        GroundEffectDoodadRec rec{1, recordPath, 0};
        CDetailDoodadData data{};
        data.m_record = &rec;
        g_created.clear();
        load(&data, nullptr);
        return g_created;
    }

    /// A texture handle as the client lays it out: its table at +0 (slot 0 the destructor), its reference count at +4.
    struct FakeTexture
    {
        void** table;
        int32_t refs;
    };
    int g_destroyed = 0;
    int g_modelsReleased = 0;
    void __stdcall FakeDestroy(int) { ++g_destroyed; }
    void* g_fakeTable[1] = {reinterpret_cast<void*>(&FakeDestroy)};
    void __cdecl ModelReleaseStub() { ++g_modelsReleased; }
    void __stdcall MemFreeStub(void*, const char*, int, int) {}

    const char* g_opened = nullptr;
    int g_texture = 0;
    void* __cdecl LoadTextureStub(const char* name) { return g_opened = name, &g_texture; }

    /// The doodad's texture after its model loads: a named slot is opened by name, an unnamed one (a newer model)
    /// takes the shared model's own first texture.
    void Textures()
    {
        using wxl::stock::Stub;
        Stub(off::CMap::LoadTexture, reinterpret_cast<const void*>(&LoadTextureStub));
        alignas(8) uint8_t shared[0x200]{}, data[0x100]{}, slot[16]{}, model[0x40]{}, doodad[12]{};
        FakeTexture mine{g_fakeTable, 1};
        void* textures[1] = {&mine};
        char name[] = "world\\nodxt\\detail\\grass.blp";
        auto put = [](uint8_t* at, size_t off, auto v) { std::memcpy(at + off, &v, sizeof v); };
        put(model, 0x10, uint32_t{1});
        put(model, 0x2C, static_cast<void*>(shared));
        put(shared, 0x150, static_cast<void*>(data));
        put(shared, 0x174, static_cast<void**>(textures));
        put(data, 0x50, uint32_t{1});
        put(data, 0x54, static_cast<void*>(slot));
        put(doodad, 4, static_cast<void*>(model));
        g_opened = nullptr;
        bind::DetailModelLoaded(model, doodad);
        void* got;
        std::memcpy(&got, doodad + 8, sizeof got);
        Check(got == &mine && !g_opened, "doodad texture: a newer model's unnamed slot takes the shared model's texture");
        (void)mine;
        put(slot, 8, uint32_t{sizeof name});
        put(slot, 12, static_cast<char*>(name));
        bind::DetailModelLoaded(model, doodad);
        std::memcpy(&got, doodad + 8, sizeof got);
        Check(got == &g_texture && g_opened == name, "doodad texture: a named slot opened by its name, as the client does");
    }

    /// The texture handle functions the callback takes its reference through, as the stock image has them, and the
    /// doodad set's destruction releasing what the callback took, in both orders against the model's own release.
    void Ownership()
    {
        using wxl::stock::Stub;
        namespace H = wxl::offsets;
        const auto dup = reinterpret_cast<H::HandleDuplicateFn>(H::HandleDuplicate);
        const auto close = reinterpret_cast<H::HandleCloseFn>(H::HandleClose);

        FakeTexture t{g_fakeTable, 1};
        Check(dup(reinterpret_cast<uint32_t>(&t)) == reinterpret_cast<uint32_t>(&t) && t.refs == 2,
              "TextureAddRef (cdecl, one argument): adds a reference at +4 and returns the handle");
        Check(dup(0) == 0, "TextureAddRef: a null handle is left alone");
        close(&t);
        Check(t.refs == 1 && g_destroyed == 0, "HandleClose (cdecl): drops a reference, no destruction while one is left");
        close(&t);
        Check(t.refs == 0 && g_destroyed == 1, "HandleClose: the last reference calls the table's slot 0 with 1");

        Stub(off::CM2Model::Release, reinterpret_cast<const void*>(&ModelReleaseStub));
        Stub(off::SMemFree, reinterpret_cast<const void*>(&MemFreeStub));
        const auto destroyModels = reinterpret_cast<void(__cdecl*)()>(off::CDetailDoodad::DestroyModels);
        uintptr_t* list = reinterpret_cast<uintptr_t*>(0x00D1C4FC);
        uint32_t* count = reinterpret_cast<uint32_t*>(0x00D1C4F8);

        for (const bool setFirst : {true, false})
        {
            g_destroyed = 0;
            alignas(8) uint8_t shared[0x200]{}, data[0x100]{}, slot[16]{}, model[0x40]{}, doodad[12]{};
            FakeTexture mine{g_fakeTable, 1}; // the shared model's own reference
            void* textures[1] = {&mine};
            auto put = [](uint8_t* at, size_t off, auto v) { std::memcpy(at + off, &v, sizeof v); };
            put(model, 0x10, uint32_t{1});
            put(model, 0x2C, static_cast<void*>(shared));
            put(shared, 0x150, static_cast<void*>(data));
            put(shared, 0x174, static_cast<void**>(textures));
            put(data, 0x50, uint32_t{1});
            put(data, 0x54, static_cast<void*>(slot));
            put(doodad, 4, static_cast<void*>(model));
            bind::DetailModelLoaded(model, doodad);
            void* got;
            std::memcpy(&got, doodad + 8, sizeof got);
            Check(got == &mine && mine.refs == 2, "doodad texture: the callback takes a reference of its own");

            // The doodad as the client keeps it in its list: record, model (null here), texture.
            uint32_t* record = static_cast<uint32_t*>(std::calloc(3, 4));
            record[2] = reinterpret_cast<uint32_t>(&mine);
            uintptr_t entries[1] = {reinterpret_cast<uintptr_t>(record)};
            const uintptr_t oldList = *list;
            const uint32_t oldCount = *count;
            *list = reinterpret_cast<uintptr_t>(entries);
            *count = 1;
            if (setFirst)
            {
                destroyModels();
                Check(mine.refs == 1 && !g_destroyed, "doodad set destroyed first: the texture lives on for the model");
                close(&mine);
                Check(g_destroyed == 1 && mine.refs == 0, "then the model's release: destroyed once");
            }
            else
            {
                close(&mine);
                Check(mine.refs == 1 && !g_destroyed, "model released first: the doodad still holds the texture");
                destroyModels();
                Check(g_destroyed == 1 && mine.refs == 0, "then the doodad set destroyed: destroyed once");
            }
            *list = oldList;
            *count = oldCount;
            std::free(record);
        }
    }

    void Models()
    {
        using wxl::stock::Stub;
        Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
        Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
        Stub(off::CM2Scene::CreateModel, reinterpret_cast<const void*>(&CreateModel));
        Stub(off::CM2Model::SetLoadedCallback, reinterpret_cast<const void*>(&SetLoadedCallback));
        static WXL_FdidApi names{sizeof(WXL_FdidApi), WXL_FDID_API_VERSION, nullptr, nullptr, &NameOr};
        bind::UseNames(&names);
        g_present = {"world\\nodxt\\detail\\elwflo01.m2", "world\\expansion08\\doodads\\9pebble02.m2"};
        const auto wow = reinterpret_cast<int32_t(__fastcall*)(CDetailDoodadData*, void*)>(off::CDetailDoodadData::Load);
        for (const char* path : {"ElwFlo01.mdl", "Missing\\Gone01.mdx"})
            Check(LoadPath(wow, path) == LoadPath(&native::CDetailDoodadData_Load, path) && !g_created.empty(),
                  (std::string("model ") + path + ": the client's folder and name, as Wow.exe opens it").c_str());
        Check(LoadPath(&native::CDetailDoodadData_Load, "world\\expansion08\\doodads\\9pebble02.m2") ==
                  "world\\expansion08\\doodads\\9pebble02.m2", "model by a whole name outside the client's folder: opened as it is");
        Check(LoadPath(&native::CDetailDoodadData_Load, "fdid\\1002.m2") == "world\\expansion08\\doodads\\9pebble01.m2",
              "model by a fallback name: the name service asked again, its name opened");
        Check(LoadPath(&native::CDetailDoodadData_Load, "fdid\\77.m2") == "fdid\\77.m2",
              "model no FileDataID table names: its fallback name kept");
        const bind::DetailModelCounts& n = bind::DetailModels();
        Check(n.clientFolder == 1 && n.absent == 1 && n.wholeName == 1 && n.namedById == 1 && n.unnamed == 1,
              "models: each way counted once");
        bind::UseNames(nullptr);
    }
}

#include "CleanroomGroundTest.inl"

int main(int argc, char** argv)
{
    const char* exe = wxl::stock::ExePath(argc, argv);
    std::string why;
    if (!exe || !wxl::stock::Map(exe, why))
    {
        std::printf("skipped: %s\n", exe ? why.c_str() : "no Wow.exe");
        return wxl::stock::kSkipped;
    }
    ground::Install();
    g_tables.Install();
    native::g_groundEffects.holes = true;
    StockChunks();
    Holes();
    Bounds();
    Split();
    Models();
    Textures();
    Ownership();
    CleanroomGround();
    return test::Result();
}
