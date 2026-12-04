// SPDX-License-Identifier: GPL-3.0-or-later
// A map light packed for the renderer's shared lights (see NativeLight.hpp).

#include "fog/NativeLight.hpp"

#include "fog/Half.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wxl_modern_adt::fog
{
    WXL_GxNativeLight PackNativeLight(const WXL_MapLightRows& light)
    {
        WXL_GxNativeLight out{};
        std::memcpy(out.position, light.position, sizeof out.position);
        out.radius = (light.endWindow > 0.0f && std::isfinite(light.endWindow)) ? 4.0f / light.endWindow : 0.0f;
        std::memcpy(out.color, light.colour, sizeof out.color);
        out.intensity = 1.0f;

        uint32_t flags = kNativeLightFlagAtten | (half::Bits(std::max(light.constant, 0.0f)) << 16);
        const float quadratic = (light.quadratic >= 0.0f && std::isfinite(light.quadratic)) ? light.quadratic : 0.0f;
        std::memcpy(&out.pad[0], &quadratic, sizeof quadratic);

        const float* d = light.direction;
        const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (length > 1.0e-5f) {
            const float inverse = 1.0f / length;
            flags |= kNativeLightFlagSpot;
            if (d[2] < 0.0f)
                flags |= kNativeLightFlagDirNeg;
            out.pad[1] = (half::Bits(d[0] * inverse) & 0xFFFFu) | ((half::Bits(d[1] * inverse) & 0xFFFFu) << 16);
            out.pad[2] = (half::Bits(light.cosInner) & 0xFFFFu) | ((half::Bits(light.cosOuter) & 0xFFFFu) << 16);
        }
        out.flags = flags;
        return out;
    }
}
