// SPDX-License-Identifier: GPL-3.0-or-later
// The shared parts of the programs test (see ProgramsFixture.hpp): permutations, sampled inputs and the reference.

#include "ProgramsFixture.hpp"

#include <algorithm>

namespace programs_test
{
    Permutation Decode(const Family& f, uint32_t index)
    {
        if (f.shadow >= slots::kTerrain3)
            return {index / 2 % 4 + 1, index / 24 % 2, index % 2, index / 48 % 2, index / 8 % 3 + 1};
        return {index / 2 % 4 + 1, index / 8 % 2, index % 2, index / 16 % 2, 1};
    }
    bool Cascades(const Family& f, uint32_t mode) { return f.shadow >= slots::kTerrain3 && mode >= 2; }
    bool Pcf(const Family& f) { return f.shadow == slots::kTerrain2Pcf || f.shadow == slots::kTerrain3Pcf; }

    Inputs MakeInputs(Random& r, bool shadows)
    {
        Inputs in{};
        for (int k = 0; k < 4; ++k) {
            in.diffuse[k] = r.Range(0.0f, 0.5f);
            in.specular[k] = r.Range(0.0f, 0.4f);
        }
        for (Vec& t : in.tex)
            for (float& x : t)
                x = r.Range(-1.3f, 1.3f);
        if (shadows) {
            // Depths at odd 32nds, between the shadow maps' 16 steps.
            for (int t = 4; t <= 6; ++t)
                in.tex[t][2] = (static_cast<float>(r.Next() % 16) * 2.0f + 1.0f) / 32.0f;
            in.tex[6][3] = (static_cast<float>(r.Next() % 16) * 2.0f + 1.0f) / 32.0f;
        }
        in.fog = r.Unit();
        for (Vec& row : in.rows)
            for (float& x : row)
                x = r.Range(-1.0f, 1.0f);
        for (int k = 0; k < 4; ++k)
            in.rows[1][k] = (r.Next() & 1) ? 1.0f : 0.0f;
        for (uint32_t k = 3; k <= 10; ++k)
            in.rows[k] = {r.Range(-0.02f, 0.02f), r.Range(-0.02f, 0.02f), 0, 0};
        in.rows[slots::kHeightOnRow] = {0, 0, 0, 0};
        for (int k = 0; k < 4; ++k) {
            in.rows[slots::kHeightScaleRow][k] = r.Range(0.0f, 3.0f);
            in.rows[slots::kHeightScaleRow + 1][k] = r.Range(0.0f, 3.0f);
            in.rows[slots::kHeightOffsetRow][k] = r.Range(0.0f, 1.5f);
            in.rows[slots::kHeightOffsetRow + 1][k] = r.Range(0.0f, 1.5f);
            in.rows[slots::kLitMaskRow][k] = (r.Next() & 1) ? 1.0f : 0.0f;
            in.rows[slots::kLitMaskRow + 1][k] = (r.Next() & 1) ? 1.0f : 0.0f;
        }
        for (uint32_t k = 4; k < 8; ++k)
            in.rows[slots::kFromAlphaRow + k] = {r.Range(2.0f, 9.0f), r.Range(2.0f, 9.0f), r.Range(-1.0f, 1.0f), r.Range(-1.0f, 1.0f)};
        return in;
    }

    float Distance(const Vec& a, const Vec& b)
    {
        float d = 0.0f;
        for (int k = 0; k < 4; ++k)
            d = std::fmax(d, std::fabs(a[k] - b[k]));
        return d != d ? INFINITY : d;
    }

    /// The coordinates of the vertex program's index k as the pixel program sees them.
    std::array<float, 2> VertexCoords(const Inputs& in, const Chunk& c, uint32_t k)
    {
        if (k == 0 || !c.shadowMap)
            return {in.tex[k][0], in.tex[k][1]};
        const Vec& t = in.tex[(k + 1) / 2];
        return k % 2 ? std::array<float, 2>{t[0], t[1]} : std::array<float, 2>{t[3], t[2]};
    }

    std::array<float, 2> LayerCoords(const Inputs& in, const Chunk& c, uint32_t k)
    {
        if (k < c.layers)
            return VertexCoords(in, c, k);
        const auto a = VertexCoords(in, c, c.layers);
        const Vec& row = in.rows[slots::kFromAlphaRow + k];
        return {a[0] * row[0] + row[2], a[1] * row[1] + row[3]};
    }

