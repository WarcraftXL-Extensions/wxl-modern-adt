// SPDX-License-Identifier: GPL-3.0-or-later
// Native retail water shading pass (wxl.gxnative v3, "wxl-modern-adt/water_shade").
// Runs immediately after Liquid::CRenderer::Flush(pass 1), where water meshes wrote exact surface depth
// with ColorWrite=0 into the window's depth buffer while leaving the pre-water colour buffer untouched.
//
// Inputs:
//   g_push.scene      untouched full-res pre-water scene colour (linear clamp)
//   g_push.depth      live post-water window depth buffer (point clamp)
//   g_push.inputs[0]  volume 10 (512x512 RGBA16F linear wrap: RG wave gradient, B height, A foam lace)
//   g_push.buffers[1] volume 11 (ceil(W/2) x ceil(H/2) x 4 R32F storage: exact pre-water seabed raw depth)

#include "water.hlsli"

#define RETAIL_FOG_RECORD_DECLARED
static float4 FogRecord[14];
#include "../RetailFog.hlsli"

float4 MulRow(float4 v, float4 r0, float4 r1, float4 r2, float4 r3)
{
    return v.x * r0 + v.y * r1 + v.z * r2 + v.w * r3;
}

float RawToNdc(float raw, float4 depthRange)
{
    return (raw - depthRange.x) / max(depthRange.y - depthRange.x, 1.0e-6);
}

float NdcToLinearZ(float ndcZ, float4 depthRange)
{
    if (ndcZ >= 0.99999) {
        return WATER_SKY_Z;
    }
    const float denom = ndcZ - depthRange.w;
    if (abs(denom) < 1.0e-7) {
        return WATER_SKY_Z;
    }
    const float z = depthRange.z / denom;
    return (z > 0.0 && z < WATER_SKY_Z) ? z : WATER_SKY_Z;
}

float RawToLinearZ(float raw, float4 depthRange)
{
    return NdcToLinearZ(RawToNdc(raw, depthRange), depthRange);
}

float3 PixelRawToWorld(float2 px, float raw, float4 viewport, float4 depthRange,
                       float4 inv0, float4 inv1, float4 inv2, float4 inv3)
{
    const float ndcX = 2.0 * (px.x - viewport.x) / max(viewport.z, 1.0) - 1.0;
    const float ndcY = 1.0 - 2.0 * (px.y - viewport.y) / max(viewport.w, 1.0);
    const float ndcZ = RawToNdc(raw, depthRange);
    const float4 clip = MulRow(float4(ndcX, ndcY, ndcZ, 1.0), inv0, inv1, inv2, inv3);
    return clip.xyz / max(abs(clip.w), 1.0e-7) * (clip.w < 0.0 ? -1.0 : 1.0);
}

bool ProjectWorldToPixel(float3 worldPos, float4 viewport, float4 depthRange,
                         float4 vp0, float4 vp1, float4 vp2, float4 vp3,
                         out float2 outPx, out float outLinearZ)
{
    const float4 clip = MulRow(float4(worldPos, 1.0), vp0, vp1, vp2, vp3);
    if (clip.w <= 1.0e-4) {
        outPx = float2(-1.0, -1.0);
        outLinearZ = WATER_SKY_Z;
        return false;
    }
    const float invW = 1.0 / clip.w;
    const float3 ndc = clip.xyz * invW;
    outPx.x = viewport.x + (ndc.x * 0.5 + 0.5) * viewport.z;
    outPx.y = viewport.y + (0.5 - ndc.y * 0.5) * viewport.w;
    outLinearZ = NdcToLinearZ(ndc.z, depthRange);
    return ndc.x >= -1.0 && ndc.x <= 1.0 && ndc.y >= -1.0 && ndc.y <= 1.0 && ndc.z >= 0.0 && ndc.z <= 1.0;
}

float4 SampleNoise(float2 uv)
{
    Texture2D tex = g_textures[NonUniformResourceIndex(g_push.inputs[0] & 0xFFFFu)];
    SamplerState smp = g_samplers[NonUniformResourceIndex(g_push.inputs[0] >> 16)];
    return tex.SampleLevel(smp, uv, 0.0);
}

float3 SampleScene(float2 uv)
{
    Texture2D tex = g_textures[NonUniformResourceIndex(g_push.scene & 0xFFFFu)];
    SamplerState smp = g_samplers[NonUniformResourceIndex(g_push.scene >> 16)];
    return tex.SampleLevel(smp, saturate(uv), 0.0).rgb;
}

float CubicCurve(float4 c, float t)
{
    return saturate(((c.w * t + c.z) * t + c.y) * t + c.x);
}

float3 EvalSkyDome(float3 dir, float3 sunDir, float3 sunColor,
                   float3 skyTop, float3 skyMid, float3 skyBand, float3 skyFog,
                   float3 cloudCol, float cloudDensity, float seconds)
{
    const float h = saturate(dir.z);
    float3 col = lerp(skyFog, skyBand, smoothstep(0.0, 0.16, h));
    col = lerp(col, skyMid, smoothstep(0.12, 0.46, h));
    col = lerp(col, skyTop, smoothstep(0.40, 0.92, h));

    const float sunCos = saturate(dot(dir, sunDir));
    // Soft drifting virtual skybox cloud deck reflected on puddles and off-screen zenith sky.
    if (cloudDensity > 0.01 && h > 0.02) {
        const float2 cloudUv = dir.xy / (h + 0.28) * 0.18;
        const float2 cloudUv2 = float2(cloudUv.x * 0.618 - cloudUv.y * 0.786,
                                       cloudUv.x * 0.786 + cloudUv.y * 0.618) * 2.13;
        const float c1 = SampleNoise(cloudUv + float2(seconds * 0.0045, seconds * 0.0018)).a;
        const float c2 = SampleNoise(cloudUv2 + float2(-seconds * 0.0032, seconds * 0.0028)).a;
        const float cloudField = c1 * 0.65 + c2 * 0.35;
        const float cloudMask = smoothstep(0.36, 0.78, cloudField) * smoothstep(0.02, 0.24, h);
        const float silver = pow(sunCos, 6.0) * 0.35 * saturate(sunDir.z * 3.0 + 0.25);
        const float3 litCloud = cloudCol + sunColor * silver;
        col = lerp(col, litCloud, saturate(cloudMask * cloudDensity * 0.58));
    }

    const float sunGlow = pow(sunCos, 24.0) * 0.32 + pow(sunCos, 160.0) * 0.58;
    col += sunColor * sunGlow * saturate(sunDir.z * 3.0 + 0.25);
    return col;
}

