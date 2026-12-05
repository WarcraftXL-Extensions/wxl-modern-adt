// SPDX-License-Identifier: GPL-3.0-or-later
// Wow.exe's own readers of a whole chunk's holes (occlusion, culling) on the 4x4 word a chunk's load writes for its 8x8
// holes, their callees stood in for.

#include "Check.hpp"
#include "HoleFixture.hpp"
#include "StockImage.hpp"
#include "limits/Holes.hpp"
#include "native/HolePatches.hpp"

#include "wxl/offsets/CFrustum.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldOcclusion.hpp"
#include "wxl/offsets/CWorldScene.hpp"
#include "wxl/offsets/CWorldView.hpp"
#include "wxl/offsets/TSList.hpp"

#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    namespace holes = wxl_modern_adt::native::holes;
    using namespace wxl_modern_adt::client;
    using test::Check;
    using test::Chunk;

    constexpr uint64_t kAll = ~uint64_t{0};

    // --- the 4x4 summary of the 8x8 holes ---

    void Summary()
    {
        using wxl_modern_adt::limits::LowResSummary;
        bool exact = true;
        for (const uint64_t bits : {uint64_t{0}, uint64_t{1}, uint64_t{1} << 63, test::kHighRes, kAll >> 1, kAll << 1,
                                    ~(uint64_t{1} << 27), kAll})
        {
            const uint16_t word = LowResSummary(bits);
            exact &= (word != 0) == (bits != 0) && (word == 0xFFFF) == (bits == kAll);
        }
        Check(exact, "the 4x4 summary: nonzero when any cell is a hole, 0xFFFF only when every cell is");
        Check(LowResSummary(test::kHighRes) == 0x16F9 && LowResSummary(kAll >> 1) == 0x7FFF &&
                  LowResSummary(~(uint64_t{1} << 27)) == 0xFFDF,
              "the 4x4 summary: each bit the OR of its 2x2 block, a block with a solid cell cleared when all 16 would be set");
        Chunk c;
        c.LowRes(0x1234);
        holes::Summarize(&c.header);
        const bool lowRes = c.header.m_holes == 0x1234;
        c.HighRes(test::kHighRes, 0x0001);
        holes::Summarize(&c.header);
        Check(lowRes && c.header.m_holes == 0x16F9, "the load's write: a 4x4 word left as it is, an 8x8 header's word its summary");
    }

    /// What the stood-in callees saw, in order: (event, chunk index).
    std::vector<std::pair<char, int>> g_events;
    Chunk g_chunks[6];

    int IndexOf(const void* chunk)
    {
        for (int i = 0; i < 6; ++i)
            if (chunk == &g_chunks[i].chunk)
                return i;
        return -1;
    }

    // --- the occlusion buffer of one chunk ---

    void __cdecl FakeUpdateBuffer(const C3Vector*, const float*, const uint32_t* indices, int32_t count, const C3Vector*, int32_t holes)
    {
        g_events.push_back({'B', holes});
        for (int32_t i = 0; i < count; ++i)
            g_events.push_back({'i', static_cast<int>(indices[i])});
    }

    std::vector<std::pair<char, int>> ClipOf(void(__fastcall* fn)(CMapChunk*, void*), Chunk& c)
    {
        g_events.clear();
        fn(&c.chunk, nullptr);
        return g_events;
    }

    void ClipBuffer()
    {
        const auto theirs = reinterpret_cast<void(__fastcall*)(CMapChunk*, void*)>(off::CMapChunk::ClipBufferUpdate);
        stock::Stub(off::CWorldOcclusion::UpdateBufferChunk, reinterpret_cast<const void*>(&FakeUpdateBuffer));
        auto* camera = reinterpret_cast<C3Vector*>(off::CWorldScene::s_camPos);
        auto* target = reinterpret_cast<C3Vector*>(off::CWorldScene::camTarget);
        static Chunk c;
        *camera = {1.0f, -1.0f, 0.0f};
        *target = {0.0f, 0.0f, 0.0f};
        bool high = true;
        for (const uint64_t bits : {uint64_t{0}, uint64_t{1} << 40, test::kHighRes, kAll})
        {
            c.HighRes(bits, 0x0001);
            holes::Summarize(&c.header);
            const auto events = ClipOf(theirs, c);
            // The callee reads its holes argument as "any hole" only.
            high &= events.size() == 20 && events[0].first == 'B' && (events[0].second != 0) == (bits != 0) &&
                    events[10].first == 'B' && (events[10].second != 0) == (bits != 0);
        }
        Check(high, "ClipBufferUpdate with 8x8 holes summarized: the chunk holed when any cell is, the file's 4x4 word replaced");
        stock::Unstub(off::CWorldOcclusion::UpdateBufferChunk);
    }

    // --- lists of chunks, as the client links them ---

    template <class List>
    void Empty(List& list, ptrdiff_t linkOffset)
    {
        list.m_linkoffset = linkOffset;
        list.m_terminator.m_prevLink = &list.m_terminator;
        list.m_terminator.m_next =
            reinterpret_cast<decltype(list.m_terminator.m_next)>(reinterpret_cast<uintptr_t>(&list.m_terminator) | 1);
    }

    void Append(TSList_CMapChunk_TSGetExplicitLink_CMapChunk& list, CMapChunk* chunk)
    {
        TSLink_CMapChunk* link = &chunk->m_sortListLink;
        TSLink_CMapChunk* tail = list.m_terminator.m_prevLink;
        link->m_prevLink = tail;
        link->m_next = tail->m_next;
        tail->m_next = chunk;
        list.m_terminator.m_prevLink = link;
    }

    /// A sort entry whose map chunk list or holed chunk list holds the six chunks.
    void Entry(CSortEntry& entry, bool holedList)
    {
        std::memset(&entry, 0, sizeof entry);
        const ptrdiff_t sortLink = reinterpret_cast<uint8_t*>(&g_chunks[0].chunk.m_sortListLink) -
                                   reinterpret_cast<uint8_t*>(&g_chunks[0].chunk);
        Empty(entry.m_mapChunkList, sortLink);
        Empty(entry.m_holedChunkList, sortLink);
        Empty(entry.m_occluderList, 0);
        for (Chunk& c : g_chunks)
        {
            c.chunk.m_sortListLink = {};
            c.chunk.m_distToCamera = 10.0f;
            Append(holedList ? entry.m_holedChunkList : entry.m_mapChunkList, &c.chunk);
        }
    }

    void SetHoles(const uint16_t (&lowRes)[6]) { for (int i = 0; i < 6; ++i) g_chunks[i].LowRes(lowRes[i]); }
    void SetHoles(const uint64_t (&bits)[6], uint16_t beside)
    {
        for (int i = 0; i < 6; ++i)
            g_chunks[i].HighRes(bits[i], beside);
    }
    /// The chunks' 4x4 words written as their load writes them (native/HolePatches.hpp).
    void Load()
    {
        for (Chunk& c : g_chunks)
            holes::Summarize(&c.header);
    }

    // --- solid chunks first into the occlusion buffer ---

    void __fastcall FakeChunkClip(CMapChunk* chunk, void*) { g_events.push_back({'C', IndexOf(chunk)}); }

    std::vector<std::pair<char, int>> OcclusionOf(void(__cdecl* fn)(CSortEntry*))
    {
        static CSortEntry entry;
        Entry(entry, true);
        g_events.clear();
        fn(&entry);
        return g_events;
    }

    void Occlusion()
    {
        const auto theirs = reinterpret_cast<void(__cdecl*)(CSortEntry*)>(off::CWorldScene::UpdateOcclusion);
        stock::Stub(off::CMapChunk::ClipBufferUpdate, reinterpret_cast<const void*>(&FakeChunkClip));
        *reinterpret_cast<float*>(off::CWorldScene::s_occlusionNearDepth) = 0.0f;
        *reinterpret_cast<float*>(off::CWorldScene::s_occlusionFarDepth) = 1000.0f;
        SetHoles({0, 0x0010, 0, 0xFFFF, 0x8000, 0});
        const auto stockOrder = OcclusionOf(theirs);
        Check(stockOrder == std::vector<std::pair<char, int>>{{'C', 0}, {'C', 2}, {'C', 5}, {'C', 1}, {'C', 3}, {'C', 4}},
              "UpdateOcclusion, Wow.exe's own: solid chunks first, then the holed ones");
        const uint64_t bits[6] = {0, uint64_t{1} << 63, 0, kAll, test::kHighRes, 0};
        SetHoles(bits, 0);
        Check(OcclusionOf(theirs) ==
                  std::vector<std::pair<char, int>>{{'C', 0}, {'C', 1}, {'C', 2}, {'C', 3}, {'C', 4}, {'C', 5}},
              "stock, 8x8 holes: every chunk taken as solid (its 4x4 word is 0), holes hiding what lies behind");
        SetHoles(bits, 0x0001);
        Load();
        Check(OcclusionOf(theirs) ==
                  std::vector<std::pair<char, int>>{{'C', 0}, {'C', 2}, {'C', 5}, {'C', 1}, {'C', 3}, {'C', 4}},
              "UpdateOcclusion with 8x8 holes summarized: a chunk with any hole cell is not solid, the file's 4x4 word replaced");
        stock::Unstub(off::CMapChunk::ClipBufferUpdate);
    }

    // --- drawn and occluding chunks ---

    uint32_t __fastcall FakeFrustumCull(void*, void*, const CAaBox*) { return 1; }
    uint32_t __cdecl FakeQueryVolumes(CAaSphere*) { return 0; }
    uint32_t __cdecl FakeQueryBuffer(CAaBox*, uint8_t) { return 0; }
    void __cdecl FakeCullDoodads(void*, uint8_t) {}
    int16_t __cdecl FakeFadeLevel(float) { return 0; }
    void __fastcall FakeRenderPrep(CMapChunk* chunk, void*) { g_events.push_back({'R', IndexOf(chunk)}); }
    void __fastcall FakeLinkToTail(void*, void*, void* node) { g_events.push_back({'H', IndexOf(node)}); }
    void __fastcall FakeVertexPosition(CMapChunk* chunk, void*, int32_t, C3Vector* out)
    {
        g_events.push_back({'S', IndexOf(chunk)});
        *out = chunk->m_topLeftCoords;
    }
    // Far away: the solid chunk goes to no bucket (the stood-in calls are what is compared).
    float __cdecl FakeDistance(const C3Vector*) { return 1e6f; }

    using Events = std::vector<std::pair<char, int>>;

    Events CullOf(void(__cdecl* fn)(CSortEntry*, uint32_t))
    {
        static CSortEntry entry;
        Entry(entry, false);
        g_events.clear();
        fn(&entry, 5);
        return g_events;
    }

    void Culling()
    {
        const auto theirs = reinterpret_cast<void(__cdecl*)(CSortEntry*, uint32_t)>(off::CWorldScene::CullChunks);
        const uintptr_t stubbed[] = {off::CFrustum::Cull, off::CWorldOcclusion::QueryVolumes,
                                     off::CWorldOcclusion::QueryBuffer_78FDC0, off::CWorldScene::CullDoodadsExterior,
                                     off::CWorldView::GetFadeLevelForDistance, off::CMapChunk::RenderPrep,
                                     off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail,
                                     off::CMapChunk::GetVertexPosition, off::CWorldScene::DistanceToCamPlaneXY};
        const void* with[] = {reinterpret_cast<const void*>(&FakeFrustumCull), reinterpret_cast<const void*>(&FakeQueryVolumes),
                              reinterpret_cast<const void*>(&FakeQueryBuffer), reinterpret_cast<const void*>(&FakeCullDoodads),
                              reinterpret_cast<const void*>(&FakeFadeLevel), reinterpret_cast<const void*>(&FakeRenderPrep),
                              reinterpret_cast<const void*>(&FakeLinkToTail), reinterpret_cast<const void*>(&FakeVertexPosition),
                              reinterpret_cast<const void*>(&FakeDistance)};
        for (size_t i = 0; i < std::size(stubbed); ++i)
            stock::Stub(stubbed[i], with[i]);
        for (Chunk& c : g_chunks)
            c.chunk.m_renderChunk = nullptr;

        SetHoles({0, 0x0001, 0xFFFF, 0x8000, 0xFFFE, 0});
        const Events stockEvents = CullOf(theirs);
        Check(stockEvents == Events{{'R', 0}, {'S', 0}, {'R', 1}, {'H', 1}, {'H', 2}, {'R', 3}, {'H', 3},
                                    {'R', 4}, {'H', 4}, {'R', 5}, {'S', 5}},
              "CullChunks, Wow.exe's own: a chunk all holes not drawn, a holed one kept apart from the solid ones");
        const uint64_t bits[6] = {0, uint64_t{1} << 27, kAll, kAll >> 1, test::kHighRes, 0};
        SetHoles(bits, 0);
        Check(CullOf(theirs) == Events{{'R', 0}, {'S', 0}, {'R', 1}, {'S', 1}, {'R', 2}, {'S', 2}, {'R', 3}, {'S', 3},
                                       {'R', 4}, {'S', 4}, {'R', 5}, {'S', 5}},
              "stock, 8x8 holes: every chunk drawn whole and taken as solid");
        SetHoles(bits, 0xFFFF);
        Load();
        Check(CullOf(theirs) ==
                  Events{{'R', 0}, {'S', 0}, {'R', 1}, {'H', 1}, {'H', 2}, {'R', 3}, {'H', 3}, {'R', 4}, {'H', 4},
                         {'R', 5}, {'S', 5}},
              "CullChunks with 8x8 holes summarized: all 64 cells holes = not drawn, any = holed, the file's 4x4 word replaced");
        for (uintptr_t at : stubbed)
            stock::Unstub(at);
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
    *reinterpret_cast<uint32_t*>(off::CWorld::enables) |= Enable_Culling;
    Summary();
    ClipBuffer();
    Occlusion();
    Culling();
    return test::Result();
}
