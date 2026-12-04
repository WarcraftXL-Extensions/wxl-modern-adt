// SPDX-License-Identifier: GPL-3.0-or-later
// Native retail water parameter builder and pass descriptors (see NativeWater.hpp).

#include "water/NativeWater.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::water::native
{
    namespace
    {
        constexpr float kWaveSpeedScale = 0.256f;
        constexpr float kStillWaterWaves = 0.064f;
        constexpr float kFoamTileYards = 4.0f;

        void Put(Params& p, uint32_t row, float a, float b, float c, float d)
        {
            p.rows[row][0] = a;
            p.rows[row][1] = b;
            p.rows[row][2] = c;
            p.rows[row][3] = d;
        }

        bool IsBlack(const WXL_LightRgb& c) { return (c.r + c.g + c.b) < 0.015f; }

        WXL_LightRgb MixRgb(const WXL_LightRgb& a, const WXL_LightRgb& b, float t)
        {
            return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
        }

        WXL_LightRgb ScaleRgb(const WXL_LightRgb& c, float sr, float sg, float sb)
        {
            return {std::clamp(c.r * sr, 0.0f, 1.0f), std::clamp(c.g * sg, 0.0f, 1.0f), std::clamp(c.b * sb, 0.0f, 1.0f)};
        }

        float Wrap01(double v) { return static_cast<float>(v - std::floor(v)); }

        uint32_t Ceil8(uint32_t n) { return (n + 7u) / 8u; }

        WXL_GxNativeInput VolumeInput(uint32_t number, uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t sampler)
        {
            WXL_GxNativeInput in{};
            in.kind = WXL_GX_NATIVE_INPUT_VOLUME;
            in.sampler = sampler;
            in.texture = WXL_GX_NATIVE_VOLUME(number, format);
            in.reserved = WXL_GX_NATIVE_VOLUME_SIZE(w, h, d);
            return in;
        }

        void PackLayer(Params& p, uint32_t baseRow, const LayerData& layer, double seconds)
        {
            Put(p, baseRow + 0, layer.colours.shallow.r, layer.colours.shallow.g, layer.colours.shallow.b, layer.colours.shallow.a);
            Put(p, baseRow + 1, layer.colours.deep.r, layer.colours.deep.g, layer.colours.deep.b, layer.colours.deep.a);
            Put(p, baseRow + 2, layer.coefficient[0], layer.coefficient[1], layer.coefficient[2], layer.coefficient[3]);

            const float scaleA = layer.waves.scaleA > 0.01f ? layer.waves.scaleA : 1.0f;
            const float scaleB = layer.waves.scaleB > 0.01f ? layer.waves.scaleB : 1.0f;
            float ma[4], mb[4];
            LayerMatrix(scaleA, layer.waves.angleA, ma);
            LayerMatrix(scaleB, layer.waves.angleB, mb);
            Put(p, baseRow + 3, ma[0], ma[1], ma[2], ma[3]);
            Put(p, baseRow + 4, mb[0], mb[1], mb[2], mb[3]);

            const float waveShare = layer.still ? kStillWaterWaves : 1.0f;
            const float speedA = layer.waves.speedA * kWaveSpeedScale * waveShare;
            const float speedB = layer.waves.speedB * kWaveSpeedScale * waveShare;
            const float scrollA = Wrap01(static_cast<double>(speedA) * seconds / 32.0);
            const float scrollB = Wrap01(static_cast<double>(speedB) * seconds / 32.0);
            const float foamTime = static_cast<float>(std::fmod(seconds * static_cast<double>(waveShare), 3600.0));
            Put(p, baseRow + 5, scrollA, scrollB, foamTime, std::max(layer.depthScale, 0.5f));

            float driftAu = 0.0f, driftAv = 0.0f, driftBu = 0.0f, driftBv = 0.0f;
            float foamDriftU = 0.0f, foamDriftV = 0.0f;
            if (layer.flowSpeed != 0.0f) {
                const double yards = static_cast<double>(layer.flowSpeed) * seconds;
                const double rad = static_cast<double>(layer.flowDirection) * 0.017453292519943295;
                const double dx = yards * std::cos(rad) / (4.1666667 * 32.0);
                const double dy = yards * std::sin(rad) / (4.1666667 * 32.0);
                driftAu = Wrap01(-(ma[0] * dx + ma[1] * dy));
                driftAv = Wrap01(-(ma[2] * dx + ma[3] * dy));
                driftBu = Wrap01(mb[0] * dx + mb[1] * dy);
                driftBv = Wrap01(mb[2] * dx + mb[3] * dy);
                foamDriftU = Wrap01(-yards * std::cos(rad) / kFoamTileYards);
                foamDriftV = Wrap01(-yards * std::sin(rad) / kFoamTileYards);
            }
            Put(p, baseRow + 6, driftAu, driftAv, driftBu, driftBv);
            Put(p, baseRow + 7, std::max(layer.waves.normalScale, 0.0f), std::max(layer.foamWeight, 0.0f),
                std::max(layer.waves.octave, 1.0f), std::max(layer.waves.colourScale, 0.05f));
            Put(p, baseRow + 8, foamDriftU, foamDriftV, layer.present ? 1.0f : 0.0f, std::clamp(layer.specWeight, 0.0f, 1.5f));
        }
    }

    void SeabedDims(uint32_t width, uint32_t height, uint32_t& outHalfW, uint32_t& outHalfH)
    {
        const uint32_t w = std::clamp(width, 1u, 4094u);
        const uint32_t h = std::clamp(height, 1u, 4094u);
        outHalfW = (w + 1u) >> 1u;
        outHalfH = (h + 1u) >> 1u;
    }

    Params BuildParams(const FrameData& frame)
    {
        Params p{};
        uint32_t halfW = 1, halfH = 1;
        SeabedDims(frame.width, frame.height, halfW, halfH);
        Put(p, 0, static_cast<float>(halfW), static_cast<float>(halfH),
            static_cast<float>(std::clamp(frame.width, 1u, 4094u)), static_cast<float>(std::clamp(frame.height, 1u, 4094u)));

        float sx = frame.sunDir[0], sy = frame.sunDir[1], sz = frame.sunDir[2];
        const float slen = std::sqrt(sx * sx + sy * sy + sz * sz);
        if (slen > 1.0e-5f) {
            sx /= slen;
            sy /= slen;
            sz /= slen;
        } else {
            sx = 0.0f;
            sy = 0.0f;
            sz = 1.0f;
        }
        Put(p, 1, sx, sy, sz, static_cast<float>(std::fmod(frame.seconds, 86400.0)));

        // Sun colour: prefer explicit sunColor when non-black, else direct light.
        const WXL_LightState& L = frame.light;
        const bool hasSunCol = (L.sunColor.r + L.sunColor.g + L.sunColor.b) > 0.02f;
        const float sr = hasSunCol ? L.sunColor.r : L.direct.r;
        const float sg = hasSunCol ? L.sunColor.g : L.direct.g;
        const float sb = hasSunCol ? L.sunColor.b : L.direct.b;
        Put(p, 2, sr, sg, sb, 1.0f);
        Put(p, 3, L.ambient.r, L.ambient.g, L.ambient.b, 1.0f);

        // Retail maps with a 3D M2 skybox often leave skyTop/skyMiddle/skyBand1 at (0,0,0) in LightData.
        // Derive a luminous atmospheric dome from SkyFog / EndFog / Ambient whenever a band is black so upward
        // reflections on puddles and steep water never collapse into a black void.
        const WXL_LightRgb fogCol = !IsBlack(L.skyFog) ? L.skyFog : (!IsBlack(L.endFogColor) ? L.endFogColor : L.ambient);
        const WXL_LightRgb horizonCol = !IsBlack(L.endFogColor) ? MixRgb(fogCol, L.endFogColor, 0.45f) : fogCol;
        const WXL_LightRgb skyBand = !IsBlack(L.skyBand1) ? L.skyBand1 : horizonCol;
        const WXL_LightRgb fallbackMid = ScaleRgb(MixRgb(fogCol, L.ambient, 0.35f), 0.94f, 0.98f, 1.12f);
        const WXL_LightRgb skyMid = !IsBlack(L.skyMiddle) ? L.skyMiddle : fallbackMid;
        const WXL_LightRgb fallbackTop = ScaleRgb(skyMid, 0.78f, 0.84f, 0.98f);
        const WXL_LightRgb skyTop = !IsBlack(L.skyTop) ? L.skyTop : fallbackTop;

        const WXL_LightRgb sunRgb{sr, sg, sb};
        const WXL_LightRgb cloudBase = !IsBlack(L.cloudSunColor)
                                           ? L.cloudSunColor
                                           : (!IsBlack(L.cloudLayer1Ambient)
                                                  ? L.cloudLayer1Ambient
                                                  : ScaleRgb(MixRgb(horizonCol, sunRgb, 0.35f), 1.25f, 1.25f, 1.25f));
        const WXL_LightRgb cloudCol{std::clamp(cloudBase.r + 0.06f, 0.0f, 1.0f),
                                    std::clamp(cloudBase.g + 0.06f, 0.0f, 1.0f),
                                    std::clamp(cloudBase.b + 0.08f, 0.0f, 1.0f)};
        const float cloudDensity = L.cloudDensity > 0.02f ? std::clamp(L.cloudDensity, 0.18f, 1.0f) : 0.45f;

        Put(p, 4, skyTop.r, skyTop.g, skyTop.b, cloudCol.r);
        Put(p, 5, skyMid.r, skyMid.g, skyMid.b, cloudCol.g);
        Put(p, 6, skyBand.r, skyBand.g, skyBand.b, cloudCol.b);
        Put(p, 7, fogCol.r, fogCol.g, fogCol.b, cloudDensity);

        // If only one of river/ocean was drawn, mirror its data into the other slot as a safe fallback.
        const LayerData& river = frame.river.present ? frame.river : frame.ocean;
        const LayerData& ocean = frame.ocean.present ? frame.ocean : frame.river;
        PackLayer(p, 8, river, frame.seconds);
        PackLayer(p, 17, ocean, frame.seconds);
        // Preserve exact presence flags so the shader knows whether to blend by oceanZ.
        p.rows[16][2] = frame.river.present ? 1.0f : 0.0f;
        p.rows[25][2] = frame.ocean.present ? 1.0f : 0.0f;

        Put(p, 26, frame.ocean.avgZ, 0.45f, std::clamp(frame.ssrSteps, 0.0f, 24.0f), 0.0f);
        const uint32_t lampCount = std::min(frame.lampCount, kMaxLamps);
        Put(p, 27, static_cast<float>(lampCount), 0.0f, 0.0f, frame.hasFogRecord ? 1.0f : 0.0f);
        if (frame.hasFogRecord)
            std::memcpy(p.rows[28], frame.fogRecord.f, sizeof frame.fogRecord.f);
        p.count = kParamRows;
        if (lampCount > 0u) {
            std::memcpy(p.rows[kParamRows], frame.lampRows, lampCount * 4u * sizeof(p.rows[0]));
            p.count = kParamRows + lampCount * 4u;
        }

        return p;
    }

    PassDesc DescribeNoise()
    {
        PassDesc d{};
        d.name = kProgramNoise;
        d.flags = WXL_GX_NATIVE_COMPUTE;
        d.rect[0] = static_cast<int32_t>(Ceil8(kNoiseSize));
        d.rect[1] = static_cast<int32_t>(Ceil8(kNoiseSize));
        d.rect[2] = 1;
        d.inputs[0] = VolumeInput(kVolumeNoise, WXL_GX_NATIVE_VOLUME_RGBA16F, kNoiseSize, kNoiseSize, 1, WXL_GX_NATIVE_SAMPLER_STORAGE);
        d.inputCount = 1;
        d.hasParams = false;
        return d;
    }

    PassDesc DescribeDepth(uint32_t width, uint32_t height)
    {
        uint32_t halfW = 1, halfH = 1;
        SeabedDims(width, height, halfW, halfH);
        const uint32_t w = std::clamp(width, 1u, 4094u);
        const uint32_t h = std::clamp(height, 1u, 4094u);

        PassDesc d{};
        d.name = kProgramDepth;
        d.flags = WXL_GX_NATIVE_COMPUTE | WXL_GX_NATIVE_READS_DEPTH;
        d.rect[0] = static_cast<int32_t>(Ceil8(w));
        d.rect[1] = static_cast<int32_t>(Ceil8(h));
        d.rect[2] = 1;
        d.inputs[0] = VolumeInput(kVolumeSeabed, WXL_GX_NATIVE_VOLUME_R32F, halfW, halfH, 4, WXL_GX_NATIVE_SAMPLER_STORAGE);
        d.inputCount = 1;
        d.hasParams = false;
        return d;
    }

    PassDesc DescribeShade(uint32_t width, uint32_t height, bool useSharedLights)
    {
        uint32_t halfW = 1, halfH = 1;
        SeabedDims(width, height, halfW, halfH);

        PassDesc d{};
        d.name = kProgramShade;
        d.flags = WXL_GX_NATIVE_READS_SCENE | WXL_GX_NATIVE_READS_DEPTH | (useSharedLights ? WXL_GX_NATIVE_READS_LIGHTS : 0u);
        d.inputs[0] = VolumeInput(kVolumeNoise, WXL_GX_NATIVE_VOLUME_RGBA16F, kNoiseSize, kNoiseSize, 1, WXL_GX_NATIVE_SAMPLER_LINEAR_WRAP);
        d.inputs[1] = VolumeInput(kVolumeSeabed, WXL_GX_NATIVE_VOLUME_R32F, halfW, halfH, 4, WXL_GX_NATIVE_SAMPLER_STORAGE);
        d.inputCount = 2;
        d.hasParams = true;
        return d;
    }
}
