// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fogs (VolumeFogMarch.hlsl, half the screen's size) laid over the scene at its full size: the four half-size
// pixels around each one, weighted by where they lie and by how near their depth is to its own (a joint bilateral
// upsampling, so a volume's light does not spill over the edge of what stands in front of it), written as (light,
// transmittance) and blended ONE / SRCALPHA: scene * T + light. Compiled to vs_3_0 and ps_3_0.
//
// Pixel rows: c0 (1 / half width, 1 / half height, half width, half height); c1 (zMin, 1 / (zMax - zMin), projA, projB);
// c2 (1 / full width, 1 / full height, 0, 0). Samplers: 0 the march's target (point), 1 the depth (point).

#if VERTEX

struct VsIn
{
    float2 position : POSITION;
};

float4 main(VsIn i) : POSITION
{
    return float4(i.position, 0.0, 1.0);
}

#else

float4 Half : register(c0);
float4 DepthRange : register(c1);
float4 Full : register(c2);

sampler2D Marched : register(s0);
sampler2D Depth : register(s1);

float Linear(float2 uv)
{
    float d = (tex2Dlod(Depth, float4(uv, 0, 0)).r - DepthRange.x) * DepthRange.y;
    return d < 0.99999 ? DepthRange.z / (d - DepthRange.w) : 1.0e6;
}

float4 main(float2 vpos : VPOS) : COLOR0
{
    float z = Linear((vpos + 0.5) * Full.xy);
    // The half-size pixel grid around this pixel: the marched one at half-size pixel h stood for full-size pixel 2h + 1.
    float2 h = (vpos + 0.5) * 0.5 - 0.5;
    float2 base = floor(h);
    float2 f = h - base;
    float4 sum = 0;
    float weight = 0;
    float4 nearest = 0;
    float nearestGap = 1.0e9;
    [unroll] for (int k = 0; k < 4; ++k)
    {
        float2 o = float2(fmod((float)k, 2.0), floor((float)k * 0.5));
        float2 cell = clamp(base + o, 0.0, Half.zw - 1.0);
        float4 m = tex2Dlod(Marched, float4((cell + 0.5) * Half.xy, 0, 0));
        // The depth the march stopped at for that half-size pixel: the nearest of the four full-size ones it covers (as
        // VolumeFogMarch.hlsl reads it). One of the four alone (as before) let a pixel of the far scene beside a building take
        // a march the building had stopped, and the reverse: a ragged seam along every silhouette.
        float2 c0 = cell * 2.0 + 0.5;
        float zi = min(min(Linear(c0 * Full.xy), Linear((c0 + float2(1.0, 0.0)) * Full.xy)),
                       min(Linear((c0 + float2(0.0, 1.0)) * Full.xy), Linear((c0 + float2(1.0, 1.0)) * Full.xy)));
        float gap = abs(zi - z) / max(z, 1.0);
        float bilinear = (o.x > 0.5 ? f.x : 1.0 - f.x) * (o.y > 0.5 ? f.y : 1.0 - f.y);
        float w = bilinear / (gap * 20.0 + 1.0e-3);
        sum += m * w;
        weight += w;
        if (gap < nearestGap)
        {
            nearestGap = gap;
            nearest = m;
        }
    }
    // When every neighbour stands at another depth (a thin edge), the nearest in depth alone.
    float4 result = weight > 1.0e-4 ? sum / weight : nearest;
    return float4(result.rgb, saturate(result.a));
}

#endif
