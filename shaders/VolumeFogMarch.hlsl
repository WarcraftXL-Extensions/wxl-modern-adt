// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fogs of a map (<map>_fogs.wdt), marched at half the screen's size (src/fog/VolumeFog.cpp): for each pixel the
// ray to the scene's depth (wxl.scene's INTZ, the nearest of the four full-size pixels the half-size one covers, so a volume
// does not leak over the edge of what stands in front of it) crosses at most six ellipsoids (the boxes' inscribed ones,
// their density fading to 0 toward their surface); each crossing is sampled in Steps steps (jittered over the pixels), the
// density a 3D noise modulates, lit by the light's ambient and direct colours and the map's placed point lights
// (<map>_lgt.wdt) summed into a coarse grid around the camera (fog/VolumeLightGrid.hpp: the surfaces' curve and colour,
// read with trilinear filtering), the light held under 1 a channel as the client holds a vertex's. Written as (light
// scattered toward the camera, transmittance): the composite (VolumeFogComposite.hlsl) lays it over the scene. Not the newer
// client's own volumetric fog (a froxel volume its compute shaders fill, not disassembled here): a
// ray march of the same data, every number a chosen value where fog/VolumeFogData.hpp, VolumeLightGrid.hpp or VolumeFog.cpp says so.
// Compiled to vs_3_0 and ps_3_0.
//
// Pixel rows: c0-c13 the height fog record (RetailFog.hlsli: the light in front of a volume is fogged by it); c14 the depth
// range and projection, c15 (xScale, yScale, 1 / full width, 1 / full height), c16 the world's viewport, c17-c19 view to
// world axes (as RetailFog.hlsl); c20 (steps, 1 / steps, the farthest yards marched over the sky, the edge noise's share);
// c21 the ambient colour and the phase's g; c22 the direct colour; c23 the way to the sun, w the debug view (0 none, 1 the
// density in white, 2 the light's colours alone, 3 the lamps alone); c24 + 6 i, the volumes (below); c60 the lamps' grid's
// corner minus the camera, w their scale (the map lights' colour scale, the day; 0 none); c61 1 / the grid's extent, w what a
// texel's 1 stands for; c76 (lamps in the grid, volumes, 0, the yards the top fades over). Samplers: 0 the depth (point),
// 1 the noise, 2 the lamps' grid (linear, clamped).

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

#include "RetailFog.hlsli"

float4 DepthRange : register(c14);
float4 Lens : register(c15);
float4 Window : register(c16);
float4 ToWorld[3] : register(c17);
float4 March : register(c20);
float4 Ambient : register(c21);
float4 Direct : register(c22);
float4 SunWay : register(c23);
// Per volume: [0] the centre minus the camera, w its density (times its fades; 0: none); [1]-[3] its axes over its half
// sizes (world to the unit sphere's space), w the noise's share, the height falloff (yards), the soft share of the radius;
// [4] its colour, w its half
// height; [5] the noise's offset (tiles), w the noise's tiles a yard.
float4 Volume[36] : register(c24);
float4 LampGridAt : register(c60);
float4 LampGridSize : register(c61);
float4 Counts : register(c76);

sampler2D Depth : register(s0);
sampler3D Noise : register(s1);
sampler3D Lamps : register(s2);

/// Henyey-Greenstein's phase times 4 pi (1 for g = 0): how much light turns toward the camera.
float Phase(float cosine, float g)
{
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * cosine, 1.0e-4), 1.5);
}

