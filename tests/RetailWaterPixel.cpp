// SPDX-License-Identifier: GPL-3.0-or-later
// The built retail water pixel programs (both permutations) run by the program interpreter on sampled pixels against
// WaterModel's formulas put together (see RetailWaterTest.cpp).

#include "RetailWaterFixture.hpp"
#include "water/WaterModel.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace water_test
{
    namespace
    {
        // --- The pixel program ---

        /// A normal map as newoceanbump holds one: rg about 0.5, b 1.
        Vec NormalAt(const Vec& at)
        {
            return {0.5f + 0.08f * std::sin(6.0f * at[0] + 1.0f), 0.5f + 0.08f * std::cos(5.0f * at[1]), 1.0f, 1.0f};
        }
        Vec FoamAt(const Vec& at) { return {0.5f + 0.5f * std::sin(9.0f * at[0]), 0.5f + 0.5f * std::cos(7.0f * at[1]), 0.6f, 1.0f}; }

        struct Pixel
        {
            Vec light, river, view, clip, up, axisX, axisY, sun, specular, diffuse, foam, pos;
            Vec rows[16];
        };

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
