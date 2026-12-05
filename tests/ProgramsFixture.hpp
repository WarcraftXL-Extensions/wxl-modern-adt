// SPDX-License-Identifier: GPL-3.0-or-later
// The shared parts of the programs test: the check counter, the texels and bindings the programs read, the inputs sampled
// for them, and the reference they are compared with. One executable, several test files.

#pragma once

#include "ProgramMachine.hpp"
#include "draw/ProgramSlots.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace programs_test
{
    using namespace programs;
    namespace slots = wxl_modern_adt::draw::slots;

    inline int g_checks = 0, g_failures = 0;

    inline void Check(bool ok, const std::string& what)
    {
        ++g_checks;
        if (!ok)
            ++g_failures;
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    }

    inline std::vector<uint8_t> ReadFile(const std::string& path)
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

    inline uint32_t Hash(uint32_t a, uint32_t b)
    {
        uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
        h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12, h *= 0x297A2D39u, h ^= h >> 15;
        return h;
    }

    // Logical textures: a layer's diffuse texture, the alpha texture, the extra alphas, a layer's height, a shadow map.
    inline constexpr uint32_t kDiffuse = 0, kBlend = 20, kExtra = 21, kHeight = 30, kShadowMap = 40;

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
    inline constexpr Family kFamilies[] = {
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
    Permutation Decode(const Family& f, uint32_t index);
    bool Cascades(const Family& f, uint32_t mode);
    bool Pcf(const Family& f);

    /// One sample of what a terrain program reads: interpolants by semantic, the client's rows and ours.
    struct Inputs
    {
        Vec diffuse, specular, tex[8];
        float fog;
        Vec rows[32];
    };

    Inputs MakeInputs(Random& r, bool shadows);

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

    float Distance(const Vec& a, const Vec& b);

    /// A chunk as a draw's vertex program lays it out: its layers there, the shadow map's pairing, its total.
    struct Chunk
    {
        uint32_t layers;   // in the vertex program (1 to 4)
        uint32_t total;    // layers the chunk has
        bool env, shadowMap;
        bool lerped;       // one over the other (else summed)
    };

    /// The coordinates of the vertex program's index k as the pixel program sees them.
    std::array<float, 2> VertexCoords(const Inputs& in, const Chunk& c, uint32_t k);

    /// The coordinates of layer k: the vertex program's, or derived from the alpha coordinates past its layers.
    std::array<float, 2> LayerCoords(const Inputs& in, const Chunk& c, uint32_t k);

    inline float Clamp(float x) { return std::fmin(std::fmax(x, 0.0f), 1.0f); }

    /// Each layer's share (see the definition).
    void Shares(const Inputs& in, const Chunk& c, const Texels& tx, bool height, float out[8]);

    /// The chunk's colour: every layer, lit by its mask, mixed by its share, shaded by A, fogged.
    Vec Reference(const Inputs& in, const Chunk& c, const Texels& tx, bool height, const bool lit[8], float shadow);

    /// The shadow factor A of a sample, read back from the client's one-layer big-alpha program of the same family.
    float ClientShadow(const Container& client, const Family& f, uint32_t mode, Inputs in, const Chunk& c, const Texels& tx);

    inline const char* Name(bool on) { return on ? "on" : "off"; }

    /// Our programs of a family by its name, as a container holds them (ProgramsTest.cpp: compiled by the test).
    using Ours = Container (*)(const char* family);

    /// The terrain's pixel programs, every family, beside the client's (ProgramsTerrainTest.cpp).
    void TerrainFamilies(Ours ours, const std::string& stock);

    /// The blend mesh programs against the C++ form of what they compute (ProgramsBlendMeshTest.cpp).
    void BlendMeshPrograms(Ours ours);

    /// The terrain's vertex program with the map lights against the client's (ProgramsLightsVertexTest.cpp).
    void TerrainLightsVertex(Ours ours, const std::string& stock);
}
