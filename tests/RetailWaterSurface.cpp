// SPDX-License-Identifier: GPL-3.0-or-later
// The built retail surface programs (procfel, procswamp) run by the program interpreter on sampled pixels against the formulas
// put together (see RetailWaterTest.cpp).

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
}
