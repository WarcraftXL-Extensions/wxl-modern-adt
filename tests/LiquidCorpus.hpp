// SPDX-License-Identifier: GPL-3.0-or-later
// A corpus tile's liquid instances through the native CreateLiquids, each liquid checked against its own reading of
// the MH2O bytes (written apart from the extension's), and the client material and settings each type gets.

#pragma once

#include "GroundCorpus.hpp"
#include "StockImage.hpp"
#include "LiquidTables.hpp"
#include "bind/LiquidMaterials.hpp"
#include "bind/Liquids.hpp"
#include "native/Natives.hpp"
#if defined(WXL_MODERN_ADT_DB2_TABLES)
#include "tables/LiquidTables.hpp"
#include "tables/StockFiles.hpp"
#endif

#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <cstdarg>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <string>
#include <vector>

namespace liquid_corpus
{
    using namespace wxl_modern_adt::gen;
    namespace off = wxl::offsets;

    struct Totals
    {
        uint64_t instances = 0, made = 0, byObject = 0, retailRead = 0, unknownType = 0, fog = 0, unknownFormat = 0,
                 outside = 0, format[4] = {}, values = 0, stockNoData = 0, readerBytes = 0, errors = 0;
    };
    inline Totals g_totals;

    inline std::deque<LiquidTypeRec> g_types;
    inline std::deque<LiquidMaterialRec> g_materials;
    inline std::vector<LiquidTypeRec*> g_typesById;
    inline std::vector<LiquidMaterialRec*> g_materialsById;
    inline std::deque<std::string> g_strings;

