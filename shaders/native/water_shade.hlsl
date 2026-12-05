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
#include "water_shade_view.hlsli"
#include "water_shade_surface.hlsli"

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

    #include "water_shade_ssr.hlsli"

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
