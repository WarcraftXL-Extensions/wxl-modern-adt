// SPDX-License-Identifier: GPL-3.0-or-later
// A corpus tile's ground clutter: every chunk's ground effects through the client's tables (as wxl-db2 loads them),
// one chunk in WXL_GROUND_SAMPLE through the native CreateDetailDoodads, and each doodad's model looked for on disk.

#pragma once

#include "GroundFixture.hpp"
#include "bind/ChunkLayers.hpp"
#include "bind/DetailModels.hpp"
#include "bind/GroundEffects.hpp"
#if defined(WXL_MODERN_ADT_DB2_TABLES)
#include "tables/GroundEffectTables.hpp"
#include "tables/StockFiles.hpp"
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

namespace ground_corpus
{
    using namespace wxl_modern_adt::client;
    namespace off = wxl::offsets;
    namespace bind = wxl_modern_adt::bind;

    struct Totals
    {
        uint64_t layers = 0, withEffect = 0, effectFound = 0, sampled = 0, planted = 0, doodads = 0, errors = 0;
        uint64_t pastFour = 0, noDoodadCells = 0;
        std::map<uint32_t, uint64_t> effects;    // effect id -> layers naming it
        std::set<uint32_t> doodadIds;            // doodads the found effects name
    };
    inline Totals g_totals;
    inline bool g_ready = false;
    inline uint32_t g_sample = 8;
    inline std::vector<CDetailDoodadData> g_data;
    inline std::vector<CDetailDoodadData*> g_list;

    inline void Error(const std::string& tile, const char* what, uint32_t chunk)
    {
        if (g_totals.errors++ < 20)
            std::printf("ERROR %s chunk %u: %s\n", tile.c_str(), chunk, what);
    }

