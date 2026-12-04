// SPDX-License-Identifier: GPL-3.0-or-later
// The retail water's native passes: the seabed's size, the passes' descriptions and the parameter block (see
// RetailWaterTest.cpp).

#include "RetailWaterFixture.hpp"
#include "water/NativeWater.hpp"

#include <cstdint>

namespace water_test
{
    void NativeWaterTests()
    {
        uint32_t hw = 0, hh = 0;
        native::SeabedDims(1920, 1080, hw, hh);
        Check(hw == 960 && hh == 540, "NativeWater::SeabedDims 1920x1080 -> 960x540");
        native::SeabedDims(2560, 1440, hw, hh);
        Check(hw == 1280 && hh == 720, "NativeWater::SeabedDims 2560x1440 -> 1280x720");
        native::SeabedDims(3840, 2160, hw, hh);
        Check(hw == 1920 && hh == 1080, "NativeWater::SeabedDims 3840x2160 -> 1920x1080 (fits within 2047 limit)");
        native::SeabedDims(1921, 1081, hw, hh);
        Check(hw == 961 && hh == 541, "NativeWater::SeabedDims rounds odd sizes up");

        const native::PassDesc noise = native::DescribeNoise();
        Check(noise.flags == WXL_GX_NATIVE_COMPUTE && noise.inputCount == 1 && !noise.hasParams &&
                  noise.rect[0] == 64 && noise.rect[1] == 64 && noise.rect[2] == 1,
              "NativeWater::DescribeNoise dispatches 64x64x1 compute over volume 10");

        const native::PassDesc depth = native::DescribeDepth(1920, 1080);
        Check(depth.flags == (WXL_GX_NATIVE_COMPUTE | WXL_GX_NATIVE_READS_DEPTH) && depth.inputCount == 1 && !depth.hasParams &&
                  depth.rect[0] == 240 && depth.rect[1] == 135 && depth.rect[2] == 1,
              "NativeWater::DescribeDepth dispatches 240x135x1 compute reading depth");

        const native::PassDesc shade = native::DescribeShade(1920, 1080);
        Check(shade.flags == (WXL_GX_NATIVE_READS_SCENE | WXL_GX_NATIVE_READS_DEPTH) && shade.inputCount == 2 && shade.hasParams &&
                  shade.inputs[0].sampler == WXL_GX_NATIVE_SAMPLER_LINEAR_WRAP &&
                  shade.inputs[1].sampler == WXL_GX_NATIVE_SAMPLER_STORAGE,
              "NativeWater::DescribeShade reads scene + depth + noise(linear wrap) + seabed(storage)");

        const native::PassDesc shadeV4 = native::DescribeShade(1920, 1080, true);
        Check(shadeV4.flags == (WXL_GX_NATIVE_READS_SCENE | WXL_GX_NATIVE_READS_DEPTH | WXL_GX_NATIVE_READS_LIGHTS),
              "NativeWater::DescribeShade(sharedLights=true) sets WXL_GX_NATIVE_READS_LIGHTS for v4 BDA lights");

        native::FrameData f{};
        f.width = 1920;
        f.height = 1080;
        f.seconds = 12.5;
        f.sunDir[0] = 0.0f;
        f.sunDir[1] = 3.0f;
        f.sunDir[2] = 4.0f;
        f.light.sunColor = {1.0f, 0.9f, 0.7f};
        f.light.ambient = {0.2f, 0.3f, 0.4f};
        f.light.skyTop = {0.1f, 0.2f, 0.5f};
        f.light.skyFog = {0.5f, 0.6f, 0.7f};
        f.river.present = true;
        f.river.colours.shallow = {0.2f, 0.5f, 0.4f, 0.3f};
        f.river.colours.deep = {0.05f, 0.15f, 0.25f, 0.95f};
        f.river.foamWeight = 0.8f;
        f.river.depthScale = 8.0f;
        f.hasFogRecord = true;
        f.fogRecord.f[12][3] = 1.0f;

        const native::Params p = native::BuildParams(f);
        Check(p.Bytes() == native::kParamRows * 16u, "NativeWater::Params byte size matches WATER_PARAM_ROWS");
        Check(Near(p.rows[0][0], 960.0f) && Near(p.rows[0][2], 1920.0f), "NativeWater row 0 packs half/full dims");
        Check(Near(p.rows[1][1], 0.6f) && Near(p.rows[1][2], 0.8f), "NativeWater row 1 normalizes sunDir");
        Check(Near(p.rows[16][2], 1.0f) && Near(p.rows[25][2], 0.0f), "NativeWater preserves river/ocean presence flags");
        Check(Near(p.rows[17][0], 0.2f) && Near(p.rows[18][2], 0.25f), "NativeWater mirrors active layer into inactive slot");
        Check(Near(p.rows[27][3], 1.0f) && Near(p.rows[40][3], 1.0f), "NativeWater copies FogRecord when valid");

        // Retail maps with a 3D M2 skybox often leave skyTop/skyMiddle/skyBand1 at (0,0,0): verify non-black fallback.
        native::FrameData skyboxFrame = f;
        skyboxFrame.light.skyTop = {0.0f, 0.0f, 0.0f};
        skyboxFrame.light.skyMiddle = {0.0f, 0.0f, 0.0f};
        skyboxFrame.light.skyBand1 = {0.0f, 0.0f, 0.0f};
        skyboxFrame.light.skyFog = {0.37f, 0.30f, 0.35f};
        skyboxFrame.light.endFogColor = {0.46f, 0.32f, 0.26f};
        const native::Params sp = native::BuildParams(skyboxFrame);
        const float topSum = sp.rows[4][0] + sp.rows[4][1] + sp.rows[4][2];
        const float midSum = sp.rows[5][0] + sp.rows[5][1] + sp.rows[5][2];
        const float bandSum = sp.rows[6][0] + sp.rows[6][1] + sp.rows[6][2];
        Check(topSum > 0.3f && midSum > 0.4f && bandSum > 0.5f,
              "NativeWater derives luminous sky dome when LightData sky bands are black");
        Check(sp.rows[7][3] >= 0.18f, "NativeWater packs non-zero cloud density for skybox cloud reflection");

        // NPAS savings check: v4 shared lights omit inline lamp rows (672 B vs 3,744 B for 48 lamps).
        native::FrameData legacyLamps = f;
        legacyLamps.lampCount = native::kMaxLamps;
        const native::Params legacyParams = native::BuildParams(legacyLamps);
        Check(p.Bytes() == 672u && legacyParams.Bytes() == 3744u,
              "NativeWater v4 shared lights save 3,072 bytes/frame of NPAS params (672 B vs 3,744 B)");
    }
}
