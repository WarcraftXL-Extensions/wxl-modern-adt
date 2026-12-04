// SPDX-License-Identifier: GPL-3.0-or-later
// Every tile of a corpus (WXL_CORPUS_DIR: world/maps folders, ';' between) through the split path: its three files
// read from disk into the client's structures, each chunk's fields checked against the format readers, the budget kept.

#include "GroundCorpus.hpp"
#include "LiquidCorpus.hpp"
#include "PlacementCorpus.hpp"
#include "SplitHarness.hpp"
#include "bind/FileNames.hpp"
#include "bind/SplitArea.hpp"
#include "format/Walk.hpp"
#include "native/SplitReads.hpp"

#include "wxl/corpus/Corpus.hpp"
#include "wxl/offsets/Liquid.hpp"
#include "wxl/offsets/TSHashTable.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    using namespace harness;
    using namespace wxl_modern_adt::format;
    using wxl::formats::Tag;

    // --- the client's pieces the tile reading reaches, stood in for ---
    void* __stdcall Alloc(size_t size, const char*, int32_t, uint32_t) { return std::calloc(1, size); }
    void __fastcall LiquidCtor(void*, void*, const void*) {}
    void __fastcall LiquidSetData(void* self, void*, const void* data) { static_cast<Liquid::CAreaData*>(self)->m_data = static_cast<const uint8_t*>(data); }
    void* __fastcall HashPtr(void*, void*, uint32_t, const void*) { return &g_mapObjDef; }
    fake::Open g_present = {nullptr, 0};
    std::vector<uint8_t> g_empty;
    bool g_liquids = false;

    /// Name lists from the fake files; any other name there (models and map objects are not in a maps corpus).
    int32_t __stdcall OpenFile(const char* name, void** file)
    {
        if (fake::OpenFile(name, file))
            return 1;
        if (std::strstr(name, "listfile"))
            return 0;
        g_present = {&g_empty, 0};
        *file = &g_present;
        return 1;
    }
    int32_t __stdcall CloseFile(void* file) { return file == &g_present ? 1 : fake::CloseFile(file); }

    struct Totals
    {
        uint64_t tiles = 0, oneFile = 0, chunks = 0, layers = 0, made = 0, refs = 0, leftOut = 0, errors = 0;
        uint64_t textures = 0, texturesUnnamed = 0, placementsById = 0, placementsUnnamed = 0, destructibles = 0;
    };

    void Error(Totals& t, const std::string& tile, const char* what, uint32_t chunk)
    {
        if (t.errors++ < 20)
            std::printf("ERROR %s chunk %u: %s\n", tile.c_str(), chunk, what);
    }

    /// One chunk as the format readers see it, from the three files.
    struct Reference
    {
        size_t mcnk = 0;
        const uint8_t *mcvt = nullptr, *mcnr = nullptr, *mccv = nullptr, *mcly = nullptr, *mcal = nullptr, *mcsh = nullptr;
        uint32_t layers = 0;
        std::vector<uint32_t> doodadRefs, mapObjRefs;
    };

    std::vector<Reference> References(std::span<const uint8_t> root, std::span<const uint8_t> tex0, std::span<const uint8_t> obj0)
    {
        std::vector<Reference> r(256);
        auto at = [&](uint32_t cell) -> Reference* { return cell < 256 ? &r[cell] : nullptr; };
        Walk(FileKind::Root, root, [&](const Visit& v) {
            Reference* c = at(v.chunkIndex);
            if (!c)
                return;
            if (v.scope == Scope::Top && v.chunk.tag == Tag("MCNK"))
                c->mcnk = v.chunk.offset;
            else if (v.scope == Scope::Mcnk && v.chunk.tag == Tag("MCVT"))
                c->mcvt = v.chunk.data.data();
            else if (v.scope == Scope::Mcnk && v.chunk.tag == Tag("MCNR"))
                c->mcnr = v.chunk.data.data();
            else if (v.scope == Scope::Mcnk && v.chunk.tag == Tag("MCCV"))
                c->mccv = v.chunk.data.data();
        });
        Walk(FileKind::Tex0, tex0, [&](const Visit& v) {
            Reference* c = at(v.chunkIndex);
            if (!c || v.scope != Scope::Mcnk)
                return;
            if (v.chunk.tag == Tag("MCLY"))
                c->mcly = v.chunk.data.data(), c->layers = v.chunk.Size() / 16;
            else if (v.chunk.tag == Tag("MCAL"))
                c->mcal = v.chunk.data.data();
            else if (v.chunk.tag == Tag("MCSH"))
                c->mcsh = v.chunk.data.data();
        });
        Walk(FileKind::Obj0, obj0, [&](const Visit& v) {
            Reference* c = at(v.chunkIndex);
            if (!c || v.scope != Scope::Mcnk)
                return;
            const auto refs = v.chunk.Array<uint32_t>();
            if (v.chunk.tag == Tag("MCRD"))
                c->doodadRefs.assign(refs.begin(), refs.end());
            else if (v.chunk.tag == Tag("MCRW"))
                c->mapObjRefs.assign(refs.begin(), refs.end());
        });
        return r;
    }

    /// Whether a ref names a placement and a name the tile has (what the native CreateRefs makes, files all there).
    uint32_t Makeable(const CMapArea* area, const bind::SplitArea* split, const std::vector<uint32_t>& refs, bool mapObj, Totals& t)
    {
        uint32_t n = 0;
        char name[bind::kNameSize];
        for (uint32_t ref : refs)
        {
            const uint32_t count = static_cast<uint32_t>(mapObj ? area->m_mapObjDefCount : area->m_doodadDefCount);
            if (ref >= count)
                continue;
            const uint32_t nameId = mapObj ? area->m_mapObjDef[ref].m_nameId : area->m_doodadDef[ref].m_nameId;
            const uint32_t flags = mapObj ? area->m_mapObjDef[ref].m_flags : area->m_doodadDef[ref].m_flags;
            if (mapObj && (flags & 0x1))
            {
                ++t.destructibles;
                continue;
            }   // a destructible building: the client's proxies, not a map object of the chunk
            if (flags & (mapObj ? 0x8 : 0x40))
            {
                ++t.placementsById;
                t.placementsUnnamed += bind::NameOf(nameId, mapObj ? "wmo" : "m2", name) ? 0 : 1;
                ++n;
                continue;
            }
            const uint32_t names = mapObj ? split->wmoNameCount : split->m2NameCount;
            const uint32_t size = mapObj ? split->wmoNamesSize : split->m2NamesSize;
            const uint32_t* offsets = mapObj ? area->m_wmoFilenamesOffsets : area->m_modelFilenamesOffsets;
            n += nameId < names && offsets[nameId] < size ? 1 : 0;
        }
        return n;
    }

    void Tile(const std::string& name, std::vector<uint8_t>* files, Totals& t, wxl::corpus::Budget& budget)
    {
        CMapArea* area = NewArea(0, 0);
        const uint32_t sizes[3] = {static_cast<uint32_t>(files[0].size()), static_cast<uint32_t>(files[1].size()),
                                   static_cast<uint32_t>(files[2].size())};
        void* buffers[3] = {};
        for (int k = 0; k < 3; ++k)
            if (sizes[k] || k == 0)
                buffers[k] = fake::AllocBuffer(static_cast<int32_t>(sizes[k])), std::memcpy(buffers[k], files[k].data(), sizes[k]);
        area->m_fileBuffer = buffers[0];
        area->m_fileSize = static_cast<int32_t>(sizes[0]);
        if (buffers[1] || buffers[2])
        {
            bind::SplitArea* begun = bind::BeginSplit(area);
            for (int k = 0; k < 3; ++k)
                begun->files[k].buffer = buffers[k], begun->files[k].size = sizes[k];
        }
        native::CMapArea_ProcessIffChunks(area, nullptr);
        const bind::SplitArea* split = bind::FindSplit(area);
        if (!split)
        {
            ++t.oneFile;
            native::ReleaseTileParts(area);
        }
        else
        {
            ++t.tiles;
            placement_corpus::Tile(area, reinterpret_cast<const void*>(&harness::CreateMapObjDef));
            t.textures += g_textures[area].size();
            for (const std::string& texture : g_textures[area])
                t.texturesUnnamed += texture.starts_with("fdid\\") ? 1 : 0;
            const auto refs = References({static_cast<const uint8_t*>(buffers[0]), sizes[0]},
                                         {static_cast<const uint8_t*>(buffers[1]), buffers[1] ? sizes[1] : 0},
                                         {static_cast<const uint8_t*>(buffers[2]), buffers[2] ? sizes[2] : 0});
            const auto base = static_cast<const uint8_t*>(buffers[0]);
            liquid_corpus::Mh2o liquids;
            if (area->m_liquid && area->m_liquid->m_data)
            {
                liquids.d = area->m_liquid->m_data;
                std::memcpy(&liquids.size, liquids.d - 4, 4);
                liquids.Index();
            }
            for (uint32_t i = 0; i < 256; ++i)
            {
                const Reference& r = refs[i];
                if (area->m_chunkInfo[i].m_offset != r.mcnk)
                {
                    Error(t, name, "chunk index offset differs from the root's MCNK", i);
                    continue;
                }
                static CMapChunk chunk;
                static CMapBaseObjLink parent;
                std::memset(&chunk, 0, sizeof chunk);
                parent.m_ref = area;
                chunk.m_parentLinkList.m_terminator.m_next = &parent;
                chunk.m_aIndex = {static_cast<int32_t>(i % 16), static_cast<int32_t>(i / 16)};
                for (auto* list : {&chunk.m_doodadDefLinkList, &chunk.m_mapObjDefLinkList})
                {
                    list->m_linkoffset = offsetof(CMapBaseObjLink, m_refLink);
                    list->m_terminator.m_prevLink = &list->m_terminator;
                    list->m_terminator.m_next = reinterpret_cast<CMapBaseObjLink*>(reinterpret_cast<uintptr_t>(&list->m_terminator) | 1);
                }
                chunk.m_chunkInfoBeginPtr = const_cast<uint8_t*>(base + area->m_chunkInfo[i].m_offset);
                native::CMapChunk_ProcessIffChunks(&chunk, nullptr, true);
                ++t.chunks;
                if (reinterpret_cast<const uint8_t*>(chunk.m_height) != r.mcvt || reinterpret_cast<const uint8_t*>(chunk.m_normals) != r.mcnr ||
                    reinterpret_cast<const uint8_t*>(chunk.m_vertexShading) != r.mccv)
                    Error(t, name, "heights, normals or vertex colours not where the root keeps them", i);
                if (reinterpret_cast<const uint8_t*>(chunk.m_layers) != r.mcly || bind::LayerCount(&chunk) != r.layers ||
                    chunk.m_additionalShadowmap != r.mcal || chunk.m_shadowMap != r.mcsh)
                    Error(t, name, "layers, their count, alpha or shadow not where _tex0 keeps them", i);
                t.layers += bind::LayerCount(&chunk);
                if (g_liquids)
                    liquid_corpus::Chunk(name, chunk, liquids, i);
                ground_corpus::Chunk(name, chunk, i);
                g_made.clear();
                native::CMapChunk_CreateRefs(&chunk, nullptr, area, reinterpret_cast<uint32_t*>(chunk.m_mcrfPtr), 0, 0);
                const uint32_t expected = Makeable(area, split, r.mapObjRefs, true, t) + Makeable(area, split, r.doodadRefs, false, t);
                t.refs += r.mapObjRefs.size() + r.doodadRefs.size();
                t.made += g_made.size();
                t.leftOut += r.mapObjRefs.size() + r.doodadRefs.size() - g_made.size();
                if (g_made.size() != expected)
                    Error(t, name, "placements made differ from the refs the tile can follow", i);
            }
            const uint64_t file = sizes[0] + sizes[1] + sizes[2];
            budget.Add(name, file, file + sizeof(bind::SplitChunks) + split->namesSize, file + 8 * 1024);
            native::ReleaseTileParts(area);
        }
        std::free(area->m_liquid);
        fake::FreeBuffer(buffers[0], 0);
        g_textures.erase(area);
        std::free(area);
    }

    /// Wow.exe's fatal errors (a table its own load cannot open, for one): their message printed, then exit 1.
    void __cdecl Fatal(const char* format, ...)
    {
        std::printf("FAIL the client's fatal error: ");
        va_list args;
        va_start(args, format);
        std::vprintf(format, args);
        va_end(args);
        std::printf("\n");
        std::fflush(stdout);
        std::exit(1);
    }
    void __cdecl FatalCustom(uint32_t code, const char* format, ...)
    {
        std::printf("FAIL the client's fatal error 0x%08X: ", code);
        va_list args;
        va_start(args, format);
        std::vprintf(format, args);
        va_end(args);
        std::printf("\n");
        std::fflush(stdout);
        std::exit(1);
    }
}

