// SPDX-License-Identifier: GPL-3.0-or-later
// One map's densest tiles with FarCreate, a camera walked across them: at every step and in eight directions the
// doodads the client would draw (its chunk fade walk, MPHD 0x8 included) from the lists FarCreate made, beside those
// it draws with every doodad made; each doodad's level Wow.exe's own once its model is loaded (WXL_SWEEP_MAP: one
// world/maps/<map> folder of split tiles with _obj1, its name list (listfile.csv) naming the models; skipped without).

#include "FarSweep.hpp"

#include "bind/SplitTile.hpp"
#include "far/Area.hpp"
#include "native/FarState.hpp"

namespace
{
    using namespace sweep;
    constexpr float kFarClip = 1277.0f;

    struct Tally
    {
        uint64_t steps = 0, views = 0, stockDrawn = 0, missing = 0, missingMisjudged = 0, extra = 0, outOfOrder = 0;
        uint64_t measured = 0, assumed = 0, misjudged = 0;
        std::set<uint32_t> misjudgedIds;  ///< doodads whose far box gives a lower level than their loaded model
    };

    /// The densest tile (most doodads in _obj0) and the tiles around it that have a far file.
    std::vector<std::pair<int, int>> Block(const std::string& folder, const std::string& map)
    {
        int bestX = -1, bestY = -1;
        size_t best = 0;
        wxl::corpus::Walk(folder, [](const std::string& p) { return files::EndsWithNoCase(p, "_obj0.adt"); },
                          [&](const wxl::corpus::File& f) {
                              int x, y;
                              std::string name = f.path;
                              name.replace(name.size() - 9, 5, "_obj1");
                              const size_t n = files::Records<distance::DoodadRecord>(f.bytes, "MDDF").size();
                              if (files::TileIndices(name, x, y) && n > best)
                                  best = n, bestX = x, bestY = y;
                          });
        std::vector<std::pair<int, int>> out;
        for (int y = bestY - 1; y <= bestY + 1; ++y)
            for (int x = bestX - 1; x <= bestX + 1; ++x)
            {
                std::vector<uint8_t> probe;
                if (bestX >= 0 && files::ReadWhole(TileName(folder, map, x, y, "_obj1"), probe))
                    out.emplace_back(x, y);
            }
        return out;
    }

    /// Each doodad's level as Wow.exe gives it once its model is loaded (the far box's when the pack lacks the model).
    void ClientLevels(const std::string& folder, const std::vector<Loaded>& tiles, Tally& t)
    {
        files::Names names;
        for (const Loaded& l : tiles)
            for (int32_t i = 0; i < l.area->m_doodadDefCount; ++i)
                names.Want(l.area->m_doodadDef[i].m_nameId);
        names.Read(folder + "/listfile.csv");
        if (const char* global = std::getenv("WXL_LISTFILE"); global && *global)
            names.Read(global);
        const std::string lower = files::Lower(folder);
        const std::string root = folder.substr(0, lower.rfind("/world/maps"));
        files::Files models;
        models.Index(root);
        std::map<std::string, files::LoadedModel*> loaded;
        for (const Loaded& l : tiles)
        {
            const auto* table = static_cast<const distance::AreaTable*>(bind::FindSplit(l.area)->farTable);
            for (int32_t i = 0; i < l.area->m_doodadDefCount; ++i)
            {
                const auto& r = reinterpret_cast<const distance::DoodadRecord&>(l.area->m_doodadDef[i]);
                const std::string* path = (r.flags & 0x40) ? names.Find(r.nameId) : nullptr;
                const std::string* file = path ? models.Find(*path) : nullptr;
                files::LoadedModel*& model = loaded[file ? *file : std::string()];
                if (file && !model)
                {
                    model = new files::LoadedModel;
                    if (files::ReadHeader(*file, model->header))
                        model->Bind();
                    else
                        delete model, model = nullptr;
                }
                const uint8_t estimate = table->level[i];
                if (model)
                {
                    float side;
                    g_clientLevel[r.uniqueId] = static_cast<uint8_t>(files::ClientLevel(r, *model, side));
                    ++t.measured;
                    if (estimate != distance::kUnknownLevel && g_clientLevel[r.uniqueId] > estimate)
                        ++t.misjudged, t.misjudgedIds.insert(r.uniqueId);
                }
                else
                    g_clientLevel[r.uniqueId] = estimate == distance::kUnknownLevel ? 4 : estimate, ++t.assumed;
            }
        }
    }

    bool Subsequence(const std::vector<uint32_t>& part, const std::vector<uint32_t>& whole)
    {
        size_t at = 0;
        for (uint32_t id : part)
        {
            while (at < whole.size() && whole[at] != id)
                ++at;
            if (at++ >= whole.size())
                return false;
        }
        return true;
    }

