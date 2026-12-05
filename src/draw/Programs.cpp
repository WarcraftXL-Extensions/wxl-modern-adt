// SPDX-License-Identifier: GPL-3.0-or-later
// The extension's own programs, made once a family through the client's ShaderCreate, their code the bytecode compiled at
// start; the client's own single-pass terrain programs identified, for the draws that stand in beside them.

#include "draw/Programs.hpp"

#include "draw/Gx.hpp"

#include "wxl/Log.hpp"
#include "wxl/game/Mem.hpp"
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CGxShader.hpp"

#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace wxl_modern_adt::draw::programs
{
    using namespace wxl_modern_adt::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        /// The client's single-pass families, by shadow family (slots::Shadow), and their permutation counts.
        constexpr const char* kClientFamilies[slots::kShadows] = {"Terrain1", "Terrain2", "Terrain2_pcf", "Terrain3", "Terrain3_pcf"};
        constexpr uint32_t kMostPermutations = 96;

        /// One family of ours on the device: its programs once made, and whether its refusal was logged.
        struct Made
        {
            CGxShader* programs[kMostPermutations] = {};
            bool made = false, logged = false;
        };

        std::vector<Made> g_made;
        Counters g_counters;

        /// A folder under which ShaderCreate finds no container.
        constexpr const char* kNoFolder = "\\\\wxl-modern-adt-embedded";

        /// A program's code, as CGxShader::Load reads it from a container: its sampler mask and its bytes, in the client's
        /// own array (allocated from its heap, TSFixedArray's count and allocation); a program already filled is left.
        void Fill(CGxShader* shader, const Blob& blob)
        {
            namespace f = off::CGxShader::fields;
            auto* bytes = reinterpret_cast<uint8_t*>(shader);
            auto field = [&](size_t at) -> uint32_t& { return *reinterpret_cast<uint32_t*>(bytes + at); };
            if (field(f::m_code_m_count))
                return;
            const auto size = static_cast<uint32_t>(blob.code.size());
            void* code = ::wxl::game::mem::Alloc(size, "AdtPrograms", 0, 0);
            if (!code)
                return;
            std::memcpy(code, blob.code.data(), size);
            field(0x3C) = 0;
            field(0x40) = 0;
            field(0x44) = blob.samplers; // the low half: the sampler mask; the high half (0x46): 0
            field(f::m_code_m_data) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(code));
            field(f::m_code_m_count) = size;
            field(f::m_code_m_count - 4) = size; // m_alloc
        }

        CGxShader* Get(Id id, uint32_t permutation)
        {
            const uint32_t index = IndexOf(id);
            CGxDevice* device = gx::Device();
            if (!device || index >= FamilyCount() || !Kept().Ready(index))
                return nullptr;
            const Family& family = FamilyAt(index);
            const uint32_t count = Permutations(family);
            if (!family.client || permutation >= count || count > kMostPermutations)
                return nullptr;
            if (g_made.size() < FamilyCount())
                g_made.resize(FamilyCount());
            Made& made = g_made[index];
            if (!made.made) {
                made.made = true;
                // The folder names nothing on disk: ShaderCreate makes the programs and finds no container; the code is ours.
                reinterpret_cast<off::CGxDevice::ShaderCreateFn>(off::CGxDevice::ShaderCreate)(
                    device, nullptr, made.programs, family.vertex ? GxSh_Vertex : GxSh_Pixel, kNoFolder, family.name, count);
                ++g_counters.families;
                const Library& library = Kept();
                const std::vector<uint32_t>& blobs = library.blobOf[index];
                for (uint32_t k = 0; k < count; ++k)
                    if (made.programs[k])
                        Fill(made.programs[k], library.blobs[blobs[k]]);
            }
            CGxShader* program = made.programs[permutation];
            if (program && reinterpret_cast<off::CGxShader::ValidFn>(off::CGxShader::Valid)(program, nullptr))
                return program;
            if (!made.logged) {
                made.logged = true;
                ++g_counters.refused;
                wxl::Log::Warn("own programs: {}:{} refused by the device: the client's own programs draw in its place", family.name,
                               permutation);
            }
            return nullptr;
        }
    }

    void Adopt(Library&& library)
    {
        Keep(std::move(library));
        g_made.clear();
        g_counters = {};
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
        for (uint32_t s = 0; s < slots::kShadows; ++s) {
            const char* name = kClientFamilies[s];
            if (std::strlen(name) != length || std::strncmp(key, name, length) != 0)
                continue;
            const auto shadow = static_cast<slots::Shadow>(s);
            const uint32_t index = static_cast<uint32_t>(std::strtoul(colon + 1, nullptr, 10));
            if (index >= Permutations(FamilyOf(TerrainFamily(shadow, false))))
                return false;
            const TerrainIndex t = DecodeTerrain(shadow, index);
            out.shadow = shadow;
            out.index = index;
            out.unlit = t.unlit;
            out.big = t.big;
            out.mode = t.mode;
            out.layers = t.layers;
            out.env = t.env;
            return true;
        }
        return false;
    }

    CGxShader* Beside(const ClientProgram& client) { return Get(TerrainFamily(client.shadow, false), client.index); }

    CGxShader* Part(const ClientProgram& client, uint32_t total, uint32_t part)
    {
        if (total < 5 || total > 8 || part >= slots::Parts(client.shadow, total))
            return nullptr;
        return Get(TerrainFamily(client.shadow, true), slots::PartIndex(client.mode, total, part, client.env));
    }

    CGxShader* BlendMeshVertex() { return Get(Id::TerrainBlendMeshVertex, 0); }
    CGxShader* BlendMeshPixel(uint32_t index) { return Get(Id::TerrainBlendMesh, index); }

    CGxShader* RetailWaterVertex(uint32_t lights) { return Get(Id::RetailWaterVertex, lights); }
    CGxShader* RetailWaterPixel(uint32_t spec) { return Get(Id::RetailWater, spec); }
    CGxShader* RetailSurfaceVertex() { return Get(Id::RetailSurfaceVertex, 0); }
    CGxShader* RetailSurfacePixel(uint32_t kind) { return Get(Id::RetailSurface, kind); }
    CGxShader* TerrainLightsVertex(uint32_t index) { return Get(Id::TerrainLightsVertex, index); }

    Counters Now() { return g_counters; }

    void Forget()
    {
        g_made.clear();
        g_counters = {};
    }
}