float4 main(float2 vpos : VPOS) : COLOR0
{
    // The direction through the centre of this half-size pixel; the scene's depth the nearest of the four it covers.
    float2 uv = (vpos * 2.0 + 1.0) * Lens.zw;
    float raw = tex2Dlod(Depth, float4((vpos * 2.0 + float2(0.5, 0.5)) * Lens.zw, 0, 0)).r;
    raw = min(raw, tex2Dlod(Depth, float4((vpos * 2.0 + float2(1.5, 0.5)) * Lens.zw, 0, 0)).r);
    raw = min(raw, tex2Dlod(Depth, float4((vpos * 2.0 + float2(0.5, 1.5)) * Lens.zw, 0, 0)).r);
    raw = min(raw, tex2Dlod(Depth, float4((vpos * 2.0 + float2(1.5, 1.5)) * Lens.zw, 0, 0)).r);
    float d = (raw - DepthRange.x) * DepthRange.y;
    float2 w = (uv - Window.xy) * Window.zw;
    float3 ray = float3((w.x * 2.0 - 1.0) / Lens.x, (1.0 - w.y * 2.0) / Lens.y, 1.0);
    float3 dirWorld = ray.x * ToWorld[0].xyz + ray.y * ToWorld[1].xyz + ray.z * ToWorld[2].xyz;
    float perZ = length(dirWorld);
    float3 dir = dirWorld / perZ;
    // How far the scene is along the ray (the sky: as far as March.z).
    float sceneZ = d < 0.99999 ? DepthRange.z / (d - DepthRange.w) : 1.0e6;
    float limit = min(sceneZ * perZ, March.z);

    // The first step's place in its stride: an R2 sequence over the pixels (no pattern of rows or columns).
    float jitter = frac(dot(vpos, float2(0.7548777, 0.5698403)));
    float debug = SunWay.w;

    // The height fog between the camera and each sample: along this ray as exp(-kappa t), kappa from the record at one
    // distance short of the view's end ramp (at most 500 yards), times that ramp. Fogging a volume's light by the record at
    // its segment's middle (as before) dimmed a lamp-lit stretch near the camera by the fog 150 yards on as soon as the ray
    // passed a building: a sharp step along every silhouette, the "wall" (the exponential between is a chosen value).
    float rampAt = FogRecord[7].z > 0.0 ? FogRecord[7].y : limit;
    float atFog = clamp(min(limit, rampAt), 1.0, 500.0);
    float fogAt;
    float3 fogAtColour;
    RetailFog(dir * atFog, fogAt, fogAtColour);
    float kappa = -log(max(fogAt, 1.0e-4)) / atFog;

    float3 light = 0;
    float transmittance = 1.0;
    // No break or continue inside the unrolled loops (fxc's ps_3_0 dropped the accumulation after them): conditions only.
    [unroll] for (int v = 0; v < 6; ++v)
    {
        float4 v0 = Volume[v * 6 + 0], v1 = Volume[v * 6 + 1], v2 = Volume[v * 6 + 2], v3 = Volume[v * 6 + 3];
        float4 v4 = Volume[v * 6 + 4], v5 = Volume[v * 6 + 5];
        // The ray in the unit sphere's space (the camera at the origin of the camera-relative frame): |o + dl t| = 1.
        float3 o = float3(dot(-v0.xyz, v1.xyz), dot(-v0.xyz, v2.xyz), dot(-v0.xyz, v3.xyz));
        float3 dl = float3(dot(dir, v1.xyz), dot(dir, v2.xyz), dot(dir, v3.xyz));
        float qa = max(dot(dl, dl), 1.0e-12), qb = dot(o, dl), qc = dot(o, o) - 1.0;
        float disc = qb * qb - qa * qc;
        float root = sqrt(max(disc, 0.0));
        float enter = max((-qb - root) / qa, 0.0);
        float leave = min((-qb + root) / qa, limit);
        if (v < (int)Counts.y && v0.w > 0.0 && disc > 0.0 && leave > enter)
        {
            // The steps closer near the entry (t = enter + L u^2, u = (k + jitter) / steps; a chosen value): the lamps and the fog near
            // the camera sampled finely, a long ray's far end coarsely.
            float span = leave - enter;
            float3 seg = 0;
            float segT = 1.0;
            [loop] for (int k = 0; k < (int)March.x; ++k)
            {
                float u = (k + jitter) * March.y;
                float t = enter + span * u * u;
                float step = span * (2.0 * k + 1.0) * March.y * March.y;
                float3 p = dir * t;
                float3 local = o + dl * t;
                // A coarse noise (a quarter of the fine one's frequency, centred on 0) that moves the surface, so the limit is
                // no straight line (a chosen value: March.w the share, RetailVolumeFogEdgeNoise).
                float coarse = tex3Dlod(Noise, float4(p * (0.25 * v5.w) + v5.zxy * 0.5, 0)).r - 0.5;
                // The soft surface: the density falls from the inner (1 - v3.w) of the radius to 0 at the surface
                // (a chosen value: an ellipsoid inscribed in the box, its soft share from radius[2]).
                float radius = length(local) + coarse * March.w * v3.w;
                float shape = 1.0 - smoothstep(1.0 - v3.w, 1.0, radius);
                // The top: the density fades to 0 over Counts.w yards below the ellipsoid's top above this point (a chosen value:
                // RetailVolumeFogTopFade; a flat top seen edge on drew a sharp line across the screen).
                float below = (sqrt(saturate(1.0 - dot(local.xy, local.xy))) - local.z) * v4.w + coarse * March.w * Counts.w;
                float top = Counts.w > 0.0 ? smoothstep(0.0, Counts.w, below) : 1.0;
                // The height falloff: halved every v2.w yards above the volume's floor (a chosen value: intensity[2]).
                float above = (local.z + 1.0) * v4.w;
                float height = v2.w > 0.0 ? exp2(-above / v2.w) : 1.0;
                // The noise (a chosen value: intensity[1] its share), scrolled by the volume's periods.
                float n = tex3Dlod(Noise, float4(p * v5.w + v5.xyz, 0)).r;
                float density = v0.w * shape * top * height * lerp(1.0, n * 2.0, v1.w);
                float stepT = exp(-density * step);
                // The lamps: the grid around the camera, faded out over the outer quarter of each half of it (a chosen value).
                float3 g = (p - LampGridAt.xyz) * LampGridSize.xyz;
                float3 e = abs(g * 2.0 - 1.0);
                float3 inGrid = 1.0 - smoothstep(0.75, 1.0, e);
                float3 lamps = tex3Dlod(Lamps, float4(g, 0)).rgb * (LampGridSize.w * LampGridAt.w * inGrid.x * inGrid.y * inGrid.z);
                float3 sky = Ambient.rgb + Direct.rgb * Phase(dot(dir, SunWay.xyz), Ambient.w);
                // Held under 1 a channel, as the client holds a vertex's sum of its lights.
                float3 lit = min(debug == 2.0 ? sky : debug == 3.0 ? lamps : sky + lamps, 1.0);
                float3 albedo = debug == 1.0 ? 1.0 : v4.rgb;
                lit = debug == 1.0 ? 1.0 : lit;
                float vx = saturate((t - FogRecord[7].y) * FogRecord[7].z);
                float fogHere = exp(-kappa * t) * (FogRecord[7].z > 0.0 ? 1.0 - vx * vx * (3.0 - 2.0 * vx) : 1.0);
                seg += segT * albedo * lit * (1.0 - stepT) * fogHere;
                segT *= stepT;
            }
            light += transmittance * seg;
            transmittance *= segT;
        }
    }
    // NaN or inf (a degenerate crossing, a row gone wrong) leaves the scene as it is.
    bool sane = transmittance >= 0.0 && transmittance <= 1.0 && dot(light, light) >= 0.0 && dot(light, light) < 1.0e6;
    return sane ? float4(light, transmittance) : float4(0.0, 0.0, 0.0, 1.0);
}

#endif
