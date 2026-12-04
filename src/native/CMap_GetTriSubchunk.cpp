// SPDX-License-Identifier: GPL-3.0-or-later
// CMap::GetTriSubchunk (the triangles of the cells in a box) with the file's 8x8 holes (limits/Holes.hpp).

// baseline: gen/CMap_GetTriSubchunk.gen.cpp 0x8011c49fb530b274

#include "gen/Types.gen.hpp"
#include "limits/Holes.hpp"

#include <new>
#include <typeinfo>
#include "wxl/offsets/CMap.hpp"
#include "wxl/offsets/CMapChunk.hpp"
#include "wxl/offsets/CWorldMath.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/free/S.hpp"

namespace wxl_modern_adt::native
{
    using namespace wxl_modern_adt::gen;

    namespace
    {
        namespace stock
        {
            inline auto& World_TriData_nBatches = *reinterpret_cast<uint32_t*>(::wxl::offsets::World::TriData::nBatches);
            inline auto& World_TriData_statusFlags = *reinterpret_cast<uint32_t*>(::wxl::offsets::World::TriData::statusFlags);
            inline World::TriData_Batch* const World_TriData_batches = reinterpret_cast<World::TriData_Batch*>(::wxl::offsets::World::TriData::batches);
            inline auto& World_TriData_indexCursor = *reinterpret_cast<uint32_t*>(::wxl::offsets::World::TriData::indexCursor);
            inline uint16_t* const World_TriData_indexPool = reinterpret_cast<uint16_t*>(::wxl::offsets::World::TriData::indexPool);
            inline const auto CWorldMath_ComputeAaBoxOutcode = reinterpret_cast<int32_t(__cdecl*)(CAaBox *, C3Vector *)>(::wxl::offsets::CWorldMath::ComputeAaBoxOutcode);
            inline C3Vector* const CMapChunk_vertexList = reinterpret_cast<C3Vector*>(::wxl::offsets::CMapChunk::vertexList);
            inline uint32_t* const CMap_s_holeMask = reinterpret_cast<uint32_t*>(::wxl::offsets::CMap::s_holeMask);
            inline const int32_t* const s_subVertexIndexFlat = reinterpret_cast<const int32_t*>(::wxl::offsets::s_subVertexIndexFlat);
            inline const int32_t* const s_subVertexTriangles = reinterpret_cast<const int32_t*>(::wxl::offsets::s_subVertexTriangles);
            inline auto& World_TriData_matrixPoolCount = *reinterpret_cast<uint32_t*>(::wxl::offsets::World::TriData::matrixPoolCount);
            inline C44Matrix* const World_TriData_matrixPool = reinterpret_cast<C44Matrix*>(::wxl::offsets::World::TriData::matrixPool);
        }
    }

    // World::TriData::AllocBatch, inlined in Wow.exe: a function of its own here.
    static World::TriData_Batch * __cdecl World_TriData_AllocBatch(void)
    {
        if (stock::World_TriData_nBatches + 1 >= 32) {
            stock::World_TriData_statusFlags |= 1;
            return nullptr;
        }

        World::TriData_Batch* batch = &stock::World_TriData_batches[stock::World_TriData_nBatches++];
        batch->m_matrix = nullptr;
        batch->m_vertexList = nullptr;
        batch->m_normalList = nullptr;
        batch->m_heightList = nullptr;
        batch->m_indices = nullptr;
        batch->m_faceIndices = nullptr;
        batch->m_indexCount = 0;
        batch->m_faceCount = 0;
        batch->m_minVertexIndex = 0;
        batch->m_maxVertexIndex = 0;
        batch->m_def = nullptr;
        batch->m_minVertexIndex = 0xFFFF;

        return batch;
    }

    // World::TriData::AllocIndices, inlined in Wow.exe: a function of its own here.
    static uint16_t * __cdecl World_TriData_AllocIndices(uint32_t count)
    {
        uint32_t cursor = stock::World_TriData_indexCursor;

        if (cursor + count >= 0xC000) {
            stock::World_TriData_statusFlags |= 1;
            return nullptr;
        }

        stock::World_TriData_indexCursor += count;
        return &stock::World_TriData_indexPool[cursor];
    }

