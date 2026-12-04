// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog's froxels (shaders/native/volumetric.hlsli): each froxel's density and the light it scatters toward
// the eye, at a point moved along its slice by the frame's jitter, blended with the frame before's (the same point in the
// frame before's froxels) so that the jitter averages over the frames.
//
// Sources: the frontier's wall (fog/FogWallShape.hpp, the Direct3D 9 wall's density: a smoothstep of the signed distance
// times the height's), eroded by the noise when the noise strength is above 0 (0: the plain wall, the Direct3D 9 one's
// look). Every number is a chosen value (not taken from the client's data). Then the other sources (SourceMedia), their media added: the map's
// volumetric fogs of _fogs.wdt as retail's material injection program fills its froxels with one (12.1.7 compute
// volumefogmaterialinjection 000.asm a box, 004.asm an ellipsoid, 001/005 the noise: the shape's edge, the fades by view
// depth, the phase; sourced), and its liquid fog volumes (liquidfog 004.asm's opacity read as a density under the
// surface). Which VFOG or LiquidType field fills which register: a chosen value, not confirmed (src/fog/VolumeFogData.hpp NativeVfog).
//
// Light: the fog's colour is the height fog's at the point (RetailFog.hlsli on this frame's record, as the Direct3D 9
// wall takes it), lit by the sun through the fog toward it (two samples of the density on the way: the forms' shading)
// with a Henyey-Greenstein phase, and by itself as the ambient; light strength 0: the colour as it is.
//
// Inputs: 0 the media of this frame (volume 2 or 3, by address), 1 the noise (volume 1, linear wrap), 2 the media of the
// frame before (volume 3 or 2, by address, read filtered: LoadVolume). Groups: ceil(fx / 8) x ceil(fy / 8) x fz of 8 x 8 x 1.

#include "volumetric.hlsli"

static float4 s_band, s_height, s_wind, s_counts;
static float s_seconds, s_heightWave, s_scatter;

/// This frame's height fog record (rows 0-13), loaded the first time a froxel needs it.
static bool s_record = false;
void NeedRecord()
{
    if (!s_record) {
        s_record = true;
        LoadRecord();
    }
}

/// The phase of retail's material injection (volumefogmaterialinjection 000.asm l.128-139): ((1 - g) / sqrt(1 + g^2 - 2 g c))^3.
float RetailPhase(float c, float g)
{
    return pow((1.0 - g) / sqrt(max(1.0 + g * g - 2.0 * g * c, 1.0e-4)), 3.0);
}

/// The forms of a VFOG's noise layer (the wall's billows: the gradient noise eroded by the coarse Worley noise); a chosen form.
float Billows(uint slot, float3 q)
{
    const float4 a = SampleVolume(slot, q);
    return saturate(a.r * 0.75 + a.g * 0.45 - 0.2);
}

float Noise(float3 p, uint slot, float dist)
{
    // Yards to the noise's tiles, moved by the wind.
    const float3 moved = p + s_wind.xyz * s_seconds;
    const float3 q = moved / s_height.w;
    const float4 a = SampleVolume(slot, q);
    // Billows: the gradient noise eroded by the coarse Worley noise; then wisps from the finer ones, faded out at long
    // distance where froxel slices are 30-70 yards deep so distant wall clouds never shimmer.
    float base = saturate(a.r * 0.75 + a.g * 0.45 - 0.2);
    // Second rotated macro octave (37 deg, x2.7 scale): breaks periodic tiling stripes when the lowered cloud sea
    // stretches across the horizon.
    const float storyShare = saturate(max(s_scatter, s_heightWave));
    if (storyShare > 0.0) {
        const float2 rot = float2(moved.x * 0.7986355 - moved.y * 0.6018150, moved.x * 0.6018150 + moved.y * 0.7986355);
        const float3 qMacro = float3(rot, moved.z * 0.6) / (s_height.w * 2.7) + float3(0.37, 0.71, 0.19);
        const float4 m = SampleVolume(slot, qMacro);
        const float macro = saturate(m.r * 0.75 + m.g * 0.45 - 0.2);
        base = lerp(base, saturate(0.5 + (base - 0.5) * 0.65 + (macro - 0.5) * 0.85), storyShare);
    }
    // Fade out high-frequency detail both up close (where 12x12 px froxel cells would look blocky when walking into
    // dense fog) and far away (where slices are 30-70 yards deep).
    const float nearSmooth = smoothstep(4.0, 42.0, dist);
    const float detailShare = s_wind.w * nearSmooth * (1.0 - smoothstep(180.0, 460.0, dist));
    if (detailShare <= 1.0e-3) {
        return base;
    }
    const float4 b = SampleVolume(slot, q * 3.1 + float3(0.0, 0.0, s_seconds * 0.01));
    const float detail = b.b * 0.6 + b.a * 0.4;
    return saturate(base - detailShare * (1.0 - detail) * (1.0 - base));
}

