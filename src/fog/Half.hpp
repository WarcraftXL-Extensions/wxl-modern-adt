// SPDX-License-Identifier: GPL-3.0-or-later
// Halves as the native programs make and read them (f32tof16, f16tof32), for the processor's twins and the blocks.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace wxl_modern_adt::fog::half
{
    /// A float to a half's bits, rounded to the nearest even (as f32tof16).
    inline uint32_t Bits(float f)
    {
        uint32_t x;
        std::memcpy(&x, &f, 4);
        const uint32_t sign = (x >> 16) & 0x8000u;
        const uint32_t abs = x & 0x7FFFFFFFu;
        if (abs >= 0x47800000u)   // 65536 and up (and the infinities, the NaN): the largest half
            return sign | 0x7BFFu;
        const int e = static_cast<int>(abs >> 23) - 127 + 15;
        uint32_t m = abs & 0x7FFFFFu;
        if (e <= 0) {
            if (e < -10)
                return sign;
            m |= 0x800000u;
            const uint32_t shift = static_cast<uint32_t>(14 - e);
            uint32_t half = m >> shift;
            const uint32_t rest = m & ((1u << shift) - 1u), mid = 1u << (shift - 1u);
            if (rest > mid || (rest == mid && (half & 1u)))
                ++half;
            return sign | half;
        }
        uint32_t half = (static_cast<uint32_t>(e) << 10) | (m >> 13);
        const uint32_t rest = m & 0x1FFFu;
        if (rest > 0x1000u || (rest == 0x1000u && (half & 1u)))
            ++half;
        return sign | std::min(half, 0x7BFFu);
    }

    /// A half's bits to a float (as f16tof32).
    inline float Float(uint32_t h)
    {
        const uint32_t sign = (h & 0x8000u) << 16, e = (h >> 10) & 0x1Fu, m = h & 0x3FFu;
        float f;
        if (e == 0) {
            f = std::ldexp(static_cast<float>(m), -24);
            return sign ? -f : f;
        }
        const uint32_t x = sign | ((e - 15u + 127u) << 23) | (m << 13);
        std::memcpy(&f, &x, 4);
        return f;
    }

    /// A float through a half and back.
    inline float Round(float f) { return Float(Bits(f)); }
}