    // CMap::GetTriSubchunk, Wow.exe 0x007A6260 (cdecl).
    bool __cdecl CMap_GetTriSubchunk(CMapChunk * chunk, const CiRect * rect, const CAaBox * box)
    {
        int32_t base = 16 * rect->minY + rect->minX + rect->minY;
        C3Vector* vertices = &stock::CMapChunk_vertexList[base];
        float* height = &chunk->m_height[base];
        int32_t rowSkip = 17 - (rect->maxX - rect->minX + 1);
        World::TriData_Batch* batch = nullptr;
        uint16_t* indices = nullptr;
        bool found = false;

        for (int32_t y = rect->minY; y <= rect->maxY; y++, vertices += rowSkip, height += rowSkip) {
            for (int32_t x = rect->minX; x <= rect->maxX; x++, vertices++, height++) {
                if (limits::IsHole(chunk->m_header, chunk->m_header->m_flags, chunk->m_header->m_holes, stock::CMap_s_holeMask, y, x)) {
                    continue;
                }

                uint8_t outcodes[20];

                for (uint32_t i = 0; i < 5; i++) {
                    int32_t index = stock::s_subVertexIndexFlat[i];
                    vertices[index].z = height[index];
                    outcodes[index] = static_cast<uint8_t>(stock::CWorldMath_ComputeAaBoxOutcode(const_cast<CAaBox*>(box), &vertices[index]));
                }

                uint16_t vertexIndex = static_cast<uint16_t>(vertices - stock::CMapChunk_vertexList);

                for (uint32_t tri = 0; tri < 12; tri += 3) {
                    const int32_t* triangle = &stock::s_subVertexTriangles[tri];

                    if (outcodes[triangle[0]] & outcodes[triangle[1]] & outcodes[triangle[2]]) {
                        continue;
                    }

                    if (!found) {
                        batch = World_TriData_AllocBatch();

                        if (batch) {
                            batch->m_def = reinterpret_cast<CMapObjDef*>(chunk);
                            C44Matrix* matrix;

                            if (stock::World_TriData_matrixPoolCount + 1 < 32) {
                                matrix = &stock::World_TriData_matrixPool[stock::World_TriData_matrixPoolCount++];
                            } else {
                                stock::World_TriData_statusFlags |= 1;
                                matrix = nullptr;
                            }

                            matrix->a0 = 1.0f;
                            matrix->a1 = 0.0f;
                            matrix->a2 = 0.0f;
                            matrix->a3 = 0.0f;
                            matrix->b0 = 0.0f;
                            matrix->b1 = 1.0f;
                            matrix->b2 = 0.0f;
                            matrix->b3 = 0.0f;
                            matrix->c0 = 0.0f;
                            matrix->c1 = 0.0f;
                            matrix->c2 = 1.0f;
                            matrix->c3 = 0.0f;
                            matrix->d0 = chunk->m_topLeftCoords.x;
                            matrix->d1 = chunk->m_topLeftCoords.y;
                            matrix->d2 = chunk->m_topLeftCoords.z;
                            matrix->d3 = 1.0f;
                            batch->m_matrix = matrix;
                            batch->m_vertexList = stock::CMapChunk_vertexList;
                            batch->m_heightList = chunk->m_height;
                            batch->m_normalList = nullptr;
                            indices = World_TriData_AllocIndices(12 * (rect->maxX - rect->minX + 1) * (rect->maxY - rect->minY + 1));
                            batch->m_indices = indices;
                        }
                    }

                    found = true;

                    if (!batch || !batch->m_indices || !batch->m_vertexList) {
                        continue;
                    }

                    for (uint32_t i = 0; i < 3; i++) {
                        uint16_t index = vertexIndex + static_cast<uint16_t>(triangle[i]);
                        *indices++ = index;

                        if (batch->m_minVertexIndex >= index) {
                            batch->m_minVertexIndex = index;
                        }

                        if (batch->m_maxVertexIndex <= index) {
                            batch->m_maxVertexIndex = index;
                        }
                    }

                    batch->m_indexCount += 3;
                    batch->m_faceCount++;
                }
            }
        }

        return found;
    }
}
