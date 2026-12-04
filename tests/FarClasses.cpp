// SPDX-License-Identifier: GPL-3.0-or-later
// A far doodad's fade level from its far bounds (MLDX) beside the one Wow.exe gives it once its model is loaded: the
// placement made as the client makes it, its model's header bounds handed to Wow.exe's own CMapDoodadDef::UpdateBounds
// (map folders: WXL_CORPUS_DIR, ';' between; names: each map's name list listfile.csv, then WXL_LISTFILE).

#include "Check.hpp"
#include "FarClient.hpp"
#include "FarModels.hpp"
#include "StockImage.hpp"
#include "far/Obj1.hpp"
#include "far/Select.hpp"
#include "gen/Types.gen.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    using namespace wxl_modern_adt::distance;
    using test::Check;
    using test::farfiles::Tile;

    constexpr uint16_t kNameIsFileId = 0x40;
    using test::farfiles::LoadedModel;
    using test::farfiles::ClientLevel;

    std::string ModelRoot(const std::string& folder)
    {
        const std::string lower = test::farfiles::Lower(folder);
        const size_t at = lower.rfind("/world/maps");
        return at != std::string::npos && at + 11 >= lower.size() - 1 ? folder.substr(0, at) : folder;
    }

    std::string NearName(const Tile& tile, uint32_t nameId)
    {
        const auto offsets = test::farfiles::Records<uint32_t>(tile.obj0, "MMID");
        const auto names = test::farfiles::Records<char>(tile.obj0, "MMDX");
        if (nameId >= offsets.size() || offsets[nameId] >= names.size())
            return {};
        const char* at = names.data() + offsets[nameId];
        return test::farfiles::Lower(std::string(at, strnlen(at, names.size() - offsets[nameId])));
    }

    struct Counts
    {
        uint64_t records = 0, noBounds = 0, unnamed = 0, absent = 0, badHeader = 0, compared = 0;
        uint64_t same = 0, larger = 0, smaller = 0, safeSmaller = 0;
        uint64_t pairs[5][5] = {};
        std::vector<float> ratios;
        std::vector<std::string> examples;
        std::set<std::string> unsafeModels;
    };
}

