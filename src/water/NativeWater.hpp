// SPDX-License-Identifier: GPL-3.0-or-later
// Native retail water (wxl.gxnative v3): pure parameter builder and pass descriptors kept apart from the client
// so tests verify the exact layout shared with shaders/native/water.hlsli and water_*.hlsl.

#pragma once

#include "fog/RetailFogPixel.hpp"
#include "water/WaterModel.hpp"

#include "wxl/abi/GxNative.h"
#include "wxl/abi/Light.h"

#include <cstdint>

namespace wxl_modern_adt::water::native
{
    inline constexpr uint32_t kParamRows = 42u;
    inline constexpr uint32_t kMaxLamps = 48u;
    inline constexpr uint32_t kMaxParamRows = kParamRows + kMaxLamps * 4u;
    inline constexpr uint32_t kNoiseSize = 512u;
    inline constexpr uint32_t kVolumeNoise = 10u;
    inline constexpr uint32_t kVolumeSeabed = 11u;

    inline constexpr const char* kProgramNoise = "wxl-modern-adt/water_noise";
    inline constexpr const char* kProgramDepth = "wxl-modern-adt/water_depth";
    inline constexpr const char* kProgramShade = "wxl-modern-adt/water_shade";

    struct LayerData
    {
        bool present = false;
        uint32_t typeId = 0;
        float specWeight = 0.85f;
        Colours colours{};
        float coefficient[4] = {0.0f, 1.0f, 0.0f, 0.0f};
        Waves waves{};
        float depthScale = kDefaultDepthScale;
        float foamWeight = 0.0f;
        float flowSpeed = 0.0f;
        float flowDirection = 0.0f;
        bool still = false;
        float avgZ = 0.0f;
    };

    struct FrameData
    {
        uint32_t width = 0;
        uint32_t height = 0;
        double seconds = 0.0;
        float sunDir[3] = {0.0f, 0.0f, 1.0f};
        WXL_LightState light{};
        bool hasFogRecord = false;
        fog::FogRecord fogRecord{};
        LayerData river{};
        LayerData ocean{};
        float ssrSteps = 24.0f;
        uint32_t lampCount = 0;
        float lampRows[kMaxLamps * 4u][4] = {};
    };

    struct Params
    {
        float rows[kMaxParamRows][4] = {};
        uint32_t count = kParamRows;
        uint32_t Bytes() const { return count * 16u; }
    };

    struct PassDesc
    {
        const char* name = "";
        uint32_t flags = 0;
        int32_t rect[4] = {};
        WXL_GxNativeInput inputs[WXL_GX_NATIVE_MAX_INPUTS] = {};
        uint32_t inputCount = 0;
        bool hasParams = false;
    };

    /// Computes packed seabed volume dimensions (halfW, halfH, 4) for full 1:1 storage up to 4094x4094.
    void SeabedDims(uint32_t width, uint32_t height, uint32_t& outHalfW, uint32_t& outHalfH);

    /// Builds the 42-row parameter block matching shaders/native/water.hlsli and water_shade.hlsl.
    Params BuildParams(const FrameData& frame);

    /// Describes the one-time tileable wave/foam noise generation compute pass (volume 10).
    PassDesc DescribeNoise();

    /// Describes the pre-water depth capture compute pass (volume 11).
    PassDesc DescribeDepth(uint32_t width, uint32_t height);

    /// Describes the full-screen retail water shading pixel pass (sets WXL_GX_NATIVE_READS_LIGHTS on v4 when shared lights are uploaded).
    PassDesc DescribeShade(uint32_t width, uint32_t height, bool useSharedLights = false);
}
