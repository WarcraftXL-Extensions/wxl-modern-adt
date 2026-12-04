// SPDX-License-Identifier: GPL-3.0-or-later
// What distance decides for a far placement.

#include "far/Select.hpp"

#include <cmath>

namespace wxl_modern_adt::distance
{
    int ChunkFadeLevel(float distance, const Thresholds& t)
    {
        if (distance < 0.0f)
            return 0;
        // Exact, as Wow.exe's x87 product of two floats.
        const double distanceSqr = static_cast<double>(distance) * distance;
        if (t.distSqr[0] > distanceSqr)
            return 0;
        if (t.distSqr[1] > distanceSqr)
            return 1;
        if (t.distSqr[2] > distanceSqr)
            return 2;
        return distanceSqr >= t.distSqr[3] ? 4 : 3;
    }

    int SizeLevel(float size, const Thresholds& t)
    {
        int level = 0;
        while (level < 4 && !(size <= t.size[level]))
            ++level;
        return level;
    }

    int SafeSizeLevel(float size, const Thresholds& t, float share)
    {
        const int level = SizeLevel(size, t);
        return level < 4 && size > t.size[level] * (1.0f - share) ? level + 1 : level;
    }

    float DrawDistance(int level, const Thresholds& t)
    {
        if (level < 0)
            level = 0;
        return level >= 4 ? -1.0f : std::sqrt(t.distSqr[level]);
    }

    bool PassesCut(float radius, float distance, const Rules& rules)
    {
        return rules.cutRatio <= 0.0f || distance <= rules.cutDistance || radius >= rules.cutRatio * distance;
    }

    bool OnHorizon(bool listed, float radius, float nearest, float farZ, float horizonFar, const Rules& rules)
    {
        const float ease = listed ? rules.horizonKeep : 1.0f;
        const float nearPlane = (farZ - kHorizonNearOffset) * ease;
        const float farPlane = ease > 0.0f ? horizonFar / ease : horizonFar;
        return nearest > nearPlane && nearest <= farPlane && radius >= rules.horizonRatio * ease * nearest;
    }

    float BoxDistance(const float (&box)[6], const View& v)
    {
        auto from = [&](const float (&p)[3]) {
            double sum = 0.0;
            for (int axis = 0; axis < 3; ++axis)
            {
                const double below = box[axis] - p[axis], above = p[axis] - box[3 + axis];
                const double d = below > 0.0 ? below : above > 0.0 ? above : 0.0;
                sum += d * d;
            }
            return static_cast<float>(std::sqrt(sum));
        };
        const float camera = from(v.camera), player = from(v.player);
        return camera < player ? camera : player;
    }

    float BoxExtent(const float (&box)[6])
    {
        const double dx = box[3] - box[0], dy = box[4] - box[1], dz = box[5] - box[2];
        return static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz));
    }

    float FrustumStretch(const float (*corners)[3], int count, const float (&camera)[3], const float (&dir)[3])
    {
        float stretch = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const double x = corners[i][0] - camera[0], y = corners[i][1] - camera[1], z = corners[i][2] - camera[2];
            const double plane = x * dir[0] + y * dir[1] + z * dir[2];
            const double length = std::sqrt(x * x + y * y + z * z);
            if (plane > 0.1 && length > 0.0 && std::isfinite(length))
                stretch = std::fmax(stretch, static_cast<float>(length / plane));
        }
        if (stretch < 1.0f)
            return stretch > 0.0f ? 1.0f : kDefaultStretch;
        return stretch > kMaxStretch ? kMaxStretch : stretch;
    }

    bool Due(int level, float distance, float extent, const View& v, const Rules& rules)
    {
        const float draw = DrawDistance(level, v.t);
        const float plane = draw < 0.0f || draw + extent > v.farClip ? v.farClip : draw + extent;
        return distance <= plane * v.stretch + rules.createMargin;
    }
}
