// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up tile's ground clutter in one file and split: the same detail doodads from both through the native
// functions, and the one-file tile's as Wow.exe's own makes them.

#include "AlphaFixture.hpp"
#include "Check.hpp"
#include "GroundFixture.hpp"
#include "SplitFixture.hpp"

#include <cstdio>
#include <string>

namespace
{
    namespace stock = wxl::stock;
    using namespace alpha;
    using test::Check;

    constexpr const char* kPath = "World\\Maps\\Split";

    CMapArea* LoadNative(int32_t x, int32_t y)
    {
        CMapArea* area = NewArea(x, y);
        char name[260];
        std::snprintf(name, sizeof name, "%s\\Split_%d_%d.adt", kPath, x, y);
        native::CMapArea_Load(area, nullptr, name);
        fake::Drain();
        return area;
    }

    Tile g_one, g_split;
    ground::Tables g_tables;

    /// What CMapChunk::Create sets beside ProcessIffChunks for the clutter: the header's maps and the seed's cell.
    void AsCreated(Tile& tile)
    {
        for (uint32_t i = 0; i < 256; ++i)
        {
            CMapChunk& c = tile.chunks[i];
            c.m_lowQualityTexMap = c.m_header->m_lowQualityTextureMap;
            c.m_predTexture = reinterpret_cast<uint8_t*>(&c.m_header->m_predTex);
            c.m_cOffset = {static_cast<int32_t>(160 + i % 16), static_cast<int32_t>(320 + i / 16)};
        }
    }

    void Run()
    {
        const split::Split byName = split::SplitFiles(false);
        fake::g_files = {
            {"World\\Maps\\Split\\Split_10_10.adt", split::OneFile()},
            {"World\\Maps\\Split\\Split_20_20.adt", byName.root},
            {"World\\Maps\\Split\\Split_20_20_tex0.adt", byName.tex0},
            {"World\\Maps\\Split\\Split_20_20_obj0.adt", byName.obj0},
        };
        g_one.area = LoadNative(10, 10);
        g_split.area = LoadNative(20, 20);
        MakeChunks(g_one, StockChunks());
        MakeChunks(g_split, &native::CMapChunk_ProcessIffChunks);
        AsCreated(g_one);
        AsCreated(g_split);
        // The tile's layers name effects 7-15: the client's table over those ids.
        auto& db = *reinterpret_cast<WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
        db.m_minID = 7, db.m_maxID = 14;
        ground::Density(64);

        uint32_t same = 0, stockSame = 0, stockCases = 0, unholedSame = 0, unholed = 0, planted = 0, eight = 0;
        for (uint32_t i = 0; i < 256; ++i)
        {
            native::g_groundEffects.holes = true;
            const auto one = ground::Run(&native::CMapChunk_CreateDetailDoodads, g_one.chunks[i]);
            const auto split = ground::Run(&native::CMapChunk_CreateDetailDoodads, g_split.chunks[i]);
            same += one == split;
            planted += !one.empty();
            eight += bind::LayerCount(&g_split.chunks[i]) > 4 && !split.empty();
            // Wow.exe reads the 4x4 holes only: the same where the chunk has no 8x8 ones, and everywhere without them.
            if (!(g_one.chunks[i].m_header->m_flags & 0x10000))
                ++stockCases, stockSame += ground::Run(ground::StockCreate(), g_one.chunks[i]) == one;
            native::g_groundEffects.holes = false;
            ++unholed, unholedSame += ground::Run(ground::StockCreate(), g_one.chunks[i]) ==
                                      ground::Run(&native::CMapChunk_CreateDetailDoodads, g_one.chunks[i]);
        }
        native::g_groundEffects.holes = true;
        std::printf("     %u chunks planted, %u of 256 the same split and one-file, %u of %u as Wow.exe's (4x4 holes), "
                    "%u of %u without the Holes setting, %u split chunks of 5-8 layers planted\n", planted, same, stockSame,
                    stockCases, unholedSame, unholed, eight);
        Check(same == 256 && planted > 100, "split tile: every chunk's detail doodads those of the one-file tile");
        Check(stockSame == stockCases && unholedSame == 256, "one-file tile through the native: Wow.exe's own detail doodads");
        Check(eight > 0, "split tile: chunks of more than four layers planted from their _tex0 layers");
    }
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const char* exe = stock::ExePath(argc, argv);
    std::string why;
    if (!exe || !stock::Map(exe, why))
    {
        std::printf("skipped: %s\n", exe ? why.c_str() : "no Wow.exe");
        return stock::kSkipped;
    }
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), kPath);
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Split");
    fake::Install(reinterpret_cast<const void*>(&native::CMapArea_AsyncCallback));
    harness::Install();
    ground::Install();
    g_tables.Install();
    Run();
    return test::Result();
}