    /// The client's ground effect tables through wxl-db2's replaced loads, over the folders the liquid ones use; the
    /// data's root name list (WXL_LISTFILE) where the names service reads it at table load, before any map, as in game.
    inline void LoadTables()
    {
#if defined(WXL_MODERN_ADT_DB2_TABLES)
        namespace files = wxl_db2::stockfiles;
        if (const char* listfile = std::getenv("WXL_LISTFILE"); listfile && listfile[0])
        {
            std::ifstream in(listfile, std::ios::binary);
            files::g_files["listfile.csv"].assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        wxl_db2::tables::LoadStockImageGroundEffectTables();
        for (const auto* r : {&wxl_db2::tables::GroundEffectTextureReport(), &wxl_db2::tables::GroundEffectDoodadReport()})
            std::printf("native tables: %s %s: %u rows (%u of the client's file kept, %u added), kept %zu B (records %zu, "
                        "index %zu, strings %zu), peak %zu B, %u model ids no FileDataID table names at load\n",
                        r == &wxl_db2::tables::GroundEffectTextureReport() ? "GroundEffectTexture" : "GroundEffectDoodad",
                        r->outcome == wxl_db2::tables::Outcome::Loaded ? "with the DB2" : "the client's file alone", r->rows,
                        r->stockRows, r->addedRows, r->recordBytes + r->byIdBytes + r->stringBytes, r->recordBytes,
                        r->byIdBytes, r->stringBytes, r->peakBytes, r->unnamed);
#endif
    }

    /// The client's doodad list over the loaded table, as CDetailDoodad::Initialize makes it; the clutter stubs.
    inline void Install()
    {
        const auto& doodads = *reinterpret_cast<const WowClientDB_GroundEffectDoodadRec*>(off::g_groundEffectDoodadDB);
        const auto& effects = *reinterpret_cast<const WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
        if (!doodads.m_loaded || !effects.m_loaded)
            return;
        const uint32_t count = static_cast<uint32_t>(doodads.m_maxID + 1);
        g_data.assign(count, CDetailDoodadData{});
        g_list.assign(count, nullptr);
        for (int32_t id = doodads.m_minID; id <= doodads.m_maxID; ++id)
            if (GroundEffectDoodadRec* rec = doodads.m_recordsById[id - doodads.m_minID])
                g_data[id].m_record = rec, g_list[id] = &g_data[id];
        auto& list = *reinterpret_cast<TSGrowableArray_CDetailDoodadData_ptr*>(off::CDetailDoodad::s_doodadList);
        list.m_count = list.m_alloc = count, list.m_data = g_list.data();
        ground::Install();
        ground::Density(64);
        if (const char* n = std::getenv("WXL_GROUND_SAMPLE"); n && std::atoi(n) > 0)
            g_sample = static_cast<uint32_t>(std::atoi(n));
        g_ready = true;
    }

    /// One chunk: its layers' effects, and (one chunk in g_sample) its detail doodads, each checked.
    inline void Chunk(const std::string& tile, CMapChunk& chunk, uint32_t index)
    {
        if (!g_ready)
            return;
        Totals& t = g_totals;
        const auto& effects = *reinterpret_cast<const WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
        const uint32_t count = bind::LayerCount(&chunk);
        t.layers += count;
        for (uint32_t k = 0; k < count; ++k)
        {
            const int32_t id = static_cast<int32_t>(chunk.m_layers[k].m_offectId);
            if (!id)
                continue;
            ++t.withEffect, ++t.effects[static_cast<uint32_t>(id)];
            const GroundEffectTextureRec* rec = id >= effects.m_minID && id <= effects.m_maxID ? effects.m_recordsById[id - effects.m_minID] : nullptr;
            if (!rec)
                continue;
            ++t.effectFound;
            for (int32_t d : rec->m_doodadID)
                if (d)
                    t.doodadIds.insert(static_cast<uint32_t>(d));
        }
        if (bind::ExtraLayerBits(&chunk))
            ++t.pastFour;
        if (bind::NoDoodadCells(&chunk) != chunk.m_predTexture)
            ++t.noDoodadCells;
        if (index % g_sample)
            return;
        // CMapChunk::Create's part: the header's maps and the seed's cell.
        chunk.m_lowQualityTexMap = chunk.m_header->m_lowQualityTextureMap;
        chunk.m_predTexture = reinterpret_cast<uint8_t*>(&chunk.m_header->m_predTex);
        chunk.m_cOffset = {static_cast<int32_t>(index % 16), static_cast<int32_t>(index / 16)};
        const std::vector<ground::Add> adds = ground::Run(&wxl_modern_adt::native::CMapChunk_CreateDetailDoodads, chunk);
        ++t.sampled, t.planted += !adds.empty(), t.doodads += adds.size();
        for (const ground::Add& a : adds)
        {
            const bool finite = std::isfinite(a.position.x) && std::isfinite(a.position.y) && std::isfinite(a.position.z) &&
                                std::isfinite(a.normal.z) && std::isfinite(a.rotation) && std::isfinite(a.scale);
            const bool inside = a.position.x <= 0.01f && a.position.x >= -33.35f && a.position.y <= 0.01f && a.position.y >= -33.35f;
            if (!bind::HasDoodad(a.id) || a.tri >= 256 || !finite || !inside || a.normal.z < 0.4f)
                Error(tile, "a detail doodad of no table row, out of its chunk or not finite", index);
        }
    }

    /// Every .m2 under the folders (';' separated), lowercased with '\' separators: the files a pack holds.
    inline std::unordered_set<std::string> ModelFiles(const char* folders)
    {
        std::unordered_set<std::string> out;
        for (std::string rest = folders ? folders : ""; !rest.empty();)
        {
            const size_t semi = rest.find(';');
            const std::filesystem::path root = rest.substr(0, semi);
            rest = semi == std::string::npos ? std::string() : rest.substr(semi + 1);
            std::error_code ec;
            for (auto it = std::filesystem::recursive_directory_iterator(root, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
            {
                std::string rel = std::filesystem::relative(it->path(), root, ec).generic_string();
                for (char& c : rel)
                    c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (rel.size() > 3 && rel.compare(rel.size() - 3, 3, ".m2") == 0)
                    out.insert(rel);
            }
        }
        return out;
    }

    inline std::string Lower(std::string s)
    {
        for (char& c : s)
            c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const size_t dot = s.find_last_of('.');
        return dot == std::string::npos ? s : s.substr(0, dot) + ".m2";
    }

    /// The effects met, the doodads they name, their models' names and how many are on disk (WXL_GROUND_MODELS).
    inline void Print()
    {
        if (!g_ready)
            return std::printf("ground effects: not checked (no native tables)\n"), void();
        const Totals& t = g_totals;
        const auto& effects = *reinterpret_cast<const WowClientDB_GroundEffectTextureRec*>(off::g_groundEffectTextureDB);
        uint64_t idsFound = 0;
        for (const auto& [id, n] : t.effects)
            idsFound += static_cast<int32_t>(id) >= effects.m_minID && static_cast<int32_t>(id) <= effects.m_maxID &&
                        effects.m_recordsById[id - effects.m_minID];
        const auto files = ModelFiles(std::getenv("WXL_GROUND_MODELS"));
        uint64_t inTable = 0, named = 0, fallback = 0, there = 0, folderThere = 0;
        for (uint32_t id : t.doodadIds)
        {
            if (!bind::HasDoodad(id))
                continue;
            ++inTable;
            const char* path = g_list[id]->m_record->m_doodadpath;
            std::string candidate;
            if (std::strncmp(path, "fdid\\", 5) == 0)
            {
                char name[bind::kNameSize];
                const bool ok = bind::NameOf(static_cast<uint32_t>(std::strtoul(path + 5, nullptr, 10)), "m2", name);
                ++(ok ? named : fallback);
                candidate = name;
            }
            else
                ++named, candidate = std::string(bind::kDetailFolder) + path;
            const bool inFolder = files.count(Lower(candidate)) != 0;
            const bool whole = !inFolder && files.count(Lower(path)) != 0;
            there += inFolder || whole, folderThere += inFolder;
        }
        std::printf("ground effects: %llu layers, %llu naming an effect (%zu ids, %llu of them in the table; %llu layers "
                    "found), %llu chunks with more than four layers' bits (MPTX), %llu with MCDD\n",
                    (unsigned long long)t.layers, (unsigned long long)t.withEffect, t.effects.size(), (unsigned long long)idsFound,
                    (unsigned long long)t.effectFound, (unsigned long long)t.pastFour, (unsigned long long)t.noDoodadCells);
        std::printf("ground effects: %zu doodad ids named, %llu in the doodad table, %llu models named (%llu by no FileDataID table), "
                    "%llu on disk (%llu in the client's folder)\n", t.doodadIds.size(), (unsigned long long)inTable,
                    (unsigned long long)named, (unsigned long long)fallback, (unsigned long long)there,
                    (unsigned long long)folderThere);
        std::printf("ground effects: %llu chunks through CreateDetailDoodads (1 in %u), %llu planted, %llu detail doodads, "
                    "%llu errors\n", (unsigned long long)t.sampled, g_sample, (unsigned long long)t.planted,
                    (unsigned long long)t.doodads, (unsigned long long)t.errors);
    }
}
