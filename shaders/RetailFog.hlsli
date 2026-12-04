// SPDX-License-Identifier: GPL-3.0-or-later
// The newer client's height fog, one record, as src/fog/RetailFogPixel.hpp computes it (the tests hold that file to the
// disassembly): the loop of asm/pixel/liquidfog/000.asm l.61-202 (the disassembled liquid fog pixel program), the same in every world program.
// The record is the 14 rows f[0..13] of CB5 the programs read, in c0-c13 of the including program, as wxl.scene.fog publishes it;
// which LightData column fills each row is the scene extension's (a chosen reading where no source gives it).

// A native program (shaders/native/fog.hlsl) declares the record itself (a static array filled from its parameter block)
// before it includes this file; the Direct3D 9 programs take it from c0-c13.
#ifndef RETAIL_FOG_RECORD_DECLARED
float4 FogRecord[14] : register(c0);
#endif

float FogPoly(float4 c, float x) { return ((c.x * x + c.y) * x + c.z) * x + c.w; }

/// The share of the surface left (t) and the fog's colour at `rel`, the point minus the camera in world axes (yards).
void RetailFog(float3 rel, out float t, out float3 colour)
{
    // l.65-66, l.72-75: the length, the unit ray, the height above the camera (up is world z, cb5[173]).
    float len = length(rel);
    float3 dir = rel / max(len, 1.0e-6);
    float h = rel.z;

    // l.87-95: the ray's height taken toward the camera's level by up to f[8].w.
    float cap = FogRecord[8].w;
    float lift = h > 0.0 ? min(h, max(0.0, cap)) : min(max(h, -cap), 0.0);
    float d = length(float3(rel.xy, rel.z - lift));
    // l.96-102: past the start, the height exponential.
    float s = max(d - FogRecord[0].w - FogRecord[0].x, 0.0);
    float th = exp(-s * FogRecord[4].x);
    // l.103-113: the height factor.
    float x = 1.0 - saturate((dot(FogRecord[2].xyz, rel) + FogRecord[2].w) * FogRecord[3].w);
    float ht = 1.0 - saturate(FogPoly(FogRecord[9], x));
    // l.114-123: the main exponential, the mix, the end ramp.
    float tm = exp(-s * FogRecord[0].z);
    float tt = lerp(tm, th, ht);
    tt = min(tt, saturate((1.0 - d / FogRecord[0].y) * 1.428571));
    // l.124-167: the end fog.
    float u = saturate((d - FogRecord[12].y) / (FogRecord[12].x - FogRecord[12].y));
    float w = saturate(d / FogRecord[12].x);
    float e = lerp(1.0 - saturate(FogPoly(FogRecord[10], u)), 1.0 - saturate(FogPoly(FogRecord[11], u)), ht);
    float w0 = saturate(FogRecord[0].y / FogRecord[12].x) - 0.3;
    float p0 = lerp(saturate(FogPoly(FogRecord[10], w0)), saturate(FogPoly(FogRecord[11], w0)), ht);
    float k = saturate((w - w0) * 3.333333);
    float te = min(lerp(e, saturate(1.0 - lerp(p0, 1.0, k)), k), e);
    t = lerp(te, tt, FogRecord[12].z);
    float retailT = t;

    // l.178-185: the colour by distance, main and height, mixed by ht.
    float c = saturate((len - FogRecord[13].w) / FogRecord[6].w);
    float3 heightColour = lerp(FogRecord[6].xyz, FogRecord[13].xyz, c);
    float3 mainColour = lerp(FogRecord[3].xyz, FogRecord[4].yzw, c * c * c);
    colour = lerp(mainColour, heightColour, ht);
    // l.186-197: the sun fog.
    float sd = saturate(saturate(dot(dir, FogRecord[8].xyz)) - FogRecord[5].x);
    if (sd > 0.0)
    {
        sd = sd / (1.0 - FogRecord[5].x);
        colour = lerp(colour, FogRecord[5].yzw, FogRecord[7].x * sd * sd * sd);
    }
    // Ours, not retail's (f[7].yz and f[1].yzw, which its loop does not read here): the view's end ramp, a smoothstep from
    // f[7].y over 1 / f[7].z yards along the ray to opaque, into f[1].yzw over the retail fog: lerp(view colour,
    // lerp(colour, surface, t), v) (RetailFogPixel.hpp Evaluate).
    if (FogRecord[7].z > 0.0)
    {
        float vx = saturate((len - FogRecord[7].y) * FogRecord[7].z);
        float v = 1.0 - vx * vx * (3.0 - 2.0 * vx);
        t = retailT * v;
        colour = t < 1.0 ? (FogRecord[1].yzw * (1.0 - v) + colour * (1.0 - retailT) * v) / max(1.0 - t, 1.0e-6) : colour;
    }
}

/// lerp(fog colour, surface, t) times the record's weight (l.198-200).
float3 RetailFogApply(float3 rel, float3 surface)
{
    float t;
    float3 colour;
    RetailFog(rel, t, colour);
    return lerp(colour, surface, t) * FogRecord[12].w;
}
