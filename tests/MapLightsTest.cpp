// SPDX-License-Identifier: GPL-3.0-or-later
// The retail map lights: the _lgt.wdt reader, the client's point light terms, the rules, the flicker and the day on made-up
// records; the window against the client's light grid; with real files (WXL_MAP_LIGHTS: _lgt.wdt paths, ';' between) each
// file read whole, its tiles against its positions (game coordinates) and every light given terms the programs can use; the
// answers kept from one frame to the next (maplight/Kept.hpp) against the same answers worked out again, on made-up lights
// and on the real files'.

#include "MapLightsFixture.hpp"

using namespace maplight_test;

int main()
{
    ParseMadeUp();
    Terms();
    Rules();
    Animations();
    Grid();
    Choice();
    TerrainEdges();
    RealFiles();
    Kept();
    NativeLightsV4();
    return test::Result();
}
