// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's fog, kept apart from the client and the device so the tests hold it to numbers worked out from the
// disassembly. shaders/RetailFog.hlsli computes the same thing, line for line.
//
// Sources (the disassembled pixel programs of the newer client, retail 12.1.7, one listing asm/pixel/<name>/NNN.asm each):
//   - the height fog: the loop over at most four fog records of 14 float4 in CB5 that every world program runs when the
//     volumetric fog is off (cb5[168].y == 0). Transcribed from asm/pixel/liquidfog/000.asm l.61-202 (the same loop is in
//     leyline, water, procwater, uber, terrain...). Each step below names its lines.
//   - the fog volumes: the liquid fog material's program, asm/pixel/liquidfog/004.asm l.40-71 (the permutation with the
//     scene's depth and the height fog; its vertex program asm/vertex/liquidfog/000.asm).
// What the shaders read from a register is certain; which DB2 column the newer client's CPU writes into that register is
// not in the shaders (the CPU code is not available): each such link is marked "not confirmed" or "chosen" with what supports it.

#pragma once

#include "wxl/abi/Light.h"

#include <cstdint>

namespace wxl_modern_adt::fog
{
    /// One fog record as the programs read it: f[k] = cb5[14 * index + k] (liquidfog/000.asm l.84, `imul r1.w, r1.w, 14`).
    struct FogRecord
    {
        float f[14][4] = {};
    };

    /// What the record is made from besides the light state.
    struct FogScene
    {
        float cameraZ = 0.0f;               ///< the camera's world height (yards)
        float sunDir[3] = {0.0f, 0.0f, 1.0f};  ///< towards the sun, world axes, unit
        float farClip = 1000.0f;            ///< the client's far clip (yards)
        /// The view's end ramp (ours, not retail's: the older client's fog end in spirit): the scene fades into the fog's
        /// colour from viewStart to viewEnd yards (along the ray), opaque past it; viewEnd 0: none. Every number is a chosen value.
        float viewStart = 0.0f, viewEnd = 0.0f;
        /// The colour the scene fades into there: the client's own fog colour (its sky's horizon, DayNight's sky colour 5), so
        /// what the far clip cuts meets a sky of its colour, as in the older client (a chosen value).
        float viewColour[3] = {};
        /// FogHeightCoefficients all 0 shape the height factor linearly (poly3 = x) instead of literally (poly3 = 0, which
        /// makes the height fog whole at every height, FogHeight and FogHeightScaler then unread). The reading is not confirmed: lightdata.db2 12.1.7
        /// holds 16844 of its 19935 rows with the four at 0 (the older rows, Field_10_0_0_44649_042 0), 6673 of them with a
        /// FogHeightScaler; every curve a row does give runs from about 0 at 0 to about 1 at 1, one of them the line itself
        /// (0.00294, 1.00372, 0, 0 on 178 rows). The scene's RetailFogLinearHeightCurve.
        bool linearHeightCurve = true;
    };

    /// FogDensity and FogHeightDensity are given per this many yards. Not confirmed: the programs take the exponent per yard as
    /// the register holds it (liquidfog/000.asm l.99-102, l.115-118: `mul s, cb5[+4].x`, `mul 1.442695`, `exp`, `rcp`), so the
    /// CPU hands them density times a unit no source gives; 0.001 (1000 / FogDensity yards) is the
    /// unit FogCalibration already uses (light/FogModel.cpp).
    inline constexpr float kDensityUnit = 0.001f;
    /// The end ramp's slope (liquidfog/000.asm l.122 `mul_sat r4.w, r4.w, l(1.428571)`): 1 / (1 - 0.3).
    inline constexpr float kEndRampSlope = 1.428571f;
    /// A distance standing for "none" (a FogEnd of 0, an EndFogColorDistance of 0): divides to 0 in the programs.
    inline constexpr float kNoDistance = 1.0e30f;

    /// Why each register holds what it holds, for the log.
    struct RecordNotes
    {
        bool endGiven = false;        ///< FogEnd > 0: the end ramp is on
        bool endColourGiven = false;  ///< EndFogColorDistance > 0: the colour runs toward EndFogColor
        bool sunGiven = false;        ///< SunFogColor not black and SunFogAngle < 1: the sun fog is on
        bool heightCurveLinear = false;  ///< FogHeightCoefficients all 0, read as the line (FogScene::linearHeightCurve)
    };

    /// The record of a light state (the newer client's DB2 columns, through wxl.light), with weight 1. Every register's
    /// column is listed in RetailFogModel.cpp with its source, or marked as not confirmed or chosen.
    FogRecord RecordOf(const WXL_LightState& s, const FogScene& scene, RecordNotes* notes = nullptr);

    /// What one record does to a point: the share of the surface left (T), the fog's colour, the height factor.
    struct FogSample
    {
        float t = 1.0f;
        float colour[3] = {};
        float height = 0.0f;  ///< ht, 0 the main fog, 1 the height fog
    };

    /// The view's end ramp at `len` yards: 1 before f[7].y, 0 from f[7].y + 1 / f[7].z on, a smoothstep between (f[7].z 0: 1).
    float ViewRamp(const FogRecord& m, float len);

    /// The height fog at `rel` (the point minus the camera, world axes, yards): liquidfog/000.asm l.61-202, one record, then
    /// the view's end ramp (ours).
    FogSample Evaluate(const FogRecord& m, const float (&rel)[3]);

    /// The distance along the ground at the camera's height past which less than `left` of the scene is left (Evaluate's
    /// T, the height factor included), at most `farClip`: where the fog is all but opaque, for the levels of detail to hide
    /// their changes in. What share counts as opaque is a chosen value (the pass uses 5%).
    float OpaqueDistance(const FogRecord& m, float left, float farClip);

    /// The colour the programs output: lerp(fog colour, surface, T) (l.198-199), times the record's weight f[12].w (l.200).
    void Apply(const FogRecord& m, const FogSample& s, const float (&surface)[3], float (&out)[3]);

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
