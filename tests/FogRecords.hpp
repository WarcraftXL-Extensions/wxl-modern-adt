// SPDX-License-Identifier: GPL-3.0-or-later
// Records as wxl.scene.fog publishes them (WXL_SceneFogState::record), for the tests of the drawing: the registers named as the
// height fog's programs read them (fog/RetailFogPixel.hpp Evaluate), each set to what the scene writes from a light state.
// The scene's own tests hold how a light state becomes these registers; here they are given.

#pragma once

#include "fog/RetailFogPixel.hpp"

namespace test
{
    /// The registers of one record. Every member at its default: a light with no fog (T = 1 everywhere), the sun straight up,
    /// a far clip of 1000 yards, no view end.
    struct Registers
    {
        float start = 0.0f;              ///< f[0].x: where the fog starts (yards)
        float end = 0.0f;                ///< f[0].y: where the end ramp reaches 0 (yards); 0: no end ramp
        float density = 0.0f;            ///< f[0].z: the main fog's density, a yard
        float startOffset = 0.0f;        ///< f[0].w and f[13].w: more yards before the fog, and before its colour runs
        float plane = 0.0f;              ///< f[2].w: the camera's height over the height fog's plane (yards)
        float sky[3] = {};               ///< f[3].xyz: the main fog's near colour
        float heightScaler = 0.0f;       ///< f[3].w: how fast the height factor falls with the height over the plane
        float heightDensity = 0.0f;      ///< f[4].x: the height fog's density, a yard
        float farColour[3] = {};         ///< f[4].yzw: the main fog's far colour
        float sunAngle = 0.0f;           ///< f[5].x: the cosine past which the sun fog starts (0 with no sun fog)
        float sunColour[3] = {};         ///< f[5].yzw
        float height[3] = {};            ///< f[6].xyz: the height fog's near colour
        float colourDistance = 0.0f;     ///< f[6].w: the yards over which the colours run near to far; 0: the near colours only
        float sunStrength = 0.0f;        ///< f[7].x: the sun fog's weight
        float viewStart = 0.0f, viewEnd = 0.0f;  ///< f[7].yz: the view's end ramp (viewEnd 0: none)
        float viewColour[3] = {};        ///< f[1].yzw while the view's end ramp is on
        float sunDir[3] = {0.0f, 0.0f, 1.0f};    ///< f[8].xyz: toward the sun
        float curve[4] = {0.0f, 0.0f, 1.0f, 0.0f};  ///< f[9]: the height factor's cubic, x^3 first (default the line)
        float farClip = 1000.0f;         ///< f[12].x
        float farHeight[3] = {};         ///< f[13].xyz: the height fog's far colour
    };

    /// "None" for a distance (the scene's: divides to 0 in the programs).
    inline constexpr float kNone = 1.0e30f;

    inline wxl_modern_adt::fog::FogRecord RecordOf(const Registers& r)
    {
        wxl_modern_adt::fog::FogRecord m;
        float(&f)[14][4] = m.f;
        const bool view = r.viewEnd > r.viewStart && r.viewEnd > 0.0f;
        f[0][0] = r.start, f[0][1] = r.end > 0.0f ? r.end : kNone, f[0][2] = r.density, f[0][3] = r.startOffset;
        f[1][0] = 0.0f;
        f[1][1] = view ? r.viewColour[0] : kNone, f[1][2] = view ? r.viewColour[1] : 1.0f, f[1][3] = view ? r.viewColour[2] : 1.0f;
        f[2][0] = 0.0f, f[2][1] = 0.0f, f[2][2] = 1.0f, f[2][3] = r.plane;
        f[3][0] = r.sky[0], f[3][1] = r.sky[1], f[3][2] = r.sky[2], f[3][3] = r.heightScaler;
        f[4][0] = r.heightDensity, f[4][1] = r.farColour[0], f[4][2] = r.farColour[1], f[4][3] = r.farColour[2];
        f[5][0] = r.sunAngle, f[5][1] = r.sunColour[0], f[5][2] = r.sunColour[1], f[5][3] = r.sunColour[2];
        f[6][0] = r.height[0], f[6][1] = r.height[1], f[6][2] = r.height[2], f[6][3] = r.colourDistance > 0.0f ? r.colourDistance : kNone;
        f[7][0] = r.sunStrength, f[7][1] = view ? r.viewStart : 0.0f, f[7][2] = view ? 1.0f / (r.viewEnd - r.viewStart) : 0.0f, f[7][3] = 0.0f;
        f[8][0] = r.sunDir[0], f[8][1] = r.sunDir[1], f[8][2] = r.sunDir[2], f[8][3] = 0.0f;
        for (int i = 0; i < 4; ++i)
            f[9][i] = r.curve[i];
        f[12][0] = r.farClip, f[12][1] = 0.0f, f[12][2] = 1.0f, f[12][3] = 1.0f;
        f[13][0] = r.farHeight[0], f[13][1] = r.farHeight[1], f[13][2] = r.farHeight[2], f[13][3] = r.startOffset;
        return m;
    }

    /// The record of a light with no fog: T = 1 everywhere.
    inline wxl_modern_adt::fog::FogRecord ClearRecord() { return RecordOf(Registers{}); }
}
