// SPDX-License-Identifier: GPL-3.0-or-later
// The split tiles' table past any count of areas the client can hold (its own table is 64 x 64), and a tile that
// cannot be taken (no memory for its state or its chunks' block, a root without chunk or cut short) refused whole: an
// empty tile in the area's own buffer, read by the client's functions and the natives alike, counted, nothing left.
//
// Before the table lost its bound (128 states), the 129th split tile was read by the client's one-file reading: its
// chunk index 8 bytes into the root's header, chunk 0 the file's first bytes (MVER as an MCNK of 4 bytes, no heights:
// CMapChunk::CreateBounds 0x007C5220 then reads them at address 0), chunk 255 at 0x42360000 past the buffer.

#include "Check.hpp"
#include "SplitFixture.hpp"
#include "SplitHarness.hpp"
#include "bind/EmptyTile.hpp"
#include "bind/SplitArea.hpp"
#include "native/Originals.hpp"
#include "native/SplitReads.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    using namespace harness;
    using test::Check;

    // One more than the client's area table holds (CMap::m_areaTable, 64 x 64).
    constexpr uint32_t kStates = 4097;

    std::string NameOf(int32_t x, int32_t y, const char* part = "")
    {
        char name[260];
        std::snprintf(name, sizeof name, "World\\Maps\\Split\\Split_%d_%d%s.adt", x, y, part);
        return name;
    }

    void Files(int32_t x, int32_t y, const split::Bytes& root, const split::Bytes* tex0, const split::Bytes* obj0)
    {
        fake::g_files[NameOf(x, y)] = root;
        if (tex0)
            fake::g_files[NameOf(x, y, "_tex0")] = *tex0;
        if (obj0)
            fake::g_files[NameOf(x, y, "_obj0")] = *obj0;
    }

    CMapArea* Begin(int32_t x, int32_t y)
    {
        CMapArea* area = NewArea(x, y);
        native::CMapArea_Load(area, nullptr, NameOf(x, y).c_str());
        return area;
    }

    /// The client's FreeArea as it touches what is tested (the destructor frees the area's buffer, then the observer).
    void Free(CMapArea* area)
    {
        if (area->m_fileBuffer)
            fake::FreeBuffer(area->m_fileBuffer, area->m_fileSize);
        native::ReleaseTileParts(area);
        g_textures.erase(area);
        std::free(area);
    }

    /// The client's own ProcessIffChunks behind its stand-in, for the native wrap: unstubbed for the call, stood in
    /// for again after (the stock kit gives no trampoline).
    void __fastcall ClientAreaChunks(CMapArea* area, void* edx)
    {
        stock::Unstub(off::CMapArea::ProcessIffChunks);
        reinterpret_cast<void(__fastcall*)(CMapArea*, void*)>(off::CMapArea::ProcessIffChunks)(area, edx);
        stock::Stub(off::CMapArea::ProcessIffChunks, reinterpret_cast<const void*>(&native::CMapArea_ProcessIffChunks));
    native::g_original.areaChunks = &ClientAreaChunks;
    }

    uint64_t Kept()
    {
        const bind::SplitMemory now = bind::SplitMemoryNow();
        return now.root + now.tex0 + now.obj0 + now.side;
    }

    /// More states than the client can hold areas: each its own, found again, freed in any order.
    void NoBound(const split::Split& files)
    {
        static char keys[kStates * 8];
        std::vector<bind::SplitArea*> states;
        bool taken = true, distinct = true;
        for (uint32_t i = 0; i < kStates; ++i)
        {
            bind::SplitArea* split = bind::BeginSplit(&keys[i * 8]);
            taken = taken && split && split->area == &keys[i * 8];
            states.push_back(split);
        }
        Check(taken && bind::SplitAreasInUse() == kStates, "no bound: 4097 states taken, one more than the client's 64 x 64 areas");
        bool found = true;
        for (uint32_t i = 0; i < kStates; ++i)
        {
            found = found && bind::FindSplit(&keys[i * 8]) == states[i] && bind::BeginSplit(&keys[i * 8]) == states[i];
            distinct = distinct && (i == 0 || states[i] != states[i - 1]);
            for (const bind::SplitFile& file : states[i]->files)
                found = found && bind::SplitOf(&file) == states[i];
        }
        Check(found && distinct && bind::SplitAreasInUse() == kStates, "no bound: each area finds its own state, a second begin gives the same");
        Check(!bind::FindSplit(&keys[1]) && !bind::FindSplit(&files) && !bind::FindSplit(nullptr) && !bind::BeginSplit(nullptr),
              "no bound: no state for an address that began none, none for no area");

        // A real split tile while 4097 others are held: its three reads, its own tables.
        CMapArea* area = Begin(20, 20);
        Check(fake::g_queue.size() == 3, "no bound: with 4097 states held, one more split tile queues its three reads");
        fake::Drain();
        const bind::SplitArea* split = bind::FindSplit(area);
        Check(split && split->chunks && area->m_chunkInfo == split->chunks->info && g_textures[area].size() == 3,
              "no bound: and is processed as a split tile (its chunk index the side block's, its textures _tex0's)");
        const bind::SplitCounts counts = bind::SplitCountsNow();
        Check(counts.live == kStates + 1 && counts.peak == kStates + 1 && counts.noState == 0 && counts.refused == 0,
              "no bound: counted (4098 held, 4098 at most, none without state, none refused)");
        Free(area);

        // Freed in another order than taken: every chain is left whole.
        for (uint32_t i = 1; i < kStates; i += 2)
            bind::EndSplit(states[i]);
        bool others = true;
        for (uint32_t i = 0; i < kStates; ++i)
            others = others && (bind::FindSplit(&keys[i * 8]) != nullptr) == (i % 2 == 0);
        Check(others && bind::SplitAreasInUse() == (kStates + 1) / 2, "no bound: every other state freed, the others still found");
        for (uint32_t i = 0; i < kStates; i += 2)
            bind::EndSplit(states[i]);
        Check(bind::SplitAreasInUse() == 0 && !bind::AnySplit() && Kept() == 0 && bind::SplitCountsNow().peak == kStates + 1,
              "no bound: all freed: no state left, the accounts at 0, the peak kept for the log");
        bind::ResetSplitPeak();
        Check(bind::SplitCountsNow().peak == 0, "no bound: the peak starts again once told");
    }

    /// The area's fields are an empty tile's: the index in its own buffer, every chunk the one hole, nothing else.
    bool EmptyFields(const CMapArea* area)
    {
        const uint8_t* buffer = static_cast<const uint8_t*>(area->m_fileBuffer);
        bool ok = buffer && static_cast<uint32_t>(area->m_fileSize) >= bind::kEmptyTileBytes &&
                  reinterpret_cast<const uint8_t*>(area->m_chunkInfo) == buffer && area->m_header == bind::EmptyTileHeader() &&
                  !area->m_doodadDef && !area->m_mapObjDef && !area->m_doodadDefCount && !area->m_mapObjDefCount && !area->m_m2FileNames &&
                  !area->m_wmoFileNames && !area->m_modelFilenamesOffsets && !area->m_wmoFilenamesOffsets && !area->m_flyingBbox &&
                  !area->m_textureFlags && !area->m_liquid;
        for (uint32_t i = 0; ok && i < bind::kChunks; ++i)
        {
            const SMChunkInfo& info = area->m_chunkInfo[i];
            ok = info.m_offset >= bind::kChunks * sizeof(SMChunkInfo) && uint64_t{info.m_offset} + info.m_size <= bind::kEmptyTileBytes &&
                 info.m_size == bind::kEmptyChunkBytes && !info.m_flags && std::memcmp(buffer + info.m_offset, "KNCM", 4) == 0;
        }
        return ok;
    }

    /// Every chunk of an empty tile through a chunk reader: flat heights, normals, a hole everywhere, nothing made.
    bool EmptyChunks(CMapArea* area, ChunkChunks chunks, ChunkRefs refs)
    {
        const std::vector<uint8_t> flat(145 * 4, 0);
        bool ok = true;
        for (uint32_t i = 0; ok && i < bind::kChunks; ++i)
        {
            const ChunkView view = ReadChunk(area, i, chunks, refs);
            ok = view.heights == flat && view.normals.size() == 448 && view.normals[2] == 127 && view.layerCount == 0 && view.layers.empty() &&
                 view.alpha.empty() && view.shadow.empty() && view.indices.empty() && view.made.empty();
        }
        return ok;
    }

    /// A chunk of an empty tile as CMapArea::PrepareChunk and CMapChunk::Create (0x007D6B30, 0x007C64B0) lay it, through
    /// Wow.exe's own reader and CMapChunk::CreateBounds (0x007C5220: it read the heights at address 0 before): a flat box
    /// of one chunk's side at height 0.
    bool EmptyBounds(CMapArea* area, uint32_t i)
    {
        static CMapChunk chunk;
        static CMapBaseObjLink parent;
        std::memset(&chunk, 0, sizeof chunk);
        std::memset(&parent, 0, sizeof parent);
        parent.m_ref = area;
        chunk.m_parentLinkList.m_terminator.m_next = &parent;
        chunk.m_aIndex = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
        chunk.m_cOffset = {chunk.m_aIndex.x + 16 * area->m_index.x, chunk.m_aIndex.y + 16 * area->m_index.y};
        chunk.m_chunkInfoBeginPtr = static_cast<uint8_t*>(area->m_fileBuffer) + area->m_chunkInfo[i].m_offset;
        StockChunks()(&chunk, nullptr, true);
        if (!chunk.m_height || !chunk.m_normals || !chunk.m_header)
            return false;
        chunk.m_topLeftCoords.z = chunk.m_header->m_position.z;
        reinterpret_cast<off::CMapChunk::CreateBoundsFn>(off::CMapChunk::CreateBounds)(&chunk, nullptr);
        const float side = chunk.m_bbox.t.x - chunk.m_bbox.b.x;
        return chunk.m_bbox.b.z == 0.0f && chunk.m_bbox.t.z == 0.0f && side > 33.3f && side < 33.4f && chunk.m_header->m_holes == 0xFFFF &&
               !chunk.m_layers && !chunk.m_liquid && !chunk.m_shadowMap && !chunk.m_mcrfPtr && !chunk.m_soundEmitters;
    }

    /// A refused area is the client's to read: checked, then freed with nothing left.
    void Refused(CMapArea* area, uint32_t refusedBefore, const char* fields, const char* natives, const char* stocks, const char* left)
    {
        Check(EmptyFields(area) && !bind::FindSplit(area) && bind::SplitCountsNow().refused == refusedBefore + 1 && g_textures[area].empty() &&
                  !area->m_asyncObject && fake::g_queue.empty(),
              fields);
        Check(EmptyChunks(area, &native::CMapChunk_ProcessIffChunks, &native::CMapChunk_CreateRefs), natives);
        Check(EmptyChunks(area, StockChunks(), StockRefs()) && EmptyBounds(area, 0) && EmptyBounds(area, 255), stocks);
        Check(fake::g_buffers == 1 && fake::g_objects == 0 && fake::g_opened == 0 && bind::SplitAreasInUse() == 0 && Kept() == 0, left);
        Free(area);
    }

    void Refusals(const split::Split& files)
    {
        // No state at the load nor when processed (as out of memory): the root read alone, then refused.
        Files(21, 20, files.root, &files.tex0, &files.obj0);
        bind::FailSplits(2, 0);
        uint32_t refused = bind::SplitCountsNow().refused;
        CMapArea* area = Begin(21, 20);
        Check(fake::g_queue.size() == 1 && fake::g_opened == 1 && bind::SplitCountsNow().noState == 1 && !bind::FindSplit(area),
              "no state: the tile's root is read alone, its _tex0 and _obj0 closed, counted");
        const uint8_t* header = static_cast<const uint8_t*>(area->m_fileBuffer) + 12 + 8;
        fake::Drain();
        Check(bind::SplitCountsNow().noState == 2 && reinterpret_cast<const uint8_t*>(area->m_chunkInfo) != header + 8 &&
                  reinterpret_cast<const uint8_t*>(area->m_header) != header,
              "no state: asked again when processed; the root's header is not taken for a chunk index (the client's reading of a root without MCIN)");
        Refused(area, refused, "no state: the tile refused: an empty tile in the area's own buffer, counted, no texture, no placement",
                "no state: its 256 chunks through the natives: flat, a hole everywhere, no layer, nothing placed",
                "no state: its 256 chunks through Wow.exe's own chunk functions: the same",
                "no state: one buffer (the area's), no read, no file, no state left");

        // A state, but no block for its chunks (as out of memory).
        bind::FailSplits(0, 1);
        refused = bind::SplitCountsNow().refused;
        area = Begin(21, 20);
        Check(fake::g_queue.size() == 3 && bind::FindSplit(area), "no chunk block: the tile's three reads queued, its state held");
        fake::Drain();
        Refused(area, refused, "no chunk block: the tile refused: an empty tile, its state gone",
                "no chunk block: its 256 chunks through the natives: empty", "no chunk block: through Wow.exe's own chunk functions: empty",
                "no chunk block: _tex0's and _obj0's buffers freed, the accounts at 0");

        // A root without a chunk, too short to hold an empty tile: a buffer of the client's allocator in its place.
        split::Bytes bare;
        split::Put(bare, "MVER", {18, 0, 0, 0});
        split::Put(bare, "MHDR", split::Bytes(64));
        Files(22, 20, bare, &files.tex0, &files.obj0);
        refused = bind::SplitCountsNow().refused;
        area = Begin(22, 20);
        fake::Drain();
        Check(static_cast<uint32_t>(area->m_fileSize) == bind::kEmptyTileBytes, "no chunk: a root of 84 bytes gets a buffer of an empty tile's size");
        Refused(area, refused, "no chunk: the tile refused (no first chunk to repeat): an empty tile", "no chunk: its 256 chunks through the natives: empty",
                "no chunk: through Wow.exe's own chunk functions: empty", "no chunk: the root's first buffer and the other files' freed, one left");

        // The same root, long enough: the empty tile is laid in the root's own buffer.
        bare.resize(bare.size() + 3 * bind::kEmptyTileBytes);
        Files(22, 20, bare, nullptr, nullptr);
        fake::g_files.erase(NameOf(22, 20, "_tex0"));
        fake::g_files.erase(NameOf(22, 20, "_obj0"));
        refused = bind::SplitCountsNow().refused;
        area = Begin(22, 20);
        const void* buffer = area->m_fileBuffer;
        fake::Drain();
        Check(area->m_fileBuffer == buffer && static_cast<size_t>(area->m_fileSize) == bare.size(), "no chunk, alone: the area keeps its root's buffer");
        Refused(area, refused, "no chunk, alone: the tile refused: an empty tile over the root's bytes", "no chunk, alone: its 256 chunks through the natives: empty",
                "no chunk, alone: through Wow.exe's own chunk functions: empty", "no chunk, alone: one buffer left, no state");

        // A root cut short before its header (4 bytes): neither its version chunk nor its header is read.
        Files(23, 20, split::Bytes{'R', 'E', 'V', 'M'}, nullptr, nullptr);
        refused = bind::SplitCountsNow().refused;
        area = Begin(23, 20);
        fake::Drain();
        Refused(area, refused, "cut short: a root of 4 bytes refused: an empty tile", "cut short: its 256 chunks through the natives: empty",
                "cut short: through Wow.exe's own chunk functions: empty", "cut short: one buffer left");

        // The tiles that can be read are not touched: a one-file tile by the client's reading, a split one as before.
        const split::Bytes oneFile = split::OneFile();
        Files(24, 20, oneFile, nullptr, nullptr);
        refused = bind::SplitCountsNow().refused;
        area = Begin(24, 20);
        fake::Drain();
        const uint8_t* data = static_cast<const uint8_t*>(area->m_fileBuffer) + 12 + 8;
        Check(reinterpret_cast<const uint8_t*>(area->m_header) == data &&
                  reinterpret_cast<const uint8_t*>(area->m_chunkInfo) == data + area->m_header->m_mcin + 8 && !bind::FindSplit(area) &&
                  g_textures[area].size() == 3 && bind::SplitCountsNow().refused == refused,
              "others: a one-file tile is read as the client reads it (its MCIN), not refused, without state");
        Free(area);
        area = Begin(21, 20);
        fake::Drain();
        Check(bind::FindSplit(area) && area->m_chunkInfo == bind::FindSplit(area)->chunks->info && bind::SplitCountsNow().refused == refused,
              "others: the split tile refused above for want of memory is taken whole once memory is had");
        Free(area);
        Check(fake::g_buffers == 0 && fake::g_objects == 0 && fake::g_opened == 0 && bind::SplitAreasInUse() == 0 && Kept() == 0,
              "others: every buffer, read, file and state gone");
        const bind::SplitCounts counts = bind::SplitCountsNow();
        std::printf("     counts: %u held, %u at most since told, %u without state, %u refused\n", counts.live, counts.peak, counts.noState, counts.refused);
        Check(counts.refused == 5 && counts.noState == 2, "counts: five tiles refused, two states not had");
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
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapPath), "World\\Maps\\Split");
    std::strcpy(reinterpret_cast<char*>(off::CMap::mapName), "Split");
    fake::Install(reinterpret_cast<const void*>(&native::CMapArea_AsyncCallback));
    harness::Install();
    // As in the game: the area callback's own processing of a tile read alone reaches the native one through its hook.
    stock::Stub(off::CMapArea::ProcessIffChunks, reinterpret_cast<const void*>(&native::CMapArea_ProcessIffChunks));
    native::g_original.areaChunks = &ClientAreaChunks;

    const split::Split files = split::SplitFiles(false);
    Files(20, 20, files.root, &files.tex0, &files.obj0);
    NoBound(files);
    Refusals(files);
    return test::Result();
}