    int RunSweep(const std::string& folder, const std::string& map, bool ordered)
    {
        Tally t;
        std::vector<Loaded> tiles;
        for (const auto& [x, y] : Block(folder, map))
        {
            Loaded l;
            if (LoadTile(folder, map, x, y, l))
                tiles.push_back(l);
        }
        if (tiles.empty())
            return Check(false, "sweep: no tile of the map loads with a far table"), test::Result();
        ClientLevels(folder, tiles, t);

        // The camera's path: across the block's middle row, west to east, eye 5 yd above the middle chunk's top.
        const Loaded& middle = tiles[tiles.size() / 2];
        float midBox[6];
        ChunkBox(middle, 8 * 16 + 8, midBox);
        const float x = (midBox[0] + midBox[3]) * 0.5f, z = midBox[5] + 5.0f;
        float west = -1e9f, east = 1e9f;
        for (const Loaded& l : tiles)
            west = std::fmax(west, 17066.666f - 533.33333f * l.x), east = std::fmin(east, 17066.666f - 533.33333f * (l.x + 1));
        float camera[3] = {x, west, z};
        SetCamera(Frustum::Looking(camera, 0.0f, kFarClip));

        std::vector<std::pair<CMapChunk*, std::vector<uint32_t>>> chunks;
        for (Loaded& l : tiles)
        {
            const bind::SplitArea* split = bind::FindSplit(l.area);
            const bind::SplitFile& obj0 = split->files[bind::kObj0];
            for (uint32_t i = 0; i < 256; ++i)
            {
                float box[6];
                ChunkBox(l, i, box);
                bind::SplitChunkParts parts;
                bind::ReadObj0Chunk({static_cast<const uint8_t*>(obj0.buffer), obj0.size}, split->chunks->obj0[i], parts);
                std::vector<uint32_t> ids;
                for (uint32_t k = 0; k < (parts.doodadRefs ? parts.doodadRefCount : 0); ++k)
                    ids.push_back(l.area->m_doodadDef[parts.doodadRefs[k]].m_uniqueId);
                chunks.emplace_back(MakeChunkIn(l.area, i, box), ids);
            }
        }
        const distance::Counters& c = native::FarCounters();
        const uint64_t madeAtStart = c.atOnce;

        // Across the block, 3 km north and back, across again: one second a frame, until nothing more is made or freed
        // (at least past the free time).
        std::vector<std::pair<float, float>> path;
        for (int i = 0; i <= 24; ++i)
            path.emplace_back(x, west + (east - west) * i / 24.0f);
        for (int i = 1; i <= 15; ++i)
            path.emplace_back(x + 200.0f * i, east);
        for (int i = 14; i >= 0; --i)
            path.emplace_back(x + 200.0f * i, east);
        for (int i = 24; i >= 0; --i)
            path.emplace_back(x, west + (east - west) * i / 24.0f);
        *reinterpret_cast<float*>(off::FrameTime::s_tickTimeSec) = 1.0f;
        for (const auto& [px, py] : path)
        {
            camera[0] = px, camera[1] = py;
            SetCamera(Frustum::Looking(camera, 0.0f, kFarClip));
            for (int frame = 0; frame < 400; ++frame)
            {
                const uint64_t before = c.promoted + c.freed;
                native::FarPass();
                if (c.promoted + c.freed == before && frame > 8)
                    break;
            }
            ++t.steps;
            for (int view = 0; view < 8; ++view)
            {
                const Frustum f = Frustum::Looking(camera, view * 0.78539816f, kFarClip);
                std::set<uint32_t> stock, on;
                for (const auto& [chunk, ids] : chunks)
                {
                    float box[6];
                    native::far_state::BoxOf(chunk, box);
                    if (f.Culls(box))
                        continue;
                    const int level = distance::ChunkFadeLevel(f.PlaneDistance(box), distance::kClientInitial);
                    const std::vector<uint32_t> listed = Listed(chunk);
                    t.outOfOrder += Subsequence(listed, ids) ? 0 : 1;
                    Walk(ids, level, ordered, stock);
                    Walk(listed, level, ordered, on);
                }
                ++t.views;
                t.stockDrawn += stock.size();
                for (uint32_t id : stock)
                    if (!on.count(id))
                        ++t.missing, t.missingMisjudged += t.misjudgedIds.count(id);
                for (uint32_t id : on)
                    t.extra += stock.count(id) ? 0 : 1;
            }
        }

        // No leak: every link alive is in a chunk's list, every doodad alive is listed, the tally adds up.
        std::set<uint32_t> alive;
        uint64_t listedLinks = 0, mapObjLinks = 0;
        for (const auto& [chunk, ids] : chunks)
        {
            const std::vector<uint32_t> listed = Listed(chunk);
            listedLinks += listed.size();
            alive.insert(listed.begin(), listed.end());
            const auto& objects = chunk->m_mapObjDefLinkList;
            for (CMapBaseObjLink* link = objects.m_terminator.m_next; link && !(reinterpret_cast<uintptr_t>(link) & 1); link = link->m_refLink.m_next)
                ++mapObjLinks;
        }
        auto u = [](uint64_t v) { return static_cast<unsigned long long>(v); };
        std::printf("after the path: %llu doodad links in lists, %llu map object links, %d links alive; %zu doodads alive, %zu listed; made %llu "
                    "+ %llu - freed %llu = %llu\n", u(listedLinks), u(mapObjLinks), g_links, g_defs.size(), alive.size(), u(c.atOnce),
                    u(c.promoted), u(c.freed), u(c.atOnce + c.promoted - c.freed));
        Check(static_cast<uint64_t>(g_links) == listedLinks + mapObjLinks && g_defs.size() == alive.size() &&
                  c.atOnce + c.promoted - c.freed == listedLinks && c.freed > 0,
              "sweep: doodads freed on the way out; no link or doodad left behind, the tally adds up");
        std::printf("sweep: %zu tiles, %zu chunks, %llu doodad refs (MPHD 0x8 %s); levels from loaded models %llu, from far boxes %llu "
                    "(models absent), far boxes below the model's level %llu\n",
                    tiles.size(), chunks.size(), u(c.refs), ordered ? "on" : "off", u(t.measured), u(t.assumed), u(t.misjudged));
        std::printf("made at the start %llu of %llu refs (%.0f %%), waiting at the peak %llu, made later %llu, freed again %llu, made "
                    "late %llu, made by the guard %llu for %llu models\n",
                    u(madeAtStart), u(c.refs), c.refs ? 100.0 * madeAtStart / c.refs : 0.0, u(c.waitingPeak), u(c.promoted), u(c.freed),
                    u(c.late), u(c.byGuard), u(c.guardModels));
        std::printf("%llu steps (across, 3 km away and back, across) x 8 views: %llu doodads drawn with all made; with FarCreate %llu missing (%llu of them before the "
                    "guard caught their model), %llu more; %llu lists out of file order\n",
                    u(t.steps), u(t.stockDrawn), u(t.missing), u(t.missingMisjudged), u(t.extra), u(t.outOfOrder));
        Check(c.refs > 0 && madeAtStart < c.refs, "sweep: tiles loaded, doodads waiting at the start");
        Check(t.extra == 0, "sweep: never a doodad drawn that the client would not draw");
        Check(t.missing == t.missingMisjudged, "sweep: the same doodads drawn at every step and in every direction as with all made, "
              "but those whose far box misjudges their model before the guard catches it");
        Check(t.outOfOrder == 0, "sweep: every chunk's list in file order");
        return test::Result();
    }
}

