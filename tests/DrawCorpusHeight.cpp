// SPDX-License-Identifier: GPL-3.0-or-later
// The corpus walk's height blend report: the _h textures the tiles look for, found in the archive folders or not, their GPU bytes
// a tile and in all, and the draws a chunk takes.

#include "DrawCorpus.hpp"

#include "draw/ProgramSlots.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace draw_corpus
{
    namespace
    {
        /// GPU bytes of a BLP2 (every mip it holds: DXT as stored, palette and BGRA at 4 bytes a texel), or 0.
        uint64_t BlpBytes(const std::string& path)
        {
            std::vector<uint8_t> head;
            std::ifstream in(path, std::ios::binary);
            head.resize(148);
            if (!in.read(reinterpret_cast<char*>(head.data()), 148) || std::memcmp(head.data(), "BLP2", 4) != 0)
                return 0;
            const uint8_t encoding = head[8];
            uint32_t w, h, sizes[16];
            std::memcpy(&w, head.data() + 12, 4), std::memcpy(&h, head.data() + 16, 4), std::memcpy(sizes, head.data() + 84, 64);
            uint64_t bytes = 0;
            for (int m = 0; m < 16 && sizes[m]; ++m) {
                const uint32_t mw = std::max(1u, w >> m), mh = std::max(1u, h >> m);
                bytes += encoding == 2 ? sizes[m] : uint64_t{mw} * mh * 4;
            }
            return bytes;
        }

        /// The archive root of a world/maps folder, every file under its tileset folder by lowercase relative path.
        std::map<std::string, std::string> TilesetFiles(const std::string& root)
        {
            std::map<std::string, std::string> out;
            std::error_code ec;
            for (const auto& top : std::filesystem::directory_iterator(root, ec)) {
                if (Lower(top.path().filename().string()) != "tileset")
                    continue;
                for (const auto& e : std::filesystem::recursive_directory_iterator(top.path(), ec)) {
                    if (!e.is_regular_file())
                        continue;
                    std::string rel = Lower(std::filesystem::relative(e.path(), root, ec).string());
                    std::replace(rel.begin(), rel.end(), '/', '\\');
                    out[rel] = e.path().string();
                }
            }
            return out;
        }

        /// FileDataID names from name lists ("id;path"): the pack's own (world/maps/<map>/listfile.csv), then a global one.
        std::map<uint32_t, std::string> Names(const std::string& mapsFolder, const std::set<uint32_t>& wanted)
        {
            std::map<uint32_t, std::string> out;
            std::vector<std::string> files;
            std::error_code ec;
            for (const auto& map : std::filesystem::directory_iterator(mapsFolder, ec))
                files.push_back((map.path() / "listfile.csv").string());
            if (const char* global = std::getenv("WXL_LISTFILE"))
                files.emplace_back(global);
            for (const std::string& path : files) {
                std::ifstream in(path);
                for (std::string line; std::getline(in, line);) {
                    const size_t semi = line.find(';');
                    if (semi == std::string::npos)
                        continue;
                    const uint32_t id = static_cast<uint32_t>(std::strtoul(line.c_str(), nullptr, 10));
                    if (!wanted.count(id) || out.count(id))
                        continue;
                    std::string name = Lower(line.substr(semi + 1));
                    while (!name.empty() && (name.back() == '\r' || name.back() == ' '))
                        name.pop_back();
                    std::replace(name.begin(), name.end(), '/', '\\');
                    out[id] = name;
                }
            }
            return out;
        }
    }

    /// The height blend's _h textures over a corpus: how many, found or not, their GPU bytes a tile and in all.
    void HeightReport(const std::string& mapsFolder, const Totals& t)
    {
        namespace slots = wxl_modern_adt::draw::slots;
        std::set<std::string> keys;
        std::set<uint32_t> ids;
        for (const auto& tile : t.tileHeights)
            for (const std::string& k : tile)
                if (keys.insert(k).second && k[0] == '#')
                    ids.insert(static_cast<uint32_t>(std::strtoul(k.c_str() + 1, nullptr, 10)));
        std::string root = mapsFolder;
        for (int up = 0; up < 2; ++up)
            root = root.substr(0, root.find_last_of('/'));
        const auto files = TilesetFiles(root);
        const auto named = Names(mapsFolder, ids);
        std::map<std::string, uint64_t> bytes;   // key -> GPU bytes (0: not found)
        uint64_t unnamed = 0, missing = 0, total = 0;
        for (const std::string& k : keys) {
            std::vector<std::string> candidates;
            if (k[0] == '#') {
                const auto it = named.find(static_cast<uint32_t>(std::strtoul(k.c_str() + 1, nullptr, 10)));
                if (it == named.end()) {
                    ++unnamed, bytes[k] = 0;
                    continue;
                }
                candidates.push_back(it->second);
            } else if (k.size() > 4 && k.compare(k.size() - 4, 4, ".blp") == 0) {
                const std::string stem = k.substr(0, k.size() - 4);
                if (stem.size() > 2 && stem.compare(stem.size() - 2, 2, "_s") == 0)
                    candidates.push_back(stem.substr(0, stem.size() - 1) + "h.blp");
                candidates.push_back(stem + "_h.blp");
            }
            uint64_t b = 0;
            for (const std::string& c : candidates) {
                const auto f = c.rfind("tileset\\", 0) == 0 ? files.find(c) : files.end();
                if (f != files.end() && (b = BlpBytes(f->second)) != 0)
                    break;
            }
            missing += b ? 0 : 1;
            total += b;
            bytes[k] = b;
        }
        uint64_t tileBytes = 0, worst = 0, count = 0, worstCount = 0;
        for (const auto& tile : t.tileHeights) {
            uint64_t tb = 0;
            for (const std::string& k : tile)
                tb += bytes[k];
            tileBytes += tb, worst = std::max(worst, tb), count += tile.size(), worstCount = std::max<uint64_t>(worstCount, tile.size());
        }
        const double tiles = t.tileHeights.empty() ? 1.0 : static_cast<double>(t.tileHeights.size());
        std::printf("height blend: %llu tiles on maps flagged 0x80, %zu distinct _h textures (%llu named by no FileDataID table, %llu in no "
                    "archive), %.1f MB of GPU texels in all; a tile %.1f _h (worst %llu), %.1f MB (worst %.1f MB)\n",
                    (unsigned long long)t.heightTiles, keys.size(), (unsigned long long)unnamed, (unsigned long long)missing, total / 1e6,
                    count / tiles, (unsigned long long)worstCount, tileBytes / tiles / 1e6, worst / 1e6);
        std::printf("height blend draws: %llu chunks, %llu past four layers (one raw alpha texture each, %.1f MB); draws a chunk:",
                    (unsigned long long)t.heightChunks, (unsigned long long)t.heightPast, t.heightPast * 16384.0 / 1e6);
        const char* familyNames[slots::kShadows] = {"Terrain1", "Terrain2", "Terrain2_pcf", "Terrain3", "Terrain3_pcf"};
        for (uint32_t f = 0; f < slots::kShadows; ++f)
            std::printf(" %s %.4f", familyNames[f], t.heightChunks ? static_cast<double>(t.heightDraws[f]) / static_cast<double>(t.heightChunks) : 0.0);
        std::printf("\n");
    }
}