int main(int argc, char** argv)
{
    const std::vector<std::string> folders = test::farfiles::Folders(std::getenv("WXL_CORPUS_DIR"));
    const char* exe = stock::ExePath(argc, argv);
    if (folders.empty() || !exe)
    {
        std::printf("no corpus (WXL_CORPUS_DIR) or no Wow.exe (argument or WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        Check(false, why.c_str());
        return test::Result();
    }

    // Pass 1: the ids to name; each map's own name list first, then the global one.
    test::farfiles::Names names;
    std::vector<std::string> listfiles;
    bool read = test::farfiles::EachTile(folders, [&](Tile& tile) {
        for (const DoodadRecord& r : ReadFarSet(tile.obj1).doodads)
            if (r.flags & kNameIsFileId)
                names.Want(r.nameId);
        const std::string list = tile.folder + "/" + tile.map + "/listfile.csv";
        if (std::find(listfiles.begin(), listfiles.end(), list) == listfiles.end())
            listfiles.push_back(list);
    });
    if (const char* global = std::getenv("WXL_LISTFILE"); global && *global)
        listfiles.push_back(global);
    for (const std::string& list : listfiles)
        names.Read(list);
    test::farfiles::Files files;
    for (const std::string& folder : folders)
        files.Index(ModelRoot(folder));
    std::printf("models: %zu ids named of %zu, %zu model files indexed\n", names.Named(), names.Wanted(), files.Size());

    // Pass 2: every far doodad with bounds, its level from MLDX beside Wow.exe's from the model.
    std::map<std::string, LoadedModel*> models;
    Counts c;
    const Thresholds& t = kClientInitial;
    read = test::farfiles::EachTile(folders, [&](Tile& tile) {
        const FarSet set = ReadFarSet(tile.obj1);
        for (size_t i = 0; i < set.doodads.size(); ++i)
        {
            const DoodadRecord& r = set.doodads[i];
            ++c.records;
            if (set.doodadBounds.empty())
            {
                ++c.noBounds;
                continue;
            }
            std::string path;
            if (r.flags & kNameIsFileId)
            {
                const std::string* name = names.Find(r.nameId);
                path = name ? *name : std::string();
            }
            else
                path = NearName(tile, r.nameId);
            if (path.empty())
            {
                ++c.unnamed;
                continue;
            }
            if (test::farfiles::EndsWithNoCase(path, ".mdx") || test::farfiles::EndsWithNoCase(path, ".mdl"))
                path = path.substr(0, path.size() - 4) + ".m2";
            auto [at, fresh] = models.try_emplace(path, nullptr);
            if (fresh)
            {
                const std::string* file = files.Find(path);
                auto* model = new LoadedModel;
                if (file && test::farfiles::ReadHeader(*file, model->header))
                    model->Bind(), at->second = model;
                else
                    delete model, at->second = reinterpret_cast<LoadedModel*>(file ? 1 : 0);
            }
            if (reinterpret_cast<uintptr_t>(at->second) <= 1)
            {
                ++(at->second ? c.badHeader : c.absent);
                continue;
            }
            float clientSide = 0.0f;
            const int client = ClientLevel(r, *at->second, clientSide);
            const float side = set.doodadBounds[i].LargestSide();
            const int ours = SizeLevel(side, t);
            const int safe = SafeSizeLevel(side, t, Rules{}.sizeShare);
            ++c.compared;
            ++c.pairs[std::min(ours, 4)][std::min(client, 4)];
            ++(ours == client ? c.same : ours > client ? c.larger : c.smaller);
            if (safe < client)
            {
                ++c.safeSmaller;
                c.unsafeModels.insert(path);
                if (c.examples.size() < 10)
                {
                    char line[320];
                    std::snprintf(line, sizeof line, "%s uid %u: far side %.2f (level %d), client side %.2f (level %d)",
                                  path.c_str(), r.uniqueId, side, safe, clientSide, client);
                    c.examples.push_back(line);
                }
            }
            if (clientSide > 0.0f && (c.compared % 16) == 0)
                c.ratios.push_back(side / clientSide);
        }
    }) && read;

    auto u = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    std::printf("far doodads %llu: without bounds %llu, unnamed %llu, model not in the corpus %llu, header unreadable %llu, "
                "compared %llu\n", u(c.records), u(c.noBounds), u(c.unnamed), u(c.absent), u(c.badHeader), u(c.compared));
    std::printf("levels: same %llu, far larger %llu, far smaller %llu; with a tenth of safety, far smaller %llu\n",
                u(c.same), u(c.larger), u(c.smaller), u(c.safeSmaller));
    std::printf("level pairs (far row, client column):\n");
    for (int a = 0; a < 5; ++a)
        std::printf("  %d: %10llu %10llu %10llu %10llu %10llu\n", a, u(c.pairs[a][0]), u(c.pairs[a][1]), u(c.pairs[a][2]),
                    u(c.pairs[a][3]), u(c.pairs[a][4]));
    std::sort(c.ratios.begin(), c.ratios.end());
    if (!c.ratios.empty())
    {
        auto q = [&](double p) { return c.ratios[static_cast<size_t>(p * (c.ratios.size() - 1))]; };
        std::printf("far side / client side (1 in 16): p1 %.3f p10 %.3f p50 %.3f p90 %.3f p99 %.3f\n", q(0.01), q(0.1), q(0.5),
                    q(0.9), q(0.99));
    }
    for (const std::string& line : c.examples)
        std::printf("  smaller: %s\n", line.c_str());
    std::printf("models whose loaded box passes their far box by more than a tenth: %zu\n", c.unsafeModels.size());
    for (const std::string& model : c.unsafeModels)
        std::printf("  %s\n", model.c_str());
    Check(read && c.compared > 0, "corpus: folders read, far doodads compared with their loaded models");
    Check(c.same * 1000 >= c.compared * 999, "levels: the far bounds give Wow.exe's own level for 99.9 % of placements");
    Check(c.safeSmaller * 1000 <= c.compared, "levels: with a tenth of safety, at most 0.1 % sorted below Wow.exe's level (their models listed)");
    return test::Result();
}
