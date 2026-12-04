// SPDX-License-Identifier: GPL-3.0-or-later
// What the retail water's test files share: the pixel program's scene (the projection, the normal map, the foam, the colour and
// the depth the interpreter samples), a generator of pixels and the file read. Each function runs from main (RetailWaterTest.cpp).

#pragma once

#include "Check.hpp"
#include "ProgramMachine.hpp"
#include "water/WaterModel.hpp"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace water_test
{
    using namespace test;
    using namespace wxl_modern_adt::water;
    using programs::Vec;

    /// The formulas of water/WaterModel against numbers worked out by hand (RetailWaterTest.cpp).
    void Formulas();
    /// The native passes' descriptions and parameter block (RetailWaterNative.cpp).
    void NativeWaterTests();
    /// The built water pixel programs run by the interpreter against the formulas put together (RetailWaterPixel.cpp).
    void PixelPrograms(const std::string& shaders);
    /// The same for the surface liquids (RetailWaterSurface.cpp).
    void SurfacePrograms(const std::string& shaders);

    inline bool Near(float a, float b, float tolerance = 1.0e-5f) { return std::fabs(a - b) <= tolerance; }

    struct Random
    {
        uint32_t s;
        float Unit()
        {
            s = s * 1664525u + 1013904223u;
            return static_cast<float>(s >> 8) / 16777216.0f;
        }
        float Range(float a, float b) { return a + (b - a) * Unit(); }
    };

    constexpr float kNear = 0.5f, kFar = 2000.0f, kProjB = kFar / (kFar - kNear), kProjA = -kFar * kNear / (kFar - kNear);
    constexpr float kWidth = 1920.0f, kHeight = 1080.0f;

    inline Vec ColourAt(const Vec& at) { return {at[0], at[1], 0.5f, 1.0f}; }
    inline float SceneYards(float u, float v) { return 20.0f + 10.0f * u + 5.0f * v; }
    inline Vec DepthAt(const Vec& at) { return {kProjB + kProjA / SceneYards(at[0], at[1]), 0, 0, 1}; }

    inline float Dot3(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    inline Vec Normal3(const Vec& a)
    {
        const float l = std::sqrt(Dot3(a, a));
        return {a[0] / l, a[1] / l, a[2] / l, 0};
    }

    inline std::vector<uint8_t> ReadFile(const std::string& path)
    {
        std::ifstream f(path, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
}
