// SPDX-License-Identifier: GPL-3.0-or-later
// One pixel of the height fog's full-screen pass, worked out on the CPU: the fog a record makes at a point, as
// shaders/RetailFog.hlsli computes it line for line (the newer client's height fog program, retail 12.1.7, its listing
// asm/pixel/liquidfog/000.asm, whose lines each step names); the pixel's position from the world's depth as
// shaders/RetailFog.hlsl (Direct3D 9) and shaders/native/fog.hlsl (native) find it; and what the pass's blend leaves
// (target * T + colour * weight * (1 - T)). The record is the one wxl.scene.fog publishes (WXL_SceneFogState::record): the
// scene makes it from the light state, this header only reads it. The native program's parameter block (FogParams) is laid
// out here too, so the pass and the tests send the same bytes. Header only, no client.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog
{
    /// One fog record as the programs read it: f[k] = cb5[14 * index + k] (liquidfog/000.asm l.84, `imul r1.w, r1.w, 14`).
    struct FogRecord
    {
        float f[14][4] = {};
    };

    /// The end ramp's slope (liquidfog/000.asm l.122 `mul_sat r4.w, r4.w, l(1.428571)`): 1 / (1 - 0.3).
    inline constexpr float kEndRampSlope = 1.428571f;

    /// What one record does to a point: the share of the surface left (T), the fog's colour, the height factor.
    struct FogSample
    {
        float t = 1.0f;
        float colour[3] = {};
        float height = 0.0f;  ///< ht, 0 the main fog, 1 the height fog
    };

    namespace pixel
    {
        inline float Sat(float v) { return std::clamp(v, 0.0f, 1.0f); }

        /// A row's cubic, x^3 first: c[0] x^3 + c[1] x^2 + c[2] x + c[3].
        inline float Poly(const float (&c)[4], float x) { return c[0] * x * x * x + c[1] * x * x + c[2] * x + c[3]; }
    }

    /// The view's end ramp at `len` yards: 1 before f[7].y, 0 from f[7].y + 1 / f[7].z on, a smoothstep between (f[7].z 0: 1).
    inline float ViewRamp(const FogRecord& m, float len)
    {
        if (!(m.f[7][2] > 0.0f))
            return 1.0f;
        const float x = pixel::Sat((len - m.f[7][1]) * m.f[7][2]);
        return 1.0f - x * x * (3.0f - 2.0f * x);
    }

    /// The height fog at `rel` (the point minus the camera, world axes, yards): liquidfog/000.asm l.61-202, one record, then
    /// the view's end ramp (ours).
    inline FogSample Evaluate(const FogRecord& m, const float (&rel)[3])
    {
        using pixel::Poly;
        using pixel::Sat;
        const auto& f = m.f;
        FogSample out;
        // l.65-66, l.72-75: len, the unit ray, its height above the camera (up = cb5[173], world z).
        const float len = std::sqrt(rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2]);
        const float h = rel[2];
        const float inv = len > 0.0f ? 1.0f / len : 0.0f;
        const float v[3] = {rel[0] * inv, rel[1] * inv, rel[2] * inv};

        float t = 1.0f, ht = 0.0f;
        if (f[1][0] == 0.0f)
        {
            // l.87-95: the ray's height taken toward the camera's level by up to f[8].w, then its length.
            const float cap = std::max(0.0f, f[8][3]);
            const float lift = h > 0.0f ? std::min(h, cap) : std::min(std::max(h, -f[8][3]), 0.0f);
            const float p[3] = {rel[0], rel[1], rel[2] - lift};
            const float d = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            // l.96-102: the distance past the start, the height exponential.
            const float s = std::max(d - f[0][3] - f[0][0], 0.0f);
            const float th = std::exp(-s * f[4][0]);
            // l.103-113: the height factor.
            float x = 1.0f - Sat((f[2][0] * rel[0] + f[2][1] * rel[1] + f[2][2] * rel[2] + f[2][3]) * f[3][3]);
            ht = 1.0f - Sat(Poly(f[9], x));
            // l.114-123: the main exponential, the mix, the end ramp.
            const float tm = std::exp(-s * f[0][2]);
            t = tm + ht * (th - tm);
            t = std::min(t, Sat((1.0f - d / f[0][1]) * kEndRampSlope));
            // l.124-167: the end fog.
            const float u = Sat((d - f[12][1]) / (f[12][0] - f[12][1]));
            const float w = Sat(d / f[12][0]);
            const float e10 = 1.0f - Sat(Poly(f[10], u));
            const float e11 = 1.0f - Sat(Poly(f[11], u));
            const float e = e10 + ht * (e11 - e10);
            const float w0 = Sat(f[0][1] / f[12][0]) - 0.3f;
            const float p10 = Sat(Poly(f[10], w0));
            const float p11 = Sat(Poly(f[11], w0));
            const float p0 = p10 + ht * (p11 - p10);
            const float k = Sat((w - w0) * 3.333333f);
            const float farLeft = Sat(1.0f - (p0 + k * (1.0f - p0)));
            const float te = std::min(e + k * (farLeft - e), e);
            t = te + f[12][2] * (t - te);
        }
        else
        {
            // l.169-176: the older ramp.
            t = std::min(std::pow(std::max((f[1][1] - len) * f[1][2], 0.0f), f[1][3]), 1.0f);
            ht = 0.0f;
        }

        // l.178-185: the colour by distance, near to far, main and height, mixed by ht (the main record's colours; one record).
        const float c = Sat((len - f[13][3]) / f[6][3]);
        const float c3 = c * c * c;
        float col[3];
        for (int i = 0; i < 3; ++i)
        {
            const float heightCol = f[6][i] + c * (f[13][i] - f[6][i]);
            const float mainCol = f[3][i] + c3 * (f[4][i + 1] - f[3][i]);
            col[i] = mainCol + ht * (heightCol - mainCol);
        }
        // l.186-197: the sun fog.
        float sd = Sat(Sat(v[0] * f[8][0] + v[1] * f[8][1] + v[2] * f[8][2]) - f[5][0]);
        if (sd > 0.0f)
        {
            sd = sd / (1.0f - f[5][0]);
            sd = sd * sd * sd;
            for (int i = 0; i < 3; ++i)
                col[i] += sd * (f[5][i + 1] - col[i]) * f[7][0];
        }
        // Ours: the view's end ramp over that, into its own colour: lerp(view colour, lerp(colour, surface, t), v).
        const float vr = ViewRamp(m, len);
        out.t = t * vr;
        out.height = ht;
        for (int i = 0; i < 3; ++i) {
            const float view = m.f[7][2] > 0.0f ? m.f[1][i + 1] : col[i];
            out.colour[i] = out.t < 1.0f ? (view * (1.0f - vr) + col[i] * (1.0f - t) * vr) / (1.0f - out.t) : col[i];
        }
        return out;
    }

    /// The colour the programs output: lerp(fog colour, surface, T) (l.198-199), times the record's weight f[12].w (l.200).
    inline void Apply(const FogRecord& m, const FogSample& s, const float (&surface)[3], float (&out)[3])
    {
        for (int i = 0; i < 3; ++i)
            out[i] = (s.colour[i] + s.t * (surface[i] - s.colour[i])) * m.f[12][3];
    }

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
