// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain programs run beside the client's own: every permutation of each family on sampled inputs gives the
// client's colour with the height blend off; with it on, retail's shares; a chunk of five to eight layers drawn in
// parts adds up to one blend of all its layers, the height blend on and off; the blend mesh programs give the form they
// are written for.
//
//   wxl-modern-adt-programs <our Shaders folder> [<the client's Shaders folder>]   (77: no client programs given)

#include "ProgramMachine.hpp"
#include "draw/ProgramSlots.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace programs;
namespace slots = wxl_modern_adt::draw::slots;

namespace
{
    int g_checks = 0, g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        ++g_checks;
        if (!ok)
            ++g_failures;
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    }

    std::vector<uint8_t> ReadFile(const std::string& path)
    {
        std::ifstream f(path, std::ios::binary);
        return f ? std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}) : std::vector<uint8_t>{};
    }

    struct Random
    {
        uint64_t s;
        uint32_t Next()
        {
            s ^= s << 13, s ^= s >> 7, s ^= s << 17;
            return static_cast<uint32_t>(s >> 11);
        }
        float Unit() { return static_cast<float>(Next() & 0xFFFFFF) / 16777216.0f; }
        float Range(float a, float b) { return a + (b - a) * Unit(); }
    };

    uint32_t Hash(uint32_t a, uint32_t b)
    {
        uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
        h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12, h *= 0x297A2D39u, h ^= h >> 15;
        return h;
    }

    // Logical textures: a layer's diffuse texture, the alpha texture, the extra alphas, a layer's height, a shadow map.
    constexpr uint32_t kDiffuse = 0, kBlend = 20, kExtra = 21, kHeight = 30, kShadowMap = 40;

    /// What every program reads, the same texels for a texture whichever sampler holds it: smooth in the coordinates
    /// (rounding moves them little); shadow maps in steps never at a depth the inputs give (no tap flips), or smooth
    /// in (u, v, depth) with PCF.
    struct Texels
    {
        uint32_t seed = 1;
        bool pcf = false;
        bool cube = false;   // layer 0 a cube map

        Vec operator()(uint32_t texture, const Vec& at) const
        {
            Vec t;
            if (texture >= kShadowMap) {
                if (pcf) {
                    for (int k = 0; k < 4; ++k)
                        t[k] = 0.5f + 0.5f * std::sin(at[0] * (3.1f + k) + at[1] * (2.3f + texture) + at[2] * 5.7f + static_cast<float>(seed));
                    return t;
                }
                const int32_t cx = static_cast<int32_t>(std::floor(at[0] * 8.0f)), cy = static_cast<int32_t>(std::floor(at[1] * 8.0f));
                const float depth = static_cast<float>(Hash(texture * 977u + seed, static_cast<uint32_t>(cx * 7919 + cy)) % 16) / 16.0f;
                return {depth, depth, depth, depth};
            }
            const int dims = cube && texture == kDiffuse ? 3 : 2;
            for (int k = 0; k < 4; ++k) {
                float phase = static_cast<float>(Hash(texture + 31u * seed, static_cast<uint32_t>(k)) % 1000) / 159.0f;
                for (int d = 0; d < dims; ++d)
                    phase += at[d] * (1.7f + 0.37f * static_cast<float>((texture * 3 + k + d) % 7));
                t[k] = 0.5f + 0.5f * std::sin(phase);
            }
            return t;
        }
    };

    /// The textures a draw binds: each sampler's logical texture (the shadow maps on their own samplers).
    struct Binding
    {
        Texels texels;
        int32_t of[slots::kSamplers];

        Binding(const Texels& t, slots::Shadow shadow, const slots::Map& map) : texels(t)
        {
            for (uint32_t s = 0; s < slots::kSamplers; ++s)
                of[s] = slots::ShadowSlot(shadow, s) ? static_cast<int32_t>(kShadowMap + s) : -1;
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k) {
                if (map.layer[k] >= 0)
                    of[map.layer[k]] = static_cast<int32_t>(kDiffuse + k);
                if (map.height[k] >= 0)
                    of[map.height[k]] = static_cast<int32_t>(kHeight + k);
            }
            if (map.blend >= 0)
                of[map.blend] = kBlend;
            if (map.extra >= 0)
                of[map.extra] = kExtra;
        }
        Vec operator()(uint32_t sampler, const Vec& at) const
        {
            return sampler < slots::kSamplers && of[sampler] >= 0 ? texels(static_cast<uint32_t>(of[sampler]), at) : Vec{};
        }
    };

    struct Family
    {
        const char* client;
        const char* ours;
        slots::Shadow shadow;
        uint32_t count;
        const char* pass;
    };
    constexpr Family kFamilies[] = {
        {"Terrain1", "TerrainHeight1", slots::kNone, 32, "TerrainHeightPass1"},
        {"Terrain2", "TerrainHeight2", slots::kTerrain2, 32, "TerrainHeightPass2"},
        {"Terrain2_pcf", "TerrainHeight2_pcf", slots::kTerrain2Pcf, 32, "TerrainHeightPass2_pcf"},
        {"Terrain3", "TerrainHeight3", slots::kTerrain3, 96, "TerrainHeightPass3"},
        {"Terrain3_pcf", "TerrainHeight3_pcf", slots::kTerrain3Pcf, 96, "TerrainHeightPass3_pcf"},
    };

    struct Permutation
    {
        uint32_t layers, big, env, unlit, mode;
    };
    Permutation Decode(const Family& f, uint32_t index)
    {
        if (f.shadow >= slots::kTerrain3)
            return {index / 2 % 4 + 1, index / 24 % 2, index % 2, index / 48 % 2, index / 8 % 3 + 1};
        return {index / 2 % 4 + 1, index / 8 % 2, index % 2, index / 16 % 2, 1};
    }
    bool Cascades(const Family& f, uint32_t mode) { return f.shadow >= slots::kTerrain3 && mode >= 2; }
    bool Pcf(const Family& f) { return f.shadow == slots::kTerrain2Pcf || f.shadow == slots::kTerrain3Pcf; }

    /// One sample of what a terrain program reads: interpolants by semantic, the client's rows and ours.
    struct Inputs
    {
        Vec diffuse, specular, tex[8];
        float fog;
        Vec rows[32];
    };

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

    template <class Textures>
    Vec Run(Machine& m, const Inputs& in, const Textures& textures)
    {
        for (uint32_t k = 0; k < 32; ++k)
            m.c[k] = in.rows[k];
        auto put = [&](uint32_t usage, uint32_t index, const Vec& value) {
            const int reg = m.Input(usage, index);
            if (reg >= 0)
                m.v[reg] = value;
        };
        put(kColor, 0, in.diffuse);
        put(kColor, 1, in.specular);
        for (uint32_t k = 0; k < 8; ++k)
            put(kTexcoord, k, in.tex[k]);
        put(kFog, 0, {in.fog, 0, 0, 0});
        m.sample = textures;
        if (!m.Run())
            return {NAN, NAN, NAN, NAN};
        return m.oc[0];
    }

    float Distance(const Vec& a, const Vec& b)
    {
        float d = 0.0f;
        for (int k = 0; k < 4; ++k)
            d = std::fmax(d, std::fabs(a[k] - b[k]));
        return d != d ? INFINITY : d;
    }

    // --- the reference: retail's shares and the light and fog every terrain program shares ---

    /// A chunk as a draw's vertex program lays it out: its layers there, the shadow map's pairing, its total.
    struct Chunk
    {
        uint32_t layers;   // in the vertex program (1 to 4)
        uint32_t total;    // layers the chunk has
        bool env, shadowMap;
        bool lerped;       // one over the other (else summed)
    };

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

    float Clamp(float x) { return std::fmin(std::fmax(x, 0.0f), 1.0f); }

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

    const char* Name(bool on) { return on ? "on" : "off"; }

    // --- the blend mesh programs: a reconstruction, checked against the C++ form of what they compute ---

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

    /// The terrain's vertex program with every map light (TerrainLightsVertex, programs/TerrainVertex.hlsl) against the
    /// client's (Vertex/vs_3_0/Terrain.bls, 128): with no light the client's permutation without point lights, with three the
    /// client's with them (its rows c28-c36 as ours c50-c58, the end's window off), every output it declares the same; then
    /// a light faded to 0 over the last quarter of its reach, and 32 lights summed.
    void TerrainLightsVertex(const std::string& ours, const std::string& stock)
    {
        const Container client = ReadContainer(ReadFile(stock + "/Vertex/vs_3_0/Terrain.bls"));
        const Container mine = ReadContainer(ReadFile(ours + "/Vertex/vs_3_0/TerrainLightsVertex.bls"));
        Check(client.error.empty() && client.programs.size() == 128, "Terrain.bls: the client's 128 vertex programs");
        Check(mine.error.empty() && mine.programs.size() == 64, "TerrainLightsVertex: 64 programs (" + mine.error + ")");
        if (client.programs.size() != 128 || mine.programs.size() != 64)
            return;
        // The outputs the client's programs declare (usage, index).
        const std::pair<uint32_t, uint32_t> outputs[] = {{kPosition, 0}, {kColor, 0}, {kColor, 1}, {kTexcoord, 0}, {kTexcoord, 1},
                                                         {kTexcoord, 2}, {kTexcoord, 3}, {kTexcoord, 4}, {kTexcoord, 5},
                                                         {kTexcoord, 6}, {kFog, 0}};
        uint32_t right = 0, declared = 0;
        float worst = 0.0f;
        std::string first;
        for (uint32_t p = 0; p < 64; ++p) {
            for (uint32_t lights = 0; lights <= 3; lights += 3) {
                Machine theirs(client.programs[(lights ? 64 : 0) + p].code), mineM(mine.programs[p].code);
                bool same = theirs.Valid() && mineM.Valid() && !mineM.Pixel();
                for (const auto& key : outputs)
                    same = same && (theirs.Output(key.first, key.second) >= 0) == (mineM.Output(key.first, key.second) >= 0);
                declared += same ? 1 : 0;
                Random r{0x7E5u + p * 7919u + lights * 104729u};
                bool ok = same;
                for (int s = 0; s < 200 && ok; ++s) {
                    Vec rows[49]{};
                    for (Vec& row : rows)
                        for (float& x : row)
                            x = r.Range(-1.0f, 1.0f);
                    rows[3] = {r.Range(-50.0f, 50.0f), r.Range(-50.0f, 50.0f), r.Range(-50.0f, 50.0f), 1.0f};
                    rows[12] = {r.Range(0.001f, 0.01f), r.Range(0.0f, 0.5f), r.Range(0.5f, 2.0f), 0};
                    rows[27][3] = r.Range(1.0f, 16.0f);
                    for (uint32_t k = 0; k < 3; ++k) {
                        rows[28 + 3 * k] = {r.Range(-30.0f, 30.0f), r.Range(-30.0f, 30.0f), r.Range(-30.0f, 30.0f), 1.0f};
                        rows[29 + 3 * k] = {r.Unit(), r.Unit(), r.Unit(), 0.0f};
                        rows[30 + 3 * k] = {r.Range(0.2f, 1.0f), r.Range(0.0f, 0.3f), r.Range(0.001f, 0.05f), 0.0f};
                    }
                    Vec position{r.Range(-40.0f, 40.0f), r.Range(-40.0f, 40.0f), r.Range(-40.0f, 40.0f), 1.0f};
                    Vec normal{r.Range(-1.0f, 1.0f), r.Range(-1.0f, 1.0f), r.Range(0.2f, 1.0f), 0.0f};
                    const float len = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
                    for (int k = 0; k < 3; ++k)
                        normal[k] /= len;
                    const Vec color{r.Unit(), r.Unit(), r.Unit(), r.Unit()};
                    for (Machine* m : {&theirs, &mineM}) {
                        for (uint32_t k = 0; k < 256; ++k)
                            m->c[k] = {};
                        for (uint32_t k = 0; k < 49; ++k)
                            m->c[k] = rows[k];
                        auto put = [&](uint32_t usage, const Vec& value) {
                            const int reg = m->Input(usage, 0);
                            if (reg >= 0)
                                m->v[reg] = value;
                        };
                        put(kPosition, position);
                        put(kNormal, normal);
                        put(kColor, color);
                    }
                    // Ours: the count, then each light's three rows (w 0: the end's window off, as the client has none).
                    mineM.c[49] = {static_cast<float>(lights), 0, 0, 0};
                    for (uint32_t k = 0; k < lights; ++k) {
                        mineM.c[50 + 4 * k] = {rows[28 + 3 * k][0], rows[28 + 3 * k][1], rows[28 + 3 * k][2], 0.0f};
                        mineM.c[51 + 4 * k] = rows[29 + 3 * k];
                        mineM.c[52 + 4 * k] = rows[30 + 3 * k];
                        mineM.c[53 + 4 * k] = {0.0f, 0.0f, 0.0f, 0.0f};
                    }
                    ok = theirs.Run() && mineM.Run();
                    for (const auto& key : outputs) {
                        const int a = theirs.Output(key.first, key.second), b = mineM.Output(key.first, key.second);
                        if (a < 0 || b < 0)
                            continue;
                        for (int ch = 0; ch < 4; ++ch) {
                            const float want = theirs.o[a][ch];
                            const float d = std::fabs(mineM.o[b][ch] - want) / std::fmax(1.0f, std::fabs(want));
                            worst = std::fmax(worst, d != d ? INFINITY : d);
                            ok = ok && d <= 1.0e-4f;
                        }
                    }
                }
                right += ok ? 1 : 0;
                if (!ok && first.empty())
                    first = "permutation " + std::to_string(p) + " with " + std::to_string(lights) + " lights" +
                            (mineM.error.empty() ? "" : " (" + mineM.error + ")") + (theirs.error.empty() ? "" : " (client: " + theirs.error + ")");
            }
        }
        Check(declared == 128, "TerrainLightsVertex: " + std::to_string(declared) + " of 128 runs declare the client's outputs (usage, index)");
        Check(right == 128, "TerrainLightsVertex: " + std::to_string(right) + " of 128 (64 permutations, 0 and 3 lights) give every "
                                "output the client's program gives on 200 sampled vertices (worst " + std::to_string(worst) + ")" +
                                (first.empty() ? "" : ", first: " + first));

        // The end's window and many lights: one light straight above the vertex (N.L 1), view = world (identity rows).
        Machine m(mine.programs[4].code); // 1 layer, vertex colour, nothing else
        auto level = [&](float distance, float end, uint32_t count, Vec spot = Vec{0, 0, 0, 0}, float cosInner = 0.0f) {
            for (uint32_t k = 0; k < 256; ++k)
                m.c[k] = {};
            m.c[0] = {1, 0, 0, 0}, m.c[1] = {0, 1, 0, 0}, m.c[2] = {0, 0, 1, 0}, m.c[3] = {0, 0, 0, 1};
            m.c[12] = {0, 1, 1, 0};
            m.c[49] = {static_cast<float>(count), 0, 0, 0};
            for (uint32_t k = 0; k < count && 53 + 4 * k < 256; ++k) {
                m.c[50 + 4 * k] = {0, 0, distance, end > 0 ? 4.0f / end : 0.0f};
                m.c[51 + 4 * k] = {0.01f, 0.01f, 0.01f, cosInner};
                m.c[52 + 4 * k] = {1, 0, 0, 0};
                m.c[53 + 4 * k] = spot;
            }
            m.v[m.Input(kPosition, 0)] = {0, 0, 0, 1};
            m.v[m.Input(kNormal, 0)] = {0, 0, 1, 0};
            m.v[m.Input(kColor, 0)] = {1, 1, 1, 1};
            m.Run();
            return m.o[m.Output(kColor, 0)][0];
        };
        Check(std::fabs(level(5.0f, 20.0f, 1) - 0.01f) < 1e-6f, "TerrainLightsVertex: a light within 3/4 of its reach is whole");
        Check(std::fabs(level(17.5f, 20.0f, 1) - 0.005f) < 1e-6f, "TerrainLightsVertex: halfway through the last quarter, half (smoothstep)");
        Check(level(20.0f, 20.0f, 1) == 0.0f && level(30.0f, 20.0f, 1) == 0.0f, "TerrainLightsVertex: at and past its reach, nothing");
        Check(std::fabs(level(5.0f, 20.0f, 48) - 0.48f) < 1e-5f, "TerrainLightsVertex: 48 lights summed");
        Check(std::fabs(level(5.0f, 20.0f, 50) - 0.48f) < 1e-5f, "TerrainLightsVertex: past 48 the program stops (MAX_LIGHTS)");
        // A spot above the vertex: shining down it lights it whole, shining sideways (90 degrees, past an outer half angle
        // of 60) not at all, at 45 degrees between its inner (30) and outer (60) half angles partly.
        const float cos30 = 0.8660254f, cos60 = 0.5f;
        Check(std::fabs(level(5.0f, 20.0f, 1, Vec{0, 0, -1, cos60}, cos30) - 0.01f) < 1e-6f, "TerrainLightsVertex: a spot shining at the vertex, whole");
        Check(level(5.0f, 20.0f, 1, Vec{1, 0, 0, cos60}, cos30) == 0.0f, "TerrainLightsVertex: a spot shining away, nothing");
        const float half = level(5.0f, 20.0f, 1, Vec{0.7071068f, 0, -0.7071068f, cos60}, cos30);
        Check(half > 0.0f && half < 0.01f, "TerrainLightsVertex: a spot at 45 degrees, between its angles, partly");
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("usage: wxl-modern-adt-programs <our Shaders folder> [<the client's Shaders folder>]\n");
        return 2;
    }
    const std::string ours = argv[1];
    const std::string stock = argc > 2 ? argv[2] : "";
    if (stock.empty() || ReadFile(stock + "/Pixel/ps_3_0/Terrain1.bls").empty()) {
        std::printf("skipped: no client programs (WXL_STOCK_SHADERS: a folder of Pixel/ps_3_0/Terrain*.bls)\n");
        return 77;
    }

    constexpr int kSamples = 400, kHeightSamples = 100;
    for (const Family& f : kFamilies) {
        const Container mine = ReadContainer(ReadFile(ours + "/Pixel/ps_3_0/" + f.ours + ".bls"));
        const Container client = ReadContainer(ReadFile(stock + "/Pixel/ps_3_0/" + f.client + ".bls"));
        Check(mine.error.empty() && mine.programs.size() == f.count && client.programs.size() == f.count,
              std::string(f.ours) + ": " + std::to_string(mine.programs.size()) + " programs beside " + f.client + "'s " +
                  std::to_string(client.programs.size()) + (mine.error.empty() ? "" : " (" + mine.error + ")"));
        if (mine.programs.size() != f.count || client.programs.size() != f.count)
            continue;

        uint32_t same = 0, mapped = 0, heightRight = 0, heightRuns = 0;
        float worst = 0.0f, worstHeight = 0.0f;
        std::string first;
        for (uint32_t index = 0; index < f.count; ++index) {
            const Permutation p = Decode(f, index);
            Machine ourMachine(mine.programs[index].code), theirMachine(client.programs[index].code);
            const bool readsBlend = p.layers > 1 || p.big || !Cascades(f, p.mode);
            const slots::Map map = slots::MapOf(f.shadow, 0, p.layers, readsBlend, false, p.layers > 1 ? p.layers : 0);
            Texels tx;
            tx.pcf = Pcf(f);
            tx.cube = p.env != 0;
            // The client's program binds its layers on s0.., its alphas on s(layers): our map gives the same.
            const Binding bound(tx, f.shadow, map);
            Random r{0x51u + index * 7919u + static_cast<uint64_t>(f.shadow) * 104729u};

            // Identity: the height blend off, the client's colour.
            bool ok = ourMachine.Valid() && theirMachine.Valid();
            for (int s = 0; s < kSamples && ok; ++s) {
                Binding b = bound;
                b.texels.seed = static_cast<uint32_t>(s + 1);
                const Inputs in = MakeInputs(r, f.shadow != slots::kNone);
                const float d = Distance(Run(ourMachine, in, b), Run(theirMachine, in, b));
                worst = std::fmax(worst, d);
                if (!(d <= 2.0e-5f)) {
                    ok = false;
                    if (first.empty())
                        first = std::to_string(index) + " sample " + std::to_string(s) + " off by " + std::to_string(d) +
                                ourMachine.error + theirMachine.error;
                }
            }
            same += ok ? 1 : 0;

            // Its samplers where the runtime binds them (the client's own for its layers, alphas and shadow maps).
            std::map<uint32_t, uint32_t> want;
            for (uint32_t k = 0; k < p.layers; ++k)
                want[static_cast<uint32_t>(map.layer[k])] = k == 0 && p.env ? kTextureCube : kTexture2d;
            if (map.blend >= 0)
                want[static_cast<uint32_t>(map.blend)] = kTexture2d;
            for (uint32_t k = 0; k < slots::kMaxLayers; ++k)
                if (map.height[k] >= 0)
                    want[static_cast<uint32_t>(map.height[k])] = kTexture2d;
            for (const auto& [slot, type] : theirMachine.Samplers())
                if (slots::ShadowSlot(f.shadow, slot))
                    want[slot] = type;
            mapped += ourMachine.Samplers() == want ? 1 : 0;

            // The height blend on: retail's shares, against the reference (A read back from the client's program).
            if (p.layers > 1) {
                ++heightRuns;
                const Chunk chunk{p.layers, p.layers, p.env != 0, f.shadow != slots::kNone, !p.big};
                bool hok = true;
                for (int s = 0; s < kHeightSamples && hok; ++s) {
                    Binding b = bound;
                    b.texels.seed = static_cast<uint32_t>(1000 + s);
                    Inputs in = MakeInputs(r, f.shadow != slots::kNone);
                    in.rows[slots::kHeightOnRow] = {1, 0, 0, 0};
                    if (p.env)
                        in.rows[slots::kHeightScaleRow][0] = 0.0f;   // a cube-mapped layer has no height
                    bool lit[8];
                    for (uint32_t k = 0; k < 8; ++k)
                        lit[k] = !p.unlit || (k < 4 && in.rows[1][k] != 0.0f);
                    const float shadow = ClientShadow(client, f, p.mode, in, chunk, b.texels);
                    // Cascades of the client's one-layer programs leave the chunk's own shadow out, as its others do.
                    const float d = Distance(Run(ourMachine, in, b), Reference(in, chunk, b.texels, true, lit, shadow));
                    worstHeight = std::fmax(worstHeight, d);
                    hok = d <= 2.0e-4f;
                }
                heightRight += hok ? 1 : 0;
            }
        }
        Check(same == f.count, std::string(f.ours) + ", height blend off: " + std::to_string(same) + " of " + std::to_string(f.count) +
                                   " permutations the client's colour on " + std::to_string(kSamples) + " samples (worst " +
                                   std::to_string(worst) + ")" + (first.empty() ? "" : ", first: " + first));
        Check(mapped == f.count, std::string(f.ours) + ": " + std::to_string(mapped) + " of " + std::to_string(f.count) +
                                     " read their textures where the runtime binds them");
        Check(heightRight == heightRuns, std::string(f.ours) + ", height blend on: " + std::to_string(heightRight) + " of " +
                                             std::to_string(heightRuns) + " permutations of two layers or more give retail's shares (worst " +
                                             std::to_string(worstHeight) + ")");

        // A chunk of five to eight layers in parts: the opaque first part and the added others give one blend of all.
        const Container parts = ReadContainer(ReadFile(ours + "/Pixel/ps_3_0/" + f.pass + ".bls"));
        const uint32_t modes = f.shadow >= slots::kTerrain3 ? 3 : 1;
        Check(parts.error.empty() && parts.programs.size() == slots::kPartSlots * slots::kTotals * modes,
              std::string(f.pass) + ": " + std::to_string(parts.programs.size()) + " programs");
        if (parts.programs.size() != slots::kPartSlots * slots::kTotals * modes)
            continue;
        for (const bool height : {false, true}) {
            uint32_t right = 0, runs = 0, draws = 0;
            float worstParts = 0.0f;
            for (uint32_t mode = 1; mode <= modes; ++mode)
                for (uint32_t total = 5; total <= 8; ++total)
                    for (const bool env : {false, true}) {
                        ++runs;
                        const Chunk chunk{4, total, env, f.shadow != slots::kNone, false};
                        const uint32_t per = slots::PartLayers(f.shadow, total), count = slots::Parts(f.shadow, total);
                        Random r{0x9Du + total * 31u + mode * 977u + (env ? 7u : 0u) + (height ? 3u : 0u)};
                        Texels tx;
                        tx.pcf = Pcf(f);
                        tx.cube = env;
                        bool ok = true;
                        for (int s = 0; s < kHeightSamples && ok; ++s) {
                            tx.seed = static_cast<uint32_t>(5000 + s);
                            Inputs in = MakeInputs(r, f.shadow != slots::kNone);
                            in.rows[slots::kHeightOnRow] = {height ? 1.0f : 0.0f, 0, 0, 0};
                            if (env)
                                in.rows[slots::kHeightScaleRow][0] = 0.0f;
                            bool lit[8];
                            for (uint32_t k = 0; k < 8; ++k)
                                lit[k] = in.rows[slots::kLitMaskRow + k / 4][k % 4] != 0.0f;
                            Vec sum{};
                            for (uint32_t part = 0; part < count; ++part) {
                                const uint32_t firstLayer = part * per;
                                const slots::Map map = slots::MapOf(f.shadow, firstLayer, std::min(per, total - firstLayer), true, true, total);
                                Machine m(parts.programs[slots::PartIndex(mode, total, part, env)].code);
                                const Vec out = Run(m, in, Binding(tx, f.shadow, map));
                                for (int ch = 0; ch < 3; ++ch)
                                    sum[ch] += out[ch];
                                sum[3] = out[3];
                                draws += s == 0 ? 1 : 0;
                                ok = ok && m.Valid() && m.Samplers().size() <= slots::kSamplers;
                            }
                            const float shadow = ClientShadow(client, f, mode, in, chunk, tx);
                            const float d = Distance(sum, Reference(in, chunk, tx, height, lit, shadow));
                            worstParts = std::fmax(worstParts, d);
                            ok = ok && d <= 2.0e-4f;
                        }
                        right += ok ? 1 : 0;
                    }
            Check(right == runs, std::string(f.pass) + ", height blend " + Name(height) + ": " + std::to_string(right) + " of " +
                                     std::to_string(runs) + " chunks of 5 to 8 layers (" + std::to_string(draws) +
                                     " draws) one blend of all their layers (worst " + std::to_string(worstParts) + ")");
        }
    }

    BlendMeshPrograms(ours);
    TerrainLightsVertex(ours, stock);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
