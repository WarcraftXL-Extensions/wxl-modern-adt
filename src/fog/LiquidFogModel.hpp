// SPDX-License-Identifier: GPL-3.0-or-later
// The liquid fog volumes of the newer client, kept apart from the client and the device so the tests hold them to numbers
// worked out from the disassembly: the liquid fog material's pixel program, asm/pixel/liquidfog/004.asm l.40-71 (the
// permutation with the scene's depth and the height fog; its vertex program asm/vertex/liquidfog/000.asm), and a volume's
// surface laid as the client lays a liquid. What the program reads from a register is certain; which LiquidType column the
// newer client's CPU writes into that register is not in the program: each such link is marked "not confirmed".

#pragma once

#include <cstdint>

namespace wxl_modern_adt::fog
{
    // --- Fog volumes (the liquid fog material, LiquidMaterial 10, flag 2 "visual only") ---

    /// A fog volume type's numbers, from its LiquidType row (the client's table, filled from LiquidType.db2).
    struct VolumeParams
    {
        float colour[3] = {};       ///< cb1[18].xyz * cb1[18].w (004.asm l.71): Color[0] as ARGB, its alpha multiplied in
        float density = 0.0f;       ///< cb1[17].y (l.55): Float[1]
        float falloff = 0.0f;       ///< cb1[17].x (l.56): Float[0]
        float scaleA = 1.0f, angleA = 0.0f, speedA = 0.0f;   ///< the noise's first layer (t1 at v2.xy)
        float scaleB = 1.0f, angleB = 0.0f, speedB = 0.0f;   ///< its second layer (t1 at v2.zw)
    };

    /// The numbers of a fog type's row. Not confirmed throughout (the programs see none of the columns), read side by side from the
    /// 51 rows of LiquidMaterial 10: Color[0] the only colour set (cb1[18]); Float[1] (0.02 to 1 on most rows) the density the
    /// noise scales (cb1[17].y); Float[0] (0.0001 to 0.1) the falloff with distance (cb1[17].x); Float[3] and Float[4] the
    /// two layers' scales in liquid cells (0.5 and 0.1 on most rows, where a water row holds its second scale and octave),
    /// Float[5] the second layer's angle in degrees (90, 24, 45... where a water row holds its second angle), Float[9] and
    /// Float[10] the layers' speeds in texture lengths a second (0.02 on most rows, where water rows hold 0.2 and 0.7).
    VolumeParams VolumeOf(const float (&floats)[18], uint32_t colourArgb);

    /// The noise of the two layers (004.asm l.40-41, l.54): sat(a * b + b), a and b the alpha of t1 (density.blp).
    float VolumeNoise(float a, float b);

    /// The volume's opacity (004.asm l.42-70): the view-axis thickness between the surface and the scene behind it
    /// (`thick = scene - surface`), k = exp(-cb1[16].z * falloff) times it; looking up through the surface (the ray's up
    /// component times the thickness above 0.01) it is held under 2 * noise; alpha = 1 - min(exp(-x * noise * density), 1).
    /// `viewUp` is the up component of the unit eye ray.
    float VolumeAlpha(float noise, float thick, float viewUp, float distanceFactor, float density);

    /// cb1[16].z's factor, exp(-cb1[16].z * falloff). Not confirmed: cb1[16].z is read as the camera's distance to the volume (a
    /// constant of the draw that divides out with distance), the rows' Float[0] being tiny enough that near pools are whole.
    float DistanceFactor(float distance, float falloff);

    // --- A fog volume's surface: a liquid instance's grid, as CChunkLiquid::CreateVertXY (0x007CDF80) lays it ---

    /// One liquid cell is a chunk's eighth: 33.333332 / 8 yards (CreateVertXY's step).
    inline constexpr float kCellYards = 33.333332f * 0.125f;

    struct VolumeVertex
    {
        float x, y, z;  ///< world position (yards)
        float gu, gv;   ///< the grid position in cells, x then y of the instance (for the noise's layers)
    };

    /// The instance's surface: its rectangle (x offset, y offset, width, height in cells) in a chunk whose top-left world
    /// corner is (left, top); heights per vertex ((width + 1) * (height + 1), row by row of y) or null for a flat one at
    /// `flat`; `exists` the width * height bits of its cells (null: all). The vertices go to `out` (6 per cell, two triangles),
    /// at most `room`; returns how many. As CreateVertXY: vertex (row r, column c) of the instance lies at
    /// x = left - (r + y offset) * kCellYards, y = top - (c + x offset) * kCellYards, z = its height.
    uint32_t BuildSurface(float left, float top, uint8_t xOffset, uint8_t yOffset, uint8_t width, uint8_t height, const float* heights,
                          float flat, const uint8_t* exists, VolumeVertex* out, uint32_t room);
}
