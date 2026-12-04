// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water: its formulas (water/WaterModel) against numbers worked out by hand from the disassembly
// (asm/pixel/procwaterabove/045.asm and 001.asm), then the built pixel programs (both permutations) run by the program
// interpreter on sampled pixels against the same formulas put together (argument: the built Shaders folder).

#include "Check.hpp"
#include "ProgramMachine.hpp"
#include "water/NativeWater.hpp"
#include "water/WaterModel.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
    using namespace test;
    using namespace wxl_modern_adt::water;
    using programs::Vec;

    bool Near(float a, float b, float tolerance = 1.0e-5f) { return std::fabs(a - b) <= tolerance; }

    void Formulas()
    {
        // 045.asm l.171-175, LiquidType 941 (8XP Puddle Water): Coefficient 0.00591 / 0.999 / 0.00348 / 0.0128.
        const float c941[4] = {0.00591f, 0.999f, 0.00348f, 0.0128f};
        Check(Near(Cubic(c941, 0.0f), 0.00591f), "Cubic: t = 0 gives Coefficient.x (0.00591)");
        Check(Near(Cubic(c941, 0.5f), 0.00591f + 0.4995f + 0.00087f + 0.0016f), "Cubic: t = 0.5 gives 0.50788");
        Check(Near(Cubic(c941, 0.25f), 0.00591f + 0.24975f + 0.0002175f + 0.0002f), "Cubic: t = 0.25 gives 0.25608");
        Check(Cubic(c941, 1.0f) == 1.0f, "Cubic: t = 1 sums to 1.02119, saturated to 1 (mad_sat)");
        const float falling[4] = {1.0f, -3.0f, 0.0f, 0.0f};
        Check(Cubic(falling, 0.5f) == 0.0f, "Cubic: a negative sum is saturated to 0");

        // l.176-177.
        Check(Near(ColourFactor(0.5f, 1.0f, -0.3f), 0.53f), "ColourFactor: curve * cb1[36].w + |0.1 * wave.y|");

        // l.156-158.
        Check(Fresnel(1.0f) == 0.0f && Near(Fresnel(0.5f), 0.5f) && Fresnel(-0.2f) == 1.0f && Fresnel(1.3f) == 0.0f,
              "Fresnel: 1 - sat(dot(-V, N))");

        // The scene's linearisation (SceneApi.h), against a Direct3D projection (near 0.5, far 2000).
        const float n = 0.5f, f = 2000.0f, projB = f / (f - n), projA = -f * n / (f - n);
        bool round = true;
        for (float z : {0.6f, 3.0f, 10.0f, 87.0f, 900.0f}) {
            const float d = projB + projA / z;
            round = round && std::fabs(LinearDepth(d, 0.0f, 1.0f, projA, projB) - z) <= z * 1.0e-4f;
            round = round && std::fabs(LinearDepth(0.2f + d * 0.6f, 0.2f, 0.8f, projA, projB) - z) <= z * 1.0e-4f;
        }
        Check(round, "LinearDepth: 0.6 to 900 yards back through a full and a reduced depth range");

        // l.182-184.
        Check(Near(RefractionStrength(0.01f, 10.0f, 0.5f), 0.095f), "RefractionStrength: 0.001 * 100 * (1.2 - 0.25)");
        Check(RefractionStrength(1.0f, 10.0f, 0.0f) == 1.0f && RefractionStrength(-1.0f, 10.0f, 0.0f) == 0.0f,
              "RefractionStrength: saturated both ways");

        // l.181, l.185-186.
        float u = 0, v = 0;
        RefractedUv(0.5f, 0.5f, 0.2f, -0.1f, 0.5f, u, v);
        Check(Near(u, 0.51f) && Near(v, 0.495f), "RefractedUv: uv + N.xy * 0.1 * strength");

        // l.237-238, l.187.
        Check(Near(WaterOpacity(0.3f, 0.5f), 0.2925f), "WaterOpacity: water.a * (1 - 0.1 f^2)");
        Check(Near(ReflectionWeight(0.0f), 0.1f) && Near(ReflectionWeight(1.0f), 0.6f) && Near(ReflectionWeight(0.5f), 0.225f),
              "ReflectionWeight: 0.1 + 0.5 f^2");

        // 001.asm l.85, l.138-143, l.161-163: at f = 0 the shore ramp is 1.2 * 0.2 = 0.24 yards long.
        Check(ShoreAlpha(0.0f, 0.0f) == 0.0f && Near(ShoreAlpha(0.12f, 0.0f), 0.5f) && Near(ShoreAlpha(0.24f, 0.0f), 1.0f) &&
                  ShoreAlpha(3.0f, 0.0f) == 1.0f,
              "ShoreAlpha: smoothstep over 1.2 (0.2 + 0.5 f^2) yards");
        Check(Near(ShoreAlpha(-0.5f, 0.0f), 0.5f) && Near(ShoreAlpha(-2.0f, 0.0f), 1.0f),
              "ShoreAlpha: in front of the scene, sat(-thick)");
        Check(Near(ShoreAlpha(0.12f, 1.0f), 0.12f / (1.2f * 0.7f) * 0.12f / (1.2f * 0.7f) * (3.0f - 2.0f * 0.12f / (1.2f * 0.7f))),
              "ShoreAlpha: the ramp grows with f^2");

        // l.243-255.
        Check(Near(Specular(1.0f, 32.0f, 1.0f, 1.0f, 1.0f), 1.2f), "Specular: (pow + max(N.z - 0.8, 0)) * f^2, facing");
        Check(Near(Specular(0.5f, 2.0f, 1.0f, 0.9f, 0.5f), (0.25f + 0.1f) * 0.25f), "Specular: half way");

        Check(Near(VerticalDepth(2.0f, 20.0f, 10.0f, 0.5f), 2.0f) && Near(VerticalDepth(2.0f, 20.0f, 10.0f, -0.5f), 2.0f),
              "VerticalDepth: along the ray, onto the vertical, either sign");
        Check(VerticalDepth(-1.0f, 20.0f, 10.0f, 0.5f) == 0.0f && VerticalDepth(1.0f, 20.0f, 0.0f, 0.5f) == 0.0f,
              "VerticalDepth: none in front of the scene or on the eye's plane");
        Check(DepthScale(0.0f) == kDefaultDepthScale && DepthScale(4.0f) == 4.0f, "DepthScale: MaxDarkenDepth, else the default");
        Check(Near(DepthCoordinate(2.0f, 4.0f), 0.5f) && DepthCoordinate(8.0f, 4.0f) == 1.0f, "DepthCoordinate: saturated ratio");

        // LiquidType 941's Float[]: 1, 0, 1, 1, 2.5, 90, 0.5, 0, 0.5, 0.2, 0.5.
        const float f941[18] = {1.0f, 0.0f, 1.0f, 1.0f, 2.5f, 90.0f, 0.5f, 0.0f, 0.5f, 0.2f, 0.5f};
        const Waves w = WavesOf(f941);
        Check(w.scaleA == 1.0f && w.angleA == 0.0f && w.speedA == 1.0f && w.scaleB == 1.0f && w.octave == 2.5f && w.angleB == 90.0f &&
                  w.normalScale == 0.5f && w.foam == 0.0f && w.speedB == 0.5f && w.colourScale == 0.5f,
              "WavesOf: LiquidType 941's Float[] in their places");
        float m[4];
        LayerMatrix(2.0f, 90.0f, m);
        Check(Near(m[0], 0.0f) && Near(m[1], -2.0f) && Near(m[2], 2.0f) && Near(m[3], 0.0f), "LayerMatrix: scale 2 turned 90 degrees");
        Check(Near(ScrollOffset(1.0f, 16.0f), 0.5f) && Near(ScrollOffset(0.5f, 96.0f), 0.5f) && Near(ScrollOffset(-1.0f, 8.0f), 0.75f),
              "ScrollOffset: speed * seconds / 32, wrapped to one length");
        // 001.asm l.35-58 at distance 0 (k = 0.2), n1 = (0.1, 0), n2 = (0, 0.05): n = 0.2 * (0.2, -0.05) + (0, 0.05) = (0.04, 0.04).
        const float n1[2] = {0.1f, 0.0f}, n2[2] = {0.0f, 0.05f};
        const SurfaceNormal sn = NormalOf(n1, n2, 0.0f, 1.0f, 1.0f);
        const float l = 1.0f / std::sqrt(0.04f * 0.04f * 2.0f + 1.0f);
        Check(Near(sn.bent[0], 0.04f * l) && Near(sn.bent[1], 0.04f * l), "NormalOf: the octaves blended at k = 0.2, (n, 1) normalised");
        const SurfaceNormal far = NormalOf(n1, n2, 2000.0f, 0.5f, 1.0f);
        Check(Near(far.bent[0], 0.1f / std::sqrt(0.01f + 1.0f)) && Near(far.bent[1], 0.0f), "NormalOf: far away (k = 1) the first octave doubled, times cb1[38].w");
        Check(Near(sn.normal[2] * sn.normal[2] + sn.normal[0] * sn.normal[0] + sn.normal[1] * sn.normal[1], 1.0f), "NormalOf: a unit normal");

        // 001.asm l.138-150, l.156-158: no thickness, looking straight down from 0 yards: (1.1 - 0) * weight * N.z.
        Check(Near(FoamAmount(0.0f, -1.0f, 0.0f, 0.5f, 0.0f, 1.0f), 0.55f), "FoamAmount: full at the shore line");
        Check(Near(FoamAmount(1.0f, -1.0f, 0.0f, 0.5f, 0.0f, 1.0f), 0.0f), "FoamAmount: gone past 2.5 * 0.2 / 2 = 0.25 yard of water looking down");
        Check(Near(FoamAmount(0.125f, -1.0f, 0.0f, 1.0f, 150.0f, 1.0f), 0.1f * 0.5f), "FoamAmount: half way, 150 yards away (0.1)");

        // procswamp 001.asm l.25-31, swamp 952's Float[0..3] = 0.003, 0.006, 0.01, 0.014.
        const float edges[4] = {0.003f, 0.006f, 0.01f, 0.014f};
        float sw[3];
        SwampWeights(0.0045f, edges, sw);
        Check(Near(sw[0], 0.5f) && sw[1] == 0.0f && sw[2] == 0.0f, "SwampWeights: half way from shallow to mid");
        SwampWeights(0.008f, edges, sw);
        Check(sw[0] == 1.0f && sw[1] == 0.0f && Near(sw[2], 0.5f), "SwampWeights: between the two blends");
        SwampWeights(0.02f, edges, sw);
        Check(sw[0] == 1.0f && sw[1] == 1.0f && sw[2] == 1.0f, "SwampWeights: deep");
        Check(Near(FelLit(0.8f, 0.5f, 0.0f), 0.4f) && Near(FelLit(0.8f, 0.5f, 1.0f), 0.8f) && Near(FelLit(0.8f, 0.5f, 0.57f), 0.4f + 0.57f * 0.4f),
              "FelLit: lerp(colour * light, colour, cb1[12].x)");
        Check(Near(FelGlow(0.2f, 0.3f, 0.5f, 0.5f, 0.4f, 1.9f), 0.5f * 0.25f * 0.4f * 1.9f), "FelGlow: (a + b) * alphas * d * cb1[13].z");
        Check(Near(SwampOpacity(0.1f, 1.0f), 0.35f) && Near(SwampOpacity(0.8f, 0.5f), 0.4f), "SwampOpacity: max(alpha, 0.35) * cb1[32].x");
        const float f1219[18] = {1.0f, 90.0f, -0.02f, 1.0f, 90.0f, -0.015f, 0.7f, 90.0f, -0.03f, 0.57f, -0.025f, 1.9f};
        const FelParams fel = FelOf(f1219);
        Check(fel.layer[0][0] == 1.0f && fel.layer[1][2] == -0.015f && fel.layer[2][0] == 0.7f && fel.emissive == 0.57f && fel.distortion == -0.025f &&
                  fel.glow == 1.9f,
              "FelOf: LiquidType 1219's Float[] in their places");

        // 045.asm l.205-213.
        Check(Near(ReflectionFade(0.0f, 0.0f, 0.0f), 1.0f, 1.0e-5f) && Near(ReflectionFade(0.5f, 0.0f, 0.0f), 0.5f * 1.333333f),
              "ReflectionFade: by the ray's height, max(0.75 - R.z^2, 0) / 0.75");
        Check(Near(ReflectionFade(0.0f, 0.5f, 0.5f), 0.75f * 1.333333f * 0.9375f * 0.9375f) && ReflectionFade(0.9f, 0.0f, 0.0f) == 0.0f &&
                  ReflectionFade(0.0f, 1.2f, 0.0f) == 0.0f,
              "ReflectionFade: by the screen's edges, (1 - x^4)(1 - y^4), none past them or for a ray steeper than 60 degrees");

        // The light set of map 2706 (6412): water colours 0, alphas 0.2 and 0.3.
        WXL_LightState s{};
        s.valid = 1;
        s.riverClose = {0, 0, 0};
        s.riverFar = {0, 0, 0};
        s.oceanClose = {0.1f, 0.2f, 0.3f};
        s.oceanFar = {0.4f, 0.5f, 0.6f};
        s.waterShallowAlpha = 0.2f;
        s.waterDeepAlpha = 0.3f;
        s.oceanShallowAlpha = 0.5f;
        s.oceanDeepAlpha = 0.9f;
        s.skyFog = {0.7f, 0.8f, 0.9f};
        const Colours river = ColoursOf(s, false), ocean = ColoursOf(s, true);
        Check(river.shallow.r == 0 && river.shallow.a == 0.2f && river.deep.a == 0.3f, "ColoursOf: river close/far, water alphas");
        Check(ocean.shallow.g == 0.2f && ocean.deep.b == 0.6f && ocean.shallow.a == 0.5f && ocean.deep.a == 0.9f,
              "ColoursOf: ocean close/far, ocean alphas");
        Check(river.sky.r == 0.7f && river.sky.b == 0.9f, "ColoursOf: the sky colour is SkyFog");
    }

    // --- The pixel program ---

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

    /// A normal map as newoceanbump holds one: rg about 0.5, b 1.
    Vec NormalAt(const Vec& at)
    {
        return {0.5f + 0.08f * std::sin(6.0f * at[0] + 1.0f), 0.5f + 0.08f * std::cos(5.0f * at[1]), 1.0f, 1.0f};
    }
    Vec FoamAt(const Vec& at) { return {0.5f + 0.5f * std::sin(9.0f * at[0]), 0.5f + 0.5f * std::cos(7.0f * at[1]), 0.6f, 1.0f}; }
    Vec ColourAt(const Vec& at) { return {at[0], at[1], 0.5f, 1.0f}; }
    float SceneYards(float u, float v) { return 20.0f + 10.0f * u + 5.0f * v; }
    Vec DepthAt(const Vec& at) { return {kProjB + kProjA / SceneYards(at[0], at[1]), 0, 0, 1}; }

    struct Pixel
    {
        Vec light, river, view, clip, up, axisX, axisY, sun, specular, diffuse, foam, pos;
        Vec rows[16];
    };

    float Dot3(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    Vec Normal3(const Vec& a)
    {
        const float l = std::sqrt(Dot3(a, a));
        return {a[0] / l, a[1] / l, a[2] / l, 0};
    }

    /// The program's result put together from WaterModel's formulas, in RetailWater.hlsl's order.
    Vec Reference(const Pixel& p, bool spec)
    {
        const Vec* r = p.rows;
        const float u = (p.pos[0] + 0.5f) * r[13][0], v = (p.pos[1] + 0.5f) * r[13][1];
        const float surface = r[12][2] / (p.clip[2] / p.clip[3] - r[12][3]);
        auto linear = [&](float raw) { return LinearDepth(raw, r[12][0], r[12][0] + 1.0f / r[12][1], r[12][2], r[12][3]); };
        const float scene = linear(DepthAt({u, v, 0, 0})[0]);
        const float thick = scene - surface;
        const float dist = std::sqrt(Dot3(p.view, p.view));
        const Vec V = {p.view[0] / dist, p.view[1] / dist, p.view[2] / dist, 0};

        const float octave = r[15][0];
        const Vec a = NormalAt({p.river[0], p.river[1], 0, 0}), b = NormalAt({p.river[2], p.river[3], 0, 0});
        const Vec c2 = NormalAt({p.river[0] * octave, p.river[1] * octave, 0, 0}), d2 = NormalAt({p.river[2] * octave, p.river[3] * octave, 0, 0});
        const float n1[2] = {a[0] + b[0] - 1.0f, a[1] + b[1] - 1.0f};
        const float n2[2] = {(c2[0] + d2[0] - 1.0f) * 1.4f, (c2[1] + d2[1] - 1.0f) * 1.4f};
        const SurfaceNormal sn = NormalOf(n1, n2, dist, r[14][2], r[14][1]);
        const float wy = sn.bent[1];
        const Vec local = {sn.normal[0], sn.normal[1], sn.normal[2], 0};
        Vec n{};
        for (int k = 0; k < 3; ++k)
            n[k] = p.axisX[k] * local[0] + p.axisY[k] * local[1] + p.up[k] * local[2];
        const Vec N = Normal3(n);
        const float fr = Fresnel(-Dot3(V, N));

        const float vertical = VerticalDepth(thick, dist, std::fabs(p.view[2]), Dot3(V, Normal3(p.up)));
        const float t = DepthCoordinate(vertical, r[11][3]);
        const float coef[4] = {r[8][0], r[8][1], r[8][2], r[8][3]};
        const float c = ColourFactor(Cubic(coef, t), r[14][0], wy);
        Vec water{}, lit{};
        for (int k = 0; k < 4; ++k)
            water[k] = r[9][k] + (r[10][k] - r[9][k]) * c;
        for (int k = 0; k < 3; ++k)
            lit[k] = water[k] * p.light[k];

        float pu, pv;
        RefractedUv(u, v, local[0], local[1], RefractionStrength(thick, surface, fr), pu, pv);
        const bool pushed = surface < linear(DepthAt({pu, pv, 0, 0})[0]);
        const Vec refr = ColourAt({pushed ? pu : u, pushed ? pv : v, 0, 0});

        const float opacity = WaterOpacity(water[3], fr), reflection = ReflectionWeight(fr);
        Vec col{};
        for (int k = 0; k < 3; ++k) {
            const float refl = r[11][k] + (lit[k] - r[11][k]) * 0.6f;
            col[k] = refr[k] + (lit[k] - refr[k]) * opacity;
            col[k] = col[k] + (refl - col[k]) * reflection;
        }
        // The shore foam (001.asm l.138-160).
        const float amount = FoamAmount(thick, Dot3(V, Normal3(p.up)), fr, r[15][1], dist, local[2]);
        const Vec f1 = FoamAt({p.foam[0] - local[0], p.foam[1] - local[1], 0, 0});
        const Vec f2 = FoamAt({p.foam[2] + local[1] * 0.2f, p.foam[3] + local[0] * 0.2f, 0, 0});
        for (int k = 0; k < 3; ++k)
            col[k] += amount * (f1[k] + f2[k]);
        if (spec) {
            const Vec H = Normal3({-p.sun[0] - V[0], -p.sun[1] - V[1], -p.sun[2] - V[2], 0});
            const float s = Specular(Dot3(H, N), p.sun[3], 1.0f, local[2], fr);
            for (int k = 0; k < 3; ++k)
                col[k] += p.specular[k] * s * r[14][3];
        }
        const float sun = Saturate(-Dot3(p.sun, N));
        for (int k = 0; k < 3; ++k) {
            col[k] += p.diffuse[k] * lit[k] * r[15][2] * sun;
            col[k] = r[4][k] + (col[k] - r[4][k]) * p.view[3];
        }
        col[3] = ShoreAlpha(thick, fr);
        return col;
    }

    std::vector<uint8_t> ReadFile(const std::string& path)
    {
        std::ifstream f(path, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }

    void PixelPrograms(const std::string& shaders)
    {
        using namespace programs;
        const Container container = ReadContainer(ReadFile(shaders + "/Pixel/ps_3_0/RetailWater.bls"));
        Check(container.error.empty() && container.programs.size() == 2, "RetailWater: two pixel programs (without, with specular)");
        const Container vertex = ReadContainer(ReadFile(shaders + "/Vertex/vs_3_0/RetailWaterVertex.bls"));
        Check(vertex.error.empty() && vertex.programs.size() == 4, "RetailWaterVertex: four vertex programs (0 to 3 point lights)");
        if (container.programs.size() != 2)
            return;
        for (uint32_t spec = 0; spec < 2; ++spec) {
            Machine m(container.programs[spec].code);
            m.sample = [](uint32_t sampler, const Vec& at) -> Vec {
                if (sampler == 2)
                    return NormalAt(at);
                if (sampler == 3)
                    return FoamAt(at);
                if (sampler == 12)
                    return ColourAt(at);
                if (sampler == 13)
                    return DepthAt(at);
                return {0, 0, 0, 0};
            };
            // s11: our normal map (a BC5 one), read beside s2 and chosen by c16.z (0 here: the client's).
            const bool samplers = m.Samplers().size() == 5 && m.Samplers().count(2) && m.Samplers().count(3) && m.Samplers().count(11) && m.Samplers().count(12) && m.Samplers().count(13);
            Random rnd{0x7A7E5u + spec};
            float worst = 0.0f;
            int behind = 0, front = 0;
            bool ok = m.Pixel() && m.Valid() && samplers;
            for (int s = 0; s < 500 && ok; ++s) {
                Pixel p{};
                for (Vec& row : p.rows)
                    row = {rnd.Unit(), rnd.Unit(), rnd.Unit(), rnd.Unit()};
                p.rows[8] = {0.00591f, 0.999f, 0.00348f, 0.0128f};
                p.rows[11][3] = rnd.Range(2.0f, 12.0f);
                p.rows[12] = {0.0f, 1.0f, kProjA, kProjB};
                p.rows[13] = {1.0f / kWidth, 1.0f / kHeight, 0, 0};
                p.rows[14] = {rnd.Range(0.05f, 1.0f), rnd.Range(0.5f, 2.0f), rnd.Range(0.5f, 1.0f), 1.0f};
                p.rows[15] = {rnd.Range(1.0f, 4.0f), rnd.Unit(), rnd.Unit(), 0};
                p.foam = {rnd.Range(-30.0f, 30.0f), rnd.Range(-30.0f, 30.0f), rnd.Range(-30.0f, 30.0f), rnd.Range(-30.0f, 30.0f)};
                p.pos = {std::floor(rnd.Range(0.0f, kWidth - 1.0f)), std::floor(rnd.Range(0.0f, kHeight - 1.0f)), 0, 0};
                const float zs = rnd.Range(4.0f, 40.0f);  // in front of the scene (20 to 35 yards) or behind it
                (zs < SceneYards((p.pos[0] + 0.5f) / kWidth, (p.pos[1] + 0.5f) / kHeight) ? behind : front) += 1;
                p.clip = {(kProjB + kProjA / zs) * zs, 0, 0, zs};
                p.clip[2] = (kProjB + kProjA / zs) * zs;
                p.view = {rnd.Range(-10.0f, 10.0f), rnd.Range(-10.0f, 10.0f), zs, rnd.Unit()};
                p.light = {rnd.Unit(), rnd.Unit(), rnd.Unit(), 1};
                p.river = {rnd.Range(-3.0f, 3.0f), rnd.Range(-3.0f, 3.0f), rnd.Range(-3.0f, 3.0f), rnd.Range(-3.0f, 3.0f)};
                p.up = Normal3({rnd.Range(-0.3f, 0.3f), rnd.Range(0.6f, 1.0f), rnd.Range(-0.6f, 0.0f), 0});
                p.axisX = Normal3({1.0f, -p.up[0] / p.up[1] * 0.1f, 0.0f, 0});
                p.axisY = Normal3({p.up[1] * 0 + 0.1f, -0.2f, 1.0f, 0});
                p.sun = {rnd.Range(-0.5f, 0.5f), rnd.Range(-1.0f, -0.4f), rnd.Range(-0.5f, 0.5f), rnd.Range(4.0f, 64.0f)};
                p.specular = {rnd.Unit(), rnd.Unit(), rnd.Unit(), 0};
                p.diffuse = {rnd.Unit(), rnd.Unit(), rnd.Unit(), 1};
                for (uint32_t k = 0; k < 16; ++k)
                    m.c[k] = p.rows[k];
                auto put = [&](uint32_t usage, uint32_t index, const Vec& value) {
                    const int reg = m.Input(usage, index);
                    if (reg >= 0)
                        m.v[reg] = value;
                };
                put(kColor, 0, p.light);
                put(kColor, 1, p.diffuse);
                put(kTexcoord, 0, p.river);
                put(kTexcoord, 1, p.view);
                put(kTexcoord, 2, p.clip);
                put(kTexcoord, 3, p.up);
                // The specular colour rides in the spare components (RetailWater.hlsl: ps_3_0 reads ten inputs).
                put(kTexcoord, 2, {p.specular[2], 0, p.clip[2], p.clip[3]});
                put(kTexcoord, 4, {p.axisX[0], p.axisX[1], p.axisX[2], p.specular[0]});
                put(kTexcoord, 5, {p.axisY[0], p.axisY[1], p.axisY[2], p.specular[1]});
                put(kTexcoord, 6, p.sun);
                put(kTexcoord, 7, p.foam);
                m.misc[0] = p.pos;
                ok = m.Run();
                const Vec want = Reference(p, spec != 0);
                // The alpha is the shore's smoothstep over a fraction of a yard: its slope (up to 6 a yard) carries the float
                // error of the two linearised depths (some 1e-4 yard at 30 yards); the colours are held tighter.
                for (int ch = 0; ok && ch < 4; ++ch) {
                    const float d = std::fabs(m.oc[0][ch] - want[ch]) / std::fmax(1.0f, std::fabs(want[ch])) * (ch == 3 ? 0.2f : 1.0f);
                    worst = std::fmax(worst, d != d ? INFINITY : d);
                }
                ok = ok && worst <= 2.0e-4f;
                if (!ok)
                    std::printf("     pixel %d: program (%g %g %g %g), formulas (%g %g %g %g)\n", s, m.oc[0][0], m.oc[0][1], m.oc[0][2],
                                m.oc[0][3], want[0], want[1], want[2], want[3]);
            }
            // The screen reflection: with the scene's colour the sky's own colour, on and off draw the same (it only ever fades
            // from the sky toward the scene); with another colour, on differs where the ray lands on the screen.
            {
                Machine r(container.programs[spec].code);
                const Vec sky = {0.25f, 0.5f, 0.75f, 1.0f};
                bool same = true, differs = false;
                for (int pass = 0; pass < 2; ++pass) {
                    r.sample = [&](uint32_t sampler, const Vec& at) -> Vec {
                        if (sampler == 12)
                            return pass == 0 ? sky : Vec{0.9f, 0.1f, 0.1f, 1.0f};
                        if (sampler == 13)
                            return DepthAt(at);
                        if (sampler == 2)
                            return NormalAt(at);
                        return {0.5f, 0.5f, 0.5f, 1.0f};
                    };
                    for (int s2 = 0; s2 < 50; ++s2) {
                        Vec out[2];
                        for (int on = 0; on < 2; ++on) {
                            for (Vec& c : r.c)
                                c = {};
                            r.c[4] = {0.2f, 0.2f, 0.2f, 0};
                            r.c[8] = {0.0f, 1.0f, 0.0f, 0.0f};
                            r.c[9] = {0, 0, 0, 0.2f};
                            r.c[10] = {0, 0, 0, 0.3f};
                            r.c[11] = {sky[0], sky[1], sky[2], 10.0f};
                            r.c[12] = {0.0f, 1.0f, kProjA, kProjB};
                            r.c[13] = {1.0f / kWidth, 1.0f / kHeight, 0, 0};
                            r.c[14] = {0.5f, 1.0f, 1.0f, 1.0f};
                            r.c[15] = {2.5f, 0.0f, 1.0f, 0.0f};
                            r.c[16] = {static_cast<float>(on), 0, 0, 0};
                            r.c[17] = {0.0f, 0.0f, 1.0f, 1.0f};
                            // A perspective of D3D's (x right, y up, z ahead): xScale 1.5, yScale 1.5 * 16 / 9.
                            r.c[18] = {1.5f, 0, 0, 0};
                            r.c[19] = {0, 1.5f * 16.0f / 9.0f, 0, 0};
                            r.c[20] = {0, 0, kProjB, 1.0f};
                            r.c[21] = {0, 0, kProjA, 0.0f};
                            const float zs = 6.0f + static_cast<float>(s2) * 0.3f;
                            const float px = 100.0f + static_cast<float>(s2) * 30.0f, py = 560.0f + static_cast<float>(s2);   // just below the horizon
                            const float vx = ((px + 0.5f) / kWidth * 2.0f - 1.0f) * zs / 1.5f;
                            const float vy = (1.0f - (py + 0.5f) / kHeight * 2.0f) * zs / (1.5f * 16.0f / 9.0f);
                            auto put = [&](uint32_t usage, uint32_t index, const Vec& value) {
                                const int reg = r.Input(usage, index);
                                if (reg >= 0)
                                    r.v[reg] = value;
                            };
                            put(kColor, 0, {0.6f, 0.6f, 0.6f, 1});
                            put(kColor, 1, {0.5f, 0.5f, 0.5f, 1});
                            put(kTexcoord, 0, {0.1f * s2, 0.2f, 0.3f, 0.05f * s2});
                            put(kTexcoord, 1, {vx, vy, zs, 1.0f});
                            put(kTexcoord, 2, {0.2f, 0, (kProjB + kProjA / zs) * zs, zs});
                            put(kTexcoord, 3, {0.0f, 0.995f, -0.1f, 0});     // world up seen from a camera looking 6 degrees down
                            put(kTexcoord, 4, {1.0f, 0.0f, 0.0f, 0.2f});
                            put(kTexcoord, 5, {0.0f, 0.1f, 0.995f, 0.2f});
                            put(kTexcoord, 6, {0.3f, -0.8f, 0.5f, 16.0f});
                            put(kTexcoord, 7, {0, 0, 0, 0});
                            r.misc[0] = {px, py, 0, 0};
                            same = same && r.Run();
                            out[on] = r.oc[0];
                        }
                        for (int ch = 0; ch < 3; ++ch) {
                            const float d = std::fabs(out[1][ch] - out[0][ch]);
                            if (pass == 0)
                                same = same && d < 1.0e-5f;
                            else
                                differs = differs || d > 1.0e-3f;
                        }
                    }
                }
                // The march (not retail): from a camera looking 15 degrees down at water with a wall 14 yards away over the upper
                // part of the screen, retail's one read (128 yards up the ray) leaves the screen and draws the sky; ten steps find the wall.
                bool found = false, ran = true;
                r.sample = [&](uint32_t sampler, const Vec& at) -> Vec {
                    if (sampler == 12)
                        return Vec{0.9f, 0.1f, 0.1f, 1.0f};
                    if (sampler == 13)
                        return Vec{kProjB + kProjA / (at[1] < 0.45f ? 14.0f : 30.0f), 0, 0, 1};
                    if (sampler == 2)
                        return NormalAt(at);
                    return {0.5f, 0.5f, 0.5f, 1.0f};
                };
                for (int s3 = 0; s3 < 20; ++s3) {
                    Vec out[2];
                    for (int steps = 0; steps < 2; ++steps) {
                        for (Vec& c : r.c)
                            c = {};
                        r.c[4] = {0.2f, 0.2f, 0.2f, 0};
                        r.c[8] = {0.0f, 1.0f, 0.0f, 0.0f};
                        r.c[9] = {0, 0, 0, 0.2f};
                        r.c[10] = {0, 0, 0, 0.3f};
                        r.c[11] = {sky[0], sky[1], sky[2], 10.0f};
                        r.c[12] = {0.0f, 1.0f, kProjA, kProjB};
                        r.c[13] = {1.0f / kWidth, 1.0f / kHeight, 0, 0};
                        r.c[14] = {0.5f, 1.0f, 1.0f, 1.0f};
                        r.c[15] = {2.5f, 0.0f, 1.0f, 0.0f};
                        r.c[16] = {1.0f, steps ? 10.0f : 0.0f, 0, 0};
                        r.c[17] = {0.0f, 0.0f, 1.0f, 1.0f};
                        r.c[18] = {1.5f, 0, 0, 0};
                        r.c[19] = {0, 1.5f * 16.0f / 9.0f, 0, 0};
                        r.c[20] = {0, 0, kProjB, 1.0f};
                        r.c[21] = {0, 0, kProjA, 0.0f};
                        const float zs = 8.0f + static_cast<float>(s3) * 0.2f;
                        const float px = 700.0f + static_cast<float>(s3) * 20.0f, py = 700.0f;
                        const float vx = ((px + 0.5f) / kWidth * 2.0f - 1.0f) * zs / 1.5f;
                        const float vy = (1.0f - (py + 0.5f) / kHeight * 2.0f) * zs / (1.5f * 16.0f / 9.0f);
                        auto put = [&](uint32_t usage, uint32_t index, const Vec& value) {
                            const int reg = r.Input(usage, index);
                            if (reg >= 0)
                                r.v[reg] = value;
                        };
                        put(kColor, 0, {0.6f, 0.6f, 0.6f, 1});
                        put(kColor, 1, {0.5f, 0.5f, 0.5f, 1});
                        put(kTexcoord, 0, {0.1f * s3, 0.2f, 0.3f, 0.05f * s3});
                        put(kTexcoord, 1, {vx, vy, zs, 1.0f});
                        put(kTexcoord, 2, {0.2f, 0, (kProjB + kProjA / zs) * zs, zs});
                        put(kTexcoord, 3, {0.0f, 0.966f, -0.259f, 0});
                        put(kTexcoord, 4, {1.0f, 0.0f, 0.0f, 0.2f});
                        put(kTexcoord, 5, {0.0f, 0.259f, 0.966f, 0.2f});
                        put(kTexcoord, 6, {0.3f, -0.8f, 0.5f, 16.0f});
                        put(kTexcoord, 7, {0, 0, 0, 0});
                        r.misc[0] = {px, py, 0, 0};
                        ran = ran && r.Run();
                        out[steps] = r.oc[0];
                    }
                    found = found || out[1][0] - out[0][0] > 1.0e-3f;   // toward the wall's red
                }
                char march[160];
                std::snprintf(march, sizeof march, "RetailWater:%u: the march finds a wall near the water from a camera looking down, where retail's one read draws the sky", spec);
                Check(ran && found, march);
                char reflect[160];
                std::snprintf(reflect, sizeof reflect, "RetailWater:%u: the screen reflection fades from the sky (the sky's colour on screen: no change)", spec);
                Check(same, reflect);
                std::snprintf(reflect, sizeof reflect, "RetailWater:%u: the screen reflection reads the scene where its ray lands", spec);
                Check(differs, reflect);
            }
            char line[200];
            std::snprintf(line, sizeof line, "RetailWater:%u: 500 pixels (%d over the scene's ground, %d behind it) give WaterModel's "
                          "result, worst %.2g", spec, behind, front, worst);
            Check(ok, line);
        }
    }
}

    Vec SurfaceTex(uint32_t sampler, const Vec& at)
    {
        const float k = static_cast<float>(sampler);
        return {0.5f + 0.4f * std::sin(3.0f * at[0] + k), 0.5f + 0.4f * std::cos(2.0f * at[1] + k), 0.5f + 0.3f * std::sin(at[0] + at[1]),
                0.3f + 0.2f * std::cos(k * at[0])};
    }

    Vec SurfaceReference(int kind, const Vec (&rows)[16], const Vec (&in)[7], const Vec& ambient, const Vec& diffuse, const Vec& pos)
    {
        const Vec &uv01 = in[0], &uv2 = in[1], &anim = in[2], &view = in[3], &clip = in[4], &up = in[5], &sun = in[6];
        const float u = (pos[0] + 0.5f) * rows[12][0], v = (pos[1] + 0.5f) * rows[12][1];
        const float surface = rows[11][2] / (clip[2] / clip[3] - rows[11][3]);
        const float thick = LinearDepth(DepthAt({u, v, 0, 0})[0], rows[11][0], rows[11][0] + 1.0f / rows[11][1], rows[11][2], rows[11][3]) - surface;
        const float dist = std::sqrt(Dot3(view, view));
        const Vec V = {view[0] / dist, view[1] / dist, view[2] / dist, 0};
        const float vertical = VerticalDepth(thick, dist, std::fabs(view[2]), Dot3(V, Normal3(up)));
        Vec out{};
        if (kind == 0) {
            const float d = Saturate(vertical / rows[8][3]);
            const Vec a = SurfaceTex(7, anim);
            Vec n = {a[0] * 2.0f - 1.0f, a[1] * 2.0f - 1.0f, std::sqrt(std::fmax(1.0f - a[0] * a[0] - a[1] * a[1], 0.0f)) * 2.0f - 1.0f, 0};
            const float flat = 1.0f - d;
            n = {n[0] - n[0] * flat, n[1] - n[1] * flat, n[2] + (1.0f - n[2]) * flat, 0};
            const float px = rows[8][1] * n[0], py = rows[8][1] * n[1];
            const Vec deep = SurfaceTex(4, {uv01[0] + px, uv01[1] + py, 0, 0}), shallow = SurfaceTex(5, {uv01[2] + px, uv01[3] + py, 0, 0});
            const Vec g0 = SurfaceTex(6, {uv2[0] + px, uv2[1] + py, 0, 0}), g1 = SurfaceTex(6, {uv2[2] + px, uv2[3] + py, 0, 0});
            const float w = Saturate(1.0f - d), lambert = Saturate(Dot3(sun, n));
            for (int k = 0; k < 3; ++k) {
                const float c = deep[k] + (shallow[k] - deep[k]) * w;
                out[k] = FelLit(c, ambient[k] + diffuse[k] * lambert, rows[8][0]) + FelGlow(g0[k], g1[k], g0[3], g1[3], d, rows[8][2]);
            }
        } else {
            const float d = vertical / rows[10][3];
            const float e[4] = {rows[9][0], rows[9][1], rows[9][2], rows[9][3]};
            float sw[3];
            SwampWeights(d, e, sw);
            const Vec t9 = SurfaceTex(4, {uv01[0], uv01[1], 0, 0}), t10 = SurfaceTex(5, {uv01[2], uv01[3], 0, 0}), t11 = SurfaceTex(6, {uv2[0], uv2[1], 0, 0});
            Vec c{};
            for (int k = 0; k < 4; ++k) {
                const float a = t9[k] + (t10[k] - t9[k]) * sw[0], b = t10[k] + (t11[k] - t10[k]) * sw[1];
                c[k] = a + (b - a) * sw[2];
            }
            const float alpha = Saturate(SwampOpacity(c[3], rows[10][1]));
            const Vec scene = ColourAt({u, v, 0, 0});
            for (int k = 0; k < 3; ++k) {
                const float lit = c[k] * (ambient[k] + diffuse[k] * Saturate(sun[2])) + c[k] * rows[10][0];
                out[k] = scene[k] + (lit - scene[k]) * alpha;
            }
        }
        for (int k = 0; k < 3; ++k)
            out[k] = rows[4][k] + (out[k] - rows[4][k]) * view[3];
        out[3] = 1.0f;
        return out;
    }

    void SurfacePrograms(const std::string& shaders)
    {
        using namespace programs;
        const Container container = ReadContainer(ReadFile(shaders + "/Pixel/ps_3_0/RetailSurface.bls"));
        Check(container.error.empty() && container.programs.size() == 2, "RetailSurface: two pixel programs (procfel, procswamp)");
        const Container vertex = ReadContainer(ReadFile(shaders + "/Vertex/vs_3_0/RetailSurfaceVertex.bls"));
        Check(vertex.error.empty() && vertex.programs.size() == 1, "RetailSurfaceVertex: one vertex program");
        if (container.programs.size() != 2)
            return;
        for (int kind = 0; kind < 2; ++kind) {
            Machine m(container.programs[kind].code);
            m.sample = [](uint32_t sampler, const Vec& at) -> Vec {
                if (sampler == 12)
                    return ColourAt(at);
                if (sampler == 13)
                    return DepthAt(at);
                return SurfaceTex(sampler, at);
            };
            Random rnd{0x5u + static_cast<uint32_t>(kind)};
            float worst = 0.0f;
            bool ok = m.Pixel() && m.Valid();
            for (int s = 0; s < 400 && ok; ++s) {
                Vec rows[16]{};
                for (Vec& row : rows)
                    row = {rnd.Unit(), rnd.Unit(), rnd.Unit(), rnd.Unit()};
                rows[8] = {rnd.Unit(), rnd.Range(-0.1f, 0.3f), rnd.Range(0.0f, 2.0f), kFelDepthYards};
                rows[9] = {0.003f, 0.006f, 0.01f, 0.014f};
                rows[10] = {rnd.Range(0.0f, 0.2f), rnd.Range(0.5f, 1.0f), 0.0f, rnd.Range(4.0f, 255.0f)};
                rows[11] = {0.0f, 1.0f, kProjA, kProjB};
                rows[12] = {1.0f / kWidth, 1.0f / kHeight, 0, 0};
                const Vec pos = {std::floor(rnd.Range(0.0f, kWidth - 1.0f)), std::floor(rnd.Range(0.0f, kHeight - 1.0f)), 0, 0};
                const float zs = rnd.Range(4.0f, 40.0f);
                Vec in[7];
                for (Vec& x : in)
                    x = {rnd.Range(-2.0f, 2.0f), rnd.Range(-2.0f, 2.0f), rnd.Range(-2.0f, 2.0f), rnd.Range(-2.0f, 2.0f)};
                in[2] = {rnd.Unit(), rnd.Unit(), 0, 0};
                in[3] = {rnd.Range(-10.0f, 10.0f), rnd.Range(-10.0f, 10.0f), zs, rnd.Unit()};
                in[4] = {0, 0, (kProjB + kProjA / zs) * zs, zs};
                in[5] = Normal3({rnd.Range(-0.3f, 0.3f), rnd.Range(0.6f, 1.0f), rnd.Range(-0.6f, 0.0f), 0});
                in[6] = Normal3({rnd.Range(-0.5f, 0.5f), rnd.Range(-0.5f, 0.5f), rnd.Range(0.2f, 1.0f), 0});
                const Vec ambient = {rnd.Unit(), rnd.Unit(), rnd.Unit(), 1}, diffuse = {rnd.Unit(), rnd.Unit(), rnd.Unit(), 1};
                for (uint32_t k = 0; k < 16; ++k)
                    m.c[k] = rows[k];
                auto put = [&](uint32_t usage, uint32_t index, const Vec& value) {
                    const int reg = m.Input(usage, index);
                    if (reg >= 0)
                        m.v[reg] = value;
                };
                put(kColor, 0, ambient);
                put(kColor, 1, diffuse);
                for (uint32_t k = 0; k < 7; ++k)
                    put(kTexcoord, k, in[k]);
                m.misc[0] = pos;
                ok = m.Run();
                const Vec want = SurfaceReference(kind, rows, in, ambient, diffuse, pos);
                for (int ch = 0; ok && ch < 4; ++ch) {
                    const float d = std::fabs(m.oc[0][ch] - want[ch]) / std::fmax(1.0f, std::fabs(want[ch]));
                    worst = std::fmax(worst, d != d ? INFINITY : d);
                }
                ok = ok && worst <= 1.0e-3f;
                if (!ok)
                    std::printf("     pixel %d: program (%g %g %g), formulas (%g %g %g)\n", s, m.oc[0][0], m.oc[0][1], m.oc[0][2], want[0], want[1], want[2]);
            }
            char line[160];
            std::snprintf(line, sizeof line, "RetailSurface:%d: 400 pixels give the formulas' result, worst %.2g", kind, worst);
            Check(ok, line);
        }
    }

    void NativeWaterTests()
    {
        uint32_t hw = 0, hh = 0;
        native::SeabedDims(1920, 1080, hw, hh);
        Check(hw == 960 && hh == 540, "NativeWater::SeabedDims 1920x1080 -> 960x540");
        native::SeabedDims(2560, 1440, hw, hh);
        Check(hw == 1280 && hh == 720, "NativeWater::SeabedDims 2560x1440 -> 1280x720");
        native::SeabedDims(3840, 2160, hw, hh);
        Check(hw == 1920 && hh == 1080, "NativeWater::SeabedDims 3840x2160 -> 1920x1080 (fits within 2047 limit)");
        native::SeabedDims(1921, 1081, hw, hh);
        Check(hw == 961 && hh == 541, "NativeWater::SeabedDims rounds odd sizes up");

        const native::PassDesc noise = native::DescribeNoise();
        Check(noise.flags == WXL_GXNATIVE_COMPUTE && noise.inputCount == 1 && !noise.hasParams &&
                  noise.rect[0] == 64 && noise.rect[1] == 64 && noise.rect[2] == 1,
              "NativeWater::DescribeNoise dispatches 64x64x1 compute over volume 10");

        const native::PassDesc depth = native::DescribeDepth(1920, 1080);
        Check(depth.flags == (WXL_GXNATIVE_COMPUTE | WXL_GXNATIVE_READS_DEPTH) && depth.inputCount == 1 && !depth.hasParams &&
                  depth.rect[0] == 240 && depth.rect[1] == 135 && depth.rect[2] == 1,
              "NativeWater::DescribeDepth dispatches 240x135x1 compute reading depth");

        const native::PassDesc shade = native::DescribeShade(1920, 1080);
        Check(shade.flags == (WXL_GXNATIVE_READS_SCENE | WXL_GXNATIVE_READS_DEPTH) && shade.inputCount == 2 && shade.hasParams &&
                  shade.inputs[0].sampler == WXL_GXNATIVE_SAMPLER_LINEAR_WRAP &&
                  shade.inputs[1].sampler == WXL_GXNATIVE_SAMPLER_STORAGE,
              "NativeWater::DescribeShade reads scene + depth + noise(linear wrap) + seabed(storage)");

        const native::PassDesc shadeV4 = native::DescribeShade(1920, 1080, true);
        Check(shadeV4.flags == (WXL_GXNATIVE_READS_SCENE | WXL_GXNATIVE_READS_DEPTH | WXL_GXNATIVE_READS_LIGHTS),
              "NativeWater::DescribeShade(sharedLights=true) sets WXL_GXNATIVE_READS_LIGHTS for v4 BDA lights");

        native::FrameData f{};
        f.width = 1920;
        f.height = 1080;
        f.seconds = 12.5;
        f.sunDir[0] = 0.0f;
        f.sunDir[1] = 3.0f;
        f.sunDir[2] = 4.0f;
        f.light.sunColor = {1.0f, 0.9f, 0.7f};
        f.light.ambient = {0.2f, 0.3f, 0.4f};
        f.light.skyTop = {0.1f, 0.2f, 0.5f};
        f.light.skyFog = {0.5f, 0.6f, 0.7f};
        f.river.present = true;
        f.river.colours.shallow = {0.2f, 0.5f, 0.4f, 0.3f};
        f.river.colours.deep = {0.05f, 0.15f, 0.25f, 0.95f};
        f.river.foamWeight = 0.8f;
        f.river.depthScale = 8.0f;
        f.hasFogRecord = true;
        f.fogRecord.f[12][3] = 1.0f;

        const native::Params p = native::BuildParams(f);
        Check(p.Bytes() == native::kParamRows * 16u, "NativeWater::Params byte size matches WATER_PARAM_ROWS");
        Check(Near(p.rows[0][0], 960.0f) && Near(p.rows[0][2], 1920.0f), "NativeWater row 0 packs half/full dims");
        Check(Near(p.rows[1][1], 0.6f) && Near(p.rows[1][2], 0.8f), "NativeWater row 1 normalizes sunDir");
        Check(Near(p.rows[16][2], 1.0f) && Near(p.rows[25][2], 0.0f), "NativeWater preserves river/ocean presence flags");
        Check(Near(p.rows[17][0], 0.2f) && Near(p.rows[18][2], 0.25f), "NativeWater mirrors active layer into inactive slot");
        Check(Near(p.rows[27][3], 1.0f) && Near(p.rows[40][3], 1.0f), "NativeWater copies FogRecord when valid");

        // Retail maps with a 3D M2 skybox often leave skyTop/skyMiddle/skyBand1 at (0,0,0): verify non-black fallback.
        native::FrameData skyboxFrame = f;
        skyboxFrame.light.skyTop = {0.0f, 0.0f, 0.0f};
        skyboxFrame.light.skyMiddle = {0.0f, 0.0f, 0.0f};
        skyboxFrame.light.skyBand1 = {0.0f, 0.0f, 0.0f};
        skyboxFrame.light.skyFog = {0.37f, 0.30f, 0.35f};
        skyboxFrame.light.endFogColor = {0.46f, 0.32f, 0.26f};
        const native::Params sp = native::BuildParams(skyboxFrame);
        const float topSum = sp.rows[4][0] + sp.rows[4][1] + sp.rows[4][2];
        const float midSum = sp.rows[5][0] + sp.rows[5][1] + sp.rows[5][2];
        const float bandSum = sp.rows[6][0] + sp.rows[6][1] + sp.rows[6][2];
        Check(topSum > 0.3f && midSum > 0.4f && bandSum > 0.5f,
              "NativeWater derives luminous sky dome when LightData sky bands are black");
        Check(sp.rows[7][3] >= 0.18f, "NativeWater packs non-zero cloud density for skybox cloud reflection");

        // NPAS savings check: v4 shared lights omit inline lamp rows (672 B vs 3,744 B for 48 lamps).
        native::FrameData legacyLamps = f;
        legacyLamps.lampCount = native::kMaxLamps;
        const native::Params legacyParams = native::BuildParams(legacyLamps);
        Check(p.Bytes() == 672u && legacyParams.Bytes() == 3744u,
              "NativeWater v4 shared lights save 3,072 bytes/frame of NPAS params (672 B vs 3,744 B)");
    }

int main(int argc, char** argv)
{
    Formulas();
    NativeWaterTests();
    if (argc > 1) {
        PixelPrograms(argv[1]);
        SurfacePrograms(argv[1]);
    }
    else
        std::printf("the built pixel programs left out: no Shaders folder given\n");
    return Result();
}
