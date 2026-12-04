// SPDX-License-Identifier: GPL-3.0-or-later
// The blend mesh programs: a reconstruction, checked against the C++ form of what they compute.

#include "ProgramsFixture.hpp"

#include <map>
#include <utility>

namespace programs_test
{
    namespace
    {
        constexpr uint32_t kMaterial = 25;

        struct BlendVertexIn
        {
            Vec position, normal, color, uv;
            Vec rows[56];
        };

        Vec Add(const Vec& a, const Vec& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
        Vec Scale(const Vec& a, float f) { return {a[0] * f, a[1] * f, a[2] * f, a[3] * f}; }

        /// The blend mesh vertex program's outputs by semantic: position, colour 0, texcoords 0 to 4, fog.
        std::map<std::pair<uint32_t, uint32_t>, Vec> BlendVertexReference(const BlendVertexIn& in)
        {
            const Vec* c = in.rows;
            const Vec& p = in.position;
            Vec world = Add(Add(Scale(c[49], p[0]), Scale(c[50], p[1])), Add(Scale(c[51], p[2]), c[52]));
            Vec normal = Add(Add(Scale(c[49], in.normal[0]), Scale(c[50], in.normal[1])), Scale(c[51], in.normal[2]));
            const float len = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            for (int k = 0; k < 3; ++k)
                normal[k] /= len;
            const Vec view = Add(Add(Scale(c[0], world[0]), Scale(c[1], world[1])), Add(Scale(c[2], world[2]), c[3]));
            const Vec position = Add(Add(Scale(c[4], view[0]), Scale(c[5], view[1])), Add(Scale(c[6], view[2]), Scale(c[7], view[3])));
            const float fog = std::fmin(std::pow(std::fmax(view[2] * c[12][0] + c[12][1], 0.0f), c[12][2]), 1.0f);
            Vec n = Add(Add(Scale(c[0], normal[0]), Scale(c[1], normal[1])), Scale(c[2], normal[2]));
            const float light = Clamp(c[24][0] * n[0] + c[24][1] * n[1] + c[24][2] * n[2]);
            Vec diffuse;
            for (int k = 0; k < 3; ++k)
                diffuse[k] = std::fmin(c[25][k] + c[26][k] * light, 1.0f) * (c[53][0] > 0.0f ? in.color[k] : 0.5f);
            diffuse[3] = in.color[3];
            auto coords = [&](const Vec& scale, const Vec& offset) {
                return std::array<float, 2>{(world[1] - c[23][1]) * scale[1] + offset[1], (world[0] - c[23][0]) * scale[0] + offset[0]};
            };
            const auto l0 = coords(c[18], c[13]), l1 = coords(c[19], c[14]), l2 = coords(c[20], c[15]), l3 = coords(c[21], c[16]);
            const auto a = coords(c[54], c[55]);
            const float d = 2.0f * (view[0] * n[0] + view[1] * n[1] + view[2] * n[2]);
            const float r[3] = {view[0] - n[0] * d, view[1] - n[1] * d, view[2] - n[2] * d};
            Vec reflection;
            const int xzy[3] = {0, 2, 1};
            for (int k = 0; k < 3; ++k)
                reflection[k] = r[0] * c[8][xzy[k]] + r[1] * c[9][xzy[k]] + r[2] * c[10][xzy[k]];
            reflection[3] = 0.0f;
            return {{{kPosition, 0}, position},
                    {{kColor, 0}, diffuse},
                    {{kTexcoord, 0}, {in.uv[0], in.uv[1], 0, 0}},
                    {{kTexcoord, 1}, {l0[0], l0[1], l1[0], l1[1]}},
                    {{kTexcoord, 2}, {l2[0], l2[1], l3[0], l3[1]}},
                    {{kTexcoord, 3}, {a[0], a[1], 0, 0}},
                    {{kTexcoord, 4}, reflection},
                    {{kFog, 0}, {fog, 0, 0, 0}}};
        }

        /// The blend mesh's colour: the chunk's terrain mix (its weights, or the height blend's shares) under the map
        /// object's material by colour 0's alpha, lit by colour 0, shaded by the chunk's A, fogged.
        Vec BlendPixelReference(const Inputs& in, uint32_t layers, bool big, bool env, bool height, const Texels& tx)
        {
            const Vec alphas = tx(kBlend, {in.tex[3][0], in.tex[3][1], 0, 0});
            const float has[4] = {1.0f, layers > 1 ? 1.0f : 0.0f, layers > 2 ? 1.0f : 0.0f, layers > 3 ? 1.0f : 0.0f};
            float w[4];
            if (big) {
                w[0] = 1.0f - Clamp(alphas[0] + alphas[1] + alphas[2]);
                for (int k = 1; k < 4; ++k)
                    w[k] = alphas[k - 1];
                for (int k = 0; k < 4; ++k)
                    w[k] *= has[k];
            } else {
                const float a1 = alphas[0] * has[1], a2 = alphas[1] * has[2], a3 = alphas[2] * has[3];
                w[0] = (1 - a1) * (1 - a2) * (1 - a3), w[1] = a1 * (1 - a2) * (1 - a3), w[2] = a2 * (1 - a3), w[3] = a3;
            }
            const std::array<float, 2> at[4] = {{in.tex[1][0], in.tex[1][1]}, {in.tex[1][2], in.tex[1][3]},
                                                {in.tex[2][0], in.tex[2][1]}, {in.tex[2][2], in.tex[2][3]}};
            if (height && in.rows[slots::kHeightOnRow][0] > 0.0f) {
                float pct[4], top = 0.0f, sum = 0.0f;
                for (uint32_t k = 0; k < 4; ++k) {
                    const float h = k < layers ? tx(kHeight + k, {at[k][0], at[k][1], 0, 0})[3] : 0.0f;
                    pct[k] = w[k] * (h * in.rows[slots::kHeightScaleRow][k] + in.rows[slots::kHeightOffsetRow][k]) * has[k];
                    top = std::fmax(top, pct[k]);
                }
                for (float& p : pct)
                    p *= 1.0f - Clamp(top - p), sum += p;
                for (int k = 0; k < 4; ++k)
                    w[k] = pct[k] / std::fmax(sum, 1.0e-6f);
            }
            Vec ground{};
            for (uint32_t k = 0; k < layers; ++k) {
                const Vec t = k == 0 && env ? tx(kDiffuse, {in.tex[4][0], in.tex[4][1], in.tex[4][2], 0}) : tx(kDiffuse + k, {at[k][0], at[k][1], 0, 0});
                for (int ch = 0; ch < 4; ++ch)
                    ground[ch] += t[ch] * w[k];
            }
            const Vec material = tx(kMaterial, {in.tex[0][0], in.tex[0][1], 0, 0});
            Vec out;
            for (int ch = 0; ch < 3; ++ch) {
                const float albedo = ground[ch] + (material[ch] - ground[ch]) * in.diffuse[3];
                const float color = albedo * (alphas[3] * 0.3f + 0.7f) * in.diffuse[ch] * 2.0f;
                out[ch] = in.rows[2][ch] + (color - in.rows[2][ch]) * in.fog;
            }
            out[3] = 1.0f;
            return out;
        }
    }

