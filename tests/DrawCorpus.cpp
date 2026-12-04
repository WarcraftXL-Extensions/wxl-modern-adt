// SPDX-License-Identifier: GPL-3.0-or-later
// What the drawing features meet over corpora of maps: flags, layers past four, scales, vertex light, grading, the height
// blend's _h textures and draws, the blend meshes (read, linked, drawn or left out), bytes.

#include "DrawCorpus.hpp"

#include "wxl/corpus/Corpus.hpp"

#include <cstdio>
#include <sstream>
#include <string>

using namespace draw_corpus;

namespace
{
    constexpr int kSkipped = 77;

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
