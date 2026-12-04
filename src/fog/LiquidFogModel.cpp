// SPDX-License-Identifier: GPL-3.0-or-later
// The liquid fog volumes (see LiquidFogModel.hpp). Line numbers are those of asm/pixel/liquidfog/004.asm.

#include "fog/LiquidFogModel.hpp"

#include <algorithm>
#include <cmath>

namespace wxl_modern_adt::fog
{
    namespace
    {
        float Sat(float v) { return std::clamp(v, 0.0f, 1.0f); }
    }

    VolumeParams VolumeOf(const float (&floats)[18], uint32_t colourArgb)
    {
        VolumeParams p;
        // cb1[18].xyz * cb1[18].w (004.asm l.71): Color[0] read as ARGB (0xFF6A8BA9 on 1133), its alpha multiplied in.
        const float a = static_cast<float>((colourArgb >> 24) & 0xFF) / 255.0f;
        p.colour[0] = static_cast<float>((colourArgb >> 16) & 0xFF) / 255.0f * a;
        p.colour[1] = static_cast<float>((colourArgb >> 8) & 0xFF) / 255.0f * a;
        p.colour[2] = static_cast<float>(colourArgb & 0xFF) / 255.0f * a;
        p.density = floats[1];
        p.falloff = floats[0];
        p.scaleA = floats[3];
        p.angleA = 0.0f;
        p.speedA = floats[9];
        p.scaleB = floats[4];
        p.angleB = floats[5];
        p.speedB = floats[10];
        return p;
    }

    float VolumeNoise(float a, float b) { return Sat(a * b + b); }

    float VolumeAlpha(float noise, float thick, float viewUp, float distanceFactor, float density)
    {
        // l.49-53: the thickness along the view axis, then along the unit ray (its length is |thick|).
        const float len = std::fabs(thick) * distanceFactor;   // l.56-61
        // l.62-65: looking up through the surface, at most twice the noise.
        const float x = viewUp * thick > 0.01f ? std::min(noise + noise, len) : len;
        // l.66-70.
        const float t = std::min(std::exp(-x * noise * density), 1.0f);
        return 1.0f - t;
    }

    float DistanceFactor(float distance, float falloff) { return std::exp(-distance * falloff); }

    uint32_t BuildSurface(float left, float top, uint8_t xOffset, uint8_t yOffset, uint8_t width, uint8_t height, const float* heights,
                          float flat, const uint8_t* exists, VolumeVertex* out, uint32_t room)
    {
        const uint32_t cols = width + 1u;
        auto vertex = [&](uint32_t row, uint32_t col) {
            VolumeVertex v;
            v.x = left - static_cast<float>(row + yOffset) * kCellYards;
            v.y = top - static_cast<float>(col + xOffset) * kCellYards;
            v.z = heights ? heights[row * cols + col] : flat;
            v.gu = static_cast<float>(col + xOffset);
            v.gv = static_cast<float>(row + yOffset);
            return v;
        };
        uint32_t count = 0;
        for (uint32_t y = 0; y < height; ++y)
            for (uint32_t x = 0; x < width; ++x)
            {
                const uint32_t bit = y * width + x;
                if (exists && !(exists[bit >> 3] & (1u << (bit & 7))))
                    continue;
                if (count + 6 > room)
                    return count;
                const VolumeVertex a = vertex(y, x), b = vertex(y, x + 1), c = vertex(y + 1, x), d = vertex(y + 1, x + 1);
                out[count++] = a;
                out[count++] = b;
                out[count++] = c;
                out[count++] = b;
                out[count++] = d;
                out[count++] = c;
            }
        return count;
    }
}
