// SPDX-License-Identifier: GPL-3.0-or-later
// The map's lights as the volumetric fog sees them: the lamps of the scene's wxl.maplight service (Lamps) summed into a coarse
// grid around the camera (a 48 x 48 x 16 volume texture of 8-yard cells, world-aligned), which the march samples with
// trilinear filtering, so the lamps' light spreads smoothly through a volume. Every lamp of the grid's reach is summed (not
// the eight nearest the camera, whose set changed as the camera moved a yard and a lamp's lit fog came and went with it), with
// the curve the lamp carries (1 / (c + l d + q d^2): the surfaces' curve) and its colour (the file's times its intensity; the
// day's scale, wxl.maplight ColourScale, applied by the shader). A minimum radius so no lamp glares up close
// (g_softness of fog/VolumeFog.cpp widens it), a window to 0 over the last quarter of the reach, the grid's size and cell are
// chosen values.

#pragma once

#include "wxl/abi/MapLight.h"

#include <climits>
#include <cstdint>
#include <span>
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
        uint32_t source = 0;                             ///< the lights' generation it was built from (wxl.maplight Generation)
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

    /// A lamp's level at `distance`: its 1 / (c + l d + q d^2) at sqrt(d^2 + r^2) (r LampMinRadius), times a window going to 0
    /// between 0.75 and 1 of its end. Times the lamp's colour.
    float LampLevel(const WXL_MapLightLamp& light, float distance, float softness);

    /// Whether BuildLightGrid around `camera` builds: the camera's cell, the softness or the lights' generation changed.
    bool LightGridStale(const LightGrid& grid, const float (&camera)[3], float softness, uint32_t source);

    /// The world box the grid built around `camera` covers (box[0..2] its least corner, box[3..5] its greatest): the box the
    /// lamps are asked for.
    void LightGridBox(const float (&camera)[3], float (&box)[6]);

    /// Builds the grid around `camera` when LightGridStale; true when built. `lamps` are those reaching LightGridBox, in the
    /// map's order (wxl.maplight Lamps). With `shift` (RetailVolumeFogGridShift), a camera that moved by fewer cells than the
    /// grid's size (same lights, same softness) keeps the sums of the cells both grids share and sums the new cells only: a
    /// cell's sum is made lamp by lamp in the list's order either way and its centre is the same world point (the grid is
    /// world-aligned), so the texels are those of a whole build to the bit (tests/VolumeFogTest.cpp checks it).
    bool BuildLightGrid(std::span<const WXL_MapLightLamp> lamps, uint32_t source, const float (&camera)[3], float softness, LightGrid& grid,
                        bool shift = false);
}
