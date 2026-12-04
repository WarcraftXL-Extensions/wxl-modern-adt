// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::GetHeightTerrain (the ground height in one cell) with the file's 8x8 holes (limits/Holes.hpp).

// baseline: gen/CMap_GetHeightTerrain.gen.cpp 0x79477e29ba838d63

#include "gen/Types.gen.hpp"
#include "limits/Holes.hpp"
#include "native/X87.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C4Plane.hpp"
#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto C4Plane_From3Pos = reinterpret_cast<void(__fastcall*)(C4Plane*, void*, const C3Vector &, const C3Vector &, const C3Vector &)>(::wxl::offsets::C4Plane::From3Pos);
            inline uint32_t* const CMap_s_holeMask = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_holeMask);
            inline C3Vector* const CMap_s_subchunkCoords = reinterpret_cast<C3Vector*>(::wxl::offsets::CMap::s_subchunkCoords);
            inline int32_t* const CMap_s_subchunkIndices = reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_subchunkIndices);
            inline int32_t* const CMap_s_fanIndices = reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_fanIndices);
            inline auto& CMap_s_useSSE = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_useSSE);
        }
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self, float x, float y, float z)
    {
        self->x = x;
        self->y = y;
        self->z = z;
    }

    // C4Plane::C4Plane, inlined in Wow.exe: a function of its own here.
    static void __cdecl C4Plane_ctor(C4Plane* self)
    {
        self->n.x = 0.0f;
        self->n.y = 0.0f;
        self->n.z = 1.0f;
        self->d = 0.0f;
    }

    // CMap::GetHeightTerrain, Wow.exe 0x007AD3B0 (cdecl).
    bool __cdecl CMap_GetHeightTerrain(CMapChunk * chunk, C3Vector & pos, int32_t cellX, int32_t cellY, float * outHeight)
    {
        int32_t col = cellX & 7;
        int32_t row = cellY & 7;

        if (limits::IsHole(chunk->m_header, chunk->m_header->m_flags, chunk->m_header->m_holes, stock::CMap_s_holeMask, row, col)) {
            return false;
        }

        // Evaluated as Wow.exe evaluates it (native/X87.hpp): doubles where it keeps values on the x87, floats where
        // it stores them; the SSE path scales the normal by rsqrtss.
        const double originX = row * static_cast<double>(-4.1666665f);
        const double originY = static_cast<double>(-4.1666665f) * col;
        const C3Vector* const corner = stock::CMap_s_subchunkCoords;

        const float dx = pos.x - chunk->m_topLeftCoords.x;
        const float dy = pos.y - chunk->m_topLeftCoords.y;

        int32_t fan = 0;
        const double x0 = originX + corner[0].x, x1 = originX + corner[1].x, x2 = originX + corner[2].x, x3 = originX + corner[3].x;
        const double y2 = originY + corner[2].y, y3 = originY + corner[3].y;
        const float y0Stored = static_cast<float>(originY + corner[0].y), y1Stored = static_cast<float>(originY + corner[1].y);

        if ((x2 - x0) * (y2 - dy) - (static_cast<float>(y2) - static_cast<double>(y0Stored)) * (x2 - dx) <= 0.0) {
            fan = 1;
        }

        if (!(0.0 < (x3 - x1) * (y3 - dy) - (y3 - y1Stored) * (x3 - dx))) {
            fan += 2;
        }

        float* height = &chunk->m_height[row + col + 16 * row];
        const C3Vector& cornerA = corner[stock::CMap_s_subchunkIndices[2 * fan]];
        const C3Vector& cornerB = corner[stock::CMap_s_subchunkIndices[2 * fan + 1]];

        C3Vector a = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, static_cast<float>(originX + cornerA.x), static_cast<float>(originY + cornerA.y), height[stock::CMap_s_fanIndices[2 * fan]]); return wxl_t; }();
        C3Vector b = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, static_cast<float>(originX + cornerB.x), static_cast<float>(originY + cornerB.y), height[stock::CMap_s_fanIndices[2 * fan + 1]]); return wxl_t; }();
        const double centreX = originX + corner[4].x, centreY = originY + corner[4].y;
        C3Vector c = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, static_cast<float>(centreX), static_cast<float>(centreY), height[9]); return wxl_t; }();

        if (stock::CMap_s_useSSE) {
            const double ax = a.x - centreX;
            const double ay = a.y - centreY;
            const double az = static_cast<double>(a.z) - c.z;
            const double by = b.y - centreY;
            const double bz = static_cast<double>(b.z) - c.z;
            const float bxStored = static_cast<float>(b.x - centreX);

            const float nx = static_cast<float>(bz * ay - az * by);
            const double ny = static_cast<double>(static_cast<float>(az)) * bxStored - static_cast<double>(static_cast<float>(bz)) * ax;
            const double nz = ax * by - ay * bxStored;
            const float nyStored = static_cast<float>(ny), nzStored = static_cast<float>(nz);

            const double scale = x87::ReciprocalSqrt(nyStored * nyStored + nzStored * nzStored + 0.0f * 0.0f + nx * nx);
            const double sx = nx * scale, sy = ny * scale, sz = nz * scale;
            const double centreDot = c.z * sz + (centreY * sy + centreX * sx);

            *outHeight = static_cast<float>(chunk->m_topLeftCoords.z - ((sy * dy + sx * dx) - centreDot) / sz);

            return true;
        }

        C4Plane plane = [&] { C4Plane wxl_t; C4Plane_ctor(&wxl_t); return wxl_t; }();
        stock::C4Plane_From3Pos(&(plane), nullptr, c, a, b);

        *outHeight = static_cast<float>(chunk->m_topLeftCoords.z - (static_cast<double>(plane.n.y) * dy + static_cast<double>(plane.n.x) * dx + plane.d) / plane.n.z);

        return true;
    }
}