// Samples the actual rendered 3D skybox directly from the pre-water scene colour whenever the reflected sky ray
// lands on a sky pixel on screen, and softly matches the upper viewport sky strip when the ray aims just above it.
float4 SampleLiveSkybox(float3 worldWater, float3 R, float4 viewport, float4 depthRange,
                        float4 vp0, float4 vp1, float4 vp2, float4 vp3,
                        uint64_t seabedAddr, uint2 halfDims, uint2 fullDims, float2 targetSize)
{
    const float3 farSkyPos = worldWater + R * 900.0;
    const float4 clip = MulRow(float4(farSkyPos, 1.0), vp0, vp1, vp2, vp3);
    if (clip.w <= 1.0e-4) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float3 ndc = clip.xyz / clip.w;
    const float2 skyPx = float2(viewport.x + (ndc.x * 0.5 + 0.5) * viewport.z,
                                viewport.y + (0.5 - ndc.y * 0.5) * viewport.w);
    const float2 vpLocal = (skyPx - viewport.xy) / max(viewport.zw, float2(1.0, 1.0));
    const float edgeX = smoothstep(0.0, 0.14, vpLocal.x) * smoothstep(1.0, 0.86, vpLocal.x);

    // Case 1: Reflected sky direction is directly inside the viewport and hits an actual rendered skybox pixel.
    if (ndc.x >= -1.0 && ndc.x <= 1.0 && ndc.y >= -1.0 && ndc.y <= 1.0 && ndc.z >= 0.0 && ndc.z <= 1.0) {
        const int2 sPx = clamp(int2(skyPx), int2(0, 0), int2(fullDims) - 1);
        const float sZ = RawToLinearZ(LoadSeabedRaw(seabedAddr, halfDims, uint2(sPx)), depthRange);
        if (sZ >= WATER_SKY_Z * 0.5) {
            const float2 skyUv = skyPx / targetSize;
            const float2 bStep = 1.6 / targetSize;
            float3 col = SampleScene(skyUv) * 0.40;
            col += SampleScene(skyUv + float2(bStep.x, 0.0)) * 0.15;
            col += SampleScene(skyUv - float2(bStep.x, 0.0)) * 0.15;
            col += SampleScene(skyUv + float2(0.0, bStep.y)) * 0.15;
            col += SampleScene(skyUv - float2(0.0, bStep.y)) * 0.15;
            const float edgeY = smoothstep(0.0, 0.12, vpLocal.y) * smoothstep(1.0, 0.88, vpLocal.y);
            return float4(col, saturate(edgeX * edgeY * 0.92));
        }
    }

    // Case 2: Reflected sky aims just above the top of the viewport; gently sample the top visible skybox strip
    // at the matching horizontal coordinate so on-screen skybox blends seamlessly into the off-screen sky dome.
    if (vpLocal.y < 0.0 && vpLocal.y > -0.75 && edgeX > 0.01) {
        const float2 stripPx = float2(clamp(skyPx.x, viewport.x + 2.0, viewport.x + viewport.z - 2.0),
                                      viewport.y + viewport.w * 0.04);
        const int2 sPx = clamp(int2(stripPx), int2(0, 0), int2(fullDims) - 1);
        const float sZ = RawToLinearZ(LoadSeabedRaw(seabedAddr, halfDims, uint2(sPx)), depthRange);
        if (sZ >= WATER_SKY_Z * 0.5) {
            const float3 stripCol = SampleScene(stripPx / targetSize);
            const float aboveFade = (1.0 - smoothstep(0.0, 0.75, -vpLocal.y));
            return float4(stripCol, saturate(edgeX * aboveFade * 0.42));
        }
    }
    return float4(0.0, 0.0, 0.0, 0.0);
}

float InterleavedNoise(float2 px)
{
    return frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715))));
}

float2 Hash22Simple(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.xx + p3.yz) * p3.zy);
}

// Sparse concentric micro-ripples on calm rain puddles (world-locked, zero camera-angle drift).
float2 PuddleRipples(float2 worldXY, float seconds)
{
    float2 grad = float2(0.0, 0.0);
    [unroll] for (uint layer = 0; layer < 2u; ++layer) {
        const float scale = (layer == 0u) ? 0.38 : 0.56;
        const float period = (layer == 0u) ? 4.8 : 6.1;
        const float2 p = worldXY * scale + float2(layer * 17.3, layer * 31.7);
        const float2 cell = floor(p);
        const float2 f = p - cell;

        const float2 h = Hash22Simple(cell + float2(layer * 13.0, 7.0));
        const float timeSlot = floor((seconds + h.x * period) / period);
        const float2 rnd = Hash22Simple(cell + timeSlot * 19.13 + layer * 41.0);
        // Only ~40% of cells spawn a ripple in a given cycle so puddles stay calm and natural.
        if (rnd.x > 0.42) {
            continue;
        }
        const float age = frac((seconds + h.x * period) / period);
        const float2 center = float2(0.22, 0.22) + rnd * 0.56;
        const float2 d = f - center;
        const float dist = length(d);
        const float radius = age * 0.42;
        const float ring = dist - radius;
        const float env = exp(-ring * ring * 180.0) * (1.0 - age) * (1.0 - age) * smoothstep(0.0, 0.06, age);
        const float wave = cos(ring * 42.0) * env;
        grad += (d / max(dist, 1.0e-3)) * (wave * 0.16);
    }
    return grad;
}

// Probes 8 neighboring water pixels across two wide world-scaled rings (3.5 yd and 8.0 yd) to distinguish
// shallow rain puddles from true deep-water lakes/rivers/ocean even when standing right at a gentle waterline.
float ProbeWaterMaxDepth(Texture2D depthTex, uint64_t seabedAddr, uint2 halfDims, uint2 fullDims,
                         int2 ipx, float4 depthRange, float depthFactor, float pxPerYd)
{
    static const float2 kDirs[8] = {
        float2( 0.707,  0.707), float2(-0.707,  0.707), float2( 0.707, -0.707), float2(-0.707, -0.707),
        float2( 1.0,  0.0), float2(-1.0,  0.0), float2( 0.0,  1.0), float2( 0.0, -1.0)
    };
    const float rMid = clamp(pxPerYd * 3.50, 24.0, 180.0);
    const float rFar = clamp(pxPerYd * 8.00, 56.0, 340.0);

    float maxD = 0.0;
    [unroll] for (uint k = 0; k < 8u; ++k) {
        const float rad = (k < 4u) ? rMid : rFar;
        const int2 nPx = clamp(ipx + int2(round(kDirs[k] * rad)), int2(0, 0), int2(fullDims) - 1);
        const float nW = depthTex.Load(int3(nPx, 0)).r;
        const float nS = LoadSeabedRaw(seabedAddr, halfDims, uint2(nPx));
        if (nW < nS - 1.0e-6 && nW < depthRange.y - 1.0e-5) {
            const float nZSeabed = RawToLinearZ(nS, depthRange);
            if (nZSeabed >= WATER_SKY_Z * 0.5) {
                maxD = max(maxD, 12.0);
            } else {
                const float nZWater = RawToLinearZ(nW, depthRange);
                const float nVDepth = max(nZSeabed - nZWater, 0.0) * depthFactor;
                maxD = max(maxD, nVDepth);
            }
        }
    }
    return maxD;
}

