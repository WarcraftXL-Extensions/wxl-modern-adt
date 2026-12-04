// SPDX-License-Identifier: GPL-3.0-or-later
// A map light of wxl.maplight packed for the renderer's shared lights (wxl.gxnative version 4): the 48-byte layout for point
// and spot lights.

#include "Check.hpp"

#include "fog/Half.hpp"
#include "fog/NativeLight.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    using namespace test;
    using namespace wxl_modern_adt::fog;

    bool Near(float a, float b, float tolerance = 1.0e-5f) { return std::fabs(a - b) <= tolerance; }

    /// The terms of a light: 1 at its start, 1/16 at its end (the scene's curve), no linear term.
    void Terms(float start, float end, float& constant, float& quadratic)
    {
        quadratic = 15.0f / (end * end - start * start);
        constant = 1.0f - quadratic * start * start;
    }

    WXL_MapLightRows Rows(const float (&position)[3], float end, const float (&colour)[3], float constant, float quadratic)
    {
        WXL_MapLightRows rows{};
        std::memcpy(rows.position, position, sizeof rows.position);
        rows.endWindow = 4.0f / end;
        std::memcpy(rows.colour, colour, sizeof rows.colour);
        rows.constant = constant;
        rows.quadratic = quadratic;
        return rows;
    }

    void Points()
    {
        static_assert(sizeof(WXL_GxNativeLight) == 48, "WXL_GxNativeLight is 48 bytes");
        float c = 0.0f, q = 0.0f;
        Terms(4.0f, 32.0f, c, q);
        const WXL_GxNativeLight pt = PackNativeLight(Rows({10.5f, -20.25f, 3.0f}, 32.0f, {1.2f, 0.8f, 0.4f}, c, q));
        Check(Near(pt.position[0], 10.5f) && Near(pt.position[1], -20.25f) && Near(pt.position[2], 3.0f) && Near(pt.radius, 32.0f),
              "native light: a point's position and its reach (4 / endWindow) kept");
        Check(Near(pt.color[0], 1.2f) && Near(pt.color[1], 0.8f) && Near(pt.color[2], 0.4f) && Near(pt.intensity, 1.0f),
              "native light: a point's colour and intensity kept");
        Check((pt.flags & kNativeLightFlagSpot) == 0u && (pt.flags & kNativeLightFlagAtten) != 0u,
              "native light: a point's flags mark the terms and not a spot");
        float packed = 0.0f;
        std::memcpy(&packed, &pt.pad[0], sizeof packed);
        Check(Near(half::Float(pt.flags >> 16), c, 2.0e-3f) && Near(packed, q, 1.0e-6f),
              "native light: the constant (half) and the quadratic (float) round-trip");
        const WXL_GxNativeLight none = PackNativeLight(WXL_MapLightRows{});
        Check(none.radius == 0.0f && (none.flags & kNativeLightFlagSpot) == 0u, "native light: no reach, no radius; no direction, no spot");
    }

    void Spots()
    {
        float c = 0.0f, q = 0.0f;
        Terms(4.0f, 24.0f, c, q);
        WXL_MapLightRows rows = Rows({1.0f, 2.0f, 12.0f}, 24.0f, {0.9f, 0.7f, 0.5f}, c, q);
        const float direction[3] = {0.6f, -0.48f, -0.64f};
        std::memcpy(rows.direction, direction, sizeof direction);
        rows.cosInner = 0.90f;
        rows.cosOuter = 0.72f;
        const WXL_GxNativeLight sp = PackNativeLight(rows);
        Check((sp.flags & kNativeLightFlagSpot) != 0u && (sp.flags & kNativeLightFlagDirNeg) != 0u,
              "native light: a spot's flags mark the spot and a negative z");
        const float dx = half::Float(sp.pad[1] & 0xFFFFu);
        const float dy = half::Float(sp.pad[1] >> 16);
        const float dz = -std::sqrt(std::max(1.0f - dx * dx - dy * dy, 0.0f));
        Check(Near(dx, 0.6f, 2.0e-3f) && Near(dy, -0.48f, 2.0e-3f) && Near(dz, -0.64f, 3.0e-3f),
              "native light: a spot's direction round-trips");
        Check(Near(half::Float(sp.pad[2] & 0xFFFFu), 0.90f, 2.0e-3f) && Near(half::Float(sp.pad[2] >> 16), 0.72f, 2.0e-3f),
              "native light: a spot's cosines round-trip");
        rows.direction[2] = 0.64f;
        Check((PackNativeLight(rows).flags & kNativeLightFlagDirNeg) == 0u, "native light: a spot shining up has no negative z flag");
    }
}

int main()
{
    Points();
    Spots();
    return Result();
}