/// The fog's density per yard at `p` (world), at `dist` yards from the camera; sliceDz/sliceDxy pre-filter the edges
/// against the froxel slice's vertical/horizontal footprint so flying high never strobes across thin cloud tops.
float Density(float3 p, uint noise, float dist, float sliceDz, float sliceDxy)
{
    // No wall this frame (the other sources alone): nothing to work out.
    if (s_band.z <= 0.0) {
        return 0.0;
    }
    // Nothing under the sea's level: the rays the Direct3D 9 wall stopped on it (the water writes no depth).
    if (p.z < s_band.w - 0.5 * sliceDz) {
        return 0.0;
    }
    const float s = FrontierDistance(p.xy, s_counts);
    const float halfDxy = 0.5 * sliceDxy;
    if (s > s_band.x + halfDxy) {
        return 0.0;
    }
    float band = smoothstep(s_band.x + halfDxy, -s_band.y - halfDxy, s);
    if (s_scatter > 0.0) {
        // Gentle feather on the inner edge of the cloud sea so no hard circular ring shows over the harbor.
        band = lerp(band, band * sqrt(max(band, 0.0)), saturate(s_scatter));
    }
    const float zAbove = p.z - s_band.w;
    const float halfDz = 0.5 * sliceDz;
    // Soften high-frequency crest/erosion aliasing both up close (12x12 px froxel blocks when walking into the wall)
    // and in very deep distant froxel slices (400-900 yd).
    const float nearSmooth = smoothstep(4.0, 42.0, dist);
    const float farSmooth = 1.0 - 0.55 * smoothstep(400.0, 900.0, dist);
    const float effWave = s_heightWave * farSmooth * lerp(0.35, 1.0, nearSmooth);
    // Fast rejection above the highest the crest wave can reach (saves noise fetches in open sky).
    const float maxTop = (s_height.x + s_height.y) * (effWave > 0.0 ? lerp(1.0, 1.45, saturate(effWave)) : 1.0) + halfDz;
    if (zAbove >= maxTop) {
        return 0.0;
    }
    const float k = s_height.z * farSmooth * lerp(0.30, 1.0, nearSmooth);
    const bool needNoise = (k > 0.0 || effWave > 0.0) && noise != NO_SLOT;
    float n = 0.5;
    if (needNoise) {
        n = Noise(p, noise, dist);
    }
    float effFull = s_height.x;
    float effFade = max(s_height.y, 1.0);
    if (effWave > 0.0 && needNoise) {
        // Undulate the wall's upper crest with the 3D billows so the top rolls like clouds instead of a flat slab.
        const float wave = lerp(1.0, lerp(0.55, 1.45, n), saturate(effWave));
        effFull *= wave;
        effFade *= wave;
    }
    const float height = 1.0 - smoothstep(effFull - halfDz, effFull + effFade + halfDz, zAbove);
    const float cover = band * height;
    if (cover <= 0.0) {
        return 0.0;
    }
    if (k <= 0.0 || noise == NO_SLOT) {
        return s_band.z * cover;
    }
    // Erosion: near the band's inner side only the noise's dense parts are left (the forms), deep in it all is fog.
    return s_band.z * saturate(cover * (1.0 + k) - k * (1.0 - n));
}

/// Smoothly dissolves the storybook cloud sea before the froxel frustum's far plane (slices.y), eliminating both the
/// hard horizontal horizon clip seen from high mountains and slice-127 jitter flicker. A chosen value.
float HorizonFade(float viewZ, float farZ)
{
    const float f = 1.0 - smoothstep(farZ * 0.52, farZ * 0.96, viewZ);
    return f * f;
}