float3 EvalWaterLamps(float3 worldPos, float3 N, float3 V, float dist, float schlick,
                      float3 waterBody, float puddleFactor, uint lampCount)
{
    float3 sum = float3(0.0, 0.0, 0.0);
    const float rough = lerp(0.075, 0.16, smoothstep(10.0, 120.0, dist)) * lerp(1.0, 0.55, puddleFactor);
    const float a2 = rough * rough;
    const float specBase = 0.35 + 0.65 * schlick;
    const float3 diffTint = 0.45 + 0.55 * waterBody;
    const float diffScale = 0.24 * (1.0 - puddleFactor * 0.45);

    for (uint i = 0u; i < lampCount; ++i) {
        const uint base = WATER_PARAM_ROWS + i * 4u;
        const float4 r0 = WRow(base + 0u);
        const float4 r1 = WRow(base + 1u);
        const float4 r2 = WRow(base + 2u);
        const float4 r3 = WRow(base + 3u);

        const float3 toLight = r0.xyz - worldPos;
        const float d2 = dot(toLight, toLight);
        const float d = sqrt(max(d2, 1.0e-6));
        const float w = 1.0 - smoothstep(0.0, 1.0, saturate(d * r0.w - 3.0));
        if (w <= 0.001) {
            continue;
        }
        const float3 L = toLight / d;
        float cone = 1.0;
        if (r1.w > 0.0 || r3.w > 0.0) {
            const float cosAngle = dot(-L, r3.xyz);
            cone = smoothstep(r3.w, max(r1.w, r3.w + 1.0e-4), cosAngle);
            if (cone <= 0.001) {
                continue;
            }
        }
        const float atten = (w * cone) / max(r2.x + r2.y * d + r2.z * d2, 0.25);

        const float3 H = normalize(L - V);
        const float NdotH = saturate(dot(N, H));
        const float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
        const float ggx = min(a2 / (3.14159265 * denom * denom + 1.0e-5), 22.0);
        const float broad = pow(NdotH, 24.0) * 0.28;
        const float spec = (ggx * 0.14 + broad) * specBase * smoothstep(-0.15, 0.08, L.z);

        const float diff = saturate(dot(N, L) * 0.65 + 0.35) * diffScale;
        sum += r1.rgb * atten * (spec + diff * diffTint);
    }
    return sum / (1.0 + sum * 0.45);
}

// wxl.gxnative v4: evaluates shared per-frame point/spot lights directly from NativeFrame::lights BDA.
float3 EvalWaterSharedLamps(float3 worldPos, float3 N, float3 V, float dist, float schlick,
                            float3 waterBody, float puddleFactor, uint64_t lightsAddr, uint lightCount, uint strideBytes)
{
    float3 sum = float3(0.0, 0.0, 0.0);
    const float rough = lerp(0.075, 0.16, smoothstep(10.0, 120.0, dist)) * lerp(1.0, 0.55, puddleFactor);
    const float a2 = rough * rough;
    const float specBase = 0.35 + 0.65 * schlick;
    const float3 diffTint = 0.45 + 0.55 * waterBody;
    const float diffScale = 0.24 * (1.0 - puddleFactor * 0.45);
    const uint stride = max(strideBytes, NATIVE_LIGHT_STRIDE_BYTES);
    const uint count = min(lightCount, 64u);

    for (uint i = 0u; i < count; ++i) {
        float3 lightCol;
        float3 L;
        float atten;
        if (!EvalNativeLightTerms(lightsAddr + uint64_t(i) * uint64_t(stride), worldPos, lightCol, L, atten)) {
            continue;
        }
        const float3 H = normalize(L - V);
        const float NdotH = saturate(dot(N, H));
        const float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
        const float ggx = min(a2 / (3.14159265 * denom * denom + 1.0e-5), 22.0);
        const float broad = pow(NdotH, 24.0) * 0.28;
        const float spec = (ggx * 0.14 + broad) * specBase * smoothstep(-0.15, 0.08, L.z);

        const float diff = saturate(dot(N, L) * 0.65 + 0.35) * diffScale;
        sum += lightCol * atten * (spec + diff * diffTint);
    }
    return sum / (1.0 + sum * 0.45);
}

