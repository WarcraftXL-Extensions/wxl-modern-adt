// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain programs run beside the client's own: every permutation of each family on sampled inputs gives the
// client's colour with the height blend off; with it on, retail's shares; a chunk of five to eight layers drawn in
// parts adds up to one blend of all its layers, the height blend on and off; the blend mesh programs give the form they
// are written for.
//
//   wxl-modern-adt-programs <our Shaders folder> [<the client's Shaders folder>]   (77: no client programs given)

#include "ProgramsFixture.hpp"

#include <cstdio>
#include <string>

using namespace programs_test;

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("usage: wxl-modern-adt-programs <our Shaders folder> [<the client's Shaders folder>]\n");
        return 2;
    }
    const std::string ours = argv[1];
    const std::string stock = argc > 2 ? argv[2] : "";
    if (stock.empty() || ReadFile(stock + "/Pixel/ps_3_0/Terrain1.bls").empty()) {
        std::printf("skipped: no client programs (WXL_STOCK_SHADERS: a folder of Pixel/ps_3_0/Terrain*.bls)\n");
        return 77;
    }

    TerrainFamilies(ours, stock);
    BlendMeshPrograms(ours);
    TerrainLightsVertex(ours, stock);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
