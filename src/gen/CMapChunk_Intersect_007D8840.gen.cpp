// SPDX-License-Identifier: GPL-3.0-or-later
// CMapChunk::Intersect. Generated: do not edit. Held to Wow.exe 12340 by tests/stock.

#include "gen/Types.gen.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/C4Plane.hpp"
#include "wxl/offsets/CFacet.hpp"
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorld.hpp"
#include "wxl/offsets/CWorldMath.hpp"
#include "wxl/offsets/TSFixedArray.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::gen
{
    namespace
    {
        namespace stock
        {
            inline const auto CFacet_Set = reinterpret_cast<void(__fastcall*)(CFacet*, void*, float)>(::wxl::offsets::CFacet::Set);
            inline const auto TSFixedArray_CFacet_ReallocData = reinterpret_cast<void(__fastcall*)(TSFixedArray_CFacet*, void*, uint32_t)>(::wxl::offsets::TSFixedArray_CFacet::ReallocData);
            inline const auto CWorldMath_ComputeAaBoxOutcode = reinterpret_cast<int32_t(__cdecl*)(CAaBox *, C3Vector *)>(::wxl::offsets::CWorldMath::ComputeAaBoxOutcode);
            inline const auto C4Plane_From3Pos = reinterpret_cast<void(__fastcall*)(C4Plane*, void*, const C3Vector &, const C3Vector &, const C3Vector &)>(::wxl::offsets::C4Plane::From3Pos);
            inline const auto CMap_TestQueryAdd = reinterpret_cast<void(__cdecl*)(const CFacet &, CImVector, const C44Matrix *)>(::wxl::offsets::CMap::TestQueryAdd);
            inline C3Vector* const CMapChunk_vertexList = reinterpret_cast<C3Vector*>(::wxl::offsets::CMapChunk::vertexList);
            inline uint32_t* const CMap_s_holeMask = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_holeMask);
            inline const int32_t* const s_subVertexIndexFlat = reinterpret_cast<const int32_t*>(::wxl::offsets::s_subVertexIndexFlat);
            inline const int32_t* const s_subVertexTriangles = reinterpret_cast<const int32_t*>(::wxl::offsets::s_subVertexTriangles);
            inline auto& CWorld_enables = *reinterpret_cast<uint32_t*>(::wxl::offsets::CWorld::enables);
            inline auto& CMap_s_useSSE = *reinterpret_cast<int32_t*>(::wxl::offsets::CMap::s_useSSE);
        }
    }

    // CImVector::CImVector, inlined in Wow.exe: a function of its own here.
    static void __cdecl CImVector_ctor(CImVector* self)
    {
        self->b = 0;
        self->g = 0;
        self->r = 0;
        self->a = 0;
    }

    // TSGrowableArray<CFacet>::CalcChunkSize, inlined in Wow.exe: a function of its own here.
    static uint32_t __cdecl TSGrowableArray_CFacet_CalcChunkSize(TSGrowableArray_CFacet* self, uint32_t count)
    {
        using T [[maybe_unused]] = CFacet;
        uint32_t maxchunk = 256 / sizeof(T) > 8 ? 256 / sizeof(T) : 8;

        if (count >= maxchunk) {
            self->m_chunk = maxchunk;
            return maxchunk;
        }

        uint32_t result = count;

        for (uint32_t bits = count & (count - 1); bits; bits &= bits - 1) {
            result = bits;
        }

        return result ? result : 1;
    }

    // CFacet::CFacet, inlined in Wow.exe: a function of its own here.
    static void __cdecl CFacet_ctor(CFacet* self, float value)
    {
        self->plane.n.x = 0.0f;
        self->plane.n.y = 0.0f;
        self->plane.n.z = 1.0f;
        self->plane.d = 0.0f;
        stock::CFacet_Set(self, nullptr, value);
    }

    // TSGrowableArray<CFacet>::New, inlined in Wow.exe: a function of its own here.
    static CFacet * __cdecl TSGrowableArray_CFacet_New(TSGrowableArray_CFacet* self)
    {
        using T [[maybe_unused]] = CFacet;
        uint32_t newcount = self->m_count + 1;

        if (newcount > self->m_alloc) {
            uint32_t chunk = self->m_chunk ? self->m_chunk : TSGrowableArray_CFacet_CalcChunkSize(self, newcount);

            if (newcount % chunk) {
                newcount += chunk - newcount % chunk;
            }

            stock::TSFixedArray_CFacet_ReallocData(self, nullptr, newcount);
        }

        T* element = &self->m_data[self->m_count++];

        return (CFacet_ctor(static_cast<CFacet*>(element), 0.0f), static_cast<CFacet*>(element));
    }

    // C3Vector::C3Vector, inlined in Wow.exe: a function of its own here.
    static void __cdecl C3Vector_ctor(C3Vector* self)
    {
        self->x = 0.0f;
        self->y = 0.0f;
        self->z = 0.0f;
    }

    // operator+, inlined in Wow.exe: a function of its own here.
    static C3Vector __cdecl op_add(const C3Vector & l, const C3Vector & r)
    {
        C3Vector result = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t); return wxl_t; }();
        result.x = l.x + r.x;
        result.y = l.y + r.y;
        result.z = l.z + r.z;
        return result;
    }

    // operator-, inlined in Wow.exe: a function of its own here.
    static C3Vector __cdecl op_sub(const C3Vector & l, const C3Vector & r)
    {
        C3Vector result = [&] { C3Vector wxl_t; C3Vector_ctor(&wxl_t); return wxl_t; }();
        result.x = l.x - r.x;
        result.y = l.y - r.y;
        result.z = l.z - r.z;
        return result;
    }

    // CMapChunk::Intersect, Wow.exe 0x007D8840 (thiscall).
    void __fastcall CMapChunk_Intersect_007D8840(CMapChunk* self, void* /* edx */, CiRect * rect, CAaBox * box, TSGrowableArray_CFacet * facets)
    {
        int32_t base = 16 * rect->minY + rect->minX + rect->minY;
        float* height = &self->m_height[base];
        C3Vector* vertices = &stock::CMapChunk_vertexList[base];
        int32_t rowSkip = 17 - (rect->maxX - rect->minX + 1);

        for (int32_t y = rect->minY; y <= rect->maxY; y++) {
            for (int32_t x = rect->minX; x <= rect->maxX; x++, height++, vertices++) {
                if (self->m_header->m_holes & stock::CMap_s_holeMask[4 * (y >> 1) + (x >> 1)]) {
                    continue;
                }

                uint8_t outcodes[20];

                for (uint32_t i = 0; i < 5u; i++) {
                    int32_t index = stock::s_subVertexIndexFlat[i];
                    vertices[index].z = height[index];
                    outcodes[index] = static_cast<uint8_t>(stock::CWorldMath_ComputeAaBoxOutcode(box, &vertices[index]));
                }

                for (uint32_t tri = 0; tri < 12u; tri += 3) {
                    const int32_t* indices = &stock::s_subVertexTriangles[tri];

                    if (outcodes[indices[0]] & outcodes[indices[1]] & outcodes[indices[2]]) {
                        if (!(stock::CWorld_enables & Enable_ShowQuery)) {
                            continue;
                        }

                        CFacet facet = [&] { CFacet wxl_t; CFacet_ctor(&wxl_t, 0.0f); return wxl_t; }();
                        facet.v[0] = op_add(self->m_topLeftCoords, vertices[indices[0]]);
                        facet.v[1] = op_add(self->m_topLeftCoords, vertices[indices[1]]);
                        facet.v[2] = op_add(self->m_topLeftCoords, vertices[indices[2]]);
                        stock::C4Plane_From3Pos(&(facet.plane), nullptr, facet.v[0], facet.v[1], facet.v[2]);
                        CImVector color = [&] { CImVector wxl_t; CImVector_ctor(&wxl_t); return wxl_t; }();
                        *reinterpret_cast<uint32_t*>(&color) = 0x80FF0000;
                        stock::CMap_TestQueryAdd(facet, color, nullptr);
                        continue;
                    }

                    CFacet* facet = TSGrowableArray_CFacet_New(facets);
                    facet->v[0] = op_add(vertices[indices[0]], self->m_topLeftCoords);
                    facet->v[1] = op_add(vertices[indices[1]], self->m_topLeftCoords);
                    facet->v[2] = op_add(vertices[indices[2]], self->m_topLeftCoords);

                    if (stock::CMap_s_useSSE) {
                        C3Vector e1 = op_sub(facet->v[1], facet->v[0]);
                        C3Vector e2 = op_sub(facet->v[2], facet->v[0]);
                        facet->plane.n.x = e1.y * e2.z - e1.z * e2.y;
                        facet->plane.n.y = e1.z * e2.x - e2.z * e1.x;
                        facet->plane.n.z = e2.y * e1.x - e2.x * e1.y;
                        float scale = 1.0f / sqrtf(facet->plane.n.x * facet->plane.n.x + facet->plane.n.y * facet->plane.n.y + facet->plane.n.z * facet->plane.n.z);
                        facet->plane.n.x *= scale;
                        facet->plane.n.y *= scale;
                        facet->plane.n.z *= scale;
                        facet->plane.d = -(facet->plane.n.z * facet->v[0].z + facet->plane.n.y * facet->v[0].y + facet->plane.n.x * facet->v[0].x);
                    } else {
                        stock::C4Plane_From3Pos(&(facet->plane), nullptr, facet->v[0], facet->v[1], facet->v[2]);
                    }

                    if (stock::CWorld_enables & Enable_ShowQuery) {
                        CImVector color = [&] { CImVector wxl_t; CImVector_ctor(&wxl_t); return wxl_t; }();
                        *reinterpret_cast<uint32_t*>(&color) = 0x8000FF00;
                        stock::CMap_TestQueryAdd(*facet, color, nullptr);
                    }
                }
            }

            height += rowSkip;
            vertices += rowSkip;
        }
    }
}
