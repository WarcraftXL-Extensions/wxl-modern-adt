// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain's vertex program with every map light reaching a chunk (programs/TerrainVertex.hlsl, TerrainLightsVertex),
// bound after the client's CMapRenderChunk::SetVertexShader. The lights come from the scene's wxl.maplight service
// (LightsInChunk), asked with the chunk's ground box; the rows go to the program's constants as the service writes them.
// Without the service, or on a map without map lights, the client's program and its own lights stay.

#pragma once

#include <cstdint>

namespace wxl_modern_adt::draw::terrainlights
{
    /// The program's rows: c49.x the count, from c50 four rows a light (WXL_MapLightRows).
    inline constexpr uint32_t kCountRow = 49;
    inline constexpr uint32_t kLightRow = 50;
    /// The lights the program reads at most (its MAX_LIGHTS: c50 + 4 * 48 - 1 = c241, under vs_3_0's 256 rows).
    inline constexpr uint32_t kMaxLights = 48;

    /// Hooks CMapRenderChunk::SetVertexShader; false when it could not be hooked. Nothing is hooked while TerrainLightsVertex
    /// is not ready (draw/Programs.hpp, compiled at start): the client's draws run.
    bool Install();
}
