// SPDX-License-Identifier: GPL-3.0-or-later
// The map's point lights as the volumetric fog sees them: summed into a coarse grid around the camera (a 48 x 48 x 16 volume
// texture of 8-yard cells, world-aligned), which the march samples with trilinear filtering, so the lamps' light spreads
// smoothly through a volume. Every lamp of the grid's reach is summed (not the eight nearest the camera, whose set changed
// as the camera moved a yard and a lamp's lit fog came and went with it), with the curve the client's surfaces are lit by
// (src/maplight/MapLights.hpp: 1 / (c + q d^2), 1 at attenuationStart, 1/16 at attenuationEnd) and the same colour (the
// file's times its intensity; MapLightIntensity and the day applied by the shader, maplight::ColourScale). A minimum
// radius so no lamp glares up close (RetailVolumeFogLightSoftness widens it), a window to 0 over the last quarter of the
// reach, the grid's size and cell are chosen values.

#pragma once

#include "fog/VolumeFogData.hpp"

#include <climits>
#include <cstdint>
#include <vector>

namespace wxl_modern_adt::fog
{
    struct LightGrid
    {
        static constexpr uint32_t kX = 48, kY = 48, kZ = 16;
        static constexpr float kCell = 8.0f;
        /// The texels hold the sum over this (A8R8G8B8: 0 to 2 a channel, past 2 clamped).
        static constexpr float kRange = 2.0f;

        int32_t cell[3] = {INT_MIN, INT_MIN, INT_MIN};  ///< the camera's cell it was built around
        float softness = -1.0f;
        uint32_t source = 0;                             ///< the lights' generation it was built from
        float origin[3] = {};                            ///< its world corner
        std::vector<uint32_t> texels;                    ///< A8R8G8B8, x fastest then y then z
        std::vector<float> sums;                         ///< the cells' sums (r, g, b), kept for a shifted build
        std::vector<float> spare;                        ///< the shifted build's other buffer (swapped with sums)
        std::vector<uint32_t> spareTexels;               ///< and the texels' (swapped with texels)
        bool shifted = false;                            ///< the last build moved the kept sums and summed the new cells only
        uint32_t version = 0;                            ///< raised at each build (the device uploads again)
        uint32_t lights = 0;                             ///< lamps summed into it
        float peak = 0.0f;                               ///< the largest channel sum, before kRange
    };

    /// The least distance a lamp is seen from (yards, a chosen value), so none glares where a sample falls on it.
    inline constexpr float kLampMinRadius = 1.5f;

    /// The distance a lamp of reach `end` is seen from at least: kLampMinRadius plus `softness` times half its reach.
    float LampMinRadius(float end, float softness);

    /// A lamp's level at `distance`: maplight's 1 / (c + q d^2) at sqrt(d^2 + r^2) (r LampMinRadius), times a window going to 0
    /// between 0.75 and 1 of attenuationEnd. Times the lamp's colour.
    float LampLevel(const PointLightDef& light, float distance, float softness);

    /// Builds the grid around `camera` when the camera's cell, the softness or the lights' generation changed; true when
    /// built. With `shift` (RetailVolumeFogGridShift), a camera that moved by fewer cells than the grid's size (same lights,
    /// same softness) keeps the sums of the cells both grids share and sums the new cells only: a cell's sum is made lamp by
    /// lamp in the list's order either way and its centre is the same world point (the grid is world-aligned), so the texels
    /// are those of a whole build to the bit (tests/VolumeFogTest.cpp checks it).
    bool BuildLightGrid(const std::vector<PointLightDef>& lights, uint32_t source, const float (&camera)[3], float softness, LightGrid& grid,
                        bool shift = false);
}
