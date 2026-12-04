// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::GetHeightTerrain. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C4Plane.hpp"
#include "wxl/offsets/CMap.hpp"

namespace wxl_modern_adt::gen
{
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

        if (chunk->m_header->m_holes & stock::CMap_s_holeMask[4 * (row >> 1) + (col >> 1)]) {
            return false;
        }

        float originX = row * -4.1666665f;
        float originY = -4.1666665f * col;

        float dx = pos.x - chunk->m_topLeftCoords.x;
        float dy = pos.y - chunk->m_topLeftCoords.y;

        int32_t fan = 0;

        if (((originX + stock::CMap_s_subchunkCoords[2].x) - (originX + stock::CMap_s_subchunkCoords[0].x)) * ((originY + stock::CMap_s_subchunkCoords[2].y) - dy) - ((originY + stock::CMap_s_subchunkCoords[2].y) - (originY + stock::CMap_s_subchunkCoords[0].y)) * ((originX + stock::CMap_s_subchunkCoords[2].x) - dx) <= 0.0f) {
            fan = 1;
        }

        if (((originX + stock::CMap_s_subchunkCoords[3].x) - (originX + stock::CMap_s_subchunkCoords[1].x)) * ((originY + stock::CMap_s_subchunkCoords[3].y) - dy) - ((originY + stock::CMap_s_subchunkCoords[3].y) - (originY + stock::CMap_s_subchunkCoords[1].y)) * ((originX + stock::CMap_s_subchunkCoords[3].x) - dx) <= 0.0f) {
            fan += 2;
        }

        float* height = &chunk->m_height[row + col + 16 * row];

        C3Vector a = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, originX + stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * fan]].x, originY + stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * fan]].y, height[stock::CMap_s_fanIndices[2 * fan]]); return wxl_t; }();
        C3Vector b = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, originX + stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * fan + 1]].x, originY + stock::CMap_s_subchunkCoords[stock::CMap_s_subchunkIndices[2 * fan + 1]].y, height[stock::CMap_s_fanIndices[2 * fan + 1]]); return wxl_t; }();
        C3Vector c = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t, originX + stock::CMap_s_subchunkCoords[4].x, originY + stock::CMap_s_subchunkCoords[4].y, height[9]); return wxl_t; }();

        if (stock::CMap_s_useSSE) {
            float ax = a.x - c.x;
            float ay = a.y - c.y;
            float az = a.z - c.z;
            float bx = b.x - c.x;
            float by = b.y - c.y;
            float bz = b.z - c.z;

            float nx = bz * ay - az * by;
            float ny = az * bx - bz * ax;
            float nz = ax * by - ay * bx;

            float scale = 1.0f / sqrtf(ny * ny + nz * nz + 0.0f * 0.0f + nx * nx);

            *outHeight = chunk->m_topLeftCoords.z - (ny * scale * dy + nx * scale * dx - (c.z * (nz * scale) + c.y * (ny * scale) + c.x * (nx * scale))) / (nz * scale);

            return true;
        }

        C4Plane plane = [&] { C4Plane wxl_t; C4Plane_ctor(&wxl_t); return wxl_t; }();
        stock::C4Plane_From3Pos(&(plane), nullptr, c, a, b);

        *outHeight = chunk->m_topLeftCoords.z - (plane.n.y * dy + plane.n.x * dx + plane.d) / plane.n.z;

        return true;
    }
}
