// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain's own programs (programs/*.hlsl). None is built in this version (OwnPrograms.hpp): each getter answers null and
// the client's draw runs. The client's own programs are still identified, for the draws that stand in beside them.

#include "draw/Programs.hpp"

#include "wxl/offsets/CGxShader.hpp"

#include <cstdlib>
#include <cstring>

namespace wxl_modern_adt::draw::programs
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        struct Family
        {
            const char* client;   // the client's family name (its shader list's key, before ":index")
            const char* ours;
            const char* parts;    // our family drawing its chunks past four layers
            slots::Shadow shadow;
            uint32_t count;
        };
        constexpr Family kFamilies[] = {
            {"Terrain1", "TerrainHeight1", "TerrainHeightPass1", slots::kNone, 32},
            {"Terrain2", "TerrainHeight2", "TerrainHeightPass2", slots::kTerrain2, 32},
            {"Terrain2_pcf", "TerrainHeight2_pcf", "TerrainHeightPass2_pcf", slots::kTerrain2Pcf, 32},
            {"Terrain3", "TerrainHeight3", "TerrainHeightPass3", slots::kTerrain3, 96},
            {"Terrain3_pcf", "TerrainHeight3_pcf", "TerrainHeightPass3_pcf", slots::kTerrain3Pcf, 96},
        };

        Counters g_counters;
    }

    bool Identify(const CGxShader* bound, ClientProgram& out)
    {
        if (!bound)
            return false;
        const char* key = *reinterpret_cast<const char* const*>(reinterpret_cast<const uint8_t*>(bound) + off::CGxShader::fields::m_key_m_str);
        const char* colon = key ? std::strchr(key, ':') : nullptr;
        if (!colon)
            return false;
        const size_t length = static_cast<size_t>(colon - key);
        for (const Family& f : kFamilies) {
            if (std::strlen(f.client) != length || std::strncmp(key, f.client, length) != 0)
                continue;
            const uint32_t index = static_cast<uint32_t>(std::strtoul(colon + 1, nullptr, 10));
            if (index >= f.count)
                return false;
            out.shadow = f.shadow;
            out.index = index;
            // The client's indices: Terrain1/2 16 unlit + 8 big + 2 (layers - 1) + env; Terrain3 48, 24, 8 (mode - 1), 2, 1.
            const bool cascades = f.shadow >= slots::kTerrain3;
            out.unlit = (index / (cascades ? 48 : 16)) % 2 != 0;
            out.big = (index / (cascades ? 24 : 8)) % 2 != 0;
            out.mode = cascades ? index / 8 % 3 + 1 : 1;
            out.layers = index / 2 % 4 + 1;
            out.env = index % 2 != 0;
            return true;
        }
        return false;
    }

    CGxShader* Beside(const ClientProgram&) { return nullptr; }

    CGxShader* Part(const ClientProgram&, uint32_t, uint32_t) { return nullptr; }

    CGxShader* BlendMeshVertex() { return nullptr; }
    CGxShader* BlendMeshPixel(uint32_t) { return nullptr; }

    CGxShader* RetailWaterVertex(uint32_t) { return nullptr; }
    CGxShader* RetailWaterPixel(uint32_t) { return nullptr; }
    CGxShader* RetailSurfaceVertex() { return nullptr; }
    CGxShader* RetailSurfacePixel(uint32_t) { return nullptr; }
    CGxShader* TerrainLightsVertex(uint32_t) { return nullptr; }

    Counters Now() { return g_counters; }

    void Forget() { g_counters = {}; }
}
