// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog's drawing: the height fog a record makes (fog/RetailFogPixel.hpp, the twin of shaders/RetailFog.hlsli) against
// numbers worked out by hand from the disassembly (asm/pixel/liquidfog/000.asm), with the records wxl.scene.fog publishes for
// map 2706's global set (LightParams 6412) and map 2910's (LightParams 3944); the fog volumes' formulas (004.asm) and a fog
// volume's surface laid as CChunkLiquid::CreateVertXY lays a liquid (fog/LiquidFogModel.hpp); the native pass's parameter
// block. How a light state becomes a record, and where the fog is all but opaque, are the scene's (its tests).

#include <windows.h>

#include "Check.hpp"
#include "FogRecords.hpp"
#include "fog/LiquidFogModel.hpp"
#include "fog/RetailFogPixel.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
    using namespace test;
    using namespace wxl_modern_adt::fog;
    using test::RecordOf;

    bool Near(float a, float b, float tolerance = 1.0e-5f) { return std::fabs(a - b) <= tolerance * std::fmax(1.0f, std::fabs(b)); }

    void Rgb(float (&out)[3], uint32_t c)
    {
        out[0] = ((c >> 16) & 0xFF) / 255.0f, out[1] = ((c >> 8) & 0xFF) / 255.0f, out[2] = (c & 0xFF) / 255.0f;
    }

    /// The record wxl.scene.fog publishes for map 2706's global set (LightParams 6412, LightData at 00:00: FogDensity 5,
    /// FogHeight 0, FogHeightScaler 0.0012, FogHeightDensity 1, EndFogColorDistance 500, its own height curve, no sun fog; the
    /// densities at 0.001 a yard) from a camera `z` yards high.
    Registers Set6412(float z)
    {
        Registers r;
        r.density = 5.0f * 0.001f;
        r.heightDensity = 1.0f * 0.001f;
        r.heightScaler = 0.0012f;
        r.plane = z;
        const float curve[4] = {0.18884f, 0.20615f, 0.61455f, 0.00125f};
        std::memcpy(r.curve, curve, sizeof curve);
        r.colourDistance = 500.0f;
        Rgb(r.sky, 0x183069);
        Rgb(r.farColour, 0x131D35);
        Rgb(r.height, 0x12192A);
        Rgb(r.farHeight, 0x0D3C79);
        return r;
    }

    /// The record wxl.scene.fog publishes for map 2910's set (LightParams 3944 at 09:00: FogDensity 2, FogHeight 500,
    /// FogHeightScaler 0.000625, FogHeightDensity 40, FogHeightCoefficients all 0 read as the line, EndFogColorDistance 1600,
    /// black colours) from a camera `z` yards high.
    Registers Set3944(float z)
    {
        Registers r;
        r.density = 2.0f * 0.001f;
        r.heightDensity = 40.0f * 0.001f;
        r.heightScaler = 0.000625f;
        r.plane = z - 500.0f;
        r.colourDistance = 1600.0f;
        return r;
    }

    void Height()
    {
        const FogRecord m = RecordOf(Set6412(100.0f));
        const float origin[3] = {0, 0, 0};
        Check(Near(Evaluate(m, origin).t, 1.0f), "Evaluate: nothing between the camera and itself");

        // 300 yards away at the camera's height (100 above FogHeight): l.103-113 x = 1 - sat(100 * 0.0012) = 0.88,
        // ht = 1 - sat(0.18884 x^3 + 0.20615 x^2 + 0.61455 x + 0.00125); l.99-102, l.115-120 T = lerp(e^-1.5, e^-0.3, ht).
        const float level[3] = {300, 0, 0};
        const FogSample s = Evaluate(m, level);
        const float x = 0.88f;
        const float ht = 1.0f - (0.18884f * x * x * x + 0.20615f * x * x + 0.61455f * x + 0.00125f);
        const float want = std::exp(-1.5f) + ht * (std::exp(-0.3f) - std::exp(-1.5f));
        Check(Near(s.height, ht, 1.0e-4f) && Near(s.t, want, 1.0e-4f), "Evaluate: 300 yards at 100 above the plane, T = lerp(Tm, Th, ht)");

        // Below the plane (z -50): x = 1, poly 1.0108 saturates, ht = 0, T the main exponential alone.
        const float low[3] = {0, 300, -150};
        const float d = std::sqrt(300.0f * 300.0f + 150.0f * 150.0f);
        const FogSample l = Evaluate(m, low);
        Check(l.height == 0.0f && Near(l.t, std::exp(-d * 0.005f), 1.0e-4f), "Evaluate: under the height plane, ht 0 and T = exp(-d FogDensity)");
        Check(Evaluate(m, low).t < Evaluate(m, level).t, "Evaluate: denser low (FogDensity 5) than high (FogHeightDensity 1)");

        // The colour (l.178-185): at ht 0, lerp(SkyFog, EndFog, t^3) with t = len / 500.
        const float c = d / 500.0f;
        const float wantR = 0x18 / 255.0f + c * c * c * (0x13 / 255.0f - 0x18 / 255.0f);
        Check(Near(l.colour[0], wantR, 1.0e-4f), "Evaluate: the colour runs from SkyFog to EndFog by (len / EndFogColorDistance)^3");

        // The end ramp (l.114, l.121-123): FogEnd 400, at 350 yards T at most sat((1 - 350 / 400) * 1.428571).
        Registers ended = Set6412(0.0f);
        ended.end = 400.0f;
        ended.density = 0.0f;
        ended.heightDensity = 0.0f;
        const FogRecord e = RecordOf(ended);
        const float at350[3] = {350, 0, 0};
        Check(Near(Evaluate(e, at350).t, (1.0f - 350.0f / 400.0f) * 1.428571f, 1.0e-4f), "Evaluate: the end ramp, 0 at FogEnd from 0.3 FogEnd");

        // The sun fog (l.186-197): looking straight at the sun with SunFogAngle 0.5, sf = 1: the colour is SunFogColor.
        Registers sunny = Set6412(100.0f);
        sunny.sunAngle = 0.5f;
        sunny.sunColour[0] = 1.0f;
        sunny.sunStrength = 1.0f;
        sunny.sunDir[0] = 1.0f, sunny.sunDir[1] = 0.0f, sunny.sunDir[2] = 0.0f;
        const FogSample sun = Evaluate(RecordOf(sunny), level);
        Check(Near(sun.colour[0], 1.0f, 1.0e-4f) && Near(sun.colour[1], 0.0f, 1.0e-4f), "Evaluate: toward the sun the fog takes SunFogColor");

        float out[3];
        const float surface[3] = {1.0f, 1.0f, 1.0f};
        Apply(m, s, surface, out);
        Check(Near(out[0], s.colour[0] + s.t * (1.0f - s.colour[0])), "Apply: lerp(fog colour, surface, T)");
    }

    void Volumes()
    {
        float floats[18] = {};
        floats[0] = 0.00004f, floats[1] = 0.25f, floats[3] = 1.0f, floats[4] = 0.2f, floats[5] = 24.0f, floats[9] = -0.15f, floats[10] = 0.07f;
        const VolumeParams p = VolumeOf(floats, 0xFF6A8BA9u);   // LiquidType 1133, 9CAS Fog Pool
        Check(Near(p.colour[0], 0x6A / 255.0f) && Near(p.colour[2], 0xA9 / 255.0f) && Near(p.density, 0.25f) && Near(p.falloff, 0.00004f) &&
                  Near(p.angleB, 24.0f) && Near(p.speedA, -0.15f),
              "VolumeOf: 1133's Color[0], Float[1], Float[0], Float[5], Float[9]");
        Check(Near(VolumeOf(floats, 0x80FF0000u).colour[0], 128.0f / 255.0f), "VolumeOf: the colour times its alpha (cb1[18].xyz * cb1[18].w)");
        Check(Near(VolumeNoise(0.5f, 0.4f), 0.6f) && VolumeNoise(1.0f, 1.0f) == 1.0f, "VolumeNoise: sat(a b + b)");
        // 004.asm l.62-70: looking down through 10 yards, x = 10; looking up, at most 2 n.
        Check(Near(VolumeAlpha(0.5f, 10.0f, -0.5f, 1.0f, 0.25f), 1.0f - std::exp(-1.25f)), "VolumeAlpha: looking down, 1 - exp(-thick n density)");
        Check(Near(VolumeAlpha(0.5f, 10.0f, 0.5f, 1.0f, 0.25f), 1.0f - std::exp(-0.125f)), "VolumeAlpha: looking up, the thickness held under 2 n");
        Check(Near(DistanceFactor(100.0f, 0.00004f), std::exp(-0.004f)), "DistanceFactor: exp(-distance falloff)");

        // CreateVertXY: vertex (row r, column c) at (left - (r + y) cell, top - (c + x) cell); two cells, one missing.
        VolumeVertex v[24];
        const float heights[6] = {1, 2, 3, 4, 5, 6};
        const uint32_t all = BuildSurface(100.0f, 200.0f, 3, 2, 2, 1, heights, 0.0f, nullptr, v, 24);
        Check(all == 12 && Near(v[0].x, 100.0f - 2 * kCellYards) && Near(v[0].y, 200.0f - 3 * kCellYards) && v[0].z == 1.0f,
              "BuildSurface: a 2 x 1 instance at (3, 2): 12 vertices from its corner");
        Check(Near(v[1].y, 200.0f - 4 * kCellYards) && v[1].z == 2.0f && Near(v[2].x, 100.0f - 3 * kCellYards) && v[2].z == 4.0f,
              "BuildSurface: the next column along y, the next row along x, heights row by row");
        const uint8_t second = 0x2;
        const uint32_t some = BuildSurface(100.0f, 200.0f, 3, 2, 2, 1, nullptr, 7.0f, &second, v, 24);
        Check(some == 6 && Near(v[0].y, 200.0f - 4 * kCellYards) && v[0].z == 7.0f, "BuildSurface: only the cells the exists bits hold, flat");
        Check(BuildSurface(0, 0, 0, 0, 8, 8, nullptr, 0.0f, nullptr, v, 24) == 24, "BuildSurface: never past its room");
    }

    /// FogHeightCoefficients all 0 read as the line by the scene: the main density under FogHeight, the height density over it.
    void ZeroCurve()
    {
        const FogRecord m = RecordOf(Set3944(100.0f));
        const float level[3] = {300, 0, 0};
        const FogSample s = Evaluate(m, level);
        Check(s.height == 0.0f && Near(s.t, std::exp(-300.0f * 0.002f), 1.0e-4f),
              "Evaluate: 400 yards under FogHeight, ht 0 and T = exp(-d FogDensity)");
        // 800 yards over the plane: x = 1 - sat(800 * 0.000625) = 0.5, ht = 1 - 0.5.
        const FogRecord high = RecordOf(Set3944(1300.0f));
        Check(Near(Evaluate(high, level).height, 0.5f, 1.0e-4f), "Evaluate: 800 yards over FogHeight, ht 0.5 by the line");
    }

    /// The view's end ramp (ours, f[7].yz): nothing before its start, opaque from its end, half way between at its middle.
    void View()
    {
        Registers view;
        view.viewStart = 700.0f, view.viewEnd = 1000.0f;
        view.viewColour[0] = 0.2f, view.viewColour[1] = 0.4f, view.viewColour[2] = 0.8f;
        const FogRecord r = RecordOf(view);
        const float before[3] = {500.0f, 0.0f, 0.0f}, middle[3] = {0.0f, 850.0f, 0.0f}, end[3] = {0.0f, 0.0f, 1000.0f};
        Check(std::fabs(Evaluate(r, before).t - 1.0f) < 1.0e-5f && std::fabs(Evaluate(r, middle).t - 0.5f) < 1.0e-4f && Evaluate(r, end).t == 0.0f,
              "ViewRamp: 1 before 700 yards, 0.5 at 850, 0 at 1000");
        const FogSample at = Evaluate(r, end);
        Check(std::fabs(at.colour[0] - 0.2f) < 1.0e-5f && std::fabs(at.colour[2] - 0.8f) < 1.0e-5f,
              "ViewRamp: opaque, the view's own colour");
        const FogRecord off = ClearRecord();
        Check(off.f[7][2] == 0.0f && Evaluate(off, end).t == 1.0f, "ViewRamp: none without a view end");
    }

    /// The native pass's parameter block (fog/RetailFogPixel.hpp MakeFogParams): a turned view, a letterboxed viewport, the
    /// view's end ramp, the sky covered and uncovered.
    void ParamsLayout()
    {
        Registers registers = Set6412(100.0f);
        registers.viewStart = 300.0f, registers.viewEnd = 600.0f;
        registers.viewColour[0] = 0.5f, registers.viewColour[1] = 0.6f, registers.viewColour[2] = 0.9f;
        const FogRecord rec = RecordOf(registers);
        PixelFrame p;
        const float a = -2.0f, b = 1.002f;
        p.depthRange[0] = 0.0f, p.depthRange[1] = 1.0f, p.depthRange[2] = a, p.depthRange[3] = b;
        p.lens[0] = 1.5f, p.lens[1] = 2.0f;
        p.window[0] = 0.1f, p.window[1] = 0.05f, p.window[2] = 1.0f / 0.8f, p.window[3] = 1.0f / 0.9f;
        // View x -> world y, view y -> world z (up), view z -> world x, turned 30 degrees about up.
        const float c = std::cos(0.5235988f), s = std::sin(0.5235988f);
        const float rows[3][3] = {{-s, c, 0.0f}, {0.0f, 0.0f, 1.0f}, {c, s, 0.0f}};
        std::memcpy(p.toWorld, rows, sizeof rows);
        p.sky[0] = 1.0f, p.sky[2] = 0.1392f, p.sky[3] = 0.4226f;
        // The record, then rows 14 to 20 as RetailFog.hlsl's c14-c20.
        const FogParams params = MakeFogParams(rec, p);
        Check(std::memcmp(params.rows, rec.f, sizeof rec.f) == 0 && params.rows[14][2] == a && params.rows[15][1] == 2.0f &&
                  params.rows[16][0] == 0.1f && params.rows[18][2] == 1.0f && params.rows[20][3] == 0.4226f,
              "RetailFogPixel.hpp: FogParams laid out as shaders/native/fog.hlsl reads it (336 bytes)");
    }
}

int main()
{
    View();
    Height();
    ZeroCurve();
    Volumes();
    ParamsLayout();
    return Result();
}
