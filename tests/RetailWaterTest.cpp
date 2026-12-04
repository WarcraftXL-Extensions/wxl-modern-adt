// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water: its formulas (water/WaterModel) against numbers worked out by hand from the disassembly
// (asm/pixel/procwaterabove/045.asm and 001.asm), then the built pixel programs (both permutations) run by the program
// interpreter on sampled pixels against the same formulas put together (argument: the built Shaders folder). The formulas are
// here; the native passes, the water programs and the surface programs are in the files beside (RetailWaterFixture.hpp).

#include "RetailWaterFixture.hpp"
#include "water/WaterModel.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace water_test
{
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
}

int main(int argc, char** argv)
{
    water_test::Formulas();
    water_test::NativeWaterTests();
    if (argc > 1) {
        water_test::PixelPrograms(argv[1]);
        water_test::SurfacePrograms(argv[1]);
    }
    else
        std::printf("the built pixel programs left out: no Shaders folder given\n");
    return test::Result();
}