float Phase(float c, float g)
{
    // Henyey-Greenstein, times 4 pi (1 for g = 0).
    const float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 1.0e-4), 1.5);
}

/// The sources that can reach a froxel of this group (bit k: source k, the VFOG first, then the liquid fogs; at most 96).
groupshared uint gs_reach[3];

/// Whether source k reaches this group (CullSources).
bool Reaches(uint k) { return ((gs_reach[k >> 5] >> (k & 31u)) & 1u) != 0; }

//// Whether the wall can reach a froxel of this group (CullSources).
groupshared uint gs_wall;

/// Marks what can reach a froxel of this group (8 x 8 froxels of one slice), whose points lie in a rectangle of the slice's
/// plane held in a sphere: the wall unless the frontier's signed distance at the sphere's centre less its radius is past the
/// band's inner side (the distance is 1-Lipschitz: Density is 0 at every point of the sphere then, the fiche's "early out of
/// the froxels off the band"); a VFOG unless its box's sphere misses it; a liquid fog unless its box (its rectangle, from the
/// lowest corner less its depth to the highest) misses it. Exact: what it leaves out adds nothing (the image is the same); it
/// spares each froxel the work and the rows of what is far from it. Every thread of the group calls it (two barriers).
void CullSources(uint3 group, uint index, uint3 size, float4 grid, float4 slices, float4 lens, float3 t0, float3 t1, float3 t2,
                 float3 camera)
{
    if (index < 3u) {
        gs_reach[index] = 0u;
    }
    if (index == 0u) {
        gs_wall = 0u;
    }
    GroupMemoryBarrierWithGroupSync();
    const uint2 lo = min(group.xy * 8u, size.xy - 1u), hi = min(group.xy * 8u + 7u, size.xy - 1u);
    const float z = SliceDepth(group.z + grid.w, slices, grid.z);
    float3 corner[4];
    [unroll] for (uint c = 0; c < 4u; ++c) {
        const float2 w = (float2((c & 1u) ? hi.x : lo.x, (c & 2u) ? hi.y : lo.y) + 0.5) / float2(size.xy);
        const float3 ray = ViewRay(w, lens);
        corner[c] = (ray.x * t0 + ray.y * t1 + ray.z * t2) * z;
    }
    const float3 centre = (corner[0] + corner[1] + corner[2] + corner[3]) * 0.25;
    float radius = 0.0;
    [unroll] for (uint d = 0; d < 4u; ++d) {
        radius = max(radius, length(corner[d] - centre));
    }
    radius += 0.01;
    if (index == 0u) {
        const float4 band = Row(23);
        if (band.z > 0.0 && FrontierDistance(camera.xy + centre.xy, Row(33)) - radius <= band.x) {
            gs_wall = 1u;
        }
    }
    const float4 src = Row(34);
    const uint vfogs = (uint)src.x, total = vfogs + (uint)src.y;
    if (src.w > 0.5 && total > 0u) {
        const float depth = Row(40).y;
        for (uint k = index; k < min(total, 96u); k += 64u) {
            bool reach;
            if (k < vfogs) {
                const uint at = (uint)src.z + 8u * k;
                reach = length(centre - Row(at + 3u).xyz) <= radius + 0.5 * length(Row(at + 5u).xyz);
            } else {
                const uint at = (uint)src.z + 8u * vfogs + 3u * (k - vfogs);
                const float4 r0 = Row(at), r1 = Row(at + 1u);
                const float3 low = float3(r0.xy, min(min(r1.x, r1.y), min(r1.z, r1.w)) - depth);
                const float3 high = float3(r0.zw, max(max(r1.x, r1.y), max(r1.z, r1.w)));
                reach = length(max(max(low - centre, centre - high), 0.0)) <= radius;
            }
            if (reach) {
                InterlockedOr(gs_reach[k >> 5], 1u << (k & 31u));
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();
}

/// The other sources' media at `rel` (the point minus the camera; `dir` its unit ray, `viewZ` its view depth, `viewCos` the
/// ray's share along the view axis): the VFOG of the block (8 rows each), then its liquid fogs (3 rows each). `fogged`: the
/// height fog's record is this frame's (row 28.w): a VFOG's light is dimmed by the height fog in front of it, a liquid fog's
/// colour taken toward the fog's, as their Direct3D 9 passes do.
float4 SourceMedia(float3 rel, float3 dir, float viewZ, float viewCos, uint noise, bool fogged, float wallBand)
{
    // A VFOG gives way to the wall in its band (row 17.w): their densities in the same froxels made the wall dark.
    const float give = 1.0 - Row(17).w * wallBand;
    float4 media = float4(0.0, 0.0, 0.0, 0.0);
    const float4 src = Row(34);
    const int mode = (int)src.w;
    const uint vfogs = (uint)src.x, liquids = (uint)src.y;
    uint row = (uint)src.z;
    const float4 ambient = Row(35);
    const float4 tiles = Row(36);
    const float4 sun = Row(26);
    const float4 sunColour = Row(27);
    bool fogDone = false;
    float heightT = 1.0;
    float3 fogColour = float3(0.0, 0.0, 0.0);
    for (uint k = 0; k < vfogs; ++k) {
        const uint at = row;
        row += 8u;
        if (!Reaches(k)) {
            continue;
        }
        const float4 v3 = Row(at + 3u);
        const float3 q = rel - v3.xyz;
        const float4 v0 = Row(at), v1 = Row(at + 1u), v2 = Row(at + 2u);
        // In the volume's space (000.asm l.60-71: cb1[4..6]), the box -0.5..0.5, the ellipsoid of radius 0.5 (004.asm).
        const float3 l = float3(dot(q, v0.xyz), dot(q, v1.xyz), dot(q, v2.xyz));
        const bool ellipsoid = v0.w > 0.5;
        const bool inside = ellipsoid ? dot(l, l) <= 0.25 : all(abs(l) <= 0.5);
        if (!inside) {
            continue;
        }
        const float4 v4 = Row(at + 4u), v5 = Row(at + 5u), v6 = Row(at + 6u);
        // The edge: the distance to the surface over half the largest size times the softness, raised to the exponent
        // (000.asm l.95-115; 004.asm the ellipsoid's distance k0 (k0 - 1) / k1).
        const float3 yards = l * v5.xyz;
        float sdf;
        if (ellipsoid) {
            const float3 r = 0.5 * v5.xyz;
            const float k0 = length(yards / r);
            const float k1 = length(yards / (r * r));
            sdf = k1 > 0.0 ? k0 * (k0 - 1.0) / k1 : -0.5 * min(v5.x, min(v5.y, v5.z));
        } else {
            const float3 e = abs(yards) - 0.5 * v5.xyz;
            sdf = length(max(e, 0.0)) + min(max(e.x, max(e.y, e.z)), 0.0);
        }
        const float reach = 0.5 * max(v5.x, max(v5.y, v5.z)) * v1.w;
        const float edge = pow(saturate(-sdf / reach), v2.w);
        // The fades by view depth (000.asm l.116-127): toward cb1[23].z near the eye, to nothing at cb1[24].x.
        const float nearT = v6.y > 0.0 ? saturate((viewZ - (v6.x - v6.y)) / v6.y) : 1.0;
        const float nearF = v6.z + nearT * (1.0 - v6.z);
        const float farT = v5.w > 0.0 ? saturate((viewZ - (v4.w - v5.w)) / v5.w) : (viewZ < v4.w ? 0.0 : 1.0);
        float sigma = v3.w * edge * nearF * (1.0 - farT) * give;
        // The noise (001.asm l.98-141: two layers of a 3D noise scrolled, their mean through a curve, times the density).
        // Soften contrast inside the first 38 yards so 12x12 px froxel cells stay velvety instead of blocky up close.
        if (tiles.z > 0.0 && noise != NO_SLOT && sigma > 0.0) {
            const float4 v7 = Row(at + 7u);
            const float a = Billows(noise, rel * tiles.x + v7.xyz);
            const float b = Billows(noise, float3(rel.xy * tiles.y + float2(v6.w, v7.w), rel.z * tiles.y));
            const float nearVfog = smoothstep(4.0, 38.0, viewZ);
            sigma *= lerp(1.0, (a + b) * 0.5, tiles.z * lerp(0.25, 1.0, nearVfog));
        }
        if (!(sigma > 0.0)) {
            continue;
        }
        float3 colour = v4.rgb;
        if (mode == 1) {
            // l.128-146: the sun's colour times the volume's times the phase, plus the ambient term.
            const float ph = RetailPhase(dot(dir, sun.xyz), ambient.w) * tiles.w;
            colour = v4.rgb * (ambient.rgb + sunColour.rgb * ph);
            if (fogged) {
                if (!fogDone) {
                    fogDone = true;
                    NeedRecord();
                    RetailFog(rel, heightT, fogColour);
                }
                colour *= heightT;
            }
        } else if (mode == 3) {
            colour = float3(0.0, 1.0, 0.0);
        }
        media += float4(colour * sigma, sigma);
    }
    const float4 lq = Row(40);
    for (uint j = 0; j < liquids; ++j) {
        const uint at = row;
        row += 3u;
        if (!Reaches(vfogs + j)) {
            continue;
        }
        const float4 r0 = Row(at);
        if (any(rel.xy < r0.xy) || any(rel.xy > r0.zw)) {
            continue;
        }
        const float4 r1 = Row(at + 1u);
        const float2 t = (rel.xy - r0.xy) / max(r0.zw - r0.xy, 1.0e-3);
        const float top = lerp(lerp(r1.x, r1.y, t.x), lerp(r1.z, r1.w, t.x), t.y);
        if (rel.z > top || rel.z < top - lq.y) {
            continue;
        }
        const float4 r2 = Row(at + 2u);
        float n = 1.0;
        if (lq.x > 0.0 && noise != NO_SLOT) {
            // liquidfog 004.asm l.40-41, l.54: sat(a b + b) of two layers of the noise (density.blp's alpha there; two
            // slices of the noise volume here, a chosen value), over the liquid grid (CreateVertXY: u along -y, v along -x).
            const float2 g = -rel.yx * lq.z;
            const float4 la = Row(37), lb = Row(38), off = Row(39);
            const float2 ua = float2(dot(g, la.xy), dot(g, la.zw)) + off.xy;
            const float2 ub = float2(dot(g, lb.xy), dot(g, lb.zw)) + off.zw;
            const float a = SampleVolume(noise, float3(ua, 0.25)).r;
            const float b = SampleVolume(noise, float3(ub, 0.75)).r;
            n = lerp(1.0, saturate(a * b + b), lq.x);
        }
        // l.50-70: the extinction a yard of view depth, noise times density times the distance factor.
        const float sigma = r2.w * n * viewCos;
        if (!(sigma > 0.0)) {
            continue;
        }
        float3 colour = r2.rgb;
        if (mode == 3) {
            colour = float3(0.0, 0.4, 1.0);
        } else if (mode == 1 && fogged) {
            // l.71 and the height fog, as the liquid fog's Direct3D 9 pass (RetailFogApply).
            if (!fogDone) {
                fogDone = true;
                NeedRecord();
                RetailFog(rel, heightT, fogColour);
            }
            colour = lerp(fogColour, colour, heightT) * FogRecord[12].w;
        }
        media += float4(colour * sigma, sigma);
    }
    return media;
}

[numthreads(8, 8, 1)]
void CsMain(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint lane : SV_GroupIndex)
{
    // The same for every thread of the group (the parameters): no thread leaves before the culling's barriers.
    if (!ParamsHold(VFOG_ROWS) || g_push.buffers[0] == 0) {
        return;
    }
    const float4 grid = Row(21);
    const uint3 size = uint3(grid.xyz);
    const float4 lens = Row(15);
    const float3 toWorld0 = Row(17).xyz, toWorld1 = Row(18).xyz, toWorld2 = Row(19).xyz;
    const float4 slices = Row(22);
    const float4 camera = Row(20);
    CullSources(group, lane, size, grid, slices, lens, toWorld0, toWorld1, toWorld2, camera.xyz);
    if (any(id >= size)) {
        return;
    }
    s_band = Row(23);
    s_height = Row(24);
    s_wind = Row(25);
    const float4 sun = Row(26);
    const float4 sunColour = Row(27);
    const float4 plain = Row(28);
    const float4 before = Row(29);
    s_counts = Row(33);
    s_seconds = camera.w;
    s_heightWave = Row(18).w;
    s_scatter = Row(19).w;

    // The froxel's point: its column's centre, its slice moved by the jitter.
    const float2 w = (float2(id.xy) + 0.5) / float2(size.xy);
    const float3 ray = ViewRay(w, lens);
    const float3 rayWorld = ray.x * toWorld0 + ray.y * toWorld1 + ray.z * toWorld2;
    const float z = SliceDepth(id.z + grid.w, slices, grid.z);
    const float z0 = SliceDepth(float(id.z), slices, grid.z);
    const float z1 = SliceDepth(float(id.z) + 1.0, slices, grid.z);
    const float3 rel = rayWorld * z;
    const float3 p = camera.xyz + rel;

    const uint noise = g_push.inputs[1];
    const float rayLen = length(rayWorld);
    const float dist = length(rel);
    const float3 rayDir = rel / max(dist, 1.0e-4);
    const float sliceLen = (z1 - z0) * rayLen;
    const float sliceDz = sliceLen * abs(rayDir.z);
    const float sliceDxy = sliceLen * length(rayDir.xy);
    const bool splitSlice = sliceDz > 6.0 || (s_scatter > 0.0 && sliceLen > 18.0);
    float sigma = 0.0;
    if (gs_wall != 0u && !(s_scatter > 0.0 && z0 >= slices.y * 0.96)) {
        if (splitSlice) {
            // Two uniform stratified taps across [0, 0.5] and [0.5, 1.0] of thick slices: eliminates both vertical
            // fly-up strobing and grazing-horizon slice-jitter flicker.
            const float zA = SliceDepth(float(id.z) + 0.5 * grid.w, slices, grid.z);
            const float zB = SliceDepth(float(id.z) + 0.5 + 0.5 * grid.w, slices, grid.z);
            float sA = Density(camera.xyz + rayWorld * zA, noise, zA * rayLen, sliceDz * 0.5, sliceDxy * 0.5);
            float sB = Density(camera.xyz + rayWorld * zB, noise, zB * rayLen, sliceDz * 0.5, sliceDxy * 0.5);
            if (s_scatter > 0.0) {
                sA *= HorizonFade(zA, slices.y);
                sB *= HorizonFade(zB, slices.y);
            }
            sigma = 0.5 * (sA + sB);
        } else {
            sigma = Density(p, noise, dist, sliceDz, sliceDxy);
            if (s_scatter > 0.0) {
                sigma *= HorizonFade(z, slices.y);
            }
        }
    }
    // Where the wall is, for the VFOG that give way to it: none from the band's inner side, wholly 50 yards past it (0 where the
    // wall cannot reach: CullSources). The 50 yards is a chosen value.
    float wallBand = 0.0;
    if (gs_wall != 0u && s_band.z > 0.0 && p.z >= s_band.w) {
        wallBand = smoothstep(s_band.x, s_band.x - 50.0, FrontierDistance(p.xy, s_counts));
    }
    float4 media = float4(0.0, 0.0, 0.0, 0.0);
    if (sigma > 0.0) {
        float3 colour = plain.rgb;
        float3 skyFog = plain.rgb;
        if (plain.w > 0.5) {
            float t;
            NeedRecord();
            RetailFog(rel, t, colour);
            colour *= FogRecord[12].w;
            skyFog = colour;
        }
        // Optional style tint and vertical crest gradient (both mixes 0 leaves the wall unchanged).
        const float4 wallCol = Row(41);
        if (wallCol.w > 0.0) {
            colour = lerp(colour, wallCol.rgb, wallCol.w);
        }
        const float3 pLight = splitSlice ? (camera.xyz + rayWorld * SliceDepth(float(id.z) + 0.5, slices, grid.z)) : p;
        const float4 topCol = Row(42);
        const float heightFrac = saturate((pLight.z - s_band.w) / max(s_height.x + s_height.y, 1.0));
        if (topCol.w > 0.0) {
            colour = lerp(colour, topCol.rgb, topCol.w * smoothstep(0.15, 0.85, heightFrac));
        }
        const float light = sunColour.w;
        if (light > 0.0) {
            // Toward the sun through the fog: two samples (8 and 24 yards on), the share of its light that comes through.
            const float3 toSun = normalize(sun.xyz);
            const float depth = Density(pLight + toSun * 8.0, noise, dist, sliceDz, sliceDxy) * 12.0 +
                                Density(pLight + toSun * 24.0, noise, dist, sliceDz, sliceDxy) * 20.0;
            const float through = exp(-depth);
            const float mu = dot(normalize(rel), toSun);
            const float phase = Phase(mu, sun.w);
            // The colour as the ambient (a share of it), the sun's through the fog by the phase. The shares are chosen values.
            float3 lit = colour * (0.55 + 0.45 * through * phase) + sunColour.rgb * (0.35 * through * phase);
            if (s_scatter > 0.0) {
                // 3-octave multiple scattering approximation with a powder term: plush, painterly storybook clouds (chosen values).
                float ms = 0.0, a = 1.0, b = 1.0, gScale = 1.0;
                [unroll] for (uint oct = 0u; oct < 3u; ++oct) {
                    ms += b * Phase(mu, sun.w * gScale) * exp(-a * depth);
                    a *= 0.4;
                    b *= 0.6;
                    gScale *= 0.5;
                }
                const float powder = lerp(1.0, 1.0 - exp(-28.0 * sigma), 0.55 * saturate(0.5 - 0.5 * mu));
                // Deep shaded twilight troughs vs warm golden-amber sunlit crests (painterly storybook warm-vs-cool contrast).
                const float crest = smoothstep(0.1, 0.9, heightFrac);
                const float sunLum = max(dot(sunColour.rgb, float3(0.2126, 0.7152, 0.0722)), 0.12);
                const float3 warmSun = lerp(sunColour.rgb, float3(1.0, 0.80, 0.54) * (sunLum / 0.80), 0.60);
                const float3 multi = colour * (0.36 + 0.34 * crest + 0.32 * ms * powder) + warmSun * (0.34 * ms * powder);
                // Soft shoulder above 0.65 so forward scatter stays velvety-pearly, never clipped flat white.
                const float3 over = max(multi - 0.65, 0.0);
                const float3 softMulti = min(multi, 0.65) + 0.26 * (1.0 - exp(-over / 0.26));
                lit = lerp(lit, softMulti, saturate(s_scatter));
            }
            colour = lerp(colour, lit, light);
        }
        if (s_scatter > 0.0 && plain.w > 0.5) {
            // Aerial perspective: melt distant cloud crests gently into the horizon sky fog so there is never a
            // bright-against-dark horizontal step when looking from high mountains (a chosen value).
            const float aerial = smoothstep(slices.y * 0.45, slices.y * 0.90, z) * 0.88 * saturate(s_scatter);
            colour = lerp(colour, skyFog, aerial);
        }
        media = float4(colour * sigma, sigma);
    }
    // The other sources; the debug view (3) the wall in red.
    const float4 src = Row(34);
    if (src.w > 2.5 && sigma > 0.0) {
        media.rgb = float3(sigma, 0.0, 0.0);
    }
    if (src.w > 0.5 && src.x + src.y > 0.5) {
        media += SourceMedia(rel, normalize(rel), z, 1.0 / length(ray), noise, plain.w > 0.5, wallBand);
    }
    // The frame before's media at the same point, when it has some (the history's weight above 0, its volume not new).
    if (before.w > 0.0 && (g_push.fresh & 4u) == 0 && g_push.buffers[2] != 0) {
        const float3 old = p - before.xyz;
        const float3 view = old.x * Row(30).xyz + old.y * Row(31).xyz + old.z * Row(32).xyz;
        if (view.z > slices.x) {
            const float2 pw = float2((view.x / view.z * lens.x + 1.0) * 0.5, (1.0 - view.y / view.z * lens.y) * 0.5);
            const float ps = SliceOf(view.z, slices, grid.z);
            const float3 uvw = float3(pw, (ps - 0.5) / grid.z);
            if (all(uvw > 0.0) && all(uvw < 1.0)) {
                const float4 history = LoadVolume(g_push.buffers[2], size, uvw);
                if (all(history == history)) {
                    media = lerp(media, history, before.w);
                }
            }
        }
    }
    const uint index = id.x + size.x * (id.y + size.y * id.z);
    vk::RawBufferStore<uint2>(g_push.buffers[0] + 8u * index, PackHalf4(media), 8);
}
