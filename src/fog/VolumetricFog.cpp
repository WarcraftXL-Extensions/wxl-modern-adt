// SPDX-License-Identifier: GPL-3.0-or-later
// The volumetric fog (see VolumetricFog.hpp).

#include "fog/VolumetricFog.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog::volumetric
{
    namespace
    {
        void Put(Params& p, uint32_t row, float a, float b, float c, float d)
        {
            p.rows[row][0] = a, p.rows[row][1] = b, p.rows[row][2] = c, p.rows[row][3] = d;
        }

        uint32_t Ceil8(uint32_t n) { return (n + 7u) / 8u; }

        WXL_GxNativeInput VolumeInput(uint32_t number, uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t sampler)
        {
            WXL_GxNativeInput in;
            std::memset(&in, 0, sizeof in);
            in.kind = WXL_GX_NATIVE_INPUT_VOLUME;
            in.sampler = sampler;
            in.texture = WXL_GX_NATIVE_VOLUME(number, format);
            in.reserved = WXL_GX_NATIVE_VOLUME_SIZE(w, h, d);
            return in;
        }

        /// A float through a half and back (round to nearest even), as the programs store the volumes.
        float Half(float f)
        {
            if (!std::isfinite(f))
                return f;
            uint32_t x;
            std::memcpy(&x, &f, 4);
            const uint32_t sign = x & 0x80000000u;
            const float a = std::fabs(f);
            if (a >= 65520.0f)
                return sign ? -65504.0f : 65504.0f;
            if (a < 6.103515625e-05f) {
                // Subnormal halves: steps of 2^-24.
                const float q = std::nearbyint(a * 16777216.0f) / 16777216.0f;
                return sign ? -q : q;
            }
            int e = 0;
            const float m = std::frexp(a, &e);   // a = m 2^e, m in [0.5, 1)
            const float q = std::ldexp(std::nearbyint(std::ldexp(m, 11)), e - 11);
            return sign ? -q : q;
        }

        float Smoothstep(float a, float b, float x)
        {
            const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        /// The frontier as the block holds it (rows 33, 41..).
        wall::Shape ShapeOf(const Params& params)
        {
            wall::Shape shape;
            uint32_t row = kFixedRows;
            const uint32_t circles = static_cast<uint32_t>(params.rows[33][2]), polygons = static_cast<uint32_t>(params.rows[33][3]);
            for (uint32_t c = 0; c < circles; ++c, ++row)
                shape.circles.push_back({params.rows[row][0], params.rows[row][1], params.rows[row][2]});
            for (uint32_t k = 0; k < polygons; ++k) {
                const uint32_t n = static_cast<uint32_t>(params.rows[row][0]);
                wall::Polygon poly;
                for (uint32_t i = 0; i < n; ++i) {
                    const float* r = params.rows[row + 1 + i / 2];
                    poly.points.push_back((i & 1u) ? std::array<float, 2>{r[2], r[3]} : std::array<float, 2>{r[0], r[1]});
                }
                shape.polygons.push_back(poly);
                row += 1 + (n + 1) / 2;
            }
            return shape;
        }

        float SliceDepth(float s, const Params& p) { return p.rows[22][0] * std::exp(s / p.rows[21][2] * p.rows[22][2]); }
        float SliceOf(float z, const Params& p) { return std::log(std::max(z, 1.0e-4f) / p.rows[22][0]) * p.rows[22][3] * p.rows[21][2]; }
    }

    Grid GridFor(uint32_t width, uint32_t height)
    {
        Grid g;
        g.x = std::clamp((width + kTilePixels - 1) / kTilePixels, 1u, kMaxX);
        g.y = std::clamp((height + kTilePixels - 1) / kTilePixels, 1u, kMaxY);
        g.z = kSlices;
        return g;
    }

    Params Make(const View& v, const Look& look, const wall::Shape& shape, const Grid& grid, uint32_t& left, const Sources* sources,
                uint32_t* sourcesLeft)
    {
        Params p;
        if (v.record)
            std::memcpy(p.rows[0], v.record->f, sizeof v.record->f);
        std::memcpy(p.rows[14], v.depthRange, sizeof v.depthRange);
        Put(p, 15, v.lens[0], v.lens[1], v.targetSize[0] > 0.0f ? 1.0f / v.targetSize[0] : 0.0f, v.targetSize[1] > 0.0f ? 1.0f / v.targetSize[1] : 0.0f);
        std::memcpy(p.rows[16], v.window, sizeof v.window);
        for (int r = 0; r < 3; ++r)
            Put(p, 17 + r, v.toWorld[r][0], v.toWorld[r][1], v.toWorld[r][2], 0.0f);
        p.rows[18][3] = std::clamp(look.heightWave, 0.0f, 2.0f);
        p.rows[19][3] = std::clamp(look.scatter, 0.0f, 2.0f);
        Put(p, 20, v.camera[0], v.camera[1], v.camera[2], v.seconds);
        Put(p, 21, static_cast<float>(grid.x), static_cast<float>(grid.y), static_cast<float>(grid.z), std::clamp(v.jitter, 0.0f, 0.999f));
        const float ratio = std::log(kFar / kNear);
        Put(p, 22, kNear, kFar, ratio, 1.0f / ratio);
        Put(p, 23, look.inside, look.outside, look.density, look.seaLevel);
        Put(p, 24, look.fullHeight, look.fadeHeight, look.noise, std::max(look.noiseScale, 1.0f));
        Put(p, 25, look.wind[0], look.wind[1], look.wind[2], look.detail);
        // Towards the sun: the record's f[8] (fog/RetailFogModel.cpp: the sun fog's way); none, straight up.
        float sun[3] = {0.0f, 0.0f, 1.0f};
        if (v.record) {
            const float* s = v.record->f[8];
            const float len = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
            if (len > 1.0e-6f)
                sun[0] = s[0] / len, sun[1] = s[1] / len, sun[2] = s[2] / len;
        }
        Put(p, 26, sun[0], sun[1], sun[2], std::clamp(look.anisotropy, -0.9f, 0.9f));
        Put(p, 27, v.sunColour[0], v.sunColour[1], v.sunColour[2], std::clamp(look.light, 0.0f, 1.0f));
        Put(p, 28, v.plain[0], v.plain[1], v.plain[2], v.record ? 1.0f : 0.0f);
        Put(p, 29, v.beforeCamera[0], v.beforeCamera[1], v.beforeCamera[2], std::clamp(v.history, 0.0f, 0.98f));
        for (int r = 0; r < 3; ++r)
            Put(p, 30 + r, v.beforeToView[r][0], v.beforeToView[r][1], v.beforeToView[r][2], 0.0f);

        // The frontier: its circles, then its polygons, as many as the rows hold.
        uint32_t row = kFixedRows, circles = 0, polygons = 0;
        left = 0;
        for (const wall::Circle& c : shape.circles) {
            if (row >= kMaxRows) {
                ++left;
                continue;
            }
            Put(p, row++, c.x, c.y, c.radius, 0.0f);
            ++circles;
        }
        for (const wall::Polygon& poly : shape.polygons) {
            const uint32_t n = static_cast<uint32_t>(poly.points.size());
            const uint32_t need = 1 + (n + 1) / 2;
            if (n < 3 || row + need > kMaxRows) {
                ++left;
                continue;
            }
            Put(p, row++, static_cast<float>(n), 0.0f, 0.0f, 0.0f);
            for (uint32_t i = 0; i < n; i += 2) {
                const auto& a = poly.points[i];
                const auto& b = i + 1 < n ? poly.points[i + 1] : poly.points[i];
                Put(p, row++, a[0], a[1], b[0], b[1]);
            }
            ++polygons;
        }
        Put(p, 33, std::clamp(v.veil, 0.0f, 1.0f), static_cast<float>(v.debug), static_cast<float>(circles), static_cast<float>(polygons));

        // The other sources, after the frontier: the nearest VFOG first (as many as fit, at most kMaxVfogs),
        // then the liquid fogs in the rows left.
        const Sources none{0};
        const Sources& s = sources ? *sources : none;
        const int mode = std::clamp(s.mode, 0, 3);
        uint32_t vfogs = 0, liquids = 0, out = 0;

        const uint32_t first = row;
        if (mode) {
            for (const Vfog& f : s.vfogs) {
                if (vfogs >= kMaxVfogs || row + kVfogRows > kMaxRows) {
                    ++out;
                    continue;
                }
                float inv[3];
                for (int a = 0; a < 3; ++a)
                    inv[a] = 1.0f / std::max(f.size[a], 0.01f);
                Put(p, row + 0, f.axis[0][0] * inv[0], f.axis[0][1] * inv[0], f.axis[0][2] * inv[0], f.ellipsoid ? 1.0f : 0.0f);
                Put(p, row + 1, f.axis[1][0] * inv[1], f.axis[1][1] * inv[1], f.axis[1][2] * inv[1], std::max(f.softness, 1.0e-3f));
                Put(p, row + 2, f.axis[2][0] * inv[2], f.axis[2][1] * inv[2], f.axis[2][2] * inv[2], std::max(f.exponent, 1.0e-3f));
                Put(p, row + 3, f.centre[0] - v.camera[0], f.centre[1] - v.camera[1], f.centre[2] - v.camera[2], std::max(f.density, 0.0f));
                Put(p, row + 4, f.colour[0], f.colour[1], f.colour[2], f.farStart);
                Put(p, row + 5, std::max(f.size[0], 0.01f), std::max(f.size[1], 0.01f), std::max(f.size[2], 0.01f), std::max(f.farWidth, 0.0f));
                Put(p, row + 6, f.nearDistance, std::max(f.nearWidth, 0.0f), std::clamp(f.nearDensity, 0.0f, 1.0f), f.noiseB[0]);
                Put(p, row + 7, f.noiseA[0], f.noiseA[1], f.noiseA[2], f.noiseB[1]);
                row += kVfogRows;
                ++vfogs;
            }
            for (const LiquidFog& l : s.liquids) {
                if (row + kLiquidRows > kMaxRows) {
                    ++out;
                    continue;
                }
                Put(p, row + 0, l.rect[0] - v.camera[0], l.rect[1] - v.camera[1], l.rect[2] - v.camera[0], l.rect[3] - v.camera[1]);
                Put(p, row + 1, l.heights[0] - v.camera[2], l.heights[1] - v.camera[2], l.heights[2] - v.camera[2], l.heights[3] - v.camera[2]);
                Put(p, row + 2, l.colour[0], l.colour[1], l.colour[2], std::max(l.density, 0.0f));
                row += kLiquidRows;
                ++liquids;
            }
        } else {
            out = static_cast<uint32_t>(s.Count());
        }
        Put(p, 34, static_cast<float>(vfogs), static_cast<float>(liquids), static_cast<float>(first), static_cast<float>(mode));
        Put(p, 35, s.ambient[0], s.ambient[1], s.ambient[2], std::clamp(s.anisotropy, -0.9f, 0.9f));
        Put(p, 36, s.vfogTiles[0], s.vfogTiles[1], std::clamp(s.vfogNoise, 0.0f, 1.0f), std::max(s.sunStrength, 0.0f));
        // A VFOG gives way to the wall in its band, when both are there.
        p.rows[17][3] = (mode && vfogs && look.density > 0.0f && circles + polygons > 0) ? 1.0f - std::clamp(s.vfogInWall, 0.0f, 1.0f) : 0.0f;
        std::memcpy(p.rows[37], s.liquidLayerA, sizeof s.liquidLayerA);
        std::memcpy(p.rows[38], s.liquidLayerB, sizeof s.liquidLayerB);
        std::memcpy(p.rows[39], s.liquidOffsets, sizeof s.liquidOffsets);
        Put(p, 40, std::clamp(s.liquidNoise, 0.0f, 1.0f), kLiquidDepth, 1.0f / kLiquidCell, 0.0f);
        Put(p, 41, look.colour[0], look.colour[1], look.colour[2], std::clamp(look.colourMix, 0.0f, 1.0f));
        Put(p, 42, look.topColour[0], look.topColour[1], look.topColour[2], std::clamp(look.topColourMix, 0.0f, 1.0f));
        if (sourcesLeft)
            *sourcesLeft = out;
        p.count = row;
        return p;
    }

    uint32_t Describe(const Grid& grid, bool odd, Pass (&out)[4])
    {
        const uint32_t current = odd ? kMediaOdd : kMediaEven, before = odd ? kMediaEven : kMediaOdd;
        const uint32_t half = WXL_GX_NATIVE_VOLUME_RGBA16F;
        for (Pass& p : out)
            p = Pass{};
        uint32_t n = 0;
        // vfog_noise: the noise by address (made once: its fresh bit).
        {
            Pass& p = out[n++];
            p.name = kPrograms[0];
            p.flags = WXL_GX_NATIVE_COMPUTE;
            p.rect[0] = p.rect[1] = p.rect[2] = static_cast<int32_t>(kNoiseSize / 4);
            p.inputs[0] = VolumeInput(kNoise, WXL_GX_NATIVE_VOLUME_RGBA8, kNoiseSize, kNoiseSize, kNoiseSize, WXL_GX_NATIVE_SAMPLER_STORAGE);
            p.inputCount = 1;
        }
        // vfog_inject: this frame's media by address, the noise sampled, the frame before's media by address (read filtered:
        // a sampled volume is copied into its image before the pass, which cost more, as measured).
        {
            Pass& p = out[n++];
            p.name = kPrograms[1];
            p.flags = WXL_GX_NATIVE_COMPUTE;
            p.rect[0] = static_cast<int32_t>(Ceil8(grid.x)), p.rect[1] = static_cast<int32_t>(Ceil8(grid.y)), p.rect[2] = static_cast<int32_t>(grid.z);
            p.inputs[0] = VolumeInput(current, half, grid.x, grid.y, grid.z, WXL_GX_NATIVE_SAMPLER_STORAGE);
            p.inputs[1] = VolumeInput(kNoise, WXL_GX_NATIVE_VOLUME_RGBA8, kNoiseSize, kNoiseSize, kNoiseSize, WXL_GX_NATIVE_SAMPLER_LINEAR_WRAP);
            p.inputs[2] = VolumeInput(before, half, grid.x, grid.y, grid.z, WXL_GX_NATIVE_SAMPLER_STORAGE);
            p.inputCount = 3;
            p.params = true;
        }
        // vfog_integrate: the integrated volume and this frame's media, both by address.
        {
            Pass& p = out[n++];
            p.name = kPrograms[2];
            p.flags = WXL_GX_NATIVE_COMPUTE;
            p.rect[0] = static_cast<int32_t>(Ceil8(grid.x)), p.rect[1] = static_cast<int32_t>(Ceil8(grid.y)), p.rect[2] = 1;
            p.inputs[0] = VolumeInput(kIntegrated, half, grid.x, grid.y, grid.z, WXL_GX_NATIVE_SAMPLER_STORAGE);
            p.inputs[1] = VolumeInput(current, half, grid.x, grid.y, grid.z, WXL_GX_NATIVE_SAMPLER_STORAGE);
            p.inputCount = 2;
            p.params = true;
        }
        // vfog_apply: the integrated volume by address (read filtered), over the window's depth, blended.
        {
            Pass& p = out[n++];
            p.name = kPrograms[3];
            p.flags = WXL_GX_NATIVE_READS_DEPTH | WXL_GX_NATIVE_BLEND;
            p.inputs[0] = VolumeInput(kIntegrated, half, grid.x, grid.y, grid.z, WXL_GX_NATIVE_SAMPLER_STORAGE);
            p.inputCount = 1;
            p.params = true;
        }
        return n;
    }

    float PlainDensity(const Params& params, const float (&p)[3])
    {
        const float* band = params.rows[23];
        const float* height = params.rows[24];
        if (p[2] < band[3])
            return 0.0f;
        // The frontier as the program reads it (circles, then polygons; the union the deepest part).
        const wall::Shape shape = ShapeOf(params);
        const float s = wall::SignedDistance(shape, p[0], p[1]);
        if (s > band[0])
            return 0.0f;
        const float o = Smoothstep(band[0], -band[1], s);
        const float h = 1.0f - Smoothstep(height[0], height[0] + height[1], p[2] - band[3]);
        const float cover = band[2] * o * h;
        return cover;
    }

    float WallBand(const Params& params, const float (&p)[3])
    {
        const float* band = params.rows[23];
        if (!(band[2] > 0.0f) || p[2] < band[3])
            return 0.0f;
        if (!(params.rows[33][2] > 0.0f) && !(params.rows[33][3] > 0.0f))
            return 0.0f;
        const wall::Shape shape = ShapeOf(params);
        const float s = wall::SignedDistance(shape, p[0], p[1]);
        return s > band[0] ? 0.0f : Smoothstep(band[0], band[0] - 50.0f, s);
    }

    void SourceMedia(const Params& params, const float (&rel)[3], const float (&dir)[3], float viewZ, float viewCos, float (&out)[4])
    {
        out[0] = out[1] = out[2] = out[3] = 0.0f;
        // A VFOG gives way to the wall in its band (row 17.w).
        float give = 1.0f;
        if (params.rows[17][3] > 0.0f) {
            const float* camera = params.rows[20];
            const float p[3] = {camera[0] + rel[0], camera[1] + rel[1], camera[2] + rel[2]};
            give = 1.0f - params.rows[17][3] * WallBand(params, p);
        }
        const float* src = params.rows[34];
        const int mode = static_cast<int>(src[3]);
        if (mode <= 0)
            return;
        const uint32_t vfogs = static_cast<uint32_t>(src[0]), liquids = static_cast<uint32_t>(src[1]);
        uint32_t row = static_cast<uint32_t>(src[2]);
        const float* ambient = params.rows[35];
        const float* tiles = params.rows[36];
        const float* sun = params.rows[26];
        const float* sunColour = params.rows[27];
        for (uint32_t k = 0; k < vfogs; ++k, row += kVfogRows) {
            const float* v0 = params.rows[row + 0];
            const float* v1 = params.rows[row + 1];
            const float* v2 = params.rows[row + 2];
            const float* v3 = params.rows[row + 3];
            const float* v4 = params.rows[row + 4];
            const float* v5 = params.rows[row + 5];
            const float* v6 = params.rows[row + 6];
            const float q[3] = {rel[0] - v3[0], rel[1] - v3[1], rel[2] - v3[2]};
            const float l[3] = {q[0] * v0[0] + q[1] * v0[1] + q[2] * v0[2], q[0] * v1[0] + q[1] * v1[1] + q[2] * v1[2],
                                q[0] * v2[0] + q[1] * v2[1] + q[2] * v2[2]};
            const bool ellipsoid = v0[3] > 0.5f;
            const bool inside = ellipsoid ? l[0] * l[0] + l[1] * l[1] + l[2] * l[2] <= 0.25f
                                          : std::fabs(l[0]) <= 0.5f && std::fabs(l[1]) <= 0.5f && std::fabs(l[2]) <= 0.5f;
            if (!inside)
                continue;
            // The edge (materialinjection 000.asm l.95-115 a box, 004.asm an ellipsoid's distance k0 (k0 - 1) / k1).
            const float yards[3] = {l[0] * v5[0], l[1] * v5[1], l[2] * v5[2]};
            float sdf;
            if (ellipsoid) {
                float k0 = 0.0f, k1 = 0.0f;
                for (int a = 0; a < 3; ++a) {
                    const float r = 0.5f * v5[a];
                    k0 += (yards[a] / r) * (yards[a] / r);
                    k1 += (yards[a] / (r * r)) * (yards[a] / (r * r));
                }
                k0 = std::sqrt(k0), k1 = std::sqrt(k1);
                sdf = k1 > 0.0f ? k0 * (k0 - 1.0f) / k1 : -0.5f * std::min({v5[0], v5[1], v5[2]});
            } else {
                float e[3], outside = 0.0f;
                for (int a = 0; a < 3; ++a) {
                    e[a] = std::fabs(yards[a]) - 0.5f * v5[a];
                    outside += std::max(e[a], 0.0f) * std::max(e[a], 0.0f);
                }
                sdf = std::sqrt(outside) + std::min(std::max({e[0], e[1], e[2]}), 0.0f);
            }
            const float reach = 0.5f * std::max({v5[0], v5[1], v5[2]}) * v1[3];
            const float edge = std::pow(std::clamp(-sdf / reach, 0.0f, 1.0f), v2[3]);
            // The fades by view depth (l.116-127): toward cb1[23].z near the eye, to nothing at cb1[24].x.
            const float nearT = v6[1] > 0.0f ? std::clamp((viewZ - (v6[0] - v6[1])) / v6[1], 0.0f, 1.0f) : 1.0f;
            const float nearF = v6[2] + nearT * (1.0f - v6[2]);
            const float farT = v5[3] > 0.0f ? std::clamp((viewZ - (v4[3] - v5[3])) / v5[3], 0.0f, 1.0f) : (viewZ < v4[3] ? 0.0f : 1.0f);
            const float farF = 1.0f - farT;
            // The noise: its strength is 0 in the twin's blocks (a factor of 1).
            const float sigma = v3[3] * edge * nearF * farF * give;
            if (!(sigma > 0.0f))
                continue;
            float colour[3] = {v4[0], v4[1], v4[2]};
            if (mode == 1) {
                // l.128-146: sun colour times the volume's times the phase, plus the ambient term (ambient times the colour).
                const float g = ambient[3];
                const float c = dir[0] * sun[0] + dir[1] * sun[1] + dir[2] * sun[2];
                const float ph = std::pow((1.0f - g) / std::sqrt(std::max(1.0f + g * g - 2.0f * g * c, 1.0e-4f)), 3.0f) * tiles[3];
                for (int ch = 0; ch < 3; ++ch)
                    colour[ch] = v4[ch] * (ambient[ch] + sunColour[ch] * ph);
            } else if (mode == 3) {
                colour[0] = 0.0f, colour[1] = 1.0f, colour[2] = 0.0f;
            }
            for (int ch = 0; ch < 3; ++ch)
                out[ch] += colour[ch] * sigma;
            out[3] += sigma;
        }
        const float depth = params.rows[40][1];
        for (uint32_t k = 0; k < liquids; ++k, row += kLiquidRows) {
            const float* r0 = params.rows[row + 0];
            const float* r1 = params.rows[row + 1];
            const float* r2 = params.rows[row + 2];
            if (rel[0] < r0[0] || rel[0] > r0[2] || rel[1] < r0[1] || rel[1] > r0[3])
                continue;
            const float tx = (rel[0] - r0[0]) / std::max(r0[2] - r0[0], 1.0e-3f);
            const float ty = (rel[1] - r0[1]) / std::max(r0[3] - r0[1], 1.0e-3f);
            const float a = r1[0] + (r1[1] - r1[0]) * tx, b = r1[2] + (r1[3] - r1[2]) * tx;
            const float top = a + (b - a) * ty;
            if (rel[2] > top || rel[2] < top - depth)
                continue;
            // The noise: its strength is 0 in the twin's blocks (a factor of 1).
            const float sigma = r2[3] * viewCos;
            if (!(sigma > 0.0f))
                continue;
            const float colour[3] = {mode == 3 ? 0.0f : r2[0], mode == 3 ? 0.4f : r2[1], mode == 3 ? 1.0f : r2[2]};
            for (int ch = 0; ch < 3; ++ch)
                out[ch] += colour[ch] * sigma;
            out[3] += sigma;
        }
    }

    std::vector<float> PlainVolume(const Params& params, const Grid& grid)
    {
        std::vector<float> out(static_cast<size_t>(grid.x) * grid.y * grid.z * 4);
        const float* lens = params.rows[15];
        const float* camera = params.rows[20];
        const float* plain = params.rows[28];
        const float jitter = params.rows[21][3];
        const bool debugWall = static_cast<int>(params.rows[34][3]) == 3;
        for (uint32_t j = 0; j < grid.y; ++j)
            for (uint32_t i = 0; i < grid.x; ++i) {
                const float wx = (i + 0.5f) / grid.x, wy = (j + 0.5f) / grid.y;
                const float ray[3] = {(wx * 2.0f - 1.0f) / lens[0], (1.0f - wy * 2.0f) / lens[1], 1.0f};
                float dir[3];
                for (int c = 0; c < 3; ++c)
                    dir[c] = ray[0] * params.rows[17][c] + ray[1] * params.rows[18][c] + ray[2] * params.rows[19][c];
                const float k = std::sqrt(ray[0] * ray[0] + ray[1] * ray[1] + 1.0f);
                float unit[3];
                {
                    const float n = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                    for (int c = 0; c < 3; ++c)
                        unit[c] = dir[c] / n;
                }
                float gathered[3] = {}, left = 1.0f, nearZ = params.rows[22][0];
                for (uint32_t s = 0; s < grid.z; ++s) {
                    const float z = SliceDepth(s + jitter, params);
                    const float rel[3] = {dir[0] * z, dir[1] * z, dir[2] * z};
                    const float p[3] = {camera[0] + rel[0], camera[1] + rel[1], camera[2] + rel[2]};
                    const float sigma = PlainDensity(params, p);
                    float extra[4];
                    SourceMedia(params, rel, unit, z, 1.0f / k, extra);
                    // The media as stored (halves), then the step of vfog_integrate.
                    const float sh = Half(sigma + extra[3]);
                    float media[3];
                    for (int c = 0; c < 3; ++c)
                        media[c] = Half((debugWall ? (c == 0 ? 1.0f : 0.0f) : plain[c]) * sigma + extra[c]);
                    const float farZ = SliceDepth(s + 1.0f, params);
                    const float d = (farZ - nearZ) * k;
                    nearZ = farZ;
                    if (sh > 1.0e-7f) {
                        const float through = std::exp(-sh * d);
                        for (int c = 0; c < 3; ++c)
                            gathered[c] += left * media[c] * (1.0f - through) / sh;
                        left *= through;
                    }
                    float* o = &out[((static_cast<size_t>(s) * grid.y + j) * grid.x + i) * 4];
                    o[0] = Half(gathered[0]), o[1] = Half(gathered[1]), o[2] = Half(gathered[2]), o[3] = Half(left);
                }
            }
        return out;
    }

    bool PlainPixel(const Params& params, const Grid& grid, const std::vector<float>& volume, float x, float y, float raw, float (&out)[4])
    {
        const float* depthRange = params.rows[14];
        const float* window = params.rows[16];
        const float* slices = params.rows[22];
        const float u = x * params.rows[15][2], v = y * params.rows[15][3];
        const float wx = (u - window[0]) * window[2], wy = (v - window[1]) * window[3];
        if (wx < 0.0f || wy < 0.0f || wx > 1.0f || wy > 1.0f)
            return false;
        const float d = (raw - depthRange[0]) * depthRange[1];
        const float z = d < 0.99999f ? depthRange[2] / (d - depthRange[3]) : slices[1];
        const float s = SliceOf(std::clamp(z, slices[0], slices[1]), params);
        // Trilinear between the froxels' centres, clamped at the edges (linear clamp).
        // The program's w coordinate is (s - 0.5) / fz: the texel coordinate s - 1 (texel k holds slice k's far side).
        auto froxels = [&](float slice, float (&acc)[4]) {
            const float c[3] = {wx * grid.x - 0.5f, wy * grid.y - 0.5f, slice - 1.0f};
            const uint32_t n[3] = {grid.x, grid.y, grid.z};
            int i0[3];
            float f[3];
            for (int a = 0; a < 3; ++a) {
                const float cc = std::clamp(c[a], 0.0f, static_cast<float>(n[a] - 1));
                i0[a] = std::min(static_cast<int>(std::floor(cc)), static_cast<int>(n[a]) - 1);
                f[a] = cc - static_cast<float>(i0[a]);
            }
            for (float& a : acc)
                a = 0.0f;
            for (int k = 0; k < 8; ++k) {
                const int o[3] = {k & 1, (k >> 1) & 1, (k >> 2) & 1};
                float w = 1.0f;
                int idx[3];
                for (int a = 0; a < 3; ++a) {
                    idx[a] = std::min(i0[a] + o[a], static_cast<int>(n[a]) - 1);
                    w *= o[a] ? f[a] : 1.0f - f[a];
                }
                const float* t = &volume[((static_cast<size_t>(idx[2]) * grid.y + idx[1]) * grid.x + idx[0]) * 4];
                for (int ch = 0; ch < 4; ++ch)
                    acc[ch] += w * t[ch];
            }
        };
        float acc[4];
        froxels(s, acc);
        const float alpha = 1.0f - std::clamp(acc[3], 0.0f, 1.0f);
        if (alpha < 1.0e-4f)
            return false;
        for (int ch = 0; ch < 3; ++ch)
            out[ch] = std::max(acc[ch], 0.0f) / alpha;
        out[3] = alpha;
        return true;
    }
}