    /// Each layer's share: the client's (summed, layer 0 the rest; or the lerps' products) and, with the height
    /// blend, retail's: times the height, cut below the highest by more than one, normalised.
    void Shares(const Inputs& in, const Chunk& c, const Texels& tx, bool height, float out[8])
    {
        const auto at = VertexCoords(in, c, c.layers);
        const Vec blend = tx(kBlend, {at[0], at[1], 0, 0});
        const Vec extra = c.total > 4 ? tx(kExtra, {at[0], at[1], 0, 0}) : Vec{};
        const float a[8] = {0, blend[0], blend[1], blend[2], extra[0], extra[1], extra[2], extra[3]};
        float w[8] = {};
        if (c.lerped) {
            float over = 1.0f;
            for (int k = static_cast<int>(c.total) - 1; k >= 1; --k)
                w[k] = a[k] * over, over *= 1.0f - a[k];
            w[0] = over;
        } else {
            float rest = 0.0f;
            for (int k = 1; k < 8; ++k)
                rest += a[k];
            w[0] = 1.0f - Clamp(rest);
            for (uint32_t k = 1; k < c.total; ++k)
                w[k] = a[k];
        }
        if (!height) {
            std::copy(w, w + 8, out);
            return;
        }
        float pct[8] = {}, top = 0.0f, sum = 0.0f;
        for (uint32_t k = 0; k < c.total; ++k) {
            float h = 0.0f;
            if (c.total > 1) {
                const auto hat = LayerCoords(in, c, k);
                h = tx(kHeight + k, {hat[0], hat[1], 0, 0})[3];
            }
            pct[k] = w[k] * (h * in.rows[slots::kHeightScaleRow + k / 4][k % 4] + in.rows[slots::kHeightOffsetRow + k / 4][k % 4]);
            top = std::fmax(top, pct[k]);
        }
        for (float& p : pct) {
            p *= 1.0f - Clamp(top - p);
            sum += p;
        }
        for (int k = 0; k < 8; ++k)
            out[k] = pct[k] / std::fmax(sum, 1.0e-6f);
    }

    /// The chunk's colour: every layer, lit by its mask (1 lit), mixed by its share, shaded by A, fogged.
    Vec Reference(const Inputs& in, const Chunk& c, const Texels& tx, bool height, const bool lit[8], float shadow)
    {
        float share[8];
        Shares(in, c, tx, height, share);
        Vec mix{};
        for (uint32_t k = 0; k < c.total; ++k) {
            Vec t;
            if (k == 0 && c.env)
                t = tx(kDiffuse, {in.tex[0][0], in.tex[0][1], in.tex[0][2], 0});
            else {
                const auto at = LayerCoords(in, c, k);
                t = tx(kDiffuse + k, {at[0], at[1], 0, 0});
            }
            for (int ch = 0; ch < 3 && lit[k]; ++ch)
                t[ch] *= in.diffuse[ch] * 2.0f;
            for (int ch = 0; ch < 4; ++ch)
                mix[ch] += t[ch] * share[k];
        }
        Vec out;
        for (int ch = 0; ch < 3; ++ch) {
            const float color = mix[ch] * (shadow * 0.3f + 0.7f) + in.specular[ch] * mix[3] * shadow;
            out[ch] = in.rows[2][ch] + (color - in.rows[2][ch]) * in.fog;
        }
        out[3] = 1.0f;
        return out;
    }

    /// The shadow factor A of a sample, read back from the client's one-layer big-alpha program of the same family:
    /// a white texel, half diffuse, no specular, no fog give A * 0.3 + 0.7. Its alphas are read at index 1.
    float ClientShadow(const Container& client, const Family& f, uint32_t mode, Inputs in, const Chunk& c, const Texels& tx)
    {
        Machine m(client.programs[f.shadow >= slots::kTerrain3 ? 24 + 8 * (mode - 1) : 8].code);
        const auto at = VertexCoords(in, c, c.layers);
        in.tex[1] = {at[0], at[1], 0, 0};
        in.diffuse = {0.5f, 0.5f, 0.5f, 1.0f};
        in.specular = {};
        in.fog = 1.0f;
        struct White
        {
            Texels base;
            Vec operator()(uint32_t s, const Vec& p) const
            {
                if (s == 0)
                    return {1, 1, 1, 1};
                if (s == 1)
                    return {0, 0, 0, base(kBlend, p)[3]};
                return base(kShadowMap + s, p);
            }
        };
        const Vec out = Run(m, in, White{tx});
        return (out[0] - 0.7f) / 0.3f;
    }
}