    void BlendMeshPrograms(const std::string& ours)
    {
        // The vertex program on sampled vertices and rows.
        const Container vertex = ReadContainer(ReadFile(ours + "/Vertex/vs_3_0/TerrainBlendMeshVertex.bls"));
        Check(vertex.error.empty() && vertex.programs.size() == 1, "TerrainBlendMeshVertex: one vertex program");
        if (vertex.programs.size() == 1) {
            Machine m(vertex.programs[0].code);
            Random r{0xB1E4Du};
            float worst = 0.0f;
            bool ok = !m.Pixel() && m.Valid();
            for (int s = 0; s < 400 && ok; ++s) {
                BlendVertexIn in{};
                for (Vec& row : in.rows)
                    for (float& x : row)
                        x = r.Range(-1.0f, 1.0f);
                in.rows[12] = {r.Range(0.001f, 0.01f), r.Range(0.0f, 0.5f), r.Range(0.5f, 2.0f), 0};
                in.rows[53][0] = (s & 1) ? 1.0f : -1.0f;
                for (int k = 0; k < 4; ++k) {
                    in.position[k] = r.Range(-60.0f, 60.0f);
                    in.normal[k] = r.Range(-1.0f, 1.0f);
                    in.color[k] = r.Unit();
                    in.uv[k] = r.Range(-2.0f, 2.0f);
                }
                in.position[3] = 1.0f;
                for (uint32_t k = 0; k < 56; ++k)
                    m.c[k] = in.rows[k];
                auto put = [&](uint32_t usage, uint32_t index, const Vec& value) {
                    const int reg = m.Input(usage, index);
                    if (reg >= 0)
                        m.v[reg] = value;
                };
                put(kPosition, 0, in.position);
                put(kNormal, 0, in.normal);
                put(kColor, 0, in.color);
                put(kTexcoord, 0, in.uv);
                ok = m.Run();
                for (const auto& [key, want] : BlendVertexReference(in)) {
                    // The components each output carries: uv and alpha coordinates two, the reflection three, fog one.
                    const uint32_t n = key.first == kFog ? 1 : key.first == kTexcoord && (key.second == 0 || key.second == 3) ? 2
                                     : key.first == kTexcoord && key.second == 4 ? 3 : 4;
                    const int reg = m.Output(key.first, key.second);
                    ok = ok && reg >= 0;
                    for (uint32_t ch = 0; ok && ch < n; ++ch) {
                        const float d = std::fabs(m.o[reg][ch] - want[ch]) / std::fmax(1.0f, std::fabs(want[ch]));
                        worst = std::fmax(worst, d != d ? INFINITY : d);
                    }
                }
                ok = ok && worst <= 1.0e-4f;
            }
            Check(ok, "TerrainBlendMeshVertex: 400 sampled vertices give the placed position, the terrain's light and fog from the mesh's "
                      "normal, the chunk's layer and alpha coordinates (worst " + std::to_string(worst) + (m.error.empty() ? "" : ", " + m.error) + ")");
        }

        // The pixel programs: every permutation, height blend on and off, and its samplers where the draw binds them.
        const Container pixel = ReadContainer(ReadFile(ours + "/Pixel/ps_3_0/TerrainBlendMesh.bls"));
        Check(pixel.error.empty() && pixel.programs.size() == 32, "TerrainBlendMesh: 32 pixel programs");
        if (pixel.programs.size() != 32)
            return;
        uint32_t right = 0, mapped = 0;
        float worst = 0.0f;
        std::string first;
        for (uint32_t index = 0; index < 32; ++index) {
            const uint32_t layers = index % 4 + 1;
            const bool big = (index / 4) % 2, env = (index / 8) % 2, height = (index / 16) % 2;
            const slots::Map map = slots::BlendMeshMap(layers, height);
            Machine m(pixel.programs[index].code);
            Texels tx;
            tx.cube = env;
            Binding bound(tx, slots::kTerrain3, map);
            bound.of[map.material] = kMaterial;
            Random r{0xB7E5Du + index * 7919u};
            bool ok = m.Valid() && m.Pixel();
            for (int s = 0; s < 200 && ok; ++s) {
                Binding b = bound;
                b.texels.seed = static_cast<uint32_t>(s + 1);
                Inputs in = MakeInputs(r, false);
                in.diffuse[3] = r.Unit();
                in.rows[slots::kHeightOnRow] = {(height && (s & 1)) ? 1.0f : 0.0f, 0, 0, 0};
                if (env)
                    in.rows[slots::kHeightScaleRow][0] = 0.0f;
                const float d = Distance(Run(m, in, b), BlendPixelReference(in, layers, big, env, height, b.texels));
                worst = std::fmax(worst, d);
                if (!(d <= 2.0e-4f)) {
                    ok = false;
                    if (first.empty())
                        first = std::to_string(index) + " sample " + std::to_string(s) + " off by " + std::to_string(d) + m.error;
                }
            }
            right += ok ? 1 : 0;
            std::map<uint32_t, uint32_t> want;
            for (uint32_t k = 0; k < layers; ++k)
                want[static_cast<uint32_t>(map.layer[k])] = k == 0 && env ? kTextureCube : kTexture2d;
            want[static_cast<uint32_t>(map.blend)] = kTexture2d;
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
                if (map.height[k] >= 0)
                    want[static_cast<uint32_t>(map.height[k])] = kTexture2d;
            want[static_cast<uint32_t>(map.material)] = kTexture2d;
            bool clear = true;
            for (const auto& [slot, type] : m.Samplers())
                clear = clear && !slots::ShadowSlot(slots::kTerrain3, slot);
            mapped += m.Samplers() == want && clear ? 1 : 0;
        }
        Check(right == 32, "TerrainBlendMesh: " + std::to_string(right) + " of 32 permutations give the terrain mix under the material on "
                               "200 samples, height blend on and off (worst " + std::to_string(worst) + ")" + (first.empty() ? "" : ", first: " + first));
        Check(mapped == 32, "TerrainBlendMesh: " + std::to_string(mapped) + " of 32 read their textures where the draw binds them, "
                                "clear of every shadow map's sampler");
    }
}
