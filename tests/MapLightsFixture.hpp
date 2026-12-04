// SPDX-License-Identifier: GPL-3.0-or-later
// The shared parts of the map lights test: the comparison and the client's falloff, and the groups of checks each file holds.

#pragma once

#include "Check.hpp"
#include "maplight/MapLights.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace maplight_test
{
    using namespace wxl_modern_adt::maplight;
    using test::Check;

    inline bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps * std::max(1.0f, std::fabs(b)); }

    /// The client's programs: colour / (c + l d + q d^2) (Shaders\Vertex\arbvp1: ADD c25 after MAD c27, MUL c26, then RCP).
    inline float Falloff(const Attenuation& a, float d) { return 1.0f / (a.constant + a.linear * d + a.quadratic * d * d); }

    inline std::vector<std::string> Split(const char* list)
    {
        std::vector<std::string> out;
        std::string s = list ? list : "";
        size_t at = 0;
        while (at <= s.size())
        {
            const size_t end = s.find(';', at);
            const std::string part = s.substr(at, end == std::string::npos ? std::string::npos : end - at);
            if (!part.empty())
                out.push_back(part);
            if (end == std::string::npos)
                break;
            at = end + 1;
        }
        return out;
    }

    /// The _lgt.wdt reader on made-up files, then on the real ones (MapLightsReaderTest.cpp).
    void ParseMadeUp();
    void RealFiles();

    /// The client's point light terms, the rules, the animations, the choice and the native packing (MapLightsTermsTest.cpp).
    void Terms();
    void Rules();
    void Animations();
    void Choice();
    void NativeLightsV4();

    /// The client's light grid and the terrain's lights (MapLightsGridTest.cpp).
    void Grid();
    void TerrainEdges();

    /// The answers kept from one frame to the next (MapLightsKeptTest.cpp).
    void Kept();
}