float4 PsMain(float4 position : SV_Position) : SV_Target
{
    if (g_push.params == 0 || g_push.paramBytes < WATER_PARAM_ROWS * 16u ||
        g_push.scene == NO_SLOT || g_push.depth == NO_SLOT ||
        g_push.inputs[0] == NO_SLOT || g_push.buffers[1] == 0) {
        discard;
    }

    const uint4 frameState = FrameWords(NF_STATE);
    if ((frameState.x & NF_FLAG_WORLD) == 0u) {
        discard;
    }

    const uint2 fullDims = uint2(WRow(0).zw + 0.5);
    const uint2 halfDims = uint2(WRow(0).xy + 0.5);
    const int2 ipx = int2(position.xy);
    if (ipx.x < 0 || ipx.y < 0 || uint(ipx.x) >= fullDims.x || uint(ipx.y) >= fullDims.y) {
        discard;
    }

    Texture2D depthTex = g_textures[NonUniformResourceIndex(g_push.depth & 0xFFFFu)];
    const float rawWater = depthTex.Load(int3(ipx, 0)).r;
    const float rawSeabed = LoadSeabedRaw(g_push.buffers[1], halfDims, uint2(ipx));

    const float4 viewport = FrameRow(NF_VIEWPORT);
    const float4 depthRange = FrameRow(NF_DEPTH_RANGE);

    // Exact pixel water detection: water meshes wrote depth strictly closer than pre-water seabed depth.
    if (rawWater >= rawSeabed - 1.0e-6 || rawWater >= depthRange.y - 1.0e-5) {
        discard;
    }

    const float4 inv0 = FrameRow(NF_INV_VP + 0u);
    const float4 inv1 = FrameRow(NF_INV_VP + 1u);
    const float4 inv2 = FrameRow(NF_INV_VP + 2u);
    const float4 inv3 = FrameRow(NF_INV_VP + 3u);

    const float4 vp0 = FrameRow(NF_VIEW_PROJ + 0u);
    const float4 vp1 = FrameRow(NF_VIEW_PROJ + 1u);
    const float4 vp2 = FrameRow(NF_VIEW_PROJ + 2u);
    const float4 vp3 = FrameRow(NF_VIEW_PROJ + 3u);

    const float3 eye = FrameRow(NF_CAMERA).xyz;
    const float2 uv = position.xy / g_push.targetSize;

    const float zWater = RawToLinearZ(rawWater, depthRange);
    const float zSeabedRaw = RawToLinearZ(rawSeabed, depthRange);
    const bool seabedIsSky = (zSeabedRaw >= WATER_SKY_Z * 0.5);

    const float3 worldWater = PixelRawToWorld(position.xy, rawWater, viewport, depthRange, inv0, inv1, inv2, inv3);
    const float3 toWater = worldWater - eye;
    const float dist = max(length(toWater), 1.0e-3);
    const float3 V = toWater / dist;  // Eye-to-surface unit direction.

    float thick = 60.0;
    float vDepth = 25.0;
    float3 worldSeabed = worldWater + V * 60.0;
    if (!seabedIsSky) {
        worldSeabed = PixelRawToWorld(position.xy, rawSeabed, viewport, depthRange, inv0, inv1, inv2, inv3);
        thick = max(zSeabedRaw - zWater, 0.0);
        vDepth = max(worldWater.z - worldSeabed.z, 0.0);
    }

    // View-independent vertical-depth conversion factor for fast neighborhood water-body classification.
    const float depthFactor = (dist / max(zWater, 0.2)) * max(abs(V.z), 0.08);
    const float pxPerYd = viewport.w / max(zWater * 1.15, 1.5);
    float neighMaxDepth = vDepth;
    if (!seabedIsSky && dist < 130.0) {
        neighMaxDepth = ProbeWaterMaxDepth(depthTex, g_push.buffers[1], halfDims, fullDims,
                                           ipx, depthRange, depthFactor, pxPerYd);
    }
    const float localMaxDepth = max(vDepth, neighMaxDepth);
    // 1.0 on shallow rain puddles (< 0.28 yd everywhere within 8 yd), 0.0 on rivers/lakes/ocean (> 0.68 yd nearby).
    const float puddleFactor = 1.0 - smoothstep(0.28, 0.68, localMaxDepth);

    // Shared lighting & sky rows (prefer skybox-aware NativeFrame v4 sunDir when available).
    const float4 sunDirRow = WRow(1);
    float3 sunDir = normalize(sunDirRow.xyz);
    if ((frameState.x & NF_FLAG_ENV) != 0u) {
        const float3 envSun = FrameRow(NF_SUN_DIR).xyz;
        if (dot(envSun, envSun) > 1.0e-4) {
            sunDir = normalize(envSun);
        }
    }
    const float seconds = sunDirRow.w;
    const float4 sunColRow = WRow(2);
    const float3 sunColor = sunColRow.rgb;
    const float4 ambientRow = WRow(3);
    const float3 ambientColor = ambientRow.rgb;
    const float specGain = ambientRow.w;
    const float4 skyTopRow = WRow(4);
    const float4 skyMidRow = WRow(5);
    const float4 skyBandRow = WRow(6);
    const float4 skyFogRow = WRow(7);
    const float3 skyTop = skyTopRow.rgb;
    const float3 skyMid = skyMidRow.rgb;
    const float3 skyBand = skyBandRow.rgb;
    const float3 skyFog = skyFogRow.rgb;
    const float3 cloudCol = float3(skyTopRow.w, skyMidRow.w, skyBandRow.w);
    const float cloudDensity = skyFogRow.w;

    // Select Ocean vs River parameter block (rows 8..16 = river, rows 17..25 = ocean).
    const float hasRiver = WRow(16).z;
    const float hasOcean = WRow(25).z;
    const float4 oceanBounds = WRow(26);
    float oceanWeight = 0.0;
    if (hasOcean > 0.5 && hasRiver < 0.5) {
        oceanWeight = 1.0;
    } else if (hasOcean > 0.5 && hasRiver > 0.5) {
        const float dz = abs(worldWater.z - oceanBounds.x);
        oceanWeight = 1.0 - smoothstep(oceanBounds.y * 0.5, oceanBounds.y * 1.5 + 0.1, dz);
    }

    const float4 shallow = lerp(WRow(8), WRow(17), oceanWeight);
    const float4 deep = lerp(WRow(9), WRow(18), oceanWeight);
    const float4 coeff = lerp(WRow(10), WRow(19), oceanWeight);
    const float4 layerA = lerp(WRow(11), WRow(20), oceanWeight);
    const float4 layerB = lerp(WRow(12), WRow(21), oceanWeight);
    const float4 scrollRow = lerp(WRow(13), WRow(22), oceanWeight);
    const float4 driftRow = lerp(WRow(14), WRow(23), oceanWeight);
    const float4 propsRow = lerp(WRow(15), WRow(24), oceanWeight);
    const float4 extraRow = lerp(WRow(16), WRow(25), oceanWeight);

    const float depthScale = max(scrollRow.w, 0.5);
    const float normalStrength = propsRow.x;
    const float foamWeight = propsRow.y;
    const float octaveScale = max(propsRow.z, 1.0);
    const float colourScale = max(propsRow.w, 0.05);
    const float specMask = extraRow.w;

    // Retail dual-layer, dual-octave wave coordinates with large-scale domain warp and irrational layer rotations
    // to eliminate any repeating tile pattern across wide lakes and oceans while preserving natural wave flow.
    const float2 gridCoord = worldWater.xy * (2.4 / (4.1666667 * 32.0));
    const float2 uvBaseA = float2(gridCoord.x * layerA.x + gridCoord.y * layerA.y,
                                  gridCoord.x * layerA.z + gridCoord.y * layerA.w);
    const float2 negGrid = -((worldWater.xy * (2.4 / 4.1666667)) + 0.5) * (1.0 / 32.0);
    const float2 uvBaseBRaw = float2(negGrid.x * layerB.x + negGrid.y * layerB.y,
                                     negGrid.x * layerB.z + negGrid.y * layerB.w);

    // Subtle ~118 yd world-space domain warp breaks up long-range periodicity organically.
    const float2 macroWarp = SampleNoise(worldWater.xy * 0.0085 + float2(seconds * 0.0018, -seconds * 0.0014)).xy * 0.055;

    // Irrational 2D rotations (cos, sin): B1 (+19.4 deg), A2 (+37.3 deg), B2 (-53.7 deg), Micro (+23.1 deg).
    const float2 rB1 = float2(0.9432,  0.3322);
    const float2 rA2 = float2(0.7955,  0.6060);
    const float2 rB2 = float2(0.5920, -0.8059);
    const float2 rMi = float2(0.9198,  0.3923);

    const float2 uvBaseB = float2(uvBaseBRaw.x * rB1.x - uvBaseBRaw.y * rB1.y,
                                  uvBaseBRaw.x * rB1.y + uvBaseBRaw.y * rB1.x) * 1.137;
    const float2 uvRotA2 = float2(uvBaseA.x * rA2.x - uvBaseA.y * rA2.y,
                                  uvBaseA.x * rA2.y + uvBaseA.y * rA2.x) * (octaveScale * 0.917);
    const float2 uvRotB2 = float2(uvBaseBRaw.x * rB2.x - uvBaseBRaw.y * rB2.y,
                                  uvBaseBRaw.x * rB2.y + uvBaseBRaw.y * rB2.x) * (octaveScale * 1.183);

    const float2 uvA1 = uvBaseA + float2(scrollRow.x, 0.0) + driftRow.xy + macroWarp;
    const float2 uvB1 = uvBaseB - float2(scrollRow.y * 0.93, scrollRow.y * 0.31) + driftRow.zw - macroWarp * 0.85;
    const float2 uvA2 = uvRotA2 + float2(scrollRow.x * 1.45, scrollRow.x * 0.35) + driftRow.xy * octaveScale + macroWarp * 1.35;
    const float2 uvB2 = uvRotB2 - float2(scrollRow.y * 1.35, -scrollRow.y * 0.25) + driftRow.zw * octaveScale - macroWarp * 1.15;

    const float4 tapA1 = SampleNoise(uvA1);
    const float4 tapB1 = SampleNoise(uvB1);
    const float4 tapA2 = SampleNoise(uvA2);
    const float4 tapB2 = SampleNoise(uvB2);

    // Fine close-range micro-ripples (irrationally rotated, faded cleanly with distance to prevent horizon shimmer).
    const float microFade = 1.0 - smoothstep(14.0, 55.0, dist);
    const float2 mBase = worldWater.xy * 0.091;
    const float2 uvMicro = float2(mBase.x * rMi.x - mBase.y * rMi.y,
                                  mBase.x * rMi.y + mBase.y * rMi.x) + float2(seconds * 0.032, -seconds * 0.024) + macroWarp * 1.8;
    const float4 tapMicro = SampleNoise(uvMicro);

    // Un-rotate sampled 2D wave gradients by each layer's transpose rotation so normals stay physically aligned.
    const float2 gB1 = float2(tapB1.x * rB1.x + tapB1.y * rB1.y, -tapB1.x * rB1.y + tapB1.y * rB1.x);
    const float2 gA2 = float2(tapA2.x * rA2.x + tapA2.y * rA2.y, -tapA2.x * rA2.y + tapA2.y * rA2.x);
    const float2 gB2 = float2(tapB2.x * rB2.x + tapB2.y * rB2.y, -tapB2.x * rB2.y + tapB2.y * rB2.x);
    const float2 gMi = float2(tapMicro.x * rMi.x + tapMicro.y * rMi.y, -tapMicro.x * rMi.y + tapMicro.y * rMi.x);

    const float2 grad1 = tapA1.xy + gB1;
    const float2 grad2 = (gA2 + gB2) * 1.15;
    const float kOct = min(dist * 0.0012 + 0.22, 1.0);
    float2 grad = lerp(grad2, 2.0 * grad1, kOct) + gMi * (0.35 * microFade);

    // Calm waves smoothly on shallow rain puddles, replacing ocean chop with subtle concentric rain ripples.
    const float distCalm = lerp(1.0, 0.32, smoothstep(35.0, 260.0, dist));
    const float puddleCalm = lerp(1.0, 0.16, puddleFactor);
    const float slopeScale = normalStrength * 0.60 * distCalm * puddleCalm;
    grad *= slopeScale;

    if (puddleFactor > 0.15 && dist < 28.0) {
        const float rippleFade = puddleFactor * (1.0 - smoothstep(12.0, 28.0, dist));
        grad += PuddleRipples(worldWater.xy, seconds) * rippleFade;
    }

    const float waveHeight = saturate((tapA1.z + tapB1.z + tapA2.z + tapB2.z) * 0.25);
    const float3 N = normalize(float3(-grad.x, -grad.y, 1.0));

    // --- Underwater surface view (camera below water looking up through Snell's window) ---
    if (V.z > 0.001) {
        const float3 Ndown = float3(N.xy * 0.50, -N.z);
        const float cosTheta = saturate(dot(-V, Ndown));
        const float snell = smoothstep(0.54, 0.76, cosTheta);
        const float2 refractUv = uv + N.xy * 0.042;
        const float3 aboveCol = SampleScene(refractUv);
        const float3 skyCol = EvalSkyDome(normalize(float3(V.x + N.x * 0.25, V.y + N.y * 0.25, max(V.z, 0.05))),
                                          sunDir, sunColor, skyTop, skyMid, skyBand, skyFog,
                                          cloudCol, cloudDensity, seconds);
        const float3 refracted = (seabedIsSky ? skyCol : aboveCol) * float3(0.88, 0.96, 1.02);
        const float3 tirCol = deep.rgb * (0.45 + 0.55 * ambientColor) + skyFog * 0.12;
        const float3 underOut = lerp(tirCol, refracted, snell);
        return float4(saturate(underOut), 1.0);
    }

    // --- Above-water retail shading ---
    const float NdotV = saturate(dot(-V, N));
    const float f = 1.0 - NdotV;
    const float f2 = f * f;
    const float schlick = 0.025 + 0.975 * (f2 * f2 * f);

    // Depth-checked underwater refraction (never distorts foreground piers, boats, reeds, or player legs).
    const float refrStrength = saturate((thick / max(zWater, 0.35)) * 15.0 * (1.2 - f2)) * lerp(1.0, 0.35, puddleFactor);
    const float2 refrOffset = N.xy * (0.026 * refrStrength);
    const float2 candUv = saturate(uv + refrOffset);
    const int2 candPx = clamp(int2(candUv * g_push.targetSize), int2(0, 0), int2(fullDims) - 1);
    const float candSeabedRaw = LoadSeabedRaw(g_push.buffers[1], halfDims, uint2(candPx));
    const float candSeabedZ = RawToLinearZ(candSeabedRaw, depthRange);
    const bool refrValid = (candSeabedZ > zWater + 0.03);
    const float2 finalRefrUv = refrValid ? candUv : uv;

    const float3 unrefractedScene = SampleScene(uv);
    float3 seabedColor = refrValid ? SampleScene(finalRefrUv) : unrefractedScene;

    // Wet-surface albedo enrichment: cobblestones and shallow beaches look genuinely damp beneath shallow water.
    if (!seabedIsSky) {
        const float wetBand = smoothstep(0.0, 0.05, vDepth) * (1.0 - smoothstep(0.35, 1.5, vDepth));
        const float wetAmt = wetBand * (0.35 + 0.45 * puddleFactor);
        seabedColor *= lerp(float3(1.0, 1.0, 1.0), float3(0.72, 0.75, 0.80), wetAmt);

        // Spectral Beer-Lambert absorption (red absorbs fastest -> natural turquoise/emerald depth transition).
        const float3 beerTrans = exp(-vDepth * float3(0.38, 0.14, 0.065));
        seabedColor *= lerp(float3(1.0, 1.0, 1.0), beerTrans, 0.52 * (1.0 - puddleFactor * 0.85));
    }

    // Subtle sunlit underwater caustics with chromatic micro-dispersion on shallow riverbeds & shores.
    if (!seabedIsSky && vDepth > 0.08 && vDepth < 5.0 && sunDir.z > 0.05 && puddleFactor < 0.85) {
        const float2 caustProj = worldSeabed.xy + sunDir.xy * (vDepth / max(sunDir.z, 0.25));
        const float2 cDrift1 = float2(seconds * 0.026, seconds * 0.015);
        const float2 cDrift2 = float2(-seconds * 0.020, seconds * 0.023);
        const float2 disp = float2(0.012, 0.008);

        const float c1R = SampleNoise(caustProj * 0.14 + cDrift1 + disp).z;
        const float c2R = SampleNoise(caustProj * 0.18 + cDrift2 + disp).z;
        const float c1G = SampleNoise(caustProj * 0.14 + cDrift1).z;
        const float c2G = SampleNoise(caustProj * 0.18 + cDrift2).z;
        const float c1B = SampleNoise(caustProj * 0.14 + cDrift1 - disp).z;
        const float c2B = SampleNoise(caustProj * 0.18 + cDrift2 - disp).z;

        const float3 caustRgb = pow(saturate(1.0 - abs(float3(c1R - c2R, c1G - c2G, c1B - c2B)) * 3.4), 3.2);
        const float causticMask = smoothstep(0.08, 0.48, vDepth) * (1.0 - smoothstep(1.9, 5.0, vDepth))
                                * (1.0 - smoothstep(25.0, 95.0, dist)) * saturate(sunDir.z * 2.5) * (1.0 - puddleFactor);
        seabedColor += seabedColor * sunColor * caustRgb * (causticMask * 0.48);
    }

    // Retail shallow -> deep water body colour curve + sunlit wave-crest subsurface scattering.
    const float depthCoord = saturate(vDepth / depthScale);
    const float curve = CubicCurve(coeff, depthCoord);
    const float colourFactor = saturate(curve * colourScale + abs(0.07 * grad.y));
    float3 waterBody = lerp(shallow.rgb, deep.rgb, colourFactor);

    const float sssDot = pow(saturate(dot(V, sunDir)), 4.0);
    const float sssMask = (0.35 + 0.65 * waveHeight) * saturate(sunDir.z * 3.0 + 0.15) * (1.0 - puddleFactor);
    waterBody += shallow.rgb * sunColor * (sssDot * sssMask * 0.30);

    // Water opacity over refracted seabed: rain puddles stay crystal-clear & mirror-like; rivers/oceans deepen naturally.
    const float retailAlpha = lerp(shallow.a, deep.a, colourFactor) * (1.0 - 0.10 * f2);
    const float beerAlpha = 1.0 - exp(-vDepth * (0.36 + 0.44 / max(depthScale * 0.25, 0.40)));
    const float bodyAlpha = saturate(lerp(retailAlpha, beerAlpha, 0.35) * lerp(1.0, 0.16, puddleFactor));

    // --- True depth-checked SSR reflections + live 3D M2 skybox reflection + drifting cloud dome ---
    const float2 smoothGrad = grad1 * (normalStrength * 0.18 * distCalm * puddleCalm)
                            + grad * (0.28 * puddleFactor);
    const float3 Nrefl = normalize(float3(-smoothGrad.x, -smoothGrad.y, 1.0));
    const float3 rawR = reflect(V, Nrefl);
    const float rawRz = rawR.z;
    // On grazing wave troughs tilted toward the camera, smoothly relax Nrefl toward flat up and apply
    // a C1-smooth hyperbolic softplus floor so reflections never hard-clamp into repeating horizon bands.
    const float troughTilt = 1.0 - smoothstep(-0.06, 0.09, rawRz);
    const float3 NreflSafe = normalize(lerp(Nrefl, float3(0.0, 0.0, 1.0), troughTilt * 0.85));
    float3 R = reflect(V, NreflSafe);
    const float zFloor = 0.02;
    const float zDelta = R.z - zFloor;
    R.z = zFloor + 0.5 * (zDelta + sqrt(zDelta * zDelta + 0.0144));
    R = normalize(R);
    // Smoothly attenuate SSR on grazed wave troughs so back-facing slopes dissolve into sky reflection
    // rather than tracing repeated distant horizon silhouettes.
    const float ssrHorizonFade = smoothstep(-0.02, 0.065, rawRz);

    float3 skyRefl = EvalSkyDome(R, sunDir, sunColor, skyTop, skyMid, skyBand, skyFog,
                                 cloudCol, cloudDensity, seconds);
    const float4 liveSky = SampleLiveSkybox(worldWater, R, viewport, depthRange, vp0, vp1, vp2, vp3,
                                            g_push.buffers[1], halfDims, fullDims, g_push.targetSize);
    skyRefl = lerp(skyRefl, liveSky.rgb, liveSky.a);
    float3 reflColor = skyRefl;
    float ssrWeight = 0.0;

    const int ssrSteps = int(clamp(oceanBounds.z, 0.0, 24.0));
    if (ssrSteps > 0 && dist < 240.0 && ssrHorizonFade > 0.005) {
        const float jitter = InterleavedNoise(position.xy);
        float prevT = 0.0;
        // Start close on puddles (0.10 yd) with fine initial steps so boots/feet connect right at the waterline
        // without jumping over ankles, while still rejecting flat cobblestone self-intersection.
        float t = lerp(0.24, 0.10, puddleFactor) + jitter * lerp(0.16, 0.05, puddleFactor);
        float stepLen = lerp(0.36, 0.18, puddleFactor);
        bool hit = false;
        float2 hitPx = float2(0.0, 0.0);
        float hitConf = 1.0;

        [loop] for (int step = 0; step < ssrSteps; ++step) {
            const float3 pStep = worldWater + R * t;
            float2 candHitPx;
            float rayZ;
            if (!ProjectWorldToPixel(pStep, viewport, depthRange, vp0, vp1, vp2, vp3, candHitPx, rayZ)) {
                break;
            }
            const int2 sPx = clamp(int2(candHitPx), int2(0, 0), int2(fullDims) - 1);
            const float sceneRaw = LoadSeabedRaw(g_push.buffers[1], halfDims, uint2(sPx));
            const float sceneZ = RawToLinearZ(sceneRaw, depthRange);

            if (sceneZ < WATER_SKY_Z * 0.5) {
                const float dz = rayZ - sceneZ;
                const float thickness = stepLen * 2.2 + 0.55 + rayZ * 0.018;
                // Reject flat cobblestone self-intersection (+2.5 cm clearance on puddles) while capturing boots at waterline.
                if (dz > 0.0 && dz < thickness && sceneZ > zWater - 0.12) {
                    const float3 hitWorld = PixelRawToWorld(candHitPx, sceneRaw, viewport, depthRange, inv0, inv1, inv2, inv3);
                    if (hitWorld.z >= worldWater.z + lerp(-0.08, 0.025, puddleFactor)) {
                        float lo = prevT;
                        float hi = t;
                        float refinedDz = dz;
                        [unroll] for (int b = 0; b < 4; ++b) {
                            const float mid = 0.5 * (lo + hi);
                            float2 midPx;
                            float midRayZ;
                            if (ProjectWorldToPixel(worldWater + R * mid, viewport, depthRange, vp0, vp1, vp2, vp3, midPx, midRayZ)) {
                                const int2 mPx = clamp(int2(midPx), int2(0, 0), int2(fullDims) - 1);
                                const float mSceneZ = RawToLinearZ(LoadSeabedRaw(g_push.buffers[1], halfDims, uint2(mPx)), depthRange);
                                if (mSceneZ < WATER_SKY_Z * 0.5 && midRayZ > mSceneZ && mSceneZ > zWater - 0.12) {
                                    hi = mid;
                                    candHitPx = midPx;
                                    refinedDz = midRayZ - mSceneZ;
                                } else {
                                    lo = mid;
                                }
                            } else {
                                lo = mid;
                            }
                        }
                        hit = true;
                        hitPx = candHitPx;
                        hitConf = 1.0 - smoothstep(thickness * 0.50, thickness, refinedDz);
                        break;
                    }
                }
            }
            prevT = t;
            t += stepLen;
            stepLen *= lerp(1.20, 1.26, puddleFactor);
            if (t > 145.0) {
                break;
            }
        }

        if (hit) {
            const float2 hitUv = hitPx / g_push.targetSize;
            const float2 vpLocal = (hitPx - viewport.xy) / max(viewport.zw, float2(1.0, 1.0));
            const float edgeX = smoothstep(0.0, 0.14, vpLocal.x) * smoothstep(1.0, 0.86, vpLocal.x);
            const float edgeY = smoothstep(0.0, 0.16, vpLocal.y) * smoothstep(1.0, 0.88, vpLocal.y);
            const float distFade = 1.0 - smoothstep(135.0, 240.0, dist);
            const float rayFade = 1.0 - smoothstep(90.0, 145.0, t);
            ssrWeight = saturate(edgeX * edgeY * distFade * rayFade * hitConf * ssrHorizonFade);

            // Soft 5-tap water-roughness filter (crisper & un-stretched on calm puddles, gently elongated on open waves).
            const float2 blurStep = ((0.85 + saturate(t / 45.0) * 1.85) * lerp(1.0, 0.42, puddleFactor)) / g_push.targetSize;
            const float vStretch = lerp(1.6, 1.0, puddleFactor);
            const float3 s0 = SampleScene(hitUv);
            const float3 s1 = SampleScene(hitUv + float2(blurStep.x, 0.0));
            const float3 s2 = SampleScene(hitUv - float2(blurStep.x, 0.0));
            const float3 s3 = SampleScene(hitUv + float2(0.0, blurStep.y * vStretch));
            const float3 s4 = SampleScene(hitUv - float2(0.0, blurStep.y * vStretch));
            float3 ssrCol = s0 * 0.36 + (s1 + s2) * 0.14 + (s3 + s4) * 0.18;

            // Boost bright emissive lanterns, windows, and torches into shimmering water-column reflections.
            const float3 peakCol = max(max(s0, s3), s4);
            const float peakLuma = dot(peakCol, float3(0.299, 0.587, 0.114));
            const float emissive = smoothstep(0.62, 1.05, peakLuma);
            ssrCol += peakCol * (emissive * (0.28 + 0.38 * waveHeight) * (0.65 + 0.35 * f));

            reflColor = lerp(skyRefl, ssrCol, ssrWeight);
        }
    }

    // Fresnel reflection weight: calm rain puddles get a crisp glossy sky/world mirror sheen; open water follows retail Fresnel.
    const float openRefl = lerp(0.08 + 0.50 * f2, schlick * 0.88, 0.42);
    const float puddleRefl = lerp(0.26 + 0.52 * f2, schlick * 0.94, 0.45);
    const float reflWeight = saturate(lerp(openRefl, puddleRefl, puddleFactor));

    // --- Crisp dual-lobe GGX + diamond wavelet micro-sparkles along the sun/moon path ---
    float3 specular = float3(0.0, 0.0, 0.0);
    if (specMask > 0.01 && sunDir.z > -0.05) {
        const float3 H = normalize(sunDir - V);
        const float NdotH = saturate(dot(N, H));
        const float sunVis = saturate(sunDir.z * 5.0 + 0.15);
        const float roughTight = lerp(0.034, 0.105, smoothstep(15.0, 220.0, dist)) * lerp(1.0, 0.72, puddleFactor);
        const float a2 = roughTight * roughTight;
        const float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
        const float ggx = a2 / (3.14159265 * denom * denom + 1.0e-5);
        const float broad = pow(NdotH, 48.0) * 0.15;

        // Subtle liquid-diamond wavelet glints (anti-aliased by distance, suppressed on calm puddles).
        const float glintFade = (1.0 - smoothstep(18.0, 120.0, dist)) * (1.0 - puddleFactor * 0.75);
        const float3 Nglint = normalize(float3(-(grad.x + gMi.x * 0.22), -(grad.y + gMi.y * 0.22), 1.0));
        const float sparkle = pow(saturate(dot(Nglint, H)), 190.0) * 1.15 * glintFade;

        const float rawSpec = (min(ggx, 30.0) * 0.10 + broad + sparkle) * (0.28 + 0.72 * schlick) * sunVis * specGain * specMask;
        const float specEnergy = rawSpec / (1.0 + rawSpec * 0.52);
        specular = sunColor * specEnergy;
    }

    // --- 100% World-locked organic sea-froth foam (no geometric edge tape, zero on puddles, zero angle tremble) ---
    float3 foamContrib = float3(0.0, 0.0, 0.0);
    float foamAlpha = 0.0;
    const float foamAllow = max(foamWeight, 0.72) * (1.0 - puddleFactor);
    if (foamAllow > 0.005 && !seabedIsSky && dist < 165.0) {
        const float maxBand = lerp(0.68, 1.05, oceanWeight);
        if (vDepth < maxBand * 1.40) {
            const float2 foamDrift = extraRow.xy;
            const float2 fUv1 = worldWater.xy * 0.14 + foamDrift + float2(seconds * 0.011, -seconds * 0.008);
            const float2 fUv2 = worldWater.xy * 0.29 - foamDrift * 0.55 + float2(-seconds * 0.015, seconds * 0.012);
            const float froth1 = SampleNoise(fUv1).a;
            const float froth2 = SampleNoise(fUv2).a;
            const float foamCloud = saturate(froth1 * 0.62 + froth2 * 0.48);

            // Displace depth organically with world-space noise so foam breaks up low-poly terrain triangle edges
            // instead of tracing them like a ruler.
            const float noiseWarp = (froth1 - 0.5) * 0.36 + (froth2 - 0.5) * 0.18;
            const float warpedDepth = max(vDepth + noiseWarp, 0.0);
            const float shoreGrad = saturate(1.0 - warpedDepth / maxBand);

            // Gentle breathing surf wash moving softly in world space.
            const float wash = 0.76 + 0.24 * sin(vDepth * 5.0 - seconds * 1.40 + froth1 * 2.6);
            const float effectiveGrad = saturate(shoreGrad * wash);
            // Threshold erosion: feathery wisps dissolving naturally both into the bank and into deeper water.
            const float thresh = 1.0 - effectiveGrad * 0.92;
            const float erodedFroth = smoothstep(thresh, thresh + 0.34, foamCloud) * smoothstep(0.0, 0.24, effectiveGrad);
            // Soft inner feather at the very rock/sand intersection so no sharp white geometric outline ever forms.
            const float innerSoft = smoothstep(0.02, 0.18, vDepth);
            const float distFoamFade = 1.0 - smoothstep(65.0, 155.0, dist);
            const float rawFoam = saturate(erodedFroth * innerSoft * 0.54 * foamAllow * distFoamFade);
            foamAlpha = rawFoam;
            const float sunVis = saturate(sunDir.z * 2.5 + 0.20);
            const float3 foamLit = saturate(ambientColor * 0.74 + skyFog * 0.32 + sunColor * (0.36 * sunVis) + 0.05);
            foamContrib = foamLit * foamAlpha;
        }
    }

    // --- Live nearby map lamps (_lgt.wdt): warm GGX shimmering reflections & diffuse pools on water and rain puddles ---
    float3 lampContrib = float3(0.0, 0.0, 0.0);
    if (dist < 175.0) {
        if ((frameState.x & NF_FLAG_LIGHTS) != 0u) {
            const uint4 lightsRow = FrameWords(NF_LIGHTS_ROW);
            const uint64_t lightsAddr = NativeLightsAddrFromRow(lightsRow);
            if (lightsAddr != 0 && lightsRow.z > 0u) {
                lampContrib = EvalWaterSharedLamps(worldWater, N, V, dist, schlick, waterBody, puddleFactor,
                                                   lightsAddr, lightsRow.z, lightsRow.w);
            }
        } else {
            const uint lampCount = min(uint(max(WRow(27).x, 0.0) + 0.5), 48u);
            if (lampCount > 0u && g_push.paramBytes >= (WATER_PARAM_ROWS + lampCount * 4u) * 16u) {
                lampContrib = EvalWaterLamps(worldWater, N, V, dist, schlick, waterBody, puddleFactor, lampCount);
            }
        }
    }

    // --- Soft world-locked shoreline edge blend so water & puddles melt seamlessly into stones & beaches ---
    const float shoreSoft = smoothstep(0.0, lerp(0.28, 0.06, puddleFactor), vDepth);
    const float effectiveBody = bodyAlpha * shoreSoft;
    const float effectiveRefl = reflWeight * shoreSoft;
    const float effectiveFoam = foamAlpha;

    const float seabedShare = (1.0 - effectiveBody) * (1.0 - effectiveRefl) * (1.0 - effectiveFoam);
    const float3 surfaceRgb = (waterBody * effectiveBody * (1.0 - effectiveRefl) + reflColor * effectiveRefl) * (1.0 - effectiveFoam)
                            + foamContrib
                            + (specular + lampContrib) * shoreSoft * (1.0 - effectiveFoam * 0.72);

    // Apply exact retail height fog to the water's own surface contributions only (never double-fogging seabed!).
    float fogT = 1.0;
    float3 fogCol = skyFog;
    if (WRow(27).w > 0.5) {
        [unroll] for (uint i = 0; i < 14; ++i) {
            FogRecord[i] = WRow(28u + i);
        }
        RetailFog(toWater, fogT, fogCol);
        const bool sane = fogT >= 0.0 && fogT <= 1.0 && dot(fogCol, fogCol) >= 0.0 && dot(fogCol, fogCol) < 1.0e6;
        if (sane) {
            fogCol *= FogRecord[12].w;
        } else {
            fogT = 1.0;
            fogCol = skyFog;
        }
    }

    const float3 finalRgb = seabedColor * seabedShare + surfaceRgb * fogT + fogCol * ((1.0 - fogT) * (1.0 - seabedShare));
    return float4(max(finalRgb, 0.0), 1.0);
}
