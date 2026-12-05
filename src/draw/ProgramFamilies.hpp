// SPDX-License-Identifier: GPL-3.0-or-later
// The extension's program families: the terrain's pixel programs beside the client's single-pass families and their parts
// past four layers, the terrain's vertex program with the map lights, the blend meshes, the retail water and surface
// liquids (all made through the client's ShaderCreate, in the permutations the draws ask for), and the fog passes (made
// by the passes themselves on the Direct3D 9 device). Device-free: the table, the source of each family and the macros
// of a permutation.

#pragma once

#include "draw/ProgramSlots.hpp"

#include <cstdint>
#include <string>

namespace wxl_modern_adt::draw::programs
{
    /// The HLSL file a family is compiled from (programs/ and shaders/).
    enum class File : uint8_t
    {
        TerrainPixel,
        TerrainVertex,
        BlendMesh,
        RetailWater,
        RetailSurface,
        RetailFog,
        FogVolume,
        FogWall,
        VolumeFogMarch,
        VolumeFogComposite,
    };

    /// What tells a family's permutations apart (the macros they are compiled with).
    enum class Form : uint8_t
    {
        Single,          ///< one program
        TerrainBeside,   ///< the client's single-pass index (draw/Programs.hpp Identify)
        TerrainParts,    ///< slots::PartIndex (mode, total, part, cube-mapped layer 0)
        TerrainLights,   ///< the client's Terrain vertex index without its point lights bit
        BlendMesh,       ///< draw/BlendMeshes.hpp BlendProgramIndex
        WaterLights,     ///< the client's point lights, 0 to 3
        WaterSpecular,   ///< 0 without the specular, 1 with it
        SurfaceKind,     ///< 0 procfel, 1 procswamp
    };

    /// Every family, in the order of the table.
    enum class Id : uint32_t
    {
        TerrainHeight1,
        TerrainHeight2,
        TerrainHeight2_pcf,
        TerrainHeight3,
        TerrainHeight3_pcf,
        TerrainHeightPass1,
        TerrainHeightPass2,
        TerrainHeightPass2_pcf,
        TerrainHeightPass3,
        TerrainHeightPass3_pcf,
        TerrainLightsVertex,
        TerrainBlendMeshVertex,
        TerrainBlendMesh,
        RetailWaterVertex,
        RetailWater,
        RetailSurfaceVertex,
        RetailSurface,
        RetailFogVertex,
        RetailFog,
        FogVolumeVertex,
        FogVolume,
        FogWallVertex,
        FogWall,
        VolumeFogVertex,
        VolumeFogMarch,
        VolumeFogComposite,
        Count,
    };

    struct Family
    {
        Id id;
        const char* name;        ///< the name the device knows the family by (the log's, for the passes' programs)
        bool vertex;             ///< a vertex family (vs_3_0), else a pixel one (ps_3_0)
        File file;
        Form form;
        slots::Shadow shadow;    ///< the terrain's pixel families: the client's shadow family they stand beside
        uint32_t permutations;
        bool client;             ///< made through the client's ShaderCreate; else by a pass of ours on the Direct3D 9 device
    };

    uint32_t FamilyCount();
    const Family& FamilyAt(uint32_t index);
    constexpr uint32_t IndexOf(Id id) { return static_cast<uint32_t>(id); }
    inline const Family& FamilyOf(Id id) { return FamilyAt(IndexOf(id)); }

    /// The terrain's pixel family beside a client shadow family, or the one of its parts past four layers.
    inline Id TerrainFamily(slots::Shadow shadow, bool parts)
    {
        return static_cast<Id>(IndexOf(parts ? Id::TerrainHeightPass1 : Id::TerrainHeight1) + shadow);
    }

    inline uint32_t Permutations(const Family& family) { return family.permutations; }
    inline const char* Profile(const Family& family) { return family.vertex ? "vs_3_0" : "ps_3_0"; }
    inline const char* Entry() { return "main"; }

    /// A client single-pass terrain index decoded: Terrain1 and Terrain2 16 unlit + 8 big + 2 (layers - 1) + env, Terrain3
    /// 48 unlit + 24 big + 8 (mode - 1) + 2 (layers - 1) + env.
    struct TerrainIndex
    {
        uint32_t layers = 1, mode = 1;
        bool big = false, env = false, unlit = false;
    };
    TerrainIndex DecodeTerrain(slots::Shadow shadow, uint32_t index);

    /// The macro lines ("#define NAME value") a permutation is compiled with, permutations with the same program giving
    /// the same text.
    std::string Macros(const Family& family, uint32_t permutation);

    /// The samplers a permutation's textures are bound to by its draw (bit k: sampler k), the client's shadow maps
    /// included; 0 for the families whose draws bind fixed samplers (the program's header names them).
    uint32_t BoundSamplers(const Family& family, uint32_t permutation);
}
