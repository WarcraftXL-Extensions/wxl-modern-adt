// SPDX-License-Identifier: GPL-3.0-or-later
// The retail fog: the record a LightData row makes (fog/RetailFogModel) and its fog against numbers worked out by hand from
// the disassembly (asm/pixel/liquidfog/000.asm, the height fog; 004.asm, the fog volumes), with map 2706's global set
// (LightParams 6412, LightData at 00:00); a fog volume's surface laid as CChunkLiquid::CreateVertXY lays a liquid; the
// native pass's parameter block.

#include <windows.h>

#include "Check.hpp"
#include "fog/RetailFogModel.hpp"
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

    bool Near(float a, float b, float tolerance = 1.0e-5f) { return std::fabs(a - b) <= tolerance * std::fmax(1.0f, std::fabs(b)); }

    WXL_LightRgb Rgb(uint32_t c) { return {((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f}; }

    /// LightData of LightParams 6412 (map 2706's global light) at Time 0, as lightdata.db2 12.1.7 holds it.
    WXL_LightState Row6412()
    {
        WXL_LightState s{};
        s.valid = 1;
        s.lightId = 13346;
        s.paramsId = 6412;
        s.fogEnd = 0.0f;
        s.fogScaler = 0.0f;
        s.fogDensity = 5.0f;
        s.fogHeight = 0.0f;
        s.fogHeightScaler = 0.0012f;
        s.fogHeightDensity = 1.0f;
        s.sunFogAngle = 1.0f;
        s.sunFogStrength = 1.0f;
        s.endFogColorDistance = 500.0f;
        const float h[4] = {0.00125f, 0.61455f, 0.20615f, 0.18884f};
        std::memcpy(s.fogHeightCoefficients, h, sizeof h);
        s.skyFog = Rgb(0x183069);
        s.endFogColor = Rgb(0x131D35);
        s.fogHeightColor = Rgb(0x12192A);
        s.endFogHeightColor = Rgb(0x0D3C79);
        return s;
    }

    FogScene Camera(float z)
    {
        FogScene scene;
        scene.cameraZ = z;
        scene.farClip = 1000.0f;
        return scene;
    }

    void Record()
    {
        RecordNotes notes;
        const FogRecord m = RecordOf(Row6412(), Camera(100.0f), &notes);
        const auto& f = m.f;
        Check(Near(f[0][2], 0.005f) && Near(f[4][0], 0.001f), "RecordOf: FogDensity 5 and FogHeightDensity 1 as 0.005 and 0.001 a yard");
        Check(!notes.endGiven && f[0][1] >= kNoDistance, "RecordOf: FogEnd 0 gives no end ramp");
        Check(Near(f[2][2], 1.0f) && Near(f[2][3], 100.0f) && Near(f[3][3], 0.0012f),
              "RecordOf: the height plane at FogHeight 0 from a camera at 100 yards, scaled by FogHeightScaler");
        Check(Near(f[9][0], 0.18884f) && Near(f[9][1], 0.20615f) && Near(f[9][2], 0.61455f) && Near(f[9][3], 0.00125f),
              "RecordOf: FogHeightCoefficients with x^3 first");
        Check(!notes.sunGiven && f[7][0] == 0.0f, "RecordOf: a black SunFogColor (and an angle of 1) is no sun fog");
        Check(notes.endColourGiven && Near(f[6][3], 500.0f) && Near(f[12][2], 1.0f) && Near(f[12][3], 1.0f),
              "RecordOf: EndFogColorDistance 500, the end fog off (f[12].z 1), weight 1");
        Check(Near(f[3][0], 0x18 / 255.0f) && Near(f[4][1], 0x13 / 255.0f) && Near(f[6][2], 0x2A / 255.0f) && Near(f[13][2], 0x79 / 255.0f),
              "RecordOf: SkyFog in f[3].xyz, EndFog in f[4].yzw, FogHeightColor in f[6].xyz, EndFogHeightColor in f[13].xyz");
        WXL_LightState black = Row6412();
        black.endFogColor = {};
        black.fogHeightColor = {};
        const FogRecord b = RecordOf(black, Camera(100.0f));
        Check(Near(b.f[4][1], b.f[3][0]) && Near(b.f[6][0], b.f[3][0]), "RecordOf: a black EndFog or FogHeight colour takes SkyFog's");
    }

    void Height()
    {
        const FogRecord m = RecordOf(Row6412(), Camera(100.0f));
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
        WXL_LightState ended = Row6412();
        ended.fogEnd = 400.0f;
        ended.fogDensity = 0.0f;
        ended.fogHeightDensity = 0.0f;
        const FogRecord e = RecordOf(ended, Camera(0.0f));
        const float at350[3] = {350, 0, 0};
        Check(Near(Evaluate(e, at350).t, (1.0f - 350.0f / 400.0f) * 1.428571f, 1.0e-4f), "Evaluate: the end ramp, 0 at FogEnd from 0.3 FogEnd");

        // The sun fog (l.186-197): looking straight at the sun with SunFogAngle 0.5, sf = 1: the colour is SunFogColor.
        WXL_LightState sunny = Row6412();
        sunny.sunFogColor = {1.0f, 0.0f, 0.0f};
        sunny.sunFogAngle = 0.5f;
        FogScene scene = Camera(100.0f);
        scene.sunDir[0] = 1.0f, scene.sunDir[1] = 0.0f, scene.sunDir[2] = 0.0f;
        const FogSample sun = Evaluate(RecordOf(sunny, scene), level);
        Check(Near(sun.colour[0], 1.0f, 1.0e-4f) && Near(sun.colour[1], 0.0f, 1.0e-4f), "Evaluate: toward the sun the fog takes SunFogColor");

        // OpaqueDistance: at the plane's height ht is 0 and T = exp(-0.005 d): 5% left at ln(20) / 0.005 yards; a far clip
        // nearer than that is the answer.
        const FogRecord ground = RecordOf(Row6412(), Camera(0.0f));
        Check(Near(OpaqueDistance(ground, 0.05f, 2000.0f), std::log(20.0f) / 0.005f, 1.0e-3f) &&
                  OpaqueDistance(ground, 0.05f, 300.0f) == 300.0f,
              "OpaqueDistance: where 5% is left along the ground, at most the far clip");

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

    /// LightData of LightParams 3944 (map 2910's Lights 15276 and 15277, Greywake) at Time 1080 (09:00), as lightdata.db2
    /// 12.1.7 holds it: FogHeightCoefficients all 0.
    WXL_LightState Row3944()
    {
        WXL_LightState s{};
        s.valid = 1;
        s.lightId = 15277;
        s.paramsId = 3944;
        s.fogDensity = 2.0f;
        s.fogHeight = 500.0f;
        s.fogHeightScaler = 0.000625f;
        s.fogHeightDensity = 40.0f;
        s.sunFogAngle = 0.74426f;
        s.sunFogStrength = 1.0f;
        s.endFogColorDistance = 1600.0f;
        return s;
    }

    /// FogHeightCoefficients all 0: read as the line, the main density under FogHeight and the height density
    /// over it; read literally (the scene's RetailFogLinearHeightCurve off), the height density at every height.
    void ZeroCurve()
    {
        RecordNotes notes;
        const FogRecord m = RecordOf(Row3944(), Camera(100.0f), &notes);
        Check(notes.heightCurveLinear && m.f[9][0] == 0.0f && m.f[9][1] == 0.0f && m.f[9][2] == 1.0f && m.f[9][3] == 0.0f,
              "RecordOf: four zeros read as the line, poly3(x) = x");
        const float level[3] = {300, 0, 0};
        const FogSample s = Evaluate(m, level);
        Check(s.height == 0.0f && Near(s.t, std::exp(-300.0f * 0.002f), 1.0e-4f),
              "Evaluate: 400 yards under FogHeight, ht 0 and T = exp(-d FogDensity)");
        // 800 yards over the plane: x = 1 - sat(800 * 0.000625) = 0.5, ht = 1 - 0.5.
        const FogRecord high = RecordOf(Row3944(), Camera(1300.0f));
        Check(Near(Evaluate(high, level).height, 0.5f, 1.0e-4f), "Evaluate: 800 yards over FogHeight, ht 0.5 by the line");
        Check(OpaqueDistance(m, 0.05f, 1000.0f) == 1000.0f, "OpaqueDistance: under FogHeight, 5% left past ln(20) / 0.002 yards");

        FogScene literal = Camera(100.0f);
        literal.linearHeightCurve = false;
        RecordNotes literalNotes;
        const FogRecord l = RecordOf(Row3944(), literal, &literalNotes);
        Check(!literalNotes.heightCurveLinear && Evaluate(l, level).height == 1.0f, "RecordOf: off, the four zeros as they are, ht 1");
        Check(Near(OpaqueDistance(l, 0.05f, 1000.0f), std::log(20.0f) / 0.04f, 1.0e-3f),
              "OpaqueDistance: off, 5% left at 75 yards (the height density 0.04 a yard everywhere)");

        RecordNotes curveNotes;
        RecordOf(Row6412(), Camera(100.0f), &curveNotes);
        Check(!curveNotes.heightCurveLinear, "RecordOf: a row's own curve kept");
    }

    /// The view's end ramp (ours, f[7].yz): nothing before its start, opaque from its end, half way between at its middle;
    /// the opaque distance it gives is under its end.
    void View()
    {
        WXL_LightState none{};
        none.valid = 1;
        FogScene scene;
        scene.viewStart = 700.0f, scene.viewEnd = 1000.0f;
        scene.viewColour[0] = 0.2f, scene.viewColour[1] = 0.4f, scene.viewColour[2] = 0.8f;
        const FogRecord r = RecordOf(none, scene);
        const float before[3] = {500.0f, 0.0f, 0.0f}, middle[3] = {0.0f, 850.0f, 0.0f}, end[3] = {0.0f, 0.0f, 1000.0f};
        Check(std::fabs(Evaluate(r, before).t - 1.0f) < 1.0e-5f && std::fabs(Evaluate(r, middle).t - 0.5f) < 1.0e-4f && Evaluate(r, end).t == 0.0f,
              "ViewRamp: 1 before 700 yards, 0.5 at 850, 0 at 1000");
        const FogSample at = Evaluate(r, end);
        Check(std::fabs(at.colour[0] - 0.2f) < 1.0e-5f && std::fabs(at.colour[2] - 0.8f) < 1.0e-5f,
              "ViewRamp: opaque, the view's own colour");
        const float opaque = OpaqueDistance(r, 0.05f, 1277.0f);
        Check(opaque > 950.0f && opaque < 1000.0f, "ViewRamp: the opaque distance under the view's end");
        const FogRecord off = RecordOf(none, FogScene{});
        Check(off.f[7][2] == 0.0f && Evaluate(off, end).t == 1.0f, "ViewRamp: none without a view end");
    }

    /// The native pass's parameter block (fog/RetailFogPixel.hpp MakeFogParams): a turned view, a letterboxed viewport, the
    /// view's end ramp, the sky covered and uncovered.
    void ParamsLayout()
    {
        FogScene scene = Camera(100.0f);
        scene.viewStart = 300.0f, scene.viewEnd = 600.0f;
        scene.viewColour[0] = 0.5f, scene.viewColour[1] = 0.6f, scene.viewColour[2] = 0.9f;
        const FogRecord rec = RecordOf(Row6412(), scene);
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
    Record();
    Height();
    ZeroCurve();
    Volumes();
    ParamsLayout();
    return Result();
}
