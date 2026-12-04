// SPDX-License-Identifier: GPL-3.0-or-later
// What the drawing features meet over corpora of maps: flags, layers past four, scales, vertex light, grading, the height
// blend's _h textures and draws, the blend meshes (read, linked, drawn or left out), bytes.

#include "bind/SplitTile.hpp"
#include "draw/ExtraAlpha.hpp"
#include "draw/ProgramSlots.hpp"

#include "wxl/corpus/Corpus.hpp"
#include "wxl/formats/Chunks.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    using namespace wxl_modern_adt::draw;
    using wxl::formats::Chunks;
    using wxl::formats::Tag;

    constexpr int kSkipped = 77;

    struct Totals
    {
        uint64_t maps = 0, tiles = 0, tex0 = 0, chunks = 0, errors = 0;
        std::map<uint32_t, uint64_t> mapFlags;            // MPHD bit -> maps
        std::vector<std::string> upsideDown, vertexLightMaps;
        uint64_t layerChunks[10] = {};                    // chunks by MCLY count (9 = more than 8)
        uint64_t extraLayers = 0, rleExtra = 0, bigChunks = 0, nibbleChunks = 0, passBytes = 0, worstTilePass = 0;
        uint64_t mtxpTiles = 0, mtxpEntries = 0, scaleHist[16] = {}, heightParams = 0, cubeFlag = 0, mhidTiles = 0;
        uint64_t mclvChunks = 0, mclvLit = 0, mclvTiles = 0, mclvFlagged = 0, mccvChunks = 0;
        uint64_t mtcgTiles = 0, mtcgEntries = 0, mtcgUsed = 0;
        std::set<uint32_t> gradingFiles, rampFiles;
        std::vector<std::string> gradingExamples;
        std::map<std::string, uint64_t> scaledMaps;
        std::vector<std::string> errorExamples;
        // The height blend (maps flagged 0x80): each tile's _h textures (a FileDataID "#id" or a name's candidates).
        uint64_t heightTiles = 0, heightChunks = 0, heightPast = 0;
        uint64_t heightDraws[wxl_modern_adt::draw::slots::kShadows] = {};
        std::vector<std::vector<std::string>> tileHeights;
        // Blend meshes (a split root's MBMH, MBNV, MBMI and its chunks' MCBB): read, linked to their tile's MODF, drawn.
        uint64_t blendTiles = 0, blendMeshes = 0, blendVertices = 0, blendIndices = 0, blendLinked = 0, blendUnlinked = 0;
        uint64_t blendBatches = 0, blendChunks = 0, blendFits[5] = {}, blendBatchIndices = 0, blendBatchVertices = 0, blendWorstBatch = 0;
        uint64_t blendBytes = 0, blendWorstTile = 0, blendWorstBatchChunk = 0;
        std::set<uint32_t> blendMaterials;
    };

    bool ReadFile(const std::string& path, std::vector<uint8_t>& out)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        out.assign(std::istreambuf_iterator<char>(in), {});
        return true;
    }

    std::string Lower(std::string s)
    {
        for (char& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    bool IsRoot(const std::string& path)
    {
        const std::string l = Lower(path);
        if (l.size() < 4 || l.compare(l.size() - 4, 4, ".adt") != 0)
            return false;
        for (const char* part : {"_tex", "_obj", "_lod"})
            if (l.find(part, l.find_last_of('/') + 1) != std::string::npos)
                return false;
        return true;
    }

    void Error(Totals& t, const std::string& what)
    {
        if (t.errors++ < 10)
            t.errorExamples.push_back(what);
    }

    /// The map's MPHD flags (its WDT beside the tiles), read once a map.
    uint32_t MapFlags(const std::string& dir, Totals& t)
    {
        static std::map<std::string, uint32_t> known;
        const auto at = known.find(dir);
        if (at != known.end())
            return at->second;
        uint32_t flags = 0;
        const std::string name = dir.substr(dir.find_last_of('/') + 1);
        std::vector<uint8_t> wdt;
        if (ReadFile(dir + "/" + name + ".wdt", wdt) || ReadFile(dir + "/" + Lower(name) + ".wdt", wdt))
            for (const auto& c : Chunks(wdt))
                if (c.tag == Tag("MPHD") && c.Size() >= 4)
                    std::memcpy(&flags, c.data.data(), 4);
        known[dir] = flags;
        ++t.maps;
        for (uint32_t bit = 1; bit; bit <<= 1)
            if (flags & bit)
                ++t.mapFlags[bit];
        if (flags & 0x20)
            t.upsideDown.push_back(name);
        return flags;
    }

    /// A split root's blend meshes: each linked by uid to its tile's placements (_obj0 MODF), each chunk's batches
    /// against the draw's own range rule, the bytes they keep in the root and what each batch draws.
    void BlendTile(const std::string& stem, std::span<const uint8_t> root, Totals& t)
    {
        namespace bind = wxl_modern_adt::bind;
        std::span<const uint8_t> mbmh, mbnv, mbmi;
        uint64_t bytes = 0;
        for (const auto& c : Chunks(root)) {
            if (c.tag == Tag("MBMH"))
                mbmh = c.data;
            else if (c.tag == Tag("MBNV"))
                mbnv = c.data;
            else if (c.tag == Tag("MBMI"))
                mbmi = c.data;
            if (c.tag == Tag("MBMH") || c.tag == Tag("MBBB") || c.tag == Tag("MBNV") || c.tag == Tag("MBMI"))
                bytes += c.Size();
        }
        if (mbmh.size() < sizeof(bind::BlendMesh))
            return;
        std::vector<bind::BlendMesh> meshes(mbmh.size() / sizeof(bind::BlendMesh));
        std::memcpy(meshes.data(), mbmh.data(), meshes.size() * sizeof(bind::BlendMesh));
        std::vector<uint16_t> indices(mbmi.size() / 2);
        std::memcpy(indices.data(), mbmi.data(), indices.size() * 2);
        const uint32_t vertices = static_cast<uint32_t>(mbnv.size() / bind::kBlendVertexBytes);
        ++t.blendTiles;
        t.blendMeshes += meshes.size(), t.blendVertices += vertices, t.blendIndices += indices.size();

        std::vector<uint8_t> obj0;
        std::set<uint32_t> placed;
        if (ReadFile(stem + "_obj0.adt", obj0) || ReadFile(stem + "_obj0.ADT", obj0))
            for (const auto& c : Chunks(obj0))
                if (c.tag == Tag("MODF"))
                    for (size_t at = 0; at + 64 <= c.data.size(); at += 64) {
                        uint32_t uid;
                        std::memcpy(&uid, c.data.data() + at + 4, 4);
                        placed.insert(uid);
                    }
        for (const bind::BlendMesh& m : meshes) {
            (placed.count(m.mapObjectId) ? t.blendLinked : t.blendUnlinked) += 1;
            t.blendMaterials.insert(m.material);
        }

        for (const auto& c : Chunks(root)) {
            if (c.tag != Tag("MCNK") || c.Size() <= bind::kMcnkHeader)
                continue;
            for (const auto& sub : Chunks(c.data.subspan(bind::kMcnkHeader))) {
                if (sub.tag != Tag("MCBB"))
                    continue;
                bytes += sub.Size();
                const uint32_t count = sub.Size() / bind::kBlendBatchBytes;
                ++t.blendChunks;
                t.blendWorstBatchChunk = std::max<uint64_t>(t.blendWorstBatchChunk, count);
                for (uint32_t k = 0; k < count; ++k) {
                    bind::BlendBatch batch;
                    std::memcpy(&batch, sub.data.data() + k * bind::kBlendBatchBytes, sizeof batch);
                    ++t.blendBatches;
                    const bind::BlendFit fit = bind::FitBlendBatch(batch, meshes.data(), static_cast<uint32_t>(meshes.size()), vertices,
                                                                   indices.data(), static_cast<uint32_t>(indices.size()));
                    ++t.blendFits[static_cast<int>(fit)];
                    if (fit == bind::BlendFit::kFits)
                        t.blendBatchIndices += batch.indexCount, t.blendBatchVertices += batch.vertexCount,
                        t.blendWorstBatch = std::max<uint64_t>(t.blendWorstBatch, batch.vertexCount);
                }
            }
        }
        t.blendBytes += bytes;
        t.blendWorstTile = std::max(t.blendWorstTile, bytes);
    }

    void BlendReport(const Totals& t)
    {
        if (!t.blendTiles) {
            std::printf("blend meshes: none\n");
            return;
        }
        std::printf("blend meshes: %llu tiles, %llu meshes (%llu linked to their tile's MODF, %llu not), %llu vertices, %llu indices, "
                    "%zu material indices used;\n  %llu batches in %llu chunks (worst %llu a chunk): %llu drawable, left out: %llu no mesh, "
                    "%llu mesh past MBMI/MBNV, %llu batch past its mesh, %llu index outside;\n  in the roots %.2f MB (%.1f KB a tile, worst "
                    "%.1f KB); a batch draws %.1f vertices (worst %llu) and %.1f indices on average\n",
                    (unsigned long long)t.blendTiles, (unsigned long long)t.blendMeshes, (unsigned long long)t.blendLinked,
                    (unsigned long long)t.blendUnlinked, (unsigned long long)t.blendVertices, (unsigned long long)t.blendIndices,
                    t.blendMaterials.size(), (unsigned long long)t.blendBatches, (unsigned long long)t.blendChunks,
                    (unsigned long long)t.blendWorstBatchChunk, (unsigned long long)t.blendFits[0], (unsigned long long)t.blendFits[1],
                    (unsigned long long)t.blendFits[2], (unsigned long long)t.blendFits[3], (unsigned long long)t.blendFits[4], t.blendBytes / 1e6,
                    t.blendBytes / 1024.0 / static_cast<double>(t.blendTiles), t.blendWorstTile / 1024.0,
                    t.blendFits[0] ? static_cast<double>(t.blendBatchVertices) / static_cast<double>(t.blendFits[0]) : 0.0,
                    (unsigned long long)t.blendWorstBatch,
                    t.blendFits[0] ? static_cast<double>(t.blendBatchIndices) / static_cast<double>(t.blendFits[0]) : 0.0);
    }

    struct RootChunk
    {
        uint32_t flags = 0;
        bool hasShadow = false;
    };

    void Tile(const std::string& root, std::span<const uint8_t> bytes, Totals& t)
    {
        const std::string dir = root.substr(0, root.find_last_of('/'));
        const uint32_t mapFlags = MapFlags(dir, t);
        const bool big = (mapFlags & 0x84) != 0;
        ++t.tiles;

        // Root: each MCNK's header flags, its vertex light (MCLV) and colours (MCCV).
        std::vector<RootChunk> rootChunks;
        bool tileLit = false;
        for (const auto& c : Chunks(bytes)) {
            if (c.tag != Tag("MCNK"))
                continue;
            RootChunk rc;
            if (c.Size() >= 128)
                std::memcpy(&rc.flags, c.data.data(), 4);
            rootChunks.push_back(rc);
            if (c.Size() < 128)
                continue;
            for (const auto& s : Chunks(c.data.subspan(128))) {
                if (s.tag == Tag("MCCV"))
                    ++t.mccvChunks;
                if (s.tag != Tag("MCLV"))
                    continue;
                ++t.mclvChunks, tileLit = true;
                t.mclvLit += std::any_of(s.data.begin(), s.data.end(), [](uint8_t b) { return b != 0; }) ? 1 : 0;
            }
        }
        if (tileLit) {
            ++t.mclvTiles;
            t.mclvFlagged += (mapFlags & 0x10) ? 1 : 0;
            const std::string name = dir.substr(dir.find_last_of('/') + 1);
            if (std::find(t.vertexLightMaps.begin(), t.vertexLightMaps.end(), name) == t.vertexLightMaps.end())
                t.vertexLightMaps.push_back(name);
        }

        const std::string stem = root.substr(0, root.size() - 4);
        BlendTile(stem, bytes, t);

        std::vector<uint8_t> tex0;
        if (!ReadFile(stem + "_tex0.adt", tex0) && !ReadFile(stem + "_tex0.ADT", tex0))
            return;
        ++t.tex0;
        uint32_t textures = 0, side = kSide, chunk = 0;
        uint64_t tilePass = 0;
        const bool heightMap = (mapFlags & 0x80) != 0;
        std::vector<std::string> names;
        std::span<const uint8_t> mtxp, mhid;
        for (const auto& c : Chunks(tex0)) {
            if (c.tag == Tag("MTEX")) {
                textures = static_cast<uint32_t>(std::count(c.data.begin(), c.data.end(), uint8_t{0}));
                for (size_t at = 0; at < c.Size();) {
                    const char* name = reinterpret_cast<const char*>(c.data.data() + at);
                    const size_t n = strnlen(name, c.Size() - at);
                    names.emplace_back(name, n);
                    at += n + 1;
                }
            } else if (c.tag == Tag("MDID"))
                textures = c.Size() / 4;
            else if (c.tag == Tag("MHID"))
                ++t.mhidTiles, mhid = c.data;
            else if (c.tag == Tag("MAMP") && c.Size() >= 1)
                side = kSide >> (c.data[0] & 3);
            else if (c.tag == Tag("MTXP")) {
                ++t.mtxpTiles, mtxp = c.data;
                for (size_t at = 0; at + 16 <= c.Size(); at += 16) {
                    uint32_t flags;
                    float scale, offset;
                    std::memcpy(&flags, c.data.data() + at, 4), std::memcpy(&scale, c.data.data() + at + 4, 4), std::memcpy(&offset, c.data.data() + at + 8, 4);
                    ++t.mtxpEntries, ++t.scaleHist[(flags >> 4) & 0xF];
                    t.cubeFlag += flags & 1;
                    t.heightParams += (scale != 0.0f || offset != 1.0f) ? 1 : 0;
                    if ((flags >> 4) & 0xF)
                        ++t.scaledMaps[dir.substr(dir.find_last_of('/') + 1)];
                }
            } else if (c.tag == Tag("MTCG")) {
                ++t.mtcgTiles;
                for (size_t at = 0; at + 16 <= c.Size(); at += 16) {
                    uint32_t v[4];
                    std::memcpy(v, c.data.data() + at, 16);
                    ++t.mtcgEntries;
                    if (v[0] || v[1]) {
                        ++t.mtcgUsed, t.gradingFiles.insert(v[2]), t.rampFiles.insert(v[3]);
                        if (t.gradingExamples.size() < 4)
                            t.gradingExamples.push_back(root.substr(root.find_last_of('/') + 1) + " #" + std::to_string(at / 16) + ": " +
                                                        std::to_string(v[0]) + " " + std::to_string(v[1]) + " " + std::to_string(v[2]) +
                                                        " " + std::to_string(v[3]));
                    }
                }
            } else if (c.tag == Tag("MCNK")) {
                const uint32_t i = chunk++;
                std::span<const uint8_t> mcly, mcal, mcsh;
                for (const auto& s : Chunks(c.data)) {
                    if (s.tag == Tag("MCLY"))
                        mcly = s.data;
                    else if (s.tag == Tag("MCAL"))
                        mcal = s.data;
                    else if (s.tag == Tag("MCSH"))
                        mcsh = s.data;
                }
                const uint32_t layers = static_cast<uint32_t>(mcly.size() / 16);
                ++t.chunks, ++t.layerChunks[std::min<uint32_t>(layers, 9)];
                if (heightMap) {
                    namespace slots = wxl_modern_adt::draw::slots;
                    ++t.heightChunks;
                    t.heightPast += layers > 4 ? 1 : 0;
                    for (uint32_t f = 0; f < slots::kShadows; ++f)
                        t.heightDraws[f] += layers > 4 ? slots::Parts(static_cast<slots::Shadow>(f), std::min<uint32_t>(layers, 8)) : 1;
                }
                for (uint32_t k = 0; k < layers; ++k) {
                    uint32_t id;
                    std::memcpy(&id, mcly.data() + 16 * k, 4);
                    if (textures && id >= textures)
                        Error(t, root + ": a layer names texture " + std::to_string(id) + " of " + std::to_string(textures));
                }
                if (layers <= 4)
                    continue;
                const RootChunk rc = i < rootChunks.size() ? rootChunks[i] : RootChunk{};
                ChunkAlpha alpha{mcal.data(), mcal.data() + mcal.size(),
                                 (rc.flags & 1) && mcsh.size() >= 512 ? mcsh.data() : nullptr,
                                 big ? AlphaForm::Big : (rc.flags & 0x8000) ? AlphaForm::Nibble : AlphaForm::NibbleFixed, side};
                LayerAlpha extra[kExtra];
                const uint32_t count = std::min<uint32_t>(layers - 4, kExtra);
                for (uint32_t k = 0; k < count; ++k) {
                    std::memcpy(&extra[k].flags, mcly.data() + 16 * (4 + k) + 4, 4);
                    std::memcpy(&extra[k].offset, mcly.data() + 16 * (4 + k) + 8, 4);
                    t.rleExtra += (extra[k].flags & 0x200) ? 1 : 0;
                    if ((extra[k].flags & 0x100) && extra[k].offset >= mcal.size())
                        Error(t, root + ": an extra layer's alpha starts past MCAL");
                }
                static ExtraPlanes planes;
                DecodeExtra(alpha, extra, count, planes);
                if (planes.cut)
                    Error(t, root + " chunk " + std::to_string(i) + ": an extra layer's alpha runs past its MCNK");
                static uint32_t texels[kSide * kSide];
                for (uint32_t tex = 0; tex < PassTextures(count); ++tex)
                    for (int mip = 0; mip < 2; ++mip)
                        BuildPassTexels(planes, big, mip != 0, tex, texels);
                if (big)
                    RescaleFirstPass(planes, false, texels, side);
                t.extraLayers += count;
                ++(big ? t.bigChunks : t.nibbleChunks);
                tilePass += PassTextures(count) * PassTextureBytes(side, big, false);
            }
        }
        t.passBytes += tilePass;
        t.worstTilePass = std::max(t.worstTilePass, tilePass);

        // The tile's _h textures as the height blend looks for them: MHID's FileDataID, else the diffuse's names.
        if (!heightMap)
            return;
        ++t.heightTiles;
        std::vector<std::string> tile;
        for (uint32_t id = 0; id * 16 + 16 <= mtxp.size(); ++id) {
            uint32_t flags;
            float scale, offset;
            std::memcpy(&flags, mtxp.data() + id * 16, 4), std::memcpy(&scale, mtxp.data() + id * 16 + 4, 4);
            std::memcpy(&offset, mtxp.data() + id * 16 + 8, 4);
            if ((flags & 1) || (scale == 0.0f && offset == 1.0f))
                continue;
            if (id * 4 + 4 <= mhid.size()) {
                uint32_t fileId;
                std::memcpy(&fileId, mhid.data() + id * 4, 4);
                if (fileId)
                    tile.push_back("#" + std::to_string(fileId));
            } else if (id < names.size())
                tile.push_back(Lower(names[id]));
        }
        std::sort(tile.begin(), tile.end());
        tile.erase(std::unique(tile.begin(), tile.end()), tile.end());
        t.tileHeights.push_back(std::move(tile));
    }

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

    void Report(const Totals& t)
    {
        std::printf("\nmaps %llu, tiles %llu (with _tex0 %llu), chunks %llu\n", (unsigned long long)t.maps, (unsigned long long)t.tiles,
                    (unsigned long long)t.tex0, (unsigned long long)t.chunks);
        std::printf("map flags (MPHD):");
        for (const auto& [bit, n] : t.mapFlags)
            std::printf(" 0x%X:%llu", bit, (unsigned long long)n);
        std::printf("\nupside down (0x20):");
        for (const std::string& m : t.upsideDown)
            std::printf(" %s", m.c_str());
        std::printf("\nchunks by layers:");
        for (int k = 0; k < 10; ++k)
            std::printf(" %d:%llu", k, (unsigned long long)t.layerChunks[k]);
        std::printf("\npast four: %llu chunks big alpha, %llu 4-bit; %llu extra layers (%llu RLE); pass textures %.1f MB over the corpus, "
                    "worst tile %.1f KB, %.1f KB a tile on average\n",
                    (unsigned long long)t.bigChunks, (unsigned long long)t.nibbleChunks, (unsigned long long)t.extraLayers,
                    (unsigned long long)t.rleExtra, t.passBytes / 1e6, t.worstTilePass / 1024.0,
                    t.tex0 ? t.passBytes / 1024.0 / static_cast<double>(t.tex0) : 0.0);
        std::printf("MTXP: %llu tiles, %llu entries, cube flag %llu, height parameters set %llu, MHID %llu tiles; scales:",
                    (unsigned long long)t.mtxpTiles, (unsigned long long)t.mtxpEntries, (unsigned long long)t.cubeFlag,
                    (unsigned long long)t.heightParams, (unsigned long long)t.mhidTiles);
        for (int k = 0; k < 16; ++k)
            if (t.scaleHist[k])
                std::printf(" %d:%llu", k, (unsigned long long)t.scaleHist[k]);
        std::printf(" (%zu maps scaled)\n", t.scaledMaps.size());
        std::printf("MCLV: %llu chunks (%llu not all zero) in %llu tiles, %llu of them on maps flagged 0x10; MCCV %llu chunks; maps:",
                    (unsigned long long)t.mclvChunks, (unsigned long long)t.mclvLit, (unsigned long long)t.mclvTiles,
                    (unsigned long long)t.mclvFlagged, (unsigned long long)t.mccvChunks);
        for (size_t k = 0; k < t.vertexLightMaps.size() && k < 12; ++k)
            std::printf(" %s", t.vertexLightMaps[k].c_str());
        std::printf("%s\n", t.vertexLightMaps.size() > 12 ? " ..." : "");
        std::printf("MTCG: %llu tiles, %llu entries, %llu used, %zu grading files, %zu ramp files:",
                    (unsigned long long)t.mtcgTiles, (unsigned long long)t.mtcgEntries, (unsigned long long)t.mtcgUsed,
                    t.gradingFiles.size(), t.rampFiles.size());
        int shown = 0;
        for (uint32_t id : t.gradingFiles)
            if (shown++ < 8)
                std::printf(" %u", id);
        std::printf(" / ramps");
        shown = 0;
        for (uint32_t id : t.rampFiles)
            if (shown++ < 8)
                std::printf(" %u", id);
        std::printf("\n");
        for (const std::string& e : t.gradingExamples)
            std::printf("  MTCG %s\n", e.c_str());
        for (const std::string& e : t.errorExamples)
            std::printf("ERROR %s\n", e.c_str());
        std::printf("%llu errors\n", (unsigned long long)t.errors);
    }
}

int main(int argc, char** argv)
{
    if (argc < 2 || !argv[1][0]) {
        std::printf("no corpus (WXL_CORPUS_DIR, world/maps folders separated by ';'): skipped\n");
        return kSkipped;
    }
    Totals totals;
    std::stringstream folders(argv[1]);
    for (std::string folder; std::getline(folders, folder, ';');) {
        if (folder.empty())
            continue;
        Totals one;
        const long read = wxl::corpus::Walk(folder, IsRoot, [&](const wxl::corpus::File& file) { Tile(folder + "/" + file.path, file.bytes, one); });
        if (read < 0) {
            std::printf("FAIL %s cannot be read\n", folder.c_str());
            return 1;
        }
        std::printf("== %s", folder.c_str());
        Report(one);
        HeightReport(folder, one);
        BlendReport(one);
        totals.errors += one.errors;
    }
    return totals.errors ? 1 : 0;
}
