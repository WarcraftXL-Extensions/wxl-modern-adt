// SPDX-License-Identifier: GPL-3.0-or-later
// The programs compiled at start, kept for the rest of the run: whether a feature's families are ready, and the code of
// the fog passes' programs, which the passes make on the Direct3D 9 device themselves. Client-free: the passes' device
// code reads it apart from the client (draw/Programs.hpp makes the client's programs from the same library).

#pragma once

#include "draw/ProgramBuild.hpp"
#include "draw/ProgramFamilies.hpp"

#include <cstdint>
#include <span>

namespace wxl_modern_adt::draw::programs
{
    /// Keeps the programs compiled at start (replacing any before); draw/Programs.hpp Adopt also forgets the programs made
    /// from the previous ones.
    void Keep(Library&& library);
    const Library& Kept();

    /// Whether any family is ready: our programs can draw something.
    bool Active();

    /// The features that draw with our programs alone: each is ready when every family it draws with is.
    enum class Feature : uint8_t
    {
        RetailWater,     ///< RetailWaterVertex and RetailWater
        RetailSurface,   ///< RetailSurfaceVertex and RetailSurface
        TerrainLights,   ///< TerrainLightsVertex
        RetailFog,       ///< the height fog's pass and the fog volumes' (fog/FogDevice.hpp)
        FogWall,         ///< fog/FogWallDevice.hpp
        VolumeFog,       ///< the march and its composite (fog/VolumeFogDevice.hpp)
    };
    bool Ready(Feature feature);

    /// A fog pass program's code (the shader model 3.0 tokens CreateVertexShader and CreatePixelShader take); empty when
    /// the family is not ready or is one the client makes.
    std::span<const uint8_t> Code(Id family);
}