int main(int argc, char** argv)
{
    // Unbuffered: whatever ends the process, every line printed before is there.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const char* exe = stock::ExePath(argc, argv);
    const char* corpus = std::getenv("WXL_CORPUS_DIR");
    if (!exe || !corpus || !corpus[0])
    {
        std::printf("no Wow.exe or no corpus (WXL_CORPUS_DIR): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
        return std::printf("FAIL %s\n", why.c_str()), 1;
    stock::Stub(off::SErrDisplayAppFatal, reinterpret_cast<const void*>(&Fatal));
    stock::Stub(off::SErrDisplayAppFatalCustom, reinterpret_cast<const void*>(&FatalCustom));
    // The client's liquid tables (liquid_corpus::FillTables), before the file layer stubs: without them, liquids are
    // not checked.
    const char* tables = liquid_corpus::FillTables();
    fake::Install(nullptr);
    harness::Install();
    g_liquids = tables != nullptr;
    std::printf("liquids: %s%s\n", g_liquids ? "checked against " : "not checked (no WXL_DB2_FOLDERS, WXL_LIQUID_ROWS or WXL_CLIENT_DBC)",
                g_liquids ? tables : "");
    stock::Stub(off::SFileOpenFile, reinterpret_cast<const void*>(&OpenFile));
    stock::Stub(off::SFileCloseFile, reinterpret_cast<const void*>(&CloseFile));
    stock::Stub(off::SMemAlloc, reinterpret_cast<const void*>(&Alloc));
    stock::Stub(off::Liquid::CAreaData::ctor, reinterpret_cast<const void*>(&LiquidCtor));
    stock::Stub(off::Liquid::CAreaData::SetData, reinterpret_cast<const void*>(&LiquidSetData));
    stock::Stub(off::TSHashTable_CMapObjDef_HASHKEY_NONE::Ptr, reinterpret_cast<const void*>(&HashPtr));
    if (g_liquids)
        liquid_corpus::Install();
    ground_corpus::Install();
    if (const char* listfile = std::getenv("WXL_LISTFILE"); listfile && listfile[0])
    {
        std::ifstream in(listfile, std::ios::binary);
        fake::g_files["listfile.csv"].assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        std::printf("name list: %zu bytes\n", fake::g_files["listfile.csv"].size());
    }

    Totals totals;
    wxl::corpus::Budget budget;
    struct Files
    {
        std::vector<uint8_t> part[3];
    };
    std::map<std::string, Files> pending;
    std::string map;
    auto parts = [](const std::string& path, std::string& tile, int& part) {
        const size_t slash = path.find_last_of('/');
        std::string base = path.substr(slash == std::string::npos ? 0 : slash + 1);
        FileKind kind;
        if (!KindOf(base.c_str(), kind) || (kind != FileKind::Root && kind != FileKind::Tex0 && kind != FileKind::Obj0))
            return false;
        part = kind == FileKind::Root ? 0 : kind == FileKind::Tex0 ? 1 : 2;
        tile = path.substr(0, path.size() - 4);
        if (part)
            tile.resize(tile.size() - 5);
        return true;
    };
    // Every folder of the list (';' between), one after the other, into the same totals.
    std::vector<std::string> folders;
    for (std::string rest = corpus; !rest.empty();)
    {
        const size_t semi = rest.find(';');
        if (semi)
            folders.push_back(rest.substr(0, semi));
        rest = semi == std::string::npos ? std::string() : rest.substr(semi + 1);
    }
    for (const std::string& folder : folders)
    {
        const uint64_t tilesBefore = totals.tiles;
        const long read = wxl::corpus::Walk(
            folder.c_str(), [&](const std::string& path) { std::string tile; int part; return parts(path, tile, part); },
            [&](const wxl::corpus::File& file) {
                std::string tile;
                int part = 0;
                parts(file.path, tile, part);
                if (Sniff(part == 0 ? FileKind::Root : FileKind::Tex0, file.bytes) == FileKind::Lod)
                    return;
                const std::string mapFolder = file.path.substr(0, file.path.find('/'));
                if (mapFolder != map)
                {
                    for (auto& [name, files] : pending)
                        if (!files.part[0].empty())
                            Tile(name, files.part, totals, budget);
                    pending.clear();
                    map = mapFolder;
                    std::snprintf(reinterpret_cast<char*>(off::CMap::mapName), 256, "%s", mapFolder.c_str());
                }
                Files& files = pending[tile];
                files.part[part].assign(file.bytes.begin(), file.bytes.end());
                // A tile is taken once its files are in: the three, or a root alone when the folder has no other part.
                auto there = [&](const char* suffix) {
                    const std::string path = folder + "/" + tile + suffix;
                    FILE* f = std::fopen(path.c_str(), "rb");
                    return f ? (std::fclose(f), true) : false;
                };
                const bool complete = !files.part[0].empty() && (!files.part[1].empty() || !there("_tex0.adt")) &&
                                      (!files.part[2].empty() || !there("_obj0.adt"));
                if (complete)
                    Tile(tile, files.part, totals, budget), pending.erase(tile);
            });
        for (auto& [name, files] : pending)
            if (!files.part[0].empty())
                Tile(name, files.part, totals, budget);
        pending.clear();
        map.clear();
        if (read < 0)
            return std::printf("FAIL %s cannot be read\n", folder.c_str()), 1;
        std::printf("%s: %llu split tiles\n", folder.c_str(), (unsigned long long)(totals.tiles - tilesBefore));
    }

    std::printf("%llu split tiles (%llu one-file left to the client's path), %llu chunks, %llu layers\n",
                (unsigned long long)totals.tiles, (unsigned long long)totals.oneFile, (unsigned long long)totals.chunks,
                (unsigned long long)totals.layers);
    std::printf("textures %llu (%llu named by no FileDataID table); refs %llu: %llu placements made, %llu not (%llu destructible "
                "buildings, the client's proxies; the others refs the tile cannot follow); by FileDataID %llu (%llu named by no "
                "FileDataID table)\n",
                (unsigned long long)totals.textures, (unsigned long long)totals.texturesUnnamed, (unsigned long long)totals.refs,
                (unsigned long long)totals.made, (unsigned long long)totals.leftOut, (unsigned long long)totals.destructibles,
                (unsigned long long)totals.placementsById, (unsigned long long)totals.placementsUnnamed);
    if (g_liquids)
        liquid_corpus::Print();
    placement_corpus::Print();
    budget.Print(stdout);
    const uint64_t over = budget.Over(stdout);
    std::printf("%llu errors, %llu tiles over budget, %d buffers left\n", (unsigned long long)totals.errors,
                (unsigned long long)over, fake::g_buffers);
    std::printf("%llu liquid errors\n", (unsigned long long)liquid_corpus::g_totals.errors);
    ground_corpus::Print();
    return totals.errors || liquid_corpus::g_totals.errors || ground_corpus::g_totals.errors || placement_corpus::Errors() ||
                   over || fake::g_buffers
               ? 1
               : 0;
}