int main(int argc, char** argv)
{
    const char* exe = wxl::stock::ExePath(argc, argv);
    const char* mapFolder = std::getenv("WXL_SWEEP_MAP");
    if (!exe || !mapFolder || !*mapFolder)
    {
        std::printf("no Wow.exe or no WXL_SWEEP_MAP: skipped\n");
        return wxl::stock::kSkipped;
    }
    std::string why;
    if (!wxl::stock::Map(exe, why))
        return Check(false, why.c_str()), test::Result();
    harness::Install();
    farfix::Install();
    wxl::stock::Unstub(off::TSList_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH_TSGetExplicitLink_DBCache_GuildStats_C_int_HASHKEY_INT_DBCACHEHASH::LinkToTail);
    wxl::stock::Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
    wxl::stock::Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
    wxl::stock::Stub(off::SMemAlloc, reinterpret_cast<const void*>(&Alloc));
    wxl::stock::Stub(off::Liquid::CAreaData::ctor, reinterpret_cast<const void*>(&LiquidCtor));
    wxl::stock::Stub(off::Liquid::CAreaData::SetData, reinterpret_cast<const void*>(&LiquidSetData));
    wxl::stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&MapObjHash));
    native::g_far = {true, 150.0f, 256, true, 5.0f, 100.0f};
    Loading(false);

    const std::string folder = mapFolder;
    const std::string map = folder.substr(folder.find_last_of("/\\") + 1);
    std::vector<uint8_t> wdt;
    files::ReadWhole(folder + "/" + map + ".wdt", wdt);
    const auto mphd = files::Records<uint32_t>(wdt, "MPHD");
    const bool ordered = !mphd.empty() && (mphd[0] & 0x8);
    Ordered(ordered);
    return RunSweep(folder, map, ordered);
}
