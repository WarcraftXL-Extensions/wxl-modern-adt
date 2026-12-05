// SPDX-License-Identifier: GPL-3.0-or-later
// The water shading pass's screen-space reflection march (water_shade.hlsl): a block of statements included inside
// PsMain's body, never on its own. It reads the locals PsMain declares before it (the surface point, the reflected ray R,
// the frame's rows, the seabed depth buffer, puddleFactor) and writes reflColor and ssrWeight.

#ifndef WXL_MODERN_ADT_NATIVE_WATER_SHADE_SSR_HLSLI
#define WXL_MODERN_ADT_NATIVE_WATER_SHADE_SSR_HLSLI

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

#endif
