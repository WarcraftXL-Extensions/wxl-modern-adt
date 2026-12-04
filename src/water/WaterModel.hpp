// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's formulas (procwaterabove, the newer client's pixel program for water seen from above), kept apart
// from the device so the tests hold them to numbers worked out from the disassembly. programs/RetailWater.hlsl computes
// the same, line for line; each function names the lines of the disassembly it follows (asm/pixel/procwaterabove/NNN.asm
// of the disassembled pixel shaders of the newer client). A number the disassembly reads from a constant whose source is
// not in it is marked "not confirmed", with what it stands for.

#pragma once

#include "wxl/abi/Light.h"

#include <cstdint>

namespace wxl_modern_adt::water
{
    struct Rgba
    {
        float r = 0, g = 0, b = 0, a = 0;
    };

    inline float Saturate(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

    /// The water colour's curve (045.asm l.171-175): sat(c.x + c.y t + c.z t^2 + c.w t^3), the four numbers cb1[11].
    /// cb1[11] = LiquidType.Coefficient: not confirmed (the shape is a cubic and the column holds four).
    float Cubic(const float (&c)[4], float t);

    /// The factor between the two water colours (045.asm l.176-177): curve * cb1[36].w + |0.1 * wave.y|.
    /// cb1[36].w: 1 (no column found for it; not confirmed).
    float ColourFactor(float curve, float scale, float waveY);

    /// The Fresnel term (045.asm l.156-158): f = 1 - sat(dot(-V, N)); the programs then use f^2.
    float Fresnel(float cosViewNormal);

    /// A raw depth of the scene's INTZ texture as yards along the view axis (wxl.scene's projection, SceneApi.h):
    /// d = (raw - zMin) / (zMax - zMin), z = projA / (d - projB).
    float LinearDepth(float raw, float zMin, float zMax, float projA, float projB);

    /// How far the refraction is pushed (045.asm l.182-184; 001.asm l.80-82): sat(thick / surface * 100 * (1.2 - f^2)),
    /// thick = scene depth - surface depth (l.73-75), both along the view axis.
    float RefractionStrength(float thick, float surfaceDepth, float fresnel);

    /// The refracted screen position (045.asm l.181, l.185-186): uv + N.xy * 0.1 * strength. The program keeps it only
    /// where the scene there is behind the surface (l.232-235), else reads straight below.
    void RefractedUv(float u, float v, float nx, float ny, float strength, float& outU, float& outV);

    /// The opacity of the water colour over the refraction (045.asm l.237-240): water.a * (1 - 0.1 f^2).
    float WaterOpacity(float waterAlpha, float fresnel);

    /// The weight of the reflection (045.asm l.187, l.241-242): 0.1 + 0.5 f^2.
    float ReflectionWeight(float fresnel);

    /// The softened shore (001.asm l.85, l.138-143, l.161-163): s = smoothstep(0, 1.2 (0.2 + 0.5 f^2), thick),
    /// alpha = sat(sat(-thick) (1 - s) + s).
    float ShoreAlpha(float thick, float fresnel);

    /// The specular term (045.asm l.243-255): (pow(sat(N.H), exponent) * fade + max(N.z - 0.8, 0)) * f^2; the program
    /// multiplies it by the specular colour (cb1[5].xyz) and cb1[39].w (1, not confirmed).
    float Specular(float nDotH, float exponent, float fade, float normalZ, float fresnel);

    /// The water depth under a pixel, in yards straight down: the view-axis thickness taken along the ray (|P| / |P.z|),
    /// then onto the vertical (|dot(P / |P|, up)|). Stands for the retail per-chunk depth map (t14.x, 045.asm l.66):
    /// Not confirmed: the 3.3.5 client has no such map; this is what one would hold.
    float VerticalDepth(float thick, float rayLength, float rayDepth, float cosUp);

    /// The curve's input: the vertical depth over the type's MaxDarkenDepth (LiquidType), else kDefaultDepthScale.
    /// A chosen value: the retail map's own scale is not in the programs.
    inline constexpr float kDefaultDepthScale = 10.0f;
    float DepthScale(float maxDarkenDepth);
    float DepthCoordinate(float verticalDepth, float depthScale);

    /// The waves of a water type, from its LiquidType.Float[] (the client's row, filled from LiquidType.db2). The
    /// programs see none of these columns: retail's CPU turns them into matrices and offsets (procwater vertex,
    /// cb1[17..24], cb1[29..33]; not confirmed). The 3.3.5 client's own water reads Float[0] as its texture's scale,
    /// Float[1] as its angle and Float[2] as its speed (CMaterialWater::Draw 0x008A5590: GetFloatParam 0, 1, 2), the
    /// column names are TextureTilesPerBlock for Float[0] and Rotation for Float[1]: those three are taken so. The others
    /// are not confirmed, read from the retail rows side by side (water 1, ocean 2, WMO water 13, puddle 941, ink 1141...):
    ///   Float[3] the second layer's scale, Float[5] its angle (90, 270, 180 where the first holds 0),
    ///   Float[4] the second octave (cb1[33].w * 32: 2.5 times Float[3] on most rows),
    ///   Float[6] the normal's strength (cb1[38].w: 1 rivers, 0.7 oceans, 0.5 puddles),
    ///   Float[7] the foam (cb1[36].y: 0 exactly on the rows without a foam texture, 941 and 1065),
    ///   Float[8] the second layer's speed, Float[10] the colour curve's scale (cb1[36].w: 0.05 on "Slow Water Transparent").
    /// Float[9] and Float[11] are not placed (told in the log).
    struct Waves
    {
        float scaleA = 1, angleA = 0, speedA = 1;
        float scaleB = 1, octave = 2.5f, angleB = 90;
        float normalScale = 1, foam = 0, speedB = 0.5f, colourScale = 1;
    };
    Waves WavesOf(const float (&floats)[18]);

    /// A layer's 2x2 texture matrix: scale times the rotation by `degrees` (row-major m00 m01 m10 m11).
    void LayerMatrix(float scale, float degrees, float (&m)[4]);

    /// A layer's scroll along its texture u (procwater vertex: uvA.x += cb1[33].y, uvB.x -= cb1[33].z), wrapped to one
    /// texture length: speed * seconds / 32. Not confirmed: the speed read as yards a second, the coordinates being yards / 32.
    float ScrollOffset(float speed, float seconds);

    /// The surface normal of the newer client's water without ripples (001.asm l.35-58): two taps of the normal map per
    /// octave, n1 = a.xy + b.xy - 1 and n2 = (c.xy + d.xy - 1) * 1.4, blended by k = min(dist * 0.001 + 0.2, 1) as
    /// n2 + k (2 n1 - n2), times cb1[38].w; (n, 1) normalised gives `bent` (its y also tints the colour, l.74), then
    /// (bent.xy * cb1[38].y, 1) normalised is the normal.
    struct SurfaceNormal
    {
        float bent[2];
        float normal[3];
    };
    SurfaceNormal NormalOf(const float (&n1)[2], const float (&n2)[2], float dist, float normalScale, float amplitude);

    /// The shore foam (001.asm l.85, l.138-150, l.156-158): s = sat(thick (1 - V.z) / (2.5 (0.2 + 0.5 f^2))), the weight
    /// (1 - smoothstep(s)) * cb1[36].y, times (1.1 - min(dist / 150, 1)) and the normal's z. V.z: the eye ray's world up
    /// component (negative looking down). The program adds it times the two foam taps (t7) to the colour (l.160).
    float FoamAmount(float thick, float viewUp, float fresnel, float foamWeight, float dist, float normalZ);

    // --- Surface liquids (procfel: LiquidMaterial 13; procswamp: LiquidMaterial 14) ---

    /// procfel's numbers from LiquidType.Float[] (all not confirmed: the programs see none of the columns): three (scale, angle,
    /// speed) triplets for the deep, shallow and glow layers (procfel vertex o2.xy, o2.zw, o4), then Float[9] the emissive
    /// share (cb1[12].x), Float[10] the push by the normal (cb1[12].w), Float[11] the glow by depth (cb1[13].z).
    struct FelParams
    {
        float layer[3][3] = {};
        float emissive = 0, distortion = 0, glow = 0;
    };
    FelParams FelOf(const float (&floats)[18]);

    /// The depth over which procfel goes from shallow to deep (its v5.y), in yards: a chosen value, the "1 - 6 Yards" of the type names.
    inline constexpr float kFelDepthYards = 6.0f;
    /// procswamp's depth coordinate: yards / 255, the MH2O depth byte (not confirmed).
    inline constexpr float kSwampDepthYards = 255.0f;

    /// procswamp's three blends (001.asm l.25-31): smoothsteps of d between cb1[27].x and .y (shallow to mid), .z and .w
    /// (mid to deep), .y and .z (the two results). cb1[27] = Float[0..3]: not confirmed (four rising depths on every swamp row).
    void SwampWeights(float d, const float (&edges)[4], float (&s)[3]);

    /// procfel's lit colour (001.asm l.39-44): lerp(colour * light, colour, cb1[12].x).
    float FelLit(float colour, float light, float emissive);

    /// procfel's glow (001.asm l.45-48): (a + b) * a.alpha * b.alpha * d * cb1[13].z.
    float FelGlow(float a, float b, float alphaA, float alphaB, float d, float glow);

    /// procswamp's opacity (001.asm l.63-64): max(alpha, 0.35) * cb1[32].x.
    float SwampOpacity(float alpha, float scale);

    /// The screen reflection's fade (045.asm l.205-213): max(0.75 - R.z^2, 0) / 0.75 by the reflected ray's height, times
    /// max(1 - x^4, 0) and sat(1 - y^4) by where its point (128 yards along it, l.197) lands on the screen.
    float ReflectionFade(float rayUp, float ndcX, float ndcY);

    /// The light's two water colours (cb1[32] shallow, cb1[33] deep) and the sky colour of the reflection (cb1[31],
    /// 001.asm l.106-107). Not confirmed: cb1[32]/[33] = LightData River/Ocean Close/Far colour with LightParams
    /// Water/Ocean Shallow/Deep alpha; cb1[31] = SkyFog colour.
    struct Colours
    {
        Rgba shallow, deep, sky;
    };
    Colours ColoursOf(const WXL_LightState& light, bool ocean);
}
