// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up tile in one file, split in three, and split by FileDataID: the same client structures from each, and
// the one-file tile through the native functions exactly as through Wow.exe's own.

#include "Check.hpp"
#include "SplitFixture.hpp"
#include "SplitHarness.hpp"
#include "bind/FileCheck.hpp"
#include "bind/SplitArea.hpp"
#include "bind/TileTable.hpp"
#include "limits/Holes.hpp"
#include "native/FarCreate.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    using namespace harness;
    using test::Check;

    constexpr const char* kPath = "World\\Maps\\Split";

    /// A tile loaded and called back through the native Load and callback (the fake layer reads every file).
    CMapArea* LoadNative(int32_t x, int32_t y)
    {
        CMapArea* area = NewArea(x, y);
        char name[260];
        std::snprintf(name, sizeof name, "%s\\Split_%d_%d.adt", kPath, x, y);
        native::CMapArea_Load(area, nullptr, name);
        fake::Drain();
        return area;
    }

    /// A tile file as its buffer holds it once every chunk is made: each MCNK whose header holds 8x8 holes carries their
    /// 4x4 summary in its low-res word (limits::LowResSummary), every other byte as read.
    std::vector<uint8_t> Summarized(const uint8_t* file, size_t size)
    {
        std::vector<uint8_t> out(file, file + size);
        for (size_t at = 0; at + 8 <= out.size();)
        {
            uint32_t length = 0;
            std::memcpy(&length, out.data() + at + 4, sizeof length);
            uint8_t* header = out.data() + at + 8;
            uint32_t flags = 0;
            if (std::memcmp(out.data() + at, "KNCM", 4) == 0 && at + 8 + 0x40 <= out.size() &&
                (std::memcpy(&flags, header, sizeof flags), flags & limits::kHighResHoles))
            {
                const uint16_t word = limits::LowResSummary(limits::HighResHoles(header));
                std::memcpy(header + 0x3C, &word, sizeof word);
            }
            at += 8 + static_cast<size_t>(length);
        }
        return out;
    }

    /// Every chunk of an area through the given functions.
    std::vector<ChunkView> AllChunks(CMapArea* area, ChunkChunks chunks, ChunkRefs refs)
    {
        std::vector<ChunkView> views;
        for (uint32_t i = 0; i < 256; ++i)
            views.push_back(ReadChunk(area, i, chunks, refs));
        return views;
    }

    /// The first chunk whose views differ, or -1.
    int FirstDifference(const std::vector<ChunkView>& a, const std::vector<ChunkView>& b)
    {
        for (size_t i = 0; i < a.size() && i < b.size(); ++i)
            if (!(a[i] == b[i]))
                return static_cast<int>(i);
        return a.size() == b.size() ? -1 : static_cast<int>(a.size());
    }

    bool PlacedSomething(const std::vector<ChunkView>& views)
    {
        size_t layers = 0, made = 0;
        for (const ChunkView& v : views)
            layers += v.layerCount, made += v.made.size();
        return layers > 0 && made > 0;
    }

    /// A newer WDT's MAID naming tile 30,40's files by FileDataID (the FileDataID tables name them elsewhere).
    void MaidFor(int32_t x, int32_t y)
    {
        std::vector<uint8_t> maid(64 * 64 * 32, 0);
        const uint32_t ids[] = {5000, 5001, 0, 5002};   // root, obj0, obj1, tex0
        std::memcpy(&maid[(64 * y + x) * 32], ids, sizeof ids);
        std::vector<uint8_t> wdt;
        split::Put(wdt, "MAID", maid);
        bind::ReadTileFileIds(wxl::formats::Chunks(wdt));
    }

    void SplitAgainstOneFile()
    {
        const split::Split byName = split::SplitFiles(false), byId = split::SplitFiles(true);
        fake::g_files = {
            {"World\\Maps\\Split\\Split_10_10.adt", split::OneFile()},
            {"World\\Maps\\Split\\Split_20_20.adt", byName.root},
            {"World\\Maps\\Split\\Split_20_20_tex0.adt", byName.tex0},
            {"World\\Maps\\Split\\Split_20_20_obj0.adt", byName.obj0},
            {"world\\maps\\split\\byid_root.adt", byId.root},
            {"world\\maps\\split\\byid_tex0.adt", byId.tex0},
            {"world\\maps\\split\\byid_obj0.adt", byId.obj0},
            {"World\\Maps\\Split\\listfile.csv", {}},
        };
        std::string listfile = split::Listfile() +
            "5000;world/maps/split/byid_root.adt\n5001;world/maps/split/byid_obj0.adt\n5002;world/maps/split/byid_tex0.adt\n";
        fake::g_files["World\\Maps\\Split\\listfile.csv"].assign(listfile.begin(), listfile.end());
        for (const char* name : split::kModels)
            fake::g_files[name] = {};
        fake::g_files[split::kMapObjs[0]] = {};

        // The one-file tile through Wow.exe's own functions: the reference.
        stock::Unstub(off::CMapArea::AsyncCallback);
        CMapArea* reference = NewArea(10, 10);
        reinterpret_cast<void(__fastcall*)(CMapArea*, void*, const char*)>(off::CMapArea::Load)(reference, nullptr, "World\\Maps\\Split\\Split_10_10.adt");
        fake::Drain();
        const std::vector<std::string> referenceTextures = g_textures[reference];
        const std::vector<std::string> referenceFiles = TextureFiles(reference, StockTerrainTexture());
        const std::vector<ChunkView> referenceChunks = AllChunks(reference, StockChunks(), StockRefs());
        Check(!reference->m_asyncObject && referenceTextures.size() == 3 && PlacedSomething(referenceChunks),
              "stock: the one-file tile loads, names 3 textures, its chunks hold layers and placements");
        stock::Stub(off::CMapArea::AsyncCallback, reinterpret_cast<const void*>(&native::CMapArea_AsyncCallback));

        // The same tile split, by name.
        CMapArea* named = LoadNative(20, 20);
        const bind::SplitArea* split = bind::FindSplit(named);
        Check(split && split->chunks && !named->m_asyncObject && !named->m_file && fake::g_objects == 0,
              "split by name: three reads, processed once all are in, no read left");
        Check(g_textures[named] == referenceTextures && TextureFiles(named, StockTerrainTexture()) == referenceFiles,
              "split by name: the same textures (MTEX of _tex0) and flags (MTXP laid in MTXF's layout, read by Wow.exe)");
        Check(named->m_doodadDefCount == reference->m_doodadDefCount && named->m_mapObjDefCount == reference->m_mapObjDefCount &&
                  std::memcmp(named->m_doodadDef, reference->m_doodadDef, 3 * sizeof(SMDoodadDef)) == 0 &&
                  std::memcmp(named->m_mapObjDef, reference->m_mapObjDef, 2 * sizeof(SMMapObjDef)) == 0,
              "split by name: the same placements, pointed into _obj0");
        const std::vector<ChunkView> namedChunks = AllChunks(named, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs);
        const int namedDiff = FirstDifference(referenceChunks, namedChunks);
        std::printf("     first chunk that differs: %d\n", namedDiff);
        Check(namedDiff < 0, "split by name: every chunk's heights, normals, layers, MCAL, MCSH, holes, refs and placements the same");
        Check(std::memcmp(fake::g_files["World\\Maps\\Split\\Split_20_20.adt"].data(), byName.root.data(), byName.root.size()) == 0 &&
                  fake::g_files["World\\Maps\\Split\\Split_20_20_tex0.adt"] == byName.tex0,
              "split by name: nothing written into the files (the buffers equal the files)");
        const std::vector<uint8_t> namedRoot = Summarized(byName.root.data(), byName.root.size());
        Check(std::memcmp(named->m_fileBuffer, namedRoot.data(), namedRoot.size()) == 0 &&
                  std::memcmp(split->files[bind::kTex0].buffer, byName.tex0.data(), byName.tex0.size()) == 0 &&
                  std::memcmp(split->files[bind::kObj0].buffer, byName.obj0.data(), byName.obj0.size()) == 0,
              "split by name: the three buffers as read, after every chunk was made (the root's 8x8 holes summarized)");

        // By FileDataID: MAID names the files, the FileDataID tables their path; MDID, MDDF 0x40, MODF 0x8.
        MaidFor(30, 40);
        CMapArea* byIds = LoadNative(30, 40);
        Check(bind::FindSplit(byIds) && byIds->m_fileSize == static_cast<int32_t>(byId.root.size()),
              "split by FileDataID: root, _tex0 and _obj0 opened by MAID's names from the FileDataID tables");
        Check(g_textures[byIds] == referenceTextures && TextureFiles(byIds, StockTerrainTexture()) == referenceFiles,
              "split by FileDataID: MDID named by the FileDataID tables, the same textures and flags");
        g_maskIds = true;
        const std::vector<ChunkView> idChunks = AllChunks(byIds, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs);
        std::vector<ChunkView> maskedReference = referenceChunks;
        for (ChunkView& v : maskedReference)
            for (Made& m : v.made)
                std::memset(m.record.data(), 0, 4);
        g_maskIds = false;
        const int idDiff = FirstDifference(maskedReference, idChunks);
        std::printf("     first chunk that differs: %d\n", idDiff);
        Check(idDiff < 0, "split by FileDataID: every chunk the same, placements named by the FileDataID tables (canonical names)");
        bind::ReadTileFileIds(wxl::formats::Chunks(std::span<const uint8_t>()));

        // A placement whose file the archives lack: left out, told once; the others made.
        fake::g_files.erase(split::kModels[1]);
        bind::ForgetFiles();
        size_t madeWith = 0, madeWithout = 0;
        for (const ChunkView& v : referenceChunks)
            madeWith += v.made.size();
        for (const ChunkView& v : AllChunks(named, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs))
            for (const Made& m : v.made)
                madeWithout += m.name != split::kModels[1] ? 1 : 1000;
        Check(madeWithout < madeWith && madeWithout > 0, "split: a model the archives lack left out, the others made");
        fake::g_files[split::kModels[1]] = {};
        bind::ForgetFiles();

        // The one-file tile through the native functions: Wow.exe's own result, byte for byte.
        CMapArea* through = LoadNative(10, 10);
        bool same = !bind::FindSplit(through) && through->m_fileSize == reference->m_fileSize &&
                    std::memcmp(through->m_fileBuffer, reference->m_fileBuffer, reference->m_fileSize) == 0;
        const auto* pa = reinterpret_cast<const uintptr_t*>(reference);
        const auto* pb = reinterpret_cast<const uintptr_t*>(through);
        const uintptr_t ba = reinterpret_cast<uintptr_t>(reference->m_fileBuffer), bb = reinterpret_cast<uintptr_t>(through->m_fileBuffer);
        for (size_t i = 0; i < sizeof(CMapArea) / sizeof(uintptr_t); ++i)
        {
            const bool inA = pa[i] >= ba && pa[i] < ba + reference->m_fileSize;
            same = same && (inA ? pb[i] - bb == pa[i] - ba : pa[i] == pb[i]);
        }
        Check(same && g_textures[through] == referenceTextures, "one-file tile, native Load, callback and ProcessIffChunks: Wow.exe's own area");
        Check(TextureFiles(through, StockTerrainTexture()) == referenceFiles, "one-file tile through the native load: Wow.exe's flags (MTXF)");
        const int throughDiff = FirstDifference(referenceChunks, AllChunks(through, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs));
        const std::vector<uint8_t> referenceBuffer =
            Summarized(reinterpret_cast<const uint8_t*>(reference->m_fileBuffer), static_cast<size_t>(reference->m_fileSize));
        Check(throughDiff < 0 && std::memcmp(through->m_fileBuffer, referenceBuffer.data(), referenceBuffer.size()) == 0,
              "one-file tile, native chunk ProcessIffChunks and CreateRefs: Wow.exe's chunks, the same size rewrites, the 8x8 "
              "holes summarized");
    }
}

#include "CleanroomRefsTest.inl"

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
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), kPath);
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Split");
    fake::Install(reinterpret_cast<const void*>(&native::CMapArea_AsyncCallback));
    harness::Install();
    // As the client's with FarCreate off and on: a one-file tile and a split one without _obj1 take the same path.
    for (const bool farCreate : {false, true})
    {
        native::g_far.create = farCreate;
        std::printf("-- FarCreate %s\n", farCreate ? "on" : "off");
        SplitAgainstOneFile();
    }
    native::g_far.create = false;
    std::printf("-- CreateRefs call by call\n");
    CleanroomRefs();
    return test::Result();
}