    inline void Index()
    {
        auto index = [](auto& rows, auto& byId, auto& db) {
            int32_t lo = rows.front().m_id, hi = lo;
            for (auto& r : rows)
                lo = std::min(lo, r.m_id), hi = std::max(hi, r.m_id);
            byId.assign(hi - lo + 1, nullptr);
            for (auto& r : rows)
                byId[r.m_id - lo] = &r;
            db.m_minID = lo, db.m_maxID = hi, db.m_recordsById = byId.data();
        };
        index(g_types, g_typesById, *reinterpret_cast<WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB));
        index(g_materials, g_materialsById, *reinterpret_cast<WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB));
        liquid_tables::Point();
    }

    inline std::vector<uint8_t> ReadFile(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    /// The client's own tables from its DBC files: each record read field by field, as LiquidTypeRec::Read.
    inline bool LoadClientDbc(const std::string& dir)
    {
        const std::vector<uint8_t> t = ReadFile(dir + "/LiquidType.dbc"), m = ReadFile(dir + "/LiquidMaterial.dbc");
        uint32_t h[4], g[4];
        if (t.size() < 20 || m.size() < 20 || std::memcmp(t.data(), "WDBC", 4) || std::memcmp(m.data(), "WDBC", 4))
            return false;
        std::memcpy(h, t.data() + 4, sizeof h), std::memcpy(g, m.data() + 4, sizeof g);
        if (h[1] != 45 || h[2] != 180 || g[1] != 3 || 20ull + h[0] * h[2] + h[3] > t.size() || 20ull + g[0] * 12 > m.size())
            return false;
        const std::string& strings = g_strings.emplace_back(reinterpret_cast<const char*>(t.data()) + 20 + h[0] * h[2], h[3]);
        for (uint32_t r = 0; r < h[0]; ++r)
        {
            uint32_t v[45];
            std::memcpy(v, t.data() + 20 + r * h[2], sizeof v);
            LiquidTypeRec& rec = g_types.emplace_back();
            std::memcpy(&rec, v, sizeof rec);   // the record's layout is the file's, string offsets made pointers below
            auto text = [&](uint32_t at) { return at < strings.size() ? strings.c_str() + at : ""; };
            rec.m_name = text(v[1]);
            for (int i = 0; i < 6; ++i)
                rec.m_texture[i] = text(v[15 + i]);
        }
        for (uint32_t r = 0; r < g[0]; ++r)
            std::memcpy(&g_materials.emplace_back(), m.data() + 20 + r * 12, 12);
        return !g_types.empty() && !g_materials.empty();
    }

    /// A newer client's rows as the binding fills the client's records (a test input written by an independent
    /// reader of its DB2 files): "T" and "M" lines, tab separated, floats as 32-bit patterns in hex.
    inline bool LoadRows(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        std::string line;
        while (std::getline(in, line))
        {
            std::vector<std::string> f;
            for (size_t at = 0;; ++at)
            {
                const size_t tab = line.find('\t', at);
                f.push_back(line.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
                if (tab == std::string::npos)
                    break;
                at = tab;
            }
            auto i = [&](size_t k) { return static_cast<int32_t>(std::stoul(f[k])); };
            auto x = [&](size_t k) { const uint32_t b = static_cast<uint32_t>(std::stoul(f[k], nullptr, 16)); float v; std::memcpy(&v, &b, 4); return v; };
            if (f[0] == "M" && f.size() == 4)
                g_materials.push_back({i(1), i(2), i(3)});
            else if (f[0] == "T" && f.size() == 45)
            {
                LiquidTypeRec& r = g_types.emplace_back();
                r.m_id = i(1), r.m_name = "", r.m_flags = i(2), r.m_soundBank = i(3), r.m_soundID = i(4), r.m_spellID = i(5);
                r.m_maxDarkenDepth = x(6), r.m_fogDarkenIntensity = x(7), r.m_ambDarkenIntensity = x(8), r.m_dirDarkenIntensity = x(9);
                r.m_lightID = i(10), r.m_particleScale = x(11), r.m_particleMovement = i(12), r.m_particleTexSlots = i(13);
                r.m_materialID = i(14), r.m_color[0] = i(15), r.m_color[1] = i(16);
                for (int k = 0; k < 18; ++k)
                    r.m_float[k] = x(17 + k);
                for (int k = 0; k < 4; ++k)
                    r.m_int[k] = i(35 + k);
                for (int k = 0; k < 6; ++k)
                    r.m_texture[k] = g_strings.emplace_back(f[39 + k]).c_str();
            }
            else if (!line.empty())
                return false;
        }
        return !g_types.empty() && !g_materials.empty();
    }

    /// The client's tables through wxl-db2's replaced loads, as the game loads them: each folder (';' between) is
    /// searched for DBFilesClient\<Name>.db2, else .dbc. Stubs the file layer: call before the corpus' own stubs.
    /// The reason a corpus run cannot go on, printed before it ends with 1.
    [[noreturn]] inline void Refuse(const char* format, ...)
    {
        std::printf("FAIL ");
        va_list args;
        va_start(args, format);
        std::vprintf(format, args);
        va_end(args);
        std::printf("\n");
        std::fflush(stdout);
        std::exit(1);
    }

    inline bool LoadNativeTables(const char* folders)
    {
#if defined(WXL_MODERN_ADT_DB2_TABLES)
        namespace files = wxl_db2::stockfiles;
        files::Install();
        for (std::string rest = folders; !rest.empty();)
        {
            const size_t semi = rest.find(';');
            std::string folder = rest.substr(0, semi);
            rest = semi == std::string::npos ? std::string() : rest.substr(semi + 1);
            if (folder.empty())
                continue;
            if (!std::filesystem::is_directory(folder))
                Refuse("WXL_DB2_FOLDERS: %s is not a folder (give absolute paths; '~' is not expanded)", folder.c_str());
            // A DBFilesClient folder given itself stands for the folder holding it.
            const std::filesystem::path path(folder);
            if (wxl_db2::stockfiles::Key(path.filename().string().c_str()) == "dbfilesclient")
                folder = path.parent_path().string();
            files::g_folders.push_back(folder);
        }
        // Every table the corpus loads needs its .db2 or the client's .dbc in a folder, or the client's own load
        // would end the process with its fatal error.
        for (const char* table : {"LiquidType", "LiquidMaterial", "GroundEffectTexture", "GroundEffectDoodad"})
        {
            std::vector<uint8_t> bytes;
            const std::string db2 = std::string("DBFilesClient\\") + table + ".db2", dbc = std::string("DBFilesClient\\") + table + ".dbc";
            if (!files::Find(db2.c_str(), bytes) && !files::Find(dbc.c_str(), bytes))
                Refuse("WXL_DB2_FOLDERS (%s): no folder holds DBFilesClient\\%s.db2 or .dbc", folders, table);
        }
        wxl_db2::tables::LoadStockImageLiquidTables();
        ground_corpus::LoadTables();
        const auto& types = wxl_db2::tables::LiquidTypeReport();
        const auto& materials = wxl_db2::tables::LiquidMaterialReport();
        for (const auto* r : {&types, &materials})
            std::printf("native tables: %s %s: %u rows (%u of the client's file kept, %u added), kept %zu B\n",
                        r == &types ? "LiquidType" : "LiquidMaterial",
                        r->outcome == wxl_db2::tables::Outcome::Loaded ? "with the DB2" : "the client's file alone", r->rows,
                        r->stockRows, r->addedRows, r->recordBytes + r->byIdBytes + r->stringBytes);
        const auto& db = *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
        liquid_tables::Point();
        return db.m_recordsById != nullptr;
#else
        (void)folders;
        std::printf("native tables: not built (no wxl-db2-tables package)\n");
        return false;
#endif
    }

    /// The one place the corpus fills the client's liquid tables: wxl-db2's replaced loads (WXL_DB2_FOLDERS), else
    /// a newer client's rows (WXL_LIQUID_ROWS), else the client's own DBCs (WXL_CLIENT_DBC). What it filled them
    /// from, or null (liquids not checked).
    inline const char* FillTables()
    {
        if (const char* folders = std::getenv("WXL_DB2_FOLDERS"); folders && folders[0])
            return LoadNativeTables(folders) ? "the client's tables as wxl-db2 loads them" : nullptr;
        const char* rows = std::getenv("WXL_LIQUID_ROWS");
        const char* dbc = std::getenv("WXL_CLIENT_DBC");
        const char* from = rows && rows[0] && LoadRows(rows) ? "a newer client's rows" :
                           dbc && dbc[0] && LoadClientDbc(dbc) ? "the client's own tables" : nullptr;
        if (from)
            Index();
        return from;
    }

    inline int g_live = 0;
    inline void* __stdcall Alloc(size_t bytes, const char*, int32_t, uint32_t) { return ++g_live, std::calloc(1, bytes ? bytes : 1); }
    inline int32_t __stdcall Free(void* p, const char*, int32_t, uint32_t) { return p ? (--g_live, std::free(p), 1) : 0; }
    inline CChunkLiquid* __cdecl AllocLiquid()
    {
        auto* l = static_cast<CChunkLiquid*>(Alloc(sizeof(CChunkLiquid), nullptr, 0, 0));
        l->m_sphere.r = -1.0f;
        return l;
    }
    inline void __cdecl FreeLiquid(CChunkLiquid* l)
    {
        if (l->m_vertexData)
            reinterpret_cast<void*(__fastcall*)(void*, void*, uint32_t)>(l->m_vertexData->vftable[0])(l->m_vertexData, nullptr, 1);
        Free(l, nullptr, 0, 0);
    }

    inline void __fastcall NoTextures(void*, void*) {}

    inline void Install()
    {
        wxl::stock::Stub(off::Liquid::CMaterialSettings::Destroy, reinterpret_cast<const void*>(&NoTextures));
        wxl::stock::Stub(off::Liquid::CMaterialSettings::InitTexture, reinterpret_cast<const void*>(&NoTextures));
        wxl::stock::Stub(off::SMemAlloc, reinterpret_cast<const void*>(&Alloc));
        wxl::stock::Stub(off::SMemFree, reinterpret_cast<const void*>(&Free));
        wxl::stock::Stub(off::CMap::AllocChunkLiquid, reinterpret_cast<const void*>(&AllocLiquid));
        wxl::stock::Stub(off::CMap::FreeChunkLiquid, reinterpret_cast<const void*>(&FreeLiquid));
    }

    /// The tile's own reading: every offset the MH2O addresses, sorted, its end last.
    struct Mh2o
    {
        const uint8_t* d = nullptr;
        uint32_t size = 0;
        std::vector<uint32_t> starts;

        uint32_t U32(uint32_t at) const { uint32_t v; std::memcpy(&v, d + at, 4); return v; }
        void Index()
        {
            starts.clear();
            for (uint32_t c = 0; size >= 3072 && c < 256; ++c)
            {
                const uint32_t at = U32(12 * c), n = U32(12 * c + 4), attr = U32(12 * c + 8);
                if (!n || at + 24ull * n > size)
                    continue;
                starts.push_back(at);
                if (attr)
                    starts.push_back(attr);
                for (uint32_t k = 0; k < n; ++k)
                    starts.push_back(U32(at + 24 * k + 16)), starts.push_back(U32(at + 24 * k + 20));
            }
            starts.push_back(size);
            std::sort(starts.begin(), starts.end());
        }
        /// (format, bytes a vertex) the instance's data takes; -1 when none fits.
        int Format(uint16_t field, uint32_t vd, uint32_t n) const
        {
            if (field < 42)
                return field;
            if (!vd)
                return 2;
            const uint32_t room = *std::upper_bound(starts.begin(), starts.end(), vd) - vd;
            const int bytes[4] = {5, 8, 1, 9};
            for (int f = 0; f < 4; ++f)
                if (room == bytes[f] * n)
                    return f;
            return -1;
        }
    };

    inline bool KnownType(int32_t id)
    {
        const auto& db = *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
        if (id < db.m_minID || id > db.m_maxID || !db.m_recordsById[id - db.m_minID])
            return false;
        const auto& m = *reinterpret_cast<const WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB);
        const int32_t mat = db.m_recordsById[id - db.m_minID]->m_materialID;
        return mat >= m.m_minID && mat <= m.m_maxID && m.m_recordsById[mat - m.m_minID];
    }

    /// A fog volume, read apart from the extension: its material carries the visual-only flag (2).
    inline bool FogType(int32_t id)
    {
        const auto& db = *reinterpret_cast<const WowClientDB_LiquidTypeRec*>(off::g_liquidTypeDB);
        const auto& m = *reinterpret_cast<const WowClientDB_LiquidMaterialRec*>(off::g_liquidMaterialDB);
        const int32_t mat = db.m_recordsById[id - db.m_minID]->m_materialID;
        return (m.m_recordsById[mat - m.m_minID]->m_flags & 2) != 0;
    }

    inline void Error(const std::string& tile, uint32_t chunk, const char* what)
    {
        if (g_totals.errors++ < 20)
            std::printf("ERROR %s chunk %u: liquids: %s\n", tile.c_str(), chunk, what);
    }

    /// Instances by the client material that draws them (water, magma, procedural water), those drawn as the
    /// client's water instead of their own row, and the types whose settings were filled.
    struct Materials
    {
        uint64_t by[4] = {}, fallback = 0, types = 0;
    };
    inline Materials g_byMaterial;
    inline std::vector<bool> g_filled;

    /// The client material an instance's type is drawn by; the type's settings filled once by the native fill,
    /// which must succeed, stay inside the settings and hold only names within their buffers that the material reads.
    inline void Material(const std::string& tile, uint32_t chunk, uint32_t type)
    {
        namespace bind = wxl_modern_adt::bind;
        const LiquidTypeRec* row = liquid_tables::Type(static_cast<int32_t>(type));
        const auto choice = bind::ChooseMaterial(type, row, liquid_tables::Get<LiquidMaterialRec>(liquid_tables::MaterialDb(), row->m_materialID));
        ++g_byMaterial.by[choice.material & 3];
        g_byMaterial.fallback += choice.fallback;
        if (type >= g_filled.size())
            g_filled.resize(type + 1);
        if (g_filled[type])
            return;
        g_filled[type] = true, ++g_byMaterial.types;
        constexpr size_t kSize = sizeof(Liquid::CMaterialSettings), kGuard = 64;
        alignas(8) static uint8_t buffer[kSize + kGuard];
        std::memset(buffer, 0xCD, sizeof buffer);
        auto* s = reinterpret_cast<Liquid::CMaterialSettings*>(buffer);
        bool ok = wxl_modern_adt::native::Liquid_CSettingsBank_UpdateRecord(s, type);
        for (size_t i = kSize; i < sizeof buffer; ++i)
            ok = ok && buffer[i] == 0xCD;
        for (uint32_t k = 0; k < 6; ++k)
            ok = ok && std::memchr(s->m_textureNames[k], 0, 128) && (bind::MaterialReads(choice.material, k) || !s->m_textureNames[k][0]);
        if (!ok)
            Error(tile, chunk, "a type's settings failed, spilled past their buffer or name what the material does not read");
    }

    /// Chunk i's liquids made natively, then each checked against the tile's own reading; freed after.
    inline void Chunk(const std::string& tile, CMapChunk& chunk, const Mh2o& m, uint32_t i)
    {
        auto& list = chunk.m_liquidChunkLinkList;
        list.m_linkoffset = offsetof(CChunkLiquid, m_chunkLink);
        list.m_terminator.m_prevLink = &list.m_terminator;
        list.m_terminator.m_next = reinterpret_cast<CChunkLiquid*>(reinterpret_cast<uintptr_t>(&list.m_terminator) | 1);
        chunk.m_cOffset = {static_cast<int32_t>(i / 16), static_cast<int32_t>(i % 16)};
        chunk.m_liquid = nullptr;
        const uint32_t before = static_cast<uint32_t>(wxl_modern_adt::bind::Counts().retailReader);
        wxl_modern_adt::native::CMapChunk_CreateLiquids(&chunk, nullptr, false);
        g_totals.retailRead += wxl_modern_adt::bind::Counts().retailReader - before;

        std::vector<CChunkLiquid*> made;
        for (CChunkLiquid* l = list.m_terminator.m_next; !(reinterpret_cast<uintptr_t>(l) & 1);
             l = reinterpret_cast<TSLink_CChunkLiquid*>(reinterpret_cast<uint8_t*>(l) + list.m_linkoffset)->m_next)
            made.push_back(l);
        size_t next = 0;
        uint32_t fogs = 0;
        const uint32_t at = m.size >= 3072 ? m.U32(12 * i) : 0, n = m.size >= 3072 ? m.U32(12 * i + 4) : 0;
        for (uint32_t k = 0; n && at + 24ull * n <= m.size && k < n; ++k)
        {
            SMLiquidInstance s;
            std::memcpy(&s, m.d + at + 24 * k, sizeof s);
            ++g_totals.instances;
            g_totals.byObject += s.m_vertexFormat >= 42;
            const uint32_t count = (s.m_width + 1u) * (s.m_height + 1u);
            const int f = m.Format(s.m_vertexFormat, s.m_offsetVertexData, count);
            constexpr int kBytes[4] = {5, 8, 1, 9};
            const int bytes = f >= 0 && f < 4 ? kBytes[f] : 0;
            if (!KnownType(s.m_liquidType)) { ++g_totals.unknownType; continue; }
            if (FogType(s.m_liquidType))
            {
                ++g_totals.fog;
                if (s.m_xOffset + s.m_width <= 8 && s.m_yOffset + s.m_height <= 8)
                    ++fogs;
                continue;
            }
            if (f < 0 || f > 3) { ++g_totals.unknownFormat; continue; }
            if (s.m_xOffset + s.m_width > 8 || s.m_yOffset + s.m_height > 8 ||
                (s.m_offsetExistsBitmap && s.m_offsetExistsBitmap + (s.m_width * s.m_height + 7u) / 8 > m.size) ||
                (s.m_offsetVertexData && s.m_offsetVertexData + uint64_t(bytes) * count > m.size)) { ++g_totals.outside; continue; }
            if (next >= made.size()) { Error(tile, i, "an instance the client can take was not made"); return; }
            CChunkLiquid* l = made[next++];
            ++g_totals.made, ++g_totals.format[f];
            Material(tile, i, l->m_type);
            if (l->m_type != s.m_liquidType || l->m_vertexFormat != f || l->m_tileBegin.x != s.m_yOffset ||
                l->m_tileBegin.y != s.m_xOffset || l->m_tileEnd.x != s.m_yOffset + s.m_height || l->m_tileEnd.y != s.m_xOffset + s.m_width)
                Error(tile, i, "type, format or rectangle differs from the file's");
            const bool stockReader = f <= 2 && s.m_vertexFormat == f;
            g_totals.readerBytes += sizeof(Liquid::CInstanceVertexData);
            if (stockReader && !s.m_offsetVertexData && f != 2) { ++g_totals.stockNoData; continue; }  // the client reads its header
            const uint8_t* v = s.m_offsetVertexData ? m.d + s.m_offsetVertexData : nullptr;
            auto* vd = l->m_vertexData;
            auto height = reinterpret_cast<float(__fastcall*)(void*, void*, uint32_t)>(vd->vftable[1]);
            auto depth = reinterpret_cast<uint8_t(__fastcall*)(void*, void*, uint32_t)>(vd->vftable[2]);
            for (uint32_t q = 0; q < count; ++q)
            {
                float want = f == 2 ? 0.0f : s.m_minHeight;
                if (v && f != 2) std::memcpy(&want, v + 4 * q, 4);
                const uint8_t d = f == 1 ? 0 : !v ? 0xFF : v[(f == 0 ? 4 * count : f == 3 ? 8 * count : 0) + q];
                const float got = height(vd, nullptr, q);
                if (std::memcmp(&got, &want, 4) || depth(vd, nullptr, q) != d)
                {
                    Error(tile, i, "a height or depth differs from the file's");
                    break;
                }
                ++g_totals.values;
            }
        }
        if (next != made.size())
            Error(tile, i, "a liquid was made the client's tables or the tile's data cannot take");
        // The chunk's fog volumes, read back from the tile's data as a fog renderer reads them.
        Liquid::CAreaData area{};
        area.m_data = m.d;
        wxl_modern_adt::bind::FogVolume volumes[64];
        if (m.d && wxl_modern_adt::bind::FogVolumes(&area, i % 16, i / 16, volumes, 64) != fogs)
            Error(tile, i, "the fog volumes read back differ from the tile's");
        for (CChunkLiquid* l : made)
            FreeLiquid(l);
    }

    inline void Print()
    {
        const Totals& t = g_totals;
        std::printf("liquids: %llu instances (%llu by liquid object): %llu made (formats 0-3: %llu %llu %llu %llu; %llu read by "
                    "the format reader), %llu values checked; left out: %llu unknown type, %llu unknown format, %llu outside; %llu fog volumes kept for a fog "
                    "renderer; "
                    "%llu of the client's formats without data (read as the client reads them); vertex readers %llu bytes\n",
                    (unsigned long long)t.instances, (unsigned long long)t.byObject, (unsigned long long)t.made,
                    (unsigned long long)t.format[0], (unsigned long long)t.format[1], (unsigned long long)t.format[2],
                    (unsigned long long)t.format[3], (unsigned long long)t.retailRead, (unsigned long long)t.values,
                    (unsigned long long)t.unknownType, (unsigned long long)t.unknownFormat, (unsigned long long)t.outside,
                    (unsigned long long)t.fog,
                    (unsigned long long)t.stockNoData, (unsigned long long)t.readerBytes);
        const Materials& m = g_byMaterial;
        std::printf("liquid materials: %llu water, %llu magma, %llu procedural water (%llu drawn as the client's water "
                    "instead of their own row); %llu types' settings filled, %llu bytes of settings\n",
                    (unsigned long long)m.by[1], (unsigned long long)m.by[2], (unsigned long long)m.by[3],
                    (unsigned long long)m.fallback, (unsigned long long)m.types,
                    (unsigned long long)(m.types * sizeof(Liquid::CMaterialSettings)));
    }
}
