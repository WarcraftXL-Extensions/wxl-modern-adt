// SPDX-License-Identifier: GPL-3.0-or-later
// Float expressions evaluated as Wow.exe evaluates them: on the x87 at double precision, rounded where it stores.

#pragma once

#include "client/Types.hpp"

#include <xmmintrin.h>

#include <cmath>

// Wow.exe keeps a chain of float operations on the x87 stack, at the double precision its start-up sets and its
// device keeps (created with D3DCREATE_FPU_PRESERVE), and rounds to float only when it stores. The same chain in
// SSE floats rounds after each operation and can differ in the last bit. Written in doubles, with a float cast where
// Wow.exe stores, it gives Wow.exe's bits: one double operation is one x87 operation at that precision.
namespace wxl_modern_adt::native::x87
{
    /// A bounding sphere's radius: the distance from its centre to the box's top corner, summed z, y, x.
    inline float CornerDistance(const client::C3Vector& corner, const client::C3Vector& centre)
    {
        const double dx = static_cast<double>(corner.x) - centre.x;
        const double dy = static_cast<double>(corner.y) - centre.y;
        const double dz = static_cast<double>(corner.z) - centre.z;
        return static_cast<float>(std::sqrt(dz * dz + dy * dy + dx * dx));
    }

    /// The rsqrtss approximation of 1 / sqrt(v), which Wow.exe's SSE paths (CMap::s_useSSE) scale normals by.
    inline float ReciprocalSqrt(float v) { return _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(v))); }

    /// The plane through a, b, c as Wow.exe's SSE path makes a facet's: the normal from unrounded edges, its
    /// squared length in SSE floats scaled by ReciprocalSqrt, d from the scaled normal before it is stored.
    inline void PlaneFrom3Pos(client::C4Plane& plane, const client::C3Vector& a, const client::C3Vector& b, const client::C3Vector& c)
    {
        const double e1x = static_cast<double>(b.x) - a.x, e1y = static_cast<double>(b.y) - a.y, e1z = static_cast<double>(b.z) - a.z;
        const double e2x = static_cast<double>(c.x) - a.x, e2y = static_cast<double>(c.y) - a.y, e2z = static_cast<double>(c.z) - a.z;
        plane.n.x = static_cast<float>(e1y * e2z - e1z * e2y);
        plane.n.y = static_cast<float>(e1z * e2x - e2z * e1x);
        plane.n.z = static_cast<float>(e2y * e1x - e2x * e1y);
        const double scale = ReciprocalSqrt(plane.n.x * plane.n.x + plane.n.y * plane.n.y + plane.n.z * plane.n.z);
        const double nx = scale * plane.n.x, ny = scale * plane.n.y, nz = scale * plane.n.z;
        plane.n.x = static_cast<float>(nx);
        plane.n.y = static_cast<float>(ny);
        plane.n.z = static_cast<float>(nz);
        plane.d = static_cast<float>(-((ny * a.y + nz * a.z) + nx * a.x));
    }
}
