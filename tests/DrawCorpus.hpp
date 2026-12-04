// SPDX-License-Identifier: GPL-3.0-or-later
// The corpus walk's totals and the parts that fill and report them: the tiles' layers and flags, the blend meshes, the height
// blend's textures. One executable, several files.

#pragma once

#include "draw/ProgramSlots.hpp"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace draw_corpus
{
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

    inline bool ReadFile(const std::string& path, std::vector<uint8_t>& out)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        out.assign(std::istreambuf_iterator<char>(in), {});
        return true;
    }

    inline std::string Lower(std::string s)
    {
        for (char& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    inline void Error(Totals& t, const std::string& what)
    {
        if (t.errors++ < 10)
            t.errorExamples.push_back(what);
    }

    /// A tile's root and its files beside it read into the totals (DrawCorpusTile.cpp).
    void Tile(const std::string& root, std::span<const uint8_t> bytes, Totals& t);

    /// A split root's blend meshes read into the totals (DrawCorpusBlend.cpp).
    void BlendTile(const std::string& stem, std::span<const uint8_t> root, Totals& t);

    /// The blend meshes of a folder, reported (DrawCorpusBlend.cpp).
    void BlendReport(const Totals& t);

    /// The height blend's _h textures of a folder, reported (DrawCorpusHeight.cpp).
    void HeightReport(const std::string& mapsFolder, const Totals& t);
}
