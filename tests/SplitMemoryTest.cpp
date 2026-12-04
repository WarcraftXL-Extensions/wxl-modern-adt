// SPDX-License-Identifier: GPL-3.0-or-later
// A split tile's memory (kept bytes per tile against root + _tex0 + _obj0 + 8 KB, peak with N areas, nothing after
// the free) and its reads' lifetime (purged or freed with reads in flight: nothing processed, nothing left).

#include "Check.hpp"
#include "SplitFixture.hpp"
#include "SplitHarness.hpp"
#include "bind/SplitArea.hpp"
#include "native/SplitReads.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    using namespace harness;
    using test::Check;

    constexpr uint32_t kSideBudget = 8 * 1024;
    constexpr int kAreas = 9;

    std::string NameOf(int32_t x, int32_t y, const char* part = "")
    {
        char name[260];
        std::snprintf(name, sizeof name, "World\\Maps\\Split\\Split_%d_%d%s.adt", x, y, part);
        return name;
    }

    CMapArea* Begin(int32_t x, int32_t y)
    {
        CMapArea* area = NewArea(x, y);
        native::CMapArea_Load(area, nullptr, NameOf(x, y).c_str());
        return area;
    }

    /// The client's FreeArea as it touches what is tested: its destructor frees the root's buffer, then the
    /// extension's observer releases the rest.
    void Free(CMapArea* area)
    {
        if (area->m_fileBuffer)
            fake::FreeBuffer(area->m_fileBuffer, area->m_fileSize);
        native::ReleaseTileParts(area);
        std::free(area);
    }

    void Memory(const split::Split& files)
    {
        const uint64_t fileBytes = files.root.size() + files.tex0.size() + files.obj0.size();
        std::vector<CMapArea*> areas;
        for (int i = 0; i < kAreas; ++i)
            areas.push_back(Begin(20 + i % 3, 20 + i / 3));
        fake::Drain();
        const bind::SplitMemory now = bind::SplitMemoryNow();
        const uint64_t kept = now.root + now.tex0 + now.obj0 + now.side;
        const uint64_t perTile = kept / kAreas, sidePerTile = now.side / kAreas;
        std::printf("     per tile: root %u + tex0 %u + obj0 %u = %llu file bytes; kept %llu (side %llu: chunk block %u, names %u)\n",
                    static_cast<unsigned>(files.root.size()), static_cast<unsigned>(files.tex0.size()),
                    static_cast<unsigned>(files.obj0.size()), static_cast<unsigned long long>(fileBytes),
                    static_cast<unsigned long long>(perTile), static_cast<unsigned long long>(sidePerTile),
                    static_cast<unsigned>(sizeof(bind::SplitChunks)), bind::FindSplit(areas[0])->namesSize);
        Check(now.root == kAreas * files.root.size() && now.tex0 == kAreas * files.tex0.size() && now.obj0 == kAreas * files.obj0.size(),
              "memory: each file kept once per tile (adt.root, adt.tex0, adt.obj0), no copy");
        Check(perTile <= fileBytes + kSideBudget, "memory: kept per tile <= root + _tex0 + _obj0 + 8 KB");
        Check(fake::g_buffers == 3 * kAreas, "memory: three buffers a tile, the client's allocator's");
        for (CMapArea* area : areas)
            Free(area);
        const bind::SplitMemory after = bind::SplitMemoryNow();
        std::printf("     peak with %d areas: %llu bytes (root %llu, tex0 %llu, obj0 %llu, side %llu)\n", kAreas,
                    static_cast<unsigned long long>(after.peakRoot + after.peakTex0 + after.peakObj0 + after.peakSide),
                    static_cast<unsigned long long>(after.peakRoot), static_cast<unsigned long long>(after.peakTex0),
                    static_cast<unsigned long long>(after.peakObj0), static_cast<unsigned long long>(after.peakSide));
        Check(after.root + after.tex0 + after.obj0 + after.side == 0 && fake::g_buffers == 0 && bind::SplitAreasInUse() == 0,
              "memory: nothing kept after FreeArea (accounts at 0, every buffer freed, no slot left)");
        Check(after.peakRoot + after.peakTex0 + after.peakObj0 + after.peakSide == kept, "memory: the peak is the N areas' kept bytes");
    }

    void Lifetime()
    {
        // Purged before any read ran: every read cancelled at once, every buffer freed, nothing processed.
        CMapArea* a = Begin(20, 20);
        Check(fake::g_queue.size() == 3 && a->m_asyncObject, "lifetime: a split tile queues three reads, the root's first");
        native::CancelTileParts(a);
        Free(a);
        fake::Drain();
        Check(fake::g_queue.empty() && fake::g_objects == 0 && fake::g_buffers == 0 && bind::SplitAreasInUse() == 0,
              "lifetime: purged with three reads queued: all cancelled, buffers freed, nothing processed after");

        // The root in, _tex0 current when purged: the client sees _tex0 in flight; its cancel frees it when it ends.
        a = Begin(21, 20);
        CAsyncObject* root = fake::Start();
        fake::Finish(root);
        CAsyncObject* tex0 = fake::Start();
        Check(a->m_asyncObject == tex0 && !a->m_chunkInfo, "lifetime: root in: the area waits on its next read, not processed yet");
        native::CancelTileParts(a);
        Check(!a->m_asyncObject && a->m_fileBuffer, "lifetime: purged: the area has no read in flight, the root's buffer is the area's");
        Free(a);
        fake::Finish(tex0);
        Check(fake::g_objects == 0 && fake::g_buffers == 0 && fake::g_queue.empty(),
              "lifetime: the current read's end freed its buffer (the client's cancel callback), no callback of ours ran");

        // The root current when purged: as the client's own Purge, its buffer goes with the read.
        a = Begin(22, 20);
        root = fake::Start();
        native::CancelTileParts(a);
        Check(!a->m_fileBuffer && !a->m_asyncObject, "lifetime: root current when purged: its buffer left to its read");
        Free(a);
        fake::Finish(root);
        Check(fake::g_objects == 0 && fake::g_buffers == 0 && bind::SplitAreasInUse() == 0, "lifetime: and freed when that read ended");

        // Freed with reads in flight and no purge: cancelled by the release too.
        a = Begin(20, 21);
        fake::Finish(fake::Start());
        Free(a);
        fake::Drain();
        Check(fake::g_objects == 0 && fake::g_buffers == 0 && bind::SplitAreasInUse() == 0,
              "lifetime: freed with _tex0/_obj0 in flight: their reads cancelled, nothing left");

        // Reads ending out of order: processed once, when the last is in.
        a = Begin(21, 21);
        CAsyncObject* r = fake::Start();
        CAsyncObject* t = fake::Start();
        CAsyncObject* o = fake::Start();
        fake::Finish(o);
        fake::Finish(t);
        Check(a->m_asyncObject == r && !a->m_chunkInfo, "lifetime: _obj0 and _tex0 in first: the area still waits on its root");
        fake::Finish(r);
        Check(!a->m_asyncObject && a->m_chunkInfo && g_textures[a].size() == 3, "lifetime: the root last: processed then, once");
        Free(a);
        Check(fake::g_objects == 0 && fake::g_buffers == 0 && fake::g_opened == 0, "lifetime: every file closed, every object and buffer gone");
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

    const split::Split files = split::SplitFiles(false);
    for (int y = 20; y < 23; ++y)
        for (int x = 20; x < 23; ++x)
        {
            fake::g_files[NameOf(x, y)] = files.root;
            fake::g_files[NameOf(x, y, "_tex0")] = files.tex0;
            fake::g_files[NameOf(x, y, "_obj0")] = files.obj0;
        }
    Memory(files);
    Lifetime();
    return test::Result();
}
