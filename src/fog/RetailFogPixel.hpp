// SPDX-License-Identifier: GPL-3.0-or-later
// One pixel of the height fog's full-screen pass, worked out on the CPU: the pixel's position from the world's depth as
// shaders/RetailFog.hlsl (Direct3D 9) and shaders/native/fog.hlsl (native) find it, the fog at it (RetailFogModel.hpp
// Evaluate), and what the pass's blend leaves (target * T + colour * weight * (1 - T)). The native program's parameter
// block (FogParams) is laid out here too, so the pass and the tests send the same bytes. Header only, no client.

#pragma once

#include "fog/RetailFogModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog
{
    /// The frame's numbers the pixel's position is found from (RetailFog.hlsl c14-c20, FogParams rows 14-20).
    struct PixelFrame
    {
        float depthRange[4] = {};   ///< zMin, 1 / (zMax - zMin), projA, projB
        float lens[2] = {};         ///< xScale, yScale
        float window[4] = {0.0f, 0.0f, 1.0f, 1.0f};  ///< u0, v0, 1 / (u1 - u0), 1 / (v1 - v0)
        float toWorld[3][3] = {};   ///< view space back to world axes, row by row
        float sky[4] = {};          ///< x: the sky's cover by the view's end colour; z, w: the sines it fades over
    };

    /// The native program's parameter block (shaders/native/fog.hlsl FogParams): 21 rows of 4 floats.
    struct FogParams
    {
        float rows[21][4] = {};
    };
    static_assert(sizeof(FogParams) == 336, "FogParams of shaders/native/fog.hlsl: 336 bytes");

    inline FogParams MakeFogParams(const FogRecord& record, const PixelFrame& p)
    {
        FogParams out;
        std::memcpy(out.rows, record.f, sizeof record.f);
        std::memcpy(out.rows[14], p.depthRange, sizeof p.depthRange);
        out.rows[15][0] = p.lens[0];
        out.rows[15][1] = p.lens[1];
        std::memcpy(out.rows[16], p.window, sizeof p.window);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                out.rows[17 + r][c] = p.toWorld[r][c];
        std::memcpy(out.rows[20], p.sky, sizeof p.sky);
        return out;
    }

    /// What the pass writes over one pixel: `out` = the target's colour after the blend; false when the pass leaves the
    /// pixel as it is (the sky uncovered). `u`, `v`: the pixel's centre over the target (0..1, v down); `raw`: the depth.
    inline bool ShadePixel(const FogRecord& record, const PixelFrame& p, float u, float v, float raw, const float (&target)[3],
                           float (&out)[3])
    {
        const float d = (raw - p.depthRange[0]) * p.depthRange[1];
        const float wu = (u - p.window[0]) * p.window[2], wv = (v - p.window[1]) * p.window[3];
        const auto toWorld = [&](float x, float y, float z, float (&o)[3]) {
            for (int i = 0; i < 3; ++i)
                o[i] = x * p.toWorld[0][i] + y * p.toWorld[1][i] + z * p.toWorld[2][i];
        };
        float colour[3];
        float alpha = 0.0f;
        if (d >= 0.99999f) {
            float dir[3];
            toWorld((wu * 2.0f - 1.0f) / p.lens[0], (1.0f - wv * 2.0f) / p.lens[1], 1.0f, dir);
            const float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
            const float up = dir[2] / std::max(len, 1.0e-6f);
            const float x = std::clamp((up - p.sky[2]) / (p.sky[3] - p.sky[2]), 0.0f, 1.0f);
            const float cover = p.sky[0] * (1.0f - x * x * (3.0f - 2.0f * x));
            if (cover - 1.0e-4f < 0.0f)
                return false;
            for (int i = 0; i < 3; ++i)
                colour[i] = record.f[1][i + 1] * record.f[12][3];
            alpha = cover;
        } else {
            const float z = p.depthRange[2] / (d - p.depthRange[3]);
            float rel[3];
            toWorld((wu * 2.0f - 1.0f) * z / p.lens[0], (1.0f - wv * 2.0f) * z / p.lens[1], z, rel);
            const FogSample s = Evaluate(record, rel);
            float t = s.t;
            const float c2 = s.colour[0] * s.colour[0] + s.colour[1] * s.colour[1] + s.colour[2] * s.colour[2];
            const bool sane = t >= 0.0f && t <= 1.0f && z > 0.0f && z < 1.0e7f && c2 >= 0.0f && c2 < 1.0e6f;
            t = sane ? t : 1.0f;
            for (int i = 0; i < 3; ++i)
                colour[i] = (sane ? s.colour[i] : 0.0f) * record.f[12][3];
            alpha = 1.0f - t;
        }
        for (int i = 0; i < 3; ++i)
            out[i] = target[i] * (1.0f - alpha) + std::clamp(colour[i], 0.0f, 1.0f) * alpha;
        return true;
    }
}
