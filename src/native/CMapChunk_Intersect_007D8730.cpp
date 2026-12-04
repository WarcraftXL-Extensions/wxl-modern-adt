// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::Intersect (a ray through one cell) with the file's 8x8 holes (limits/Holes.hpp).

// baseline: gen/CMapChunk_Intersect_007D8730.gen.cpp 0x46be27d1a1c485e7

#include "gen/Types.gen.hpp"
#include "limits/Holes.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/NTempest.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline const auto NTempest_Intersect = reinterpret_cast<bool(__cdecl*)(const C3Ray &, const C3Vector *, const uint32_t *, float *, C2Vector *, float)>(::wxl::offsets::NTempest::Intersect_9836B0);
            inline uint32_t* const CMap_s_holeMask = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_holeMask);
            inline int32_t* const CMap_s_fanIndices = reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_fanIndices);
            inline C3Vector* const CMapChunk_vertexList = reinterpret_cast<C3Vector*>(::wxl::offsets::CMapChunk::vertexList);
        }
    }

    // CMapChunk::Intersect, Wow.exe 0x007D8730 (thiscall).
    int32_t __fastcall CMapChunk_Intersect_007D8730(CMapChunk* self, void* /* edx */, int32_t subX, int32_t subY, const C3Ray & ray, float * t)
    {
        int32_t hit = 0;

        if (limits::IsHole(self->m_header, self->m_header->m_flags, self->m_header->m_holes, stock::CMap_s_holeMask, subY, subX)) {
            return 0;
        }

        int32_t base = 16 * subY + subX + subY;

        for (uint32_t i = 0; i < 4; i++) {
            uint32_t tri[3] = { static_cast<uint32_t>(base + 9), static_cast<uint32_t>(base + stock::CMap_s_fanIndices[2 * i + 1]), static_cast<uint32_t>(base + stock::CMap_s_fanIndices[2 * i]) };
            stock::CMapChunk_vertexList[tri[0]].z = self->m_height[tri[0]];
            stock::CMapChunk_vertexList[tri[1]].z = self->m_height[tri[1]];
            stock::CMapChunk_vertexList[tri[2]].z = self->m_height[tri[2]];
            float hitT = 0.0f;

            if (stock::NTempest_Intersect(ray, stock::CMapChunk_vertexList, tri, &hitT, nullptr, 0.0099999998f)) {
                hit = 1;

                if (hitT < *t && hitT >= 0.0f) {
                    *t = hitT;
                }
            }
        }

        return hit;
    }
}
