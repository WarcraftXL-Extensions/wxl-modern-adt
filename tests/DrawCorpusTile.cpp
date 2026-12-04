// SPDX-License-Identifier: GPL-3.0-or-later
// The corpus walk's tile reader: a tile's flags, vertex light, layers past four decoded as the pass decodes them, scales,
// grading entries and the height blend's _h textures.

#include "DrawCorpus.hpp"

#include "draw/ExtraAlpha.hpp"
#include "draw/ProgramSlots.hpp"

#include "wxl/formats/Chunks.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace draw_corpus
{
    using namespace wxl_modern_adt::draw;
    using wxl::formats::Chunks;
    using wxl::formats::Tag;

    namespace
    {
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

        struct RootChunk
        {
            uint32_t flags = 0;
            bool hasShadow = false;
        };

    }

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
}
