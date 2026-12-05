// SPDX-License-Identifier: GPL-3.0-or-later
// The extension's own programs on the device: the terrain's, the blend meshes', the retail water's and surface liquids',
// made through the client's ShaderCreate once a family, their code the bytecode compiled at start (draw/ProgramBuild.hpp,
// kept by draw/ProgramLibrary.hpp). A program that is not ready leaves its draw to the client's programs.

#pragma once

#include "draw/ProgramLibrary.hpp"
#include "draw/ProgramSlots.hpp"
#include "client/Types.hpp"

#include <cstdint>

namespace wxl_modern_adt::draw::programs
{
    /// The programs compiled at start, kept for the device to make its shaders from (replacing any before, and forgetting
    /// the programs made from those).
    void Adopt(Library&& library);

    /// What the client's bound single-pass program is: its shadow family and its index there (its permutation).
    struct ClientProgram
    {
        slots::Shadow shadow = slots::kNone;
        uint32_t index = 0;
        uint32_t layers = 0, mode = 1;
        bool big = false, env = false, unlit = false;
    };

    /// The client's single-pass terrain program `bound` decoded; false for any other program.
    bool Identify(const client::CGxShader* bound, ClientProgram& out);

    /// Our program beside the client's (same index), or null when it cannot be had (logged once per family).
    client::CGxShader* Beside(const ClientProgram& client);

    /// Our part program of a chunk of `total` layers (5 to 8): part 0 opaque, the others added; null as above.
    client::CGxShader* Part(const ClientProgram& client, uint32_t total, uint32_t part);

    /// A blend mesh's programs: the vertex one, and the pixel one of permutation `index` ((layers - 1) + 4 big + 8 cube-mapped
    /// layer 0 + 16 height blend); null when they cannot be had (logged once).
    client::CGxShader* BlendMeshVertex();
    client::CGxShader* BlendMeshPixel(uint32_t index);

    /// The retail water's programs (programs/RetailWater.hlsl): the vertex one for the client's point lights (0 to 3), the
    /// pixel one with the specular (1) or without (0); null when they cannot be had (logged once).
    client::CGxShader* RetailWaterVertex(uint32_t lights);
    client::CGxShader* RetailWaterPixel(uint32_t spec);

    /// The terrain's vertex program with every map light (programs/TerrainVertex.hlsl, MapLightTerrainVS) beside the client's
    /// Terrain permutation `index` without its point lights bit (0 to 63); null when it cannot be had (logged once).
    client::CGxShader* TerrainLightsVertex(uint32_t index);

    /// The surface liquids' programs (programs/RetailSurface.hlsl): the vertex one, the pixel one of a kind (0 procfel, 1
    /// procswamp); null when they cannot be had (logged once).
    client::CGxShader* RetailSurfaceVertex();
    client::CGxShader* RetailSurfacePixel(uint32_t kind);

    /// Families made on the device and refused by it so far (the log and the tests).
    struct Counters
    {
        uint32_t families = 0, refused = 0;
    };
    Counters Now();

    /// Every family made again at next need (the tests' device stand-ins change between runs).
    void Forget();
}
