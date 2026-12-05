// SPDX-License-Identifier: GPL-3.0-or-later
// The readers of a chunk's layer count and of its tile's alpha scale: Wow.exe's own result on a one-file tile, the
// same from a split tile's _tex0, and only the client's four layers in the alpha texture.

#include "AlphaFixture.hpp"
#include "Check.hpp"
#include "SplitFixture.hpp"
#include "bind/SplitArea.hpp"

#include <cstdio>
#include <string>
#include <vector>

// The function CallMerge calls with the chunks in EAX and ECX, as Wow.exe's callers do.
static uintptr_t g_mergeTarget = 0;

static __declspec(naked) bool __cdecl CallMerge(void*, void*)
{
    __asm {
        mov eax, [esp + 4]
        mov ecx, [esp + 8]
        call dword ptr [g_mergeTarget]
        ret
    }
}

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

    Tile g_one, g_split, g_scaled, g_unshadowed;
    auto& g_mapFlags = *reinterpret_cast<uint32_t*>(off::CMap::header);

    uint32_t Layers(uint32_t i) { return i % 9; }

    bool Merge(uintptr_t target, CMapChunk* a, CMapChunk* b) { return g_mergeTarget = target, CallMerge(a, b); }

    void AlphaTexture()
    {
        const RenderFn stockShader = Stock(off::CMapRenderChunk::CreateShaderTexture);
        const RenderFn nativeShader = &native::CMapRenderChunk_CreateShaderTexture;
        bool stockSame = true, splitSame = true, pairSame = true, pairSplit = true;
        int textured = 0, distinct = 0;
        const std::vector<uint32_t> untouched(8192, 0xCDCDCDCDu);
        std::vector<uint32_t> previous;
        for (uint32_t i = 0; i < 256; ++i)
        {
            CMapRenderChunk one = RenderOf(&g_one.chunks[i]), split = RenderOf(&g_split.chunks[i]);
            const std::vector<uint32_t> native = Built([&] { nativeShader(&one, nullptr); });
            distinct += native != previous && native != untouched;
            previous = native;
            if (Layers(i) <= 4)
            {
                stockSame = stockSame && Built([&] { stockShader(&one, nullptr); }) == native;
                textured += Layers(i) > 1;
            }
            splitSame = splitSame && Built([&] { nativeShader(&split, nullptr); }) == native;
            if (i == 255)
                continue;
            // A pair (big alpha's two chunks in one texture, the second in its other half).
            CMapRenderChunk onePair = RenderOf(&g_one.chunks[i], &g_one.chunks[i + 1], 0x1);
            CMapRenderChunk splitPair = RenderOf(&g_split.chunks[i], &g_split.chunks[i + 1], 0x1);
            const std::vector<uint32_t> nativePair = Built([&] { nativeShader(&onePair, nullptr); });
            if (Layers(i) <= 4 && Layers(i + 1) <= 4)
                pairSame = pairSame && Built([&] { stockShader(&onePair, nullptr); }) == nativePair;
            pairSplit = pairSplit && Built([&] { nativeShader(&splitPair, nullptr); }) == nativePair;
        }
        Check(stockSame && textured > 50 && distinct > 200, "alpha texture, one-file chunks of up to 4 layers: Wow.exe's own texels");
        Check(splitSame, "alpha texture, split chunks: _tex0's layers give the one-file tile's texels (0 to 8 layers)");
        Check(pairSame, "alpha texture, chunk pairs of up to 4 layers: Wow.exe's own texels in both halves");
        Check(pairSplit, "alpha texture, split chunk pairs: the one-file pairs' texels");

        // Eight layers: the texture of the chunk's first four, Wow.exe's own.
        CMapChunk eight = g_one.chunks[8];
        SMChunk four = *eight.m_header;
        CMapRenderChunk eightRender = RenderOf(&eight);
        const std::vector<uint32_t> eightTexels = Built([&] { nativeShader(&eightRender, nullptr); });
        four.m_nLayers = 4;
        eight.m_header = &four;
        CMapRenderChunk fourRender = RenderOf(&eight);
        Check(bind::LayerCount(&g_one.chunks[8]) == 8 && Built([&] { stockShader(&fourRender, nullptr); }) == eightTexels,
              "alpha texture, 8 layers: the texels of its first four, as Wow.exe builds a 4-layer chunk");
    }

    void ClientFour()
    {
        stock::Stub(off::CMapRenderChunk::UnpackAlphaShadowBits, reinterpret_cast<const void*>(&CaptureUnpack));
        // The split chunk of 8 layers: four cursors, its layers 0..3; the slot after them never layer 4.
        CMapChunk& eight = g_split.chunks[8];
        CMapRenderChunk render = RenderOf(&eight);
        g_cursors.clear(), g_past.clear();
        native::CMapRenderChunk_CreateShaderTexture(&render, nullptr);
        bool four = g_cursors.size() == 4;
        for (uint32_t k = 0; four && k < 4; ++k)
            four = g_cursors[k] == Cursor{eight.m_layers[k].m_flags, (eight.m_layers[k].m_flags & 0x100)
                                                                        ? eight.m_additionalShadowmap + eight.m_layers[k].m_offsetInMCAL : nullptr};
        const Cursor fifth{eight.m_layers[4].m_flags, eight.m_additionalShadowmap + eight.m_layers[4].m_offsetInMCAL};
        Check(four && !(g_past[0] == fifth), "8 layers, native: the client's four reach the alpha texture, nothing written past them");

        // Wow.exe's own on 5 layers: the fifth written past its four.
        CMapChunk five = g_one.chunks[5];
        CMapRenderChunk fiveRender = RenderOf(&five);
        g_cursors.clear(), g_past.clear();
        Stock(off::CMapRenderChunk::CreateShaderTexture)(&fiveRender, nullptr);
        const Cursor stockFifth{five.m_layers[4].m_flags, five.m_additionalShadowmap + five.m_layers[4].m_offsetInMCAL};
        Check(g_cursors.size() == 4 && g_past[0] == stockFifth, "5 layers, Wow.exe's own: its fifth layer written past layers[4]");

        // A pair whose second chunk holds 8 layers: only slots of the render chunk's four are filled.
        CMapRenderChunk pair = RenderOf(&g_split.chunks[7], &g_split.chunks[8], 0x1);
        g_cursors.clear(), g_past.clear();
        native::CMapRenderChunk_CreateShaderTexture(&pair, nullptr);
        Check(g_cursors.size() == 8, "a pair whose second chunk holds 8 layers: two calls of four cursors, the frame whole");
        stock::Unstub(off::CMapRenderChunk::UnpackAlphaShadowBits);
    }

    void LayerAndShadowTextures()
    {
        bool layerStock = true, layerSplit = true, shadowStock = true, shadowSplit = true;
        for (uint32_t i = 0; i < 256; ++i)
        {
            CMapRenderChunk one = RenderOf(&g_one.chunks[i]), split = RenderOf(&g_split.chunks[i]);
            for (uint32_t k = 1; k < one.m_layersCount; ++k)
            {
                const std::vector<uint32_t> native = Built([&] { StockLayer(off::CMapRenderChunk::CreateChunkLayerTex)(&one, nullptr, &one.m_layers[k]); });
                layerStock = layerStock && Built([&] { StockLayer(off::CMapRenderChunk::CreateChunkLayerTex)(&one, nullptr, &one.m_layers[k]); }) == native;
                layerSplit = layerSplit && Built([&] { StockLayer(off::CMapRenderChunk::CreateChunkLayerTex)(&split, nullptr, &split.m_layers[k]); }) == native;
            }
            for (int16_t mip : {0, 0x8})
            {
                one.m_renderFlags = split.m_renderFlags = mip;
                const std::vector<uint32_t> native = Built([&] { native::CMapRenderChunk_CreateShadowTex(&one, nullptr); });
                shadowStock = shadowStock && Built([&] { Stock(off::CMapRenderChunk::CreateShadowTex)(&one, nullptr); }) == native;
                shadowSplit = shadowSplit && Built([&] { native::CMapRenderChunk_CreateShadowTex(&split, nullptr); }) == native;
            }
        }
        Check(layerStock && layerSplit, "layer textures: Wow.exe's own texels, and the same from _tex0");
        Check(shadowStock && shadowSplit, "shadow textures (and their mip): Wow.exe's own texels, and the same from _tex0");
    }

    std::vector<Asked> Allocations(CMapChunk* chunk, bool native)
    {
        g_asked.clear();
        CMapRenderChunk render = RenderOf(chunk, nullptr, 0x2);
        render.m_layers[1].m_flags = 0x100;
        for (int16_t mip : {0, 0x8})
        {
            render.m_renderFlags = mip;
            if (native)
            {
                native::CMapRenderChunk_AllocShaderTexture(&render, nullptr);
                native::CMapRenderChunk_AllocShadowTexture(&render, nullptr);
                StockLayer(off::CMapRenderChunk::AllocLayerTexture)(&render, nullptr, &render.m_layers[1]);
            }
            else
            {
                Stock(off::CMapRenderChunk::AllocShaderTexture)(&render, nullptr);
                Stock(off::CMapRenderChunk::AllocShadowTexture)(&render, nullptr);
                StockLayer(off::CMapRenderChunk::AllocLayerTexture)(&render, nullptr, &render.m_layers[1]);
            }
        }
        return g_asked;
    }

    void TextureSizes()
    {
        StubTextures();
        for (uint32_t bigAlpha : {0u, 0x4u})
        {
            g_mapFlags = bigAlpha;
            const std::vector<Asked> stock = Allocations(&g_one.chunks[3], false);
            Check(stock.size() == 12 && Allocations(&g_one.chunks[3], true) == stock && Allocations(&g_split.chunks[3], true) == stock,
                  bigAlpha ? "texture sizes, big alpha: Wow.exe's own, and a split tile's the same"
                           : "texture sizes: Wow.exe's own (shader, shadow, layer; and mips), and a split tile's the same");
        }
        g_mapFlags = 0;
        const std::vector<Asked> scaled = Allocations(&g_scaled.chunks[3], true);
        Check(bind::MampValue(g_one.area) == 0 && bind::MampValue(g_split.area) == 0 && bind::MampValue(g_scaled.area) == 1 &&
                  scaled.size() == 12 && scaled[0] == Asked{64, 32, GxTex_Argb4444} && scaled[2] == Asked{32, 32, GxTex_Argb4444},
              "alpha scale: _tex0's MAMP 1 overrides the root header's 0 (textures of 32), MHDR's kept without it");
    }

    void ShadowQuery()
    {
        stock::Stub(off::CMap::GetLoadedArea, reinterpret_cast<const void*>(&LoadedArea));
        bool same = true, split = true;
        int lit = 0;
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 160; ++x)
            {
                C3Vector pos{17066.666f - 533.333f * (x + 0.5f) / 160.0f, 17066.666f - 533.333f * (y + 0.5f) / 160.0f, 0.0f};
                g_loaded = g_one.area;
                const bool native = reinterpret_cast<bool(__cdecl*)(C3Vector*)>(off::CMap::QueryShadow)(&pos);
                same = same && reinterpret_cast<bool(__cdecl*)(C3Vector*)>(off::CMap::QueryShadow)(&pos) == native;
                g_loaded = g_split.area;
                split = split && reinterpret_cast<bool(__cdecl*)(C3Vector*)>(off::CMap::QueryShadow)(&pos) == native;
                lit += native;
            }
        Check(same && split && lit > 0 && lit < 160 * 160, "shadow query over a tile: Wow.exe's own answers, and the same from _tex0's MCSH");
    }

    void LayerCountReaders()
    {
        bool mergeStock = true, mergeSplit = true;
        int merged = 0;
        for (uint32_t bigAlpha : {0u, 0x4u})
        {
            g_mapFlags = bigAlpha;
            for (uint32_t i = 0; i + 1 < 256; ++i)
            {
                const bool native = Merge(reinterpret_cast<uintptr_t>(&native::CMapChunk_CanMergeChunkLayers_entry), &g_one.chunks[i], &g_one.chunks[i + 1]);
                mergeStock = mergeStock && Merge(off::CMapChunk::CanMergeChunkLayers, &g_one.chunks[i], &g_one.chunks[i + 1]) == native;
                mergeSplit = mergeSplit &&
                             Merge(reinterpret_cast<uintptr_t>(&native::CMapChunk_CanMergeChunkLayers_entry), &g_split.chunks[i], &g_split.chunks[i + 1]) == native;
                merged += native;
            }
        }
        g_mapFlags = 0;
        Check(mergeStock && merged > 0 && merged < 510, "layer merge test (both alpha kinds): Wow.exe's own answers");
        Check(mergeSplit, "layer merge test, split chunks: the one-file tile's answers");

        StubGroundEffects();
        using DetailFn = int32_t(__fastcall*)(CMapChunk*, void*);
        bool detailStock = true, detailSplit = true;
        size_t loaded = 0;
        for (uint32_t i = 0; i < 256; ++i)
        {
            g_models.clear();
            const int32_t native = native::CMapChunk_LoadDetailDoodadModels(&g_one.chunks[i], nullptr);
            const std::vector<uint32_t> models = g_models;
            g_models.clear();
            detailStock = detailStock && reinterpret_cast<DetailFn>(off::CMapChunk::LoadDetailDoodadModels)(&g_one.chunks[i], nullptr) == native &&
                          g_models == models;
            g_models.clear();
            detailSplit = detailSplit && native::CMapChunk_LoadDetailDoodadModels(&g_split.chunks[i], nullptr) == native && g_models == models;
            loaded += models.size();
        }
        Check(detailStock && loaded > 0, "ground clutter models: Wow.exe's own loads and answer");
        Check(detailSplit, "ground clutter models, split chunks: _tex0's layers load the one-file tile's models");
    }

    /// A split tile's _tex0 with every MCSH renamed: its chunks stay flagged as shadowed and hold no shadow map.
    std::vector<uint8_t> WithoutShadows(std::vector<uint8_t> tex0)
    {
        const uint32_t renamed = wxl::formats::Tag("MCZZ");
        for (const wxl::formats::Chunk& c : wxl::formats::Chunks(tex0))
            if (c.tag == wxl::formats::Tag("MCNK"))
                for (const wxl::formats::Chunk& sub : wxl::formats::Inside(c))
                    if (sub.tag == wxl::formats::Tag("MCSH"))
                        std::memcpy(tex0.data() + c.offset + 8 + sub.offset, &renamed, 4);
        return tex0;
    }

    void MissingShadow()
    {
        CMapChunk& bare = g_unshadowed.chunks[3];
        Check((bare.m_header->m_flags & 0x1) && !bare.m_shadowMap && g_split.chunks[3].m_shadowMap,
              "a split chunk flagged as shadowed whose _tex0 holds no MCSH: no shadow map");
        StubTextures();
        g_asked.clear();
        CMapRenderChunk render = RenderOf(&bare);
        render.m_shadowTexture = reinterpret_cast<CTexture*>(0x10);
        native::CMapRenderChunk_AllocShadowTexture(&render, nullptr);
        const bool none = g_asked.empty() && !render.m_shadowTexture;
        CMapRenderChunk shadowed = RenderOf(&g_split.chunks[3]);
        native::CMapRenderChunk_AllocShadowTexture(&shadowed, nullptr);
        Check(none && !g_asked.empty(), "AllocShadowTexture: no shadow texture for it, the one before closed (one for the chunk holding its MCSH)");

        static uint8_t zeros[512] = {};
        CMapChunk zeroed = bare;
        zeroed.m_shadowMap = zeros;
        CMapRenderChunk unshadowed = RenderOf(&zeroed);
        bool same = true;
        for (int16_t mip : {0, 0x8})
        {
            render.m_renderFlags = unshadowed.m_renderFlags = mip;
            same = same && Built([&] { native::CMapRenderChunk_CreateShadowTex(&render, nullptr); }) ==
                               Built([&] { Stock(off::CMapRenderChunk::CreateShadowTex)(&unshadowed, nullptr); });
        }
        Check(same, "CreateShadowTex without a shadow map: Wow.exe's texels of an unshadowed one, nothing read through null");
        Check(!bare.m_shadowMap && (bare.m_header->m_flags & 0x1), "CreateShadowTex without a shadow map: the chunk left as it was");

        // The same chunk in one file, its flag cleared, through Wow.exe's own builders.
        SMChunk clearHeader = *g_one.chunks[3].m_header;
        clearHeader.m_flags &= ~0x1u;
        CMapChunk clear = g_one.chunks[3];
        clear.m_header = &clearHeader;
        CMapRenderChunk stockRender = RenderOf(&clear);
        render.m_renderFlags = stockRender.m_renderFlags = 0;
        bool layers = Built([&] { native::CMapRenderChunk_CreateShaderTexture(&render, nullptr); }) ==
                      Built([&] { Stock(off::CMapRenderChunk::CreateShaderTexture)(&stockRender, nullptr); });
        for (uint32_t k = 1; k < render.m_layersCount; ++k)
            layers = layers && Built([&] { StockLayer(off::CMapRenderChunk::CreateChunkLayerTex)(&render, nullptr, &render.m_layers[k]); }) ==
                                   Built([&] { StockLayer(off::CMapRenderChunk::CreateChunkLayerTex)(&stockRender, nullptr, &stockRender.m_layers[k]); });
        Check(layers && render.m_layersCount > 1, "the alpha and layer textures without it: Wow.exe's own for the chunk unshadowed");

        // Unflagged, its map kept (Wow.exe's own would expand a null map): the texels of an unshadowed one, the chunk put back.
        bool unflagged = true;
        for (int16_t mip : {0, 0x8})
        {
            stockRender.m_renderFlags = unshadowed.m_renderFlags = mip;
            unflagged = unflagged && Built([&] { native::CMapRenderChunk_CreateShadowTex(&stockRender, nullptr); }) ==
                                         Built([&] { Stock(off::CMapRenderChunk::CreateShadowTex)(&unshadowed, nullptr); });
        }
        Check(unflagged && !(clearHeader.m_flags & 0x1) && clear.m_shadowMap == g_one.chunks[3].m_shadowMap,
              "CreateShadowTex, a chunk not flagged as shadowed: the texels of an unshadowed one, its header and map put back");
    }

    void Run()
    {
        const split::Split byName = split::SplitFiles(false);
        split::Split scaled = split::SplitFiles(false);
        for (const wxl::formats::Chunk& c : wxl::formats::Chunks(scaled.tex0))
            if (c.tag == wxl::formats::Tag("MAMP"))
                scaled.tex0[c.offset + 8] = 1;
        fake::g_files = {
            {"World\\Maps\\Split\\Split_10_10.adt", split::OneFile()},
            {"World\\Maps\\Split\\Split_20_20.adt", byName.root},
            {"World\\Maps\\Split\\Split_20_20_tex0.adt", byName.tex0},
            {"World\\Maps\\Split\\Split_20_20_obj0.adt", byName.obj0},
            {"World\\Maps\\Split\\Split_21_21.adt", scaled.root},
            {"World\\Maps\\Split\\Split_21_21_tex0.adt", scaled.tex0},
            {"World\\Maps\\Split\\Split_21_21_obj0.adt", scaled.obj0},
            {"World\\Maps\\Split\\Split_22_22.adt", byName.root},
            {"World\\Maps\\Split\\Split_22_22_tex0.adt", WithoutShadows(byName.tex0)},
            {"World\\Maps\\Split\\Split_22_22_obj0.adt", byName.obj0},
        };
        g_one.area = LoadNative(10, 10);
        g_split.area = LoadNative(20, 20);
        g_scaled.area = LoadNative(21, 21);
        g_unshadowed.area = LoadNative(22, 22);
        Check(!bind::FindSplit(g_one.area) && bind::FindSplit(g_split.area) && bind::FindSplit(g_scaled.area),
              "tiles: one file, split, split with a MAMP of 1");
        MakeChunks(g_one, StockChunks());
        MakeChunks(g_split, &native::CMapChunk_ProcessIffChunks);
        MakeChunks(g_scaled, &native::CMapChunk_ProcessIffChunks);
        MakeChunks(g_unshadowed, &native::CMapChunk_ProcessIffChunks);
        Check(g_split.chunks[8].m_header->m_nLayers == 0 && bind::LayerCount(&g_split.chunks[8]) == 8,
              "a split chunk's root header counts no layers, its _tex0 eight");

        *reinterpret_cast<uint32_t*>(off::CWorld::enables) |= Enable_Shadow;
        AlphaTexture();
        ClientFour();
        LayerAndShadowTextures();
        TextureSizes();
        ShadowQuery();
        LayerCountReaders();
        MissingShadow();
    }
}

#include "CleanroomLayersTest.inl"

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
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
    Run();
    CleanroomLayers();
    return test::Result();
}
